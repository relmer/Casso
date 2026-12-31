#include "Pch.h"

#include "Machines/Apple2/Common/PaddleTimers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::Strobe
//
//  The position is read here, so moving the paddle has no effect on a timer
//  that is running.
//
////////////////////////////////////////////////////////////////////////////////

void PaddleTimers::Strobe (int axis, Byte position, uint64_t cycle)
{
    if (!IsRunning (axis, cycle))
    {
        m_endCycle[axis] = cycle + position * s_knCyclesPerUnit;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::IsRunning
//
//  An end further off than the longest timer means the cycle count went back
//  since the strobe, and the timer counts as run out. Otherwise a paddle read
//  could wait on it for a very long time.
//
////////////////////////////////////////////////////////////////////////////////

bool PaddleTimers::IsRunning (int axis, uint64_t cycle) const
{
    uint64_t  end = m_endCycle[axis];



    return cycle < end && end - cycle <= s_knMaxCycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::Reset
//
////////////////////////////////////////////////////////////////////////////////

void PaddleTimers::Reset()
{
    for (uint64_t & end : m_endCycle)
    {
        end = 0;
    }
}
