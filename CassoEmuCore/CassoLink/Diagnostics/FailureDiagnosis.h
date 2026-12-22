#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FailurePlace, FailureDiagnosisResult
//
//  A bad spot is listed by its track and its physical sector of the run's
//  first half. spots is empty for every cause but BadSpot.
//
////////////////////////////////////////////////////////////////////////////////

struct FailurePlace
{
    int  track  = 0;
    int  sector = 0;
};



struct FailureDiagnosisResult
{
    FailureCause               cause = FailureCause::None;
    std::vector<FailurePlace>  spots;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis
//
//  The cause of a format and verify's failures, from each pass's results.
//  The passes before the midpoint pass are the first half. The midpoint pass
//  formats each track half a sector later, so a place on the disk that fails
//  is under a neighboring sector in the second half.
//
//  On a track where the sectors that fail on every pass moved by one
//  sector, the failure follows the place, which is a bad spot. Where they
//  are the same in both halves, the place may be under both sectors, so the
//  track's cause is not settled. Neither is the cause of a track that fails
//  in one half only or in all 16 sectors.
//
//  A sector that fails on some passes of a half and passes on others
//  wanders. Failures that wander on two tracks or more, or across a track,
//  are the drive. Failures that wander within kWanderSpan sectors of one
//  track may be a marginal place on the disk, so their cause is not
//  settled. Tracks that disagree are undetermined.
//
//  A run with no failures on a disk whose last run in the same drive had
//  them is a disk that sat off center.
//
////////////////////////////////////////////////////////////////////////////////

class FailureDiagnosis
{
public:
    using PassResults = std::vector<VerifyResult>;

    //  `passes` is each pattern pass's results in pass order, kSectorCount
    //  each, by track and then sector. `midpointPass` is the first pass of
    //  the second half, counted from 1, or 0 for a run without one.
    static FailureDiagnosisResult  Classify (const std::vector<PassResults> & passes, int midpointPass, bool hadEarlierFailures);

    static bool  IsCauseValid (Byte value);

private:
    static constexpr int  kSectors    = TrackVerifyTest::kSectorsPerTrack;
    static constexpr int  kWanderSpan = 3;

    //  A sector's failures across the passes of one half.
    enum class Pattern : Byte
    {
        NoData,
        Clean,
        Sometimes,
        Always
    };

    using TrackPattern = std::array<Pattern, kSectors>;

    //  What one track's failures fit.
    enum class TrackCause : Byte
    {
        None,
        Spot,
        Wander,
        WanderInPlace,
        Unsettled
    };

    static TrackPattern  GetTrackPattern (const std::vector<PassResults> & passes, size_t firstPass, size_t endPass, int track);
    static TrackCause    ClassifyTrack   (const TrackPattern & first, const TrackPattern & second);
    static bool          IsBesideAlways  (const TrackPattern & pattern, int sector);
    static bool          IsInOnePlace    (const TrackPattern & first, const TrackPattern & second);
};
