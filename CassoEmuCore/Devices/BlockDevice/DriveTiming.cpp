#include "Pch.h"

#include "Devices/BlockDevice/DriveTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetMechanics
//
////////////////////////////////////////////////////////////////////////////////

void DriveTiming::SetMechanics (const DriveMechanics & mechanics, uint32_t clockHz)
{
    constexpr uint64_t  kSecondsPerMinute = 60;



    m_mechanics        = mechanics;
    m_clockHz          = clockHz;
    m_revolutionCycles = mechanics.rpm == 0 ? 0 : (uint64_t) clockHz * kSecondsPerMinute / mechanics.rpm;
    m_cylinder         = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAccessCycles
//
//  The platters' angle is the cycle count modulo a revolution, so a sector's
//  wait depends on where the platter is when the head arrives.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DriveTiming::GetAccessCycles (uint64_t now, uint32_t sector, uint32_t count)
{
    uint32_t  perTrack     = std::max (m_mechanics.sectorsPerTrack, 1u);
    uint32_t  heads        = std::max (m_mechanics.heads, 1u);
    uint64_t  sectorCycles = m_revolutionCycles / perTrack;
    uint64_t  at           = now + ToCycles (m_mechanics.overheadMs);
    uint32_t  i            = 0;



    if (m_revolutionCycles == 0)
    {
        return 0;
    }

    for (i = 0; i < std::max (count, 1u); i++)
    {
        uint32_t  current  = sector + i;
        uint32_t  cylinder = current / perTrack / heads;
        uint64_t  start    = (uint64_t) GetSlot (current % perTrack) * sectorCycles;
        uint64_t  angle    = 0;

        at         += GetMoveCycles (cylinder);
        m_cylinder  = cylinder;
        angle       = at % m_revolutionCycles;
        at         += (start + m_revolutionCycles - angle) % m_revolutionCycles + sectorCycles;
    }

    return at - now;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSeekCycles
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DriveTiming::GetSeekCycles (uint32_t sector)
{
    uint32_t  perTrack = std::max (m_mechanics.sectorsPerTrack, 1u);
    uint32_t  heads    = std::max (m_mechanics.heads, 1u);
    uint32_t  cylinder = sector / perTrack / heads;
    uint64_t  cycles   = ToCycles (m_mechanics.overheadMs) + GetMoveCycles (cylinder);



    m_cylinder = cylinder;
    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToCycles
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DriveTiming::ToCycles (double ms) const
{
    constexpr double  kMsPerSecond = 1000.0;



    return (uint64_t) (ms * m_clockHz / kMsPerSecond);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMoveCycles
//
//  0 on the same cylinder; otherwise the track-to-track time, plus a time
//  that grows with the square root of the distance past one cylinder, equal
//  to the average seek a third of the way across, and the settle time.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DriveTiming::GetMoveCycles (uint32_t cylinder) const
{
    uint32_t  distance = cylinder > m_cylinder ? cylinder - m_cylinder : m_cylinder - cylinder;
    double    third    = std::max ((double) m_mechanics.cylinders / 3.0 - 1.0, 1.0);
    double    ms       = 0;



    if (distance == 0)
    {
        return 0;
    }

    ms = m_mechanics.trackToTrackMs +
         (m_mechanics.averageSeekMs - m_mechanics.trackToTrackMs) * std::sqrt ((double) (distance - 1) / third) +
         m_mechanics.settleMs;

    return ToCycles (ms);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlot
//
//  The position on the track of a sector, with the format's interleave: a
//  sector is `interleave` slots past the one before, moved one slot on each
//  time the count wraps past the track, so every slot is used.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTiming::GetSlot (uint32_t sectorInTrack) const
{
    uint32_t  perTrack = std::max (m_mechanics.sectorsPerTrack, 1u);
    uint32_t  step     = sectorInTrack * std::max (m_mechanics.interleave, 1u);



    return (step + step / perTrack) % perTrack;
}
