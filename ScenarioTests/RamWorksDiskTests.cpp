#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "../UnitTest/EmuTests/GuestProgramRig.h"
#include "GuestWait.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksDiskTests
//
//  RAMDRIVE and MEGDRIVE from Applied Engineering's CP/AM disks, on a //e with
//  a SoftCard and a RamWorks. Each finds the banks of the card and makes a disk
//  drive from them. The CP/AM 4.0B image with RAMDRIVE is from the owner's
//  collection, which isn't in the repository because the software isn't ours
//  to distribute. A missing image is a failure. The tests read the image and
//  never write it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RamWorksDiskTests)
{
public:

    //  The program's documentation has sizes up to 1024K, and that is what it
    //  reports on a larger card.
    TEST_METHOD (RamDrive_ReportsTheSizeOfTheCard)
    {
        std::vector<Byte>  disk = RequireDisk();



        for (int memoryKB : RamWorksCard::GetMemorySizes())
        {
            TestMachine  machine ("Apple2e", TestMachine::Video::Timed, [memoryKB] (MachineConfig & config) { WithRamWorks (config, memoryKB); });



            Boot (machine, disk);
            GuestProgramRig::Type (machine, "RAMDRIVE\r");
            GuestWait::RunUntilText (machine, std::format ("RAMDRIVE is emulating C: with {}K available", std::min (memoryKB, kRamDriveLimitKB)), kCommandCycles, std::format (L"RAMDRIVE finds the {} KB card", memoryKB));
        }
    }


    //  A later program, on the stock CP/AM 5.1 disk. It makes a drive from
    //  every bank of the largest card, and reports the space for files.
    TEST_METHOD (MegDrive_FindsAllOfTheLargerCards)
    {
        constexpr std::pair<int, int>  kStorageKB[] = { { 1024, 1010 }, { 1536, 1520 }, { 3072, 3040 } };
        std::vector<Byte>              disk         = GuestSession::RequireFetchedDisk ("cpam-5.1.dsk");



        for (const auto & [memoryKB, storageKB] : kStorageKB)
        {
            TestMachine  machine ("Apple2e", TestMachine::Video::Timed, [memoryKB] (MachineConfig & config) { WithRamWorks (config, memoryKB); });



            Boot (machine, disk);
            GuestProgramRig::Type (machine, "MEGDRIVE\r");
            GuestWait::RunUntilText (machine, std::format ("Available storage space is {}k", storageKB), kCommandCycles, std::format (L"MEGDRIVE finds the {} KB card", memoryKB));
        }
    }


    //  The files on the disk are larger than one 64 KB bank, so the copies are
    //  in several banks of the card.
    TEST_METHOD (RamDrive_CopiesADiskToTheCardAndBack)
    {
        std::vector<Byte>  disk     = RequireDisk();
        TestMachine        machine  ("Apple2e", TestMachine::Video::Timed, [] (MachineConfig & config) { WithRamWorks (config, kCopyMemoryKB); });
        CpmVolume          original (disk);
        VolumeListing      listing;
        std::vector<Byte>  blank;
        std::vector<Byte>  copied;
        size_t             compared = 0;



        CpmVolume::WriteBlank (blank);

        Boot (machine, disk);
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, kDrive2, "copy.dsk", DiskFormat::Dsk, blank));

        GuestProgramRig::Type (machine, "RAMDRIVE\r");
        GuestWait::RunUntilText (machine, "available", kCommandCycles, L"RAMDRIVE makes the drive");

        RunCommand (machine, "PIP C:=A:*.*");
        RunCommand (machine, "PIP B:=C:*.*");

        AssertSucceeded (machine.GetDiskStore().GetImage (kDiskSlot, kDrive2)->Serialize (copied));
        AssertSucceeded (original.Enumerate (listing));

        for (const FileEntry & entry : listing.entries)
        {
            CpmVolume    copy     (copied);
            FilePayload  expected;
            FilePayload  actual;
            FilePath     path     = FilePath::Parse (entry.name);



            //  PIP copies the files of user 0. The disk's system file is in
            //  another user area.
            if (entry.name.find (':') != std::string::npos)
            {
                continue;
            }

            AssertSucceeded (original.Read (path, expected), TextEncoding::NarrowToWide (entry.name).c_str());
            AssertSucceeded (copy.Read     (path, actual),   TextEncoding::NarrowToWide (entry.name).c_str());
            Assert::IsTrue  (actual.bytes == expected.bytes, TextEncoding::NarrowToWide (entry.name).c_str());
            compared += actual.bytes.size();
        }

        Assert::IsTrue (compared > kBankBytes, L"the copies are in more than one bank");
    }

private:

    static constexpr uint64_t  kCyclesPerSecond = 1'020'484;
    static constexpr uint64_t  kBootCycles      = 60 * kCyclesPerSecond;
    static constexpr uint64_t  kCommandCycles   = 120 * kCyclesPerSecond;
    static constexpr uint64_t  kCopyCycles      = 600 * kCyclesPerSecond;
    static constexpr size_t    kBankBytes       = 0x10000;
    static constexpr int       kCopyMemoryKB    = 512;
    static constexpr int       kRamDriveLimitKB = 1024;
    static constexpr int       kDiskSlot        = 6;
    static constexpr int       kDrive2          = 1;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RequireDisk
    //
    ////////////////////////////////////////////////////////////////////////////////

    static std::vector<Byte> RequireDisk()
    {
        constexpr const char   * kName              = "CP-AM 4.0B 44K System.dsk";
        char                     profile[MAX_PATH]  = {};
        DWORD                    length             = GetEnvironmentVariableA ("USERPROFILE", profile, MAX_PATH);
        std::filesystem::path    path               = std::filesystem::path (std::string (profile, length)) / "Downloads" / "Casso Full Send" / kName;
        std::ifstream            file (path, std::ios::binary);
        std::vector<Byte>        bytes;



        Assert::IsTrue (file.is_open(), (path.wstring() + L" is missing. This test needs the owner's copy of the disk.").c_str());

        bytes.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
        Assert::AreEqual (GuestSession::kImageBytes, bytes.size(), L"the image is a whole 5.25-inch disk");

        return bytes;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  WithRamWorks
    //
    //  The //e's Disk II controller, a SoftCard in slot 4, and a RamWorks in
    //  the auxiliary slot.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void WithRamWorks (MachineConfig & config, int memoryKB)
    {
        SlotConfig  card;



        card.slot   = 4;
        card.device = kpszSoftCardDevice;

        std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.device != kpszDiskIiDevice; });
        config.slots.push_back (std::move (card));

        config.auxCard     = kpszRamWorksDevice;
        config.auxMemoryKB = memoryKB;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Boot
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void Boot (TestMachine & machine, const std::vector<Byte> & disk)
    {
        GuestSession::Mount (machine, disk);
        GuestWait::RunUntilText (machine, "A>", kBootCycles, L"CP/AM boots");
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RunCommand
    //
    //  Runs one command from A>, and returns at the next prompt. The last cell
    //  of the prompt's row is the cursor.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void RunCommand (TestMachine & machine, const std::string & command)
    {
        GuestProgramRig::Type (machine, command + "\r");

        GuestWait::RunUntil (machine, [&machine] ()
        {
            std::vector<std::string>  rows = GuestProgramRig::GetRows (machine);



            return !rows.empty() && rows.back().starts_with ("A>") && rows.back().size() <= 3;
        }, kCopyCycles, TextEncoding::NarrowToWide (command) + L" ends");
    }
};
