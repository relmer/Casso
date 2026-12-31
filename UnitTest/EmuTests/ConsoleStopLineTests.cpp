#include "Pch.h"

#include "Core/TextEncoding.h"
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
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace ConsoleStopLineTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ConsoleRig
    //
    //  A shell over a //e that runs a tight loop, with the debugger attached,
    //  its window open and history on. A line typed in the console goes through
    //  the shell's command dispatch, and RunPass is one pass of the CPU
    //  thread's loop: the service function, then a frame.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ConsoleRig
    {
    public:
        static constexpr int       kBudgetMb       = 16;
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



        ConsoleRig()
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

            shell->GetDebugger().ApplyReverseOptions (true, kBudgetMb);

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



        //  The console lines about a stop since the last call.
        std::vector<std::string> TakeStopLines()
        {
            std::shared_ptr<const DebuggerViewSnapshot>  snapshot;
            std::vector<std::string>                     lines;



            (void) shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines);
            std::erase_if (lines, [] (const std::string & line) { return !line.starts_with ("Stopped: ") && !line.starts_with ("Paused "); });
            return lines;
        }


        void Pause()
        {
            shell->GetCpuManager().SetPaused (true);
            shell->GetDebugger().NotifyDebugPauseChanged (true);
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ConsoleStopLineTests
    //
    //  The debugger window's console has one line for each stop the user didn't
    //  ask for, whatever set the breakpoint.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ConsoleStopLineTests)
    {
    public:

        TEST_METHOD (ATypedBeamBreakPrintsItsPlace)
        {
            ConsoleRig  rig;



            rig.RunPasses (kFewPasses);
            rig.Type      ("BPBEAM 54 30");
            rig.RunPasses (kFewPasses);

            AssertOneLine (rig, std::format ("Stopped: Beam position, scanline $54, cycle $30, at ${:04X}. Breakpoint removed.", rig.shell->GetMachine().GetCpu()->GetPC()));
        }


        //  The client gets the stop event, and the console has the line once.
        TEST_METHOD (AClientsBreakpointPrintsOneLine)
        {
            ConsoleRig           rig;
            ChannelConnectionId  id    = rig.transport.Connect();
            size_t               count = 0;



            rig.RunPasses (kFewPasses);
            rig.transport.Send (id, R"({"type":"command","id":1,"line":"BP 303"})");
            rig.RunPasses (kFewPasses);

            for (const std::string & line : rig.transport.Written (id))
            {
                count += line.find ("\"type\":\"stopped\"") != std::string::npos ? 1 : 0;
            }

            AssertOneLine    (rig, "Stopped: Breakpoint #0 at $0303");
            Assert::AreEqual ((size_t) 1, count, L"one stop event for the client");
        }


        //  As the window's gutter and menus set one, with no command.
        TEST_METHOD (ABreakpointSetWithNoCommandPrintsOneLine)
        {
            ConsoleRig            rig;
            DebuggerViewSnapshot  snapshot;
            EmulatorCommand       command;



            rig.RunPasses (kFewPasses);
            rig.shell->GetDebugger().RunDebuggerAction (BreakpointActions::GetToggleBreakpoint (snapshot, 0x0303, CommandMode::AppleWin));

            //  The CPU thread takes the posted command.
            command.id = IDM_DEBUG_ACTION;
            rig.shell->DispatchCpuCommand (command);
            rig.RunPasses (kFewPasses);

            AssertOneLine (rig, "Stopped: Breakpoint #0 at $0303");
        }


        TEST_METHOD (APausePrintsItsAddress)
        {
            ConsoleRig  rig;



            rig.RunPasses (kFewPasses);
            rig.Pause();
            rig.RunPasses (kFewPasses);

            AssertOneLine (rig, std::format ("Paused at ${:04X}", rig.shell->GetMachine().GetCpu()->GetPC()));
        }


        TEST_METHOD (AStepAndARunToPrintNoLine)
        {
            ConsoleRig  rig;



            rig.RunPasses (kFewPasses);
            rig.Pause();
            rig.RunPasses (kFewPasses);
            (void) rig.TakeStopLines();

            rig.Type      ("T");
            rig.RunPasses (kFewPasses);
            Assert::IsTrue (rig.shell->GetCpuManager().IsPaused(), L"the step is done");
            Assert::IsTrue (rig.TakeStopLines().empty(), L"a step");

            rig.Type      ("G 303");
            rig.RunPasses (kFewPasses);
            Assert::IsTrue (rig.shell->GetCpuManager().IsPaused(), L"the run is done");
            Assert::IsTrue (rig.TakeStopLines().empty(), L"a run to an address");
        }


    private:

        static constexpr int  kFewPasses = 4;



        static void AssertOneLine (ConsoleRig & rig, const std::string & expected)
        {
            std::vector<std::string>    lines   = rig.TakeStopLines();
            const DebugSession        & session = rig.debugger->GetSession();



            Assert::IsTrue   (rig.shell->GetCpuManager().IsPaused(), L"the machine stopped");
            Assert::AreEqual ((size_t) 1, lines.size(), L"one line");
            Assert::AreEqual (expected, lines.front());
            Assert::AreEqual (TextEncoding::NarrowToWide (expected), DebuggerStatusText::GetStopText (session.GetLastStopReason(), session.GetLastStopText()), L"the status bar has the same text");
        }
    };
}
