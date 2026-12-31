#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalCodeImage.h"

struct DebugMountedDisk;
struct PascalDiskFile;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles
//
//  The code files on the mounted Pascal volumes, for the name of the program
//  a segment is from.
//
////////////////////////////////////////////////////////////////////////////////

class PascalCodeFiles
{
public:
    void                                    SetDisks     (const std::vector<DebugMountedDisk> & disks);

    const std::vector<PascalCodeImage>    & GetFiles     () const { return m_files; }

    //  The first file with a segment of this number and hash, or null. A unit
    //  linked into several programs is the same code in each.
    const PascalCodeImage                 * FindSegment  (int number, const std::string & hash) const;

    //  The file whose segments include every segment in `segments`, for the
    //  program that is running when it shares a unit with another. Null when
    //  no file has the first.
    const PascalCodeImage                 * FindFile     (std::span<const std::pair<int, std::string>> segments) const;

private:
    static bool  IsCodeFile (const PascalDiskFile & file);

    std::vector<PascalCodeImage>  m_files;
};
