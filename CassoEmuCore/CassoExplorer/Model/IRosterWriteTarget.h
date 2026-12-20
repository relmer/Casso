#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IRosterWriteTarget
//
//  The file a character editor writes: a check that the file on the disk
//  has the bytes the editor read, and the same-size write. After a write
//  that fails, the disk is as it was.
//
////////////////////////////////////////////////////////////////////////////////

class IRosterWriteTarget
{
public:
    struct Outcome
    {
        bool          succeeded = false;
        std::wstring  message;   // the reason, for a write that failed
    };

    virtual ~IRosterWriteTarget() = default;

    virtual bool     IsSameFile (std::span<const Byte> fileBytes) = 0;
    virtual Outcome  Write      (std::span<const Byte> bytes)     = 0;
};
