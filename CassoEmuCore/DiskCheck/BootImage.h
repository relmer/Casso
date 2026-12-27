#pragma once

#include "Pch.h"
#include "Devices/Disk/IDiskImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootImage
//
//  The disk a boot check boots, from a file of any disk image extension. A
//  raw sector, nibble or WOZ file is booted as it is. A 2IMG, Disk Copy 4.2
//  or .hdv file is unwrapped to the disk inside, in its header's order.
//  A floppy is booted: a 140K 5.25-inch disk, a 400K or 800K 3.5-inch disk,
//  a nibble image or a WOZ of either size of disk. So is a ProDOS hard disk
//  of more than 800K, up to the 65535 blocks ProDOS reads.
//
////////////////////////////////////////////////////////////////////////////////

class BootImage
{
public:
    //  Whether the file's extension is a disk image a boot check can read, so
    //  a file that isn't is never read.
    static bool     IsKnownExtension (const std::string & path);

    //  The disk in the file's bytes and its format. Fails with
    //  ERROR_NOT_SUPPORTED for an image that isn't a floppy or a hard disk,
    //  and with the container's error for one that can't be read.
    static HRESULT  GetDisk          (const std::string & path, const std::vector<Byte> & file, std::vector<Byte> & outDisk, DiskFormat & outFormat);

    //  Whether a disk in a format is a floppy, by its size or its WOZ disk
    //  type.
    static bool     IsFloppy         (const std::vector<Byte> & disk, DiskFormat format);

    //  Whether a disk is a ProDOS-order volume larger than an 800K disk, of
    //  65535 blocks at most.
    static bool     IsHardDisk       (const std::vector<Byte> & disk, DiskFormat format);

    //  Whether a 5.25-inch disk is an Apple ///'s, by its first sector. A
    //  WOZ or nibble image is decoded first, and one that can't be, as a
    //  copy-protected disk often can't, isn't one.
    static bool     IsAppleIII       (const std::vector<Byte> & disk, DiskFormat format);

    //  Whether a sector image's first sector is Apple /// boot code: the SOS
    //  loader, or code that addresses $A000 to $A1FF, where the Apple ///
    //  loads it, and not $0800 to $08FF, where an Apple II loads it.
    static bool     IsAppleIIIBoot   (const std::vector<Byte> & sectors);

    //  The disk's sectors, as the disk tools read a file of its format. A
    //  ProDOS-order image larger than a 5.25-inch disk is its blocks as they
    //  are.
    static HRESULT  ReadSectors      (const std::vector<Byte> & disk, DiskFormat format, std::vector<Byte> & outSectors);

    static constexpr size_t  kMaxHardDiskBytes = 65535 * 512;

private:
    static std::string  GetExtension (const std::string & path);

    static constexpr size_t  s_kBlockBytes    = 512;
    static constexpr size_t  s_k525Bytes      = 143360;
    static constexpr size_t  s_k400KBytes     = 409600;
    static constexpr size_t  s_k800KBytes     = 819200;
    static constexpr size_t  s_kNibBytes      = 232960;
    static constexpr size_t  s_kNb2Bytes      = 223440;
};
