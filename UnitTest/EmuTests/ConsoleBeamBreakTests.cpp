#include "Pch.h"

#include "Debugger/DebugCommandPayload.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/DebugSession.h"
#include "DebuggerTests/ControllerRig.h"
#include "DebuggerTests/InMemoryPipeTransport.h"
#include "EmuTests/FixtureRomSource.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "resource.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/FrameCycleBudget.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/ShellDebugger.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ConsoleBeamBreakTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ConsoleRig
    //
    //  A shell over a //e that runs a tight loop, with the debugger attached,
    //  its window open, and history on or off. A line typed in the console
    //  goes through the shell's command dispatch, and RunPass is one pass of
    //  the CPU thread's loop: the service function, then a frame.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ConsoleRig
    {
    public:
        static constexpr int       kBudgetMb       = 16;
        static constexpr int       kSettlePasses   = 5;
        static constexpr uint64_t  kFrameMs        = 17;
        static constexpr uint32_t  kWindowClientId = 1;
        static constexpr Word      kProgram        = 0x0300;

        InMemoryPipeTransport            transport;
        InMemoryFileSystem               files;
        std::unique_ptr<EmulatorShell>   shell    = std::make_unique<EmulatorShell>();
        DebuggerController             * debugger = nullptr;
        uint64_t                         nowMs    = 1000000;

        //  The machine's bus calls the builder on each bank switch.
        MachineBuildServices             services;
        MachineBuilder                   builder  { shell->GetMachine(), services };



        explicit ConsoleRig (bool isRecording)
        {
            FixtureRomSource                      source;
            std::string                           error;
            std::unique_ptr<DebuggerController>   controller;
            HRESULT                               hr         = S_OK;



            hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, error);
            AssertSucceeded (hr, L"the shell's machine builds");

            shell->GetMachine().PowerCycle();

            // $0300: INC $0400 / JMP $0300
            WriteBytes ({ 0xEE, 0x00, 0x04, 0x4C, 0x00, 0x03 });
            shell->GetMachine().GetCpu()->SetPC (kProgram);

            shell->GetDebugger().PrepareFramebuffers();
            shell->GetDebugger().GetView().SetClock ([this] () { return nowMs; });

            if (isRecording)
            {
                shell->GetDebugger().ApplyReverseOptions (true, kBudgetMb);
            }

            shell->GetCpuManager().SetPaused (false);

            controller = std::make_unique<DebuggerController> (shell->GetMachine(), shell->GetCpuManager(), transport, files, nullptr, 1);

            hr = controller->Open();
            AssertSucceeded (hr, L"the debugger opens");

            debugger = controller.get();
            shell->GetDebugger().AttachDebugger (std::move (controller));
            shell->GetDebugger().GetView().SetWindowShown (true);

            shell->GetDebugger().SetDebugCommandHandler ([this] (uint32_t, const std::string & line, std::optional<CommandMode> mode)
            {
                (void) shell->GetDebugger().GetViewModel().GetState().GetCommands().ExecuteConsoleLine (debugger->GetSession(), line, mode);
                shell->GetDebugger().GetViewModel().MarkDirty();
            });
        }



        ~ConsoleRig()
        {
            shell->GetDebugger().GetView().SetWindowShown (false);
            shell->GetDebugger().CloseDebugger();
            shell.reset();
        }



        void WriteBytes (std::initializer_list<Byte> bytes)
        {
            Word  at = kProgram;



            for (Byte value : bytes)
            {
                shell->GetMachine().GetMemoryBus().WriteByte (at++, value);
            }
        }



        void Type (const std::string & line)
        {
            EmulatorCommand  command;



            command.id      = IDM_DEBUG_COMMAND;
            command.payload = DebugCommandPayload::Encode (kWindowClientId, line);

            shell->DispatchCpuCommand (command);
        }



        void RunPass()
        {
            nowMs += kFrameMs;
            shell->GetDebugger().ServiceDebugger();
            shell->GetDebugger().GetHistory().ServiceThumbnails();

            if (!shell->GetCpuManager().IsPaused())
            {
                shell->GetDebugger().GetHistory().RecordFrame();
                RunFrame();
            }
        }



        void RunFrame()
        {
            const DebuggerSliceHooks  hooks    = shell->GetDebugger().GetSliceHooks();
            MachineHost             & machine  = shell->GetMachine();
            uint32_t                  target   = FrameCycleBudget::GetTarget (VideoTiming::kCyclesPerFrame, machine.GetCpu()->GetTotalCycles());
            uint32_t                  executed = 0;
            uint32_t                  slice    = 0;
            uint32_t                  actual   = 0;
            bool                      hasEnded = false;



            while (executed < target && !hasEnded && !shell->GetCpuManager().IsPaused())
            {
                slice = hooks.runDriver->LimitSlice (std::min (target - executed, FrameCycleBudget::kSliceCycles));
                machine.GetHostInput().Sample();
                actual    = (uint32_t) machine.GetRunner().RunCycles (slice);
                executed += actual;
                hasEnded  = hooks.runDriver->OnSliceExecuted (actual) || actual == 0;
            }
        }



        void RunPasses (int count)
        {
            for (int i = 0; i < count; i++)
            {
                RunPass();
            }
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ConsoleBeamBreakTests
    //
    //  A BPBEAM typed in the debugger's console while the machine runs stops
    //  it at that place in the frame, whatever was done before it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ConsoleBeamBreakTests)
    {
    public:

        TEST_METHOD (ATypedBeamBreakStopsWithNoClient)
        {
            AssertStops (L"history off", false, [] (ConsoleRig &) {});
            AssertStops (L"history on",  true,  [] (ConsoleRig &) {});
        }



        TEST_METHOD (ATypedBeamBreakStopsWithAChannelClient)
        {
            AssertStops (L"connected", true, [] (ConsoleRig & rig)
            {
                (void) rig.transport.Connect();
                rig.RunPasses (kFewPasses);
            });

            AssertStops (L"connected and gone", true, [] (ConsoleRig & rig)
            {
                ChannelConnectionId  id = rig.transport.Connect();



                rig.RunPasses (kFewPasses);
                rig.transport.Disconnect (id);
                rig.RunPasses (kFewPasses);
            });
        }



        TEST_METHOD (ATypedBeamBreakStopsAfterEarlierStopsAndRuns)
        {
            AssertStops (L"an earlier beam break", true, [] (ConsoleRig & rig)
            {
                rig.Type ("BPBEAM 10 0");
                rig.RunPasses (kFewPasses);
                Resume (rig);
            });

            AssertStops (L"a pending beam break replaced", true, [] (ConsoleRig & rig)
            {
                rig.Type ("BPBEAM 53 0");
            });

            AssertStops (L"set while paused", true, [] (ConsoleRig & rig)
            {
                rig.Type ("PAUSE");
                rig.RunPasses (kFewPasses);
                rig.Type ("BPBEAM 54 30");
                Resume (rig);
            });

            AssertStops (L"a console run", true, [] (ConsoleRig & rig)
            {
                rig.Type ("G");
                rig.RunPasses (kFewPasses);
            });

            AssertStops (L"a loaded state", true, [] (ConsoleRig & rig)
            {
                rig.shell->GetDebugger().NotifyDebugMachineChanged ("Apple //e", true);
                rig.RunPasses (kFewPasses);
            });
        }



    private:

        using Setup = std::function<void (ConsoleRig &)>;

        static constexpr int       kFewPasses   = 3;
        static constexpr uint32_t  kScanline    = 0x54;
        static constexpr uint32_t  kCycle       = 0x30;
        static constexpr uint32_t  kLongestStep = 7;      // an instruction can step over the exact cycle



        static void AssertStops (const wchar_t * label, bool isRecording, const Setup & setup)
        {
            ConsoleRig           rig    (isRecording);
            const VideoTiming  * timing = rig.shell->GetMachine().GetVideoTiming();
            uint32_t             cycle  = 0;



            rig.RunPasses (ConsoleRig::kSettlePasses);
            setup (rig);
            Assert::IsFalse (rig.shell->GetCpuManager().IsPaused(), label);

            rig.Type ("BPBEAM 54 30");
            rig.RunPasses (kFewPasses);

            cycle = timing->GetHorizontalPos();

            Assert::IsTrue   (rig.shell->GetCpuManager().IsPaused(), label);
            Assert::AreEqual (kScanline, timing->GetCurrentScanline(), label);
            Assert::IsTrue   (cycle >= kCycle && cycle < kCycle + kLongestStep, label);
            Assert::IsFalse  (rig.debugger->GetSession().GetStops().GetBeamBreaks().HasBeamBreak(), label);
        }



        static void Resume (ConsoleRig & rig)
        {
            rig.shell->GetCpuManager().SetPaused (false);
            rig.shell->GetDebugger().NotifyDebugPauseChanged (false);
        }
    };
}
