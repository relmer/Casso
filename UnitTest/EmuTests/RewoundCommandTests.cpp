#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Debugger/DebugCommand.h"
#include "EmuTests/RewoundShellRig.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  FailingPart
//
//  Takes the place of a device in the machine's list of parts, and saves and
//  loads that device's state. The first load for which isDue returns true
//  fails. The bus and the machine's pointers go to the device itself.
//
////////////////////////////////////////////////////////////////////////////////

struct FailingPart : public MemoryDevice, public IMachineState
{
    std::unique_ptr<MemoryDevice>    device;
    IMachineState                  * state    = nullptr;
    std::function<bool()>            isDue;
    size_t                         & failures;



    FailingPart (std::unique_ptr<MemoryDevice> theDevice, std::function<bool()> theIsDue, size_t & theFailures) :
        device   (std::move (theDevice)),
        state    (dynamic_cast<IMachineState *> (device.get())),
        isDue    (std::move (theIsDue)),
        failures (theFailures)
    {
    }


    Byte  Read    (Word address)              override { return device->Read (address); }
    void  Write   (Word address, Byte value)  override { device->Write (address, value); }
    Word  GetStart() const                    override { return device->GetStart(); }
    Word  GetEnd  () const                    override { return device->GetEnd(); }
    void  Reset   ()                          override { device->Reset(); }


    HRESULT SaveState (StateWriter & writer) const override
    {
        return state->SaveState (writer);
    }


    HRESULT LoadState (StateReader & reader) override
    {
        if (failures == 0 && isDue())
        {
            failures++;
            return E_FAIL;
        }

        return state->LoadState (reader);
    }
};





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


    //  The keyframe before the fork can't be unpacked. The next one is stored
    //  whole, so the reset is made with no notice, and the history from there
    //  on can be replayed.
    TEST_METHOD (AResetIsMadeWhenTheKeyframeBeforeItIsDamaged)
    {
        Rig                          rig      (Drive::Floppy525);
        uint64_t                     after    = 0;
        std::vector<std::wstring>    notices;
        std::vector<KeyframeBranch>  branches;



        GoBack (rig);
        rig.DamageEveryKeyframe();

        {
            NoticeWindow  window (*rig.shell);

            rig.Dispatch (IDM_MACHINE_RESET);
            notices = window.TakeNotices();
        }

        rig.GetKeyframes().GetArena().GetBranches (branches);

        Assert::IsTrue   (notices.empty(), L"no notice");
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsFalse  (IsAtLoop (rig), L"the machine was reset");
        Assert::AreEqual ((size_t) 1, branches.size(), L"the later history is a branch");

        rig.Run();
        after = rig.GetPosition();
        rig.Run();
        rig.Seek         (after);
        Assert::AreEqual (after, rig.GetPosition());
    }


    TEST_METHOD (ADebuggerEditIsMadeWhenTheKeyframeBeforeItIsDamaged)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        rig.DamageEveryKeyframe();

        Assert::IsTrue  (rig.shell->GetDebugger().GetDivergence().GuardEdit ({}));
        Assert::IsFalse (rig.GetHistory().IsBehindLive());
    }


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


    //  The history from there on can be replayed.
    TEST_METHOD (TheNextResetAfterAFailedCutIsMade)
    {
        Rig       rig   (Drive::Floppy525);
        uint64_t  after = 0;



        CheckDropped     (rig, IDM_MACHINE_RESET, L"the reset wasn't made");
        rig.GetKeyframes().SetForkResultForTest (S_OK);
        rig.Dispatch     (IDM_MACHINE_RESET);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsFalse  (IsAtLoop (rig), L"the machine was reset");

        rig.Run();
        after = rig.GetPosition();
        rig.Run();
        rig.Seek         (after);
        Assert::AreEqual (after, rig.GetPosition());
    }


    TEST_METHOD (NoDebuggerEditIsMadeWhenHistoryCannotBeForked)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        rig.FailForks();

        Assert::IsFalse (rig.shell->GetDebugger().GetDivergence().GuardEdit ({}));
        Assert::IsTrue  (rig.GetHistory().IsBehindLive());
    }


    TEST_METHOD (NoStateIsLoadedWhenHistoryCannotBeForked)
    {
        Rig                rig    (Drive::Floppy525);
        std::vector<Byte>  state  = rig.BuildState();
        MachineStateError  error;
        HRESULT            hr     = S_OK;



        GoBack (rig);
        rig.FailForks();
        hr = rig.Load (state, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("The Wayback Machine couldn't start a new branch of history, so the state wasn't loaded. Try again."), error.detail);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
    }


    TEST_METHOD (A525InchDiskIsAsItWasAfterAFailedLoad) { CheckFailedLoad (Drive::Floppy525); }
    TEST_METHOD (AHardDiskIsAsItWasAfterAFailedLoad)    { CheckFailedLoad (Drive::HardDisk);  }
    TEST_METHOD (A35InchDiskIsAsItWasAfterAFailedLoad)  { CheckFailedLoad (Drive::Floppy35);  }
    TEST_METHOD (AWozDiskIsAsItWasAfterAFailedLoad)     { CheckFailedLoad (Drive::Woz35);     }

    TEST_METHOD (HistoryWithA525InchDiskIsKeptAfterAFailedLoad) { CheckHistoryAfterAFailedLoad (Drive::Floppy525); }
    TEST_METHOD (HistoryWithAHardDiskIsKeptAfterAFailedLoad)    { CheckHistoryAfterAFailedLoad (Drive::HardDisk);  }
    TEST_METHOD (HistoryWithA35InchDiskIsKeptAfterAFailedLoad)  { CheckHistoryAfterAFailedLoad (Drive::Floppy35);  }
    TEST_METHOD (HistoryWithAWozDiskIsKeptAfterAFailedLoad)     { CheckHistoryAfterAFailedLoad (Drive::Woz35);     }


    TEST_METHOD (HistoryIsKeptAfterALoadThatFailsAtLive)
    {
        size_t             failures = 0;
        Rig                rig      (Drive::Floppy525);
        std::vector<Byte>  state;
        uint64_t           past     = 0;
        uint64_t           live     = 0;
        MachineStateError  error;
        HRESULT            hr       = S_OK;



        rig.Run();
        state = BuildStateWithHistory (rig);
        past  = rig.GetPosition();
        rig.Run();
        live  = rig.GetPosition();

        FailTheNextLoad (rig, [] { return true; }, failures);
        hr = rig.Load   (state, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual ((size_t) 1, failures);

        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (live, rig.GetPosition());

        rig.Run();
        live = rig.GetPosition();
        rig.Seek         (past);
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (live, rig.GetPosition(), L"the history from before the load and after it");
        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());
    }


    //  With no input deferred, the notice is for the command that needed the
    //  fork.
    TEST_METHOD (AFailedForkWithNoInputHasNoNotice)
    {
        Rig                        rig     (Drive::Floppy525);
        std::vector<std::wstring>  notices;



        GoBack (rig);
        rig.FailForks();

        {
            NoticeWindow  window (*rig.shell);

            rig.Dispatch (IDM_DEBUG_DIVERGE);
            notices = window.TakeNotices();
        }

        Assert::IsTrue (notices.empty());
        Assert::IsTrue (rig.GetHistory().IsBehindLive());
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


    //  Changes the user makes with no entry in the input journal: a BASIC
    //  program dropped on the window, a connector or a card's switches applied
    //  in Settings, and a start from a slot.
    TEST_METHOD (EveryOtherChangeToTheMachineQueuesAFork)
    {
        for (WORD id : { IDM_BASIC_LOAD, IDM_SERIAL_CONNECT, IDM_SSC_SWITCHES, IDM_PRINTER_PARALLEL, IDM_START_FROM_SLOT_ONCE })
        {
            Rig  rig (Drive::Floppy525);



            GoBack (rig);
            CheckAllowed   (rig, id);
            Assert::IsTrue (rig.shell->HasPendingCommandsForTest(), L"the fork is queued");
        }
    }


    //  Commands posted together each have a fork queued, and only the first one
    //  finds the machine behind live.
    TEST_METHOD (ASecondQueuedForkDoesNothing)
    {
        Rig     rig   (Drive::Floppy525);
        size_t  count = 0;



        GoBack (rig);
        rig.Dispatch     (IDM_DEBUG_DIVERGE);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());

        count = rig.GetKeyframes().GetArena().GetCount();
        rig.Dispatch     (IDM_DEBUG_DIVERGE);
        Assert::AreEqual (count, rig.GetKeyframes().GetArena().GetCount());
    }


    TEST_METHOD (ABasicProgramIsLoadedOnceHistoryIsForked)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        rig.Dispatch     (IDM_BASIC_LOAD, s_kProgram);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (s_kProgram, ReadProgram (rig));

        rig.Flush();
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }


    TEST_METHOD (NoBasicProgramIsLoadedWhenHistoryCannotBeForked)
    {
        Rig          rig    (Drive::Floppy525);
        std::string  before = ReadProgram (rig);



        CheckDropped     (rig, IDM_BASIC_LOAD, L"the change wasn't made", s_kProgram);
        Assert::AreEqual (before, ReadProgram (rig), L"memory is the same");
    }


    //  The //c's 80/40 switch forks history when it is changed.
    TEST_METHOD (ASwitchIsDroppedWithANoticeWhenHistoryCannotBeForked)
    {
        Rig                        rig        (Drive::Floppy525);
        HistoryDivergence        & divergence = rig.shell->GetDebugger().GetDivergence();
        std::vector<std::wstring>  notices;



        GoBack (rig);
        rig.FailForks();

        {
            NoticeWindow  window (*rig.shell);

            divergence.HoldInput (HeldInput::EightyColumnToggle);
            divergence.ForkForHeldInput();
            notices = DispatchInputFork (rig, window);
        }

        CheckInputDropped (rig, notices);
    }


    //  A key forks history when the replayed guest reads the keyboard.
    TEST_METHOD (AKeyIsDroppedWithANoticeWhenHistoryCannotBeForked)
    {
        constexpr Byte             kLatch     = 0xC1;
        Rig                        rig        (Drive::Floppy525);
        HistoryDivergence        & divergence = rig.shell->GetDebugger().GetDivergence();
        DxuiKeyEvent               ev;
        std::vector<std::wstring>  notices;



        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = 'A';

        GoBack (rig);
        rig.FailForks();

        {
            NoticeWindow  window (*rig.shell);

            Assert::IsTrue (divergence.GetGate().JudgeKey (true, ev) == DivergenceVerdict::Hold);
            divergence.GetGate().HoldKey (ev, kLatch, true);
            divergence.OnHeldInputRead();
            notices = DispatchInputFork (rig, window);
        }

        CheckInputDropped (rig, notices);

        Assert::IsTrue (divergence.GetGate().JudgeKey (true, ev) == DivergenceVerdict::Hold, L"the next key is deferred again");
    }


private:

    //  Any bytes do for a tokenized program.
    static inline const std::string  s_kProgram = "\x07\x08\x0A\x01\xBA\x01\x01\x01";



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


    //  Runs the fork queued for the input, and the message it posts.
    static std::vector<std::wstring> DispatchInputFork (Rig & rig, NoticeWindow & window)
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
        Assert::AreEqual (std::wstring (L"The Wayback Machine couldn't start a new branch of history, so the input was ignored. Try again."), notices[0]);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::IsFalse  (gate.IsAwaitingLive());

        //  What goes in when the machine is live.
        gate.TakeHeld    (keys, inputs);
        Assert::IsTrue   (keys.empty() && inputs.empty(), L"the input is dropped");
    }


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
        rig.FailForks();
        count = rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex();

        {
            NoticeWindow  window (*rig.shell);

            rig.Dispatch (id, payload);
            notices = window.TakeNotices();
        }

        Assert::AreEqual ((size_t) 1, notices.size());
        Assert::AreEqual (L"The Wayback Machine couldn't start a new branch of history, so " + result + L". Try again.", notices[0]);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (count, rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex(), L"the journal is the same");
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }


    //  The last part in the machine's list, so every part ahead of it has loaded
    //  when it fails.
    static void FailTheNextLoad (Rig & rig, std::function<bool()> isDue, size_t & failures)
    {
        std::vector<std::unique_ptr<MemoryDevice>>  & devices = rig.shell->GetMachine().GetOwnedDevices();
        auto                                          last    = std::find_if (devices.rbegin(), devices.rend(), [] (const std::unique_ptr<MemoryDevice> & device)
        {
            return dynamic_cast<IMachineState *> (device.get()) != nullptr;
        });



        Assert::IsTrue (last != devices.rend());
        *last = std::make_unique<FailingPart> (std::move (*last), std::move (isDue), failures);
    }


    static bool HasStateLoad (Rig & rig)
    {
        const InputJournal  & journal = rig.shell->GetMachine().GetHostInput().GetJournal();
        bool                  isFound = false;



        for (size_t i = journal.GetBeginIndex(); i < journal.GetEndIndex() && !isFound; i++)
        {
            isFound = journal.GetRecord (i).kind == InputKind::StateLoad;
        }

        return isFound;
    }


    static std::vector<Byte> BuildStateWithHistory (Rig & rig)
    {
        std::vector<Byte>  history;
        std::vector<Byte>  state;
        uint64_t           resumeAt = 0;
        MachineStateError  error;



        AssertSucceeded (rig.GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
        Assert::IsFalse (history.empty(), L"the state has history");
        AssertSucceeded (MachineStateFile::Build (rig.shell->GetMachine(), std::vector<Byte>(), history, state, error), L"Build");

        return state;
    }


    //  The state has history, which would replace the machine's. The load
    //  fails, so the machine is behind live at the same point, and its history
    //  is the one from before the load. The same state then loads.
    static void CheckHistoryAfterAFailedLoad (Drive kind)
    {
        size_t             failures = 0;
        Rig                rig      (kind);
        std::vector<Byte>  state;
        uint64_t           saved    = 0;
        uint64_t           before   = 0;
        uint64_t           live     = 0;
        MachineStateError  error;
        HRESULT            hr       = S_OK;



        rig.Run();
        state  = BuildStateWithHistory (rig);
        saved  = rig.GetPosition();
        rig.Run();
        rig.Write (kWrittenMark);
        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kLaterMark);
        rig.Run();
        live   = rig.GetPosition();
        rig.Seek (before);

        //  The machine is moved to live ahead of the load.
        FailTheNextLoad (rig, [&rig] { return !rig.GetHistory().IsBehindLive(); }, failures);
        hr = rig.Load (state, error);

        Assert::AreEqual ((size_t) 1, failures);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("state not loaded"), error.label);

        Assert::IsTrue   (rig.GetHistory().IsBehindLive(), L"behind live, as before the load");
        Assert::AreEqual (before,       rig.GetPosition());
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark,   rig.ReadFile (rig.GetPath (0)));
        Assert::AreEqual ((size_t) 0,   rig.GetKeyframes().GetArena().GetBranchCount(), L"no branch");

        rig.Seek         (saved);
        Assert::AreEqual (kFirstMark, rig.ReadDisk(), L"the history from before the load");

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (live,       rig.GetPosition());
        Assert::AreEqual (kLaterMark, rig.ReadDisk());
        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));

        hr = rig.Load    (state, error);
        AssertSucceeded  (hr, TextEncoding::Utf8ToWide (error.detail).c_str());
        Assert::AreEqual (saved,      rig.GetPosition(), L"the state's history replaces the machine's");
        Assert::AreEqual (kFirstMark, rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)));
    }


    //  The state's memory and disk replace the machine's, and then the load
    //  fails. The machine is as it was before the load, live, with the later
    //  history in a branch. The disk is older than its file, which stays as it
    //  is after the guest's next write.
    static void CheckFailedLoad (Drive kind)
    {
        constexpr Word               kPoked   = 0x0900;
        constexpr Byte               kValue   = 0x5A;
        constexpr Byte               kNewMark = 0x35;
        size_t                       failures = 0;
        Rig                          rig      (kind);
        std::vector<Byte>            state    = rig.BuildState();
        MemoryBus                  & bus      = rig.shell->GetMachine().GetMemoryBus();
        uint64_t                     before   = 0;
        uint64_t                     after    = 0;
        std::vector<KeyframeBranch>  branches;
        MachineStateError            error;
        HRESULT                      hr       = S_OK;



        Assert::AreNotEqual (kValue, bus.ReadByte (kPoked), L"the state has another value");

        bus.WriteByte (kPoked, kValue);
        rig.Write     (kWrittenMark);
        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write     (kLaterMark);
        rig.Run();
        rig.Seek      (before);

        //  Images are being replaced only once the load has forked the history.
        FailTheNextLoad (rig, [&rig] { return rig.GetStorage().IsReplacingImages(); }, failures);
        hr = rig.Load (state, error);

        Assert::AreEqual ((size_t) 1, failures, L"the load failed after its fork");
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("state not loaded"), error.label);

        Assert::IsFalse  (rig.GetStorage().IsReplacingImages());
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsTrue   (rig.GetHistory().IsRecording());
        Assert::IsFalse  (HasStateLoad (rig), L"no load is in the history");
        Assert::AreEqual (before,       rig.GetPosition());
        Assert::AreEqual (kValue,       bus.ReadByte (kPoked), L"memory from before the load");
        Assert::AreEqual (kWrittenMark, rig.ReadDisk(),        L"the disk from before the load");
        Assert::AreEqual (kLaterMark,   rig.ReadFile (rig.GetPath (0)), L"the file has the later write");

        rig.GetKeyframes().GetArena().GetBranches (branches);
        Assert::AreEqual ((size_t) 1, branches.size(), L"the later history is a branch");
        Assert::AreEqual (before, branches[0].forkPosition);

        rig.Run   (1);
        rig.Write (kNewMark);
        rig.Run();
        Assert::AreEqual (kNewMark,   rig.ReadDisk());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after the guest's next write");

        after = rig.GetPosition();
        rig.Run();
        rig.Seek         (before);
        Assert::AreEqual (kWrittenMark, rig.ReadDisk());
        rig.Seek         (after);
        Assert::AreEqual (kNewMark,     rig.ReadDisk(), L"the history after the load can be replayed");

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        rig.GetHistory().RunCommand (ReverseCommand::SwitchBranch, branches[0].id);
        Assert::AreEqual (kLaterMark, rig.ReadDisk(), L"the branch has the later write");

        rig.Flush();
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file after the switch");
        Assert::AreEqual ((size_t) 0, rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetCutCount());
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
