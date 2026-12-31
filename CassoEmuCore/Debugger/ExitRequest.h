#pragma once

#include "Pch.h"

#include "SavedStateChoice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UnsavedDisksChoice
//
//  What EXIT does with a disk whose changes can't be saved to its file.
//
////////////////////////////////////////////////////////////////////////////////

enum class UnsavedDisksChoice
{
    //  Saves the disk to a new file. Casso stays open when that fails too.
    Copy,

    //  Closes, and the changes are lost.
    Discard,

    //  Casso stays open, and no new file is written.
    Fail,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExitRequest
//
//  EXIT's choices for the close it starts. Without a saved-state choice the
//  launch's applies. With an unsaved-disks choice no dialog about a disk opens;
//  without one the dialogs of File > Exit open.
//
////////////////////////////////////////////////////////////////////////////////

struct ExitRequest
{
    std::optional<SavedStateChoice>    savedState;
    std::optional<UnsavedDisksChoice>  unsavedDisks;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExitOutcome
//
//  Whether the close was started. `problem` is the reason when it wasn't, and
//  `lines` has the disks saved to a new file or not saved at all.
//
////////////////////////////////////////////////////////////////////////////////

struct ExitOutcome
{
    std::string               problem;
    std::vector<std::string>  lines;

    bool  IsClosing () const { return problem.empty(); }
};
