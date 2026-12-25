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
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/RomDevice.h"
#include "Shell/AutoStatePolicy.h"
#include "Shell/MachineStateFile.h"
#include "HResultAssert.h"
#include "Devices/Disk/Store/DiskFileCommit.h"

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


private:

    static constexpr int     kCardSlot   = 7;
    static constexpr size_t  kDiskBlocks = 4096;

    std::filesystem::path  m_folder;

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


    static void Resume (EmulatorShell & shell)
    {
        MachineStateContents  contents;
        MachineStateError     error;
        HRESULT               hr       = MachineStateFile::Parse (ReadFile (shell.GetAutoStatePath()), contents, error);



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





