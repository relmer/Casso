#include "Pch.h"

#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderInstallTests
//
//  The Sider card's ROM and SiderWare on an enhanced //e with the card in
//  slot 7: the reference drive's main menu, DOS 3.3 and ProDOS started from
//  it, files written by the guest and by Casso, and the unmodified installer
//  on a blank drive. Each case has a cycle budget. The drive images and
//  SiderWare disks are in ScenarioTests\Fixtures\Sider, which git doesn't
//  track; a case whose files are absent is skipped with a message.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderInstallTests)
{
public:

    static constexpr const char *  kDrivePath     = "C:\\disks\\sider.raw";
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

        std::vector<Byte> & GetImage() { return io.files[kDrivePath]; }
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
            spent   += host.RunCycles (kSlice);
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
        machine.RunCycles (kSlice);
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
        rig.machine->RunCycles (kBootCycles);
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

        host.RunCycles (cycles);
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
        rig.machine->RunCycles (kMenuCycles);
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


    //  (e) THE SAME on a blank 10 MB drive, against a 10 MB drive installed
    //  with the default partitions.
    TEST_METHOD (Install_Blank10MbDrive_MatchesTheReference)
    {
        InstallOnBlankDrive ("default-10mb.raw", kpszSider10Device, BlockDeviceMedia::kSider10MbBlocks, "1");
    }
};