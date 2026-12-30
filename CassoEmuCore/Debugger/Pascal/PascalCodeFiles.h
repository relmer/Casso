#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalCodeImage.h"

class  IDebugTarget;
struct DebugMountedDisk;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles
//
//  The code files on the mounted Pascal volumes, for the name of the program
//  a segment is from. The disks are read again after one is inserted, ejected,
//  or written.
//
////////////////////////////////////////////////////////////////////////////////

class PascalCodeFiles
{
public:
    void                                    Update       (const IDebugTarget & target);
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
    std::vector<PascalCodeImage>  m_files;
    std::optional<uint64_t>       m_stamp;
};
