#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckReason.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::Get
//
////////////////////////////////////////////////////////////////////////////////

DriveCheckReason DriveCheckReasons::Get (const DiagnosticReport & report)
{
    HRESULT           hr     = S_OK;
    DriveCheckReason  reason;



    switch (report.testId)
    {
        case DriveSpeedTest::kTestId:  hr = GetSpeed     (report, reason);  break;
        case StepperTest::kTestId:     hr = GetStepper   (report, reason);  break;
        case TrackVerifyTest::kTestId: hr = GetVerify    (report, reason);  break;
        case AlignmentTest::kTestId:   hr = GetAlignment (report, reason);  break;
        default:                                                            break;
    }

    return SUCCEEDED (hr) ? reason : DriveCheckReason();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::GetSpeed
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckReasons::GetSpeed (const DiagnosticReport & report, DriveCheckReason & outReason)
{
    double  rpm    = 0.0;
    double  limit  = 0.0;
    bool    isLow  = false;
    bool    isGood = false;



    if (!DriveSpeedTest::TryGetResultRpm (report, rpm))
    {
        return S_OK;
    }

    isLow  = rpm < DriveSuite::kNominalRpm;
    limit  = isLow ? DriveSuite::kGreenLowRpm : DriveSuite::kGreenHighRpm;
    isGood = DriveSuite::ClassifySpeed (rpm) == DriveSuiteStepState::Passed;

    outReason.summary = std::format (L"{:.1f} RPM", rpm);

    if (!isGood)
    {
        outReason.summary += std::format (L", which is too {}. The {} limit is {:.1f} RPM.", isLow ? L"slow" : L"fast", isLow ? L"lower" : L"upper", limit);
        outReason.nextStep = std::format (L"Run the speed test and adjust the drive's speed to between {:.1f} and {:.1f} RPM.", DriveSuite::kTargetLowRpm, DriveSuite::kTargetHighRpm);
    }

    outReason.details = GetSpeedDetails (rpm);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::GetSpeedDetails
//
//  The recommended range with its midpoint, then how far the speed is from the
//  midpoint.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveCheckReasons::GetSpeedDetails (double rpm)
{
    double        percent = (rpm - DriveSuite::kNominalRpm) / DriveSuite::kNominalRpm * kPercent;
    std::wstring  offset  = std::format (L"{:.2f}", std::abs (percent));
    std::wstring  text    = std::format (L"Recommended: {:.1f} to {:.1f} RPM, midpoint {:.1f} RPM.\n", DriveSuite::kTargetLowRpm, DriveSuite::kTargetHighRpm, DriveSuite::kNominalRpm);



    if (offset == L"0.00")
    {
        text += L"This drive's speed is at the midpoint.";
    }
    else
    {
        text += std::format (L"This drive is {}% {} than the midpoint.", offset, percent < 0 ? L"slower" : L"faster");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::GetStepper
//
//
//  Tracks that can't be read may be the disk's fault. Any other finding is about
//  how the head moves.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckReasons::GetStepper (const DiagnosticReport & report, DriveCheckReason & outReason)
{
    HRESULT                    hr       = S_OK;
    StepperRun                 run;
    std::vector<StepFinding>   findings;
    std::vector<std::wstring>  lines;
    bool                       isDisk   = true;



    hr = StepperTest::DecodeResults (report.results, run);
    CHR (hr);

    BAIL_OUT_IF (!StepperTest::HasTested (run), S_OK);

    StepperTest::FindFindings (run, findings);

    for (const StepFinding & finding : findings)
    {
        lines.push_back (TextEncoding::NarrowToWide (StepperTest::GetFindingText (finding)) + L".");

        isDisk = isDisk && finding.kind == StepFindingKind::Unreadable;
    }

    if (lines.empty())
    {
        outReason.summary = TextEncoding::NarrowToWide (StepperTest::GetHealthyText()) + L".";
        outReason.details = outReason.summary;
    }
    else
    {
        outReason.summary  = lines.front();
        outReason.summary += (lines.size() == 1) ? L"" : (lines.size() == 2) ? L" There is 1 more finding." : std::format (L" There are {} more findings.", lines.size() - 1);
        outReason.details  = JoinLines (lines);
        outReason.nextStep = isDisk ? kOtherDisk : kRails;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::GetVerify
//
//
//  The sectors that failed on the latest pass. When every sector passed on it,
//  the ones that failed on an earlier pass.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckReasons::GetVerify (const DiagnosticReport & report, DriveCheckReason & outReason)
{
    HRESULT                    hr      = S_OK;
    std::vector<VerifySector>  sectors;
    VerifyTotals               totals;
    std::set<int>              failed;
    std::set<int>              retried;
    int                        failing = 0;
    int                        earlier = 0;
    std::wstring               where;



    hr = TrackVerifyTest::DecodeSectors (report.results, sectors);
    CHR (hr);

    TrackVerifyTest::ComputeTotals (sectors, totals);

    BAIL_OUT_IF (totals.sectorsTested == 0, S_OK);

    failing = totals.sectorsTested - totals.sectorsPassed;

    for (const VerifySector & sector : sectors)
    {
        if (sector.result != VerifyResult::Pass && sector.result != VerifyResult::NotTested)
        {
            failed.insert (sector.track);
        }

        if (sector.failures > 0)
        {
            retried.insert (sector.track);
            earlier++;
        }
    }

    where = ReadTestVerdict::GetTracksText (failing > 0 ? std::vector<int> (failed.begin(), failed.end()) : std::vector<int> (retried.begin(), retried.end()));

    if (!where.empty())
    {
        where[0] = (wchar_t) towlower (where[0]);
    }

    if (failing > 0)
    {
        outReason.summary  = std::format (L"{} of {} sectors failed, on {}.", failing, totals.sectorsTested, where);
        outReason.nextStep = kOtherDisk;
    }
    else if (earlier > 0)
    {
        outReason.summary  = std::format (L"{} {} on one pass and passed on a later one, on {}.", earlier, earlier == 1 ? L"sector failed" : L"sectors failed", where);
        outReason.nextStep = kOtherDisk;
    }
    else
    {
        outReason.summary = std::format (L"All {} sectors passed.", totals.sectorsTested);
    }

    outReason.details = outReason.summary;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::GetAlignment
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveCheckReasons::GetAlignment (const DiagnosticReport & report, DriveCheckReason & outReason)
{
    HRESULT                    hr     = S_OK;
    AlignmentRun               run;
    AlignmentResult            result;
    std::vector<std::wstring>  lines;



    hr = AlignmentTest::DecodeResults (report.results, run);
    CHR (hr);

    AlignmentTest::Evaluate (run, result);

    for (const AlignFinding & finding : result.findings)
    {
        if (result.isUsable && finding.level != AlignLevel::Green)
        {
            lines.push_back (GetFindingText (finding));
        }
    }

    if (lines.empty())
    {
        outReason.summary = TextEncoding::NarrowToWide (AlignmentTest::GetSummaryText (result));
        outReason.details = outReason.summary;
    }
    else
    {
        outReason.summary  = lines.front();
        outReason.details  = JoinLines (lines);
        outReason.nextStep = kOtherDrive;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::GetFindingText
//
//
//  A finding that isn't good, with the limit it passed.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveCheckReasons::GetFindingText (const AlignFinding & finding)
{
    double        offset = std::abs (finding.quarterSteps);
    std::wstring  text   = TextEncoding::NarrowToWide (AlignmentTest::GetFindingText (finding)) + L".";



    if (finding.isMeasured && finding.kind == AlignFindingKind::Centering)
    {
        text = std::format (L"The head is about {:.1f} quarter tracks too far {}. The limit is {:.1f}.", offset, finding.quarterSteps > 0 ? L"inward" : L"outward", AlignmentTest::kCenteredLimit);
    }
    else if (finding.isMeasured && finding.kind == AlignFindingKind::Repeatability)
    {
        text = std::format (L"The head stops about {:.1f} quarter tracks apart when it moves inward and outward. The limit is {:.1f}.", offset, AlignmentTest::kRepeatLimit);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCheckReasons::JoinLines
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveCheckReasons::JoinLines (const std::vector<std::wstring> & lines)
{
    std::wstring  text;



    for (const std::wstring & line : lines)
    {
        text += (text.empty() ? L"" : L"\n") + line;
    }

    return text;
}
