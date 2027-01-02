#include "Pch.h"

#include "TestMachine.h"
#include "Shell/DebugEventLogs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace IoLogCostTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  IoLogCostTests
    //
    //  What the always-on video and sound logs cost emulation: a //e runs a
    //  loop of I/O accesses for a fixed number of cycles with the event logs
    //  on its History slot and with none, in short alternating rounds. Each
    //  round with the logs is compared with the one without that follows it,
    //  and the median is the slowdown. A round's time is the CPU time of its
    //  thread, which other programs' work adds little to.
    //
    //  The keyboard poll is what an idle prompt does, and the bus passes none
    //  of it to the logs. Each speaker toggle is an entry, about fourteen
    //  nanoseconds of host time. The tone loop toggles the speaker every
    //  hundred cycles or so, as a program playing a note does, and slows by
    //  one to three percent at maximum speed. The speaker loop toggles it
    //  every nine cycles, as fast as a 6502 can, and slows by about a fifth;
    //  it is bounded to catch that growing. So are the video switch loop, with
    //  an entry for every access and the mode and the memory map read back for
    //  each, and the Mockingboard loop.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (IoLogCostTests)
    {
    public:

        static constexpr uint64_t  kCycles = 2'000'000;
        static constexpr int       kRounds = 110;
        static constexpr Word      kLoop   = 0x0300;

        //  The slowdowns allowed with the logs on: the noise of a run for the
        //  poll and a little over it for the tone, and the worst case's own
        //  bound.
        static constexpr double  kQuietAllowed = 0.04;
        static constexpr double  kWorstAllowed = 0.25;
        static constexpr double  kVideoAllowed = 1.00;
        static constexpr double  kBoardAllowed = 0.45;


        //  The CPU time this thread has used, in millions of host cycles.
        static double  GetThreadCycles()
        {
            constexpr double  kMillion = 1'000'000.0;
            ULONG64           cycles   = 0;
            BOOL              isRead   = QueryThreadCycleTime (GetCurrentThread(), &cycles);



            Assert::IsTrue (isRead != FALSE, L"QueryThreadCycleTime failed on the test thread");

            return (double) cycles / kMillion;
        }


        static double  GetMedian (std::vector<double> & values)
        {
            std::ranges::sort (values);

            return values[values.size() / 2];
        }


        //  The CPU time to run kCycles from the loop's start.
        static double  TimeRun (TestMachine & machine)
        {
            double    began = 0.0;
            uint64_t  spent = 0;



            machine.GetCpu()->SetPC (kLoop);

            began = GetThreadCycles();

            while (spent < kCycles)
            {
                spent += machine.GetRunner().StepOne();
            }

            return GetThreadCycles() - began;
        }


        //  The slowdown with the logs on, as a fraction of the time with none.
        static double  MeasureSlowdown (std::initializer_list<Byte> loop, const char * name)
        {
            TestMachine          machine  ("Apple2e");
            DebugEventLogs       logs     (machine);
            std::vector<double>  on;
            std::vector<double>  off;
            std::vector<double>  ratios;
            Word                 at       = kLoop;
            int                  round    = 0;
            double               slowdown = 0.0;



            machine.PowerCycle();

            for (Byte b : loop)
            {
                machine.GetMemoryBus().WriteByte (at++, b);
            }

            (void) TimeRun (machine);

            for (round = 0; round < kRounds; round++)
            {
                logs.Start (nullptr);
                on.push_back (TimeRun (machine));
                logs.Stop();

                off.push_back (TimeRun (machine));
                ratios.push_back (on.back() / off.back());
            }

            slowdown = GetMedian (ratios) - 1.0;

            Logger::WriteMessage (std::format ("{}: {:.1f} million host cycles with the logs, {:.1f} without, median of {}: {:+.1f}%\n",
                                               name, GetMedian (on), GetMedian (off), kRounds, slowdown * 100.0).c_str());

            return slowdown;
        }


        static void  AssertWithin (double slowdown, double allowed)
        {
#if defined (NDEBUG) && !defined (__SANITIZE_ADDRESS__)
            Assert::IsTrue (slowdown <= allowed, std::format (L"{:+.1f}%", slowdown * 100.0).c_str());
#else
            UNREFERENCED_PARAMETER (slowdown);
            UNREFERENCED_PARAMETER (allowed);
            Logger::WriteMessage ("Debug or sanitized build: the bound is checked in a plain Release build only\n");
#endif
        }


        //  $0300: LDA $C000 / BPL $0300 / JMP $0300
        TEST_METHOD (TheKeyboardPollCostsNothingMeasurable)
        {
            AssertWithin (MeasureSlowdown ({ 0xAD, 0x00, 0xC0, 0x10, 0xFB, 0x4C, 0x00, 0x03 }, "keyboard poll"), kQuietAllowed);
        }


        //  $0300: LDA $C030 / LDY #$14 / DEY / BNE $0305 / JMP $0300
        TEST_METHOD (ANoteCostsNothingMeasurable)
        {
            AssertWithin (MeasureSlowdown ({ 0xAD, 0x30, 0xC0, 0xA0, 0x14, 0x88, 0xD0, 0xFD, 0x4C, 0x00, 0x03 }, "tone loop"), kQuietAllowed);
        }


        //  $0300: LDA $C030 / DEX / BNE $0300 / JMP $0300
        TEST_METHOD (TheFastestSpeakerLoopStaysWithinItsBound)
        {
            AssertWithin (MeasureSlowdown ({ 0xAD, 0x30, 0xC0, 0xCA, 0xD0, 0xFA, 0x4C, 0x00, 0x03 }, "speaker loop"), kWorstAllowed);
        }


        //  $0300: LDA $C050 / LDA $C051 / JMP $0300
        TEST_METHOD (TheFastestVideoSwitchLoopStaysWithinItsBound)
        {
            AssertWithin (MeasureSlowdown ({ 0xAD, 0x50, 0xC0, 0xAD, 0x51, 0xC0, 0x4C, 0x00, 0x03 }, "video switch loop"), kVideoAllowed);
        }


        //  $0300: STA $C401 / JMP $0300, the Mockingboard's first 6522
        TEST_METHOD (TheFastestMockingboardLoopStaysWithinItsBound)
        {
            AssertWithin (MeasureSlowdown ({ 0x8D, 0x01, 0xC4, 0x4C, 0x00, 0x03 }, "Mockingboard loop"), kBoardAllowed);
        }


        //  $0300: LDA $C010 / JMP $0300
        TEST_METHOD (TheKeyboardStrobeCostsNothingMeasurable)
        {
            AssertWithin (MeasureSlowdown ({ 0xAD, 0x10, 0xC0, 0x4C, 0x00, 0x03 }, "keyboard strobe loop"), kQuietAllowed);
        }
    };
}
