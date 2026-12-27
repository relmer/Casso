#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceHandlersTests
//
//  HISTORY over the mock target: switching the trace, the window a command
//  reports, and HISTORY SAVE through the mock file system.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (TraceHandlersTests)
    {
    public:

        using Rig = HandlerRig<TraceHandlers>;

        TestCpu  cpu;

        //  count NOPs at $0300 on, each one cycle after the last.
        void Fill (Rig & rig, size_t count)
        {
            TraceRecord  record;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            for (size_t i = 0; i < count; i++)
            {
                record        = TraceRecord();
                record.cycles = i * 3;
                record.pc     = (Word) (0x0300 + i);
                record.opcode = 0xEA;
                rig.target.trace.push_back (record);
            }
        }

        //  An instruction with a two-byte operand, and the stack pointer
        //  before it.
        void Add (Rig & rig, Word pc, Byte opcode, Word operand, Byte sp)
        {
            TraceRecord  record;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            record.cycles = rig.target.trace.size() * 6;
            record.pc     = pc;
            record.opcode = opcode;
            record.op1    = (Byte) (operand & 0xFF);
            record.op2    = (Byte) (operand >> 8);
            record.sp     = sp;
            rig.target.trace.push_back (record);
        }


        //  An IRQ ahead of the instruction at pc.
        void AddInterrupt (Rig & rig, Word pc, Byte sp)
        {
            Add (rig, pc, 0, 0, sp);
            rig.target.trace.back().dispatch = TraceInterrupt::Irq;
        }


        //  A routine at $0400 that calls one at $0500, called from $0300.
        void FillCalls (Rig & rig)
        {
            Add (rig, 0x0300, 0x20, 0x0400, 0xF0);    // JSR $0400
            Add (rig, 0x0400, 0x20, 0x0500, 0xEE);    // JSR $0500
            Add (rig, 0x0500, 0xEA, 0,      0xEC);
            Add (rig, 0x0501, 0x60, 0,      0xEC);    // RTS
            Add (rig, 0x0403, 0x60, 0,      0xEE);    // RTS
            Add (rig, 0x0303, 0x4C, 0x0306, 0xF0);    // JMP $0306
            Add (rig, 0x0306, 0xEA, 0,      0xF0);
        }


        //  The address of each line saved, after the cycle column's width.
        static std::string GetSavedPcs (Rig & rig, std::optional<size_t> column = std::nullopt)
        {
            std::istringstream  lines (rig.files.PeekContent (L"C:\\Work\\trace.txt"));
            std::string         line;
            std::string         pcs;
            size_t              at    = 0;



            while (std::getline (lines, line))
            {
                at   = column.has_value() ? *column : line.find_first_not_of (' ', line.find (' ', line.find_first_not_of (' ')));
                pcs += (pcs.empty() ? "" : " ") + line.substr (at, 4);
            }

            return pcs;
        }


        static const TraceData & GetData (const Reply & reply)
        {
            const TraceData  * data = std::get_if<TraceData> (&reply.data);



            Assert::IsNotNull (data);
            return *data;
        }



        TEST_METHOD (OnAndOff_SwitchTheTarget)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("Trace on."), rig.RunOk ("HISTORY ON").text.at (0));
            Assert::IsTrue   (rig.target.traceOn);

            Fill (rig, 3);
            Assert::AreEqual (std::string ("Trace off, 3 entries retained."), rig.RunOk ("HISTORY OFF").text.at (0));
            Assert::IsFalse  (rig.target.traceOn);
        }



        //  "Trace off" alone would be wrong: every instruction is in history
        //  with the trace on or off.
        TEST_METHOD (WithTheWaybackMachineRecording_TheReplyIsAboutIt)
        {
            Rig  rig;



            rig.target.traceHistory = true;
            Fill (rig, 3);

            Assert::AreEqual (std::string ("The Wayback Machine has 3 instructions."),            rig.RunOk ("HISTORY").text.at (0));
            Assert::AreEqual (std::string ("Trace off. The Wayback Machine is still recording."), rig.RunOk ("HISTORY OFF").text.at (0));
        }



        TEST_METHOD (OneEntry_IsSingular)
        {
            Rig  rig;



            rig.RunOk ("HISTORY ON");
            Fill (rig, 1);
            Assert::AreEqual (std::string ("Saved 1 trace entry to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt").text.at (0));
            Assert::AreEqual (std::string ("Trace off, 1 entry retained."),      rig.RunOk ("HISTORY OFF").text.at (0));
        }


        //  Each entry's cycle is three times its place in the trace, so a cycle
        //  between two entries starts at the later one.
        TEST_METHOD (Window_NewestByDefault_FromACycleWhenGiven)
        {
            Rig      rig;
            Reply    reply;



            Fill (rig, 50);

            reply = rig.RunOk ("HISTORY");
            Assert::AreEqual ((uint64_t) 50,                          GetData (reply).total);
            Assert::AreEqual ((size_t) TraceHandlers::kDefaultCount,  GetData (reply).entries.size());
            Assert::AreEqual ((uint64_t) 90,                          GetData (reply).entries.front().cycles);
            Assert::AreEqual ((uint64_t) 147,                         GetData (reply).entries.back().cycles);
            Assert::AreEqual (std::string ("NOP"),                    GetData (reply).entries.back().instruction);

            reply = rig.RunOk ("HISTORY 135 10");
            Assert::AreEqual ((size_t) 5,    GetData (reply).entries.size(), L"cut at the newest entry");
            Assert::AreEqual ((uint64_t) 135, GetData (reply).entries.front().cycles);

            reply = rig.RunOk ("HISTORY 134 1");
            Assert::AreEqual ((uint64_t) 135, GetData (reply).entries.front().cycles, L"the first entry at or after the cycle");

            reply = rig.RunOk ("HISTORY 0 1");
            Assert::AreEqual ((uint64_t) 0,   GetData (reply).entries.front().cycles, L"the oldest");

            reply = rig.RunOk ("HISTORY 148");
            Assert::AreEqual ((size_t) 0,    GetData (reply).entries.size(), L"nothing past the newest");
        }



        TEST_METHOD (Save_WritesEveryEntry)
        {
            Rig                       rig;
            std::string               saved;
            size_t                    lines = 0;



            Fill (rig, 25);

            Assert::AreEqual (std::string ("Saved 25 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt").text.at (0));

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            lines = (size_t) std::count (saved.begin(), saved.end(), '\n');

            Assert::AreEqual ((size_t) 25, lines, L"every entry, not the default window");
            Assert::IsTrue   (saved.starts_with ("           0  0300"));
        }



        //  Each entry's cycle is three times its place in the trace, so the
        //  span 30:60 is the ten entries from cycle 30 to cycle 57.
        TEST_METHOD (Save_WritesASpanOfCycles)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 50);

            Assert::AreEqual (std::string ("Saved 10 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt 30:60").text.at (0));
            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue (saved.starts_with ("          30  030A"), L"from the first entry at or after the start");

            Assert::AreEqual (std::string ("Saved 40 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt 30:").text.at (0), L"to now");
            Assert::AreEqual (std::string ("Saved 10 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt :30").text.at (0), L"from history's start");
        }



        //  A window or a span from before the first entry reports
        //  the cycle history starts at.
        TEST_METHOD (ACycleBeforeTheStartReportsWhereHistoryStarts)
        {
            Rig                       rig;
            Reply                     reply;
            std::vector<std::string>  lines;



            Fill (rig, 50);
            rig.target.trace.erase (rig.target.trace.begin(), rig.target.trace.begin() + 10);

            reply = rig.RunOk ("HISTORY 5 2");
            Assert::AreEqual ((uint64_t) 30, GetData (reply).historyStart.value_or (0));
            Assert::AreEqual ((uint64_t) 30, GetData (reply).entries.front().cycles);

            reply = rig.RunOk ("HISTORY 30 2");
            Assert::IsFalse  (GetData (reply).historyStart.has_value(), L"not before the start");

            lines = rig.RunOk ("HISTORY SAVE trace.txt 5:60").text;
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("History starts at cycle 30."), lines[1]);
        }



        //  With no span, the window in memory, the newest entries.
        TEST_METHOD (Save_WithNoSpanWritesTheWindow)
        {
            Rig  rig;



            Fill (rig, 50);
            rig.target.traceWindow = 20;

            Assert::AreEqual (std::string ("Saved the newest 20 of 50 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt").text.at (0));
        }



        //  SAVE reads entries rebuilt before the read returns, never ones
        //  being rebuilt.
        TEST_METHOD (Save_RebuildsItsEntries)
        {
            Rig  rig;



            Fill (rig, 5);
            rig.RunOk ("HISTORY SAVE trace.txt");

            Assert::AreEqual (1, rig.target.traceNowReads);
        }



        //  A span longer than a chunk is saved whole, a chunk at a time.
        TEST_METHOD (Save_ASpanLongerThanAChunkIsSavedWhole)
        {
            Rig     rig;
            size_t  total = TraceHandlers::kSaveChunk * 2 + 5;



            rig.target.syntheticTrace = total;

            Assert::AreEqual (std::format ("Saved {} trace entries to C:\\Work\\trace.txt.", total), rig.RunOk ("HISTORY SAVE trace.txt 0:").text.at (0));
            Assert::AreEqual (total, CountLines (rig.files.PeekContent (L"C:\\Work\\trace.txt")));
            Assert::AreEqual (3, rig.target.traceNowReads, L"one read a chunk");
        }



        TEST_METHOD (Save_LastIsFromTheRunStart)
        {
            Rig        rig;
            StopEvent  stop;



            Fill (rig, 50);

            rig.target.cycleCount = 60;
            stop.reason           = StopReason::Pause;
            rig.session.OnUserResumed();

            rig.target.cycleCount = 147;
            rig.target.Stop (stop);

            Assert::AreEqual (std::string ("Saved 30 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt LAST").text.at (0));
        }



        //  count entries on, cycle three times the place; the entry at a
        //  place that is a multiple of length is at $0300, the others after it.
        void FillLoop (Rig & rig, size_t count, size_t length)
        {
            TraceRecord  record;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            for (size_t i = 0; i < count; i++)
            {
                record        = TraceRecord();
                record.cycles = i * 3;
                record.pc     = (Word) (0x0300 + (i % length));
                record.opcode = 0xEA;
                rig.target.trace.push_back (record);
            }
        }

        static size_t CountLines (const std::string & text)
        {
            return (size_t) std::count (text.begin(), text.end(), '\n');
        }

        //  The machine stopped at the breakpoint, as a run to it ends.
        void StopAt (Rig & rig, int id, Word pc = 0x0300)
        {
            StopEvent  stop;



            rig.session.ShouldStopBefore (pc);
            stop.reason       = StopReason::Breakpoint;
            stop.breakpointId = id;
            rig.target.Stop (stop);
        }



        //  The loop is four instructions at $0300, so its hits are at the
        //  places 0, 4, 8 and 12 of sixteen. Stopped at the breakpoint, the
        //  newest hit has not run, so the span is from the one before to now.
        TEST_METHOD (Save_HitsIsBetweenTheLastTwoHitsOfTheBreakpointThatStopped)
        {
            Rig          rig;
            int          id    = 0;
            std::string  saved;



            FillLoop (rig, 16, 4);
            id = rig.session.GetBreakpoints().AddAddress (0x0300, 0x0300);
            StopAt (rig, id);

            Assert::AreEqual (std::string ("Saved 4 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt HITS").text.at (0));
            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue (saved.starts_with ("          36  0300"), L"the previous hit, at place 12");
        }



        //  Not stopped at it, the newest hit ran, so the span ends before it.
        TEST_METHOD (Save_HitsOfANumberedBreakpointEndsBeforeItsNewestHit)
        {
            Rig          rig;
            int          id    = 0;
            std::string  saved;



            FillLoop (rig, 14, 4);
            id = rig.session.GetBreakpoints().AddAddress (0x0300, 0x0300);

            Assert::AreEqual (std::string ("Saved 4 trace entries to C:\\Work\\trace.txt."),
                              rig.RunOk (std::format ("HISTORY SAVE trace.txt HITS {}", id)).text.at (0));
            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue   (saved.starts_with ("          24  0300"), L"the one before the newest, at place 8");
            Assert::AreEqual ((size_t) 4, CountLines (saved));
        }



        TEST_METHOD (Save_HitsNeedsABreakpointWithTwoHits)
        {
            Rig  rig;
            int  id = 0;



            FillLoop (rig, 3, 4);
            id = rig.session.GetBreakpoints().AddAddress (0x0300, 0x0300);

            rig.RunFails ("HISTORY SAVE trace.txt HITS",  "no breakpoint");
            rig.RunFails ("HISTORY SAVE trace.txt HITS 99", "no such breakpoint");
            rig.RunFails (std::format ("HISTORY SAVE trace.txt HITS {}", id), "too few hits");

            id = rig.session.GetBreakpoints().AddAddress (0x0500, 0x0500);
            StopAt (rig, id, 0x0500);
            rig.RunFails ("HISTORY SAVE trace.txt HITS", "too few hits");
        }



        TEST_METHOD (Save_FramesIsTheNewestFrames)
        {
            Rig                     rig;
            TraceRecord             record;
            std::string             saved;
            constexpr uint64_t      kFrame = 17030;



            cpu.InitForTest();
            rig.target.instructionSet = cpu.GetInstructionSet();

            for (uint64_t i = 0; i < 6; i++)
            {
                record        = TraceRecord();
                record.cycles = i * kFrame;
                record.pc     = (Word) (0x0300 + i);
                record.opcode = 0xEA;
                rig.target.trace.push_back (record);
            }

            Assert::AreEqual (std::string ("Saved 3 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt FRAMES 2").text.at (0),
                              L"the newest is at 5 frames, so two frames back is the entry at 3");
            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue (saved.starts_with ("       51090  0303"));

            Assert::AreEqual (std::string ("Saved 6 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt FRAMES 50").text.at (0), L"more frames than the trace has");
        }



        TEST_METHOD (Save_CountIsTheNewestInstructions)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 50);

            Assert::AreEqual (std::string ("Saved 7 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt COUNT 7").text.at (0));
            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue (saved.starts_with ("         129  032B"));

            Assert::AreEqual (std::string ("Saved 50 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt COUNT 500").text.at (0));
        }



        //  Each entry's cycle is three times its place, so the marks at 30
        //  and 60 are the ten entries from the place 10.
        TEST_METHOD (Save_MarksIsBetweenTheMarks)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 50);

            rig.RunFails ("HISTORY SAVE trace.txt MARKS", "no marks");

            Assert::AreEqual (std::string ("Trace start mark set at cycle 30."), rig.RunOk ("HISTORY MARK START 30").text.at (0));
            Assert::AreEqual (std::string ("Trace end mark set at cycle 60."),   rig.RunOk ("HISTORY MARK END 60").text.at (0));

            Assert::AreEqual (std::string ("Saved 10 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt MARKS").text.at (0));
            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue (saved.starts_with ("          30  030A"));

            rig.RunOk ("HISTORY MARK END 3000");
            Assert::AreEqual (std::string ("Saved 40 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt MARKS").text.at (0));

            Assert::AreEqual (std::string ("Trace marks cleared."), rig.RunOk ("HISTORY MARK CLEAR").text.at (0));
            rig.RunFails ("HISTORY SAVE trace.txt MARKS", "no marks");
        }



        TEST_METHOD (TheStopReachesThePanesCopy)
        {
            Rig                rig;
            DebugSession       copy { rig.target, rig.sink, RunState::Paused };
            DebugSessionView   view;



            rig.session.TakeView (view);
            view.lastStopReason     = StopReason::Breakpoint;
            view.lastStopBreakpoint = 1;
            view.lastStopText       = "Breakpoint #1 at $228F";
            copy.InstallView (view);

            Assert::AreEqual ((int) StopReason::Breakpoint, (int) copy.GetLastStopReason());
            Assert::AreEqual (1, copy.GetLastStopBreakpoint().value_or (0));
            Assert::AreEqual (std::string ("Breakpoint #1 at $228F"), copy.GetLastStopText());
        }



        TEST_METHOD (TheMarksReachThePanesCopy)
        {
            Rig                rig;
            DebugSession       copy { rig.target, rig.sink, RunState::Paused };
            DebugSessionView   view;



            rig.RunOk ("HISTORY MARK START 30");
            rig.RunOk ("HISTORY MARK END 60");
            rig.session.TakeView (view);
            copy.InstallView (view);

            Assert::AreEqual ((uint64_t) 30, copy.GetTraceMarks().start.value_or (0));
            Assert::AreEqual ((uint64_t) 60, copy.GetTraceMarks().end.value_or (0));
        }



        TEST_METHOD (Mark_WithNoCycleIsTheNewestEntry)
        {
            Rig  rig;



            rig.RunFails ("HISTORY MARK START", "no trace");

            Fill (rig, 50);

            Assert::AreEqual (std::string ("Trace start mark set at cycle 147."), rig.RunOk ("HISTORY MARK START").text.at (0));
            Assert::AreEqual (std::string ("Trace end mark set at cycle 300."),   rig.RunOk ("HISTORY MARK END 300").text.at (0));
        }



        TEST_METHOD (Mark_AnEndBeforeTheStartFails)
        {
            Rig  rig;



            Fill (rig, 50);

            rig.RunOk    ("HISTORY MARK START 60");
            rig.RunFails ("HISTORY MARK END 60", "marks out of order");
            rig.RunFails ("HISTORY MARK END 30", "marks out of order");
            rig.RunOk    ("HISTORY MARK END 90");
            rig.RunFails ("HISTORY MARK START 90", "marks out of order");
            Assert::AreEqual (std::string ("Trace start mark set at cycle 30."), rig.RunOk ("HISTORY MARK START 30").text.at (0));
        }



        TEST_METHOD (Save_CyclesOffLeavesOutTheCycleColumn)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 5);
            rig.RunOk ("HISTORY SAVE trace.txt CYCLES OFF");

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue   (saved.starts_with ("0300  "));
            Assert::AreEqual ((size_t) 5, CountLines (saved));
        }



        TEST_METHOD (Save_ColumnsWritesTheChosenOnes)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 5);
            rig.RunOk ("HISTORY SAVE trace.txt COLUMNS PC,A CYCLES OFF");

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue   (saved.starts_with ("0300  A="));
            Assert::AreEqual ((size_t) 9, saved.find_first_of ("\r\n") - 1, L"0300, two blanks and A=nn");
            Assert::AreEqual ((size_t) 5, CountLines (saved));
        }



        TEST_METHOD (Save_CyclesFrom0CountsFromTheFirstLineSaved)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 50);
            rig.RunOk ("HISTORY SAVE trace.txt COUNT 3 CYCLES FROM0");

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::IsTrue (saved.starts_with ("           0  032F"), L"the first line is at cycle 0");
            Assert::IsTrue (saved.find ("           6  0331") != std::string::npos, L"the third is six cycles on");
        }



        TEST_METHOD (Save_IfKeepsOnlyTheInstructionsWhereItIsMet)
        {
            Rig          rig;
            std::string  saved;



            Fill (rig, 10);

            for (size_t i = 0; i < rig.target.trace.size(); i++)
            {
                rig.target.trace[i].x = (Byte) i;
            }

            rig.RunOk ("HISTORY SAVE trace.txt IF X == 7");

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::AreEqual ((size_t) 1, CountLines (saved));
            Assert::IsTrue   (saved.find ("0307") != std::string::npos, L"the instruction with X at 7");
        }



        TEST_METHOD (Save_CollapseWritesALoopOnceWithItsCount)
        {
            Rig          rig;
            std::string  saved;



            FillLoop (rig, 12, 3);
            rig.RunOk ("HISTORY SAVE trace.txt COLLAPSE");

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::AreEqual ((size_t) 4, CountLines (saved));
            Assert::IsTrue   (saved.find ("; the 3 instructions above ran 3 more times") != std::string::npos);
        }



        TEST_METHOD (Save_CollapseLeavesAStraightRunAlone)
        {
            Rig          rig;



            Fill (rig, 6);
            rig.RunOk ("HISTORY SAVE trace.txt COLLAPSE");

            Assert::AreEqual ((size_t) 6, CountLines (rig.files.PeekContent (L"C:\\Work\\trace.txt")));
        }



        //  A loop that runs on past a chunk's end is written once.
        TEST_METHOD (Save_CollapseJoinsALoopAcrossChunks)
        {
            Rig          rig;
            std::string  saved;



            FillLoop (rig, TraceHandlers::kSaveChunk + 32, 3);
            rig.RunOk ("HISTORY SAVE trace.txt COLLAPSE");

            saved = rig.files.PeekContent (L"C:\\Work\\trace.txt");
            Assert::AreEqual ((size_t) 4, CountLines (saved));
            Assert::IsTrue   (saved.find (std::format ("; the 3 instructions above ran {} more times", (TraceHandlers::kSaveChunk + 32) / 3 - 1)) != std::string::npos);
        }



        //  The caller's lines are saved, the JSR's included, and the routine's
        //  aren't.
        TEST_METHOD (Save_SkipCallsLeavesOutEveryRoutine)
        {
            Rig  rig;



            FillCalls (rig);
            rig.RunOk ("HISTORY SAVE trace.txt SKIP CALLS");

            Assert::AreEqual (std::string ("0300 0303 0306"), GetSavedPcs (rig));
        }



        //  A routine that isn't in the list is saved, and a routine it calls
        //  that is in the list isn't.
        TEST_METHOD (Save_SkipLeavesOutTheRoutinesInTheList)
        {
            Rig  rig;



            FillCalls (rig);
            rig.RunOk ("HISTORY SAVE trace.txt SKIP $0500");
            Assert::AreEqual (std::string ("0300 0400 0403 0303 0306"), GetSavedPcs (rig));

            rig.RunOk ("HISTORY SAVE trace.txt SKIP $0600,$04F0.$050F");
            Assert::AreEqual (std::string ("0300 0400 0403 0303 0306"), GetSavedPcs (rig), L"a range");

            rig.RunOk ("HISTORY SAVE trace.txt SKIP $0600");
            Assert::AreEqual (std::string ("0300 0400 0500 0501 0403 0303 0306"), GetSavedPcs (rig), L"a routine that isn't called");
        }



        //  The routine takes its return address off the stack, so its RTS is to
        //  its caller's caller.
        TEST_METHOD (Save_SkipEndsWhereARoutineDropsItsReturnAddress)
        {
            Rig  rig;



            Add (rig, 0x0300, 0x20, 0x0400, 0xF0);    // JSR $0400
            Add (rig, 0x0400, 0x20, 0x0500, 0xEE);    // JSR $0500
            Add (rig, 0x0500, 0x68, 0,      0xEC);    // PLA
            Add (rig, 0x0501, 0x68, 0,      0xED);    // PLA
            Add (rig, 0x0502, 0x60, 0,      0xEE);    // RTS
            Add (rig, 0x0303, 0xEA, 0,      0xF0);

            rig.RunOk ("HISTORY SAVE trace.txt SKIP $0500");
            Assert::AreEqual (std::string ("0300 0400 0303"), GetSavedPcs (rig));
        }



        //  The routine jumps out after it takes its return address off the
        //  stack, or sets the stack pointer.
        TEST_METHOD (Save_SkipEndsWhereARoutineJumpsOut)
        {
            Rig  rig;



            Add (rig, 0x0300, 0x20, 0x0400, 0xF0);    // JSR $0400
            Add (rig, 0x0400, 0x68, 0,      0xEE);    // PLA
            Add (rig, 0x0401, 0x68, 0,      0xEF);    // PLA
            Add (rig, 0x0402, 0x4C, 0x0310, 0xF0);    // JMP $0310
            Add (rig, 0x0310, 0x20, 0x0500, 0xF0);    // JSR $0500
            Add (rig, 0x0500, 0x9A, 0,      0xEE);    // TXS
            Add (rig, 0x0501, 0xEA, 0,      0xFF);

            rig.RunOk ("HISTORY SAVE trace.txt SKIP CALLS");
            Assert::AreEqual (std::string ("0300 0310 0501"), GetSavedPcs (rig));
        }



        //  A routine with data after its JSR returns past the data.
        TEST_METHOD (Save_SkipEndsAtAReturnPastInlineData)
        {
            Rig  rig;



            Add (rig, 0x0300, 0x20, 0xBF00, 0xF0);    // JSR $BF00
            Add (rig, 0xBF00, 0x60, 0,      0xEE);    // RTS
            Add (rig, 0x0306, 0xEA, 0,      0xF0);

            rig.RunOk ("HISTORY SAVE trace.txt SKIP CALLS");
            Assert::AreEqual (std::string ("0300 0306"), GetSavedPcs (rig));
        }



        //  An interrupt's handler is left out with the routine it came in, and
        //  the routine is left out after it. One that comes outside a skipped
        //  routine is saved.
        TEST_METHOD (Save_SkipGoesOnAfterAnInterrupt)
        {
            Rig  rig;



            Add (rig, 0x0300, 0x20, 0x0400, 0xF0);    // JSR $0400
            Add (rig, 0x0400, 0xEA, 0,      0xEE);
            AddInterrupt (rig, 0x0401, 0xEE);
            Add (rig, 0x0800, 0x40, 0,      0xEB);    // RTI
            Add (rig, 0x0401, 0x60, 0,      0xEE);    // RTS
            AddInterrupt (rig, 0x0303, 0xF0);
            Add (rig, 0x0800, 0x40, 0,      0xED);    // RTI
            Add (rig, 0x0303, 0xEA, 0,      0xF0);

            rig.RunOk ("HISTORY SAVE trace.txt SKIP CALLS");
            Assert::AreEqual (std::string ("0300 0303 0800 0303"), GetSavedPcs (rig));
        }



        //  A routine that runs on past a chunk's end is skipped up to its
        //  return.
        TEST_METHOD (Save_SkipGoesOnAcrossChunks)
        {
            Rig          rig;
            TraceRecord  record;



            Add (rig, 0x0300, 0x20, 0x0400, 0xF0);    // JSR $0400
            Add (rig, 0x0400, 0xEA, 0,      0xEE);
            record = rig.target.trace.back();
            rig.target.trace.insert (rig.target.trace.end(), TraceHandlers::kSaveChunk + 5, record);
            Add (rig, 0x0401, 0x60, 0,      0xEE);    // RTS
            Add (rig, 0x0303, 0xEA, 0,      0xF0);

            rig.RunOk ("HISTORY SAVE trace.txt SKIP CALLS");

            Assert::AreEqual (std::string ("0300 0303"), GetSavedPcs (rig));
        }



        TEST_METHOD (Save_SkipGoesWithTheOtherOptions)
        {
            Rig  rig;



            FillCalls (rig);
            rig.RunOk ("HISTORY SAVE trace.txt SKIP CALLS COLUMNS PC IF PC > $0300");
            Assert::AreEqual (std::string ("0303 0306"), GetSavedPcs (rig, 0));

            rig.RunFails ("HISTORY SAVE trace.txt SKIP $0500,", "invalid arguments");
        }



        TEST_METHOD (Save_EmptyTraceOrNoFiles_Fails)
        {
            Rig  rig;



            rig.RunFails ("HISTORY SAVE trace.txt", "no trace");

            Fill (rig, 1);
            rig.session.GetHostFiles().SetFileSystem (nullptr);
            rig.RunFails ("HISTORY SAVE trace.txt", "no file access");
        }



        TEST_METHOD (MachineSwitch_ClearsTheTargetTrace)
        {
            Rig  rig;



            Fill (rig, 4);
            rig.session.OnMachineChanged ("Apple ][+");

            Assert::AreEqual (1,          rig.target.traceClears);
            Assert::AreEqual ((size_t) 0, rig.target.GetTraceSize());
        }
    };
}
