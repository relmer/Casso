#pragma once

#include "Pch.h"

#include "Devices/Disk/Chd/ChdImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskInfo
//
//  What a CHD file's header and metadata have about its disk, read without
//  decoding a hunk.
//
////////////////////////////////////////////////////////////////////////////////

struct ChdDiskInfo
{
    uint64_t     logicalBytes = 0;
    uint32_t     unitBytes    = 0;
    bool         hasGeometry  = false;
    ChdGeometry  geometry;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile
//
//  A hard disk in a MAME CHD file, as Casso reads and writes it: the disk's
//  bytes in, a whole CHD file out. The disk is opened by its content, as a
//  .hdv is: a Sider partition table makes it a Sider drive, and any other
//  disk is a volume of blocks. A drive checks the disk before it attaches
//  it: a Sider card takes a Sider drive, and any other hard disk takes a disk
//  of 512-byte sectors.
//
////////////////////////////////////////////////////////////////////////////////

class ChdDiskFile
{
public:
    static constexpr uint32_t  kBlockBytes = 512;

    static bool     IsChdExtension (const std::string & path);

    //  `outError` has a sentence for the user in each of these.
    static HRESULT  ReadInfo (std::span<const Byte> chd, ChdDiskInfo & outInfo, std::string & outError);
    static HRESULT  Unpack   (std::span<const Byte> chd, std::vector<Byte> & outDisk, std::string & outError);

    //  The disk written as a CHD file, with the hunk size, unit size and
    //  metadata of `original` when it is a CHD file of the same size, and
    //  chdman's defaults otherwise.
    static HRESULT  Pack     (std::span<const Byte> original, std::span<const Byte> disk, std::vector<Byte> & outChd, std::string & outError);

    //  Fails, with a sentence for the user, when the disk in the CHD file
    //  isn't a Sider drive.
    static HRESULT  CheckSider  (std::span<const Byte> chd, std::string & outError);

    //  Fails, with a sentence for the user, when the disk's sectors aren't
    //  512 bytes. `driveLabel` is the drive's label for the message.
    static HRESULT  CheckBlocks (std::span<const Byte> chd, std::string_view driveLabel, std::string & outError);

    static constexpr char  kNotSider[] = "This CHD doesn't contain a Sider hard disk.";

private:
    static ChdGeometry  MakeDefaultGeometry (uint64_t diskBytes);
};
