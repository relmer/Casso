#include "Pch.h"

#include "FileTypes/WizardryMaze.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/ImageClassifier.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardrySideCache.h"
#include "FileTypes/WizardryVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::ReadSquare
//
////////////////////////////////////////////////////////////////////////////////

WizardryMaze::Square WizardryMaze::ReadSquare (int word)
{
    Square  square;



    square.x     = word & 7;
    square.y     = (word >> 3) & 7;
    square.block = (word >> 6) & 0xF;
    square.level = (word >> 10) & 0xF;

    return square;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetSide
//
//  The disk side number at the end of block 1, or 0 for a disk too small to
//  have one.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::GetSide (std::span<const Byte> sectors)
{
    size_t  low  = 0;
    size_t  high = 0;



    if (sectors.size() < (size_t) (kSpecialsBlock + 1) * kWallsBytes)
    {
        return 0;
    }

    low  = ProDosSkeleton::GetBlockByteOffset (sectors.size(), kSideBlock, kSideAt);
    high = ProDosSkeleton::GetBlockByteOffset (sectors.size(), kSideBlock, kSideAt + 1);

    return sectors[low] | (sectors[high] << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::IsLevelSide
//
//  Whether a disk is the side of Wizardry V with a level: level 1 is on side
//  2. Wizardry IV's sides have the same side numbers, and no field on a side
//  identifies the game, so the block origins are checked too. No two blocks
//  of a level overlap, and some do on every side of Wizardry IV.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::IsLevelSide (std::span<const Byte> side, int level)
{
    bool  isLevel   = level >= 1 && level <= kLevels && GetSide (side) == level + 1;
    auto  getOrigin = [side] (size_t table, int block)
    {
        return (int) side[ProDosSkeleton::GetBlockByteOffset (side.size(), kOriginsBlock, table + (size_t) block)];
    };



    for (int first = 0; isLevel && first < kBlocks; first++)
    {
        for (int second = first + 1; isLevel && second < kBlocks; second++)
        {
            isLevel = std::abs (getOrigin (kXOriginsAt, first) - getOrigin (kXOriginsAt, second)) >= kBlockSide
                   || std::abs (getOrigin (kYOriginsAt, first) - getOrigin (kYOriginsAt, second)) >= kBlockSide;
        }
    }

    return isLevel;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindLevel
//
//  A level's walls, origins, and special squares, from the side that has it.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::FindLevel (std::span<const std::vector<Byte>> sides, int level, Level & outLevel)
{
    auto  found = std::find_if (sides.begin(), sides.end(), [level] (const std::vector<Byte> & side) { return IsLevelSide (side, level); });



    outLevel = Level();

    if (found == sides.end())
    {
        return false;
    }

    for (size_t i = 0; i < kWallsBytes; i++)
    {
        outLevel.walls[i] = (*found)[ProDosSkeleton::GetBlockByteOffset (found->size(), kWallsBlock, i)];
    }

    for (size_t i = 0; i < kBlocks; i++)
    {
        outLevel.xOrigins[i] = (*found)[ProDosSkeleton::GetBlockByteOffset (found->size(), kOriginsBlock, kXOriginsAt + i)];
        outLevel.yOrigins[i] = (*found)[ProDosSkeleton::GetBlockByteOffset (found->size(), kOriginsBlock, kYOriginsAt + i)];
    }

    ReadFeatures (*found, outLevel);
    ReadDarkness (*found, outLevel);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::ReadFeatures
//
//  What each square has, from the table of special squares. Stairs come
//  before anything else on the same square.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryMaze::ReadFeatures (std::span<const Byte> side, Level & ioLevel)
{
    static constexpr int  kWordBits  = 16;
    static constexpr int  kTypeBits  = 4;
    static constexpr int  kPlaceBits = 3;
    static constexpr int  kBlockBits = 4;
    auto  readField = [side] (size_t table, int index, int bits)
    {
        int     perWord = kWordBits / bits;
        size_t  at      = table + 2 * (size_t) (index / perWord);
        int     low     = side[ProDosSkeleton::GetBlockByteOffset (side.size(), kSpecialsBlock, at)];
        int     high    = side[ProDosSkeleton::GetBlockByteOffset (side.size(), kSpecialsBlock, at + 1)];

        return ((low | (high << 8)) >> (bits * (index % perWord))) & ((1 << bits) - 1);
    };



    for (int i = 0; i < kSpecials; i++)
    {
        int        type     = readField (kTypesAt,      i, kTypeBits);
        int        y        = readField (kSpecialYsAt,  i, kPlaceBits);
        int        x        = readField (kSpecialXsAt,  i, kPlaceBits);
        int        block    = readField (kSpecialsInAt, i, kBlockBits);
        int        way      = readField (kWaysAt,       i, kWordBits);
        bool       isStairs = type == kTypeWay && way >= kWayStairs && way <= kWayRope;
        Feature  & feature  = ioLevel.features[GetSquareAt (block, x, y)];

        if (isStairs)
        {
            feature = Feature::Stairs;
        }
        else if (type != 0 && feature == Feature::None)
        {
            feature = Feature::Special;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::ReadDarkness
//
////////////////////////////////////////////////////////////////////////////////

void WizardryMaze::ReadDarkness (std::span<const Byte> side, Level & ioLevel)
{
    static constexpr int  kPlaces    = 5;
    static constexpr int  kPlaceBits = 3;
    static constexpr int  kPlaceMask = 7;
    auto  readWord = [side] (size_t at)
    {
        int  low  = side[ProDosSkeleton::GetBlockByteOffset (side.size(), kOriginsBlock, at)];
        int  high = side[ProDosSkeleton::GetBlockByteOffset (side.size(), kOriginsBlock, at + 1)];

        return low | (high << 8);
    };



    for (int block = 0; block < kBlocks; block++)
    {
        int  ys = readWord (kDarkYsAt + 2 * (size_t) block);
        int  xs = readWord (kDarkXsAt + 2 * (size_t) block);

        for (int i = 0; i < kPlaces; i++)
        {
            Point  start { (xs >> (kPlaceBits * i)) & kPlaceMask, (ys >> (kPlaceBits * i)) & kPlaceMask };

            if (start != Point())
            {
                Darken (block, start, ioLevel);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::Darken
//
//  A square and every one connected to it by open sides in its block.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryMaze::Darken (int block, Point start, Level & ioLevel)
{
    std::vector<Point>  waiting { start };



    while (!waiting.empty())
    {
        Point   at     = waiting.back();
        bool  & isDark = ioLevel.dark[GetSquareAt (block, at.x, at.y)];

        waiting.pop_back();

        if (isDark)
        {
            continue;
        }

        isDark = true;

        if (at.y < kBlockSide - 1 && ReadWall (ioLevel, block, at, true) == 0)                    { waiting.push_back ({ at.x, at.y + 1 }); }
        if (at.x < kBlockSide - 1 && ReadWall (ioLevel, block, at, false) == 0)                   { waiting.push_back ({ at.x + 1, at.y }); }
        if (at.y > 0              && ReadWall (ioLevel, block, { at.x, at.y - 1 }, true) == 0)    { waiting.push_back ({ at.x, at.y - 1 }); }
        if (at.x > 0              && ReadWall (ioLevel, block, { at.x - 1, at.y }, false) == 0)   { waiting.push_back ({ at.x - 1, at.y }); }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetSquareAt
//
//  A square's index in Level::features and Level::dark.
//
////////////////////////////////////////////////////////////////////////////////

size_t WizardryMaze::GetSquareAt (int block, int x, int y)
{
    return (size_t) ((block * kBlockSide + x) * kBlockSide + y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::IsDark
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::IsDark (const Level & level, Point point)
{
    int  block = FindBlock (level, point);



    return block >= 0 && level.dark[GetSquareAt (block, point.x - level.xOrigins[(size_t) block], point.y - level.yOrigins[(size_t) block])];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetFeature
//
////////////////////////////////////////////////////////////////////////////////

WizardryMaze::Feature WizardryMaze::GetFeature (const Level & level, Point point)
{
    int  block = FindBlock (level, point);



    if (block < 0)
    {
        return Feature::None;
    }

    return level.features[GetSquareAt (block, point.x - level.xOrigins[(size_t) block], point.y - level.yOrigins[(size_t) block])];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetPoint
//
////////////////////////////////////////////////////////////////////////////////

WizardryMaze::Point WizardryMaze::GetPoint (const Square & square, const Level & level)
{
    size_t  block = (size_t) square.block;



    return Point { level.xOrigins[block] + square.x, level.yOrigins[block] + square.y };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindBlock
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::FindBlock (const Level & level, Point point)
{
    for (int block = 0; block < kBlocks; block++)
    {
        int  x = point.x - level.xOrigins[(size_t) block];
        int  y = point.y - level.yOrigins[(size_t) block];

        if (x >= 0 && x < kBlockSide && y >= 0 && y < kBlockSide)
        {
            return block;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::ReadWall
//
//  The east or north side of a square in a block.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::ReadWall (const Level & level, int block, Point inBlock, bool north)
{
    size_t  at   = (north ? kNorthAt : 0) + 2 * (size_t) (block * kBlockSide + inBlock.x);
    int     word = level.walls[at] | (level.walls[at + 1] << 8);



    return (word >> (kWallBits * inBlock.y)) & 3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetWall
//
//  A square's south and west sides are the north and east sides of its
//  neighbors, wherever their blocks are, and walls where there is no
//  neighbor. Rock is walls all around.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::GetWall (const Level & level, Point point, int side)
{
    int  block = -1;



    if (FindBlock (level, point) < 0)
    {
        return kWall;
    }

    point.x -= (side == kWest)  ? 1 : 0;
    point.y -= (side == kSouth) ? 1 : 0;
    block    = FindBlock (level, point);

    if (block < 0)
    {
        return kWall;
    }

    point.x -= level.xOrigins[(size_t) block];
    point.y -= level.yOrigins[(size_t) block];

    return ReadWall (level, block, point, side == kNorth || side == kSouth);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::AreBlocksNear
//
//  Whether two blocks touch along an edge or at a corner.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::AreBlocksNear (const Level & level, int first, int second)
{
    return std::abs (level.xOrigins[(size_t) first] - level.xOrigins[(size_t) second]) <= kBlockSide
        && std::abs (level.yOrigins[(size_t) first] - level.yOrigins[(size_t) second]) <= kBlockSide;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindClusters
//
//  Each cluster starts with the first block in no cluster and gains every
//  block near one it has.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<WizardryMaze::Cluster> WizardryMaze::FindClusters (const Level & level)
{
    std::vector<Cluster>       clusters;
    std::array<bool, kBlocks>  isTaken  = {};



    for (int start = 0; start < kBlocks; start++)
    {
        Cluster  cluster;
        int      right = 0;
        int      top   = 0;

        if (isTaken[(size_t) start])
        {
            continue;
        }

        isTaken[(size_t) start] = true;
        cluster.blocks.push_back (start);

        for (size_t next = 0; next < cluster.blocks.size(); next++)
        {
            for (int block = 0; block < kBlocks; block++)
            {
                if (!isTaken[(size_t) block] && AreBlocksNear (level, cluster.blocks[next], block))
                {
                    isTaken[(size_t) block] = true;
                    cluster.blocks.push_back (block);
                }
            }
        }

        std::sort (cluster.blocks.begin(), cluster.blocks.end());

        cluster.left   = level.xOrigins[(size_t) start];
        cluster.bottom = level.yOrigins[(size_t) start];

        for (int block : cluster.blocks)
        {
            cluster.left   = (std::min) (cluster.left,   (int) level.xOrigins[(size_t) block]);
            cluster.bottom = (std::min) (cluster.bottom, (int) level.yOrigins[(size_t) block]);
            right          = (std::max) (right,          level.xOrigins[(size_t) block] + kBlockSide);
            top            = (std::max) (top,            level.yOrigins[(size_t) block] + kBlockSide);
        }

        cluster.width  = right - cluster.left;
        cluster.height = top   - cluster.bottom;

        clusters.push_back (std::move (cluster));
    }

    std::stable_sort (clusters.begin(), clusters.end(), [] (const Cluster & a, const Cluster & b) { return a.blocks.size() > b.blocks.size(); });

    return clusters;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetOffsetText
//
//  A distance west or south is negative.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryMaze::GetOffsetText (int east, int north)
{
    return std::format (L"{} {}, {} {}", std::abs (east), (east < 0) ? L"west" : L"east", std::abs (north), (north < 0) ? L"south" : L"north");
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetPositionText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryMaze::GetPositionText (int level, int east, int north)
{
    return std::format (L"Level {}, {}", level, GetOffsetText (east, north));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetPositionText
//
//  The origins are on the level's disk side, so without it the square's
//  place on the level isn't known.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryMaze::GetPositionText (const Square & square, const Level * level)
{
    Point  point;



    if (level == nullptr)
    {
        return std::format (L"Level {}", square.level);
    }

    point = GetPoint (square, *level);

    return GetPositionText (square.level, point.x - kStairs, point.y - kStairs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::ReadTable
//
//  How many levels Wizardry IV's SCENARIO.DATA has, and the first one's block
//  in the file, from the table of contents in its first block.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::ReadTable (std::span<const Byte> disk, int & outCount, int & outFirstBlock)
{
    std::vector<Byte>  table;
    bool               isRead = WizardryVolume::TryReadBlocks (disk, "SCENARIO.DATA", 0, 1, table)
                             && WizardryScenario::ReadWord (table, kLevelBytesAt) == (int) kWizardry4Bytes;



    outCount      = isRead ? WizardryScenario::ReadWord (table, kLevelCountAt) : 0;
    outFirstBlock = isRead ? WizardryScenario::ReadWord (table, kFirstLevelAt) : 0;

    return outCount >= 1 && outCount <= kMaxLevels && outFirstBlock >= 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::CountWizardry4Levels
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::CountWizardry4Levels (std::span<const Byte> disk)
{
    int  count = 0;
    int  first = 0;



    return ReadTable (disk, count, first) ? count : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindWizardry4Side
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::FindWizardry4Side (std::span<const Byte> disk, int level)
{
    int   count   = 0;
    int   first   = 0;
    bool  isThere = ReadTable (disk, count, first) && level >= 1 && level <= count;



    return isThere ? WizardryVolume::FindSide (disk, "SCENARIO.DATA", first + (level - 1) * kLevelBlocks) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::IsLevelRecord
//
//  Whether the bytes can be a level of Wizardry IV: something in the level,
//  special square types in the game's range, and zeros after the level. The
//  sides of Wizardry V have the same side numbers and fail this.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::IsLevelRecord (std::span<const Byte> record)
{
    static constexpr int   kMaxSquareType = 12;
    auto                   isZero         = [] (Byte value) { return value == 0; };
    std::span<const Byte>  level          = record.first (WizardryScenario::kMazeBytes);
    std::span<const Byte>  rest           = record.subspan (WizardryScenario::kMazeBytes);
    std::span<const Byte>  types          = level.subspan (WizardryScenario::kSquareTypesAt, WizardryScenario::kSquareTypesBytes);



    return !std::all_of (level.begin(), level.end(), isZero)
        && std::all_of (rest.begin(), rest.end(), isZero)
        && std::all_of (types.begin(), types.end(), [] (Byte pair) { return (pair & 0xF) <= kMaxSquareType && (pair >> 4) <= kMaxSquareType; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindWizardry4Level
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::FindWizardry4Level (std::span<const Byte> disk, std::span<const std::vector<Byte>> sides, int level, std::vector<Byte> & outRecord)
{
    int   count   = 0;
    int   first   = 0;
    bool  isThere = ReadTable (disk, count, first) && level >= 1 && level <= count;
    bool  isFound = false;
    auto  tryRead = [&] (std::span<const Byte> side)
    {
        return WizardryVolume::TryReadBlocks (disk, side, "SCENARIO.DATA", first + (level - 1) * kLevelBlocks, kLevelBlocks, outRecord) && IsLevelRecord (outRecord);
    };



    outRecord.clear();

    if (!isThere)
    {
        return false;
    }

    isFound = tryRead ({});

    for (size_t i = 0; !isFound && i < sides.size(); i++)
    {
        isFound = tryRead (sides[i]);
    }

    if (!isFound)
    {
        outRecord.clear();
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::GetDisplayedLevel
//
//  The game's formula: -1 and -2 for levels 13 and 14, and one less than the
//  level for the rest.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryMaze::GetDisplayedLevel (int level)
{
    return (level >= kFirstAbove && level <= kLastAbove) ? kFirstAbove - 1 - level : level - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::ListBeside
//
//  The other disk images in an image's folder, by extension. The images of
//  a game's sides are often of several formats, such as a saved game's .dsk
//  and the .woz images of its maze sides.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryMaze::ListBeside (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<std::string> & outPaths)
{
    std::string               folder = std::filesystem::path (imagePath).parent_path().string();
    std::vector<std::string>  names;
    HRESULT                   hr     = fileIo.ListFiles (folder, names);



    outPaths.clear();

    if (FAILED (hr))
    {
        return;
    }

    for (const std::string & name : names)
    {
        std::string   path      = (std::filesystem::path (folder) / name).string();
        std::wstring  extension = std::filesystem::path (name).extension().wstring();
        bool          isDisk    = ImageClassifier::IsImageExtension (extension) && !ImageClassifier::IsTapeExtension (extension);

        if (isDisk && _stricmp (path.c_str(), imagePath.c_str()) != 0)
        {
            outPaths.push_back (path);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindSides
//
//  The maze sides among the disk images in the folder of a saved game's
//  image: files small enough to be a disk side, whose side number is a maze
//  side's.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryMaze::FindSides (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<std::vector<Byte>> & outSides)
{
    std::vector<std::string>  paths;



    outSides.clear();
    ListBeside (fileIo, imagePath, paths);

    for (const std::string & path : paths)
    {
        std::vector<Byte>  sectors;

        if (LoadSide (fileIo, path, sectors))
        {
            outSides.push_back (std::move (sectors));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::AreSidesCached
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::AreSidesCached (IDiskFileIo & fileIo, const std::string & imagePath)
{
    std::vector<std::string>  paths;



    ListBeside (fileIo, imagePath, paths);

    return std::all_of (paths.begin(), paths.end(), [&fileIo] (const std::string & path)
    {
        FileStamp  stamp;
        HRESULT    hr    = fileIo.Stat (path, stamp);

        return FAILED (hr) || stamp.sizeBytes > kMaxSideBytes || WizardrySideCache::Contains (path, stamp);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::LoadSide
//
//  A file's sectors, when it is small enough to be a disk side, loads as a
//  disk image, and has a maze side's number. A file that can't be read isn't
//  cached, so the next call reads it again.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::LoadSide (IDiskFileIo & fileIo, const std::string & path, std::vector<Byte> & outSectors)
{
    HRESULT            hr       = S_OK;
    FileStamp          stamp;
    std::vector<Byte>  bytes;
    int                side     = 0;
    bool               fits     = false;
    bool               isCached = false;



    outSectors.clear();

    hr = fileIo.Stat (path, stamp);
    CHR (hr);

    fits = stamp.sizeBytes <= kMaxSideBytes;
    CBR (fits);

    isCached = WizardrySideCache::Find (path, stamp, outSectors);
    BAIL_OUT_IF (isCached, S_OK);

    hr = fileIo.ReadAllBytes (path, bytes);
    CHR (hr);

    hr   = VolumeImage::LoadTracks (bytes, path, kSideTracks, outSectors);
    side = SUCCEEDED (hr) ? GetSide (outSectors) : 0;
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (side < kFirstMazeSide || side > kLastMazeSide)
    {
        outSectors.clear();
    }

    WizardrySideCache::Store (path, stamp, outSectors);

Error:
    return SUCCEEDED (hr) && !outSectors.empty();
}
