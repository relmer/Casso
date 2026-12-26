#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFilePath
//
//  The file of the disk in one drive, where a branch of history was left. A
//  switch to the branch puts the disk back on it.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskFileDrive : Byte
{
    Floppy525,
    Floppy35,
    HardDisk,
};


struct DiskFilePath
{
    DiskFileDrive  kind  = DiskFileDrive::Floppy525;
    int            slot  = 0;
    int            drive = 0;
    std::string    path;

    bool operator== (const DiskFilePath &) const = default;
};


using DiskFilePaths = std::vector<DiskFilePath>;
