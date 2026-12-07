#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderChdFile
//
//  A Sider drive in a MAME CHD file, as Casso reads and writes it: the drive's
//  bytes in, a whole CHD file out. A file is a Sider drive when its `GDDD`
//  geometry is 612 cylinders of 2 or 4 heads, each track 32 sectors of 256
//  bytes, or, with no geometry, when its data is a Sider drive's size and
//  sector 1 is a Sider's partition table.
//
////////////////////////////////////////////////////////////////////////////////

class SiderChdFile
{
public:
    static bool     IsChdExtension (const std::string & path);

    //  `outError` has a sentence for the user.
    static HRESULT  Unpack (std::span<const Byte> chd, std::vector<Byte> & outDrive, std::string & outError);

    //  The drive written as a CHD file, with the hunk size, unit size and
    //  metadata of `original` when it is a CHD file, and chdman's defaults
    //  for a Sider drive otherwise.
    static HRESULT  Pack   (std::span<const Byte> original, std::span<const Byte> drive, std::vector<Byte> & outChd, std::string & outError);

    static constexpr char  kNotSider[] = "The CHD file isn't a Sider hard disk. A Sider drive has 612 cylinders, 2 or 4 heads, and 32 sectors of 256 bytes a track.";
};
