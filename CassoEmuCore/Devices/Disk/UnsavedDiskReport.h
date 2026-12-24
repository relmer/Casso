#pragma once

#include "Pch.h"

#include "OnlyInMemoryText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UnsavedDiskReport
//
//  A disk whose changes couldn't be saved to its file as Casso closed.
//  copyPath is the new file they were saved to, and is empty when the changes
//  are in no file. memory is No for a disk with guest writes, and otherwise
//  indicates why a disk with none was in no file.
//
////////////////////////////////////////////////////////////////////////////////

struct UnsavedDiskReport
{
    std::string  path;
    std::string  copyPath;
    MemoryOnly   memory = MemoryOnly::No;

    bool  IsSaved () const { return !copyPath.empty(); }
};
