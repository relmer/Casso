#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Disk/SavedImageHistory.h"
#include "Devices/Floppy35/ISony35Disk.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory
//
//  The disks that left a Sony35Drive while history is on, for a state from
//  before: an ejected disk, or the one a state load replaced. Each has the
//  drive's number for it and the ids of the keyframes it is in, in ascending
//  order.
//
////////////////////////////////////////////////////////////////////////////////

class Sony35DiskHistory
{
public:

    struct Entry
    {
        std::unique_ptr<ISony35Disk>        disk;
        uint64_t                            mediaId     = 0;
        std::vector<uint64_t>               keyframes;
        uint64_t                            fileVersion = 0;    // of its file, when the disk was last on it
        std::shared_ptr<const PackedImage>  packed;             // its image, packed by the last save or by the state it came from
    };

    //  Called for a disk that was released from its file: its path, and
    //  whether another program changed the file while the disk was on it.
    using ReleaseListener = std::function<void (const std::string & path, bool hasChanged)>;

    void  Add     (Entry && entry);
    bool  Has     (uint64_t mediaId) const;
    bool  TryTake (uint64_t mediaId, Entry & outEntry);

    //  Releases each disk that is in none of the keyframes with `ids`, which
    //  are in ascending order. Its file isn't written.
    void  Prune   (std::span<const uint64_t> ids, const ReleaseListener & onRelease);

    //  Drops the ids not in `ids`.
    static void  PruneKeyframes (std::vector<uint64_t> & keyframes, std::span<const uint64_t> ids);

    //  Moves the disks that are on their files to memory, which releases the
    //  files. A state load puts one here when the machine is before its
    //  insert, and once the machine is live there, a branch has the insert.
    void  ReleaseFiles (const ReleaseListener & onRelease);

    size_t  GetCount () const { return m_entries.size(); }
    size_t  GetBytes () const;

    //  The disks in the keyframes with `ids`, for a state file. In
    //  `ioKeyframeIds`, which has an element for each of those keyframes, a
    //  keyframe with one of the disks gets the disk's number. And a disk made
    //  from a saved one, in the keyframes that have its number. No version of
    //  its file is the disk's, so it goes back to the file only if the two
    //  have the same contents.
    HRESULT         Save    (std::span<const uint64_t> ids, std::vector<uint64_t> & ioKeyframeIds, std::vector<SavedImageHistory::RetainedDisk> & outSaved);
    static HRESULT  Restore (const SavedImageHistory::RetainedDisk & saved, uint64_t firstId, std::span<const uint64_t> keyframeIds, Entry & outEntry);

    //  The ids, from `firstId` on, of the keyframes that have `mediaId`; and
    //  the reverse, `mediaId` for each of `ids` that is in `keyframes`.
    static std::vector<uint64_t>  FindKeyframes (uint64_t mediaId, uint64_t firstId, std::span<const uint64_t> keyframeIds);
    static bool                   MarkKeyframes (uint64_t mediaId, std::span<const uint64_t> keyframes, std::span<const uint64_t> ids, std::vector<uint64_t> & ioKeyframeIds);

    HRESULT  CopyForReplay (std::vector<ReplayBlockMedia> & outCopies);
    HRESULT  MountCopies   (const std::vector<ReplayBlockMedia> & copies);

    //  A disk in memory made from a copy.
    static HRESULT  MakeDisk (const ReplayBlockMedia & copy, std::unique_ptr<ISony35Disk> & outDisk);

private:
    static HRESULT  MoveToMemory (std::unique_ptr<ISony35Disk> & disk);

    std::vector<Entry>  m_entries;
};
