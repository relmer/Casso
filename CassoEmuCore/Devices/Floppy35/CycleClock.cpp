#include "Pch.h"

#include "Devices/Floppy35/CycleClock.h"




static constexpr uint64_t  s_kNsPerSec = 1'000'000'000;





////////////////////////////////////////////////////////////////////////////////
//
//  SetSource
//
////////////////////////////////////////////////////////////////////////////////

void CycleClock::SetSource (const uint64_t * cycles, uint32_t clockHz)
{
    m_cycles = cycles;
    m_hz     = clockHz;

    Restart();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Restart
//
////////////////////////////////////////////////////////////////////////////////

void CycleClock::Restart()
{
    m_epochNs     = m_lastNs;
    m_epochCycles = GetCycles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNowNs
//
//  The Apple's time in nanoseconds, never moving back across a reset of the
//  Apple's cycle count. A power cycle zeroes the count, so a count below the
//  last one seen starts a new epoch at the last time returned. Measured from
//  the old epoch, the time wouldn't advance until the count was back where
//  it was.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CycleClock::GetNowNs()
{
    uint64_t  cycles  = GetCycles();
    uint64_t  elapsed = 0;



    if (cycles < m_lastCycles || cycles < m_epochCycles)
    {
        m_epochCycles = cycles;
        m_epochNs     = m_lastNs;
    }

    m_lastCycles = cycles;
    elapsed      = cycles - m_epochCycles;

    if (m_hz != 0)
    {
        m_lastNs = std::max (m_lastNs, m_epochNs + elapsed / m_hz * s_kNsPerSec + elapsed % m_hz * s_kNsPerSec / m_hz);
    }

    return m_lastNs;
}
