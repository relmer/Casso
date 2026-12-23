#include "Pch.h"

#include "Core/MachineCards.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/ShellDebugger.h"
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


    TEST_METHOD (AStateThatLoadsDropsTheLaterHistory)
    {
        Rig                   rig;
        std::vector<Byte>     state = rig.BuildState();
        MachineStateError     error;



        rig.StepBehindASavedWrite();

        AssertSucceeded (rig.Load (state, error), L"the state loads");
        Assert::IsFalse (rig.IsBehindLive());
        Assert::IsFalse (rig.file == rig.written, L"the disk was saved as it was at this point in history");
    }


private:

    static constexpr Word          kStart       = 0x0800;
    static constexpr uint64_t      kFrameCycles = 17'030;
    static constexpr int           kFrames      = 60;
    static constexpr int           kBudgetMb    = 16;
    static constexpr int           kFloppySlot  = 6;
    static constexpr int           kCardSlot    = 7;
    static constexpr size_t        kDiskBytes   = 4096 * BlockDeviceMedia::kBlockBytes;
    static constexpr const char  * kFloppyPath  = "C:\\Disks\\Floppy.nib";
    static constexpr const char  * kHardPath    = "C:\\Disks\\Hard Disk.hdv";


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


    //  A shell with an Enhanced //e, a 5.25-inch disk mounted from bytes in
    //  slot 6 and a hard disk in slot 7. A save of the 5.25-inch disk goes to
    //  `file`, or fails with writeResult.
    struct Rig
    {
        FullDiskFileIo                  io;
        std::vector<Byte>               file        = BuildNibbleImage();
        std::vector<Byte>               written;
        HRESULT                         writeResult = S_OK;
        std::unique_ptr<EmulatorShell>  shell       = std::make_unique<EmulatorShell>();
        MachineBuildServices            services;
        MachineBuilder                  builder     { shell->GetMachine(), services };



        Rig()
        {
            MachineHost    & machine = shell->GetMachine();
            MachineConfig    config;
            HRESULT          hr      = S_OK;



            io.files[kHardPath]  = std::vector<Byte> (kDiskBytes, 0x11);
            io.stamps[kHardPath] = FileStamp { kDiskBytes, 1 };

            LoadConfig (config, kHardPath);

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
            GetStore().SetFlushSink   ([this] (const std::string &, const std::vector<Byte> & bytes)
            {
                file = SUCCEEDED (writeResult) ? bytes : file;
                return writeResult;
            });

            hr = GetStore().MountFromBytes (kFloppySlot, 0, kFloppyPath, DiskFormat::Nib, file);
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


        //  Starts history over a loop with no soft switch in it, writes to the
        //  5.25-inch disk, saves it, and moves back to before the write.
        void StepBehindASavedWrite()
        {
            static constexpr Byte  kLoop[] = { 0x4C, 0x00, 0x08 };   // JMP $0800

            MachineHost          & machine = shell->GetMachine();
            EmulatorCommand        options;
            DiskImage            * image   = GetStore().GetImage (kFloppySlot, 0);
            uint64_t               before  = 0;
            size_t                 i       = 0;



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

            image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));
            AssertSucceeded (GetStore().GetFlusher().FlushAll(), L"FlushAll after the write");
            written = file;
            RunFrames();

            GetHistory().RunCommand (ReverseCommand::Seek, before);
            Assert::IsTrue (IsBehindLive(), L"the machine is behind live");
        }
    };


    //  The Enhanced //e with a hard disk card in slot 7.
    static void LoadConfig (MachineConfig & outConfig, const std::string & image)
    {
        const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (kpszAppleScsiCardDevice);
        SlotConfig             slot;
        PortConfig             port;



        Assert::IsNotNull (spec);

        port.device   = kpszHd20scDevice;
        port.image    = image;
        slot.slot     = kCardSlot;
        slot.device   = kpszAppleScsiCardDevice;
        slot.ports    = { port };
        slot.firmware = spec->defaultFirmware;

        TestMachine::LoadConfig  ("Apple2eEnhanced", outConfig);
        TestMachine::ResolveCard ("Apple2eEnhanced", slot);

        std::erase_if (outConfig.slots, [] (const SlotConfig & entry) { return entry.slot != kFloppySlot; });
        outConfig.slots.push_back (slot);
    }


    static std::vector<Byte> BuildNibbleImage()
    {
        DiskImage          image;
        std::vector<Byte>  file;



        AssertSucceeded (Nibblizer::NibblizeDsk (std::vector<Byte> (NibbleFormat::kImageByteSize, 0), image), L"NibblizeDsk");
        AssertSucceeded (NibbleImageCodec::Serialize (image, std::vector<Byte>(), file), L"Serialize");

        return file;
    }


    //  The file has the write, and so does the disk once the machine is live.
    static void AssertNothingChanged (Rig & rig)
    {
        Assert::IsTrue (rig.file == rig.written, L"the file has the guest's write");
        Assert::IsTrue (rig.IsBehindLive(), L"the machine is where it was in history");

        rig.writeResult = S_OK;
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
