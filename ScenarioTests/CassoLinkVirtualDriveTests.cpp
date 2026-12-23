#include "Pch.h"

#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/SteppedByteStream.h"
#include "CassoLink/Host/CassoLinkVirtualDrives.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkVirtualDriveScenarioTests
//
//  The CassoLink ProDOS disk, made from the ProDOS Users Disk, booted on an
//  emulated //c with port 2 on the link and a host serving two images as
//  its virtual drives: the installer reports the drives' slot, BASIC.SYSTEM
//  catalogs both, and a program saved to each is in that image on the PC. The
//  800K disk boots the same way from a //c Plus's internal drive. The host and
//  the machine share the test's thread and the machine's clock.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkVirtualDriveScenarioTests)
{
public:

    static constexpr DWORD         kLinkBaud  = 115200;
    static constexpr int           kPort      = 2;
    static constexpr const char *  kDrive1    = "C:\\link\\One.dsk";
    static constexpr const char *  kDrive2    = "C:\\link\\Two.dsk";
    static constexpr DWORD         kServeMs   = 50;



    //  A blank 140K ProDOS volume, in DOS 3.3 order as a .dsk has it.
    static std::vector<Byte>  MakeVolume (const std::string & name)
    {
        std::vector<Byte>  volume (NibbleFormat::kImageByteSize, 0);



        AssertSucceeded (ProDosSkeleton::Write (volume, name));

        return volume;
    }


    //  The host with its two drives. Serve connects it to a machine, and Type
    //  runs the machine through the host.
    struct Rig
    {
        FakeDiskFileIo                        io;
        CassoLinkVirtualDrives                drives { io };
        InMemoryCassoLinkFolder               folder;
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::unique_ptr<CassoLinkHost>        host;

        Rig()
        {
            for (const char * path : { kDrive1, kDrive2 })
            {
                std::vector<Byte>  volume = MakeVolume (path == kDrive1 ? "ONE" : "TWO");

                io.files[path]  = volume;
                io.stamps[path] = FileStamp { volume.size(), 1 };
            }

            drives.SetImage (1, kDrive1);
            drives.SetImage (2, kDrive2);

            InProcessByteStream::CreatePair (machineEnd, pcEnd);
        }

        void  Serve (TestMachine & machine)
        {
            AssertSucceeded (machine.AttachSerialStream (kPort, machineEnd));

            host = std::make_unique<CassoLinkHost> (std::make_shared<SteppedByteStream> (machine, pcEnd), folder, [] () { return std::array<Byte, 4> {}; });
            host->SetVirtualDrives (&drives);
        }

        std::vector<std::string>  Type (TestMachine & machine, const std::string & line)
        {
            return SharedBoot::Type (machine, line, [this] (uint64_t) { AssertSucceeded (host->ServeOne (kServeMs)); });
        }
    };


    //  The installer's report, before the slot.
    static constexpr const char *  kReport = "CASSOLINK DRIVES IN SLOT ";


    //  Boots the CassoLink disk to BASIC.SYSTEM's prompt. The installer runs
    //  before it.
    static std::vector<std::string>  BootLinkDisk (TestMachine & machine)
    {
        std::vector<std::string>  rows;



        SharedBoot::DisableTrace (machine);
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, kReport, GuestSession::kBootCycles, L"the installer's report");
        GuestSession::CollectRows (machine, rows);

        SharedBoot::RunToPrompt (machine, GuestSession::kBootCycles, SharedBoot::kBootQuietCycles, L"BASIC.SYSTEM");

        return rows;
    }


    //  The slot in the installer's report, or 0.
    static int  FindSlot (const std::vector<std::string> & rows)
    {
        for (const std::string & row : rows)
        {
            size_t  at = row.find (kReport);

            if (at != std::string::npos && at + strlen (kReport) < row.size())
            {
                return row[at + strlen (kReport)] - '0';
            }
        }

        return 0;
    }


    TEST_METHOD (AProgramSavedToEachVirtualDrive_IsInItsImageOnThePc)
    {
        Rig                       rig;
        TestMachine               machine ("Apple2c");
        std::vector<Byte>         disk;
        std::vector<std::string>  rows;
        std::vector<Byte>         saved;
        Byte                      fileType = 0;
        Word                      auxType  = 0;
        int                       slot     = 0;
        LinkShimOptions           options;



        options.baud = kLinkBaud;
        AssertSucceeded (CassoLinkProDosDisk::Make (GuestSession::RequireProDosUsersDisk(), "Users.dsk", options, CassoLinkProDosDisk::k140KBlocks, disk));

        GuestSession::Mount (machine, disk);
        rows = BootLinkDisk (machine);

        rig.Serve (machine);

        slot = FindSlot (rows);
        Assert::IsTrue (slot >= 1 && slot <= 7, L"The installer reports the drives' slot");

        rows = rig.Type (machine, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "/ONE"), L"Drive 1 is the first image's volume");

        rows = rig.Type (machine, std::format ("CAT ,S{},D2", slot));
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "/TWO"), L"Drive 2 is the second image's volume");

        rig.Type (machine, "10 PRINT 42");
        rig.Type (machine, "SAVE /ONE/FIRST");
        rig.Type (machine, "SAVE /TWO/SECOND");

        AssertSucceeded (ProDosReader::ExtractFile (rig.io.files[kDrive1], "FIRST", saved, fileType, auxType));
        Assert::AreEqual ((Byte) CassoLinkProDosDisk::kBasicType, fileType, L"The first image has the program saved to drive 1");

        AssertSucceeded (ProDosReader::ExtractFile (rig.io.files[kDrive2], "SECOND", saved, fileType, auxType));
        Assert::AreEqual ((Byte) CassoLinkProDosDisk::kBasicType, fileType, L"The second image has the program saved to drive 2");
    }



    TEST_METHOD (The800KDisk_BootsFromTheInternalDrive_OfAnApple2cPlus)
    {
        static constexpr const char *  kDiskPath = "link.po";

        Rig                       rig;
        FakeDiskFileIo            io;
        std::vector<PortConfig>   ports (1);
        std::vector<Byte>         disk;
        std::vector<std::string>  rows;
        std::vector<Byte>         saved;
        Byte                      fileType = 0;
        Word                      auxType  = 0;
        int                       slot     = 0;



        AssertSucceeded (CassoLinkProDosDisk::Make (GuestSession::RequireProDosUsersDisk(), "Users.dsk", LinkShimOptions { .baud = kLinkBaud }, BlockBootBuilder::k800KBlocks, disk));
        Assert::AreEqual (BlockBootBuilder::k800KBlocks * BlockBootBuilder::kBlockSize, disk.size(), L"The disk is 800K, in block order");

        io.files[kDiskPath]  = disk;
        io.stamps[kDiskPath] = FileStamp { disk.size(), 1 };

        ports[0].name   = "internal";
        ports[0].device = kpszApple35DriveDevice;
        ports[0].image  = kDiskPath;

        TestMachine  machine ("Apple2cPlus", ports, io);

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        rows = BootLinkDisk (machine);

        rig.Serve (machine);

        slot = FindSlot (rows);
        Assert::IsTrue (slot >= 1 && slot <= 7, L"The installer reports the drives' slot");

        rows = rig.Type (machine, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "/ONE"), L"Drive 1 is the first image's volume");

        rig.Type (machine, "10 PRINT 42");
        rig.Type (machine, "SAVE /ONE/FIRST");

        AssertSucceeded (ProDosReader::ExtractFile (rig.io.files[kDrive1], "FIRST", saved, fileType, auxType));
        Assert::AreEqual ((Byte) CassoLinkProDosDisk::kBasicType, fileType, L"The first image has the program saved to drive 1");
    }



    //  The 800K disk boots from a UniDisk 3.5 on an enhanced //e, through the
    //  UniDisk 3.5 interface card in slot 5, and the virtual drives are on
    //  a Super Serial Card in slot 2.
    TEST_METHOD (The800KDisk_BootsFromAUniDisk_OnAnApple2e)
    {
        static constexpr const char *  kDiskPath = "link.po";

        Rig                       rig;
        FakeDiskFileIo            io;
        std::vector<PortConfig>   ports (1);
        std::vector<Byte>         disk;
        std::vector<std::string>  rows;
        int                       slot     = 0;



        AssertSucceeded (CassoLinkProDosDisk::Make (GuestSession::RequireProDosUsersDisk(), "Users.dsk", LinkShimOptions { .baud = kLinkBaud }, BlockBootBuilder::k800KBlocks, disk));

        io.files[kDiskPath]  = disk;
        io.stamps[kDiskPath] = FileStamp { disk.size(), 1 };

        ports[0].device = kpszUniDisk35Device;
        ports[0].image  = kDiskPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 5, kpszLironCardDevice, ports } }, io,
                              [] (MachineConfig & config, MachineBuildServices &)
                              {
                                  SlotConfig  serial;

                                  serial.slot           = kPort;
                                  serial.device         = kpszSuperSerialCardDevice;
                                  serial.enabled        = true;
                                  serial.firmwarePath   = (PathResolver::GetDataFolder() / L"Devices" / L"SuperSerialCard" / L"SSC.rom").string();
                                  serial.firmwareStatus = SlotFirmwareStatus::Present;

                                  std::erase_if (config.slots, [] (const SlotConfig & each) { return each.slot == kPort || each.device == kpszSuperSerialCardDevice; });
                                  config.slots.push_back (serial);
                              });

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();
        rows = BootLinkDisk (machine);

        rig.Serve (machine);

        slot = FindSlot (rows);
        Assert::IsTrue (slot >= 1 && slot <= 7, L"The installer reports the drives' slot");

        rows = rig.Type (machine, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "/ONE"), L"Drive 1 is the first image's volume");

        rows = rig.Type (machine, std::format ("CAT ,S{},D2", slot));
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "/TWO"), L"Drive 2 is the second image's volume");
    }
};
