#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootImage.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageTests
//
//  The disk a boot check boots, from each disk image extension: a raw file
//  as it is, a container unwrapped, and a failure for anything but a floppy.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BootImageTests)
{
public:

    //  A raw file is booted as it is, in the format of its extension, as
    //  the Disk II reads it today.
    TEST_METHOD (GetDisk_ARawFile_IsItsOwnDisk)
    {
        std::vector<Byte>  dsk    = MakeDisk (k140KBytes, 0x11);
        std::vector<Byte>  po     = MakeDisk (k800KBytes, 0x22);
        std::vector<Byte>  disk;
        DiskFormat         format = DiskFormat::Woz;



        AssertSucceeded (BootImage::GetDisk ("C:\\Disks\\Game.DSK", dsk, disk, format));
        Assert::IsTrue (disk == dsk);
        Assert::IsTrue (format == DiskFormat::Dsk);

        AssertSucceeded (BootImage::GetDisk ("C:\\Disks\\Big.po", po, disk, format));
        Assert::IsTrue (disk == po);
        Assert::IsTrue (format == DiskFormat::Po);
    }


    //  A 2IMG file is the disk inside it, in its header's order.
    TEST_METHOD (GetDisk_A2Img_IsItsPayloadInItsOrder)
    {
        std::vector<Byte>  dos    = MakeDisk (k140KBytes, 0x33);
        std::vector<Byte>  prodos = MakeDisk (k800KBytes, 0x44);
        std::vector<Byte>  file;
        std::vector<Byte>  disk;
        DiskFormat         format = DiskFormat::Woz;
        TwoImgHeader       header;



        header.format = TwoImgHeader::kFormatDosOrder;
        TwoImgContainer::Build (header, dos, file);

        AssertSucceeded (BootImage::GetDisk ("Game.2mg", file, disk, format));
        Assert::IsTrue (disk == dos, L"the 140K disk inside");
        Assert::IsTrue (format == DiskFormat::Do);

        header.format     = TwoImgHeader::kFormatProDosOrder;
        header.blockCount = (uint32_t) (k800KBytes / kBlockBytes);
        TwoImgContainer::Build (header, prodos, file);

        AssertSucceeded (BootImage::GetDisk ("Big.2IMG", file, disk, format));
        Assert::IsTrue (disk == prodos, L"the 800K disk inside");
        Assert::IsTrue (format == DiskFormat::Po);
    }


    //  A Disk Copy 4.2 image is its data, as ProDOS blocks.
    TEST_METHOD (GetDisk_ADiskCopyImage_IsItsData)
    {
        std::vector<Byte>  data   = MakeDisk (k800KBytes, 0x55);
        std::vector<Byte>  file;
        std::vector<Byte>  disk;
        DiskFormat         format = DiskFormat::Woz;
        DiskCopy42Header   header;



        Assert::IsTrue (DiskCopy42Container::TryMakeBlankHeader ((uint32_t) (k800KBytes / kBlockBytes), false, header));
        DiskCopy42Container::Build (header, data, file);

        for (const char * name : { "Disk.dc", "Disk.dc42", "Disk.image" })
        {
            AssertSucceeded (BootImage::GetDisk (name, file, disk, format));
            Assert::IsTrue (disk == data);
            Assert::IsTrue (format == DiskFormat::Po);
        }
    }


    //  A floppy or a ProDOS hard disk is booted. A sector image of an odd
    //  size, a volume larger than ProDOS reads, or a file of another kind
    //  isn't.
    TEST_METHOD (GetDisk_FailsForAnythingButAFloppyOrAHardDisk)
    {
        std::vector<Byte>  disk;
        DiskFormat         format = DiskFormat::Woz;



        AssertSucceeded (BootImage::GetDisk ("Hard.hdv", MakeDisk (kHardBytes, 0), disk, format));
        Assert::IsTrue (format == DiskFormat::Po, L"a 32 MB volume");
        Assert::IsTrue (BootImage::IsHardDisk (disk, format));
        Assert::IsFalse (BootImage::IsHardDisk (MakeDisk (k800KBytes, 0), DiskFormat::Po), L"an 800K disk is a floppy");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), BootImage::GetDisk ("Huge.hdv", MakeDisk (kHardBytes + 2 * kBlockBytes, 0), disk, format), L"more than 65535 blocks");
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), BootImage::GetDisk ("Odd.po", MakeDisk (k800KBytes - kBlockBytes, 0), disk, format), L"an odd size");

        AssertSucceeded (BootImage::GetDisk ("Floppy.hdv", MakeDisk (k800KBytes, 0), disk, format));
        Assert::IsTrue (format == DiskFormat::Po, L"an .hdv of a floppy's size is one");

        Assert::IsTrue  (BootImage::IsKnownExtension ("A.nb2"));
        Assert::IsTrue  (BootImage::IsKnownExtension ("A.2IMG"));
        Assert::IsFalse (BootImage::IsKnownExtension ("A.txt"));
        Assert::IsFalse (BootImage::IsKnownExtension ("C:\\Disks.old\\README"));
    }






    //  A .d13 is nibblized to a WOZ stamped as 13-sector, so the boot check
    //  picks the 13-sector Disk II machine for it.
    TEST_METHOD (GetDisk_ADos32Image_IsAThirteenSectorWozOnTheThirteenSectorMachine)
    {
        std::vector<Byte>  disk;
        DiskFormat         format = DiskFormat::Po;



        Assert::IsTrue (BootImage::IsKnownExtension ("A.d13"));
        Assert::IsTrue (BootImage::IsKnownExtension ("A.D13"));

        AssertSucceeded (BootImage::GetDisk ("Dos32.d13", MakeDisk (ThirteenSectorCodec::kImageByteSize, 0), disk, format));
        Assert::IsTrue (format == DiskFormat::Woz, L"A nibblized disk");
        Assert::IsTrue (BootCheck::IsThirteenSector (disk, format));
        Assert::AreEqual (std::string ("Apple2Plus/13"), BootCheck::GetMachines ("Apple //c (ROM 3)", BootCheck::IsThirteenSector (disk, format))[0]);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), BootImage::GetDisk ("Short.d13", MakeDisk (ThirteenSectorCodec::kImageByteSize - 256, 0), disk, format), L"A wrong size");
    }

private:

    static std::vector<Byte> MakeDisk (size_t bytes, Byte fill)
    {
        std::vector<Byte>  disk (bytes, fill);



        if (!disk.empty())
        {
            disk[0] = (Byte) (fill + 1);
        }

        return disk;
    }

    static constexpr size_t  k140KBytes  = 143360;
    static constexpr size_t  k800KBytes  = 819200;
    static constexpr size_t  kHardBytes  = 33553920;
    static constexpr size_t  kBlockBytes = 512;


    //  An Apple /// disk's first sector is the SOS loader or code that
    //  addresses $A000, where the Apple /// loads it. Code that addresses
    //  $0800 as well is an Apple II's, as is a sector that begins with the
    //  sector count 1, whose text reads as $A0xx. A store to the environment
    //  register is enough by itself.
    TEST_METHOD (IsAppleIIIBoot_FindsSosAndAppleIIICode)
    {
        std::vector<Byte>  sos       (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  appleIII  (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  appleII   (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  sideB     (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  register3 (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  romLoad   (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  romAndII  (NibbleFormat::kImageByteSize, 0);
        const Byte  kSos[]      = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T' };
        const Byte  kIII[]      = { 0x78, 0xD8, 0x8D, 0x25, 0xA0, 0x20, 0x26, 0xA0 };
        const Byte  kII[]       = { 0x78, 0xA5, 0x27, 0xAD, 0xFE, 0x08, 0x20, 0x26, 0xA0, 0x8D, 0x25, 0xA0 };
        const Byte  kSideB[]    = { 0x01, 0x20, 0x89, 0xFE, 0x6C, 0x10, 0x00, 0x8D, 0x8D, 0xA0, 0xA0, 0x8D, 0xA0, 0xA0 };
        const Byte  kRegister[] = { 0x78, 0xD8, 0xA9, 0x77, 0x8D, 0xDF, 0xFF, 0x20, 0x79, 0xF4 };
        const Byte  kRomLoad[]  = { 0x78, 0xD8, 0xAD, 0xDF, 0xFF, 0x20, 0x79, 0xF4 };
        const Byte  kRomAndII[] = { 0x78, 0x8D, 0xDF, 0xFF, 0x4C, 0x20, 0x08 };



        std::copy (std::begin (kRegister), std::end (kRegister), register3.begin());
        std::copy (std::begin (kRomLoad),  std::end (kRomLoad),  romLoad.begin());
        std::copy (std::begin (kRomAndII), std::end (kRomAndII), romAndII.begin());
        std::copy (std::begin (kSos), std::end (kSos), sos.begin());
        std::copy (std::begin (kIII), std::end (kIII), appleIII.begin());
        std::copy (std::begin (kII),  std::end (kII),  appleII.begin());
        std::copy (std::begin (kSideB), std::end (kSideB), sideB.begin());

        Assert::IsTrue  (BootImage::IsAppleIIIBoot (sos),      L"The SOS loader");
        Assert::IsTrue  (BootImage::IsAppleIIIBoot (appleIII), L"Code that addresses $A000");
        Assert::IsFalse (BootImage::IsAppleIIIBoot (appleII),  L"Code that addresses $0800 as well");
        Assert::IsFalse (BootImage::IsAppleIIIBoot (sideB),    L"An Apple II sector with text");
        Assert::IsTrue  (BootImage::IsAppleIIIBoot (register3), L"Code that sets the environment register");
        Assert::IsFalse (BootImage::IsAppleIIIBoot (romLoad),   L"Code that loads from an Apple II's ROM");
        Assert::IsFalse (BootImage::IsAppleIIIBoot (romAndII),  L"A store to $FFDF in code at $0800");
        Assert::IsFalse (BootImage::IsAppleIIIBoot ({}),       L"No sectors");

        Assert::IsTrue  (BootImage::IsAppleIII (sos,     DiskFormat::Dsk));
        Assert::IsTrue  (BootImage::IsAppleIII (sos,     DiskFormat::Po));
        Assert::IsFalse (BootImage::IsAppleIII (appleII, DiskFormat::Dsk));
        Assert::IsFalse (BootImage::IsAppleIII (sos,     DiskFormat::Woz), L"Bytes that aren't a WOZ");
    }
};
