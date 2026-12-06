#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Host/BlockStrideTuner.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStrideTunerTests
//
//  The stride a run's blocks are read at: each stride once in each zone of a
//  3.5-inch disk, then the fastest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockStrideTunerTests)
{
public:

    static constexpr Byte      kRun       = 12;
    static constexpr uint32_t  kZone1     = 16 * 24;   // track 16's first block, 12 to a side in zone 0

    static CassoLinkBlockDevice  MakeDevice (uint32_t blocks = 1600, Byte runBlocks = 20)
    {
        CassoLinkBlockDevice  device;



        device.slot      = 5;
        device.unit      = 1;
        device.blocks    = blocks;
        device.runBlocks = runBlocks;

        return device;
    }

    //  Each stride used once, at the times given for each, in order.
    static void  RunEachStride (BlockStrideTuner & tuner, const CassoLinkBlockDevice & device, uint32_t first, std::array<uint64_t, 5> usPerBlock)
    {
        for (Byte next = 1; next <= BlockStrideTuner::kMaxStride; next++)
        {
            Byte  stride = tuner.GetStride (device, first, kRun);



            Assert::AreEqual<int> (next, stride, L"the next stride with no time");
            tuner.Record (device, first, kRun, stride, usPerBlock[next - 1] * kRun);
        }
    }



    TEST_METHOD (GetStride_UsesEachStrideOnce_ThenTheFastest)
    {
        BlockStrideTuner      tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        RunEachStride (tuner, device, 0, { 120'000, 60'000, 30'000, 25'000, 40'000 });

        Assert::AreEqual<int> (4, tuner.GetStride (device, 0, kRun));
        Assert::AreEqual<int> (4, tuner.GetStride (device, 24, kRun), L"the same zone");
    }



    //  Zones turn at different speeds, so each zone's strides are timed apart.
    TEST_METHOD (GetStride_TimesEachZoneApart)
    {
        BlockStrideTuner      tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        RunEachStride (tuner, device, 0, { 120'000, 60'000, 30'000, 25'000, 40'000 });

        Assert::AreEqual<int> (1, tuner.GetStride (device, kZone1, kRun), L"zone 1's first trial");
    }



    TEST_METHOD (GetStride_IsOne_ForAShortRun_AnotherSize_OrAModuleWithNoRuns)
    {
        BlockStrideTuner  tuner;



        Assert::AreEqual<int> (1, tuner.GetStride (MakeDevice(), 0, BlockStrideTuner::kMinTrialBlocks - 1));
        Assert::AreEqual<int> (1, tuner.GetStride (MakeDevice (65535), 0, kRun), L"a hard disk");
        Assert::AreEqual<int> (1, tuner.GetStride (MakeDevice (1600, 0), 0, kRun), L"a module that sends each block as it reads it");
    }



    //  A run too short for a trial doesn't count as one.
    TEST_METHOD (Record_PassesOverAShortRun)
    {
        BlockStrideTuner      tuner;
        CassoLinkBlockDevice  device = MakeDevice();



        tuner.Record (device, 0, BlockStrideTuner::kMinTrialBlocks - 1, 1, 1'000);

        Assert::AreEqual<int> (1, tuner.GetStride (device, 0, kRun), L"stride 1 has no time");
    }
};
