#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "Core/MachineConfig.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kThunderSliceCycles = 3000;
static constexpr size_t    s_kThunderSlices      = 120;
static constexpr size_t    s_kThunderSampleEvery = 7;
static constexpr size_t    s_kThunderShuffle     = 5;
static constexpr Word      s_kThunderProgram     = 0x0800;
static constexpr Word      s_kThunderText        = 0x0310;





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseThunderClockTests
//
//  A ThunderClock reads the host's time, which comes from outside the
//  machine, so a replay has it only from the input journal. A //e with cards
//  in slots 2 and 4 runs a loop that has each card copy the time and stores
//  both texts in memory, while each card's fake host time moves on a minute
//  at every read. A replay's host time is in a different year, month and
//  hour, so a replay that read it would differ from the live run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReverseThunderClockTests)
{
public:

    struct Sample
    {
        uint64_t           position = 0;
        uint64_t           cycle    = 0;
        uint64_t           checksum = 0;
        std::vector<Byte>  text;
    };


    TEST_METHOD (ASeekBackReadsTheTimesTheLiveRunRead)
    {
        TestMachine          machine    ("Apple2e", TestMachine::Slots::Empty, AddClocks);
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        Sample               last;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        int64_t              reads      = 0;
        size_t               count      = 0;
        size_t               slice      = 0;
        size_t               i          = 0;



        PrepareReader (machine, reads);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        for (slice = 0; slice < s_kThunderSlices; slice++)
        {
            if (slice % s_kThunderSampleEvery == 0)
            {
                samples.push_back (TakeSample (machine));
            }

            machine.GetRunner().RunCycles (s_kThunderSliceCycles);
        }

        last  = TakeSample (machine);
        count = samples.size();

        Assert::IsTrue   (reads > 2, L"the guest must have read each clock more than once");
        Assert::AreEqual ((size_t) reads, CountClockRecords (machine), L"every host time read is journaled");
        Assert::IsTrue   (samples[count / 2].text != last.text, L"the time moved on during the run");

        for (ThunderClockCard * clock : machine.GetRefs().thunderClocks)
        {
            clock->SetTimeSource ([] { return MakeOtherTime(); });
        }

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * s_kThunderShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"a seek inside history moves");
            CheckSample (sample, TakeSample (machine));
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckSample (last, TakeSample (machine));
    }


private:

    static void AddClocks (MachineConfig & config, MachineBuildServices &)
    {
        for (int number : { 2, 4 })
        {
            SlotConfig  slot;



            slot.slot   = number;
            slot.device = kpszThunderClockDevice;

            config.slots.push_back (slot);
        }
    }


    static HostTime MakeLiveTime (int64_t minutesLater)
    {
        static constexpr int64_t  kSecondsPerMinute = 60;
        HostTime                  start;



        start.year   = 2026;
        start.month  = 12;
        start.day    = 10;
        start.hour   = 9;
        start.minute = 15;

        return HostClock::FromSeconds (HostClock::ToSeconds (start) + minutesLater * kSecondsPerMinute, 0);
    }


    static HostTime MakeOtherTime()
    {
        HostTime  other;



        other.year = 2041;

        return other;
    }


    //  A loop that writes to each card, which copies the time to its I/O
    //  locations, and stores the first card's text at $0310 and the second's
    //  at $0320.
    static void PrepareReader (TestMachine & machine, int64_t & reads)
    {
        static constexpr Byte  kLoop[] =
        {
            0x8D, 0xA0, 0xC0,       // 0800  STA $C0A0    slot 2 copies the time
            0x8D, 0xC0, 0xC0,       // 0803  STA $C0C0    slot 4 copies the time
            0xA2, 0x0E,             // 0806  LDX #$0E
            0xBD, 0xA0, 0xC0,       // 0808  LDA $C0A0,X
            0x9D, 0x10, 0x03,       // 080B  STA $0310,X
            0xBD, 0xC0, 0xC0,       // 080E  LDA $C0C0,X
            0x9D, 0x20, 0x03,       // 0811  STA $0320,X
            0xCA,                   // 0814  DEX
            0x10, 0xF1,             // 0815  BPL $0808
            0x4C, 0x00, 0x08,       // 0817  JMP $0800
        };
        size_t  i = 0;



        Assert::AreEqual ((size_t) 2, machine.GetRefs().thunderClocks.size(), L"both cards");

        for (ThunderClockCard * clock : machine.GetRefs().thunderClocks)
        {
            clock->SetTimeSource ([&reads] { return MakeLiveTime (reads++); });
        }

        machine.PowerCycle();

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kThunderProgram + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (s_kThunderProgram);
    }


    static Sample TakeSample (MachineHost & machine)
    {
        static constexpr Word  kTextBytes = 0x20;
        Sample                 sample;
        Word                   i          = 0;



        sample.position = machine.GetRunner().GetPosition();
        sample.cycle    = machine.GetCpu()->GetTotalCycles();
        sample.checksum = ReverseSessionRig::Checksum (machine);

        for (i = 0; i < kTextBytes; i++)
        {
            sample.text.push_back (machine.GetMemoryBus().ReadByte (static_cast<Word> (s_kThunderText + i)));
        }

        return sample;
    }


    static size_t CountClockRecords (MachineHost & machine)
    {
        const InputJournal  & journal = machine.GetHostInput().GetJournal();
        size_t                count   = 0;
        size_t                i       = 0;



        for (i = journal.GetBeginIndex(); i < journal.GetEndIndex(); i++)
        {
            count += journal.GetRecord (i).kind == InputKind::ClockRead ? 1 : 0;
        }

        return count;
    }


    static void CheckSample (const Sample & expected, const Sample & actual)
    {
        Assert::AreEqual (expected.position, actual.position, L"the seek lands on the sampled boundary");
        Assert::IsTrue   (expected.text == actual.text, std::format (L"the times read by position {}", expected.position).c_str());
        Assert::AreEqual (expected.checksum, actual.checksum, std::format (L"the machine's state at position {}", expected.position).c_str());
    }
};
