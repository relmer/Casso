#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReportScope
//
//  A report of all of a drive's runs, or of one run alone.
//
////////////////////////////////////////////////////////////////////////////////

enum class ReportScope : Byte
{
    Drive,
    Run,
};





////////////////////////////////////////////////////////////////////////////////
//
//  HealthReport
//
//  One drive's health as a single HTML file with an inline style and
//  SVG, no script, and no reference to anything outside the file. The report
//  has the drive's label, kind, position, and computer, its overall health,
//  whether it is verified and what it lacks, the newest conclusive run of
//  each test with the numbers and a chart or a map, the
//  drive's other recent runs, and the date the report was made and the
//  Casso version.
//
//  A conclusive run is a completed one with a result to judge. A canceled or
//  failed run has no result, so it is listed with the recent runs and has no
//  part in the health. Every label is escaped. Health is a color and a
//  word beside it.
//
//  The report is text. Writing it to a file is the caller's.
//
////////////////////////////////////////////////////////////////////////////////

class HealthReport
{
public:
    static constexpr size_t  kMaxRecentRuns = 20;

    //  The report as UTF-8. `unreadableRuns` is the number of saved runs of
    //  the drive that could not be read, and is stated when it is not zero.
    //  `madeAt` is an ISO 8601 UTC timestamp. `diagnosis` is from the runs of
    //  every drive, since a disk may have failed in another one. A failure of
    //  a disk that is likely bad or bad is under the disk, and in its test's
    //  section only when the test has no other run. `scope` selects the title.
    static std::string  Build (const DiagnosticCatalogData  & catalog,
                               const Drive                  & drive,
                               const std::vector<DiagnosticRun> & runs,
                               size_t                         unreadableRuns,
                               const std::string            & madeAt,
                               const std::string            & version,
                               const DiskDiagnosis          & diagnosis = DiskDiagnosis(),
                               ReportScope                    scope     = ReportScope::Drive);

    //  "Drive summary report", or "Drive test report" for one run.
    static std::string  GetTitle (ReportScope scope);

    //  "<machine> - <drive> - Summary Report <when>.html", or "Test Report"
    //  for one run. An empty label is left out.
    static std::wstring  GetDefaultFileName (const std::string & machine, const std::string & drive, const std::wstring & when, ReportScope scope);

    //  The label with // as II and /// as III, and each other character that a
    //  file name cannot have replaced by an underscore.
    static std::wstring  GetFileNameText (const std::string & label);

    //  The text with &, <, >, and both quotes as entities.
    static std::string  EscapeHtml (const std::string & text);

private:
    static constexpr size_t  kMaxFailureLines     = 40;
    static constexpr size_t  kMaxChartPoints      = 600;
    static constexpr int     kChartWidth          = 560;
    static constexpr int     kChartHeight         = 160;
    static constexpr int     kChartLeft           = 44;
    static constexpr int     kChartRight          = 12;
    static constexpr int     kChartTop            = 10;
    static constexpr int     kChartBottom         = 24;
    static constexpr int     kChartMinRpm         = 290;
    static constexpr int     kChartMaxRpm         = 310;
    static constexpr int     kChartNominalRpm     = 300;
    static constexpr double  kMsPerSecond         = 1000.0;
    static constexpr int     kCellSize            = 14;
    static constexpr int     kCellPitch           = 15;
    static constexpr int     kGridLeft            = 30;
    static constexpr int     kGridTop             = 18;
    static constexpr int     kGridLabelStep       = 5;
    static constexpr int     kSectorLabelStep     = 5;
    static constexpr int     kLabelBaseline       = 12;
    static constexpr int     kSectorLabelBaseline = 12;
    static constexpr int     kLabelInset          = 3;
    static constexpr int     kCrossInset          = 3;
    static constexpr int     kMapLeft             = 30;
    static constexpr int     kMapTop              = 18;
    static constexpr int     kMapLabelStep        = 5;
    static constexpr int     kAlignWidth          = 560;
    static constexpr int     kAlignLeft           = 56;
    static constexpr int     kAlignRight          = 12;
    static constexpr int     kAlignTop            = 4;
    static constexpr int     kAlignBottom         = 34;
    static constexpr int     kAlignLabelStep      = 14;
    static constexpr int     kAlignRowHeight      = 18;
    static constexpr int     kAlignRange          = 2;      // quarter tracks to each side of center
    static constexpr int     kAlignDotRadius      = 3;
    static constexpr int     kAlignRingRadius     = 6;

    struct Latest
    {
        const DiagnosticRun     * run    = nullptr;
        const DiagnosticReport  * report = nullptr;
        bool                      isDisk = false;    // the failures are the disk's
    };

    static Latest  FindLatest   (Byte testId, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis);
    static bool    IsConclusive (const DiagnosticReport & report);

    static void  AppendHead         (std::string & out, const Drive & drive, ReportScope scope);
    static void  AppendSummary      (std::string & out, const DiagnosticCatalogData & catalog, const Drive & drive, DriveHealth health);
    static void  AppendSpeed        (std::string & out, const Latest & latest);
    static void  AppendVerify       (std::string & out, const Latest & latest);
    static void  AppendCapture      (std::string & out, const Latest & latest);
    static void  AppendStepper      (std::string & out, const Latest & latest);
    static void  AppendAlignment    (std::string & out, const Latest & latest);
    static void  AppendCrossCheck   (std::string & out, const Latest & latest);
    static void  AppendReadTest     (std::string & out, const Latest & latest, const std::vector<DiagnosticRun> & runs);
    static void  AppendRecovery     (std::string & out, const Latest & latest);
    static void  AppendSurface      (std::string & out, const Latest & latest, const DiagnosticCatalogData & catalog);
    static bool  HasLaterVerifyPass (const DiagnosticRun & run, const std::vector<DiagnosticRun> & runs);
    static void  AppendVerification (std::string & out, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis);

    static void  AppendDisks    (std::string & out, const DiagnosticCatalogData & catalog, const Drive & drive, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis);
    static void  AppendVerdict  (std::string & out, const DiagnosticCatalogData & catalog, const DiagnosisVerdict & verdict, const std::string & text);
    static void  AppendResults  (std::string & out, const DiagnosticCatalogData & catalog, const char * heading, const std::vector<std::string> & runIds, const DiskDiagnosis & diagnosis);

    static void  AppendStepperMap     (std::string & out, const StepperRun & run);
    static void  AppendAlignmentChart (std::string & out, const AlignmentRun & run);
    static void  AppendRecent         (std::string & out, const std::vector<DiagnosticRun> & runs, const std::set<std::string> & listed);
    static void  AppendFooter         (std::string & out, size_t unreadableRuns, const std::string & madeAt, const std::string & version);

    static void         AppendSectionHead  (std::string & out, const char * title, const Latest & latest, DriveHealth health);
    static void         AppendSpeedChart   (std::string & out, const std::vector<SpeedReading> & readings);
    static void         AppendVerifyGrid   (std::string & out, const std::vector<VerifySector> & sectors, const char * heading);
    static std::string  FormatLeave        (const VerifyFindings & findings);
    static void         AppendFailures     (std::string & out, const std::vector<VerifySector> & sectors);
    static void         AppendVerifyCounts (std::string & out, const VerifyTotals & totals);

    static std::string  MakeBadge        (DriveHealth health);
    static std::string  MakeDateText     (const std::string & timestamp);
    static std::string  MakeRunKindText  (const DiagnosticRun & run);
    static std::string  MakeRunStatus    (const DiagnosticRun & run);
    static std::string  MakePositionText (const Drive & drive);
    static std::string  Utf8Of           (const std::wstring & text);
    static std::string  Row              (const char * name, const std::string & escapedValue);
    static double       MapY             (double rpm, double low, double high);
};
