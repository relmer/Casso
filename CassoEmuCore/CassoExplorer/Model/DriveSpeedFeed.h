#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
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
//  A drive test's speed readings, verified tracks or scanned positions, and
//  its end, added on the link's thread and taken on the window's. Each is
//  taken once.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedFeed
{
public:
    void  AddReading (int64_t timeMs, double rpm);
    void  AddTrack   (const VerifyTrack & track);
    void  AddSamples (const std::vector<QuarterTrackSample> & samples);
    void  SetCapture (const TrackCaptureResult & capture);
    void  SetResults (const std::vector<Byte> & area);
    void  Finish     (HRESULT hr, const CassoLinkStatus & status);

    //  The capture's image, and the results area read after the run, moved
    //  out; an empty area when none was read.
    TrackCaptureResult  TakeCapture ();
    std::vector<Byte>   TakeResults ();

    //  The readings added since the last take, oldest first.
    std::vector<SpeedReading>        TakeReadings ();
    std::vector<VerifyTrack>         TakeTracks   ();
    std::vector<QuarterTrackSample>  TakeSamples  ();

    //  True once, after Finish and once the readings, tracks and samples are
    //  taken, with its result and Status.
    bool  TryTakeEnd (HRESULT & outHr, CassoLinkStatus & outStatus);

private:
    mutable std::mutex               m_lock;
    std::vector<SpeedReading>        m_readings;
    std::vector<VerifyTrack>         m_tracks;
    std::vector<QuarterTrackSample>  m_samples;
    TrackCaptureResult               m_capture;
    std::vector<Byte>                m_results;
    CassoLinkStatus                  m_status;
    HRESULT                          m_hr         = S_OK;
    bool                             m_isFinished = false;
};
