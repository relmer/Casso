#include "Pch.h"

#include "EmuTests/RewoundShellRig.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundCommandTests
//
//  A command that changes the machine, run while the machine is in the past.
//  History forks at that point first.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundCommandTests)
{
public:

    TEST_METHOD (AResetIsMadeOnceTheHistoryIsCut)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        rig.Dispatch    (IDM_MACHINE_RESET);
        Assert::IsFalse (rig.GetHistory().IsBehindLive());
        Assert::IsFalse (IsAtLoop (rig), L"the machine was reset");
    }


    //  The keyframe the fork is made after can't be read.
    TEST_METHOD (NoResetIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped   (rig, IDM_MACHINE_RESET, L"the reset wasn't made");
        Assert::IsTrue (IsAtLoop (rig), L"no reset");
    }


    TEST_METHOD (NoEjectIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped (rig, IDM_DISK_EJECT1, L"the disk wasn't ejected");
    }


    TEST_METHOD (NoInsertIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped (rig, IDM_DISK_INSERT1, L"the disk wasn't inserted", rig.GetPath (1));
    }


    TEST_METHOD (NoPowerCycleIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped   (rig, IDM_MACHINE_POWERCYCLE, L"the change wasn't made");
        Assert::IsTrue (IsAtLoop (rig), L"no power cycle");
    }


    //  The keyframes after the point are gone by then, so there is nothing to
    //  fork the next time. The history from there on can be replayed.
    TEST_METHOD (TheNextResetAfterAFailedCutIsMade)
    {
        Rig       rig   (Drive::Floppy525);
        uint64_t  after = 0;



        CheckDropped     (rig, IDM_MACHINE_RESET, L"the reset wasn't made");
        rig.Dispatch     (IDM_MACHINE_RESET);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsFalse  (IsAtLoop (rig), L"the machine was reset");

        rig.Run();
        after = rig.GetPosition();
        rig.Run();
        rig.Seek         (after);
        Assert::AreEqual (after, rig.GetPosition());
    }


    //  Behind live, a fork is queued ahead of a command that changes the
    //  machine, with no question.
    TEST_METHOD (AChangeBehindLiveQueuesAFork)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckAllowed    (rig, IDM_MACHINE_RESET);
        Assert::IsTrue  (rig.shell->HasPendingCommandsForTest());
        Assert::IsTrue  (rig.GetHistory().IsBehindLive(), L"the fork is made on the CPU thread");
    }


    //  A load saves the disks as they are at live first, so nothing is forked
    //  ahead of it.
    TEST_METHOD (ALoadQueuesNoFork)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckAllowed    (rig, IDM_FILE_LOAD_STATE);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


    TEST_METHOD (NoForkForACommandThatChangesNothing)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckAllowed    (rig, IDM_FILE_SAVE_STATE);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


    TEST_METHOD (NoForkWhileLive)
    {
        Rig  rig (Drive::Floppy525);



        rig.Run();
        CheckAllowed    (rig, IDM_MACHINE_RESET);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


    //  The CPU thread's commands: the console's and a debugger client's.
    TEST_METHOD (NoForkQueuedOnAnotherThread)
    {
        Rig   rig       (Drive::Floppy525);
        bool  isAllowed = false;



        GoBack (rig);
        isAllowed = rig.shell->GetDebugger().GetDivergence().AllowCommand (IDM_MACHINE_RESET, "");

        Assert::IsTrue  (isAllowed);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


private:

    //  Calls AllowCommand on the thread of the shell's window.
    static void CheckAllowed (Rig & rig, WORD id)
    {
        HWND  window    = CreateWindowExW (0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        bool  isAllowed = false;



        Assert::IsNotNull (window);
        rig.shell->SetMainWindowForTest (window);

        isAllowed = rig.shell->GetDebugger().GetDivergence().AllowCommand (id, "");

        rig.shell->SetMainWindowForTest (nullptr);
        DestroyWindow (window);

        Assert::IsTrue (isAllowed);
    }


    static bool IsAtLoop (Rig & rig)
    {
        return rig.shell->GetMachine().GetCpu()->GetPC() == Rig::kStart;
    }


    //  The command changes nothing, and the machine is behind live after it.
    //  The notice has `result` in it.
    static void CheckDropped (
        Rig                 & rig,
        WORD                  id,
        const std::wstring  & result,
        const std::string   & payload = "")
    {
        size_t                     count   = 0;
        std::vector<std::wstring>  notices;



        GoBack (rig);
        rig.DamageEveryKeyframe();
        count = rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex();

        {
            NoticeWindow  window (*rig.shell);

            rig.Dispatch (id, payload);
            notices = window.TakeNotices();
        }

        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (L"The Wayback Machine couldn't discard its history, so " + result + L". Choose Debug > Go live, then try again.", notices[0]);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (count, rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex(), L"the journal is the same");
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }


    static void GoBack (Rig & rig)
    {
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kLaterMark);
        rig.Run();
        rig.Seek  (before);
        Assert::IsTrue (IsAtLoop (rig));
    }
};
