#include "Pch.h"

#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "HResultAssert.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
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
//  within a second: a small history of synthetic keyframes is saved and
//  loaded, and its load time is scaled to the default budget. A hard disk's
//  writes in a history are measured in the same way.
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

        hr = MachineStateFile::Apply (machine, contents, error);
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


    //  The source's history saved, then loaded into the target several times.
    //  The load time is the fastest one, which has the least of other
    //  programs' work in it. Returns the file's size.
    static size_t TimeSaveAndLoad (TestMachine & source, ReverseHost & sourceHost, TestMachine & target, ReverseHost & targetHost, double & outSaveMs, double & outLoadMs)
    {
        constexpr int      kLoads = 3;
        std::vector<Byte>  bytes;
        LARGE_INTEGER      start  = {};
        int                load   = 0;



        QueryPerformanceCounter (&start);
        bytes     = Save (source, sourceHost);
        outSaveMs = ElapsedMs (start);
        outLoadMs = std::numeric_limits<double>::max();

        for (load = 0; load < kLoads; load++)
        {
            QueryPerformanceCounter (&start);
            Load (target, targetHost, bytes);
            outLoadMs = (std::min) (outLoadMs, ElapsedMs (start));
        }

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


    //  Adds keyframes to a recording, a keyframe interval apart, until their
    //  packed size is at least leastBytes. Then moves the machine's position and
    //  history cycles past them and captures the machine there. Each state is
    //  the same noise with one run of it replaced, so a difference, which has
    //  its run and the whole snapshot's, packs to about the size of one from
    //  a program that draws.
    static void FillWithSyntheticKeyframes (TestMachine & machine, ReverseHost & host, size_t leastBytes)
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

        while (keyframes.GetArena().GetByteCount() < leastBytes && added < kMostToAdd)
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


    //  Synthetic keyframes fill a small part of the default budget, before one
    //  of a booted //e. The load time is scaled to the whole budget in
    //  proportion to the keyframes' bytes. That also scales the part of a load
    //  that doesn't depend on the history's size, so the result is more than a
    //  full history takes.
    TEST_METHOD (ASmallHistorysLoadTimeScalesToUnderASecondForAFullHistory)
    {
        constexpr size_t  kFillBytes = 16 * 1024 * 1024;
        TestMachine       source     ("Apple2eEnhanced");
        TestMachine       target     ("Apple2eEnhanced");
        ReverseHost       sourceHost (source);
        ReverseHost       targetHost (target);
        size_t            fileBytes  = 0;
        size_t            arenaBytes = 0;
        double            saveMs     = 0;
        double            loadMs     = 0;
        double            scaledMs   = 0;
        HRESULT           hr         = S_OK;



        source.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        target.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        GuestSession::BootToPrompt (source, GuestSession::RequireDos33Master());

        hr = sourceHost.StartRecording (ReverseSettings());
        AssertSucceeded (hr, L"StartRecording");

        FillWithSyntheticKeyframes (source, sourceHost, kFillBytes);

        arenaBytes = sourceHost.GetController().GetKeyframes().GetArena().GetByteCount();
        Assert::IsTrue (arenaBytes >= kFillBytes, L"the keyframes fill the size measured");

        fileBytes = TimeSaveAndLoad (source, sourceHost, target, targetHost, saveMs, loadMs);
        scaledMs  = loadMs * static_cast<double> (KeyframeSettings::kDefaultBudgetBytes) / static_cast<double> (arenaBytes);

        Logger::WriteMessage (std::format ("synthetic history: {} keyframes in {} bytes; file {} bytes; save {:.1f} ms, load {:.1f} ms; load scaled to the default budget {:.0f} ms\n",
                                           sourceHost.GetController().GetKeyframes().GetArena().GetCount(),
                                           arenaBytes,
                                           fileBytes,
                                           saveMs,
                                           loadMs,
                                           scaledMs).c_str());

        Assert::AreEqual<uint64_t> (Checksum (source), Checksum (target), L"the loaded machine is the saved one");
        AssertSameKeyframes (sourceHost.GetController().GetKeyframes().GetArena(), targetHost.GetController().GetKeyframes().GetArena());
        Assert::IsTrue (scaledMs < kLoadLimitMs, L"a full history loads within a second");
    }


    //  A //e with an Apple SCSI Card and a 32 MB hard disk full of noise,
    //  which doesn't compress, and a second one to swap it for.
    struct HardDiskMachine
    {
        static constexpr int     kSlot       = 5;
        static constexpr size_t  kBlocks     = 65535;
        static constexpr size_t  kBlockBytes = BlockDeviceMedia::kBlockBytes;

        FakeDiskFileIo                io;
        std::string                   path   = "C:\\Disks\\first.hdv";
        std::string                   second = "C:\\Disks\\second.hdv";
        std::unique_ptr<TestMachine>  machine;
        std::unique_ptr<ReverseHost>  host;



        HardDiskMachine()
        {
            TestMachine::BlockCard  card;
            std::mt19937_64         random (0xCA550046);
            std::vector<Byte>       image  (kBlocks * kBlockBytes);



            FillNoise (random, image.data(), image.size());

            for (const std::string & each : std::array { path, second })
            {
                io.files[each]  = image;
                io.stamps[each] = FileStamp { image.size(), 1 };
            }

            card.slot   = kSlot;
            card.device = kpszAppleScsiCardDevice;
            card.ports.assign (1, PortConfig {});
            card.ports[0].device = kpszHd20scDevice;
            card.ports[0].image  = path;

            machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { card }, io);
            host    = std::make_unique<ReverseHost> (*machine);

            machine->GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        }


        BlockDeviceMedia & GetMedia() { return machine->GetRefs().scsiCards[0]->GetTarget (0).GetMedia(); }


        //  Writes noise to the disk's blocks in order, from the first again
        //  after the last, some in each frame.
        void Write (size_t bytes, size_t blocksPerFrame)
        {
            std::mt19937_64    random  (0xCA550047);
            std::vector<Byte>  block   (kBlockBytes);
            size_t             count   = bytes / kBlockBytes;
            size_t             written = 0;
            HRESULT            hr      = S_OK;



            for (written = 0; written < count; written++)
            {
                FillNoise (random, block.data(), block.size());

                hr = GetMedia().WriteBlock (static_cast<uint32_t> (written % kBlocks), block);
                AssertSucceeded (hr, L"WriteBlock");

                if (written % blocksPerFrame == blocksPerFrame - 1)
                {
                    machine->GetHostInput().Sample();
                    machine->GetRunner().RunCycles (KeyframeSettings::kFrameCycles);
                }
            }
        }
    };


    //  Saves and loads a history with a hard disk's writes in it. The time
    //  limit is for a Release build.
    static void MeasureHardDisk (const char * what, size_t writtenBytes, size_t blocksPerFrame, bool isSwapped)
    {
        HardDiskMachine       source;
        HardDiskMachine       target;
        std::wstring          error;
        MachineStateError     stateError;
        std::vector<Byte>     plain;
        size_t                fileBytes = 0;
        double                saveMs    = 0;
        double                loadMs    = 0;
        HRESULT               hr        = S_OK;



        GuestSession::BootToPrompt (*source.machine, GuestSession::RequireDos33Master());

        hr = source.host->StartRecording (ReverseSettings());
        AssertSucceeded (hr, L"StartRecording");

        source.Write (writtenBytes, blocksPerFrame);

        if (isSwapped)
        {
            hr = source.machine->GetStorage().AttachHardDisk (HardDiskMachine::kSlot, 0, source.second, error);
            AssertSucceeded (hr, L"AttachHardDisk");
        }

        RunSeconds (*source.machine, 1);

        hr = MachineStateFile::Build (*source.machine, std::vector<Byte>(), std::vector<Byte>(), plain, stateError);
        AssertSucceeded (hr, L"MachineStateFile::Build");

        fileBytes = TimeSaveAndLoad (*source.machine, *source.host, *target.machine, *target.host, saveMs, loadMs);

        Logger::WriteMessage (std::format ("{}: {} keyframes in {} bytes; disk writes {} bytes; state without history {} bytes, with it {} bytes; save {:.0f} ms, load {:.0f} ms\n",
                                           what,
                                           source.host->GetController().GetKeyframes().GetArena().GetCount(),
                                           source.host->GetController().GetKeyframes().GetArena().GetByteCount(),
                                           source.machine->GetStorage().GetImageHistoryBytes(),
                                           plain.size(),
                                           fileBytes,
                                           saveMs,
                                           loadMs).c_str());

        Assert::AreEqual<uint64_t> (Checksum (*source.machine), Checksum (*target.machine), L"the loaded machine is the saved one");

#ifdef NDEBUG
        Assert::IsTrue (loadMs < kLoadLimitMs, L"the state and its history load within a second");
#endif
    }


    //  The writes in the log are limited by the history budget, so the most
    //  writes are more than the budget.
    TEST_METHOD (AHardDisksHistoryIsMeasured)
    {
        constexpr size_t  kMegabyte = 1024 * 1024;
        constexpr size_t  kMost     = KeyframeSettings::kDefaultBudgetBytes + 8 * kMegabyte;



        MeasureHardDisk ("a session's writes",         2 * kMegabyte, 4,   false);
        MeasureHardDisk ("the most writes",            kMost,         256, false);
        MeasureHardDisk ("the most writes, then swap", kMost,         256, true);
    }
};
