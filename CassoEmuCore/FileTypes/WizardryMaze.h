#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMaze
//
//  The maze of Wizardry V, which is on the scenario disks B through I, one
//  level to a disk side, while the saved game is on disk A. The side number,
//  1 for A, is the word at the end of block 1.
//
//  A level is 16 blocks of 8 by 8 squares, x east and y north, each block at
//  its origin on the level. Blocks don't overlap, and some are far from the
//  rest. The level doesn't wrap: a square on a block's south or west edge
//  with no block beyond it has a wall there, and a point in no block is
//  rock.
//
//  Block 135 of the level's side has two tables of 256 bytes: each square's
//  east side, then its north side. A table is 128 words; square (x, y) of
//  block b is in word b * 8 + x, two bits at 2 * y: open, a wall, a door, or
//  a hidden door. Block 136 starts with the y origin of each block, a byte
//  each, then the x origins.
//
//  The game prints a position as its distance east and north of the castle
//  stairs, which are at (129, 129).
//
//  A character out in the maze has a square in the word at its record's
//  kLocationAt: x in the block in bits 0 to 2, y in the block in bits 3 to
//  5, the block in bits 6 to 9, and the level, 0 in town, in bits 10 to 13.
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
    static constexpr int     kSideBlock     = 1;
    static constexpr size_t  kSideAt        = 510;
    static constexpr size_t  kNorthAt       = 256;
    static constexpr size_t  kWallsBytes    = 512;
    static constexpr size_t  kYOriginsAt    = 0;
    static constexpr size_t  kXOriginsAt    = 16;
    static constexpr int     kFirstMazeSide = 2;
    static constexpr int     kLastMazeSide  = 9;
    static constexpr int     kLevels        = kLastMazeSide - kFirstMazeSide + 1;
    static constexpr size_t  kLocationAt    = 170;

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

    struct Level
    {
        std::array<Byte, kWallsBytes>  walls    = {};
        std::array<Byte, kBlocks>      xOrigins = {};
        std::array<Byte, kBlocks>      yOrigins = {};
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

private:
    static void                  ListBeside    (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<std::string> & outPaths);
    static bool                  LoadSide      (IDiskFileIo & fileIo, const std::string & path, std::vector<Byte> & outSectors);
    static int                   ReadWall      (const Level & level, int block, Point inBlock, bool north);
    static bool                  AreBlocksNear (const Level & level, int first, int second);

    static constexpr int         kWallBits     = 2;
    static constexpr uint64_t    kMaxSideBytes = 1024 * 1024;

    //  Each 5.25-inch track has eight blocks.
    static constexpr int         kTrackBlocks  = 8;
    static constexpr int         kSideTracks[] = { kSideBlock / kTrackBlocks, kWallsBlock / kTrackBlocks, kOriginsBlock / kTrackBlocks };
};
