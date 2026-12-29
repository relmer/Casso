#include "Pch.h"

#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "FakeDiskFileIo.h"
#include "TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  IdleDevicePerformanceTests
//
//  The cost of an enhanced //e's idle storage cards: the SCSI card in slot
//  7, the UniDisk 3.5 card in slot 5, the 3.5 controller card in slot 4,
//  the ProFile card in slot 2 and the Sider card in slot 6, with no images.
//  After the cards' firmware settles, each machine runs the same guest loop,
//  which polls the keyboard as the BASIC prompt does and doesn't access the
//  cards. Each machine and
//  the machine without cards run the same cycles in turn, and the fastest of
//  each one's runs is compared, so a run slowed by the host's load doesn't
//  count.
//
//  The UniDisk 3.5's and the 3.5 controller card's 65C02s run their firmware
//  all the time, as the real ones do, and their idle loops are skipped in
//  whole passes (DeviceCpu::SetIdleLoop). IdleDeviceCpuTests counts the
//  instructions the two CPUs run. Times on a shared host vary by half from
//  run to run, so the times here are logged with a bound that fails only a
//  gross regression.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (IdleDevicePerformanceTests)
{
public:

    static constexpr uint64_t  kCycles         = 2'000'000ULL;
    static constexpr uint64_t  kSettle         = 2'000'000ULL;
    static constexpr uint64_t  kFrameCycles    = 17'030ULL;
    static constexpr int       kRuns           = 7;
    static constexpr double    kMaxRatio       = 2.0;
    static constexpr Word      kLoop           = 0x0300;


    //  The machine runs from power-on until the cards' firmware is idle,
    //  then from a loop at $0300: LDA $C000, BPL $0300.
    static void StartIdleLoop (TestMachine & machine)
    {
        static constexpr Byte  kProgram[] = { 0xAD, 0x00, 0xC0, 0x10, 0xFB };

        uint64_t  ran = 0;



        machine.PowerCycle();

        while (ran < kSettle)
        {
            ran += machine.GetRunner().RunCycles (kSettle - ran);
        }

        for (size_t i = 0; i < std::size (kProgram); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kLoop + i), kProgram[i]);
        }

        machine.GetCpu()->SetPC (kLoop);
    }


    static double TimeRun (TestMachine & machine)
    {
        LARGE_INTEGER  freq  = {};
        LARGE_INTEGER  start = {};
        LARGE_INTEGER  end   = {};



        QueryPerformanceFrequency (&freq);
        QueryPerformanceCounter (&start);

        RunFrames (machine, kCycles);

        QueryPerformanceCounter (&end);

        return (double) (end.QuadPart - start.QuadPart) / (double) freq.QuadPart;
    }


    //  The fastest run of each machine, the two run in turn. Returns the
    //  ratio of `machine`'s to `bare`'s.
    static double CompareRuns (TestMachine & bare, TestMachine & machine, double & outBare, double & outMachine)
    {
        outBare    = std::numeric_limits<double>::max();
        outMachine = std::numeric_limits<double>::max();

        StartIdleLoop (bare);
        StartIdleLoop (machine);

        for (int i = 0; i < kRuns; i++)
        {
            outBare    = std::min (outBare, TimeRun (bare));
            outMachine = std::min (outMachine, TimeRun (machine));
        }

        return outMachine / outBare;
    }


    //  The machine runs a frame's cycles at a time, as the shell runs it, so
    //  the cards catch up once a frame.
    static void RunFrames (TestMachine & machine, uint64_t cycles)
    {
        uint64_t  ran = 0;



        while (ran < cycles)
        {
            ran += machine.GetRunner().RunCycles (std::min (kFrameCycles, cycles - ran));
        }
    }


    //  The machines are on the heap, since three of them are too large for one
    //  function's stack.
    TEST_METHOD (EveryCardIdle_CostIsBounded)
    {
        FakeDiskFileIo                       bareIo;
        FakeDiskFileIo                       cardsIo;
        std::vector<TestMachine::BlockCard>  cards;
        std::unique_ptr<TestMachine>         without;
        std::unique_ptr<TestMachine>         with;
        double                               bare   = 0.0;
        double                               loaded = 0.0;
        double                               ratio  = 0.0;



        cards.push_back ({ 7, kpszAppleScsiCardDevice, std::vector<PortConfig> (AppleScsiCard::kTargets) });
        cards.push_back ({ 5, kpszLironCardDevice,     std::vector<PortConfig> (1) });
        cards.push_back ({ 4, kpszApple35CardDevice,   std::vector<PortConfig> (1) });
        cards.push_back ({ 2, kpszProFileCardDevice,   std::vector<PortConfig> (1) });
        cards.push_back ({ 6, kpszSiderCardDevice,     std::vector<PortConfig> (1) });

        cards[1].ports[0].device = kpszUniDisk35Device;
        cards[2].ports[0].device = kpszApple35DriveDevice;
        cards[3].ports[0].device = kpszProFile5Device;
        cards[4].ports[0].device = kpszSider20Device;

        without = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, std::vector<TestMachine::BlockCard>(), bareIo);
        with    = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, cards, cardsIo);

        Assert::AreEqual ((size_t) 1, with->GetRefs().lironCards.size(), L"the cards are attached");

        ratio = CompareRuns (*without, *with, bare, loaded);

        Logger::WriteMessage (std::format ("without cards {:.3f} s, with every card {:.3f} s, ratio {:.2f}\n", bare, loaded, ratio).c_str());

        for (const TestMachine::BlockCard & card : cards)
        {
            FakeDiskFileIo                       oneIo;
            std::vector<TestMachine::BlockCard>  oneCard  = { card };
            std::unique_ptr<TestMachine>         one      = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, oneCard, oneIo);
            double                               alone    = 0.0;
            double                               oneRatio = CompareRuns (*without, *one, bare, alone);



            Logger::WriteMessage (std::format ("{} alone {:.3f} s, ratio {:.2f}\n", card.device, alone, oneRatio).c_str());
        }

        Assert::IsTrue (ratio < kMaxRatio, L"the idle cards take less than twice the machine's time");
    }
};
