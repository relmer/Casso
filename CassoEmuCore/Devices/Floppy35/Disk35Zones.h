#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk35Zones
//
//  Where a block of a 400K or 800K disk is: its track and side, the first
//  block of that track, and the last block of that side and of that track.
//  A run of blocks read in one request ends on a track when the track has
//  as many blocks as the run or fewer, and on a side otherwise, so no run
//  waits a turn for a sector of the next.
//
////////////////////////////////////////////////////////////////////////////////

struct Disk35Place
{
    int       track        = 0;
    int       side         = 0;
    uint32_t  firstOfTrack = 0;
    uint32_t  lastOfSide   = 0;
    uint32_t  lastOfTrack  = 0;
};



class Disk35Zones
{
public:
    static constexpr uint32_t  kMaxRun = 20;

    //  The place of block, on a disk of blocks blocks, 800 for one side and
    //  1,600 for two. False for a block past the disk or a size that isn't
    //  400K or 800K.
    static bool  TryGetPlace (uint32_t block, uint32_t blocks, Disk35Place & outPlace);

    //  The last block of the run that starts at first, at most maxRun blocks.
    //  A size that isn't 400K or 800K has runs of maxRun blocks.
    static uint32_t  GetRunEnd (uint32_t first, uint32_t blocks, uint32_t maxRun = kMaxRun);
};
