#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFileId
//
//  Which code file a segment is from. Two files with the same code are the
//  same file here, so only the hash is compared.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalCodeFileId
{
    std::string  hash;
    std::string  volume;     // for display only
    std::string  file;       // for display only

    bool  IsEmpty    () const { return hash.empty(); }
    bool  operator== (const PascalCodeFileId & other) const { return hash == other.hash; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPosition
//
//  A p-code instruction, and so a line. The offset is from the first
//  instruction of the procedure, as a compiler listing has it. The hash is
//  the segment's, which can be computed from memory with no disk mounted, and
//  differs between two programs that use the same segment number.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalPosition
{
    std::string  segmentHash;
    int          segment   = 0;
    int          procedure = 0;
    int          offset    = 0;

    bool  operator== (const PascalPosition & other) const = default;
};
