#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Floppy35/CycleClock.h"




static constexpr uint64_t  s_kNsPerSec = 1'000'000'000;





////////////////////////////////////////////////////////////////////////////////
//
//  SetSource
//
////////////////////////////////////////////////////////////////////////////////

void CycleClock::SetSource (const uint64_t * cycles, uint32_t clockHz, const uint64_t * stateCycles)
{
    m_cycles      = cycles;
    m_stateCycles = stateCycles;
    m_hz          = clockHz;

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
    uint64_t  cycles = GetCycles();



    if (cycles < m_lastCycles || cycles < m_epochCycles)
    {
        m_epochCycles = cycles;
        m_epochNs     = m_lastNs;
    }

    m_lastCycles = cycles;
    m_lastNs     = std::max (m_lastNs, GetTimeAt (cycles));

    return m_lastNs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTimeAt
//
//  The Apple's time in nanoseconds at a cycle count in the current epoch.
//  With no clock rate, the time doesn't move past the epoch's start.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CycleClock::GetTimeAt (uint64_t cycles) const
{
    uint64_t  elapsed = cycles - m_epochCycles;



    if (m_hz == 0)
    {
        return m_epochNs;
    }

    return m_epochNs + elapsed / m_hz * s_kNsPerSec + elapsed % m_hz * s_kNsPerSec / m_hz;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

void CycleClock::SaveState (StateWriter & writer) const
{
    writer.WriteUInt64 (m_counted);
    writer.WriteUInt64 (m_epochCycles);
    writer.WriteUInt64 (m_epochNs);
    writer.WriteUInt64 (GetStateCycles() - m_lastCycles);
    writer.WriteUInt64 (m_lastNs - GetTimeAt (m_lastCycles));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

void CycleClock::LoadState (StateReader & reader)
{
    uint64_t  cyclesAgo   = 0;
    uint64_t  nsPastCount = 0;



    reader.ReadUInt64 (m_counted);
    reader.ReadUInt64 (m_epochCycles);
    reader.ReadUInt64 (m_epochNs);
    reader.ReadUInt64 (cyclesAgo);
    reader.ReadUInt64 (nsPastCount);

    m_lastCycles = GetStateCycles() - cyclesAgo;
    m_lastNs     = GetTimeAt (m_lastCycles) + nsPastCount;
}
