#include "Pch.h"

#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunBuilder::Build
//
//  ERROR_BUSY for a run that has not ended, ERROR_NOT_SUPPORTED for a kind
//  of test that is not saved, and ERROR_INVALID_DATA for a drive or slot
//  outside the Apple's range.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveRunBuilder::Build (const DriveTestPageModel & model, DriveTestKind kind, const std::string & timestamp, DiagnosticRun & outRun)
{
    HRESULT           hr          = S_OK;
    DiagnosticReport  report;
    bool              hasEnded    = !model.IsActive() && model.GetState() != DriveTestState::Idle;
    bool              isSaved     = kind != DriveTestKind::Scan;
    int               drive       = model.GetRunDrive();
    bool              isInRange   = drive >= DriveUnderTest::kMinDrive && drive <= DriveUnderTest::kMaxDrive &&
                                    model.GetSlot() >= DriveUnderTest::kMinSlot && model.GetSlot() <= DriveUnderTest::kMaxSlot;



    outRun = DiagnosticRun {};

    CBREx (hasEnded,  HRESULT_FROM_WIN32 (ERROR_BUSY));
    CBREx (isSaved,   HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));
    CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    report.testId           = GetTestId (kind);
    report.timestamp        = timestamp;
    report.status           = model.GetEndStatus();
    report.summary          = GetSummary (model, kind);
    report.drive.slot       = model.GetSlot();
    report.drive.drive      = (Byte) drive;
    report.drive.controller = model.GetController();

    BuildArea (model, kind, (Byte) report.status, report.drive.slot, report.drive.drive, report);

    hr = report.Validate();
    CHR (hr);

    outRun.kind      = DiagnosticRunKind::Test;
    outRun.timestamp = timestamp;
    outRun.diskId    = model.GetDiskId();
    outRun.status    = report.status;
    outRun.reports.push_back (std::move (report));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunBuilder::GetTestId
//
////////////////////////////////////////////////////////////////////////////////

Byte DriveRunBuilder::GetTestId (DriveTestKind kind)
{
    Byte  id = 0;



    switch (kind)
    {
        case DriveTestKind::Speed:   id = DriveSpeedTest::kTestId;   break;
        case DriveTestKind::Verify:  id = TrackVerifyTest::kTestId;  break;
        case DriveTestKind::Capture: id = TrackCaptureTest::kTestId; break;
        case DriveTestKind::Scan:    id = QuarterTrackScan::kTestId; break;
        case DriveTestKind::Stepper: id = StepperTest::kTestId;      break;
        case DriveTestKind::Alignment: id = AlignmentTest::kTestId;  break;
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunBuilder::GetSummary
//
//  A run that failed has the reason. Any other run has the summary
//  of the test, which is empty for a run that produced nothing.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveRunBuilder::GetSummary (const DriveTestPageModel & model, DriveTestKind kind)
{
    std::wstring             text;
    std::wstring             leave;
    DriveSpeedRun::Summary   speed;
    AlignmentResult          alignment;



    if (model.GetState() == DriveTestState::Failed)
    {
        text = model.GetFailureText();
    }
    else if (kind == DriveTestKind::Speed && model.GetRun().TryGetSummary (speed))
    {
        text = DriveTestPageModel::FormatSpeedSummary (speed, model.GetRun().GetRange());
    }
    else if (kind == DriveTestKind::Verify)
    {
        text = DriveTestPageModel::FormatVerifySummary (model.GetSectors());
    }
    else if (kind == DriveTestKind::Capture && model.GetState() == DriveTestState::Complete)
    {
        text = DriveTestPageModel::FormatCaptureSummary (model.GetCapture());
    }
    else if (kind == DriveTestKind::Alignment && model.GetState() == DriveTestState::Complete)
    {
        AlignmentTest::Evaluate (model.GetAlignmentRun(), alignment);

        text = TextEncoding::Utf8ToWide (alignment.isUsable ? AlignmentTest::GetSummaryText (alignment) : AlignmentTest::GetUnusableText());
    }
    else if (kind == DriveTestKind::Stepper)
    {
        text = DriveTestPageModel::FormatStepperSummary (model.GetStepperRun());
        leave = DriveTestPageModel::FormatVerifyFindings (model.GetVerifyFindings (DriveTestKind::Stepper));
        text += (text.empty() || leave.empty()) ? leave : L" " + leave;
    }

    return TextEncoding::WideToUtf8 (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunBuilder::BuildArea
//
//  A capture that did not finish has the position that was requested and
//  no image.
//
////////////////////////////////////////////////////////////////////////////////

void DriveRunBuilder::BuildArea (const DriveTestPageModel & model, DriveTestKind kind, Byte status, Byte slot, Byte drive, DiagnosticReport & outReport)
{
    TrackCaptureResult  capture;



    switch (kind)
    {
        case DriveTestKind::Speed:
            DriveSpeedTest::BuildResults (model.GetRun().GetReadings(), status, slot, drive, outReport.results, model.GetRun().GetRange());
            break;

        case DriveTestKind::Verify:
            TrackVerifyTest::BuildSavedResults (model.GetHalfSectors (1), model.GetHalfSectors (2), model.HasSecondHalf(), model.GetVerifyFindings (DriveTestKind::Verify),
                                                status, slot, drive, model.GetPatternByte(), outReport.results);
            break;

        case DriveTestKind::Capture:
            capture          = (model.GetState() == DriveTestState::Complete) ? model.GetCapture() : TrackCaptureResult {};
            capture.position = model.GetCapturePosition();

            TrackCaptureTest::BuildResults (capture, status, slot, drive, outReport.results);
            break;

        case DriveTestKind::Stepper:
            StepperTest::BuildResults (model.GetStepperRun(), status, slot, drive, outReport.results);
            break;

        case DriveTestKind::Alignment:
            AlignmentTest::BuildResults (model.GetAlignmentRun(), status, slot, drive, outReport.results);
            break;

        case DriveTestKind::Scan:
            break;
    }
}





