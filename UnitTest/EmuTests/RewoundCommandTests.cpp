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
//  The history after that point is cut first.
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


    //  The keyframe a cut goes back to can't be read.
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
    //  cut the next time. The history recorded from there on can be replayed.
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


    //  Behind live, the question comes before a command that changes the
    //  machine is queued. A yes queues the cut first.
    TEST_METHOD (AYesQueuesTheCut)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckQuestion   (rig, IDM_MACHINE_RESET, true, 1, true);
        Assert::IsTrue  (rig.shell->HasPendingCommandsForTest());
    }


    TEST_METHOD (ANoQueuesNothing)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckQuestion    (rig, IDM_MACHINE_RESET, false, 1, false);
        CheckQuestion    (rig, IDM_DISK_EJECT1,   false, 1, false);
        Assert::IsFalse  (rig.shell->HasPendingCommandsForTest());
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
    }


    //  A load ends the history, so nothing is cut ahead of it.
    TEST_METHOD (AYesToALoadQueuesNoCut)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckQuestion   (rig, IDM_FILE_LOAD_STATE, true, 1, true);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


    TEST_METHOD (NoQuestionForACommandThatChangesNothing)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckQuestion   (rig, IDM_FILE_SAVE_STATE, false, 0, true);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


    TEST_METHOD (NoQuestionWhileLive)
    {
        Rig  rig (Drive::Floppy525);



        rig.Run();
        CheckQuestion   (rig, IDM_MACHINE_RESET, false, 0, true);
        Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
    }


    //  The CPU thread's commands: the console's and a debugger client's.
    TEST_METHOD (NoQuestionOnAnotherThread)
    {
        Rig   rig       (Drive::Floppy525);
        bool  isAllowed = false;
        int   asked     = 0;



        GoBack (rig);
        rig.shell->GetDebugger().GetDivergence().SetQuestion ([&asked] () { asked++; return false; });
        isAllowed = rig.shell->GetDebugger().GetDivergence().AllowCommand (IDM_MACHINE_RESET, "");

        Assert::IsTrue   (isAllowed);
        Assert::AreEqual (0, asked);
    }


private:

    //  Calls AllowCommand on the thread of the shell's window.
    static void CheckQuestion (
        Rig   & rig,
        WORD    id,
        bool    isYes,
        int     expectedAsked,
        bool    isExpectedAllowed)
    {
        HistoryDivergence  & divergence = rig.shell->GetDebugger().GetDivergence();
        HWND                 window     = CreateWindowExW (0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        bool                 isAllowed  = false;
        int                  asked      = 0;



        Assert::IsNotNull (window);
        divergence.SetQuestion ([&asked, isYes] () { asked++; return isYes; });
        rig.shell->SetMainWindowForTest (window);

        isAllowed = divergence.AllowCommand (id, "");

        rig.shell->SetMainWindowForTest (nullptr);
        divergence.SetQuestion (nullptr);
        DestroyWindow (window);

        Assert::AreEqual (expectedAsked,     asked);
        Assert::AreEqual (isExpectedAllowed, isAllowed);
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
