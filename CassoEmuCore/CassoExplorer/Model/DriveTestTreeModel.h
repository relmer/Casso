#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosis.h"

struct ReadTestData;
struct RecoveryScanData;
struct StepResult;
struct AlignmentRun;
struct StepperRun;
enum class AlignLevel     : Byte;
enum class SurfaceVerdict : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHealth
//
//  The health of a drive or of one check, least serious first, so the worst of
//  several is their maximum. Untested is drawn gray.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveHealth : Byte
{
    Untested,
    Good,
    Warning,
    Bad
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestNodeKind
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestNodeKind : Byte
{
    None,
    Computer,
    Drive,
    Run,
    NotAttached,
    Disks,
    Disk,
    DiskSide,
    DiskComputer,
    DiskDrive,
    DriveDisks,
    Running
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestSelection
//
//  What a tree node id refers to. computerId is set for a computer, driveId
//  for a drive and the rows under it, and runId for a run. diskId is set for
//  every row under the Disks group, a run's included.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestSelection
{
    DriveTestNodeKind  kind = DriveTestNodeKind::None;
    std::string        computerId;
    std::string        driveId;
    std::string        runId;
    std::string        diskId;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunSummary
//
//  The date, kind, and status of one saved run, as text.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveRunSummary
{
    std::wstring  date;
    std::wstring  kind;
    std::wstring  status;
};





using DriveRunsByDrive = std::map<std::string, std::vector<DiagnosticRun>>;





////////////////////////////////////////////////////////////////////////////////
//
//  RunningTest
//
//  A test that runs on a drive, and the disk it is for when it was started for
//  one. The name is the one a saved run has, such as "read test".
//
////////////////////////////////////////////////////////////////////////////////

struct RunningTest
{
    std::string   driveId;
    std::string   diskId;
    std::wstring  name;

    bool  operator== (const RunningTest &) const = default;
};

//  The connection of each connected computer, by the computer's id.
using ComputerLinks = std::map<std::string, std::string>;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel
//
//  The drive test window's tree as data: each computer with its drives and
//  each drive with its running test and its saved runs, newest first. The runs
//  of the tests of a disk are in a separate group below the others, since
//  their results are the disk's. Then comes a Not attached group
//  of the drives on no computer, which is left out when there are none, then
//  the Disks group, which DiskTreeNodes has. A
//  computer that is not connected and a drive that is not detected are
//  dimmed, and every node can be selected. A computer row has the worst
//  health of its drives, a drive and a run have a dot for theirs, and the dot is
//  left off a computer whose drives are all untested.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTreeModel
{
public:
    static constexpr const wchar_t  *   kNotAttachedId  = L"notattached";
    static constexpr int                kNoStatusDot    = 0;

    static std::vector<DxuiTreeNode>  Build (const DiagnosticCatalogData  & catalog,
                                             const ComputerLinks          & links,
                                             const DriveRunsByDrive       & runs,
                                             const std::vector<RunningTest> & running = {});

    static std::wstring  MakeComputerNodeId (const std::string & computerId);
    static std::wstring  MakeDriveNodeId    (const std::string & driveId);
    static std::wstring  MakeRunNodeId      (const std::string & driveId, const std::string & runId);
    static std::wstring  MakeDriveDisksId   (const std::string & driveId);
    static std::wstring  MakeRunningId      (const std::string & driveId);
    static bool          TryParseNodeId     (const std::wstring & nodeId, DriveTestSelection & outSelection);

    //  The rows above a node, from the top. The group of a disk test's run is
    //  found in `runs`.
    static std::vector<std::wstring>  ListAncestors (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection, const DriveRunsByDrive & runs = {});

    //  True for a run of a test of a disk: a read test, a recovery scan, or a
    //  surface test.
    static bool  IsDiskTest (const DiagnosticRun & run);

    //  The row of a test that runs: "Running: read test".
    static DxuiTreeNode  MakeRunningNode (const std::wstring & nodeId, const RunningTest & test);

    //  The drives on a computer by position, or on no computer for an empty id.
    static std::vector<const Drive *>  GetDrivesOf (const DiagnosticCatalogData & catalog, const std::string & computerId);

    //  The label, and the connection after it in parentheses when the
    //  computer is connected; `link` is empty when it is not.
    static std::wstring  GetComputerText  (const Computer & computer, const std::string & link);
    static std::wstring  GetDriveText     (const Drive & drive);
    static std::wstring  GetRunText       (const DiagnosticRun & run);
    static std::wstring  GetTestName      (Byte testId);
    static std::wstring  GetKindName      (DriveKind kind);
    static std::wstring  GetHealthText    (DriveHealth health);

    //  The short date of the newest run; empty for no run.
    static std::wstring  GetLastTestText  (const std::vector<DiagnosticRun> & runs);
    static std::string   GetNewestRunId   (const std::vector<DiagnosticRun> & runs);

    //  "2026-12-13T10:20:30Z" as "2026-12-13 10:20", and as "Dec 13". Text
    //  that is not an ISO 8601 timestamp is returned as it is.
    static std::wstring  FormatTimestamp  (const std::string & timestamp);
    static std::wstring  GetShortDate     (const std::string & timestamp);

    //  A run's UTC timestamp in local time, "2026-12-13T02:20:30", for the
    //  two above. `zone` is null for this computer's time zone.
    static std::string   GetLocalTimestamp (const std::string & timestamp, const TIME_ZONE_INFORMATION * zone = nullptr);

    static DriveRunSummary  GetRunSummary (const DiagnosticRun & run);

    //  The health of one test's report. A report whose run did not complete
    //  is untested, except a speed test stopped after it had a result. The speed
    //  test is as GetSpeedHealth has it for DriveSpeedTest::TryGetResultRpm.
    //  The verify is good with no failures, warning when no more sectors than a track's
    //  failed, and bad beyond. The stepper test is as GetStepperHealth has
    //  it. Any other test is untested.
    static DriveHealth  GetReportHealth (const DiagnosticReport & report);

    //  Good for a speed from 298.5 to 301.5 RPM, warning from 297.3 to 302.8,
    //  and bad beyond, as the gauge's bands are.
    static DriveHealth  GetSpeedHealth (double rpm);

    //  The stepper test's health: untested with nothing tested, good with no
    //  findings, bad with a missed step, a position that can't be read, or a
    //  track 0 fault, and warning otherwise. A track's or a position's is the
    //  same for its own findings, and warning when it reads differently by
    //  direction.
    static DriveHealth  GetStepperHealth (const StepperRun & run);

    //  Good with no failure, a warning for no more failed sectors than a track
    //  has, and untested with no sector tested.
    static DriveHealth  GetVerifyHealth (const std::vector<VerifySector> & sectors);

    //  The worst finding of an alignment test, or Untested for a disk the
    //  test can't use. GetLevelHealth is a finding's level as a health.
    static DriveHealth  GetAlignmentHealth (const AlignmentRun & run);
    static DriveHealth  GetLevelHealth     (AlignLevel level);
    static DriveHealth  GetSurfaceHealth   (SurfaceVerdict verdict);
    static DriveHealth  GetReadHealth      (const ReadTestData & data);
    static DriveHealth  GetRecoveryHealth  (const RecoveryScanData & data);
    static DriveHealth  GetStepHealth      (const StepResult & result);

    //  A run is as healthy as its worst report. The latest health of a test
    //  is of the newest run that has a report of it with a result, and a
    //  drive is as healthy as the worst of the speed test's, the verify's,
    //  the stepper test's, and the alignment test's. The failures of a disk
    //  that is likely bad or bad don't count against the drive. A drive that
    //  is bad has that health whatever its latest results are, and one that
    //  is likely bad or undetermined is a warning at best.
    static DriveHealth  GetRunHealth        (const DiagnosticRun & run);
    static DriveHealth  GetLatestTestHealth (Byte testId, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis = DiskDiagnosis());
    static DriveHealth  GetDriveHealth      (const Drive & drive, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis = DiskDiagnosis());
    static DriveHealth  GetWorstHealth      (const std::vector<DriveHealth> & healths);

    //  True for a report whose failures are the disk's: a format and verify,
    //  or a stepper test that only had positions it couldn't read, on a disk
    //  that is likely bad or bad.
    static bool  IsDiskFailure (const DiagnosticRun & run, const DiagnosticReport & report, const DiskDiagnosis & diagnosis);

    static bool  IsPositionBefore (const DrivePosition & a, const DrivePosition & b);

    //  The number a tree node has for a health, and the health of a number.
    static int          GetStatusDot  (DriveHealth health);
    static DriveHealth  GetDotHealth  (int statusDot);

    //  The drive test palette, used by every drive test page, map, and dot.
    //  A track being written or read is the bright write or read color. Good
    //  is the read color faded kSettledPercent over the control background,
    //  a track written whose results haven't arrived is the write color faded
    //  the same, and a result from an earlier pass is the read color faded
    //  kEarlierPercent. Warning and bad are the theme's warning and error
    //  colors, and untested is the disabled text color.
    static constexpr int  kSettledPercent = 55;
    static constexpr int  kEarlierPercent = 25;

    static uint32_t  GetHealthColor  (DriveHealth health, const IDxuiTheme & theme);
    static uint32_t  GetWriteColor   (const IDxuiTheme & theme);
    static uint32_t  GetReadColor    (const IDxuiTheme & theme);
    static uint32_t  GetWrittenColor (const IDxuiTheme & theme);
    static uint32_t  GetEarlierColor (const IDxuiTheme & theme);
    static uint32_t  Fade            (uint32_t color, uint32_t background, int percent);

private:
    static constexpr const wchar_t  * kComputerPrefix = L"computer:";
    static constexpr const wchar_t  * kDrivePrefix    = L"drive:";
    static constexpr const wchar_t  * kRunPrefix      = L"run:";
    static constexpr const wchar_t  * kDisksPrefix    = L"drivedisks:";
    static constexpr const wchar_t  * kRunningPrefix  = L"running:";
    static constexpr wchar_t          kRunSeparator   = L'/';
    static constexpr size_t           kDateTimeChars  = 16;
    static constexpr size_t           kDateChars      = 10;
    static constexpr size_t           kMonthStart     = 5;
    static constexpr size_t           kMonthChars     = 2;
    static constexpr size_t           kDayStart       = 8;
    static constexpr size_t           kDayChars       = 2;
    static constexpr int              kMonthsInYear   = 12;

    static constexpr uint32_t  kWriteArgb = 0xFF3E7EBF;
    static constexpr uint32_t  kReadArgb  = 0xFF2EA043;

    static DxuiTreeNode  BuildDriveNode    (const Drive & drive, const DriveRunsByDrive & runs, const DiskDiagnosis & diagnosis, const std::vector<RunningTest> & running);
    static DxuiTreeNode  BuildComputerNode (const DiagnosticCatalogData & catalog, const Computer & computer, const std::string & link, const DriveRunsByDrive & runs, const DiskDiagnosis & diagnosis, const std::vector<RunningTest> & running);
};
