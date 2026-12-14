#include "Pch.h"

#include "../../UiTests/InMemoryFileSystem.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignmentTests
//
//  The rules for matching a connection to a computer and its drives, and for
//  moving a drive. The store is over an in-memory file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveAssignmentTests)
{
public:

    static constexpr const wchar_t *  kRoot = L"C:/Profile";



    static DetectedPosition  MakeSlot (Byte slot, Byte driveNumber, DriveController controller = DriveController::DiskII, DriveKind kind = DriveKind::DiskII)
    {
        DetectedPosition  detected;



        detected.position.kind        = DrivePositionKind::Slot;
        detected.position.slot        = slot;
        detected.position.driveNumber = driveNumber;
        detected.position.controller  = controller;
        detected.kind                 = kind;

        return detected;
    }



    static DetectedPosition  MakeBuiltIn()
    {
        DetectedPosition  detected;



        detected.position.kind       = DrivePositionKind::BuiltIn;
        detected.position.controller = DriveController::Iwm;
        detected.kind                = DriveKind::BuiltIn525;

        return detected;
    }



    static DetectedPosition  MakeExternal()
    {
        DetectedPosition  detected;



        detected.position.kind       = DrivePositionKind::External;
        detected.position.controller = DriveController::Iwm;
        detected.kind                = DriveKind::Apple525;

        return detected;
    }



    static DrivePosition  MakeSlotPosition (Byte slot, Byte driveNumber)
    {
        return MakeSlot (slot, driveNumber).position;
    }



    TEST_METHOD (GetPositionLabel_BuiltInExternalAndSlot)
    {
        Assert::AreEqual (std::string ("Built-in"), DriveAssignment::GetPositionLabel (MakeBuiltIn().position));
        Assert::AreEqual (std::string ("External"), DriveAssignment::GetPositionLabel (MakeExternal().position));
        Assert::AreEqual (std::string ("Slot 6, drive 2"), DriveAssignment::GetPositionLabel (MakeSlotPosition (6, 2)));
    }



    TEST_METHOD (Connect_FirstTimeForAModel_CreatesTheComputer)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    result;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, result));

        Assert::IsTrue (result.isNewComputer);
        Assert::AreEqual<size_t> (1, store.GetCatalog().computers.size());
        Assert::AreEqual (std::string ("Apple //e"), store.FindComputer (result.computerId)->model);
        Assert::AreEqual (std::string ("2026-12-12T10:00:00Z"), store.FindComputer (result.computerId)->lastConnection);
        Assert::AreEqual (std::string ("2026-12-12T10:00:00Z"), store.FindComputer (result.computerId)->lastSeen);
    }



    TEST_METHOD (Connect_SecondTimeForAModel_MatchesTheComputerLastSeen)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    second;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (6, 1) }, second));

        Assert::IsFalse (second.isNewComputer);
        Assert::AreEqual (first.computerId, second.computerId);
        Assert::AreEqual<size_t> (1, store.GetCatalog().computers.size());
        Assert::AreEqual (std::string ("2026-12-13T10:00:00Z"), store.FindComputer (second.computerId)->lastConnection);
    }



    TEST_METHOD (Connect_TwoComputersOfAModel_MatchesTheOneThatConnectedLast)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         older    = store.AddComputer ("Den", "Apple //e");
        std::string         newer    = store.AddComputer ("Lab", "Apple //e");
        ConnectionResult    result;



        store.FindComputer (older)->lastConnection = "2026-12-12T10:00:00Z";
        store.FindComputer (newer)->lastConnection = "2026-12-11T10:00:00Z";

        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", {}, result));
        Assert::AreEqual (older, result.computerId);
    }



    TEST_METHOD (Connect_ADifferentModel_DoesNotMatchTheOtherModelsComputer)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         iie   = store.AddComputer ("Lab", "Apple //e");
        ConnectionResult    result;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //c", "2026-12-13T10:00:00Z", {}, result));

        Assert::IsTrue (result.isNewComputer);
        Assert::AreNotEqual (iie, result.computerId);
        Assert::AreEqual<size_t> (2, store.GetCatalog().computers.size());
    }



    TEST_METHOD (GetComputersOfModel_ListsKnownComputersOfThatModelOnly)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         a     = store.AddComputer ("A", "Apple //e");
        std::string         b     = store.AddComputer ("B", "Apple //c");
        std::string         c     = store.AddComputer ("C", "Apple //e");



        store.FindComputer (c)->lastConnection = "2026-12-12T10:00:00Z";

        std::vector<std::string>  ids = DriveAssignment::GetComputersOfModel (store.GetCatalog(), "Apple //e");

        Assert::AreEqual<size_t> (2, ids.size());
        Assert::AreEqual (c, ids[0], L"most recent first");
        Assert::AreEqual (a, ids[1]);
        Assert::AreEqual (std::string(), DriveAssignment::FindLastComputer (store.GetCatalog(), "Apple ///"));
        Assert::AreEqual (b, DriveAssignment::FindLastComputer (store.GetCatalog(), "Apple //c"));
    }



    TEST_METHOD (UseComputer_AnotherKnownComputer_GetsItsOwnDrivesAtTheDetectedPositions)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    chosen;
        std::string         other;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, first));

        other = store.AddComputer ("Other //e", "Apple //e");

        Assert::AreEqual (S_OK, DriveAssignment::UseComputer (store, other, "2026-12-13T10:00:00Z", { MakeSlot (6, 1) }, chosen));

        Assert::AreEqual (other, chosen.computerId);
        Assert::AreEqual<size_t> (1, chosen.newDriveIds.size(), L"the other computer had no drive at the position");
        Assert::AreNotEqual (first.driveIds[0], chosen.driveIds[0]);
    }



    TEST_METHOD (UseComputer_UnknownComputer_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    result;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), DriveAssignment::UseComputer (store, "c99", "2026-12-13T10:00:00Z", {}, result));
    }



    TEST_METHOD (Connect_NewPosition_GetsANewDriveLabeledByItsPosition)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    result;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 2), MakeExternal() }, result));

        Assert::AreEqual<size_t> (2, result.driveIds.size());
        Assert::AreEqual<size_t> (2, result.newDriveIds.size());
        Assert::AreEqual (std::string ("Slot 6, drive 2"), store.FindDrive (result.driveIds[0])->label);
        Assert::AreEqual (std::string ("External"), store.FindDrive (result.driveIds[1])->label);
        Assert::AreEqual (result.computerId, store.FindDrive (result.driveIds[0])->computerId);
        Assert::IsTrue (store.FindDrive (result.driveIds[0])->kind == DriveKind::DiskII);
        Assert::IsTrue (store.FindDrive (result.driveIds[0])->isDetected);
        Assert::IsFalse (store.FindDrive (result.driveIds[1])->isBuiltIn);
    }



    TEST_METHOD (Connect_PositionWithADriveFromLastTime_GetsThatDriveWithNoNewOne)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    second;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1), MakeSlot (6, 2) }, first));
        Assert::AreEqual (S_OK, store.RenameDrive (first.driveIds[1], "My second drive"));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (6, 2), MakeSlot (6, 1) }, second));

        Assert::IsTrue (second.newDriveIds.empty());
        Assert::AreEqual (first.driveIds[1], second.driveIds[0]);
        Assert::AreEqual (first.driveIds[0], second.driveIds[1]);
        Assert::AreEqual (std::string ("My second drive"), store.FindDrive (second.driveIds[0])->label);
        Assert::AreEqual<size_t> (2, store.GetCatalog().drives.size());
    }



    TEST_METHOD (Connect_DriveMovedHereByTheUser_KeepsItAtThatPositionOnTheNextConnection)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    second;
        std::string         spare = store.AddDrive ("Bench drive", DriveKind::Apple525, false);



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, spare, first.computerId, MakeSlotPosition (6, 1)));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (6, 1) }, second));

        Assert::AreEqual (spare, second.driveIds[0]);
        Assert::IsTrue (second.newDriveIds.empty());
    }



    TEST_METHOD (Connect_DriveNotDetectedThisTime_StaysListedAndFlaggedNotDetected)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    second;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1), MakeSlot (6, 2) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (6, 1) }, second));

        Drive  * missing = store.FindDrive (first.driveIds[1]);

        Assert::IsNotNull (missing);
        Assert::AreEqual (first.computerId, missing->computerId, L"attached to its computer");
        Assert::IsTrue (DriveAssignment::IsSamePlace (missing->position, MakeSlotPosition (6, 2)));
        Assert::IsFalse (missing->isDetected);
        Assert::IsTrue (store.FindDrive (first.driveIds[0])->isDetected);
    }



    TEST_METHOD (Connect_DriveReturnsAfterBeingMissing_IsDetectedAgainWithItsRuns)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    gone;
        ConnectionResult    back;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1), MakeSlot (6, 2) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (6, 1) }, gone));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-14T10:00:00Z", { MakeSlot (6, 1), MakeSlot (6, 2) }, back));

        Assert::AreEqual (first.driveIds[1], back.driveIds[1]);
        Assert::IsTrue (store.FindDrive (back.driveIds[1])->isDetected);
        Assert::IsTrue (back.newDriveIds.empty());
    }



    TEST_METHOD (Connect_ControllerChange_UpdatesTheDrivesControllerAndKeepsTheDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    second;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (5, 1, DriveController::DiskII) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (5, 1, DriveController::Iwm) }, second));

        Assert::AreEqual (first.driveIds[0], second.driveIds[0]);
        Assert::IsTrue (store.FindDrive (second.driveIds[0])->position.controller == DriveController::Iwm);
    }



    TEST_METHOD (CreateComputer_MakesABuiltInDriveForABuiltInPosition_AndNoOtherDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         id    = DriveAssignment::CreateComputer (store, "Den //c", "Apple //c", { MakeBuiltIn(), MakeExternal(), MakeSlot (6, 1) });



        Assert::AreEqual<size_t> (1, store.GetCatalog().drives.size());

        const Drive  & drive = store.GetCatalog().drives[0];

        Assert::IsTrue (drive.isBuiltIn);
        Assert::AreEqual (id, drive.computerId);
        Assert::AreEqual (std::string ("Built-in"), drive.label);
        Assert::IsTrue (drive.position.kind == DrivePositionKind::BuiltIn);
        Assert::AreEqual (std::string ("Den //c"), store.FindComputer (id)->label);
    }



    TEST_METHOD (Connect_NewComputerWithABuiltInPosition_HasItsBuiltInDriveDetected)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    result;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //c", "2026-12-12T10:00:00Z", { MakeBuiltIn(), MakeExternal() }, result));

        Assert::AreEqual<size_t> (2, store.GetCatalog().drives.size());
        Assert::AreEqual<size_t> (1, result.newDriveIds.size(), L"only the external drive is new; the built-in drive came with the computer");
        Assert::IsTrue (store.FindDrive (result.driveIds[0])->isBuiltIn);
        Assert::IsTrue (store.FindDrive (result.driveIds[0])->isDetected);
        Assert::IsFalse (store.FindDrive (result.driveIds[1])->isBuiltIn);
    }



    TEST_METHOD (MoveDrive_ABuiltInDrive_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    result;
        std::string         other = store.AddComputer ("Other", "Apple //e");



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //c", "2026-12-12T10:00:00Z", { MakeBuiltIn() }, result));

        const std::string  builtIn = result.driveIds[0];

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_OPERATION), DriveAssignment::MoveDrive (store, builtIn, other, MakeSlotPosition (6, 1)));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_OPERATION), DriveAssignment::MoveToNotAttached (store, builtIn));
        Assert::AreEqual (result.computerId, store.FindDrive (builtIn)->computerId);
        Assert::IsTrue (store.FindDrive (builtIn)->position.kind == DrivePositionKind::BuiltIn);
    }



    TEST_METHOD (MoveDrive_ToABuiltInPosition_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    result;
        std::string         spare = store.AddDrive ("Spare", DriveKind::Apple525, false);



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //c", "2026-12-12T10:00:00Z", { MakeBuiltIn() }, result));
        Assert::AreEqual (E_INVALIDARG, DriveAssignment::MoveDrive (store, spare, result.computerId, MakeBuiltIn().position));
        Assert::IsTrue (store.FindDrive (spare)->computerId.empty());
        Assert::AreEqual (result.computerId, store.FindDrive (result.driveIds[0])->computerId, L"the built-in drive was not displaced");
    }



    TEST_METHOD (MoveDrive_ToAPositionOnAnotherComputer_VacatesTheOldPosition)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        std::string         other;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, first));

        other = store.AddComputer ("Other", "Apple //e");

        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, first.driveIds[0], other, MakeSlotPosition (5, 2)));

        Assert::AreEqual (other, store.FindDrive (first.driveIds[0])->computerId);
        Assert::IsTrue (DriveAssignment::IsSamePlace (store.FindDrive (first.driveIds[0])->position, MakeSlotPosition (5, 2)));

        Drive  * vacated = nullptr;

        for (Drive & drive : store.GetCatalog().drives)
        {
            if (drive.computerId == first.computerId)
            {
                vacated = &drive;
            }
        }

        Assert::IsNull (vacated, L"nothing is left at the old position");
    }



    TEST_METHOD (MoveDrive_ToAnOccupiedPosition_DisplacesTheOccupantToNotAttached)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        std::string         spare = store.AddDrive ("Spare", DriveKind::Apple525, false);



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1), MakeSlot (6, 2) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, spare, first.computerId, MakeSlotPosition (6, 1)));

        Assert::AreEqual (first.computerId, store.FindDrive (spare)->computerId);
        Assert::IsTrue (store.FindDrive (spare)->isDetected, L"the position is detected and the drive took it");

        Assert::IsTrue (store.FindDrive (first.driveIds[0])->computerId.empty(), L"the displaced drive is not attached");
        Assert::IsFalse (store.FindDrive (first.driveIds[0])->isDetected);
        Assert::AreEqual (first.computerId, store.FindDrive (first.driveIds[1])->computerId, L"the other position is not touched");
    }



    TEST_METHOD (MoveDrive_ToTheSamePlace_ChangesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, first.driveIds[0], first.computerId, MakeSlotPosition (6, 1)));

        Assert::AreEqual (first.computerId, store.FindDrive (first.driveIds[0])->computerId);
        Assert::IsTrue (store.FindDrive (first.driveIds[0])->isDetected);
    }



    TEST_METHOD (MoveDrive_UnknownDriveOrComputer_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         spare = store.AddDrive ("Spare", DriveKind::Apple525, false);
        std::string         c1    = store.AddComputer ("A", "M");



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), DriveAssignment::MoveDrive (store, "d99", c1, MakeSlotPosition (6, 1)));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), DriveAssignment::MoveDrive (store, spare, "c99", MakeSlotPosition (6, 1)));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), DriveAssignment::MoveToNotAttached (store, "d99"));
    }



    TEST_METHOD (MoveToNotAttached_VacatesThePosition_AndKeepsTheDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        ConnectionResult    second;



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1) }, first));
        Assert::AreEqual (S_OK, DriveAssignment::MoveToNotAttached (store, first.driveIds[0]));

        Assert::IsNotNull (store.FindDrive (first.driveIds[0]));
        Assert::IsTrue (store.FindDrive (first.driveIds[0])->computerId.empty());
        Assert::IsFalse (store.FindDrive (first.driveIds[0])->isDetected);

        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-13T10:00:00Z", { MakeSlot (6, 1) }, second));
        Assert::AreEqual<size_t> (1, second.newDriveIds.size(), L"the position has no drive from last time, so it gets a new one");
        Assert::AreNotEqual (first.driveIds[0], second.driveIds[0]);
    }



    TEST_METHOD (GetDrivesForPosition_DiskIIFitsADiskIISlotOnly)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         diskII   = store.AddDrive ("Disk II", DriveKind::DiskII, false);
        std::string         apple    = store.AddDrive ("Apple 5.25", DriveKind::Apple525, false);
        std::string         unidisk  = store.AddDrive ("UniDisk", DriveKind::Unidisk35, false);
        std::string         c1       = store.AddComputer ("A", "M");



        std::vector<DriveChoice>  diskIISlot = DriveAssignment::GetDrivesForPosition (store.GetCatalog(), c1, MakeSlotPosition (6, 1));
        std::vector<DriveChoice>  iwmSlot    = DriveAssignment::GetDrivesForPosition (store.GetCatalog(), c1, MakeSlot (5, 1, DriveController::Iwm).position);
        std::vector<DriveChoice>  external   = DriveAssignment::GetDrivesForPosition (store.GetCatalog(), c1, MakeExternal().position);

        Assert::AreEqual<size_t> (2, diskIISlot.size());
        Assert::AreEqual (diskII, diskIISlot[0].driveId);
        Assert::AreEqual (apple,  diskIISlot[1].driveId);

        Assert::AreEqual<size_t> (2, iwmSlot.size());
        Assert::AreEqual (apple,   iwmSlot[0].driveId);
        Assert::AreEqual (unidisk, iwmSlot[1].driveId);

        Assert::AreEqual<size_t> (2, external.size());
        Assert::AreEqual (apple,   external[0].driveId);
        Assert::AreEqual (unidisk, external[1].driveId);
    }



    TEST_METHOD (GetDrivesForPosition_EachChoiceHasItsCurrentPlace)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    first;
        std::string         spare = store.AddDrive ("Spare", DriveKind::Apple525, false);



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //e", "2026-12-12T10:00:00Z", { MakeSlot (6, 1, DriveController::DiskII, DriveKind::Apple525) }, first));

        std::vector<DriveChoice>  choices = DriveAssignment::GetDrivesForPosition (store.GetCatalog(), first.computerId, MakeSlotPosition (6, 2));

        Assert::AreEqual<size_t> (2, choices.size());
        Assert::AreEqual (spare, choices[0].driveId, L"catalog order");
        Assert::IsTrue (choices[0].computerId.empty(), L"not attached");
        Assert::AreEqual (first.driveIds[0], choices[1].driveId);
        Assert::AreEqual (first.computerId, choices[1].computerId);
        Assert::IsTrue (DriveAssignment::IsSamePlace (choices[1].position, MakeSlotPosition (6, 1)));
    }



    TEST_METHOD (GetDrivesForPosition_BuiltInPositionFitsOnlyThatComputersBuiltInDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ConnectionResult    mine;
        std::string         spare = store.AddDrive ("Spare", DriveKind::Apple525, false);



        Assert::AreEqual (S_OK, DriveAssignment::Connect (store, "Apple //c", "2026-12-12T10:00:00Z", { MakeBuiltIn() }, mine));

        std::string  second = DriveAssignment::CreateComputer (store, "Second //c", "Apple //c", { MakeBuiltIn() });

        std::vector<DriveChoice>  choices = DriveAssignment::GetDrivesForPosition (store.GetCatalog(), mine.computerId, MakeBuiltIn().position);

        Assert::AreEqual<size_t> (1, choices.size());
        Assert::AreEqual (mine.driveIds[0], choices[0].driveId);
        Assert::AreNotEqual (spare, choices[0].driveId);
        Assert::IsFalse (second.empty());
    }
};
