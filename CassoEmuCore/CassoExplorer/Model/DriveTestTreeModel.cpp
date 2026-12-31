#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Model/DriveVerification.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





static constexpr const wchar_t  * s_kMonthNames[] =
{
    L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
    L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::Build
//
//  Each computer in the catalog's order, with its drives by position, then
//  the Not attached group, when there are drives on no computer, then the Disks
//  group.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTreeNode> DriveTestTreeModel::Build (
    const DiagnosticCatalogData    & catalog,
    const ComputerLinks            & links,
    const DriveRunsByDrive         & runs,
    const std::vector<RunningTest> & running)
{
    std::vector<DxuiTreeNode>   roots;
    DxuiTreeNode                notAttached;
    std::vector<const Drive *>  unattached = GetDrivesOf (catalog, std::string());
    const DiskDiagnosis         diagnosis  = DiskDiagnosis::Build (runs, catalog);



    for (const Computer & computer : catalog.computers)
    {
        auto  found = links.find (computer.id);



        roots.push_back (BuildComputerNode (catalog, computer, (found != links.end()) ? found->second : std::string(), runs, diagnosis, running));
    }

    if (!unattached.empty())
    {
        notAttached.id        = kNotAttachedId;
        notAttached.label     = L"Not attached";
        notAttached.secondary = true;

        for (const Drive * drive : unattached)
        {
            notAttached.children.push_back (BuildDriveNode (*drive, runs, diagnosis, running));
        }

        roots.push_back (std::move (notAttached));
    }

    DiskTreeNodes::Append (catalog, runs, roots, running);

    return roots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::BuildComputerNode
//
//  A computer that has no link is not connected, and is dimmed. Its dot is the
//  worst health of its drives, and none when they are all untested.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode DriveTestTreeModel::BuildComputerNode (
    const DiagnosticCatalogData    & catalog,
    const Computer                 & computer,
    const std::string              & link,
    const DriveRunsByDrive         & runs,
    const DiskDiagnosis            & diagnosis,
    const std::vector<RunningTest> & running)
{
    DxuiTreeNode              node;
    std::vector<DriveHealth>  healths;
    DriveHealth               worst = DriveHealth::Untested;



    node.id        = MakeComputerNodeId (computer.id);
    node.label     = GetComputerText (computer, link);
    node.dimmed    = link.empty();
    node.iconGlyph = s_kpszMdl2ThisPc;

    for (const Drive * drive : GetDrivesOf (catalog, computer.id))
    {
        auto  found = runs.find (drive->id);



        node.children.push_back (BuildDriveNode (*drive, runs, diagnosis, running));
        healths.push_back (GetDriveHealth (*drive, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>(), diagnosis));
    }

    worst           = GetWorstHealth (healths);
    node.statusDot  = (worst == DriveHealth::Untested) ? kNoStatusDot : GetStatusDot (worst);

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::BuildDriveNode
//
//
//  A drive's row, its running test, and its runs, newest first. The runs of
//  disk tests are in a group at the end. A drive that is not detected is
//  dimmed.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode DriveTestTreeModel::BuildDriveNode (
    const Drive                    & drive,
    const DriveRunsByDrive         & runs,
    const DiskDiagnosis            & diagnosis,
    const std::vector<RunningTest> & running)
{
    DxuiTreeNode                        node;
    DxuiTreeNode                        disks;
    auto                                found     = runs.find (drive.id);
    const std::vector<DiagnosticRun>  * driveRuns = (found != runs.end()) ? &found->second : nullptr;
    std::vector<const DiagnosticRun *>  ordered;



    node.id         = MakeDriveNodeId (drive.id);
    node.label      = GetDriveText (drive);

    if (driveRuns != nullptr && DriveVerification::IsVerified (*driveRuns, diagnosis))
    {
        node.label += DriveVerification::kTreeMarkText;
    }

    node.dimmed     = !drive.isDetected;
    node.expanded   = false;
    node.iconGlyph  = s_kpszMdl2Save;
    node.statusDot  = GetStatusDot (GetDriveHealth (drive, driveRuns != nullptr ? *driveRuns : std::vector<DiagnosticRun>(), diagnosis));

    disks.id        = MakeDriveDisksId (drive.id);
    disks.label     = L"Disk tests";
    disks.secondary = true;

    for (const RunningTest & test : running)
    {
        if (test.driveId == drive.id)
        {
            node.children.push_back (MakeRunningNode (MakeRunningId (drive.id), test));
        }
    }

    if (driveRuns != nullptr)
    {
        for (const DiagnosticRun & run : *driveRuns)
        {
            ordered.push_back (&run);
        }
    }

    std::stable_sort (ordered.begin(), ordered.end(), [] (const DiagnosticRun * a, const DiagnosticRun * b)
    {
        return a->timestamp > b->timestamp;
    });

    for (const DiagnosticRun * run : ordered)
    {
        DxuiTreeNode  child;

        child.id        = MakeRunNodeId (drive.id, run->id);
        child.label     = GetRunText (*run);
        child.iconGlyph = s_kpszMdl2Document;
        child.statusDot = GetStatusDot (GetRunHealth (*run));

        (IsDiskTest (*run) ? disks : node).children.push_back (std::move (child));
    }

    if (!disks.children.empty())
    {
        node.children.push_back (std::move (disks));
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeRunningNode
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode DriveTestTreeModel::MakeRunningNode (const std::wstring & nodeId, const RunningTest & test)
{
    DxuiTreeNode  node;



    node.id           = nodeId;
    node.label        = L"Running: " + test.name;
    node.iconGlyph    = s_kpszMdl2Document;
    node.iconActivity = true;

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::IsDiskTest
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeModel::IsDiskTest (const DiagnosticRun & run)
{
    Byte  testId = run.reports.empty() ? (Byte) 0 : run.reports.front().testId;



    return run.kind == DiagnosticRunKind::Test && (testId == ReadTestData::kTestId || testId == DiskRecoveryScan::kTestId || testId == SurfaceTest::kTestId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDrivesOf
//
//  The drives on a computer by position: built in, external, then each slot
//  and drive number. An empty id lists the drives on no computer, in the
//  catalog's order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const Drive *> DriveTestTreeModel::GetDrivesOf (const DiagnosticCatalogData & catalog, const std::string & computerId)
{
    std::vector<const Drive *>  drives;



    for (const Drive & drive : catalog.drives)
    {
        if (drive.computerId == computerId)
        {
            drives.push_back (&drive);
        }
    }

    if (!computerId.empty())
    {
        std::stable_sort (drives.begin(), drives.end(), [] (const Drive * a, const Drive * b)
        {
            return IsPositionBefore (a->position, b->position);
        });
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::IsPositionBefore
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeModel::IsPositionBefore (const DrivePosition & a, const DrivePosition & b)
{
    return std::tuple ((int) a.kind, (int) a.slot, (int) a.driveNumber) < std::tuple ((int) b.kind, (int) b.slot, (int) b.driveNumber);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeComputerNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeComputerNodeId (const std::string & computerId)
{
    return std::wstring (kComputerPrefix) + TextEncoding::Utf8ToWide (computerId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeDriveNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeDriveNodeId (const std::string & driveId)
{
    return std::wstring (kDrivePrefix) + TextEncoding::Utf8ToWide (driveId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeRunNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeRunNodeId (const std::string & driveId, const std::string & runId)
{
    return std::wstring (kRunPrefix) + TextEncoding::Utf8ToWide (driveId) + kRunSeparator + TextEncoding::Utf8ToWide (runId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeDriveDisksId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeDriveDisksId (const std::string & driveId)
{
    return std::wstring (kDisksPrefix) + TextEncoding::Utf8ToWide (driveId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeRunningId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeRunningId (const std::string & driveId)
{
    return std::wstring (kRunningPrefix) + TextEncoding::Utf8ToWide (driveId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::TryParseNodeId
//
//  False for an id the tree does not make. outSelection is set only when the
//  id is parsed.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeModel::TryParseNodeId (const std::wstring & nodeId, DriveTestSelection & outSelection)
{
    DriveTestSelection  selection;
    std::wstring        computerPrefix = kComputerPrefix;
    std::wstring        drivePrefix    = kDrivePrefix;
    std::wstring        runPrefix      = kRunPrefix;
    std::wstring        disksPrefix    = kDisksPrefix;
    std::wstring        runningPrefix  = kRunningPrefix;
    std::wstring        rest;
    size_t              separator      = std::wstring::npos;
    bool                isParsed       = false;



    if (nodeId == kNotAttachedId)
    {
        selection.kind = DriveTestNodeKind::NotAttached;
        isParsed       = true;
    }
    else if (nodeId.starts_with (computerPrefix) && nodeId.size() > computerPrefix.size())
    {
        selection.kind       = DriveTestNodeKind::Computer;
        selection.computerId = TextEncoding::WideToUtf8 (nodeId.substr (computerPrefix.size()));
        isParsed             = true;
    }
    else if (nodeId.starts_with (drivePrefix) && nodeId.size() > drivePrefix.size())
    {
        selection.kind    = DriveTestNodeKind::Drive;
        selection.driveId = TextEncoding::WideToUtf8 (nodeId.substr (drivePrefix.size()));
        isParsed          = true;
    }
    else if (nodeId.starts_with (disksPrefix) && nodeId.size() > disksPrefix.size())
    {
        selection.kind    = DriveTestNodeKind::DriveDisks;
        selection.driveId = TextEncoding::WideToUtf8 (nodeId.substr (disksPrefix.size()));
        isParsed          = true;
    }
    else if (nodeId.starts_with (runningPrefix) && nodeId.size() > runningPrefix.size())
    {
        selection.kind    = DriveTestNodeKind::Running;
        selection.driveId = TextEncoding::WideToUtf8 (nodeId.substr (runningPrefix.size()));
        isParsed          = true;
    }
    else if (nodeId.starts_with (runPrefix))
    {
        rest      = nodeId.substr (runPrefix.size());
        separator = rest.find (kRunSeparator);

        if (separator != std::wstring::npos && separator > 0 && separator + 1 < rest.size())
        {
            selection.kind    = DriveTestNodeKind::Run;
            selection.driveId = TextEncoding::WideToUtf8 (rest.substr (0, separator));
            selection.runId   = TextEncoding::WideToUtf8 (rest.substr (separator + 1));
            isParsed          = true;
        }
    }
    else
    {
        isParsed = DiskTreeNodes::TryParse (nodeId, selection);
    }

    if (isParsed)
    {
        outSelection = std::move (selection);
    }

    return isParsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::ListAncestors
//
//
//  A drive is under its computer or the Not attached group, and a run under its
//  drive, or under the drive's group of disk tests.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveTestTreeModel::ListAncestors (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection, const DriveRunsByDrive & runs)
{
    std::vector<std::wstring>  ancestors;
    auto                       drive = std::find_if (catalog.drives.begin(), catalog.drives.end(), [&selection] (const Drive & each) { return each.id == selection.driveId; });
    auto                       found = runs.find (selection.driveId);



    if (!selection.diskId.empty())
    {
        return DiskTreeNodes::ListAncestors (catalog, selection);
    }

    if (drive != catalog.drives.end())
    {
        ancestors.push_back (drive->computerId.empty() ? std::wstring (kNotAttachedId) : MakeComputerNodeId (drive->computerId));
    }

    if (selection.kind == DriveTestNodeKind::Run || selection.kind == DriveTestNodeKind::DriveDisks || selection.kind == DriveTestNodeKind::Running)
    {
        ancestors.push_back (MakeDriveNodeId (selection.driveId));
    }

    if (selection.kind == DriveTestNodeKind::Run && found != runs.end())
    {
        if (std::any_of (found->second.begin(), found->second.end(), [&selection] (const DiagnosticRun & run) { return run.id == selection.runId && IsDiskTest (run); }))
        {
            ancestors.push_back (MakeDriveDisksId (selection.driveId));
        }
    }

    return ancestors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetComputerText
//
//  The label, and the short form of the connection in parentheses when the
//  computer is connected: "Apple //c (COM3)".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetComputerText (const Computer & computer, const std::string & link)
{
    std::wstring  text = TextEncoding::Utf8ToWide (computer.label);



    if (!link.empty())
    {
        text += L" (" + TextEncoding::Utf8ToWide (DriveTestConnections::GetShortLinkText (link)) + L")";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDriveText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetDriveText (const Drive & drive)
{
    return TextEncoding::Utf8ToWide (drive.label);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetRunText
//
//  The run's short date and what ran: "Dec 12, full suite" or "Dec 11, speed".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetRunText (const DiagnosticRun & run)
{
    std::wstring  what = L"test";



    if (run.kind == DiagnosticRunKind::Suite)
    {
        what = L"full suite";
    }
    else if (run.kind == DiagnosticRunKind::Quick)
    {
        what = L"quick suite";
    }
    else if (!run.reports.empty())
    {
        what = GetTestName (run.reports.front().testId);
    }

    return GetShortDate (GetLocalTimestamp (run.timestamp)) + L", " + what;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetTestName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetTestName (Byte testId)
{
    std::wstring  name = L"test";



    switch (testId)
    {
        case DriveSpeedTest::kTestId:   name = L"speed";               break;
        case TrackVerifyTest::kTestId:  name = L"read/write test";   break;
        case QuarterTrackScan::kTestId: name = L"quarter-track scan";  break;
        case TrackCaptureTest::kTestId: name = L"track capture";       break;
        case StepperTest::kTestId:      name = L"stepper test";        break;
        case AlignmentTest::kTestId:    name = L"alignment test";      break;
        case CrossCheck::kTestId:       name = L"cross-check";         break;
        case ReadTestData::kTestId:     name = L"read test";           break;
        case DiskRecoveryScan::kTestId: name = L"recovery scan";       break;
        case SurfaceTest::kTestId:      name = L"surface test";        break;
        default:                        break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetKindName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetKindName (DriveKind kind)
{
    std::wstring  name;



    switch (kind)
    {
        case DriveKind::DiskII:     name = L"Disk ][";        break;
        case DriveKind::Apple525:   name = L"Apple 5.25";     break;
        case DriveKind::BuiltIn525: name = L"Built-in 5.25";  break;
        case DriveKind::Unidisk35:  name = L"UniDisk 3.5";    break;
        case DriveKind::Apple35:    name = L"Apple 3.5";      break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetHealthText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetHealthText (DriveHealth health)
{
    std::wstring  text;



    switch (health)
    {
        case DriveHealth::Untested: text = L"Untested"; break;
        case DriveHealth::Good:     text = L"Good";     break;
        case DriveHealth::Warning:  text = L"Warning";  break;
        case DriveHealth::Bad:      text = L"Bad";      break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetNewestRunId
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestTreeModel::GetNewestRunId (const std::vector<DiagnosticRun> & runs)
{
    auto  newest = std::max_element (runs.begin(), runs.end(), [] (const DiagnosticRun & a, const DiagnosticRun & b) { return a.timestamp < b.timestamp; });



    return (newest != runs.end()) ? newest->id : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetLastTestText
//
//  The short date of the newest run; empty for no run.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetLastTestText (const std::vector<DiagnosticRun> & runs)
{
    std::string  newest;



    for (const DiagnosticRun & run : runs)
    {
        newest = (std::max) (newest, run.timestamp);
    }

    return newest.empty() ? std::wstring() : GetShortDate (GetLocalTimestamp (newest));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::FormatTimestamp
//
//  "2026-12-13T10:20:30Z" as "2026-12-13 10:20". Text that is not that long
//  is returned as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::FormatTimestamp (const std::string & timestamp)
{
    std::wstring  text = TextEncoding::Utf8ToWide (timestamp);



    if (text.size() >= kDateTimeChars)
    {
        text = text.substr (0, kDateTimeChars);

        if (text[kDateChars] == L'T')
        {
            text[kDateChars] = L' ';
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetShortDate
//
//  "2026-12-13T10:20:30Z" as "Dec 13", with no leading zero on the day. Text
//  that does not have a month from 1 to 12 and a day is returned as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetShortDate (const std::string & timestamp)
{
    std::string   monthText = timestamp.substr ((std::min) (kMonthStart, timestamp.size()), kMonthChars);
    std::string   dayText   = timestamp.substr ((std::min) (kDayStart, timestamp.size()), kDayChars);
    bool          isDate    = timestamp.size() >= kDateChars && monthText.size() == kMonthChars && dayText.size() == kDayChars &&
                              std::isdigit ((unsigned char) monthText[0]) && std::isdigit ((unsigned char) monthText[1]) &&
                              std::isdigit ((unsigned char) dayText[0])   && std::isdigit ((unsigned char) dayText[1]);
    int           month     = isDate ? std::stoi (monthText) : 0;
    int           day       = isDate ? std::stoi (dayText)   : 0;
    bool          isInRange = month >= 1 && month <= kMonthsInYear && day >= 1;



    if (!isInRange)
    {
        return TextEncoding::Utf8ToWide (timestamp);
    }

    return std::wstring (s_kMonthNames[month - 1]) + L" " + std::to_wstring (day);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetLocalTimestamp
//
//  Text that is not a UTC timestamp, or not a real date, is returned as it
//  is.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestTreeModel::GetLocalTimestamp (const std::string & timestamp, const TIME_ZONE_INFORMATION * zone)
{
    SYSTEMTIME   utc    = {};
    SYSTEMTIME   local  = {};
    std::string  result = timestamp;



    if (DiagnosticReport::IsValidTimestamp (timestamp))
    {
        utc.wYear   = (WORD) std::stoi (timestamp.substr (0,  4));
        utc.wMonth  = (WORD) std::stoi (timestamp.substr (5,  2));
        utc.wDay    = (WORD) std::stoi (timestamp.substr (8,  2));
        utc.wHour   = (WORD) std::stoi (timestamp.substr (11, 2));
        utc.wMinute = (WORD) std::stoi (timestamp.substr (14, 2));
        utc.wSecond = (WORD) std::stoi (timestamp.substr (17, 2));

        if (SystemTimeToTzSpecificLocalTime (zone, &utc, &local))
        {
            result = std::format ("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute, local.wSecond);
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetRunSummary
//
//  Stop is how a speed test ends, so one that has a result is complete.
//
////////////////////////////////////////////////////////////////////////////////

DriveRunSummary DriveTestTreeModel::GetRunSummary (const DiagnosticRun & run)
{
    DriveRunSummary  summary;
    double           rpm     = 0.0;
    bool             isSpeed = run.kind == DiagnosticRunKind::Test && run.reports.size() == 1 && DriveSpeedTest::TryGetResultRpm (run.reports.front(), rpm);



    summary.date = FormatTimestamp (GetLocalTimestamp (run.timestamp));
    summary.kind = (run.kind == DiagnosticRunKind::Suite) ? L"Full suite"
                 : (run.kind == DiagnosticRunKind::Quick) ? L"Quick suite"
                                                          : L"Single test";

    switch (run.status)
    {
        case DiagnosticStatus::Running:        summary.status = L"Running";         break;
        case DiagnosticStatus::Complete:       summary.status = L"Complete";        break;
        case DiagnosticStatus::Canceled:       summary.status = isSpeed ? L"Complete" : L"Canceled";  break;
        case DiagnosticStatus::WriteProtected: summary.status = L"Write protected"; break;
        case DiagnosticStatus::NoDisk:         summary.status = L"No disk";         break;
        case DiagnosticStatus::NoDrive:        summary.status = L"No drive";        break;
        case DiagnosticStatus::Failed:         summary.status = L"Failed";          break;
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetSpeedHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetSpeedHealth (double rpm)
{
    DriveSuiteStepState  speed = DriveSuite::ClassifySpeed (rpm);



    return (speed == DriveSuiteStepState::Passed)  ? DriveHealth::Good
         : (speed == DriveSuiteStepState::Warning) ? DriveHealth::Warning
                                                   : DriveHealth::Bad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetVerifyHealth
//
//  By the sectors that failed on any pass.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetVerifyHealth (const std::vector<VerifySector> & sectors)
{
    VerifyTotals  totals;
    DriveHealth   health = DriveHealth::Untested;



    TrackVerifyTest::ComputeTotals (sectors, totals);

    if (totals.sectorsTested != 0)
    {
        health = (totals.sectorsFailed == 0) ? DriveHealth::Good : (totals.sectorsFailed <= TrackVerifyTest::kSectorsPerTrack) ? DriveHealth::Warning : DriveHealth::Bad;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetReportHealth
//
//  A speed report with no result, and a verify with no sector tested, have
//  nothing to judge. A read test's health is the disk's.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetReportHealth (const DiagnosticReport & report)
{
    HRESULT                    hr          = S_OK;
    DriveHealth                health      = DriveHealth::Untested;
    std::vector<VerifySector>  sectors;
    StepperRun                 stepper;
    AlignmentRun               alignment;
    CrossCheckData             crossData;
    CrossCheckResult           crossResult;
    CrossCheckSide             crossSide   = CrossCheckSide::A;
    ReadTestData               readData;
    RecoveryScanData           scanData;
    SurfaceData                surface;
    double                     rpm         = 0.0;
    bool                       isSpeed     = report.testId == DriveSpeedTest::kTestId;
    bool                       isComplete  = report.status == DiagnosticStatus::Complete;



    //  A surface test that a drive fault stopped has a verdict, and so does a
    //  speed test the user stopped after it had a result.
    BAIL_OUT_IF (!isComplete && !isSpeed && report.testId != SurfaceTest::kTestId, S_OK);

    if (isSpeed)
    {
        health = DriveSpeedTest::TryGetResultRpm (report, rpm) ? GetSpeedHealth (rpm) : DriveHealth::Untested;
    }
    else if (report.testId == TrackVerifyTest::kTestId)
    {
        hr = TrackVerifyTest::DecodeLatest (report.results, sectors);
        CHR (hr);

        health = GetVerifyHealth (sectors);
    }
    else if (report.testId == StepperTest::kTestId)
    {
        hr = StepperTest::DecodeResults (report.results, stepper);
        CHR (hr);

        health = GetStepperHealth (stepper);
    }
    else if (report.testId == AlignmentTest::kTestId)
    {
        hr = AlignmentTest::DecodeResults (report.results, alignment);
        CHR (hr);

        health = GetAlignmentHealth (alignment);
    }
    else if (report.testId == CrossCheck::kTestId)
    {
        hr = CrossCheck::DecodeResults (report.results, crossData, crossSide);
        CHR (hr);

        CrossCheck::Evaluate (crossData, crossResult);

        health = (crossResult.outcome == CrossCheckOutcome::Incomplete) ? DriveHealth::Untested : GetLevelHealth (crossResult.level);
    }
    else if (report.testId == ReadTestData::kTestId)
    {
        hr = ReadTestData::Decode (report.results, readData);
        CHR (hr);

        health = GetReadHealth (readData);
    }
    else if (report.testId == DiskRecoveryScan::kTestId)
    {
        hr = RecoveryScanData::Decode (report, scanData);
        CHR (hr);

        health = GetRecoveryHealth (scanData);
    }
    else if (report.testId == SurfaceTest::kTestId)
    {
        hr = SurfaceTest::Decode (report.results, surface);
        CHR (hr);

        health = GetSurfaceHealth (surface.verdict);
    }

Error:
    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetReadHealth
//
//  Untested for a test that didn't finish, and for a disk whose only errors are
//  on tracks that may be copy-protected, since those can't be judged. Errors on
//  the other tracks count.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetReadHealth (const ReadTestData & data)
{
    DriveHealth  health     = DriveHealth::Untested;
    ReadCounts   counts     = data.GetCounts();
    int          unreadable = counts.unreadable - (int) data.GetProtectedTracks().size() * ReadTestData::kSectorsPerTrack;



    if (data.status == DiagnosticStatus::Complete && !data.IsOnlyProtected())
    {
        health = unreadable > 0 ? DriveHealth::Bad : counts.weak > 0 ? DriveHealth::Warning : DriveHealth::Good;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetRecoveryHealth
//
//  Untested for a scan that didn't finish.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetRecoveryHealth (const RecoveryScanData & data)
{
    DriveHealth     health = DriveHealth::Untested;
    RecoveryCounts  counts = data.GetCounts();



    if (data.status == DiagnosticStatus::Complete)
    {
        health = counts.unreadable > 0 ? DriveHealth::Bad : counts.recovered + counts.reconstructed > 0 ? DriveHealth::Warning : DriveHealth::Good;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetSurfaceHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetSurfaceHealth (SurfaceVerdict verdict)
{
    DriveHealth  health = DriveHealth::Bad;



    switch (verdict)
    {
        case SurfaceVerdict::NotFinished: health = DriveHealth::Untested; break;
        case SurfaceVerdict::Good:        health = DriveHealth::Good;     break;
        case SurfaceVerdict::Unclear:     health = DriveHealth::Warning;  break;
        default:                                                          break;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetRunHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetRunHealth (const DiagnosticRun & run)
{
    std::vector<DriveHealth>  healths;



    for (const DiagnosticReport & report : run.reports)
    {
        healths.push_back (GetReportHealth (report));
    }

    return GetWorstHealth (healths);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetLatestTestHealth
//
//  Untested for a test that no saved run has a result of.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetLatestTestHealth (Byte testId, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    DriveHealth   latest    = DriveHealth::Untested;
    std::string   newest;
    DriveHealth   health    = DriveHealth::Untested;
    DriveHealth   worst     = DriveHealth::Untested;



    for (const DiagnosticRun & run : runs)
    {
        worst = DriveHealth::Untested;

        for (const DiagnosticReport & report : run.reports)
        {
            bool  isCounted = report.testId == testId && !IsDiskFailure (run, report, diagnosis);



            health = isCounted ? GetReportHealth (report) : DriveHealth::Untested;
            worst  = GetWorstHealth ({ worst, health });
        }

        if (worst != DriveHealth::Untested && run.timestamp >= newest)
        {
            newest = run.timestamp;
            latest = worst;
        }
    }

    return latest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDriveHealth
//
//  The worst of the latest speed, verify, stepper, and alignment test
//  results.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetDriveHealth (const Drive & drive, const std::vector<DiagnosticRun> & runs, const DiskDiagnosis & diagnosis)
{
    DriveHealth  settled = DriveHealth::Untested;



    switch (diagnosis.GetDriveVerdict (drive.id).verdict)
    {
        case DiskVerdict::Bad:          settled = DriveHealth::Bad;     break;
        case DiskVerdict::LikelyBad:    settled = DriveHealth::Warning; break;
        case DiskVerdict::Undetermined: settled = DriveHealth::Warning; break;
        case DiskVerdict::None:                                         break;
    }

    return GetWorstHealth ({ settled,
                             GetLatestTestHealth (DriveSpeedTest::kTestId,  runs, diagnosis),
                             GetLatestTestHealth (TrackVerifyTest::kTestId, runs, diagnosis),
                             GetLatestTestHealth (StepperTest::kTestId,     runs, diagnosis),
                             GetLatestTestHealth (AlignmentTest::kTestId,   runs, diagnosis) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::IsDiskFailure
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeModel::IsDiskFailure (const DiagnosticRun & run, const DiagnosticReport & report, const DiskDiagnosis & diagnosis)
{
    HRESULT                   hr        = S_OK;
    StepperRun                stepper;
    std::vector<StepFinding>  findings;
    DriveHealth               health    = DriveHealth::Untested;
    bool                      isBlamed  = diagnosis.IsDiskBlamed (run.diskId) || SurfaceTest::IsDiskFault (run);
    bool                      isFailure = false;



    BAIL_OUT_IF (!isBlamed, S_OK);

    health    = GetReportHealth (report);
    isFailure = health == DriveHealth::Warning || health == DriveHealth::Bad;

    if (report.testId == StepperTest::kTestId && isFailure)
    {
        hr = StepperTest::DecodeResults (report.results, stepper);
        CHR (hr);

        StepperTest::FindFindings (stepper, findings);

        for (const StepFinding & finding : findings)
        {
            isFailure = isFailure && finding.kind == StepFindingKind::Unreadable;
        }
    }
    else
    {
        isFailure = isFailure && report.testId == TrackVerifyTest::kTestId;
    }

Error:
    return isFailure && SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetAlignmentHealth
//
//  The worst of the three findings. A disk that can't be used says nothing
//  about the drive, so its run is untested.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetAlignmentHealth (const AlignmentRun & run)
{
    AlignmentResult  result;
    DriveHealth      health = DriveHealth::Untested;



    AlignmentTest::Evaluate (run, result);

    if (result.isUsable)
    {
        health = GetLevelHealth (AlignmentTest::GetWorstLevel (result));
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetLevelHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetLevelHealth (AlignLevel level)
{
    DriveHealth  health = DriveHealth::Good;



    if (level == AlignLevel::Yellow)
    {
        health = DriveHealth::Warning;
    }
    else if (level == AlignLevel::Red)
    {
        health = DriveHealth::Bad;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetStepperHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetStepperHealth (const StepperRun & run)
{
    std::vector<StepFinding>  findings;
    DriveHealth               health   = DriveHealth::Untested;



    if (StepperTest::HasTested (run))
    {
        StepperTest::FindFindings (run, findings);

        health = findings.empty() ? DriveHealth::Good : DriveHealth::Warning;

        for (const StepFinding & finding : findings)
        {
            if (finding.kind == StepFindingKind::MissedStep || finding.kind == StepFindingKind::Unreadable || finding.kind == StepFindingKind::TrackZero)
            {
                health = DriveHealth::Bad;
            }
        }
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetStepHealth
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetStepHealth (const StepResult & result)
{
    std::vector<StepFinding>  findings;
    DriveHealth               health        = DriveHealth::Untested;
    bool                      isDirectional = false;



    if (result.isTested)
    {
        StepperTest::FindAtResult (result, findings, isDirectional);

        health = (findings.empty() && !isDirectional) ? DriveHealth::Good : DriveHealth::Warning;

        for (const StepFinding & finding : findings)
        {
            if (finding.kind == StepFindingKind::MissedStep || finding.kind == StepFindingKind::Unreadable)
            {
                health = DriveHealth::Bad;
            }
        }
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetWorstHealth
//
//  The most serious of the healths; untested for none, or when all are
//  untested.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetWorstHealth (const std::vector<DriveHealth> & healths)
{
    DriveHealth  worst = DriveHealth::Untested;



    for (DriveHealth health : healths)
    {
        worst = (std::max) (worst, health);
    }

    return worst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetStatusDot
//
//  The number a tree node has for a health: the health's value, one more
//  than it, since zero is no dot.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestTreeModel::GetStatusDot (DriveHealth health)
{
    return (int) health + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDotHealth
//
//  A number that is not a health's is untested.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetDotHealth (int statusDot)
{
    int  value = statusDot - 1;



    return (value >= (int) DriveHealth::Untested && value <= (int) DriveHealth::Bad) ? (DriveHealth) value : DriveHealth::Untested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetHealthColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::GetHealthColor (DriveHealth health, const IDxuiTheme & theme)
{
    uint32_t  argb = theme.ForegroundDisabled();



    switch (health)
    {
        case DriveHealth::Untested: argb = theme.ForegroundDisabled();                                          break;
        case DriveHealth::Good:     argb = Fade (kReadArgb, theme.ControlBackground(), kSettledPercent);       break;
        case DriveHealth::Warning:  argb = theme.WarningAccent();                                               break;
        case DriveHealth::Bad:      argb = theme.ErrorForeground();                                             break;
    }

    return argb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetWriteColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::GetWriteColor (const IDxuiTheme & /*theme*/)
{
    return kWriteArgb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetReadColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::GetReadColor (const IDxuiTheme & /*theme*/)
{
    return kReadArgb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetWrittenColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::GetWrittenColor (const IDxuiTheme & theme)
{
    return Fade (kWriteArgb, theme.ControlBackground(), kSettledPercent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetEarlierColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::GetEarlierColor (const IDxuiTheme & theme)
{
    return Fade (kReadArgb, theme.ControlBackground(), kEarlierPercent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::Fade
//
//  `percent` of the color over the background.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::Fade (uint32_t color, uint32_t background, int percent)
{
    uint32_t  faded = color & 0xFF000000;



    for (int shift = 0; shift < 24; shift += 8)
    {
        uint32_t  front = (color      >> shift) & 0xFF;
        uint32_t  back  = (background >> shift) & 0xFF;

        faded |= ((front * (uint32_t) percent + back * (uint32_t) (100 - percent)) / 100) << shift;
    }

    return faded;
}





