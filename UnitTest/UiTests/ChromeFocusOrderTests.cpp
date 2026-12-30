#include "Pch.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/EmulatorShell.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrderTests
//
//  The main window's keyboard focus ring: every toolbar entry, drive and
//  status entry has a stop, the recorder's stop follows the drives, and Tab
//  passes over what the machine doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ChromeFocusOrderTests)
{
public:

    class TestShell : public EmulatorShell
    {
    public:
        using EmulatorShell::GetChromeFocusOrder;
        using EmulatorShell::GetNextChromeFocusStop;
        using EmulatorShell::SetRecorderAttachedForTest;
    };


    TEST_METHOD (TheLastToolbarEntryHasAStopWhateverTheCount)
    {
        for (int count : { 10, 11, 14 })
        {
            ChromeFocusOrder  order (count, 5);

            Assert::AreEqual (count - 1, order.GetToolbarEntry (order.GetToolbarStop (count - 1)));
            Assert::AreEqual (-1,        order.GetToolbarEntry (order.GetToolbarStop (count)));
            Assert::AreEqual (0,         order.GetInfobar      (order.GetToolbarStop (count)));
        }
    }


    TEST_METHOD (TheRecorderIsBetweenTheDrivesAndTheStatusBar)
    {
        ChromeFocusOrder  order (11, 4);

        Assert::IsTrue   (order.IsTape         (order.GetDriveStop (1) + 1));
        Assert::AreEqual (0, order.GetStatusEntry (order.GetTapeStop() + 1));
        Assert::AreEqual (3, order.GetStatusEntry (order.GetCount() - 1));
    }


    TEST_METHOD (TheInfobarsAreBetweenTheToolbarAndTheDrives)
    {
        ChromeFocusOrder  order (11, 4);

        Assert::AreEqual (0, order.GetInfobar (order.GetToolbarStop (10) + 1));
        Assert::AreEqual (0, order.GetDrive   (order.GetInfobarStop (ChromeFocusOrder::kInfobarCount - 1) + 1));
        Assert::AreEqual (-1, order.GetInfobar (order.GetDriveStop (0)));
    }


    TEST_METHOD (EachStopIsExactlyOneThing)
    {
        ChromeFocusOrder  order (11, 4);

        for (int stop = 0; stop < order.GetCount(); stop++)
        {
            int  owners = (order.GetMenu (stop)        >= 0 ? 1 : 0) + (order.GetToolbarEntry (stop) >= 0 ? 1 : 0) +
                          (order.GetInfobar (stop)     >= 0 ? 1 : 0) + (order.GetDrive (stop)        >= 0 ? 1 : 0) +
                          (order.GetStatusEntry (stop) >= 0 ? 1 : 0) + (order.IsTape (stop)               ? 1 : 0);

            Assert::AreEqual (1, owners);
        }

        Assert::AreEqual (-1, order.GetMenu (ChromeFocusOrder::kNone));
        Assert::IsFalse  (order.IsTape (ChromeFocusOrder::kNone));
    }


    TEST_METHOD (TheDriveBarsStopsAreBetweenTheDrivesAndTheRecorder)
    {
        ChromeFocusOrder  order (11, 4, { 1, 3 });
        int               first = order.GetDriveStop (1) + 1;



        // A class of one drive has no arrow. A class of three has its widget,
        // its arrow and the two drives in its fan.
        Assert::IsTrue   (order.GetDriveBarStop (first)     == DriveBarFan::Stop { 0,  0, false });
        Assert::IsTrue   (order.GetDriveBarStop (first + 1) == DriveBarFan::Stop { 1,  0, false });
        Assert::IsTrue   (order.GetDriveBarStop (first + 2) == DriveBarFan::Stop { 1, -1, true });
        Assert::IsTrue   (order.GetDriveBarStop (first + 3) == DriveBarFan::Stop { 1,  1, false });
        Assert::IsTrue   (order.GetDriveBarStop (first + 4) == DriveBarFan::Stop { 1,  2, false });
        Assert::AreEqual (first + 5, order.GetTapeStop());

        for (int stop = 0; stop < order.GetCount(); stop++)
        {
            bool  isOnBar = stop >= first && stop < first + 5;

            Assert::AreEqual (isOnBar, order.GetDriveBarStop (stop).IsValid());

            if (isOnBar)
            {
                Assert::AreEqual (stop, order.FindDriveBarStop (order.GetDriveBarStop (stop)));
                Assert::AreEqual (-1,   order.GetDrive (stop));
                Assert::AreEqual (-1,   order.GetStatusEntry (stop));
            }
        }

        Assert::AreEqual (ChromeFocusOrder::kNone, order.FindDriveBarStop ({ 0, -1, true }));
    }


    TEST_METHOD (TheDesksExtraDrivesAreBetweenTheDiskIIsAndTheDriveBar)
    {
        std::vector<int>  extras = { 1, 2, 0 };
        ChromeFocusOrder  order (11, 4, { 2 }, extras);
        int               first  = order.GetDriveStop (1) + 1;



        for (int extra = 0; extra < 3; extra++)
        {
            Assert::AreEqual (extras[(size_t) extra], order.GetExtra (first + extra));
            Assert::AreEqual (-1,    order.GetDrive (first + extra));
            Assert::IsFalse  (order.GetDriveBarStop (first + extra).IsValid());
        }

        Assert::AreEqual (-1, order.GetExtra (first - 1));
        Assert::AreEqual (-1, order.GetExtra (first + 3));
        Assert::AreEqual (-1, order.GetExtra (ChromeFocusOrder::kNone));

        // The bar's widget, arrow and one fan drive, then the recorder.
        Assert::AreEqual (first + 3, order.FindDriveBarStop ({ 0, 0, false }));
        Assert::AreEqual (first + 6, order.GetTapeStop());
    }


    TEST_METHOD (TabStopsOnTheDesksFloppyDrivesBeforeItsHardDisks)
    {
        std::vector<int>  order = ShellDeskScene::GetExtraFocusOrder ({ { DeskDriveModel::HardDisk20SC, 7, 6 },
                                                                       { DeskDriveModel::UniDisk35,    5, 0 },
                                                                       { DeskDriveModel::ProFile,      4, 0 },
                                                                       { DeskDriveModel::UniDisk35,    5, 1 } });



        Assert::IsTrue (order == std::vector<int> { 1, 3, 0, 2 });
        Assert::IsTrue (ShellDeskScene::GetExtraFocusOrder ({}).empty());
    }


    TEST_METHOD (AnExtraDriveHasAStopWhileItIsOnTheDeskOrCanSlideUp)
    {
        Assert::IsTrue  (ShellDeskScene::CanFocusExtra (false, false, true));
        Assert::IsFalse (ShellDeskScene::CanFocusExtra (false, false, false));
        Assert::IsTrue  (ShellDeskScene::CanFocusExtra (true,  false, false), L"the focus raises it");
        Assert::IsTrue  (ShellDeskScene::CanFocusExtra (true,  true,  false));
        Assert::IsFalse (ShellDeskScene::CanFocusExtra (false, true,  true),  L"no hard disk is drawn in fullscreen");
    }


    TEST_METHOD (UpAndDownMoveThroughAClassOnTheDriveBar)
    {
        ChromeFocusOrder  order (11, 4, { 1, 3 });
        int               alone  = order.FindDriveBarStop ({ 0,  0, false });
        int               widget = order.FindDriveBarStop ({ 1,  0, false });
        int               arrow  = order.FindDriveBarStop ({ 1, -1, true });
        int               second = order.FindDriveBarStop ({ 1,  1, false });
        int               third  = order.FindDriveBarStop ({ 1,  2, false });



        Assert::AreEqual (second, order.GetStopAbove (widget));
        Assert::AreEqual (second, order.GetStopAbove (arrow));
        Assert::AreEqual (third,  order.GetStopAbove (second));
        Assert::AreEqual (third,  order.GetStopAbove (third));
        Assert::AreEqual (second, order.GetStopBelow (third));
        Assert::AreEqual (widget, order.GetStopBelow (second));
        Assert::AreEqual (widget, order.GetStopBelow (widget));
        Assert::AreEqual (arrow,  order.GetStopBelow (arrow));
        Assert::AreEqual (alone,  order.GetStopAbove (alone));
        Assert::AreEqual (0,      order.GetStopAbove (0));
    }


    TEST_METHOD (TabReachesAConnectedRecorder)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        int                         tape  = shell->GetChromeFocusOrder().GetTapeStop();



        shell->GetMachine().GetConfig().machineId = "Apple2e";
        shell->SetRecorderAttachedForTest (true);

        // This shell has no disk controller, so the stop before the recorder
        // is not a drive.
        Assert::AreEqual (tape, shell->GetNextChromeFocusStop (tape - 1, true));
        Assert::IsTrue   (shell->GetNextChromeFocusStop (tape, false) < tape - ChromeFocusOrder::kDriveCount,
                          L"Tab passes over drives the machine doesn't have");
    }


    TEST_METHOD (TabPassesOverAHiddenInfobar)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        ChromeFocusOrder            order = shell->GetChromeFocusOrder();
        int                         next  = shell->GetNextChromeFocusStop (order.GetInfobarStop (0) - 1, true);



        Assert::AreEqual (-1, order.GetInfobar (next));
    }


    TEST_METHOD (TabPassesOverARecorderThatIsNotConnected)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        int                         tape  = shell->GetChromeFocusOrder().GetTapeStop();



        shell->GetMachine().GetConfig().machineId = "Apple2e";
        shell->SetRecorderAttachedForTest (false);

        Assert::AreNotEqual (tape, shell->GetNextChromeFocusStop (tape - 1, true));
    }
};
