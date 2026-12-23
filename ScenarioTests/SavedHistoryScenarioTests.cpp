#include "Pch.h"

#include "GuestSession.h"
#include "HResultAssert.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/Disk/DiskImage.h"
#include "Shell/MachineStateFile.h"
#include "Shell/SavedHistory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedHistoryScenarioTests
//
//  History saved in a state file on a //e booted from the DOS 3.3 master:
//  a session with a fork, saved and loaded into a fresh machine, switches
//  branches there as on the machine it was saved from. A full history loads
//  within a second: the load time of a short recording is scaled to the
//  default budget, and a history of synthetic keyframes near that budget is
//  saved and loaded.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SavedHistoryScenarioTests)
{
public:

    static constexpr uint64_t  kFramesPerSecond = 60;
    static constexpr double    kMsPerSecond     = 1e3;
    static constexpr double    kLoadLimitMs     = 1000.0;


    static void RunSeconds (TestMachine & machine, uint64_t seconds)
    {
        uint64_t  frame = 0;



        for (frame = 0; frame < seconds * kFramesPerSecond; frame++)
        {
            machine.GetHostInput().Sample();
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);
        }
    }


    static uint64_t Checksum (MachineHost & machine)
    {
        StateWriter  writer;
        HRESULT      hr = machine.GetStateStream().SaveState (writer);



        AssertSucceeded (hr, L"SaveState");

        return KeyframeCodec::ComputeChecksum (writer.GetBytes().data(), writer.GetBytes().size());
    }


    static double ElapsedMs (const LARGE_INTEGER & start)
    {
        LARGE_INTEGER  frequency = {};
        LARGE_INTEGER  now       = {};



        QueryPerformanceFrequency (&frequency);
        QueryPerformanceCounter   (&now);

        return static_cast<double> (now.QuadPart - start.QuadPart) * kMsPerSecond / static_cast<double> (frequency.QuadPart);
    }


    //  The machine and its history as a state file's bytes.
    static std::vector<Byte> Save (TestMachine & machine, ReverseHost & host)
    {
        SavedHistoryContents  contents;
        std::vector<Byte>     section;
        std::vector<Byte>     bytes;
        MachineStateError     error;
        HRESULT               hr       = S_OK;



        hr = machine.GetStateStream().ComputeFingerprint (contents.fingerprint);
        AssertSucceeded (hr, L"ComputeStateFingerprint");

        hr = host.GetController().SaveHistory (contents.keyframes);
        AssertSucceeded (hr, L"SaveHistory");

        for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                if (machine.GetDiskStore().GetMediaId (slot, drive) != 0)
                {
                    contents.media.push_back (SavedBayMedium { slot, drive, machine.GetDiskStore().GetMediaId (slot, drive) });
                }
            }
        }

        contents.resumePosition = machine.GetRunner().GetPosition();

        hr = SavedHistory::Build (contents, section);
        AssertSucceeded (hr, L"SavedHistory::Build");

        hr = MachineStateFile::Build (machine, std::vector<Byte>(), section, bytes, error);
        AssertSucceeded (hr, L"MachineStateFile::Build");

        return bytes;
    }


    //  A state file's bytes loaded into a machine, its disks given back the
    //  ids its history uses for them, and recording started from it, as the
    //  shell does.
    static void Load (TestMachine & machine, ReverseHost & host, const std::vector<Byte> & bytes)
    {
        MachineStateContents  contents;
        SavedHistoryContents  history;
        MachineStateError     error;
        uint64_t              fingerprint = 0;
        HRESULT               hr          = S_OK;



        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"MachineStateFile::Parse");

        hr = MachineStateFile::Apply (machine, contents, StateLoadKind::LoadedByUser, error);
        AssertSucceeded (hr, L"MachineStateFile::Apply");

        hr = SavedHistory::Parse (contents.historySection.data(), contents.historySection.size(), history);
        AssertSucceeded (hr, L"SavedHistory::Parse");

        hr = machine.GetStateStream().ComputeFingerprint (fingerprint);
        AssertSucceeded (hr, L"ComputeStateFingerprint");
        Assert::AreEqual<uint64_t> (history.fingerprint, fingerprint, L"the same build saved it");

        for (const SavedBayMedium & medium : history.media)
        {
            machine.GetDiskStore().GetImage (medium.slot, medium.drive)->SetImageId (medium.mediaId);
        }

        hr = host.StartRecordingFromSaved (ReverseSettings(), history.keyframes);
        AssertSucceeded (hr, L"StartRecordingFromSaved");
    }


    static void Execute (ReverseHost & host, ReverseCommand command, uint64_t argument)
    {
        ReverseResult  result;
        HRESULT        hr = host.Execute (command, argument, nullptr, result);



        AssertSucceeded (hr, L"Execute");
    }


    TEST_METHOD (AForkedDosSessionSwitchesBranchesInAFreshMachine)
    {
        TestMachine                  source     ("Apple2eEnhanced");
        TestMachine                  target     ("Apple2eEnhanced");
        ReverseHost                  sourceHost (source);
        ReverseHost                  targetHost (target);
        std::vector<Byte>            bytes;
        std::vector<KeyframeBranch>  branches;
        uint64_t                     forkAt     = 0;
        HRESULT                      hr         = S_OK;



        source.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        target.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        GuestSession::BootToPrompt (source, GuestSession::RequireDos33Master());

        hr = sourceHost.StartRecording (ReverseSettings());
        AssertSucceeded (hr, L"StartRecording");

        KeystrokeInjector::InjectLine (source, "10 PRINT \"FIRST\" : GOTO 10");
        KeystrokeInjector::InjectLine (source, "RUN");
        RunSeconds (source, 3);

        forkAt = (sourceHost.GetController().GetSeeker().GetOldestPosition() + source.GetRunner().GetPosition()) / 2;

        Execute (sourceHost, ReverseCommand::Seek, forkAt);

        hr = sourceHost.Fork();
        AssertSucceeded (hr, L"Fork");

        KeystrokeInjector::InjectLine (source, "PRINT \"SECOND\"");
        RunSeconds (source, 2);

        bytes = Save (source, sourceHost);

        Load (target, targetHost, bytes);

        Assert::AreEqual<uint64_t> (source.GetRunner().GetPosition(), target.GetRunner().GetPosition(), L"at the same live end");
        Assert::AreEqual<uint64_t> (Checksum (source),    Checksum (target),    L"with the same machine");

        sourceHost.GetController().GetKeyframes().GetArena().GetBranches (branches);
        Assert::AreEqual<size_t> (1, branches.size(), L"one branch");

        Execute (sourceHost, ReverseCommand::SwitchBranch, branches[0].id);
        Execute (targetHost, ReverseCommand::SwitchBranch, branches[0].id);

        Assert::AreEqual<uint64_t> (source.GetRunner().GetPosition(), target.GetRunner().GetPosition(), L"both at the branch's live end");
        Assert::AreEqual<uint64_t> (Checksum (source),    Checksum (target),    L"with the same machine");

        sourceHost.GetController().GetKeyframes().GetArena().GetBranches (branches);

        Execute (sourceHost, ReverseCommand::SwitchBranch, branches[0].id);
        Execute (targetHost, ReverseCommand::SwitchBranch, branches[0].id);

        Assert::AreEqual<uint64_t> (Checksum (source), Checksum (target), L"and back on the path that was active");
    }


    //  The source's history saved and loaded into the target, each timed.
    //  Returns the file's size.
    static size_t TimeSaveAndLoad (TestMachine & source, ReverseHost & sourceHost, TestMachine & target, ReverseHost & targetHost, double & outSaveMs, double & outLoadMs)
    {
        std::vector<Byte>  bytes;
        LARGE_INTEGER      start = {};



        QueryPerformanceCounter (&start);
        bytes     = Save (source, sourceHost);
        outSaveMs = ElapsedMs (start);

        QueryPerformanceCounter (&start);
        Load (target, targetHost, bytes);
        outLoadMs = ElapsedMs (start);

        return bytes.size();
    }


    //  Fills size bytes at data with noise, which doesn't compress.
    static void FillNoise (std::mt19937_64 & random, Byte * data, size_t size)
    {
        uint64_t  word = 0;
        size_t    at   = 0;



        for (at = 0; at + sizeof (word) <= size; at += sizeof (word))
        {
            word = random();
            memcpy (data + at, &word, sizeof (word));
        }
    }


    //  Adds keyframes to a recording, a keyframe interval apart, until the
    //  oldest are dropped for room. Then moves the machine's position and
    //  history cycles past them and captures the machine there. Each state is
    //  the same noise with one run of it replaced, so a difference, which has
    //  its run and the whole snapshot's, packs to about the size of one from
    //  a program that draws.
    static void FillWithSyntheticKeyframes (TestMachine & machine, ReverseHost & host)
    {
        constexpr uint64_t    kSeed         = 0xCA550045;
        constexpr size_t      kStateBytes   = 16 * 1024;
        constexpr size_t      kChangedBytes = 640;
        constexpr size_t      kMostToAdd    = 100000;
        constexpr uint64_t    kCycles       = KeyframeSettings::kFrameCycles * KeyframeSettings::kDefaultFrames;
        constexpr uint64_t    kInstructions = kCycles / 4;
        KeyframeStore       & keyframes     = host.GetController().GetKeyframes();
        std::mt19937_64       random (kSeed);
        std::vector<Byte>     base (kStateBytes);
        std::vector<Byte>     state;
        uint64_t              position      = machine.GetRunner().GetPosition();
        uint64_t              cycle         = machine.GetCpu()->GetHistoryCycles();
        size_t                added         = 0;
        HRESULT               hr            = S_OK;



        FillNoise (random, base.data(), base.size());

        while (!keyframes.GetArena().IsFull() && added < kMostToAdd)
        {
            state = base;
            FillNoise (random, state.data() + random() % (kStateBytes - kChangedBytes), kChangedBytes);

            position += kInstructions;
            cycle    += kCycles;

            hr = keyframes.Add (position, cycle, state);
            AssertSucceeded (hr, L"Add");

            added++;
        }

        machine.GetRunner().SetPosition (position + kInstructions);
        machine.GetCpu()->AdvanceHistoryCycles (cycle + kCycles);

        hr = keyframes.Capture (machine, machine.GetRunner().GetPosition());
        AssertSucceeded (hr, L"Capture");

        hr = keyframes.WaitForPending();
        AssertSucceeded (hr, L"WaitForPending");
    }


    static void AssertSameKeyframes (const KeyframeArena & saved, const KeyframeArena & loaded)
    {
        KeyframeCodec::Packed  savedPacked;
        KeyframeCodec::Packed  loadedPacked;
        size_t                 i            = 0;



        Assert::AreEqual<size_t> (saved.GetCount(),     loaded.GetCount(),     L"the same number of keyframes");
        Assert::AreEqual<size_t> (saved.GetByteCount(), loaded.GetByteCount(), L"in the same number of bytes");

        for (i = 0; i < saved.GetCount(); i++)
        {
            savedPacked  = saved.GetPacked  (i);
            loadedPacked = loaded.GetPacked (i);

            Assert::AreEqual<uint64_t> (saved.GetInfo (i).position, loaded.GetInfo (i).position, L"at the same position");
            Assert::AreEqual<uint64_t> (saved.GetInfo (i).cycle,    loaded.GetInfo (i).cycle,    L"and cycle");
            Assert::AreEqual<uint64_t> (saved.GetInfo (i).checksum, loaded.GetInfo (i).checksum, L"with the same checksum");
            Assert::AreEqual<size_t>   (savedPacked.packedBytes,    loadedPacked.packedBytes,    L"and packed size");
            Assert::AreEqual (0, memcmp (savedPacked.data, loadedPacked.data, savedPacked.packedBytes), L"and packed bytes");
        }
    }


    //  A //e drawing hi-res lines at random fills a small part of the default
    //  budget. The load time is scaled to the whole budget. The part of a load
    //  that doesn't depend on the history's size is scaled with it, which puts
    //  a Debug build too near the limit, so only a Release build has the
    //  assertion.
    TEST_METHOD (AShortRecordingsLoadTimeScalesToUnderASecondForAFullHistory)
    {
        constexpr size_t    kSmallBytes  = 4 * 1024 * 1024;
        constexpr uint64_t  kMostSeconds = 600;
        constexpr uint64_t  kStepSeconds = 10;
        TestMachine         source     ("Apple2eEnhanced");
        TestMachine         target     ("Apple2eEnhanced");
        ReverseHost         sourceHost (source);
        ReverseHost         targetHost (target);
        size_t              fileBytes    = 0;
        size_t              arenaBytes   = 0;
        uint64_t            seconds      = 0;
        double              saveMs       = 0;
        double              loadMs       = 0;
        double              scaledMs     = 0;
        HRESULT             hr           = S_OK;



        source.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        target.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        GuestSession::BootToPrompt (source, GuestSession::RequireDos33Master());

        hr = sourceHost.StartRecording (ReverseSettings());
        AssertSucceeded (hr, L"StartRecording");

        KeystrokeInjector::InjectLine (source, "10 HGR : HCOLOR= 3");
        KeystrokeInjector::InjectLine (source, "20 HCOLOR= RND (1) * 8 : Y = RND (1) * 159 : HPLOT 0,Y TO 279,Y : GOTO 20");
        KeystrokeInjector::InjectLine (source, "RUN");

        while (sourceHost.GetController().GetKeyframes().GetArena().GetByteCount() < kSmallBytes && seconds < kMostSeconds)
        {
            RunSeconds (source, kStepSeconds);
            seconds += kStepSeconds;
        }

        arenaBytes = sourceHost.GetController().GetKeyframes().GetArena().GetByteCount();
        Assert::IsTrue (arenaBytes >= kSmallBytes, L"the recording fills the size measured");

        fileBytes = TimeSaveAndLoad (source, sourceHost, target, targetHost, saveMs, loadMs);
        scaledMs  = loadMs * static_cast<double> (KeyframeSettings::kDefaultBudgetBytes) / static_cast<double> (arenaBytes);

        Logger::WriteMessage (std::format ("short recording: {} s, {} keyframes in {} bytes; file {} bytes; save {:.1f} ms, load {:.1f} ms; load scaled to the default budget {:.0f} ms\n",
                                           seconds,
                                           sourceHost.GetController().GetKeyframes().GetArena().GetCount(),
                                           arenaBytes,
                                           fileBytes,
                                           saveMs,
                                           loadMs,
                                           scaledMs).c_str());

        Assert::AreEqual<uint64_t> (Checksum (source), Checksum (target), L"the loaded machine is the saved one");

#ifndef _DEBUG
        Assert::IsTrue (scaledMs < kLoadLimitMs, L"a full history loads within a second");
#endif
    }


    //  A history that fills the default budget, with synthetic keyframes before
    //  one of a booted //e. The budget includes the keyframe table, so the
    //  keyframes' bytes are less than the whole of it.
    TEST_METHOD (AFullHistoryOfSyntheticKeyframesLoadsWithinASecond)
    {
        constexpr double  kLeastShare = 0.8;
        constexpr size_t  kLeastBytes = static_cast<size_t> (KeyframeSettings::kDefaultBudgetBytes * kLeastShare);
        TestMachine       source     ("Apple2eEnhanced");
        TestMachine       target     ("Apple2eEnhanced");
        ReverseHost       sourceHost (source);
        ReverseHost       targetHost (target);
        size_t            fileBytes  = 0;
        size_t            arenaBytes = 0;
        double            saveMs     = 0;
        double            loadMs     = 0;
        HRESULT           hr         = S_OK;



        source.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        target.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        GuestSession::BootToPrompt (source, GuestSession::RequireDos33Master());

        hr = sourceHost.StartRecording (ReverseSettings());
        AssertSucceeded (hr, L"StartRecording");

        FillWithSyntheticKeyframes (source, sourceHost);

        arenaBytes = sourceHost.GetController().GetKeyframes().GetArena().GetByteCount();
        Assert::IsTrue (sourceHost.GetController().GetKeyframes().GetArena().IsFull(), L"the keyframes fill the budget");
        Assert::IsTrue (arenaBytes >= kLeastBytes, L"and most of it is their bytes");

        fileBytes = TimeSaveAndLoad (source, sourceHost, target, targetHost, saveMs, loadMs);

        Logger::WriteMessage (std::format ("synthetic history: {} keyframes in {} bytes; file {} bytes; save {:.1f} ms, load {:.1f} ms\n",
                                           sourceHost.GetController().GetKeyframes().GetArena().GetCount(),
                                           arenaBytes,
                                           fileBytes,
                                           saveMs,
                                           loadMs).c_str());

        Assert::AreEqual<uint64_t> (Checksum (source), Checksum (target), L"the loaded machine is the saved one");
        AssertSameKeyframes (sourceHost.GetController().GetKeyframes().GetArena(), targetHost.GetController().GetKeyframes().GetArena());
        Assert::IsTrue (loadMs < kLoadLimitMs, L"a full history loads within a second");
    }
};
