#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"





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

    // The position a timer was last started at, and the cycles since then. A
    // cycle count from before the start is as long as a count can be, so the
    // timer has run out.
    Byte      GetPosition (int axis) const                  { return m_position[axis]; }
    uint64_t  GetElapsed  (int axis, uint64_t cycle) const  { return cycle >= m_startCycle[axis] ? cycle - m_startCycle[axis] : UINT64_MAX; }

    // The timers' part of a device's saved state.
    void  Save (StateWriter & writer) const;
    void  Load (StateReader & reader);

    bool  operator== (const PaddleTimers &) const = default;

private:
    uint64_t  m_startCycle[s_knAxisCount] = {};
    Byte      m_position[s_knAxisCount]   = {};
};
