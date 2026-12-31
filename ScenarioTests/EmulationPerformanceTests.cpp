#include "Pch.h"
#include "TestMachine.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/DriveStatus.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/DriveStatusPublisher.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "FluxTestImages.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

#ifdef NDEBUG





////////////////////////////////////////////////////////////////////////////////
//
//  PerformanceTests
//
//  Phase 15 (User Story 6, FR-042 / SC-007). These tests are meaningful
//  only against the optimized build: in Debug builds the EmuCpu / bus /
//  device dispatch is unoptimized and the measurements have no relation
//  to shipping performance. The class is compiled only with NDEBUG, which
//  the Release configurations set.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PerformanceTests)
{
public:

    ////////////////////////////////////////////////////////////////////////////
    //
    //  Performance budget constants
    //
    //  Real //e runs at 1.023 MHz, so 1,000,000 emulated cycles cost
    //  977.5 ms of wall-clock on real hardware. The spec target (FR-042,
    //  SC-007) is "≤ ~1% of one host machine when throttled" — i.e. roughly
    //  9.775 ms of host time per 1,000,000 emulated cycles. The
    //  unthrottled measurement here just needs to demonstrate ≥ 10×
    //  headroom over real //e speed, so the ceiling is 10× the 1% target
    //  ≈ 97.75 ms. See plan.md §"Performance measurement strategy".
    //
    //  The stability gate (T125) requires that the worst of 5 runs lie
    //  within 30% of the median — protects against jitter from background
    //  host activity without masking a real perf regression.
    //
    ////////////////////////////////////////////////////////////////////////////

    static constexpr uint64_t   kPerfMeasureCycles          = 1'000'000ULL;
    static constexpr uint64_t   kPerfWarmupCycles           =   100'000ULL;
    static constexpr uint64_t   kColdBootCycles             = 5'000'000ULL;
    static constexpr double     kPerformanceCeilingMs       = 97.75;


    ////////////////////////////////////////////////////////////////////////////
    //
    //  QpcFrequencyHz — cached QueryPerformanceFrequency value. Stable
    //  for the process lifetime per Win32 contract.
    //
    ////////////////////////////////////////////////////////////////////////////

    int64_t QpcFrequencyHz()
    {
        LARGE_INTEGER   freq = {};

        QueryPerformanceFrequency (&freq);
        return freq.QuadPart;
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  ElapsedMs — wall-clock delta in milliseconds between two
    //  QueryPerformanceCounter readings.
    //
    ////////////////////////////////////////////////////////////////////////////

    double ElapsedMs (int64_t startTicks, int64_t endTicks, int64_t freqHz)
    {
        double   elapsedSec;

        elapsedSec = static_cast<double> (endTicks - startTicks)
                   / static_cast<double> (freqHz);
        return elapsedSec * 1000.0;
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  MeasureMillionCycles — build a //e via TestMachine, cold-boot it
    //  to the Applesoft idle prompt, run a small warmup so caches and
    //  branch predictors stabilize, then time exactly
    //  kPerfMeasureCycles emulated cycles and return the wall-clock cost.
    //
    //  Pinned PRNG seed (TestMachine::kSeed = 0xCA550001) ensures
    //  RAM init is deterministic, so two runs measure the same workload.
    //
    ////////////////////////////////////////////////////////////////////////////

    HRESULT MeasureMillionCycles (double & outElapsedMs)
    {
        HRESULT          hr        = S_OK;
        TestMachine     machine ("Apple2e", TestMachine::Slots::Empty);
        LARGE_INTEGER    startQpc  = {};
        LARGE_INTEGER    endQpc    = {};
        int64_t          freqHz    = 0;

        outElapsedMs = 0.0;

        CHRA (hr);

        if (!(machine.GetCpu() != nullptr && machine.GetMmu() != nullptr))
        {
            hr = E_UNEXPECTED;
            CHRA (hr);
        }

        machine.PowerCycle();
        machine.GetRunner().RunCycles (kColdBootCycles);
        machine.GetRunner().RunCycles (kPerfWarmupCycles);

        freqHz = QpcFrequencyHz();
        if (freqHz <= 0)
        {
            hr = E_UNEXPECTED;
            CHRA (hr);
        }

        QueryPerformanceCounter (&startQpc);
        machine.GetRunner().RunCycles (kPerfMeasureCycles);
        QueryPerformanceCounter (&endQpc);

        outElapsedMs = ElapsedMs (startQpc.QuadPart, endQpc.QuadPart, freqHz);

    Error:
        return hr;
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  CycleEmulation_MeetsBudget — T123. Single run; must complete
    //  1,000,000 emulated //e cycles within kPerformanceCeilingMs (≈
    //  10× headroom over real //e speed of 977.5 ms / Mcycle).
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (CycleEmulation_MeetsBudget)
    {
        HRESULT     hr        = S_OK;
        double      elapsedMs = 0.0;
        wchar_t     msg[256]  = {};

        hr = MeasureMillionCycles (elapsedMs);
        AssertSucceeded (hr,
            L"MeasureMillionCycles must succeed");

        swprintf_s (msg, L"1M cycles took %.2f ms (ceiling %.2f ms)",
            elapsedMs, kPerformanceCeilingMs);
        Logger::WriteMessage (msg);

        Assert::IsTrue (elapsedMs <= kPerformanceCeilingMs, msg);
    }


    //
    //  T125's CycleEmulation_StableRunToRun used to sit here. It took five
    //  samples and asserted worst <= median * 1.6 -- a pure VARIANCE gate on
    //  wall-clock time, which measures the host's scheduler rather than this
    //  code. It carried no signal CycleEmulation_MeetsBudget lacks (a genuine
    //  slowdown moves the median, which the budget catches) and failed about
    //  one full-suite run in three on a developer machine doing anything else.
    //
    //  Its tolerance had already been widened 30% -> 60% chasing a hosted-CI
    //  outlier, which is the tell: the number was tracking the noise floor of
    //  whatever machine ran it, not a property of the emulator.
    //
    //  Throughput still has a gate. Stability of an elapsed-time measurement on
    //  a shared machine is not something a unit test can assert.
    //


    ////////////////////////////////////////////////////////////////////////
    //
    //  DiskEngine_FluxPlaybackCostsAboutWhatBitsDo
    //
    //  The drive engine alone, spinning a bit track and then the flux
    //  version of the same track for the same number of cycles. Both times
    //  are printed. The assertion is a loose sanity bound only: a timing
    //  comparison as tight as the 2% the spec budgets is noise on a shared
    //  CI runner or an unpinned host, so that budget is checked by hand,
    //  pinned to one CCD, at maximum emulation speed.
    //
    ////////////////////////////////////////////////////////////////////////

    double TimeEngineCycles (Disk2NibbleEngine & engine, uint32_t cycles, int64_t freqHz)
    {
        LARGE_INTEGER  startQpc = {};
        LARGE_INTEGER  endQpc   = {};



        engine.Tick (cycles / 10);

        QueryPerformanceCounter (&startQpc);
        engine.Tick (cycles);
        QueryPerformanceCounter (&endQpc);

        return ElapsedMs (startQpc.QuadPart, endQpc.QuadPart, freqHz);
    }


    TEST_METHOD (DiskEngine_FluxPlaybackCostsAboutWhatBitsDo)
    {
        constexpr size_t    kTrackBits    = 51200;
        constexpr uint32_t  kEngineCycles = 2'000'000;
        constexpr double    kSanityRatio  = 1.5;

        DiskImage          disk;
        Disk2NibbleEngine  bitEngine;
        Disk2NibbleEngine  fluxEngine;
        vector<Byte>       bits (kTrackBits / 8, 0);
        int64_t  freqHz   = QpcFrequencyHz();
        double   bitMs    = 0.0;
        double   fluxMs   = 0.0;
        size_t   i        = 0;
        wchar_t  msg[256] = {};



        Assert::IsTrue (freqHz > 0);

        // Self-sync bytes with data between them: realistic transition density.
        for (i = 0; i < bits.size(); i++)
        {
            bits[i] = (i % 5 == 4) ? Byte (0x96) : Byte (0xFF);
        }

        disk.EnsureTrackSlots (2);
        disk.ClearQuarterTrackMap();
        disk.ResizeTrack (0, kTrackBits);
        memcpy (disk.GetTrackBitsForWrite (0).data(), bits.data(), bits.size());
        disk.SetQuarterTrackSlot (0, 0);
        disk.SetFluxTrack (1, FluxTestImages::BitsToNominalFlux (bits, kTrackBits));
        disk.SetQuarterTrackSlot (4, 1);

        bitEngine.SetDiskImage  (&disk);
        bitEngine.SetMotorOn    (true);
        fluxEngine.SetDiskImage (&disk);
        fluxEngine.SetCurrentTrack (4);
        fluxEngine.SetMotorOn   (true);

        Assert::IsTrue (fluxEngine.IsOnFluxTrack());

        bitMs  = TimeEngineCycles (bitEngine,  kEngineCycles, freqHz);
        fluxMs = TimeEngineCycles (fluxEngine, kEngineCycles, freqHz);

        swprintf_s (msg, L"disk engine, %u cycles: bit track %.2f ms, flux track %.2f ms (%.1f%%)",
                    kEngineCycles, bitMs, fluxMs, 100.0 * fluxMs / bitMs);
        Logger::WriteMessage (msg);

        Assert::IsTrue (fluxMs <= bitMs * kSanityRatio, msg);
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  DriveStatusPublish_IdleCostsUnderOnePercentOfAFrame
    //
    //  The emulation thread publishes the drive status twice a pass, and
    //  with nothing changed each publish only compares the store's status
    //  generation. The two idle publishes of one frame must cost under 1% of
    //  the frame. A publish with activity due and one after a bay change are
    //  logged.
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (DriveStatusPublish_IdleCostsUnderOnePercentOfAFrame)
    {
        TestMachine            machine          { "Apple2e" };
        DiskImageStore       & store            = machine.GetDiskStore();
        Disk2Controller      * controller       = machine.GetRefs().diskController;
        DriveStatusPublisher   publisher;
        std::vector<Byte>      image (NibbleFormat::kImageByteSize, 0x00);
        int64_t                freqHz           = QpcFrequencyHz();
        double                 idleNs           = 0.0;
        double                 activityNs       = 0.0;
        double                 bayNs            = 0.0;
        double                 frameNs          = kFrameCycles / kApple2ClockHz * 1'000'000'000.0;
        double                 shareOfFrame     = 0.0;
        wchar_t                msg[512]         = {};



        Assert::IsTrue (freqHz > 0);
        Assert::IsNotNull (controller, L"the machine has a disk controller");

        AssertSucceeded (store.MountFromBytes (6, 0, "C:\\perf\\idle-publish-disk.dsk", DiskFormat::Dsk, image), L"MountFromBytes");
        AssertSucceeded (store.MountFromBytes (6, 1, "C:\\perf\\idle-publish-disk-two.dsk", DiskFormat::Dsk, image), L"MountFromBytes");

        (void) publisher.Publish (store, controller, true);

        idleNs     = TimePublishes (freqHz, kPublishCalls, [&] { (void) publisher.Publish (store, controller, false); });
        activityNs = TimePublishes (freqHz, kPublishCalls, [&] { (void) publisher.Publish (store, controller, true); });
        bayNs      = TimePublishes (freqHz, kBayPublishCalls, [&]
        {
            store.SetUserWriteProtectFlag (6, 0, !store.GetBayStatus (6, 0).writeProtect.userSetting);
            (void) publisher.Publish (store, controller, false);
        });

        shareOfFrame = (2.0 * idleNs) / frameNs;

        swprintf_s (msg,
            L"drive status publish: idle %.1f ns, activity due %.1f ns, a bay change %.1f ns; "
            L"two idle publishes are %.5f%% of a frame",
            idleNs, activityNs, bayNs, shareOfFrame * 100.0);
        Logger::WriteMessage (msg);

        Assert::IsTrue (shareOfFrame < 0.01, msg);
    }


    static constexpr int     kPublishCalls    = 1'000'000;
    static constexpr int     kBayPublishCalls =    10'000;
    static constexpr double  kFrameCycles     = 17030.0;
    static constexpr double  kApple2ClockHz   = 1'020'484.0;


    //  The mean cost of one call of `publish`, in ns, after a warm-up pass.
    double  TimePublishes (int64_t freqHz, int calls, const std::function<void()> & publish)
    {
        LARGE_INTEGER  startQpc = {};
        LARGE_INTEGER  endQpc   = {};
        int            i        = 0;



        for (i = 0; i < calls / 10; i++)
        {
            publish();
        }

        QueryPerformanceCounter (&startQpc);

        for (i = 0; i < calls; i++)
        {
            publish();
        }

        QueryPerformanceCounter (&endQpc);

        return ElapsedMs (startQpc.QuadPart, endQpc.QuadPart, freqHz) * 1'000'000.0 / (double) calls;
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  EachMachineThroughput_CostIsLogged
    //
    //  Emulated cycles per second of host time for each machine, the best of
    //  five runs. Each machine is timed in its ROM after a cold boot with no
    //  disk, in a guest loop of indirect, absolute, and indexed accesses, and
    //  in the same loop with history recording, which is on by default in
    //  Casso. There is no assertion on the speed, because a small change is
    //  only measurable with the process pinned to one core.
    //
    //  Each run is on a new machine at different addresses, so the best of
    //  them doesn't depend on where one machine was allocated. Where the
    //  linker places the code can move a figure by several percent, so compare
    //  two builds in more than one layout, such as with /FUNCTIONPADMIN.
    //
    ////////////////////////////////////////////////////////////////////////

    static constexpr uint64_t      kThroughputCycles   = 5'000'000ULL;
    static constexpr int           kThroughputRuns     = 5;
    static constexpr Word          kGuestLoop          = 0x0300;
    static constexpr Word          kGuestPointers      = 0x0006;
    static constexpr const char  * kThroughputMachines[] =
    {
        "Apple2",
        "Apple2Plus",
        "Apple2e",
        "Apple2eEnhanced",
        "Apple2c",
        "Apple2cPlus",
    };


    //  Puts the guest loop at $0300 and starts it:
    //
    //      0300  LDY #$00
    //      0302  LDA ($06),Y
    //      0304  STA $2000,Y
    //      0307  ADC $10
    //      0309  STA ($08),Y
    //      030B  EOR $2100,Y
    //      030E  INY
    //      030F  BNE $0302
    //      0311  LDA $C000
    //      0314  JMP $0300
    static void  StartGuestLoop (TestMachine & machine)
    {
        static constexpr Byte  kProgram[]  = { 0xA0, 0x00, 0xB1, 0x06, 0x99, 0x00, 0x20, 0x65, 0x10, 0x91, 0x08, 0x59,
                                               0x00, 0x21, 0xC8, 0xD0, 0xF1, 0xAD, 0x00, 0xC0, 0x4C, 0x00, 0x03 };
        static constexpr Byte  kPointers[] = { 0x00, 0xD0, 0x00, 0x40 };

        size_t  i = 0;



        for (i = 0; i < std::size (kProgram); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kGuestLoop + i), kProgram[i]);
        }

        for (i = 0; i < std::size (kPointers); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kGuestPointers + i), kPointers[i]);
        }

        machine.GetCpu()->SetPC (kGuestLoop);
    }


    struct Throughput
    {
        double  rom       = 0.0;
        double  loop      = 0.0;
        double  recording = 0.0;
    };


    //  The fastest of the runs, in millions of emulated cycles per second.
    double  MeasureThroughput (TestMachine & machine, int64_t freqHz, int runs)
    {
        LARGE_INTEGER  startQpc = {};
        LARGE_INTEGER  endQpc   = {};
        uint64_t       cycles   = 0;
        double         best     = 0.0;
        int            run      = 0;



        for (run = 0; run < runs; run++)
        {
            QueryPerformanceCounter (&startQpc);
            cycles = machine.GetRunner().RunCycles (kThroughputCycles);
            QueryPerformanceCounter (&endQpc);

            best = std::max (best, (double) cycles / ElapsedMs (startQpc.QuadPart, endQpc.QuadPart, freqHz) / 1000.0);
        }

        return best;
    }


    Throughput  MeasureMachine (const char * machineId, int64_t freqHz)
    {
        std::vector<std::unique_ptr<TestMachine>>  machines;
        Throughput                                 best;
        int                                        run = 0;



        for (run = 0; run < kThroughputRuns; run++)
        {
            machines.push_back (std::make_unique<TestMachine> (machineId, TestMachine::Video::Timed));

            TestMachine       & machine = *machines.back();
            ReverseController   history (machine);
            HRESULT             hr      = S_OK;



            machine.PowerCycle();
            machine.GetRunner().RunCycles (kColdBootCycles);
            best.rom = std::max (best.rom, MeasureThroughput (machine, freqHz, 1));

            StartGuestLoop (machine);
            best.loop = std::max (best.loop, MeasureThroughput (machine, freqHz, 1));

            hr = history.Start (ReverseSettings());
            AssertSucceeded (hr, L"history starts");
            best.recording = std::max (best.recording, MeasureThroughput (machine, freqHz, 1));
        }

        return best;
    }


    TEST_METHOD (EachMachineThroughput_CostIsLogged)
    {
        int64_t     freqHz = QpcFrequencyHz();
        Throughput  best;



        Assert::IsTrue (freqHz > 0);

        for (const char * machineId : kThroughputMachines)
        {
            best = MeasureMachine (machineId, freqHz);

            Logger::WriteMessage (std::format ("throughput {}: ROM {:.2f} MHz, guest loop {:.2f} MHz, recording {:.2f} MHz\n", machineId, best.rom, best.loop, best.recording).c_str());

            Assert::IsTrue (best.rom > 0.0 && best.loop > 0.0 && best.recording > 0.0);
        }
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  Apple3Throughput_KeepsUpWithTheRealMachine
    //
    //  The Apple /// as a multiple of the real machine's speed: in its ROM
    //  after a power-on with no disk, and in the guest loop of the Apple II
    //  measurement with the screen on and off. The bound is the real speed
    //  itself, many times under the measured figure, so a shared host's load
    //  doesn't fail it.
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (Apple3Throughput_KeepsUpWithTheRealMachine)
    {
        static constexpr double  kTicksPerMicrosecond = 2.0;
        static constexpr Byte    kLoopEnvironment     = Apple3Mmu::kEnvRomSelect | Apple3Mmu::kEnvPrimaryStack | Apple3Mmu::kEnvIoEnable;

        TestMachine        machine   ("Apple3", TestMachine::Video::Timed);
        ReverseController  history   (machine);
        int64_t            freqHz    = QpcFrequencyHz();
        double             rom       = 0.0;
        double             screenOn  = 0.0;
        double             screenOff = 0.0;
        double             record    = 0.0;
        HRESULT            hr        = S_OK;



        Assert::IsTrue (freqHz > 0);

        machine.PowerCycle();
        machine.GetRunner().RunCycles (kColdBootCycles);
        rom = MeasureThroughput (machine, freqHz, kThroughputRuns) / kTicksPerMicrosecond;

        machine.GetApple3()->GetMmu().SetZeroPage    (0);
        machine.GetApple3()->GetMmu().SetEnvironment (kLoopEnvironment);
        StartGuestLoop (machine);
        screenOff = MeasureThroughput (machine, freqHz, kThroughputRuns) / kTicksPerMicrosecond;

        machine.GetApple3()->GetMmu().SetEnvironment (kLoopEnvironment | Apple3Mmu::kEnvScreen);
        screenOn = MeasureThroughput (machine, freqHz, kThroughputRuns) / kTicksPerMicrosecond;

        hr = history.Start (ReverseSettings());
        AssertSucceeded (hr, L"history starts");
        record = MeasureThroughput (machine, freqHz, kThroughputRuns) / kTicksPerMicrosecond;

        Logger::WriteMessage (std::format ("Apple ///: ROM {:.1f}x real speed, guest loop {:.1f}x, screen off {:.1f}x, recording {:.1f}x\n", rom, screenOn, screenOff, record).c_str());

        Assert::IsTrue (record > 1.0, L"faster than the real machine with history on");
    }
};

#endif // NDEBUG
