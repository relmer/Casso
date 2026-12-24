#include "Pch.h"

#include "Machines/Apple2/Common/DriveFaultModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetReadFault
//
//  Flips about `fraction` of the bits read on quarter tracks
//  firstQuarterTrack through lastQuarterTrack. A fraction of 0 turns the
//  fault off.
//
////////////////////////////////////////////////////////////////////////////////

void DriveFaultModel::SetReadFault (
    int     firstQuarterTrack,
    int     lastQuarterTrack,
    double  fraction)
{
    constexpr double  kRandomRange = 4294967296.0;
    double            clamped      = std::clamp (fraction, 0.0, 1.0);



    m_readFaultFirst = firstQuarterTrack;
    m_readFaultLast  = lastQuarterTrack;
    m_flipThreshold  = static_cast<uint64_t> (llround (clamped * kRandomRange));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSeed
//
//  Seeds the generator for the read fault and the bad spots' noise. A
//  xorshift generator seeded with 0 returns only 0, so 0 selects the
//  default seed.
//
////////////////////////////////////////////////////////////////////////////////

void DriveFaultModel::SetSeed (uint32_t seed)
{
    m_randomState = (seed != 0) ? seed : kDefaultSeed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReadLagCells
//
//  A drive at R RPM takes 300 / R of the nominal time for a revolution. A
//  lag of N cells adds one clock to every Nth eight-clock cell, a factor of
//  1 + 1 / 8N, so N = R / (8 (300 - R)) for a slow drive. A fast drive drops
//  a clock instead, for N = R / (8 (R - 300)), returned negative. 0 is
//  nominal speed. The count is rounded, so a large offset is approximate.
//
////////////////////////////////////////////////////////////////////////////////

int DriveFaultModel::GetReadLagCells() const
{
    constexpr double  kClocksPerCell = 8.0;
    double            difference     = m_speedRpm - kNominalRpm;
    double            cells          = 0;



    if (!HasSpeedOffset())
    {
        return 0;
    }

    cells = m_speedRpm / (kClocksPerCell * std::fabs (difference));
    cells = std::max (cells, 1.0);

    return (difference < 0) ? static_cast<int> (llround (cells)) : -static_cast<int> (llround (cells));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCellNs
//
//  The length of a read cell at the drive's speed, for an IWM.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveFaultModel::GetCellNs (uint32_t nominalCellNs) const
{
    if (!HasSpeedOffset())
    {
        return nominalCellNs;
    }

    return static_cast<uint32_t> (llround (static_cast<double> (nominalCellNs) * kNominalRpm / m_speedRpm));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdvanceHead
//
//  The step history after the stepper moves from one quarter track to
//  another. Backlash is kBacklashSteps quarter steps of slack: after a change
//  of direction the stepper's first half track doesn't move the head, and
//  every later position in that direction is half a track behind. So a
//  position reached going down is always half a track above the same position
//  reached going up. Arriving at the short-step position, the head
//  stops one quarter step short of it.
//
////////////////////////////////////////////////////////////////////////////////

FaultHeadState DriveFaultModel::AdvanceHead (
    const FaultHeadState  & state,
    int                     fromQuarterTrack,
    int                     toQuarterTrack) const
{
    FaultHeadState  next      = state;
    int             direction = 0;



    if (toQuarterTrack == fromQuarterTrack)
    {
        return next;
    }

    direction = (toQuarterTrack > fromQuarterTrack) ? 1 : -1;

    if (m_isBacklashOn)
    {
        next.backlashOffset = std::clamp (state.backlashOffset - (toQuarterTrack - fromQuarterTrack), 0, kBacklashSteps);
    }

    next.shortStepOffset = (m_shortStepQt >= 0 && toQuarterTrack == m_shortStepQt) ? -direction : 0;

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetEffectiveQuarterTrack
//
//  Where the head is: the stepper position moved by the head offset and by
//  the step history, within the quarter tracks a disk has.
//
////////////////////////////////////////////////////////////////////////////////

int DriveFaultModel::GetEffectiveQuarterTrack (
    int                     stepperQuarterTrack,
    const FaultHeadState  & state) const
{
    int  position = stepperQuarterTrack + m_headOffset + state.backlashOffset + state.shortStepOffset;



    return std::clamp (position, 0, kLastQuarterTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReadTracks
//
//  The quarter tracks the head reads at a position. Without half tracks the
//  head reads the position itself. With them, a head a quarter step from a
//  whole track reads that track, and a head halfway between two whole
//  tracks reads the lower one, with the higher one as outSplitTrack for the
//  engine to alternate with each revolution. A sector image has data only
//  at whole tracks; with this, a head off center changes what is read
//  halfway between two of them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveFaultModel::GetReadTracks (
    int    headQuarterTrack,
    int  & outTrack,
    int  & outSplitTrack) const
{
    constexpr int  kPerTrack = 4;
    constexpr int  kHalfway  = 2;
    int            whole     = headQuarterTrack - headQuarterTrack % kPerTrack;
    int            offset    = headQuarterTrack % kPerTrack;



    outTrack      = headQuarterTrack;
    outSplitTrack = -1;

    if (!m_isHalfTrackOn)
    {
        return;
    }

    if (offset < kHalfway)
    {
        outTrack = whole;
    }
    else if (offset > kHalfway)
    {
        outTrack = std::min (whole + kPerTrack, kLastQuarterTrack);
    }
    else
    {
        outTrack      = whole;
        outSplitTrack = std::min (whole + kPerTrack, kLastQuarterTrack);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsInBadSpot
//
////////////////////////////////////////////////////////////////////////////////

bool DriveFaultModel::IsInBadSpot (int quarterTrack, size_t bitPos) const
{
    for (const DriveBadSpot & spot : m_badSpots)
    {
        if (spot.quarterTrack == quarterTrack && bitPos >= spot.startBit && bitPos - spot.startBit < spot.bitCount)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FilterReadBit
//
//  The bit read from the track after the faults: noise in a bad spot, and
//  on the read fault's quarter tracks, the bit flipped about the chosen
//  fraction of the time.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t DriveFaultModel::FilterReadBit (int quarterTrack, size_t bitPos, uint8_t bit)
{
    bool  isInRange = quarterTrack >= m_readFaultFirst && quarterTrack <= m_readFaultLast;



    if (IsInBadSpot (quarterTrack, bitPos))
    {
        return static_cast<uint8_t> (GetNextRandom() & 1);
    }

    if (m_flipThreshold > 0 && isInRange && GetNextRandom() < m_flipThreshold)
    {
        return static_cast<uint8_t> (bit ^ 1);
    }

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNextRandom
//
//  Steps a xorshift generator, so a given seed reads the same faults on
//  every run.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveFaultModel::GetNextRandom()
{
    constexpr int  kShiftA = 13;
    constexpr int  kShiftB = 17;
    constexpr int  kShiftC = 5;



    m_randomState ^= m_randomState << kShiftA;
    m_randomState ^= m_randomState >> kShiftB;
    m_randomState ^= m_randomState << kShiftC;

    return m_randomState;
}





