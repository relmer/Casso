#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnectionsTests
//
//  Which CassoLink connection is which computer: matching a ready connection
//  to a computer of its model, the drives it reported, and the state of the
//  computer and its drives after a connection goes away.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestConnectionsTests)
{
public:

    static constexpr const wchar_t *  kRoot = L"C:/Profile";
    static constexpr const char *     kNow1 = "2026-12-12T10:00:00Z";
    static constexpr const char *     kNow2 = "2026-12-13T10:00:00Z";



    static DriveTestLinkInfo  MakeLink (const std::string & link, const std::string & model, Byte driveMap, bool isReady = true)
    {
        DriveTestLinkInfo  info;



        info.link      = link;
        info.model     = model;
        info.isReady   = isReady;
        info.positions = DriveTestConnections::GetDetectedPositions (model, DriveController::DiskII, driveMap);

        return info;
    }



    TEST_METHOD (GetDetectedPositions_AnIIe_HasSlotSixDrives)
    {
        auto  positions = DriveTestConnections::GetDetectedPositions ("Apple //e", DriveController::DiskII, 0x03);



        Assert::AreEqual<size_t> (2, positions.size());
        Assert::IsTrue (DrivePositionKind::Slot == positions[0].position.kind);
        Assert::AreEqual<int> (6, positions[0].position.slot);
        Assert::AreEqual<int> (1, positions[0].position.driveNumber);
        Assert::AreEqual<int> (2, positions[1].position.driveNumber);
        Assert::IsTrue (DriveKind::DiskII == positions[0].kind);
    }



    TEST_METHOD (GetDetectedPositions_AnIIc_HasBuiltInThenExternal)
    {
        auto  positions = DriveTestConnections::GetDetectedPositions ("Apple //c", DriveController::Iwm, 0x03);
        auto  onlyOne   = DriveTestConnections::GetDetectedPositions ("Apple //c", DriveController::Iwm, 0x02);



        Assert::AreEqual<size_t> (2, positions.size());
        Assert::IsTrue (DrivePositionKind::BuiltIn == positions[0].position.kind);
        Assert::IsTrue (DriveKind::BuiltIn525 == positions[0].kind);
        Assert::IsTrue (DrivePositionKind::External == positions[1].position.kind);
        Assert::AreEqual<size_t> (1, onlyOne.size());
        Assert::IsTrue (DrivePositionKind::External == onlyOne[0].position.kind);
    }



    TEST_METHOD (GetDriveNumber_AndSlot_AreTheControllers)
    {
        DrivePosition  builtIn;
        DrivePosition  external;
        DrivePosition  slot;



        builtIn.kind       = DrivePositionKind::BuiltIn;
        external.kind      = DrivePositionKind::External;
        slot.kind          = DrivePositionKind::Slot;
        slot.driveNumber   = 2;
        slot.slot          = 5;

        Assert::AreEqual (1, DriveTestConnections::GetDriveNumber (builtIn));
        Assert::AreEqual (2, DriveTestConnections::GetDriveNumber (external));
        Assert::AreEqual (2, DriveTestConnections::GetDriveNumber (slot));

        Assert::AreEqual (6, (int) DriveTestConnections::GetSlotNumber (builtIn),  L"a //c's drives are on the controller at slot 6");
        Assert::AreEqual (6, (int) DriveTestConnections::GetSlotNumber (external), L"a //c's drives are on the controller at slot 6");
        Assert::AreEqual (5, (int) DriveTestConnections::GetSlotNumber (slot));
    }



    TEST_METHOD (Sync_ReadyConnection_CreatesAndConnectsAComputerWithItsDrives)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow1, isChanged));

        Assert::IsTrue (isChanged);
        Assert::AreEqual<size_t> (1, store.GetCatalog().computers.size());
        Assert::AreEqual<size_t> (2, store.GetCatalog().drives.size());
        Assert::AreEqual<size_t> (1, connections.GetConnectedComputerIds().size());
        Assert::AreEqual (store.GetCatalog().computers[0].id, connections.FindComputerOfLink ("Home"));
        Assert::AreEqual (std::string ("Home"), connections.FindLinkOfComputer (store.GetCatalog().computers[0].id));
        Assert::IsTrue (store.GetCatalog().drives[0].isDetected);
    }



    TEST_METHOD (Sync_SameStateAgain_ChangesNothing)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow1, isChanged));
        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow2, isChanged));

        Assert::IsFalse (isChanged);
        Assert::AreEqual<size_t> (1, store.GetCatalog().computers.size());
    }



    TEST_METHOD (Sync_ConnectionNotReady_IsNotMatched)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03, false) }, kNow1, isChanged));

        Assert::IsFalse (isChanged);
        Assert::IsTrue (store.GetCatalog().computers.empty());
        Assert::IsTrue (connections.GetConnectedComputerIds().empty());
    }



    TEST_METHOD (Sync_ConnectionGoesAway_LeavesTheComputerNotConnectedAndDrivesNotDetected)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow1, isChanged));
        Assert::AreEqual (S_OK, connections.Sync ({}, kNow2, isChanged));

        Assert::IsTrue (isChanged);
        Assert::IsTrue (connections.GetConnectedComputerIds().empty());
        Assert::AreEqual (std::string(), connections.FindComputerOfLink ("Home"));
        Assert::IsFalse (store.GetCatalog().drives[0].isDetected);
        Assert::AreEqual (std::string (kNow2), store.GetCatalog().computers[0].lastSeen);
        Assert::AreEqual<size_t> (2, store.GetCatalog().drives.size());
    }



    TEST_METHOD (Sync_ConnectsAgain_TakesTheSameComputer)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow1, isChanged));
        Assert::AreEqual (S_OK, connections.Sync ({}, kNow1, isChanged));
        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow2, isChanged));

        Assert::AreEqual<size_t> (1, store.GetCatalog().computers.size());
        Assert::AreEqual<size_t> (1, connections.GetConnectedComputerIds().size());
        Assert::IsTrue (store.GetCatalog().drives[0].isDetected);
    }



    TEST_METHOD (Sync_TwoConnectionsOfAModel_GetTwoComputers)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x01), MakeLink ("Lab", "Apple //e", 0x01) }, kNow1, isChanged));

        Assert::AreEqual<size_t> (2, store.GetCatalog().computers.size());
        Assert::AreEqual<size_t> (2, connections.GetConnectedComputerIds().size());
        Assert::AreNotEqual (connections.FindComputerOfLink ("Home"), connections.FindComputerOfLink ("Lab"));
    }



    //  Drive 1 is moved to Not attached and back, to a position the Apple
    //  reported and no drive has. Its row isn't dimmed once it is there.
    TEST_METHOD (UpdateDetected_DriveMovedToAReportedPosition_IsDetectedThere)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;
        std::string           computerId;
        std::string           driveId;
        DrivePosition         position;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("COM3", "Apple //e", 0x03) }, kNow1, isChanged));

        computerId = connections.FindComputerOfLink ("COM3");
        driveId    = store.GetCatalog().drives.front().id;
        position   = store.GetCatalog().drives.front().position;

        Assert::AreEqual (S_OK, DriveAssignment::MoveToNotAttached (store, driveId));
        connections.UpdateDetected();
        Assert::IsFalse  (store.FindDrive (driveId)->isDetected, L"not attached");

        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, driveId, computerId, position));
        connections.UpdateDetected();

        Assert::IsTrue   (store.FindDrive (driveId)->isDetected);

        for (const DxuiTreeNode & computer : DriveTestTreeModel::Build (store.GetCatalog(), connections.GetLinkTextsByComputer(), {}))
        {
            for (const DxuiTreeNode & drive : computer.children)
            {
                Assert::IsFalse (drive.dimmed);
            }
        }
    }



    //  A position the Apple didn't report has no detected drive.
    TEST_METHOD (UpdateDetected_DriveMovedToAnotherPosition_IsNotDetected)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;
        std::string           driveId;
        DrivePosition         position;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("COM3", "Apple //e", 0x01) }, kNow1, isChanged));

        driveId              = store.GetCatalog().drives.front().id;
        position             = store.GetCatalog().drives.front().position;
        position.driveNumber = 2;

        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, driveId, connections.FindComputerOfLink ("COM3"), position));
        connections.UpdateDetected();

        Assert::IsFalse  (store.FindDrive (driveId)->isDetected);
    }



    TEST_METHOD (UseComputer_ThatAnotherConnectionHas_Fails)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x01), MakeLink ("Lab", "Apple //e", 0x01) }, kNow1, isChanged));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS), connections.UseComputer ("Home", connections.FindComputerOfLink ("Lab"), kNow2));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), connections.UseComputer ("Nowhere", connections.FindComputerOfLink ("Lab"), kNow2));
    }



    TEST_METHOD (UseComputer_AnotherComputerOfTheModel_MovesTheConnectionToIt)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        std::string           other = store.AddComputer ("Den", "Apple //e");
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x01) }, kNow1, isChanged));
        Assert::AreEqual (S_OK, connections.UseComputer ("Home", other, kNow2));

        Assert::AreEqual (other, connections.FindComputerOfLink ("Home"));
        Assert::AreEqual<size_t> (1, connections.GetConnectedComputerIds().size());
    }



    TEST_METHOD (CreateComputer_MakesANewOneForTheConnection)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        std::string           created;
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x01) }, kNow1, isChanged));

        std::string  first = connections.FindComputerOfLink ("Home");

        Assert::AreEqual (S_OK, connections.CreateComputer ("Home", kNow2, created));

        Assert::AreNotEqual (first, created);
        Assert::AreEqual (created, connections.FindComputerOfLink ("Home"));
        Assert::AreEqual<size_t> (2, store.GetCatalog().computers.size());
    }


    TEST_METHOD (GetShortLinkText_IsTheComPortOrThePortNumber)
    {
        Assert::AreEqual (std::string ("COM3"),       DriveTestConnections::GetShortLinkText ("COM3"));
        Assert::AreEqual (std::string ("COM3"),       DriveTestConnections::GetShortLinkText ("ADTPro server on COM3"));
        Assert::AreEqual (std::string ("port 6502"),  DriveTestConnections::GetShortLinkText ("Casso on port 6502"));
        Assert::AreEqual (std::string ("port 6400"),  DriveTestConnections::GetShortLinkText ("Wi-Fi modem on port 6400"));
        Assert::AreEqual (std::string ("port 6502"),  DriveTestConnections::GetShortLinkText ("10.0.0.5:6502"));
        Assert::AreEqual (std::string ("Home"),       DriveTestConnections::GetShortLinkText ("Home"));
    }



    TEST_METHOD (GetLinkTextsByComputer_HasTheDisplayedTextOfEachConnectedLink)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        DriveTestLinkInfo     info      = MakeLink ("Serial (any port)", "Apple //c", 0x03);
        bool                  isChanged = false;



        info.displayText = "Serial (COM3)";

        Assert::AreEqual (S_OK, connections.Sync ({ info }, kNow1, isChanged));

        Assert::AreEqual<size_t> (1, connections.GetLinkTextsByComputer().size());
        Assert::AreEqual (std::string ("Serial (COM3)"), connections.GetLinkTextsByComputer().at (store.GetCatalog().computers[0].id));
        Assert::AreEqual (std::string ("Serial (COM3)"), connections.FindLinkTextOfComputer (store.GetCatalog().computers[0].id));
        Assert::AreEqual (std::string ("Serial (any port)"), connections.FindLinkOfComputer (store.GetCatalog().computers[0].id));
    }



    TEST_METHOD (GetLinkText_WithoutDisplayText_IsTheLinkName)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow1, isChanged));

        Assert::AreEqual (std::string ("Home"), connections.GetLinkText ("Home"));
        Assert::AreEqual (std::string(), connections.FindLinkTextOfComputer ("none"));
    }



    TEST_METHOD (Sync_ChangedDisplayText_IsReportedAsAChange)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        DriveTestLinkInfo     info      = MakeLink ("Serial (any port)", "Apple //c", 0x03);
        bool                  isChanged = false;



        info.displayText = "Serial (any port)";

        Assert::AreEqual (S_OK, connections.Sync ({ info }, kNow1, isChanged));
        Assert::AreEqual (S_OK, connections.Sync ({ info }, kNow1, isChanged));
        Assert::IsFalse (isChanged);

        info.displayText = "Serial (COM3)";

        Assert::AreEqual (S_OK, connections.Sync ({ info }, kNow1, isChanged));
        Assert::IsTrue (isChanged);
    }



    TEST_METHOD (GetLinksByComputer_HasTheLinkOfEachConnectedComputer)
    {
        InMemoryFileSystem    fs;
        DiagnosticStore       store (fs, kRoot);
        DriveTestConnections  connections (store);
        bool                  isChanged = false;



        Assert::AreEqual (S_OK, connections.Sync ({ MakeLink ("Home", "Apple //e", 0x03) }, kNow1, isChanged));

        Assert::AreEqual<size_t> (1, connections.GetLinksByComputer().size());
        Assert::AreEqual (std::string ("Home"), connections.GetLinksByComputer().at (store.GetCatalog().computers[0].id));
    }
};
