#include "Pch.h"

#include "Core/MachineCards.h"
#include "Core/StateHash.h"
#include "Core/TextEncoding.h"
#include "Debugger/ExitRequest.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/ShellDebugger.h"
#include "Shell/StateLoadCheck.h"
#include "resource.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadOrderTests
//
//  A state load behind live, with a guest write in a 5.25-inch disk's file
//  from after the machine's point in history. A load that is declined changes
//  nothing: the write is in the file, and the history after this point is
//  there.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StateLoadOrderTests)
{
public:

    //  The debugger's load command, run as the CPU thread runs it.
    TEST_METHOD (AStateFileThatCannotBeReadDropsNoHistory)
    {
        Rig              rig;
        EmulatorCommand  command;



        rig.StepBehindASavedWrite();

        command.id      = IDM_FILE_LOAD_STATE;
        command.payload = CpuCommandDispatcher::PathToPayload (GetUnreadablePath());
        rig.shell->DispatchCpuCommand (command);

        AssertNothingChanged (rig);
    }


    //  An MCP close, then the end of the CPU thread. The guest's last writes
    //  are not in the files yet.
    TEST_METHOD (AClientsCloseBehindLiveSavesTheLiveDisks)
    {
        Rig          rig;
        ExitOutcome  outcome;



        rig.StepBehindAWrite (false);
        Assert::IsTrue (rig.file == rig.written, L"the write is in the file before the machine goes back");

        outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Copy });

        Assert::IsTrue (outcome.IsClosing());
        Assert::IsTrue (rig.file == rig.written, L"the file has the guest's write");
        Assert::IsTrue (rig.IsBehindLive(), L"the machine is where it was in history");

        rig.EndHistory();
        Assert::IsTrue (rig.file == rig.written, L"the last save has the write too");
    }


    //  The reply lists a disk whose live writes can't be saved, and the
    //  machine is where it was, since Casso stays open.
    TEST_METHOD (AClientsCloseBehindLiveListsADiskThatCannotBeSaved)
    {
        Rig          rig;
        ExitOutcome  outcome;



        rig.StepBehindAWrite (false);
        rig.fullPath = kFloppyPath;

        outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Fail });

        Assert::IsFalse (outcome.IsClosing());
        Assert::IsTrue  (rig.IsBehindLive(), L"the machine is where it was in history");
        AssertLiveHasTheWrite (rig);
    }


    //  The live writes go to a new file. The disk is on that file after the
    //  machine moves back in history too.
    TEST_METHOD (AClientsCloseBehindLiveLeavesADiskOnItsNewFile)
    {
        Rig          rig;
        ExitOutcome  outcome;
        std::string  path;



        rig.StepBehindAWrite (false);
        rig.fullPath = kFloppyPath;

        outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Copy });
        path    = rig.GetStore().GetSourcePath (kFloppySlot, 0);

        Assert::IsTrue      (outcome.IsClosing(), TextEncoding::Utf8ToWide (outcome.problem).c_str());
        Assert::IsTrue      (rig.IsBehindLive(), L"the machine is where it was in history");
        Assert::AreNotEqual (std::string (kFloppyPath), path, L"behind live");

        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        Assert::AreEqual (path, rig.GetStore().GetSourcePath (kFloppySlot, 0), L"at live");
    }


    //  After a client's load of a state whose disk's file changed, the disk
    //  can't be saved to a new file. That is reported, and the question about
    //  it is dismissed with no dialog. For the user, a dialog is posted to the
    //  window, and there is no window here.
    TEST_METHOD (AClientsAnswerThatFailsOpensNoDialog)
    {
        for (bool isUnattended : { false, true })
        {
            Rig                  rig;
            EmulatorCommand      command;
            MountedImageState  * state   = rig.GetStore().GetSharedState (kFloppySlot, 0);



            rig.shell->GetDisks().InstallChangeReporting();
            rig.GetStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

            state->SetAskedAction    (ChangeAction::Ask);
            state->SetAskOutstanding (true);

            command.id           = IDM_DISK_RESOLVE_CHANGE;
            command.payload      = std::format ("{} 0 {} ", kFloppySlot, (int) ChangeAction::KeepHeld);
            command.isUnattended = isUnattended;
            rig.shell->DispatchCpuCommand (command);

            Assert::AreEqual (isUnattended, rig.shell->HasPendingCommandsForTest(), L"only a client's question is answered here");

            command.payload = std::format ("{} 0 {} ", kFloppySlot, (int) ChangeAction::Ignore);
            rig.shell->DispatchCpuCommand (command);

            Assert::IsFalse  (state->IsAskOutstanding());
            Assert::AreEqual (std::string (kFloppyPath), rig.GetStore().GetSourcePath (kFloppySlot, 0), L"the disk is in the drive");
        }
    }


    TEST_METHOD (ClosingTheWindowBehindLiveSavesTheLiveDisks)
    {
        for (bool isSaved : { true, false })
        {
            Rig  rig;



            rig.StepBehindAWrite (isSaved);
            rig.EndHistory();

            Assert::IsTrue (rig.file == rig.written, isSaved ? L"the file has the write saved before" : L"the file gets the write not saved yet");
        }
    }


    TEST_METHOD (AMachineSwitchBehindLiveSavesTheLiveDisks)
    {
        for (bool isSaved : { true, false })
        {
            Rig  rig;



            rig.StepBehindAWrite (isSaved);
            AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");

            Assert::IsTrue (rig.file == rig.written, isSaved ? L"the file has the write saved before" : L"the file gets the write not saved yet");
        }
    }


    //  From the menus, a fork is queued ahead of the commands that need one.
    TEST_METHOD (AYesBehindLiveSavesTheLiveDisksInALoadASwitchAndAPowerCycle)
    {
        for (WORD id : { IDM_FILE_LOAD_STATE, IDM_FILE_OPEN, IDM_MACHINE_POWERCYCLE })
        {
            Rig                rig;
            std::vector<Byte>  state = rig.BuildState();
            MachineStateError  error;
            EmulatorCommand    command;



            rig.StepBehindASavedWrite();

            command.id      = id;
            command.payload = (id == IDM_MACHINE_POWERCYCLE) ? EmulatorShell::kDiscardHistoryPayload : "";
            rig.AnswerYes (command);

            switch (id)
            {
                case IDM_FILE_LOAD_STATE:  AssertSucceeded (rig.Load (state, error), L"the state loads");                       break;
                case IDM_FILE_OPEN:        AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");           break;
                default:                   rig.shell->DispatchCpuCommand (command);                                             break;
            }

            AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll");
            Assert::IsTrue  (rig.file == rig.written, std::format (L"the file has the guest's write after command {}", id).c_str());
        }
    }


    TEST_METHOD (APowerCycleThatDropsHistoryBehindLiveSavesTheLiveDisks)
    {
        Rig              rig;
        EmulatorCommand  command;



        rig.StepBehindASavedWrite();

        command.id      = IDM_MACHINE_POWERCYCLE;
        command.payload = EmulatorShell::kDiscardHistoryPayload;
        rig.shell->DispatchCpuCommand (command);

        AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll after the power cycle");
        Assert::IsTrue  (rig.file == rig.written, L"the file has the guest's write");
    }


    TEST_METHOD (AStateThatLoadsDropsTheLaterHistory)
    {
        Rig                   rig;
        std::vector<Byte>     state = rig.BuildState();
        MachineStateError     error;



        rig.StepBehindASavedWrite();

        AssertSucceeded (rig.Load (state, error), L"the state loads");
        Assert::IsFalse (rig.IsBehindLive());
        Assert::IsTrue  (rig.file == rig.written, L"the file has the guest's write");
    }


    //  The disks are saved at live, and the machine goes back before the load,
    //  so the later history is a branch from the point the load was made.
    TEST_METHOD (AStateWithNoHistoryForksWhereItWasLoaded)
    {
        Rig                          rig;
        std::vector<Byte>            state    = rig.BuildState();
        std::vector<KeyframeBranch>  branches;
        MachineStateError            error;
        uint64_t                     at       = 0;



        rig.StepBehindASavedWrite();
        at = rig.shell->GetMachine().GetRunner().GetPosition();

        AssertSucceeded (rig.Load (state, error), L"the state loads");

        rig.GetHistory().GetReverseHost()->GetController().GetKeyframes().GetArena().GetBranches (branches);

        Assert::AreEqual<size_t>   (1, branches.size(), L"the later history is a branch");
        Assert::AreEqual<uint64_t> (at, branches[0].forkPosition, L"forked at the load");
        Assert::IsTrue             (rig.file == rig.written, L"the file has the guest's write");
    }


    //  Each disk has a write in its file from after the machine's point in
    //  history.
    TEST_METHOD (AStateThatLoadsBehindLiveLeavesTheLaterWriteInAProFileFile)
    {
        CheckLoadBehindLive ({ MakeCard (kExtraSlot, kpszProFileCardDevice, kpszProFile5Device, kExtraPath) }, std::vector<Byte> (kDiskBytes, 0x11));
    }


    TEST_METHOD (AStateThatLoadsBehindLiveLeavesTheLaterWriteInAUniDiskFile)
    {
        CheckLoadBehindLive ({ MakeCard (kExtraSlot, kpszLironCardDevice, kpszUniDisk35Device, kExtraPath) }, std::vector<Byte> (Sony35TestDrive::kDiskBytes, 0x11));
    }


    TEST_METHOD (AStateThatLoadsBehindLiveLeavesTheLaterWriteInAWozFile)
    {
        CheckLoadBehindLive ({ MakeCard (kExtraSlot, kpszApple35CardDevice, kpszApple35DriveDevice, kExtraPath) }, Woz35Builder::Build (std::vector<Byte> (Sony35TestDrive::kDiskBytes / 2, 0x11)));
    }


    //  The device sections are read last, over the state's disks.
    TEST_METHOD (AStateWithANewerDeviceSectionChangesNothing)
    {
        constexpr size_t             kVersionOffset = sizeof (uint32_t);
        constexpr Byte               kTag[]         = { 'D', 'S', 'K', '2' };
        Rig                          rig;
        MachineStateContents         contents       = rig.BuildContents();
        std::vector<Byte>::iterator  section        = std::search (contents.machineState.begin(), contents.machineState.end(), std::begin (kTag), std::end (kTag));



        Assert::IsTrue (section != contents.machineState.end(), L"the state has the Disk II controller's section");

        section[kVersionOffset]     = 0xFF;
        section[kVersionOffset + 1] = 0xFF;

        AssertDeclined (rig, contents, "newer state format");
    }


    TEST_METHOD (AStateWithAHardDiskThatDoesNotUnpackChangesNothing)
    {
        Rig                           rig;
        MachineStateContents          contents = rig.BuildContents();
        std::shared_ptr<PackedImage>  damaged;



        Assert::AreEqual ((size_t) 1, contents.images.size());

        damaged         = std::make_shared<PackedImage> (*contents.images[0].image);
        damaged->packed = std::vector<Byte> (damaged->packed.size(), 0xA5);
        damaged->hash   = StateHash::Hash (damaged->packed.data(), damaged->packed.size());

        contents.images[0].image = damaged;

        AssertDeclined (rig, contents, "damaged state file");
    }


    //  The hard disk has writes in memory only, and its new file can't be
    //  written.
    TEST_METHOD (AHardDiskThatCannotBeSavedChangesNothing)
    {
        Rig                   rig;
        MachineStateContents  contents = rig.BuildContents();



        AssertSucceeded (rig.GetHardDisk().MoveToMemory (rig.io), L"MoveToMemory");
        rig.io.isFull = true;

        AssertDeclined (rig, contents, "disk not saved");
    }


    TEST_METHOD (AFloppyThatCannotBeSavedChangesNothing)
    {
        Rig                   rig;
        MachineStateContents  contents = rig.BuildContents();



        rig.StepBehindASavedWrite();
        rig.fullPath = kFloppyPath;

        AssertDeclinedBehindLive (rig, contents, "disk not saved");
    }


    //  Drive 1 is saved as it is at live before drive 2 fails.
    TEST_METHOD (AFloppySavedBeforeAnotherFailsHasTheLaterWrite)
    {
        Rig                   rig;
        MachineStateContents  contents = rig.BuildContents();
        MachineStateError     error;
        HRESULT               hr       = S_OK;



        rig.StepBehindASavedWrite();
        rig.fullPath = kFloppy2Path;

        hr = rig.Load (MakeFile (contents), error);
        Assert::IsTrue (FAILED (hr), L"the load is declined");
        AssertNothingChanged (rig);
    }


    //  A state from another machine is checked before that machine is opened.
    TEST_METHOD (AStateForAMachineWithOtherRomsIsDeclinedBeforeItIsOpened)
    {
        Rig                   rig;
        MachineStateContents  contents = rig.BuildContents();
        MachineStateError     error;
        MachineConfig         config   = rig.shell->GetMachine().GetConfig();



        AssertSucceeded (StateLoadCheck::Run (config, contents, nullptr, error), L"with the same ROMs");

        contents.romIdentity++;

        AssertFailed     (StateLoadCheck::Run (config, contents, nullptr, error), L"with other ROMs");
        Assert::AreEqual (std::string ("different ROM images"), error.label);
        Assert::AreEqual (0, rig.io.writeCount, L"no file is written");
    }


    //  Every device of each stock machine takes its state in the machine built
    //  for the check, so no good state is declined.
    TEST_METHOD (EachStockMachinesStateLoadsInTheCheck)
    {
        for (const char * machineId : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced", "Apple2c", "Apple2cPlus" })
        {
            TestMachine  machine (machineId, TestMachine::Video::Timed);



            machine.PowerCycle();
            machine.GetRunner().RunCycles (kFrameCycles);

            AssertLoadsInTheCheck (machine);
        }
    }


    TEST_METHOD (AStateWithEveryDiskDriveLoadsInTheCheck)
    {
        constexpr size_t         kFloppyBytes = 1600 * BlockDeviceMedia::kBlockBytes;
        FakeDiskFileIo           io;
        MachineHost              machine;
        MachineBuildServices     services;
        MachineBuilder           builder        (machine, services);
        MachineConfig            config;
        std::vector<SlotConfig>  cards;



        for (const char * path : { "scsi.hdv", "profile.hdv", "unidisk.po", "apple35.po" })
        {
            size_t  size = std::string (path).ends_with (".po") ? kFloppyBytes : kDiskBytes;

            io.files[path]  = std::vector<Byte> (size, 0x22);
            io.stamps[path] = FileStamp { size, 1 };
        }

        cards.push_back (MakeCard (7, kpszAppleScsiCardDevice, kpszHd20scDevice,       "scsi.hdv"));
        cards.push_back (MakeCard (5, kpszLironCardDevice,     kpszUniDisk35Device,    "unidisk.po"));
        cards.push_back (MakeCard (4, kpszApple35CardDevice,   kpszApple35DriveDevice, "apple35.po"));
        cards.push_back (MakeCard (2, kpszProFileCardDevice,   kpszProFile5Device,     "profile.hdv"));

        TestMachine::LoadConfig ("Apple2eEnhanced", config);
        config.slots = cards;

        machine.GetStorage().SetBlockMediaFileIo (&io);
        machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
        machine.SetVideoTiming        (std::make_unique<VideoTiming>());
        machine.SetCurrentMachineName (L"Apple2eEnhanced");
        machine.GetConfig() = config;

        AssertSucceeded (builder.Build (config), L"the machine builds");
        machine.PowerCycle();

        Assert::AreEqual ((size_t) 0, machine.GetStorage().GetBlockMediaProblems().size());

        AssertLoadsInTheCheck (machine);
        Assert::AreEqual (0, io.writeCount, L"no file is written");
    }


private:

    static constexpr Word          kStart       = 0x0800;
    static constexpr uint64_t      kFrameCycles = 17'030;
    static constexpr int           kFrames      = 60;
    static constexpr int           kBudgetMb    = 16;
    static constexpr int           kFloppySlot  = 6;
    static constexpr int           kCardSlot    = 7;
    static constexpr int           kExtraSlot   = 5;
    static constexpr size_t        kDiskBytes   = 4096 * BlockDeviceMedia::kBlockBytes;
    static constexpr const char  * kFloppyPath  = "C:\\Disks\\Floppy.nib";
    static constexpr const char  * kFloppy2Path = "C:\\Disks\\Floppy 2.nib";
    static constexpr const char  * kHardPath    = "C:\\Disks\\Hard Disk.hdv";
    static constexpr const char  * kExtraPath   = "C:\\Disks\\Extra.img";


    //  Every whole-file write fails while isFull, as with a full drive.
    //  A file's time is later after each write.
    struct FullDiskFileIo : public FakeDiskFileIo
    {
        bool     isFull = false;
        int64_t  time   = 1;



        HRESULT WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) override
        {
            HRESULT  hr = S_OK;



            failNextWrite = isFull;
            hr            = FakeDiskFileIo::WriteAllBytes (path, bytes);

            stamps[path].modifiedUnix = ++time;
            return hr;
        }


        HRESULT WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override
        {
            HRESULT  hr = FakeDiskFileIo::WriteAt (path, offset, bytes);



            stamps[path].modifiedUnix = ++time;
            return hr;
        }
    };


    struct ExitShell : public EmulatorShell
    {
        using EmulatorShell::HasPendingCommandsForTest;
        using EmulatorShell::RequestExitForTest;
    };


    //  A shell with an Enhanced //e, two 5.25-inch disks mounted from bytes in
    //  slot 6 and a hard disk in slot 7. A save of the disk in drive 1 goes to
    //  `file`, and a save to fullPath fails.
    struct Rig
    {
        FullDiskFileIo                  io;
        std::vector<Byte>               file     = BuildNibbleImage();
        std::vector<Byte>               written;
        std::string                     fullPath;
        std::function<void()>           onWrite;    // with the writes to the 5.25-inch disks
        std::unique_ptr<ExitShell>      shell    = std::make_unique<ExitShell>();
        MachineBuildServices            services;
        MachineBuilder                  builder  { shell->GetMachine(), services };



        explicit Rig (const std::vector<SlotConfig> & extraCards = {}, const std::vector<Byte> & extraFile = {})
        {
            MachineHost    & machine = shell->GetMachine();
            MachineConfig    config;
            HRESULT          hr      = S_OK;



            io.files[kHardPath]  = std::vector<Byte> (kDiskBytes, 0x11);
            io.stamps[kHardPath] = FileStamp { kDiskBytes, 1 };

            io.files[kExtraPath]  = extraFile;
            io.stamps[kExtraPath] = FileStamp { extraFile.size(), 1 };

            LoadConfig (config, kHardPath);
            config.slots.insert (config.slots.end(), extraCards.begin(), extraCards.end());

            machine.GetStorage().SetBlockMediaFileIo (&io);
            machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
            machine.SetVideoTiming        (std::make_unique<VideoTiming>());
            machine.SetCurrentMachineName (L"Apple2eEnhanced");
            machine.GetConfig() = config;

            hr = builder.Build (config);
            AssertSucceeded (hr, L"the shell's machine builds");

            machine.PowerCycle();
            shell->GetDebugger().PrepareFramebuffers();

            GetStore().SetImageReader ([this] (const std::string &, std::vector<Byte> & bytes) { bytes = file; return S_OK; });
            GetStore().SetFlushSink   ([this] (const std::string & path, const std::vector<Byte> & bytes)
            {
                bool  isFull = path == fullPath;



                if (!isFull && path == kFloppyPath)
                {
                    file = bytes;
                }

                return isFull ? HRESULT_FROM_WIN32 (ERROR_DISK_FULL) : S_OK;
            });

            hr = GetStore().MountFromBytes (kFloppySlot, 0, kFloppyPath, DiskFormat::Nib, file);
            AssertSucceeded (hr, L"MountFromBytes");

            hr = GetStore().MountFromBytes (kFloppySlot, 1, kFloppy2Path, DiskFormat::Nib, file);
            AssertSucceeded (hr, L"MountFromBytes");
        }


        DiskImageStore  & GetStore()     { return shell->GetMachine().GetDiskStore(); }
        ShellHistory    & GetHistory()   { return shell->GetDebugger().GetHistory(); }
        bool              IsBehindLive() { return GetHistory().IsBehindLive(); }


        ISavedImageDrive & GetHardDisk()
        {
            ISavedImageDrive  * drive = shell->GetMachine().GetStorage().FindImageDrive (true, kCardSlot, 0);



            Assert::IsNotNull (drive);
            return *drive;
        }


        std::vector<Byte> BuildState()
        {
            std::vector<Byte>  bytes;
            MachineStateError  error;



            AssertSucceeded (MachineStateFile::Build (shell->GetMachine(), bytes, error), L"Build");
            return bytes;
        }


        MachineStateContents BuildContents()
        {
            MachineStateContents  contents;
            MachineStateError     error;



            AssertSucceeded (MachineStateFile::Parse (BuildState(), contents, error), L"Parse");
            return contents;
        }


        HRESULT Load (const std::vector<Byte> & state, MachineStateError & outError)
        {
            std::vector<MachineCardChange>  changes;



            return shell->LoadMachineStateBytes (state, outError, changes);
        }


        void RunFrames()
        {
            int  i = 0;



            for (i = 0; i < kFrames; i++)
            {
                GetHistory().RecordFrame();
                shell->GetMachine().GetRunner().RunCycles (kFrameCycles);
            }
        }


        void StepBehindASavedWrite() { StepBehindAWrite (true); }


        //  What the queue has ahead of the command. History forks with no question.
        void AnswerYes (const EmulatorCommand & command)
        {
            EmulatorCommand  cut;



            cut.id = IDM_DEBUG_DIVERGE;

            if (DivergenceGate::IsCutFirst (command.id, command.payload))
            {
                shell->DispatchCpuCommand (cut);
            }
        }


        //  The end of the CPU thread, then the last save of the disks.
        void EndHistory()
        {
            GetHistory().StopRecordingAtLive();
            AssertSucceeded (GetStore().GetFlusher().FlushAllForShutdown(), L"FlushAllForShutdown");
        }


        //  Starts history over a loop with no soft switch in it, writes to both
        //  5.25-inch disks, saves them if isSaved, and moves back to before the
        //  writes.
        void StepBehindAWrite (bool isSaved)
        {
            static constexpr Byte  kLoop[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

            MachineHost          & machine = shell->GetMachine();
            EmulatorCommand        options;
            uint64_t               before  = 0;
            size_t                 i       = 0;
            int                    drive   = 0;



            for (i = 0; i < sizeof (kLoop); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
            }

            machine.GetCpu()->SetPC (kStart);

            options.id   = IDM_DEBUG_REVERSE_OPTIONS;
            options.call = [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); };
            shell->DispatchCpuCommand (options);

            RunFrames();
            before = machine.GetRunner().GetPosition();
            RunFrames();

            for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                DiskImage  * image = GetStore().GetImage (kFloppySlot, drive);

                image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));
            }

            if (onWrite)
            {
                onWrite();
            }

            AssertSucceeded (GetStore().GetImage (kFloppySlot, 0)->Serialize (written), L"Serialize");

            if (isSaved)
            {
                AssertSucceeded (GetStore().GetFlusher().FlushAll(), L"FlushAll after the write");
                Assert::IsTrue  (file == written, L"the write is in the file");
            }

            RunFrames();

            GetHistory().RunCommand (ReverseCommand::Seek, before);
            Assert::IsTrue (IsBehindLive(), L"the machine is behind live");
        }
    };


    static SlotConfig MakeCard (int slotNumber, const char * device, const char * drive, const std::string & image)
    {
        const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (device);
        SlotConfig             slot;
        PortConfig             port;



        Assert::IsNotNull (spec);

        port.device   = drive;
        port.image    = image;
        slot.slot     = slotNumber;
        slot.device   = device;
        slot.ports    = { port };
        slot.firmware = spec->defaultFirmware;

        TestMachine::ResolveCard ("Apple2eEnhanced", slot);
        return slot;
    }


    //  The Enhanced //e with a hard disk card in slot 7.
    static void LoadConfig (MachineConfig & outConfig, const std::string & image)
    {
        TestMachine::LoadConfig ("Apple2eEnhanced", outConfig);

        std::erase_if (outConfig.slots, [] (const SlotConfig & entry) { return entry.slot != kFloppySlot; });
        outConfig.slots.push_back (MakeCard (kCardSlot, kpszAppleScsiCardDevice, kpszHd20scDevice, image));
    }


    static std::vector<Byte> BuildNibbleImage()
    {
        DiskImage          image;
        std::vector<Byte>  file;



        AssertSucceeded (Nibblizer::NibblizeDsk (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), image), L"NibblizeDsk");
        AssertSucceeded (NibbleImageCodec::Serialize (image, std::vector<Byte>(), file), L"Serialize");

        return file;
    }


    static std::vector<Byte> MakeFile (const MachineStateContents & contents)
    {
        std::vector<Byte>  bytes;
        MachineStateError  error;



        AssertSucceeded (MachineStateFile::Write (contents, bytes, error), L"Write");
        return bytes;
    }


    static void AssertLoadsInTheCheck (MachineHost & machine)
    {
        std::vector<Byte>     bytes;
        MachineStateContents  contents;
        MachineStateError     error;
        HRESULT               hr       = S_OK;



        AssertSucceeded (MachineStateFile::Build (machine, bytes, error),    L"Build");
        AssertSucceeded (MachineStateFile::Parse (bytes, contents, error),   L"Parse");

        hr = StateLoadCheck::Run (machine.GetConfig(), contents, nullptr, error);
        AssertSucceeded (hr, std::format (L"{}: {}", machine.GetCurrentMachineName(), TextEncoding::NarrowToWide (error.label)).c_str());
    }


    //  A flush behind live, as when a drive's motor stops, and then the load.
    static void CheckLoadBehindLive (const std::vector<SlotConfig> & cards, const std::vector<Byte> & extraFile)
    {
        Rig                                        rig     (cards, extraFile);
        std::vector<Byte>                          state   = rig.BuildState();
        MachineStorage                           & storage = rig.shell->GetMachine().GetStorage();
        std::vector<MachineStorage::UnsavedImage>  unsaved;
        std::vector<Byte>                          hard;
        std::vector<Byte>                          extra;
        MachineStateError                          error;



        rig.onWrite = [&]
        {
            storage.VisitImageDrives ([] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
            {
                std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, 0x22);



                (void) index;

                if (isHardDisk && drive.HasImage())
                {
                    AssertSucceeded (dynamic_cast<BlockDeviceMedia &> (drive).WriteBlock (0, block), L"WriteBlock");
                }
                else if (drive.HasImage())
                {
                    Assert::AreEqual (kExtraSlot, slot);
                    Sony35TestDrive::WriteTrack (dynamic_cast<Sony35Drive &> (drive), 0x22);
                }
            });

            AssertSucceeded (storage.FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");

            hard  = rig.io.files.at (kHardPath);
            extra = rig.io.files.at (kExtraPath);
            Assert::IsFalse (extra == extraFile, L"the write is in the file");
        };

        rig.StepBehindASavedWrite();

        AssertSucceeded (storage.FlushImages (ImageFlush::Whole, unsaved), L"FlushImages behind live");
        Assert::IsTrue  (rig.io.files.at (kHardPath)  == hard,  L"the hard disk's file after the flush");
        Assert::IsTrue  (rig.io.files.at (kExtraPath) == extra, L"the other disk's file after the flush");

        AssertSucceeded (rig.Load (state, error), L"the state loads");
        Assert::IsFalse (rig.IsBehindLive());
        Assert::IsTrue  (rig.io.files.at (kHardPath)  == hard,  L"the hard disk's file after the load");
        Assert::IsTrue  (rig.io.files.at (kExtraPath) == extra, L"the other disk's file after the load");
    }


    static void AssertDeclined (Rig & rig, const MachineStateContents & contents, const char * label)
    {
        rig.StepBehindASavedWrite();
        AssertDeclinedBehindLive (rig, contents, label);
    }


    static void AssertDeclinedBehindLive (Rig & rig, const MachineStateContents & contents, const char * label)
    {
        MachineStateError  error;
        HRESULT            hr    = rig.Load (MakeFile (contents), error);



        Assert::IsTrue   (FAILED (hr), L"the load is declined");
        Assert::AreEqual (std::string (label), error.label);

        AssertNothingChanged (rig);
    }


    static void AssertNothingChanged (Rig & rig)
    {
        Assert::IsTrue (rig.IsBehindLive(), L"the history after this point is there");
        Assert::IsTrue (rig.file == rig.written, L"the file has the guest's write");

        AssertLiveHasTheWrite (rig);
    }


    static void AssertLiveHasTheWrite (Rig & rig)
    {
        rig.fullPath.clear();
        rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);

        Assert::IsFalse (rig.IsBehindLive(), L"live");
        AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll at live");
        Assert::IsTrue  (rig.file == rig.written, L"the write is on the disk at live");
    }


    //  A path below a file, so an open of it always fails.
    static std::filesystem::path GetUnreadablePath()
    {
        wchar_t  module[MAX_PATH] = {};
        DWORD    length           = GetModuleFileNameW (nullptr, module, MAX_PATH);



        Assert::IsTrue (length > 0, L"the test host's path");
        return std::filesystem::path (module) / L"State.cassostate";
    }
};
