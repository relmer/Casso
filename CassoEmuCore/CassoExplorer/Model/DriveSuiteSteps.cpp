#include "Pch.h"

#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::DriveSuiteSteps
//
////////////////////////////////////////////////////////////////////////////////

DriveSuiteSteps::DriveSuiteSteps (
    CassoLinkHost              & host,
    int                          drive,
    const DriveSuiteSettings   & settings,
    DriveTestPrompt            & prompt,
    FeedList                     feeds,
    DriveTestRuns::ReportFn      report,
    DriveTestRuns::CanceledFn    isCanceled,
    const KnownDisk            & lastDisk)
    : m_host       (host),
      m_drive      (drive),
      m_settings   (settings),
      m_prompt     (prompt),
      m_feeds      (std::move (feeds)),
      m_report     (std::move (report)),
      m_isCanceled (std::move (isCanceled)),
      m_disk       (lastDisk)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunStep
//
//  The step's feed ends when the step does, so the page that drains the feed
//  gets the end of every step. A step that has no feed is a plan the caller built
//  wrong.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult)
{
    HRESULT  hr      = S_OK;
    bool     hasFeed = index < m_feeds.size() && m_feeds[index] != nullptr;



    outResult = {};

    CBRAEx (hasFeed, E_INVALIDARG);

    m_prompt.SetOnRequest ([this] () { m_report (0); });

    DriveTestRuns::ShowOnApple (m_host, m_drive, std::format ("{}: step {} of {}", GetAppleTitle (m_settings.kind), index + 1, m_feeds.size()),
                                TextEncoding::WideToUtf8 (DriveSuiteRun::GetStepName (step, m_settings)));

    switch (step.kind)
    {
        case DriveSuiteStepKind::CheckAndFormat: hr = RunCheckAndFormat (*m_feeds[index], outResult);   break;
        case DriveSuiteStepKind::Speed:          hr = RunSpeed          (*m_feeds[index], outResult);   break;
        case DriveSuiteStepKind::Stepper:        hr = RunStepper        (*m_feeds[index], outResult);   break;
        case DriveSuiteStepKind::Verify:         hr = RunVerify         (step, *m_feeds[index], outResult); break;
        case DriveSuiteStepKind::Leave:          hr = RunLeave          (*m_feeds[index], outResult);   break;
        case DriveSuiteStepKind::Alignment:      hr = RunAlignment      (*m_feeds[index], outResult);   break;
    }

    m_prompt.SetOnRequest (nullptr);

    if (SUCCEEDED (hr) && outResult.end == DriveSuiteStepEnd::Done)
    {
        LogOnApple (step, outResult);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::GetAppleTitle
//
////////////////////////////////////////////////////////////////////////////////

const char * DriveSuiteSteps::GetAppleTitle (DriveSuiteKind kind)
{
    const char  * title = "Full drive test";



    switch (kind)
    {
        case DriveSuiteKind::Full:                                 break;
        case DriveSuiteKind::Surface: title = "Surface test";      break;
        case DriveSuiteKind::Quick:   title = "Quick drive test";  break;
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::LogOnApple
//
//  A line that isn't sent is ignored, as the next step's request fails on the
//  same link.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteSteps::LogOnApple (const DriveSuiteStep & step, const DriveSuiteStepResult & result)
{
    HRESULT     hr  = S_OK;
    SYSTEMTIME  now = {};



    GetLocalTime (&now);

    hr = m_host.SendLog (now.wHour, now.wMinute, GetAppleLogText (step, result));
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::GetAppleLogText
//
//  A speed's state is from its band, as the suite judges it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveSuiteSteps::GetAppleLogText (const DriveSuiteStep & step, const DriveSuiteStepResult & result)
{
    bool                 isSpeed = step.kind == DriveSuiteStepKind::Speed && result.hasSpeed;
    DriveSuiteStepState  state   = isSpeed ? DriveSuite::ClassifySpeed (result.meanRpm) : result.state;
    std::string          text    = TextEncoding::WideToUtf8 (DriveSuiteRun::GetStepStateText (state)) + ": ";



    switch (step.kind)
    {
        case DriveSuiteStepKind::CheckAndFormat: text += "disk check";                                                     break;
        case DriveSuiteStepKind::Speed:          text += isSpeed ? std::format ("speed, {:.1f} RPM", result.meanRpm) : "speed"; break;
        case DriveSuiteStepKind::Stepper:        text += "stepper test";                                                   break;
        case DriveSuiteStepKind::Verify:         text += "verify, " + TextEncoding::WideToUtf8 (DriveTestPageModel::GetPatternLabels()[step.pattern]); break;
        case DriveSuiteStepKind::Leave:          text += "final format";                                                    break;
        case DriveSuiteStepKind::Alignment:      text += "alignment test";                                                  break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunCheckAndFormat
//
//  The disk check and its confirmation, then track 0 formatted with the
//  suite's disk ID. A disk the check stops is DiskStopped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunCheckAndFormat (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult)
{
    HRESULT                hr = S_OK;
    DriveTestRuns::Ending  ending;



    hr = DriveTestRuns::RunFormatTrack0 (m_host, m_drive, false, m_disk, m_prompt, feed, m_report, ending);

    feed.Finish (hr, ending.status);
    m_report (0);

    return Judge (hr, ending, outResult);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunSpeed
//
//  The speed test for DriveSuite::kSpeedSeconds of the Apple's time.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunSpeed (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult)
{
    HRESULT                       hr     = S_OK;
    DriveTestRuns::TimedSpeed     speed;
    DriveTestRuns::Ending         ending;



    ending.outcome = DiskCheckOutcome::Go;

    hr = DriveTestRuns::RunTimedSpeedTest (m_host, m_drive, (double) DriveSuite::kSpeedMs, feed, m_report, speed);

    outResult.hasSpeed = speed.count > 0;
    outResult.meanRpm  = speed.meanRpm;

    return Judge (hr, ending, outResult);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunStepper
//
//  The stepper test's stages over the settings' tracks, only the whole tracks
//  for a quick suite, then the results area, whose health is the step's state.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunStepper (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult)
{
    HRESULT                         hr = S_OK;
    DriveTestRuns::StepperSpec      spec;
    DriveTestRuns::Ending           ending;
    std::vector<Byte>               area;



    spec.drive       = m_drive;
    spec.firstTrack  = m_settings.firstTrack;
    spec.lastTrack   = m_settings.lastTrack;
    spec.isConfirmed = true;
    spec.isWholeOnly = m_settings.kind == DriveSuiteKind::Quick;

    hr = DriveTestRuns::RunStepperStages (m_host, spec, m_disk, m_prompt, feed, m_report, m_isCanceled, ending);

    DriveTestRuns::ReadResults (m_host, hr, feed, &area);
    feed.Finish (hr, ending.status);
    m_report (0);

    hr = Judge (hr, ending, outResult);

    SetHealthState (StepperTest::kTestId, area, outResult);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunVerify
//
//  The passes of one pattern, the first straight to the Apple since the
//  suite's disk ID is on the disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunVerify (const DriveSuiteStep & step, DriveSpeedFeed & feed, DriveSuiteStepResult & outResult)
{
    HRESULT                       hr = S_OK;
    DriveTestRuns::VerifySpec     spec;
    DriveTestRuns::Ending         ending;
    std::vector<Byte>             area;



    spec.drive             = m_drive;
    spec.passes            = m_settings.passes;
    spec.pattern           = (Byte) (step.pattern | (m_settings.isNeighborCheck ? TrackVerifyTest::kNeighborCheckBit : 0));
    spec.firstTrack        = m_settings.firstTrack;
    spec.lastTrack         = m_settings.lastTrack;
    spec.isFirstPassDirect = true;
    spec.reads             = m_settings.reads;

    hr = DriveTestRuns::RunVerifyPasses (m_host, spec, m_disk, m_prompt, feed, m_report, m_isCanceled, ending);

    DriveTestRuns::ReadResults (m_host, hr, feed, &area);
    feed.Finish (hr, ending.status);
    m_report (0);

    hr = Judge (hr, ending, outResult);

    SetHealthState (TrackVerifyTest::kTestId, area, outResult);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunLeave
//
//  The pass that leaves the disk formatted, after the last pattern's
//  passes. Its tracks are in the feed of its step. A pass that ran to its
//  end is Failed unless every sector of every track passed, which is the
//  outcome the page's findings have (LeavePassTally).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunLeave (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult)
{
    HRESULT                hr = S_OK;
    DriveTestRuns::Ending  ending;



    hr = DriveTestRuns::RunLeavePass (m_host, m_drive, (std::max) (m_settings.passes + 1, DriveTestRuns::kFirstLaterPass), false, m_disk, m_settings.leave,
                                      m_prompt, feed, m_report, ending);

    ending.isDone = DriveTestRuns::IsRunDone (hr, ending.status, ending.outcome, m_isCanceled);

    feed.Finish (hr, ending.status);
    m_report (0);

    hr = Judge (hr, ending, outResult);

    if (outResult.end == DriveSuiteStepEnd::Done && ending.leaveOutcome != VerifyFormatOutcome::Ready)
    {
        outResult.state = DriveSuiteStepState::Failed;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::RunAlignment
//
//  The request for a commercial disk, then the alignment test. The request is
//  made again while the suite's disk is in the drive, since a disk that this
//  drive formatted is centered under its head whatever the drive's alignment.
//  Skip ends the step with no test. A test that ends with no disk or no
//  drive, or with a disk it can't use, is a step that ran to its end and is
//  Skipped, so the suite isn't one that stopped early.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::RunAlignment (DriveSpeedFeed & feed, DriveSuiteStepResult & outResult)
{
    HRESULT                hr          = S_OK;
    DriveTestRuns::Ending  ending;
    std::vector<Byte>      area;
    bool                   isContinued = m_prompt.ConfirmSwap (kSwapText);
    bool                   isCanceled  = false;
    bool                   isNoResult  = false;



    while (isContinued && IsSuiteDiskInDrive())
    {
        isContinued = m_prompt.ConfirmSwap (kSameDiskText);
    }

    isCanceled = m_isCanceled && m_isCanceled();

    if (!isContinued)
    {
        outResult.end   = isCanceled ? DriveSuiteStepEnd::Canceled : DriveSuiteStepEnd::Skipped;
        outResult.state = DriveSuiteStepState::Skipped;
    }
    else
    {
        ending.outcome = DiskCheckOutcome::Go;

        hr = DriveTestRuns::RunAlignmentTest (m_host, m_drive, feed, m_report, &area, &ending.status);
        hr = Judge (hr, ending, outResult);

        SetHealthState (AlignmentTest::kTestId, area, outResult);

        isNoResult = outResult.end == DriveSuiteStepEnd::DriveError || outResult.end == DriveSuiteStepEnd::DiskStopped ||
                     (outResult.end == DriveSuiteStepEnd::Done && area.empty());

        if (isNoResult)
        {
            outResult.end   = DriveSuiteStepEnd::Done;
            outResult.state = DriveSuiteStepState::Skipped;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::IsSuiteDiskInDrive
//
//  True when the ID sector of the disk in the drive has the suite's disk ID.
//  A disk with no ID, and a sector that doesn't read, are a different disk.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSuiteSteps::IsSuiteDiskInDrive() const
{
    DriveSpeedFeed  feed;
    std::string     suiteId = m_disk.GetText();



    DriveTestRuns::ReadDiskId (m_host, S_OK, m_drive, feed);

    return !suiteId.empty() && feed.GetDiskId() == suiteId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::Judge
//
//  How the step ended, for the sequence. A step the user stopped is
//  Canceled; a disk check that stops it, or a confirmation declined, is
//  DiskStopped; an Apple that has no disk or no drive is DriveError. A link
//  that failed is the HRESULT. Any other status error is a step that
//  failed and the suite goes on.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveSuiteSteps::Judge (HRESULT hr, const DriveTestRuns::Ending & ending, DriveSuiteStepResult & outResult) const
{
    HRESULT  hrOut        = S_OK;
    bool     isCanceled   = m_isCanceled && m_isCanceled();
    bool     isLinkError  = FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    bool     isRefused    = ending.outcome == DiskCheckOutcome::Blocked || ending.outcome == DiskCheckOutcome::WriteProtected ||
                            ending.outcome == DiskCheckOutcome::Declined || ending.status.error == CassoLinkHost::kErrorWriteProtected ||
                            hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    bool     isNoDrive    = ending.outcome == DiskCheckOutcome::CheckFailed || ending.status.error == CassoLinkHost::kErrorNotFound ||
                            ending.status.error == CassoLinkHost::kErrorDrive;
    bool     hasError     = ending.status.error != CassoLinkHost::kErrorNone;



    outResult.state = DriveSuiteStepState::Passed;

    if (isLinkError)
    {
        hrOut = hr;
    }
    else if (isCanceled)
    {
        outResult.end = DriveSuiteStepEnd::Canceled;
    }
    else if (isRefused)
    {
        outResult.end = DriveSuiteStepEnd::DiskStopped;
    }
    else if (isNoDrive)
    {
        outResult.end = DriveSuiteStepEnd::DriveError;
    }
    else if (hasError)
    {
        outResult.state = DriveSuiteStepState::Failed;
    }

    return hrOut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSteps::SetHealthState
//
//  The state of a step that ran to its end, from its results area. An
//  alignment test with no health is one whose disk it couldn't use, which is
//  Skipped.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSuiteSteps::SetHealthState (Byte testId, const std::vector<Byte> & area, DriveSuiteStepResult & ioResult) const
{
    DiagnosticReport  report;
    DriveHealth       health      = DriveHealth::Untested;
    bool              isAlignment = testId == AlignmentTest::kTestId;



    if (ioResult.end != DriveSuiteStepEnd::Done || ioResult.state == DriveSuiteStepState::Failed || area.empty())
    {
        return;
    }

    report.testId  = testId;
    report.status  = DiagnosticStatus::Complete;
    report.results = area;
    health         = DriveTestTreeModel::GetReportHealth (report);

    ioResult.state = (health == DriveHealth::Bad)                     ? DriveSuiteStepState::Failed
                   : (health == DriveHealth::Warning)                 ? DriveSuiteStepState::Warning
                   : (health == DriveHealth::Untested && isAlignment) ? DriveSuiteStepState::Skipped
                                                                      : DriveSuiteStepState::Passed;
}





