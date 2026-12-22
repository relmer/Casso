#include "Pch.h"

#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "SiderCommandLog.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Devices/Disk/Partitions/SiderDefaultImage.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderInstallTests
//
//  The Sider card's ROM and SiderWare on an enhanced //e with the card in
//  slot 7: the reference drive's main menu, DOS 3.3 and ProDOS started from
//  it, files written by the guest and by Casso, the unmodified installer on
//  a blank drive, and a second drive on the card. Each case has a cycle
//  budget. The drive images and
//  SiderWare disks are in ScenarioTests\Fixtures\Sider, which git doesn't
//  track; a case whose files are absent is skipped with a message.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderInstallTests)
{
public:

    static constexpr const char *  kDrivePath     = "C:\\disks\\sider.raw";
    static constexpr const char *  kDrive2Path    = "C:\\disks\\sider2.raw";
    static constexpr int           kSlot          = 7;
    static constexpr uint64_t      kMenuCycles    = 40'000'000ULL;
    static constexpr uint64_t      kBootCycles    = 80'000'000ULL;
    static constexpr uint64_t      kSlice         = 200'000ULL;
    static constexpr size_t        kSectorBytes   = 256;
    static constexpr size_t        kBlockBytes    = 512;
    static constexpr uint64_t      kKeyCycles     = 2'000'000ULL;
    static constexpr uint64_t      kStepCycles    = 20'000'000ULL;
    static constexpr uint64_t      kScreenCycles  = 60'000'000ULL;
    static constexpr uint64_t      kInstallCycles = 3'000'000'000ULL;
    static constexpr int           kDiskSlot      = 6;
    static constexpr int           kDiskDrive     = 0;


    //  The machine with the card in slot 7 over `drive`, through an
    //  in-memory file system.
    struct Rig
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine;

        explicit Rig (const std::vector<Byte> & drive, const char * device = kpszSider20Device)
        {
            std::vector<PortConfig>  ports (1);



            io.files[kDrivePath]  = drive;
            io.stamps[kDrivePath] = FileStamp { drive.size(), 1 };
            ports[0].device       = device;
            ports[0].image        = kDrivePath;

            machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kSlot, kpszSiderCardDevice, ports } }, io);
        }

        //  The card with a second 20 MB drive over `drive2`.
        Rig (const std::vector<Byte> & drive, const std::vector<Byte> & drive2)
        {
            std::vector<PortConfig>  ports (2);



            io.files[kDrivePath]   = drive;
            io.stamps[kDrivePath]  = FileStamp { drive.size(), 1 };
            io.files[kDrive2Path]  = drive2;
            io.stamps[kDrive2Path] = FileStamp { drive2.size(), 1 };
            ports[0].device        = kpszSider20Device;
            ports[0].image         = kDrivePath;
            ports[1].device        = kpszSider20Device;
            ports[1].image         = kDrive2Path;

            machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { { kSlot, kpszSiderCardDevice, ports } }, io);
        }

        std::vector<Byte> & GetImage()  { return io.files[kDrivePath]; }
        std::vector<Byte> & GetImage2() { return io.files[kDrive2Path]; }
    };


    static std::filesystem::path GetFixture (const char * name)
    {
        return std::filesystem::path (__FILE__).parent_path() / "Fixtures" / "Sider" / name;
    }


    //  The fixture's bytes, or empty with a SKIPPED message when it isn't on
    //  this machine.
    static std::vector<Byte> ReadFixture (const char * name)
    {
        std::ifstream      file (GetFixture (name), std::ios::binary);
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


    static std::vector<std::string> GetRows (MachineHost & host)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (host, rows);

        return rows;
    }


    static void LogRows (MachineHost & host)
    {
        for (const std::string & row : GetRows (host))
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }
    }


    static bool RunUntilScreenShows (MachineHost & host, const std::string & needle, uint64_t cycleCap)
    {
        uint64_t  spent    = 0;
        bool      onScreen = false;



        while (!onScreen && spent < cycleCap)
        {
            spent   += host.GetRunner().RunCycles (kSlice);
            onScreen = GuestSession::AnyRowContains (GetRows (host), needle);
        }

        if (!onScreen)
        {
            Logger::WriteMessage (("The screen never showed " + needle + ":\n").c_str());
            LogRows (host);
        }

        return onScreen;
    }


    static void BootToMenu (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        Assert::IsTrue (RunUntilScreenShows (machine, "CHOOSE ONE OF THE ABOVE", kMenuCycles), L"the Sider main menu");
    }


    static void BootDos (TestMachine & machine)
    {
        BootToMenu (machine);
        AssertSucceeded (KeystrokeInjector::InjectKey (machine, '3'));
        Assert::IsTrue (RunUntilScreenShows (machine, "YOU ARE NOW IN DOS", kBootCycles), L"DOS 3.3 from the drive");
        machine.GetRunner().RunCycles (kSlice);
    }


    //  The drive's partitions, by SiderLayout.
    static std::vector<Partition> GetPartitions (const std::vector<Byte> & image)
    {
        MemoryBlockStore        store (image);
        std::vector<Partition>  partitions;



        AssertSucceeded (SiderLayout::TryDetect (store, partitions));
        Assert::IsFalse (partitions.empty(), L"the drive has a Sider table");

        return partitions;
    }


    static const Partition & FindPartition (const std::vector<Partition> & partitions, const std::string & name)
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


    static std::vector<Byte> CopyPartition (const std::vector<Byte> & image, const Partition & partition)
    {
        size_t  from = (size_t) partition.firstBlock * kBlockBytes;



        return std::vector<Byte> (image.begin() + (ptrdiff_t) from, image.begin() + (ptrdiff_t) (from + (size_t) partition.blockCount * kBlockBytes));
    }


    static void StorePartition (std::vector<Byte> & image, const Partition & partition, const std::vector<Byte> & bytes)
    {
        std::copy (bytes.begin(), bytes.end(), image.begin() + (ptrdiff_t) ((size_t) partition.firstBlock * kBlockBytes));
    }


    static bool HasDosFile (const std::vector<Byte> & image, const std::string & volume, const std::string & file)
    {
        VolumeListing  listing;
        bool           found = false;



        AssertSucceeded (Dos33Volume (CopyPartition (image, FindPartition (GetPartitions (image), volume))).Enumerate (listing));

        for (const FileEntry & entry : listing.entries)
        {
            found = found || entry.name == file;
        }

        return found;
    }


    //  (a) THE REFERENCE DRIVE BOOTS to the Sider main menu.
    TEST_METHOD (Boot_ShowsTheMainMenu)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        BootToMenu (*rig.machine);
        Assert::IsTrue (GuestSession::AnyRowContains (GetRows (*rig.machine), "SIDER MAIN MENU"));
    }


    //  (b) CATALOG,S7,D1,V3 under DOS 3.3 from the drive lists volume 3.
    TEST_METHOD (Dos_CatalogListsVolume3)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        BootDos (*rig.machine);
        KeystrokeInjector::InjectLine (*rig.machine, "CATALOG,S7,D1,V3", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "DISK VOLUME 003", kBootCycles), L"volume 3's catalog");
    }


    //  The free and used blocks of the last CAT on the screen, added.
    static std::string GetCatalogTotal (TestMachine & machine)
    {
        unsigned  freeBlocks = 0;
        unsigned  usedBlocks = 0;
        size_t    at         = std::string::npos;



        for (const std::string & row : GetRows (machine))
        {
            at = row.find ("BLOCKS FREE:");

            if (at != std::string::npos)
            {
                (void) sscanf_s (row.c_str() + at, "BLOCKS FREE: %u BLOCKS USED: %u", &freeBlocks, &usedBlocks);
            }
        }

        return std::format ("{}", freeBlocks + usedBlocks);
    }

    //  (c) PRODOS, started from the ProDOS Users Disk in slot 6 through the
    //  menu's slot 6 choice, has /HARD1 and /HARD2 online, with the table's
    //  sizes. The menu's ProDOS choice needs SiderWare's ProDOS application,
    //  which the reference drive doesn't have.
    TEST_METHOD (ProDos_HasBothVolumesOnline)
    {
        std::vector<Byte>         drive      = ReadFixture ("default.raw");
        std::vector<Partition>    partitions;
        std::vector<std::string>  rows;
        std::string               blocks1;
        std::string               blocks2;



        if (drive.empty())
        {
            return;
        }

        partitions = GetPartitions (drive);
        blocks1    = std::format ("{}", FindPartition (partitions, "HARD1").blockCount);
        blocks2    = std::format ("{}", FindPartition (partitions, "HARD2").blockCount);

        Rig  rig (drive);

        GuestSession::Mount (*rig.machine, GuestSession::RequireProDosUsersDisk());
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "CHOOSE ONE OF THE ABOVE", kMenuCycles), L"the Sider main menu");
        AssertSucceeded (KeystrokeInjector::InjectKey (*rig.machine, '6'));
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "B - APPLESOFT BASIC", kBootCycles), L"the ProDOS Users Disk's menu");
        AssertSucceeded (KeystrokeInjector::InjectKey (*rig.machine, 'B'));
        rig.machine->GetRunner().RunCycles (kBootCycles);
        Assert::IsTrue (GuestSession::TryPageToPrompt (*rig.machine, rows), L"BASIC.SYSTEM's prompt");

        KeystrokeInjector::InjectLine (*rig.machine, "CAT /HARD1", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "BLOCKS FREE", kBootCycles), L"/HARD1 is online");
        Assert::AreEqual (blocks1, GetCatalogTotal (*rig.machine), L"with the table's size");

        KeystrokeInjector::InjectLine (*rig.machine, "CAT /HARD2", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "/HARD2", kBootCycles), L"/HARD2 is online");
        Assert::AreEqual (blocks2, GetCatalogTotal (*rig.machine), L"with the table's size");
    }

    //  (f) A FILE SAVED UNDER DOS 3.3 is in the image afterward.
    TEST_METHOD (Dos_SavedFileIsInTheImage)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        Assert::IsFalse (HasDosFile (rig.GetImage(), "Volume 3", "SIDERTEST"));

        BootDos (*rig.machine);
        KeystrokeInjector::InjectLine (*rig.machine, "10 PRINT 1", kBootCycles);
        KeystrokeInjector::InjectLine (*rig.machine, "SAVE SIDERTEST,S7,D1,V3", kBootCycles);
        KeystrokeInjector::InjectLine (*rig.machine, "CATALOG,S7,D1,V3", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "SIDERTEST", kBootCycles), L"DOS lists the file");

        Assert::IsTrue (HasDosFile (rig.GetImage(), "Volume 3", "SIDERTEST"), L"the image has the file");
    }


    //  (f) A FILE ADDED through SiderLayout and the DOS 3.3 writer is listed
    //  by CATALOG.
    TEST_METHOD (Dos_FileAddedByCassoIsListed)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");
        std::vector<Byte>  next;
        FilePayload        file;
        Partition          volume;



        if (drive.empty())
        {
            return;
        }

        volume = FindPartition (GetPartitions (drive), "Volume 3");

        file.bytes.assign (kSectorBytes, 0xA0);
        file.type = Dos33Volume::kTypeText;

        AssertSucceeded (Dos33Volume (CopyPartition (drive, volume)).Write (FilePath::Parse ("FROMCASSO"), file, next));
        StorePartition (drive, volume, next);

        Rig  rig (drive);

        BootDos (*rig.machine);
        KeystrokeInjector::InjectLine (*rig.machine, "CATALOG,S7,D1,V3", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "FROMCASSO", kBootCycles), L"CATALOG lists the file");
    }


    //  Types `keys`, then lets the guest run for `cycles`.
    static void Send (MachineHost & host, const std::string & keys, uint64_t cycles)
    {
        constexpr int  kTries = 50;
        HRESULT        hr     = E_FAIL;



        for (char key : keys)
        {
            hr = E_FAIL;

            for (int i = 0; i < kTries && FAILED (hr); i++)
            {
                hr = KeystrokeInjector::InjectKey (host, key == '\n' ? KeystrokeInjector::kAppleReturn : (Byte) key, kKeyCycles);
            }

            if (FAILED (hr))
            {
                LogRows (host);
            }

            AssertSucceeded (hr);
        }

        host.GetRunner().RunCycles (cycles);
    }


    //  The unmodified installer and DOS 3.3 support disk on a blank drive of
    //  `device`, with the installer's default partitions; the drive's sector
    //  1, its partition table, then equals `referenceName`'s. `sizeKey` is the
    //  installer's menu choice for the drive's size.
    static void InstallOnBlankDrive (const char * referenceName, const char * device, uint32_t blocks, const char * sizeKey)
    {
        std::vector<Byte>  reference = ReadFixture (referenceName);
        std::vector<Byte>  installer = ReadFixture ("SIDERWARE_INSTALLATION_UTILS.dsk");
        std::vector<Byte>  support   = ReadFixture ("SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk");
        std::vector<Byte>  drive ((size_t) blocks * kBlockBytes, 0);
        std::vector<Byte>  table;
        std::vector<Byte>  wanted;



        if (reference.empty() || installer.empty() || support.empty())
        {
            return;
        }

        Rig  rig (drive, device);

        //  Slot 7 boots first, and a blank drive's sector 0 stops in the
        //  monitor, where the installer is started from slot 6.
        GuestSession::Mount (*rig.machine, installer);
        rig.machine->GetRunner().RunCycles (kMenuCycles);
        Send (*rig.machine, "C600G\n", kMenuCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "Press RETURN to continue", kMenuCycles), L"the installer's introduction");

        //  The introduction's pages, subsystem 1, the drive's size, the
        //  default partitions, and yes to formatting.
        for (const std::string & keys : { std::string ("\n"), std::string ("\n"), std::string ("1\n"), std::string (sizeKey) + "\n", std::string ("I"), std::string ("Y\n") })
        {
            Send (*rig.machine, keys, kScreenCycles);
        }

        for (int i = 0; i < 8 && !GuestSession::AnyRowContains (GetRows (*rig.machine), "SUPPORT UTILITY"); i++)
        {
            Send (*rig.machine, "\n", kStepCycles);
        }

        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "SUPPORT UTILITY", kInstallCycles), L"the prompt for the DOS 3.3 support disk");

        AssertSucceeded (rig.machine->GetDiskStore().MountFromBytes (kDiskSlot, kDiskDrive, "support.dsk", DiskFormat::Dsk, support));
        Send (*rig.machine, "GO\n", kStepCycles);

        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "INSERT THE 'BACKUP", kInstallCycles), L"the install finishes at the backup utility's prompt");

        table  = std::vector<Byte> (rig.GetImage().begin() + kSectorBytes, rig.GetImage().begin() + 2 * kSectorBytes);
        wanted = std::vector<Byte> (reference.begin() + kSectorBytes, reference.begin() + 2 * kSectorBytes);

        for (size_t i = 0; i < kSectorBytes; i++)
        {
            Assert::AreEqual (wanted[i], table[i], std::format (L"sector 1 byte ${:02X}", i).c_str());
        }
    }


    //  (d) THE UNMODIFIED INSTALLER AND DOS 3.3 SUPPORT DISK on a blank 20 MB
    //  drive complete, the support disk's host adapter and controller tests
    //  included, and the drive's partition table equals the reference
    //  drive's. The installer's defaults are the reference drive's choices.
    TEST_METHOD (Install_Blank20MbDrive_MatchesTheReference)
    {
        InstallOnBlankDrive ("default.raw", kpszSider20Device, BlockDeviceMedia::kSider20MbBlocks, "2");
    }


    static void BuildDefaultImage (const char * reference, int megabytes)
    {
        constexpr size_t   kMonitorFirst = 77 * kSectorBytes;

        std::vector<Byte>  drive     = ReadFixture (reference);
        std::vector<Byte>  installer = ReadFixture ("SIDERWARE_INSTALLATION_UTILS.dsk");
        std::vector<Byte>  support   = ReadFixture ("SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk");
        std::vector<Byte>  monitor;
        std::vector<Byte>  built;
        size_t             first     = 0;



        if (drive.empty() || installer.empty() || support.empty())
        {
            return;
        }

        monitor.assign (drive.begin() + kMonitorFirst, drive.begin() + kMonitorFirst + SiderDefaultImage::kMonitorBytes);

        AssertSucceeded (SiderDefaultImage::Build (megabytes, installer, support, monitor, built));
        Assert::AreEqual (drive.size(), built.size(), L"the image is the drive's size");

        for (first = 0; first < drive.size() && drive[first] == built[first]; first++)
        {
        }

        Assert::AreEqual (drive.size(), first, std::format (L"{} MB: the first byte that differs is at {:#x}", megabytes, first).c_str());
    }





    //  (e) THE SAME on a blank 10 MB drive, against a 10 MB drive installed
    //  with the default partitions.
    TEST_METHOD (Install_Blank10MbDrive_MatchesTheReference)
    {
        InstallOnBlankDrive ("default-10mb.raw", kpszSider10Device, BlockDeviceMedia::kSider10MbBlocks, "1");
    }


    //  (f) A NEW SIDER IMAGE WITH DEFAULT PARTITIONS, built from the two
    //  SiderWare disks and the monitor, equals the drive the installer
    //  formats, byte for byte, at both sizes. The monitor comes from the
    //  reference drive's language card image.
    TEST_METHOD (DefaultImage_MatchesTheInstalledDrive)
    {
        BuildDefaultImage ("default.raw",      20);
        BuildDefaultImage ("default-10mb.raw", 10);
    }


    //  True when every command in `lines` selected the controller with ID
    //  bit `id`.
    static bool AreAllSentTo (const std::vector<std::string> & lines, const std::string & id)
    {
        bool  allTo = !lines.empty();



        for (const std::string & line : lines)
        {
            allTo = allTo && line.starts_with (id + ":");
        }

        return allTo;
    }


    //  (g) THE INSTALLER ON A SECOND DRIVE: with the reference drive on the
    //  first port and a blank one on the second, the installer, started
    //  through the Sider menu's slot 6 choice, sets up subsystem 2. Every
    //  command it sends selects ID bit $02, and the second drive's table
    //  equals the reference drive's. DOS 3.3 from the first drive saves a
    //  file with D2; the file is in the second image, and the first image
    //  has no change.
    TEST_METHOD (Install_SecondDrive_WritesOnlyTheSecondImage)
    {
        std::vector<Byte>  reference = ReadFixture ("default.raw");
        std::vector<Byte>  installer = ReadFixture ("SIDERWARE_INSTALLATION_UTILS.dsk");
        std::vector<Byte>  support   = ReadFixture ("SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk");
        std::vector<Byte>  blank ((size_t) BlockDeviceMedia::kSider20MbBlocks * kBlockBytes, 0);



        if (reference.empty() || installer.empty() || support.empty())
        {
            return;
        }

        Rig              rig (reference, blank);
        SiderCommandLog  log (*rig.machine->GetRefs().siderCards[0], kSlot);

        GuestSession::Mount (*rig.machine, installer);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "CHOOSE ONE OF THE ABOVE", kMenuCycles), L"the Sider main menu");
        Send (*rig.machine, "6", kMenuCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "Press RETURN to continue", kMenuCycles), L"the installer's introduction");

        //  The introduction's pages, subsystem 2, the 20 MB size, the default
        //  partitions, and yes to formatting.
        rig.machine->GetMemoryBus().SetIoObserver (&log);

        for (const std::string & keys : { std::string ("\n"), std::string ("\n"), std::string ("2\n"), std::string ("2\n"), std::string ("I"), std::string ("Y\n") })
        {
            Send (*rig.machine, keys, kScreenCycles);
        }

        for (int i = 0; i < 8 && !GuestSession::AnyRowContains (GetRows (*rig.machine), "SUPPORT UTILITY"); i++)
        {
            Send (*rig.machine, "\n", kStepCycles);
        }

        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "SUPPORT UTILITY", kInstallCycles), L"the prompt for the DOS 3.3 support disk");
        AssertSucceeded (rig.machine->GetDiskStore().MountFromBytes (kDiskSlot, kDiskDrive, "support.dsk", DiskFormat::Dsk, support));
        Send (*rig.machine, "GO\n", kStepCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "OF DRIVE 2", kInstallCycles), L"the install finishes with the second drive's message");

        rig.machine->GetMemoryBus().SetIoObserver (nullptr);
        Assert::IsTrue (AreAllSentTo (log.GetLines(), "02"), L"every command of the install selects ID bit $02");
        Assert::IsTrue (rig.GetImage() == reference, L"the install doesn't change the first drive");
        Assert::IsTrue (std::equal (reference.begin() + kSectorBytes, reference.begin() + 2 * kSectorBytes, rig.GetImage2().begin() + kSectorBytes),
                        L"the second drive's table is the reference drive's");

        BootDos (*rig.machine);
        KeystrokeInjector::InjectLine (*rig.machine, "10 PRINT 1", kBootCycles);
        KeystrokeInjector::InjectLine (*rig.machine, "SAVE SIDERTEST,S7,D2,V3", kBootCycles);
        KeystrokeInjector::InjectLine (*rig.machine, "CATALOG,S7,D2,V3", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "SIDERTEST", kBootCycles), L"DOS lists the file on the second drive");

        Assert::IsTrue (HasDosFile (rig.GetImage2(), "Volume 3", "SIDERTEST"), L"the second image has the file");
        Assert::IsTrue (rig.GetImage() == reference, L"the first image has no change");
    }


    //  (h) WITH ONE DRIVE, D2 under DOS 3.3 selects ID bit $02. No
    //  controller raises BSY, and DOS reports an I/O error.
    TEST_METHOD (Dos_SecondDriveAbsent_IsAnIoError)
    {
        std::vector<Byte>  drive = ReadFixture ("default.raw");



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        BootDos (*rig.machine);
        KeystrokeInjector::InjectLine (*rig.machine, "CATALOG,S7,D2,V3", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "I/O ERROR", kBootCycles), L"DOS reports an I/O error");
        Assert::IsTrue (rig.GetImage() == drive, L"the drive has no change");
    }


    //  (i) PRODOS through the ROM has two units in the slot, both on the
    //  first drive: /HARD1 and /HARD2 with the first drive's sizes, even
    //  with a drive of other sizes on the second port. Every command selects
    //  ID bit $01.
    TEST_METHOD (ProDos_BothUnitsAreOnTheFirstDrive)
    {
        std::vector<Byte>         drive  = ReadFixture ("default.raw");
        std::vector<Byte>         drive2 = ReadFixture ("variant.raw");
        std::vector<Partition>    partitions;
        std::vector<std::string>  rows;
        std::string               blocks1;
        std::string               blocks2;



        if (drive.empty() || drive2.empty())
        {
            return;
        }

        partitions = GetPartitions (drive);
        blocks1    = std::format ("{}", FindPartition (partitions, "HARD1").blockCount);
        blocks2    = std::format ("{}", FindPartition (partitions, "HARD2").blockCount);

        Rig              rig (drive, drive2);
        SiderCommandLog  log (*rig.machine->GetRefs().siderCards[0], kSlot);

        rig.machine->GetMemoryBus().SetIoObserver (&log);
        GuestSession::Mount (*rig.machine, GuestSession::RequireProDosUsersDisk());
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "CHOOSE ONE OF THE ABOVE", kMenuCycles), L"the Sider main menu");
        AssertSucceeded (KeystrokeInjector::InjectKey (*rig.machine, '6'));
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "B - APPLESOFT BASIC", kBootCycles), L"the ProDOS Users Disk's menu");
        AssertSucceeded (KeystrokeInjector::InjectKey (*rig.machine, 'B'));
        rig.machine->GetRunner().RunCycles (kBootCycles);
        Assert::IsTrue (GuestSession::TryPageToPrompt (*rig.machine, rows), L"BASIC.SYSTEM's prompt");

        KeystrokeInjector::InjectLine (*rig.machine, "CAT,S7,D1", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "BLOCKS FREE", kBootCycles), L"unit 1 is online");
        Assert::AreEqual (blocks1, GetCatalogTotal (*rig.machine), L"unit 1 is the first drive's /HARD1");

        KeystrokeInjector::InjectLine (*rig.machine, "CAT,S7,D2", kBootCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "/HARD2", kBootCycles), L"unit 2 is online");
        Assert::AreEqual (blocks2, GetCatalogTotal (*rig.machine), L"unit 2 is the first drive's /HARD2");

        rig.machine->GetMemoryBus().SetIoObserver (nullptr);
        Assert::IsTrue (AreAllSentTo (log.GetLines(), "01"), L"every command selects ID bit $01");
    }


    //  (j) PASCAL: the Sider menu's Pascal choice boots Apple Pascal 1.3
    //  from unit 4, the disk in slot 6, with the Sider's units attached. The
    //  Filer's volume list has the reference drive's four Pascal units as
    //  units 9 to 12. CP/M runs only with a Z80 card, which Casso doesn't
    //  emulate, so it has no case here.
    TEST_METHOD (Pascal_FilerListsTheSiderUnits)
    {
        std::vector<Byte>  drive      = ReadFixture ("default.raw");
        std::vector<Byte>  pascalDisk = GuestSession::RequireFetchedDisk ("apple-pascal-1.3.dsk");



        if (drive.empty())
        {
            return;
        }

        Rig  rig (drive);

        GuestSession::Mount (*rig.machine, pascalDisk);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "CHOOSE ONE OF THE ABOVE", kMenuCycles), L"the Sider main menu");
        Send (*rig.machine, "1", kStepCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "BOOT TO WHICH PASCAL UNIT", kBootCycles), L"the prompt for the boot unit");

        //  Unit 4, then no change to the month and the day.
        Send (*rig.machine, "4\n", kStepCycles);
        Send (*rig.machine, "0\n", kStepCycles);
        Send (*rig.machine, "0\n", kStepCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "Welcome APPLE1", kBootCycles), L"Apple Pascal starts");

        Send (*rig.machine, "F", kStepCycles);
        Send (*rig.machine, "V", kStepCycles);
        Assert::IsTrue (RunUntilScreenShows (*rig.machine, "Prefix volume", kBootCycles), L"the Filer lists the volumes");

        for (const char * unit : { "9        HARD1:        2272", "10        HARD2:        2272", "11        HARD3:        2272", "12        HARD4:        2304" })
        {
            Assert::IsTrue (GuestSession::AnyRowContains (GetRows (*rig.machine), unit), TextEncoding::NarrowToWide (std::string ("the Filer lists ") + unit).c_str());
        }
    }
};
