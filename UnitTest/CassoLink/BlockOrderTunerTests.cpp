#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Host/BlockOrderTuner.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOrderTunerTests
//
//  The order a run's blocks are read or written in: each step once for a
//  3.5-inch unit, then the fastest, and each step's order on a track.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockOrderTunerTests)
{
public:

    using Direction = BlockOrderTuner::Direction;

    static constexpr Byte      kRun       = 12;
    static constexpr uint32_t  kDisk      = 1600;
    static constexpr uint32_t  kZone1     = 16 * 24;            // track 16's first block, 12 to a side in zone 0
    static constexpr uint32_t  kZone2     = kZone1 + 16 * 22;   // track 32's, 10 to a side

    static CassoLinkBlockDevice  MakeDevice (uint32_t blocks = kDisk, Byte runBlocks = 19)
    {
        CassoLinkBlockDevice  device;



        device.slot      = 5;
        device.unit      = 1;
        device.blocks    = blocks;
        device.runBlocks = runBlocks;

        return device;
    }

    //  The unit's first run, then each step used once, fastest having the
    //  shortest time.
    static void  RunEachStep (BlockOrderTuner & tuner, const CassoLinkBlockDevice & device, Direction direction, Byte fastest)
    {
        tuner.Record (device, kRun, direction, tuner.GetOrder (device, 0, kRun, direction).step, 1);

        for (Byte next : BlockOrderTuner::kSteps)
        {
            Byte  step = tuner.GetOrder (device, 0, kRun, direction).step;



            Assert::AreEqual<int> (next, step, L"the next step with no time");
            tuner.Record (device, kRun, direction, step, (step == fastest ? 60'000 : 90'000) * kRun);
        }
    }

    static std::wstring  FormatOrder (const std::vector<Byte> & order)
    {
        std::wstring  text;



        for (Byte each : order)
        {
            text += std::format (L"{} ", each);
        }

        return text;
    }



    TEST_METHOD (GetOrder_UsesEachStepOnce_ThenTheFastest)
    {
        BlockOrderTuner       tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        RunEachStep (tuner, device, Direction::Read, 4);

        Assert::AreEqual<int> (4, tuner.GetOrder (device, 0,      kRun, Direction::Read).step);
        Assert::AreEqual<int> (4, tuner.GetOrder (device, kZone1, 11,   Direction::Read).step, L"another zone");
        Assert::AreEqual<int> (4, tuner.GetOrder (device, 0,      2,    Direction::Read).step, L"a short run");
    }



    //  The fastest step in the trials is slower in later runs than the next.
    TEST_METHOD (Record_ALaterSlowRun_ChangesTheStep)
    {
        BlockOrderTuner       tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        RunEachStep (tuner, device, Direction::Write, 5);
        tuner.Record (device, kRun, Direction::Write, 5, 61'000 * kRun);
        Assert::AreEqual<int> (5, tuner.GetOrder (device, 0, kRun, Direction::Write).step, L"about the same time");

        tuner.Record (device, kRun, Direction::Write, 5, 150'000 * kRun);
        Assert::AreNotEqual<int> (5, tuner.GetOrder (device, 0, kRun, Direction::Write).step, L"an average past the others' times");
    }



    TEST_METHOD (GetOrder_TimesReadsAndWritesApart)
    {
        BlockOrderTuner       tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        RunEachStep (tuner, device, Direction::Read,  4);
        RunEachStep (tuner, device, Direction::Write, 6);

        Assert::AreEqual<int> (4, tuner.GetOrder (device, 0, kRun, Direction::Read).step);
        Assert::AreEqual<int> (6, tuner.GetOrder (device, 0, kRun, Direction::Write).step);
    }



    TEST_METHOD (GetOrder_IsNone_ForOneBlock_AnotherSize_ALongRun_OrAModuleWithNoRuns)
    {
        BlockOrderTuner  tuner;



        Assert::IsTrue (tuner.GetOrder (MakeDevice(),         0,  1,    Direction::Read).blocks.empty());
        Assert::IsTrue (tuner.GetOrder (MakeDevice (65535),   0,  kRun, Direction::Read).blocks.empty(), L"a hard disk");
        Assert::IsTrue (tuner.GetOrder (MakeDevice(),         0,  20,   Direction::Read).blocks.empty(), L"more blocks than a run");
        Assert::IsTrue (tuner.GetOrder (MakeDevice(),         20, kRun, Direction::Read).blocks.empty(), L"a run across two tracks");
        Assert::IsTrue (tuner.GetOrder (MakeDevice (kDisk, 0), 0, kRun, Direction::Read).blocks.empty(), L"a module that sends each block as it reads it");
    }



    //  A short run has an order, but its time isn't used.
    TEST_METHOD (Record_PassesOverAShortRun)
    {
        static constexpr Byte  kShort = BlockOrderTuner::kMinTrialBlocks - 1;

        BlockOrderTuner       tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        tuner.Record (device, kRun,   Direction::Read, BlockOrderTuner::kSteps[0], 1'000);
        tuner.Record (device, kShort, Direction::Read, BlockOrderTuner::kSteps[0], 1'000);

        Assert::AreEqual (kShort, (Byte) tuner.GetOrder (device, 0, kShort, Direction::Read).blocks.size());
        Assert::AreEqual (BlockOrderTuner::kSteps[0], tuner.GetOrder (device, 0, kRun, Direction::Read).step, L"the first step has no time");
    }



    //  Sectors are two places apart on the track, so with 12 a side, places 0
    //  to 11 are sectors 0, 6, 1, 7, 2, 8, 3, 9, 4, 10, 5 and 11.
    TEST_METHOD (MakeOrder_FollowsTheTrack)
    {
        std::vector<Byte>  twelve = BlockOrderTuner::MakeOrder (0,      12, kDisk, 5);
        std::vector<Byte>  ten    = BlockOrderTuner::MakeOrder (kZone2, 10, kDisk, 5);



        Assert::IsTrue (twelve == std::vector<Byte> { 0, 8, 5, 7, 4, 6, 3, 11, 2, 10, 1, 9 }, FormatOrder (twelve).c_str());
        Assert::IsTrue (ten    == std::vector<Byte> { 0, 7, 5, 3, 1, 8, 6, 4, 2, 9 },         FormatOrder (ten).c_str());
    }



    TEST_METHOD (MakeOrder_HasEachBlockOnce_AndOneSideAheadOfTheOther)
    {
        static constexpr uint32_t  kLastTrack = kDisk - 16;

        for (Byte step : BlockOrderTuner::kSteps)
        {
            std::vector<Byte>  order  = BlockOrderTuner::MakeOrder (kLastTrack, 16, kDisk, step);
            std::vector<Byte>  sorted = order;



            std::ranges::sort (sorted);

            for (size_t each = 0; each < sorted.size(); each++)
            {
                Assert::AreEqual (each, (size_t) sorted[each], FormatOrder (order).c_str());
                Assert::AreEqual (each < 8, order[each] < 8,   FormatOrder (order).c_str());
            }

            Assert::AreEqual ((size_t) 16, order.size());
        }
    }
};
