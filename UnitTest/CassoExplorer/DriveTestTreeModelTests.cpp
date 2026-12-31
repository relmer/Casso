#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "../Dxui/MockDxuiTheme.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModelTests
//
//  The drive test window's tree as data: the order of its rows, which rows
//  are dimmed, the Not attached group, the saved runs of a drive, and the
//  health dots.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestTreeModelTests)
{
public:

    static constexpr const wchar_t *  kRoot = L"C:/Profile";



    static DiagnosticRun  MakeRun (const std::string & id, const std::string & driveId, const std::string & timestamp, DiagnosticRunKind kind = DiagnosticRunKind::Test)
    {
        DiagnosticRun  run;



        run.id        = id;
        run.driveId   = driveId;
        run.timestamp = timestamp;
        run.kind      = kind;
        run.status    = DiagnosticStatus::Complete;

        return run;
    }



    static std::string  AddDriveOn (DiagnosticStore & store, const std::string & label, const std::string & computerId, DrivePositionKind kind, Byte slot, Byte driveNumber, bool isDetected)
    {
        std::string  id    = store.AddDrive (label, DriveKind::Apple525, false);
        Drive      * drive = store.FindDrive (id);



        drive->computerId          = computerId;
        drive->position.kind       = kind;
        drive->position.slot       = slot;
        drive->position.driveNumber = driveNumber;
        drive->isDetected          = isDetected;

        return id;
    }



    TEST_METHOD (Build_OneRootPerComputerThenNotAttachedWhenItHasDrives)
    {
        InMemoryFileSystem         fs;
        DiagnosticStore            store (fs, kRoot);
        std::string                den   = store.AddComputer ("Den", "Apple //e");
        std::string                lab   = store.AddComputer ("Lab", "Apple //c");
        std::vector<DxuiTreeNode>  roots;



        AddDriveOn (store, "Spare", std::string(), DrivePositionKind::Slot, 0, 0, false);

        roots = DriveTestTreeModel::Build (store.GetCatalog(), {}, {});

        Assert::AreEqual<size_t> (3, roots.size());
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (den), roots[0].id);
        Assert::AreEqual (std::wstring (L"Den"), roots[0].label);
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (lab), roots[1].id);
        Assert::AreEqual (std::wstring (DriveTestTreeModel::kNotAttachedId), roots[2].id);
        Assert::AreEqual (std::wstring (L"Not attached"), roots[2].label);
    }


    TEST_METHOD (Build_NoComputersOrDrives_HasNoRows)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), {}, {});



        Assert::IsTrue (roots.empty());
    }



    TEST_METHOD (Build_ComputerNotConnected_IsDimmedAndConnectedIsNot)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        std::string         lab   = store.AddComputer ("Lab", "Apple //c");
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, {});



        Assert::AreEqual<size_t> (2, roots.size());
        Assert::IsTrue (roots[0].id == DriveTestTreeModel::MakeComputerNodeId (den) && roots[1].id == DriveTestTreeModel::MakeComputerNodeId (lab));
        Assert::IsFalse (roots[0].dimmed);
        Assert::IsTrue (roots[1].dimmed);
        Assert::AreEqual (std::wstring (L"Den (COM3)"), roots[0].label);
        Assert::AreEqual (std::wstring (L"Lab"), roots[1].label);
    }



    TEST_METHOD (Build_DrivesOfAComputer_AreInPositionOrder)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den  = store.AddComputer ("Den", "Apple //e");
        std::string         late = AddDriveOn (store, "Second", den, DrivePositionKind::Slot, 6, 2, true);
        std::string         ext  = AddDriveOn (store, "Ext", den, DrivePositionKind::External, 0, 0, true);
        std::string         bi   = AddDriveOn (store, "Built", den, DrivePositionKind::BuiltIn, 0, 0, true);
        std::string         early = AddDriveOn (store, "First", den, DrivePositionKind::Slot, 6, 1, true);
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, {});



        Assert::AreEqual<size_t> (4, roots[0].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (bi),    roots[0].children[0].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (ext),   roots[0].children[1].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (early), roots[0].children[2].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (late),  roots[0].children[3].id);
    }



    TEST_METHOD (Build_DriveNotDetected_IsDimmedWithTheLabelOnly)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den  = store.AddComputer ("Den", "Apple //e");
        std::string         here = AddDriveOn (store, "Here", den, DrivePositionKind::Slot, 6, 1, true);
        std::string         gone = AddDriveOn (store, "Gone", den, DrivePositionKind::Slot, 6, 2, false);
        auto                connected    = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, {});
        auto                notConnected = DriveTestTreeModel::Build (store.GetCatalog(), {}, {});



        Assert::IsFalse (connected[0].children[0].dimmed);
        Assert::IsTrue (connected[0].children[1].dimmed);
        Assert::AreEqual (std::wstring (L"Here"), connected[0].children[0].label);
        Assert::AreEqual (std::wstring (L"Gone"), connected[0].children[1].label);
        Assert::AreEqual (std::wstring (L"Gone"), notConnected[0].children[1].label);
        (void) here;
        (void) gone;
    }



    TEST_METHOD (Build_DrivesOnNoComputer_AreUnderNotAttached)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den    = store.AddComputer ("Den", "Apple //e");
        std::string         spare  = AddDriveOn (store, "Spare", std::string(), DrivePositionKind::Slot, 0, 0, false);
        std::string         spare2 = AddDriveOn (store, "Spare 2", std::string(), DrivePositionKind::Slot, 0, 0, false);
        auto                roots  = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, {});



        Assert::AreEqual<size_t> (0, roots[0].children.size());
        Assert::AreEqual<size_t> (2, roots[1].children.size());
        Assert::IsTrue (roots[1].secondary);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (spare),  roots[1].children[0].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (spare2), roots[1].children[1].id);
        Assert::IsTrue (roots[1].children[0].dimmed);
    }



    TEST_METHOD (Build_NoDrivesOnNoComputer_HasNoNotAttachedGroup)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, {});



        Assert::AreEqual<size_t> (1, roots.size());
        Assert::IsTrue (DriveTestTreeModel::MakeComputerNodeId (den) == roots[0].id);
    }



    TEST_METHOD (Build_RunsOfADrive_AreNewestFirst)
    {
        InMemoryFileSystem         fs;
        DiagnosticStore            store (fs, kRoot);
        std::string                den   = store.AddComputer ("Den", "Apple //e");
        std::string                drive = AddDriveOn (store, "One", den, DrivePositionKind::Slot, 6, 1, true);
        DriveRunsByDrive           runs;
        std::vector<DxuiTreeNode>  roots;



        runs[drive] = { MakeRun ("r1", drive, "2026-12-10T08:00:00Z"),
                        MakeRun ("r3", drive, "2026-12-12T08:00:00Z", DiagnosticRunKind::Suite),
                        MakeRun ("r2", drive, "2026-12-11T08:00:00Z") };

        roots = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, runs);

        Assert::AreEqual<size_t> (3, roots[0].children[0].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r3"), roots[0].children[0].children[0].id);
        Assert::AreEqual (DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp ("2026-12-12T08:00:00Z")) + L", full suite", roots[0].children[0].children[0].label);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r2"), roots[0].children[0].children[1].id);
        Assert::AreEqual (DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp ("2026-12-11T08:00:00Z")) + L", test", roots[0].children[0].children[1].label);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r1"), roots[0].children[0].children[2].id);
    }



    TEST_METHOD (Build_DiskTests_AreInAGroupBelowTheDrivesTests)
    {
        InMemoryFileSystem         fs;
        DiagnosticStore            store (fs, kRoot);
        std::string                den   = store.AddComputer ("Den", "Apple //e");
        std::string                drive = AddDriveOn (store, "One", den, DrivePositionKind::Slot, 6, 1, true);
        DriveRunsByDrive           runs;
        DriveTestSelection         selection;
        std::vector<DxuiTreeNode>  roots;
        std::vector<std::wstring>  ancestors;



        runs[drive] = { MakeRun ("r1", drive, "2026-12-10T08:00:00Z"),
                        MakeRun ("r2", drive, "2026-12-11T08:00:00Z"),
                        MakeRun ("r3", drive, "2026-12-12T08:00:00Z") };

        runs[drive][1].reports.resize (1);
        runs[drive][2].reports.resize (1);
        runs[drive][1].reports[0].testId = ReadTestData::kTestId;
        runs[drive][2].reports[0].testId = SurfaceTest::kTestId;

        roots = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, runs, { { drive, "", L"speed" } });

        const std::vector<DxuiTreeNode>  & rows = roots[0].children[0].children;

        Assert::AreEqual<size_t> (3, rows.size());
        Assert::AreEqual (DriveTestTreeModel::MakeRunningId (drive), rows[0].id, L"the running test is first");
        Assert::AreEqual (std::wstring (L"Running: speed"), rows[0].label);
        Assert::IsTrue   (rows[0].iconActivity);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r1"), rows[1].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveDisksId (drive), rows[2].id);
        Assert::AreEqual (std::wstring (L"Disk tests"), rows[2].label);
        Assert::AreEqual<size_t> (2, rows[2].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r3"), rows[2].children[0].id, L"newest first");

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (rows[2].children[0].id, selection));
        ancestors = DriveTestTreeModel::ListAncestors (store.GetCatalog(), selection, runs);
        Assert::AreEqual<size_t> (3, ancestors.size());
        Assert::AreEqual (rows[2].id, ancestors[2]);

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (rows[1].id, selection));
        Assert::AreEqual<size_t> (2, DriveTestTreeModel::ListAncestors (store.GetCatalog(), selection, runs).size(), L"a test of the drive isn't in the group");

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (rows[0].id, selection));
        Assert::IsTrue (selection.kind == DriveTestNodeKind::Running && selection.driveId == drive);
        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (rows[2].id, selection));
        Assert::IsTrue (selection.kind == DriveTestNodeKind::DriveDisks && selection.driveId == drive);
    }





    TEST_METHOD (Build_DriveRow_HasAFloppyIconAndAGrayDotWhileUntested)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        std::string         drive = AddDriveOn (store, "One", den, DrivePositionKind::Slot, 6, 1, true);
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { { den, "COM3" } }, {});



        Assert::IsFalse (roots[0].children[0].iconGlyph.empty());
        Assert::AreEqual<int> (DriveTestTreeModel::GetStatusDot (DriveHealth::Untested), roots[0].children[0].statusDot);
        Assert::AreEqual<int> (DriveTestTreeModel::kNoStatusDot, roots[0].statusDot);
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetDriveHealth (*store.FindDrive (drive), {}));
    }



    TEST_METHOD (GetStatusDot_RoundTripsThroughGetDotHealth)
    {
        for (DriveHealth health : { DriveHealth::Untested, DriveHealth::Good, DriveHealth::Warning, DriveHealth::Bad })
        {
            Assert::IsTrue (health == DriveTestTreeModel::GetDotHealth (DriveTestTreeModel::GetStatusDot (health)));
            Assert::AreNotEqual (DriveTestTreeModel::kNoStatusDot, DriveTestTreeModel::GetStatusDot (health));
        }
    }



    TEST_METHOD (GetWorstHealth_IsTheMostSevere)
    {
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetWorstHealth ({}));
        Assert::IsTrue (DriveHealth::Good == DriveTestTreeModel::GetWorstHealth ({ DriveHealth::Untested, DriveHealth::Good }));
        Assert::IsTrue (DriveHealth::Bad == DriveTestTreeModel::GetWorstHealth ({ DriveHealth::Bad, DriveHealth::Warning, DriveHealth::Good }));
    }



    TEST_METHOD (GetHealthColor_UsesTheThemeColorsForWarningAndBad)
    {
        MockDxuiTheme  theme;



        Assert::AreEqual (theme.WarningAccent(),   DriveTestTreeModel::GetHealthColor (DriveHealth::Warning, theme));
        Assert::AreEqual (theme.ErrorForeground(), DriveTestTreeModel::GetHealthColor (DriveHealth::Bad, theme));
        Assert::AreEqual (theme.ForegroundDisabled(), DriveTestTreeModel::GetHealthColor (DriveHealth::Untested, theme));
    }



    TEST_METHOD (GetShortDate_IsMonthAndDayWithNoLeadingZero)
    {
        Assert::AreEqual (std::wstring (L"Dec 12"), DriveTestTreeModel::GetShortDate ("2026-12-12T08:00:00Z"));
        Assert::AreEqual (std::wstring (L"Jan 5"),  DriveTestTreeModel::GetShortDate ("2026-01-05T08:00:00Z"));
        Assert::AreEqual (std::wstring (L"soon"),   DriveTestTreeModel::GetShortDate ("soon"));
    }



    TEST_METHOD (GetLocalTimestamp_IsInTheTimeZone)
    {
        TIME_ZONE_INFORMATION  west = {};
        TIME_ZONE_INFORMATION  east = {};



        west.Bias = 8 * 60;
        east.Bias = -(5 * 60 + 30);

        Assert::AreEqual (std::string ("2026-12-22T00:21:49"), DriveTestTreeModel::GetLocalTimestamp ("2026-12-22T08:21:49Z", &west));
        Assert::AreEqual (std::string ("2026-12-31T21:05:00"), DriveTestTreeModel::GetLocalTimestamp ("2027-01-01T05:05:00Z", &west), L"the day, month, and year before");
        Assert::AreEqual (std::string ("2026-12-23T01:30:00"), DriveTestTreeModel::GetLocalTimestamp ("2026-12-22T20:00:00Z", &east), L"the day after");
        Assert::AreEqual (std::string ("soon"),                DriveTestTreeModel::GetLocalTimestamp ("soon", &west));
        Assert::AreEqual (std::string ("2026-99-22T08:21:49Z"), DriveTestTreeModel::GetLocalTimestamp ("2026-99-22T08:21:49Z", &west), L"not a date");
    }



    TEST_METHOD (GetComputerText_HasTheShortLinkInParenthesesWhenConnected)
    {
        Computer  computer;



        computer.label = "Den";

        Assert::AreEqual (std::wstring (L"Den"), DriveTestTreeModel::GetComputerText (computer, ""));
        Assert::AreEqual (std::wstring (L"Den (COM3)"), DriveTestTreeModel::GetComputerText (computer, "COM3"));
        Assert::AreEqual (std::wstring (L"Den (port 6502)"), DriveTestTreeModel::GetComputerText (computer, "Casso on port 6502"));
        Assert::AreEqual (std::wstring (L"Den (COM3)"), DriveTestTreeModel::GetComputerText (computer, "Serial (COM3)"));
        Assert::AreEqual (std::wstring (L"Den (COM3)"), DriveTestTreeModel::GetComputerText (computer, "My //c (COM3)"));
    }



    TEST_METHOD (NodeIds_RoundTripThroughParse)
    {
        DriveTestSelection  computer;
        DriveTestSelection  drive;
        DriveTestSelection  run;
        DriveTestSelection  group;
        DriveTestSelection  none;



        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DriveTestTreeModel::MakeComputerNodeId ("c4"), computer));
        Assert::IsTrue (DriveTestNodeKind::Computer == computer.kind);
        Assert::AreEqual (std::string ("c4"), computer.computerId);

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DriveTestTreeModel::MakeDriveNodeId ("d7"), drive));
        Assert::IsTrue (DriveTestNodeKind::Drive == drive.kind);
        Assert::AreEqual (std::string ("d7"), drive.driveId);

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DriveTestTreeModel::MakeRunNodeId ("d7", "r9"), run));
        Assert::IsTrue (DriveTestNodeKind::Run == run.kind);
        Assert::AreEqual (std::string ("d7"), run.driveId);
        Assert::AreEqual (std::string ("r9"), run.runId);

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DriveTestTreeModel::kNotAttachedId, group));
        Assert::IsTrue (DriveTestNodeKind::NotAttached == group.kind);

        Assert::IsFalse (DriveTestTreeModel::TryParseNodeId (L"folder:x", none));
    }



    TEST_METHOD (GetRunSummary_SaysTheDateKindAndStatus)
    {
        DiagnosticRun    run     = MakeRun ("r1", "d1", "2026-12-12T08:30:59Z", DiagnosticRunKind::Suite);
        DriveRunSummary  summary = DriveTestTreeModel::GetRunSummary (run);



        run.status = DiagnosticStatus::NoDisk;

        Assert::AreEqual (DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp ("2026-12-12T08:30:59Z")), summary.date);
        Assert::AreEqual (std::wstring (L"Full suite"), summary.kind);
        Assert::AreEqual (std::wstring (L"Complete"), summary.status);
        Assert::AreEqual (std::wstring (L"No disk"), DriveTestTreeModel::GetRunSummary (run).status);

        run.kind = DiagnosticRunKind::Quick;

        Assert::AreEqual (std::wstring (L"Quick suite"), DriveTestTreeModel::GetRunSummary (run).kind);
        Assert::AreEqual (DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp (run.timestamp)) + L", quick suite", DriveTestTreeModel::GetRunText (run));
    }



    TEST_METHOD (GetLastTestText_IsTheNewestRunOrEmpty)
    {
        std::vector<DiagnosticRun>  runs = { MakeRun ("r1", "d1", "2026-12-10T08:00:00Z"), MakeRun ("r2", "d1", "2026-12-12T09:15:00Z") };



        Assert::AreEqual (DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp ("2026-12-12T09:15:00Z")), DriveTestTreeModel::GetLastTestText (runs));
        Assert::AreEqual (std::wstring(), DriveTestTreeModel::GetLastTestText ({}));
    }



    static DiagnosticReport  MakeSpeedReport (double rpm, DiagnosticStatus status = DiagnosticStatus::Complete)
    {
        DiagnosticReport          report;
        std::deque<SpeedReading>  readings = { SpeedReading { 0, rpm }, SpeedReading { 1000, rpm } };



        DriveSpeedTest::BuildResults (readings, (Byte) status, 6, 1, report.results);

        report.testId = DriveSpeedTest::kTestId;
        report.status = status;

        return report;
    }



    static DiagnosticReport  MakeVerifyReport (int failing, DiagnosticStatus status = DiagnosticStatus::Complete)
    {
        DiagnosticReport           report;
        std::vector<VerifySector>  sectors (TrackVerifyTest::kTrackCount * TrackVerifyTest::kSectorsPerTrack);



        for (int each = 0; each < (int) sectors.size(); each++)
        {
            bool  isFailing = each < failing;



            sectors[each].track    = each / TrackVerifyTest::kSectorsPerTrack;
            sectors[each].sector   = each % TrackVerifyTest::kSectorsPerTrack;
            sectors[each].result   = isFailing ? VerifyResult::Missing : VerifyResult::Pass;
            sectors[each].failures = isFailing ? 1 : 0;
        }

        TrackVerifyTest::BuildResults (sectors, (Byte) status, 6, 1, 0, report.results);

        report.testId = TrackVerifyTest::kTestId;
        report.status = status;

        return report;
    }



    static DiagnosticRun  MakeRunWith (const std::string & timestamp, const DiagnosticReport & report)
    {
        DiagnosticRun  run = MakeRun ("r", "d1", timestamp);



        run.status = report.status;
        run.reports.push_back (report);

        return run;
    }



    TEST_METHOD (GetReportHealth_Speed_IsByTheBandOfTheAverage)
    {
        Assert::IsTrue (DriveHealth::Good    == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (300.0)));
        Assert::IsTrue (DriveHealth::Good    == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (298.6)));
        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (297.5)));
        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (302.5)));
        Assert::IsTrue (DriveHealth::Bad     == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (297.0)));
        Assert::IsTrue (DriveHealth::Bad     == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (303.0)));
    }



    TEST_METHOD (GetReportHealth_Verify_IsByTheNumberOfFailingSectors)
    {
        Assert::IsTrue (DriveHealth::Good    == DriveTestTreeModel::GetReportHealth (MakeVerifyReport (0)));
        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetReportHealth (MakeVerifyReport (1)));
        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetReportHealth (MakeVerifyReport (16)));
        Assert::IsTrue (DriveHealth::Bad     == DriveTestTreeModel::GetReportHealth (MakeVerifyReport (17)));
    }



    TEST_METHOD (GetReportHealth_ARunThatDidNotComplete_IsUntested)
    {
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetReportHealth (MakeSpeedReport (300.0, DiagnosticStatus::Canceled)));
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetReportHealth (MakeVerifyReport (0, DiagnosticStatus::Failed)));
    }



    //  A drive that was out of range until it was adjusted, then stopped.
    static DiagnosticReport  MakeAdjustedReport (DiagnosticStatus status)
    {
        DiagnosticReport          report = MakeSpeedReport (300.0, status);
        std::deque<SpeedReading>  readings;



        for (int second = 0; second <= 30; second++)
        {
            readings.push_back (SpeedReading { second * 1000, second < 20 ? 285.0 : 300.0 });
        }

        DriveSpeedTest::BuildResults (readings, (Byte) status, 6, 1, report.results);

        return report;
    }



    TEST_METHOD (SpeedStoppedAfterAResult_IsCompleteAndSetsTheHealth)
    {
        DiagnosticRun  bad      = MakeRunWith ("2026-12-01T10:00:00Z", MakeSpeedReport (285.0));
        DiagnosticRun  adjusted = MakeRunWith ("2026-12-05T10:00:00Z", MakeAdjustedReport (DiagnosticStatus::Canceled));
        DiagnosticRun  early    = MakeRunWith ("2026-12-06T10:00:00Z", MakeSpeedReport (300.0, DiagnosticStatus::Canceled));



        adjusted.status = DiagnosticStatus::Canceled;
        early.status    = DiagnosticStatus::Canceled;

        Assert::IsTrue (DriveHealth::Good == DriveTestTreeModel::GetLatestTestHealth (DriveSpeedTest::kTestId, { bad, adjusted }));
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetReportHealth (MakeAdjustedReport (DiagnosticStatus::Failed)));
        Assert::AreEqual (std::wstring (L"Complete"), DriveTestTreeModel::GetRunSummary (adjusted).status);
        Assert::AreEqual (std::wstring (L"Canceled"), DriveTestTreeModel::GetRunSummary (early).status);

        adjusted.kind = DiagnosticRunKind::Quick;

        Assert::AreEqual (std::wstring (L"Canceled"), DriveTestTreeModel::GetRunSummary (adjusted).status, L"a suite that was stopped");
    }



    TEST_METHOD (GetLatestTestHealth_IsTheNewestRunWithAResult)
    {
        std::vector<DiagnosticRun>  runs = { MakeRunWith ("2026-12-01T10:00:00Z", MakeSpeedReport (300.0)),
                                             MakeRunWith ("2026-12-05T10:00:00Z", MakeSpeedReport (280.0)),
                                             MakeRunWith ("2026-12-09T10:00:00Z", MakeSpeedReport (300.0, DiagnosticStatus::Canceled)) };



        Assert::IsTrue (DriveHealth::Bad == DriveTestTreeModel::GetLatestTestHealth (DriveSpeedTest::kTestId, runs), L"The canceled run is not the latest");
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetLatestTestHealth (TrackVerifyTest::kTestId, runs), L"No run of the test");
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetLatestTestHealth (DriveSpeedTest::kTestId, {}));
    }



    TEST_METHOD (GetLatestTestHealth_ASuiteRunWithSeveralReportsOfATest_IsTheWorstOfThem)
    {
        DiagnosticRun               run = MakeRunWith ("2026-12-09T10:00:00Z", MakeVerifyReport (0));
        std::vector<DiagnosticRun>  runs;



        run.kind = DiagnosticRunKind::Suite;
        run.reports.push_back (MakeVerifyReport (17));
        run.reports.push_back (MakeVerifyReport (0));

        runs.push_back (run);

        Assert::IsTrue (DriveHealth::Bad == DriveTestTreeModel::GetLatestTestHealth (TrackVerifyTest::kTestId, runs));
    }



    TEST_METHOD (GetWorstHealth_IsTheMostSeriousAndUntestedForNone)
    {
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetWorstHealth ({}));
        Assert::IsTrue (DriveHealth::Good == DriveTestTreeModel::GetWorstHealth ({ DriveHealth::Untested, DriveHealth::Good }));
        Assert::IsTrue (DriveHealth::Bad == DriveTestTreeModel::GetWorstHealth ({ DriveHealth::Warning, DriveHealth::Bad, DriveHealth::Good }));
    }



    TEST_METHOD (GetDriveHealth_IsTheWorseOfTheLatestSpeedAndVerify)
    {
        Drive                       drive;
        std::vector<DiagnosticRun>  runs = { MakeRunWith ("2026-12-01T10:00:00Z", MakeSpeedReport (300.0)),
                                             MakeRunWith ("2026-12-02T10:00:00Z", MakeVerifyReport (3)) };



        Assert::IsTrue (DriveHealth::Warning == DriveTestTreeModel::GetDriveHealth (drive, runs));
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetDriveHealth (drive, {}));
    }



    TEST_METHOD (GetHealthText_IsOneWordForEachHealth)
    {
        Assert::AreEqual (std::wstring (L"Untested"), DriveTestTreeModel::GetHealthText (DriveHealth::Untested));
        Assert::AreEqual (std::wstring (L"Good"),     DriveTestTreeModel::GetHealthText (DriveHealth::Good));
        Assert::AreEqual (std::wstring (L"Warning"),  DriveTestTreeModel::GetHealthText (DriveHealth::Warning));
        Assert::AreEqual (std::wstring (L"Bad"),      DriveTestTreeModel::GetHealthText (DriveHealth::Bad));
    }



    TEST_METHOD (GetStatusDot_AndGetDotHealth_AreInverse)
    {
        for (DriveHealth health : { DriveHealth::Untested, DriveHealth::Good, DriveHealth::Warning, DriveHealth::Bad })
        {
            Assert::IsTrue (health == DriveTestTreeModel::GetDotHealth (DriveTestTreeModel::GetStatusDot (health)));
            Assert::IsTrue (DriveTestTreeModel::GetStatusDot (health) != DriveTestTreeModel::kNoStatusDot, L"Every health has a dot");
        }
    }



    TEST_METHOD (IsPositionBefore_OrdersByKindThenSlotThenDriveNumber)
    {
        DrivePosition  a;
        DrivePosition  b;



        a.kind = DrivePositionKind::Slot;  a.slot = 6; a.driveNumber = 1;
        b.kind = DrivePositionKind::Slot;  b.slot = 6; b.driveNumber = 2;

        Assert::IsTrue (DriveTestTreeModel::IsPositionBefore (a, b));
        Assert::IsFalse (DriveTestTreeModel::IsPositionBefore (b, a));
        Assert::IsFalse (DriveTestTreeModel::IsPositionBefore (a, a));

        b.driveNumber = 1;
        b.slot        = 5;

        Assert::IsTrue (DriveTestTreeModel::IsPositionBefore (b, a), L"A lower slot comes first");
    }
};
