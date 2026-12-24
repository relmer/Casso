#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/ImageIdentity.h"

struct PackedImage;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageHistory
//
//  What a saved history's keyframes refer to outside them, for the machine's
//  hard disks and its 3.5-inch drives, each in MachineStorage's order: the disk
//  in the drive, and the disks that left it and are in a keyframe.
//
//  A hard disk has the version of its write log now and at each keyframe, in
//  the order of the segments, 0 for a keyframe it isn't in, and the log as
//  BlockWriteLog::Export writes it. A 3.5-inch drive has its number for each
//  disk, and the number of the disk in it at each keyframe.
//
//  A disk's paths are every one it had, from the first, which its keyframes
//  have, to the latest.
//
////////////////////////////////////////////////////////////////////////////////

struct SavedImageHistory
{
    using Paths    = std::vector<std::string>;
    using PathTest = std::function<bool (const std::string & path)>;

    //  The write log of a hard disk.
    struct WriteLog
    {
        uint64_t               version = 0;
        std::vector<uint64_t>  keyframeVersions;
        std::vector<Byte>      log;
    };

    //  A disk that isn't in the drive now: its image as it was when it was
    //  attached, a WOZ image's as last read or written, and a hard disk's file
    //  when the disk was last on it. The identity isn't set for a file
    //  another program changed.
    struct RetainedDisk
    {
        Paths                               paths;
        WriteProtectInfo                    protect;
        ImageIdentity                       identity;
        bool                                isWoz   = false;
        std::shared_ptr<const PackedImage>  image;
        uint64_t                            mediaId = 0;    // a 3.5-inch drive's number for it
        WriteLog                            writes;         // a hard disk's
    };

    struct HardDisk
    {
        Paths                      paths;       // empty for an empty drive
        WriteLog                   writes;
        std::vector<RetainedDisk>  retained;
    };

    struct Floppy35
    {
        Paths                      paths;       // empty for an empty drive
        uint64_t                   mediaId = 0;
        std::vector<uint64_t>      keyframeIds;
        std::vector<RetainedDisk>  retained;
    };

    std::vector<HardDisk>  hardDisks;
    std::vector<Floppy35>  floppies35;

    //  The paths a disk had before `path`, its path now. The disk can be saved
    //  to a new file between the save of its history and that of its state, or
    //  as the state loads, and then every saved path is an earlier one.
    static Paths  GetFormerPaths (const Paths & paths, const std::string & path)
    {
        Paths  former = paths;



        if (!former.empty() && former.back() == path)
        {
            former.pop_back();
        }

        return former;
    }
};
