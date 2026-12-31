#include "Pch.h"

#include "HResultAssert.h"
#include "TestMachine.h"
#include "Debugger/Reply.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/TraceController.h"
#include "Shell/DebugEventLogs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace TraceHistoryTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceRig
    //
    //  An enhanced //e recording history from its start, with the live trace
    //  ring on, run long enough for history to have many stretches; the
    //  machine counts as stopped, so the trace's history rebuilds at once.
    //  With interrupts, it runs a loop that a Mockingboard timer interrupts
    //  over and over. With a jam it is a //e, whose NMOS CPU runs a loop, jams,
    //  and is reset. Otherwise it boots its ROM.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TraceRig
    {
    public:
        static constexpr uint64_t  kRunCycles  = 3'000'000;
        static constexpr size_t    kRing       = 100'000;
        static constexpr uint64_t  kAfterReset = 20'000;

        enum class Program
        {
            Boot,
            Interrupts,
            Jam,
        };

        TestMachine        machine;
        ReverseController  controller { machine };
        DebugEventLogs     logs       { machine };
        TraceController    trace      { machine };



        explicit TraceRig (Program program = Program::Boot) :
            machine ((program == Program::Jam) ? "Apple2e" : "Apple2eEnhanced")
        {
            HRESULT  hr = S_OK;



            if (program == Program::Interrupts)
            {
                LoadInterruptLoop();
            }

            if (program == Program::Jam)
            {
                LoadJam();
            }

            hr = controller.Start (ReverseSettings());
            AssertSucceeded (hr, L"Start");

            logs.Start (&controller);
            logs.GetTraceHistory().SetIsStopped ([] { return true; });

            trace.SetWindowLength (kRing);
            trace.On();
            machine.GetRunner().RunCycles (kRunCycles);

            if (program == Program::Jam)
            {
                jammedAt = GetNewest (0).cycles;
                Reset();
                machine.GetRunner().RunCycles (kAfterReset);
            }

            hr = controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");
        }



        ~TraceRig()
        {
            trace.SetHistory (nullptr);
            trace.Off();
            logs.Stop();
            controller.Stop();
        }



        //  A loop, and then the JAM opcode, long before the run ends.
        void LoadJam()
        {
            static constexpr Word  kMain       = 0x0A00;
            static constexpr Byte  kMainCode[] =
            {
                0xCA,                   // 0A00  DEX
                0xD0, 0xFD,             // 0A01  BNE $0A00
                0x88,                   // 0A03  DEY
                0xD0, 0xFA,             // 0A04  BNE $0A00
                0x02,                   // 0A06  JAM
            };
            size_t                 i           = 0;



            for (i = 0; i < sizeof (kMainCode); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kMain + i), kMainCode[i]);
            }

            machine.GetCpu()->SetPC (kMain);
        }



        //  A reset as a replay repeats it.
        void Reset()
        {
            machine.SoftReset();
            machine.GetHostInput().Record (InputKind::Reset, 0, 0, {});
            resetAt = machine.GetRunner().GetPosition();
        }



        //  The ring's entry with back newer ones after it.
        CpuTrace::Entry GetNewest (size_t back)
        {
            CpuTrace::Entry  entry = {};



            Assert::IsTrue (GetCpu()->GetTrace().TryGetEntry (GetCpu()->GetTrace().GetSize() - 1 - back, entry));

            return entry;
        }



        //  Every entry is an instruction the machine ran, in cycle order, with
        //  the JAM opcode in one of them and the reset's first instruction
        //  right after it.
        void CheckTrace (const std::vector<TraceRecord> & window) const
        {
            size_t  jams = 0;
            size_t  i    = 0;



            for (i = 0; i < window.size(); i++)
            {
                Assert::IsTrue (window[i].isAvailable, std::format (L"entry {} of {} available", i, window.size()).c_str());
                Assert::IsTrue (i == 0 || window[i].cycles > window[i - 1].cycles, std::format (L"entry {} is in order", i).c_str());

                jams += (window[i].cycles == jammedAt) ? 1 : 0;
            }

            Assert::AreEqual ((size_t) 1, jams, L"the jam is one entry");
        }



        uint64_t  jammedAt = 0;     // the JAM's cycle
        uint64_t  resetAt  = 0;     // the position of the first instruction after the reset



        //  The loop and its handler. The interrupt vector is in Language Card
        //  RAM and goes straight to the handler.
        void LoadInterruptLoop()
        {
            static constexpr Word  kMain           = 0x0A00;
            static constexpr Word  kHandler        = 0x0B00;
            static constexpr Word  kIrqVector      = 0xFFFE;
            static constexpr Word  kLcRamReadWrite = 0xC08B;
            static constexpr Byte  kMainCode[]     =
            {
                0xA9, 0x40,             // 0A00  LDA #$40
                0x8D, 0x0B, 0xC4,       // 0A02  STA $C40B    ACR: free running
                0xA9, 0xC0,             // 0A05  LDA #$C0
                0x8D, 0x0E, 0xC4,       // 0A07  STA $C40E    IER: timer 1
                0xA9, 0x00,             // 0A0A  LDA #$00
                0x8D, 0x04, 0xC4,       // 0A0C  STA $C404    timer 1 low latch
                0xA9, 0x08,             // 0A0F  LDA #$08
                0x8D, 0x05, 0xC4,       // 0A11  STA $C405    timer 1 high: start
                0x58,                   // 0A14  CLI
                0xE6, 0x06,             // 0A15  INC $06
                0x4C, 0x15, 0x0A,       // 0A17  JMP $0A15
            };
            static constexpr Byte  kHandlerCode[]  =
            {
                0xAD, 0x04, 0xC4,       // 0B00  LDA $C404    acknowledge
                0x40,                   // 0B03  RTI
            };
            Byte    ignored = 0;
            size_t  i       = 0;



            for (i = 0; i < sizeof (kMainCode); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kMain + i), kMainCode[i]);
            }

            for (i = 0; i < sizeof (kHandlerCode); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kHandler + i), kHandlerCode[i]);
            }

            //  Two reads read and write-enable the Language Card RAM.
            ignored = machine.GetMemoryBus().ReadByte (kLcRamReadWrite);
            ignored = machine.GetMemoryBus().ReadByte (kLcRamReadWrite);
            IGNORE_RETURN_VALUE (ignored, 0);

            machine.GetMemoryBus().WriteByte (kIrqVector,     static_cast<Byte> (kHandler & 0xFF));
            machine.GetMemoryBus().WriteByte (kIrqVector + 1, static_cast<Byte> (kHandler >> 8));
            machine.GetCpu()->SetPC (kMain);
        }



        Cpu6502 * GetCpu()
        {
            return machine.GetCpu()->GetCpu6502();
        }



        static bool  IsSame (const CpuTrace::Entry & a, const CpuTrace::Entry & b)
        {
            const CpuTrace::State6502  & left  = a.m6502;
            const CpuTrace::State6502  & right = b.m6502;



            return a.cycles == b.cycles && a.pc == b.pc && a.opcode == b.opcode && a.op1 == b.op1 && a.op2 == b.op2 && a.processor == b.processor &&
                   left.a == right.a && left.x == right.x && left.y == right.y && left.sp == right.sp && left.p == right.p && left.intr == right.intr &&
                   left.hasAccess == right.hasAccess &&
                   (!left.hasAccess || (left.accessIsWrite == right.accessIsWrite && left.accessData == right.accessData && left.accessAddress == right.accessAddress));
        }
    };





    TEST_CLASS (TraceHistoryTests)
    {
    public:

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  RebuiltInstructionsMatchTheLiveRing
        //
        //  Every instruction the ring has, rebuilt from history at the same
        //  position, has the same registers, bytes, cycle and bus access.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (RebuiltInstructionsMatchTheLiveRing)
        {
            TraceRig                         rig;
            std::vector<TraceHistoryEntry>   rebuilt;
            CpuTrace::Entry                  live      = {};
            uint64_t                         position  = rig.machine.GetRunner().GetPosition();
            size_t                           size      = rig.GetCpu()->GetTrace().GetSize();
            size_t                           i         = 0;



            Assert::AreEqual ((uint64_t) TraceRig::kRing, (uint64_t) size, L"the run filled the ring");
            Assert::IsTrue   (rig.logs.GetTraceHistory().TryGetEntries (position - size, position, rebuilt), L"history rebuilds the ring's span");
            Assert::AreEqual (size, rebuilt.size());

            for (i = 0; i < size; i++)
            {
                Assert::IsTrue (rig.GetCpu()->GetTrace().TryGetEntry (i, live));
                Assert::IsTrue (rebuilt[i].isAvailable, std::format (L"entry {} available", i).c_str());
                Assert::IsTrue (TraceRig::IsSame (live, rebuilt[i].entry), std::format (L"entry {} at position {} matches", i, position - size + i).c_str());
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  InterruptsDoNotMoveTheRebuiltInstructions
        //
        //  On a machine interrupted over and over, the ring matches
        //  history at every position.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (InterruptsDoNotMoveTheRebuiltInstructions)
        {
            TraceRig                         rig        (TraceRig::Program::Interrupts);
            std::vector<TraceHistoryEntry>   rebuilt;
            CpuTrace::Entry                  live       = {};
            uint64_t                         position   = rig.machine.GetRunner().GetPosition();
            size_t                           size       = rig.GetCpu()->GetTrace().GetSize();
            size_t                           interrupts = 0;
            size_t                           i          = 0;



            Assert::IsTrue   (rig.logs.GetTraceHistory().TryGetEntries (position - size, position, rebuilt), L"history rebuilds the ring's span");
            Assert::AreEqual (size, rebuilt.size());

            for (i = 0; i < size; i++)
            {
                Assert::IsTrue (rig.GetCpu()->GetTrace().TryGetEntry (i, live));
                Assert::IsTrue (rebuilt[i].isAvailable, std::format (L"entry {} of {} available", i, size).c_str());
                Assert::IsTrue (TraceRig::IsSame (live, rebuilt[i].entry), std::format (L"entry {} at position {} matches", i, position - size + i).c_str());

                interrupts += (live.m6502.intr != CpuTrace::kIntrNone) ? 1 : 0;
            }

            Assert::IsTrue   (interrupts > 0, L"the run had interrupts");
            Assert::AreEqual (position, rig.GetCpu()->GetTrace().GetCount(), L"the ring has an entry for every position");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  TheTraceReachesAsFarBackAsHistory
        //
        //  With history, the trace has every instruction since history began,
        //  far more than the ring's capacity, and the oldest are rebuilt.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TheTraceReachesAsFarBackAsHistory)
        {
            TraceRig                   rig;
            std::vector<TraceRecord>   window;
            uint64_t                   oldest   = rig.controller.GetKeyframes().GetArena().GetInfo (0).position;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());

            Assert::AreEqual ((uint64_t) (rig.machine.GetRunner().GetPosition() - oldest), (uint64_t) rig.trace.GetSize(), L"every instruction since history began");
            Assert::IsTrue   (rig.trace.GetSize() > TraceRig::kRing, L"more than the ring's capacity");

            rig.trace.GetWindow (0, 3, window);

            Assert::AreEqual ((size_t) 3, window.size());
            Assert::IsTrue   (window[0].isAvailable, L"the oldest is rebuilt");
            Assert::IsTrue   (window[0].cycles < window[1].cycles && window[1].cycles < window[2].cycles, L"in order");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ARequestOverMoreStretchesThanTheCacheIsRebuiltWhole
        //
        //  All of history at once, as in TRACE SAVE, covers more entries than
        //  the window length; every one is rebuilt and returned.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ARequestOverMoreStretchesThanTheCacheIsRebuiltWhole)
        {
            TraceRig                         rig;
            std::vector<TraceHistoryEntry>   rebuilt;
            std::vector<TraceSpan>           spans;
            uint64_t                         oldest   = rig.controller.GetKeyframes().GetArena().GetInfo (0).position;
            uint64_t                         position = rig.machine.GetRunner().GetPosition();



            rig.logs.GetTraceHistory().SetWindowLength (TraceRig::kRing);
            Assert::IsTrue (position - oldest > TraceRig::kRing, L"more entries than the window");

            Assert::IsTrue   (rig.logs.GetTraceHistory().TryGetEntries (oldest, position, rebuilt), L"all of history is rebuilt");
            Assert::AreEqual (position - oldest, (uint64_t) rebuilt.size());
            Assert::IsTrue   (rebuilt.front().isAvailable && rebuilt.back().isAvailable);
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AJamIsOneEntry
        //
        //  A jammed CPU counts cycles without an instruction. The trace goes
        //  from the JAM to the first instruction after the reset, with the
        //  entries from the ring and with every one rebuilt from history.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AJamIsOneEntry)
        {
            TraceRig                   rig    (TraceRig::Program::Jam);
            std::vector<TraceRecord>   window;
            size_t                     size   = 0;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());

            size = rig.trace.GetSize();
            Assert::AreEqual (rig.GetCpu()->GetTrace().GetCount(), (uint64_t) size, L"an entry for each instruction that ran");

            rig.trace.GetWindow (0, size, window);
            Assert::AreEqual (size, window.size());
            rig.CheckTrace   (window);

            //  With the ring cleared, history has the whole trace.
            rig.trace.Clear();
            Assert::AreEqual (size, rig.trace.GetSize());

            rig.trace.GetWindow (0, size, window);
            Assert::AreEqual (size, window.size());
            rig.CheckTrace   (window);
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ASearchGoesPastAJam
        //
        //  A cycle in the jam finds the first instruction after the reset. A
        //  search in either direction finds the instructions on both sides.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ASearchGoesPastAJam)
        {
            TraceRig                   rig       (TraceRig::Program::Jam);
            std::vector<TraceRecord>   window;
            size_t                     jam       = 0;
            size_t                     index     = 0;
            uint64_t                   newest    = rig.GetNewest (0).cycles;
            uint64_t                   jammedAt  = rig.jammedAt;
            TraceSearchStatus          status;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());

            for (bool isRingUsed : { true, false })
            {
                if (!isRingUsed)
                {
                    rig.trace.Clear();
                }

                Assert::IsTrue   (rig.trace.TryFindCycle (jammedAt, jam));
                rig.trace.GetWindow (jam, 2, window);
                Assert::AreEqual (jammedAt, window[0].cycles);

                Assert::IsTrue   (rig.trace.TryFindCycle (jammedAt + 1000, index));
                Assert::AreEqual (jam + 1, index, L"a cycle in the jam finds the next instruction");

                Assert::IsTrue   (rig.trace.Search (0, [newest] (const CpuTrace::Entry & entry) { return entry.cycles == newest; }, nullptr, index) == TraceSearchOutcome::Found);
                Assert::AreEqual (rig.trace.GetSize() - 1, index);

                rig.trace.StartSearch (0, true, [newest] (const CpuTrace::Entry & entry) { return entry.cycles == newest; });
                status = WaitForSearch (rig.trace, index);
                Assert::IsTrue   (status.outcome == TraceSearchOutcome::Found);
                Assert::AreEqual (rig.trace.GetSize() - 1, index);
                Assert::AreEqual ((uint64_t) rig.trace.GetSize(), status.total, L"each entry counts once");

                rig.trace.StartSearch (rig.trace.GetSize(), false, [jammedAt] (const CpuTrace::Entry & entry) { return entry.cycles == jammedAt; });
                status = WaitForSearch (rig.trace, index);
                Assert::IsTrue   (status.outcome == TraceSearchOutcome::Found);
                Assert::AreEqual (jam, index);
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AJamCutFromHistoryIsNotInTheTrace
        //
        //  The machine goes back to before the jam, and history after that point
        //  is discarded, so the positions the jam had are instructions again.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AJamCutFromHistoryIsNotInTheTrace)
        {
            TraceRig  rig      (TraceRig::Program::Jam);
            uint64_t  position = rig.controller.GetKeyframes().GetArena().GetInfo (0).position + 1000;



            Assert::IsTrue (rig.machine.GetRunner().GetJams().CountIn (0, UINT64_MAX) > 0, L"the run jammed");

            rig.machine.GetRunner().SetPosition (position);
            rig.logs.GetTraceHistory().OnHistoryChanged();

            Assert::AreEqual ((uint64_t) 0, rig.machine.GetRunner().GetJams().CountIn (0, UINT64_MAX));
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ACycleFindsItsInstruction
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ACycleFindsItsInstruction)
        {
            TraceRig                   rig;
            std::vector<TraceRecord>   window;
            std::vector<TraceRecord>   found;
            size_t                     index  = 0;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());

            rig.trace.GetWindow (1000, 2, window);
            Assert::AreEqual ((size_t) 2, window.size());

            Assert::IsTrue   (rig.trace.TryFindCycle (window[1].cycles, index));
            Assert::AreEqual ((size_t) 1001, index, L"the cycle of an entry finds that entry");

            Assert::IsTrue   (rig.trace.TryFindCycle (window[0].cycles + 1, index));
            Assert::AreEqual ((size_t) 1001, index, L"a cycle within an instruction finds the next");

            rig.trace.GetWindow (rig.trace.GetSize() - 1, 1, window);
            Assert::IsTrue   (rig.trace.TryFindCycle (window[0].cycles, index), L"the newest, from the ring");
            Assert::AreEqual (rig.trace.GetSize() - 1, index);
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ACycleFindsItsInstructionWhileTheMachineRuns
        //
        //  The stretch the cycle is in is rebuilt for the search even while
        //  the machine runs, not taken as the start of the next stretch.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ACycleFindsItsInstructionWhileTheMachineRuns)
        {
            auto                       stopped = std::make_unique<TraceRig>();   // heap: two rigs overflow the frame (C6262)
            std::unique_ptr<TraceRig>  running;
            std::vector<TraceRecord>   window;
            uint64_t                   cycle   = 0;
            size_t                     index   = 0;



            stopped->trace.SetHistory (&stopped->logs.GetTraceHistory());
            stopped->trace.GetWindow (1000, 1, window);
            Assert::AreEqual ((size_t) 1, window.size());

            cycle = window[0].cycles;
            stopped.reset();

            running = std::make_unique<TraceRig>();
            running->logs.GetTraceHistory().SetIsStopped ([] { return false; });
            running->trace.SetHistory (&running->logs.GetTraceHistory());

            Assert::IsTrue   (running->trace.TryFindCycle (cycle, index));
            Assert::AreEqual ((size_t) 1000, index, L"the same instruction as on the stopped machine");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AfterTheRingStopsHistoryHasTheNewest
        //
        //  Off, the ring stops while the machine runs on, so it no longer has
        //  the newest instructions; history does.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AfterTheRingStopsHistoryHasTheNewest)
        {
            TraceRig                   rig;
            std::vector<TraceRecord>   window;
            CpuTrace::Entry            ringLast = {};
            HRESULT                    hr       = S_OK;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());
            rig.trace.Off();
            rig.machine.GetRunner().RunCycles (200'000);

            hr = rig.controller.GetKeyframes().WaitForPending();
            AssertSucceeded (hr, L"WaitForPending");

            rig.trace.GetWindow (rig.trace.GetSize() - 3, 3, window);

            Assert::AreEqual ((size_t) 3, window.size());

            for (const TraceRecord & record : window)
            {
                Assert::IsTrue (record.isAvailable, L"rebuilt from history");
            }

            Assert::IsTrue (rig.GetCpu()->GetTrace().TryGetEntry (rig.GetCpu()->GetTrace().GetSize() - 1, ringLast));
            Assert::IsTrue (window[2].cycles > ringLast.cycles, L"newer than the ring's last");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AfterARewindTheRestartedRingHasTheNewest
        //
        //  A replay runs the machine again, so the ring has instructions the
        //  position doesn't count. Restarted when the machine is live, it has
        //  the newest instructions without a rebuild.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AfterARewindTheRestartedRingHasTheNewest)
        {
            TraceRig                   rig;
            std::vector<TraceRecord>   window;
            ReverseResult              result;
            HRESULT                    hr = S_OK;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());
            rig.logs.GetTraceHistory().SetIsStopped ([] { return false; });
            rig.controller.SetLiveListener (&rig, [&rig] (uint64_t) { rig.trace.Restart(); });

            hr = rig.controller.GetSeeker().SeekToPosition (rig.machine.GetRunner().GetPosition() - 5000, result);
            AssertSucceeded (hr, L"SeekToPosition");

            hr = rig.controller.GetSeeker().GoLive (result);
            AssertSucceeded (hr, L"GoLive");

            rig.machine.GetRunner().RunCycles (20'000);
            rig.trace.GetWindow (rig.trace.GetSize() - 100, 100, window);

            Assert::IsTrue   (rig.trace.IsOn());
            Assert::AreEqual ((size_t) 100, window.size());
            Assert::AreEqual (rig.GetNewest (0).cycles, window.back().cycles);

            for (const TraceRecord & record : window)
            {
                Assert::IsTrue  (record.isAvailable, L"in the ring");
                Assert::IsFalse (record.isRebuilding);
            }

            rig.controller.SetLiveListener (&rig, nullptr);
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ARunFromThePastHasItsNewestInTheRing
        //
        //  The ring restarts where a move through history ends, so a replay
        //  from there has its newest instructions in the ring.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ARunFromThePastHasItsNewestInTheRing)
        {
            TraceRig                   rig;
            std::vector<TraceRecord>   window;
            ReverseResult              result;
            HRESULT                    hr = S_OK;



            rig.trace.SetHistory (&rig.logs.GetTraceHistory());
            rig.logs.GetTraceHistory().SetIsStopped ([] { return false; });

            hr = rig.controller.GetSeeker().SeekToPosition (rig.machine.GetRunner().GetPosition() - 50'000, result);
            AssertSucceeded (hr, L"SeekToPosition");

            rig.trace.OnHistoryMoved();
            rig.machine.GetRunner().RunCycles (20'000);
            rig.trace.GetWindow (rig.trace.GetSize() - 100, 100, window);

            Assert::AreEqual ((size_t) 100, window.size());
            Assert::AreEqual (rig.GetNewest (0).cycles, window.back().cycles);

            for (const TraceRecord & record : window)
            {
                Assert::IsTrue (record.isAvailable, L"in the ring");
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ARebuildFinishesWhileAReplayMoves
        //
        //  The machine moves between two requests for the stretch it is in.
        //  The second uses the first's rebuild, which ends after both.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ARebuildFinishesWhileAReplayMoves)
        {
            static constexpr uint64_t        kRows      = 10;
            static constexpr int             kMostWaits = 5000;
            TraceRig                         rig;
            TraceHistory                   & history    = rig.logs.GetTraceHistory();
            std::vector<TraceHistoryEntry>   entries;
            const KeyframeArena            & arena      = rig.controller.GetKeyframes().GetArena();
            uint64_t                         start      = arena.GetInfo (arena.GetCount() - 2).position;
            uint64_t                         position   = 0;
            ReverseResult                    result;
            HRESULT                          hr         = S_OK;
            int                              i          = 0;



            hr = rig.controller.GetSeeker().SeekToPosition (start + 1000, result);
            AssertSucceeded (hr, L"SeekToPosition");

            history.SetIsStopped ([] { return false; });

            Assert::IsFalse (history.TryGetEntries (start, start + kRows, entries), L"queued");

            for (i = 0; i < kMostWaits && !history.Pump(); i++)
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
            }

            rig.machine.GetRunner().RunCycles (5000);
            position = rig.machine.GetRunner().GetPosition();

            Assert::IsTrue   (history.TryGetEntries (position - kRows, position, entries), L"rebuilt already");
            Assert::AreEqual ((size_t) kRows, entries.size());
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AParallelRebuildMatchesOneWorker
        //
        //  All of history split among four workers, each on a separate scratch
        //  machine, rebuilds the same instructions as one worker.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (AParallelRebuildMatchesOneWorker)
        {
            static constexpr size_t          kWorkers = 4;
            TraceRig                         rig;
            TraceHistory                   & history  = rig.logs.GetTraceHistory();
            std::vector<TraceHistoryEntry>   parallel;
            std::vector<TraceHistoryEntry>   single;
            uint64_t                         oldest   = rig.controller.GetKeyframes().GetArena().GetInfo (0).position;
            uint64_t                         position = rig.machine.GetRunner().GetPosition();
            size_t                           i        = 0;



            history.SetWorkerCount (kWorkers);
            Assert::IsTrue   (history.TryGetEntries (oldest, position, parallel), L"rebuilt on four workers");
            Assert::AreEqual (kWorkers, history.GetWorkersUsed(), L"four scratch machines");

            history.OnHistoryChanged();
            history.SetWorkerCount (1);
            Assert::IsTrue   (history.TryGetEntries (oldest, position, single), L"rebuilt on one worker");
            Assert::AreEqual (single.size(), parallel.size());

            for (i = 0; i < single.size(); i++)
            {
                Assert::IsTrue (single[i].isAvailable && parallel[i].isAvailable, std::format (L"entry {} available", i).c_str());
                Assert::IsTrue (TraceRig::IsSame (single[i].entry, parallel[i].entry), std::format (L"entry {} matches", i).c_str());
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ASearchFindsTheFirstMatchInCycleOrder
        //
        //  A search over all of history, on four workers, for any instruction
        //  at a PC from an old instruction's cycle on, finds the old one, the
        //  first match in cycle order, and reports where it is in the trace.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ASearchFindsTheFirstMatchInCycleOrder)
        {
            static constexpr size_t     kTarget  = 5000;
            TraceRig                    rig;
            TraceHistory              & history  = rig.logs.GetTraceHistory();
            std::vector<TraceRecord>    window;
            size_t                      index    = 0;
            size_t                      calls    = 0;
            TraceSearchOutcome          outcome  = TraceSearchOutcome::Failed;



            rig.trace.SetHistory (&history);
            history.SetWorkerCount (4);

            rig.trace.GetWindow (kTarget, 1, window, true);
            Assert::AreEqual ((size_t) 1, window.size());

            outcome = rig.trace.Search (0,
                                        [&window] (const CpuTrace::Entry & entry) { return entry.pc == window[0].pc && entry.cycles >= window[0].cycles; },
                                        [&calls]  (uint64_t, uint64_t)          { calls++; return true; },
                                        index);

            Assert::IsTrue   (outcome == TraceSearchOutcome::Found);
            Assert::AreEqual (kTarget, index, L"the old instruction, not a later one at the same PC");
            Assert::IsTrue   (calls > 0, L"progress reported");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ASearchReportsProgressAndCanBeCanceled
        //
        //  A search that finds nothing reports every instruction searched by
        //  its end; one canceled from its first report stops there.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ASearchReportsProgressAndCanBeCanceled)
        {
            TraceRig              rig;
            TraceHistory        & history  = rig.logs.GetTraceHistory();
            uint64_t              oldest   = rig.controller.GetKeyframes().GetArena().GetInfo (0).position;
            uint64_t              position = 0;
            uint64_t              searched = 0;
            uint64_t              total    = 0;
            size_t                calls    = 0;
            TraceSearchOutcome    outcome  = TraceSearchOutcome::Failed;



            history.SetWorkerCount (2);

            outcome = history.Search (oldest,
                                      [] (const CpuTrace::Entry &)  { return false; },
                                      [&] (uint64_t done, uint64_t all) { searched = done; total = all; return true; },
                                      position);

            Assert::IsTrue   (outcome == TraceSearchOutcome::NotFound);
            Assert::IsTrue   (total > 0);
            Assert::AreEqual (total, searched, L"every instruction searched");

            outcome = history.Search (oldest,
                                      [] (const CpuTrace::Entry &)  { return false; },
                                      [&] (uint64_t, uint64_t)      { calls++; return false; },
                                      position);

            Assert::IsTrue   (outcome == TraceSearchOutcome::Canceled);
            Assert::AreEqual ((size_t) 1, calls, L"stopped at the first report");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  WaitForSearch
        //
        //  Polls a background search until it ends, or for a minute at most.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static TraceSearchStatus  WaitForSearch (TraceController & trace, size_t & outIndex)
        {
            constexpr auto     kLimit   = std::chrono::minutes (1);
            auto               deadline = std::chrono::steady_clock::now() + kLimit;
            TraceSearchStatus  status;



            do
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
                trace.PollSearch (status, outIndex);
            } while (status.outcome == TraceSearchOutcome::Running && std::chrono::steady_clock::now() < deadline);

            return status;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ABackgroundSearchFindsTheNearestMatchEachWay
        //
        //  On four workers, a search from the start toward newer instructions
        //  finds the old instruction at a PC, not a later one; a search back
        //  from far past it finds the newest one at or before its cycle.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ABackgroundSearchFindsTheNearestMatchEachWay)
        {
            static constexpr size_t     kTarget  = 5000;
            TraceRig                    rig;
            TraceHistory              & history  = rig.logs.GetTraceHistory();
            std::vector<TraceRecord>    window;
            TraceSearchStatus           status;
            size_t                      index    = 0;
            Word                        pc       = 0;
            uint64_t                    cycle    = 0;



            rig.trace.SetHistory (&history);
            history.SetWorkerCount (4);

            rig.trace.GetWindow (kTarget, 1, window, true);
            Assert::AreEqual ((size_t) 1, window.size());

            pc    = window[0].pc;
            cycle = window[0].cycles;

            rig.trace.StartSearch (0, true, [pc, cycle] (const CpuTrace::Entry & entry) { return entry.pc == pc && entry.cycles >= cycle; });
            status = WaitForSearch (rig.trace, index);

            Assert::IsTrue   (status.outcome == TraceSearchOutcome::Found, L"found going forward");
            Assert::AreEqual (kTarget, index);
            Assert::AreEqual (cycle, status.cycle);

            rig.trace.StartSearch (rig.trace.GetSize() - 1, false, [pc, cycle] (const CpuTrace::Entry & entry) { return entry.pc == pc && entry.cycles <= cycle; });
            status = WaitForSearch (rig.trace, index);

            Assert::IsTrue   (status.outcome == TraceSearchOutcome::Found, L"found going back");
            Assert::AreEqual (kTarget, index, L"the newest match before the start, not an older one");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ABackgroundSearchReachesTheStartOfHistoryOrIsCanceled
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ABackgroundSearchReachesTheStartOfHistoryOrIsCanceled)
        {
            TraceRig              rig;
            TraceHistory        & history = rig.logs.GetTraceHistory();
            TraceSearchStatus     status;
            size_t                index   = 0;



            rig.trace.SetHistory (&history);
            history.SetWorkerCount (2);

            rig.trace.StartSearch (rig.trace.GetSize(), false, [] (const CpuTrace::Entry &) { return false; });
            status = WaitForSearch (rig.trace, index);

            Assert::IsTrue   (status.outcome == TraceSearchOutcome::NotFound, L"back to the start with no match");
            Assert::AreEqual ((uint64_t) rig.trace.GetSize(), status.total, L"all of the trace");
            Assert::AreEqual (status.total, status.searched);

            rig.trace.StartSearch (0, true, [] (const CpuTrace::Entry &) { return false; });
            rig.trace.CancelSearch();
            rig.trace.PollSearch (status, index);

            Assert::IsTrue   (status.outcome != TraceSearchOutcome::Running, L"canceled");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  ARebuildLeavesTheRunningMachineAlone
        //
        //  Every rebuild replays on scratch machines, each with a separate
        //  runner, so the machine being debugged is where it was: the same
        //  position, cycle and registers.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (ARebuildLeavesTheRunningMachineAlone)
        {
            TraceRig                         rig;
            TraceHistory                   & history   = rig.logs.GetTraceHistory();
            std::vector<TraceHistoryEntry>   entries;
            uint64_t                         oldest    = rig.controller.GetKeyframes().GetArena().GetInfo (0).position;
            uint64_t                         position  = rig.machine.GetRunner().GetPosition();
            uint64_t                         cycles    = rig.machine.GetCpu()->GetHistoryCycles();
            Cpu6502Registers                 registers = rig.GetCpu()->GetRegisters();
            Cpu6502Registers                 after     = {};



            history.SetWorkerCount (4);
            Assert::IsTrue (history.TryGetEntries (oldest, position, entries));

            after = rig.GetCpu()->GetRegisters();

            Assert::AreEqual (position, rig.machine.GetRunner().GetPosition(),     L"the same position");
            Assert::AreEqual (cycles,   rig.machine.GetCpu()->GetHistoryCycles(),  L"the same cycle");
            Assert::IsTrue   (registers.pc == after.pc && registers.a == after.a && registers.x == after.x &&
                              registers.y == after.y && registers.sp == after.sp && registers.p == after.p, L"the same registers");
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  TheCacheKeepsTheWindowLength
        //
        //  With a window of one entry, a second request evicts the first's
        //  stretch, so a request for it again while the machine runs queues a
        //  rebuild and returns nothing, while the second's is cached.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (TheCacheKeepsTheWindowLength)
        {
            static constexpr uint64_t        kRows    = 10;
            TraceRig                         rig;
            TraceHistory                   & history  = rig.logs.GetTraceHistory();
            std::vector<TraceHistoryEntry>   entries;
            const KeyframeArena            & arena    = rig.controller.GetKeyframes().GetArena();
            uint64_t                         oldest   = arena.GetInfo (0).position;
            uint64_t                         newest   = arena.GetInfo (arena.GetCount() - 1).position;



            history.SetWindowLength (1);

            Assert::IsTrue (history.TryGetEntries (oldest, oldest + kRows, entries));
            Assert::IsTrue (history.TryGetEntries (newest - kRows, newest, entries));
            Assert::IsTrue (history.GetCachedCount() < newest - oldest, L"not all of history");

            history.SetIsStopped ([] { return false; });

            Assert::IsTrue  (history.TryGetEntries (newest - kRows, newest, entries),     L"the newer stretch is cached");
            Assert::IsFalse (history.TryGetEntries (oldest, oldest + kRows, entries),     L"the oldest went from the cache");
        }
    };
}
