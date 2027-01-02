#include "Pch.h"

#include "Apple3Guest.h"

#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileDrive.h"
#include "Devices/Disk/FilePath.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3ProFileCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3UtilitiesTests
//
//  The Apple /// System Utilities run headless on copies of the disks in
//  memory. They format a floppy, and format a ProFile and copy a file to and
//  from it with Apple's .PROFILE 1.30. The System Configuration Program then
//  makes a SOS.DRIVER with four Disk /// drives and the universal .PROFILE
//  2.00, and the Utilities booted from it copy a file to .D4 and use all of
//  a 10 MB ProFile.
//
//  The Utilities take about 40 seconds of emulated time to boot, so they
//  boot once from each of the two disks and each test loads the state of the
//  main menu.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3UtilitiesTests)
{
public:

    using Guest = Apple3Guest;

    static constexpr int           kTracks          = 35;
    static constexpr size_t        kTrackBits       = 51200;
    static constexpr int           kSecondsPerStep  = 20;
    static constexpr int           kSecondsToFormat = 60;
    static constexpr int           kSecondsToCopy   = 60;
    static constexpr int           kDestinationRow  = 20;
    static constexpr int           kProFileSlot     = 4;
    static constexpr uint32_t      kProFile5Blocks  = 9728;
    static constexpr uint32_t      kProFile10Blocks = 19456;
    static constexpr size_t        kBlockBytes      = 512;
    static constexpr Byte          kTextType        = 0x04;
    static constexpr const char *  kpszUtilities    = "Disks/Apple/apple3-system-utilities.dsk";
    static constexpr const char *  kpszDrivers      = "Disks/ThirdParty/apple3-wap-drivers.dsk";
    static constexpr const char *  kpszProFileImage = "profile.po";
    static constexpr const char *  kpszSample       = "SAMPLE";
    static constexpr const char *  kpszReturned     = "RETURNED";
    static constexpr const char *  kpszMainMenu     = "Q - Quit";
    static constexpr const char *  kpszScpMenu      = "Q - Quit to Main Menu";


    //  Three external drives, and a ProFile of the given kind in slot 4.
    static void Configure (MachineConfig & config, const char * proFileDevice)
    {
        config.externalDrives = 3;

        for (SlotConfig & slot : config.slots)
        {
            if (slot.slot == kProFileSlot)
            {
                Assert::AreEqual ((size_t) 1, slot.ports.size(), L"the ProFile card has one drive");
                slot.ports[0].device = proFileDevice;
            }
        }
    }


    static void ConfigureWith5Mb  (MachineConfig & config) { Configure (config, kpszProFile5Device); }
    static void ConfigureWith10Mb (MachineConfig & config) { Configure (config, kpszProFile10Device); }


    //  The System Utilities disk at its main menu.
    static const Guest::Boot & GetStockBoot()
    {
        static const Guest::Boot  boot = Guest::MakeBoot (ConfigureWith5Mb, GuestSession::RequireRepoImage (kpszUtilities), kpszMainMenu);



        return boot;
    }


    //  The disk the System Configuration Program makes, at its main menu. The
    //  universal driver reads the ProFile's size while SOS boots, so the
    //  machine has a 10 MB drive from power on.
    static const Guest::Boot & GetConfiguredBoot()
    {
        static const Guest::Boot  boot = Guest::MakeBoot (ConfigureWith10Mb, ConfigureDrivers(), kpszMainMenu);



        return boot;
    }


    //  A machine at the main menu of one of the two disks.
    struct UtilitiesMachine
    {
        FakeDiskFileIo  io;
        TestMachine     machine;

        explicit UtilitiesMachine (const Guest::Boot & boot, const Guest::Configure & configure) :
            machine ("Apple3", TestMachine::Video::Timed, configure)
        {
            Guest::LoadBoot (machine, boot);
        }

        ProFileDrive             & GetProFile()            { return machine.GetApple3()->GetProFileCard (kProFileSlot)->GetDrive(); }
        const std::vector<Byte>  & GetProFileImage() const { return io.files.at (kpszProFileImage); }

        //  Puts an image in the ProFile.
        void AttachProFile (const std::vector<Byte> & image)
        {
            std::wstring  error;
            HRESULT       hr = S_OK;



            io.files[kpszProFileImage]  = image;
            io.stamps[kpszProFileImage] = FileStamp { image.size(), 1 };

            hr = GetProFile().GetMedia().Attach (io, kpszProFileImage, GetProFile().GetCapacity(), {}, error);
            AssertSucceeded (hr, error.c_str());
        }

        void AttachBlankProFile() { AttachProFile (std::vector<Byte> ((size_t) GetProFile().GetCapacity() * kBlockBytes)); }

        //  The Device handling menu's Format command.
        void Format (const std::string & device, const std::string & volume)
        {
            Guest::Type          (machine, "D");
            Guest::RequireScreen (machine, "F - Format a volume", kSecondsPerStep);
            Guest::Type          (machine, "F");
            Guest::RequireScreen (machine, "with the new volume name :", kSecondsPerStep);
            Guest::Type          (machine, device + "\r");
            Guest::RequireScreen (machine, "/BLANK", kSecondsPerStep);
            Guest::Type          (machine, volume + "\r");
            Guest::RequireScreen (machine, "Formatting successful", kSecondsToFormat);
        }

        void LeaveFormat()
        {
            Guest::PressSpecial  (machine, AppleSpecialKey::Escape);
            Guest::RequireScreen (machine, "F - Format a volume", kSecondsPerStep);
            Guest::PressSpecial  (machine, AppleSpecialKey::Escape);
            Guest::RequireScreen (machine, kpszMainMenu, kSecondsPerStep);
        }

        //  The File handling menu's Copy command, from the main menu, up to
        //  its prompts.
        void OpenCopy()
        {
            Guest::Type          (machine, "F");
            Guest::RequireScreen (machine, "C - Copy files", kSecondsPerStep);
            Guest::Type          (machine, "C");
            Guest::RequireScreen (machine, "To the files:", kSecondsPerStep);
        }

        //  Copies a file, and waits for the volume and file it was copied to
        //  and for the prompt that follows.
        void Copy (const std::string & from, const std::string & to, const std::string & copied)
        {
            Guest::Type             (machine, from + "\r");
            Guest::RequireRowIsUsed (machine, kDestinationRow, kSecondsPerStep);
            Guest::Type             (machine, to + "\r");
            Guest::RequireScreen (machine, "---> " + copied, kSecondsToCopy);
            Guest::RequireScreen (machine, "RETURN to accept", kSecondsPerStep);
        }
    };


    struct StockMachine      : UtilitiesMachine { StockMachine()      : UtilitiesMachine (GetStockBoot(),      ConfigureWith5Mb)  {} };
    struct ConfiguredMachine : UtilitiesMachine { ConfiguredMachine() : UtilitiesMachine (GetConfiguredBoot(), ConfigureWith10Mb) {} };


    //  Opens the System Configuration Program's Read a Driver File and reads
    //  one, up to the listing's last line.
    static void ReadDriverFile (TestMachine & machine, const std::string & path, const std::string & lastDriver)
    {
        Guest::Type          (machine, "R");
        Guest::RequireScreen (machine, "Enter Pathname of Driver File", kSecondsPerStep);
        Guest::Type          (machine, path + "\r");
        Guest::RequireScreen (machine, lastDriver, kSecondsPerStep);
        ReturnToScpMenu      (machine);
    }


    static void ReturnToScpMenu (TestMachine & machine)
    {
        Guest::PressSpecial  (machine, AppleSpecialKey::Escape);
        Guest::RequireScreen (machine, kpszScpMenu, kSecondsPerStep);
    }


    //  A copy of the System Utilities disk with a new SOS.DRIVER. The System
    //  Configuration Program deletes .PROFILE 1.30, adds the universal
    //  .PROFILE from a disk of drivers in .D2, sets four Disk /// drives, and
    //  writes the driver file back.
    static std::vector<Byte> ConfigureDrivers()
    {
        StockMachine   rig;
        TestMachine  & machine = rig.machine;



        Guest::MountBytes (machine, Guest::kDrive2, "drivers.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (kpszDrivers));

        Guest::Type          (machine, "S");
        Guest::RequireScreen (machine, kpszScpMenu, kSecondsPerStep);

        ReadDriverFile (machine, ".D1/SOS.DRIVER", "7 .RAM");

        Guest::Type          (machine, "D");
        Guest::RequireScreen (machine, "Select Driver to be deleted : 1", kSecondsPerStep);
        Guest::Type          (machine, "1\r");
        Guest::RequireScreen (machine, "Delete .PROFILE Driver?", kSecondsPerStep);
        Guest::Type          (machine, "Y");
        Guest::RequireScreen (machine, "6 .RAM", kSecondsPerStep);
        ReturnToScpMenu      (machine);

        ReadDriverFile (machine, ".D2/PROFILE10MEG", "7 .PROFILE");

        Guest::Type          (machine, "C");
        Guest::RequireScreen (machine, "6 - Change All System Parameters", kSecondsPerStep);
        Assert::IsTrue       (Guest::GetScreenText (machine).find ("Number of Disk III Drives......  4") == std::string::npos, L"the drivers are not configured for four Disk /// drives");
        Guest::Type          (machine, "\r");
        Guest::RequireScreen (machine, "Enter Number of Disk III Drives :", kSecondsPerStep);
        Guest::Type          (machine, "4\r");
        Guest::RequireScreen (machine, "Number of Disk III Drives......  4", kSecondsPerStep);
        Guest::PressSpecial  (machine, AppleSpecialKey::Escape);
        Guest::RequireScreen (machine, "6 - Change All System Parameters", kSecondsPerStep);
        ReturnToScpMenu      (machine);

        Guest::Type          (machine, "G");
        Guest::RequireScreen (machine, "Enter Driver file name :", kSecondsPerStep);
        Guest::Type          (machine, ".D1/SOS.DRIVER\r");
        Guest::RequireScreen (machine, "already exists", kSecondsPerStep);
        Guest::Type          (machine, "Y");
        Guest::RequireScreen (machine, "System generated and saved as: .D1/SOS.DRIVER");

        return Guest::GetDiskBytes (machine, Guest::kDrive1);
    }


    //  The file the tests copy: enough blocks for an index block, with bytes
    //  that differ from their neighbors, so a transfer that loses or repeats
    //  one is noticed.
    static FilePayload MakeSample()
    {
        constexpr size_t    kSampleBytes = 3000;
        constexpr uint32_t  kMultiplier  = 1664525;
        constexpr uint32_t  kIncrement   = 1013904223;
        constexpr int       kHighByte    = 24;
        FilePayload         sample;
        uint32_t            state        = 1;



        for (size_t i = 0; i < kSampleBytes; i++)
        {
            state = state * kMultiplier + kIncrement;
            sample.bytes.push_back ((Byte) (state >> kHighByte));
        }

        sample.type       = kTextType;
        sample.auxType    = 0;
        sample.hasAuxType = true;

        return sample;
    }


    static void MountSample (TestMachine & machine)
    {
        std::vector<Byte>  disk;
        HRESULT            hr = ProDosVolume (Guest::MakeBlankVolume ("FLOPPY")).Write (FilePath::Parse (kpszSample), MakeSample(), disk);



        AssertSucceeded (hr, L"the sample is on the floppy");
        Guest::MountBytes (machine, Guest::kDrive2, "sample.dsk", DiskFormat::Dsk, disk);
    }


    //  The file on the volume has the sample's bytes and type.
    static void CheckSample (const std::vector<Byte> & volume, const std::string & name)
    {
        FilePayload   expected = MakeSample();
        FilePayload   actual;
        std::wstring  where    = TextEncoding::Utf8ToWide (name);
        HRESULT       hr       = ProDosVolume (volume).Read (FilePath::Parse (name), actual);



        AssertSucceeded  (hr, where.c_str());
        Assert::IsTrue   (expected.bytes == actual.bytes, where.c_str());
        Assert::AreEqual (expected.type, actual.type,     where.c_str());
    }


    //  The volume's name and size, and that it has no files.
    static void CheckFormatted (const std::vector<Byte> & volume, const std::string & name, uint32_t blocks)
    {
        VolumeListing  listing;
        HRESULT        hr = ProDosVolume (volume).Enumerate (listing);



        AssertSucceeded  (hr, L"the formatted volume is read");
        Assert::AreEqual (name, listing.volumeName);
        Assert::AreEqual (blocks, listing.totalUnits);
        Assert::IsTrue   (listing.entries.empty(), L"the formatted volume is empty");
    }


    //  Copies the sample to the ProFile and back through the driver, and
    //  compares each copy with it.
    static void CopyToProFileAndBack (UtilitiesMachine & rig)
    {
        MountSample  (rig.machine);
        rig.OpenCopy();
        rig.Copy     (".D2/SAMPLE",      ".PROFILE/SAMPLE", "/HD/SAMPLE");
        CheckSample  (rig.GetProFileImage(), kpszSample);

        rig.Copy     (".PROFILE/SAMPLE", ".D2/RETURNED",    "/FLOPPY/RETURNED");
        CheckSample  (Guest::GetDiskBytes (rig.machine, Guest::kDrive2), kpszReturned);
    }


    //  A disk with no recorded data and tracks of 51,200 bits, which is one
    //  turn of a drive at 300 rpm.
    static void MountUnformatted (TestMachine & machine, int drive)
    {
        DiskImage  * image = nullptr;



        Guest::MountBytes (machine, drive, "unformatted.dsk", DiskFormat::Dsk, std::vector<Byte> (Guest::kDiskBytes));

        image = machine.GetDiskStore().GetImage (Guest::kDiskSlot, drive);

        for (int track = 0; track < kTracks; track++)
        {
            image->ResizeTrack (track, kTrackBits);

            std::vector<Byte>  & trackBits = image->GetTrackBitsForWrite (track);



            std::fill (trackBits.begin(), trackBits.end(), (Byte) 0);
            image->SetTrackBitCount (track, kTrackBits);
        }
    }


    //  The Utilities format a disk whose tracks are a drive's 51,200 bits,
    //  and the volume has the name that was typed.
    TEST_METHOD (Utilities_FormatADisk)
    {
        constexpr uint32_t  kFloppyBlocks = 280;
        StockMachine        rig;



        MountUnformatted (rig.machine, Guest::kDrive2);
        rig.Format       (".D2", "FMT1");
        CheckFormatted   (Guest::GetDiskBytes (rig.machine, Guest::kDrive2), "FMT1", kFloppyBlocks);
    }


    //  .PROFILE 1.30, on the System Utilities disk, has a fixed size in its
    //  device information block and doesn't read the drive's.
    TEST_METHOD (Utilities_FormatAndCopyFilesOnA5MbProFile)
    {
        StockMachine  rig;



        rig.AttachBlankProFile();
        rig.Format             (".PROFILE", "HD");
        CheckFormatted         (rig.GetProFileImage(), "HD", kProFile5Blocks);

        rig.LeaveFormat();
        CopyToProFileAndBack   (rig);
    }


    //  .PROFILE 1.30 uses the first half of a 10 MB drive.
    TEST_METHOD (Utilities_FormatA10MbProFileAt5Mb)
    {
        StockMachine  rig;



        rig.machine.GetApple3()->GetProFileCard (kProFileSlot)->SetDrive (std::make_unique<ProFileDrive> (kProFileSlot, kProFile10Blocks));

        rig.AttachBlankProFile();
        rig.Format             (".PROFILE", "HD");
        CheckFormatted         (rig.GetProFileImage(), "HD", kProFile5Blocks);
    }


    //  SOS booted from the driver file the System Configuration Program wrote
    //  for four Disk /// drives finds the volume in .D4 and writes a file to it.
    TEST_METHOD (Scp_FourDriveDriver_D4IsWritable)
    {
        ConfiguredMachine  rig;



        MountSample       (rig.machine);
        Guest::MountBytes (rig.machine, Guest::kDrive4, "four.dsk", DiskFormat::Dsk, Guest::MakeBlankVolume ("FOUR"));

        rig.OpenCopy();
        rig.Copy     (".D2/SAMPLE", ".D4/SAMPLE", "/FOUR/SAMPLE");
        CheckSample  (Guest::GetDiskBytes (rig.machine, Guest::kDrive4), kpszSample);
    }


    //  A copy of a 10 MB volume with a file large enough to use every block a
    //  5 MB drive has.
    static std::vector<Byte> FillFirstHalf (const std::vector<Byte> & volume)
    {
        constexpr Byte     kFill = 0x5A;
        std::vector<Byte>  filled;
        FilePayload        payload;
        HRESULT            hr    = S_OK;



        payload.bytes.assign ((size_t) kProFile5Blocks * kBlockBytes, kFill);
        payload.type = kTextType;

        hr = ProDosVolume (volume).Write (FilePath::Parse ("FILL"), payload, filled);
        AssertSucceeded (hr, L"the large file is written");

        return filled;
    }


    //  Every block of every file but FILL is past the end of a 5 MB drive, and
    //  the volume bitmap matches the files.
    static void CheckFilesArePast5Mb (const std::vector<Byte> & volume)
    {
        VolumeListing          listing;
        VolumeIntegrityReport  report;
        size_t                 checked = 0;



        AssertSucceeded (ProDosVolume (volume).Enumerate (listing));
        AssertSucceeded (ProDosVolume (volume).BuildIntegrityReport (report));
        Assert::IsTrue  (report.IsClean(), L"the volume bitmap matches the files");

        for (size_t i = 0; i < listing.entries.size(); i++)
        {
            if (listing.entries[i].name == "FILL")
            {
                continue;
            }

            for (uint32_t block : report.GetClaimsOf ((uint16_t) i))
            {
                Assert::IsTrue (block >= kProFile5Blocks, std::format (L"block {} is past a 5 MB drive's", block).c_str());
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"the volume has copied files");
    }


    //  The universal driver reads the drive's size and formats all of a 10 MB
    //  drive. With the first half of the volume in use, SOS writes a file to
    //  the second half and reads it back.
    TEST_METHOD (Utilities_UniversalDriverUsesAllOfA10MbProFile)
    {
        std::vector<Byte>  formatted;

        {
            ConfiguredMachine  rig;



            Assert::AreEqual       (kProFile10Blocks, rig.GetProFile().GetCapacity());
            rig.AttachBlankProFile();
            rig.Format             (".PROFILE", "HD");

            formatted = rig.GetProFileImage();
            CheckFormatted         (formatted, "HD", kProFile10Blocks);
        }

        ConfiguredMachine  rig;



        rig.AttachProFile    (FillFirstHalf (formatted));
        CopyToProFileAndBack (rig);
        CheckFilesArePast5Mb (rig.GetProFileImage());
    }
};
