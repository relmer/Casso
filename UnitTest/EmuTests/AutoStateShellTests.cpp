#include "Pch.h"

#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/FixtureRomSource.h"
#include "Core/TextEncoding.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedImageLoader.h"
#include "EmuTests/TestMachine.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/ShellDebugger.h"
#include "Config/UserConfigStore.h"
#include "UiTests/InMemoryFileSystem.h"
#include "resource.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStateShellTests
//
//  The shell's automatic state save. Its folder is a path under a file, so
//  every write fails and nothing is written anywhere.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AutoStateShellTests)
{
public:

    //  A save that fails at exit is reported through the exit report, since
    //  a notice posted to the window being destroyed never appears; a save
    //  that fails on a switch is not.
    TEST_METHOD (AFailedSaveAtExitIsReportedThroughTheExitReport)
    {
        std::unique_ptr<EmulatorShell>   shell            = std::make_unique<EmulatorShell>();
        MachineBuildServices             services;
        MachineBuilder                   builder          (shell->GetMachine(), services);
        FixtureRomSource                 source;
        std::string                      error;
        std::vector<std::wstring>        reports;
        wchar_t                          module[MAX_PATH] = {};
        DWORD                            length           = 0;
        HRESULT                          hr               = S_OK;



        hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, error);
        AssertSucceeded (hr, L"the shell's machine builds");

        //  The test host's executable is a file, so a folder under it cannot
        //  be written.
        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });

        shell->SaveAutoState (false);
        Assert::IsTrue (reports.empty(), L"a failure on a switch is posted as a notice");

        shell->SaveAutoState (true);
        Assert::AreEqual ((size_t) 1, reports.size(), L"a failure at exit is reported once");
        Assert::IsTrue   (reports[0].find (L"saved") != std::wstring::npos, L"as a save that failed");
    }


    //  The CPU thread releases the disk store's token as it stops, and the
    //  save at exit reads every drive, so the token is claimed on the window
    //  thread between the two.
    TEST_METHOD (TheSaveAtExitClaimsTheDisksAfterTheCpuThreadStops)
    {
        std::unique_ptr<EmulatorShell>   shell            = std::make_unique<EmulatorShell>();
        MachineBuildServices             services;
        MachineBuilder                   builder          (shell->GetMachine(), services);
        FixtureRomSource                 source;
        std::string                      error;
        std::vector<std::wstring>        reports;
        wchar_t                          module[MAX_PATH] = {};
        DWORD                            length           = 0;
        HRESULT                          hr               = S_OK;



        hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, error);
        AssertSucceeded (hr, L"the shell's machine builds");

        //  A folder under the test host's executable cannot be written, so
        //  nothing is saved anywhere.
        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });

        //  The token's state after OnCpuThreadStop.
        shell->GetMachine().ReleaseDiskOwnership();

        shell->StopCpuThreadAndSaveState();

        Assert::IsTrue (shell->GetMachine().GetDiskStore().GetThreadOwnership().IsHeldByCurrentThread(),
            L"the window thread has the token after the save");
        Assert::AreEqual ((size_t) 1, reports.size(), L"and the save ran");
    }


    //  A failed insert with no path, as for a drive that isn't attached, adds
    //  nothing to the recent disks. A success with no path adds nothing.
    TEST_METHOD (AnInsertWithNoPathIsNotARecentDisk)
    {
        std::unique_ptr<EmulatorShell>  shell      = std::make_unique<EmulatorShell>();
        const std::vector<std::string>  recent     = { "C:\\Disks\\Recent.dsk" };
        ShellDisks::MountCompletion     completion;



        shell->GetSettings().GetPrefs().recentDisks        = recent;
        shell->GetSettings().GetPrefs().recentDiskLoadedAt = { 7 };

        SetNotifyFunction ([] (const wchar_t *) {});
        completion.slot   = 6;
        completion.result = E_FAIL;
        shell->GetDisks().HandleMountCompletion (completion);
        shell->GetDisks().RecordRecentDisk (std::wstring(), S_OK);
        SetNotifyFunction (nullptr);

        Assert::IsTrue (shell->GetSettings().GetPrefs().recentDisks == recent, L"the list has the one disk it had");
        Assert::IsTrue (shell->GetSettings().GetPrefs().recentDiskLoadedAt == std::vector<std::int64_t> { 7 });
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycleHistoryTests
//
//  A //e shell running a loop with history on. The power cycle
//  command has kDiscardHistoryPayload, which discards the saved history; a
//  power cycle without it is part of history.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PowerCycleHistoryTests)
{
public:

    static constexpr Word      kStart       = 0x0800;
    static constexpr uint64_t  kFrameCycles = 17'030;
    static constexpr int       kBudgetMb    = 16;
    static constexpr int       kFrames      = 120;


    //  A hard disk's file changed after the state was saved. Keeping the
    //  state's disk saves it to a new file; using the changed file restarts
    //  the machine with it.
    TEST_METHOD (TheAnswerAboutAChangedHardDiskIsApplied)
    {
        FakeDiskFileIo                  io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        std::vector<Byte>               bytes;
        MachineStateError               error;
        MachineStateContents            contents;
        std::vector<RestoredImage>      images;
        uint64_t                        imageId  = 0;
        size_t                          files    = 0;
        HRESULT                         hr       = S_OK;



        io.files[kDiskPath]  = std::vector<Byte> (kDiskBytes, 0x11);
        io.stamps[kDiskPath] = FileStamp { kDiskBytes, 1 };

        BuildWithHardDisk (*shell, builder, io);
        files = io.files.size();

        hr = MachineStateFile::Build (shell->GetMachine(), bytes, error);
        AssertSucceeded (hr, L"Build");

        io.files[kDiskPath][0]            = 0xCC;
        io.stamps[kDiskPath].modifiedUnix = 50;

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineStateFile::Apply (shell->GetMachine(), contents, images, error);
        AssertSucceeded (hr, L"the state loads");

        shell->GetDisks().ReportRestoredImages (images);

        Assert::IsTrue   (GetHardDisk (*shell).IsInMemory());
        Assert::AreEqual (files, io.files.size(), L"no file is written before the answer");

        imageId = shell->GetMachine().GetStorage().GetImageId (true, kCardSlot, 0);
        Dispatch (*shell, IDM_DISK_RESOLVE_SAVED, std::format ("1 {} 0 {} {} {}", kCardSlot, (int) ChangeAction::KeepHeld, imageId, kDiskPath));

        Assert::IsFalse     (GetHardDisk (*shell).IsInMemory());
        Assert::AreNotEqual (std::string (kDiskPath), GetHardDisk (*shell).GetImagePath());
        Assert::AreEqual    (files + 1, io.files.size());
        Assert::AreEqual<int> (0x11, io.files[GetHardDisk (*shell).GetImagePath()][0]);
        Assert::AreEqual<int> (0xCC, io.files[kDiskPath][0], L"the changed file is not written");

        Dispatch (*shell, IDM_DISK_RESOLVE_SAVED, std::format ("1 {} 0 {} {} {}", kCardSlot, (int) ChangeAction::ReloadInPlace, imageId, kDiskPath));

        Assert::IsFalse  (GetHardDisk (*shell).IsInMemory());
        Assert::AreEqual (std::string (kDiskPath), GetHardDisk (*shell).GetImagePath());
    }


    //  A question about one hard disk is on screen when another one goes in the
    //  drive. The answer is about a disk that isn't there.
    TEST_METHOD (AnAnswerAboutAReplacedHardDiskDoesNotChangeTheNewOne)
    {
        for (ChangeAction action : { ChangeAction::ReloadInPlace, ChangeAction::KeepHeld })
        {
            FakeDiskFileIo                  io;
            MachineBuildServices            services;
            std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
            MachineBuilder                  builder    (shell->GetMachine(), services);
            uint64_t                        asked    = 0;
            size_t                          files    = 0;



            AddDiskFile (io);
            io.files[kNextDiskPath]  = std::vector<Byte> (kDiskBytes, 0x22);
            io.stamps[kNextDiskPath] = FileStamp { kDiskBytes, 1 };

            BuildWithHardDisk (*shell, builder, io);
            asked = shell->GetMachine().GetStorage().GetImageId (true, kCardSlot, 0);

            AssertSucceeded (shell->GetDisks().AttachHardDisk (kCardSlot, 0, kNextDiskPath), L"AttachHardDisk");

            io.files[kNextDiskPath][0]            = 0xCC;
            io.stamps[kNextDiskPath].modifiedUnix = 50;
            files                                 = io.files.size();

            Dispatch (*shell, IDM_DISK_RESOLVE_SAVED, std::format ("1 {} 0 {} {} {}", kCardSlot, (int) action, asked, kDiskPath));

            Assert::AreEqual (std::string (kNextDiskPath), GetHardDisk (*shell).GetImagePath());
            Assert::AreEqual (files, io.files.size(), L"no new file");
        }
    }


    //  The file picked for one hard disk isn't written with another one that is
    //  in the drive by then.
    TEST_METHOD (AFilePickedForAReplacedHardDiskIsNotWrittenWithTheNewOne)
    {
        const std::string               picked   = "C:\\Disks\\Picked.hdv";
        FakeDiskFileIo                  io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        uint64_t                        asked    = 0;



        AddDiskFile (io);
        io.files[kNextDiskPath]  = std::vector<Byte> (kDiskBytes, 0x22);
        io.stamps[kNextDiskPath] = FileStamp { kDiskBytes, 1 };

        BuildWithHardDisk (*shell, builder, io);
        asked = shell->GetMachine().GetStorage().GetImageId (true, kCardSlot, 0);

        AssertSucceeded (shell->GetDisks().AttachHardDisk (kCardSlot, 0, kNextDiskPath), L"AttachHardDisk");

        Dispatch (*shell, IDM_HARDDISK_SAVE_AS, std::format ("1 {} 0 {} {}", kCardSlot, asked, picked));

        Assert::IsFalse  (io.files.contains (picked));
        Assert::AreEqual (std::string (kNextDiskPath), GetHardDisk (*shell).GetImagePath());
    }


    //  A save that fails as Casso closes is reported in the exit report, since
    //  no message is handled by then.
    TEST_METHOD (ASaveThatFailsAsCassoClosesIsInTheExitReport)
    {
        const std::string               picked           = "C:\\Disks\\Picked.hdv";
        FakeDiskFileIo                  io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell            = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder            (shell->GetMachine(), services);
        std::vector<std::wstring>       reports;
        EmulatorCommand                 command;
        wchar_t                         module[MAX_PATH] = {};
        DWORD                           length           = 0;



        AddDiskFile (io);
        BuildWithHardDisk (*shell, builder, io);

        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });

        //  The disk isn't the one with this id, so the save fails.
        command.id      = IDM_HARDDISK_SAVE_AS;
        command.payload = std::format ("1 {} 0 0 {}", kCardSlot, picked);

        shell->GetCpuManager().Stop();
        shell->RunQueuedCommand (command);
        shell->StopCpuThreadAndSaveState();

        Assert::IsFalse  (reports.empty());
        Assert::AreEqual (std::wstring (L"\"Picked.hdv\" couldn't be saved."), reports[0]);
    }


    //  The state folder is under a file, so no state can be saved, and the
    //  disk that is only in memory goes to a new file.
    TEST_METHOD (ADiskInMemoryIsSavedAtExitWhenNoStateIs)
    {
        FakeDiskFileIo                  io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell            = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder            (shell->GetMachine(), services);
        std::vector<std::wstring>       reports;
        std::vector<Byte>               before;
        std::string                     copy;
        wchar_t                         module[MAX_PATH] = {};
        DWORD                           length           = 0;



        io.files[kDiskPath]  = std::vector<Byte> (kDiskBytes, 0x11);
        io.stamps[kDiskPath] = FileStamp { kDiskBytes, 1 };
        before               = io.files[kDiskPath];

        BuildWithHardDisk (*shell, builder, io);
        shell->GetMachine().SetCurrentMachineName (L"Machine with no config");

        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });
        shell->SetExitPicker  ([] (const std::string &, std::wstring &) { return false; });

        io.files[kDiskPath][0]            = 0xCC;
        io.stamps[kDiskPath].modifiedUnix = 50;
        AssertSucceeded (GetHardDisk (*shell).MoveToMemory (io), L"MoveToMemory");

        shell->SaveAtExit();

        copy = GetHardDisk (*shell).GetImagePath();
        Assert::AreNotEqual (std::string (kDiskPath), copy);
        Assert::IsTrue      (io.files.at (copy) == before);
        Assert::AreEqual    ((size_t) 2, reports.size(), L"the state that wasn't saved, and the disk's new file");
    }


    //  The text at exit is about another program only when one changed the
    //  file.
    TEST_METHOD (TheExitReportHasTheReasonADiskIsInANewFile)
    {
        for (bool isChanged : { false, true })
        {
            FullDiskFileIo                  io;
            MachineBuildServices            services;
            std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
            MachineBuilder                  builder    (shell->GetMachine(), services);
            BlockDeviceMedia              * media    = nullptr;
            std::vector<std::wstring>       reports;
            std::wstring                    copy;
            std::wstring                    expected;



            AddDiskFile (io);
            BuildWithHardDisk (*shell, builder, io);
            shell->GetMachine().GetConfig().isTemporary = true;
            shell->SetExitReport ([&reports] (const std::wstring & text) { reports.push_back (text); });

            media = dynamic_cast<BlockDeviceMedia *> (&GetHardDisk (*shell));
            Assert::IsNotNull (media);
            AssertSucceeded   (media->WriteBlock (1, std::vector<Byte> (BlockDeviceMedia::kBlockBytes, 0x22)), L"WriteBlock");

            if (isChanged)
            {
                io.files[kDiskPath][0]            = 0xCC;
                io.stamps[kDiskPath].modifiedUnix = 50;
            }

            shell->SaveAtExit();

            copy     = std::filesystem::path (GetHardDisk (*shell).GetImagePath()).filename().wstring();
            expected = isChanged ? std::format (L"Another program modified \"Hard Disk.hdv\". The disk in the drive was saved as \"{}\", and no changes were made to \"Hard Disk.hdv\".", copy)
                                 : std::format (L"\"Hard Disk.hdv\" couldn't be written. The disk in the drive was saved as \"{}\" in the same folder.", copy);

            Assert::AreEqual ((size_t) 1, reports.size());
            Assert::AreEqual (expected, reports[0]);
        }
    }


    //  No file beside the old one can be written, so the user picks one. The
    //  first pick fails and the file dialog opens again.
    TEST_METHOD (ADiskThatCannotBeSavedAtExitGoesToThePickedFile)
    {
        PickyDiskFileIo             io;
        std::vector<std::wstring>   reports;
        std::vector<std::string>    asked;
        std::vector<std::wstring>   picks = { L"C:\\Full\\Copy.hdv", L"D:\\Copy.hdv" };



        io.writable = "D:\\Copy.hdv";
        RunExit (io, picks, reports, asked);

        Assert::IsTrue   (asked == std::vector<std::string> { kDiskPath, kDiskPath });
        Assert::IsTrue   (io.files.at ("D:\\Copy.hdv") == std::vector<Byte> (kDiskBytes, 0x11));
        Assert::AreEqual ((size_t) 2, reports.size(), L"the state that wasn't saved, and the first pick");
    }


    //  The folder the disk's file is in can't be written, and the copy folder
    //  can.
    TEST_METHOD (ADiskThatCannotBeSavedInItsFolderAtExitGoesToTheCopyFolder)
    {
        PickyDiskFileIo             io;
        std::vector<std::wstring>   reports;
        std::vector<std::string>    asked;
        std::vector<std::wstring>   picks;
        std::string                 copy;



        io.writableFolder = kCopyFolder;
        RunExit (io, picks, reports, asked);

        for (const auto & [path, bytes] : io.files)
        {
            copy = path.starts_with (kCopyFolder) ? path : copy;
        }

        Assert::IsTrue   (asked.empty());
        Assert::IsFalse  (copy.empty());
        Assert::IsTrue   (io.files.at (copy) == std::vector<Byte> (kDiskBytes, 0x11));
        Assert::AreEqual ((size_t) 2, reports.size(), L"the disk's new file, and the state that wasn't saved");
        Assert::IsTrue   (reports[0].contains (L" in \"D:\\Saved Disks\""), reports[0].c_str());
    }


    TEST_METHOD (ACanceledDialogAtExitReportsTheUnsavedDisk)
    {
        PickyDiskFileIo             io;
        std::vector<std::wstring>   reports;
        std::vector<std::string>    asked;
        std::vector<std::wstring>   picks;



        RunExit (io, picks, reports, asked);

        Assert::AreEqual ((size_t) 1, asked.size());
        Assert::AreEqual ((size_t) 2, reports.size());
        Assert::AreEqual (std::wstring (L"\"Hard Disk.hdv\" has changes that couldn't be saved."), reports[0]);
    }


    //  After a state load for a debugger client, a command replaces the question
    //  about a changed file. For the user the question is posted to the window,
    //  and there is no window here.
    TEST_METHOD (AClientsLoadAnswersTheQuestionAboutAChangedFile)
    {
        for (bool isUnattended : { false, true })
        {
            FakeDiskFileIo              io;
            MachineBuildServices        services;
            std::unique_ptr<ExitShell>  shell   = std::make_unique<ExitShell>();
            MachineBuilder              builder   (shell->GetMachine(), services);
            EmulatorCommand             command;
            RestoredImage               image;



            AddDiskFile (io);
            BuildWithHardDisk (*shell, builder, io);

            image.isHardDisk = true;
            image.isInDrive  = true;
            image.slot       = kCardSlot;
            image.path       = kDiskPath;
            image.file       = RestoredImageFile::Changed;

            command.id           = IDM_DEBUG_VIEW;
            command.isUnattended = isUnattended;
            command.call         = [&shell, &image] (IDebugCommandTarget &) { shell->GetDisks().ReportImage (image); };

            shell->DispatchCpuCommand (command);

            Assert::AreEqual (isUnattended, shell->HasPendingCommandsForTest());
        }
    }


    //  Each choice of a debugger client's EXIT, with a disk whose file can't be
    //  written and room for a new one, and then with room for none.
    TEST_METHOD (AClientsExitTreatsAnUnsavedDiskAsItsChoiceSpecifies)
    {
        static constexpr struct
        {
            UnsavedDisksChoice  choice;
            bool                hasRoom;
            bool                isClosing;
            bool                isSaved;
        } kCases[] =
        {
            { UnsavedDisksChoice::Copy,    true,  true,  true  },
            { UnsavedDisksChoice::Copy,    false, false, false },
            { UnsavedDisksChoice::Discard, true,  true,  false },
            { UnsavedDisksChoice::Fail,    true,  false, false },
        };



        for (const auto & test : kCases)
        {
            PickyDiskFileIo             io;
            MachineBuildServices        services;
            std::unique_ptr<ExitShell>  shell   = std::make_unique<ExitShell>();
            MachineBuilder              builder   (shell->GetMachine(), services);
            int                         asked   = 0;
            int                         reports = 0;
            ExitOutcome                 outcome;
            MSG                         msg     = {};
            std::string                 copy;



            AddDiskFile (io);
            BuildWithHardDisk (*shell, builder, io);
            shell->GetMachine().SetCurrentMachineName (L"Machine with no config");
            shell->SetExitReport ([&reports] (const std::wstring &) { reports++; });
            shell->SetExitPicker ([&asked] (const std::string &, std::wstring &) { asked++; return false; });
            AssertSucceeded (GetHardDisk (*shell).MoveToMemory (io), L"MoveToMemory");

            io.isPicky = !test.hasRoom;
            outcome    = shell->RequestExitForTest ({ SavedStateChoice::Keep, test.choice });
            copy       = GetHardDisk (*shell).GetImagePath();

            while (PeekMessageW (&msg, nullptr, WM_CLOSE, WM_CLOSE, PM_REMOVE))
            {
            }

            Assert::AreEqual (test.isClosing, outcome.IsClosing(), TextEncoding::Utf8ToWide (outcome.problem).c_str());
            Assert::AreEqual (test.isSaved, copy != kDiskPath);
            Assert::AreEqual (test.isSaved ? 1 : 0, (int) io.files.count (copy == kDiskPath ? std::string() : copy));
            Assert::AreEqual (test.isClosing ? (size_t) 1 : (size_t) 0, outcome.lines.size());

            if (test.isSaved)
            {
                Assert::AreEqual (std::format ("\"{}\" was saved as \"{}\".", kDiskPath, copy), outcome.lines[0]);
            }
            else if (test.isClosing)
            {
                Assert::AreEqual (std::format ("The changes to \"{}\" weren't saved.", kDiskPath), outcome.lines[0]);
            }
            else
            {
                Assert::AreEqual (std::format ("\"{}\" has changes that couldn't be saved. Casso is still open.", kDiskPath), outcome.problem);
            }

            Assert::AreEqual (0, asked);
            Assert::AreEqual (0, reports);
        }
    }


    //  The machine and its disk are as they were, and a later switch works.
    TEST_METHOD (ASwitchStopsWhenADiskCannotBeSaved)
    {
        PickyDiskFileIo                 io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        std::string                     copy;
        HRESULT                         hr       = S_OK;



        AddDiskFile (io);
        BuildWithHardDisk (*shell, builder, io);
        AssertSucceeded (GetHardDisk (*shell).MoveToMemory (io), L"MoveToMemory");

        hr = shell->SaveBeforeSwitch (true);

        AssertFailed     (hr);
        Assert::AreEqual (std::string (kDiskPath), shell->GetUnsavedAtSwitch());
        Assert::IsTrue   (GetHardDisk (*shell).IsInMemory());

        io.isPicky = false;
        AssertSucceeded  (shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");
        Assert::IsTrue   (shell->GetUnsavedAtSwitch().empty());

        copy = GetHardDisk (*shell).GetImagePath();
        Assert::AreNotEqual (std::string (kDiskPath), copy);
        Assert::IsTrue      (io.files.at (copy) == std::vector<Byte> (kDiskBytes, 0x11));
    }


    //  The machine has cards that settings don't, as after an automatic state
    //  with other cards. A state with the running machine's cards loads into
    //  it without a rebuild. No machine config has this machine's name, so the
    //  load fails if it looks for one.
    TEST_METHOD (AStateWithTheRunningCardsLoadsWithoutARebuild)
    {
        FakeDiskFileIo                  io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        std::vector<Byte>               bytes;
        MachineStateError               error;
        std::vector<MachineCardChange>  changes;
        const ISavedImageDrive        * drive    = nullptr;



        io.files[kDiskPath]  = std::vector<Byte> (kDiskBytes, 0x11);
        io.stamps[kDiskPath] = FileStamp { kDiskBytes, 1 };

        BuildWithHardDisk (*shell, builder, io);
        shell->GetMachine().SetCurrentMachineName (L"Machine with no config");
        drive = &GetHardDisk (*shell);

        AssertSucceeded  (MachineStateFile::Build (shell->GetMachine(), bytes, error), L"Build");
        AssertSucceeded  (shell->LoadMachineStateBytes (bytes, error, changes), L"the state loads");
        Assert::IsTrue   (changes.empty());
        Assert::IsTrue   (drive == &GetHardDisk (*shell), L"the same machine");
        Assert::IsTrue   (drive->HasImage());
    }


    TEST_METHOD (ThePowerCycleCommandDiscardsTheSavedHistory)
    {
        std::unique_ptr<EmulatorShell>  shell  = MakeShell();
        size_t                          before = 0;



        RunFrames (*shell, kFrames);
        before = GetKeyframeCount (*shell);
        Assert::IsTrue (before > 1, L"history saved before the power cycle");

        Dispatch (*shell, IDM_MACHINE_POWERCYCLE, EmulatorShell::kDiscardHistoryPayload);

        Assert::IsTrue (GetKeyframeCount (*shell) <= 1, L"history begins again at the new power-on");

        StartLoop (*shell);
        RunFrames (*shell, kFrames);
        Assert::IsTrue (GetKeyframeCount (*shell) > 1, L"and recording goes on");
    }


    //  A debugger client's eject of a disk that can't be saved is journaled,
    //  and the disk is in the drive after it, so history has a boundary
    //  keyframe there.
    TEST_METHOD (AClientsFailedEjectTakesABoundaryKeyframe)
    {
        constexpr int                   kSlot   = 6;
        std::unique_ptr<EmulatorShell>  shell   = MakeShell();
        DiskImageStore                & store   = shell->GetMachine().GetDiskStore();
        const KeyframeArena           * arena   = nullptr;
        DiskImage                     * image   = nullptr;
        uint64_t                        ejected = 0;
        EmulatorCommand                 command;
        HRESULT                         hr      = S_OK;



        store.SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return E_ACCESSDENIED; });

        hr = store.MountFromBytes (kSlot, 0, "client.dsk", DiskFormat::Dsk, std::vector<Byte> (DiskImage::kDos33ImageSize, 0));
        AssertSucceeded (hr, L"MountFromBytes");

        image = store.GetImage (kSlot, 0);
        Assert::IsNotNull (image);

        RunFrames (*shell, kFrames);
        shell->GetMachine().GetRunner().StepOne();
        image->WriteBit (0, 0, image->ReadBit (0, 0) ^ 1);

        command.id           = IDM_DISK_EJECT1;
        command.isUnattended = true;
        shell->DispatchCpuCommand (command);

        Assert::IsTrue (store.IsMounted (kSlot, 0), L"the disk is in the drive");

        ejected = shell->GetMachine().GetRunner().GetPosition();
        shell->GetMachine().GetRunner().StepOne();

        arena = &shell->GetDebugger().GetHistory().GetReverseHost()->GetController().GetKeyframes().GetArena();
        Assert::IsTrue   (arena->GetInfo (arena->GetCount() - 1).isBoundary);
        Assert::AreEqual (ejected, arena->GetInfo (arena->GetCount() - 1).position);
    }


    //  Behind live, a debugger client's exit saves the live disk, not the
    //  one from history, and the machine is where it was.
    TEST_METHOD (AClientsExitBehindLiveSavesTheLiveDisk)
    {
        constexpr int                   kSlot     = 6;
        constexpr Byte                  kPastFill = 0x22;
        constexpr Byte                  kLiveFill = 0x11;
        std::unique_ptr<ExitShell>      shell     = MakeShell();
        MachineHost                   & machine   = shell->GetMachine();
        DiskImageStore                & store     = machine.GetDiskStore();
        DiskImage                     * disk      = nullptr;
        DiskImage                     * other     = nullptr;
        uint64_t                        early     = 0;
        std::vector<Byte>               file;
        ReverseResult                   result;
        ExitOutcome                     outcome;
        MSG                             msg       = {};
        HRESULT                         hr        = S_OK;



        store.SetFlushSink ([&file] (const std::string &, const std::vector<Byte> & bytes) { file = bytes; return S_OK; });

        hr = store.MountFromBytes (kSlot, 0, "client.dsk", DiskFormat::Dsk, std::vector<Byte> (DiskImage::kDos33ImageSize, kPastFill));
        AssertSucceeded (hr, L"MountFromBytes");

        hr = store.MountFromBytes (kSlot, 1, "other.dsk", DiskFormat::Dsk, std::vector<Byte> (DiskImage::kDos33ImageSize, kLiveFill));
        AssertSucceeded (hr, L"MountFromBytes");

        disk  = store.GetImage (kSlot, 0);
        other = store.GetImage (kSlot, 1);
        Assert::AreEqual (disk->GetTrackBitCount (0), other->GetTrackBitCount (0));

        RunFrames (*shell, kFrames);
        early = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        for (size_t bit = 0; bit < disk->GetTrackBitCount (0); bit++)
        {
            disk->WriteBit (0, bit, other->ReadBit (0, bit));
        }

        store.NotifyMediaChanged();
        RunFrames (*shell, kFrames);

        hr = store.GetFlusher().FlushForClientEject (kSlot, 0);
        AssertSucceeded  (hr, L"FlushForClientEject");
        Assert::AreEqual (kLiveFill, file.at (0));

        hr = shell->GetDebugger().GetHistory().GetReverseHost()->Execute (ReverseCommand::Seek, early, nullptr, result);
        AssertSucceeded  (hr, L"the rewind");
        Assert::AreEqual (early, machine.GetRunner().GetPosition());

        outcome = shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Fail });

        while (PeekMessageW (&msg, nullptr, WM_CLOSE, WM_CLOSE, PM_REMOVE))
        {
        }

        Assert::IsTrue   (outcome.IsClosing());
        Assert::AreEqual (early, machine.GetRunner().GetPosition());
        Assert::AreEqual (kLiveFill, file.at (0));
    }


    TEST_METHOD (APowerCycleIsPartOfTheSavedHistory)
    {
        std::unique_ptr<EmulatorShell>  shell  = MakeShell();
        size_t                          before = 0;



        RunFrames (*shell, kFrames);
        before = GetKeyframeCount (*shell);

        Dispatch (*shell, IDM_MACHINE_POWERCYCLE, std::string());

        Assert::IsTrue (GetKeyframeCount (*shell) >= before, L"the power cycle keeps history");
    }


private:

    //  The disk manager's, which the power cycle remounts through.
    static inline UserConfigStore     s_config { L"C:\\Casso\\User" };
    static inline InMemoryFileSystem  s_fileSystem;


    static constexpr int           kCardSlot  = 7;
    static constexpr size_t        kDiskBytes = 4096 * BlockDeviceMedia::kBlockBytes;
    static constexpr const char  * kDiskPath  = "C:\\Disks\\Hard Disk.hdv";

    static constexpr const char  * kNextDiskPath = "C:\\Disks\\Next Disk.hdv";


    //  Every whole-file write fails but one to `writable`, as with a full drive
    //  and another with room.
    struct PickyDiskFileIo : public FakeDiskFileIo
    {
        std::string  writable;
        std::string  writableFolder;
        bool         isPicky = true;



        HRESULT WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) override
        {
            failNextWrite = isPicky && path != writable && (writableFolder.empty() || !path.starts_with (writableFolder));
            return FakeDiskFileIo::WriteAllBytes (path, bytes);
        }
    };


    static constexpr const char  * kCopyFolder = "D:\\Saved Disks";


    //  Every write to the hard disk's file fails, as with a full drive.
    struct FullDiskFileIo : public FakeDiskFileIo
    {
        HRESULT WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override
        {
            failNextWrite = path == kDiskPath;
            return FakeDiskFileIo::WriteAt (path, offset, bytes);
        }
    };


    static void AddDiskFile (FakeDiskFileIo & io)
    {
        io.files[kDiskPath]  = std::vector<Byte> (kDiskBytes, 0x11);
        io.stamps[kDiskPath] = FileStamp { kDiskBytes, 1 };
    }


    //  Exit with a hard disk in memory and no folder for a state. `picks` are
    //  the files picked in the dialog, in order, and then it is canceled.
    static void RunExit (PickyDiskFileIo & io, const std::vector<std::wstring> & picks, std::vector<std::wstring> & outReports, std::vector<std::string> & outAsked)
    {
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell            = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder            (shell->GetMachine(), services);
        wchar_t                         module[MAX_PATH] = {};
        DWORD                           length           = 0;



        AddDiskFile (io);
        BuildWithHardDisk (*shell, builder, io);
        shell->GetMachine().SetCurrentMachineName (L"Machine with no config");

        length = GetModuleFileNameW (nullptr, module, MAX_PATH);
        Assert::IsTrue (length > 0, L"the test host's path");

        shell->SetStateFolder (std::filesystem::path (module) / L"States");
        shell->SetExitReport  ([&outReports] (const std::wstring & text) { outReports.push_back (text); });

        shell->SetExitPicker  ([&picks, &outAsked] (const std::string & path, std::wstring & outPath)
        {
            size_t  index = outAsked.size();



            outAsked.push_back (path);
            outPath = (index < picks.size()) ? picks[index] : std::wstring();
            return index < picks.size();
        });

        shell->GetMachine().GetStorage().SetCopyFolder (kCopyFolder);

        AssertSucceeded (GetHardDisk (*shell).MoveToMemory (io), L"MoveToMemory");
        shell->SaveAtExit();
    }


    struct ExitShell : public EmulatorShell
    {
        using EmulatorShell::RequestExitForTest;
        using EmulatorShell::HasPendingCommandsForTest;
    };


    //  A //e with a hard disk. The caller has the builder, which the machine
    //  uses to change banking.
    static void BuildWithHardDisk (EmulatorShell & shell, MachineBuilder & builder, FakeDiskFileIo & io)
    {
        MachineHost           & machine = shell.GetMachine();
        const BlockCardSpec   * spec    = BlockDeviceCatalog::FindCard (kpszAppleScsiCardDevice);
        MachineConfig           config;
        SlotConfig              slot;
        PortConfig              port;
        HRESULT                 hr      = S_OK;



        Assert::IsNotNull (spec);

        port.device   = kpszHd20scDevice;
        port.image    = kDiskPath;
        slot.slot     = kCardSlot;
        slot.device   = kpszAppleScsiCardDevice;
        slot.ports    = { port };
        slot.firmware = spec->defaultFirmware;

        TestMachine::LoadConfig ("Apple2eEnhanced", config);
        TestMachine::ResolveCard ("Apple2eEnhanced", slot);
        config.slots = { slot };

        machine.GetStorage().SetBlockMediaFileIo (&io);
        machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
        machine.SetVideoTiming        (std::make_unique<VideoTiming>());
        machine.SetCurrentMachineName (L"Apple2eEnhanced");
        machine.GetConfig() = config;

        hr = builder.Build (config);
        AssertSucceeded (hr, L"the shell's machine builds");

        machine.PowerCycle();
        shell.GetDebugger().PrepareFramebuffers();
        shell.GetDisks().Initialize (s_config, s_fileSystem, true);
    }


    static ISavedImageDrive & GetHardDisk (EmulatorShell & shell)
    {
        ISavedImageDrive  * drive = shell.GetMachine().GetStorage().FindImageDrive (true, kCardSlot, 0);



        Assert::IsNotNull (drive);
        return *drive;
    }


    static std::unique_ptr<ExitShell> MakeShell()
    {
        std::unique_ptr<ExitShell>      shell    = std::make_unique<ExitShell>();
        MachineHost                   & machine  = shell->GetMachine();
        MachineBuildServices            services;
        MachineBuilder                  builder (machine, services);
        MachineConfig                   config;
        HRESULT                         hr       = S_OK;



        TestMachine::LoadConfig ("Apple2e", config);
        config.slots.clear();

        machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
        machine.SetVideoTiming        (std::make_unique<VideoTiming>());
        machine.SetCurrentMachineName (L"Apple2e");
        machine.GetConfig() = config;

        hr = builder.Build (config);
        AssertSucceeded (hr, L"the shell's machine builds");

        machine.PowerCycle();
        StartLoop (*shell);

        shell->GetDebugger().PrepareFramebuffers();
        shell->GetDisks().Initialize (s_config, s_fileSystem, true);

        Dispatch (*shell, IDM_DEBUG_REVERSE_OPTIONS, [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); });

        return shell;
    }


    //  A loop that doesn't touch a soft switch, run instead of the ROM: the
    //  builder that wires banking changes is gone once MakeShell returns.
    static void StartLoop (EmulatorShell & shell)
    {
        static constexpr Byte  kLoop[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

        MachineHost  & machine = shell.GetMachine();
        size_t         i       = 0;



        for (i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
        }

        machine.GetCpu()->SetPC (kStart);
    }


    static void Dispatch (EmulatorShell & shell, WORD id, DebugCall call)
    {
        EmulatorCommand  command;



        command.id   = id;
        command.call = std::move (call);

        shell.DispatchCpuCommand (command);
    }


    static void Dispatch (EmulatorShell & shell, WORD id, const std::string & payload)
    {
        EmulatorCommand  command;



        command.id      = id;
        command.payload = payload;

        shell.DispatchCpuCommand (command);
    }


    static void RunFrames (EmulatorShell & shell, int count)
    {
        int  i = 0;



        for (i = 0; i < count; i++)
        {
            shell.GetDebugger().GetHistory().RecordFrame();
            shell.GetMachine().GetRunner().RunCycles (kFrameCycles);
        }
    }


    static size_t GetKeyframeCount (EmulatorShell & shell)
    {
        const ReverseHost  * host = shell.GetDebugger().GetHistory().GetReverseHost();



        Assert::IsNotNull (host, L"history is on");

        return host->GetController().GetKeyframes().GetArena().GetCount();
    }
};
