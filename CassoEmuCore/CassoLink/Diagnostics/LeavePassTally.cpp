#include "Pch.h"

#include "CassoLink/Diagnostics/LeavePassTally.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LeavePassTally::AddTrack
//
//  A track out of range is dropped. A sector the Apple didn't test counts as
//  a failure, since the pass writes every sector.
//
////////////////////////////////////////////////////////////////////////////////

void LeavePassTally::AddTrack (int track, const TrackResults & results)
{
    if (track < 0 || track >= TrackVerifyTest::kTrackCount)
    {
        return;
    }

    m_reported.set ((size_t) track);

    m_hasFailure = m_hasFailure || std::any_of (results.begin(), results.end(), [] (VerifyResult result) { return result != VerifyResult::Pass; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LeavePassTally::GetOutcome
//
//  NotRun with no track reported, Ready when every track was and each of its
//  sectors passed, and Failed otherwise.
//
////////////////////////////////////////////////////////////////////////////////

VerifyFormatOutcome LeavePassTally::GetOutcome() const
{
    return m_reported.none()                 ? VerifyFormatOutcome::NotRun
         : m_reported.all() && !m_hasFailure ? VerifyFormatOutcome::Ready
                                             : VerifyFormatOutcome::Failed;
}





