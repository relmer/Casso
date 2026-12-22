#include "Pch.h"

#include "Machines/Apple2/Common/Disk2LatchPeek.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2LatchPeek::Peek
//
//  The latch `delta` cycles after the access at `sync`. The drive's copy is
//  taken again when the access it was taken at differs, when the drive has
//  moved in any way since (IsSameReadState), or when the peek is for an
//  earlier cycle than the copy has been run on to.
//
//  A copy taken long after the access moves its head on and runs only the
//  last cycles, so the first peek after a long idle is as cheap as a
//  later one. The latch depends only on the last few bytes under the head,
//  and the sequencer finds them again within those cycles.
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2LatchPeek::Peek (const Disk2NibbleEngine & engine, int drive, uint64_t sync, uint64_t delta)
{
    constexpr uint64_t  kSettleCycles = 8192;
    Copy              & copy          = m_copies[(size_t) drive & 1];
    bool                isSame        = copy.isTaken && copy.sync == sync && delta >= copy.delta && engine.IsSameReadState (copy.base);



    if (!isSame)
    {
        copy.base    = engine.MakePeekCopy();
        copy.engine  = copy.base;
        copy.isTaken = true;
        copy.sync    = sync;
        copy.delta   = (delta > kSettleCycles) ? copy.engine.SkipPeekCopy (delta - kSettleCycles) : 0;
    }

    m_cyclesRun += delta - copy.delta;
    copy.engine.AdvancePeekCopy (static_cast<uint32_t> (delta - copy.delta));
    copy.delta = delta;

    return copy.engine.PeekReadLatch();
}

