#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IReplayMedia.h"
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
        std::unique_ptr<ISony35Disk>  disk;
        uint64_t                      mediaId     = 0;
        std::vector<uint64_t>         keyframes;
        bool                          isWritten   = false;      // since the first of them
        uint64_t                      fileVersion = 0;          // of its file, when the disk was last on it
    };

    //  Called for a disk that was released from its file: its path, and
    //  whether another program changed the file while the disk was on it.
    using ReleaseListener = std::function<void (const std::string & path, bool hasChanged)>;

    void  Add     (Entry && entry);
    bool  Has     (uint64_t mediaId) const;
    bool  TryTake (uint64_t mediaId, Entry & outEntry);

    //  Releases each disk that is in none of the keyframes with `ids`, which
    //  are in ascending order.
    void  Prune   (std::span<const uint64_t> ids);

    //  Drops the ids not in `ids`.
    static void  PruneKeyframes (std::vector<uint64_t> & keyframes, std::span<const uint64_t> ids);

    //  Moves the disks that are on their files to memory, which releases the
    //  files. A state load puts one here when the machine is before its
    //  insert, and once the machine is live there, a branch has the insert.
    void  ReleaseFiles (const ReleaseListener & onRelease);

    size_t  GetCount () const { return m_entries.size(); }
    size_t  GetBytes () const;

    HRESULT  CopyForReplay (std::vector<ReplayBlockMedia> & outCopies);
    HRESULT  MountCopies   (const std::vector<ReplayBlockMedia> & copies);

    //  A disk in memory made from a copy.
    static HRESULT  MakeDisk (const ReplayBlockMedia & copy, std::unique_ptr<ISony35Disk> & outDisk);

private:
    static HRESULT  MoveToMemory (std::unique_ptr<ISony35Disk> & disk);

    std::vector<Entry>  m_entries;
};
