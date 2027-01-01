#pragma once

#include "Pch.h"

#include "Ui/Scene/DeskDrivePlan.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLabel
//
//  What a drive is called on the drive bar and in its tip on the desk: two
//  lines, its name, and its form factor and capacity. A Disk II is numbered
//  as DOS numbers it, or has its slot and drive on a machine with two Disk II
//  cards; an HD20SC's name has its SCSI ID. A 3.5-inch drive or
//  ProFile has its ProDOS slot and drive added when `numbered`, for a class
//  with two of the same kind.
//
////////////////////////////////////////////////////////////////////////////////

class DriveLabel
{
public:
    //  `diskBlocks` is the mounted disk's or image's size, 0 for none;
    //  `capacityBlocks` is a ProFile's or Sider's fixed size.
    static std::wstring  GetTitle   (const DeskDrive & drive, bool numbered);

    //  A drive's menu title with its slot and drive added, for a machine with
    //  two drives of the same title. A hard disk whose title has its SCSI ID
    //  or drive number gets only the slot.
    static std::wstring  AddAddress (const std::wstring & title, const DeskDrive & drive);

    //  The slot the guest sees the drive in: slot 5 for a //c's own drives.
    static int           GetSlot    (const DeskDrive & drive);
    static std::wstring  GetDetail  (DeskDriveModel model, uint32_t diskBlocks, uint32_t capacityBlocks);
    static std::wstring  FormatSize (uint32_t blocks);

    //  A hard drive's size: a Sider's as it was sold, 10 MB or 20 MB, and
    //  any other's from FormatSize.
    static std::wstring  FormatDriveSize (DeskDriveModel model, uint32_t blocks);

    //  A drive's line under its disk's name on the desk: its label, if it
    //  has one, then its model and size, as "SCSI-6: Hard disk 20SC (32MB)".
    //  A 3.5-inch drive's size is its disk's when a smaller disk is in it,
    //  and a hard disk's is its image's.
    static std::wstring  GetCaption (const DeskDrive & drive, bool numbered, uint32_t diskBlocks, uint32_t capacityBlocks);

    //  A desk drive's tip: its two lines, then its image's name, or "No disk"
    //  ("No image" for a hard disk), then whether the image is write-protected.
    static std::wstring  GetTip     (const std::wstring & title,
                                     const std::wstring & detail,
                                     const std::wstring & imageName,
                                     bool                 isHardDisk,
                                     bool                 isWriteProtected);

private:
    static std::wstring  GetDiskIiTitle (const DeskDrive & drive);
    static std::wstring  GetDisk2cTitle (const DeskDrive & drive);
};
