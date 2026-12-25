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
//  drive's number for it and the history positions it entered and left the
//  drive at.
//
////////////////////////////////////////////////////////////////////////////////

class Sony35DiskHistory
{
public:
    //  The ejectedAt of a disk that is in the drive at the end of
    //  history.
    static constexpr uint64_t  kLatest = UINT64_MAX;

    struct Entry
    {
        std::unique_ptr<ISony35Disk>  disk;
        uint64_t                      mediaId     = 0;
        uint64_t                      insertedAt  = 0;
        uint64_t                      ejectedAt   = kLatest;
        uint64_t                      fileVersion = 0;          // of its file, when the disk was last on it
    };

    //  Called for a disk that was released from its file: its path, and
    //  whether another program changed the file while the disk was on it.
    using ReleaseListener = std::function<void (const std::string & path, bool hasChanged)>;

    void  Add     (Entry && entry);
    bool  Has     (uint64_t mediaId) const;
    bool  TryTake (uint64_t mediaId, Entry & outEntry);
    void  Clear   () { m_entries.clear(); }

    //  Releases each disk that was in the drive only outside the history from
    //  `oldest` to `newest`.
    void  Prune   (uint64_t oldest, uint64_t newest);

    //  Releases the disks that are on their files. A state load puts one here
    //  when the machine is before its insert, and once the machine is live
    //  there, the insert is not in history.
    void  ReleaseFiles (const ReleaseListener & onRelease);

    size_t  GetCount () const { return m_entries.size(); }
    size_t  GetBytes () const;

    HRESULT  CopyForReplay (std::vector<ReplayBlockMedia> & outCopies);
    HRESULT  MountCopies   (const std::vector<ReplayBlockMedia> & copies);

    //  A disk in memory made from a copy.
    static HRESULT  MakeDisk (const ReplayBlockMedia & copy, std::unique_ptr<ISony35Disk> & outDisk);

private:
    std::vector<Entry>  m_entries;
};
