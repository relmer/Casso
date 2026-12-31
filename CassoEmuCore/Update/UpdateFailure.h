#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateFailure
//
//  Why a check or an update did not succeed, for the message the user sees.
//  None on success. RestoreFailed means an install failed AND putting the
//  old copy back failed too, the one outcome that leaves the folder mixed.
//
//  The values from DiskNotSaved on are for an update that is ready to install and declined,
//  because the machine's disks have to be in files first. DiskNotSaved means
//  the writes of a disk are in no file. MachineNotLive means the machine didn't
//  return to live in time, and MachineNotStopped that the CPU thread didn't
//  stop in time. InspectorEdits means a disk inspector window has edits that
//  aren't saved.
//
//  A value can be in the preferences file, so add a new one at the end.
//
////////////////////////////////////////////////////////////////////////////////

enum class UpdateFailure
{
    None,
    Network,
    RateLimited,
    BadData,
    NoAsset,
    DigestMismatch,
    NotOfficial,
    FolderNotWritable,
    OtherInstanceRunning,
    InstallFailed,
    RestoreFailed,
    DiskNotSaved,
    MachineNotLive,
    MachineNotStopped,
    InspectorEdits,
};
