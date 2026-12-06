#pragma once

#include "Pch.h"

struct CassoLinkBlockDevice;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStrideTuner
//
//  The stride of a block read's run on a 400K or 800K disk: the block module
//  reads a run's blocks in passes of every stride'th block, so the next one
//  it reads is one the disk brings round after the firmware's return. The
//  time between a block's data and the firmware's next read depends on the
//  machine: two sectors' time on a //c Plus, and less on a UniDisk. In each
//  zone of each unit, strides 1 to kMaxStride are each used for one of the
//  first runs of kMinTrialBlocks or more, timed from the request to the
//  first block's arrival, which is the run's read alone. The zone's later
//  runs use the fastest.
//
//  A run shorter than kMinTrialBlocks, a disk that isn't 400K or 800K, and a
//  module that sends each block as it reads it have a stride of 1.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStrideTuner
{
public:
    static constexpr Byte  kMaxStride      = 5;
    static constexpr Byte  kMinTrialBlocks = 8;

    //  The stride for the run of count blocks from first.
    Byte  GetStride (const CassoLinkBlockDevice & device, uint32_t first, Byte count);

    //  The time the run's read took, in microseconds, read at stride.
    void  Record    (const CassoLinkBlockDevice & device, uint32_t first, Byte count, Byte stride, uint64_t readUs);

private:
    struct Zone
    {
        std::array<uint64_t, kMaxStride + 1>  usPerBlock = {};   // each stride's time, 0 until it is used
        Byte                                  chosen     = 0;    // the fastest, 0 until each stride is used
    };

    using Key = std::tuple<Byte, Byte, int>;   // the slot, the unit and the zone

    static bool  TryGetKey (const CassoLinkBlockDevice & device, uint32_t first, Key & outKey);

    std::map<Key, Zone>  m_zones;
};
