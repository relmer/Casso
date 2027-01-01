#include "Pch.h"

#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "EmuTests/FixtureRomSource.h"
#include "EmuTests/GuestRun.h"
#include "EmuTests/GuestSession.h"
#include "EmuTests/ReverseSessionRig.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple3/Apple3System.h"
#include "resource.h"
#include "Shell/Components/ShellInput.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/ShellDebugger.h"
#include "Shell/WindowCommandManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RestartKeyShellTests
//
//  The commands the restart keys post, on a real shell. The Alt keys are the
//  Apple keys, so they are down in the machine when Ctrl+Alt+R reboots it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RestartKeyShellTests)
{
public:

    TEST_METHOD (ATwoeRebootsWithTheLeftAltKeyDown)            { CheckReboot ("Apple2e",         true,  false); }
    TEST_METHOD (ATwoeRebootsWithTheRightAltKeyDown)           { CheckReboot ("Apple2e",         false, true);  }
    TEST_METHOD (ATwoeRebootsWithBothAltKeysDown)              { CheckReboot ("Apple2e",         true,  true);  }
    TEST_METHOD (AnEnhancedTwoeRebootsWithTheLeftAltKeyDown)   { CheckReboot ("Apple2eEnhanced", true,  false); }
    TEST_METHOD (AnEnhancedTwoeRebootsWithTheRightAltKeyDown)  { CheckReboot ("Apple2eEnhanced", false, true);  }
    TEST_METHOD (AnEnhancedTwoeRebootsWithBothAltKeysDown)     { CheckReboot ("Apple2eEnhanced", true,  true);  }
    TEST_METHOD (ATwocRebootsWithTheLeftAltKeyDown)            { CheckReboot ("Apple2c",         true,  false); }
    TEST_METHOD (ATwocRebootsWithTheRightAltKeyDown)           { CheckReboot ("Apple2c",         false, true);  }
    TEST_METHOD (ATwocPlusRebootsWithTheRightAltKeyDown)       { CheckReboot ("Apple2cPlus",     false, true);  }


    TEST_METHOD (ControlResetWithClosedAppleTestsATwoe)
    {
        CheckSelfTest ("Apple2e", "closed", false, true);
    }


    TEST_METHOD (ControlResetWithClosedAppleTestsAnEnhancedTwoe)
    {
        CheckSelfTest ("Apple2eEnhanced", "closed", false, true);
    }


    TEST_METHOD (ControlResetWithBothAppleKeysTestsATwoe)
    {
        CheckSelfTest ("Apple2eEnhanced", "open closed", true, true);
    }


    //  The Alt keys read as they are again once the reset's time is over.
    TEST_METHOD (ClosedAppleReadsAsDownAgainAfterAReboot)
    {
        Rig  rig ("Apple2eEnhanced");



        rig.GetKeyboard().SetClosedApple (true);
        rig.Dispatch (IDM_MACHINE_REBOOT);
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC061));
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC062));

        rig.GetKeyboard().TickResetHold (Apple2eKeyboard::kResetHoldCycles);
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC061));
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC062));
    }


    TEST_METHOD (AChosenPcKeyIsClosedAppleInTheMachine)
    {
        Rig           rig   ("Apple2eEnhanced");
        ShellInput  & input = rig.shell->GetInput();
        int           down  = VK_APPS;
        MachineKeys   keys;



        DxuiInputState::SetKeyReader ([&down] (int vk) { return (SHORT) (vk == down ? 0x8000 : 0); });

        keys.SetAppleKey (AppleKeyFamily::AppleII, AppleKeyId::Closed, AppleKeyChoice::Menu);
        input.SetMachineKeys (keys);
        input.ConnectGamePort();

        input.ApplyAppleModifierKeys (VK_APPS, true);
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC061));
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC062), L"Menu is down");

        down = VK_RMENU;
        input.ApplyAppleModifierKeys (VK_MENU, true);
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC062), L"Right Alt is down");

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  A Windows key is read from its messages, since its key state doesn't
    //  change while the keyboard hook posts them.
    TEST_METHOD (AWindowsKeyIsAnAppleKeyInTheMachine)
    {
        Rig           rig   ("Apple2eEnhanced");
        ShellInput  & input = rig.shell->GetInput();
        MachineKeys   keys;



        DxuiInputState::SetKeyReader ([] (int) { return (SHORT) 0; });

        keys.SetAppleKeys (AppleKeyFamily::AppleII, { AppleKeyChoice::RightWindows, AppleKeyChoice::LeftWindows });
        input.SetMachineKeys (keys);
        input.ConnectGamePort();

        (void) input.HandleViewportKey ({ DxuiKeyEventKind::Down, VK_RWIN });
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC061), L"Right Windows is Open Apple");
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC062));

        (void) input.HandleViewportKey ({ DxuiKeyEventKind::Down, VK_LWIN });
        (void) input.HandleViewportKey ({ DxuiKeyEventKind::Up,   VK_RWIN });
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC061));
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC062), L"Left Windows is Closed Apple");

        (void) input.HandleViewportKey ({ DxuiKeyEventKind::Up, VK_LWIN });
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC062));

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  $C063 is active low on both: Shift on the //e, the mouse button on the
    //  //c. A debugger peek returns the byte a read does.
    TEST_METHOD (ShiftReadsZeroWhenDownOnATwoeOnly)
    {
        for (const char * machineId : { "Apple2e", "Apple2eEnhanced", "Apple2c" })
        {
            Rig           rig    (machineId);
            ShellInput  & input  = rig.shell->GetInput();
            Byte          down   = std::string (machineId) == "Apple2c" ? 0x80 : 0x00;
            Byte          peeked = 0;



            input.ConnectGamePort();

            Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC063), L"Shift is up");

            input.ApplyAppleModifierKeys (VK_SHIFT, true);
            Assert::AreEqual<Byte> (down, rig.ReadButton (0xC063), L"Shift is down");
            Assert::IsTrue         (rig.GetKeyboard().TryPeekIo (0xC063, peeked));
            Assert::AreEqual<Byte> (down, static_cast<Byte> (peeked & 0x80), L"a peek returns the same bit");

            input.ApplyAppleModifierKeys (VK_SHIFT, false);
            Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC063), L"Shift is up again");
            Assert::IsTrue         (rig.GetKeyboard().TryPeekIo (0xC063, peeked));
            Assert::AreEqual<Byte> (0x80, static_cast<Byte> (peeked & 0x80), L"a peek returns the same bit");
        }
    }


    static MachineKeyFacts GetKeyFacts (const std::string & machineId)
    {
        Rig  rig (machineId);



        return rig.shell->GetInput().GetMachineKeyFacts();
    }


    TEST_METHOD (OnlyAMachineWithAppleKeysHasThemForTheKeyboardPage)
    {
        MachineKeyFacts  plus = GetKeyFacts ("Apple2Plus");
        MachineKeyFacts  twoe = GetKeyFacts ("Apple2e");
        MachineKeyFacts  twoc = GetKeyFacts ("Apple2c");
        MachineKeyFacts  three = GetKeyFacts ("Apple3");



        Assert::IsFalse (plus.hasAppleKeys);
        Assert::IsTrue  (twoe.hasAppleKeys);
        Assert::IsTrue  (twoc.hasAppleKeys);
        Assert::IsTrue  (plus.hasGamePort && twoe.hasGamePort && twoc.hasGamePort);

        Assert::IsTrue  (three.hasAppleKeys && three.hasGamePort);
        Assert::IsTrue  (three.family == AppleKeyFamily::Apple3 && twoe.family == AppleKeyFamily::AppleII);

        Assert::AreEqual (std::wstring (L"Apple //c"), twoc.displayName);
    }


    TEST_METHOD (TheResetKeyPostsAResetOnlyWhereItNeedsNoControl)
    {
        Rig                   plus     ("Apple2Plus");
        Rig                   twoe     ("Apple2eEnhanced");
        WindowCommandManager  plusKeys (*plus.shell);
        WindowCommandManager  twoeKeys (*twoe.shell);



        plusKeys.OnMachineCommand (IDM_MACHINE_RESET_KEY);
        twoeKeys.OnMachineCommand (IDM_MACHINE_RESET_KEY);

        Assert::IsTrue  (plus.shell->HasPendingCommandsForTest());
        Assert::IsFalse (twoe.shell->HasPendingCommandsForTest());
    }


    //  Windows has one virtual key for Return and the keypad's Enter. The
    //  Apple /// has the special key bit set for Enter alone.
    TEST_METHOD (TheKeypadsEnterIsAKeypadKeyOnAnAppleThree)
    {
        Rig               rig      ("Apple3");
        ShellInput      & input    = rig.shell->GetInput();
        Apple3Keyboard  & keyboard = rig.shell->GetMachine().GetApple3()->GetKeyboard();
        DxuiKeyEvent      enter    = { .kind = DxuiKeyEventKind::Down, .vk = VK_RETURN, .extended = true };
        DxuiKeyEvent      typed    = { .kind = DxuiKeyEventKind::Char, .vk = '\r' };



        DxuiInputState::SetKeyReader ([] (int) { return (SHORT) 0; });

        (void) input.HandleViewportKey (enter);
        Assert::AreEqual<Byte> (0x8D, keyboard.Read (kKeyLatch));
        Assert::IsTrue  ((keyboard.GetKbPort() & Apple3Keyboard::kKbSpecial) != 0, L"Enter is a special key");

        (void) input.HandleViewportKey ({ DxuiKeyEventKind::Up,   VK_RETURN });
        (void) input.HandleViewportKey ({ DxuiKeyEventKind::Down, VK_RETURN });
        (void) input.HandleViewportKey (typed);
        Assert::AreEqual<Byte> (0x8D, keyboard.Read (kKeyLatch));
        Assert::IsFalse ((keyboard.GetKbPort() & Apple3Keyboard::kKbSpecial) != 0, L"Return isn't");

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  A reset runs a paused machine. The Apple ///'s NMI doesn't.
    TEST_METHOD (APausedAppleThreeIsPausedAfterTheResetKey)
    {
        Rig                   plus      ("Apple2Plus");
        Rig                   three     ("Apple3");
        WindowCommandManager  plusKeys  (*plus.shell);
        WindowCommandManager  threeKeys (*three.shell);



        plus.shell->GetCpuManager().SetPaused  (true);
        three.shell->GetCpuManager().SetPaused (true);

        plusKeys.OnMachineCommand  (IDM_MACHINE_RESET_KEY);
        threeKeys.OnMachineCommand (IDM_MACHINE_RESET_KEY);

        Assert::IsTrue  (three.shell->HasPendingCommandsForTest(), L"the key is posted");
        Assert::IsTrue  (three.shell->GetCpuManager().IsPaused());
        Assert::IsFalse (plus.shell->GetCpuManager().IsPaused());
    }


    //  Back across the key and forward again, the replay has the same NMI:
    //  the handler's count and the whole state are as they were live.
    TEST_METHOD (TheResetKeyOnAnAppleThreeReplaysInHistory)
    {
        Rig       rig       ("Apple3");
        uint64_t  before    = 0;
        uint64_t  after     = 0;
        uint64_t  end       = 0;
        uint64_t  sumBefore = 0;
        uint64_t  sumAfter  = 0;
        uint64_t  sumEnd    = 0;
        size_t    count     = 0;



        PrepareNmiCounter (rig);
        rig.StartHistory();
        rig.Run (kFrames);

        before    = rig.GetPosition();
        sumBefore = ReverseSessionRig::Checksum (rig.shell->GetMachine());
        rig.RunCycles (kShortRun);
        count     = rig.GetJournal().GetEndIndex();

        rig.Dispatch (IDM_MACHINE_RESET_KEY);

        Assert::AreEqual (count + 1, rig.GetJournal().GetEndIndex());
        Assert::IsTrue   (rig.GetJournal().GetRecord (count).kind == InputKind::ResetKey);
        Assert::IsTrue   (rig.IsAtLoop(), L"the machine isn't reset");

        rig.RunCycles (kShortRun);
        after    = rig.GetPosition();
        sumAfter = ReverseSessionRig::Checksum (rig.shell->GetMachine());
        Assert::AreEqual<Byte> (1, rig.Peek (kNmiCount), L"the handler ran once");

        rig.Run (kFrames);
        end    = rig.GetPosition();
        sumEnd = ReverseSessionRig::Checksum (rig.shell->GetMachine());

        CheckSeek (rig, before, 0, sumBefore);
        CheckSeek (rig, after,  1, sumAfter);
        CheckSeek (rig, before, 0, sumBefore);
        CheckSeek (rig, end,    1, sumEnd);
    }


    //  The machine is paused in the past, and the user answers No to the
    //  question about discarding history.
    TEST_METHOD (ANoToAResetWhilePausedLeavesTheMachinePaused)         { CheckPause ("Apple2eEnhanced", IDM_MACHINE_RESET,     false); }
    TEST_METHOD (ANoToARebootWhilePausedLeavesTheMachinePaused)        { CheckPause ("Apple2eEnhanced", IDM_MACHINE_REBOOT,    false); }
    TEST_METHOD (ANoToTheResetKeyWhilePausedLeavesTheMachinePaused)    { CheckPause ("Apple2Plus",      IDM_MACHINE_RESET_KEY, false); }
    TEST_METHOD (AYesToAResetWhilePausedRunsTheMachine)                { CheckPause ("Apple2eEnhanced", IDM_MACHINE_RESET,     true); }
    TEST_METHOD (AYesToARebootWhilePausedRunsTheMachine)               { CheckPause ("Apple2eEnhanced", IDM_MACHINE_REBOOT,    true); }
    TEST_METHOD (AYesToTheResetKeyWhilePausedRunsTheMachine)           { CheckPause ("Apple2Plus",      IDM_MACHINE_RESET_KEY, true); }


    TEST_METHOD (TheResetKeyIsInHistoryAsAReset)
    {
        Rig     rig   ("Apple2Plus");
        size_t  count = 0;



        rig.StartHistory();
        rig.Run (kFrames);
        count = rig.GetJournal().GetEndIndex();

        rig.Dispatch (IDM_MACHINE_RESET_KEY);

        Assert::AreEqual (count + 1, rig.GetJournal().GetEndIndex());
        AssertIsReset    (rig.GetJournal().GetRecord (count));
        Assert::IsFalse  (rig.IsAtLoop(), L"the machine was reset");
    }


    //  After a yes to the question, or for a command posted before the machine
    //  went back, the later history ends and the reset is the next input.
    TEST_METHOD (TheResetKeyBehindLiveEndsTheHistoryAfterIt)
    {
        Rig       rig      ("Apple2Plus");
        uint64_t  position = 0;



        rig.StartHistory();
        rig.Run (kFrames);
        position = rig.GetPosition();
        rig.Run (kFrames);

        rig.GetHistory().RunCommand (ReverseCommand::Seek, position);
        Assert::IsTrue (rig.GetHistory().IsBehindLive());

        rig.Dispatch (IDM_MACHINE_RESET_KEY);

        Assert::IsFalse            (rig.GetHistory().IsBehindLive());
        Assert::AreEqual<uint64_t> (position, rig.GetPosition());
        AssertIsReset              (rig.GetJournal().GetRecord (rig.GetJournal().GetEndIndex() - 1));
        Assert::IsFalse            (rig.IsAtLoop(), L"the machine was reset");
    }


    //  The key can be posted ahead of a switch to a machine that needs Control.
    TEST_METHOD (TheResetKeyChangesNoHistoryWhereItNeedsControl)
    {
        Rig       rig      ("Apple2eEnhanced");
        uint64_t  position = 0;
        size_t    count    = 0;



        rig.StartHistory();
        rig.Run (kFrames);
        position = rig.GetPosition();
        rig.Run (kFrames);

        rig.GetHistory().RunCommand (ReverseCommand::Seek, position);
        count = rig.GetJournal().GetEndIndex();

        rig.Dispatch (IDM_MACHINE_RESET_KEY);

        Assert::IsTrue   (rig.GetHistory().IsBehindLive(), L"the later history is there");
        Assert::AreEqual (count, rig.GetJournal().GetEndIndex());
        Assert::IsTrue   (rig.IsAtLoop(), L"no reset");
    }


    //  In history the buttons read as they did, just before the reset's time is
    //  over and just after.
    TEST_METHOD (ARebootWithTheRightAltKeyDownReplays)
    {
        Rig       rig    ("Apple2eEnhanced");
        uint64_t  during = 0;
        uint64_t  after  = 0;



        rig.StartHistory();
        rig.Run (kFrames);

        rig.GetKeyboard().SetClosedApple (true);
        rig.Dispatch (IDM_MACHINE_REBOOT);

        rig.Run (kHoldFrames - 1);
        during = rig.GetPosition();
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC062));

        rig.Run (kFrames);
        after = rig.GetPosition();
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC062));

        rig.Run (kFrames);

        rig.GetHistory().RunCommand (ReverseCommand::Seek, during);
        Assert::AreEqual       (during, rig.GetPosition());
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC061), L"Open Apple during the reset");
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC062), L"Closed Apple during the reset");

        rig.GetHistory().RunCommand (ReverseCommand::Seek, after);
        Assert::AreEqual       (after, rig.GetPosition());
        Assert::AreEqual<Byte> (0x00, rig.ReadButton (0xC061), L"Open Apple after it");
        Assert::AreEqual<Byte> (0x80, rig.ReadButton (0xC062), L"Closed Apple after it");
    }


    TEST_METHOD (AResetWithClosedAppleReplays)     { CheckReplay (IDM_MACHINE_RESET,      "closed",      false, true,  false); }
    TEST_METHOD (AResetWithBothAppleKeysReplays)   { CheckReplay (IDM_MACHINE_RESET,      "open closed", true,  true,  false); }
    TEST_METHOD (AResetWithEscapeReplays)          { CheckReplay (IDM_MACHINE_RESET,      "escape",      false, false, true);  }
    TEST_METHOD (APowerCycleWithEscapeReplays)     { CheckReplay (IDM_MACHINE_POWERCYCLE, "escape",      false, false, true);  }
    TEST_METHOD (ARebootReplays)                   { CheckReplay (IDM_MACHINE_REBOOT,     "",            true,  false, false); }


    //  The key comes up at the end of the reset's time, also when the machine
    //  goes on from a point in history before that.
    TEST_METHOD (EscapeComesUpAfterGoingOnDuringAReset)
    {
        Rig       rig    ("Apple2eEnhanced");
        uint64_t  during = 0;



        rig.StartHistory();
        rig.Run          (kFrames);
        rig.Dispatch     (IDM_MACHINE_RESET, "escape");
        rig.Run          (kFrames);
        during = rig.GetPosition();
        rig.Run          (kHoldFrames);
        Assert::IsFalse  (rig.IsKeyDown());

        rig.GetHistory().RunCommand (ReverseCommand::Seek, during);
        Assert::IsTrue   (rig.IsKeyDown());

        AssertSucceeded (rig.shell->GetDebugger().DivergeHistory(), L"DivergeHistory");
        rig.Run          (kHoldFrames + 1);
        Assert::IsFalse  (rig.IsKeyDown());
    }


private:

    static constexpr int       kFrames       = 12;
    static constexpr uint64_t  kFrameCycles  = 17'030;
    static constexpr int       kHoldFrames   = static_cast<int> (Apple2eKeyboard::kResetHoldCycles / kFrameCycles);
    static constexpr uint32_t  kTick         = 10'000;
    static constexpr uint64_t  kBootCap      = 6'000'000;
    static constexpr uint64_t  kRestartRun   = 4'000'000;
    static constexpr Word      kLoop         = 0x0800;
    static constexpr Word      kText         = 0x0400;
    static constexpr Word      kTextEnd      = 0x0800;
    static constexpr Word      kProgramEndLo = 0x00AF;
    static constexpr Byte      kFakeEnd      = 0x20;
    static constexpr Byte      kEmptyEnd     = 0x08;
    static constexpr uint64_t  kShortRun     = 1'000;
    static constexpr Word      kNmiCount     = 0x0301;
    static constexpr Word      kKeyLatch     = 0xC000;


    struct NeverStops : public IReverseStopTest
    {
        bool          ShouldStopBefore (MachineHost &, Word) override { return false; }
        bool          TakePendingStop  () override                    { return false; }
        IWatchSink *  GetWatchSink     () override                    { return nullptr; }
    };


    struct RigShell : public EmulatorShell
    {
        using EmulatorShell::HasPendingCommandsForTest;
    };


    //  A shell over a machine with empty slots, started from power-on.
    struct Rig
    {
        std::unique_ptr<RigShell>  shell    = std::make_unique<RigShell>();
        MachineBuildServices       services;
        MachineBuilder             builder  { shell->GetMachine(), services };



        explicit Rig (const std::string & machineId)
        {
            FixtureRomSource  source;
            std::string       error;
            HRESULT           hr     = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, machineId, TestMachine::Slots::Empty, TestMachine::kSeed, error);



            AssertSucceeded (hr, L"the shell's machine builds");

            shell->GetMachine().PowerCycle();
            shell->GetDebugger().PrepareFramebuffers();
            shell->GetCpuManager().SetPaused (false);
        }


        Apple2eKeyboard     & GetKeyboard()         { return *shell->GetMachine().GetRefs().iieKeyboard; }
        ShellHistory        & GetHistory()          { return shell->GetDebugger().GetHistory(); }
        const InputJournal  & GetJournal()          { return shell->GetMachine().GetHostInput().GetJournal(); }
        uint64_t              GetPosition()         { return shell->GetMachine().GetRunner().GetPosition(); }
        bool                  IsAtLoop()            { return shell->GetMachine().GetCpu()->GetPC() == kLoop; }
        Byte                  Peek (Word address)   { return shell->GetMachine().GetMemoryBus().ReadByte (address); }


        bool IsKeyDown()
        {
            Byte  value = 0;



            Assert::IsTrue (GetKeyboard().TryPeekIo (0xC010, value));
            return (value & 0x80) != 0;
        }


        Byte ReadButton (Word address)
        {
            return static_cast<Byte> (Peek (address) & 0x80);
        }


        void Dispatch (WORD id, const std::string & payload = std::string())
        {
            EmulatorCommand  command;



            command.id      = id;
            command.payload = payload;
            shell->DispatchCpuCommand (command);
        }


        void RunCycles (uint64_t cycles)
        {
            shell->GetMachine().GetRunner().RunCycles (cycles);
        }


        void Run (int frames)
        {
            for (int i = 0; i < frames; i++)
            {
                GetHistory().RecordFrame();
                RunCycles (kFrameCycles);
            }
        }


        void StartHistory()
        {
            static constexpr Byte  kCode[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

            constexpr int          kBudgetMb = 16;
            EmulatorCommand        options;



            for (size_t i = 0; i < sizeof (kCode); i++)
            {
                shell->GetMachine().GetMemoryBus().WriteByte (static_cast<Word> (kLoop + i), kCode[i]);
            }

            shell->GetMachine().GetCpu()->SetPC (kLoop);

            options.id   = IDM_DEBUG_REVERSE_OPTIONS;
            options.call = [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); };
            shell->DispatchCpuCommand (options);
        }


        std::string GetScreen()
        {
            std::string  screen;



            for (Word address = kText; address < kTextEnd; address++)
            {
                screen.push_back (static_cast<char> (Peek (address)));
            }

            return screen;
        }
    };


    static void AssertIsReset (const InputRecord & record)
    {
        Assert::IsTrue             (record.kind == InputKind::Reset);
        Assert::AreEqual<uint16_t> (0, record.detail);
    }


    //  An Apple /// with RAM at its vectors and an NMI handler that counts, and
    //  environment bit 4 set, so Reset works.
    static void PrepareNmiCounter (Rig & rig)
    {
        static constexpr Byte  kHandler[] = { 0xEE, 0x01, 0x03, 0x40 };   // INC $0301, RTI
        static constexpr Word  kHandlerAt = 0x0900;
        static constexpr Word  kNmiVector = 0xFFFA;
        static constexpr Byte  kRamAtTop  = 0x76;

        EmuCpu  & cpu = *rig.shell->GetMachine().GetCpu();



        cpu.WriteByte (0xFFD3, 0xFF);
        cpu.WriteByte (0xFFDF, kRamAtTop);

        for (size_t i = 0; i < sizeof (kHandler); i++)
        {
            cpu.WriteByte (static_cast<Word> (kHandlerAt + i), kHandler[i]);
        }

        cpu.WriteByte (kNmiVector,     static_cast<Byte> (kHandlerAt & 0xFF));
        cpu.WriteByte (kNmiVector + 1, static_cast<Byte> (kHandlerAt >> 8));
        cpu.WriteByte (kNmiCount, 0);
    }


    static void CheckSeek (Rig & rig, uint64_t position, Byte nmiCount, uint64_t checksum)
    {
        rig.GetHistory().RunCommand (ReverseCommand::Seek, position);

        Assert::AreEqual (position, rig.GetPosition());
        Assert::AreEqual (nmiCount, rig.Peek (kNmiCount), L"NMIs taken by this point");
        Assert::AreEqual (checksum, ReverseSessionRig::Checksum (rig.shell->GetMachine()), L"the state is as it was live");
    }


    //  The queue's gate gives the user's answer.
    static void CheckPause (const std::string & machineId, WORD id, bool isYes)
    {
        Rig                   rig  (machineId);
        WindowCommandManager  keys (*rig.shell);



        rig.shell->GetCpuManager().SetCommandGate ([id, isYes] (WORD posted, const std::string &) { return posted != id || isYes; });
        rig.shell->GetCpuManager().SetPaused (true);

        keys.OnMachineCommand (id);

        Assert::AreEqual (!isYes, rig.shell->GetCpuManager().IsPaused());
        Assert::AreEqual (isYes,  rig.shell->HasPendingCommandsForTest());
    }


    //  Searches the whole history, and then runs from before a reset up to live
    //  again. Each goes through the keyframes taken while the reset's keys are
    //  down and the ones after, and each keyframe has to match.
    static void CheckReplay (WORD id, const std::string & payload, bool isOpenDown, bool isClosedDown, bool isEscapeDown)
    {
        Rig            rig    ("Apple2eEnhanced");
        NeverStops     search;
        ReverseResult  result;
        HRESULT        hr     = S_OK;
        uint64_t       before = 0;
        uint64_t       during = 0;
        uint64_t       live   = 0;



        rig.StartHistory();
        rig.Run (kFrames);
        before = rig.GetPosition();
        rig.Dispatch (id, payload);
        rig.Run (kFrames);
        during = rig.GetPosition();
        rig.Run (kHoldFrames + kFrames);
        live = rig.GetPosition();

        //  The shell's history has no access that isn't const.
        hr = const_cast<ReverseHost *> (rig.GetHistory().GetReverseHost())->Execute (ReverseCommand::ReverseContinue, 0, &search, result);
        AssertSucceeded (hr, L"ReverseContinue");
        Assert::IsTrue  (result.outcome == ReverseOutcome::AtHistoryStart, L"no cut in the search");

        rig.GetHistory().RunCommand (ReverseCommand::Seek, before - 1);

        while (rig.GetHistory().IsBehindLive() && rig.GetPosition() < during)
        {
            rig.Run (1);
        }

        Assert::IsTrue   (rig.GetPosition() >= during, L"no cut while the keys are down");
        Assert::AreEqual (isOpenDown,   rig.GetKeyboard().IsOpenAppleDown());
        Assert::AreEqual (isClosedDown, rig.GetKeyboard().IsClosedAppleDown());
        Assert::AreEqual (isEscapeDown, rig.IsKeyDown());

        while (rig.GetHistory().IsBehindLive() && rig.GetPosition() < live)
        {
            rig.Run (1);
        }

        Assert::IsTrue  (rig.GetPosition() >= live, L"no cut up to live");
        Assert::IsFalse (rig.GetHistory().IsBehindLive());
        Assert::IsFalse (rig.GetKeyboard().IsOpenAppleDown() || rig.GetKeyboard().IsClosedAppleDown() || rig.IsKeyDown());
    }


    //  The machine at the end of its restart, with a program in memory before
    //  it, so a cold start and a warm one differ.
    static void Restart (Rig & rig, WORD id, const std::string & payload, bool isLeftDown, bool isRightDown)
    {
        GuestRun::RunUntilText (rig.shell->GetMachine(), "Apple", kBootCap, L"the ROM's banner");
        rig.RunCycles (kBootCap / 4);

        rig.shell->GetMachine().GetMemoryBus().WriteByte (kProgramEndLo + 1, kFakeEnd);
        rig.GetKeyboard().SetOpenApple   (isLeftDown);
        rig.GetKeyboard().SetClosedApple (isRightDown);

        rig.Dispatch (id, payload);

        for (uint64_t ran = 0; ran < kRestartRun; ran += kTick)
        {
            rig.RunCycles (kTick);
        }
    }


    //  The same screen as after a reboot with no Alt key down.
    static void CheckReboot (const std::string & machineId, bool isLeftDown, bool isRightDown)
    {
        Rig  plain (machineId);
        Rig  held  (machineId);



        Restart (plain, IDM_MACHINE_REBOOT, "", false,      false);
        Restart (held,  IDM_MACHINE_REBOOT, "", isLeftDown, isRightDown);

        Assert::IsTrue (plain.GetScreen() == held.GetScreen(), L"the reboot ends at the same screen");

        if (machineId.starts_with ("Apple2e"))
        {
            Assert::AreEqual (kEmptyEnd, held.Peek (kProgramEndLo + 1), L"a cold start");
        }
    }


    static void CheckSelfTest (const std::string & machineId, const std::string & payload, bool isLeftDown, bool isRightDown)
    {
        Rig  rig (machineId);



        Restart (rig, IDM_MACHINE_RESET, payload, isLeftDown, isRightDown);

        Assert::IsFalse (GuestSession::IsAtBarePrompt (rig.shell->GetMachine()), L"not at BASIC's prompt");
        Assert::IsFalse (GuestRun::IsOnScreen (rig.shell->GetMachine(), "Apple"), L"no banner");
    }
};
