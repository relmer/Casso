#include "Pch.h"

#include "GuestSession.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Dos33Volume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CatalogReproductionTest
//
//  End-to-end gate for the GUI's "DOS 3.3 boots to ] but CATALOG returns
//  I/O ERROR" failure: mounts the real DOS 3.3 master .dsk, runs the
//  slot-6 boot ROM through DOS init to the ] prompt, types CATALOG, and
//  verifies the directory listing was actually printed.
//
//  This used to fail because of two bugs in the Disk II controller:
//    1. Motor-off was applied immediately rather than after a ~1 second
//       spindown, so DOS RWTS lost rotational sync between commands.
//    2. The phase-stepper's "highest set bit" model didn't match the
//       real Disk II's adjacent-magnet pull, so multi-track seeks
//       drifted off target. CATALOG seeks 17 tracks from the boot
//       position to the VTOC; that drift caused address-field reads
//       to land on the wrong sector and RWTS gave up with I/O ERROR.
//
//  The tests that type commands use one guest, booted from the master. Each
//  starts at the prompt with no program, a fresh master in drive 1 and drive 2
//  empty.
//
//  The images are decoded as the drive reads them before a machine starts, so
//  a disk that can't boot fails in milliseconds.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CatalogReproductionTest)
{
public:

    static constexpr int           kSlot6      = 6;
    static constexpr int           kDrive1     = 0;
    static constexpr int           kDrive2     = 1;
    static constexpr const char *  kMasterPath = "dos33-master.dsk";
    static constexpr const char *  kBlankPath  = "new-blank.woz";

    //  The greeting the stock master runs on the way to its prompt. A disk with
    //  it in the catalog the drive reads is one that will boot.
    static constexpr const char *  kGreetingName = "HELLO";


    static void AssertTheGreetingIsReachable (const std::vector<Byte> & sectors)
    {
        VolumeListing  listing;
        Dos33Volume    volume  (sectors);
        bool           greeting = false;



        AssertSucceeded (volume.Enumerate (listing), L"the disk enumerates as a DOS 3.3 volume through the drive");

        for (const FileEntry & entry : listing.entries)
        {
            greeting = greeting || entry.name == kGreetingName;
        }

        Assert::IsTrue (greeting, L"the disk has the greeting DOS runs on the way to the prompt");
    }


    //  What the store wrote for each path, in place of the PC's files.
    static std::map<std::string, std::vector<Byte>> & GetSavedFiles()
    {
        static std::map<std::string, std::vector<Byte>>  s_saved;

        return s_saved;
    }


    //  The //e at DOS 3.3's prompt, booted from the master.
    static std::unique_ptr<TestMachine> BootMaster()
    {
        std::unique_ptr<TestMachine>  machine = std::make_unique<TestMachine> ("Apple2e");
        std::vector<Byte>             raw     = GuestSession::RequireDos33Master();



        AssertTheGreetingIsReachable (GuestSession::DecodeThroughTheDrive (raw));

        machine->GetDiskStore().SetFlushSink ([] (const std::string & path, const std::vector<Byte> & bytes)
        {
            GetSavedFiles()[path] = bytes;
            return S_OK;
        });

        machine->PowerCycle();
        MountMaster (*machine, raw);
        GuestSession::AssertTheDrivePresentsWhatWasMounted (*machine->GetDiskStore().GetImage (kSlot6, kDrive1), raw, L"the master this class boots");

        SharedBoot::Boot (*machine, L"DOS 3.3's master");

        return machine;
    }


    static void MountMaster (TestMachine & machine, const std::vector<Byte> & raw)
    {
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, kMasterPath, DiskFormat::Dsk, raw));
        Assert::IsNotNull (machine.GetDiskStore().GetImage (kSlot6, kDrive1), L"the master is in drive 1");
    }


    static SharedBoot & GetBoot()
    {
        static SharedBoot  s_boot (BootMaster);

        return s_boot;
    }


    //  The shared guest at its starting point.
    static TestMachine & TakeGuest()
    {
        TestMachine  & machine = GetBoot().Take();



        machine.GetDiskStore().Eject (kSlot6, kDrive2);
        machine.GetDiskStore().Eject (kSlot6, kDrive1);
        MountMaster (machine, GuestSession::RequireDos33Master());
        GetSavedFiles().clear();

        SharedBoot::Type (machine, "NEW");

        //  DOS uses the last drive given in a command, and a test that ran
        //  before this one can have used drive 2.
        AssertNoIoError (SharedBoot::Type (machine, "VERIFY " + std::string (kGreetingName) + ",D1"), L"drive 1 is DOS's default drive");

        return machine;
    }


    TEST_CLASS_CLEANUP (ReleaseTheGuest)
    {
        GetBoot().Release();
    }


    static void AssertNoIoError (const std::vector<std::string> & rows, const wchar_t * what)
    {
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "I/O ERROR"), what);
    }


    //  Loads TEST in place of the program in memory and lists it on a clear
    //  screen, so the text comes from the disk and not from the typed line.
    static std::vector<std::string> LoadAndList (TestMachine & machine, const std::string & drive)
    {
        SharedBoot::Type (machine, "NEW");
        AssertNoIoError (SharedBoot::Type (machine, "LOAD TEST" + drive), L"LOAD reads the disk");
        SharedBoot::Type (machine, "HOME");

        return SharedBoot::Type (machine, "LIST");
    }


    static void MountBlank (TestMachine & machine, const std::vector<Byte> & woz)
    {
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive2, kBlankPath, DiskFormat::Woz, woz));
        Assert::IsNotNull (machine.GetDiskStore().GetImage (kSlot6, kDrive2), L"the blank is in drive 2");
    }


    //  The blank the create dialog makes with its defaults.
    static std::vector<Byte> BuildBlank()
    {
        BlankDiskSpec      spec;
        std::vector<Byte>  woz;



        AssertSucceeded (BlankDiskBuilder::Build (spec, BootPayload{}, woz), L"the default blank WOZ builds");

        return woz;
    }


    TEST_METHOD (DOS33_CATALOG_DoesNotErrorOnMasterDisk)
    {
        TestMachine               & machine = TakeGuest();
        std::vector<std::string>    rows    = SharedBoot::Type (machine, "CATALOG,D1");



        AssertNoIoError (rows, L"CATALOG must not return I/O ERROR.");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "DISK VOLUME"), L"CATALOG must print a DISK VOLUME header.");

        GetBoot().Return();
    }


    //  The .dsk write path (GH #89): a program saved to the master, loaded
    //  back and listed. The drive is in each command, since DOS otherwise uses
    //  the last one a command had, which can be the empty drive 2.
    TEST_METHOD (DOS33_SAVE_RoundTripsToDsk)
    {
        TestMachine               & machine = TakeGuest();
        std::vector<std::string>    rows;



        SharedBoot::Type (machine, "10 REM TEST PROGRAM");
        AssertNoIoError  (SharedBoot::Type (machine, "SAVE TEST,D1"), L"SAVE to a .dsk must not return I/O ERROR (GH #89).");

        //  LIST adds spaces to the line: "10  REM  TEST PROGRAM".
        rows = LoadAndList (machine, ",D1");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "TEST PROGRAM"), L"LOAD+LIST must recover the saved program text (write round-trip).");

        GetBoot().Return();
    }


    //  A blank WOZ Casso made is usable with no INIT: DOS saves a program to it
    //  in drive 2 and loads it back. The disk is then ejected, which writes the
    //  file, and the file inserted, and the program loads from it too.
    TEST_METHOD (DOS33_SAVE_ToBuiltBlankWoz_SurvivesRemount)
    {
        TestMachine               & machine = TakeGuest();
        std::vector<std::string>    rows;
        std::vector<Byte>           flushed;



        MountBlank (machine, BuildBlank());

        SharedBoot::Type (machine, "10 REM BLANK DISK TEST");
        AssertNoIoError  (SharedBoot::Type (machine, "SAVE TEST,D2"), L"SAVE on a built blank WOZ must not return I/O ERROR.");

        rows = LoadAndList (machine, ",D2");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "BLANK DISK TEST"), L"LOAD+LIST from drive 2 must recover the program saved to the blank.");

        machine.GetDiskStore().Eject (kSlot6, kDrive2);
        flushed = GetSavedFiles()[kBlankPath];
        Assert::IsFalse (flushed.empty(), L"Eject must flush the written blank through the sink.");

        MountBlank (machine, flushed);

        rows = LoadAndList (machine, ",D2");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "BLANK DISK TEST"), L"The saved program must survive serialize + fresh remount.");

        GetBoot().Return();
    }


    //  With the image's write-protect flag set, SAVE fails with WRITE
    //  PROTECTED. With it clear, the same SAVE succeeds.
    TEST_METHOD (DOS33_SAVE_RespectsImageWriteProtect)
    {
        TestMachine               & machine = TakeGuest();
        std::vector<std::string>    rows;



        MountBlank (machine, BuildBlank());
        machine.GetDiskStore().GetImage (kSlot6, kDrive2)->SetImageWriteProtected (true);

        SharedBoot::Type (machine, "10 REM WP TEST");
        rows = SharedBoot::Type (machine, "SAVE TEST,D2");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "WRITE PROTECTED"), L"a SAVE to a protected image must fail with WRITE PROTECTED");

        machine.GetDiskStore().GetImage (kSlot6, kDrive2)->SetImageWriteProtected (false);

        SharedBoot::Type (machine, "HOME");
        rows = SharedBoot::Type (machine, "SAVE TEST,D2");
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "WRITE PROTECTED"), L"clearing the flag must let the SAVE through");
        AssertNoIoError  (rows, L"clearing the flag must let the SAVE through");

        GetBoot().Return();
    }


    //  A bootable DOS 3.3 WOZ built from the System Master boots to the prompt
    //  with its HELLO greeting found and run.
    TEST_METHOD (BootableDos33Woz_BootsToCleanPrompt)
    {
        TestMachine                 machine ("Apple2e");
        DiskImage                 * image    = nullptr;
        BlankDiskSpec               spec;
        BootPayload                 payload;
        SectorDecodeReport          report;
        std::vector<Byte>           woz;
        std::vector<std::string>    rows;



        payload.dosMasterSectors = GuestSession::RequireDos33Master();
        spec.bootable            = true;
        AssertSucceeded (BlankDiskBuilder::Build (spec, payload, woz), L"bootable DOS 3.3 WOZ must build");

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "bootable-blank.woz", DiskFormat::Woz, woz));

        image = machine.GetDiskStore().GetImage (kSlot6, kDrive1);
        Assert::IsNotNull (image, L"the built disk is in drive 1");
        GuestSession::AssertTheDriveCanReadTheBootSector (*image, L"the disk this gate built");
        AssertTheGreetingIsReachable (GuestSession::DecodeThroughTheDrive (*image, report));

        rows = SharedBoot::Boot (machine, L"the built DOS 3.3 disk");
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "FILE NOT FOUND"), L"the HELLO greeting must be found and run");
        AssertNoIoError (rows, L"the boot must be error-free");
    }


    //  A bootable ProDOS WOZ built from the Users Disk boots through PRODOS
    //  into BASIC.SYSTEM's prompt.
    TEST_METHOD (BootableProDosWoz_BootsToBasicPrompt)
    {
        TestMachine                 machine ("Apple2e");
        DiskImage                 * image    = nullptr;
        BlankDiskSpec               spec;
        BootPayload                 payload;
        std::vector<Byte>           woz;
        std::vector<std::string>    rows;



        payload.proDosUsersDisk = GuestSession::RequireProDosUsersDisk();
        spec.contents           = BlankDiskContents::ProDos;
        spec.bootable           = true;
        AssertSucceeded (BlankDiskBuilder::Build (spec, payload, woz), L"bootable ProDOS WOZ must build");

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot6, kDrive1, "bootable-prodos.woz", DiskFormat::Woz, woz));

        image = machine.GetDiskStore().GetImage (kSlot6, kDrive1);
        Assert::IsNotNull (image, L"the built disk is in drive 1");
        GuestSession::AssertTheDriveCanReadTheBootSector (*image, L"the ProDOS disk this gate built");

        rows = SharedBoot::Boot (machine, L"the built ProDOS disk");
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "UNABLE") || GuestSession::AnyRowContains (rows, "ERROR"), L"the ProDOS boot must be error-free");
    }
};
