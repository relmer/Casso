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
//  One CMDDTTRACK of a verify run: the pass, the track, and its results. A
//  CMDDTPHASE has isPhase set, the track, and the phase, with no results.
//  isReread is set for a read of a track that the pass has read before, and
//  hasOtherTrack for a track whose reads passed an address field of another
//  track.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifyTrack
{
    int                                                          pass          = 0;
    int                                                          track         = 0;
    std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results       = {};
    bool                                                         isPhase       = false;
    int                                                          phase         = 0;
    bool                                                         isReread      = false;
    bool                                                         hasOtherTrack = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed
//
//  A drive test's speed readings, verified tracks, scanned positions or
//  stepper test replies, and its end, added on the link's thread and taken on the window's. Each is
//  taken once.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedFeed
{
public:
    void  AddReading (int64_t timeMs, double rpm);
    void  AddTrack   (const VerifyTrack & track);
    void  AddSamples (const std::vector<QuarterTrackSample> & samples);
    void  AddStep    (const std::vector<Byte> & payload);
    void  SetCapture (const TrackCaptureResult & capture);
    void  SetResults (const std::vector<Byte> & area);

    //  The ID of the run's disk, as 32 hex digits, or empty for none.
    void         SetDiskId (const std::string & diskId);
    std::string  GetDiskId () const;

    void  Finish     (HRESULT hr, const CassoLinkStatus & status);

    //  The capture's image, and the results area read after the run, moved
    //  out; an empty area when none was read.
    TrackCaptureResult  TakeCapture ();
    std::vector<Byte>   TakeResults ();

    //  The readings added since the last take, oldest first.
    std::vector<SpeedReading>        TakeReadings ();
    std::vector<VerifyTrack>         TakeTracks   ();
    std::vector<QuarterTrackSample>  TakeSamples  ();

    //  The stepper test's CMDSTSTEPR payloads added since the last take.
    std::vector<std::vector<Byte>>   TakeSteps    ();

    //  True once, after Finish and once the readings, tracks, samples and
    //  steps are taken, with its result and Status.
    bool  TryTakeEnd (HRESULT & outHr, CassoLinkStatus & outStatus);

private:
    mutable std::mutex               m_lock;
    std::vector<SpeedReading>        m_readings;
    std::vector<VerifyTrack>         m_tracks;
    std::vector<QuarterTrackSample>  m_samples;
    std::vector<std::vector<Byte>>   m_steps;
    TrackCaptureResult               m_capture;
    std::vector<Byte>                m_results;
    std::string                      m_diskId;
    CassoLinkStatus                  m_status;
    HRESULT                          m_hr         = S_OK;
    bool                             m_isFinished = false;
};
