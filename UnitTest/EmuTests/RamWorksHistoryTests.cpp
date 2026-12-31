#include "Pch.h"

#include "HResultAssert.h"
#include "EmuTests/ReverseSessionRig.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksHistoryTests
//
//  A machine with a RamWorks: its whole state in a second machine, and its
//  banks and selected bank after a replay from a keyframe.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RamWorksHistoryTests)
{
public:

    static constexpr int       kSmallKB    = 256;
    static constexpr int       kLargestKB  = 3072;
    static constexpr Word      kProgram    = 0x0800;
    static constexpr uint64_t  kStartRun   = 200'000;
    static constexpr uint64_t  kLaterRun   = 100'000;


    TEST_METHOD (AStateWithAllBanksContinuesInAnotherMachine)
    {
        TestMachine        saved  ("Apple2eEnhanced", TestMachine::Slots::Empty, AddCard<kLargestKB>);
        TestMachine        loaded ("Apple2eEnhanced", TestMachine::Slots::Empty, AddCard<kLargestKB>);
        std::vector<Byte>  state;
        HRESULT            hr     = S_OK;



        PrepareWriter (saved, 0x77);
        saved.GetRunner().RunCycles (kStartRun);
        state = ReverseSessionRig::Save (saved);

        loaded.PowerCycle();

        {
            StateReader  reader (state);



            hr = loaded.GetStateStream().LoadState (reader);
            AssertSucceeded (hr, L"LoadState");
        }

        Assert::IsTrue (state == ReverseSessionRig::Save (loaded), L"the loaded state saves the same bytes");

        saved.GetRunner().RunCycles  (kLaterRun);
        loaded.GetRunner().RunCycles (kLaterRun);

        Assert::IsTrue (ReverseSessionRig::Save (saved) == ReverseSessionRig::Save (loaded), L"both machines run the same from there");
    }


    //  A guest loop writes a counter to one bank after another, so the banks
    //  and the selected bank change in every keyframe. After a seek back to
    //  each sample, the machine's state matches the live state there.
    TEST_METHOD (ASeekBackRestoresTheBanks)
    {
        static constexpr uint64_t  kSliceCycles = 3000;
        static constexpr size_t    kSlices      = 120;
        static constexpr size_t    kSampleEvery = 7;
        static constexpr size_t    kShuffle     = 5;

        struct Sample
        {
            uint64_t  cycle    = 0;
            uint64_t  checksum = 0;
            Byte      bank     = 0;
        };

        TestMachine          machine    ("Apple2e", TestMachine::Slots::Empty, AddCard<kSmallKB>);
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        std::set<Byte>       banks;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               count      = 0;



        PrepareWriter (machine, 0x03);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        for (size_t i = 0; i <= kSlices; i++)
        {
            if (i % kSampleEvery == 0 || i == kSlices)
            {
                samples.push_back ({ machine.GetCpu()->GetTotalCycles(), ReverseSessionRig::Checksum (machine), machine.GetMmu()->GetAuxBank() });
                banks.insert (samples.back().bank);
            }

            if (i < kSlices)
            {
                machine.GetRunner().RunCycles (kSliceCycles);
            }
        }

        Assert::IsTrue (banks.size() > 1, L"the samples are in different banks");

        //  The last sample is the live end.
        count = samples.size() - 1;

        for (size_t i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * kShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue        (result.outcome == ReverseOutcome::Moved, L"a seek inside history moves");
            Assert::AreEqual<int> (sample.bank, machine.GetMmu()->GetAuxBank(), L"the selected bank");
            Assert::AreEqual      (sample.checksum, ReverseSessionRig::Checksum (machine), std::format (L"the state at cycle {}", sample.cycle).c_str());
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");
        Assert::AreEqual (samples.back().checksum, ReverseSessionRig::Checksum (machine), L"the state at the live end");
    }


private:

    template <int kMemoryKB>
    static void AddCard (MachineConfig & config, MachineBuildServices &)
    {
        config.auxCard     = kpszRamWorksDevice;
        config.auxMemoryKB = kMemoryKB;
    }


    //  RAMWRT is on, so each write to $6000 is to the selected bank. The
    //  counter in the zero page is in main memory. `bankMask` limits the bank
    //  numbers the program selects.
    static void PrepareWriter (TestMachine & machine, Byte bankMask)
    {
        const Byte  loop[] =
        {
            0x8D, 0x05, 0xC0,           // 0800  STA $C005    RAMWRT on
            0xE6, 0x10,                 // 0803  INC $10
            0xD0, 0x02,                 // 0805  BNE $0809
            0xE6, 0x11,                 // 0807  INC $11
            0xA5, 0x10,                 // 0809  LDA $10
            0x29, bankMask,             // 080B  AND #mask
            0x8D, 0x73, 0xC0,           // 080D  STA $C073
            0xA6, 0x11,                 // 0810  LDX $11
            0xA5, 0x10,                 // 0812  LDA $10
            0x9D, 0x00, 0x60,           // 0814  STA $6000,X
            0x4C, 0x03, 0x08,           // 0817  JMP $0803
        };



        machine.PowerCycle();

        for (size_t i = 0; i < sizeof (loop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kProgram + i), loop[i]);
        }

        machine.GetCpu()->SetPC (kProgram);
    }
};
