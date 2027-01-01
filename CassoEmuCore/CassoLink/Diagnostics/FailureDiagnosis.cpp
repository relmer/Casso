#include "Pch.h"

#include "FailureDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis::Classify
//
////////////////////////////////////////////////////////////////////////////////

FailureDiagnosisResult FailureDiagnosis::Classify (const std::vector<PassResults> & passes, int midpointPass, bool hadEarlierFailures)
{
    FailureDiagnosisResult  result;
    bool                    hasMidpoint = midpointPass >= 1 && (size_t) midpointPass <= passes.size();
    size_t                  firstEnd    = hasMidpoint ? (size_t) midpointPass - 1 : passes.size();
    int                     spotTracks  = 0;
    int                     wanderWide  = 0;
    int                     wanderPlace = 0;
    int                     unsettled   = 0;
    bool                    isDrive     = false;



    for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
    {
        TrackPattern  first  = GetTrackPattern (passes, 0, firstEnd, track);
        TrackPattern  second = GetTrackPattern (passes, firstEnd, passes.size(), track);
        TrackCause    cause  = ClassifyTrack (first, second);



        spotTracks  += cause == TrackCause::Spot          ? 1 : 0;
        wanderWide  += cause == TrackCause::Wander        ? 1 : 0;
        wanderPlace += cause == TrackCause::WanderInPlace ? 1 : 0;
        unsettled   += cause == TrackCause::Unsettled     ? 1 : 0;

        for (int sector = 0; sector < kSectors && cause == TrackCause::Spot; sector++)
        {
            if (first[(size_t) sector] == Pattern::Always)
            {
                result.spots.push_back ({ track, sector });
            }
        }
    }

    isDrive = wanderWide > 0 || wanderPlace > 1;

    if (spotTracks + wanderWide + wanderPlace + unsettled == 0)
    {
        result.cause = hadEarlierFailures ? FailureCause::OffCenterDisk : FailureCause::None;
    }
    else if (isDrive && spotTracks == 0)
    {
        result.cause = FailureCause::Drive;
    }
    else if (spotTracks > 0 && wanderWide + wanderPlace + unsettled == 0)
    {
        result.cause = FailureCause::BadSpot;
    }
    else
    {
        result.cause = FailureCause::Undetermined;
    }

    if (result.cause != FailureCause::BadSpot)
    {
        result.spots.clear();
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis::IsCauseValid
//
////////////////////////////////////////////////////////////////////////////////

bool FailureDiagnosis::IsCauseValid (Byte value)
{
    return value <= (Byte) FailureCause::Undetermined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis::GetTrackPattern
//
//  Each sector's failures across passes firstPass to endPass - 1. A pass
//  with too few results, and a sector a pass did not test, are skipped.
//
////////////////////////////////////////////////////////////////////////////////

FailureDiagnosis::TrackPattern FailureDiagnosis::GetTrackPattern (const std::vector<PassResults> & passes, size_t firstPass, size_t endPass, int track)
{
    TrackPattern  pattern = {};



    for (int sector = 0; sector < kSectors; sector++)
    {
        size_t  at     = (size_t) (track * kSectors + sector);
        int     tested = 0;
        int     failed = 0;



        for (size_t pass = firstPass; pass < endPass; pass++)
        {
            bool  isTested = passes[pass].size() > at && passes[pass][at] != VerifyResult::NotTested;



            tested += isTested ? 1 : 0;
            failed += isTested && TrackVerifyTest::IsFailure (passes[pass][at]) ? 1 : 0;
        }

        pattern[(size_t) sector] = tested == 0      ? Pattern::NoData
                                 : failed == 0      ? Pattern::Clean
                                 : failed == tested ? Pattern::Always
                                 :                    Pattern::Sometimes;
    }

    return pattern;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis::ClassifyTrack
//
////////////////////////////////////////////////////////////////////////////////

FailureDiagnosis::TrackCause FailureDiagnosis::ClassifyTrack (const TrackPattern & first, const TrackPattern & second)
{
    TrackCause  cause       = TrackCause::None;
    int         firstCount  = (int) std::count (first.begin(),  first.end(),  Pattern::Always);
    int         secondCount = (int) std::count (second.begin(), second.end(), Pattern::Always);
    bool        isWandering = std::count (first.begin(),  first.end(),  Pattern::Sometimes) > 0
                           || std::count (second.begin(), second.end(), Pattern::Sometimes) > 0;
    bool        isSame      = true;
    bool        isBeside    = true;



    for (int sector = 0; sector < kSectors; sector++)
    {
        bool  isFirst  = first[(size_t) sector]  == Pattern::Always;
        bool  isSecond = second[(size_t) sector] == Pattern::Always;



        isSame   = isSame   && isFirst == isSecond;
        isBeside = isBeside && (!isFirst  || IsBesideAlways (second, sector));
        isBeside = isBeside && (!isSecond || IsBesideAlways (first,  sector));
    }

    if (isWandering)
    {
        cause = IsInOnePlace (first, second) ? TrackCause::WanderInPlace : TrackCause::Wander;
    }
    else if (firstCount == 0 && secondCount == 0)
    {
        cause = TrackCause::None;
    }
    else if (firstCount == 0 || secondCount == 0 || firstCount == kSectors || secondCount == kSectors || isSame)
    {
        cause = TrackCause::Unsettled;
    }
    else
    {
        cause = isBeside ? TrackCause::Spot : TrackCause::Unsettled;
    }

    return cause;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis::IsBesideAlways
//
//  True when `sector` or either sector next to it around the track fails
//  on every pass.
//
////////////////////////////////////////////////////////////////////////////////

bool FailureDiagnosis::IsBesideAlways (const TrackPattern & pattern, int sector)
{
    bool  isBeside = false;



    for (int offset = -1; offset <= 1; offset++)
    {
        isBeside = isBeside || pattern[(size_t) ((sector + offset + kSectors) % kSectors)] == Pattern::Always;
    }

    return isBeside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosis::IsInOnePlace
//
//  True when every sector with a failure in either half is within one run
//  of kWanderSpan sectors around the track.
//
////////////////////////////////////////////////////////////////////////////////

bool FailureDiagnosis::IsInOnePlace (const TrackPattern & first, const TrackPattern & second)
{
    bool  isInOnePlace = false;



    for (int start = 0; start < kSectors && !isInOnePlace; start++)
    {
        bool  isInside = true;



        for (int sector = 0; sector < kSectors; sector++)
        {
            bool  hasFailure = first[(size_t) sector]  == Pattern::Always || first[(size_t) sector]  == Pattern::Sometimes
                            || second[(size_t) sector] == Pattern::Always || second[(size_t) sector] == Pattern::Sometimes;
            bool  isInRun    = (sector - start + kSectors) % kSectors < kWanderSpan;



            isInside = isInside && (!hasFailure || isInRun);
        }

        isInOnePlace = isInside;
    }

    return isInOnePlace;
}
