#include "Pch.h"

#include "CassoLink/Diagnostics/HealthReport.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "Core/TextEncoding.h"





static constexpr size_t           s_kOffsetPattern  = 5;
static constexpr const wchar_t  * s_kInvalid        = L"\\/:*?\"<>|";
static constexpr const wchar_t  * s_kSpaces         = L" \t";
static constexpr wchar_t          s_kFirstPrintable = L' ';






static constexpr const char  * s_kpszStyle =
    ":root { color-scheme: light; }\n"
    "body { margin: 0; background: #ffffff; color: #1b1b1b; font: 14px/1.45 \"Segoe UI\", Arial, sans-serif; }\n"
    "main { max-width: 760px; margin: 0 auto; padding: 28px 24px 40px; }\n"
    "h1 { font-size: 24px; margin: 0 0 12px; }\n"
    "h2 { font-size: 17px; margin: 28px 0 6px; padding-bottom: 4px; border-bottom: 1px solid #c9c9c9; }\n"
    "h3 { font-size: 14px; margin: 16px 0 4px; }\n"
    "table { border-collapse: collapse; width: 100%; }\n"
    "th, td { text-align: left; padding: 5px 10px 5px 0; vertical-align: top; }\n"
    "th { width: 190px; font-weight: 600; color: #444444; }\n"
    "table.list th, table.list td { width: auto; border-bottom: 1px solid #e0e0e0; }\n"
    ".badge { display: inline-block; padding: 0 10px; border-radius: 10px; font-weight: 600; border: 1px solid; }\n"
    ".good { color: #14602b; background: #e3f4e8; border-color: #14602b; }\n"
    ".warning { color: #7a5400; background: #fff1c2; border-color: #7a5400; }\n"
    ".bad { color: #a3190f; background: #fde7e5; border-color: #a3190f; }\n"
    ".untested { color: #4d4d4d; background: #eeeeee; border-color: #8a8a8a; }\n"
    ".note, .meta, footer { color: #4d4d4d; }\n"
    ".meta { margin: 0 0 8px; }\n"
    ".chart, .grid { display: block; margin: 10px 0; max-width: 100%; height: auto; }\n"
    ".chart text, .grid text { font: 11px \"Segoe UI\", Arial, sans-serif; fill: #444444; }\n"
    ".band { fill: #d9efdf; }\n"
    ".axis { stroke: #8a8a8a; stroke-width: 1; }\n"
    ".nominal { stroke: #14602b; stroke-width: 1; stroke-dasharray: 4 3; }\n"
    ".line { fill: none; stroke: #1f3a5f; stroke-width: 1.5; }\n"
    ".dot { fill: #1f3a5f; }\n"
    ".ok { fill: #4caf68; }\n"
    ".fail { fill: #d64535; }\n"
    ".cross { stroke: #ffffff; stroke-width: 2; }\n"
    ".notrun { fill: #e4e4e4; }\n"
    ".warn { fill: #e8a317; }\n"
    ".bandbad { fill: #fde7e5; }\n"
    ".bandwarn { fill: #fff1c2; }\n"
    ".movein { fill: #1b1b1b; }\n"
    ".moveout { fill: none; stroke: #1b1b1b; stroke-width: 1.5; }\n"
    "footer { margin-top: 32px; font-size: 12px; border-top: 1px solid #c9c9c9; padding-top: 8px; }\n"
    "@media print { main { max-width: none; padding: 0; } * { -webkit-print-color-adjust: exact; print-color-adjust: exact; } }\n";





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::Build
//
//  The drive's health is the same as in the tree. A test kind with no conclusive run has a line stating that,
//  except the raw track capture, which has no section then.
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::Build (
    const DiagnosticCatalogData      & catalog,
    const Drive                      & drive,
    const std::vector<DiagnosticRun> & runs,
    size_t                             unreadableRuns,
    const std::string                & madeAt,
    const std::string                & version,
    const DiskDiagnosis              & diagnosis,
    ReportScope                        scope)
{
    std::string            out;
    Latest                 speed   = FindLatest (DriveSpeedTest::kTestId,   runs, diagnosis);
    Latest                 verify  = FindLatest (TrackVerifyTest::kTestId,  runs, diagnosis);
    Latest                 capture = FindLatest (TrackCaptureTest::kTestId, runs, diagnosis);
    Latest                 stepper = FindLatest (StepperTest::kTestId,      runs, diagnosis);
    Latest                 align   = FindLatest (AlignmentTest::kTestId,    runs, diagnosis);
    Latest                 cross   = FindLatest (CrossCheck::kTestId,       runs, diagnosis);
    Latest                 read    = FindLatest (ReadTestData::kTestId,     runs, diagnosis);
    Latest                 recover = FindLatest (DiskRecoveryScan::kTestId, runs, diagnosis);
    Latest                 surface = FindLatest (SurfaceTest::kTestId,      runs, diagnosis);
    DriveHealth            health  = DriveTestTreeModel::GetDriveHealth (drive, runs, diagnosis);
    std::set<std::string>  listed;



    for (const Latest & latest : { speed, verify, capture, stepper, align, cross, read, recover, surface })
    {
        if (latest.run != nullptr)
        {
            listed.insert (latest.run->id);
        }
    }

    AppendHead (out, drive, scope);
    AppendSummary (out, catalog, drive, health);
    AppendVerification (out, runs, diagnosis);
    AppendDisks (out, catalog, drive, runs, diagnosis);

    if (runs.empty())
    {
        out += "<p class=\"note\">No tests have been run on this drive.</p>\n";
    }
    else
    {
        AppendSpeed (out, speed);
        AppendVerify (out, verify);
        AppendStepper (out, stepper);
        AppendAlignment (out, align);
        AppendCrossCheck (out, cross);
        AppendReadTest (out, read, runs);
        AppendRecovery (out, recover);
        AppendSurface (out, surface, catalog);
        AppendCapture (out, capture);
    }

    AppendRecent (out, runs, listed);
    AppendFooter (out, unreadableRuns, madeAt, version);

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::IsConclusive
//
//  A report that completed and has a result to judge. A capture has one when
//  it has an image. A speed test ends when the user stops it, so its result
//  is all that counts.
//
////////////////////////////////////////////////////////////////////////////////

bool HealthReport::IsConclusive (const DiagnosticReport & report)
{
    HRESULT             hr           = S_OK;
    TrackCaptureResult  capture;
    bool                isConclusive = false;
    bool                isEnded      = report.status == DiagnosticStatus::Complete || report.testId == DriveSpeedTest::kTestId;



    BAIL_OUT_IF (!isEnded, S_OK);

    if (report.testId == TrackCaptureTest::kTestId)
    {
        hr = TrackCaptureTest::DecodeResults (report.results, capture);
        CHR (hr);

        isConclusive = !capture.woz.empty();
    }
    else
    {
        isConclusive = DriveTestTreeModel::GetReportHealth (report) != DriveHealth::Untested;
    }

Error:
    return isConclusive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::FindLatest
//
//  The newest run that has a conclusive report of the test, and the report.
//  Both are null when no run qualifies. A run that failed because of its disk
//  is the latest only when there is no other.
//
////////////////////////////////////////////////////////////////////////////////

HealthReport::Latest HealthReport::FindLatest (Byte testId, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    Latest  latest;



    for (const DiagnosticRun & run : runs)
    {
        for (const DiagnosticReport & report : run.reports)
        {
            bool  isCandidate = report.testId == testId && IsConclusive (report);
            bool  isDisk      = isCandidate && DriveTestTreeModel::IsDiskFailure (run, report, diagnosis);
            bool  isSameRun   = latest.run == &run;
            bool  isNewer     = latest.run == nullptr || (run.timestamp >= latest.run->timestamp && !isSameRun);
            bool  isWorse     = isSameRun && isCandidate && (Byte) DriveTestTreeModel::GetReportHealth (report) > (Byte) DriveTestTreeModel::GetReportHealth (*latest.report);
            bool  isBetter    = (isDisk == latest.isDisk) ? isNewer || isWorse : latest.run == nullptr || latest.isDisk;



            if (isCandidate && isBetter)
            {
                latest.run    = &run;
                latest.report = &report;
                latest.isDisk = isDisk;
            }
        }
    }

    return latest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendHead
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendHead (std::string & out, const Drive & drive, ReportScope scope)
{
    out += "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n";
    out += "<title>" + GetTitle (scope) + " - " + EscapeHtml (drive.label) + "</title>\n";
    out += "<style>\n";
    out += s_kpszStyle;
    out += "</style>\n</head>\n<body>\n<main>\n<h1>" + GetTitle (scope) + "</h1>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendSummary
//
//  A drive that is on no computer has no computer or model.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendSummary (std::string & out, const DiagnosticCatalogData & catalog, const Drive & drive, DriveHealth health)
{
    const Computer  * computer = nullptr;
    std::string       none     = "Not attached";



    for (const Computer & each : catalog.computers)
    {
        computer = (each.id == drive.computerId && !drive.computerId.empty()) ? &each : computer;
    }

    out += "<table>\n";
    out += Row ("Drive",          EscapeHtml (drive.label));
    out += Row ("Kind",           EscapeHtml (Utf8Of (DriveTestTreeModel::GetKindName (drive.kind))));
    out += Row ("Position",       EscapeHtml (MakePositionText (drive)));
    out += Row ("Computer",       (computer != nullptr) ? EscapeHtml (computer->label) : none);
    out += Row ("Computer model", (computer != nullptr) ? EscapeHtml (computer->model) : none);
    out += Row ("Overall health", MakeBadge (health));
    out += "</table>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendSectionHead
//
//  The test's title, then the date and kind of its run and its health.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendSectionHead (std::string & out, const char * title, const Latest & latest, DriveHealth health)
{
    out += std::format ("<h2>{}</h2>\n", title);
    out += "<p class=\"meta\">" + MakeDateText (latest.run->timestamp) + ", " + MakeRunKindText (*latest.run);

    if (health != DriveHealth::Untested || (latest.report->testId != TrackCaptureTest::kTestId && latest.report->testId != ReadTestData::kTestId))
    {
        out += ". Result: " + MakeBadge (health);
    }

    out += "</p>\n";

    if (latest.isDisk)
    {
        out += "<p class=\"note\">These failures are the disk's, so they don't count against the drive.</p>\n";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendSpeed
//
//  The speed the health is judged by, the lowest and highest of the whole run,
//  the readings as a chart, and the bands of the health. A run saved without
//  its range has the lowest and highest of its saved readings.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendSpeed (std::string & out, const Latest & latest)
{
    HRESULT                    hr       = S_OK;
    std::vector<SpeedReading>  readings;
    SpeedRange                 range;
    double                     rpm      = 0.0;
    double                     lowest   = 0.0;
    double                     highest  = 0.0;
    double                     seconds  = 0.0;
    bool                       hasRun   = latest.run != nullptr;



    if (!hasRun)
    {
        out += "<h2>Speed test</h2>\n<p class=\"note\">No completed speed test.</p>\n";
        BAIL_OUT_IF (true, S_OK);
    }

    AppendSectionHead (out, "Speed test", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = DriveSpeedTest::DecodeReadings (latest.report->results, readings);
    CHRF (hr, out += "<p class=\"note\">The readings of this run couldn't be read.</p>\n");

    lowest  = readings.front().rpm;
    highest = readings.front().rpm;
    seconds = (double) readings.back().timeMs / kMsPerSecond;

    for (const SpeedReading & reading : readings)
    {
        lowest  = (std::min) (lowest,  reading.rpm);
        highest = (std::max) (highest, reading.rpm);
    }

    range = DriveSpeedTest::DecodeRange (latest.report->results);

    if (range.IsRecorded())
    {
        lowest  = range.lowest;
        highest = range.highest;
    }

    DriveSpeedTest::TryGetResultRpm (*latest.report, rpm);

    out += "<table>\n";
    out += Row (latest.report->status == DiagnosticStatus::Canceled ? "Average over the last 10 seconds" : "Average speed", std::format ("{:.1f} RPM", rpm));
    out += Row ("Lowest speed",  std::format ("{:.1f} RPM", lowest));
    out += Row ("Highest speed", std::format ("{:.1f} RPM", highest));
    out += Row ("Readings",      std::format ("{} over {:.0f} seconds", readings.size(), seconds));
    out += "</table>\n";

    AppendSpeedChart (out, readings);

    out += "<p class=\"note\">Good is an average from 298.5 to 301.5 RPM. Warning is from 297.3 to 302.8 RPM. Bad is outside that.</p>\n";

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::MapY
//
//  The chart's y for a speed, with `high` at the top of the plot.
//
////////////////////////////////////////////////////////////////////////////////

double HealthReport::MapY (double rpm, double low, double high)
{
    double  plotHeight = (double) (kChartHeight - kChartTop - kChartBottom);



    return (double) kChartTop + (high - rpm) / (high - low) * plotHeight;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendSpeedChart
//
//  The readings against time, over the bands of the speed's health. The speed axis has the
//  range from 290 to 310 RPM, and wider when a reading is outside it. A
//  point is drawn for the last reading, since a run of one reading has no
//  line.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendSpeedChart (std::string & out, const std::vector<SpeedReading> & readings)
{
    struct Band
    {
        double        low;
        double        high;
        const char  * style;
    };

    double       low      = (double) kChartMinRpm;
    double       high     = (double) kChartMaxRpm;
    double       plotW    = (double) (kChartWidth - kChartLeft - kChartRight);
    double       span     = 1.0;
    double       bottom   = (double) (kChartHeight - kChartBottom);
    size_t       step     = 1;
    std::string  points;
    double       lastX    = 0.0;
    double       lastY    = 0.0;
    double       top      = 0.0;



    for (const SpeedReading & reading : readings)
    {
        low  = (std::min) (low,  std::floor (reading.rpm) - 1.0);
        high = (std::max) (high, std::ceil  (reading.rpm) + 1.0);
        span = (std::max) (span, (double) reading.timeMs);
    }

    step = (readings.size() + kMaxChartPoints - 1) / kMaxChartPoints;

    for (size_t index = 0; index < readings.size(); index += step)
    {
        lastX   = (double) kChartLeft + (double) readings[index].timeMs / span * plotW;
        lastY   = MapY (readings[index].rpm, low, high);
        points += std::format ("{:.1f},{:.1f} ", lastX, lastY);
    }

    out += std::format ("<svg class=\"chart\" viewBox=\"0 0 {} {}\" width=\"{}\" height=\"{}\" role=\"img\" aria-label=\"Drive speed over the run\">\n",
                        kChartWidth, kChartHeight, kChartWidth, kChartHeight);
    out += "<title>Drive speed in RPM over the run</title>\n";

    for (const Band & band : { Band { low, high, "bandbad" }, Band { DriveSuite::kYellowLowRpm, DriveSuite::kYellowHighRpm, "bandwarn" }, Band { DriveSuite::kGreenLowRpm, DriveSuite::kGreenHighRpm, "band" } })
    {
        top  = MapY (band.high, low, high);
        out += std::format ("<rect class=\"{}\" x=\"{}\" y=\"{:.1f}\" width=\"{:.0f}\" height=\"{:.1f}\"/>\n", band.style, kChartLeft, top, plotW, MapY (band.low, low, high) - top);
    }

    out += std::format ("<line class=\"nominal\" x1=\"{}\" y1=\"{:.1f}\" x2=\"{}\" y2=\"{:.1f}\"/>\n",
                        kChartLeft, MapY ((double) kChartNominalRpm, low, high), kChartWidth - kChartRight, MapY ((double) kChartNominalRpm, low, high));
    out += std::format ("<line class=\"axis\" x1=\"{}\" y1=\"{}\" x2=\"{}\" y2=\"{:.0f}\"/>\n", kChartLeft, kChartTop, kChartLeft, bottom);
    out += std::format ("<line class=\"axis\" x1=\"{}\" y1=\"{:.0f}\" x2=\"{}\" y2=\"{:.0f}\"/>\n", kChartLeft, bottom, kChartWidth - kChartRight, bottom);
    out += std::format ("<polyline class=\"line\" points=\"{}\"/>\n", points);
    out += std::format ("<circle class=\"dot\" cx=\"{:.1f}\" cy=\"{:.1f}\" r=\"3\"/>\n", lastX, lastY);
    out += std::format ("<text x=\"{}\" y=\"{:.1f}\" text-anchor=\"end\">{:.0f}</text>\n", kChartLeft - kLabelInset, MapY (high, low, high) + kLabelInset + 1, high);
    out += std::format ("<text x=\"{}\" y=\"{:.1f}\" text-anchor=\"end\">{}</text>\n", kChartLeft - kLabelInset, MapY ((double) kChartNominalRpm, low, high) + kLabelInset + 1, kChartNominalRpm);
    out += std::format ("<text x=\"{}\" y=\"{:.1f}\" text-anchor=\"end\">{:.0f}</text>\n", kChartLeft - kLabelInset, MapY (low, low, high) + kLabelInset + 1, low);
    out += std::format ("<text x=\"{}\" y=\"{}\">0 s</text>\n", kChartLeft, kChartHeight - kLabelInset);
    out += std::format ("<text x=\"{}\" y=\"{}\" text-anchor=\"end\">{:.0f} s</text>\n", kChartWidth - kChartRight, kChartHeight - kLabelInset, span / kMsPerSecond);
    out += "</svg>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendVerify
//
//  The pattern, the sectors that passed, the failing sectors by kind and the
//  grid of tracks and sectors.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendVerify (std::string & out, const Latest & latest)
{
    HRESULT                    hr          = S_OK;
    std::vector<VerifySector>  sectors;
    std::vector<VerifySector>  secondHalf;
    std::vector<VerifySector>  latestResults;
    VerifyTotals               totals;
    VerifyTotals               halfTotals;
    VerifyFindings             findings;
    std::vector<std::wstring>  patterns    = DriveTestPageModel::GetPatternLabels();
    std::string                diagnosis;
    bool                       hasHalf     = false;
    size_t                     pattern     = 0;
    bool                       hasNeighbor = false;
    bool                       hasRun      = latest.run != nullptr;
    bool                       isKnown     = false;



    if (!hasRun)
    {
        out += "<h2>Read/write test</h2>\n<p class=\"note\">No completed read/write test.</p>\n";
        BAIL_OUT_IF (true, S_OK);
    }

    AppendSectionHead (out, "Read/write test", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = TrackVerifyTest::DecodeSectors (latest.report->results, sectors);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    hr = TrackVerifyTest::DecodeLatest (latest.report->results, latestResults);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    TrackVerifyTest::ComputeTotals (latestResults, totals);

    hr = TrackVerifyTest::DecodeSecondHalf (latest.report->results, secondHalf, hasHalf);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    TrackVerifyTest::ComputeTotals (secondHalf, halfTotals);
    TrackVerifyTest::DecodeFindings (latest.report->results, findings);

    pattern     = (size_t) (latest.report->results[s_kOffsetPattern] & ~TrackVerifyTest::kNeighborCheckBit);
    hasNeighbor = (latest.report->results[s_kOffsetPattern] & TrackVerifyTest::kNeighborCheckBit) != 0;
    isKnown     = pattern < patterns.size();

    out += "<table>\n";
    out += Row ("Pattern",                      isKnown ? Utf8Of (patterns[pattern]) : std::string ("Unknown"));
    out += Row ("Neighboring tracks checked",   hasNeighbor ? "Yes" : "No");
    out += Row ("Sectors passed",               std::format ("{} of {}", totals.sectorsTested - totals.sectorsFailed, totals.sectorsTested));
    out += Row ("Failures across all passes",   std::format ("{}", totals.totalFailures));

    if (hasHalf)
    {
        out += Row ("Sectors passed, each half a sector later", std::format ("{} of {}", halfTotals.sectorsPassed, halfTotals.sectorsTested));
    }

    if (findings.cause != FailureCause::None)
    {
        diagnosis = Utf8Of (DriveTestPageModel::FormatFailureCause (findings));

        //  A run with no disk ID isn't in the disks' section, which has the
        //  request.
        if (findings.cause == FailureCause::Undetermined && latest.run->diskId.empty())
        {
            diagnosis += std::string (" ") + DiskDiagnosisText::kSecondDiskText;
        }

        out += Row ("Diagnosis", EscapeHtml (diagnosis));
    }

    out += Row ("Coating wearing off",          findings.isOxideShedding ? "More sectors failed on each pass, on tracks that passed at first" : "No");
    out += Row ("Disk left formatted as",       FormatLeave (findings));
    out += "</table>\n";

    AppendVerifyCounts (out, totals);
    AppendVerifyGrid (out, sectors, hasHalf ? "Tracks and sectors, in their original places" : "Tracks and sectors");

    if (hasHalf)
    {
        AppendVerifyGrid (out, secondHalf, "Tracks and sectors, each half a sector later");
    }

    AppendFailures (out, latestResults);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::FormatLeave
//
//  The format the run left the disk in, with its volume, or how that pass
//  ended when it didn't verify.
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::FormatLeave (const VerifyFindings & findings)
{
    std::string  format = Utf8Of (DriveTestPageModel::GetLeaveFormatName (findings.leaveFormat));
    std::string  text;



    switch (findings.formatOutcome)
    {
        case VerifyFormatOutcome::Ready:
            text = findings.leaveFormat == VerifyLeaveFormat::ProDos ? std::format ("{}, volume /{}", format, findings.volumeName)
                                                                      : std::format ("{}, volume {}", format, findings.volumeNumber);
            break;

        case VerifyFormatOutcome::Failed:
            text = std::format ("{}, but the pass failed", format);
            break;

        case VerifyFormatOutcome::NotRun:
            text = "Not formatted";
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendVerifyCounts
//
//  The sectors that failed on any pass, by the kind of the latest failure.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendVerifyCounts (std::string & out, const VerifyTotals & totals)
{
    out += "<h3>Failed sectors by type</h3>\n<table class=\"list\">\n";
    out += Row ("Missing sector",       std::format ("{}", totals.missing));
    out += Row ("Bad address checksum", std::format ("{}", totals.badAddressChecksum));
    out += Row ("Bad data checksum",    std::format ("{}", totals.badDataChecksum));
    out += Row ("No data field",        std::format ("{}", totals.noDataField));
    out += Row ("Data mismatch",        std::format ("{}", totals.dataMismatch));
    out += Row ("Failed after the next track was written",       std::format ("{}", totals.neighborDamage));
    out += Row ("Misread once after the next track was written", std::format ("{}", totals.neighborMisread));
    out += "</table>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendVerifyGrid
//
//  A column for each track and a row for each sector. A failing sector has a
//  cross as well as its color, and has its result as its title.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendVerifyGrid (std::string & out, const std::vector<VerifySector> & sectors, const char * heading)
{
    int  width  = kGridLeft + TrackVerifyTest::kTrackCount * kCellPitch;
    int  height = kGridTop + TrackVerifyTest::kSectorsPerTrack * kCellPitch;
    int  x      = 0;
    int  y      = 0;



    out += std::format ("<h3>{}</h3>\n", heading);
    out += std::format ("<svg class=\"grid\" viewBox=\"0 0 {} {}\" width=\"{}\" height=\"{}\" role=\"img\" aria-label=\"Result of each sector on each track\">\n", width, height, width, height);
    out += "<title>Result of each sector on each track</title>\n";

    for (int track = 0; track < TrackVerifyTest::kTrackCount; track += kGridLabelStep)
    {
        out += std::format ("<text x=\"{}\" y=\"{}\">{}</text>\n", kGridLeft + track * kCellPitch, kLabelBaseline, track);
    }

    for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector += kSectorLabelStep)
    {
        out += std::format ("<text x=\"0\" y=\"{}\">{}</text>\n", kGridTop + sector * kCellPitch + kSectorLabelBaseline, sector);
    }

    for (const VerifySector & sector : sectors)
    {
        x = kGridLeft + sector.track * kCellPitch;
        y = kGridTop + sector.sector * kCellPitch;

        if (sector.result == VerifyResult::NotTested)
        {
            out += std::format ("<rect class=\"notrun\" x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\"/>\n", x, y, kCellSize, kCellSize);
        }
        else if (!TrackVerifyTest::IsFailure (sector.result))
        {
            out += std::format ("<rect class=\"ok\" x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\"/>\n", x, y, kCellSize, kCellSize);
        }
        else
        {
            out += std::format ("<rect class=\"fail\" x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\"><title>Track {}, sector {}: {}</title></rect>\n",
                                x, y, kCellSize, kCellSize, sector.track, sector.sector, Utf8Of (DriveTestPageModel::GetResultText (sector.result)));
            out += std::format ("<path class=\"cross\" d=\"M{} {} L{} {} M{} {} L{} {}\"/>\n",
                                x + kCrossInset, y + kCrossInset, x + kCellSize - kCrossInset, y + kCellSize - kCrossInset,
                                x + kCellSize - kCrossInset, y + kCrossInset, x + kCrossInset, y + kCellSize - kCrossInset);
        }
    }

    out += "</svg>\n";
    out += "<p class=\"note\">Tracks run left to right and sectors top to bottom. Green is a sector that passed. "
           "Red with a cross is a sector that failed. Gray is a sector that wasn't tested.</p>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendFailures
//
//  A line for each sector that failed on any pass, up to kMaxFailureLines
//  and a count of the rest.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendFailures (std::string & out, const std::vector<VerifySector> & sectors)
{
    size_t  listed = 0;
    size_t  rest   = 0;



    for (const VerifySector & sector : sectors)
    {
        if (!TrackVerifyTest::HasFailure (sector))
        {
            continue;
        }

        if (listed == 0)
        {
            out += "<h3>Failed sectors</h3>\n<ul>\n";
        }

        if (listed == kMaxFailureLines)
        {
            rest++;
            continue;
        }

        out += std::format ("<li>{}</li>\n", EscapeHtml (Utf8Of (DriveTestPageModel::FormatFailure (sector))));
        listed++;
    }

    if (listed == 0)
    {
        out += "<p>No failed sectors.</p>\n";
        return;
    }

    if (rest > 0)
    {
        out += std::format ("<li>and {} more</li>\n", rest);
    }

    out += "</ul>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendCapture
//
//  No section for a drive that has no capture.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendCapture (std::string & out, const Latest & latest)
{
    HRESULT             hr      = S_OK;
    TrackCaptureResult  capture;
    bool                hasRun  = latest.run != nullptr;



    BAIL_OUT_IF (!hasRun, S_OK);

    AppendSectionHead (out, "Track capture", latest, DriveHealth::Untested);

    hr = TrackCaptureTest::DecodeResults (latest.report->results, capture);
    CHRF (hr, out += "<p class=\"note\">The capture of this run couldn't be read.</p>\n");

    out += "<p>" + EscapeHtml (Utf8Of (DriveTestPageModel::FormatCaptureSummary (capture))) + "</p>\n";

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendVerification
//
//  Whether the drive is verified, and for one that isn't, a line with the
//  state of each result that it needs.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendVerification (std::string & out, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    DriveVerificationStatus  status  = DriveVerification::Evaluate (runs, diagnosis);



    if (status.IsVerified())
    {
        out += "<p class=\"meta\">Verification: <span class=\"badge good\">Verified</span></p>\n";
        return;
    }

    out += "<p class=\"meta\">Verification: <span class=\"badge untested\">Not verified</span></p>\n<ul>\n";

    for (const std::wstring & line : DriveVerification::GetRequirementLines (status))
    {
        out += "<li>" + EscapeHtml (Utf8Of (line)) + "</li>\n";
    }

    out += "</ul>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendDisks
//
//  The verdict of the drive and of each disk the runs are on, the runs
//  behind each one, the run each one requests, and the disk's failures in
//  the drive. There is no section when no disk with an ID has been tested.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendDisks (std::string & out, const DiagnosticCatalogData & catalog, const Drive & drive, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    const DiagnosisVerdict    driveVerdict = diagnosis.GetDriveVerdict (drive.id);
    std::vector<std::string>  diskIds;
    bool                      isDiskBlamed = false;
    bool                      isDriveBad   = (Byte) driveVerdict.verdict >= (Byte) DiskVerdict::LikelyBad;
    bool                      hasFailures  = false;



    for (const std::string & diskId : diagnosis.GetDisksOf (drive.id))
    {
        bool  isIncluded = std::any_of (runs.begin(), runs.end(), [&diskId] (const DiagnosticRun & run) { return run.diskId == diskId; });
        bool  isFailing  = !diagnosis.GetFailures (drive.id, diskId).empty();



        if (isIncluded)
        {
            diskIds.push_back (diskId);
        }

        hasFailures  = hasFailures  || isFailing;
        isDiskBlamed = isDiskBlamed || (isFailing && diagnosis.IsDiskBlamed (diskId));
    }

    if (diskIds.empty())
    {
        return;
    }

    out += "<h2>Disk or drive</h2>\n";
    out += "<h3>" + EscapeHtml (drive.label) + "</h3>\n";

    AppendVerdict (out, catalog, driveVerdict, DiskDiagnosisText::GetVerdictText (driveVerdict.verdict, hasFailures, isDiskBlamed));
    AppendResults (out, catalog, "Runs used for this verdict", driveVerdict.runIds, diagnosis);

    for (const std::string & diskId : diskIds)
    {
        const DiagnosisVerdict    verdict  = diagnosis.GetDiskVerdict (diskId);
        std::vector<std::string>  failures = diagnosis.GetFailures (drive.id, diskId);
        const TestDisk          * disk     = nullptr;



        for (const TestDisk & each : catalog.disks)
        {
            disk = (each.id == diskId) ? &each : disk;
        }

        out += "<h3>" + EscapeHtml (DiskDiagnosisText::GetDiskLabel (catalog, diskId)) + ((disk != nullptr && disk->isReference) ? " (reference disk)" : "") + "</h3>\n";

        AppendVerdict (out, catalog, verdict, DiskDiagnosisText::GetVerdictText (verdict.verdict, !failures.empty(), isDriveBad));
        AppendResults (out, catalog, "Runs used for this verdict", verdict.runIds, diagnosis);
        AppendResults (out, catalog, "Failures in this drive",  failures,       diagnosis);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendVerdict
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendVerdict (std::string & out, const DiagnosticCatalogData & catalog, const DiagnosisVerdict & verdict, const std::string & text)
{
    std::string   request = DiskDiagnosisText::FormatRequest (catalog, verdict);
    const char  * style   = "untested";



    switch (verdict.verdict)
    {
        case DiskVerdict::Bad:          style = "bad";      break;
        case DiskVerdict::LikelyBad:    style = "warning";  break;
        case DiskVerdict::Undetermined: style = "untested"; break;
        case DiskVerdict::None:         style = "untested"; break;
    }

    out += std::format ("<p class=\"meta\">Verdict: <span class=\"badge {}\">{}</span></p>\n", style, EscapeHtml (text));

    if (!request.empty())
    {
        out += "<p>" + EscapeHtml (request) + "</p>\n";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendResults
//
//  A line for each run: its date, then the disk, the drive, and the places
//  that failed.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendResults (std::string & out, const DiagnosticCatalogData & catalog, const char * heading, const std::vector<std::string> & runIds, const DiskDiagnosis & diagnosis)
{
    if (runIds.empty())
    {
        return;
    }

    out += std::format ("<p class=\"meta\">{}</p>\n<ul>\n", heading);

    for (const std::string & runId : runIds)
    {
        const DiskRunResult  * result = diagnosis.FindResult (runId);



        if (result != nullptr)
        {
            out += "<li>" + MakeDateText (result->timestamp) + ": " + EscapeHtml (DiskDiagnosisText::FormatResult (catalog, *result)) + "</li>\n";
        }
    }

    out += "</ul>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendStepper
//
//  The findings of the latest stepper test, and a map of its positions: a
//  column for each track and a row for each quarter. A cell is green for a
//  position that read right, yellow for one that is off, red for one that
//  failed, and gray for one not tested, and has its result as its title.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendStepper (std::string & out, const Latest & latest)
{
    HRESULT      hr  = S_OK;
    StepperRun   run;
    std::string  text;



    if (latest.run == nullptr)
    {
        out += "<h2>Stepper test</h2>\n<p class=\"note\">No completed stepper test.</p>\n";
        return;
    }

    AppendSectionHead (out, "Stepper test", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = StepperTest::DecodeResults (latest.report->results, run);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    out += "<p>" + EscapeHtml (Utf8Of (DriveTestPageModel::FormatStepperSummary (run))) + "</p>\n";

    text = Utf8Of (DriveTestPageModel::FormatStepperFindings (run));

    for (size_t at = 0, end = 0; at < text.size(); at = end + 1)
    {
        end = text.find ('\n', at);
        end = (end == std::string::npos) ? text.size() : end;

        out += "<p>" + EscapeHtml (text.substr (at, end - at)) + "</p>\n";
    }

    AppendStepperMap (out, run);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendStepperMap
//
//  Track 0 is on the left and the whole track at the top. A cell is the
//  position's result when stage 1 tested it, and the whole track's result at
//  the top when only stage 0 did.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendStepperMap (std::string & out, const StepperRun & run)
{
    int          width    = kMapLeft + StepperTest::kTrackCount * kCellPitch;
    int          height   = kMapTop + StepperTest::kPositionsPerTrack * kCellPitch;
    int          position = 0;
    int          x        = 0;
    int          y        = 0;
    DriveHealth  health   = DriveHealth::Untested;
    const char * cls      = "notrun";



    out += std::format ("<svg class=\"grid\" viewBox=\"0 0 {} {}\" width=\"{}\" height=\"{}\" role=\"img\" aria-label=\"Result of each stepper position\">\n", width, height, width, height);
    out += "<title>Result of each stepper position</title>\n";

    for (int track = 0; track < StepperTest::kTrackCount; track += kMapLabelStep)
    {
        out += std::format ("<text x=\"{}\" y=\"{}\">{}</text>\n", kMapLeft + track * kCellPitch, kLabelBaseline, track);
    }

    for (int quarter = 0; quarter < StepperTest::kPositionsPerTrack; quarter++)
    {
        out += std::format ("<text x=\"0\" y=\"{}\">.{:02}</text>\n", kMapTop + quarter * kCellPitch + kSectorLabelBaseline, quarter * 100 / StepperTest::kPositionsPerTrack);

        for (int track = 0; track < StepperTest::kTrackCount; track++)
        {
            position = track * StepperTest::kPositionsPerTrack + quarter;
            health   = DriveHealth::Untested;

            if ((size_t) position < run.positions.size() && run.positions[(size_t) position].isTested)
            {
                health = DriveTestTreeModel::GetStepHealth (run.positions[(size_t) position]);
            }
            else if (quarter == 0 && (size_t) track < run.tracks.size())
            {
                health = DriveTestTreeModel::GetStepHealth (run.tracks[(size_t) track]);
            }

            cls = (health == DriveHealth::Good) ? "ok" : (health == DriveHealth::Warning) ? "warn" : (health == DriveHealth::Bad) ? "fail" : "notrun";
            x   = kMapLeft + track * kCellPitch;
            y   = kMapTop + quarter * kCellPitch;

            out += std::format ("<rect class=\"{}\" x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\"><title>Track {}, quarter .{:02}: {}</title></rect>\n",
                                cls, x, y, kCellSize, kCellSize, track, quarter * 100 / StepperTest::kPositionsPerTrack, Utf8Of (DriveTestTreeModel::GetHealthText (health)));
        }
    }

    out += "</svg>\n";
    out += "<p class=\"note\">Tracks run left to right and the four quarters of a track top to bottom. Green is a position that passed, "
           "yellow is one with a warning, and red is one that failed. Gray is a position that wasn't tested.</p>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendAlignment
//
//  A line for each finding with its health, and a chart for each test track.
//  A disk the test can't use has that one line, and no chart.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendAlignment (std::string & out, const Latest & latest)
{
    HRESULT          hr     = S_OK;
    AlignmentRun     run;
    AlignmentResult  result;
    DriveHealth      health = DriveHealth::Untested;



    if (latest.run == nullptr)
    {
        out += "<h2>Alignment test</h2>\n<p class=\"note\">No completed alignment test.</p>\n";
        return;
    }

    AppendSectionHead (out, "Alignment test", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = AlignmentTest::DecodeResults (latest.report->results, run);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    AlignmentTest::Evaluate (run, result);

    out += "<table>\n";

    for (const AlignFinding & finding : result.findings)
    {
        health = DriveTestTreeModel::GetLevelHealth (finding.level);

        out += Row (finding.kind == AlignFindingKind::Centering     ? "Centering"
                  : finding.kind == AlignFindingKind::Repeatability ? "Repeatability"
                                                                    : "Track 0",
                    MakeBadge (health) + " " + EscapeHtml (AlignmentTest::GetFindingText (finding)));
    }

    out += "</table>\n";

    AppendAlignmentChart (out, run);

    out += "<p class=\"note\">Each row is a track. A mark is the head's position error there, in quarter tracks: 0 is centered, negative is outward, "
           "and positive is inward. A dot is after the head moved inward, and a ring is after it moved outward.</p>\n";

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendAlignmentChart
//
//  The head's position error at each test track, over bands for the limits
//  of the centering finding. An error past the range is at the chart's edge,
//  and a track not read has no mark.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendAlignmentChart (std::string & out, const AlignmentRun & run)
{
    struct Band
    {
        double        limit;
        const char  * style;
    };

    constexpr Band  kBands[] =
    {
        { (double) kAlignRange,              "bandbad"  },
        { AlignmentTest::kOffCenterRedLimit, "bandwarn" },
        { AlignmentTest::kCenteredLimit,     "band"     },
    };
    double          center   = (kAlignLeft + kAlignWidth - kAlignRight) / 2.0;
    double          stepW    = (kAlignWidth - kAlignLeft - kAlignRight) / (2.0 * kAlignRange);
    int             bottom   = kAlignTop + (int) AlignmentTest::kTrackCount * kAlignRowHeight;
    int             height   = bottom + kAlignBottom;
    double          quarters = 0.0;
    double          x        = 0.0;
    int             y        = 0;



    out += std::format ("<svg class=\"chart\" viewBox=\"0 0 {} {}\" width=\"{}\" height=\"{}\" role=\"img\" aria-label=\"Head position error by track\">\n",
                        kAlignWidth, height, kAlignWidth, height);
    out += "<title>Head position error by track</title>\n";

    for (const Band & band : kBands)
    {
        out += std::format ("<rect class=\"{}\" x=\"{:.1f}\" y=\"{}\" width=\"{:.1f}\" height=\"{}\"/>\n",
                            band.style, center - band.limit * stepW, kAlignTop, 2.0 * band.limit * stepW, bottom - kAlignTop);
    }

    for (int quarter = -kAlignRange; quarter <= kAlignRange; quarter++)
    {
        x    = center + quarter * stepW;
        out += std::format ("<line class=\"{}\" x1=\"{:.1f}\" y1=\"{}\" x2=\"{:.1f}\" y2=\"{}\"/>\n", quarter == 0 ? "nominal" : "axis", x, kAlignTop, x, bottom);
        out += std::format ("<text x=\"{:.1f}\" y=\"{}\" text-anchor=\"middle\">{}</text>\n", x, bottom + kAlignLabelStep, quarter == 0 ? std::string ("0") : std::format ("{:+}", quarter));
    }

    out += std::format ("<text x=\"{:.1f}\" y=\"{}\" text-anchor=\"middle\">Head position error, in quarter tracks</text>\n", center, bottom + 2 * kAlignLabelStep);

    for (size_t index = 0; index < AlignmentTest::kTrackCount; index++)
    {
        y    = kAlignTop + (int) index * kAlignRowHeight + kAlignRowHeight / 2;
        out += std::format ("<text x=\"0\" y=\"{}\">Track {}</text>\n", y + kLabelInset + 1, AlignmentTest::kTestTracks[index]);

        for (bool isMovingIn : { true, false })
        {
            if (index < run.tracks.size() && AlignmentTest::TryGetTrackOffset (run.tracks[index], isMovingIn, quarters))
            {
                x    = center + std::clamp (quarters, (double) -kAlignRange, (double) kAlignRange) * stepW;
                out += std::format ("<circle class=\"{}\" cx=\"{:.1f}\" cy=\"{}\" r=\"{}\"/>\n", isMovingIn ? "movein" : "moveout", x, y, isMovingIn ? kAlignDotRadius : kAlignRingRadius);
            }
        }
    }

    out += "</svg>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendCrossCheck
//
//  No section for a drive that has no cross-check.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendCrossCheck (std::string & out, const Latest & latest)
{
    HRESULT           hr     = S_OK;
    CrossCheckData    data;
    CrossCheckResult  result;
    CrossCheckSide    side   = CrossCheckSide::A;
    bool              hasRun = latest.run != nullptr;



    BAIL_OUT_IF (!hasRun, S_OK);

    AppendSectionHead (out, "Cross-check", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = CrossCheck::DecodeResults (latest.report->results, data, side);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    CrossCheck::Evaluate (data, result);

    out += "<p>" + EscapeHtml (Utf8Of (CrossCheck::GetOutcomeText (result, TextEncoding::Utf8ToWide (data.labelA), TextEncoding::Utf8ToWide (data.labelB)))) + "</p>\n";

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendReadTest
//
//  No section for a drive that has no read test. A disk that had errors and
//  later passed a format and verify on this drive has a line for it, since the
//  errors were then the recording's.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendReadTest (std::string & out, const Latest & latest, const std::vector<DiagnosticRun> & runs)
{
    HRESULT       hr     = S_OK;
    ReadTestData  data;
    bool          hasRun = latest.run != nullptr;



    BAIL_OUT_IF (!hasRun, S_OK);

    AppendSectionHead (out, "Read test", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = ReadTestData::Decode (latest.report->results, data);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    out += "<p>" + EscapeHtml (Utf8Of (ReadTestVerdict::GetHeading (data) + L". " + ReadTestVerdict::GetDetail (data))) + "</p>\n<ul>\n";

    for (const ReadTestVerdict::Row & row : ReadTestVerdict::GetRows (data))
    {
        if (data.GetCounts().HasError())
        {
            out += "<li>" + EscapeHtml (Utf8Of (row.name + L": " + row.value)) + "</li>\n";
        }
    }

    out += "</ul>\n";

    if (data.GetCounts().HasError() && HasLaterVerifyPass (*latest.run, runs))
    {
        out += "<p>This disk later passed the read/write test, so the errors were most likely in the old recording and not damage to the disk.</p>\n";
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendRecovery
//
//  No section for a drive that has no recovery scan.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendRecovery (std::string & out, const Latest & latest)
{
    HRESULT           hr     = S_OK;
    RecoveryScanData  data;
    bool              hasRun = latest.run != nullptr;



    BAIL_OUT_IF (!hasRun, S_OK);

    AppendSectionHead (out, "Recovery scan", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = RecoveryScanData::Decode (*latest.report, data);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    out += "<p>" + EscapeHtml (Utf8Of (RecoveryScanVerdict::GetHeading (data) + L". " + RecoveryScanVerdict::GetDetail (data))) + "</p>\n<ul>\n";

    for (const RecoveryScanVerdict::Row & row : RecoveryScanVerdict::GetRows (data))
    {
        out += "<li>" + EscapeHtml (Utf8Of (row.name + L": " + row.value)) + "</li>\n";
    }

    out += "</ul>\n";

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendSurface
//
//  No section for a drive that has no surface test.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendSurface (std::string & out, const Latest & latest, const DiagnosticCatalogData & catalog)
{
    HRESULT       hr     = S_OK;
    SurfaceData   data;
    std::wstring  next;
    bool          hasRun = latest.run != nullptr;



    BAIL_OUT_IF (!hasRun, S_OK);

    AppendSectionHead (out, "Surface test", latest, DriveTestTreeModel::GetReportHealth (*latest.report));

    hr = SurfaceTest::Decode (latest.report->results, data);
    CHRF (hr, out += "<p class=\"note\">The results of this run couldn't be read.</p>\n");

    out += "<p>" + EscapeHtml (Utf8Of (SurfaceTest::GetHeading (data) + L". " + SurfaceTest::GetDetail (data))) + "</p>\n<ul>\n";

    for (const SurfaceTest::Row & row : SurfaceTest::GetRows (data))
    {
        out += "<li>" + EscapeHtml (Utf8Of (row.name + L": " + row.value)) + "</li>\n";
    }

    out += "</ul>\n";

    next = SurfaceTest::GetNextText (data, TextEncoding::Utf8ToWide (DiskDiagnosisText::GetReferenceLabel (catalog)));

    if (!next.empty())
    {
        out += "<p>" + EscapeHtml (Utf8Of (next)) + "</p>\n";
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::HasLaterVerifyPass
//
//  Whether the disk of a run, by its ID, passed a format and verify after it.
//
////////////////////////////////////////////////////////////////////////////////

bool HealthReport::HasLaterVerifyPass (const DiagnosticRun & run, const std::vector<DiagnosticRun> & runs)
{
    bool  hasPass = false;



    for (const DiagnosticRun & each : runs)
    {
        bool  isLater = !run.diskId.empty() && each.diskId == run.diskId && each.timestamp > run.timestamp;

        for (const DiagnosticReport & report : each.reports)
        {
            hasPass = hasPass || (isLater && report.testId == TrackVerifyTest::kTestId && DriveTestTreeModel::GetReportHealth (report) == DriveHealth::Good);
        }
    }

    return hasPass;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendRecent
//
//  The runs that are not a test's latest, newest first, up to kMaxRecentRuns.
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendRecent (std::string & out, const std::vector<DiagnosticRun> & runs, const std::set<std::string> & listed)
{
    std::vector<const DiagnosticRun *>  others;



    for (const DiagnosticRun & run : runs)
    {
        if (!listed.contains (run.id))
        {
            others.push_back (&run);
        }
    }

    std::stable_sort (others.begin(), others.end(), [] (const DiagnosticRun * a, const DiagnosticRun * b)
    {
        return a->timestamp > b->timestamp;
    });

    out += "<h2>Other recent runs</h2>\n";

    if (others.empty())
    {
        out += "<p class=\"note\">No other runs.</p>\n";
        return;
    }

    out += "<table class=\"list\">\n<tr><th>Date</th><th>Test</th><th>Status</th></tr>\n";

    for (size_t index = 0; index < (std::min) (others.size(), kMaxRecentRuns); index++)
    {
        out += "<tr><td>" + MakeDateText (others[index]->timestamp) + "</td><td>" + MakeRunKindText (*others[index]) + "</td><td>" + MakeRunStatus (*others[index]) + "</td></tr>\n";
    }

    out += "</table>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::AppendFooter
//
////////////////////////////////////////////////////////////////////////////////

void HealthReport::AppendFooter (std::string & out, size_t unreadableRuns, const std::string & madeAt, const std::string & version)
{
    out += "<footer>\n";

    if (unreadableRuns > 0)
    {
        out += std::format ("<p>{} saved {} couldn't be read and {} not in this report.</p>\n",
                            unreadableRuns, unreadableRuns == 1 ? "run" : "runs", unreadableRuns == 1 ? "is" : "are");
    }

    out += "<p>Report made " + MakeDateText (madeAt) + " by Casso Drive Test " + EscapeHtml (version) + ".</p>\n";
    out += "</footer>\n</main>\n</body>\n</html>\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::MakeBadge
//
//  The health as a word in a colored badge, so color is not the only sign.
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::MakeBadge (DriveHealth health)
{
    const char  * style = "untested";



    switch (health)
    {
        case DriveHealth::Untested: style = "untested"; break;
        case DriveHealth::Good:     style = "good";     break;
        case DriveHealth::Warning:  style = "warning";  break;
        case DriveHealth::Bad:      style = "bad";      break;
    }

    return std::format ("<span class=\"badge {}\">{}</span>", style, Utf8Of (DriveTestTreeModel::GetHealthText (health)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::MakeDateText
//
//  "2026-12-13 10:20 UTC", escaped.
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::MakeDateText (const std::string & timestamp)
{
    return EscapeHtml (Utf8Of (DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (timestamp))));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::MakeRunKindText
//
//  "Full suite" or "Quick suite" for a suite, and the test's name for a run of
//  one test.
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::MakeRunKindText (const DiagnosticRun & run)
{
    std::string  text = "Test";



    if (run.kind == DiagnosticRunKind::Suite)
    {
        text = "Full suite";
    }
    else if (run.kind == DiagnosticRunKind::Quick)
    {
        text = "Quick suite";
    }
    else if (!run.reports.empty())
    {
        switch (run.reports.front().testId)
        {
            case DriveSpeedTest::kTestId:   text = "Speed test";         break;
            case TrackVerifyTest::kTestId:  text = "Read/write test";  break;
            case TrackCaptureTest::kTestId: text = "Track capture";  break;
            case StepperTest::kTestId:      text = "Stepper test";       break;
            case AlignmentTest::kTestId:    text = "Alignment test";     break;
            case CrossCheck::kTestId:       text = "Cross-check";        break;
            case ReadTestData::kTestId:     text = "Read test";          break;
            case DiskRecoveryScan::kTestId: text = "Recovery scan";      break;
            case SurfaceTest::kTestId:      text = "Surface test";       break;
            default:                        break;
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::MakeRunStatus
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::MakeRunStatus (const DiagnosticRun & run)
{
    return EscapeHtml (Utf8Of (DriveTestTreeModel::GetRunSummary (run).status));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::MakePositionText
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::MakePositionText (const Drive & drive)
{
    return drive.computerId.empty() ? std::string ("Not attached") : DriveAssignment::GetPositionLabel (drive.position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::Utf8Of
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::Utf8Of (const std::wstring & text)
{
    return TextEncoding::WideToUtf8 (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::Row
//
//  A row of a two-column table. The value is HTML.
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::Row (const char * name, const std::string & escapedValue)
{
    return std::format ("<tr><th>{}</th><td>{}</td></tr>\n", name, escapedValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::EscapeHtml
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::EscapeHtml (const std::string & text)
{
    std::string  escaped;



    escaped.reserve (text.size());

    for (char ch : text)
    {
        switch (ch)
        {
            case '&':  escaped += "&amp;";  break;
            case '<':  escaped += "&lt;";   break;
            case '>':  escaped += "&gt;";   break;
            case '"':  escaped += "&quot;"; break;
            case '\'': escaped += "&#39;";  break;
            default:   escaped += ch;       break;
        }
    }

    return escaped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::string HealthReport::GetTitle (ReportScope scope)
{
    return (scope == ReportScope::Run) ? "Drive test report" : "Drive summary report";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::GetDefaultFileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HealthReport::GetDefaultFileName (const std::string & machine, const std::string & drive, const std::wstring & when, ReportScope scope)
{
    std::wstring  name;



    for (const std::string & label : { machine, drive })
    {
        std::wstring  text = GetFileNameText (label);

        if (!text.empty())
        {
            name += text + L" - ";
        }
    }

    name += (scope == ReportScope::Run) ? L"Test Report " : L"Summary Report ";

    return name + when + L".html";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport::GetFileNameText
//
//  A character that is not allowed in a file name, or a control character, is
//  replaced by an underscore, after the slashes of a model such as the //c or
//  the /// are replaced by the letter I. The spaces at the ends are removed.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HealthReport::GetFileNameText (const std::string & label)
{
    constexpr size_t  kModelSlashes = 2;
    std::wstring      text          = TextEncoding::Utf8ToWide (label);
    size_t            first         = text.find_first_not_of (s_kSpaces);
    size_t            last          = text.find_last_not_of (s_kSpaces);
    size_t            start         = 0;
    size_t            end           = 0;



    text = (first == std::wstring::npos) ? std::wstring() : text.substr (first, last - first + 1);

    for (start = text.find (L'/'); start != std::wstring::npos; start = text.find (L'/', end))
    {
        end = (std::min) (text.find_first_not_of (L'/', start), text.size());

        if (end - start >= kModelSlashes)
        {
            std::fill (text.begin() + start, text.begin() + end, L'I');
        }
    }

    for (wchar_t & ch : text)
    {
        if (ch < s_kFirstPrintable || std::wstring (s_kInvalid).find (ch) != std::wstring::npos)
        {
            ch = L'_';
        }
    }

    return text;
}





