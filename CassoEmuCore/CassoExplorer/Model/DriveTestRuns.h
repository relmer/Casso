#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskCheckGate.h"
#include "CassoLink/Diagnostics/TestDiskId.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

class DriveSpeedFeed;
class DriveTestPrompt;
class LeavePassTally;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestRuns
//
//  The work of each drive test on the link's thread, which the drive test
//  page and the full suite both call. Each run adds what the Apple sends to a
//  feed, posts a report to the window through `report`, and ends the feed
//  with the host's result and the Status that ended it. A run that writes
//  starts with a disk check, whose messages and confirmation go to a
//  DriveTestPrompt.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestRuns
{
public:
    using ReportFn   = std::function<void (int percent)>;
    using CanceledFn = std::function<bool()>;

    //  The pass number the feed has for the tracks of the pass that leaves
    //  the disk formatted, and the first pass number that is not the first.
    static constexpr int  kLeavePass      = DriveTestPageModel::kLeavePass;
    static constexpr int  kFirstLaterPass = 2;

    //  A single test's operation on the Apple's screen.
    static constexpr const char *  kAppleLabel = "Drive test";

    //  The passes of one pattern: the drive and the tracks. A pass after the
    //  first goes straight to the Apple, and so does the first when
    //  isFirstPassDirect is set, for a disk an earlier run of the suite wrote
    //  with the same disk ID.
    struct VerifySpec
    {
        int       drive             = 1;
        int       passes            = 1;
        Byte      pattern           = TrackVerifyTest::kPatternIdentity;
        int       firstTrack        = DriveTestPageModel::kFirstTrack;
        int       lastTrack         = DriveTestPageModel::kLastTrack;
        bool      isFirstPassDirect = false;
        int       reads             = 1;
    };

    //  The whole tracks, then the quarter tracks, of tracks firstTrack to
    //  lastTrack. isConfirmed is set for a disk an earlier run confirmed, so
    //  the first stage's disk check doesn't ask again for a disk of data.
    struct StepperSpec
    {
        int   drive       = 1;
        int   firstTrack  = DriveTestPageModel::kFirstTrack;
        int   lastTrack   = DriveTestPageModel::kLastTrack;
        bool  isConfirmed = false;
        bool  isWholeOnly = false;                             // stage 0, the whole tracks, and no quarter tracks
    };

    //  The state a run that writes ended in, besides the Status. leaveOutcome
    //  is the result of the final format pass (RunLeavePass).
    struct Ending
    {
        CassoLinkStatus      status;
        DiskCheckOutcome     outcome      = DiskCheckOutcome::CheckFailed;
        VerifyFormatOutcome  leaveOutcome = VerifyFormatOutcome::NotRun;
        bool                 isDone       = false;
    };

    //  The speed test's work: each reading added to the feed until the
    //  Status that ends it.
    static HRESULT  RunSpeedTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const ReportFn & report);

    //  The speed test for durationMs of the Apple's time: the test stops
    //  itself once the readings add up to that. The readings' times are the
    //  Apple's, from the first, and the mean is of the readings taken.
    struct TimedSpeed
    {
        double  meanRpm = 0.0;
        int     count   = 0;
    };

    static HRESULT  RunTimedSpeedTest (CassoLinkHost & host, int drive, double durationMs, DriveSpeedFeed & feed, const ReportFn & report, TimedSpeed & outSpeed);

    //  The verify's work: a disk check and a CMDDTVERIFY of every track for
    //  each pass, each track's results added to the feed, until the last
    //  pass, a check that stops the run, a Status with an error, or Cancel;
    //  then the pass that leaves the disk formatted as leave.leaveFormat
    //  specifies. lastDisk is the disk TestDiskId's prompt is about.
    static HRESULT  RunVerifyTest (CassoLinkHost & host, int drive, int passes, Byte pattern, const VerifyFindings & leave, const KnownDisk & lastDisk, DriveTestPrompt & prompt,
                                   DriveSpeedFeed & feed, const ReportFn & report, const CanceledFn & isCanceled);

    //  The passes of one pattern, with no end to the feed and no results
    //  read. The first pass writes the disk ID.
    static HRESULT  RunVerifyPasses (CassoLinkHost & host, const VerifySpec & spec, TestDiskId & disk, DriveTestPrompt & prompt, DriveSpeedFeed & feed,
                                     const ReportFn & report, const CanceledFn & isCanceled, Ending & outEnding);

    //  Track 0 formatted with the disk ID, through the disk check. This is
    //  the first write of a suite, and with isConfirmedRun the last of a
    //  stepper test, which erases the ID.
    static HRESULT  RunFormatTrack0 (CassoLinkHost & host, int drive, bool isConfirmedRun, TestDiskId & disk, DriveTestPrompt & prompt, DriveSpeedFeed & feed,
                                     const ReportFn & report, Ending & outEnding);

    //  The pass that leaves the disk formatted: leave's empty volume, written
    //  as a pass whose data comes from the PC. isFormatFirst formats the disk
    //  with the disk ID first. ioEnding's status and outcomes are set, and
    //  its isDone isn't.
    static HRESULT  RunLeavePass (CassoLinkHost & host, int drive, int pass, bool isFormatFirst, TestDiskId & disk, const VerifyFindings & leave,
                                  DriveTestPrompt & prompt, DriveSpeedFeed & feed, const ReportFn & report, Ending & ioEnding);

    //  The stepper test's work: a disk check and a CMDSTSTEP of every whole
    //  track, then another of every quarter track, each reply added to the
    //  feed, until the last, a check that stops the run, a Status with an
    //  error, or Cancel. The disk is formatted last, or only track 0 with
    //  VerifyLeaveFormat::None, so it has its ID.
    static HRESULT  RunStepperTest (CassoLinkHost & host, int drive, const VerifyFindings & leave, const KnownDisk & lastDisk, DriveTestPrompt & prompt, DriveSpeedFeed & feed,
                                    const ReportFn & report, const CanceledFn & isCanceled);

    //  The stepper test's two stages, with no end to the feed and no results
    //  read.
    static HRESULT  RunStepperStages (CassoLinkHost & host, const StepperSpec & spec, TestDiskId & disk, DriveTestPrompt & prompt, DriveSpeedFeed & feed,
                                      const ReportFn & report, const CanceledFn & isCanceled, Ending & outEnding);

    //  The alignment test's work: a CMDSTALIGN, with each reading's payload put
    //  in the feed as a step reply, until the Status that ends it. It writes
    //  nothing, so it has no disk check. outArea and outStatus, when they
    //  aren't null, receive the results area and the Status that ended it.
    static HRESULT  RunAlignmentTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const ReportFn & report,
                                      std::vector<Byte> * outArea = nullptr, CassoLinkStatus * outStatus = nullptr);

    //  The scan's work: a CMDDTSCAN of every position, each group's samples
    //  added to the feed, until the Status that ends it.
    static HRESULT  RunScanTest (CassoLinkHost & host, int drive, DriveSpeedFeed & feed, const ReportFn & report);

    //  The capture's work: the position captured and its image put in the
    //  feed.
    static HRESULT  RunCaptureTest (CassoLinkHost & host, int drive, int position, DriveSpeedFeed & feed, const ReportFn & report);

    //  The results area of a run that ended with a Status, put in the feed
    //  for its report and copied to outArea when it isn't null. A run that
    //  ended with the link has no area, and a failed read sets none.
    static void  ReadResults (CassoLinkHost & host, HRESULT hrRun, DriveSpeedFeed & feed, std::vector<Byte> * outArea = nullptr);

    //  The user's operation, and the drive's test, on the Apple's screen. The
    //  session clears the drive's test when the operation ends. A failure is
    //  ignored, as the test's own request fails on the same link.
    static void  ShowOnApple (CassoLinkHost & host, int drive, const std::string & operation, const std::string & test);

    static bool  IsRunDone (HRESULT hr, const CassoLinkStatus & status, DiskCheckOutcome outcome, const CanceledFn & isCanceled);

    //  The ID of the disk in the drive, read from its ID sector and put in the
    //  feed, for a test that writes nothing. The feed's ID is empty for a
    //  disk with no ID or a sector that doesn't read, and that isn't a
    //  failure of the test.
    static void  ReadDiskId (CassoLinkHost & host, HRESULT hrRun, int drive, DriveSpeedFeed & feed);

private:
    static HRESULT  RunChecked     (CassoLinkHost & host, int drive, Byte command, std::span<const Byte> request, bool isConfirmedRun, TestDiskId & disk, DriveTestPrompt & prompt,
                                    const std::function<void (const CassoLinkPacket &)> & onReply, CassoLinkStatus & outStatus, DiskCheckOutcome & outOutcome);
    static void     AddVerifyReply (const CassoLinkPacket & packet, int pass, DriveSpeedFeed & feed, LeavePassTally * tally = nullptr, bool isReread = false);
    static HRESULT  RunRereads     (CassoLinkHost & host, const VerifySpec & spec, int pass, const DiskId & diskId, DriveSpeedFeed & feed, const ReportFn & report,
                                    const CanceledFn & isCanceled, Ending & ioEnding);
    static HRESULT  RunVerifyPass  (CassoLinkHost & host, int drive, std::span<const Byte> request, bool isDirect, bool isConfirmedRun, TestDiskId & disk, DriveTestPrompt & prompt,
                                    const std::function<void (const CassoLinkPacket &)> & onReply, CassoLinkStatus & outStatus, DiskCheckOutcome & outOutcome);
};
