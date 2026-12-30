#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers
//
//  The game port's NE558: four one-shot timers, one per paddle, all started by
//  the $C070 strobe. Each runs for a time proportional to its paddle's
//  position, and bit 7 of the paddle's address is high while it runs.
//
//  A 558 one-shot can't be retriggered. A strobe starts only the timers that
//  have run out, so a paddle turned far around finishes on the schedule of the
//  first strobe while a short one starts again.
//
//  CPU thread only.
//
////////////////////////////////////////////////////////////////////////////////

class PaddleTimers
{
public:
    static constexpr int  s_knAxisCount = 4;

    // PREAD's poll loop adds one to its count every 11 CPU cycles, so a timer
    // that runs for position * 11 cycles counts up to the position.
    static constexpr uint64_t  s_knCyclesPerUnit = 11;

    void  Strobe    (int axis, Byte position, uint64_t cycle);
    bool  IsRunning (int axis, uint64_t cycle) const;
    void  Reset     ();

private:
    static constexpr uint64_t  s_knMaxCycles = 255 * s_knCyclesPerUnit;

    uint64_t  m_endCycle[s_knAxisCount] = {};
};
