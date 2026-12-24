#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FaultHeadState
//
//  The step history of one drive's head that the head faults depend on.
//  DriveFaultModel::AdvanceHead returns the next one.
//
////////////////////////////////////////////////////////////////////////////////

struct FaultHeadState
{
    int  backlashOffset  = 0;
    int  shortStepOffset = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBadSpot
//
//  A stretch of one quarter track, by bit index from the start of the
//  track's bit stream, that reads as noise and does not take writes.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveBadSpot
{
    int     quarterTrack = 0;
    size_t  startBit     = 0;
    size_t  bitCount     = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveFaultModel
//
//  Faults of a 5.25-inch drive, for tests of a drive test suite. A default
//  instance has no faults set.
//
////////////////////////////////////////////////////////////////////////////////

class DriveFaultModel
{
public:
    static constexpr double    kNominalRpm       = 300.0;
    static constexpr int       kLastQuarterTrack = 159;
    static constexpr int       kBacklashSteps    = 2;
    static constexpr uint32_t  kDefaultSeed      = 0x6D2B79F5u;

    void  SetSpeedRpm   (double rpm)                                   { m_speedRpm = rpm; }
    void  SetHeadOffset (int quarterSteps)                             { m_headOffset = quarterSteps; }
    void  SetShortStep  (int quarterTrack)                             { m_shortStepQt = quarterTrack; }
    void  SetBacklash   (bool isOn)                                    { m_isBacklashOn = isOn; }
    void  SetReadFault  (int firstQuarterTrack, int lastQuarterTrack, double fraction);
    void  AddBadSpot    (const DriveBadSpot & spot)                    { m_badSpots.push_back (spot); }
    void  SetSeed       (uint32_t seed);
    void  SetHalfTracks (bool isOn)                                    { m_isHalfTrackOn = isOn; }

    bool  HasSpeedOffset () const { return m_speedRpm > 0 && m_speedRpm != kNominalRpm; }
    bool  HasBitFaults   () const { return m_flipThreshold > 0 || !m_badSpots.empty(); }

    // The engine's read lag for the speed: cells between an extra sequencer
    // clock when slow, or the negative count between a dropped one when fast.
    int       GetReadLagCells () const;
    uint32_t  GetCellNs       (uint32_t nominalCellNs) const;

    // Head position from the stepper position and the step history.
    FaultHeadState  AdvanceHead              (const FaultHeadState & state, int fromQuarterTrack, int toQuarterTrack) const;
    int             GetEffectiveQuarterTrack (int stepperQuarterTrack, const FaultHeadState & state) const;

    // The quarter tracks a head reads. With half tracks on, a head reads the
    // nearer whole track, and halfway between two it reads each of them on
    // alternate revolutions: outSplitTrack is the second one, or -1.
    void  GetReadTracks (int headQuarterTrack, int & outTrack, int & outSplitTrack) const;

    // Bit faults, by the quarter track under the head and the bit index.
    bool     IsInBadSpot   (int quarterTrack, size_t bitPos) const;
    bool     IsWritable    (int quarterTrack, size_t bitPos) const { return !IsInBadSpot (quarterTrack, bitPos); }
    uint8_t  FilterReadBit (int quarterTrack, size_t bitPos, uint8_t bit);

private:
    uint32_t  GetNextRandom ();

    double                m_speedRpm       = 0;
    int                   m_headOffset     = 0;
    int                   m_shortStepQt    = -1;
    bool                  m_isBacklashOn   = false;
    bool                  m_isHalfTrackOn  = false;
    int                   m_readFaultFirst = 0;
    int                   m_readFaultLast  = -1;
    uint64_t              m_flipThreshold  = 0;
    vector<DriveBadSpot>  m_badSpots;
    uint32_t              m_randomState    = kDefaultSeed;
};
