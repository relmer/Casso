#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTrack
//
//  One CMDDTTRACK of a verify run: the pass, the track, and its results.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifyTrack
{
    int                                                          pass    = 0;
    int                                                          track   = 0;
    std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results = {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed
//
//  A drive test's speed readings or verified tracks, and its end, added on
//  the link's thread and taken on the window's. Each is taken once.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedFeed
{
public:
    void  AddReading (int64_t timeMs, double rpm);
    void  AddTrack   (const VerifyTrack & track);
    void  Finish     (HRESULT hr, const CassoLinkStatus & status);

    //  The readings added since the last take, oldest first.
    std::vector<SpeedReading>  TakeReadings ();
    std::vector<VerifyTrack>   TakeTracks   ();

    //  True once, after Finish and once the readings and tracks are taken, with its result and Status.
    bool  TryTakeEnd (HRESULT & outHr, CassoLinkStatus & outStatus);

private:
    mutable std::mutex         m_lock;
    std::vector<SpeedReading>  m_readings;
    std::vector<VerifyTrack>   m_tracks;
    CassoLinkStatus            m_status;
    HRESULT                    m_hr         = S_OK;
    bool                       m_isFinished = false;
};
