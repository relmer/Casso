#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LeavePassTally
//
//  The tracks the Apple reported in the final format pass, and the pass's
//  outcome. The drive test page and the full suite's last step both
//  get the outcome from here.
//
////////////////////////////////////////////////////////////////////////////////

class LeavePassTally
{
public:
    using TrackResults = std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>;

    void                 AddTrack   (int track, const TrackResults & results);
    VerifyFormatOutcome  GetOutcome () const;

private:
    std::bitset<TrackVerifyTest::kTrackCount>  m_reported;
    bool                                       m_hasFailure = false;
};
