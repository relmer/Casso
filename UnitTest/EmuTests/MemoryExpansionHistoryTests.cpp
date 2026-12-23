#include "Pch.h"

#include "HResultAssert.h"
#include "EmuTests/ReverseSessionRig.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionHistoryTests
//
//  A replay from a keyframe has the memory of the memory expansion card as the
//  live run had it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionHistoryTests)
{
public:

    static constexpr int   kSlot    = 4;
    static constexpr int   kSmallKB = 256;
    static constexpr Word  kProgram = 0x0800;
    static constexpr Word  kCounter = 0x0300;


    //  A guest loop writes a counter to the card and reads the next byte, so
    //  the memory changes in every keyframe. After a seek back to each
    //  sample, the machine's state matches the live state there.
    TEST_METHOD (ASeekBackRestoresTheMemory)
    {
        static constexpr uint64_t  kSliceCycles = 3000;
        static constexpr size_t    kSlices      = 120;
        static constexpr size_t    kSampleEvery = 7;
        static constexpr size_t    kShuffle     = 5;

        struct Sample
        {
            uint64_t  position = 0;
            uint64_t  cycle    = 0;
            uint64_t  checksum = 0;
        };

        TestMachine          machine    ("Apple2e", TestMachine::Slots::Empty, AddCard);
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               count      = 0;
        size_t               i          = 0;



        PrepareWriter (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        for (i = 0; i <= kSlices; i++)
        {
            if (i % kSampleEvery == 0 || i == kSlices)
            {
                samples.push_back ({ machine.GetRunner().GetPosition(), machine.GetCpu()->GetTotalCycles(), ReverseSessionRig::Checksum (machine) });
            }

            if (i < kSlices)
            {
                machine.GetRunner().RunCycles (kSliceCycles);
            }
        }

        Assert::AreNotEqual<Byte> (0, machine.GetMemoryBus().ReadByte (kCounter), L"the guest wrote to the card");

        //  The last sample is the live end.
        count = samples.size() - 1;

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * kShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"a seek inside history moves");
            Assert::AreEqual (sample.position, result.position, L"the seek lands on the sampled boundary");
            Assert::AreEqual (sample.checksum, ReverseSessionRig::Checksum (machine), std::format (L"the state at position {}", sample.position).c_str());
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");
        Assert::AreEqual (samples.back().checksum, ReverseSessionRig::Checksum (machine), L"the state at the live end");
    }


private:

    static void AddCard (MachineConfig & config, MachineBuildServices &)
    {
        SlotConfig  slot;



        slot.slot     = kSlot;
        slot.device   = kpszMemoryExpansionDevice;
        slot.memoryKB = kSmallKB;

        config.slots.push_back (slot);
    }


    static void PrepareWriter (TestMachine & machine)
    {
        static constexpr Byte  kLoop[] =
        {
            0xAD, 0x00, 0xC4,       // 0800  LDA $C400    registers on
            0xEE, 0x00, 0x03,       // 0803  INC $0300
            0xAD, 0x00, 0x03,       // 0806  LDA $0300
            0x8D, 0xC3, 0xC0,       // 0809  STA $C0C3    write, and add 1 to the address
            0xAD, 0xC3, 0xC0,       // 080C  LDA $C0C3    read the next byte
            0x8D, 0x01, 0x03,       // 080F  STA $0301
            0x4C, 0x03, 0x08,       // 0812  JMP $0803
        };
        size_t  i = 0;



        machine.PowerCycle();

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kProgram + i), kLoop[i]);
        }

        machine.GetMemoryBus().WriteByte (kCounter, 0);
        machine.GetCpu()->SetPC (kProgram);
    }
};
