#pragma once

#include "Pch.h"

#include "FileTypes/WizardryMaze.h"
#include "FileTypes/WizardryScenario.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "WizardryScenarioBuilder.h"
#include "WizardryVolumeBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMazeBuilder
//
//  A synthetic Wizardry V disk side, in DOS order as the decoder gets it,
//  with the block origins of the game's level 1 and every side open.
//
//  For Wizardry IV, side A with the table of 14 levels and the map: levels 1
//  and 13 on side D, 2 to 6 on C, 7 to 11 on B, and 12 and 14 on no side. A
//  level has walls around its edge, a door on the east side of (9, 5), and
//  stairs at (1, 0).
//
////////////////////////////////////////////////////////////////////////////////

class WizardryMazeBuilder
{
public:
    static constexpr size_t                                   kDiskBytes = 143360;
    static constexpr std::array<Byte, WizardryMaze::kBlocks>  kXOrigins  = { 128, 136, 144, 144, 128, 136, 144, 152, 128, 136, 144, 152, 128, 136, 144, 20 };
    static constexpr std::array<Byte, WizardryMaze::kBlocks>  kYOrigins  = { 128, 128, 128, 120, 136, 136, 136, 136, 144, 144, 144, 144, 152, 152, 152, 20 };


    static void Put (std::vector<Byte> & sectors, int block, size_t at, Byte value)
    {
        sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), block, at)] = value;
    }


    //  The side with a level, from 1, and the first byte of its walls.
    static std::vector<Byte> MakeSide (int level, Byte firstWall = 0)
    {
        std::vector<Byte>  sectors (kDiskBytes, 0);



        Put (sectors, WizardryMaze::kSideBlock,  WizardryMaze::kSideAt, (Byte) (level + 1));
        Put (sectors, WizardryMaze::kWallsBlock, 0,                     firstWall);

        for (size_t i = 0; i < WizardryMaze::kBlocks; i++)
        {
            Put (sectors, WizardryMaze::kOriginsBlock, WizardryMaze::kXOriginsAt + i, kXOrigins[i]);
            Put (sectors, WizardryMaze::kOriginsBlock, WizardryMaze::kYOriginsAt + i, kYOrigins[i]);
        }

        return sectors;
    }


    //  An entry in a side's table of special squares: a type, a square, and
    //  the word that depends on the type.
    static void PutSpecial (std::vector<Byte> & sectors, int entry, int type, int block, int x, int y, int way)
    {
        PutPacked (sectors, WizardryMaze::kTypesAt,      entry, 4,  type);
        PutPacked (sectors, WizardryMaze::kSpecialYsAt,  entry, 3,  y);
        PutPacked (sectors, WizardryMaze::kSpecialXsAt,  entry, 3,  x);
        PutPacked (sectors, WizardryMaze::kSpecialsInAt, entry, 4,  block);
        PutPacked (sectors, WizardryMaze::kWaysAt,       entry, 16, way);
    }


    //  One of the five squares of a block that darkness spreads from.
    static void PutDark (std::vector<Byte> & sectors, int block, int place, int x, int y)
    {
        PutBits (sectors, WizardryMaze::kDarkXsAt + 2 * (size_t) block, x << (3 * place));
        PutBits (sectors, WizardryMaze::kDarkYsAt + 2 * (size_t) block, y << (3 * place));
    }


    //  The bits of a word in the block of the origins.
    static void PutBits (std::vector<Byte> & sectors, size_t at, int bits)
    {
        for (size_t i = 0; i < 2; i++)
        {
            sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), WizardryMaze::kOriginsBlock, at + i)] |= (Byte) (bits >> (8 * i));
        }
    }


    //  A square's east or north side, open before the call.
    static void PutWall (std::vector<Byte> & sectors, int block, int x, int y, bool isNorth)
    {
        size_t  at = (isNorth ? WizardryMaze::kNorthAt : 0) + 2 * (size_t) (block * WizardryMaze::kBlockSide + x) + (size_t) (y / 4);



        sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), WizardryMaze::kWallsBlock, at)] |= (Byte) (WizardryMaze::kWall << (2 * (y % 4)));
    }


    static void PutPacked (std::vector<Byte> & sectors, size_t table, int entry, int bits, int value)
    {
        int     perWord = 16 / bits;
        size_t  at      = table + 2 * (size_t) (entry / perWord);
        int     shifted = value << (bits * (entry % perWord));



        for (size_t i = 0; i < 2; i++)
        {
            sectors[ProDosSkeleton::GetBlockByteOffset (sectors.size(), WizardryMaze::kSpecialsBlock, at + i)] |= (Byte) (shifted >> (8 * i));
        }
    }


    static WizardryMaze::Level MakeLevel()
    {
        WizardryMaze::Level  level;



        level.xOrigins = kXOrigins;
        level.yOrigins = kYOrigins;

        return level;
    }


    //  Extra files go after the two here.
    static std::vector<Byte> MakeWizardry4Disk()
    {
        using Volume = WizardryVolumeBuilder;

        static constexpr int  s_kReloc[] =
        {
            2,
            1, 2,   0, 0, 61,   413, 218, 1,
            2, 1,   524, 254, 10,
            3, 1,   514, 252, 10,
            4, 2,   512, 247, 2,   536, 249, 2,
            0
        };

        std::vector<Byte>  disk (kDiskBytes, 0);



        Volume::PutWord (disk, 1, 510, 1);
        Volume::PutWord (disk, Volume::kDirectory, 14, 2048);
        Volume::PutWord (disk, Volume::kDirectory, 16, 2);
        Volume::PutFile (disk, 1, "SYSTEM.RELOC",  Volume::kReloc, Volume::kReloc + 4);
        Volume::PutFile (disk, 2, "SCENARIO.DATA", 413, 557);

        for (size_t i = 0; i < std::size (s_kReloc); i++)
        {
            Volume::PutWord (disk, Volume::kReloc, 2 * i, s_kReloc[i]);
        }

        Volume::PutWord (disk, 218, WizardryMaze::kLevelCountAt, 14);
        Volume::PutWord (disk, 218, WizardryMaze::kLevelBytesAt, (int) WizardryMaze::kWizardry4Bytes);
        Volume::PutWord (disk, 218, WizardryMaze::kFirstLevelAt, 99);

        return disk;
    }


    static std::vector<Byte> MakeWizardry4Level()
    {
        using Scenario = WizardryScenarioBuilder;

        std::vector<Byte>  record (WizardryMaze::kWizardry4Bytes, 0);



        for (int i = 0; i < WizardryScenario::kMazeSide; i++)
        {
            Scenario::PutPacked (record, 0,   6, 2, 0,  i,  1);
            Scenario::PutPacked (record, 240, 6, 2, 19, i,  1);
            Scenario::PutPacked (record, 120, 6, 2, i,  0,  1);
            Scenario::PutPacked (record, 360, 6, 2, i,  19, 1);
        }

        Scenario::PutPacked (record, 240, 6,  2, 9, 5, 2);
        Scenario::PutPacked (record, 560, 10, 4, 1, 0, 1);
        Scenario::PutPacked (record, 760, 0,  4, 0, 1, 1);

        return record;
    }


    //  A side of Wizardry IV, 2 for B, with one level's record at a block.
    static std::vector<Byte> MakeWizardry4Side (int side, int block, const std::vector<Byte> & record)
    {
        std::vector<Byte>  sectors (kDiskBytes, 0);



        Put (sectors, WizardryMaze::kSideBlock, WizardryMaze::kSideAt, (Byte) side);

        for (size_t i = 0; i < record.size(); i++)
        {
            WizardryVolumeBuilder::PutByte (sectors, block, i, record[i]);
        }

        return sectors;
    }


    //  The same, with other data in the blocks where a side of Wizardry V has
    //  its level and special squares.
    static std::vector<Byte> MakeWizardry4SideWithData (int side, int block, const std::vector<Byte> & record)
    {
        static constexpr int   kDataBlocks = 4;
        static constexpr Byte  kData       = 0xAA;

        std::vector<Byte>  sectors = MakeWizardry4Side (side, block, record);



        for (size_t i = 0; i < kDataBlocks * WizardryMaze::kWallsBytes; i++)
        {
            WizardryVolumeBuilder::PutByte (sectors, WizardryMaze::kWallsBlock, i, kData);
        }

        return sectors;
    }
};
