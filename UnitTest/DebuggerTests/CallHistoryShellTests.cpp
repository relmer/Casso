#include "Pch.h"

#include "ControllerRig.h"
#include "Debugger/CallStackHistory.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DebugSessionView.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "EmuTests/FixtureRomSource.h"
#include "EmuTests/InlineWorkQueue.h"
#include "InMemoryPipeTransport.h"
#include "resource.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/HistoryDivergence.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Shell/LiveCallRecord.h"
#include "Shell/MachineBuilder.h"
#include "Ui/Debugger/Panes/CallStackPane.h"
#include "UiTests/InMemoryFileSystem.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace CallHistoryShellTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CallHistoryShell
    //
    //  The shell, with what a test drives the debugger's call history through
    //  made public.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class CallHistoryShell : public EmulatorShell
    {
    public:
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ShellRig
    //
    //  A shell over a //e built as the headless factory builds one and power
    //  cycled, keeping its history from the start, with three nested calls
    //  made and the innermost looping by the time the debugger opens, over a
    //  transport of the test's own. The call record's rebuilds wait on a
    //  queue the test runs, and every command reaches the shell as the CPU
    //  thread hands it one.
    //
    //  The calls from before the debugger opens are dropped unless
    //  isLiveKept, so the debugger's record is rebuilt from history, as it is
    //  when history began mid-run. isRomOnly omits the program, and the ROM
    //  boots to the Applesoft prompt.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ShellRig
    {
    public:
        static constexpr Word      kStart    = 0x0800;
        static constexpr Word      kOuter    = 0x0810;
        static constexpr Word      kMiddle   = 0x0820;
        static constexpr Word      kInner    = 0x0830;
        static constexpr uint64_t  kOpenAt   = 5000;
        static constexpr int       kBudgetMb = 16;

        InMemoryPipeTransport               transport;
        InMemoryFileSystem                  files;
        InlineWorkQueue                     queue;
        std::unique_ptr<CallHistoryShell>   shell    = std::make_unique<CallHistoryShell>();
        DebuggerController                * debugger = nullptr;

        //  The machine's bus calls the builder on each bank switch, so the
        //  builder is a member and not a local of the constructor.
        MachineBuildServices                services;
        MachineBuilder                      builder  { shell->GetMachine(), services };



        explicit ShellRig (bool isLiveKept = false, bool isRomOnly = false)
        {
            FixtureRomSource                      source;
            std::string                           error;
            std::unique_ptr<DebuggerController>   controller;
            HRESULT                               hr         = S_OK;



            hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, error);
            AssertSucceeded (hr, L"the shell's machine builds");

            shell->GetMachine().PowerCycle();

            if (!isRomOnly)
            {
                LoadProgram (shell->GetMachine());
            }

            shell->GetDebugger().PrepareFramebuffers();
            shell->GetDebugger().GetHistory().GetCallReplayer().SetWorkQueue (&queue);

            Dispatch (IDM_DEBUG_REVERSE_OPTIONS, [=] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); });

            RunTo (kOpenAt);

            if (!isLiveKept)
            {
                shell->GetDebugger().GetHistory().GetLiveCalls().Drop();
            }

            controller = std::make_unique<DebuggerController> (shell->GetMachine(), ControllerRig::Paused (shell->GetCpuManager()), transport, files, nullptr, 1);

            hr = controller->Open();
            AssertSucceeded (hr, L"the debugger opens");

            debugger = controller.get();
            shell->GetDebugger().AttachDebugger (std::move (controller));
        }



        ~ShellRig()
        {
            if (shell->GetDebugger().IsDebuggerOpen())
            {
                shell->GetDebugger().CloseDebugger();
            }

            shell.reset();
        }



        //  $0800: LDX #$FF / TXS / JSR outer, outer JSR middle, middle JSR
        //  inner, and inner counting at $0300 forever.
        static void LoadProgram (MachineHost & machine)
        {
            static constexpr Byte  kMain[]     = { 0xA2, 0xFF, 0x9A, 0x20, 0x10, 0x08, 0x4C, 0x06, 0x08 };  // LDX #$FF / TXS / JSR outer / JMP *
            static constexpr Byte  kOuterAt[]  = { 0x20, 0x20, 0x08, 0x60 };                                // JSR middle / RTS
            static constexpr Byte  kMiddleAt[] = { 0x20, 0x30, 0x08, 0x60 };                                // JSR inner / RTS
            static constexpr Byte  kInnerAt[]  = { 0xEE, 0x00, 0x03, 0x4C, 0x30, 0x08 };                    // INC $0300 / JMP inner



            WriteBytes (machine, kStart,  kMain,     sizeof (kMain));
            WriteBytes (machine, kOuter,  kOuterAt,  sizeof (kOuterAt));
            WriteBytes (machine, kMiddle, kMiddleAt, sizeof (kMiddleAt));
            WriteBytes (machine, kInner,  kInnerAt,  sizeof (kInnerAt));

            machine.GetCpu()->SetPC (kStart);
        }



        static void WriteBytes (MachineHost & machine, Word at, const Byte * bytes, size_t count)
        {
            for (size_t i = 0; i < count; i++)
            {
                machine.GetMemoryBus().WriteByte ((Word) (at + i), bytes[i]);
            }
        }



        //  A command as the CPU thread hands one to the shell.
        void Dispatch (WORD id, DebugCall call)
        {
            EmulatorCommand  command;



            command.id   = id;
            command.call = std::move (call);

            shell->DispatchCpuCommand (command);
        }



        void Dispatch (WORD id, const std::string & payload)
        {
            EmulatorCommand  command;



            command.id      = id;
            command.payload = payload;

            shell->DispatchCpuCommand (command);
        }



        void RunTo (uint64_t position)
        {
            while (shell->GetMachine().GetRunner().GetPosition() < position)
            {
                shell->GetMachine().GetRunner().StepOne();
            }
        }



        //  The pass that requests the rebuild, the rebuild run, and the pass
        //  that takes it in.
        void Rebuild()
        {
            shell->GetDebugger().ServiceDebugger();
            queue.WaitAll();
            shell->GetDebugger().ServiceDebugger();

            Assert::IsFalse (debugger->GetCallHistory().IsRebuilding(), L"the rebuild was taken in");
        }



        CallRecord GetRecord()
        {
            DebugSessionView  view;



            debugger->GetSession().TakeView (view);
            return view.callRecord;
        }



        uint64_t GetGeneration()
        {
            return debugger->GetSession().GetCallRecords().GetGeneration();
        }



        //  The next view the window would take, waiting at most waitMs for a
        //  build under way.
        bool TryTakeView (int waitMs)
        {
            std::shared_ptr<const DebuggerViewSnapshot>  snapshot;
            std::vector<std::string>                     lines;
            auto                                         until    = std::chrono::steady_clock::now() + std::chrono::milliseconds (waitMs);
            bool                                         isTaken  = false;



            do
            {
                isTaken = shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines) && snapshot != nullptr;

                if (!isTaken)
                {
                    std::this_thread::sleep_for (std::chrono::milliseconds (1));
                }
            }
            while (!isTaken && std::chrono::steady_clock::now() < until);

            return isTaken;
        }



        static bool HasCalls (const CallRecord & record)
        {
            auto  hasTarget = [&record] (Word target)
            {
                return std::ranges::any_of (record.frames, [target] (const CallStackFrame & frame) { return frame.target == target; });
            };



            return hasTarget (kOuter) && hasTarget (kMiddle) && hasTarget (kInner);
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  CallHistoryShellTests
    //
    //  The shell's part in rebuilding the debugger's call record from
    //  history: each pass of the CPU thread looks after the rebuild, a
    //  reverse command starts the record again where the machine lands unless
    //  it left the machine where it was, turning history off behind live
    //  leaves a record whose bottom is TrackingRestarted, not HistoryBegan,
    //  closing the debugger drops the rebuild under way, and the debugger's
    //  view is built again while a stopped machine waits on one.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (CallHistoryShellTests)
    {
    public:

        //  How long a test waits for a view built on the pool, and how long
        //  it lets pass for the next one to be due.
        static constexpr int  kViewWaitMs     = 5000;
        static constexpr int  kBuildPassingMs = (int) DebuggerViewState::kBuildIntervalMs * 3;

        //  Instructions enough for a few keyframes, and for the measurement.
        static constexpr uint64_t  kKeyframesApart    = 200000;
        static constexpr uint64_t  kMeasuredPositions = 2000000;



        static std::vector<std::string> TakeLines (ShellRig & rig)
        {
            std::shared_ptr<const DebuggerViewSnapshot>  snapshot;
            std::vector<std::string>                     lines;
            bool                                         isTaken = false;



            isTaken = rig.shell->GetDebugger().TakeDebuggerUpdate (snapshot, lines);
            IGNORE_RETURN_VALUE (isTaken, false);

            return lines;
        }



        static bool HasLine (const std::vector<std::string> & lines, const std::string & text)
        {
            return std::ranges::any_of (lines, [&text] (const std::string & line) { return line.starts_with (text); });
        }



        static bool IsByteAt (ShellRig & rig, Word address, Byte expected)
        {
            Byte  value  = 0;
            bool  isRead = rig.debugger->GetTarget().TryPeek (address, value);



            Assert::IsTrue (isRead);

            return value == expected;
        }



        //  MEB typed in the past, with its question in the console.
        static void StartTypedEdit (ShellRig & rig)
        {
            rig.shell->GetDebugger().ServiceDebugger();
            rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::Seek, ShellRig::kOpenAt / 2);
            TakeLines (rig);

            rig.debugger->GetSession().ExecuteLine ("MEB 310 A5", CommandMode::AppleWin);
            rig.shell->GetDebugger().GetDivergence().ShowConsoleQuestion();

            Assert::IsTrue (HasLine (TakeLines (rig), HistoryDivergence::kpszConsoleQuestion));
        }



        static void ReportCopies (ShellRig & rig, const wchar_t * workload)
        {
            const CallRecordCopies  & copies    = rig.debugger->GetCallHistory().GetCopies();
            const ReverseHost       * history   = rig.shell->GetDebugger().GetHistory().GetReverseHost();
            const KeyframeArena     & arena     = history->GetController().GetKeyframes().GetArena();
            size_t                    copyCount = copies.GetCount();
            size_t                    copyBytes = copies.GetUsedByteCount();
            size_t                    keyCount  = arena.GetCount();
            size_t                    keyBytes  = arena.GetByteCount();
            std::wstring              line;



            rig.shell->GetDebugger().ServiceDebugger();

            line = std::format (L"{}: {} copies, {} bytes ({:.1f} per copy); {} keyframes, {} bytes ({:.0f} per keyframe)",
                                workload, copyCount, copyBytes, copyCount ? (double) copyBytes / copyCount : 0.0,
                                keyCount, keyBytes, keyCount ? (double) keyBytes / keyCount : 0.0);
            Logger::WriteMessage (line.c_str());

            Assert::IsTrue (copyCount > 0,                                             line.c_str());
            Assert::IsTrue (copyBytes * CallStackHistory::kCopyBudgetParts < keyBytes, line.c_str());
        }



        //  The debugger opened mid-run: a pass of the CPU thread requests the
        //  rebuild, and a later one takes it in, with the calls made before
        //  the debugger opened.
        TEST_METHOD (EachPassLooksAfterTheRebuild)
        {
            ShellRig  rig;



            Assert::IsFalse (ShellRig::HasCalls (rig.GetRecord()), L"opened mid-run: the calls before are not recorded");

            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsTrue   (rig.debugger->GetCallHistory().IsRebuilding(), L"a pass requests the rebuild");
            Assert::AreEqual ((size_t) 1, rig.queue.GetPendingCount(),      L"on the rebuilder's worker");

            rig.queue.WaitAll();
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsFalse (rig.debugger->GetCallHistory().IsRebuilding(), L"the next pass takes it in");
            Assert::IsTrue  (ShellRig::HasCalls (rig.GetRecord()),          L"with the calls made before the debugger opened");
        }


        //  A reverse command that moves the machine starts the record again
        //  where it lands, and the next pass rebuilds it there.
        TEST_METHOD (AReverseCommandStartsTheRecordAgainWhereTheMachineLands)
        {
            uint64_t   landing    = ShellRig::kOpenAt + ShellRig::kOpenAt / 2;
            ShellRig   rig;
            uint64_t   generation = 0;



            rig.Rebuild();
            rig.RunTo (ShellRig::kOpenAt * 2);

            generation = rig.GetGeneration();

            rig.Dispatch (IDM_DEBUG_REVERSE, [=] (IDebugCommandTarget & debug) { debug.RunReverseCommand (ReverseCommand::Seek, landing); });

            Assert::AreEqual    (landing, rig.shell->GetMachine().GetRunner().GetPosition(), L"the seek lands at the position given");
            Assert::AreNotEqual (generation, rig.GetGeneration(),                L"and the record starts again there");
            Assert::IsFalse     (ShellRig::HasCalls (rig.GetRecord()),           L"holding no call before it");

            rig.shell->GetDebugger().ServiceDebugger();

            Assert::AreEqual ((size_t) 1, rig.queue.GetPendingCount(), L"the next pass requests its rebuild");

            rig.queue.WaitAll();
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsTrue (ShellRig::HasCalls (rig.GetRecord()), L"which brings back the calls");
        }


        //  A reverse command that cannot run -- history was turned off after
        //  it was posted -- leaves the machine and the record as they were.
        TEST_METHOD (AReverseCommandThatCannotRunKeepsTheRecord)
        {
            ShellRig    rig;
            uint64_t    position   = 0;
            uint64_t    generation = 0;
            CallRecord  before;



            rig.Rebuild();
            rig.Dispatch (IDM_DEBUG_REVERSE_OPTIONS, [=] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (false, ShellRig::kBudgetMb); });

            position   = rig.shell->GetMachine().GetRunner().GetPosition();
            generation = rig.GetGeneration();
            before     = rig.GetRecord();

            rig.Dispatch (IDM_DEBUG_REVERSE, [=] (IDebugCommandTarget & debug) { debug.RunReverseCommand (ReverseCommand::Seek, ShellRig::kOpenAt / 2); });

            Assert::AreEqual (position,   rig.shell->GetMachine().GetRunner().GetPosition(), L"the machine did not move");
            Assert::AreEqual (generation, rig.GetGeneration(),                  L"and the record did not start again");
            Assert::IsTrue   (ShellRig::HasCalls (rig.GetRecord()),              L"it still holds the calls");
            Assert::AreEqual (before.frames.size(), rig.GetRecord().frames.size(), L"every one of them");
        }


        //  Turning history off while the machine is behind live makes it live
        //  first, which starts the record again where it lands, and then no
        //  rebuild can follow: the record keeps what it holds, and its bottom
        //  marks only that the calls before it are not available, not that
        //  history starts there.
        TEST_METHOD (TurningHistoryOffBehindLiveMarksTheBottomTrackingRestarted)
        {
            uint64_t                         landing = ShellRig::kOpenAt + ShellRig::kOpenAt / 2;
            uint64_t                         end     = ShellRig::kOpenAt * 2;
            ShellRig                         rig;
            std::optional<CallStackBreak>    bottom;
            std::vector<CallStackPane::Row>  rows;



            rig.Rebuild();
            rig.RunTo (end);

            rig.Dispatch (IDM_DEBUG_REVERSE, [=] (IDebugCommandTarget & debug) { debug.RunReverseCommand (ReverseCommand::Seek, landing); });
            rig.Rebuild();

            Assert::AreEqual (landing, rig.shell->GetMachine().GetRunner().GetPosition(), L"behind live, where the seek landed");

            rig.Dispatch (IDM_DEBUG_REVERSE_OPTIONS, [=] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (false, ShellRig::kBudgetMb); });
            rig.shell->GetDebugger().ServiceDebugger();

            bottom = rig.debugger->GetSession().GetCallRecords().GetBottom();
            rows   = CallStackPane::GetRows (rig.debugger->GetSession().GetCallStack());

            Assert::AreEqual (end, rig.shell->GetMachine().GetRunner().GetPosition(),        L"live again, where history ended");
            Assert::IsFalse  (rig.debugger->GetCallHistory().IsRebuilding(),     L"with no rebuild");
            Assert::IsTrue   (bottom.has_value() && bottom->kind == CallBreakKind::TrackingRestarted,
                              L"the bottom marks only that the calls before it are not available");

            Assert::IsTrue (std::ranges::any_of (rows, [&bottom] (const CallStackPane::Row & row)
            {
                return row.isNote && row.routine == CallStackPane::GetUnavailableNote (bottom->pc);
            }), L"and the pane's note matches");
        }


        //  A reset posted while the machine was live can arrive after a
        //  reverse command queued ahead of it. The history after the landing
        //  is dropped before the reset is journaled, so the machine is live
        //  there.
        TEST_METHOD (AResetArrivingBehindLiveDropsTheHistoryAhead)
        {
            uint64_t  landing = ShellRig::kOpenAt + ShellRig::kOpenAt / 2;
            uint64_t  end     = ShellRig::kOpenAt * 2;
            ShellRig  rig;



            rig.Rebuild();
            rig.RunTo (end);

            rig.Dispatch (IDM_DEBUG_REVERSE, [=] (IDebugCommandTarget & debug) { debug.RunReverseCommand (ReverseCommand::Seek, landing); });
            Assert::IsTrue (rig.shell->GetDebugger().GetHistory().IsBehindLive());

            rig.Dispatch (IDM_MACHINE_RESET, std::string());

            Assert::IsFalse (rig.shell->GetDebugger().GetHistory().IsBehindLive(), L"the reset is live, at the end of the history that is left");
        }


        //  Turning history off behind live takes the replay's note out of
        //  the window's caption, though recording, which updates it, has
        //  stopped.
        TEST_METHOD (TurningHistoryOffBehindLiveClearsTheReplayCaption)
        {
            uint64_t  landing = ShellRig::kOpenAt + ShellRig::kOpenAt / 2;
            ShellRig  rig;



            rig.RunTo (ShellRig::kOpenAt * 2);
            rig.Dispatch (IDM_DEBUG_REVERSE, [=] (IDebugCommandTarget & debug) { debug.RunReverseCommand (ReverseCommand::Seek, landing); });
            rig.shell->GetDebugger().GetHistory().UpdateCaption();

            Assert::IsFalse (rig.shell->GetDebugger().GetHistory().GetCaption().empty(), L"behind live, the caption notes the replay");

            rig.Dispatch (IDM_DEBUG_REVERSE_OPTIONS, [=] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (false, ShellRig::kBudgetMb); });

            Assert::IsTrue (rig.shell->GetDebugger().GetHistory().GetCaption().empty(), L"with history off, the note is gone");
        }


        //  The calls from power-on before the debugger opened are the
        //  debugger's at once, with no rebuild, and its copies of the record
        //  at keyframes go on from them.
        TEST_METHOD (TheDebuggerTakesTheCallsRecordedBeforeItOpened)
        {
            ShellRig  rig (true);
            size_t    copies = 0;



            Assert::IsTrue (ShellRig::HasCalls (rig.GetRecord()), L"the calls made before the debugger opened");

            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsFalse  (rig.debugger->GetCallHistory().IsRebuilding(), L"no rebuild is requested");
            Assert::AreEqual ((size_t) 0, rig.queue.GetPendingCount(),       L"nothing waits on the worker");

            copies = rig.debugger->GetCallHistory().GetCopies().GetCount();
            rig.RunTo (ShellRig::kOpenAt + kKeyframesApart);
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsTrue (rig.debugger->GetCallHistory().GetCopies().GetCount() > copies, L"copies are made at the keyframes after");
        }


        //  With the debugger's window closed, its call record goes on while
        //  history is on, so opening it again doesn't take a rebuild; with
        //  history off, the record stops.
        TEST_METHOD (ClosingTheWindowKeepsTheCallRecordWhileHistoryRecords)
        {
            ShellRig  rig (true);
            uint64_t  generation = 0;
            size_t    copies     = 0;



            rig.shell->GetDebugger().ServiceDebugger();

            generation = rig.GetGeneration();
            copies     = rig.debugger->GetCallHistory().GetCopies().GetCount();

            rig.debugger->Close();
            rig.RunTo (ShellRig::kOpenAt + kKeyframesApart);
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsTrue   (rig.debugger->GetSession().GetCallRecords().IsRecording(), L"the record goes on with the window closed");
            Assert::AreEqual (generation, rig.GetGeneration(),                           L"without starting again");
            Assert::IsTrue   (rig.debugger->GetCallHistory().GetCopies().GetCount() > copies, L"and with its copies");

            rig.Dispatch (IDM_DEBUG_REVERSE_OPTIONS, [=] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (false, ShellRig::kBudgetMb); });
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsFalse (rig.debugger->GetSession().GetCallRecords().IsRecording(), L"with history off, it stops");
        }


        //  The space the copies of the call record take at keyframes, next to
        //  the keyframes', for the nested calls and for the ROM's Applesoft
        //  prompt. Reported, and bounded by the copies' share of history's
        //  budget (CallStackHistory::kCopyBudgetParts).
        TEST_METHOD (TheCopiesSpaceIsMeasured)
        {
            ShellRig  rig (true);



            rig.shell->GetDebugger().ServiceDebugger();
            rig.RunTo (ShellRig::kOpenAt + kMeasuredPositions);
            ReportCopies (rig, L"nested calls");
        }


        TEST_METHOD (TheCopiesSpaceIsMeasuredAtThePrompt)
        {
            ShellRig  rig (true, true);



            rig.shell->GetDebugger().ServiceDebugger();
            rig.RunTo (ShellRig::kOpenAt + kMeasuredPositions);
            ReportCopies (rig, L"Applesoft prompt");
        }


        //  A stop requested while no search is queued or running is dropped
        //  at the next command. One requested while a command is queued or
        //  running is for that command, and a command posted after it does
        //  not drop it. At exit every command stops.
        TEST_METHOD (AStopIsForTheCommandQueuedOrRunning)
        {
            ShellRig        rig;
            ShellHistory  & history = rig.shell->GetDebugger().GetHistory();



            history.StopReplay();
            history.PostCommand (ReverseCommand::ReverseContinue);
            Assert::IsFalse (history.IsStopRequested(), L"a stop from before the command");

            history.StopReplay();
            history.PostCommand (ReverseCommand::StepBack);
            Assert::IsTrue  (history.IsStopRequested(), L"the stop is for the command still queued");

            rig.shell->GetCpuManager().Stop();
            Assert::IsTrue  (history.IsStopRequested(), L"exit stops a search");
        }


        //  A run back to a data breakpoint has the line in the console that a
        //  run forward to one has.
        TEST_METHOD (ARunBackToADataBreakpointHasAStoppedLine)
        {
            ShellRig  rig;



            rig.shell->GetDebugger().ServiceDebugger();
            rig.debugger->GetSession().ExecuteLine ("BPMW 300", CommandMode::AppleWin);
            TakeLines (rig);

            rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::ReverseContinue, 0);

            Assert::IsTrue (HasLine (TakeLines (rig), "Stopped: Data breakpoint #"));
        }


        //  A pane's edit made in the past puts up the question in a box, and the
        //  console has a line for each answer.
        TEST_METHOD (TheAnswerForAPanesEditInThePastHasAConsoleLine)
        {
            for (bool isYes : { true, false })
            {
                ShellRig                  rig;
                HistoryDivergence       & divergence = rig.shell->GetDebugger().GetDivergence();
                std::vector<std::string>  lines;
                int                       asked      = 0;



                rig.shell->GetDebugger().ServiceDebugger();
                rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::Seek, ShellRig::kOpenAt / 2);
                divergence.SetQuestion ([isYes, &asked] () { asked++; return isYes; });
                TakeLines (rig);

                rig.shell->GetDebugger().RunDebuggerAction (MemoryActions::GetEnterByte (0x0310, (Byte) 0xA5, CommandMode::AppleWin));
                rig.Dispatch (IDM_DEBUG_ACTION, std::string());
                divergence.ShowConsoleQuestion();
                Assert::IsFalse (HasLine (TakeLines (rig), HistoryDivergence::kpszConsoleQuestion), L"not in the console");

                divergence.OnConfirmDiverge();
                Assert::AreEqual (1, asked);

                if (isYes)
                {
                    rig.Dispatch (IDM_DEBUG_DIVERGE, std::string());
                }

                Assert::AreEqual (isYes, IsByteAt (rig, 0x0310, 0xA5));
                Assert::IsTrue   (HasLine (TakeLines (rig), isYes ? HistoryDivergence::kpszDiscardedAndChanged : HistoryDivergence::kpszKept));
            }
        }


        //  A typed command's question is a line in the console, and the next
        //  line typed is the answer. A line that is another command is a no,
        //  and runs.
        TEST_METHOD (ATypedEditInThePastIsAnsweredInTheConsole)
        {
            struct Case
            {
                const char  * line;
                bool          isAnswer;
                bool          isMade;
            };

            static constexpr Case  kCases[] = { { "y", true, true }, { " Yes ", true, true }, { "N", true, false }, { "", true, false }, { "R", false, false } };



            for (const Case & each : kCases)
            {
                ShellRig                  rig;
                HistoryDivergence       & divergence = rig.shell->GetDebugger().GetDivergence();
                std::vector<std::string>  lines;



                StartTypedEdit (rig);
                divergence.SetQuestion ([] () { Assert::Fail (L"a box for a typed edit"); return false; });
                divergence.OnConfirmDiverge();

                Assert::AreEqual (each.isAnswer, divergence.TryAnswerInConsole (each.line, "the echo"));

                lines = TakeLines (rig);
                Assert::AreEqual (each.isAnswer, HasLine (lines, "the echo"));
                Assert::IsTrue   (HasLine (lines, each.isMade ? HistoryDivergence::kpszDiscardedAndChanged : HistoryDivergence::kpszKept));
                Assert::AreEqual (each.isMade, IsByteAt (rig, 0x0310, 0xA5));
                Assert::AreEqual (each.isMade, !rig.shell->GetDebugger().GetHistory().IsBehindLive());
                Assert::IsFalse  (divergence.TryAnswerInConsole ("Y", "the echo"), L"answered once");
            }
        }


        //  The machine moves before the answer, so a yes would change it
        //  somewhere else.
        TEST_METHOD (ATypedEditIsDroppedWhenTheMachineMoves)
        {
            ShellRig             rig;
            HistoryDivergence  & divergence = rig.shell->GetDebugger().GetDivergence();



            StartTypedEdit (rig);
            rig.shell->GetDebugger().GetHistory().RunCommand (ReverseCommand::Seek, ShellRig::kOpenAt / 4);

            Assert::IsTrue  (divergence.TryAnswerInConsole ("Y", "the echo"));
            Assert::IsTrue  (HasLine (TakeLines (rig), HistoryDivergence::kpszMoved));
            Assert::IsFalse (IsByteAt (rig, 0x0310, 0xA5));
            Assert::IsTrue  (rig.shell->GetDebugger().GetHistory().IsBehindLive());
        }


        //  A yes for a pane's edit isn't one for the typed edit before it.
        TEST_METHOD (APanesEditReplacesATypedOne)
        {
            ShellRig             rig;
            HistoryDivergence  & divergence = rig.shell->GetDebugger().GetDivergence();



            StartTypedEdit (rig);
            divergence.SetQuestion ([] () { return true; });

            rig.shell->GetDebugger().RunDebuggerAction (MemoryActions::GetEnterByte (0x0311, (Byte) 0x5A, CommandMode::AppleWin));
            rig.Dispatch (IDM_DEBUG_ACTION, std::string());
            Assert::IsTrue  (HasLine (TakeLines (rig), HistoryDivergence::kpszNotMade));

            divergence.OnConfirmDiverge();
            rig.Dispatch (IDM_DEBUG_DIVERGE, std::string());

            Assert::IsTrue  (IsByteAt (rig, 0x0311, 0x5A));
            Assert::IsFalse (IsByteAt (rig, 0x0310, 0xA5));
        }


        //  The reply to a reset made in the past has a line about the history it
        //  ends, and the history ends there.
        TEST_METHOD (AResetInThePastRepliesThatHistoryIsDiscarded)
        {
            ShellRig        rig;
            ShellHistory  & history = rig.shell->GetDebugger().GetHistory();
            Reply           reply;



            rig.shell->GetDebugger().ServiceDebugger();

            reply = rig.debugger->GetSession().ExecuteLine ("RESET", CommandMode::AppleWin);
            rig.debugger->GetSession().FormatReply (reply);
            Assert::AreEqual<size_t> (1, reply.text.size(), L"live");

            history.RunCommand (ReverseCommand::Seek, ShellRig::kOpenAt / 2);
            Assert::IsTrue   (history.IsBehindLive());

            reply = rig.debugger->GetSession().ExecuteLine ("RESET", CommandMode::AppleWin);
            rig.debugger->GetSession().FormatReply (reply);
            Assert::AreEqual<size_t> (2, reply.text.size());
            Assert::AreEqual (std::string ("The Wayback Machine discarded its history after this point."), reply.text[1]);
            Assert::IsFalse  (history.IsBehindLive());
        }


        //  Closing the debugger drops the rebuild under way: it never runs,
        //  and no result is left behind for a debugger opened later.
        TEST_METHOD (ClosingTheDebuggerDropsTheRebuild)
        {
            ShellRig                rig;
            CallStackRebuildResult  result;
            bool                    isLeft = false;



            rig.shell->GetDebugger().ServiceDebugger();

            Assert::AreEqual ((size_t) 1, rig.queue.GetPendingCount(), L"a rebuild was requested");

            rig.shell->GetDebugger().CloseDebugger();
            rig.debugger = nullptr;

            Assert::IsFalse (rig.shell->GetDebugger().IsDebuggerOpen(), L"the debugger is gone");

            rig.queue.WaitAll();

            isLeft = rig.shell->GetDebugger().GetHistory().GetCallReplayer().TryTakeResult (result);

            Assert::IsFalse (isLeft, L"the rebuild was dropped, not run");
        }


        //  While the window shows a stopped machine whose call record is being
        //  rebuilt, its view is built again a frame apart, so the rebuilt
        //  record shows when it comes in; once it is in, a stopped machine
        //  builds no more.
        TEST_METHOD (TheViewIsBuiltAgainWhileTheRecordIsRebuilt)
        {
            ShellRig  rig;
            uint64_t  nowMs  = 1000000;
            uint64_t  before = 0;



            //  The shell's clock is moved on a few build intervals between
            //  passes rather than slept through.
            rig.shell->GetDebugger().GetView().SetClock ([&nowMs] () { return nowMs; });
            rig.shell->GetDebugger().GetView().SetWindowShown (true);

            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsTrue (rig.debugger->GetCallHistory().IsRebuilding(), L"the rebuild is under way");
            Assert::IsTrue (rig.TryTakeView (kViewWaitMs),                L"the window's first view");

            nowMs += kBuildPassingMs;
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsTrue (rig.TryTakeView (kViewWaitMs), L"built again while the rebuild runs");

            rig.queue.WaitAll();
            nowMs += kBuildPassingMs;
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::IsFalse (rig.debugger->GetCallHistory().IsRebuilding(), L"the rebuild was taken in");
            Assert::IsTrue  (rig.TryTakeView (kViewWaitMs),                L"and built again with it");

            //  The shell's count of views sent to be built, read at once
            //  rather than after waiting out a timeout.
            before = rig.shell->GetDebugger().GetView().GetBuildsSubmitted();
            nowMs += kBuildPassingMs;
            rig.shell->GetDebugger().ServiceDebugger();

            Assert::AreEqual (before, rig.shell->GetDebugger().GetView().GetBuildsSubmitted(), L"then a stopped machine doesn't build again");

            rig.shell->GetDebugger().GetView().SetWindowShown (false);
        }


        //  A record begun partway through a run is never taken, so the stack
        //  page is not watched for it until a power cycle makes it whole.
        TEST_METHOD (ARecordBegunPartwayWatchesNothingUntilAPowerCycle)
        {
            static constexpr uint32_t  kRunCycles = 1000;

            TestMachine        machine    ("Apple2e", TestMachine::Slots::Empty);
            ReverseController  controller (machine);
            LiveCallRecord     record     (machine);
            ReverseSettings    settings;
            HRESULT            hr         = S_OK;



            machine.GetRunner().RunCycles (kRunCycles);

            hr = controller.Start (settings);
            AssertSucceeded (hr, L"history starts");

            record.Start (controller);

            Assert::IsFalse (record.IsWhole(),                             L"the record is not whole");
            Assert::IsTrue  (machine.GetMemoryBus().GetWatchSink() == nullptr, L"and the bus is not watched");

            machine.PowerCycle();
            record.OnReset (true);

            Assert::IsTrue (record.IsWhole(),                                                  L"a power cycle makes it whole");
            Assert::IsTrue (machine.GetMemoryBus().GetWatchSink() == (IWatchSink *) &record,   L"and the bus is watched");

            record.Stop();
        }
    };
}
