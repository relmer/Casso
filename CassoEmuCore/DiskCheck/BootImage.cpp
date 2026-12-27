#include "Pch.h"

#include "DiskCheck/BootImage.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Machines/Apple2/Common/DiskImageConverter.h"
#include "Machines/Apple2/Common/ProDosStartup.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::IsKnownExtension
//
////////////////////////////////////////////////////////////////////////////////

bool BootImage::IsKnownExtension (const std::string & path)
{
    std::string  extension = GetExtension (path);
    DiskFormat   format    = DiskFormat::Dsk;
    HRESULT      hrRaw     = DiskSourceFormat::GetSourceFormatByExtension (path, format);
    bool         isRaw     = SUCCEEDED (hrRaw);



    return isRaw || extension == "2mg" || extension == "2img" || extension == "dc" || extension == "dc42" || extension == "image" || extension == "hdv" || extension == "d13";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::GetDisk
//
//  A raw file is read by its extension, as the Disk II reads it. A 2IMG
//  payload's order is its header's, and a Disk Copy 4.2 image and an .hdv
//  file are ProDOS blocks. A .d13 is nibblized to a WOZ whose boot sector
//  format is 13-sector, which BootCheck boots with the 13-sector Disk II ROM.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImage::GetDisk (const std::string & path, const std::vector<Byte> & file, std::vector<Byte> & outDisk, DiskFormat & outFormat)
{
    HRESULT           hr         = S_OK;
    std::string       extension  = GetExtension (path);
    std::string       error;
    TwoImgHeader      twoImg;
    DiskCopy42Header  diskCopy;
    bool              isBootable = false;
    WozLoader::Edits  edits;
    std::string       reason;



    outDisk.clear();

    if (extension == "2mg" || extension == "2img")
    {
        hr = TwoImgContainer::Parse (file, twoImg, outDisk, error);
        CHR (hr);

        outFormat = (twoImg.format == TwoImgHeader::kFormatDosOrder)  ? DiskFormat::Do
                  : (twoImg.format == TwoImgHeader::kFormatNibbles)   ? DiskFormat::Nib
                                                                      : DiskFormat::Po;
    }
    else if (extension == "dc" || extension == "dc42" || extension == "image")
    {
        hr = DiskCopy42Container::Parse (file, diskCopy, outDisk, error);
        CHR (hr);

        outFormat = DiskFormat::Po;
    }
    else if (extension == "hdv")
    {
        outDisk   = file;
        outFormat = DiskFormat::Po;
    }
    else if (extension == "d13")
    {
        hr = DiskImageConverter::Convert (file, path, DiskImageFormat::Woz, outDisk, reason);
        CHR (hr);

        edits.bootSectorFormat = WozLoader::kBootSector13;

        hr = WozLoader::ApplyEdits (outDisk, edits);
        CHR (hr);

        outFormat = DiskFormat::Woz;
    }
    else
    {
        hr = DiskSourceFormat::GetSourceFormatByExtension (path, outFormat);
        CHR (hr);

        outDisk = file;
    }

    isBootable = IsFloppy (outDisk, outFormat) || IsHardDisk (outDisk, outFormat);
    CBREx (isBootable, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::IsFloppy
//
////////////////////////////////////////////////////////////////////////////////

bool BootImage::IsFloppy (const std::vector<Byte> & disk, DiskFormat format)
{
    WozLoader::Description  about;
    size_t                  bytes    = disk.size();
    bool                    isFloppy = false;



    if (format == DiskFormat::Woz)
    {
        WozLoader::Describe (disk, about);
        isFloppy = about.isWoz && (about.diskType == WozLoader::kDiskType525 || about.diskType == WozLoader::kDiskType35);
    }
    else if (format == DiskFormat::Nib)
    {
        isFloppy = bytes == s_kNibBytes || bytes == s_kNb2Bytes;
    }
    else if (format == DiskFormat::App)
    {
        isFloppy = TrackstarImageCodec::IsTrackstarImage (disk);
    }
    else
    {
        isFloppy = bytes == s_k525Bytes || bytes == s_k400KBytes || bytes == s_k800KBytes;
    }

    return isFloppy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::IsHardDisk
//
////////////////////////////////////////////////////////////////////////////////

bool BootImage::IsHardDisk (const std::vector<Byte> & disk, DiskFormat format)
{
    size_t  bytes = disk.size();



    return format == DiskFormat::Po && bytes % s_kBlockBytes == 0 && bytes > s_k800KBytes && bytes <= kMaxHardDiskBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::GetExtension
//
//  The extension after the last dot, in lower case; empty for none.
//
////////////////////////////////////////////////////////////////////////////////

std::string BootImage::GetExtension (const std::string & path)
{
    size_t       dot       = path.find_last_of ('.');
    size_t       slash     = path.find_last_of ("\\/");
    std::string  extension;



    if (dot != std::string::npos && (slash == std::string::npos || dot > slash))
    {
        extension = path.substr (dot + 1);

        for (char & ch : extension)
        {
            ch = (char) tolower ((unsigned char) ch);
        }
    }

    return extension;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::ReadSectors
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImage::ReadSectors (const std::vector<Byte> & disk, DiskFormat format, std::vector<Byte> & outSectors)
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
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::IsAppleIII
//
////////////////////////////////////////////////////////////////////////////////

bool BootImage::IsAppleIII (const std::vector<Byte> & disk, DiskFormat format)
{
    std::vector<Byte>  sectors;
    HRESULT            hr      = ReadSectors (disk, format, sectors);



    return SUCCEEDED (hr) && IsAppleIIIBoot (sectors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage::IsAppleIIIBoot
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

bool BootImage::IsAppleIIIBoot (const std::vector<Byte> & sectors)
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
    int               appleIII       = 0;
    int               appleII        = 0;



    if (sectors.size() != s_k525Bytes)
    {
        return false;
    }

    if (ProDosStartup::IsSosLoader (std::span<const Byte> (sectors.data(), kSectorBytes)))
    {
        return true;
    }

    if (sectors[0] == kSectorCount)
    {
        return false;
    }

    for (size_t at = 0; at + 2 < kScanBytes; at++)
    {
        Byte  op         = sectors[at];
        Byte  high       = sectors[at + 2];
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
