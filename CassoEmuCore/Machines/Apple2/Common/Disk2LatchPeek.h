#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/Disk2NibbleEngine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2LatchPeek
//
//  The data latch a read would return, from a copy of the drive run on from
//  the last access, so a peek moves nothing. The copy is stored for the next
//  peek, so a peek runs only the cycles since the one before it: the drive
//  as the copy was taken, the copy as run on, the drive and access it was
//  taken at, and how far it has been run on. The debugger peeks every frame,
//  and running a copy from the last access each time cost more with every
//  frame after the guest stopped reading the disk. Each drive has a copy,
//  since a peek at $C0EA or $C0EB is for that drive, and a sweep of the
//  card's switches peeks both every frame.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2LatchPeek
{
public:
    Byte      Peek         (const Disk2NibbleEngine & engine, int drive, uint64_t sync, uint64_t delta);
    uint64_t  GetCyclesRun () const { return m_cyclesRun; }

private:
    struct Copy
    {
        Disk2NibbleEngine  base;
        Disk2NibbleEngine  engine;
        bool               isTaken = false;
        uint64_t           sync    = 0;
        uint64_t           delta   = 0;
    };

    std::array<Copy, 2>  m_copies;
    uint64_t             m_cyclesRun = 0;     // cycles the copies have run, for tests
};
