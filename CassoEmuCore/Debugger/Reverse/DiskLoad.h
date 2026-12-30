#pragma once

#include "Pch.h"

struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLoad
//
//  A disk image going into a drive or coming out of it, for the disk log. An
//  input journal has it as a DiskLoaded record with the image file's path. A
//  replay does nothing for one, since the keyframe taken there has the disks.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskLoad
{
    enum class Drive : uint8_t
    {
        Floppy525,
        Floppy35,
        Scsi,
        ProFile,
        Sider,
    };

    Drive        type     = Drive::Floppy525;
    int          slot     = 0;
    int          drive    = 0;         // from 0; a SCSI drive's ID
    bool         isLoaded = false;     // false for a disk that came out
    std::string  path;

    uint16_t     GetDetail () const;

    //  False for a record of another kind.
    static bool  TryRead   (const InputRecord & record, DiskLoad & outLoad);

private:
    static constexpr int       kSlotShift = 8;
    static constexpr int       kTypeShift = 1;
    static constexpr uint16_t  kTypeMask  = 0x7F;
    static constexpr uint16_t  kLoaded    = 1;
};
