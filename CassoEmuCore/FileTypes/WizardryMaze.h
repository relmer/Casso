#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze
//
//  The mazes of Wizardry IV and V, which are on other disk sides than the
//  saved games on side A. The side number, 1 for A, is the word at the end of
//  block 1.
//
//  In Wizardry V, sides B through I have one level each. A level is 16 blocks of 8 by 8 squares, x east and y north, each block at
//  its origin on the level. Blocks don't overlap, and some are far from the
//  rest. The level doesn't wrap: a square on a block's south or west edge
//  with no block beyond it has a wall there, and a point in no block is
//  rock.
//
//  Block 135 of the level's side has two tables of 256 bytes: each square's
//  east side, then its north side. A table is 128 words; square (x, y) of
//  block b is in word b * 8 + x, two bits at 2 * y: open, a wall, a door, or
//  a hidden door. Block 136 starts with the y origin of each block, a byte
//  each, then the x origins. Wizardry IV's sides have the same side numbers,
//  and other data in these blocks.
//
//  The game prints a position as its distance east and north of the castle
//  stairs, which are at (129, 129).
//
//  Block 137 starts a table of up to 96 special squares, an array for each
//  field: the type, 4 bits; y and x in the block, 3 bits, five to a word; the
//  block, 4 bits; and more fields, with a word at kWaysAt that depends on the
//  type. A square can have more than one entry. Type 0 is an unused entry,
//  and type 1 leads to another square: by stairs, a ladder, a rope, or a
//  portal for 0 to 3 in the word, and by a fall or a teleport for the rest.
//
//  Darkness is by block: the words at kDarkYsAt and kDarkXsAt of block 136,
//  one for each block, have y and x of up to five squares, 3 bits each. Every
//  square connected to one of them by open sides in the block is dark.
//  A square at (0, 0) is an unused place in the word.
//
//  A character out in the maze has a square in the word at its record's
//  kLocationAt: x in the block in bits 0 to 2, y in the block in bits 3 to
//  5, the block in bits 6 to 9, and the level, 0 in town, in bits 10 to 13.
//
//  In Wizardry IV, each level is a record of 1,024 bytes in SCENARIO.DATA,
//  a level of Wizardry I and then zeros. Block 0 of the file, on side A,
//  has the table of contents, with the count of levels, the record's size and
//  the first level's block among its words. SYSTEM.RELOC specifies the side
//  of each level: B, C, D or E.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryMaze
{
public:
    static constexpr int     kBlocks        = 16;
    static constexpr int     kBlockSide     = 8;
    static constexpr int     kStairs        = 129;
    static constexpr int     kWallsBlock    = 135;
    static constexpr int     kOriginsBlock  = 136;
    static constexpr int     kSpecialsBlock = 137;
    static constexpr int     kSideBlock     = 1;
    static constexpr size_t  kSideAt        = 510;
    static constexpr size_t  kNorthAt       = 256;
    static constexpr size_t  kWallsBytes    = 512;
    static constexpr size_t  kYOriginsAt    = 0;
    static constexpr size_t  kXOriginsAt    = 16;
    static constexpr size_t  kDarkYsAt      = 160;
    static constexpr size_t  kDarkXsAt      = 192;
    static constexpr int     kFirstMazeSide = 2;
    static constexpr int     kLastMazeSide  = 9;
    static constexpr int     kLevels        = kLastMazeSide - kFirstMazeSide + 1;
    static constexpr size_t  kLocationAt    = 170;

    //  The table of special squares.
    static constexpr int     kSpecials      = 96;
    static constexpr size_t  kTypesAt       = 0;
    static constexpr size_t  kSpecialYsAt   = 48;
    static constexpr size_t  kSpecialXsAt   = 88;
    static constexpr size_t  kSpecialsInAt  = 128;
    static constexpr size_t  kWaysAt        = 272;
    static constexpr int     kTypeWay       = 1;
    static constexpr int     kWayStairs     = 0;
    static constexpr int     kWayRope       = 2;

    //  A level's record in Wizardry IV, and the words for the levels in the
    //  file's table of contents.
    static constexpr size_t  kWizardry4Bytes  = 1024;
    static constexpr size_t  kLevelCountAt    = 60;
    static constexpr size_t  kLevelBytesAt    = 76;
    static constexpr size_t  kFirstLevelAt    = 92;
    static constexpr int     kMaxLevels       = 32;
    static constexpr int     kLevelBlocks     = 2;

    //  A square's sides, as GetWall takes them, and what a side can be.
    static constexpr int     kNorth         = 0;
    static constexpr int     kEast          = 1;
    static constexpr int     kSouth         = 2;
    static constexpr int     kWest          = 3;
    static constexpr int     kWall          = 1;

    //  A saved square: x and y in its block.
    struct Square
    {
        int  x     = 0;
        int  y     = 0;
        int  level = 0;
        int  block = 0;
    };

    //  A place on a level.
    struct Point
    {
        int  x = 0;
        int  y = 0;

        bool  operator== (const Point &) const = default;
    };

    //  What a square has. Stairs include ladders and ropes, and Special is
    //  every other entry in the table.
    enum class Feature : Byte { None, Stairs, Special };

    struct Level
    {
        std::array<Byte, kWallsBytes>                           walls    = {};
        std::array<Byte, kBlocks>                               xOrigins = {};
        std::array<Byte, kBlocks>                               yOrigins = {};
        std::array<Feature, kBlocks * kBlockSide * kBlockSide>  features = {};   // by block, x, and y
        std::array<bool, kBlocks * kBlockSide * kBlockSide>     dark     = {};   // the same
    };

    //  Blocks that touch, and the rectangle around them.
    struct Cluster
    {
        std::vector<int>  blocks;
        int               left   = 0;
        int               bottom = 0;
        int               width  = 0;
        int               height = 0;
    };

    static Square                ReadSquare   (int word);
    static int                   GetSide      (std::span<const Byte> sectors);
    static bool                  FindLevel    (std::span<const std::vector<Byte>> sides, int level, Level & outLevel);

    //  A saved square's place on its level, and the block at a place, or -1
    //  for rock.
    static Point                 GetPoint     (const Square & square, const Level & level);
    static int                   FindBlock    (const Level & level, Point point);

    //  A side of the square at a place.
    static int                   GetWall      (const Level & level, Point point, int side);

    //  What the square at a place has, None for rock.
    static Feature               GetFeature   (const Level & level, Point point);

    //  Whether the square at a place is dark, false for rock.
    static bool                  IsDark       (const Level & level, Point point);

    //  The level's blocks in groups, the one with the most blocks first.
    static std::vector<Cluster>  FindClusters (const Level & level);

    //  The maze sides beside a saved game's image, as sectors, with only the
    //  tracks of the blocks above decoded and the rest zeros. Each file is
    //  decoded once and then read from WizardrySideCache. AreSidesCached is
    //  whether FindSides has no file left to decode.
    static void                  FindSides      (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<std::vector<Byte>> & outSides);
    static bool                  AreSidesCached (IDiskFileIo & fileIo, const std::string & imagePath);

    //  A place as text, such as "3 east, 2 south", and with its level, such
    //  as "Level 2, 3 east, 2 south". A saved square with no level data has
    //  the level only.
    static std::wstring          GetOffsetText   (int east, int north);
    static std::wstring          GetPositionText (int level, int east, int north);
    static std::wstring          GetPositionText (const Square & square, const Level * level);

    //  Wizardry IV's levels, from 1, with the disk the saved game is on: how
    //  many there are, the side with a level, and a level's record, from the
    //  disk or one of the other sides. The count and the side are 0 when the
    //  table or the map can't be read.
    static int                   CountWizardry4Levels (std::span<const Byte> disk);
    static int                   FindWizardry4Side    (std::span<const Byte> disk, int level);
    static bool                  FindWizardry4Level   (std::span<const Byte> disk, std::span<const std::vector<Byte>> sides, int level, std::vector<Byte> & outRecord);

    //  The number Wizardry IV displays for a level.
    static int                   GetDisplayedLevel    (int level);

private:
    static bool                  ReadTable     (std::span<const Byte> disk, int & outCount, int & outFirstBlock);
    static bool                  IsLevelRecord (std::span<const Byte> record);
    static bool                  IsLevelSide   (std::span<const Byte> side, int level);
    static void                  ListBeside    (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<std::string> & outPaths);
    static bool                  LoadSide      (IDiskFileIo & fileIo, const std::string & path, std::vector<Byte> & outSectors);
    static int                   ReadWall      (const Level & level, int block, Point inBlock, bool north);
    static void                  ReadFeatures  (std::span<const Byte> side, Level & ioLevel);
    static void                  ReadDarkness  (std::span<const Byte> side, Level & ioLevel);
    static void                  Darken        (int block, Point start, Level & ioLevel);
    static size_t                GetSquareAt   (int block, int x, int y);
    static bool                  AreBlocksNear (const Level & level, int first, int second);

    static constexpr int         kWallBits     = 2;
    static constexpr uint64_t    kMaxSideBytes = 1024 * 1024;

    //  The levels Wizardry IV numbers -1 and -2.
    static constexpr int         kFirstAbove   = 13;
    static constexpr int         kLastAbove    = 14;

    //  Each 5.25-inch track has eight blocks. Wizardry IV's levels are in
    //  blocks 238 to 263 of their sides.
    static constexpr int         kTrackBlocks  = 8;
    static constexpr int         kSideTracks[] = { kSideBlock / kTrackBlocks, kWallsBlock / kTrackBlocks, kOriginsBlock / kTrackBlocks, 29, 30, 31, 32 };
};
