#include "Pch.h"

#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "EmuTests/FixtureRomSource.h"
#include "EmuTests/TestMachine.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/ShellDebugger.h"
#include "Config/UserConfigStore.h"
#include "UiTests/InMemoryFileSystem.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "resource.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStateShellTests
//
//  The shell's automatic state save. Its folder is a path under a file, so
//  every write fails and nothing is written anywhere.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AutoStateShellTests)
{
public:

    //  A save that fails at exit is reported through the exit report, since
    //  a notice posted to the window being destroyed never appears; a save
    //  that fails on a switch is not.
    TEST_METHOD (AFailedSaveAtExitIsReportedThroughTheExitReport)
    {
        std::unique_ptr<EmulatorShell>   shell            = std::make_unique<EmulatorShell>();
        MachineBuildServices             services;
        MachineBuilder                   builder          (shell->GetMachine(), services);
        FixtureRomSource                 source;
        std::string                      error;
        std::vector<std::wstring>        reports;
        wchar_t                          module[MAX_PATH] = {};
        DWORD                            length           = 0;
        HRESULT                          hr               = S_OK;



        hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, error);
        AssertSucceeded (hr, L"the shell's machine builds");

        //  The test host's executable is a file, so a folder under it cannot
        //  be written.
        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });

        shell->SaveAutoState (false);
        Assert::IsTrue (reports.empty(), L"a failure on a switch is posted as a notice");

        shell->SaveAutoState (true);
        Assert::AreEqual ((size_t) 1, reports.size(), L"a failure at exit is reported once");
        Assert::IsTrue   (reports[0].find (L"saved") != std::wstring::npos, L"as a save that failed");
    }


    //  The warning before a power cycle discards the saved history: Power
    //  cycle is the default, Cancel is the window's close, and there is no
    //  choice to hide the warning next time.
    TEST_METHOD (ThePowerCycleWarningSaysHistoryIsDiscarded)
    {
        DialogDefinition  def = EmulatorShell::MakeHistoryWarningDialog (EmulatorShell::HistoryWarning::PowerCycle, L"Apple //e");



        Assert::AreEqual (std::wstring (L"Power cycle the Apple //e?"), def.title);
        Assert::AreEqual (std::wstring (L"The Apple //e's saved history will be discarded."), GetBody (def));
        AssertButtons    (def, L"Power cycle");
    }


    //  The warning before a switch to another machine type discards the
    //  running machine's saved history.
    TEST_METHOD (TheSwitchMachineWarningSaysHistoryIsDiscarded)
    {
        DialogDefinition  def = EmulatorShell::MakeHistoryWarningDialog (EmulatorShell::HistoryWarning::SwitchMachine, L"Apple //e", L"Apple //c");



        Assert::AreEqual (std::wstring (L"Switch to the Apple //c?"), def.title);
        Assert::AreEqual (std::wstring (L"The Apple //e's saved history will be discarded."), GetBody (def));
        AssertButtons    (def, L"Switch machine");
    }


    //  Loading a state discards the running machine's history, whatever
    //  machine type saved it, so the warning before it is about the load.
    TEST_METHOD (TheLoadStateWarningSaysHistoryIsDiscarded)
    {
        DialogDefinition  def = EmulatorShell::MakeHistoryWarningDialog (EmulatorShell::HistoryWarning::LoadState, L"Apple //e");



        Assert::AreEqual (std::wstring (L"Load state"), def.title);
        Assert::AreEqual (std::wstring (L"The Apple //e's history will be discarded. Do you want to continue?"), GetBody (def));
        AssertButtons    (def, L"Load state");
    }


    //  A detail line goes above the saved-history line, such as the drive
    //  change that power-cycles the machine.
    TEST_METHOD (TheDetailLineIsAboveTheHistoryLine)
    {
        DialogDefinition  def = EmulatorShell::MakeHistoryWarningDialog (EmulatorShell::HistoryWarning::PowerCycle, L"Apple //c", std::wstring(), L"Plugging in a 3.5-inch drive power cycles the Apple //c.");



        Assert::AreEqual ((size_t) 2, def.body.size(), L"two lines");
        Assert::AreEqual (std::wstring (L"Plugging in a 3.5-inch drive power cycles the Apple //c."), def.body[0].text);
        Assert::AreEqual (std::wstring (L"The Apple //c's saved history will be discarded."),         def.body[1].text);
        AssertButtons    (def, L"Power cycle");
    }


    //  The drive change's line in the power cycle warning.
    TEST_METHOD (ThePortDriveDetailSaysTheMachinePowerCycles)
    {
        Assert::AreEqual (std::wstring (L"Plugging in a 3.5-inch drive power cycles the Apple //c."),
                          EmulatorShell::GetPortDriveDetail (PortDriveChange::PlugIn, kpszApple35DriveDevice, L"Apple //c"));
        Assert::AreEqual (std::wstring (L"Unplugging a 5.25-inch drive power cycles the Apple //c."),
                          EmulatorShell::GetPortDriveDetail (PortDriveChange::Unplug, kpszDiskIicDevice, L"Apple //c"));
        Assert::AreEqual (std::wstring (L"Swapping a 3.5-inch drive for a 5.25-inch drive power cycles the Apple //c."),
                          EmulatorShell::GetPortDriveDetail (PortDriveChange::Swap, kpszApple35DriveDevice, L"Apple //c"));
    }


private:

    static std::wstring GetBody (const DialogDefinition & def)
    {
        std::wstring  body;



        Assert::AreEqual ((size_t) 1, def.body.size(), L"one line");

        for (const DialogTextRun & run : def.body)
        {
            body += run.text;
        }

        return body;
    }


    static void AssertButtons (const DialogDefinition & def, const wchar_t * proceed)
    {
        Assert::AreEqual ((size_t) 2, def.buttons.size());
        Assert::AreEqual (std::wstring (proceed), def.buttons[0].label);
        Assert::AreEqual (EmulatorShell::kProceed, def.buttons[0].resultCode);
        Assert::IsTrue   (def.buttons[0].isDefault);
        Assert::AreEqual (std::wstring (L"Cancel"), def.buttons[1].label);
        Assert::IsTrue   (def.buttons[1].isCancel);
        Assert::IsFalse  (def.closeBoxResult.has_value(), L"closing is the same as Cancel");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycleHistoryTests
//
//  A //e shell running a loop with history on. Power cycle in the power
//  cycle warning power-cycles the machine with kDiscardHistoryPayload, which
//  discards the saved history; a plain power cycle is part of history.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PowerCycleHistoryTests)
{
public:

    static constexpr Word      kStart       = 0x0800;
    static constexpr uint64_t  kFrameCycles = 17'030;
    static constexpr int       kBudgetMb    = 16;
    static constexpr int       kFrames      = 120;


    TEST_METHOD (TheWarnedPowerCycleDiscardsTheSavedHistory)
    {
        std::unique_ptr<EmulatorShell>  shell  = MakeShell();
        size_t                          before = 0;



        RunFrames (*shell, kFrames);
        before = GetKeyframeCount (*shell);
        Assert::IsTrue (before > 1, L"history saved before the power cycle");

        Dispatch (*shell, IDM_MACHINE_POWERCYCLE, EmulatorShell::kDiscardHistoryPayload);

        Assert::IsTrue (GetKeyframeCount (*shell) <= 1, L"history begins again at the new power-on");

        StartLoop (*shell);
        RunFrames (*shell, kFrames);
        Assert::IsTrue (GetKeyframeCount (*shell) > 1, L"and recording goes on");
    }


    TEST_METHOD (APowerCycleIsPartOfTheSavedHistory)
    {
        std::unique_ptr<EmulatorShell>  shell  = MakeShell();
        size_t                          before = 0;



        RunFrames (*shell, kFrames);
        before = GetKeyframeCount (*shell);

        Dispatch (*shell, IDM_MACHINE_POWERCYCLE, std::string());

        Assert::IsTrue (GetKeyframeCount (*shell) >= before, L"the power cycle keeps history");
    }


private:

    //  The disk manager's, which the power cycle remounts through.
    static inline UserConfigStore     s_config { L"C:\\Casso\\User" };
    static inline InMemoryFileSystem  s_fileSystem;


    static std::unique_ptr<EmulatorShell> MakeShell()
    {
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineHost                   & machine  = shell->GetMachine();
        MachineBuildServices            services;
        MachineBuilder                  builder (machine, services);
        MachineConfig                   config;
        HRESULT                         hr       = S_OK;



        TestMachine::LoadConfig ("Apple2e", config);
        config.slots.clear();

        machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
        machine.SetVideoTiming        (std::make_unique<VideoTiming>());
        machine.SetCurrentMachineName (L"Apple2e");
        machine.GetConfig() = config;

        hr = builder.Build (config);
        AssertSucceeded (hr, L"the shell's machine builds");

        machine.PowerCycle();
        StartLoop (*shell);

        shell->GetDebugger().PrepareFramebuffers();
        shell->GetDisks().Initialize (s_config, s_fileSystem, true);

        Dispatch (*shell, IDM_DEBUG_REVERSE_OPTIONS, [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); });

        return shell;
    }


    //  A loop that doesn't touch a soft switch, run instead of the ROM: the
    //  builder that wires banking changes is gone once MakeShell returns.
    static void StartLoop (EmulatorShell & shell)
    {
        static constexpr Byte  kLoop[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

        MachineHost  & machine = shell.GetMachine();
        size_t         i       = 0;



        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (kStart);
    }


    static void Dispatch (EmulatorShell & shell, WORD id, DebugCall call)
    {
        EmulatorCommand  command;



        command.id   = id;
        command.call = std::move (call);

        shell.DispatchCpuCommand (command);
    }


    static void Dispatch (EmulatorShell & shell, WORD id, const std::string & payload)
    {
        EmulatorCommand  command;



        command.id      = id;
        command.payload = payload;

        shell.DispatchCpuCommand (command);
    }


    static void RunFrames (EmulatorShell & shell, int count)
    {
        int  i = 0;



        for (i = 0; i < count; i++)
        {
            shell.GetDebugger().GetHistory().RecordFrame (false);
            shell.GetMachine().GetRunner().RunCycles (kFrameCycles);
        }
    }


    static size_t GetKeyframeCount (EmulatorShell & shell)
    {
        const ReverseHost  * host = shell.GetDebugger().GetHistory().GetReverseHost();



        Assert::IsNotNull (host, L"history is on");

        return host->GetController().GetKeyframes().GetArena().GetCount();
    }
};
