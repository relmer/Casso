#include "Pch.h"

#include "CassoExplorer/Model/DriveSuiteQueue.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteQueueTests
//
//  The drives "Test all drives" runs the suite on, in the order of the
//  catalog, and the queue that moves from one to the next.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveSuiteQueueTests)
{
public:

    static Drive  MakeDrive (const char * id, const char * computerId, DriveKind kind, bool isDetected)
    {
        Drive  drive;



        drive.id         = id;
        drive.label      = id;
        drive.computerId = computerId;
        drive.kind       = kind;
        drive.isDetected = isDetected;

        return drive;
    }


    static DiagnosticCatalogData  MakeCatalog()
    {
        DiagnosticCatalogData  catalog;



        catalog.drives.push_back (MakeDrive ("d1", "c1", DriveKind::Apple525,  true));
        catalog.drives.push_back (MakeDrive ("d2", "c1", DriveKind::Apple525,  false));
        catalog.drives.push_back (MakeDrive ("d3", "c1", DriveKind::Unidisk35, true));
        catalog.drives.push_back (MakeDrive ("d4", "c2", DriveKind::Apple525,  true));
        catalog.drives.push_back (MakeDrive ("d5", "c1", DriveKind::Apple525,  true));

        return catalog;
    }



    TEST_METHOD (ListDrives_AreTheDetectedTestableDrivesOfTheComputer_InCatalogOrder)
    {
        std::vector<std::string>  ids = DriveSuiteQueue::ListDrives (MakeCatalog(), "c1", true);



        Assert::IsTrue (ids == std::vector<std::string> { "d1", "d5" });
    }



    TEST_METHOD (ListDrives_OfAComputerThatIsNotConnected_IsEmpty)
    {
        Assert::IsTrue (DriveSuiteQueue::ListDrives (MakeCatalog(), "c1", false).empty());
    }



    TEST_METHOD (ListDrives_OfAComputerWithNoDrives_IsEmpty)
    {
        Assert::IsTrue (DriveSuiteQueue::ListDrives (MakeCatalog(), "c9", true).empty());
    }



    TEST_METHOD (GetPromptText_HasTheDriveAndItsPlaceInTheList)
    {
        std::wstring  text = DriveSuiteQueue::GetPromptText (L"Doug", 1, 3);



        Assert::AreEqual (std::wstring (L"Drive 2 of 3: put a scratch disk in Doug. The suite erases it."), text);
    }



    TEST_METHOD (Queue_AdvancesThroughEachDrive_ThenEnds)
    {
        DriveSuiteQueue  queue;



        Assert::IsFalse (queue.IsActive());

        queue.Start ({ "d1", "d5" });

        Assert::IsTrue (queue.IsActive());
        Assert::AreEqual (std::string ("d1"), queue.GetCurrentId());
        Assert::AreEqual ((size_t) 2, queue.GetCount());

        Assert::IsTrue (queue.Advance());
        Assert::AreEqual (std::string ("d5"), queue.GetCurrentId());
        Assert::AreEqual ((size_t) 1, queue.GetIndex());

        Assert::IsFalse (queue.Advance());
        Assert::IsFalse (queue.IsActive());
        Assert::IsTrue (queue.GetCurrentId().empty());
    }



    TEST_METHOD (Queue_StartedWithNoDrives_IsNotActive)
    {
        DriveSuiteQueue  queue;



        queue.Start ({});

        Assert::IsFalse (queue.IsActive());
        Assert::IsFalse (queue.Advance());
    }



    TEST_METHOD (Queue_Cleared_IsNotActive)
    {
        DriveSuiteQueue  queue;



        queue.Start ({ "d1", "d5" });
        queue.Clear();

        Assert::IsFalse (queue.IsActive());
        Assert::AreEqual ((size_t) 0, queue.GetCount());
    }
};
