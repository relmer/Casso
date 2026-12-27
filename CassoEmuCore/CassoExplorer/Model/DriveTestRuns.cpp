#include "Pch.h"

#include "CassoExplorer/Model/DriveTestRuns.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/LeavePassTally.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunSpeedTest
//
//  A reading's time is the PC's clock as it arrives. Each report posts a
//  message to the window, which refreshes the page.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunSpeedTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const ReportFn & report)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive };



    ShowOnApple (host, drive, kAppleLabel, "Spindle speed");

    hr = host.RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&feed, &report] (const CassoLinkPacket & packet)
    {
        HRESULT  hrReading = S_OK;
        double   rpm       = 0.0;



        if (packet.command != CassoLinkCodec::kDriveTestSpeedReading)
        {
            return;
        }

        hrReading = DriveSpeedTest::DecodeReading (packet.payload, rpm);

        if (SUCCEEDED (hrReading))
        {
            feed.AddReading ((int64_t) GetTickCount64(), rpm);
            report (0);
        }
    }, status);

    ReadResults (host, hr, feed);
    ReadDiskId  (host, hr, drive, feed);
    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunTimedSpeedTest
//
//  The readings are about a second apart, so the Apple's time is the sum of
//  the cycles each reading timed. The first reading at or past durationMs
//  sends a Cancel to the Apple, the way the page's Stop does, and the readings that
//  were sent before it ended are kept. A reading's time in the feed is the
//  Apple's time since the first reading, so a saved run has the same times
//  at any speed of the PC's clock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunTimedSpeedTest (CassoLinkHost & host, int drive, double durationMs, DriveSpeedFeed & feed, const ReportFn & report, TimedSpeed & outSpeed)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive };
    double           elapsedMs = 0.0;
    double           sumRpm    = 0.0;
    bool             isStopped = false;



    outSpeed = {};

    hr = host.RunDriveTest (CassoLinkCodec::kDriveTestSpeed, request, [&] (const CassoLinkPacket & packet)
    {
        HRESULT  hrReading  = S_OK;
        HRESULT  hrDuration = S_OK;
        HRESULT  hrCancel   = S_OK;
        double   rpm        = 0.0;
        double   readingMs  = 0.0;



        if (packet.command != CassoLinkCodec::kDriveTestSpeedReading)
        {
            return;
        }

        hrReading  = DriveSpeedTest::DecodeReading  (packet.payload, rpm);
        hrDuration = DriveSpeedTest::DecodeDuration (packet.payload, readingMs);

        if (FAILED (hrReading) || FAILED (hrDuration))
        {
            return;
        }

        elapsedMs += readingMs;
        sumRpm    += rpm;

        outSpeed.count++;

        feed.AddReading ((int64_t) elapsedMs, rpm);
        report (0);

        if (!isStopped && elapsedMs >= durationMs)
        {
            isStopped = true;

            hrCancel = host.Cancel();
            IGNORE_RETURN_VALUE (hrCancel, S_OK);
        }
    }, status);

    //  The Cancel the run sent to end the measurement is how it ends, not a
    //  stop by the user.
    hr = (isStopped && hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED)) ? S_OK : hr;

    outSpeed.meanRpm = (outSpeed.count > 0) ? sumRpm / (double) outSpeed.count : 0.0;

    ReadResults (host, hr, feed);
    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunVerifyTest
//
//  Each pass is a CMDDTVERIFY of every track, with the pass's number, so the
//  Apple writes a different pattern each pass and adds to its failure counts.
//  Every request has the run's disk ID, which the first pass's disk check
//  sets (TestDiskId) and the first pass writes to the disk; RunVerifyPass runs the first pass through the disk check and the
//  rest without one. After the last pass, a run that leaves the disk
//  formatted writes the empty volume as one more pass (RunLeavePass). The
//  results area is read before that pass, so it has the pattern passes'
//  results.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunVerifyTest (
    CassoLinkHost         & host,
    int                     drive,
    int                     passes,
    Byte                    pattern,
    const VerifyFindings  & leave,
    const KnownDisk       & lastDisk,
    DriveTestPrompt       & prompt,
    DriveSpeedFeed        & feed,
    const ReportFn        & report,
    const CanceledFn      & isCanceled)
{
    HRESULT     hr     = S_OK;
    TestDiskId  disk (lastDisk);
    VerifySpec  spec;
    Ending      ending;



    prompt.SetOnRequest ([&report] () { report (0); });

    spec.drive   = drive;
    spec.passes  = passes;
    spec.pattern = pattern;

    ShowOnApple (host, drive, kAppleLabel, "Format and verify");

    hr = RunVerifyPasses (host, spec, disk, prompt, feed, report, isCanceled, ending);

    ReadResults (host, hr, feed);

    if (!ending.isDone && leave.leaveFormat != VerifyLeaveFormat::None)
    {
        hr = RunLeavePass (host, drive, (std::max) (passes + 1, kFirstLaterPass), false, disk, leave, prompt, feed, report, ending);
    }

    prompt.SetOnRequest (nullptr);

    feed.SetDiskId (disk.GetText());
    feed.Finish (hr, ending.status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunVerifyPasses
//
//  A CMDDTVERIFY of the spec's tracks for each pass, in order, until the
//  last pass or a pass that ends the run (IsRunDone).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunVerifyPasses (
    CassoLinkHost     & host,
    const VerifySpec  & spec,
    TestDiskId        & disk,
    DriveTestPrompt   & prompt,
    DriveSpeedFeed    & feed,
    const ReportFn    & report,
    const CanceledFn  & isCanceled,
    Ending            & outEnding)
{
    HRESULT                                        hr       = S_OK;
    std::vector<Byte>                              request;
    std::function<void (const CassoLinkPacket &)>  onReply;
    bool                                           isDirect = false;



    outEnding = {};

    for (int pass = 1; pass <= spec.passes && !outEnding.isDone; pass++)
    {
        TrackVerifyTest::BuildRequest ((Byte) spec.drive, spec.firstTrack, spec.lastTrack, pass, spec.pattern,
                                       TrackVerifyTest::GetPassFlags (pass, spec.passes), disk.Get(), request);

        onReply = [&feed, &report, pass] (const CassoLinkPacket & packet)
        {
            AddVerifyReply (packet, pass, feed);
            report (0);
        };

        isDirect = pass > 1 || spec.isFirstPassDirect;
        hr       = RunVerifyPass (host, spec.drive, request, isDirect, isDirect, disk, prompt, onReply, outEnding.status, outEnding.outcome);

        outEnding.isDone = IsRunDone (hr, outEnding.status, outEnding.outcome, isCanceled);

        if (!outEnding.isDone)
        {
            hr = RunRereads (host, spec, pass, disk.Get(), feed, report, isCanceled, outEnding);
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunRereads
//
//  The reads of a pass after its first, as read-only requests, which write
//  nothing and don't need a disk check. The pass sent is at least 2, so the
//  Apple doesn't clear the results of the pass.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunRereads (
    CassoLinkHost     & host,
    const VerifySpec  & spec,
    int                 pass,
    const DiskId      & diskId,
    DriveSpeedFeed    & feed,
    const ReportFn    & report,
    const CanceledFn  & isCanceled,
    Ending            & ioEnding)
{
    HRESULT            hr      = S_OK;
    Byte               pattern = (Byte) ((spec.pattern & TrackVerifyTest::kPatternMask) | TrackVerifyTest::kReadOnlyBit);
    std::vector<Byte>  request;



    for (int read = 1; read < spec.reads && !ioEnding.isDone; read++)
    {
        TrackVerifyTest::BuildRequest ((Byte) spec.drive, spec.firstTrack, spec.lastTrack, (std::max) (pass, kFirstLaterPass), pattern, 0, diskId, request);

        hr = host.RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, [&feed, &report, pass] (const CassoLinkPacket & packet)
        {
            AddVerifyReply (packet, pass, feed, nullptr, true);
            report (0);
        }, ioEnding.status);

        ioEnding.isDone = IsRunDone (hr, ioEnding.status, ioEnding.outcome, isCanceled);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunFormatTrack0
//
//  One pass over track 0 with the track identity pattern, through the disk
//  check, which is the first write of a suite, and the last of a stepper
//  test with VerifyLeaveFormat::None. The track's ID sector has the disk ID,
//  so the writes after it can go straight to the Apple.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunFormatTrack0 (
    CassoLinkHost    & host,
    int                drive,
    bool               isConfirmedRun,
    TestDiskId       & disk,
    DriveTestPrompt  & prompt,
    DriveSpeedFeed   & feed,
    const ReportFn   & report,
    Ending           & outEnding)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  request;



    outEnding = {};

    TrackVerifyTest::BuildRequest ((Byte) drive, DriveTestPageModel::kFirstTrack, DriveTestPageModel::kFirstTrack, 1, TrackVerifyTest::kPatternIdentity, 0, disk.Get(), request);

    hr = RunVerifyPass (host, drive, request, false, isConfirmedRun, disk, prompt, [&feed, &report] (const CassoLinkPacket & packet)
    {
        AddVerifyReply (packet, 1, feed);
        report (0);
    }, outEnding.status, outEnding.outcome);

    outEnding.isDone = IsRunDone (hr, outEnding.status, outEnding.outcome, nullptr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::AddVerifyReply
//
//  A CMDDTPHASE is added as the track's phase, and a CMDDTTRACK as the
//  pass's results for its track, which are added to `tally` too when it
//  isn't null. Any other packet is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestRuns::AddVerifyReply (const CassoLinkPacket & packet, int pass, DriveSpeedFeed & feed, LeavePassTally * tally, bool isReread)
{
    HRESULT      hr = S_OK;
    VerifyTrack  track;



    if (packet.command == CassoLinkCodec::kDriveTestPhase && packet.payload.size() >= TrackVerifyTest::kPhasePayloadSize)
    {
        track.isPhase = true;
        track.track   = packet.payload[0];
        track.phase   = packet.payload[1];
        feed.AddTrack (track);
        return;
    }

    if (packet.command != CassoLinkCodec::kDriveTestTrack)
    {
        return;
    }

    hr = TrackVerifyTest::DecodeTrack (packet.payload, track.track, track.results);

    if (SUCCEEDED (hr))
    {
        track.pass          = pass;
        track.isReread      = isReread;
        track.hasOtherTrack = TrackVerifyTest::GetOtherTrackFields (packet.payload) > 0;

        feed.AddTrack (track);

        if (tally != nullptr)
        {
            tally->AddTrack (track.track, track.results);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunVerifyPass
//
//  One CMDDTVERIFY. A pass that isDirect goes straight to the Apple, which
//  runs it only when the disk's ID sector matches the request's disk ID,
//  and otherwise ends with a write-protect error and writes nothing. That
//  error, or a pass that isn't direct, runs the pass through the disk check
//  (CassoLinkHost::RunCheckedDriveTest); the check distinguishes a
//  write-protected disk from another disk. isConfirmedRun is
//  DiskCheckGate::Open's: with it, the confirmation opens again only for a
//  disk with a recognized format.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunVerifyPass (
    CassoLinkHost                                        & host,
    int                                                    drive,
    std::span<const Byte>                                  request,
    bool                                                   isDirect,
    bool                                                   isConfirmedRun,
    TestDiskId                                           & disk,
    DriveTestPrompt                                      & prompt,
    const std::function<void (const CassoLinkPacket &)>  & onReply,
    CassoLinkStatus                                      & outStatus,
    DiskCheckOutcome                                     & outOutcome)
{
    HRESULT  hr = S_OK;



    outOutcome = DiskCheckOutcome::Go;

    if (isDirect)
    {
        hr = host.RunDriveTest (CassoLinkCodec::kDriveTestVerify, request, onReply, outStatus);
        CHR (hr);
        BAIL_OUT_IF (outStatus.error != CassoLinkHost::kErrorWriteProtected, S_OK);
    }

    hr = RunChecked (host, drive, CassoLinkCodec::kDriveTestVerify, request, isConfirmedRun, disk, prompt, onReply, outStatus, outOutcome);
    CHR (hr);

    if (outOutcome == DiskCheckOutcome::WriteProtected)
    {
        outStatus.error = CassoLinkHost::kErrorWriteProtected;
    }
    else if (outOutcome != DiskCheckOutcome::Go && outStatus.error == CassoLinkHost::kErrorNone)
    {
        hr = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::IsRunDone
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestRuns::IsRunDone (HRESULT hr, const CassoLinkStatus & status, DiskCheckOutcome outcome, const CanceledFn & isCanceled)
{
    return FAILED (hr) || outcome != DiskCheckOutcome::Go || status.error != CassoLinkHost::kErrorNone || (isCanceled && isCanceled());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunChecked
//
//  A writing test's request through the disk check
//  (CassoLinkHost::RunCheckedDriveTest), which sets the disk's ID before the
//  go-ahead.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunChecked (
    CassoLinkHost                                        & host,
    int                                                    drive,
    Byte                                                   command,
    std::span<const Byte>                                  request,
    bool                                                   isConfirmedRun,
    TestDiskId                                           & disk,
    DriveTestPrompt                                      & prompt,
    const std::function<void (const CassoLinkPacket &)>  & onReply,
    CassoLinkStatus                                      & outStatus,
    DiskCheckOutcome                                     & outOutcome)
{
    HRESULT  hr = S_OK;



    host.SetDiskReady ([&disk, &prompt] (const DiskCheckResult & result, Byte writing, std::vector<Byte> & ioRequest, const std::function<void()> & keepWaiting)
    {
        return disk.Choose (result, writing, ioRequest, prompt, keepWaiting);
    });

    hr = host.RunCheckedDriveTest ((Byte) drive, command, request, prompt, isConfirmedRun, onReply, outStatus, outOutcome);

    host.SetDiskReady (nullptr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::ReadDiskId
//
//  The read has the retries of any sector read, and its Status is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestRuns::ReadDiskId (CassoLinkHost & host, HRESULT hrRun, int drive, DriveSpeedFeed & feed)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  data;
    std::vector<bool>  read;
    CassoLinkStatus    status;
    DiskId             diskId    = {};
    const Byte         sectors[] = { (Byte) TrackVerifyTest::kDiskIdSector };
    bool               hasEnded  = SUCCEEDED (hrRun) || hrRun == HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    bool               hasId     = false;



    BAIL_OUT_IF (!hasEnded, S_OK);

    hr = host.ReadSectors ((Byte) drive, (Byte) TrackVerifyTest::kDiskIdTrack, sectors, data, read, status);
    CHR (hr);

    hasId = read.front() && TrackVerifyTest::TryReadDiskId (data, diskId);
    BAIL_OUT_IF (!hasId, S_OK);

    feed.SetDiskId (TestDiskId::ToText (diskId));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunLeavePass
//
//  The empty volume `leave` specifies, written as a CMDDTVERIFY pass whose
//  data comes from the PC: the Apple asks for each sector's data with a
//  CMDDTPHASE, rewrites the sector in place, and reads it back. The pass
//  needs every sector formatted, so isFormatFirst formats the disk with the
//  run's disk ID first, through the disk check, as a later pass of the run
//  that wrote the disk. The data pass is pass `pass`, at least 2, so the
//  Apple adds to the results of the passes before it. Each track it reports is
//  added to the feed as pass kLeavePass, and to the tally whose outcome is
//  ioEnding.leaveOutcome.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunLeavePass (
    CassoLinkHost         & host,
    int                     drive,
    int                     pass,
    bool                    isFormatFirst,
    TestDiskId            & disk,
    const VerifyFindings  & leave,
    DriveTestPrompt       & prompt,
    DriveSpeedFeed        & feed,
    const ReportFn        & report,
    Ending                & ioEnding)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  image;
    std::vector<Byte>  request;
    LeavePassTally     tally;



    ioEnding.leaveOutcome = VerifyFormatOutcome::NotRun;

    if (isFormatFirst)
    {
        TrackVerifyTest::BuildRequest ((Byte) drive, DriveTestPageModel::kFirstTrack, DriveTestPageModel::kLastTrack, 1, TrackVerifyTest::kPatternIdentity, 0, disk.Get(), request);

        hr = RunVerifyPass (host, drive, request, false, true, disk, prompt, [&report] (const CassoLinkPacket &) { report (0); }, ioEnding.status, ioEnding.outcome);
        CHR (hr);
        BAIL_OUT_IF (IsRunDone (hr, ioEnding.status, ioEnding.outcome, nullptr), S_OK);
    }

    //  The volume is built after the format, whose disk check sets the ID.
    hr = TrackVerifyTest::BuildEmptyVolume (leave.leaveFormat, leave.volumeName, leave.volumeNumber, disk.Get(), image);
    CHR (hr);

    host.SetDriveTestData ([&image] (int track, int sector, std::array<Byte, CassoLinkCodec::kSectorSize> & outData)
    {
        TrackVerifyTest::GetImageSector (image, track, sector, outData);
        return S_OK;
    });

    TrackVerifyTest::BuildRequest ((Byte) drive, DriveTestPageModel::kFirstTrack, DriveTestPageModel::kLastTrack, pass, TrackVerifyTest::kPatternIdentity,
                                   TrackVerifyTest::kFlagDataFromPc | TrackVerifyTest::kFlagInPlace, disk.Get(), request);

    hr = RunVerifyPass (host, drive, request, true, true, disk, prompt, [&feed, &report, &tally] (const CassoLinkPacket & packet)
    {
        AddVerifyReply (packet, kLeavePass, feed, &tally);
        report (0);
    }, ioEnding.status, ioEnding.outcome);

    ioEnding.leaveOutcome = tally.GetOutcome();

    host.SetDriveTestData (nullptr);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunStepperTest
//
//  The stages (RunStepperStages), then the results area is read, and a run
//  that leaves the disk formatted then formats it and writes the empty
//  volume (RunLeavePass). Any other run that ended formats track 0, since
//  the stages erase the disk's ID, and the run has its results whether or
//  not that format does.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunStepperTest (
    CassoLinkHost         & host,
    int                     drive,
    const VerifyFindings  & leave,
    const KnownDisk       & lastDisk,
    DriveTestPrompt       & prompt,
    DriveSpeedFeed        & feed,
    const ReportFn        & report,
    const CanceledFn      & isCanceled)
{
    HRESULT         hr       = S_OK;
    HRESULT         hrFormat = S_OK;
    TestDiskId      disk (lastDisk);
    StepperSpec     spec;
    Ending          ending;
    Ending          format;
    DriveSpeedFeed  formatFeed;



    prompt.SetOnRequest ([&report] () { report (0); });

    spec.drive = drive;

    ShowOnApple (host, drive, kAppleLabel, "Stepper test");

    hr = RunStepperStages (host, spec, disk, prompt, feed, report, isCanceled, ending);

    ReadResults (host, hr, feed);

    if (!ending.isDone && leave.leaveFormat != VerifyLeaveFormat::None)
    {
        hr = RunLeavePass (host, drive, kFirstLaterPass, true, disk, leave, prompt, feed, report, ending);
    }
    else if (!ending.isDone)
    {
        hrFormat = RunFormatTrack0 (host, drive, true, disk, prompt, formatFeed, report, format);
        IGNORE_RETURN_VALUE (hrFormat, S_OK);
    }

    prompt.SetOnRequest (nullptr);

    feed.SetDiskId (disk.GetText());
    feed.Finish (hr, ending.status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunStepperStages
//
//  Stage 0, the whole tracks, then stage 1, the quarter tracks, unless the spec
//  has the whole tracks only. Each is a CMDSTSTEP through the disk check
//  (RunChecked), since the Apple turns its motor off at each stage's end. Stage 1's check
//  doesn't confirm again for the disk stage 0 wrote. A check that stops the
//  run ends it canceled, or write-protected.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunStepperStages (
    CassoLinkHost      & host,
    const StepperSpec  & spec,
    TestDiskId         & disk,
    DriveTestPrompt    & prompt,
    DriveSpeedFeed     & feed,
    const ReportFn     & report,
    const CanceledFn   & isCanceled,
    Ending             & outEnding)
{
    HRESULT  hr = S_OK;



    outEnding = {};

    for (Byte stage : { StepperTest::kStageTracks, StepperTest::kStageQuarters })
    {
        const bool  isWhole   = stage == StepperTest::kStageTracks;
        const Byte  first     = isWhole ? (Byte) spec.firstTrack : (Byte) (spec.firstTrack * StepperTest::kPositionsPerTrack);
        const Byte  last      = isWhole ? (Byte) spec.lastTrack  : (Byte) (std::min) (spec.lastTrack * StepperTest::kPositionsPerTrack + StepperTest::kPositionsPerTrack - 1, StepperTest::kPositionCount - 1);
        const Byte  request[] = { (Byte) spec.drive, stage, first, last };



        if (outEnding.isDone || (spec.isWholeOnly && !isWhole))
        {
            break;
        }

        hr = RunChecked (host, spec.drive, CassoLinkCodec::kStepTestStep, request, spec.isConfirmed || !isWhole, disk, prompt, [&feed, &report] (const CassoLinkPacket & packet)
        {
            if (packet.command == CassoLinkCodec::kStepTestStepReading)
            {
                feed.AddStep (packet.payload);
                report (0);
            }
        }, outEnding.status, outEnding.outcome);

        if (SUCCEEDED (hr) && outEnding.outcome == DiskCheckOutcome::WriteProtected)
        {
            outEnding.status.error = CassoLinkHost::kErrorWriteProtected;
        }
        else if (SUCCEEDED (hr) && outEnding.outcome != DiskCheckOutcome::Go && outEnding.status.error == CassoLinkHost::kErrorNone)
        {
            hr = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
        }

        outEnding.isDone = IsRunDone (hr, outEnding.status, outEnding.outcome, isCanceled);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunAlignmentTest
//
//  The alignment test writes nothing, so it runs with no disk check. Each
//  reading's payload is put in the feed for the page, which decodes it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunAlignmentTest (
    CassoLinkHost       & host,
    int                   drive,
    DriveSpeedFeed      & feed,
    const ReportFn      & report,
    std::vector<Byte>   * outArea,
    CassoLinkStatus     * outStatus)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive };



    ShowOnApple (host, drive, kAppleLabel, "Alignment");

    hr = host.RunDriveTest (CassoLinkCodec::kStepTestAlign, request, [&feed, &report] (const CassoLinkPacket & packet)
    {
        if (packet.command != CassoLinkCodec::kStepTestAlignReading)
        {
            return;
        }

        feed.AddStep (packet.payload);
        report (0);
    }, status);

    ReadResults (host, hr, feed, outArea);

    //  A cross-check takes the area, and its format has set the disk's ID.
    if (outArea == nullptr)
    {
        ReadDiskId (host, hr, drive, feed);
    }

    feed.Finish (hr, status);
    report (0);

    if (outStatus != nullptr)
    {
        *outStatus = status;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunScanTest
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunScanTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const ReportFn & report)
{
    HRESULT          hr        = S_OK;
    CassoLinkStatus  status;
    const Byte       request[] = { (Byte) drive, 0, (Byte) (QuarterTrackScan::kPositionCount - 1) };



    ShowOnApple (host, drive, kAppleLabel, "Quarter-track scan");

    hr = host.RunDriveTest (CassoLinkCodec::kDriveTestScan, request, [&feed, &report] (const CassoLinkPacket & packet)
    {
        HRESULT                          hrGroup = S_OK;
        int                              first   = 0;
        std::vector<QuarterTrackSample>  samples;



        if (packet.command != CassoLinkCodec::kDriveTestScanReading)
        {
            return;
        }

        hrGroup = QuarterTrackScan::DecodePositions (packet.payload, first, samples);

        if (SUCCEEDED (hrGroup))
        {
            feed.AddSamples (samples);
            report (0);
        }
    }, status);

    ReadResults (host, hr, feed);
    feed.Finish (hr, status);
    report (0);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::ShowOnApple
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestRuns::ShowOnApple (CassoLinkHost & host, int drive, const std::string & operation, const std::string & test)
{
    HRESULT  hr = S_OK;



    hr = host.SendLabel (operation);
    CHR (hr);

    hr = host.SendDriveNote ((Byte) drive, test);
    CHR (hr);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::ReadResults
//
//  The results area of a run that ended with a Status, for its report. A
//  run that ended with the link has no area, and a failed read doesn't set
//  one, so Save report stays disabled.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestRuns::ReadResults (CassoLinkHost & host, HRESULT hrRun, DriveSpeedFeed & feed, std::vector<Byte> * outArea)
{
    HRESULT            hr       = S_OK;
    std::vector<Byte>  area;
    CassoLinkStatus    status;
    bool               hasEnded = SUCCEEDED (hrRun) || hrRun == HRESULT_FROM_WIN32 (ERROR_CANCELLED);



    BAIL_OUT_IF (!hasEnded, S_OK);

    hr = host.ReadDriveTestResults (area, status);
    CHR (hr);

    feed.SetResults (area);

    if (outArea != nullptr)
    {
        *outArea = area;
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns::RunCaptureTest
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestRuns::RunCaptureTest (CassoLinkHost & host, int drive, int position, DriveSpeedFeed & feed, const ReportFn & report)
{
    HRESULT             hr     = S_OK;
    TrackCaptureResult  result;
    CassoLinkStatus     status;



    ShowOnApple (host, drive, kAppleLabel, "Track capture");

    hr = TrackCaptureTest::Capture (host, (Byte) drive, position, result);

    ReadDiskId (host, hr, drive, feed);

    feed.SetCapture (result);
    feed.Finish (hr, status);
    report (0);

    return hr;
}





