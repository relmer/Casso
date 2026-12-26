#include "Pch.h"

#include "Debugger/DebugSession.h"
#include "Debugger/TraceFinder.h"
#include "Debugger/TraceRowMap.h"
#include "HandlerTestRig.h"
#include "TestHelpers.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceRowMapTests
//
//  The trace pane's rows without the skipped routines, on the mock target.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (TraceRowMapTests)
    {
    public:

        static constexpr size_t  kCallEntries = 4;

        MockDebugTarget            target;
        RecordingNotificationSink  sink;
        TraceRowMap                map;
        TestCpu                    cpu;


        void  Add (Word pc, Byte opcode, Word operand, Byte sp)
        {
            TraceRecord  record;



            record.cycles = target.trace.size() * 6;
            record.pc     = pc;
            record.opcode = opcode;
            record.op1    = (Byte) (operand & 0xFF);
            record.op2    = (Byte) (operand >> 8);
            record.sp     = sp;
            target.trace.push_back (record);
        }


        //  A loop at $0300 that calls the routine at $0400, count times.
        void  AddCalls (size_t count)
        {
            for (size_t i = 0; i < count; i++)
            {
                Add (0x0300, 0x20, 0x0400, 0xF0);    // JSR $0400
                Add (0x0400, 0xEA, 0,      0xEE);
                Add (0x0401, 0x60, 0,      0xEE);    // RTS
                Add (0x0303, 0x4C, 0x0300, 0xF0);    // JMP $0300
            }
        }


        void  SkipCalls()
        {
            TraceSkip  skip;



            skip.areCallsSkipped = true;
            map.SetSkip (skip);
        }


        void  Finish()
        {
            for (int i = 0; i < 100 && !map.IsComplete(); i++)
            {
                (void) map.Update (target, true);
            }

            Assert::IsTrue (map.IsComplete());
        }


        TEST_METHOD (TheRowsAreTheEntriesOutsideTheRoutine)
        {
            TraceRowMap::Window  window;



            AddCalls (3);
            Assert::IsFalse (map.IsOn());

            SkipCalls();
            Assert::IsTrue (map.IsOn());

            window = map.Read (target, true, std::nullopt, 4);

            Assert::AreEqual ((size_t) 6, window.total);
            Assert::AreEqual ((size_t) 2, window.first, L"the newest rows");
            Assert::AreEqual ((size_t) 4, window.entries.size());
            Assert::AreEqual ((Word) 0x0300, window.entries[0].pc);
            Assert::AreEqual ((Word) 0x0303, window.entries[1].pc);
            Assert::AreEqual (target.trace.back().cycles, window.entries.back().cycles);

            window = map.Read (target, true, 1, 2);
            Assert::AreEqual ((size_t) 1, window.first);
            Assert::AreEqual ((Word) 0x0303, window.entries[0].pc);
            Assert::AreEqual ((uint64_t) 18, window.entries[0].cycles);
        }



        //  A trace of more than one chunk has the newest rows until the map is
        //  complete.
        TEST_METHOD (ALongTraceIsFilteredInParts)
        {
            static constexpr size_t  kCalls = TraceRowMap::kBuildChunk * 2 / kCallEntries + 1;
            TraceRowMap::Window      window;



            AddCalls  (kCalls);
            SkipCalls();

            window = map.Read (target, true, std::nullopt, 4);
            Assert::IsFalse  (map.IsComplete());
            Assert::AreEqual (TraceRowMap::kTailEntries / 2, window.total, L"the newest entries, filtered");
            Assert::AreEqual (target.trace.back().cycles, window.entries.back().cycles);

            Assert::IsFalse (map.Update (target, true));
            Assert::IsTrue  (map.Update (target, true),  L"complete");
            Assert::IsFalse (map.Update (target, true), L"and no change after it");

            Assert::AreEqual (kCalls * 2, map.Read (target, true, std::nullopt, 4).total);
        }



        //  A step adds its entry, and one into a routine doesn't.
        TEST_METHOD (AStepAddsToTheMap)
        {
            uint64_t  revision = 0;



            AddCalls  (2);
            SkipCalls();
            Finish    ();
            revision = map.GetRevision();

            Add (0x0300, 0x20, 0x0400, 0xF0);
            Assert::AreEqual ((size_t) 5, map.Read (target, true, std::nullopt, 10).total);

            Add (0x0400, 0xEA, 0, 0xEE);
            Assert::AreEqual ((size_t) 5, map.Read (target, true, std::nullopt, 10).total);
            Assert::AreEqual (revision, map.GetRevision(), L"the rows before it stay where they are");
        }



        TEST_METHOD (AStepBackStartsTheMapAgain)
        {
            AddCalls  (2);
            SkipCalls();
            Finish    ();

            target.trace.resize (5);
            Assert::AreEqual ((size_t) 3, map.Read (target, true, std::nullopt, 10).total);
        }



        //  Only the entries in memory are filtered.
        TEST_METHOD (OnlyTheEntriesInMemoryHaveRows)
        {
            AddCalls (4);
            target.traceWindow = 2 * kCallEntries;
            SkipCalls();

            Assert::AreEqual ((size_t) 4, map.Read (target, true, std::nullopt, 10).total);
        }



        TEST_METHOD (WhileTheMachineRunsTheRowsAreTheNewest)
        {
            static constexpr size_t  kCalls = TraceRowMap::kTailEntries;



            AddCalls  (kCalls);
            SkipCalls();

            Assert::AreEqual (TraceRowMap::kTailEntries / 2, map.Read (target, false, 0, 10).total);
            Assert::IsFalse  (map.IsComplete());
        }



        //  Entries history is rebuilding are filtered once they are there.
        TEST_METHOD (EntriesBeingRebuiltAreWaitedFor)
        {
            AddCalls (2);
            target.trace[1].isAvailable  = false;
            target.trace[1].isRebuilding = true;
            SkipCalls();

            Assert::IsFalse (map.Update (target, true));
            Assert::IsFalse (map.Update (target, true));

            target.trace[1].isAvailable  = true;
            target.trace[1].isRebuilding = false;
            Assert::IsTrue   (map.Update (target, true));
            Assert::AreEqual ((size_t) 4, map.GetCount());
        }



        //  A find goes through the rows, so a match inside a skipped routine
        //  isn't one, and the place it returns is a row.
        TEST_METHOD (AFindSearchesTheRows)
        {
            DebugSession      session (target, sink, RunState::Paused);
            TraceFinder       finder;
            TraceFindRequest  request;



            cpu.InitForTest();
            target.instructionSet = cpu.GetInstructionSet();
            AddCalls (3);
            SkipCalls();

            request.id           = 1;
            request.query.needle = L"0303";
            request.first        = 2;
            finder.Start (session, request, map);
            Assert::IsTrue   (finder.GetState().outcome == TraceSearchOutcome::Found);
            Assert::AreEqual ((size_t) 3, finder.GetState().index);
            Assert::AreEqual (target.trace[7].cycles, finder.GetState().cycle);

            request.isForward = false;
            request.first     = 3;
            finder.Start (session, request, map);
            Assert::AreEqual ((size_t) 1, finder.GetState().index, L"back from there");

            request.query.needle = L"0401";
            finder.Start (session, request, map);
            Assert::IsTrue (finder.GetState().outcome == TraceSearchOutcome::NotFound, L"in the routine");
        }



        //  The rows a search has gone through are out of date once the machine
        //  is somewhere else.
        TEST_METHOD (AFindEndsWhenTheRowsChange)
        {
            static constexpr size_t  kCalls = TraceFinder::kRowChunk + 1;
            DebugSession             session (target, sink, RunState::Paused);
            TraceFinder              finder;
            TraceFindRequest         request;



            cpu.InitForTest();
            target.instructionSet = cpu.GetInstructionSet();
            AddCalls  (kCalls);
            SkipCalls();
            Finish    ();

            request.id           = 1;
            request.query.needle = L"nothing";
            finder.Start (session, request, map);
            Assert::IsTrue (finder.GetState().outcome == TraceSearchOutcome::Running);

            target.trace.resize (6);
            (void) map.Update (target, true);
            Assert::IsTrue (finder.Pump (target, true));
            Assert::IsTrue (finder.GetState().outcome == TraceSearchOutcome::Canceled);
        }
    };
}
