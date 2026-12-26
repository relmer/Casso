#include "Pch.h"

#include "Core/MachineCards.h"
#include "Core/StateHash.h"
#include "Core/TextEncoding.h"
#include "Debugger/DebuggerController.h"
#include "Debugger/DebugSession.h"
#include "Debugger/ExitRequest.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "DebuggerTests/ControllerRig.h"
#include "DebuggerTests/InMemoryPipeTransport.h"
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
#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/BootPayloadRig.h"
#include "Floppy35Tests/BootProgram.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/ShellDebugger.h"
#include "Shell/StateLoadCheck.h"
#include "UiTests/InMemoryFileSystem.h"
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

            state->GetQuestion() = BayQuestion { kQuestionId, QuestionKind::Version };

            command.id           = IDM_DISK_RESOLVE_CHANGE;
            command.payload      = std::format ("{} 0 {} {} ", kFloppySlot, (int) ChangeAction::KeepHeld, kQuestionId);
            command.isUnattended = isUnattended;
            rig.shell->DispatchCpuCommand (command);

            Assert::IsTrue   (NoticeCapture::s_isInfobar == std::vector<bool> { isUnattended }, L"one notice, in an infobar for a client");
            Assert::IsFalse  (rig.shell->HasPendingCommandsForTest());
            Assert::IsFalse  (state->GetQuestion().IsOpen());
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
                    Assert::AreEqual (std::format ("\"{}\" has changes that couldn't be saved. \"{}\" has changes that couldn't be saved. Casso is still open.", kFloppyPath, kHardPath), outcome.problem);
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


    //  The commands the menus, Settings and the infobar post, at live and
    //  behind live, each with no question. A 5.25-inch disk, a hard disk and a
    //  3.5-inch disk each have a write from after the machine's point in
    //  history.
    TEST_METHOD (TheMenusStateLoadBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)       { CheckMenuCommandBehindLive (MenuAction::LoadState, IDM_FILE_LOAD_STATE); }
    TEST_METHOD (TheMenusMachineSwitchBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)   { CheckMenuCommandBehindLive (MenuAction::SwitchMachine, IDM_FILE_OPEN); }
    TEST_METHOD (TheMenusPowerCycleBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)      { CheckMenuCommandBehindLive (MenuAction::PowerCycle, IDM_MACHINE_POWERCYCLE); }
    TEST_METHOD (TheMenusStateLoadAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)           { CheckMenuCommandAtLive (MenuAction::LoadState, IDM_FILE_LOAD_STATE); }
    TEST_METHOD (TheMenusMachineSwitchAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)       { CheckMenuCommandAtLive (MenuAction::SwitchMachine, IDM_FILE_OPEN); }
    TEST_METHOD (TheMenusPowerCycleAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)          { CheckMenuCommandAtLive (MenuAction::PowerCycle, IDM_MACHINE_POWERCYCLE); }
    TEST_METHOD (APowerCycleWithNewCardsBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile) { CheckMenuCommand (MenuAction::NewCards, IDM_FILE_OPEN, false, false); }
    TEST_METHOD (APowerCycleWithNewCardsAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)     { CheckMenuCommand (MenuAction::NewCards, IDM_FILE_OPEN, true, false); }
    TEST_METHOD (APluggedInDriveBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)         { CheckMenuCommand (MenuAction::PlugInDrive, IDM_FILE_OPEN, false, false); }
    TEST_METHOD (APluggedInDriveAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)             { CheckMenuCommand (MenuAction::PlugInDrive, IDM_FILE_OPEN, true, false); }
    TEST_METHOD (AnUnpluggedDriveBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)        { CheckMenuCommand (MenuAction::UnplugDrive, IDM_FILE_OPEN, false, false); }
    TEST_METHOD (AnUnpluggedDriveAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)            { CheckMenuCommand (MenuAction::UnplugDrive, IDM_FILE_OPEN, true, false); }
    TEST_METHOD (ASwappedDriveBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)           { CheckMenuCommand (MenuAction::SwapDrive, IDM_FILE_OPEN, false, false); }
    TEST_METHOD (ASwappedDriveAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)               { CheckMenuCommand (MenuAction::SwapDrive, IDM_FILE_OPEN, true, false); }
    TEST_METHOD (TheFirmwareRestartBehindLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)      { CheckMenuCommand (MenuAction::FirmwareRestart, IDM_FILE_OPEN, false, false); }
    TEST_METHOD (TheFirmwareRestartAtLiveHasNoQuestionAndTheNewestWriteIsInEveryFile)          { CheckMenuCommand (MenuAction::FirmwareRestart, IDM_FILE_OPEN, true, false); }


    TEST_METHOD (AnotherCommandBehindLiveForksFirst)
    {
        int                           forks     = 0;
        std::unique_ptr<MenuShell>    menuShell = std::make_unique<MenuShell>();
        MenuShell                   & shell     = *menuShell;
        Rig                          rig       ({}, {}, std::move (menuShell));



        rig.StepBehindASavedWrite();
        CountForks (shell, forks);

        shell.PostCommand (IDM_DISK_EJECT1);
        Assert::AreEqual (1, forks, L"an eject");

        shell.PostCommand (IDM_MACHINE_RESET);
        Assert::AreEqual (2, forks, L"a reset");
    }


    //  LOADSTATE from the console or a client.
    TEST_METHOD (ALoadCommandBehindLiveIsQueued)
    {
        InMemoryPipeTransport                 transport;
        InMemoryFileSystem                    files;
        std::unique_ptr<MenuShell>            menuShell  = std::make_unique<MenuShell>();
        MenuShell                           & shell      = *menuShell;
        Rig                                   rig        ({}, {}, std::move (menuShell));
        std::unique_ptr<DebuggerController>   controller;
        DebuggerController                  * debugger   = nullptr;
        Reply                                 reply;



        rig.StepBehindASavedWrite();

        controller = std::make_unique<DebuggerController> (shell.GetMachine(), ControllerRig::Paused (shell.GetCpuManager()), transport, files, nullptr, 1);
        debugger   = controller.get();
        AssertSucceeded (controller->Open(), L"the debugger opens");
        shell.GetDebugger().AttachDebugger (std::move (controller));

        reply = debugger->GetSession().ExecuteLine ("LOADSTATE game.cassostate", CommandMode::AppleWin);

        Assert::IsTrue   (reply.status == CommandStatus::Ok);
        Assert::AreEqual (0, shell.dialogs);
        Assert::IsTrue   (shell.GetCpuManager().HasPendingCommands(), L"the load is queued");

        AssertNothingChanged (rig);
        shell.GetDebugger().CloseDebugger();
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


    //  A hard disk and a 3.5-inch disk with later writes in their files than at
    //  this point in history. The disks are flushed at this point first, or not.
    TEST_METHOD (AStateThatLoadsBehindLiveLeavesTheLaterWritesInTheFiles)
    {
        for (bool isFlushedBehindLive : { true, false })
        {
            Rig                  rig     ({ MakeCard (kExtraSlot, kpszApple35CardDevice, kpszApple35DriveDevice, kExtraPath) }, std::vector<Byte> (Sony35TestDrive::kDiskBytes, Sony35TestDrive::kOldMark));
            std::vector<Byte>    state   = rig.BuildState();
            BlockDeviceMedia   * hard    = dynamic_cast<BlockDeviceMedia *> (&rig.GetHardDisk());
            Sony35Drive        * floppy  = rig.shell->GetMachine().GetStorage().FindFloppy35 (kExtraSlot, 0);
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
                AssertLaterWritesInFiles (rig);
            }

            AssertSucceeded (rig.Load (state, error), L"the state loads");
            AssertLaterWritesInFiles (rig);

            AssertSucceeded (hard->Flush(),   L"Flush after the load");
            AssertSucceeded (floppy->Flush(), L"Flush after the load");
            AssertLaterWritesInFiles (rig);
        }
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


    //  The guest is in the middle of a write to a 3.5-inch disk when the machine
    //  moves behind live. The load saves the disk as it is at live, once the
    //  whole block is on it. The program is on the hard disk.
    TEST_METHOD (AStateThatLoadsBehindLiveSavesTheWholeBlockBeingWritten)
    {
        constexpr Word        kSpareBlock = 8;
        constexpr uint64_t    kSlice      = 1'000;
        constexpr uint64_t    kWriteCap   = 40'000'000;

        Rig                   rig         ({ MakeCard (kExtraSlot, kpszApple35CardDevice, kpszApple35DriveDevice, kExtraPath) }, std::vector<Byte> (Sony35TestDrive::kDiskBytes, Sony35TestDrive::kOldMark));
        MachineHost         & machine     = rig.shell->GetMachine();
        Sony35Drive         * floppy      = machine.GetStorage().FindFloppy35 (kExtraSlot, 0);
        std::vector<Byte>     state       = rig.BuildState();
        std::vector<Byte>     block;
        std::vector<Byte>     saved;
        MachineStateError     error;
        uint64_t              before      = 0;
        uint64_t              spent       = 0;
        uint64_t              frame       = 0;



        Assert::IsNotNull (floppy);

        PutWritingProgramOnHardDisk (rig, kSpareBlock);
        rig.StartHistory();

        while (spent < kWriteCap && !floppy->IsWriting())
        {
            if (spent >= frame)
            {
                before  = machine.GetRunner().GetPosition();
                frame  += kFrameCycles;
                rig.GetHistory().RecordFrame();
            }

            spent += machine.GetRunner().RunCycles (kSlice);
        }

        Assert::IsTrue (floppy->IsWriting(), L"the guest starts to write the block");
        block = GuestSession::GuestBytesAt (machine, kStart, BlockDeviceMedia::kBlockBytes);

        rig.GetHistory().RunCommand (ReverseCommand::Seek, before);
        Assert::IsTrue  (rig.IsBehindLive(), (L"the machine is behind live. Cut: " + TextEncoding::Utf8ToWide (rig.GetHistory().GetReverseHost()->GetController().GetSeeker().GetLastDivergence())).c_str());
        AssertSucceeded (rig.Load (state, error), L"the state loads");

        saved = rig.io.files.at (kExtraPath);
        saved = std::vector<Byte> (saved.begin() + kSpareBlock * BlockDeviceMedia::kBlockBytes, saved.begin() + (kSpareBlock + 1) * BlockDeviceMedia::kBlockBytes);
        Assert::IsTrue (saved == block, L"the file has the whole block");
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


    //  The same for a 3.5-inch disk, from a block image and from a WOZ file.
    TEST_METHOD (A35InchDiskThatCannotBeSavedChangesNothing)
    {
        CheckUnsaved35InchDisk (std::vector<Byte> (Sony35TestDrive::kDiskBytes, Sony35TestDrive::kOldMark));
    }


    TEST_METHOD (AWozDiskThatCannotBeSavedChangesNothing)
    {
        CheckUnsaved35InchDisk (Woz35Builder::Build (std::vector<Byte> (Sony35TestDrive::kDiskBytes / 2, Sony35TestDrive::kOldMark)));
    }


    TEST_METHOD (AStateWithOtherRomsChangesNothing)
    {
        Rig                   rig;
        MachineStateContents  contents = rig.BuildContents();



        contents.romIdentity++;

        AssertDeclined (rig, contents, "different ROM images");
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
    static constexpr uint64_t      kQuestionId  = 57;
    static constexpr int           kCardSlot    = 7;
    static constexpr int           kExtraSlot   = 5;
    static constexpr Byte          kLaterMark   = 0x5A;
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


    //  A shell whose menu commands use no file but the disks'.
    struct MenuShell : public ExitShell
    {
        //  A state for the load command, in place of a state file.
        std::vector<Byte>  state;
        HRESULT            hrCommand     = E_PENDING;

        int                dialogs       = 0;
        int                settingsSaves = 0;
        bool               hasNewCards   = false;



        int ShowModalDialog (const DialogDefinition &) override
        {
            dialogs++;
            return -1;
        }


        void SaveMachineSettings (const std::function<void (SettingsPanelState &)> &) override
        {
            settingsSaves++;
        }


        //  Cards in settings that differ from the running ones.
        std::vector<MachineCardChange> GetRunningCardChanges() override
        {
            return hasNewCards ? std::vector<MachineCardChange> (1) : std::vector<MachineCardChange>();
        }


        void LoadMachineState (const std::filesystem::path &) override
        {
            MachineStateError               error;
            std::vector<MachineCardChange>  changes;



            hrCommand = LoadMachineStateBytes (state, error, changes);
        }


        //  The saves a switch makes before it replaces the machine. The rest
        //  reads the machine's config from a file.
        HRESULT SwitchMachine (const std::wstring &) override
        {
            hrCommand = SaveBeforeSwitch (true);
            return hrCommand;
        }
    };


    struct RestartCard : public ShellSerialCard
    {
        using ShellSerialCard::ShellSerialCard;



        void PickRestart()
        {
            SerialCardNotice  notice;



            notice.kind    = SerialCardNoticeKind::FirmwareInstalled;
            notice.actions = { SerialCardNotice::kpszRestart, SerialCardNotice::kpszDismiss };

            Show     (notice);
            OnAction (0);
        }
    };


    enum class MenuAction
    {
        LoadState,
        SwitchMachine,
        PowerCycle,
        NewCards,
        PlugInDrive,
        UnplugDrive,
        SwapDrive,
        FirmwareRestart,
    };


    //  A shell with an Enhanced //e, two 5.25-inch disks mounted from bytes in
    //  slot 6 and a hard disk in slot 7, and any extra cards, whose disk is
    //  extraFile. A save of the disk in drive 1 goes to `file`, and a save to
    //  fullPath fails. A file dialog at exit is canceled, and its disk's path is
    //  in `fileDialogs`. The text of each box is in `reports`.
    struct Rig
    {
        std::vector<std::string>        fileDialogs;
        std::vector<std::wstring>       reports;
        FullDiskFileIo                  io;
        std::vector<Byte>               file     = BuildNibbleImage();
        std::vector<Byte>               written;
        std::string                     fullPath;
        std::function<void()>           onWrite;    // with the writes to the 5.25-inch disks
        std::unique_ptr<ExitShell>      shell;
        MachineBuildServices            services;
        MachineBuilder                  builder  { shell->GetMachine(), services };



        explicit Rig (const std::vector<SlotConfig>  & extraCards = {},
                      const std::vector<Byte>        & extraFile  = {},
                      std::unique_ptr<ExitShell>       rigShell   = std::make_unique<ExitShell>()) :
            shell (std::move (rigShell))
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


        void StartHistory()
        {
            EmulatorCommand  options;



            options.id   = IDM_DEBUG_REVERSE_OPTIONS;
            options.call = [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); };
            shell->DispatchCpuCommand (options);
        }


        //  Starts history over a loop with no soft switch in it, writes to both
        //  5.25-inch disks, and moves back to before the writes. The disks are
        //  saved first if isSaved. Otherwise the step back saves them, and its
        //  save to unsavedPath fails.
        void StepBehindAWrite (bool isSaved, const std::string & unsavedPath = kFloppyPath)
        {
            static constexpr Byte  kLoop[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

            MachineHost          & machine = shell->GetMachine();
            uint64_t               before  = 0;
            size_t                 i       = 0;
            int                    drive   = 0;



            for (i = 0; i < sizeof (kLoop); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
            }

            machine.GetCpu()->SetPC (kStart);

            StartHistory();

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

            if (!isSaved)
            {
                fullPath = unsavedPath;
            }

            GetHistory().RunCommand (ReverseCommand::Seek, before);
            Assert::IsTrue (IsBehindLive(), L"the machine is behind live");

            fullPath.clear();
        }
    };


    //  A boot program on the hard disk, which writes a copy of its boot block
    //  to a block of the disk in the 3.5-inch card's first drive.
    static void PutWritingProgramOnHardDisk (Rig & rig, Word block)
    {
        constexpr Byte       kUnit   = kExtraSlot * 16;
        BlockDeviceMedia   * hard    = dynamic_cast<BlockDeviceMedia *> (&rig.GetHardDisk());
        BootProgram          program;
        std::vector<Byte>    image;
        size_t               i       = 0;



        Assert::IsNotNull (hard);

        program.TransferBlocks (BootProgram::kWriteBlock, kExtraSlot, kUnit, block, 1, kStart);
        image = BootProgram::MakeBootDisk (program.Finish(), BootPayloadRig::kBytes800K);

        for (i = 0; i < image.size() / BlockDeviceMedia::kBlockBytes; i++)
        {
            auto  start = image.begin() + static_cast<ptrdiff_t> (i * BlockDeviceMedia::kBlockBytes);

            AssertSucceeded (hard->WriteBlock (static_cast<uint32_t> (i), std::vector<Byte> (start, start + BlockDeviceMedia::kBlockBytes)), L"WriteBlock");
        }
    }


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


    //  The forks HistoryDivergence::AllowCommand would queue on the UI thread.
    static void CountForks (EmulatorShell & shell, int & forks)
    {
        shell.GetCpuManager().SetCommandGate ([&shell, &forks] (WORD id, const std::string &)
        {
            bool  isBehindLive = shell.GetDebugger().GetDivergence().IsBehindLiveForUi();



            if (DivergenceGate::Judge (isBehindLive, DivergenceGate::IsStateChangingCommand (id)) == DivergenceVerdict::Fork)
            {
                forks++;
            }

            return true;
        });
    }


    static bool IsPortDriveAction (MenuAction action)
    {
        return action == MenuAction::PlugInDrive || action == MenuAction::UnplugDrive || action == MenuAction::SwapDrive;
    }


    static void PostFromMenu (MenuShell & shell, MenuAction action)
    {
        //  With no automatic state to delete.
        shell.GetMachine().GetConfig().isTemporary = true;

        switch (action)
        {
            case MenuAction::LoadState:
                shell.RequestLoadState ("C:\\States\\Saved.cassostate");
                break;

            case MenuAction::SwitchMachine:
                shell.RequestSwitchMachine ("Apple2c");
                break;

            case MenuAction::PowerCycle:
                shell.RequestPowerCycle();
                break;

            case MenuAction::NewCards:
                shell.hasNewCards = true;
                shell.RequestPowerCycle();
                break;

            case MenuAction::PlugInDrive:
                shell.ChangePortDrive (PortDriveChange::PlugIn, kpszApple35DriveDevice, 0);
                break;

            case MenuAction::UnplugDrive:
                shell.ChangePortDrive (PortDriveChange::Unplug, kpszApple35DriveDevice, 0);
                break;

            case MenuAction::SwapDrive:
                shell.ChangePortDrive (PortDriveChange::Swap, kpszApple35DriveDevice, 0);
                break;

            case MenuAction::FirmwareRestart:
                RestartCard (shell).PickRestart();
                break;
        }
    }


    //  The queued commands, in order, taken off the queue by the CPU thread.
    static std::vector<EmulatorCommand> TakeQueue (CpuManager & cpu)
    {
        std::vector<EmulatorCommand>  commands;
        std::atomic<bool>             isTaken  = false;
        HRESULT                       hr       = S_OK;



        Assert::IsTrue (cpu.HasPendingCommands(), L"a command is queued");

        hr = cpu.Start (nullptr, [&] (const EmulatorCommand & command) { commands.push_back (command); isTaken = true; }, nullptr, nullptr);
        AssertSucceeded (hr, L"Start");

        while (!isTaken)
        {
            std::this_thread::yield();
        }

        cpu.Stop();
        return commands;
    }


    //  The hard disk's and 3.5-inch disk's writes are flushed before the step
    //  back, or are in no file until the command.
    static void CheckMenuCommandBehindLive (MenuAction action, WORD id)
    {
        CheckMenuCommand (action, id, false, true);
        CheckMenuCommand (action, id, false, false);
    }


    static void CheckMenuCommandAtLive (MenuAction action, WORD id)
    {
        CheckMenuCommand (action, id, true, false);
    }


    static void CheckMenuCommand (MenuAction action, WORD id, bool isLive, bool isFlushed)
    {
        int                           forks     = 0;
        std::unique_ptr<MenuShell>    menuShell = std::make_unique<MenuShell>();
        MenuShell                   & shell     = *menuShell;
        Rig                           rig       ({ MakeCard (kExtraSlot, kpszApple35CardDevice, kpszApple35DriveDevice, kExtraPath) },
                                                 std::vector<Byte> (Sony35TestDrive::kDiskBytes, Sony35TestDrive::kOldMark),
                                                 std::move (menuShell));
        BlockDeviceMedia            * hard      = dynamic_cast<BlockDeviceMedia *> (&rig.GetHardDisk());
        Sony35Drive                 * floppy    = rig.shell->GetMachine().GetStorage().FindFloppy35 (kExtraSlot, 0);
        std::vector<EmulatorCommand>  commands;



        Assert::IsNotNull (hard);
        Assert::IsNotNull (floppy);

        shell.state = rig.BuildState();

        rig.onWrite = [&]
        {
            AssertSucceeded (hard->WriteBlock (0, std::vector<Byte> (BlockDeviceMedia::kBlockBytes, kLaterMark)), L"WriteBlock");
            Sony35TestDrive::WriteTrack (*floppy, kLaterMark, false);

            if (isFlushed)
            {
                AssertSucceeded (hard->Flush(),   L"Flush");
                AssertSucceeded (floppy->Flush(), L"Flush");
                AssertLaterWritesInFiles (rig);
            }
        };

        rig.StepBehindASavedWrite();

        if (isLive)
        {
            rig.GetHistory().RunCommand (ReverseCommand::GoLive, 0);
        }

        Assert::AreEqual (!isLive, rig.IsBehindLive());
        CountForks (shell, forks);

        PostFromMenu (shell, action);
        Assert::AreEqual (0, shell.dialogs, L"no dialog");
        Assert::AreEqual (0, forks, L"no fork");
        Assert::AreEqual (IsPortDriveAction (action) ? 1 : 0, shell.settingsSaves, L"a port drive change is saved");

        commands = TakeQueue (shell.GetCpuManager());
        Assert::AreEqual ((size_t) 1, commands.size());
        Assert::AreEqual (id, commands.front().id);
        shell.DispatchCpuCommand (commands.front());

        Assert::IsFalse (rig.IsBehindLive());
        Assert::IsTrue  (rig.file == rig.written, L"the 5.25-inch disk's file has the later write");

        if (id != IDM_MACHINE_POWERCYCLE)
        {
            AssertSucceeded (shell.hrCommand, L"the command");
            AssertLaterWritesInFiles (rig);
        }

        AssertSucceeded (rig.GetStore().GetFlusher().FlushAll(), L"FlushAll after the command");
        AssertSucceeded (hard->Flush(),   L"Flush after the command");
        AssertSucceeded (floppy->Flush(), L"Flush after the command");
        Assert::IsTrue  (rig.file == rig.written, L"the 5.25-inch disk's file after a flush");
        AssertLaterWritesInFiles (rig);
    }


    //  The 3.5-inch disk is in memory only, and its new file can't be written.
    static void CheckUnsaved35InchDisk (const std::vector<Byte> & extraFile)
    {
        Rig                    rig      ({ MakeCard (kExtraSlot, kpszApple35CardDevice, kpszApple35DriveDevice, kExtraPath) }, extraFile);
        MachineStateContents   contents = rig.BuildContents();
        Sony35Drive          * floppy   = rig.shell->GetMachine().GetStorage().FindFloppy35 (kExtraSlot, 0);
        MachineStateError      error;
        HRESULT                hr       = S_OK;



        Assert::IsNotNull (floppy);
        AssertSucceeded   (floppy->MoveToMemory (rig.io), L"MoveToMemory");
        rig.io.isFull = true;

        rig.StepBehindASavedWrite();

        hr = rig.Load (MakeFile (contents), error);
        Assert::IsTrue   (FAILED (hr), L"the load is declined");
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        Assert::IsTrue   (error.detail.contains ("Extra.img"), L"for the 3.5-inch disk");
        Assert::IsTrue   (rig.io.files.at (kExtraPath) == extraFile, L"the 3.5-inch disk's file is not written");

        AssertNothingChanged (rig);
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
        Assert::AreEqual (kLaterMark, rig.io.files.at (kExtraPath)[0], L"the 3.5-inch disk's file has the later write");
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
