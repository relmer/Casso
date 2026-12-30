#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DiskCheck/BootProbe.h"
#include "DiskCheck/UnemulatedHardware.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardwareTests
//
//  Disk images built in memory for an Apple ///, a Z-80 card and an Apple
//  IIgs, and disks like them that an Apple II boots.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UnemulatedHardwareTests)
{
public:

    static constexpr size_t  kSectorBytes = 256;
    static constexpr size_t  kEntryBytes  = 32;
    static constexpr size_t  kBlockBytes  = 1024;
    static constexpr Byte    kSystemType  = 0xFF;

    //  CP/M's sector 0 to 15 in a DOS-ordered image.
    static constexpr int  kSkew[16] = { 0, 6, 12, 3, 9, 15, 14, 5, 11, 2, 8, 7, 13, 4, 10, 1 };

    static size_t  GetCpmOffset (int block, size_t offset)
    {
        int  track  = CpmVolume::kDirectoryTrack + block / 4;
        int  sector = 4 * (block % 4) + (int) (offset / kSectorBytes);

        return ((size_t) track * NibbleFormat::kSectorsPerTrack + (size_t) kSkew[sector]) * kSectorBytes + offset % kSectorBytes;
    }

    static void  PutCpmEntry (std::vector<Byte> & image, int slot, const char * name11, int records, int block)
    {
        size_t  at = (size_t) slot * kEntryBytes;

        for (size_t i = 0; i < kEntryBytes; i++)
        {
            image[GetCpmOffset (0, at + i)] = 0;
        }

        for (size_t i = 0; i < 11; i++)
        {
            image[GetCpmOffset (0, at + 1 + i)] = (Byte) name11[i];
        }

        image[GetCpmOffset (0, at + 15)] = (Byte) records;
        image[GetCpmOffset (0, at + 16)] = (Byte) block;

        for (size_t i = 0; i < kBlockBytes; i++)
        {
            image[GetCpmOffset (block, i)] = (Byte) (slot + i);
        }
    }

    //  A CP/M disk with three files, and with systemText on track 0 when it
    //  isn't empty, as CP/M's system is.
    static std::vector<Byte>  MakeCpm (const std::string & systemText)
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, CpmVolume::kFree);

        PutCpmEntry (image, 0, "WS      COM", 8,  2);
        PutCpmEntry (image, 1, "README  TXT", 1,  3);
        PutCpmEntry (image, 2, "PIP     COM", 8,  4);

        if (!systemText.empty())
        {
            image[0] = 0x01;
            std::copy (systemText.begin(), systemText.end(), image.begin() + kSectorBytes);
        }

        return image;
    }

    //  A ProDOS disk with a boot loader in block 0 and a PRODOS file of the
    //  bytes, and a README of the other bytes.
    static std::vector<Byte>  MakeProDos (const std::string & loaderText, const std::string & readmeText)
    {
        std::vector<Byte>  disk   (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  loader (1024, 0x4C);
        std::vector<Byte>  readme (readmeText.begin(), readmeText.end());

        std::copy (loaderText.begin(), loaderText.end(), loader.begin() + 512);

        AssertSucceeded (ProDosSkeleton::Write (disk, "SYSTEM"));
        AssertSucceeded (ProDosFileWriter::WriteFile (disk, "PRODOS", kSystemType, 0x0000, loader));
        AssertSucceeded (ProDosFileWriter::WriteFile (disk, "README", 0x04, 0x0000, readme.empty() ? std::vector<Byte> (1, ' ') : readme));

        disk[0] = 0x01;
        disk[1] = 0x38;

        return disk;
    }


    //  An Apple /// disk's first sector is the SOS loader or code that
    //  addresses $A000, where the Apple /// loads it. Code that addresses
    //  $0800 as well is an Apple II's, as is a sector that begins with the
    //  sector count 1, whose text reads as $A0xx. A WOZ image isn't read.
    TEST_METHOD (IsAppleIIIBoot_FindsSosAndAppleIIICode)
    {
        std::vector<Byte>  sos       (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  appleIII  (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  appleII   (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  sideB     (NibbleFormat::kImageByteSize, 0);
        const Byte         kSos[]    = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T' };
        const Byte         kIII[]    = { 0x78, 0xD8, 0x8D, 0x25, 0xA0, 0x20, 0x26, 0xA0 };
        const Byte         kII[]     = { 0x78, 0xA5, 0x27, 0xAD, 0xFE, 0x08, 0x20, 0x26, 0xA0, 0x8D, 0x25, 0xA0 };
        const Byte         kSideB[]  = { 0x01, 0x20, 0x89, 0xFE, 0x6C, 0x10, 0x00, 0x8D, 0x8D, 0xA0, 0xA0, 0x8D, 0xA0, 0xA0 };



        std::copy (std::begin (kSos), std::end (kSos), sos.begin());
        std::copy (std::begin (kIII), std::end (kIII), appleIII.begin());
        std::copy (std::begin (kII),  std::end (kII),  appleII.begin());
        std::copy (std::begin (kSideB), std::end (kSideB), sideB.begin());

        Assert::IsTrue  (UnemulatedHardware::IsAppleIIIBoot (sos,      DiskFormat::Dsk), L"The SOS loader");
        Assert::IsTrue  (UnemulatedHardware::IsAppleIIIBoot (appleIII, DiskFormat::Po),  L"Code that addresses $A000");
        Assert::IsFalse (UnemulatedHardware::IsAppleIIIBoot (appleII,  DiskFormat::Dsk), L"Code that addresses $0800 as well");
        Assert::IsFalse (UnemulatedHardware::IsAppleIIIBoot (sideB,    DiskFormat::Dsk), L"An Apple II sector with text");
        Assert::IsFalse (UnemulatedHardware::IsAppleIIIBoot (sos,      DiskFormat::Woz), L"A WOZ image");

        Assert::AreEqual (std::string (BootProbe::kpszNoApple3), UnemulatedHardware::Find (sos, DiskFormat::Dsk));
        Assert::AreEqual (std::string(),                         UnemulatedHardware::Find (appleII, DiskFormat::Dsk));
    }


    //  CP/M for the Premium SoftCard //e, which goes in the auxiliary slot,
    //  doesn't run on a SoftCard or a Z-RAM.
    TEST_METHOD (IsPremiumSoftCardDisk_IsADiskWithThatCardsCpm)
    {
        std::vector<Byte>  premium = MakeCpm ("Softcard //e CP/M  64K  Version 2.25");
        std::vector<Byte>  regular = MakeCpm ("SOFTCARD CP/M 56K VER 2.23");



        Assert::IsTrue   (UnemulatedHardware::IsPremiumSoftCardDisk (premium, DiskFormat::Dsk));
        Assert::IsFalse  (UnemulatedHardware::IsPremiumSoftCardDisk (regular, DiskFormat::Dsk));
        Assert::IsFalse  (UnemulatedHardware::IsPremiumSoftCardDisk ({},      DiskFormat::Dsk));
        Assert::IsTrue   (UnemulatedHardware::IsCpmDisk (premium, DiskFormat::Dsk));
        Assert::AreEqual (std::string(), UnemulatedHardware::Find (premium, DiskFormat::Dsk));
    }

    //  A CP/M disk with its system on tracks 0 to 2 is a disk that Casso can
    //  boot, on a machine with a Z-80 card. A CP/M data disk, a disk whose
    //  boot tracks don't have CP/M's name, and an Apple /// one aren't.
    TEST_METHOD (IsCpmDisk_IsADiskWithCpmsSystem)
    {
        std::vector<Byte>  system  = MakeCpm ("CP/M 2.2 (C) 1980 MICROSOFT");
        std::vector<Byte>  cpam    = MakeCpm ("APPLE CP/AM 5.1");
        std::vector<Byte>  data    = MakeCpm (std::string());
        std::vector<Byte>  unnamed = MakeCpm ("SOME OTHER LOADER");
        std::vector<Byte>  apple3  = system;
        const Byte         kSos[]  = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T' };



        std::copy (std::begin (kSos), std::end (kSos), apple3.begin());

        Assert::IsTrue  (UnemulatedHardware::IsCpmSystem (system), L"CP/M's name on track 1");

        Assert::IsTrue  (UnemulatedHardware::IsCpmDisk (system,  DiskFormat::Dsk));
        Assert::IsTrue  (UnemulatedHardware::IsCpmDisk (cpam,    DiskFormat::Dsk));
        Assert::IsFalse (UnemulatedHardware::IsCpmDisk (data,    DiskFormat::Dsk), L"A data disk");
        Assert::IsFalse (UnemulatedHardware::IsCpmDisk (unnamed, DiskFormat::Dsk), L"No CP/M on the boot tracks");
        Assert::IsFalse (UnemulatedHardware::IsCpmDisk (apple3,  DiskFormat::Dsk), L"An Apple /// disk");
        Assert::IsFalse (UnemulatedHardware::IsCpmDisk ({},      DiskFormat::Dsk), L"No sectors");

        Assert::AreEqual (std::string(), UnemulatedHardware::Find (system, DiskFormat::Dsk), L"Casso has the card");
    }


    //  A ProDOS disk whose PRODOS file is GS/OS's loader needs a IIgs. A disk
    //  with ProDOS 8, or one that mentions the IIgs in a document, doesn't.
    TEST_METHOD (Find_AGsOsLoader_NeedsAnAppleIIgs)
    {
        std::vector<Byte>  gsos     = MakeProDos ("GS/OS REQUIRES APPLE IIGS HARDWARE", std::string());
        std::vector<Byte>  prodos   = MakeProDos ("PRODOS 2.4.3", std::string());
        std::vector<Byte>  document = MakeProDos ("PRODOS 2.4.3", "THIS PROGRAM REQUIRES APPLE IIGS HARDWARE");
        std::vector<Byte>  unloaded = gsos;



        unloaded[0] = 0;

        Assert::IsTrue (UnemulatedHardware::IsGsOsBoot (gsos), L"GS/OS's loader");

        Assert::AreEqual (std::string (BootProbe::kpszNoIIgs), UnemulatedHardware::Find (gsos, DiskFormat::Dsk));
        Assert::AreEqual (std::string(),                       UnemulatedHardware::Find (prodos,   DiskFormat::Dsk), L"ProDOS 8");
        Assert::AreEqual (std::string(),                       UnemulatedHardware::Find (document, DiskFormat::Dsk), L"A document");
        Assert::AreEqual (std::string(),                       UnemulatedHardware::Find (unloaded, DiskFormat::Dsk), L"No loader in block 0");
    }
};
