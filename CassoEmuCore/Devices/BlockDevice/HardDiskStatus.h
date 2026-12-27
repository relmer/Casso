#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskStatus
//
//  A copy of one hard disk drive's image for display, with the drive's
//  address as MachineStorage::AttachHardDisk takes it. It has no reference
//  into the drive, so a copy remains valid after the image is replaced. A
//  SCSI ID with no drive has an entry too, with no image.
//
////////////////////////////////////////////////////////////////////////////////

struct HardDiskStatus
{
    int          slot             = 0;
    int          drive            = 0;
    bool         hasImage         = false;
    std::string  path;
    bool         isWriteProtected = false;

    //  The image's 512-byte blocks, or 0 with no image.
    uint32_t     imageBlocks      = 0;

    //  The blocks of a ProFile or Sider drive at its geometry, and 0 for a
    //  SCSI drive, whose size is its image's.
    uint32_t     capacityBlocks   = 0;

    bool  operator== (const HardDiskStatus &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskActivity
//
//  Whether one hard disk's lamp is lit at one instant, by DriveLamp's rule.
//
////////////////////////////////////////////////////////////////////////////////

struct HardDiskActivity
{
    bool  isBusy = false;

    bool  operator== (const HardDiskActivity &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskSample
//
//  Every hard disk drive of a machine at one instant. The two lists have the
//  same order.
//
////////////////////////////////////////////////////////////////////////////////

struct HardDiskSample
{
    std::vector<HardDiskStatus>    drives;
    std::vector<HardDiskActivity>  activity;
};
