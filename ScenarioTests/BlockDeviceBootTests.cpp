#include "Pch.h"

#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "AssetBootstrap.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/BlockImage.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceBootTests
//
//  Apple's firmware on the emulated hard disk cards, booting real ProDOS.
//  The hard disk images are built from the ProDOS Users Disk, reordered into
//  ProDOS block order, so the volume on the hard disk is Apple's.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockDeviceBootTests)
{
public:

    static constexpr const char *  kHardDiskPath = "C:\\disks\\hd.po";
    static constexpr uint64_t      kBootCap      = 60'000'000ULL;


    //  A 140K disk reordered between DOS sector order and ProDOS blocks:
    //  block b is DOS sectors map[2(b mod 8)] and map[2(b mod 8)+1] of track
    //  b/8.
    static std::vector<Byte> Reorder (const std::vector<Byte> & bytes, bool toProDos)
    {
        constexpr size_t  kSector          = 256;
        constexpr size_t  kSectorsPerTrack = 16;
        constexpr size_t  kBlocksPerTrack  = 8;
        constexpr int     kMap[]           = { 0, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 15 };

        std::vector<Byte> out (bytes.size());
        size_t            blocks = bytes.size() / (2 * kSector);



        for (size_t block = 0; block < blocks; block++)
        {
            size_t  track = block / kBlocksPerTrack;



            for (size_t half = 0; half < 2; half++)
            {
                size_t  proSector = (block % kBlocksPerTrack) * 2 + half;
                size_t  dosAt     = (track * kSectorsPerTrack + (size_t) kMap[proSector]) * kSector;
                size_t  proAt     = block * 2 * kSector + half * kSector;
                size_t  from      = toProDos ? dosAt : proAt;
                size_t  to        = toProDos ? proAt : dosAt;



                std::copy_n (bytes.begin() + (ptrdiff_t) from, kSector, out.begin() + (ptrdiff_t) to);
            }
        }

        return out;
    }


    //  A hard disk doesn't take a floppy-size image, so a 140K volume becomes
    //  a hard disk image by being padded to a size no floppy has. The volume
    //  inside it is 280 blocks long, and ToDosOrder reads those 280 back.
    static constexpr size_t  kFloppyBytes    = 143'360;
    static constexpr size_t  kHardDiskBlocks = 2'048;

    static std::vector<Byte> ToHardDiskImage (const std::vector<Byte> & dosOrder)
    {
        std::vector<Byte>  image = Reorder (dosOrder, true);



        image.resize (kHardDiskBlocks * BlockDeviceMedia::kBlockBytes, 0);

        return image;
    }

    static std::vector<Byte> ToDosOrder (const std::vector<Byte> & hardDisk)
    {
        return Reorder (std::vector<Byte> (hardDisk.begin(), hardDisk.begin() + (ptrdiff_t) std::min (hardDisk.size(), kFloppyBytes)), false);
    }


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


    static std::vector<PortConfig> MakeScsiPorts (int id, const std::string & image)
    {
        std::vector<PortConfig>  ports (AppleScsiCard::kTargets);



        ports[(size_t) id].device = kpszHd20scDevice;
        ports[(size_t) id].image  = image;

        return ports;
    }


    static void Boot (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
    }


    //  A PRODOS VOLUME BOOTS THROUGH CASSO'S FIRMWARE on the SCSI card, with
    //  no SCSI command run.
    TEST_METHOD (CassoFirmware_BootsProDosFromAHardDisk)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  image = ToHardDiskImage (GuestSession::RequireProDosUsersDisk());



        io.files[kHardDiskPath]  = image;
        io.stamps[kHardDiskPath] = FileStamp { image.size(), 1 };

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty,
                              { { 7, kpszAppleScsiCardDevice, MakeScsiPorts (6, kHardDiskPath), true } }, io);

        Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());
        Assert::IsTrue (machine.GetRefs().scsiCards[0]->IsCassoFirmware());

        Boot (machine);

        Assert::IsTrue (RunUntilScreenShows (machine, "PRODOS 1.0", kBootCap), L"ProDOS boots from the hard disk");
        Assert::IsTrue (machine.GetRefs().scsiCards[0]->GetTarget (6).GetCommandLog().empty(), L"no SCSI command ran");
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


    //  A DIRECTORY THE GUEST CREATES ON THE HARD DISK IS IN THE IMAGE, and the
    //  volume is clean; a second hard disk at another ID is online.
    TEST_METHOD (ScsiCard_GuestWritesReachTheImageAndTwoIdsAreOnline)
    {
        constexpr const char *  kSecondPath = "C:\\disks\\second.po";

        FakeDiskFileIo            io;
        FixtureProvider           fixtures;
        std::vector<Byte>         merlin;
        std::vector<Byte>         second;
        BlankDiskSpec             spec;
        VolumeListing             listing;
        VolumeIntegrityReport     report;
        std::vector<PortConfig>   ports;
        std::vector<std::string>  rows;
        bool                      found    = false;



        AssertSucceeded (fixtures.OpenFixture ("Disks/Merlin-proProdos2.33-b.dsk", merlin));

        spec.format     = DiskFormat::Po;
        spec.contents   = BlankDiskContents::ProDos;
        spec.volumeName = "SECOND";
        AssertSucceeded (BlankDiskBuilder::Build (spec, {}, second));
        second.resize (kHardDiskBlocks * BlockDeviceMedia::kBlockBytes, 0);

        merlin = ToHardDiskImage (merlin);
        io.files[kHardDiskPath]  = merlin;
        io.stamps[kHardDiskPath] = FileStamp { merlin.size(), 1 };
        io.files[kSecondPath]    = second;
        io.stamps[kSecondPath]   = FileStamp { second.size(), 1 };

        ports = MakeScsiPorts (6, kHardDiskPath);
        ports[5].device = kpszHd20scDevice;
        ports[5].image  = kSecondPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 7, kpszAppleScsiCardDevice, ports } }, io);

        Boot (machine);
        Assert::IsTrue (RunUntilScreenShows (machine, "RETURN", kBootCap), L"ProDOS, BASIC.SYSTEM and STARTUP run from the hard disk");

        Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"the disk's STARTUP pages to the prompt");

        GuestSession::TypeAndCollect (machine, "CREATE CASSODIR");
        rows = GuestSession::TypeAndCollect (machine, "CAT /SECOND");

        Assert::IsTrue  (GuestSession::AnyRowContains (rows, "/SECOND"), L"the hard disk at ID 5 is online");
        AssertSucceeded (machine.GetRefs().scsiCards[0]->GetTarget (6).GetMedia().Flush());

        merlin = ToDosOrder (io.files[kHardDiskPath]);

        AssertSucceeded (ProDosVolume (merlin).Enumerate (listing));
        AssertSucceeded (ProDosVolume (merlin).BuildIntegrityReport (report));

        for (const FileEntry & entry : listing.entries)
        {
            found = found || (entry.name == "CASSODIR" && entry.isDirectory);
        }

        Assert::IsTrue (found, L"the guest's directory is in the image");
        Assert::IsTrue (report.IsClean(), L"the volume is clean after the guest's write");
    }


    //  A PRODOS VOLUME ON A 5 MB PROFILE BOOTS through Apple's interface card
    //  ROM in slot 5 of an enhanced //e, and a directory the guest creates is
    //  in the image afterward.
    TEST_METHOD (ProFile_BootsProDosAndWrites)
    {
        FakeDiskFileIo           io;
        FixtureProvider          fixtures;
        std::vector<Byte>        merlin;
        std::vector<PortConfig>  ports (1);
        std::vector<std::string> rows;
        VolumeListing            listing;
        bool                     found = false;



        AssertSucceeded (fixtures.OpenFixture ("Disks/Merlin-proProdos2.33-b.dsk", merlin));

        merlin = ToHardDiskImage (merlin);
        io.files[kHardDiskPath]  = merlin;
        io.stamps[kHardDiskPath] = FileStamp { merlin.size(), 1 };

        ports[0].device = kpszProFile5Device;
        ports[0].image  = kHardDiskPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 5, kpszProFileCardDevice, ports } }, io);

        Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty());
        Assert::IsTrue (machine.GetRefs().proFileCards[0]->HasFirmware(), L"the card's ROM is in the fixtures");

        Boot (machine);
        Assert::IsTrue (RunUntilScreenShows (machine, "RETURN", kBootCap), L"ProDOS, BASIC.SYSTEM and STARTUP run from the ProFile");
        Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"the disk's STARTUP pages to the prompt");

        GuestSession::TypeAndCollect (machine, "CREATE PROFILEDIR");
        GuestSession::TypeAndCollect (machine, "CAT");

        AssertSucceeded (ProDosVolume (ToDosOrder (io.files[kHardDiskPath])).Enumerate (listing));

        for (const FileEntry & entry : listing.entries)
        {
            found = found || (entry.name == "PROFILEDIR" && entry.isDirectory);
        }

        Assert::IsTrue (found, L"the guest's directory is in the image");
    }


    //  THE 10 MB PROFILE BOOTS THROUGH ITS OWN ROM, 341-0299-B, whose block
    //  device table leaves the block count to the driver.
    TEST_METHOD (ProFile10_Boots)
    {
        FakeDiskFileIo           io;
        std::vector<Byte>        image = ToHardDiskImage (GuestSession::RequireProDosUsersDisk());
        std::vector<PortConfig>  ports (1);



        io.files[kHardDiskPath]  = image;
        io.stamps[kHardDiskPath] = FileStamp { image.size(), 1 };

        ports[0].device = kpszProFile10Device;
        ports[0].image  = kHardDiskPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 5, kpszProFileCardDevice, ports } }, io);

        Assert::AreEqual (19456u, machine.GetRefs().proFileCards[0]->GetDrive().GetCapacity());

        Boot (machine);

        Assert::IsTrue (RunUntilScreenShows (machine, "PRODOS 1.0", kBootCap), L"ProDOS boots from the 10 MB ProFile");
    }


    //  WITH REAL TIMING, THE PROFILE ISN'T READY AT POWER-ON, so the slot scan
    //  passes over it to BASIC. PR#5 boots it once the 5 MB drive's 60
    //  seconds have passed.
    TEST_METHOD (ProFile_RealTimingBootsWhenReady)
    {
        constexpr uint64_t       kReadyCycles = 62'000'000ULL;
        FakeDiskFileIo           io;
        std::vector<Byte>        image        = ToHardDiskImage (GuestSession::RequireProDosUsersDisk());
        std::vector<PortConfig>  ports (1);



        io.files[kHardDiskPath]  = image;
        io.stamps[kHardDiskPath] = FileStamp { image.size(), 1 };

        ports[0].device     = kpszProFile5Device;
        ports[0].image      = kHardDiskPath;
        ports[0].realTiming = true;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { { 5, kpszProFileCardDevice, ports } }, io);

        Assert::IsTrue (machine.GetRefs().proFileCards[0]->GetDrive().IsRealTiming());

        Boot (machine);

        Assert::IsTrue (RunUntilScreenShows (machine, "]", kBootCap), L"the scan passes over the drive that isn't ready");

        machine.GetRunner().RunCycles (kReadyCycles);
        KeystrokeInjector::InjectLine (machine, "PR#5");

        Assert::IsTrue (RunUntilScreenShows (machine, "PRODOS 1.0", kBootCap), L"ProDOS boots once the drive is ready");
    }


    //  THE PROFILE CARD BOOTS ON THE ][+ AND THE UNENHANCED //E with PR#5,
    //  their ROMs looking for the Disk II's signature at power-on.
    TEST_METHOD (ProFile_BootsOnEachHostMachine)
    {
        std::vector<Byte>  image = ToHardDiskImage (GuestSession::RequireProDosUsersDisk());



        for (const char * machineId : { "Apple2Plus", "Apple2e" })
        {
            FakeDiskFileIo           io;
            std::vector<PortConfig>  ports (1);



            io.files[kHardDiskPath]  = image;
            io.stamps[kHardDiskPath] = FileStamp { image.size(), 1 };

            ports[0].device = kpszProFile5Device;
            ports[0].image  = kHardDiskPath;

            TestMachine  machine (machineId, TestMachine::Slots::Empty, { { 5, kpszProFileCardDevice, ports } }, io);

            Boot (machine);

            Assert::IsTrue (RunUntilScreenShows (machine, "]", kBootCap), L"the machine stops at BASIC");
            KeystrokeInjector::InjectLine (machine, "PR#5");

            Assert::IsTrue (RunUntilScreenShows (machine, "PRODOS 1.0", kBootCap), TextEncoding::NarrowToWide (machineId).c_str());
        }
    }


    //  THE CARD BOOTS ON THE ][+ AND THE UNENHANCED //E, the machines its
    //  host list has besides the enhanced //e.
    TEST_METHOD (ScsiCard_BootsOnEachHostMachine)
    {
        std::vector<Byte>  image = ToHardDiskImage (GuestSession::RequireProDosUsersDisk());



        for (const char * machineId : { "Apple2Plus", "Apple2e" })
        {
            FakeDiskFileIo  io;



            io.files[kHardDiskPath]  = image;
            io.stamps[kHardDiskPath] = FileStamp { image.size(), 1 };

            TestMachine  machine (machineId, TestMachine::Slots::Empty,
                                  { { 7, kpszAppleScsiCardDevice, MakeScsiPorts (6, kHardDiskPath) } }, io);

            Boot (machine);

            //  The ][+'s and the unenhanced //e's ROMs boot only a slot with
            //  the Disk II's signature, so the card is started as its manual
            //  starts it.
            Assert::IsTrue (RunUntilScreenShows (machine, "]", kBootCap), L"the machine stops at BASIC");
            KeystrokeInjector::InjectLine (machine, "PR#7");

            Assert::IsTrue (RunUntilScreenShows (machine, "PRODOS 1.0", kBootCap), TextEncoding::NarrowToWide (machineId).c_str());
        }
    }


    //  WITH NO IMAGE ON THE CARD, AND WITH A BLANK BOOT BLOCK, THE FLOPPY IN
    //  SLOT 6 BOOTS.
    TEST_METHOD (ScsiCard_PassesToTheFloppyWithNoBootableDisk)
    {
        constexpr size_t   kBlankBlocks = 2048;

        std::vector<Byte>  floppy = GuestSession::RequireProDosUsersDisk();



        for (bool withBlankDisk : { false, true })
        {
            FakeDiskFileIo     io;
            std::vector<Byte>  blank (kBlankBlocks * BlockDeviceMedia::kBlockBytes, 0);



            io.files[kHardDiskPath]  = blank;
            io.stamps[kHardDiskPath] = FileStamp { blank.size(), 1 };

            TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly,
                                  { { 7, kpszAppleScsiCardDevice, MakeScsiPorts (6, withBlankDisk ? kHardDiskPath : "") } }, io);

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "users.dsk", DiskFormat::Dsk, floppy));
            Boot (machine);

            Assert::IsTrue (RunUntilScreenShows (machine, "PRODOS 1.0", kBootCap),
                            withBlankDisk ? L"the floppy boots past a blank hard disk" : L"the floppy boots past an empty card");
        }
    }


    //  AN AS-SHIPPED //e AND ENHANCED //e BOOT THE FLOPPY IN SLOT 6, with no
    //  SCSI card in slot 7.
    TEST_METHOD (AsShipped_BootsTheFloppyWithNoScsiCard)
    {
        std::vector<Byte>  floppy = GuestSession::RequireProDosUsersDisk();



        for (const char * id : { "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine   machine (id);
            std::wstring  name = TextEncoding::NarrowToWide (id);



            Assert::IsTrue (machine.GetStorage().GetBlockMediaProblems().empty(), name.c_str());
            Assert::IsTrue (machine.GetRefs().scsiCards.empty(), name.c_str());
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "users.dsk", DiskFormat::Dsk, floppy));
            Boot (machine);

            Assert::IsTrue (RunUntilScreenShows (machine, "PLEASE SELECT", kBootCap), name.c_str());
        }
    }
};
