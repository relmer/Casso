#include "Pch.h"

#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "AssetBootstrap.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceBootTests
//
//  ProDOS 2.4.3, which is downloaded, on the emulated SCSI card. In
//  MachineTests, ScsiProDosTests has ProDOS 1.1.1 on the card, and
//  CardBootTests has the boots without an operating system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockDeviceBootTests)
{
public:

    static constexpr uint64_t  kBootCap = 60'000'000ULL;

    //  A hard disk doesn't take a floppy-size image, so a 140K volume becomes
    //  a hard disk image by being padded to a size no floppy has.
    static constexpr size_t  kHardDiskBlocks = 2'048;

    static bool RunUntilScreenShows (MachineHost & host, const std::string & needle, uint64_t cycleCap)
    {
        constexpr uint64_t  kSlice = 100'000ULL;

        std::vector<std::string>  rows;
        uint64_t                  spent    = 0;
        bool                      onScreen = false;



        while (!onScreen && spent < cycleCap)
        {
            spent += host.GetRunner().RunCycles (kSlice);

            rows.clear();
            GuestSession::CollectRows (host, rows);
            onScreen = GuestSession::AnyRowContains (rows, needle);
        }

        return onScreen;
    }


    static void Boot (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
    }


    //  PRODOS 2.4 BOOTS WITH THREE SCSI DRIVES THROUGH CASSO'S FIRMWARE: the
    //  first two are the slot's drives 1 and 2, and ProDOS moves the third,
    //  found through SmartPort, to a free slot. Bitsy Bye's Tab key steps
    //  through the volumes, which reads each drive. The test downloads
    //  ProDOS 2.4.3 when it isn't on this machine. Its OnDemand_ prefix
    //  excludes it from every run whose filter doesn't contain OnDemand.
    TEST_METHOD (OnDemand_ProDos24_BootsWithThreeScsiDrives)
    {
        constexpr Word      kDevCount     = 0xBF31;
        constexpr Word      kDevList      = 0xBF32;
        constexpr Byte      kSlot7        = 0x70;
        constexpr Byte      kTab          = 0x09;
        constexpr uint64_t  kVolumeCycles = 1'000'000ULL;

        FakeDiskFileIo            io;
        std::wstring              path;
        std::string               error;
        std::ifstream             file;
        std::vector<Byte>         boot;
        std::vector<PortConfig>   ports (AppleScsiCard::kTargets);
        std::vector<std::string>  rows;
        int                       devices   = 0;
        bool                      moved     = false;
        bool                      sawSecond = false;
        bool                      sawThird  = false;
        const char *              paths[]  = { "C:\\disks\\boot.po", "C:\\disks\\second.po", "C:\\disks\\third.po" };
        const char *              volumes[] = { nullptr, "SECOND", "THIRD" };
        const int                 ids[]    = { 0, 2, 5 };



        AssertSucceeded (AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::ProDos243Disk, path, error));

        file.open (std::filesystem::path (path), std::ios::binary);
        Assert::IsTrue (file.is_open(), L"ProDOS 2.4.3 is on this machine");
        boot.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());

        for (int i = 0; i < 3; i++)
        {
            std::vector<Byte>  image = boot;
            BlankDiskSpec      spec;



            if (volumes[i] != nullptr)
            {
                spec.format     = DiskFormat::Po;
                spec.contents   = BlankDiskContents::ProDos;
                spec.volumeName = volumes[i];
                AssertSucceeded (BlankDiskBuilder::Build (spec, {}, image));
            }

            image.resize (kHardDiskBlocks * BlockDeviceMedia::kBlockBytes, 0);

            io.files[paths[i]]  = image;
            io.stamps[paths[i]] = FileStamp { image.size(), 1 };

            ports[(size_t) ids[i]].device = kpszHd20scDevice;
            ports[(size_t) ids[i]].image  = paths[i];
        }

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 7, kpszAppleScsiCardDevice, ports, true } }, io);

        Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());

        Boot (machine);

        Assert::IsTrue (RunUntilScreenShows (machine, "BITSY", kBootCap), L"ProDOS 2.4.3 boots to Bitsy Bye from the hard disk");

        devices = machine.GetMemoryBus().ReadByte (kDevCount) + 1;

        for (int i = 0; i < devices; i++)
        {
            Byte  unit = (Byte) (machine.GetMemoryBus().ReadByte ((Word) (kDevList + i)) & 0xF0);

            moved = moved || ((unit & 0x70) != kSlot7 && unit != 0xB0 && unit != 0x30);
            Logger::WriteMessage (std::format ("ProDOS device ${:02X}\n", unit).c_str());
        }

        Assert::IsTrue (devices >= 3, L"ProDOS lists at least three devices");
        Assert::IsTrue (moved,        L"ProDOS moved the third SCSI drive to another slot");

        for (int i = 0; i < devices + 1; i++)
        {
            AssertSucceeded (KeystrokeInjector::InjectKey (machine, kTab, kVolumeCycles));
            machine.GetRunner().RunCycles (kVolumeCycles);

            rows.clear();
            GuestSession::CollectRows (machine, rows);

            sawSecond = sawSecond || GuestSession::AnyRowContains (rows, ":/SECOND");
            sawThird  = sawThird  || GuestSession::AnyRowContains (rows, ":/THIRD");
        }

        Assert::IsTrue (sawSecond, L"Bitsy Bye lists the second SCSI drive's volume");
        Assert::IsTrue (sawThird,  L"Bitsy Bye lists the third SCSI drive's volume");
        Assert::AreNotEqual ((uint64_t) 0, machine.GetRefs().scsiCards[0]->GetTarget (5).GetLastActivityCycle(), L"the third drive was read");

        Assert::IsTrue (machine.GetRefs().scsiCards[0]->GetTarget (5).GetCommandLog().empty(), L"no SCSI command ran");
    }
};
