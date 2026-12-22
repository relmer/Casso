#include "Pch.h"

#include "FileTypes/WizardryMaze.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "FileTypes/WizardrySideCache.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/VolumeImage.h"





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



    if (sectors.size() < (size_t) (kOriginsBlock + 1) * kWallsBytes)
    {
        return 0;
    }

    low  = ProDosSkeleton::GetBlockByteOffset (sectors.size(), kSideBlock, kSideAt);
    high = ProDosSkeleton::GetBlockByteOffset (sectors.size(), kSideBlock, kSideAt + 1);

    return sectors[low] | (sectors[high] << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze::FindLevel
//
//  A level's walls and origins, from the side that has it: level 1 is on
//  side 2.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryMaze::FindLevel (std::span<const std::vector<Byte>> sides, int level, Level & outLevel)
{
    auto  found = std::find_if (sides.begin(), sides.end(), [level] (const std::vector<Byte> & side) { return GetSide (side) == level + 1; });



    outLevel = Level();

    if (level < 1 || found == sides.end())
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

    return true;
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
//  WizardryMaze::ListBeside
//
//  The other files in an image's folder with its extension.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryMaze::ListBeside (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<std::string> & outPaths)
{
    std::filesystem::path     image  = imagePath;
    std::string               folder = image.parent_path().string();
    std::vector<std::string>  names;
    HRESULT                   hr     = fileIo.ListFiles (folder, names);



    outPaths.clear();

    if (FAILED (hr))
    {
        return;
    }

    for (const std::string & name : names)
    {
        std::string  path = (std::filesystem::path (folder) / name).string();

        if (_stricmp (std::filesystem::path (name).extension().string().c_str(), image.extension().string().c_str()) == 0 && _stricmp (path.c_str(), imagePath.c_str()) != 0)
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
//  image: files with its extension, small enough to be a disk side, whose
//  side number is a maze side's.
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
