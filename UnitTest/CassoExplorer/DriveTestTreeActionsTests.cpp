#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActionsTests
//
//  What each tree node's menu has, what can be renamed, moved, and deleted,
//  and what each change does to the catalog and the run files. The store is
//  over an in-memory file system.
//
//  The catalog the tests start from:
//    Den   (c1)  built-in drive d1, external drive d2 with a run
//    Lab   (c2)  slot 6 drive 1 Disk II d3
//    d4 is an external drive that is not attached
//    d5 is a 3.5-inch drive on no computer
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestTreeActionsTests)
{
public:

    static constexpr const wchar_t *  kRoot = L"C:/Profile";



    struct World
    {
        std::string  den;
        std::string  lab;
        std::string  denBuiltIn;
        std::string  denExternal;
        std::string  labDiskII;
        std::string  spare;
        std::string  spare35;
    };



    static bool  IsFailure (HRESULT hr)
    {
        return FAILED (hr);
    }



    static DiagnosticRun  MakeRun (const std::string & driveId, const char * timestamp)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;



        report.testId           = 2;
        report.timestamp        = timestamp;
        report.drive.slot       = 6;
        report.drive.drive      = 1;
        report.drive.controller = DriveController::DiskII;
        report.status           = DiagnosticStatus::Complete;
        report.results          = { 0x00, 0x7F };

        run.kind       = DiagnosticRunKind::Test;
        run.timestamp  = timestamp;
        run.computerId = "c1";
        run.driveId    = driveId;
        run.status     = DiagnosticStatus::Complete;

        run.reports.push_back (report);

        return run;
    }



    static std::string  Attach (DiagnosticStore & store, const std::string & label, DriveKind kind, bool isBuiltIn, const std::string & computerId, DrivePositionKind position, Byte slot, Byte driveNumber, DriveController controller)
    {
        std::string  id    = store.AddDrive (label, kind, isBuiltIn);
        Drive      * drive = store.FindDrive (id);



        drive->computerId           = computerId;
        drive->position.kind        = position;
        drive->position.slot        = slot;
        drive->position.driveNumber = driveNumber;
        drive->position.controller  = controller;

        return id;
    }



    static World  Build (DiagnosticStore & store)
    {
        World  world;



        world.den = store.AddComputer ("Den", "Apple //c");
        world.lab = store.AddComputer ("Lab", "Apple //e");

        world.denBuiltIn  = Attach (store, "Built-in", DriveKind::BuiltIn525, true,  world.den, DrivePositionKind::BuiltIn,  0, 1, DriveController::Iwm);
        world.denExternal = Attach (store, "Den external", DriveKind::Apple525, false, world.den, DrivePositionKind::External, 0, 2, DriveController::Iwm);
        world.labDiskII   = Attach (store, "Lab Disk II", DriveKind::DiskII, false, world.lab, DrivePositionKind::Slot, 6, 1, DriveController::DiskII);
        world.spare       = store.AddDrive ("Spare", DriveKind::Apple525, false);
        world.spare35     = store.AddDrive ("Spare 3.5", DriveKind::Unidisk35, false);

        return world;
    }



    static DriveTestSelection  ComputerNode (const std::string & id)
    {
        DriveTestSelection  selection;



        selection.kind       = DriveTestNodeKind::Computer;
        selection.computerId = id;

        return selection;
    }



    static DriveTestSelection  DriveNode (const std::string & id)
    {
        DriveTestSelection  selection;



        selection.kind    = DriveTestNodeKind::Drive;
        selection.driveId = id;

        return selection;
    }



    static DriveTestSelection  RunNode (const std::string & driveId, const std::string & runId)
    {
        DriveTestSelection  selection;



        selection.kind    = DriveTestNodeKind::Run;
        selection.driveId = driveId;
        selection.runId   = runId;

        return selection;
    }



    static DriveTestSelection  NotAttachedNode()
    {
        DriveTestSelection  selection;



        selection.kind = DriveTestNodeKind::NotAttached;

        return selection;
    }



    static std::vector<DriveTestTreeAction>  GetActions (const std::vector<DriveTestMenuEntry> & entries)
    {
        std::vector<DriveTestTreeAction>  actions;



        for (const DriveTestMenuEntry & entry : entries)
        {
            actions.push_back (entry.action);
        }

        return actions;
    }



    static const DriveTestMenuEntry * FindEntry (const std::vector<DriveTestMenuEntry> & entries, DriveTestTreeAction action)
    {
        const DriveTestMenuEntry  * found = nullptr;



        for (const DriveTestMenuEntry & entry : entries)
        {
            if (entry.action == action)
            {
                found = &entry;
            }
        }

        return found;
    }



    static size_t  CountRuns (DiagnosticStore & store, const std::string & driveId)
    {
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;
        HRESULT                     hr         = store.ListRuns (driveId, runs, unreadable);



        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual<size_t> (0, unreadable);

        return runs.size();
    }



    static DriveRunsByDrive  MakeRunsOf (DiagnosticStore & store, const std::string & driveId)
    {
        DriveRunsByDrive            runs;
        std::vector<DiagnosticRun>  list;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, store.ListRuns (driveId, list, unreadable));

        runs[driveId] = list;

        return runs;
    }



    //  The menu


    TEST_METHOD (GetMenu_Computer_HasRenameAndDelete)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), ComputerNode (world.den), {});



        Assert::AreEqual<size_t> (2, menu.size());
        Assert::IsTrue (GetActions (menu) == std::vector<DriveTestTreeAction> { DriveTestTreeAction::Rename, DriveTestTreeAction::Delete });
        Assert::IsTrue (menu[0].isEnabled);
        Assert::IsTrue (menu[1].isEnabled);
    }



    TEST_METHOD (GetMenu_ConnectedComputer_DisablesDelete)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        ComputerLinks       links = { { world.den, "COM3" } };
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), ComputerNode (world.den), links);



        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::Rename)->isEnabled);
        Assert::IsFalse (FindEntry (menu, DriveTestTreeAction::Delete)->isEnabled);
    }



    TEST_METHOD (GetMenu_ComputerThatIsNotConnected_EnablesDeleteWhileAnotherIs)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        ComputerLinks       links = { { world.den, "COM3" } };
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), ComputerNode (world.lab), links);



        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::Delete)->isEnabled);
    }



    TEST_METHOD (GetMenu_ExternalDrive_HasRenameMoveToReplaceWithAndDelete)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (world.denExternal), {});



        Assert::IsTrue (GetActions (menu) == std::vector<DriveTestTreeAction> { DriveTestTreeAction::Rename, DriveTestTreeAction::MoveTo, DriveTestTreeAction::ReplaceWith, DriveTestTreeAction::ExportReport, DriveTestTreeAction::Delete });
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::MoveTo)->isEnabled);
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::ExportReport)->isEnabled);
    }



    TEST_METHOD (GetMenu_BuiltInDrive_HasNoMoveTo)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (world.denBuiltIn), {});



        Assert::IsTrue (GetActions (menu) == std::vector<DriveTestTreeAction> { DriveTestTreeAction::Rename, DriveTestTreeAction::ExportReport, DriveTestTreeAction::Delete });
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::ExportReport)->isEnabled);
    }



    TEST_METHOD (GetMenu_DriveThatIsNotAttached_HasNoReplaceWith)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (world.spare), {});



        Assert::IsNull (FindEntry (menu, DriveTestTreeAction::ReplaceWith));
        Assert::IsNotNull (FindEntry (menu, DriveTestTreeAction::MoveTo));
    }



    TEST_METHOD (GetMenu_DetectedDrive_EnablesDeleteUnlessATestRunsOnIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        store.FindDrive (world.denExternal)->isDetected = true;

        auto  menu    = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (world.denExternal), {});
        auto  testing = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (world.denExternal), {}, true);

        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::Delete)->isEnabled);
        Assert::IsFalse (FindEntry (testing, DriveTestTreeAction::Delete)->isEnabled);
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::Rename)->isEnabled);
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::MoveTo)->isEnabled);
    }



    TEST_METHOD (GetMenu_DriveWithNowhereToMove_DisablesMoveTo)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         only  = store.AddDrive ("Only", DriveKind::Apple525, false);
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (only), {});



        Assert::IsFalse (FindEntry (menu, DriveTestTreeAction::MoveTo)->isEnabled);
    }



    TEST_METHOD (GetMenu_Run_HasChooseDiskMoveToExportAndDelete)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        auto                menu  = DriveTestTreeActions::GetMenu (store.GetCatalog(), RunNode (world.denExternal, "r1"), {});



        Assert::IsTrue (GetActions (menu) == std::vector<DriveTestTreeAction> { DriveTestTreeAction::ChooseDisk, DriveTestTreeAction::MoveTo, DriveTestTreeAction::ExportReport, DriveTestTreeAction::Delete });
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::Delete)->isEnabled);
        Assert::IsTrue (FindEntry (menu, DriveTestTreeAction::MoveTo)->isEnabled);
    }



    TEST_METHOD (GetMenu_RunWithLaterRuns_CanMoveThemWithIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        DriveTestSelection  onDisk = RunNode (world.denExternal, "r1");
        auto                menu   = DriveTestTreeActions::GetMenu (store.GetCatalog(), RunNode (world.denExternal, "r1"), {}, false, true);



        onDisk.diskId = "k1";

        Assert::IsNotNull (FindEntry (menu, DriveTestTreeAction::MoveLaterTo));
        Assert::IsNull (FindEntry (DriveTestTreeActions::GetMenu (store.GetCatalog(), onDisk, {}, false, true), DriveTestTreeAction::MoveLaterTo));
    }



    TEST_METHOD (GetMenu_NotAttachedNodeAndUnknownNodes_HaveNoMenu)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        Assert::IsTrue (DriveTestTreeActions::GetMenu (store.GetCatalog(), NotAttachedNode(), {}).empty());
        Assert::IsTrue (DriveTestTreeActions::GetMenu (store.GetCatalog(), ComputerNode ("c99"), {}).empty());
        Assert::IsTrue (DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode ("d99"), {}).empty());
        Assert::IsTrue (DriveTestTreeActions::GetMenu (store.GetCatalog(), RunNode ("d99", "r1"), {}).empty());
    }



    TEST_METHOD (GetMenu_Labels_HaveAccessKeysAndAccelerators)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        auto                drive = DriveTestTreeActions::GetMenu (store.GetCatalog(), DriveNode (world.denExternal), {});



        Assert::AreEqual (std::wstring (L"&Rename"),   FindEntry (drive, DriveTestTreeAction::Rename)->label);
        Assert::AreEqual (std::wstring (L"F2"),        FindEntry (drive, DriveTestTreeAction::Rename)->accelerator);
        Assert::AreEqual (std::wstring (L"&Move to..."), FindEntry (drive, DriveTestTreeAction::MoveTo)->label);
        Assert::AreEqual (std::wstring (L"Re&place with..."), FindEntry (drive, DriveTestTreeAction::ReplaceWith)->label);
        Assert::AreEqual (std::wstring (L"&Delete"),   FindEntry (drive, DriveTestTreeAction::Delete)->label);
        Assert::AreEqual (std::wstring (L"Del"),       FindEntry (drive, DriveTestTreeAction::Delete)->accelerator);
    }



    //  Rename


    TEST_METHOD (CanRename_ComputersAndDrivesIncludingBuiltIn)
    {
        InMemoryFileSystem   fs;
        DiagnosticStore      store (fs, kRoot);
        World                world   = Build (store);
        const auto         & catalog = store.GetCatalog();



        Assert::IsTrue (DriveTestTreeActions::CanRename (catalog, ComputerNode (world.den)));
        Assert::IsTrue (DriveTestTreeActions::CanRename (catalog, DriveNode (world.denBuiltIn)));
        Assert::IsTrue (DriveTestTreeActions::CanRename (catalog, DriveNode (world.denExternal)));
        Assert::IsFalse (DriveTestTreeActions::CanRename (catalog, RunNode (world.denExternal, "r1")));
        Assert::IsFalse (DriveTestTreeActions::CanRename (catalog, NotAttachedNode()));
        Assert::IsFalse (DriveTestTreeActions::CanRename (catalog, ComputerNode ("c99")));
    }



    TEST_METHOD (TryNormalizeLabel_TrimsBlanks)
    {
        std::string  label;



        Assert::IsTrue (DriveTestTreeActions::TryNormalizeLabel (L"  Den //c \t", label));
        Assert::AreEqual (std::string ("Den //c"), label);
    }



    TEST_METHOD (TryNormalizeLabel_EmptyOrBlank_IsNotAccepted)
    {
        std::string  label = "before";



        Assert::IsFalse (DriveTestTreeActions::TryNormalizeLabel (L"", label));
        Assert::IsFalse (DriveTestTreeActions::TryNormalizeLabel (L"   \t ", label));
        Assert::AreEqual (std::string ("before"), label);
    }



    TEST_METHOD (TryNormalizeLabel_AcceptsTheMaximumLengthAndNotMore)
    {
        std::string  label;



        Assert::IsTrue (DriveTestTreeActions::TryNormalizeLabel (std::wstring (DriveTestTreeActions::kMaxLabelLength, L'a'), label));
        Assert::IsFalse (DriveTestTreeActions::TryNormalizeLabel (std::wstring (DriveTestTreeActions::kMaxLabelLength + 1, L'a'), label));
    }



    TEST_METHOD (GetLabel_ComputerAndDrive_HaveTheirLabels)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        Assert::AreEqual (std::wstring (L"Den"),          DriveTestTreeActions::GetLabel (store.GetCatalog(), ComputerNode (world.den)));
        Assert::AreEqual (std::wstring (L"Den external"), DriveTestTreeActions::GetLabel (store.GetCatalog(), DriveNode (world.denExternal)));
        Assert::AreEqual (std::wstring(),                 DriveTestTreeActions::GetLabel (store.GetCatalog(), NotAttachedNode()));
    }



    TEST_METHOD (Rename_Computer_ChangesTheLabelAndSavesIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        DiagnosticStore     reloaded (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        Assert::AreEqual (S_OK, DriveTestTreeActions::Rename (store, ComputerNode (world.den), L"  Study  ", select));
        Assert::AreEqual (std::string ("Study"), store.FindComputer (world.den)->label);
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (world.den), select);

        Assert::AreEqual (S_OK, reloaded.Load());
        Assert::AreEqual (std::string ("Study"), reloaded.FindComputer (world.den)->label);
    }



    TEST_METHOD (Rename_BuiltInDrive_IsAllowed)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        Assert::AreEqual (S_OK, DriveTestTreeActions::Rename (store, DriveNode (world.denBuiltIn), L"Floppy", select));
        Assert::AreEqual (std::string ("Floppy"), store.FindDrive (world.denBuiltIn)->label);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (world.denBuiltIn), select);
    }



    TEST_METHOD (Rename_EmptyLabel_FailsAndChangesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        Assert::AreEqual (E_INVALIDARG, DriveTestTreeActions::Rename (store, DriveNode (world.denExternal), L"   ", select));
        Assert::AreEqual (std::string ("Den external"), store.FindDrive (world.denExternal)->label);
        Assert::IsTrue (select.empty());
    }



    TEST_METHOD (Rename_RunOrNotAttachedNode_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        Assert::IsTrue (IsFailure (DriveTestTreeActions::Rename (store, RunNode (world.denExternal, "r1"), L"New", select)));
        Assert::IsTrue (IsFailure (DriveTestTreeActions::Rename (store, NotAttachedNode(), L"New", select)));
    }



    //  Move a drive


    TEST_METHOD (GetDriveMoveTargets_ExternalDrive_ListsOtherComputersThenNotAttached)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                targets = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.denExternal);



        Assert::AreEqual<size_t> (2, targets.size());
        Assert::AreEqual (world.lab, targets[0].computerId);
        Assert::IsFalse (targets[0].isNotAttached);
        Assert::IsTrue (targets[0].position.kind == DrivePositionKind::External);
        Assert::AreEqual (std::wstring (L"Lab (External)"), targets[0].text);
        Assert::IsTrue (targets[1].isNotAttached);
        Assert::AreEqual (std::wstring (L"Not attached"), targets[1].text);
    }



    TEST_METHOD (GetDriveMoveTargets_DriveThatIsNotAttached_HasNoNotAttachedTarget)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                targets = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.spare);



        Assert::AreEqual<size_t> (2, targets.size());
        Assert::AreEqual (world.den, targets[0].computerId);
        Assert::AreEqual (world.lab, targets[1].computerId);
        Assert::IsFalse (targets[0].isNotAttached);
        Assert::IsFalse (targets[1].isNotAttached);
    }



    TEST_METHOD (GetDriveMoveTargets_BuiltInDrive_HasNone)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        Assert::IsTrue (DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.denBuiltIn).empty());
        Assert::IsTrue (DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), "d99").empty());
    }



    TEST_METHOD (GetDriveMoveTargets_DiskII_IsOnlyOfferedAComputerWithADiskIIController)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        std::string         other   = store.AddComputer ("Garage", "Apple ][+");
        std::string         labTwo  = Attach (store, "Garage Disk II", DriveKind::DiskII, false, other, DrivePositionKind::Slot, 6, 1, DriveController::DiskII);
        auto                targets = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.labDiskII);



        //  Den has no slot position that fits, and Garage's matches, with the
        //  drive that is there replaced.
        Assert::AreEqual<size_t> (2, targets.size());
        Assert::AreEqual (other, targets[0].computerId);
        Assert::AreEqual (std::wstring (L"Garage (Slot 6, drive 1, replaces \"Garage Disk II\")"), targets[0].text);
        Assert::IsTrue (targets[1].isNotAttached);
    }



    TEST_METHOD (GetDriveMoveTargets_PositionHeldByADriveOfAnotherKind_IsNotOffered)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                targets = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.spare35);



        //  Den's external position has a 5.25-inch drive, and a 3.5-inch
        //  drive fits an external position only. Lab's is free.
        Assert::AreEqual<size_t> (1, targets.size());
        Assert::AreEqual (world.lab, targets[0].computerId);
    }



    TEST_METHOD (GetDriveMoveTargets_ExternalPositionHeldByADriveOfTheSameKind_IsOfferedAsAReplacement)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                targets = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.spare);



        Assert::AreEqual (world.den, targets[0].computerId);
        Assert::AreEqual (std::wstring (L"Den (External, replaces \"Den external\")"), targets[0].text);
    }



    TEST_METHOD (MoveDrive_ToAnotherComputer_MovesItWithItsRunsAndSavesIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        DiagnosticStore     reloaded (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       run   = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        std::wstring        select;
        DriveMoveTarget     target = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.denExternal)[0];



        Assert::AreEqual (S_OK, store.SaveRun (run));
        Assert::AreEqual (S_OK, DriveTestTreeActions::MoveDrive (store, world.denExternal, target, select));

        Assert::AreEqual (world.lab, store.FindDrive (world.denExternal)->computerId);
        Assert::IsTrue (store.FindDrive (world.denExternal)->position.kind == DrivePositionKind::External);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (world.denExternal), select);
        Assert::AreEqual<size_t> (1, CountRuns (store, world.denExternal));

        Assert::AreEqual (S_OK, reloaded.Load());
        Assert::AreEqual (world.lab, reloaded.FindDrive (world.denExternal)->computerId);
    }



    TEST_METHOD (MoveDrive_ToAPositionAnotherDriveHas_NotAttachesThatDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        DriveMoveTarget     target = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.spare)[0];
        std::wstring        select;



        Assert::AreEqual (world.den, target.computerId);
        Assert::AreEqual (S_OK, DriveTestTreeActions::MoveDrive (store, world.spare, target, select));

        Assert::AreEqual (world.den, store.FindDrive (world.spare)->computerId);
        Assert::IsTrue (store.FindDrive (world.denExternal)->computerId.empty());
    }



    TEST_METHOD (MoveDrive_ToNotAttached_DetachesIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                targets = DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.denExternal);
        std::wstring        select;



        Assert::AreEqual (S_OK, DriveTestTreeActions::MoveDrive (store, world.denExternal, targets.back(), select));
        Assert::IsTrue (store.FindDrive (world.denExternal)->computerId.empty());
    }



    TEST_METHOD (MoveDrive_ToATargetThatWasNotOffered_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        DriveMoveTarget     target;
        std::wstring        select;



        //  No drive moves to a built-in position, or to the computer it is on.
        target.computerId    = world.lab;
        target.position.kind = DrivePositionKind::BuiltIn;

        Assert::IsTrue (IsFailure (DriveTestTreeActions::MoveDrive (store, world.denExternal, target, select)));

        target.computerId = world.den;
        target.position   = store.FindDrive (world.denExternal)->position;

        Assert::IsTrue (IsFailure (DriveTestTreeActions::MoveDrive (store, world.denExternal, target, select)));
        Assert::AreEqual (world.den, store.FindDrive (world.denExternal)->computerId);
    }



    TEST_METHOD (MoveDrive_BuiltInDrive_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        DriveMoveTarget     target;
        std::wstring        select;



        target.isNotAttached = true;

        Assert::IsTrue (IsFailure (DriveTestTreeActions::MoveDrive (store, world.denBuiltIn, target, select)));
        Assert::AreEqual (world.den, store.FindDrive (world.denBuiltIn)->computerId);
    }



    //  Drop a drive on a node


    TEST_METHOD (TryGetDropTarget_AnotherComputer_IsTheSameTargetAsMoveTo)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsTrue (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, ComputerNode (world.lab), target, nodeId));
        Assert::AreEqual (world.lab, target.computerId);
        Assert::IsFalse (target.isNotAttached);
        Assert::IsTrue (target.position.kind == DrivePositionKind::External);
    }



    TEST_METHOD (TryGetDropTarget_TheComputerTheDriveIsOn_IsNotAllowed)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, ComputerNode (world.den), target, nodeId));
    }



    TEST_METHOD (TryGetDropTarget_NotAttached_IsAllowedOnlyForAnAttachedDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsTrue (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, NotAttachedNode(), target, nodeId));
        Assert::IsTrue (target.isNotAttached);
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.spare, NotAttachedNode(), target, nodeId));
    }



    TEST_METHOD (TryGetDropTarget_BuiltInDrive_IsNeverAllowed)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denBuiltIn, ComputerNode (world.lab), target, nodeId));
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denBuiltIn, NotAttachedNode(), target, nodeId));
    }



    TEST_METHOD (TryGetDropTarget_DriveAndRunNodes_AreTheComputerTheyAreUnder)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsTrue  (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.labDiskII), target, nodeId));
        Assert::AreEqual (world.lab, target.computerId);
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (world.lab), nodeId);

        nodeId.clear();

        Assert::IsTrue  (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, RunNode (world.labDiskII, "r1"), target, nodeId));
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (world.lab), nodeId);

        Assert::IsTrue  (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.spare), target, nodeId));
        Assert::IsTrue  (target.isNotAttached);
        Assert::AreEqual (std::wstring (DriveTestTreeModel::kNotAttachedId), nodeId);

        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.denBuiltIn), target, nodeId));
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, RunNode (world.denExternal, "r1"), target, nodeId));
    }



    TEST_METHOD (TryGetDropTarget_EmulatedAndRealComputers_DoNotTradeDrives)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        DriveAssignment::SetEmulated (store, world.den, true);
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, ComputerNode (world.lab), target, nodeId), L"to a computer not yet known");

        DriveAssignment::SetEmulated (store, world.lab, false);

        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, ComputerNode (world.lab), target, nodeId), L"emulator to real");
        Assert::IsTrue  (DriveTestTreeActions::GetDriveMoveTargets (store.GetCatalog(), world.denExternal).size() == 1, L"only Not attached");
        Assert::IsTrue  (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, NotAttachedNode(), target, nodeId));

        Assert::AreEqual (S_OK, DriveAssignment::MoveToNotAttached (store, world.denExternal));
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, ComputerNode (world.lab), target, nodeId), L"a drive off an emulator stays an emulator's");
        HRESULT  hrMove = DriveAssignment::MoveDrive (store, world.denExternal, world.lab, store.FindDrive (world.labDiskII)->position);

        Assert::IsTrue  (FAILED (hrMove));
    }



    TEST_METHOD (TryGetDropTarget_UnknownNodes_AreNotAllowed)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, DriveNode ("d99"), target, nodeId));
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.denExternal, ComputerNode ("c99"), target, nodeId));
        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), "d99", ComputerNode (world.lab), target, nodeId));
    }



    TEST_METHOD (TryGetDropTarget_DiskIIOnAComputerWithNoDiskIIController_IsNotAllowed)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DriveMoveTarget     target;
        std::wstring        nodeId;



        Assert::IsFalse (DriveTestTreeActions::TryGetDropTarget (store.GetCatalog(), world.labDiskII, ComputerNode (world.den), target, nodeId));
    }



    //  Moving runs


    TEST_METHOD (GetRunMoveTargets_AreTheOtherExternalDrivesWithTests)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                targets = DriveTestTreeActions::GetRunMoveTargets (store.GetCatalog(), world.denExternal);



        Assert::AreEqual<size_t> (2, targets.size());
        Assert::AreEqual (world.labDiskII, targets[0].driveId);
        Assert::AreEqual (std::wstring (L"Lab Disk II (on Lab)"), targets[0].text);
        Assert::AreEqual (world.spare, targets[1].driveId);
        Assert::AreEqual (std::wstring (L"Spare (not attached)"), targets[1].text);

        Assert::IsTrue (DriveTestTreeActions::GetRunMoveTargets (store.GetCatalog(), world.denBuiltIn).empty(), L"no other built-in drive");
    }



    TEST_METHOD (GetRunMoveTargets_EmulatedAndRealDrives_DoNotTradeRuns)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        store.FindDrive (world.denExternal)->isEmulated = false;
        store.FindDrive (world.labDiskII)->isEmulated   = true;

        auto  targets = DriveTestTreeActions::GetRunMoveTargets (store.GetCatalog(), world.denExternal);

        Assert::AreEqual<size_t> (1, targets.size());
        Assert::AreEqual (world.spare, targets[0].driveId);
    }



    TEST_METHOD (TryGetRunDropTarget_ADriveOrARunUnderIt_IsThatDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        DriveTestSelection  onDisk = RunNode (world.spare, "r9");
        std::string         driveId;



        onDisk.diskId = "k1";

        Assert::IsTrue (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.spare), driveId));
        Assert::AreEqual (world.spare, driveId);
        Assert::IsTrue (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, RunNode (world.labDiskII, "r9"), driveId));
        Assert::AreEqual (world.labDiskII, driveId);

        Assert::IsFalse (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.denExternal), driveId));
        Assert::IsFalse (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.denBuiltIn), driveId));
        Assert::IsFalse (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, DriveNode (world.spare35), driveId));
        Assert::IsFalse (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, ComputerNode (world.lab), driveId));
        Assert::IsFalse (DriveTestTreeActions::TryGetRunDropTarget (store.GetCatalog(), world.denExternal, onDisk, driveId));
    }



    TEST_METHOD (MoveRuns_ARunAndTheLaterOnes_LeavesTheEarlierOnes)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        DiagnosticRun       first  = MakeRun (world.denExternal, "2026-12-10T09:30:15Z");
        DiagnosticRun       second = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        DiagnosticRun       third  = MakeRun (world.denExternal, "2026-12-12T09:30:15Z");
        std::wstring        select;



        Assert::AreEqual (S_OK, store.SaveRun (first));
        Assert::AreEqual (S_OK, store.SaveRun (second));
        Assert::AreEqual (S_OK, store.SaveRun (third));

        DriveRunsByDrive          runs  = MakeRunsOf (store, world.denExternal);
        std::vector<std::string>  later = DriveTestTreeActions::GetRunAndLater (runs, world.denExternal, second.id);

        Assert::IsTrue (later == std::vector<std::string> { third.id, second.id });
        Assert::IsTrue (DriveTestTreeActions::GetRunAndLater (runs, world.denExternal, "r999").empty());

        Assert::AreEqual (S_OK, DriveTestTreeActions::MoveRuns (store, world.denExternal, later, world.spare, select));

        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (world.spare), select);
        Assert::AreEqual (first.id, MakeRunsOf (store, world.denExternal)[world.denExternal].at (0).id);
        Assert::AreEqual<size_t> (1, CountRuns (store, world.denExternal));
        Assert::AreEqual<size_t> (2, CountRuns (store, world.spare));
    }



    TEST_METHOD (MoveRuns_ToADriveThatWasNotOffered_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       run   = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        std::wstring        select;



        Assert::AreEqual (S_OK, store.SaveRun (run));

        Assert::IsTrue (IsFailure (DriveTestTreeActions::MoveRuns (store, world.denExternal, { run.id }, world.denBuiltIn, select)));
        Assert::AreEqual<size_t> (1, CountRuns (store, world.denExternal));
    }



    //  Delete


    TEST_METHOD (Delete_Run_RemovesItsFileAndSelectsItsDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       first = MakeRun (world.denExternal, "2026-12-10T09:30:15Z");
        DiagnosticRun       other = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        std::wstring        select;



        Assert::AreEqual (S_OK, store.SaveRun (first));
        Assert::AreEqual (S_OK, store.SaveRun (other));
        Assert::AreEqual (S_OK, DriveTestTreeActions::Delete (store, RunNode (world.denExternal, first.id), {}, select));

        Assert::AreEqual<size_t> (1, CountRuns (store, world.denExternal));
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (world.denExternal), select);
    }



    TEST_METHOD (Delete_UnknownRun_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       run   = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        std::wstring        select;



        Assert::AreEqual (S_OK, store.SaveRun (run));

        Assert::IsTrue (IsFailure (DriveTestTreeActions::Delete (store, RunNode (world.denExternal, "r999"), {}, select)));
        Assert::AreEqual<size_t> (1, CountRuns (store, world.denExternal));
    }



    TEST_METHOD (Delete_Drive_RemovesItsRunsAndSelectsItsComputer)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        DiagnosticStore     reloaded (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       run   = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        std::wstring        select;



        Assert::AreEqual (S_OK, store.SaveRun (run));
        Assert::AreEqual (S_OK, DriveTestTreeActions::Delete (store, DriveNode (world.denExternal), {}, select));

        Assert::IsNull (store.FindDrive (world.denExternal));
        Assert::AreEqual<size_t> (0, CountRuns (store, world.denExternal));
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (world.den), select);

        Assert::AreEqual (S_OK, reloaded.Load());
        Assert::IsNull (reloaded.FindDrive (world.denExternal));
    }



    TEST_METHOD (Delete_DriveThatIsNotAttached_SelectsNotAttachedWhileOthersRemain)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        Assert::AreEqual (S_OK, DriveTestTreeActions::Delete (store, DriveNode (world.spare), {}, select));
        Assert::AreEqual (std::wstring (DriveTestTreeModel::kNotAttachedId), select);

        Assert::AreEqual (S_OK, DriveTestTreeActions::Delete (store, DriveNode (world.spare35), {}, select));
        Assert::IsTrue (select.empty());
    }



    TEST_METHOD (Delete_Computer_NotAttachesItsExternalDrivesAndRemovesItsBuiltInDrivesWithTheirRuns)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        DiagnosticStore     reloaded (fs, kRoot);
        World               world    = Build (store);
        DiagnosticRun       builtRun = MakeRun (world.denBuiltIn, "2026-12-10T09:30:15Z");
        DiagnosticRun       extRun   = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");
        std::wstring        select;



        Assert::AreEqual (S_OK, store.SaveRun (builtRun));
        Assert::AreEqual (S_OK, store.SaveRun (extRun));
        Assert::AreEqual (S_OK, DriveTestTreeActions::Delete (store, ComputerNode (world.den), {}, select));

        Assert::IsNull (store.FindComputer (world.den));
        Assert::IsNull (store.FindDrive (world.denBuiltIn));
        Assert::AreEqual<size_t> (0, CountRuns (store, world.denBuiltIn));

        Assert::IsNotNull (store.FindDrive (world.denExternal));
        Assert::IsTrue (store.FindDrive (world.denExternal)->computerId.empty());
        Assert::AreEqual<size_t> (1, CountRuns (store, world.denExternal));
        Assert::AreEqual (std::wstring (DriveTestTreeModel::kNotAttachedId), select);

        Assert::AreEqual (S_OK, reloaded.Load());
        Assert::IsNull (reloaded.FindComputer (world.den));
    }



    TEST_METHOD (Delete_ConnectedComputer_FailsAndChangesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        ComputerLinks       links = { { world.den, "COM3" } };
        std::wstring        select;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), DriveTestTreeActions::Delete (store, ComputerNode (world.den), links, select));
        Assert::IsNotNull (store.FindComputer (world.den));
        Assert::IsNotNull (store.FindDrive (world.denBuiltIn));
        Assert::IsTrue (select.empty());
    }



    TEST_METHOD (Delete_DetectedExternalDrive_LeavesItsPositionEmpty)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        store.FindDrive (world.denExternal)->isDetected = true;

        Assert::AreEqual (S_OK, DriveTestTreeActions::Delete (store, DriveNode (world.denExternal), {}, select));
        Assert::IsNull (store.FindDrive (world.denExternal));
        Assert::AreEqual (DriveTestTreeModel::MakeComputerNodeId (world.den), select);

        for (const Drive & drive : store.GetCatalog().drives)
        {
            Assert::IsTrue (drive.computerId != world.den || drive.isBuiltIn);
        }
    }



    TEST_METHOD (Delete_DetectedBuiltInDrive_FailsAndChangesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        store.FindDrive (world.denBuiltIn)->isDetected = true;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), DriveTestTreeActions::Delete (store, DriveNode (world.denBuiltIn), {}, select));
        Assert::IsNotNull (store.FindDrive (world.denBuiltIn));
    }



    //  Replace with


    TEST_METHOD (GetReplacements_ExternalDrive_ListsTheOtherDrivesThatFitThenNewDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world   = Build (store);
        auto                options = DriveTestTreeActions::GetReplacements (store.GetCatalog(), world.denExternal);



        Assert::AreEqual<size_t> (3, options.size());
        Assert::AreEqual (std::wstring (L"Spare (not attached)"), options[0].text);
        Assert::AreEqual (std::wstring (L"Spare 3.5 (not attached)"), options[1].text);
        Assert::IsTrue (options[2].isNewDrive);

        Assert::IsTrue (DriveTestTreeActions::GetReplacements (store.GetCatalog(), world.denBuiltIn).empty());
        Assert::IsTrue (DriveTestTreeActions::GetReplacements (store.GetCatalog(), world.spare).empty());
        Assert::IsTrue (DriveTestTreeActions::GetReplacements (store.GetCatalog(), "d99").empty());
    }



    TEST_METHOD (Replace_WithADrive_SwapsThemAndSavesIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        DiagnosticStore     reloaded (fs, kRoot);
        World               world = Build (store);
        std::wstring        select;



        store.FindDrive (world.denExternal)->isDetected = true;

        Assert::AreEqual (S_OK, DriveTestTreeActions::Replace (store, world.denExternal, DriveTestTreeActions::GetReplacements (store.GetCatalog(), world.denExternal)[0], select));
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (world.spare), select);
        Assert::AreEqual (world.den, store.FindDrive (world.spare)->computerId);
        Assert::IsTrue (store.FindDrive (world.spare)->isDetected);
        Assert::IsTrue (store.FindDrive (world.denExternal)->computerId.empty());

        Assert::AreEqual (S_OK, reloaded.Load());
        Assert::AreEqual (world.den, reloaded.FindDrive (world.spare)->computerId);
    }



    TEST_METHOD (Replace_WithANewDrive_SelectsIt)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world  = Build (store);
        size_t              before = store.GetCatalog().drives.size();
        std::wstring        select;



        Assert::AreEqual (S_OK, DriveTestTreeActions::Replace (store, world.denExternal, DriveTestTreeActions::GetReplacements (store.GetCatalog(), world.denExternal).back(), select));
        Assert::AreEqual (before + 1, store.GetCatalog().drives.size());
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (store.GetCatalog().drives.back().id), select);
        Assert::AreEqual (world.den, store.GetCatalog().drives.back().computerId);
    }



    TEST_METHOD (Replace_WithADriveThatWasNotOffered_Fails)
    {
        InMemoryFileSystem   fs;
        DiagnosticStore      store (fs, kRoot);
        World                world = Build (store);
        ComputerDriveOption  option;
        std::wstring         select;



        option.driveId = world.labDiskII;

        Assert::IsTrue (IsFailure (DriveTestTreeActions::Replace (store, world.denExternal, option, select)));
        Assert::AreEqual (world.den, store.FindDrive (world.denExternal)->computerId);
        Assert::AreEqual (world.lab, store.FindDrive (world.labDiskII)->computerId);
    }



    TEST_METHOD (CanDelete_RunsAndDrivesAndComputersThatAreNotInUse)
    {
        InMemoryFileSystem   fs;
        DiagnosticStore      store (fs, kRoot);
        World                world   = Build (store);
        ComputerLinks        links   = { { world.den, "COM3" } };
        const auto         & catalog = store.GetCatalog();



        Assert::IsFalse (DriveTestTreeActions::CanDelete (catalog, ComputerNode (world.den), links));
        Assert::IsTrue (DriveTestTreeActions::CanDelete (catalog, ComputerNode (world.lab), links));
        Assert::IsTrue (DriveTestTreeActions::CanDelete (catalog, DriveNode (world.denBuiltIn), links));
        Assert::IsTrue (DriveTestTreeActions::CanDelete (catalog, RunNode (world.denExternal, "r1"), links));
        Assert::IsFalse (DriveTestTreeActions::CanDelete (catalog, NotAttachedNode(), links));
        Assert::IsFalse (DriveTestTreeActions::CanDelete (catalog, ComputerNode ("c99"), links));
    }



    //  The confirmation


    TEST_METHOD (GetDeleteText_Run_HasTheRunsDateAndDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       run   = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");



        Assert::AreEqual (S_OK, store.SaveRun (run));

        DriveRunsByDrive  runs = MakeRunsOf (store, world.denExternal);

        Assert::AreEqual (L"Delete the run from " + DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp ("2026-12-11T09:30:15Z")) + L" on \"Den\u00A0external\"? This can't be undone.",
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), runs, RunNode (world.denExternal, run.id)));
    }



    TEST_METHOD (GetDeleteText_Drive_HasTheCountOfRunsItDeletes)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);
        DiagnosticRun       first = MakeRun (world.denExternal, "2026-12-10T09:30:15Z");
        DiagnosticRun       other = MakeRun (world.denExternal, "2026-12-11T09:30:15Z");



        Assert::AreEqual (std::wstring (L"Delete the drive \"Den\u00A0external\"? This can't be undone."),
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), {}, DriveNode (world.denExternal)));

        Assert::AreEqual (S_OK, store.SaveRun (first));

        Assert::AreEqual (std::wstring (L"Delete the drive \"Den\u00A0external\" and its saved run? This can't be undone."),
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), MakeRunsOf (store, world.denExternal), DriveNode (world.denExternal)));

        Assert::AreEqual (S_OK, store.SaveRun (other));

        Assert::AreEqual (std::wstring (L"Delete the drive \"Den\u00A0external\" and its 2 saved runs? This can't be undone."),
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), MakeRunsOf (store, world.denExternal), DriveNode (world.denExternal)));
    }



    //  A message box breaks a line at a space and between "]" and "[", so the
    //  label has neither place: a no-break space, and a word joiner between
    //  the brackets.
    TEST_METHOD (GetDeleteText_LabelWithBrackets_StaysOnOneLine)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        store.FindDrive (world.denExternal)->label = "Disk ][";

        Assert::AreEqual (std::wstring (L"Delete the drive \"Disk\u00A0]\u2060[\"? This can't be undone."),
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), {}, DriveNode (world.denExternal)));
    }



    TEST_METHOD (GetDeleteText_Computer_SaysWhatHappensToItsDrives)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        Assert::AreEqual (std::wstring (L"Delete the computer \"Den\"? Its built-in drive and the runs saved for it are deleted. Its external drive is moved to Not attached. This can't be undone."),
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), {}, ComputerNode (world.den)));

        Assert::AreEqual (std::wstring (L"Delete the computer \"Lab\"? Its external drive is moved to Not attached. This can't be undone."),
                          DriveTestTreeActions::GetDeleteText (store.GetCatalog(), {}, ComputerNode (world.lab)));
    }



    TEST_METHOD (GetDeleteText_NodeWithoutADelete_IsEmpty)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        World               world = Build (store);



        Assert::IsTrue (DriveTestTreeActions::GetDeleteText (store.GetCatalog(), {}, NotAttachedNode()).empty());
        Assert::IsTrue (DriveTestTreeActions::GetDeleteText (store.GetCatalog(), {}, ComputerNode ("c99")).empty());
    }
};
