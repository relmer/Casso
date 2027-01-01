#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChange
//
//  One entry of a folder that was added, removed, written or renamed.
//
//  Kind::Unknown has no name: something in the folder changed, or the folder
//  itself was moved or deleted, and the folder has to be read again.
//
////////////////////////////////////////////////////////////////////////////////

struct FolderChange
{
    enum class Kind
    {
        Unknown,
        Added,
        Removed,
        Modified,
        Renamed,
    };

    Kind          kind = Kind::Unknown;
    std::wstring  name;
    std::wstring  oldName;      // before a rename
};
