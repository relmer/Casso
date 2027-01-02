#pragma once

#include "Pch.h"

struct CassoLinkBlockDevice;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOrderTuner
//
//  The order the block module reads or writes a run's blocks in on a 400K or
//  800K disk. After a block's data has passed the head, the firmware takes
//  about the time of five sectors before it is ready for another, so the next
//  block in the order is the first one at least a step of sectors farther
//  round the track. The best step depends on the machine and the drive. For
//  each unit's reads, and for its writes, each of kSteps is used for one run
//  of kMinTrialBlocks or more, and later runs use the fastest, by the average
//  of its times so far. A sector takes about the same time on every track, so
//  one step is used for the whole disk. The unit's first run isn't timed, as
//  the drive's motor starts in it.
//
//  A run that isn't on one track, a disk that isn't 400K or 800K, and a
//  module that doesn't collect a run have no order, and their blocks are
//  read or written as they are numbered.
//
////////////////////////////////////////////////////////////////////////////////

class BlockOrderTuner
{
public:
    static constexpr std::array<Byte, 7>  kSteps          = { 5, 4, 6, 3, 7, 2, 8 };   // the likeliest first
    static constexpr Byte                 kMinTrialBlocks = 8;
    static constexpr int                  kTrialRuns      = (int) kSteps.size() + 1;    // and the run that isn't timed

    enum class Direction { Read, Write };

    struct Order
    {
        Byte               step = 0;    // 0 for blocks in the order of their numbers
        std::vector<Byte>  blocks;      // each block's place in the run, from 0
    };

    //  The order for the run of count blocks from first.
    Order  GetOrder (const CassoLinkBlockDevice & device, uint32_t first, Byte count, Direction direction);

    //  The time the run took with the order of step, in microseconds.
    void   Record   (const CassoLinkBlockDevice & device, Byte count, Direction direction, Byte step, uint64_t runUs);

    //  The run's order at step, or none for a run that isn't on one track.
    static std::vector<Byte>  MakeOrder (uint32_t first, Byte count, uint32_t blocks, Byte step);

private:
    struct Unit
    {
        std::array<uint64_t, kSteps.size()>  usPerBlock = {};       // each step's average time, 0 until it is used
        Byte                                 chosen     = 0;        // the fastest, 0 until each step is used
        bool                                 isStarted  = false;    // a run was read or written
    };

    using Key = std::tuple<Byte, Byte, Direction>;   // the slot and the unit

    std::map<Key, Unit>  m_units;
};
