#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/DebugCommand.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"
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


    //  A debugger edit is made after a yes to the question. When the history
    //  can't be cut, the edit is dropped, and the infobar and the console have
    //  the same sentence.
    TEST_METHOD (NoDebuggerEditIsMadeWhenTheHistoryCannotBeCut)
    {
        static const std::wstring  s_kNotCut = L"The Wayback Machine couldn't discard its history, so the change wasn't made. Choose Debug > Go live, then try again.";

        Rig                                          rig        (Drive::Floppy525);
        HistoryDivergence                          & divergence = rig.shell->GetDebugger().GetDivergence();
        std::shared_ptr<const DebuggerViewSnapshot>  snapshot;
        std::vector<std::string>                     lines;
        std::vector<std::wstring>                    notices;
        int                                          asked      = 0;



        GoBack (rig);
        rig.DamageEveryKeyframe();
        divergence.SetQuestion ([&asked] () { asked++; return true; });

        {
            NoticeWindow  window (*rig.shell);

            //  Each of these is deferred, and one question is for both.
            Assert::IsFalse (divergence.GuardEdit ({}));
            Assert::IsFalse (divergence.GuardEdit ({}));
            divergence.OnConfirmDiverge();
            rig.Dispatch    (IDM_DEBUG_DIVERGE);
            notices = window.TakeNotices();
        }

        (void) rig.shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines);

        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (s_kNotCut, notices[0]);
        Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (lines, TextEncoding::WideToNarrow (s_kNotCut)), L"the console has it too");
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());

        //  The next edit has another question.
        Assert::IsFalse  (divergence.GuardEdit ({}));
        divergence.OnConfirmDiverge();
        Assert::AreEqual (2, asked);
    }


    //  With no edit deferred, the notice is for the command that needed the cut.
    TEST_METHOD (AFailedCutWithNoDebuggerEditHasNoReport)
    {
        Rig                        rig     (Drive::Floppy525);
        std::vector<std::wstring>  notices;



        GoBack (rig);
        rig.DamageEveryKeyframe();

        {
            NoticeWindow  window (*rig.shell);

            rig.Dispatch (IDM_DEBUG_DIVERGE);
            notices = window.TakeNotices();
        }

        Assert::IsTrue (notices.empty());
        Assert::IsTrue (rig.GetHistory().IsBehindLive());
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


    //  Changes the user makes with no entry in the input journal: a BASIC
    //  program dropped on the window, a connector or a card's switches applied
    //  in Settings, and a start from a slot.
    TEST_METHOD (EveryOtherChangeToTheMachineHasAQuestion)
    {
        for (WORD id : { IDM_BASIC_LOAD, IDM_SERIAL_CONNECT, IDM_SSC_SWITCHES, IDM_PRINTER_PARALLEL, IDM_START_FROM_SLOT_ONCE })
        {
            Rig  rig (Drive::Floppy525);



            GoBack (rig);
            CheckQuestion   (rig, id, false, 1, false);
            Assert::IsFalse (rig.shell->HasPendingCommandsForTest());
            CheckQuestion   (rig, id, true, 1, true);
            Assert::IsTrue  (rig.shell->HasPendingCommandsForTest(), L"the cut is queued");
        }
    }


    TEST_METHOD (ABasicProgramIsLoadedOnceTheHistoryIsCut)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        rig.Dispatch     (IDM_BASIC_LOAD, GetProgramPayload());
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (s_kProgram, ReadProgram (rig));

        rig.Flush();
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }


    TEST_METHOD (NoBasicProgramIsLoadedWhenTheHistoryCannotBeCut)
    {
        Rig          rig    (Drive::Floppy525);
        std::string  before = ReadProgram (rig);



        CheckDropped     (rig, IDM_BASIC_LOAD, L"the change wasn't made", GetProgramPayload());
        Assert::AreEqual (before, ReadProgram (rig), L"memory is the same");
    }


    //  The SiderWare installer's restart posts three, and Settings one for each
    //  drive.
    TEST_METHOD (OneYesIsForEveryCommandPostedBeforeTheCut)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckQuestions (rig, { IDM_DISK_INSERT1, IDM_HARDDISK_ATTACH, IDM_START_FROM_SLOT_ONCE }, true, 1, true);
    }


    TEST_METHOD (ANoIsForOneCommand)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        CheckQuestions (rig, { IDM_DISK_WRITEPROTECT1, IDM_DISK_WRITEPROTECT2 }, false, 2, false);
    }


    //  The step back runs after the cut, so the second reset would discard
    //  other history.
    TEST_METHOD (AStepBackAfterAYesHasAnotherQuestion)
    {
        Rig       rig    (Drive::Floppy525);
        uint64_t  before = 0;



        GoBack (rig);
        CheckQuestions (rig, { IDM_MACHINE_RESET, IDM_DEBUG_REVERSE, IDM_MACHINE_RESET }, true, 2, true);

        rig.Dispatch (IDM_DEBUG_DIVERGE);
        before = rig.GetPosition();
        rig.Run();
        rig.Seek (before);
        CheckQuestion (rig, IDM_MACHINE_RESET, true, 1, true);
    }


    //  The //c's 80/40 switch has its question when it is changed.
    TEST_METHOD (ASwitchIsDroppedWithANoticeWhenTheHistoryCannotBeCut)
    {
        Rig                        rig        (Drive::Floppy525);
        HistoryDivergence        & divergence = rig.shell->GetDebugger().GetDivergence();
        std::vector<std::wstring>  notices;



        GoBack (rig);
        rig.DamageEveryKeyframe();
        divergence.SetQuestion ([] () { return true; });

        {
            NoticeWindow  window (*rig.shell);

            divergence.HoldInput (HeldInput::EightyColumnToggle);
            divergence.OnConfirmInputDiverge();
            notices = DispatchInputCut (rig, window);
        }

        CheckInputDropped (rig, notices);
    }


    //  A key has its question when the replayed guest reads the keyboard.
    TEST_METHOD (AKeyIsDroppedWithANoticeWhenTheHistoryCannotBeCut)
    {
        constexpr Byte             kLatch     = 0xC1;
        Rig                        rig        (Drive::Floppy525);
        HistoryDivergence        & divergence = rig.shell->GetDebugger().GetDivergence();
        DxuiKeyEvent               ev;
        std::vector<std::wstring>  notices;
        int                        asked      = 0;



        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = 'A';

        GoBack (rig);
        rig.DamageEveryKeyframe();
        divergence.SetQuestion ([&asked] () { asked++; return true; });

        {
            NoticeWindow  window (*rig.shell);

            Assert::IsTrue (divergence.GetGate().JudgeKey (true, ev) == DivergenceVerdict::Hold);
            divergence.GetGate().HoldKey (ev, kLatch, true);
            divergence.OnHeldInputRead();
            notices = DispatchInputCut (rig, window);
        }

        CheckInputDropped (rig, notices);

        //  The same key pressed again has another question.
        Assert::IsTrue (divergence.GetGate().JudgeKey (true, ev) == DivergenceVerdict::Hold);
        divergence.GetGate().HoldKey (ev, kLatch, true);
        divergence.OnHeldInputRead();
        Assert::AreEqual (2, asked);
    }


private:

    //  Any bytes do for a tokenized program.
    static inline const std::string  s_kProgram = "\x07\x08\x0A\x01\xBA\x01\x01\x01";


    static std::string GetProgramPayload()
    {
        return CpuCommandDispatcher::MakeBasicPayload (L"C:\\Work\\game.bas", std::vector<Byte> (s_kProgram.begin(), s_kProgram.end()));
    }


    static std::string ReadProgram (Rig & rig)
    {
        constexpr Word  kBase   = 0x0801;
        std::string     program;



        for (size_t i = 0; i < s_kProgram.size(); i++)
        {
            program.push_back ((char) rig.shell->GetMachine().GetMemoryBus().ReadByte ((Word) (kBase + i)));
        }

        return program;
    }


    //  Runs the cut that a yes for the input queued, and the message it posts.
    static std::vector<std::wstring> DispatchInputCut (Rig & rig, NoticeWindow & window)
    {
        static constexpr UINT  kNotCut = (UINT) AppMessage::ShellInputNotCut;
        MSG                    message = {};



        rig.Dispatch (IDM_DEBUG_DIVERGE);

        while (PeekMessageW (&message, window.window, kNotCut, kNotCut, PM_REMOVE))
        {
            rig.shell->GetDebugger().GetDivergence().OnInputNotCut();
        }

        return window.TakeNotices();
    }


    static void CheckInputDropped (Rig & rig, const std::vector<std::wstring> & notices)
    {
        DivergenceGate             & gate   = rig.shell->GetDebugger().GetDivergence().GetGate();
        std::vector<DxuiKeyEvent>    keys;
        std::vector<HeldInput>       inputs;



        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (std::wstring (L"The Wayback Machine couldn't discard its history, so the change wasn't made. Choose Debug > Go live, then try again."), notices[0]);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::IsFalse  (gate.IsAwaitingLive());

        //  What goes in when the machine is live.
        gate.TakeHeld    (keys, inputs);
        Assert::IsTrue   (keys.empty() && inputs.empty(), L"the input is dropped");
    }


    static void CheckQuestion (
        Rig   & rig,
        WORD    id,
        bool    isYes,
        int     expectedAsked,
        bool    isExpectedAllowed)
    {
        CheckQuestions (rig, { id }, isYes, expectedAsked, isExpectedAllowed);
    }


    //  Calls AllowCommand for each command on the thread of the shell's window.
    static void CheckQuestions (
        Rig                      & rig,
        const std::vector<WORD>  & ids,
        bool                       isYes,
        int                        expectedAsked,
        bool                       isExpectedAllowed)
    {
        HistoryDivergence  & divergence = rig.shell->GetDebugger().GetDivergence();
        HWND                 window     = CreateWindowExW (0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        std::vector<bool>    allowed;
        int                  asked      = 0;



        Assert::IsNotNull (window);
        divergence.SetQuestion ([&asked, isYes] () { asked++; return isYes; });
        rig.shell->SetMainWindowForTest (window);

        for (WORD id : ids)
        {
            allowed.push_back (divergence.AllowCommand (id, ""));
        }

        rig.shell->SetMainWindowForTest (nullptr);
        divergence.SetQuestion (nullptr);
        DestroyWindow (window);

        Assert::AreEqual (expectedAsked, asked);
        Assert::AreEqual ((ptrdiff_t) ids.size(), std::ranges::count (allowed, isExpectedAllowed));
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
