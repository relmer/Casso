#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModelTests
//
//  The drive test window's tree as data: the order of its rows, which rows
//  are dimmed, the Not attached group, and the saved runs of a drive.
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



    TEST_METHOD (Build_OneRootPerComputerThenNotAttached)
    {
        InMemoryFileSystem         fs;
        DiagnosticStore            store (fs, kRoot);
        std::string                den   = store.AddComputer ("Den", "Apple //e");
        std::string                lab   = store.AddComputer ("Lab", "Apple //c");
        std::vector<DxuiTreeNode>  roots = DriveTestTreeModel::Build (store.GetCatalog(), {}, {});



        Assert::AreEqual<size_t> (3, roots.size());
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (den), roots[0].id);
        Assert::AreEqual (std::wstring (L"Den (Apple //e)"), roots[0].label);
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (lab), roots[1].id);
        Assert::AreEqual (std::wstring (DriveTestTreeModel::kNotAttachedId), roots[2].id);
        Assert::AreEqual (std::wstring (L"Not attached"), roots[2].label);
    }


    TEST_METHOD (Build_NoComputers_HasTheNotAttachedGroup)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), {}, {});



        Assert::AreEqual<size_t> (1, roots.size());
        Assert::AreEqual (std::wstring (L"Not attached"), roots[0].label);
        Assert::IsTrue (roots[0].children.empty());
    }



    TEST_METHOD (Build_ComputerNotConnected_IsDimmedAndConnectedIsNot)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        std::string         lab   = store.AddComputer ("Lab", "Apple //c");
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { den }, {});



        Assert::IsTrue (roots[0].id == DriveTestTreeModel::MakeComputerNodeId (den) && roots[1].id == DriveTestTreeModel::MakeComputerNodeId (lab));
        Assert::IsFalse (roots[0].dimmed);
        Assert::IsTrue (roots[1].dimmed);
        Assert::IsTrue (roots[2].children.empty());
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
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { den }, {});



        Assert::AreEqual<size_t> (4, roots[0].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (bi),    roots[0].children[0].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (ext),   roots[0].children[1].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (early), roots[0].children[2].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (late),  roots[0].children[3].id);
    }



    TEST_METHOD (Build_DriveNotDetected_IsDimmedAndSaysSoOnAConnectedComputer)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den  = store.AddComputer ("Den", "Apple //e");
        std::string         here = AddDriveOn (store, "Here", den, DrivePositionKind::Slot, 6, 1, true);
        std::string         gone = AddDriveOn (store, "Gone", den, DrivePositionKind::Slot, 6, 2, false);
        auto                connected    = DriveTestTreeModel::Build (store.GetCatalog(), { den }, {});
        auto                notConnected = DriveTestTreeModel::Build (store.GetCatalog(), {}, {});



        Assert::IsFalse (connected[0].children[0].dimmed);
        Assert::IsTrue (connected[0].children[1].dimmed);
        Assert::AreEqual (std::wstring (L"Here (Apple 5.25)"), connected[0].children[0].label);
        Assert::AreEqual (std::wstring (L"Gone (Apple 5.25, not detected)"), connected[0].children[1].label);
        Assert::AreEqual (std::wstring (L"Gone (Apple 5.25)"), notConnected[0].children[1].label);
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
        auto                roots  = DriveTestTreeModel::Build (store.GetCatalog(), { den }, {});



        Assert::AreEqual<size_t> (0, roots[0].children.size());
        Assert::AreEqual<size_t> (2, roots[1].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (spare),  roots[1].children[0].id);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (spare2), roots[1].children[1].id);
        Assert::IsTrue (roots[1].children[0].dimmed);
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

        roots = DriveTestTreeModel::Build (store.GetCatalog(), { den }, runs);

        Assert::AreEqual<size_t> (3, roots[0].children[0].children.size());
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r3"), roots[0].children[0].children[0].id);
        Assert::AreEqual (std::wstring (L"2026-12-12 08:00 (Full suite)"), roots[0].children[0].children[0].label);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r2"), roots[0].children[0].children[1].id);
        Assert::AreEqual (std::wstring (L"2026-12-11 08:00"), roots[0].children[0].children[1].label);
        Assert::AreEqual (DriveTestTreeModel::MakeRunNodeId (drive, "r1"), roots[0].children[0].children[2].id);
    }



    TEST_METHOD (Build_DriveRow_HasAGrayDotWhileUntested)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        std::string         drive = AddDriveOn (store, "One", den, DrivePositionKind::Slot, 6, 1, true);
        auto                roots = DriveTestTreeModel::Build (store.GetCatalog(), { den }, {});
        auto                icon  = roots[0].children[0].icon;



        Assert::IsNotNull (icon.get());
        Assert::AreEqual<int> (DriveTestTreeModel::kDotSizePx, icon->width);
        Assert::AreEqual<size_t> ((size_t) icon->width * (size_t) icon->height, icon->bgraPremul.size());
        Assert::IsTrue (DriveHealth::Untested == DriveTestTreeModel::GetDriveHealth (*store.FindDrive (drive), {}));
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



        Assert::AreEqual (std::wstring (L"2026-12-12 09:15"), DriveTestTreeModel::GetLastTestText (runs));
        Assert::AreEqual (std::wstring(), DriveTestTreeModel::GetLastTestText ({}));
    }
};
