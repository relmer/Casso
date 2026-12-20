#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CycleClock
//
//  The Apple's time in nanoseconds, from its cycle count and clock rate,
//  rounded down. With no cycle counter, Advance moves the count, as a test
//  that ticks a device does.
//
////////////////////////////////////////////////////////////////////////////////

class CycleClock
{
public:
    //  The Apple's cycle count and clock rate. Time continues from the last
    //  time returned.
    void      SetSource (const uint64_t * cycles, uint32_t clockHz);

    //  Moves the count with no cycle counter.
    void      Advance   (uint64_t cycles) { m_counted += cycles; }

    //  Starts a new epoch at the last time returned.
    void      Restart   ();

    uint64_t  GetNowNs  ();
    uint32_t  GetHz     () const { return m_hz; }

private:
    uint64_t  GetCycles () const { return (m_cycles != nullptr) ? *m_cycles : m_counted; }

    const uint64_t  * m_cycles      = nullptr;
    uint32_t          m_hz          = 0;
    uint64_t          m_counted     = 0;
    uint64_t          m_epochCycles = 0;
    uint64_t          m_epochNs     = 0;
    uint64_t          m_lastNs      = 0;
    uint64_t          m_lastCycles  = 0;
};
