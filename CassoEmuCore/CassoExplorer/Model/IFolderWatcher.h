#pragma once

#include "Pch.h"

#include "Core/FolderChange.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IFolderWatcher
//
//  Changes in a folder, without knowing how the platform reports them.
//
//  Each change specifies the entry where the platform does, so a browser can
//  update that one rather than read the folder again. An unknown change means
//  the folder has to be read.
//
//  A FOLDER THAT CANNOT BE WATCHED IS NOT AN ERROR. A share that refuses is a
//  state to degrade into: what is shown was true when it was read, and the
//  next navigation reads it again.
//
////////////////////////////////////////////////////////////////////////////////

class IFolderWatcher
{
public:

    //  The changes in `directory`, oldest first and never none. Called from
    //  whatever thread the implementation uses, so a handler does no work
    //  beyond recording.
    using Callback = std::function<void (const std::wstring & directory, const std::vector<FolderChange> & changes)>;

    virtual ~IFolderWatcher () = default;

    //  Begin reporting changes in this folder. False where it cannot be
    //  watched, including where the implementation is already watching as
    //  many as it can.
    virtual bool  Watch (const std::wstring & directory, Callback callback) = 0;

    //  Stop reporting. Safe for a folder that was never watched.
    virtual void  Unwatch (const std::wstring & directory) = 0;

    //  Whether the watch on a folder has an open handle on it, so that Windows
    //  fails a move of any folder above it.
    virtual bool  HasOpenHandle (const std::wstring & directory) const = 0;
};
