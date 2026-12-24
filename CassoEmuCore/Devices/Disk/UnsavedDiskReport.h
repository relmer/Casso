#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UnsavedDiskReport
//
//  A disk whose changes couldn't be saved to its file as Casso closed.
//  copyPath is the new file they were saved to, and is empty when the changes
//  are in no file.
//
////////////////////////////////////////////////////////////////////////////////

struct UnsavedDiskReport
{
    std::string  path;
    std::string  copyPath;

    bool  IsSaved () const { return !copyPath.empty(); }
};
