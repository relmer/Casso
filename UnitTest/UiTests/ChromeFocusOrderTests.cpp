#include "Pch.h"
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
