#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskFileIo.h"

class ISavedImageDrive;
class MachineStorage;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageChangeMonitor
//
//  Finds a hard disk's or 3.5-inch disk's file that another program changed
//  while the machine runs, as ExternalChangeMonitor does for the 5.25-inch
//  drive bays. The files' sizes and times are read once a second.
//
//  A changed file is never written. Once it has been the same for a second,
//  the disk comes off it: to a new file beside it when it has writes the file
//  doesn't, or else to memory. MachineStorage's image listener is then called,
//  for the prompt. A file with the disk's contents has no prompt.
//
//  A disk whose writes couldn't be written to a file that is the same is
//  written once more after a second, and then reported, once until a flush
//  succeeds.
//
//  After a fork or a switch in history, a disk can be older than its file. It
//  is saved to a new file beside it once the guest writes to it.
//
////////////////////////////////////////////////////////////////////////////////

class ImageChangeMonitor
{
public:
    static constexpr int64_t  kPollMs   = 1000;
    static constexpr int64_t  kSettleMs = 1000;

    explicit ImageChangeMonitor (MachineStorage & storage) : m_storage (storage) {}

    //  Checks only the disks with writes their files don't have, for a session
    //  that doesn't pick up other programs' changes.
    void  SetPendingOnly (bool isPendingOnly) { m_isPendingOnly = isPendingOnly; }

    //  On the thread that owns the machine, while it is live. Does nothing
    //  until kPollMs after the last check.
    void  Check          (int64_t nowMs);

private:
    //  A drive's disk whose file changed, with the file as last read.
    struct Change
    {
        bool         isHardDisk = false;
        int          slot       = 0;
        int          drive      = 0;
        std::string  path;
        bool         hasFile    = false;
        FileStamp    stamp;
        int64_t      sinceMs    = 0;
        bool         isReported = false;
    };

    //  A drive's disk whose last flush failed.
    struct FailedFlush
    {
        bool         isHardDisk = false;
        int          slot       = 0;
        int          drive      = 0;
        std::string  path;
        bool         isReported = false;
    };

    void  CheckDrive     (ISavedImageDrive & drive, bool isHardDisk, int slot, int index, int64_t nowMs);
    void  CheckFlush     (ISavedImageDrive & drive, bool isHardDisk, int slot, int index);
    void  CheckOlderDisk (ISavedImageDrive & drive, bool isHardDisk, int slot, int index);
    void  Report         (ISavedImageDrive & drive, const Change & change);

    MachineStorage          & m_storage;
    std::vector<Change>       m_changes;
    std::vector<FailedFlush>  m_failedFlushes;
    int64_t                   m_nextMs        = 0;
    bool                      m_isPendingOnly = false;
};
