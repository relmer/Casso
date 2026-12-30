#pragma once

#include "Pch.h"

struct DebugMountedDisk;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDiskFile
//
//  A file Apple Pascal can have written to a mounted disk.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalDiskFile
{
    std::string        name;            // with its folders on a SOS disk
    Byte               kind = 0;        // PascalVolume's, which are SOS's file types too
    Word               date = 0;        // Pascal's, 0 for none
    std::vector<Byte>  bytes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDiskVolume
//
////////////////////////////////////////////////////////////////////////////////

struct PascalDiskVolume
{
    std::string                  name;
    std::vector<PascalDiskFile>  files;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDiskFiles
//
//  Reads the files of the mounted disks Apple Pascal uses: its disks on the
//  Apple II, and SOS disks, which have the ProDOS volume format, on the Apple ///.
//
////////////////////////////////////////////////////////////////////////////////

class PascalDiskFiles
{
public:

    //  The files of these kinds on each disk. A disk of another system isn't in
    //  the result, and a file that can't be read isn't either.
    static std::vector<PascalDiskVolume>  Read (const std::vector<DebugMountedDisk> & disks, std::span<const Byte> kinds);

private:

    static bool  TryReadVolume (const std::vector<Byte> & sectors, std::span<const Byte> kinds, PascalDiskVolume & outVolume);
};
