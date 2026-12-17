#include "Pch.h"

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



        TEST_METHOD (Save_ASpanPastTheLimitFails)
        {
            Rig  rig;



            rig.target.syntheticTrace = TraceHandlers::kMaxSpan + 1;

            rig.RunFails ("HISTORY SAVE trace.txt 0:", "span too long");
            Assert::AreEqual (0, rig.target.traceNowReads, L"nothing rebuilt for a span that fails");
        }



        TEST_METHOD (Save_LastIsFromTheLastStop)
        {
            Rig        rig;
            StopEvent  stop;



            Fill (rig, 50);

            rig.target.cycleCount = 60;
            stop.reason           = StopReason::Pause;
            rig.target.Stop (stop);

            rig.target.cycleCount = 147;
            rig.target.Stop (stop);

            Assert::AreEqual (std::string ("Saved 30 trace entries to C:\\Work\\trace.txt."), rig.RunOk ("HISTORY SAVE trace.txt LAST").text.at (0));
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
