#pragma once

#include "Pch.h"

#include "Debugger/Reverse/DiskLoad.h"
#include "Devices/Disk/ExternalChangePolicy.h"

struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileChange
//
//  A change to the image file of a disk in a drive by another program, and what
//  Casso did about it, for the disk log. An input journal has it as a
//  DiskFileChanged record, whose text is the file's modified time, eight bytes
//  with the low one first, and its path. A replay does nothing for one.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskFileChange
{
    DiskLoad::Drive  type     = DiskLoad::Drive::Floppy525;
    int              slot     = 0;
    int              drive    = 0;         // from 0; a SCSI drive's ID
    ChangeAction     action   = ChangeAction::Ignore;
    uint64_t         modified = 0;         // a FILETIME, or 0 for a file that is gone
    std::string      path;

    //  The record's value, detail, and payload.
    void         Write   (InputRecord & outRecord) const;

    //  False for a record of another kind, and for a text too short to have a
    //  time.
    static bool  TryRead (const InputRecord & record, DiskFileChange & outChange);

private:
    static constexpr int   kTypeShift = 4;
    static constexpr Byte  kDriveMask = 0x0F;
};
