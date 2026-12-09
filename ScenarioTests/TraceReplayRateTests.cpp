#include "Pch.h"

#include "GuestSession.h"
#include "HResultAssert.h"
#include "TestMachine.h"
#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/TraceEventProbe.h"
#include "Debugger/ITraceHistory.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Shell/ScratchEventReplayer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace TraceReplayRateTests
{
    using TraceReplayer = ScratchEventReplayer<CpuTrace::Entry>;
    using TraceResults  = std::vector<DebugEventStretchResult<CpuTrace::Entry>>;

    static constexpr double    kCyclesPerSecond = 1'020'484.0;
    static constexpr uint64_t  kSlice           = 1'020'484;

    //  The emulated seconds run with history on before the replay. The time
    //  that fits in 64 MB of history is measured by HistoryRateTests.
    static constexpr uint64_t  kRunSeconds = 120;

    //  The newest stretches to replay, so a long history doesn't make the
    //  measurement take minutes.
    static constexpr size_t    kMaxStretches = 600;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Replay
    //
    //  Replays every stretch with the trace probe on `workers` threads, each
    //  on a separate scratch machine, and returns the host time and the
    //  instructions rebuilt. Each worker's machine is built and warmed by one
    //  untimed stretch first.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void Replay (
        MachineHost                         & machine,
        const std::vector<DebugEventJob>    & jobs,
        size_t                                longest,
        size_t                                workers,
        double                              & outMs,
        size_t                              & outInstructions)
    {
        std::vector<std::unique_ptr<TraceReplayer>>  replayers;
        std::vector<std::thread>                     threads;
        std::atomic<size_t>                          next    { 0 };
        std::atomic<size_t>                          count   { 0 };
        std::atomic<bool>                            isOk    { true };
        std::chrono::steady_clock::time_point        began;



        for (size_t i = 0; i < workers; i++)
        {
            auto           probe = std::make_unique<TraceEventProbe>();
            TraceResults   warm;

            probe->Reserve (longest);

            replayers.push_back (std::make_unique<TraceReplayer> (std::move (probe)));
            replayers.back()->SetMachine (machine.GetConfig(), machine.GetCurrentMachineName());

            AssertSucceeded (replayers.back()->Rebuild (jobs.front(), warm), L"warm-up Rebuild");
        }

        began = std::chrono::steady_clock::now();

        for (size_t i = 0; i < workers; i++)
        {
            threads.emplace_back ([&, i]
            {
                TraceResults  results;
                size_t        index = 0;
                HRESULT       hr    = S_OK;

                while ((index = next.fetch_add (1)) < jobs.size())
                {
                    hr = replayers[i]->Rebuild (jobs[index], results);

                    if (FAILED (hr))
                    {
                        isOk = false;
                        return;
                    }

                    count += results[0].entries.size();
                }
            });
        }

        for (std::thread & thread : threads)
        {
            thread.join();
        }

        outMs           = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - began).count();
        outInstructions = count;

        Assert::IsTrue (isOk, L"every stretch rebuilt");
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Measure
    //
    //  Runs the machine with history on for kRunSeconds, logs what history
    //  cost, then replays the newest stretches with the trace probe on one
    //  thread and on every core.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void Measure (TestMachine & machine, ReverseController & controller, const char * workload)
    {
        DebugEventHistory                      history  (machine);
        const KeyframeStore                  & store    = controller.GetKeyframes();
        const KeyframeArena                  & arena    = store.GetArena();
        std::vector<DebugEventBounds>          stretches;
        std::vector<DebugEventJob>             jobs;
        std::vector<DebugEventBounds>          one (1);
        uint64_t                               keptCycles = 0;
        size_t                                 longest    = 0;
        size_t                                 workers    = std::max<size_t> (1, std::thread::hardware_concurrency());
        size_t                                 first      = 0;
        size_t                                 i          = 0;
        double                                 hostSec    = 0.0;
        double                                 oneMs      = 0.0;
        double                                 allMs      = 0.0;
        size_t                                 oneCount   = 0;
        size_t                                 allCount   = 0;
        double                                 replayed   = 0.0;
        std::chrono::steady_clock::time_point  began      = std::chrono::steady_clock::now();



        for (i = 0; i < kRunSeconds; i++)
        {
            machine.GetRunner().RunCycles (kSlice);
        }

        AssertSucceeded (controller.GetKeyframes().WaitForPending(), L"WaitForPending");

        hostSec = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count();

        keptCycles = arena.GetInfo (arena.GetCount() - 1).cycle - arena.GetInfo (0).cycle;

        Logger::WriteMessage (std::format ("{}: ran {} emulated s in {:.1f} host s; {} keyframes over {:.1f} emulated s, {:.1f} KB per emulated s\n",
                                           workload,
                                           kRunSeconds,
                                           hostSec,
                                           arena.GetCount(),
                                           keptCycles / kCyclesPerSecond,
                                           arena.GetByteCount() / 1024.0 / (keptCycles / kCyclesPerSecond)).c_str());

        history.Attach (&controller.GetKeyframes());
        history.GetStretches (stretches);
        Assert::IsTrue (stretches.size() > 1, L"history to replay");

        first = (stretches.size() > kMaxStretches) ? stretches.size() - kMaxStretches : 0;

        for (i = first; i < stretches.size(); i++)
        {
            one[0] = stretches[i];
            jobs.emplace_back();

            AssertSucceeded (history.BuildJob (one, jobs.back()), L"BuildJob");

            longest   = std::max<size_t> (longest, (size_t) (stretches[i].endPosition - stretches[i].startPosition));
        }

        Replay (machine, jobs, longest, 1,       oneMs, oneCount);
        Replay (machine, jobs, longest, workers, allMs, allCount);

        Assert::AreEqual (oneCount, allCount, L"the same instructions either way");

        replayed = (double) jobs.size() * (double) KeyframeSettings().intervalCycles / kCyclesPerSecond;

        Logger::WriteMessage (std::format ("{}: {} stretches, {} instructions, {:.1f} emulated s; one core {:.0f} ms, {:.2f}M instructions/s, {:.1f}x real time; {} cores {:.0f} ms, {:.2f}M instructions/s, {:.1f}x real time, {:.1f}x one core\n",
                                           workload,
                                           jobs.size(),
                                           oneCount,
                                           replayed,
                                           oneMs,
                                           oneCount / oneMs / 1000.0,
                                           replayed * 1000.0 / oneMs,
                                           workers,
                                           allMs,
                                           allCount / allMs / 1000.0,
                                           replayed * 1000.0 / allMs,
                                           oneMs / allMs).c_str());
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceReplayRateTests
    //
    //  How fast history replays with the instruction trace on, on one core
    //  and on every core, and how fast history grows (T1542). Two workloads: a DOS 3.3 prompt waiting for a
    //  key, the quietest the memory gets, and a loop that rewrites the whole
    //  hi-res page without pause, about the busiest.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceReplayRateTests)
    {
    public:

        TEST_METHOD (TheEntrySizes)
        {
            Logger::WriteMessage (std::format ("CpuTrace::Entry {} bytes, DebugEventEntry<CpuTrace::Entry> {} bytes, TraceHistoryEntry {} bytes\n",
                                               sizeof (CpuTrace::Entry),
                                               sizeof (DebugEventEntry<CpuTrace::Entry>),
                                               sizeof (TraceHistoryEntry)).c_str());
        }



        TEST_METHOD (ADos33PromptReplaysWithTheTrace)
        {
            TestMachine        machine    ("Apple2eEnhanced");
            ReverseController  controller (machine);



            machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

            AssertSucceeded (controller.Start (ReverseSettings()), L"Start");

            GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());

            Measure (machine, controller, "DOS 3.3 prompt");
        }



        TEST_METHOD (AHiResLoopReplaysWithTheTrace)
        {
            //  Pages in hi-res, then adds one to every byte of $2000-$3FFF,
            //  over and over.
            static constexpr Byte  kLoop[] =
            {
                0xAD, 0x50, 0xC0,       // 0300  LDA $C050
                0xAD, 0x57, 0xC0,       // 0303  LDA $C057
                0xAD, 0x52, 0xC0,       // 0306  LDA $C052
                0xA2, 0x20,             // 0309  LDX #$20
                0x86, 0x07,             // 030B  STX $07
                0xA0, 0x00,             // 030D  LDY #$00
                0x84, 0x06,             // 030F  STY $06
                0xB1, 0x06,             // 0311  LDA ($06),Y
                0x69, 0x01,             // 0313  ADC #$01
                0x91, 0x06,             // 0315  STA ($06),Y
                0xC8,                   // 0317  INY
                0xD0, 0xF7,             // 0318  BNE $0311
                0xE6, 0x07,             // 031A  INC $07
                0xA5, 0x07,             // 031C  LDA $07
                0xC9, 0x40,             // 031E  CMP #$40
                0xD0, 0xEF,             // 0320  BNE $0311
                0x4C, 0x09, 0x03,       // 0322  JMP $0309
            };

            TestMachine        machine    ("Apple2eEnhanced");
            ReverseController  controller (machine);
            Word               address    = 0x0300;



            machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

            GuestSession::BootToPrompt (machine, GuestSession::RequireDos33Master());

            for (Byte value : kLoop)
            {
                machine.GetMemoryBus().WriteByte (address++, value);
            }

            machine.GetCpu()->SetPC (0x0300);

            AssertSucceeded (controller.Start (ReverseSettings()), L"Start");

            Measure (machine, controller, "hi-res loop");
        }
    };
}
