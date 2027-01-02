#pragma once

#include "Pch.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageBackup
//
//  A copy of a disk image beside it, saved before an editor's first write.
//  `now` is the local time for the copy's file name.
//
////////////////////////////////////////////////////////////////////////////////

class DiskImageBackup
{
public:
    static std::string  GetPath (const std::string & image, std::chrono::local_seconds now);
    static HRESULT      Save    (IDiskFileIo & io, const std::string & image, std::chrono::local_seconds now);
};
