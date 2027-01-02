#pragma once

#include "Pch.h"

#include "Devices/Disk/ImageIdentity.h"

struct PackedImage;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageKind
//
//  The drive an image in a machine state was in, and what its bytes are:
//  blocks in ProDOS order, or a WOZ file. The values are in state files.
//
////////////////////////////////////////////////////////////////////////////////

enum class SavedImageKind : Byte
{
    HardDisk       = 0,
    Floppy35Blocks = 1,
    Floppy35Woz    = 2,
    Count          = 3,
};





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImage
//
//  A hard disk's or 3.5-inch drive's whole image in a machine state: the
//  drive, the image file's path, and the image as it was when it was
//  attached. The blocks or tracks written since then are in the machine's
//  state. Also the size and time of the file when the machine last read or
//  wrote it, and whether the disk had writes the file didn't.
//
//  `slot` and `drive` are a hard disk's as MachineStorage::AttachHardDisk
//  takes them, and a 3.5-inch drive's as MachineStorage::FindFloppy35 does.
//
////////////////////////////////////////////////////////////////////////////////

struct SavedImage
{
    SavedImageKind                      kind               = SavedImageKind::HardDisk;
    int                                 slot               = 0;
    int                                 drive              = 0;
    std::string                         path;
    ImageIdentity                       identity;
    bool                                isLocked           = false;    // the image's write-protect flag
    bool                                hasUnflushedWrites = false;
    std::shared_ptr<const PackedImage>  image;
};
