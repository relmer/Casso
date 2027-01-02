#pragma once

#include "Pch.h"

class StateReader;
class StateWriter;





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
    //  The Apple's cycle count at each access, and its clock rate. Time
    //  continues from the last time returned. stateCycles is the Apple's
    //  cycle count as a saved state has it, which the saved stamps are
    //  measured from, or null to measure them from zero.
    void      SetSource (const uint64_t * cycles, uint32_t clockHz, const uint64_t * stateCycles = nullptr);

    //  Moves the count with no cycle counter.
    void      Advance   (uint64_t cycles) { m_counted += cycles; }

    //  Starts a new epoch at the last time returned.
    void      Restart   ();

    uint64_t  GetNowNs  ();
    uint64_t  GetLastNs () const { return m_lastNs; }    // the last time GetNowNs returned
    uint32_t  GetHz     () const { return m_hz; }

    //  The epoch and the last stamps, written into and read from the
    //  device's state section. The last stamps are saved as distances from
    //  the Apple's cycle count and from the time at that count, so a clock
    //  read while its device is idle saves the same bytes each frame.
    void      SaveState (StateWriter & writer) const;
    void      LoadState (StateReader & reader);

private:
    uint64_t  GetCycles      () const { return (m_cycles != nullptr) ? *m_cycles : m_counted; }
    uint64_t  GetStateCycles () const { return (m_stateCycles != nullptr) ? *m_stateCycles : 0; }
    uint64_t  GetTimeAt      (uint64_t cycles) const;

    const uint64_t  * m_cycles      = nullptr;
    const uint64_t  * m_stateCycles = nullptr;
    uint32_t          m_hz          = 0;
    uint64_t          m_counted     = 0;
    uint64_t          m_epochCycles = 0;
    uint64_t          m_epochNs     = 0;
    uint64_t          m_lastNs      = 0;
    uint64_t          m_lastCycles  = 0;
};
