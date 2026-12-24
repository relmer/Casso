#include "Pch.h"

#include "CassoExplorer/Model/CrossCheckSteps.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::CrossCheckSteps
//
////////////////////////////////////////////////////////////////////////////////

CrossCheckSteps::CrossCheckSteps (
    CassoLinkHost              & host,
    int                          driveA,
    int                          driveB,
    const std::wstring         & labelA,
    const std::wstring         & labelB,
    DriveTestPrompt            & prompt,
    DriveTestRuns::ReportFn      report,
    DriveTestRuns::CanceledFn    isCanceled,
    const KnownDisk            & lastDisk)
    : m_host       (host),
      m_driveA     (driveA),
      m_driveB     (driveB),
      m_labelA     (labelA),
      m_labelB     (labelB),
      m_prompt     (prompt),
      m_report     (std::move (report)),
      m_isCanceled (std::move (isCanceled)),
      m_disk       (lastDisk)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::RunStep
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckSteps::RunStep (size_t index, const CrossCheckStep & step, CrossCheckStepResult & outResult)
{
    HRESULT  hr = S_OK;



    UNREFERENCED_PARAMETER (index);

    outResult = {};

    m_prompt.SetOnRequest ([this] () { m_report (0); });

    switch (step.kind)
    {
        case CrossCheckStepKind::Format: hr = RunFormat (GetDrive (step.side), outResult); break;
        case CrossCheckStepKind::Speed:  hr = RunSpeed  (GetDrive (step.side), outResult); break;
        case CrossCheckStepKind::Move:   hr = RunMove   (step, outResult);                 break;
        case CrossCheckStepKind::Read:   hr = RunRead   (GetDrive (step.side), outResult); break;
    }

    m_prompt.SetOnRequest (nullptr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::RunFormat
//
//  The format is one pass of the track identity pattern over every track,
//  through the disk check. A disk the check stops is DiskStopped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckSteps::RunFormat (int drive, CrossCheckStepResult & outResult)
{
    HRESULT                     hr = S_OK;
    DriveTestRuns::VerifySpec   spec;
    DriveTestRuns::Ending       ending;
    DriveSpeedFeed              feed;



    spec.drive  = drive;
    spec.passes = 1;

    hr = DriveTestRuns::RunVerifyPasses (m_host, spec, m_disk, m_prompt, feed, m_report, m_isCanceled, ending);

    feed.Finish (hr, ending.status);

    return Judge (hr, ending.status, ending.outcome, outResult);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::RunSpeed
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckSteps::RunSpeed (int drive, CrossCheckStepResult & outResult)
{
    HRESULT                    hr = S_OK;
    DriveTestRuns::TimedSpeed  speed;
    DriveSpeedFeed             feed;



    hr = DriveTestRuns::RunTimedSpeedTest (m_host, drive, (double) DriveSuite::kSpeedMs, feed, m_report, speed);

    outResult.hasSpeed = speed.count > 0;
    outResult.meanRpm  = speed.meanRpm;

    return Judge (hr, CassoLinkStatus(), DiskCheckOutcome::Go, outResult);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::RunMove
//
//  The prompt to move the disk. Cancel, or no answer in time, is the user's
//  Cancel, which ends the cross-check with every drive's motor off since no
//  test is running.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckSteps::RunMove (const CrossCheckStep & step, CrossCheckStepResult & outResult)
{
    HRESULT  hr          = S_OK;
    bool     isContinued = m_prompt.ConfirmMove (TextEncoding::WideToUtf8 (CrossCheck::GetMoveText (step, m_labelA, m_labelB)));



    UNREFERENCED_PARAMETER (outResult);

    CBREx (isContinued, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::RunRead
//
//  The alignment test's reads, decoded from the results area. A disk the
//  test can't use is a decoded read that is marked unusable, which is an
//  outcome and not a failed step.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckSteps::RunRead (int drive, CrossCheckStepResult & outResult)
{
    HRESULT            hr       = S_OK;
    DriveSpeedFeed     feed;
    CassoLinkStatus    status;
    std::vector<Byte>  area;
    HRESULT            hrDecode = S_OK;



    hr = DriveTestRuns::RunAlignmentTest (m_host, drive, feed, m_report, &area, &status);

    hrDecode = area.empty() ? E_FAIL : AlignmentTest::DecodeResults (area, outResult.alignment);

    outResult.hasAlignment = SUCCEEDED (hr) && SUCCEEDED (hrDecode);

    return Judge (hr, status, DiskCheckOutcome::Go, outResult);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSteps::Judge
//
//  How the step ended, for the sequence. A disk check that stops the step,
//  or a confirmation declined, is DiskStopped; an Apple that has no disk or
//  no drive is DriveError; a link that failed is the HRESULT. Any other
//  status error is a step that failed, and the cross-check goes on.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CrossCheckSteps::Judge (HRESULT hr, const CassoLinkStatus & status, DiskCheckOutcome outcome, CrossCheckStepResult & outResult) const
{
    HRESULT  hrOut       = S_OK;
    bool     isLinkError = FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_CANCELLED);
    bool     isCanceled  = hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED) || (m_isCanceled && m_isCanceled());
    bool     isRefused   = outcome == DiskCheckOutcome::Blocked || outcome == DiskCheckOutcome::WriteProtected ||
                           outcome == DiskCheckOutcome::Declined || status.error == CassoLinkHost::kErrorWriteProtected;
    bool     isNoDrive   = outcome == DiskCheckOutcome::CheckFailed || status.error == CassoLinkHost::kErrorNotFound ||
                           status.error == CassoLinkHost::kErrorDrive;
    bool     hasError    = status.error != CassoLinkHost::kErrorNone;



    outResult.state = DriveSuiteStepState::Passed;

    if (isLinkError)
    {
        hrOut = hr;
    }
    else if (isCanceled)
    {
        hrOut = HRESULT_FROM_WIN32 (ERROR_CANCELLED);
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
