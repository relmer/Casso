#include "Pch.h"

#include "Apple3Guest.h"

#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/IReverseStopTest.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/StateDiff.h"
#include "Machines/Apple3/Apple3System.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3HistoryTests
//
//  A run of Business BASIC on the Apple /// with history on, then a replay of the
//  whole history checked against every keyframe's checksum, and a seek back
//  to the live end, after which the machine is as it was live. The run
//  types a program, runs it, catalogs the disk and prints the time, so the
//  keyboard, the bank switching of the interpreter, the disk and the clock
//  are in history.
//
//  Business BASIC boots once for the tests that start at its prompt, from its
//  disk without the startup program.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3HistoryTests)
{
public:

    using Guest = Apple3Guest;

    static constexpr uint64_t  kTicksPerSecond  = Guest::kTicksPerSecond;
    static constexpr uint64_t  kFramesPerSecond = 60;
    static constexpr uint64_t  kSeconds         = 14;
    static constexpr uint64_t  kKeyframeFrames  = 2;
    static constexpr uint64_t  kSeekFrames      = 2700;
    static constexpr size_t    kSeekCount       = 100;
    static constexpr size_t    kShuffle         = 37;
    static constexpr uint32_t  kSeed            = 0x0505A3A3;

    static constexpr const char *  kpszPrompt = "\n)";

    struct Sample
    {
        uint64_t           position = 0;
        uint64_t           cycle    = 0;
        std::vector<Byte>  state;
    };


    static const Guest::Boot & GetBoot()
    {
        static const Guest::Boot  boot = Guest::MakeBoot ([] (MachineConfig &) {}, Guest::MakeBasicWithNoStartup(), kpszPrompt);



        return boot;
    }


    //  Loads Business BASIC's prompt, with the writes to its disk discarded.
    static void LoadPrompt (TestMachine & machine)
    {
        machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        Guest::LoadBoot (machine, GetBoot());
    }


    TEST_METHOD (BusinessBasic_ReplaysToEveryKeyframe_AndBackToLive)
    {
        TestMachine        machine ("Apple3");
        ReverseController  controller (machine);
        NeverStops         neverStops;
        ReverseSettings    settings;
        ReverseResult      result;
        std::vector<Byte>  live;
        HRESULT            hr        = S_OK;
        size_t             keyframes = 0;
        uint64_t           oldest    = 0;
        uint64_t           frames    = kSeconds * kFramesPerSecond;
        std::string        typed     = "10 FOR I = 1 TO 20 : PRINT I * 7 : NEXT\rRUN\rCATALOG\rPRINT TIME$\r";
        size_t             next      = 0;



        LoadPrompt (machine);

        settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles * kKeyframeFrames;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        for (uint64_t frame = 0; frame < frames; frame++)
        {
            Apple3Keyboard  & keyboard = machine.GetApple3()->GetKeyboard();

            if (next < typed.size() && keyboard.IsStrobeClear() && frame % 3 == 0)
            {
                keyboard.PressKey ((Byte) typed[next++]);
            }

            machine.GetHostInput().Sample();
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);
        }

        //  The answer to PRINT TIME$ is on the screen, so every command ran.
        Assert::AreEqual (typed.size(), next, L"every key was typed");
        Assert::IsTrue   (std::regex_search (Guest::GetScreenText (machine), std::regex ("\\n[0-9]{2}:[0-9]{2}:[0-9]{2} ")), Guest::GetScreenLine (machine).c_str());

        hr = controller.GetKeyframes().WaitForPending();
        AssertSucceeded (hr, L"WaitForPending");

        live      = Save (machine);
        keyframes = controller.GetKeyframes().GetArena().GetCount();

        oldest    = controller.GetSeeker().GetOldestPosition();

        Assert::IsTrue (keyframes > kSeconds, L"the run spans many keyframes");

        hr = controller.GetSeeker().ReverseContinue (neverStops, result);
        AssertSucceeded (hr, L"ReverseContinue over the whole history");

        Assert::IsTrue (result.outcome != ReverseOutcome::HistoryCut, TextEncoding::Utf8ToWide ("the replay matched every keyframe: " + controller.GetSeeker().GetLastDivergence()).c_str());
        Assert::IsTrue (result.outcome == ReverseOutcome::AtHistoryStart, L"nothing stopped the replay, so the machine is at the start");
        Assert::AreEqual<uint64_t> (oldest, machine.GetRunner().GetPosition(), L"at the oldest position");

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        CheckState (live, Save (machine));
    }


    //  A SOS boot with history on from power on, with the whole machine saved
    //  at scattered instruction boundaries, then a seek to each of them in a
    //  shuffled order: after each seek the machine saves the bytes it saved
    //  live there.
    TEST_METHOD (SosBoot_SeeksToScatteredCycles_MatchLive)
    {
        TestMachine          machine ("Apple3");
        ReverseController    controller (machine);
        ReverseResult        result;
        std::vector<Sample>  samples;
        std::vector<bool>    isSampled (kSeekFrames, false);
        HRESULT              hr      = S_OK;
        uint32_t             random  = kSeed;
        size_t               picked  = 0;
        size_t               i       = 0;
        bool                 isReady = false;
        std::string          typed   = "CATALOG\rPRINT TIME$\r";
        size_t               next    = 0;



        machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        Guest::MountBytes (machine, Guest::kDrive1, "basic.dsk", DiskFormat::Dsk, Guest::MakeBasicWithNoStartup());

        hr = controller.Start (ReverseSettings());
        AssertSucceeded (hr, L"Start");

        while (picked < kSeekCount)
        {
            random = NextRandom (random);

            size_t  frame = (random >> 8) % kSeekFrames;

            if (!isSampled[frame])
            {
                isSampled[frame] = true;
                picked++;
            }
        }

        for (uint64_t frame = 0; frame < kSeekFrames; frame++)
        {
            Apple3Keyboard  & keyboard = machine.GetApple3()->GetKeyboard();

            if (!isReady && frame % kFramesPerSecond == 0)
            {
                isReady = Guest::GetScreenText (machine).find (kpszPrompt) != std::string::npos;
            }

            if (isReady && next < typed.size() && keyboard.IsStrobeClear() && frame % 3 == 0)
            {
                keyboard.PressKey ((Byte) typed[next++]);
            }

            machine.GetHostInput().Sample();

            if (isSampled[frame])
            {
                random = NextRandom (random);

                uint64_t  into = 1 + (random >> 8) % (KeyframeSettings::kFrameCycles - 1);

                machine.GetRunner().RunCycles (into);
                samples.push_back (TakeSample (machine));
                machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles - into);
            }
            else
            {
                machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);
            }
        }

        Assert::IsTrue (isReady, L"SOS booted to Business BASIC's prompt");
        Assert::AreEqual (typed.size(), next, L"every key was typed");

        hr = controller.GetKeyframes().WaitForPending();
        AssertSucceeded (hr, L"WaitForPending");

        for (i = 0; i < samples.size(); i++)
        {
            const Sample  & sample = samples[(i * kShuffle) % samples.size()];

            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::IsTrue (result.outcome == ReverseOutcome::Moved, TextEncoding::Utf8ToWide ("a seek inside history moves: " + controller.GetSeeker().GetLastDivergence()).c_str());
            Assert::AreEqual<uint64_t> (sample.position, result.position, L"the seek lands on the sampled boundary");
            Assert::IsTrue (Save (machine) == sample.state, TextEncoding::Utf8ToWide (std::format ("at position {}: ", sample.position) + StateDiff::Describe (sample.state, Save (machine))).c_str());
        }
    }


    //  A machine loaded from a state saved while the disk is being read runs
    //  on as the one it was saved from.
    TEST_METHOD (ALoadMidDiskAccess_RunsAsTheSavedMachine)
    {
        TestMachine                   running ("Apple3");
        TestMachine                   loaded  ("Apple3");
        StateWriter                   writer;
        std::vector<IMachineState *>  runningParts;
        std::vector<IMachineState *>  loadedParts;
        HRESULT                       hr = S_OK;



        LoadPrompt (running);
        loaded.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        Guest::MountBytes (loaded, Guest::kDrive1, "basic.dsk", DiskFormat::Dsk, GetBoot().disk);

        for (char c : std::string ("CATALOG\r"))
        {
            running.GetApple3()->GetKeyboard().PressKey ((Byte) c);
            running.GetRunner().RunCycles (kTicksPerSecond / 20);
        }

        running.GetRunner().RunCycles (kTicksPerSecond / 5);

        hr = running.GetStateStream().SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        StateReader  reader (writer.GetBytes());

        hr = loaded.GetStateStream().LoadStateOverMountedMedia (reader);
        AssertSucceeded (hr, L"LoadState");

        for (int step = 0; step < 200; step++)
        {
            running.GetRunner().RunCycles (kTicksPerSecond / 100);
            loaded.GetRunner().RunCycles  (kTicksPerSecond / 100);

            runningParts.clear();
            loadedParts.clear();
            running.GetApple3()->GetStateParts (runningParts);
            loaded.GetApple3()->GetStateParts  (loadedParts);
            runningParts.insert (runningParts.begin(), running.GetCpu());
            loadedParts.insert  (loadedParts.begin(),  loaded.GetCpu());

            for (size_t i = 0; i < runningParts.size(); i++)
            {
                Assert::IsTrue (Save (*runningParts[i]) == Save (*loadedParts[i]), std::format (L"part {} matches after {} steps", i, step + 1).c_str());
            }
        }
    }


    //  A state loaded back into the machine it came from runs to the same
    //  machine again, as a replay from a keyframe does.
    TEST_METHOD (ALoadIntoTheSameMachine_RunsToTheSameState)
    {
        TestMachine                   machine ("Apple3");
        StateWriter                   first;
        std::vector<Byte>             later;
        std::vector<Byte>             again;
        HRESULT                       hr = S_OK;



        LoadPrompt (machine);

        for (char c : std::string ("CATALOG\r"))
        {
            machine.GetApple3()->GetKeyboard().PressKey ((Byte) c);
            machine.GetRunner().RunCycles (kTicksPerSecond / 20);
        }

        machine.GetRunner().RunCycles (kTicksPerSecond / 5);

        hr = machine.GetStateStream().SaveState (first);
        AssertSucceeded (hr, L"SaveState");

        machine.GetRunner().RunCycles (kTicksPerSecond * 2);
        later = SaveAll (machine);

        StateReader  reader (first.GetBytes());

        hr = machine.GetStateStream().LoadStateOverMountedMedia (reader);
        AssertSucceeded (hr, L"LoadState");

        machine.GetRunner().RunCycles (kTicksPerSecond * 2);
        again = SaveAll (machine);

        Assert::IsTrue (again == later, TextEncoding::Utf8ToWide (StateDiff::Describe (later, again)).c_str());
    }


    static std::vector<Byte> SaveAll (MachineHost & machine)
    {
        StateWriter  writer;
        HRESULT      hr = machine.GetStateStream().SaveState (writer);



        AssertSucceeded (hr, L"SaveState");
        return writer.GetBytes();
    }

    static std::vector<Byte> Save (IMachineState & part)
    {
        StateWriter  writer;
        HRESULT      hr = part.SaveState (writer);



        AssertSucceeded (hr, L"SaveState");
        return writer.GetBytes();
    }


private:

    class NeverStops : public IReverseStopTest
    {
    public:
        bool          ShouldStopBefore (MachineHost &, Word) override { return false; }
        bool          TakePendingStop  () override                    { return false; }
        IWatchSink *  GetWatchSink     () override                    { return nullptr; }
    };


    static uint32_t NextRandom (uint32_t value)
    {
        return value * 1664525u + 1013904223u;
    }


    static Sample TakeSample (TestMachine & machine)
    {
        Sample  sample;



        sample.position = machine.GetRunner().GetPosition();
        sample.cycle    = machine.GetCpu()->GetTotalCycles();
        sample.state    = Save (machine);

        return sample;
    }


    static std::vector<Byte> Save (MachineHost & machine)
    {
        StateWriter  writer;
        HRESULT      hr = machine.GetStateStream().SaveState (writer);



        AssertSucceeded (hr, L"SaveState");
        return writer.GetBytes();
    }


    static void CheckState (const std::vector<Byte> & live, const std::vector<Byte> & replayed)
    {
        size_t  size  = std::min (live.size(), replayed.size());
        size_t  first = 0;



        Assert::AreEqual (live.size(), replayed.size(), L"state size at the live end");

        while (first < size && live[first] == replayed[first])
        {
            first++;
        }

        Assert::AreEqual (size, first, std::format (L"the machine at the live end differs from live first at byte {}", first).c_str());
    }
};
