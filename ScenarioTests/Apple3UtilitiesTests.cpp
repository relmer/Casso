#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileDrive.h"
#include "Devices/Disk/FilePath.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3ProFileCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3TextCells.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3UtilitiesTests
//
//  The Apple /// System Utilities and Confidence Program run headless, on
//  copies of the disks in memory: the System Configuration Program makes a
//  SOS.DRIVER with four Disk /// drives, SOS boots with it and uses .D4, the
//  Utilities format a disk, and the Confidence Program makes its external
//  drive test diskette from that disk and runs its seek, read, write and
//  align tests on it. The Utilities also format a ProFile and copy files to
//  and from it, with Apple's .PROFILE 1.30 and with the universal .PROFILE
//  2.00, which the System Configuration Program installs from a disk of
//  drivers.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3UtilitiesTests)
{
public:

    static constexpr uint64_t      kTicksPerSecond      = 2040968;
    static constexpr int           kSecondsToMenu       = 60;
    static constexpr int           kSecondsToFormat     = 120;
    static constexpr int           kDiskSlot            = 6;
    static constexpr int           kDrive1              = 0;
    static constexpr int           kDrive2              = 1;
    static constexpr int           kDrive3              = 2;
    static constexpr int           kDrive4              = 3;
    static constexpr size_t        kDiskBytes           = 143360;
    static constexpr int           kTracks              = 35;
    static constexpr size_t        kTrackBits           = 51200;
    static constexpr int           kSecondsPerStep      = 8;
    static constexpr int           kSecondsToSettle     = 3;
    static constexpr int           kSecondsForDiskTests = 70;
    static constexpr int           kSecondsToCopy       = 120;
    static constexpr int           kProFileSlot         = 4;
    static constexpr uint32_t      kProFile5Blocks      = 9728;
    static constexpr uint32_t      kProFile10Blocks     = 19456;
    static constexpr size_t        kBlockBytes          = 512;
    static constexpr const char *  kpszUtilities        = "Disks/Apple/apple3-system-utilities.dsk";
    static constexpr const char *  kpszBusinessBasic    = "Disks/Apple/apple3-business-basic.dsk";
    static constexpr const char *  kpszConfidence       = "Disks/Apple/apple3-confidence-test.dsk";
    static constexpr const char *  kpszDrivers          = "Disks/ThirdParty/apple3-wap-drivers.dsk";
    static constexpr const char *  kpszProFileImage     = "profile.po";
    static constexpr const char *  kpszLargestFile      = "SYSTEM.STARTUP";


    static std::string GetScreenText (Apple3System & system)
    {
        bool         is80    = system.GetVideo().Is80Columns();
        int          columns = is80 ? Apple3TextCells::kColumns * 2 : Apple3TextCells::kColumns;
        std::string  text;



        for (int row = 0; row < Apple3TextCells::kRows; row++)
        {
            for (int column = 0; column < columns; column++)
            {
                Word  page = (!is80 || column % 2 == 0) ? Apple3TextCells::kPage1 : Apple3TextCells::kPage2;
                Word  cell = (Word) (Apple3TextCells::GetRowAddress (row, page) + (is80 ? column / 2 : column));
                Byte  c    = (Byte) (system.GetMmu().PeekSystem (cell) & 0x7F);



                text += (c >= 0x20 && c < 0x7F) ? (char) c : ' ';
            }

            text += '\n';
        }

        return text;
    }


    static std::wstring GetScreenWide (TestMachine & machine)
    {
        std::string  text = GetScreenText (*machine.GetApple3());



        //  On one line, and with each run of spaces as one, so a failure shows the
        //  whole screen.
        text = std::regex_replace (text, std::regex (" +"), " ");
        std::replace (text.begin(), text.end(), '\n', '|');

        return TextEncoding::Utf8ToWide (text);
    }


    //  Runs a second at a time until the screen contains the text.
    static bool RunUntilScreenHas (TestMachine & machine, const std::string & text, int seconds)
    {
        bool  isFound = false;



        for (int second = 0; second < seconds && !isFound; second++)
        {
            machine.GetRunner().RunCycles (kTicksPerSecond);
            isFound = GetScreenText (*machine.GetApple3()).find (text) != std::string::npos;
        }

        return isFound;
    }


    static void RunSeconds (TestMachine & machine, int seconds)
    {
        machine.GetRunner().RunCycles (kTicksPerSecond * (uint64_t) seconds);
    }


    //  Types each character once the program has taken the one before.
    static void Type (TestMachine & machine, const std::string & text)
    {
        Apple3Keyboard  & keyboard = machine.GetApple3()->GetKeyboard();



        for (char c : text)
        {
            for (int wait = 0; wait < 100 && !keyboard.IsStrobeClear(); wait++)
            {
                machine.GetRunner().RunCycles (kTicksPerSecond / 100);
            }

            keyboard.PressKey ((Byte) c);
            machine.GetRunner().RunCycles (kTicksPerSecond / 50);
        }
    }


    static void PressSpecial (TestMachine & machine, AppleSpecialKey key)
    {
        machine.GetApple3()->GetKeyboard().PressSpecialKey (key);
        machine.GetRunner().RunCycles (kTicksPerSecond / 2);
    }


    static void MountBytes (TestMachine & machine, int drive, const std::string & name, DiskFormat format, const std::vector<Byte> & bytes)
    {
        HRESULT  hr = machine.GetDiskStore().MountFromBytes (kDiskSlot, drive, name, format, bytes);



        AssertSucceeded (hr, L"the disk mounts");
        machine.GetStorage().ConnectDiskToController (kDiskSlot, drive);
    }


    static std::vector<Byte> MakeBlankVolume (const std::string & name)
    {
        std::vector<Byte>  bytes (kDiskBytes);



        AssertSucceeded (ProDosSkeleton::Write (bytes, name), L"the blank volume is built");
        return bytes;
    }


    //  A disk with no recorded data and tracks of 51,200 bits, which is one
    //  turn of a drive at 300 rpm.
    static void MountUnformatted (TestMachine & machine, int drive)
    {
        std::vector<Byte>  bytes (kDiskBytes);
        DiskImage        * image = nullptr;



        MountBytes (machine, drive, "unformatted.dsk", DiskFormat::Dsk, bytes);

        image = machine.GetDiskStore().GetImage (kDiskSlot, drive);

        for (int track = 0; track < kTracks; track++)
        {
            image->ResizeTrack (track, kTrackBits);

            std::vector<Byte>  & trackBits = image->GetTrackBitsForWrite (track);



            std::fill (trackBits.begin(), trackBits.end(), (Byte) 0);
            image->SetTrackBitCount (track, kTrackBits);
        }
    }


    //  The disk in a drive as the 140K sector image.
    static std::vector<Byte> GetDiskBytes (TestMachine & machine, int drive)
    {
        std::vector<Byte>  bytes;



        AssertSucceeded (Denibblizer::Denibblize (*machine.GetDiskStore().GetImage (kDiskSlot, drive), DiskFormat::Dsk, bytes));
        return bytes;
    }


    //  The disk in a drive as a WOZ image, which keeps the track lengths.
    static std::vector<Byte> GetWozBytes (TestMachine & machine, int drive)
    {
        std::vector<Byte>  bytes;
        DiskImage        * image = machine.GetDiskStore().GetImage (kDiskSlot, drive);



        image->SetSourceFormat (DiskFormat::Woz);
        AssertSucceeded (image->Serialize (bytes), L"the disk serializes");
        return bytes;
    }


    //  One external drive, and the slot 4 card's ProFile of the given kind.
    static void Configure (MachineConfig & config, const char * proFileDevice)
    {
        config.externalDrives = 1;

        for (SlotConfig & slot : config.slots)
        {
            if (slot.slot == kProFileSlot)
            {
                Assert::AreEqual ((size_t) 1, slot.ports.size(), L"the ProFile card has one drive");
                slot.ports[0].device = proFileDevice;
            }
        }
    }


    //  Boots the System Utilities, or a copy with a different SOS.DRIVER, in
    //  .D1 with one external drive.
    struct UtilitiesMachine
    {
        TestMachine  machine;

        explicit UtilitiesMachine (const char              * proFileDevice = kpszProFile5Device,
                                   const std::vector<Byte> & utilities     = GuestSession::RequireRepoImage (kpszUtilities))
            : machine ("Apple3", [proFileDevice] (MachineConfig & config) { Configure (config, proFileDevice); })
        {
            MountBytes (machine, kDrive1, "utilities.dsk", DiskFormat::Dsk, utilities);

            Assert::IsTrue (RunUntilScreenHas (machine, "Apple /// Utilities", kSecondsToMenu), L"the Utilities menu is on the screen");
            RunSeconds (machine, kSecondsToSettle);
        }

        //  The Device handling menu's Format command, up to its prompts.
        void OpenFormat()
        {
            Type (machine, "D");
            RunSeconds (machine, kSecondsPerStep);
            Type (machine, "F");
            RunSeconds (machine, kSecondsPerStep);
        }

        //  The File handling menu's Copy command, from the main menu, up to
        //  its prompts.
        void OpenCopy()
        {
            Type (machine, "F");
            RunSeconds (machine, kSecondsToSettle);
            Type (machine, "C");
            RunSeconds (machine, kSecondsToSettle);
        }

        //  Copies files and waits for the prompt that follows the last one.
        void Copy (const std::string & from, const std::string & to, const std::string & lastCopied)
        {
            Type (machine, from + "\r");
            RunSeconds (machine, kSecondsToSettle);
            Type (machine, to + "\r");

            Assert::IsTrue (RunUntilScreenHas (machine, lastCopied,         kSecondsToCopy), GetScreenWide (machine).c_str());
            Assert::IsTrue (RunUntilScreenHas (machine, "RETURN to accept", kSecondsToCopy), GetScreenWide (machine).c_str());
        }
    };


    //  Formats .D2 as FMT1 with the Utilities.
    static void FormatSecondDrive (UtilitiesMachine & rig)
    {
        rig.OpenFormat();
        Type (rig.machine, "\r");
        RunSeconds (rig.machine, kSecondsPerStep);
        Type (rig.machine, "FMT1\r");
    }


    //  The System Configuration Program: reads .D2/SOS.DRIVER, sets four
    //  Disk /// drives and writes the driver back over the same file.
    static void ConfigureFourDrives (UtilitiesMachine & rig)
    {
        TestMachine  & machine = rig.machine;



        Type (machine, "S");
        Assert::IsTrue (RunUntilScreenHas (machine, "Read a Driver File", kSecondsPerStep), GetScreenWide (machine).c_str());

        Type (machine, "R");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, ".D2/SOS.DRIVER\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "GRAFIX", kSecondsToMenu), L"the driver file is read");
        RunSeconds (machine, kSecondsToSettle);
        PressSpecial (machine, AppleSpecialKey::Escape);

        Type (machine, "C");
        RunSeconds (machine, kSecondsToSettle);
        Assert::IsTrue (GetScreenText (*machine.GetApple3()).find ("Number of Disk III Drives......  3") != std::string::npos,
                        L"the stock driver is configured for three Disk /// drives");

        Type (machine, "\r");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, "4\r");
        RunSeconds (machine, kSecondsToSettle);
        PressSpecial (machine, AppleSpecialKey::Escape);
        PressSpecial (machine, AppleSpecialKey::Escape);

        Type (machine, "G");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, "\r");
        RunSeconds (machine, kSecondsPerStep);

        //  The file exists and is write protected.
        Type (machine, "Y");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, "Y");

        Assert::IsTrue (RunUntilScreenHas (machine, "System generated and saved as: .D2/SOS.DRIVER", kSecondsToMenu), GetScreenWide (machine).c_str());
    }


    //  A copy of the System Utilities disk whose SOS.DRIVER has the universal
    //  .PROFILE driver in place of .PROFILE 1.30. The System Configuration
    //  Program deletes one, reads the other from a disk of drivers in .D2, and
    //  writes the driver file back.
    static std::vector<Byte> InstallUniversalDriver()
    {
        UtilitiesMachine  rig;
        TestMachine     & machine = rig.machine;



        MountBytes (machine, kDrive2, "drivers.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (kpszDrivers));

        Type (machine, "S");
        Assert::IsTrue (RunUntilScreenHas (machine, "Read a Driver File", kSecondsPerStep), GetScreenWide (machine).c_str());

        Type (machine, "R");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, ".D1/SOS.DRIVER\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "1 .PROFILE", kSecondsToMenu), GetScreenWide (machine).c_str());
        RunSeconds (machine, kSecondsToSettle);
        PressSpecial (machine, AppleSpecialKey::Escape);
        RunSeconds (machine, kSecondsToSettle);

        Type (machine, "D");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, "1\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "Delete .PROFILE Driver?", kSecondsPerStep), GetScreenWide (machine).c_str());
        Type (machine, "Y");
        Assert::IsTrue (RunUntilScreenHas (machine, "1 .CONSOLE", kSecondsPerStep), GetScreenWide (machine).c_str());
        PressSpecial (machine, AppleSpecialKey::Escape);
        RunSeconds (machine, kSecondsToSettle);

        Type (machine, "R");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, ".D2/PROFILE10MEG\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "7 .PROFILE", kSecondsToMenu), GetScreenWide (machine).c_str());
        RunSeconds (machine, kSecondsToSettle);
        PressSpecial (machine, AppleSpecialKey::Escape);
        RunSeconds (machine, kSecondsToSettle);

        Type (machine, "G");
        RunSeconds (machine, kSecondsToSettle);
        Type (machine, ".D1/SOS.DRIVER\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "already exists", kSecondsPerStep), GetScreenWide (machine).c_str());
        Type (machine, "Y");
        Assert::IsTrue (RunUntilScreenHas (machine, "System generated and saved as: .D1/SOS.DRIVER", kSecondsToMenu), GetScreenWide (machine).c_str());

        return GetDiskBytes (machine, kDrive1);
    }


    //  The disk from InstallUniversalDriver, made once for the tests that boot
    //  it.
    static const std::vector<Byte> & GetUniversalUtilities()
    {
        static const std::vector<Byte>  utilities = InstallUniversalDriver();



        return utilities;
    }


    //  The System Configuration Program offers a fourth Disk /// drive, and
    //  SOS booted from the driver it writes lists, saves to and reads back
    //  from .D4.
    TEST_METHOD (Scp_FourDriveDriver_D4IsListedAndWritable)
    {
        std::vector<Byte>  configured;
        std::vector<Byte>  hello;
        Byte               fileType = 0;
        Word               auxType  = 0;



        {
            UtilitiesMachine  rig;



            MountBytes (rig.machine, kDrive2, "boot.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (kpszBusinessBasic));
            ConfigureFourDrives (rig);

            configured = GetDiskBytes (rig.machine, kDrive2);
        }

        TestMachine  machine ("Apple3", [] (MachineConfig & config) { config.externalDrives = 3; });



        MountBytes (machine, kDrive1, "boot.dsk",  DiskFormat::Dsk, configured);
        MountBytes (machine, kDrive2, "two.dsk",   DiskFormat::Dsk, MakeBlankVolume ("TWO"));
        MountBytes (machine, kDrive3, "three.dsk", DiskFormat::Dsk, MakeBlankVolume ("THREE"));
        MountBytes (machine, kDrive4, "four.dsk",  DiskFormat::Dsk, MakeBlankVolume ("FOUR"));

        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToMenu), L"Business BASIC boots with the new driver");

        Type (machine, "CATALOG .D4\r");
        Assert::IsTrue (RunUntilScreenHas (machine, " FOUR ", kSecondsPerStep), GetScreenWide (machine).c_str());

        Type (machine, "10 PRINT \"FOUR DRIVES\"\r");
        RunSeconds (machine, 1);
        Type (machine, "SAVE .D4/HELLO\r");
        RunSeconds (machine, kSecondsPerStep);

        AssertSucceeded (ProDosReader::ExtractFile (GetDiskBytes (machine, kDrive4), "HELLO", hello, fileType, auxType), L"HELLO is on .D4");
        Assert::IsFalse (hello.empty());
    }


    //  The Utilities format a disk whose tracks are a drive's 51,200 bits,
    //  and the volume has the name that was typed.
    TEST_METHOD (Utilities_FormatADisk)
    {
        UtilitiesMachine   rig;
        std::vector<Byte>  formatted;
        VolumeListing      listing;



        MountUnformatted (rig.machine, kDrive2);
        FormatSecondDrive (rig);

        Assert::IsTrue (RunUntilScreenHas (rig.machine, "Formatting successful", kSecondsToFormat), GetScreenWide (rig.machine).c_str());

        formatted = GetDiskBytes (rig.machine, kDrive2);
        AssertSucceeded (ProDosVolume (formatted).Enumerate (listing), L"the volume is read");

        Assert::AreEqual (std::string ("FMT1"), listing.volumeName);
        Assert::AreEqual ((uint32_t) 280, listing.totalUnits);
    }


    //  Every file of one volume is on the other, with the same type, auxiliary
    //  type and contents.
    static void CheckSameFiles (const std::vector<Byte> & expected, const std::vector<Byte> & actual)
    {
        VolumeListing  listing;



        AssertSucceeded (ProDosVolume (expected).Enumerate (listing), L"the source volume is read");
        Assert::IsFalse (listing.entries.empty(), L"the source volume has files");

        for (const FileEntry & entry : listing.entries)
        {
            std::vector<Byte>  expectedBytes;
            std::vector<Byte>  actualBytes;
            Byte               expectedType = 0;
            Byte               actualType   = 0;
            Word               expectedAux  = 0;
            Word               actualAux    = 0;
            std::wstring       name         = TextEncoding::Utf8ToWide (entry.name);



            AssertSucceeded (ProDosReader::ExtractFile (expected, entry.name, expectedBytes, expectedType, expectedAux), name.c_str());
            AssertSucceeded (ProDosReader::ExtractFile (actual,   entry.name, actualBytes,   actualType,   actualAux),   name.c_str());

            Assert::IsTrue   (expectedBytes == actualBytes, name.c_str());
            Assert::AreEqual (expectedType, actualType,     name.c_str());
            Assert::AreEqual (expectedAux,  actualAux,      name.c_str());
        }
    }


    //  Puts an image in the rig's ProFile. The drive accesses `io` until the
    //  machine is destroyed.
    static void AttachProFile (UtilitiesMachine & rig, FakeDiskFileIo & io, const std::vector<Byte> & image, uint32_t capacity)
    {
        ProFileDrive  & drive = rig.machine.GetApple3()->GetProFileCard (kProFileSlot)->GetDrive();
        std::wstring    error;



        Assert::AreEqual (capacity, drive.GetCapacity());

        io.files[kpszProFileImage]  = image;
        io.stamps[kpszProFileImage] = FileStamp { image.size(), 1 };

        AssertSucceeded (drive.GetMedia().Attach (io, kpszProFileImage, capacity, {}, error), error.c_str());
    }


    //  Formats .PROFILE as HD with the Utilities, and returns to the main menu.
    static void FormatProFile (UtilitiesMachine & rig, const FakeDiskFileIo & io, uint32_t expectedBlocks)
    {
        VolumeListing  listing;



        rig.OpenFormat();
        Type (rig.machine, ".PROFILE\r");
        RunSeconds (rig.machine, kSecondsToSettle);
        Type (rig.machine, "HD\r");
        Assert::IsTrue (RunUntilScreenHas (rig.machine, "Formatting successful", kSecondsToFormat), GetScreenWide (rig.machine).c_str());

        AssertSucceeded (ProDosVolume (io.files.at (kpszProFileImage)).Enumerate (listing), L"the formatted volume is read");
        Assert::AreEqual (std::string ("HD"), listing.volumeName);
        Assert::AreEqual (expectedBlocks, listing.totalUnits);
        Assert::IsTrue   (listing.entries.empty(), L"the formatted volume is empty");

        PressSpecial (rig.machine, AppleSpecialKey::Escape);
        RunSeconds   (rig.machine, kSecondsToSettle);
        PressSpecial (rig.machine, AppleSpecialKey::Escape);
        RunSeconds   (rig.machine, kSecondsToSettle);
    }


    //  Copies the boot disk's files to .PROFILE, and the largest one back to a
    //  blank floppy. The files in the drive's image and on the floppy match
    //  the originals.
    static void CopyToProFileAndBack (UtilitiesMachine & rig, const FakeDiskFileIo & io, const std::vector<Byte> & utilities)
    {
        std::vector<Byte>  original;
        std::vector<Byte>  returned;
        Byte               fileType = 0;
        Word               auxType  = 0;



        rig.OpenCopy();
        rig.Copy (".D1/=", ".PROFILE/=", std::format ("/HD/{}", kpszLargestFile));

        CheckSameFiles (utilities, io.files.at (kpszProFileImage));

        //  Back through the driver's reads, to a floppy.
        MountBytes (rig.machine, kDrive2, "back.dsk", DiskFormat::Dsk, MakeBlankVolume ("BACK"));
        rig.Copy (std::format (".PROFILE/{}", kpszLargestFile), std::format (".D2/{}", kpszLargestFile), std::format ("/BACK/{}", kpszLargestFile));

        AssertSucceeded (ProDosReader::ExtractFile (utilities,                           kpszLargestFile, original, fileType, auxType));
        AssertSucceeded (ProDosReader::ExtractFile (GetDiskBytes (rig.machine, kDrive2), kpszLargestFile, returned, fileType, auxType));
        Assert::IsTrue (original == returned, L"the file read back from the ProFile matches");
    }


    //  The Utilities format .PROFILE and copy files to it and from it, with
    //  the drivers of the given Utilities disk.
    static void CheckProFile (const char * proFileDevice, uint32_t capacity, const std::vector<Byte> & utilities, uint32_t expectedBlocks)
    {
        FakeDiskFileIo    io;
        UtilitiesMachine  rig (proFileDevice, utilities);



        AttachProFile (rig, io, std::vector<Byte> ((size_t) capacity * kBlockBytes), capacity);
        FormatProFile (rig, io, expectedBlocks);
        CopyToProFileAndBack (rig, io, utilities);
    }


    //  A copy of a 10 MB volume with a file large enough to use every block a
    //  5 MB drive has.
    static std::vector<Byte> FillFirstHalf (const std::vector<Byte> & volume)
    {
        constexpr Byte     kFill     = 0x5A;
        constexpr Byte     kTextType = 0x04;
        std::vector<Byte>  filled;
        FilePayload        payload;



        payload.bytes.assign ((size_t) kProFile5Blocks * kBlockBytes, kFill);
        payload.type = kTextType;

        AssertSucceeded (ProDosVolume (volume).Write (FilePath::Parse ("FILL"), payload, filled), L"the large file is written");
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


    //  .PROFILE 1.30, on the System Utilities disk, has a fixed size in its
    //  device information block and doesn't read the drive's.
    TEST_METHOD (Utilities_FormatAndCopyFilesOnA5MbProFile)
    {
        CheckProFile (kpszProFile5Device, kProFile5Blocks, GuestSession::RequireRepoImage (kpszUtilities), kProFile5Blocks);
    }


    //  .PROFILE 1.30 uses the first half of a 10 MB drive.
    TEST_METHOD (Utilities_FormatAndCopyFilesOnA10MbProFile)
    {
        CheckProFile (kpszProFile10Device, kProFile10Blocks, GuestSession::RequireRepoImage (kpszUtilities), kProFile5Blocks);
    }


    //  The universal driver reads the size from the drive's identification
    //  block, which has 9,728 blocks for a 5 MB drive.
    TEST_METHOD (Utilities_UniversalDriverOnA5MbProFile)
    {
        CheckProFile (kpszProFile5Device, kProFile5Blocks, GetUniversalUtilities(), kProFile5Blocks);
    }


    //  The universal driver formats all of a 10 MB drive. With the first half
    //  of the volume in use, SOS writes files to the second half and reads
    //  them back.
    TEST_METHOD (Utilities_UniversalDriverUsesAllOfA10MbProFile)
    {
        const std::vector<Byte> & utilities = GetUniversalUtilities();
        std::vector<Byte>         formatted;



        {
            FakeDiskFileIo    io;
            UtilitiesMachine  rig (kpszProFile10Device, utilities);



            AttachProFile (rig, io, std::vector<Byte> ((size_t) kProFile10Blocks * kBlockBytes), kProFile10Blocks);
            FormatProFile (rig, io, kProFile10Blocks);

            formatted = io.files[kpszProFileImage];
        }

        FakeDiskFileIo    io;
        UtilitiesMachine  rig (kpszProFile10Device, utilities);



        AttachProFile (rig, io, FillFirstHalf (formatted), kProFile10Blocks);
        CopyToProFileAndBack (rig, io, utilities);
        CheckFilesArePast5Mb (io.files[kpszProFileImage]);
    }


    //  The formatter times a revolution, and a disk image nibblized from a
    //  140K sector image has tracks of 50,624 bits, which turn about 1.1
    //  percent faster than 300 rpm. The formatter reports the drive as too
    //  fast. This test records that, so a change to the track length of
    //  new disks is noticed.
    TEST_METHOD (Utilities_FormatASectorImageReportsDriveTooFast)
    {
        UtilitiesMachine  rig;



        MountBytes (rig.machine, kDrive2, "blank.dsk", DiskFormat::Dsk, std::vector<Byte> (kDiskBytes));
        FormatSecondDrive (rig);

        Assert::IsTrue (RunUntilScreenHas (rig.machine, "drive is too fast", kSecondsToFormat), GetScreenWide (rig.machine).c_str());
    }


    //  The Confidence Program makes its external drive test diskette from a
    //  disk the Utilities formatted, and the seek, read, write and align
    //  tests pass on the built-in drive and three external drives.
    TEST_METHOD (ConfidenceProgram_DiskTestsPassOnFourDrives)
    {
        std::vector<Byte>  formatted;
        std::vector<Byte>  testDiskette;
        std::string        screen;



        {
            UtilitiesMachine  rig;



            MountUnformatted (rig.machine, kDrive2);
            FormatSecondDrive (rig);
            Assert::IsTrue (RunUntilScreenHas (rig.machine, "Formatting successful", kSecondsToFormat), GetScreenWide (rig.machine).c_str());

            formatted = GetWozBytes (rig.machine, kDrive2);
        }

        TestMachine  machine ("Apple3", [] (MachineConfig & config) { config.externalDrives = 3; });



        MountBytes (machine, kDrive1, "confidence.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (kpszConfidence));
        MountBytes (machine, kDrive2, "formatted.woz",  DiskFormat::Woz, formatted);
        Assert::IsTrue (RunUntilScreenHas (machine, "RETURN to accept", kSecondsToMenu), L"the menu is on the screen");
        RunSeconds (machine, kSecondsToSettle);

        //  Disk Tests, then Make Ext. Drive Test Diskette.
        PressSpecial (machine, AppleSpecialKey::Down);
        PressSpecial (machine, AppleSpecialKey::Down);
        Type (machine, "\r");
        RunSeconds (machine, kSecondsPerStep);
        PressSpecial (machine, AppleSpecialKey::Down);
        PressSpecial (machine, AppleSpecialKey::Down);
        Type (machine, "\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "Insert a formatted diskette into drive 2", kSecondsPerStep), GetScreenWide (machine).c_str());

        Type (machine, "\r");
        RunSeconds (machine, kSecondsToFormat / 6);

        //  The same diskette in each external drive, then Seek/Read/Write/Align.
        testDiskette = GetWozBytes (machine, kDrive2);
        MountBytes (machine, kDrive3, "test3.woz", DiskFormat::Woz, testDiskette);
        MountBytes (machine, kDrive4, "test4.woz", DiskFormat::Woz, testDiskette);

        //  Back to the main menu, and into the Disk Test Menu again, whose first
        //  item is Seek/Read/Write/Align.
        PressSpecial (machine, AppleSpecialKey::Escape);
        PressSpecial (machine, AppleSpecialKey::Escape);
        Type (machine, "\r");
        RunSeconds (machine, kSecondsPerStep);
        Type (machine, "\r");
        RunSeconds (machine, kSecondsForDiskTests);

        screen = GetScreenText (*machine.GetApple3());

        Assert::IsTrue (screen.find ("Online          [*]          [*]          [*]          [*]") != std::string::npos, GetScreenWide (machine).c_str());
        Assert::IsTrue (screen.find ("Test Diskette   [*]          [*]          [*]          [*]") != std::string::npos, GetScreenWide (machine).c_str());
        Assert::IsTrue (screen.find ("Seek            [*]          [*]          [*]          [*]") != std::string::npos, GetScreenWide (machine).c_str());
        Assert::IsTrue (screen.find ("Read            [*]          [*]          [*]          [*]") != std::string::npos, GetScreenWide (machine).c_str());
        Assert::IsTrue (screen.find ("Write           [*]          [*]          [*]          [*]") != std::string::npos, GetScreenWide (machine).c_str());
        Assert::IsTrue (screen.find ("Align           [*]          [*]          [*]          [*]") != std::string::npos, GetScreenWide (machine).c_str());
    }
};
