#pragma once

#include "Pch.h"

#include "ISavedImageDrive.h"
#include "OnlyInMemoryText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UnsavedDiskReport
//
//  A disk whose changes couldn't be saved to its file as Casso closed.
//  copyPath is the new file they were saved to, and is empty when the changes
//  are in no file. memory is No for a disk with guest writes, and otherwise
//  indicates why a disk with none was in no file. reason is for a disk with a
//  new file.
//
////////////////////////////////////////////////////////////////////////////////

struct UnsavedDiskReport
{
    std::string      path;
    std::string      copyPath;
    MemoryOnly       memory = MemoryOnly::No;
    ImageMoveReason  reason = ImageMoveReason::FileChanged;
    bool             isCut  = true;     // for FileNewer: a replay failed

    bool  IsSaved () const { return !copyPath.empty(); }
};
