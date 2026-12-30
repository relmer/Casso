#include "Pch.h"

#include "DiskCheck/UnemulatedHardware.h"
#include "Devices/Disk/BlockImage.h"
#include "DiskCheck/BootImage.h"
#include "DiskCheck/BootProbe.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosStartup.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::LoadSectors
//
//  A ProDOS-order image larger than a 5.25-inch disk is its blocks as they
//  are. Every other image is read as the disk tools read a file of its
//  format, so a WOZ or nibble image is decoded to sectors.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UnemulatedHardware::LoadSectors (const std::vector<Byte> & disk, DiskFormat format, std::vector<Byte> & outSectors)
{
    HRESULT             hr        = S_OK;
    SectorDecodeReport  decoded;
    const char        * extension = format == DiskFormat::Woz ? "woz"
                                  : format == DiskFormat::Nib ? "nib"
                                  : format == DiskFormat::App ? "app"
                                  : format == DiskFormat::Do  ? "do"
                                  : format == DiskFormat::Po  ? "po"
                                                              : "dsk";



    if (format == DiskFormat::Po && disk.size() != s_k525Bytes)
    {
        outSectors = disk;
    }
    else
    {
        hr = VolumeImage::Load (disk, std::format ("disk.{}", extension), outSectors, decoded);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::Find
//
//  A disk that doesn't decode to sectors, as a copy-protected one often
//  doesn't, is booted.
//
////////////////////////////////////////////////////////////////////////////////

std::string UnemulatedHardware::Find (const std::vector<Byte> & disk, DiskFormat format)
{
    HRESULT            hr      = S_OK;
    std::vector<Byte>  sectors;
    std::string        reason;



    hr = LoadSectors (disk, format, sectors);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    reason = FindInSectors (sectors);

Error:
    return reason;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::IsCpmDisk
//
//  A sector image of an Apple /// CP/M disk begins with Apple /// boot code,
//  and isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool UnemulatedHardware::IsCpmDisk (const std::vector<Byte> & disk, DiskFormat format)
{
    HRESULT            hr      = S_OK;
    std::vector<Byte>  sectors;
    bool               isCpm   = false;



    hr = LoadSectors (disk, format, sectors);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    isCpm = IsCpmSystem (sectors) && !IsAppleIIIBoot (sectors, DiskFormat::Dsk);

Error:
    return isCpm;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::FindInSectors
//
////////////////////////////////////////////////////////////////////////////////

std::string UnemulatedHardware::FindInSectors (const std::vector<Byte> & sectors)
{
    std::string  reason;



    if (sectors.size() == s_k525Bytes && IsAppleIIIBoot (sectors, DiskFormat::Dsk))
    {
        reason = BootProbe::kpszNoApple3;
    }
    else if (IsGsOsBoot (sectors))
    {
        reason = BootProbe::kpszNoIIgs;
    }

    return reason;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::IsAppleIIIBoot
//
//  A flat sector image's first 256 bytes are its first sector in DOS and
//  ProDOS order alike. The scan reads each byte as an opcode, so it finds
//  the absolute addresses of most instructions in the first kScanBytes.
//
//  An Apple II starts the sector at its second byte, and its first is the
//  count of sectors to load, 1 on every Apple II disk. The Apple /// starts
//  at the first byte, so a sector that begins with 1 is an Apple II's, even
//  when the text after its code has bytes that read as $A0xx addresses.
//
////////////////////////////////////////////////////////////////////////////////

bool UnemulatedHardware::IsAppleIIIBoot (const std::vector<Byte> & image, DiskFormat format)
{
    constexpr size_t  kSectorBytes   = 256;
    constexpr size_t  kScanBytes     = 64;
    constexpr Byte    kSectorCount   = 0x01;
    constexpr Byte    kJsr           = 0x20;
    constexpr Byte    kJmp           = 0x4C;
    constexpr Byte    kLdaAbsolute   = 0xAD;
    constexpr Byte    kLdaAbsoluteX  = 0xBD;
    constexpr Byte    kLdaAbsoluteY  = 0xB9;
    constexpr Byte    kStaAbsolute   = 0x8D;
    constexpr Byte    kStaAbsoluteX  = 0x9D;
    constexpr Byte    kStaAbsoluteY  = 0x99;
    constexpr Byte    kAppleIIIFirst = 0xA0;
    constexpr Byte    kAppleIIILast  = 0xA1;
    constexpr Byte    kAppleIIPage   = 0x08;
    constexpr int     kMinAddresses  = 2;
    bool              isFlat         = format == DiskFormat::Dsk || format == DiskFormat::Do || format == DiskFormat::Po;
    int               appleIII       = 0;
    int               appleII        = 0;



    if (!isFlat || image.size() < kSectorBytes || BootProbe::IsThreeAndAHalf (image, format) || BootImage::IsHardDisk (image, format))
    {
        return false;
    }

    if (ProDosStartup::IsSosLoader (std::span<const Byte> (image.data(), kSectorBytes)))
    {
        return true;
    }

    if (image[0] == kSectorCount)
    {
        return false;
    }

    for (size_t at = 0; at + 2 < kScanBytes; at++)
    {
        Byte  op         = image[at];
        Byte  high       = image[at + 2];
        bool  isAbsolute = op == kJsr || op == kJmp || op == kLdaAbsolute || op == kLdaAbsoluteX || op == kLdaAbsoluteY
                           || op == kStaAbsolute || op == kStaAbsoluteX || op == kStaAbsoluteY;

        if (!isAbsolute)
        {
            continue;
        }

        appleIII += (high >= kAppleIIIFirst && high <= kAppleIIILast) ? 1 : 0;
        appleII  += (high == kAppleIIPage) ? 1 : 0;
    }

    return appleIII >= kMinAddresses && appleII == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::IsCpmSystem
//
//  CP/M's directory has no signature, so a disk is CP/M's only when no other
//  file system is found on it, and its tracks 0 to 2, which the boot loads
//  and which contain no files, have CP/M's name in them. A CP/M disk with no
//  system on those tracks is a data disk, which isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool UnemulatedHardware::IsCpmSystem (const std::vector<Byte> & sectors)
{
    bool                   isCpm  = sectors.size() == s_k525Bytes && VolumeImage::DetectFilesystem (sectors) == VolumeKind::Cpm && CpmVolume::HasSystemTracks (sectors);
    std::span<const Byte>  system;



    if (!isCpm)
    {
        return false;
    }

    system = std::span<const Byte> (sectors.data(), s_kCpmSystemBytes);

    return HasText (system, "CP/M") || HasText (system, "CP/AM");
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::IsPremiumSoftCardDisk
//
//  The card's CP/M prints "Softcard //e CP/M" when it starts.
//
////////////////////////////////////////////////////////////////////////////////

bool UnemulatedHardware::IsPremiumSoftCardDisk (const std::vector<Byte> & disk, DiskFormat format)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  sectors;
    bool               isPremium = false;



    hr = LoadSectors (disk, format, sectors);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    isPremium = IsCpmSystem (sectors) && HasText (std::span<const Byte> (sectors.data(), s_kCpmSystemBytes), "Softcard //e");

Error:
    return isPremium;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::IsGsOsBoot
//
//  The ProDOS boot loader in block 0 loads and runs the PRODOS file in the
//  volume directory. On a GS/OS disk that file is GS/OS's loader, which
//  prints "GS/OS REQUIRES APPLE IIGS HARDWARE" on another Apple II. ProDOS 8
//  in the same place doesn't have the text, so a disk that only mentions a
//  IIgs in a document isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool UnemulatedHardware::IsGsOsBoot (const std::vector<Byte> & sectors)
{
    HRESULT                                       hr       = S_OK;
    constexpr Byte                                kSysType = 0xFF;
    std::array<Byte, ProDosStartup::kBlockBytes>  block0   = {};
    std::vector<Byte>                             loader;
    Byte                                          fileType = 0;
    Word                                          auxType  = 0;
    bool                                          isProDos = sectors.size() >= ProDosStartup::kBlockBytes && VolumeImage::DetectFilesystem (sectors) == VolumeKind::ProDos;
    bool                                          isLoader = false;
    bool                                          isGsOs   = false;



    BAIL_OUT_IF (!isProDos, S_OK);

    ProDosStartup::ReadBlock (sectors, 0, block0);

    isLoader = ProDosStartup::IsAppleIILoader (block0);
    BAIL_OUT_IF (!isLoader, S_OK);

    hr = ProDosReader::ExtractFile (BlockImage (sectors), "PRODOS", loader, fileType, auxType);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    isGsOs = fileType == kSysType && HasText (loader, "REQUIRES APPLE IIGS");

Error:
    return isGsOs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnemulatedHardware::HasText
//
//  Each byte is compared with its high bit cleared, so text an Apple II
//  prints, with the bit set, is found as well as plain ASCII.
//
////////////////////////////////////////////////////////////////////////////////

bool UnemulatedHardware::HasText (std::span<const Byte> bytes, std::string_view text)
{
    constexpr Byte  kLowSeven = 0x7F;



    return std::search (bytes.begin(), bytes.end(), text.begin(), text.end(),
                        [] (Byte each, char ch) { return (char) (each & kLowSeven) == ch; }) != bytes.end();
}
