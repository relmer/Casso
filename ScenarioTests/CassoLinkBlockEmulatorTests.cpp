#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "MachineLoan.h"
#include "TestMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "CassoLink/Session/CassoLinkResume.h"
#include "CassoLink/Session/ISiderReportOutput.h"
#include "CassoLink/Session/SiderReport.h"
#include "CassoLink/Session/SiderReportLink.h"
#include "CassoLink/SteppedByteStream.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"
#include "Seams/Win32ByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockEmulatorTests
//
//  Block devices over the link in another emulator (SC-054): each volume the
//  emulator mounted is listed, read through the link to an image identical
//  to the one mounted, and a file put on the 800K volume through the link is
//  listed and read back by the Apple.
//
//  CASSO_BLOCK_EMULATOR selects the target; with it unset, nothing is run.
//
//  - "iicplus" runs MAME's //c Plus through scripts\EmuTargets\Mame.ps1,
//    with an 800K volume in the internal 3.5-inch drive and the universal
//    disk in the external 5.25-inch drive. The modem port's socket listens,
//    and a TCP serial connection to it prompts until the universal disk
//    sends its Ready.
//  - "harddisk" runs AppleWin's Linux build with a 32 MB and an 800K volume
//    on a hard disk card, through scripts\EmuTargets\Wsl.ps1. The link runs
//    over its Uthernet, with UDP 6502 on the WSL instance's address forwarded
//    to the Apple. The Apple boots slot 7 first, so the 32 MB volume's boot
//    block jumps to the Disk II in slot 6. With CASSO_VISIBLE set, AppleWin's
//    window is shown.
//
//  With CASSO_BLOCK_RANDOM set, the volumes' free blocks are random bytes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkBlockEmulatorTests)
{
public:

    static constexpr uint16_t        kPort         = 19803;
    static constexpr uint16_t        kUdpPort      = 6502;
    static constexpr DWORD           kBaud         = 9600;
    static constexpr DWORD           kConnectMs    = 180'000;
    static constexpr DWORD           kVolumeMs     = 3'600'000;
    static constexpr DWORD           kFileMs       = 180'000;
    static constexpr size_t          kBlockBytes   = 512;
    static constexpr uint32_t        k800KBlocks   = 1600;
    static constexpr uint32_t        k32MBlocks    = ProDosSkeleton::kMaxBlocks;
    static constexpr uint32_t        kRandomFrom   = 64;

    //  A boot block that boots the Disk II in slot 6: the boot ROM loads it
    //  at $0800 and runs it from $0801, JMP $C600.
    static constexpr Byte            kBootSlot6[]  = { 0x01, 0x4C, 0x00, 0xC6 };




    //  A blank ProDOS volume of `blocks` with a file on it. With
    //  CASSO_BLOCK_RANDOM set, its blocks from kRandomFrom on, all free, are
    //  filled with pseudo-random bytes, so a transfer that compresses runs of
    //  a byte gains nothing from the empty space.
    static std::vector<Byte>  MakeVolume (uint32_t blocks, const char * name, const FilePayload & file)
    {
        std::vector<Byte>  volume ((size_t) blocks * kBlockBytes, 0);
        std::vector<Byte>  next;
        uint32_t           seed   = 0x2545F491;



        AssertSucceeded (ProDosSkeleton::Write (volume, name));
        AssertSucceeded (ProDosVolume (volume).Write (FilePath::Parse ("HELLO"), file, next));

        if (!EmulatorLink::GetSetting ("CASSO_BLOCK_RANDOM").empty())
        {
            for (size_t at = (size_t) kRandomFrom * kBlockBytes; at < next.size(); at++)
            {
                seed     = seed * 1664525 + 1013904223;
                next[at] = (Byte) (seed >> 24);
            }
        }

        return next;
    }


    //  The session's drive for the listed device with `blocks`; -1 with none.
    static int  FindDrive (const CassoLinkSession & session, uint32_t blocks)
    {
        std::vector<CassoLinkBlockDevice>  devices = session.GetBlockDevices();
        int                                drive   = -1;



        for (size_t i = 0; i < devices.size() && drive < 0; i++)
        {
            if (devices[i].blocks == blocks)
            {
                drive = CassoLinkBlockDevices::kFirstDrive + (int) i;
            }
        }

        return drive;
    }


    //  The device at drive read to path through the link, with the time
    //  it took and its blocks a second written to the test's output.
    static void  ReadVolume (EmulatorLink::Sink & sink, CassoLinkSession & session, int drive, const char * path, uint32_t blocks)
    {
        auto         started = std::chrono::steady_clock::now();
        double       seconds = 0;



        EmulatorLink::Finish (sink, session.ReadBlockDevice (drive, path, false), kVolumeMs);

        seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
        std::string  line = std::format ("{}: {} blocks in {:.1f} s, {:.1f} blocks a second\n", path, blocks, seconds, blocks / seconds);

        Logger::WriteMessage (line.c_str());
        std::ofstream (std::filesystem::temp_directory_path() / "CassoBlock" / "timing.txt", std::ios::app) << line;
    }




    TEST_METHOD (TheEmulatorsBlockDevices_ReadAsMounted_AndTakeAFile)
    {
        std::string                        run       = EmulatorLink::GetSetting ("CASSO_BLOCK_EMULATOR");
        std::filesystem::path              folder    = std::filesystem::temp_directory_path() / "CassoBlock";
        bool                               isPlus    = run == "iicplus";
        LinkShimOptions                    options;
        std::vector<Byte>                  linkDisk;
        FilePayload                        onDisk    = EmulatorLink::MakeBinary (1500, 9);
        FilePayload                        copied    = EmulatorLink::MakeBinary (3000, 5);
        std::vector<Byte>                  smallVolume = MakeVolume (k800KBlocks, "SMALL", onDisk);
        std::vector<Byte>                  largeVolume;
        Win32ByteStreamFactory             factory;
        InMemoryCassoLinkFolder            linkFolder;
        FakeDiskFileIo                     fileIo;
        EmulatorLink::Sink                 sink;
        std::unique_ptr<CassoLinkSession>  session;
        CassoLinkSettings                  settings;
        EmulatorLink::Process              emulator;
        std::wstring                       start;
        int                                smallDrive = -1;
        int                                largeDrive = -1;



        if (!isPlus && run != "harddisk")
        {
            Logger::WriteMessage ("NOT RUN: set CASSO_BLOCK_EMULATOR to iicplus or harddisk to run an emulator's block devices\n");
            return;
        }

        options.baud = kBaud;
        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, linkDisk));

        std::filesystem::create_directories (folder);
        EmulatorLink::WriteHostFile (folder / "d1.dsk", linkDisk);
        EmulatorLink::WriteHostFile (folder / "small.po", smallVolume);

        settings.name      = "Blocks";
        settings.baud      = kBaud;

        if (isPlus)
        {
            settings.transport   = LinkTransport::Tcp;
            settings.address     = std::format ("127.0.0.1:{}", kPort);
            start                = EmulatorLink::MakeTargetCommand (L"Mame.ps1", std::format (L"-Target IIcPlus -Disk1 \"{}\" -Disk2 \"{}\" -Port {} -Headless",
                                                                                              (folder / "d1.dsk").wstring(), (folder / "small.po").wstring(), kPort));
            emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Mame.ps1", L"-Target IIcPlus -Stop");
        }
        else
        {
            largeVolume = MakeVolume (k32MBlocks, "LARGE", onDisk);
            std::copy (std::begin (kBootSlot6), std::end (kBootSlot6), largeVolume.begin());
            EmulatorLink::WriteHostFile (folder / "large.hdv", largeVolume);

            settings.transport   = LinkTransport::Udp;
            settings.address     = std::format ("{}:{}", EmulatorLink::ReadCommandLine (EmulatorLink::MakeTargetCommand (L"Wsl.ps1", L"-Address").c_str()), kUdpPort);
            start                = EmulatorLink::MakeTargetCommand (L"Wsl.ps1", std::format (L"-Target HardDisk -Disk1 \"{}\" -Disk2 \"{}\" -Disk3 \"{}\"{}",
                                                                                             (folder / "d1.dsk").wstring(), (folder / "large.hdv").wstring(), (folder / "small.po").wstring(),
                                                                                             EmulatorLink::GetSetting ("CASSO_VISIBLE").empty() ? L"" : L" -Visible"));
            emulator.stopCommand = EmulatorLink::MakeTargetCommand (L"Wsl.ps1", L"-Stop");
        }

        emulator.Start (start, folder);

        session = std::make_unique<CassoLinkSession> (factory, linkFolder, fileIo, sink);
        session->SetConnectTimeout (kConnectMs);
        AssertSucceeded (session->Start (settings));

        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kConnectMs), L"the Apple connects");

        EmulatorLink::Finish (sink, session->ListBlockDevices(), kFileMs);

        smallDrive = FindDrive (*session, k800KBlocks);
        Assert::IsTrue (smallDrive >= 0, L"the 800K volume is listed");

        //  Each volume read through the link is the image mounted.
        ReadVolume (sink, *session, smallDrive, "C:\\blocks\\small.po", k800KBlocks);
        Assert::IsTrue (fileIo.files["C:\\blocks\\small.po"] == smallVolume, L"the 800K volume as mounted");

        if (!isPlus)
        {
            largeDrive = FindDrive (*session, k32MBlocks);
            Assert::IsTrue (largeDrive >= 0, L"the 32 MB volume is listed");

            ReadVolume (sink, *session, largeDrive, "C:\\blocks\\large.hdv", k32MBlocks);
            Assert::IsTrue (fileIo.files["C:\\blocks\\large.hdv"] == largeVolume, L"the 32 MB volume as mounted");
        }

        //  A file put through the link is listed and read back by the Apple.
        EmulatorLink::Finish (sink, session->WriteFile (smallDrive, FilePath::Parse ("COPIED"), copied), kFileMs);

        auto  catalog = EmulatorLink::Finish (sink, session->Enumerate (smallDrive, FilePath()), kFileMs);

        Assert::IsTrue (EmulatorLink::GetNames (catalog->listing) == std::vector<std::string> { "HELLO", "COPIED" }, L"the volume lists the file put on it");

        auto  back = EmulatorLink::Finish (sink, session->ReadFile (smallDrive, FilePath::Parse ("COPIED")), kFileMs);

        Assert::IsTrue (back->file.bytes == copied.bytes, L"the file put on the volume is read back");

        session.reset();
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSiderTests
//
//  The block module on an emulated enhanced //e with a Sider card in slot 7
//  over an in-memory drive image, and Apple's Super Serial Card in slot 2.
//  The shim is put in memory and started, with the host on the test's
//  thread. The drive is a copy of ScenarioTests\Fixtures\Sider\default.raw,
//  a freshly installed 20 MB drive; a case is skipped when it isn't there.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSiderTests)
{
public:

    static constexpr const char *  kDrivePath   = "C:\\disks\\sider.raw";
    static constexpr DWORD         kLinkBaud    = 115200;
    static constexpr int           kPort        = 2;
    static constexpr int           kSlot        = 7;
    static constexpr size_t        kBlock       = 512;
    static constexpr uint64_t      kStartCycles = 2'000'000ULL;

    //  Communications mode at 9,600 baud, and the second bank as it ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";



    static std::vector<Byte>  ReadFixture (const char * name)
    {
        std::ifstream      file (std::filesystem::path (__FILE__).parent_path() / "Fixtures" / "Sider" / name, std::ios::binary);
        std::vector<Byte>  bytes;



        if (file)
        {
            bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
        }

        if (bytes.empty())
        {
            Logger::WriteMessage (std::format ("SKIPPED: ScenarioTests\\Fixtures\\Sider\\{} is not on this machine\n", name).c_str());
        }

        return bytes;
    }



    //  The Super Serial Card in slot 2, turned on, with Apple's firmware.
    static void  ConfigureCard (MachineConfig & config, MachineBuildServices &)
    {
        std::filesystem::path  firmware = PathResolver::GetDataFolder() / L"Devices" / L"SuperSerialCard" / L"SSC.rom";
        std::error_code        ec;



        Assert::AreEqual<uintmax_t> (2048, std::filesystem::file_size (firmware, ec), L"SSC.rom, from scripts/FetchRoms.ps1");

        for (SlotConfig & slot : config.slots)
        {
            if (slot.device == kpszSuperSerialCardDevice)
            {
                slot.slot           = kPort;
                slot.enabled        = true;
                slot.firmwarePath   = firmware.string();
                slot.firmwareStatus = SlotFirmwareStatus::Present;
                slot.switchesSw1    = kCommunicationsSw1;
                slot.switchesSw2    = kShippedSw2;
                slot.ports.clear();
            }
        }
    }



    //  The machine with `card` in slot 7 over the drive, the shim started on
    //  slot 2's card, and, with withHost, the block devices listed by a
    //  host on the test's thread.
    struct Rig
    {
        FakeDiskFileIo                        io;
        std::unique_ptr<TestMachine>          machine;
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::shared_ptr<SteppedByteStream>    stream;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;
        std::vector<CassoLinkBlockDevice>     devices;

        explicit Rig (const std::vector<Byte> & drive, const char * card = kpszSiderCardDevice, const char * device = kpszSider20Device, bool withHost = true)
        {
            bool                     scsi = std::string (card) == kpszAppleScsiCardDevice;
            std::vector<PortConfig>  ports (scsi ? AppleScsiCard::kTargets : 1);
            std::vector<Byte>        shim;
            std::vector<Byte>        module;
            Word                     at   = LinkProgram::kShimAddress;



            io.files[kDrivePath]  = drive;
            io.stamps[kDrivePath] = FileStamp { drive.size(), 1 };
            ports.back().device   = device;
            ports.back().image    = kDrivePath;

            machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kSlot, card, ports } }, io, ConfigureCard);
            machine->EnsureVideoTiming();
            machine->PowerCycle();
            machine->GetRunner().RunCycles (kStartCycles);

            InProcessByteStream::CreatePair (machineEnd, pcEnd);
            AssertSucceeded (machine->GetConnectors().AttachSerialStream (kPort, machineEnd));

            stream = std::make_shared<SteppedByteStream> (*machine, pcEnd);

            AssertSucceeded (LinkProgram::BuildShim (kLinkBaud, shim));

            for (Byte b : shim)
            {
                machine->GetCpu()->WriteByte (at++, b);
            }

            machine->GetCpu()->SetPC (LinkProgram::kShimAddress);

            if (!withHost)
            {
                return;
            }

            host = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });

            AssertSucceeded (LinkProgram::BuildBlockModule (module));
            AssertSucceeded (host->EnsureModule (module));
            AssertSucceeded (host->ListBlockDevices (devices));

            for (const CassoLinkBlockDevice & listed : devices)
            {
                Logger::WriteMessage (std::format ("s{} u{} kind ${:02X} {} blocks '{}'\n", (int) listed.slot, (int) listed.unit, (int) listed.kind, listed.blocks, listed.volume).c_str());
            }
        }

        std::vector<Byte> &  GetImage() { return io.files[kDrivePath]; }

        const CassoLinkBlockDevice &  GetWholeDrive()
        {
            auto  found = std::find_if (devices.begin(), devices.end(), [] (const CassoLinkBlockDevice & d) { return d.kind == CassoLinkBlockDevice::kWholeDriveKind; });



            Assert::IsTrue (found != devices.end(), L"the slot has a whole-drive unit");
            return *found;
        }

        std::vector<Byte>  Read (uint32_t first, Byte count, bool verify = false)
        {
            std::vector<Byte>  data;
            CassoLinkStatus    status;



            AssertSucceeded (host->ReadBlocks (GetWholeDrive(), first, count, verify, data, status));
            Assert::AreEqual ((Byte) 0, status.error, TextEncoding::NarrowToWide (CassoLinkHost::DescribeBlockError (status.error, first + status.done)).c_str());
            Assert::AreEqual (count, status.done);
            return data;
        }
    };



    static bool  IsImageAt (const std::vector<Byte> & image, uint32_t first, const std::vector<Byte> & data)
    {
        return (size_t) first * kBlock + data.size() <= image.size()
            && std::equal (data.begin(), data.end(), image.begin() + (ptrdiff_t) ((size_t) first * kBlock));
    }



    TEST_METHOD (TheWholeDrive_IsListedAfterTheSlotsDrives_WithItsSize)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");



        if (drive.empty())
        {
            return;
        }

        Rig                           rig (drive);
        const CassoLinkBlockDevice &  whole = rig.GetWholeDrive();

        Assert::AreEqual ((Byte) kSlot, whole.slot);
        Assert::AreEqual ((Byte) 0, whole.unit);
        Assert::IsTrue   (whole.isWholeDrive);
        Assert::AreEqual (BlockDeviceMedia::kSider20MbBlocks, whole.blocks);
        Assert::IsTrue   (&whole == &rig.devices.back(), L"the whole drive follows the slot's drives");
    }



    //  The first block, the first block of each partition, and the last.
    TEST_METHOD (BlocksOfTheWholeDrive_AreTheImagesBytes)
    {
        std::vector<Byte>       drive  = ReadFixture ("default.raw");
        std::vector<Partition>  partitions;
        std::vector<uint32_t>   firsts { 0, BlockDeviceMedia::kSider20MbBlocks - 1 };



        if (drive.empty())
        {
            return;
        }

        {
            MemoryBlockStore  store (drive);

            AssertSucceeded (SiderLayout::TryDetect (store, partitions));
        }

        for (const Partition & partition : partitions)
        {
            firsts.push_back (partition.firstBlock);
        }

        Rig  rig (drive);

        for (uint32_t first : firsts)
        {
            Assert::IsTrue (IsImageAt (drive, first, rig.Read (first, 1)), std::format (L"block {}", first).c_str());
        }
    }



    //  A request of several runs, verified on the Apple.
    TEST_METHOD (ARequestOfSeveralRuns_IsReadVerified)
    {
        static constexpr uint32_t  kFirst = 600;
        static constexpr Byte      kCount = 45;

        std::vector<Byte>  drive = ReadFixture ("default.raw");



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        Assert::IsTrue (IsImageAt (drive, kFirst, rig.Read (kFirst, kCount, true)));
    }



    TEST_METHOD (BlocksWritten_ChangeExactlyThoseBytes)
    {
        static constexpr uint32_t  kFirst = 30000;
        static constexpr size_t    kCount = 3;

        std::vector<Byte>  drive = ReadFixture ("default.raw");
        std::vector<Byte>  written (kCount * kBlock);
        CassoLinkStatus    status;



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        for (size_t at = 0; at < written.size(); at++)
        {
            written[at] = (Byte) (0x5A ^ at ^ (at >> 9));
        }

        AssertSucceeded (rig.host->WriteBlocks (rig.GetWholeDrive(), kFirst, written, true, status));
        Assert::AreEqual ((Byte) 0, status.error);
        Assert::AreEqual ((Byte) kCount, status.done);

        std::copy (written.begin(), written.end(), drive.begin() + (ptrdiff_t) (kFirst * kBlock));
        Assert::IsTrue (rig.GetImage() == drive, L"only the blocks written differ");
    }



    TEST_METHOD (AReadPastTheEnd_FailsAfterTheBlocksBeforeIt)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        AssertSucceeded (rig.host->ReadBlocks (rig.GetWholeDrive(), BlockDeviceMedia::kSider20MbBlocks - 2, 4, false, data, status));
        Logger::WriteMessage (std::format ("error ${:02X}, {} done\n", (int) status.error, (int) status.done).c_str());
        Assert::AreNotEqual ((Byte) 0, status.error);
        Assert::AreEqual    ((Byte) 2, status.done);
    }



    TEST_METHOD (Eject_Fails)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");
        CassoLinkStatus    status;



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        AssertSucceeded (rig.host->EjectDisk (rig.GetWholeDrive(), status));
        Logger::WriteMessage (std::format ("error ${:02X}\n", (int) status.error).c_str());
        Assert::AreNotEqual ((Byte) 0, status.error);
    }



    TEST_METHOD (AnHd20scInSlot7_HasNoWholeDriveUnit)
    {
        Rig  rig (std::vector<Byte> (1600 * kBlock, 0), kpszAppleScsiCardDevice, kpszHd20scDevice);



        for (const CassoLinkBlockDevice & device : rig.devices)
        {
            Assert::AreNotEqual (CassoLinkBlockDevice::kWholeDriveKind, device.kind);
        }
    }



    //  The line the session opens is the rig's stepped stream, and a pause
    //  runs the machine for its length.
    struct RigStreams : IByteStreamFactory
    {
        struct Shared : IByteStream
        {
            std::shared_ptr<IByteStream>  inner;
            TestMachine                 * machine = nullptr;

            void      Pause (uint64_t microseconds) override                                            { machine->GetRunner().RunCycles (microseconds * machine->GetConfig().clockSpeed / 1'000'000); }
            HRESULT   Write (const Byte * data, size_t count) override                                  { return inner->Write (data, count); }
            HRESULT   Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { return inner->Read (buffer, capacity, timeoutMs, outRead); }
            size_t    GetReadableCount() override                                                       { return inner->GetReadableCount(); }
            bool      IsClosed() const override                                                         { return inner->IsClosed(); }
            void      Close() override                                                                  { }
            uint64_t  GetTickMs() override                                                              { return inner->GetTickMs(); }
        };

        std::shared_ptr<IByteStream>  stream;
        TestMachine                 * machine = nullptr;

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                    { outPorts = { L"COM9" }; return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override       { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> & outStream) override
        {
            auto  shared = std::make_unique<Shared>();



            MachineLoan::ClaimForThisThread (*machine);

            shared->inner   = stream;
            shared->machine = machine;
            outStream       = std::move (shared);
            return S_OK;
        }
    };



    //  The listed unit whose first block is the partition's.
    static int  FindDrive (const std::vector<CassoLinkBlockDevice> & devices, const Partition & partition)
    {
        for (size_t each = 0; each < devices.size(); each++)
        {
            if (devices[each].partition != 0 && devices[each].firstBlock == partition.firstBlock)
            {
                return CassoLinkBlockDevices::kFirstDrive + (int) each;
            }
        }

        Assert::Fail (std::format (L"{} is listed", TextEncoding::NarrowToWide (partition.name)).c_str());
    }



    static const Partition &  FindPartition (const std::vector<Partition> & partitions, const std::string & name)
    {
        for (const Partition & partition : partitions)
        {
            if (partition.name == name)
            {
                return partition;
            }
        }

        Assert::Fail (std::format (L"the drive has {}", TextEncoding::NarrowToWide (name)).c_str());
    }



    //  A file put through the session on DOS 3.3's volume 3 is listed by
    //  CATALOG once the machine boots DOS from the drive, and a file put on
    //  /HARD2 is in that partition of the machine's image.
    TEST_METHOD (FilesPutThroughTheSession_AreOnTheMachinesDrive)
    {
        static constexpr DWORD     kFileMs      = 10 * 60 * 1000;
        static constexpr uint64_t  kMenuCycles  = 40'000'000ULL;
        static constexpr uint64_t  kBootCycles  = 80'000'000ULL;
        static constexpr uint64_t  kSlice       = 200'000ULL;

        std::vector<Byte>                  drive    = ReadFixture ("default.raw");
        std::vector<Partition>             partitions;
        std::unique_ptr<Rig>               rig;
        RigStreams                         streams;
        FakeDiskFileIo                     fileIo;
        InMemoryCassoLinkFolder            folder;
        EmulatorLink::Sink                 sink;
        std::optional<MachineLoan>         loan;
        std::unique_ptr<CassoLinkSession>  session;
        CassoLinkSettings                  settings;
        FilePayload                        text;
        FilePayload                        binary   = EmulatorLink::MakeBinary (1500, 7);
        std::shared_ptr<LinkOperation>     read;
        std::vector<Byte>                  image;
        TestMachine                      * machine  = nullptr;
        bool                               listed   = false;



        if (drive.empty())
        {
            return;
        }

        {
            MemoryBlockStore  store (drive);

            AssertSucceeded (SiderLayout::TryDetect (store, partitions));
        }

        rig     = std::make_unique<Rig> (drive, kpszSiderCardDevice, kpszSider20Device, false);
        machine = rig->machine.get();

        streams.stream     = rig->stream;
        streams.machine    = machine;
        settings.name      = "Sider";
        settings.transport = LinkTransport::Serial;
        settings.port      = "COM9";

        loan.emplace (*machine);
        session = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kFileMs), L"the link is ready");

        EmulatorLink::Finish (sink, session->ListBlockDevices(), kFileMs);

        text.bytes.assign (256, 0xA0);
        text.type = Dos33Volume::kTypeText;

        EmulatorLink::Finish (sink, session->WriteFile (FindDrive (session->GetBlockDevices(), FindPartition (partitions, "Volume 3")), FilePath::Parse ("FROMLINK"), text), kFileMs);
        EmulatorLink::Finish (sink, session->WriteFile (FindDrive (session->GetBlockDevices(), FindPartition (partitions, "HARD2")),    FilePath::Parse ("FROMLINK"), binary), kFileMs);

        read = EmulatorLink::Finish (sink, session->ReadFile (FindDrive (session->GetBlockDevices(), FindPartition (partitions, "HARD2")), FilePath::Parse ("FROMLINK")), kFileMs);
        Assert::IsTrue (read->file.bytes == binary.bytes, L"/HARD2's file is read back through the link");

        session.reset();
        loan.reset();

        image = rig->GetImage();

        {
            const Partition &  hard2 = FindPartition (partitions, "HARD2");
            std::vector<Byte>  bytes (image.begin() + (ptrdiff_t) ((size_t) hard2.firstBlock * kBlock), image.begin() + (ptrdiff_t) ((size_t) (hard2.firstBlock + hard2.blockCount) * kBlock));
            FilePayload        onDisk;

            AssertSucceeded (ProDosVolume (bytes).Read (FilePath::Parse ("FROMLINK"), onDisk));
            Assert::IsTrue (onDisk.bytes == binary.bytes, L"/HARD2 of the machine's image has the file");
        }

        //  The machine boots its image to the Sider menu, and DOS 3.3 from it.
        rig.reset();
        rig     = std::make_unique<Rig> (image, kpszSiderCardDevice, kpszSider20Device, false);
        machine = rig->machine.get();

        machine->PowerCycle();
        GuestSession::StartFromPowerOn (*machine);

        for (uint64_t spent = 0; !listed && spent < kMenuCycles; spent += machine->GetRunner().RunCycles (kSlice))
        {
            std::vector<std::string>  rows;

            GuestSession::CollectRows (*machine, rows);
            listed = GuestSession::AnyRowContains (rows, "CHOOSE ONE OF THE ABOVE");
        }

        Assert::IsTrue (listed, L"the Sider main menu");
        AssertSucceeded (KeystrokeInjector::InjectKey (*machine, '3'));

        listed = false;

        for (uint64_t spent = 0; !listed && spent < kBootCycles; spent += machine->GetRunner().RunCycles (kSlice))
        {
            std::vector<std::string>  rows;

            GuestSession::CollectRows (*machine, rows);
            listed = GuestSession::AnyRowContains (rows, "YOU ARE NOW IN DOS");
        }

        Assert::IsTrue (listed, L"DOS 3.3 from the drive");
        machine->GetRunner().RunCycles (kSlice);

        KeystrokeInjector::InjectLine (*machine, "CATALOG,S7,D1,V3", kBootCycles);

        listed = false;

        for (uint64_t spent = 0; !listed && spent < kBootCycles; spent += machine->GetRunner().RunCycles (kSlice))
        {
            std::vector<std::string>  rows;

            GuestSession::CollectRows (*machine, rows);
            listed = GuestSession::AnyRowContains (rows, "FROMLINK");
        }

        Assert::IsTrue (listed, L"CATALOG lists the file put through the session");
    }




    //  A session on the rig's machine, with the block devices listed.
    struct SessionRig
    {
        static constexpr DWORD  kListMs = 10 * 60 * 1000;

        Rig                                rig;
        RigStreams                         streams;
        FakeDiskFileIo                     fileIo;
        InMemoryCassoLinkFolder            folder;
        EmulatorLink::Sink                 sink;
        std::optional<MachineLoan>         loan;
        std::unique_ptr<CassoLinkSession>  session;

        explicit SessionRig (const std::vector<Byte> & drive)
            : rig (drive, kpszSiderCardDevice, kpszSider20Device, false)
        {
            CassoLinkSettings  settings;



            streams.stream     = rig.stream;
            streams.machine    = rig.machine.get();
            settings.name      = "Sider";
            settings.transport = LinkTransport::Serial;
            settings.port      = "COM9";

            loan.emplace (*rig.machine);
            session = std::make_unique<CassoLinkSession> (streams, folder, fileIo, sink);
            AssertSucceeded (session->Start (settings));
            Assert::IsTrue (sink.WaitForState (LinkState::Ready, kListMs), L"the link is ready");

            EmulatorLink::Finish (sink, session->ListBlockDevices(), kListMs);
        }

        int  GetWholeDrive() const
        {
            std::vector<CassoLinkBlockDevice>  devices = session->GetBlockDevices();



            for (size_t each = 0; each < devices.size(); each++)
            {
                if (devices[each].isWholeDrive && devices[each].partition == 0)
                {
                    return CassoLinkBlockDevices::kFirstDrive + (int) each;
                }
            }

            Assert::Fail (L"the whole drive is listed");
        }

        double  GetSeconds() const
        {
            return (double) rig.machine->GetCpu()->GetCycleCount() / (double) rig.machine->GetConfig().clockSpeed;
        }
    };



    //  The whole drive pulled through the session is the machine's image, in
    //  the emulated time SC-005 is measured in; an image changed from it and
    //  pushed back is then the machine's image.
    TEST_METHOD (OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession)
    {
        static constexpr const char *  kImage   = "C:\\Images\\Sider.raw";
        static constexpr DWORD         kWholeMs = 60 * 60 * 1000;

        std::vector<Byte>  drive   = ReadFixture ("default.raw");
        std::vector<Byte>  changed;
        double             started = 0;
        double             pulled  = 0;
        int                whole   = 0;



        if (drive.empty())
        {
            return;
        }

        SessionRig  rig (drive);

        whole   = rig.GetWholeDrive();
        started = rig.GetSeconds();

        EmulatorLink::Finish (rig.sink, rig.session->ReadBlockDevice (whole, kImage, false), kWholeMs);

        pulled = rig.GetSeconds() - started;
        Logger::WriteMessage (std::format ("A pull of {} blocks at {} baud took {:.0f} s of emulated time\n", drive.size() / kBlock, kLinkBaud, pulled).c_str());

        Assert::IsTrue (rig.fileIo.files[kImage] == drive, L"the image pulled is the drive");

        changed = drive;
        std::fill (changed.end() - 8 * kBlock, changed.end(), (Byte) 0x5A);
        std::fill (changed.begin() + 600 * kBlock, changed.begin() + 602 * kBlock, (Byte) 0xA5);

        rig.fileIo.files[kImage]  = changed;
        rig.fileIo.stamps[kImage] = FileStamp { changed.size(), 2 };

        EmulatorLink::Finish (rig.sink, rig.session->WriteBlockDevice (whole, kImage, false), kWholeMs);
        rig.session.reset();

        Assert::IsTrue (rig.rig.GetImage() == changed, L"the machine's image is the image pushed");
    }



    //  A blank drive has no Sider table, so its whole drive has no blocks
    //  and no ProDOS drive is listed.
    TEST_METHOD (ABlankDrive_HasNoBlocks)
    {
        std::vector<Byte>  blank ((size_t) BlockDeviceMedia::kSider20MbBlocks * kBlock, 0);
        Rig                rig (blank);



        Assert::AreEqual ((uint32_t) 0, rig.GetWholeDrive().blocks, L"the blank drive's blocks");
        Assert::AreEqual ((size_t) 1, rig.devices.size(), L"no ProDOS drive is listed for a blank drive");
    }



    //  The report's files, in memory.
    class ReportFiles : public ISiderReportOutput
    {
    public:
        HRESULT  WriteFile (const std::string & name, std::span<const Byte> bytes) override
        {
            files[name].assign (bytes.begin(), bytes.end());

            return S_OK;
        }

        std::map<std::string, std::vector<Byte>>  files;
    };



    static size_t  CountOf (const std::string & text, const std::string & part)
    {
        size_t  count = 0;



        for (size_t at = text.find (part); at != std::string::npos; at = text.find (part, at + part.size()))
        {
            count++;
        }

        return count;
    }



    //  The Sider report on the emulated card: the ROM is the known one, every
    //  partition and alternate track is read, each saved sector is the
    //  image's, and the drive is the same afterward.
    TEST_METHOD (TheReport_ReadsTheCardAndEveryPartition)
    {
        std::vector<Byte>              drive   = ReadFixture ("default.raw");
        ReportFiles                    output;
        SiderReportInfo                info;
        std::vector<SiderReportEntry>  entries;
        std::string                    text;
        size_t                         sectors = 0;
        bool                           same    = true;



        if (drive.empty())
        {
            return;
        }

        Rig              rig (drive);
        SiderReportLink  reportLink (*rig.host);
        SiderReport      report (reportLink, output, info, [&rig] () { return (double) rig.machine->GetCpu()->GetCycleCount() / (double) rig.machine->GetConfig().clockSpeed; });

        AssertSucceeded (report.Run());

        text = report.GetText();
        Logger::WriteMessage ((text + "\n").c_str());

        Assert::IsTrue   (report.HasWholeDrive(), L"the report has the whole-drive unit");
        Assert::AreEqual (BlockDeviceMedia::kSider20MbBlocks, report.GetWholeDrive().blocks, L"the unit's blocks");
        Assert::IsTrue   (text.find ("This is the known Multi-OS ROM.") != std::string::npos, L"the ROM is the known ROM");
        Assert::IsTrue   (text.find ("the command completed") != std::string::npos, L"test drive ready completes");
        Assert::IsTrue   (text.find ("Cylinders: 612") != std::string::npos, L"the table's cylinders");
        Assert::AreEqual ((size_t) 0, CountOf (text, "couldn't"), L"no step fails");
        Assert::AreEqual ((size_t) 0, CountOf (text, "error $"), L"no read fails");
        Assert::AreEqual ((size_t) 33, CountOf (text, ": found"), L"each of the default drive's partitions is found");
        Assert::AreEqual ((size_t) 24, CountOf (text, ": read"), L"each alternate track is read");

        AssertSucceeded (SiderReport::ReadEntries (output.files[SiderReport::kBinaryFile], entries));

        for (const SiderReportEntry & entry : entries)
        {
            if (entry.tag == SiderReport::kTagSector)
            {
                sectors++;
                same = same && entry.bytes.size() == 256 && (size_t) entry.number * 256 + 256 <= drive.size()
                            && std::equal (entry.bytes.begin(), entry.bytes.end(), drive.begin() + (ptrdiff_t) ((size_t) entry.number * 256));
            }
        }

        Assert::IsTrue (sectors > 0 && same, L"each saved sector is the image's");
        Assert::IsTrue (rig.GetImage() == drive, L"the drive is the same after the report");
    }



    //  DOS 3.3's volume 1 pulled through the session is that partition's
    //  bytes, and the machine boots a pushed drive to the Sider main menu.
    TEST_METHOD (OnDemand_APartitionIsPulled_AndAPushedDriveBoots)
    {
        static constexpr const char *  kVolume     = "C:\\Images\\Volume1.do";
        static constexpr const char *  kImage      = "C:\\Images\\Variant.raw";
        static constexpr DWORD         kWholeMs    = 60 * 60 * 1000;
        static constexpr uint64_t      kMenuCycles = 40'000'000ULL;
        static constexpr uint64_t      kSlice      = 200'000ULL;

        std::vector<Byte>       drive   = ReadFixture ("default.raw");
        std::vector<Byte>       variant = ReadFixture ("variant.raw");
        std::vector<Byte>       image;
        std::vector<Partition>  partitions;
        bool                    listed  = false;



        if (drive.empty() || variant.empty())
        {
            return;
        }

        {
            MemoryBlockStore  store (drive);

            AssertSucceeded (SiderLayout::TryDetect (store, partitions));
        }

        {
            SessionRig          rig (drive);
            const Partition &   volume = FindPartition (partitions, "Volume 1");
            size_t              from   = (size_t) volume.firstBlock * kBlock;
            std::vector<Byte>   bytes (drive.begin() + (ptrdiff_t) from, drive.begin() + (ptrdiff_t) (from + (size_t) volume.blockCount * kBlock));

            EmulatorLink::Finish (rig.sink, rig.session->ReadBlockDevice (FindDrive (rig.session->GetBlockDevices(), volume), kVolume, false), kWholeMs);
            Assert::IsTrue (rig.fileIo.files[kVolume] == bytes, L"volume 1 pulled is that partition's bytes");

            rig.fileIo.files[kImage]  = variant;
            rig.fileIo.stamps[kImage] = FileStamp { variant.size(), 1 };

            EmulatorLink::Finish (rig.sink, rig.session->WriteBlockDevice (rig.GetWholeDrive(), kImage, false), kWholeMs);
            rig.session.reset();

            image = rig.rig.GetImage();
        }

        Assert::IsTrue (image == variant, L"the machine's image is the drive pushed");

        Rig            boot (image, kpszSiderCardDevice, kpszSider20Device, false);
        TestMachine &  machine = *boot.machine;

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);

        for (uint64_t spent = 0; !listed && spent < kMenuCycles; spent += machine.GetRunner().RunCycles (kSlice))
        {
            std::vector<std::string>  rows;

            GuestSession::CollectRows (machine, rows);
            listed = GuestSession::AnyRowContains (rows, "MAIN MENU");
        }

        Assert::IsTrue (listed, L"the pushed drive boots to the Sider main menu");
    }



    //  A whole-drive pull canceled partway continues from its record: block 0,
    //  marked in the partial file after the cancel, isn't read again, and
    //  every other byte is the drive's.
    TEST_METHOD (OnDemand_AnInterruptedPull_Resumes)
    {
        static constexpr const char *  kImage    = "C:\\Images\\Whole.raw";
        static constexpr DWORD         kWholeMs  = 60 * 60 * 1000;
        static constexpr int           kStopAt   = 3;
        static constexpr Byte          kMarker   = 0xA5;

        std::vector<Byte>               drive   = ReadFixture ("default.raw");
        std::vector<Byte>               pulled;
        std::string                     partial = CassoLinkResume::GetPartialPath (kImage);
        std::shared_ptr<LinkOperation>  first;
        ULONGLONG                       until   = 0;



        if (drive.empty())
        {
            return;
        }

        SessionRig  rig (drive);

        first = rig.session->ReadBlockDevice (rig.GetWholeDrive(), kImage, false);
        until = GetTickCount64() + kWholeMs;

        while (first->progress.load() < kStopAt && first->state.load() != LinkOperationState::Done && GetTickCount64() < until)
        {
            Sleep (100);
        }

        rig.session->Cancel();
        Assert::IsTrue (rig.sink.WaitForDone (first, kWholeMs), L"the first pull ends");
        Assert::IsTrue (first->state.load() == LinkOperationState::Canceled, L"the first pull is canceled");
        Assert::IsTrue (rig.fileIo.files.contains (CassoLinkResume::GetRecordPath (kImage)), L"the cancel leaves a resume record");

        rig.fileIo.files[partial][0] = kMarker;

        EmulatorLink::Finish (rig.sink, rig.session->ReadBlockDevice (rig.GetWholeDrive(), kImage, true), kWholeMs);

        pulled = rig.fileIo.files[kImage];

        Assert::AreEqual (drive.size(), pulled.size(), L"the resumed pull is the drive's size");
        Assert::AreEqual (kMarker, pulled[0], L"block 0 isn't read again");
        Assert::IsTrue (std::equal (pulled.begin() + 1, pulled.end(), drive.begin() + 1), L"every other byte is the drive's");
    }
};
