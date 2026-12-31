#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/DebugEventJob.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/KeyframeUnpacker.h"
#include "Debugger/Reverse/Replayer.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Shell/ScratchReplayMachine.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kClockSliceCycles = 3000;
static constexpr size_t    s_kClockSlices      = 240;
static constexpr size_t    s_kClockSampleEvery = 7;
static constexpr size_t    s_kClockShuffle     = 5;
static constexpr Word      s_kClockProgram     = 0x0800;
static constexpr Word      s_kClockPattern     = 0x0A00;
static constexpr Word      s_kClockBits        = 0x0B00;
static constexpr Word      s_kClockCount       = 0x0300;
static constexpr int       s_kClockBitCount    = 64;





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseClockTests
//
//  The no-slot clock reads the host's time, which comes from outside the
//  machine, so a replay has it only from the input journal. A //e runs a
//  loop that unlocks the clock and stores the 64 bits it reads, while the
//  fake host time moves on a second at every read. A replay's host time
//  is a different year altogether, so a replay that read it would differ
//  from the live run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReverseClockTests)
{
public:

    struct Sample
    {
        uint64_t           position = 0;
        uint64_t           cycle    = 0;
        std::vector<Byte>  state;
    };


    TEST_METHOD (ASeekBackReadsTheTimeTheLiveRunRead)
    {
        TestMachine          machine    ("Apple2e");
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        Sample               last;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        int64_t              liveReads  = 0;
        size_t               count      = 0;
        size_t               i          = 0;



        PrepareReader (machine, liveReads);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine);
        last    = TakeSample (machine);
        count   = samples.size();

        Assert::IsTrue (liveReads > 1, L"the guest must have read the clock more than once");
        Assert::AreEqual ((size_t) liveReads, CountRecords (machine, InputKind::ClockRead), L"every host time read is journaled");

        //  From here on, the host time is years away from what the run read.
        machine.GetMmu()->GetNoSlotClock()->SetTimeSource ([] { return MakeOtherTime(); });

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * s_kClockShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"a seek inside history moves");
            Assert::AreEqual<uint64_t> (sample.position, result.position, L"the seek lands on the sampled boundary");
            CheckState (sample.state, ReverseSessionRig::Save (machine), sample.position);
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
    }


    //  The heat map's, the call record's and the event logs' history is
    //  rebuilt on a scratch machine. Replayed from each keyframe, it arrives
    //  at the next keyframe the live run saved, byte for byte.
    TEST_METHOD (ARebuiltHistoryMatchesTheLiveKeyframes)
    {
        TestMachine                         machine    ("Apple2e");
        ReverseController                   controller (machine);
        DebugEventHistory                   history    (machine);
        ScratchReplayMachine                scratch;
        KeyframeUnpacker                    unpacker;
        std::vector<DebugEventBounds>       stretches;
        DebugEventJob                       job;
        std::vector<Byte>                   state;
        std::vector<Byte>                   rebuilt;
        HRESULT                             hr         = S_OK;
        int64_t                             liveReads  = 0;
        size_t                              compared   = 0;



        PrepareReader (machine, liveReads);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine);

        hr = controller.GetKeyframes().WaitForPending();
        AssertSucceeded (hr, L"WaitForPending");

        history.Attach (&controller.GetKeyframes());
        history.GetStretches (stretches);

        Assert::IsTrue (stretches.size() > 2, L"the run left history to rebuild");

        std::ranges::reverse (stretches);

        hr = history.BuildJob (stretches, job);
        AssertSucceeded (hr, L"BuildJob");

        scratch.SetMachine (machine.GetConfig(), machine.GetCurrentMachineName());

        hr = scratch.Build();
        AssertSucceeded (hr, L"Build");

        scratch.GetMachine()->GetMmu()->GetNoSlotClock()->SetTimeSource ([] { return MakeOtherTime(); });
        scratch.GetMachine()->GetHostInput().GetJournal().LoadRecords (job.inputsFrom, job.inputs);

        for (const DebugEventStretch & stretch : job.stretches)
        {
            const DebugEventStretch  * next = FindStretchAt (job, stretch.endPosition);

            if (next == nullptr)
            {
                continue;
            }

            hr = unpacker.Unpack (stretch.start, state);
            AssertSucceeded (hr, L"Unpack");

            hr = scratch.GetReplayer()->LoadFrom (state, stretch.startPosition, stretch.journalIndex);
            AssertSucceeded (hr, L"LoadFrom");

            ReplayStretch (scratch, stretch);
            rebuilt = ReverseSessionRig::Save (*scratch.GetMachine());

            hr = unpacker.Unpack (next->start, state);
            AssertSucceeded (hr, L"Unpack next");

            hr = scratch.GetReplayer()->LoadFrom (state, next->startPosition, next->journalIndex);
            AssertSucceeded (hr, L"LoadFrom next");

            CheckState (ReverseSessionRig::Save (*scratch.GetMachine()), rebuilt, stretch.endPosition);
            compared++;
        }

        Assert::IsTrue (compared > 1, L"more than one stretch rebuilt and compared");
    }


private:

    static HostTime MakeLiveTime (int64_t secondsLater)
    {
        HostTime  start;



        start.year   = 2026;
        start.month  = 12;
        start.day    = 10;
        start.hour   = 9;
        start.minute = 15;

        return HostClock::FromSeconds (HostClock::ToSeconds (start) + secondsLater, 0);
    }


    static HostTime MakeOtherTime()
    {
        HostTime  other;



        other.year = 2041;

        return other;
    }


    //  The clock's unlock pattern at $0A00, one bit to a byte; then a loop
    //  that sends it to $C300 or $C301 (address bit 0 is the bit), reads the
    //  64 register bits from $C304 into $0B00, counts the read in $0300, and
    //  starts again. The host time moves a second at each read.
    static void PrepareReader (TestMachine & machine, int64_t & reads)
    {
        static constexpr Byte  kUnlock[] = { 0xC5, 0x3A, 0xA3, 0x5C, 0xC5, 0x3A, 0xA3, 0x5C };
        static constexpr Byte  kLoop[]   =
        {
            0xA0, 0x00,             // 0800  LDY #$00
            0xBE, 0x00, 0x0A,       // 0802  LDX $0A00,Y
            0xBD, 0x00, 0xC3,       // 0805  LDA $C300,X  send bit X
            0xC8,                   // 0808  INY
            0xC0, 0x40,             // 0809  CPY #$40
            0xD0, 0xF5,             // 080B  BNE $0802
            0xA0, 0x00,             // 080D  LDY #$00
            0xAD, 0x04, 0xC3,       // 080F  LDA $C304    read a bit
            0x29, 0x01,             // 0812  AND #$01
            0x99, 0x00, 0x0B,       // 0814  STA $0B00,Y
            0xC8,                   // 0817  INY
            0xC0, 0x40,             // 0818  CPY #$40
            0xD0, 0xF3,             // 081A  BNE $080F
            0xEE, 0x00, 0x03,       // 081C  INC $0300
            0x4C, 0x00, 0x08,       // 081F  JMP $0800
        };
        size_t  i = 0;



        machine.GetMmu()->GetNoSlotClock()->SetTimeSource ([&reads] { return MakeLiveTime (reads++); });
        machine.PowerCycle();

        for (i = 0; i < (size_t) s_kClockBitCount; i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kClockPattern + i), static_cast<Byte> ((kUnlock[i / 8] >> (i % 8)) & 1));
        }

        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (s_kClockProgram + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (s_kClockProgram);
    }


    static std::vector<Sample> RecordSession (TestMachine & machine)
    {
        std::vector<Sample>  samples;
        size_t               slice   = 0;



        for (slice = 0; slice < s_kClockSlices; slice++)
        {
            if (slice % s_kClockSampleEvery == 0)
            {
                samples.push_back (TakeSample (machine));
            }

            machine.GetRunner().RunCycles (s_kClockSliceCycles);
        }

        Assert::IsTrue (machine.GetMemoryBus().ReadByte (s_kClockCount) > 1, L"the guest read the clock more than once");
        Assert::AreNotEqual<Byte> (0, machine.GetMemoryBus().ReadByte (s_kClockBits + kYearLowBit), L"the guest read a year from the clock");

        return samples;
    }


    //  The replay of one stretch, from its keyframe to its end.
    static void ReplayStretch (ScratchReplayMachine & scratch, const DebugEventStretch & stretch)
    {
        ReplayTarget  target;
        ReplayReport  report;
        HRESULT       hr      = S_OK;



        target.position = stretch.endPosition;
        target.cycle    = UINT64_MAX;

        hr = scratch.GetReplayer()->RunTo (target, stretch.endPosition, nullptr, report);
        AssertSucceeded (hr, L"RunTo");

        Assert::AreEqual (stretch.endPosition, scratch.GetMachine()->GetRunner().GetPosition(), L"the replay reaches the stretch's end");
    }


    static const DebugEventStretch * FindStretchAt (const DebugEventJob & job, uint64_t position)
    {
        for (const DebugEventStretch & stretch : job.stretches)
        {
            if (stretch.startPosition == position)
            {
                return &stretch;
            }
        }

        return nullptr;
    }


    static Sample TakeSample (MachineHost & machine)
    {
        Sample  sample;



        sample.position = machine.GetRunner().GetPosition();
        sample.cycle    = machine.GetCpu()->GetTotalCycles();
        sample.state    = ReverseSessionRig::Save (machine);

        return sample;
    }


    static size_t CountRecords (MachineHost & machine, InputKind kind)
    {
        const InputJournal  & journal = machine.GetHostInput().GetJournal();
        size_t                count   = 0;
        size_t                i       = 0;



        for (i = journal.GetBeginIndex(); i < journal.GetEndIndex(); i++)
        {
            count += journal.GetRecord (i).kind == kind ? 1 : 0;
        }

        return count;
    }


    static void CheckState (const std::vector<Byte> & expected, const std::vector<Byte> & actual, uint64_t position)
    {
        size_t  size  = std::min (expected.size(), actual.size());
        size_t  first = 0;



        Assert::AreEqual (expected.size(), actual.size(), std::format (L"state size at position {}", position).c_str());

        while (first < size && expected[first] == actual[first])
        {
            first++;
        }

        Assert::AreEqual (size, first, std::format (L"the replayed state at position {} differs from live first at byte {}", position, first).c_str());
    }


    //  The year register is the last byte; 2026 is BCD $26, so its bit 1 is set.
    static constexpr int  kYearLowBit = 7 * 8 + 1;
};
