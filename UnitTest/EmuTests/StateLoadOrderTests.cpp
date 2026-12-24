#include "Pch.h"

#include "Core/MachineCards.h"
#include "Core/StateHash.h"
#include "Core/TextEncoding.h"
#include "Debugger/ExitRequest.h"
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
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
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
    //  are in no file, since the save before the step back failed.
    TEST_METHOD (AClientsCloseBehindLiveSavesTheLiveDisks)
    {
        Rig          rig;
        ExitOutcome  outcome;



        rig.StepBehindAWrite (false);
        Assert::IsFalse (rig.file == rig.written, L"the write is not in the file");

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


    //  After a client's load of a state whose disk's file changed, the disk
    //  can't be saved to a new file. That is reported in an infobar, with no
    //  question about it. For the user, a dialog is posted to the window, and
    //  there is no window here, so a notice has the text.
    TEST_METHOD (AClientsAnswerThatFailsOpensNoDialog)
    {
        for (bool isUnattended : { false, true })
        {
            NoticeCapture        notices;
            Rig                  rig;
            EmulatorCommand      command;
            MountedImageState  * state   = rig.GetStore().GetSharedState (kFloppySlot, 0);



            NoticeCapture::s_shell = rig.shell.get();

            rig.InstallChangeReporting();
            rig.GetStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

            state->SetAskedAction    (ChangeAction::Ask);
            state->SetAskOutstanding (true);

            command.id           = IDM_DISK_RESOLVE_CHANGE;
            command.payload      = std::format ("{} 0 {} {}|", kFloppySlot, (int) ChangeAction::KeepHeld, kFloppyPath);
            command.isUnattended = isUnattended;
            rig.shell->DispatchCpuCommand (command);

            Assert::IsTrue   (NoticeCapture::s_isInfobar == std::vector<bool> { isUnattended }, L"one notice, in an infobar for a client");
            Assert::IsFalse  (rig.shell->HasPendingCommandsForTest());
            Assert::IsFalse  (state->IsAskOutstanding());
            Assert::AreEqual (std::string (kFloppyPath), rig.GetStore().GetSourcePath (kFloppySlot, 0), L"the disk is in the drive");

            //  The shell saves the disk as it is destroyed.
            rig.GetStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
        }
    }


    //  A client's close with room for no file, for a 5.25-inch disk and a hard
    //  disk with unsaved writes. The reply lists both. When the close goes
    //  ahead, the shell is destroyed after the window's close and with no close.
    TEST_METHOD (AClientsCloseThatCannotSaveADiskOpensNoFileDialog)
    {
        for (UnsavedDisksChoice choice : { UnsavedDisksChoice::Copy, UnsavedDisksChoice::Discard, UnsavedDisksChoice::Fail })
        {
            for (bool isWindowClosed : { true, false })
            {
                NoticeCapture  notices;
                Rig            rig;
                ExitOutcome    outcome;
                bool           isDiscard = choice == UnsavedDisksChoice::Discard;



                rig.WriteToFullDrives();

                outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, choice });
                DrainPostedCloses();

                Assert::AreEqual (isDiscard, outcome.IsClosing());

                if (isDiscard)
                {
                    Assert::AreEqual ((size_t) 2, outcome.lines.size());
                    Assert::AreEqual (std::format ("The changes to \"{}\" weren't saved.", kFloppyPath), outcome.lines[0]);
                    Assert::AreEqual (std::format ("The changes to \"{}\" weren't saved.", kHardPath),   outcome.lines[1]);

                    rig.Close (isWindowClosed);
                }
                else
                {
                    Assert::AreEqual (std::format ("\"{}\" has changes that couldn't be saved. \"{}\" has changes that couldn't be saved. Casso is open.", kFloppyPath, kHardPath), outcome.problem);
                }

                Assert::IsTrue (rig.fileDialogs.empty(), isWindowClosed ? L"no file dialog after the window's close" : L"no file dialog with no window's close");
                Assert::IsTrue (rig.reports.empty(), L"no box");
                Assert::IsTrue (NoticeCapture::s_isInfobar.empty(), L"no notice");
            }
        }
    }


    //  The guest writes after the reply, and then no file can be written.
    TEST_METHOD (AWriteAfterTheReplyToAClientsCloseOpensNoFileDialog)
    {
        for (UnsavedDisksChoice choice : { UnsavedDisksChoice::Copy, UnsavedDisksChoice::Discard, UnsavedDisksChoice::Fail })
        {
            for (bool isWindowClosed : { true, false })
            {
                Rig          rig;
                ExitOutcome  outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, choice });



                DrainPostedCloses();
                Assert::IsTrue (outcome.IsClosing());

                rig.WriteToFullDrives();
                rig.Close (isWindowClosed);

                Assert::IsTrue (rig.fileDialogs.empty(), isWindowClosed ? L"no file dialog after the window's close" : L"no file dialog with no window's close");
                Assert::IsTrue (rig.reports.empty(), L"no box");
            }
        }
    }


    //  The user closes Casso after a client's close was declined, so each disk
    //  has a file dialog.
    TEST_METHOD (AUsersCloseAfterAClientsDeclinedCloseOpensAFileDialog)
    {
        Rig          rig;
        ExitOutcome  outcome;



        rig.WriteToFullDrives();

        outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Fail });
        Assert::IsFalse (outcome.IsClosing());
        Assert::IsTrue  (rig.fileDialogs.empty());

        rig.Close (true);

        Assert::IsTrue (rig.fileDialogs == std::vector<std::string> { kHardPath, kFloppyPath });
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


    //  A hard disk and a 3.5-inch disk with later writes in their files than at
    //  this point in history. The disks are flushed at this point first, or not.
    TEST_METHOD (AStateThatLoadsBehindLiveLeavesTheLaterWritesInTheFiles)
    {
        for (bool isFlushedBehindLive : { true, false })
        {
            Rig                  rig     (true);
            std::vector<Byte>    state   = rig.BuildState();
            BlockDeviceMedia   * hard    = dynamic_cast<BlockDeviceMedia *> (&rig.GetHardDisk());
            Sony35Drive        * floppy  = rig.shell->GetMachine().GetStorage().FindFloppy35 (kDrive35Slot, 0);
            uint64_t             before  = 0;
            MachineStateError    error;



            Assert::IsNotNull (hard);
            Assert::IsNotNull (floppy);

            rig.StepBehindASavedWrite();
            before = rig.shell->GetMachine().GetRunner().GetPosition();
            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);

            AssertSucceeded (hard->WriteBlock (0, std::vector<Byte> (BlockDeviceMedia::kBlockBytes, kLaterMark)), L"WriteBlock");
            AssertSucceeded (hard->Flush(), L"Flush");
            Sony35TestDrive::WriteTrack (*floppy, kLaterMark);
            AssertLaterWritesInFiles (rig);

            rig.RunFrames();
            rig.GetHistory().RunCommand (ReverseCommand::Seek, before);
            Assert::IsTrue (rig.IsBehindLive(), L"the machine is behind live");

            if (isFlushedBehindLive)
            {
                AssertSucceeded (hard->Flush(),   L"Flush behind live");
                AssertSucceeded (floppy->Flush(), L"Flush behind live");
            }

            AssertSucceeded (rig.Load (state, error), L"the state loads");
            AssertLaterWritesInFiles (rig);

            AssertSucceeded (hard->Flush(),   L"Flush after the load");
            AssertSucceeded (floppy->Flush(), L"Flush after the load");
            AssertLaterWritesInFiles (rig);
        }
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
        std::vector<Byte>     before   = rig.file;
        MachineStateError     error;
        HRESULT               hr       = S_OK;



        rig.StepBehindAWrite (false);

        hr = rig.Load (MakeFile (contents), error);
        Assert::IsTrue   (FAILED (hr), L"the load is declined");
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        Assert::IsTrue   (rig.IsBehindLive(), L"the history after this point is there");
        Assert::IsTrue   (rig.file == before, L"no file is written");

        AssertLiveHasTheWrite (rig);
    }


    //  Drive 1 is saved before the step back, and drive 2 can't be.
    TEST_METHOD (AFloppySavedBeforeAnotherFailsHasTheLaterWrite)
    {
        Rig                   rig;
        MachineStateContents  contents = rig.BuildContents();
        MachineStateError     error;
        HRESULT               hr       = S_OK;



        rig.StepBehindAWrite (false, kFloppy2Path);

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
    static constexpr int           kDrive35Slot = 5;
    static constexpr Byte          kLaterMark   = 0x5A;
    static constexpr size_t        kDiskBytes   = 4096 * BlockDeviceMedia::kBlockBytes;
    static constexpr const char  * kFloppyPath  = "C:\\Disks\\Floppy.nib";
    static constexpr const char  * kFloppy2Path = "C:\\Disks\\Floppy 2.nib";
    static constexpr const char  * kHardPath    = "C:\\Disks\\Hard Disk.hdv";
    static constexpr const char  * kDrive35Path = "C:\\Disks\\Floppy 35.po";


    //  Every whole-file write fails while isFull, as with a full drive.
    struct FullDiskFileIo : public FakeDiskFileIo
    {
        bool  isFull = false;



        HRESULT WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) override
        {
            failNextWrite = isFull;
            return FakeDiskFileIo::WriteAllBytes (path, bytes);
        }
    };


    //  Whether each notice is for a debugger client, whose notices go to an
    //  infobar.
    struct NoticeCapture
    {
        static inline EmulatorShell      * s_shell = nullptr;
        static inline std::vector<bool>    s_isInfobar;

        static void  Capture (const wchar_t *) { s_isInfobar.push_back (s_shell != nullptr && s_shell->IsUnattended()); }

        NoticeCapture()  { s_isInfobar.clear(); SetNotifyFunction (Capture); }
        ~NoticeCapture() { SetNotifyFunction (nullptr); s_shell = nullptr; }
    };


    struct ExitShell : public EmulatorShell
    {
        using EmulatorShell::HasPendingCommandsForTest;
        using EmulatorShell::RequestExitForTest;
    };


    //  A shell with an Enhanced //e, two 5.25-inch disks mounted from bytes in
    //  slot 6 and a hard disk in slot 7, and on request a 3.5-inch disk in slot
    //  5. A save of the disk in drive 1 goes to `file`, and a save to fullPath
    //  fails. A file dialog at exit is canceled, and its disk's path is in
    //  `fileDialogs`. The text of each box is in `reports`.
    struct Rig
    {
        std::vector<std::string>        fileDialogs;
        std::vector<std::wstring>       reports;
        FullDiskFileIo                  io;
        std::vector<Byte>               file     = BuildNibbleImage();
        std::vector<Byte>               written;
        std::string                     fullPath;
        std::unique_ptr<ExitShell>      shell    = std::make_unique<ExitShell>();
        MachineBuildServices            services;
        MachineBuilder                  builder  { shell->GetMachine(), services };



        explicit Rig (bool hasFloppy35 = false)
        {
            MachineHost    & machine = shell->GetMachine();
            MachineConfig    config;
            HRESULT          hr      = S_OK;



            io.files[kHardPath]  = std::vector<Byte> (kDiskBytes, 0x11);
            io.stamps[kHardPath] = FileStamp { kDiskBytes, 1 };

            LoadConfig (config, kHardPath);

            if (hasFloppy35)
            {
                Sony35TestDrive::AddFile (io, kDrive35Path, Sony35TestDrive::kOldMark);
                config.slots.push_back (MakeCard (kDrive35Slot, kpszApple35CardDevice, kpszApple35DriveDevice, kDrive35Path));
            }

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

            SetRescueSink();
            shell->SetExitPicker  ([this] (const std::string & path, std::wstring &) { fileDialogs.push_back (path); return false; });
            shell->SetExitReport  ([this] (const std::wstring & text) { reports.push_back (text); });
            shell->SetStateFolder (GetUnreadablePath());

            hr = GetStore().MountFromBytes (kFloppySlot, 0, kFloppyPath, DiskFormat::Nib, file);
            AssertSucceeded (hr, L"MountFromBytes");

            hr = GetStore().MountFromBytes (kFloppySlot, 1, kFloppy2Path, DiskFormat::Nib, file);
            AssertSucceeded (hr, L"MountFromBytes");
        }


        DiskImageStore  & GetStore()     { return shell->GetMachine().GetDiskStore(); }
        ShellHistory    & GetHistory()   { return shell->GetDebugger().GetHistory(); }
        bool              IsBehindLive() { return GetHistory().IsBehindLive(); }


        void SetRescueSink()
        {
            GetStore().SetRescueSink ([this] (const std::string & path, std::string &) { fileDialogs.push_back (path); return false; });
        }


        //  The shell's rescue sink opens a file dialog, so the rig's replaces it.
        void InstallChangeReporting()
        {
            shell->GetDisks().InstallChangeReporting();
            SetRescueSink();
        }


        //  Unsaved writes to the disk in drive 1 and the hard disk, and room
        //  for no file.
        void WriteToFullDrives()
        {
            DiskImage  * image = GetStore().GetImage (kFloppySlot, 0);



            image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));
            AssertSucceeded (GetHardDisk().MoveToMemory (io), L"MoveToMemory");

            io.isFull = true;
            GetStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });
        }


        //  Destroys the shell, after the window's close or with none.
        void Close (bool isWindowClosed)
        {
            if (isWindowClosed)
            {
                static_cast<IDxuiHostClient &> (*shell).OnClose();
                shell->StopCpuThreadAndSaveState();
            }

            shell.reset();
        }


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


        //  The end of the CPU thread, then the last save of the disks.
        void EndHistory()
        {
            GetHistory().StopRecordingAtLive();
            AssertSucceeded (GetStore().GetFlusher().FlushAllForShutdown(), L"FlushAllForShutdown");
        }


        //  Starts history over a loop with no soft switch in it, writes to both
        //  5.25-inch disks, and moves back to before the writes. The disks are
        //  saved first if isSaved. Otherwise the step back saves them, and its
        //  save to unsavedPath fails.
        void StepBehindAWrite (bool isSaved, const std::string & unsavedPath = kFloppyPath)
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

            AssertSucceeded (GetStore().GetImage (kFloppySlot, 0)->Serialize (written), L"Serialize");

            if (isSaved)
            {
                AssertSucceeded (GetStore().GetFlusher().FlushAll(), L"FlushAll after the write");
                Assert::IsTrue  (file == written, L"the write is in the file");
            }

            RunFrames();

            if (!isSaved)
            {
                fullPath = unsavedPath;
            }

            GetHistory().RunCommand (ReverseCommand::Seek, before);
            Assert::IsTrue (IsBehindLive(), L"the machine is behind live");

            fullPath.clear();
        }
    };


    //  The WM_CLOSE an exit posts to the absent window.
    static void DrainPostedCloses()
    {
        MSG  msg = {};



        while (PeekMessageW (&msg, nullptr, WM_CLOSE, WM_CLOSE, PM_REMOVE))
        {
        }
    }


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


    static void AssertLaterWritesInFiles (const Rig & rig)
    {
        Assert::AreEqual (kLaterMark, rig.io.files.at (kHardPath)[0],    L"the hard disk's file has the later write");
        Assert::AreEqual (kLaterMark, rig.io.files.at (kDrive35Path)[0], L"the 3.5-inch disk's file has the later write");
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
