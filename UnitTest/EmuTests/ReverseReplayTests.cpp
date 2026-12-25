#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kReplaySliceCycles = 3000;
static constexpr size_t    s_kReplaySlices      = 400;
static constexpr size_t    s_kReplaySampleEvery = 9;
static constexpr size_t    s_kReplayShuffle     = 7;





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseReplayTests
//
//  Determinism: a scripted session with keys, paddle moves, disk reads, guest
//  disk writes and Mockingboard writes is recorded live, with the whole
//  machine saved at many instruction boundaries. Seeking back to each of
//  them, in a scattered order, must give back exactly the bytes that were
//  live there: CPU, every RAM bank, every device and the disk's track bits.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReverseReplayTests)
{
public:

    struct Sample
    {
        uint64_t           position = 0;
        uint64_t           cycle    = 0;
        std::vector<Byte>  state;
    };


    TEST_METHOD (SeekingBackGivesTheLiveMachineAtEverySample)
    {
        TestMachine          machine    ("Apple2e");
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        Sample               last;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               count      = 0;
        size_t               i          = 0;



        ReverseSessionRig::Prepare (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
        AssertSucceeded (hr, L"Start");

        samples = RecordSession (machine);
        last    = TakeSample (machine);
        count   = samples.size();

        CheckSessionCoverage (machine, controller);
        Assert::IsTrue (count > 0, L"the session must have taken samples");

        for (i = 0; i < count; i++)
        {
            const Sample  & sample = samples[(i * s_kReplayShuffle) % count];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"a seek inside history moves");
            Assert::AreEqual<uint64_t> (sample.position, result.position, L"the seek lands on the sampled boundary");
            CheckState (sample.state, ReverseSessionRig::Save (machine), sample.position);
            Assert::IsTrue (controller.GetSpan().IsInHistory(), L"behind the live end, the machine is in history");
        }

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        Assert::AreEqual<uint64_t> (last.position, result.position, L"a seek past the end stops at the live end");
        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
        Assert::IsFalse (controller.GetSpan().IsInHistory(), L"at the live end the machine is live again");
    }


    //  A //c writes twice with its head between two tracks, and each write
    //  trims a stretch of the track beside it. A seek to before both and a run
    //  forward to the live end trims the same bits.
    TEST_METHOD (TwoWritesOnA2cTrimTheSameAfterARewind)
    {
        constexpr Word                   kPhases       = 0xC0E0;
        constexpr int                    kPhaseOrder[] = { 1, 2, 3, 0, 1 };
        constexpr int                    kHalfTrack    = 10;
        constexpr int                    kTrackBeside  = 2;
        constexpr size_t                 kTrims        = 2;
        constexpr size_t                 kMaxSlices    = 100;
        TestMachine                      machine    ("Apple2c");
        ReverseController                controller (machine);
        Disk2Controller                * drives     = machine.GetRefs().diskController;
        const DiskImage                * disk       = nullptr;
        Sample                           last;
        ReverseResult                    result;
        std::vector<Byte>                before;
        std::vector<Byte>                beside;
        std::vector<Byte>                live;
        uint64_t                         start      = 0;
        size_t                           trims      = 0;
        size_t                           slice      = 0;
        HRESULT                          hr         = S_OK;



        ReverseSessionRig::Prepare (machine);
        disk = machine.GetDiskStore().GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);

        drives->Read (kPhases + 9);

        for (int phase : kPhaseOrder)
        {
            drives->Read (static_cast<Word> (kPhases + phase * 2 + 1));
            drives->Read (static_cast<Word> (kPhases + phase * 2));
        }

        Assert::AreEqual (kHalfTrack, drives->GetDrive (0).GetEngine().GetCurrentTrack(), L"the head is between two tracks");

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (s_kReplaySliceCycles);

        start  = machine.GetCpu()->GetTotalCycles();
        before = disk->GetTrackBits (kTrackBeside);
        beside = before;

        for (slice = 0; slice < kMaxSlices && trims < kTrims; slice++)
        {
            machine.GetRunner().RunCycles (s_kReplaySliceCycles);

            trims += disk->GetTrackBits (kTrackBeside) == beside ? 0 : 1;
            beside = disk->GetTrackBits (kTrackBeside);
        }

        Assert::AreEqual (kTrims, trims, L"two writes trimmed the track beside them");

        last = TakeSample (machine);
        live = beside;

        hr = controller.GetSeeker().SeekToCycle (start, result);
        AssertSucceeded (hr, L"SeekToCycle before the writes");

        disk = machine.GetDiskStore().GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);
        Assert::IsTrue (before == disk->GetTrackBits (kTrackBeside), L"the rewind undid both trims");

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        Assert::AreEqual<uint64_t> (last.position, result.position);
        Assert::IsTrue (live == disk->GetTrackBits (kTrackBeside), L"the replay trimmed the same bits");
        CheckState (last.state, ReverseSessionRig::Save (machine), last.position);
    }


    //  Replaying forward from the oldest keyframe to the live end reaches every
    //  keyframe, each checked against its checksum.
    TEST_METHOD (ReplayFromTheFirstKeyframeMatchesEveryKeyframe)
    {
        TestMachine        machine    ("Apple2e");
        ReverseController  controller (machine);
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        size_t             keyframes  = 0;



        ReverseSessionRig::Prepare (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine);
        keyframes = controller.GetKeyframes().GetArena().GetCount();

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition oldest");

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"no keyframe may diverge");
        Assert::AreEqual (keyframes + 1, controller.GetKeyframes().GetArena().GetCount(), L"every keyframe survives the replay, and there is one at live");
        Assert::IsFalse (controller.GetSpan().IsInHistory());
    }


    //  A keyframe whose stored state is not what the machine had: replaying
    //  forward across it must notice, cut history at the keyframe before it,
    //  and leave the machine live there.
    TEST_METHOD (ACorruptedKeyframeIsCaughtAndHistoryIsCut)
    {
        TestMachine                     machine    ("Apple2e");
        ReverseController               controller (machine);
        KeyframeStore                 & store      = controller.GetKeyframes();
        std::vector<KeyframeInfo>       infos;
        std::vector<std::vector<Byte>>  states;
        ReverseResult                   result;
        HRESULT                         hr         = S_OK;
        size_t                          bad        = 0;
        size_t                          i          = 0;



        ReverseSessionRig::Prepare (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        RecordSession (machine);

        Assert::IsTrue (store.GetArena().GetCount() >= 6, L"the session must span several keyframes");

        bad = 2;

        for (i = bad; i < store.GetArena().GetCount(); i++)
        {
            infos.push_back (store.GetArena().GetInfo (i));
            states.emplace_back();

            hr = store.Restore (i, states.back());
            AssertSucceeded (hr, L"Restore");
        }

        // Flip one byte of RAM in the bad keyframe, keep the rest intact.
        states[0][states[0].size() / 4] ^= 0x5A;

        hr = store.TruncateAfter (store.GetArena().GetInfo (bad - 1).cycle);
        AssertSucceeded (hr, L"TruncateAfter");

        for (i = 0; i < infos.size(); i++)
        {
            hr = store.Add (infos[i].position, infos[i].cycle, infos[i].journalIndex, states[i]);
            AssertSucceeded (hr, L"Add");
        }

        // A seek loads the keyframe at or before its target, so it reaches
        // no keyframe; the first step back into the stretch before the bad
        // one replays the whole stretch to build its table, and reaches it.
        hr = controller.GetSeeker().SeekToPosition (store.GetArena().GetInfo (bad).position - 1, result);
        AssertSucceeded (hr, L"SeekToPosition before the bad keyframe");
        Assert::IsTrue (result.outcome == ReverseOutcome::Moved, L"nothing is crossed yet");

        hr = controller.GetStepper().StepBack (result);
        AssertSucceeded (hr, L"StepBack into the stretch before the bad keyframe");

        Assert::IsTrue (result.outcome == ReverseOutcome::HistoryCut, L"the replay must catch the bad keyframe");
        Assert::AreEqual (bad, store.GetArena().GetCount(), L"history is cut after the last good keyframe");
        Assert::AreEqual<uint64_t> (store.GetArena().GetInfo (bad - 1).position, machine.GetRunner().GetPosition(), L"the machine is at the last good keyframe");
        Assert::AreEqual (store.GetArena().GetInfo (bad - 1).journalIndex, machine.GetHostInput().GetJournal().GetEndIndex(), L"the inputs after it are dropped");
        Assert::IsTrue (store.DoesStateMatch (bad - 1, ReverseSessionRig::Save (machine)), L"in that keyframe's state");
        Assert::IsFalse (controller.GetSpan().IsInHistory(), L"and live there");
    }


    //  What recording costs at full speed: the same guest loop for the same
    //  emulated time without history, then with it at the default settings,
    //  one keyframe every ten frames and nothing per instruction. Logged
    //  rather than asserted; the numbers mean something in Release.
    TEST_METHOD (RecordingCostIsLogged)
    {
        constexpr uint64_t  kFrames    = 300;
        TestMachine         plain      ("Apple2e");
        TestMachine         recorded   ("Apple2e");
        ReverseController   controller (recorded);
        double              plainUs    = 0;
        double              recordedUs = 0;
        double              seconds    = static_cast<double> (kFrames * KeyframeSettings::kFrameCycles) / kClockHz;
        HRESULT             hr         = S_OK;



        ReverseSessionRig::Prepare (plain);
        plainUs = TimeFrames (plain, kFrames);

        ReverseSessionRig::Prepare (recorded);

        hr = controller.Start (ReverseSettings());
        AssertSucceeded (hr, L"Start");

        recordedUs = TimeFrames (recorded, kFrames);

        Assert::AreEqual<uint64_t> (plain.GetRunner().GetPosition(), recorded.GetRunner().GetPosition(), L"both ran the same instructions");

        Logger::WriteMessage (std::format ("{:.2f} emulated seconds without history: {:.1f} ms, {:.1f}x real time; recording: {:.1f} ms, {:.1f}x real time, +{:.1f}%; {} keyframes in {} bytes, {} bytes reserved\n",
                                           seconds,
                                           plainUs / 1000,
                                           seconds * 1e6 / plainUs,
                                           recordedUs / 1000,
                                           seconds * 1e6 / recordedUs,
                                           (recordedUs - plainUs) * 100 / plainUs,
                                           controller.GetKeyframes().GetArena().GetCount(),
                                           controller.GetKeyframes().GetArena().GetByteCount(),
                                           controller.GetKeyframes().GetReservedBytes()).c_str());
    }
private:

    static constexpr double  kClockHz = 1022727.0;


    static double TimeFrames (MachineHost & machine, uint64_t frames)
    {
        LARGE_INTEGER  frequency = {};
        LARGE_INTEGER  start     = {};
        LARGE_INTEGER  stop      = {};
        uint64_t       frame     = 0;



        QueryPerformanceFrequency (&frequency);
        QueryPerformanceCounter   (&start);

        for (frame = 0; frame < frames; frame++)
        {
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);
        }

        QueryPerformanceCounter (&stop);

        return static_cast<double> (stop.QuadPart - start.QuadPart) * 1e6 / static_cast<double> (frequency.QuadPart);
    }


    static std::vector<Sample> RecordSession (MachineHost & machine)
    {
        std::vector<Sample>  samples;
        size_t               slice = 0;



        for (slice = 0; slice < s_kReplaySlices; slice++)
        {
            if (slice % s_kReplaySampleEvery == 0)
            {
                samples.push_back (TakeSample (machine));
            }

            ReverseSessionRig::Feed (machine, slice);
            machine.GetRunner().RunCycles (s_kReplaySliceCycles);
        }

        return samples;
    }


    static Sample TakeSample (MachineHost & machine)
    {
        Sample  sample;



        sample.position = machine.GetRunner().GetPosition();
        sample.cycle    = machine.GetCpu()->GetTotalCycles();
        sample.state    = ReverseSessionRig::Save (machine);

        return sample;
    }


    //  The session must really have exercised what the test claims to cover.
    static void CheckSessionCoverage (MachineHost & machine, const ReverseController & controller)
    {
        const InputJournal  & journal = machine.GetHostInput().GetJournal();
        size_t                keys    = 0;
        size_t                paddles = 0;
        size_t                i       = 0;



        for (i = journal.GetBeginIndex(); i < journal.GetEndIndex(); i++)
        {
            keys    += journal.GetRecord (i).kind == InputKind::KeyLatch ? 1 : 0;
            paddles += journal.GetRecord (i).kind == InputKind::Paddle   ? 1 : 0;
        }

        Assert::IsTrue (keys > 0,    L"the guest must have read keys");
        Assert::IsTrue (paddles > 0, L"the guest must have read paddle moves");
        Assert::IsTrue (machine.GetDiskStore().GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive)->IsDirty(), L"the guest must have written the disk");
        Assert::IsTrue (controller.GetKeyframes().GetArena().GetCount() > 5, L"the session must span several keyframes");

        Logger::WriteMessage (std::format ("{} keyframes in {} bytes, {} journal records ({} keys, {} paddles)\n",
                                           controller.GetKeyframes().GetArena().GetCount(),
                                           controller.GetKeyframes().GetArena().GetByteCount(),
                                           journal.GetEndIndex() - journal.GetBeginIndex(),
                                           keys,
                                           paddles).c_str());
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
};
