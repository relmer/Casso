#pragma once

#include "Pch.h"

#include "FileTypes/WizardryMaze.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMazeBuilder
//
//  A synthetic Wizardry V disk side, in DOS order as the decoder gets it,
//  with the block origins of the game's level 1 and every side open.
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


    static WizardryMaze::Level MakeLevel()
    {
        WizardryMaze::Level  level;



        level.xOrigins = kXOrigins;
        level.yOrigins = kYOrigins;

        return level;
    }
};
