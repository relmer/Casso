#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "../Dxui/MockDxuiTheme.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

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
        Assert::AreEqual (std::wstring (L"Dec 12, full suite"), roots[0].children[0].children[0].label);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r2"), roots[0].children[0].children[1].id);
        Assert::AreEqual (std::wstring (L"Dec 11, test"), roots[0].children[0].children[1].label);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r1"), roots[0].children[0].children[2].id);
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

        Assert::AreEqual (std::wstring (L"2026-12-12 08:30"), summary.date);
        Assert::AreEqual (std::wstring (L"Full suite"), summary.kind);
        Assert::AreEqual (std::wstring (L"Complete"), summary.status);
        Assert::AreEqual (std::wstring (L"No disk"), DriveTestTreeModel::GetRunSummary (run).status);
    }



    TEST_METHOD (GetLastTestText_IsTheNewestRunOrEmpty)
    {
        std::vector<DiagnosticRun>  runs = { MakeRun ("r1", "d1", "2026-12-10T08:00:00Z"), MakeRun ("r2", "d1", "2026-12-12T09:15:00Z") };



        Assert::AreEqual (std::wstring (L"Dec 12"), DriveTestTreeModel::GetLastTestText (runs));
        Assert::AreEqual (std::wstring(), DriveTestTreeModel::GetLastTestText ({}));
    }
};
