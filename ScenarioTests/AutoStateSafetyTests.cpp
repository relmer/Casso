#include "Pch.h"
#include "FakeDiskFileIo.h"
#include "TestMachine.h"
#include "UiTests/InMemoryFileSystem.h"
#include "Config/UserConfigStore.h"
#include "Core/Prng.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Seams/Win32DiskFileIo.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineStorage.h"
#include "Shell/ShellDebugger.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/RomDevice.h"
#include "Shell/AutoStatePolicy.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Shell/MachineStateFile.h"
#include "HResultAssert.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStateSafetyTests
//
//  An automatic state is the user's only copy of their session, so nothing
//  that fails may change it: a resume that fails only reads the file, and
//  after a replacement that fails partway the earlier file is as it was. Each
//  test writes a real automatic state into a folder of its own under the
//  temporary folder and compares the file byte for byte afterward.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AutoStateSafetyTests)
{
public:

    static constexpr const wchar_t *  kMachineName = L"Apple2e";
    static constexpr uint64_t         kRunCycles   = 200000;

    TEST_METHOD_INITIALIZE (MakeFolder)
    {
        std::error_code  ec;



        m_folder = std::filesystem::temp_directory_path (ec) / std::format (L"CassoAutoState-{}", GetCurrentProcessId());
        std::filesystem::create_directories (m_folder, ec);
    }


    TEST_METHOD_CLEANUP (RemoveFolder)
    {
        std::error_code  ec;



        std::filesystem::remove_all (m_folder, ec);
    }


    TEST_METHOD (AFailedResumeChangesNoByteOfTheStateFile)
    {
        std::filesystem::path  path     = AutoStatePolicy::GetAutoStatePath (m_folder, kMachineName);
        std::vector<Byte>      before;
        std::vector<Byte>      after;
        MachineStateContents   contents;
        MachineStateError      error;
        TestMachine            patched ("Apple2e");
        HRESULT                hr       = S_OK;



        before = SaveState (path);

        PatchRom (patched);

        hr = MachineStateFile::Parse (ReadFile (path), contents, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineStateFile::Apply (patched, contents, error);
        Assert::IsTrue (FAILED (hr), L"a state saved with other ROM images does not resume");
        Assert::AreEqual (std::string ("different ROM images"), error.label);

        after = ReadFile (path);
        Assert::IsTrue (before == after, L"the automatic state file is byte for byte as it was");
    }


    TEST_METHOD (AFailedReplacementChangesNoByteOfTheEarlierState)
    {
        constexpr size_t       kNewerBytes = 4096;
        constexpr Byte         kNewerFill  = 0x5A;
        std::filesystem::path  path        = AutoStatePolicy::GetAutoStatePath (m_folder, kMachineName);
        std::vector<Byte>      before;
        std::vector<Byte>      newer       (kNewerBytes, kNewerFill);
        HANDLE                 open        = INVALID_HANDLE_VALUE;
        HRESULT                hr          = S_OK;



        before = SaveState (path);

        // Another program has the state open without delete sharing, as a
        // backup tool or a second Casso might, so the final rename fails after
        // the new state has been written in full to its temporary file.
        open = CreateFileW (path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Assert::IsTrue (open != INVALID_HANDLE_VALUE, L"the state file is held open");

        hr = DiskFileCommit::WriteFileAtomically (path.string(), newer);

        CloseHandle (open);

        Assert::IsTrue (FAILED (hr), L"replacing a state another program holds open fails");
        Assert::IsTrue (before == ReadFile (path), L"the earlier automatic state is byte for byte as it was");
    }


    //  The shell's automatic save and resume with a hard disk's real file. An
    //  untouched file is on its drive after the resume. With a file that another
    //  program changed, the machine resumes with the state's disk in memory, and
    //  the changed file isn't written.
    TEST_METHOD (AChangedHardDiskFileResumesWithTheStatesDisk)
    {
        constexpr Word                  kMark    = 0x0300;
        constexpr Byte                  kBefore  = 0x5A;
        constexpr uint32_t              kBlock   = 9;
        std::filesystem::path           diskPath = m_folder / L"Hard Disk.hdv";
        Win32DiskFileIo                 io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        std::vector<Byte>               read       (BlockDeviceMedia::kBlockBytes, 0);
        HRESULT                         hr       = S_OK;



        WriteDisk (diskPath, 0x11);
        BuildWithHardDisk (*shell, builder, io, diskPath.string());
        shell->SetStateFolder (m_folder);

        shell->GetMachine().GetMemoryBus().WriteByte (kMark, kBefore);
        shell->SaveAutoState (true);
        Assert::IsTrue (std::filesystem::exists (shell->GetAutoStatePath()), L"the state is saved at exit");

        shell->GetMachine().GetMemoryBus().WriteByte (kMark, 0);
        Resume (*shell);
        Assert::AreEqual<int> (kBefore, shell->GetMachine().GetMemoryBus().ReadByte (kMark), L"the state resumes with its file untouched");
        Assert::IsFalse (GetHardDisk (*shell).IsInMemoryCopy());

        shell->SaveAutoState (true);
        Assert::IsFalse (GetHardDisk (*shell).IsInMemoryCopy());

        WriteDisk (diskPath, 0xCC);
        std::filesystem::last_write_time (diskPath, std::filesystem::file_time_type::clock::now() + std::chrono::seconds (10));

        shell->GetMachine().GetMemoryBus().WriteByte (kMark, 0);
        Resume (*shell);

        hr = GetHardDisk (*shell).ReadBlock (kBlock, read);
        AssertSucceeded (hr, L"ReadBlock");
        Assert::AreEqual<int> (0x11, read[0], L"the state's disk is in the drive");
        Assert::IsTrue        (GetHardDisk (*shell).IsInMemoryCopy());
        Assert::AreEqual<int> (kBefore, shell->GetMachine().GetMemoryBus().ReadByte (kMark), L"the program from the state is running");
        Assert::AreEqual<int> (0xCC, std::ifstream (diskPath, std::ios::binary).get(), L"the changed file isn't written");
    }


    //  A disk that is only in memory is in a file after an exit and after a
    //  machine switch, and the state that is saved has that file.
    TEST_METHOD (ADiskInMemoryIsInAFileWhenAStateIsSavedToo)
    {
        for (bool isExit : { true, false })
        {
            std::filesystem::path           diskPath = m_folder / std::format (L"Disk {}.hdv", isExit);
            Win32DiskFileIo                 io;
            MachineBuildServices            services;
            std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
            MachineBuilder                  builder    (shell->GetMachine(), services);
            std::string                     copy;
            HRESULT                         hr       = S_OK;



            WriteDisk (diskPath, 0x11);
            BuildWithHardDisk (*shell, builder, io, diskPath.string());
            shell->SetStateFolder (m_folder);
            shell->SetExitReport  ([] (const std::wstring &) {});
            shell->SetExitPicker  ([] (const std::string &, std::wstring &) { Assert::Fail (L"a file dialog"); return false; });

            hr = GetHardDisk (*shell).MoveToMemory (io);
            AssertSucceeded (hr, L"MoveToMemory");

            if (isExit)
            {
                shell->SaveAtExit();
            }
            else
            {
                hr = shell->SaveBeforeSwitch (false);
                AssertSucceeded (hr, L"SaveBeforeSwitch");
            }

            copy = GetHardDisk (*shell).GetImagePath();
            Assert::AreNotEqual (diskPath.string(), copy);
            Assert::AreEqual<int> (0x11, std::ifstream (copy, std::ios::binary).get());
            Assert::IsTrue (std::filesystem::exists (shell->GetAutoStatePath()), L"a state is saved");

            Resume (*shell);
            Assert::AreEqual (copy, GetHardDisk (*shell).GetImagePath());
            Assert::IsFalse  (GetHardDisk (*shell).IsInMemoryCopy());
        }
    }


    //  A rewound machine whose disk is only in memory. The state saved at an exit
    //  or a machine switch has the disk's new file, and another Casso loads the
    //  state at the same point in history and can go to live from there.
    TEST_METHOD (ARewoundMachinesDiskInMemoryIsInAFileWhenItsStateIsSaved)
    {
        for (bool isExit : { true, false })
        {
            std::filesystem::path           diskPath = m_folder / std::format (L"Rewound {}.hdv", isExit);
            Win32DiskFileIo                 io;
            MachineBuildServices            services;
            std::unique_ptr<EmulatorShell>  source   = std::make_unique<EmulatorShell>();
            std::unique_ptr<EmulatorShell>  target   = std::make_unique<EmulatorShell>();
            MachineBuilder                  sourceBuilder (source->GetMachine(), services);
            MachineBuilder                  targetBuilder (target->GetMachine(), services);
            std::optional<uint64_t>         position;
            uint64_t                        past     = 0;
            uint64_t                        live     = 0;
            uint64_t                        resumeAt = 0;
            std::string                     copy;
            std::vector<Byte>               history;
            MachineStateContents            contents;
            MachineStateError               error;
            HRESULT                         hr       = S_OK;



            WriteDisk (diskPath, 0x11);
            BuildWithHardDisk (*source, sourceBuilder, io, diskPath.string());
            source->SetStateFolder (m_folder);
            source->SetExitReport  ([] (const std::wstring &) {});
            source->SetExitPicker  ([] (const std::string &, std::wstring &) { Assert::Fail (L"a file dialog"); return false; });

            hr = GetHardDisk (*source).MoveToMemory (io);
            AssertSucceeded (hr, L"MoveToMemory");

            StartHistory (*source);
            RunFrames    (*source);
            past = source->GetMachine().GetRunner().GetPosition();
            RunFrames    (*source);
            live = source->GetMachine().GetRunner().GetPosition();

            source->GetDebugger().GetHistory().RunCommand (ReverseCommand::Seek, past);
            Assert::IsTrue (source->GetDebugger().GetHistory().IsBehindLive(), L"the machine is rewound");

            if (isExit)
            {
                hr = source->GetDebugger().GetHistory().BuildSavedHistory (history, resumeAt);
                AssertSucceeded (hr, L"BuildSavedHistory");

                source->StopHistoryAtExit();
                source->SaveAtExit();
            }
            else
            {
                hr = source->SaveBeforeSwitch (false);
                AssertSucceeded (hr, L"SaveBeforeSwitch");
            }

            copy = GetHardDisk (*source).GetImagePath();
            Assert::AreNotEqual   (diskPath.string(), copy);
            Assert::AreEqual<int> (0x11, std::ifstream (copy, std::ios::binary).get());

            hr = MachineStateFile::Parse (ReadFile (source->GetAutoStatePath()), contents, error);
            AssertSucceeded (hr, L"Parse");

            //  The CPU thread puts the history in the state at an exit.
            contents.historySection = isExit ? history : contents.historySection;
            Assert::IsFalse (contents.historySection.empty(), L"the state has the history");

            //  The first Casso has closed by then.
            source.reset();

            BuildWithHardDisk (*target, targetBuilder, io, diskPath.string());
            StartHistory      (*target);

            //  As at a launch, where history starts after the state is loaded.
            target->GetDebugger().GetHistory().StopRecording();

            hr = target->ResumeMachineState (contents, error);
            AssertSucceeded (hr, L"ResumeMachineState");
            Assert::IsFalse (GetHardDisk (*target).IsInMemoryCopy(), L"the state's disk is on its file");

            target->GetDebugger().GetHistory().SetPendingHistory (std::move (contents.historySection));
            target->GetDebugger().GetHistory().StartRecording();

            Assert::AreEqual (past, target->GetMachine().GetRunner().GetPosition(), L"at the point it was rewound to");

            hr = target->GetDebugger().GetHistory().MoveToLive (position);
            AssertSucceeded  (hr, L"MoveToLive");
            Assert::AreEqual (live, target->GetMachine().GetRunner().GetPosition());
            Assert::AreEqual (copy, GetHardDisk (*target).GetImagePath());
            Assert::IsFalse  (GetHardDisk (*target).IsInMemoryCopy(), isExit ? L"on its file after an exit" : L"on its file after a switch");
        }
    }


    //  The state has the disk's writes, so the switch goes ahead, with one
    //  notice about the disk.
    TEST_METHOD (ASwitchReportsADiskThatCannotBeSavedOnce)
    {
        std::filesystem::path           diskPath   = m_folder / L"Hard Disk.hdv";
        std::filesystem::path           floppyPath = m_folder / L"Floppy.dsk";
        Win32DiskFileIo                 io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell      = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder      (shell->GetMachine(), services);
        DiskImageStore                & store      = shell->GetMachine().GetDiskStore();
        HRESULT                         hr         = S_OK;



        WriteDisk (diskPath, 0x11);
        {
            std::vector<Byte>  sectors (143360, 0x22);
            std::ofstream      out     (floppyPath, std::ios::binary);

            out.write (reinterpret_cast<const char *> (sectors.data()), (std::streamsize) sectors.size());
        }

        BuildWithHardDisk (*shell, builder, io, diskPath.string());
        shell->SetStateFolder (m_folder);

        hr = store.Mount (6, 0, floppyPath.string());
        AssertSucceeded (hr, L"Mount");

        store.GetImage (6, 0)->GetTrackBitsForWrite (0)[0] ^= 0x7F;
        store.GetImage (6, 0)->SetLoadedForTest (true, true);
        store.SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return E_ACCESSDENIED; });

        s_notices = 0;
        SetNotifyFunction ([] (const wchar_t *) { s_notices++; });
        hr = shell->SaveBeforeSwitch (false);
        SetNotifyFunction (nullptr);

        AssertSucceeded  (hr, L"SaveBeforeSwitch");
        Assert::AreEqual (1, s_notices);
        Assert::IsTrue   (std::filesystem::exists (shell->GetAutoStatePath()), L"a state is saved");
    }


    //  The user picks a file when the disk can't be saved in its folder or in
    //  the copy folder, though the state has the disk.
    TEST_METHOD (ADiskThatCannotBeSavedAsksForAFileWhenAStateIsSavedToo)
    {
        std::filesystem::path           diskPath = m_folder / L"Hard Disk.hdv";
        std::filesystem::path           picked   = m_folder / L"Picked" / L"Mine.hdv";
        PickedOnlyFileIo                io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        int                             asked    = 0;
        HRESULT                         hr       = S_OK;



        std::filesystem::create_directories (picked.parent_path());
        io.picked = picked.string();

        WriteDisk (diskPath, 0x11);
        BuildWithHardDisk (*shell, builder, io, diskPath.string());
        shell->SetStateFolder (m_folder);
        shell->SetExitReport  ([] (const std::wstring &) {});
        shell->SetExitPicker  ([&asked, &picked] (const std::string &, std::wstring & outPath) { asked++; outPath = picked.wstring(); return true; });
        shell->GetMachine().GetStorage().SetCopyFolder ((m_folder / L"Saved Disks").string());

        hr = GetHardDisk (*shell).MoveToMemory (io);
        AssertSucceeded (hr, L"MoveToMemory");

        shell->SaveAtExit();

        Assert::AreEqual (1, asked);
        Assert::IsTrue   (std::filesystem::exists (picked));
        Assert::IsTrue   (std::filesystem::exists (m_folder / L"Saved Disks"), L"the copy folder is made");
        Assert::IsTrue   (std::filesystem::is_empty (m_folder / L"Saved Disks"));

        Resume (*shell);
        Assert::AreEqual (picked.string(), GetHardDisk (*shell).GetImagePath());
    }


    //  A state that doesn't load has the only copy of any disk change that was
    //  saved nowhere else, so the next exit saves to another file.
    TEST_METHOD (AStateThatDidNotLoadIsNotReplacedAtExit)
    {
        std::filesystem::path           diskPath = m_folder / L"Hard Disk.hdv";
        Win32DiskFileIo                 io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        std::vector<Byte>               damaged;
        std::filesystem::path           path;



        WriteDisk (diskPath, 0x11);
        BuildWithHardDisk (*shell, builder, io, diskPath.string());
        shell->SetStateFolder (m_folder);
        path = shell->GetAutoStatePath();

        damaged = DamageState (*shell);

        shell->ResumeAutoState (true);
        Assert::IsTrue (shell->SaveAutoState (true));

        Assert::AreEqual ((size_t) 2, GetStates().size(), L"the damaged state and the new one");
        Assert::IsTrue   (ReadFile (path) != damaged);

        for (const std::filesystem::path & each : GetStates())
        {
            Assert::IsTrue (each == path || ReadFile (each) == damaged, each.c_str());
        }
    }


    //  Another program has the state open, so it can't be moved. No state is
    //  saved, which sends the disks to files, until the file can be moved.
    TEST_METHOD (AStateThatCantBeMovedIsNotReplacedOrDeleted)
    {
        std::filesystem::path           diskPath = m_folder / L"Hard Disk.hdv";
        Win32DiskFileIo                 io;
        MachineBuildServices            services;
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        MachineBuilder                  builder    (shell->GetMachine(), services);
        std::vector<Byte>               damaged;
        std::vector<std::wstring>       reports;
        HANDLE                          open     = INVALID_HANDLE_VALUE;



        WriteDisk (diskPath, 0x11);
        BuildWithHardDisk (*shell, builder, io, diskPath.string());
        shell->SetStateFolder (m_folder);
        shell->SetExitReport  ([&reports] (const std::wstring & text) { reports.push_back (text); });
        damaged = DamageState (*shell);

        open = CreateFileW (shell->GetAutoStatePath().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Assert::IsTrue (open != INVALID_HANDLE_VALUE);

        shell->ResumeAutoState (true);
        Assert::IsFalse  (shell->SaveAutoState (true));
        Assert::AreEqual ((size_t) 1, reports.size());

        CloseHandle (open);

        shell->DeleteAutoState();
        Assert::IsTrue   (ReadFile (shell->GetAutoStatePath()) == damaged);

        Assert::IsTrue   (shell->SaveAutoState (true));
        Assert::AreEqual ((size_t) 2, GetStates().size());
    }


    TEST_METHOD (ADamagedStateIsDeletedOnlyWhenTheUserPicksDelete)
    {
        for (int choice : { 0, 1 })
        {
            std::unique_ptr<AnswerShell>  shell = std::make_unique<AnswerShell>();
            std::filesystem::path         path  = m_folder / L"Apple2e 2026-12-26 090507.cassostate";



            WriteDisk (path, 0x11);
            shell->answer = choice;
            shell->AskAboutDamagedState (path);

            Assert::AreEqual (std::wstring (L"Delete the damaged saved state?"), shell->title);
            Assert::AreEqual (choice == 0, std::filesystem::exists (path));
        }
    }


private:

    //  Real files, and only one that can be written.
    struct PickedOnlyFileIo : public Win32DiskFileIo
    {
        std::string  picked;

        HRESULT WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) override
        {
            return path.starts_with (picked) ? Win32DiskFileIo::WriteAllBytes (path, bytes) : E_ACCESSDENIED;
        }
    };

    struct AnswerShell : public EmulatorShell
    {
        int           answer = 0;
        std::wstring  title;

        int  ShowModalDialog (const DialogDefinition & def) override { title = def.title; return answer; }
    };

    static constexpr int     kCardSlot   = 7;
    static constexpr size_t  kDiskBlocks = 4096;

    std::filesystem::path  m_folder;

    static inline int  s_notices = 0;

    static inline UserConfigStore     s_config { fs::path ("C:\\UserData") };
    static inline InMemoryFileSystem  s_fileSystem;


    static void WriteDisk (const std::filesystem::path & path, Byte fill)
    {
        std::vector<Byte>  bytes (kDiskBlocks * BlockDeviceMedia::kBlockBytes, fill);
        std::ofstream      out   (path, std::ios::binary | std::ios::trunc);



        out.write (reinterpret_cast<const char *> (bytes.data()), (std::streamsize) bytes.size());
        Assert::IsTrue (out.good(), L"the disk image is written");
    }


    static void BuildWithHardDisk (EmulatorShell & shell, MachineBuilder & builder, IDiskFileIo & io, const std::string & image)
    {
        MachineHost          & machine = shell.GetMachine();
        const BlockCardSpec  * spec    = BlockDeviceCatalog::FindCard (kpszAppleScsiCardDevice);
        MachineConfig          config;
        SlotConfig             slot;
        PortConfig             port;
        HRESULT                hr      = S_OK;



        Assert::IsNotNull (spec);

        port.device   = kpszHd20scDevice;
        port.image    = image;
        slot.slot     = kCardSlot;
        slot.device   = kpszAppleScsiCardDevice;
        slot.ports    = { port };
        slot.firmware = spec->defaultFirmware;

        TestMachine::LoadConfig  ("Apple2eEnhanced", config);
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


    //  A loop with no soft switch in it, and history on.
    static void StartHistory (EmulatorShell & shell)
    {
        static constexpr Byte  kLoop[]   = { 0x4C, 0x00, 0x08 };   // JMP $0800
        constexpr Word         kStart    = 0x0800;
        constexpr int          kBudgetMb = 16;
        EmulatorCommand        options;



        for (size_t i = 0; i < sizeof (kLoop); i++)
        {
            shell.GetMachine().GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
        }

        shell.GetMachine().GetCpu()->SetPC (kStart);

        options.id   = IDM_DEBUG_REVERSE_OPTIONS;
        options.call = [] (IDebugCommandTarget & debug) { debug.ApplyReverseOptions (true, kBudgetMb); };
        shell.DispatchCpuCommand (options);
    }


    static void RunFrames (EmulatorShell & shell)
    {
        constexpr int       kFrames      = 12;
        constexpr uint64_t  kFrameCycles = 17'030;



        for (int i = 0; i < kFrames; i++)
        {
            shell.GetDebugger().GetHistory().RecordFrame();
            shell.GetMachine().GetRunner().RunCycles (kFrameCycles);
        }
    }


    static void Resume (EmulatorShell & shell)
    {
        MachineStateContents  contents;
        MachineStateError     error;
        HRESULT               hr = MachineStateFile::Parse (ReadFile (shell.GetAutoStatePath()), contents, error);



        AssertSucceeded (hr, L"Parse");

        hr = shell.ResumeMachineState (contents, error);
        AssertSucceeded (hr, L"ResumeMachineState");
    }


    static BlockDeviceMedia & GetHardDisk (EmulatorShell & shell)
    {
        BlockDeviceMedia  * media = dynamic_cast<BlockDeviceMedia *> (shell.GetMachine().GetStorage().FindImageDrive (true, kCardSlot, 0));



        Assert::IsNotNull (media);
        return *media;
    }


    //  Saves the shell's automatic state and changes its last byte, which its
    //  hash then doesn't match.
    static std::vector<Byte> DamageState (EmulatorShell & shell)
    {
        std::vector<Byte>  bytes;
        HRESULT            hr    = S_OK;



        Assert::IsTrue (shell.SaveAutoState (true), L"the state is saved");

        bytes         = ReadFile (shell.GetAutoStatePath());
        bytes.back() ^= 0xFF;

        hr = DiskFileCommit::WriteFileAtomically (shell.GetAutoStatePath().string(), bytes);
        AssertSucceeded (hr, L"the damaged state is written");

        return bytes;
    }


    std::vector<std::filesystem::path> GetStates() const
    {
        std::vector<std::filesystem::path>  states;



        for (const std::filesystem::directory_entry & entry : std::filesystem::directory_iterator (m_folder))
        {
            if (entry.path().extension() == L".cassostate")
            {
                states.push_back (entry.path());
            }
        }

        return states;
    }


    static std::vector<Byte> SaveState (const std::filesystem::path & path)
    {
        TestMachine        machine ("Apple2e");
        std::vector<Byte>  bytes;
        MachineStateError  error;
        HRESULT            hr      = S_OK;



        machine.GetRunner().RunCycles (kRunCycles);

        hr = MachineStateFile::Build (machine, bytes, error);
        AssertSucceeded (hr, L"Build");

        hr = DiskFileCommit::WriteFileAtomically (path.string(), bytes);
        AssertSucceeded (hr, L"the automatic state is written");

        return bytes;
    }


    static std::vector<Byte> ReadFile (const std::filesystem::path & path)
    {
        std::ifstream      in (path, std::ios::binary);
        std::vector<Byte>  bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());



        return bytes;
    }


    static void PatchRom (TestMachine & machine)
    {
        RomDevice  * rom     = nullptr;
        Word         last    = 0;
        bool         patched = false;



        for (std::unique_ptr<MemoryDevice> & owned : machine.GetOwnedDevices())
        {
            rom = dynamic_cast<RomDevice *> (owned.get());

            if (rom != nullptr && !patched)
            {
                last    = rom->GetEnd();
                patched = rom->TryPatch (last, static_cast<Byte> (~rom->GetData()[last - rom->GetStart()]));
            }
        }

        Assert::IsTrue (patched, L"the //e must have a ROM device to patch");
    }
};





