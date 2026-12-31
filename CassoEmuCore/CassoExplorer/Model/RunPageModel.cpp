#include "Pch.h"

#include "CassoExplorer/Model/RunPageModel.h"
#include "CassoExplorer/Model/DriveHistoryRows.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::Set
//
//  The header's line has the drive, the computer, and the result. A drive or
//  computer the catalog no longer has is given as unknown. A suite's result
//  is the first section, ahead of its steps. The surface test's steps are
//  after its results.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::Set (const DiagnosticRun & run, const Drive * drive, const Computer * computer, const std::wstring & referenceDisk)
{
    std::vector<DriveHealth>  healths;
    bool                      isSurface = SurfaceTest::FindReport (run) != nullptr;
    bool                      isResult  = false;



    m_isValid = true;
    m_header  = DriveHeaderModel();
    m_sections.clear();

    m_header.title    = GetTitleText (run);
    m_header.linkText = kGoToDriveText;

    m_header.parts.push_back (drive    != nullptr ? TextEncoding::Utf8ToWide (drive->label)    : std::wstring (L"Unknown drive"));
    m_header.parts.push_back (computer != nullptr ? TextEncoding::Utf8ToWide (computer->label) : std::wstring (L"Unknown computer"));
    m_header.parts.push_back (DriveTestTreeModel::GetRunSummary (run).status);

    for (const DiagnosticReport & report : run.reports)
    {
        m_sections.push_back (MakeSection (report, referenceDisk));

        if (report.testId == DriveSuite::kResultTestId)
        {
            m_sections.back().heading = isSurface                              ? L"Steps"
                                      : run.kind == DiagnosticRunKind::Test  ? L"Read/write test result"
                                      : run.kind == DiagnosticRunKind::Quick ? L"Quick suite result"
                                                                               : L"Full suite result";
        }

        healths.push_back (m_sections.back().health);

        isResult = report.testId == DriveSuite::kResultTestId && !isSurface;

        if (isResult)
        {
            std::rotate (m_sections.begin(), m_sections.end() - 1, m_sections.end());
        }
    }

    m_health = DriveTestTreeModel::GetWorstHealth (healths);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::SetMissing
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::SetMissing()
{
    m_isValid = false;
    m_header  = DriveHeaderModel();
    m_health  = DriveHealth::Untested;

    m_sections.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::GetTitleText
//
//  The test's name, or "Full suite" or "Quick suite" for a suite, then the date
//  and time.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RunPageModel::GetTitleText (const DiagnosticRun & run)
{
    std::wstring  what = L"Drive test";



    if (run.kind == DiagnosticRunKind::Suite)
    {
        what = L"Full suite";
    }
    else if (run.kind == DiagnosticRunKind::Quick)
    {
        what = L"Quick suite";
    }
    else if (!run.reports.empty())
    {
        switch (run.reports.front().testId)
        {
            case DriveSpeedTest::kTestId:   what = L"Speed test";         break;
            case TrackVerifyTest::kTestId:  what = L"Read/write test";  break;
            case TrackCaptureTest::kTestId: what = L"Track capture";  break;
            case StepperTest::kTestId:      what = L"Stepper test";       break;
            case AlignmentTest::kTestId:    what = L"Alignment test";     break;
            case CrossCheck::kTestId:       what = L"Cross-check";        break;
            case ReadTestData::kTestId:     what = L"Read test";          break;
            case DiskRecoveryScan::kTestId: what = L"Recovery scan";      break;
            case SurfaceTest::kTestId:      what = L"Surface test";       break;
            default:                        break;
        }
    }

    return what + L", " + DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (run.timestamp));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::MakeSection
//
//  The section of a report, by its test id. A test the page has no section
//  for has the report's summary.
//
////////////////////////////////////////////////////////////////////////////////

RunSection RunPageModel::MakeSection (const DiagnosticReport & report, const std::wstring & referenceDisk)
{
    RunSection  section;



    section.heading = L"Drive test";
    section.health  = DriveTestTreeModel::GetReportHealth (report);

    switch (report.testId)
    {
        case DriveSpeedTest::kTestId:   FillSpeed     (report, section);  break;
        case TrackVerifyTest::kTestId:  FillVerify    (report, section);  break;
        case TrackCaptureTest::kTestId: FillCapture   (report, section);  break;
        case StepperTest::kTestId:      FillStepper   (report, section);  break;
        case AlignmentTest::kTestId:    FillAlignment (report, section);  break;
        case CrossCheck::kTestId:       FillCrossCheck (report, section); break;
        case ReadTestData::kTestId:     FillReadTest  (report, section);  break;
        case DiskRecoveryScan::kTestId: FillRecovery  (report, section);  break;
        case SurfaceTest::kTestId:      FillSurface   (report, referenceDisk, section);        break;
        case DriveSuite::kCheckTestId:  FillSuiteText (L"Disk check", report, section);        break;
        case DriveSuite::kResultTestId: FillSuiteText (L"Full suite result", report, section);  break;
        default:                        section.summaryText = TextEncoding::Utf8ToWide (report.summary);  break;
    }

    //  A read test that ran can have no health, as on a copy-protected disk.
    section.healthText = (section.kind == RunSectionKind::ReadTest && section.health == DriveHealth::Untested) ? DriveHistoryRows::kNoResultText : DriveTestTreeModel::GetHealthText (section.health);

    FillOutcome (report, section);

    return section;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillSuiteText
//
//  A section of a full suite that is not a test's results: its heading, the
//  report's summary, and the steps, which are lines of a result's summary.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillSuiteText (const wchar_t * heading, const DiagnosticReport & report, RunSection & section)
{
    std::wistringstream      lines (TextEncoding::Utf8ToWide (report.summary));
    std::wstring             line;
    DriveSuiteRun::StepView  step;



    section.heading = heading;

    while (std::getline (lines, line))
    {
        if (DriveSuiteRun::TryParseStepLine (line, step))
        {
            section.steps.push_back (step);
        }
        else
        {
            section.summaryText = DriveTestPageModel::JoinLines (section.summaryText, line);
        }
    }
}





//////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillOutcome
//
//  A completed test has no outcome text, and neither does a speed test that was
//  stopped after it had a result. Any other canceled one has "Stopped." A test
//  that ended another way has the reason the run saved, or the status. A
//  summary with the same text as the outcome is left out, and an outcome the
//  summary starts with is, too. A failure's outcome is left in, and removed
//  from the start of the summary.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillOutcome (const DiagnosticReport & report, RunSection & section)
{
    DiagnosticRun  run;
    double         rpm = 0.0;



    run.status = report.status;

    switch (report.status)
    {
        case DiagnosticStatus::Complete:
            break;

        case DiagnosticStatus::Canceled:
            section.outcomeText = DriveSpeedTest::TryGetResultRpm (report, rpm) ? L"" : L"Stopped.";
            break;

        default:
            section.outcomeText = report.summary.empty() ? DriveTestTreeModel::GetRunSummary (run).status : TextEncoding::Utf8ToWide (report.summary);
            section.isFailure   = true;
            break;
    }

    if (section.isFailure && !section.steps.empty())
    {
        section.outcomeText = section.summaryText;
    }

    if (section.outcomeText == section.summaryText)
    {
        section.summaryText.clear();
    }
    else if (!section.isFailure && !section.outcomeText.empty() && section.summaryText.starts_with (section.outcomeText))
    {
        section.outcomeText.clear();
    }
    else if (section.isFailure && !section.outcomeText.empty() && section.summaryText.starts_with (section.outcomeText + L" "))
    {
        section.summaryText.erase (0, section.outcomeText.size() + 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillSpeed
//
//  The large reading is the speed the run is judged by, or the average of a run
//  with no result. The lowest, highest, and mean are the live page's summary. A
//  run saved without its range has the lowest and highest of its readings.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillSpeed (const DiagnosticReport & report, RunSection & section)
{
    HRESULT                 hr      = S_OK;
    DriveSpeedRun           run;
    DriveSpeedRun::Summary  summary;
    double                  rpm     = 0.0;
    bool                    hasMean = false;
    bool                    isTail  = false;



    section.kind      = RunSectionKind::Speed;
    section.heading   = L"Speed";
    section.hasHealth = true;
    section.rpmText   = L"-- RPM";

    hr = DriveSpeedTest::DecodeReadings (report.results, section.readings);
    CHR (hr);

    for (const SpeedReading & reading : section.readings)
    {
        run.Add (reading.timeMs, reading.rpm);
    }

    hasMean = run.TryGetSummary (summary);
    CBR (hasMean);

    isTail = report.status == DiagnosticStatus::Canceled && DriveSpeedTest::TryGetResultRpm (report, rpm);

    section.meanRpm     = isTail ? rpm : summary.mean;
    section.rpmText     = L"Average " + DriveTestPageModel::FormatRpm (section.meanRpm) + (isTail ? L" over the last 10 seconds" : L"");
    section.range       = DriveSpeedTest::DecodeRange (report.results);
    section.summaryText = DriveTestPageModel::FormatSpeedSummary (summary, section.range);
    section.range       = section.range.IsRecorded() ? section.range : SpeedRange { summary.min, summary.max };

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillVerify
//
//  The pattern is the results header's. Bit 7 of it is the neighbor-track
//  check.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillVerify (const DiagnosticReport & report, RunSection & section)
{
    static constexpr size_t   kOffsetPattern = 5;



    HRESULT                    hr          = S_OK;
    std::vector<std::wstring>  patterns    = DriveTestPageModel::GetPatternLabels();
    std::vector<VerifySector>  latest;
    VerifyFindings             findings;
    size_t                     pattern     = 0;
    bool                       hasNeighbor = false;
    bool                       isKnown     = false;



    section.kind      = RunSectionKind::Verify;
    section.heading   = L"Read/write test";
    section.hasHealth = true;

    hr = TrackVerifyTest::DecodeSectors (report.results, section.sectors);
    CHR (hr);

    pattern     = (size_t) (report.results[kOffsetPattern] & ~TrackVerifyTest::kNeighborCheckBit);
    isKnown     = pattern < patterns.size();
    CBR (isKnown);

    hasNeighbor = (report.results[kOffsetPattern] & TrackVerifyTest::kNeighborCheckBit) != 0;

    section.optionsText  = L"Pattern: " + patterns[pattern] + (hasNeighbor ? L", neighboring tracks checked" : L"");
    hr = TrackVerifyTest::DecodeLatest (report.results, latest);
    CHR (hr);

    section.summaryText  = DriveTestPageModel::FormatVerifySummary (latest);
    section.failuresText = DriveTestPageModel::FormatFailureList (latest);

    hr = TrackVerifyTest::DecodeSecondHalf (report.results, section.secondHalf, section.hasSecondHalf);
    CHR (hr);

    TrackVerifyTest::DecodeFindings (report.results, findings);

    if (section.hasSecondHalf)
    {
        TrackVerifyTest::SplitFailures (section.sectors, section.secondHalf);
        section.summaryText = DriveTestPageModel::JoinLines (section.summaryText, DriveTestPageModel::FormatHalvesSummary (section.sectors, section.secondHalf));
    }

    section.summaryText = DriveTestPageModel::JoinLines (section.summaryText, DriveTestPageModel::FormatVerifyFindings (findings));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillCapture
//
//  A capture that did not finish has no image and no summary.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillCapture (const DiagnosticReport & report, RunSection & section)
{
    HRESULT             hr      = S_OK;
    TrackCaptureResult  capture;
    bool                hasWoz  = false;



    section.kind    = RunSectionKind::Capture;
    section.heading = L"Track capture";

    hr = TrackCaptureTest::DecodeResults (report.results, capture);
    CHR (hr);

    hasWoz = !capture.woz.empty();
    CBR (hasWoz);

    section.summaryText = DriveTestPageModel::FormatCaptureSummary (capture);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillAlignment
//
//  The reads for the charts and a line for each finding, as the live page has
//  them once the test ends. A report that doesn't decode has neither.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillAlignment (const DiagnosticReport & report, RunSection & section)
{
    HRESULT  hr = S_OK;



    section.kind      = RunSectionKind::Alignment;
    section.heading   = L"Alignment test";
    section.hasHealth = true;

    hr = AlignmentTest::DecodeResults (report.results, section.alignment);
    CHR (hr);

    if (report.status == DiagnosticStatus::Complete)
    {
        section.alignmentLines = DriveTestPageModel::GetAlignmentLines (section.alignment);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillCrossCheck
//
//  The outcome, the two speeds, and the findings of each read, with the
//  labels the run saved.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillCrossCheck (const DiagnosticReport & report, RunSection & section)
{
    HRESULT           hr     = S_OK;
    CrossCheckData    data;
    CrossCheckResult  result;
    CrossCheckSide    side   = CrossCheckSide::A;
    std::wstring      labelA;
    std::wstring      labelB;



    section.kind    = RunSectionKind::CrossCheck;
    section.heading = L"Cross-check";

    hr = CrossCheck::DecodeResults (report.results, data, side);
    CHR (hr);

    CrossCheck::Evaluate (data, result);

    labelA = TextEncoding::Utf8ToWide (data.labelA);
    labelB = TextEncoding::Utf8ToWide (data.labelB);

    section.hasHealth   = result.outcome != CrossCheckOutcome::Incomplete;
    section.summaryText = CrossCheck::GetOutcomeText (result, labelA, labelB);

    if (data.hasSpeedA && data.hasSpeedB)
    {
        section.rpmText = std::format (L"{}: {:.1f} RPM. {}: {:.1f} RPM.", labelA, data.rpmA, labelB, data.rpmB);
    }

    if (data.hasReadOnB)
    {
        section.failuresText = std::format (L"{} read the disk {} wrote: {}", labelB, labelA, CrossCheck::GetReadText (result.onB));
    }

    if (data.hasReadOnA)
    {
        section.failuresText += section.failuresText.empty() ? L"" : L"\n";
        section.failuresText += std::format (L"{} read the disk {} wrote: {}", labelA, labelB, CrossCheck::GetReadText (result.onA));
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillReadTest
//
//  A test whose results can't be read has its summary.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillReadTest (const DiagnosticReport & report, RunSection & section)
{
    HRESULT  hr = S_OK;



    section.heading     = L"Read test";
    section.hasHealth   = true;
    section.summaryText = TextEncoding::Utf8ToWide (report.summary);

    hr = ReadTestData::Decode (report.results, section.readTest);
    CHR (hr);

    section.kind = RunSectionKind::ReadTest;
    section.summaryText.clear();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillRecovery
//
//  A scan whose results can't be read has its summary.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillRecovery (const DiagnosticReport & report, RunSection & section)
{
    HRESULT  hr = S_OK;



    section.heading     = L"Recovery scan";
    section.hasHealth   = true;
    section.summaryText = TextEncoding::Utf8ToWide (report.summary);

    hr = RecoveryScanData::Decode (report, section.recovery);
    CHR (hr);

    section.kind = RunSectionKind::RecoveryScan;
    section.summaryText.clear();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillSurface
//
//  The verdict, its detail, and what to do next, then a line for each track with
//  bad sectors.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillSurface (const DiagnosticReport & report, const std::wstring & referenceDisk, RunSection & section)
{
    HRESULT       hr = S_OK;
    SurfaceData   data;
    std::wstring  detail;



    section.kind        = RunSectionKind::Surface;
    section.heading     = L"Surface test";
    section.hasHealth   = true;
    section.summaryText = TextEncoding::Utf8ToWide (report.summary);

    hr = SurfaceTest::Decode (report.results, data);
    CHR (hr);

    detail              = SurfaceTest::GetDetail (data);
    section.summaryText = SurfaceTest::GetHeading (data) + L"." + (detail.empty() ? L"" : L" " + detail);
    section.summaryText = DriveTestPageModel::JoinLines (section.summaryText, SurfaceTest::GetNextText (data, referenceDisk));

    for (const SurfaceTest::Row & row : SurfaceTest::GetRows (data))
    {
        section.failuresText += section.failuresText.empty() ? L"" : L"\n";
        section.failuresText += row.name + L": " + row.value;
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunPageModel::FillStepper
//
//  The reads for the map, the tracks and positions tested, and the
//  findings, as the live page has them once the test ends.
//
////////////////////////////////////////////////////////////////////////////////

void RunPageModel::FillStepper (const DiagnosticReport & report, RunSection & section)
{
    HRESULT  hr = S_OK;



    section.kind      = RunSectionKind::Stepper;
    section.heading   = L"Stepper test";
    section.hasHealth = true;

    hr = StepperTest::DecodeResults (report.results, section.stepper);
    CHR (hr);

    section.summaryText  = DriveTestPageModel::FormatStepperSummary  (section.stepper);
    section.failuresText = DriveTestPageModel::FormatStepperFindings (section.stepper);

Error:
    return;
}
