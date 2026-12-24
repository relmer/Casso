#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/GuestProgramRig.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/KeystrokeInjector.h"
#include "../EmuTests/TestMachine.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderDefaultImage.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Shell/MachineRefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderWareTests
//
//  SiderWare on a Sider drive with the default partitions, on an enhanced //e
//  with the card in slot 7: DOS 3.3 started from the drive's main menu, and
//  ProDOS started from a floppy through it. The drive is built from the
//  SiderWare disks that scripts/FetchRoms.ps1 -Fixtures fetches. The scenario
//  suite's SiderInstallTests compares a built drive with an installed one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderWareTests)
{
public:

    static constexpr const char *  kDrivePath   = "C:\\disks\\sider.raw";
    static constexpr const char *  kDrive2Path  = "C:\\disks\\sider2.raw";
    static constexpr int           kSlot        = 7;
    static constexpr uint64_t      kCap         = 80'000'000ULL;
    static constexpr size_t        kSectorBytes = 256;
    static constexpr size_t        kBlockBytes  = BlockDeviceMedia::kBlockBytes;
    static constexpr const char *  kVolume      = "Volume 3";


    //  The unit of each command that reads or writes a drive on the card.
    class UnitLog : public IBlockDeviceEventSink
    {
    public:
        void OnBlockDeviceEvent (const BlockDeviceEvent & event) override { m_units.insert (event.unit); }

        std::set<Byte>  m_units;
    };


    struct Rig
    {
        FakeDiskFileIo                io;
        std::unique_ptr<TestMachine>  machine;

        //  `drive2` is a second drive, or empty for none.
        explicit Rig (const std::vector<Byte> & drive, const std::vector<Byte> & drive2 = {})
        {
            std::vector<PortConfig>  ports (drive2.empty() ? 1 : 2);



            AddDrive (ports[0], kDrivePath, kpszSider20Device, drive);

            if (!drive2.empty())
            {
                AddDrive (ports[1], kDrive2Path, kpszSider10Device, drive2);
            }

            machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::DiskOnly, std::vector<TestMachine::BlockCard> { { kSlot, kpszSiderCardDevice, ports } }, io);
            Assert::IsTrue (machine->GetStorage().GetBlockMediaProblems().empty(), L"every drive is on the card");
        }

        void  AddDrive (PortConfig & port, const char * path, const char * device, const std::vector<Byte> & image)
        {
            io.files[path]  = image;
            io.stamps[path] = FileStamp { image.size(), 1 };
            port.device     = device;
            port.image      = path;
        }

        const std::vector<Byte> &  GetImage()  { return io.files[kDrivePath];  }
        const std::vector<Byte> &  GetImage2() { return io.files[kDrive2Path]; }
    };


    //  A SiderWare disk, which is in the scenario suite's fixture folder.
    static std::vector<Byte>  RequireSiderWare (const char * name)
    {
        std::filesystem::path  path = std::filesystem::path (__FILE__).parent_path().parent_path().parent_path() / "ScenarioTests" / "Fixtures" / "Sider" / name;
        std::ifstream          file (path, std::ios::binary);
        std::vector<Byte>      bytes;



        if (file)
        {
            bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
        }

        Assert::AreEqual (SiderDefaultImage::kDiskBytes, bytes.size(), std::format (L"{} is REQUIRED. To get it, run scripts/FetchRoms.ps1 -Fixtures", path.wstring()).c_str());

        return bytes;
    }


    //  A drive of `megabytes` as SiderWare's installer formats it.
    static std::vector<Byte>  MakeDrive (int megabytes = 20)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  rom;
        std::vector<Byte>  monitor;
        std::vector<Byte>  drive;



        AssertSucceeded (fixtures.OpenFixture ("Apple2eEnhanced.rom", rom));
        AssertSucceeded (SiderDefaultImage::GetMonitor (rom, 0, monitor));
        AssertSucceeded (SiderDefaultImage::Build (megabytes, RequireSiderWare ("SIDERWARE_INSTALLATION_UTILS.dsk"), RequireSiderWare ("SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk"), monitor, drive));

        return drive;
    }


    static Partition  FindPartition (const std::vector<Byte> & image, const std::string & name)
    {
        MemoryBlockStore        store (image);
        std::vector<Partition>  partitions;



        AssertSucceeded (SiderLayout::TryDetect (store, partitions));

        auto  found = std::ranges::find (partitions, name, &Partition::name);

        Assert::IsTrue (found != partitions.end(), TextEncoding::NarrowToWide ("the drive has " + name).c_str());

        return *found;
    }


    static std::vector<Byte>  CopyPartition (const std::vector<Byte> & image, const Partition & partition)
    {
        auto  from = image.begin() + (ptrdiff_t) (partition.firstBlock * kBlockBytes);



        return std::vector<Byte> (from, from + (ptrdiff_t) (partition.blockCount * kBlockBytes));
    }


    static bool  HasDosFile (const std::vector<Byte> & image, const char * file)
    {
        VolumeListing  listing;



        AssertSucceeded (Dos33Volume (CopyPartition (image, FindPartition (image, kVolume))).Enumerate (listing));

        return std::ranges::find (listing.entries, file, &FileEntry::name) != listing.entries.end();
    }


    static void  RunUntilText (Rig & rig, const std::string & text, const wchar_t * what)
    {
        GuestRun::RunUntilText (*rig.machine, text, kCap, what);
    }


    static void  RunToMenu (Rig & rig)
    {
        RunUntilText (rig, "CHOOSE ONE OF THE ABOVE", L"the Sider main menu");
        Assert::IsTrue (GuestRun::IsOnScreen (*rig.machine, "SIDER MAIN MENU"));
    }


    //  DOS 3.3 from the drive, at its prompt.
    static void  BootDos (Rig & rig)
    {
        rig.machine->PowerCycle();
        GuestSession::StartFromPowerOn (*rig.machine);
        RunToMenu (rig);
        AssertSucceeded (KeystrokeInjector::InjectKey (*rig.machine, '3'));
        RunUntilText (rig, "YOU ARE NOW IN DOS", L"DOS 3.3 from the drive");
    }


    static void  Type (Rig & rig, const std::string & line)
    {
        Assert::AreEqual (line.size() + 1, KeystrokeInjector::InjectLine (*rig.machine, line, kCap), TextEncoding::NarrowToWide ("the guest reads " + line).c_str());
    }


    //  A FILE SAVED UNDER DOS 3.3 is in the image afterward.
    TEST_METHOD (Dos_SavedFileIsInTheImage)
    {
        constexpr const char *  kFile = "SIDERTEST";

        Rig  rig (MakeDrive());



        Assert::IsFalse (HasDosFile (rig.GetImage(), kFile));

        BootDos (rig);
        Type (rig, "10 PRINT 1");
        Type (rig, std::format ("SAVE {},S7,D1,V3", kFile));
        Type (rig, "CATALOG,S7,D1,V3");
        RunUntilText (rig, "DISK VOLUME 003", L"volume 3's catalog");
        RunUntilText (rig, std::string (" ") + kFile, L"DOS lists the file");

        Assert::IsTrue (HasDosFile (rig.GetImage(), kFile), L"the image has the file");
    }


    //  A FILE ADDED through SiderLayout and the DOS 3.3 writer is listed by
    //  CATALOG.
    TEST_METHOD (Dos_FileAddedByCassoIsListed)
    {
        constexpr const char *  kFile = "FROMCASSO";

        std::vector<Byte>  drive  = MakeDrive();
        Partition          volume = FindPartition (drive, kVolume);
        std::vector<Byte>  next;
        FilePayload        file;



        file.bytes.assign (kSectorBytes, 0xA0);
        file.type = Dos33Volume::kTypeText;

        AssertSucceeded (Dos33Volume (CopyPartition (drive, volume)).Write (FilePath::Parse (kFile), file, next));
        std::copy (next.begin(), next.end(), drive.begin() + (ptrdiff_t) (volume.firstBlock * kBlockBytes));

        Rig  rig (drive);

        BootDos (rig);
        Type (rig, "CATALOG,S7,D1,V3");
        RunUntilText (rig, kFile, L"CATALOG lists the file");
    }


    //  WITH ONE DRIVE, D2 under DOS 3.3 selects a controller that isn't
    //  there, and DOS reports an I/O error.
    TEST_METHOD (Dos_SecondDriveAbsent_IsAnIoError)
    {
        std::vector<Byte>  drive = MakeDrive();
        Rig                rig (drive);



        BootDos (rig);
        Type (rig, "CATALOG,S7,D2,V3");
        RunUntilText (rig, "I/O ERROR", L"DOS reports an I/O error");
        Assert::IsTrue (rig.GetImage() == drive, L"the drive has no change");
    }


    //  PRODOS through the ROM has two units in the slot, both on the first
    //  drive: /HARD1 and /HARD2 with the first drive's sizes, even with a
    //  drive of another size on the second port, which isn't accessed.
    TEST_METHOD (ProDos_BothUnitsAreOnTheFirstDrive)
    {
        std::vector<Byte>  drive  = MakeDrive();
        std::vector<Byte>  drive2 = MakeDrive (10);
        std::vector<Byte>  floppy = GuestProgramRig::MakeProDosDisk();
        Rig                rig (drive, drive2);
        UnitLog            log;



        Assert::AreNotEqual (FindPartition (drive, "HARD1").blockCount, FindPartition (drive2, "HARD1").blockCount, L"the drives' ProDOS volumes differ in size");

        GuestProgramRig::WriteProDosBasic (floppy, "STARTUP", std::format ("10 {}\n", GuestProgramRig::kSign));
        rig.machine->GetRefs().siderCards[0]->SetBlockDeviceEventSink (&log);
        GuestSession::Mount (*rig.machine, floppy);
        RunToMenu (rig);
        AssertSucceeded (KeystrokeInjector::InjectKey (*rig.machine, '6'));
        GuestProgramRig::RunUntilSigned (*rig.machine, L"ProDOS starts from the floppy and runs STARTUP");

        for (int unit = 1; unit <= 2; unit++)
        {
            std::string  volume = std::format ("HARD{}", unit);
            std::string  blocks = std::format ("TOTAL BLOCKS:{:5}", FindPartition (drive, volume).blockCount);

            Type (rig, "HOME");
            Type (rig, std::format ("CATALOG,S7,D{}", unit));
            RunUntilText (rig, "/" + volume, L"the unit is online");
            RunUntilText (rig, blocks,       L"the unit has the size of the first drive's volume");
        }

        rig.machine->GetRefs().siderCards[0]->SetBlockDeviceEventSink (nullptr);
        Assert::IsTrue (log.m_units == std::set<Byte> { 0 }, L"every command is for the first drive");
        Assert::IsTrue (rig.GetImage2() == drive2, L"the second drive has no change");
    }
};
