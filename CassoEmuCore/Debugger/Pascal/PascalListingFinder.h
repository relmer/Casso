#pragma once

#include "Pch.h"

struct DebugMountedDisk;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDiskListing
//
//  A compiler's listing on a mounted Pascal disk.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalDiskListing
{
    std::string  volume;
    std::string  path;          // VOLUME:FILE
    std::string  text;
    Word         date = 0;      // Pascal's, 0 for none

    bool  operator== (const PascalDiskListing & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingFinder
//
//  The listings on the mounted Pascal disks. The compiler writes one to a text
//  file, SYSTEM.LST.TEXT unless the program has another name for it, so every file
//  with text is looked at, and one that has a listing's columns is one.
//
////////////////////////////////////////////////////////////////////////////////

class PascalListingFinder
{
public:
    void                                    SetDisks  (const std::vector<DebugMountedDisk> & disks);

    const std::vector<PascalDiskListing>  & GetFound  () const { return m_found; }

    //  Whether a disk with the volume is mounted.
    bool                                    HasVolume (const std::string & volume) const { return m_volumes.contains (volume); }

private:
    static bool  TryReadText (Byte kind, std::span<const Byte> bytes, std::string & outText);

    std::vector<PascalDiskListing>  m_found;
    std::set<std::string>           m_volumes;
};
