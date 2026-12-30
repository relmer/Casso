#pragma once

#include "Pch.h"

#include "Core/ThreadOwnership.h"
#include "Devices/Disk/Store/DiskBay.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable
//
//  The fixed array of bays every store component works on, and the queries
//  that look across all of them.
//
//  One thread uses the bays at a time: the thread holding the table's
//  ThreadOwnership token, which starts as the constructing thread and passes
//  to the CPU thread while it runs.
//
////////////////////////////////////////////////////////////////////////////////

class DiskBayTable
{
public:
    static constexpr int  kSlotCount  = 8;
    static constexpr int  kDriveCount = 4;     // the Apple ///'s; an Apple II uses two

    DiskBayTable();

    static bool               IsValidBay              (int slot, int drive);

    DiskBay                 & GetBay                  (int slot, int drive);
    const DiskBay           & GetBay                  (int slot, int drive) const;

    bool                      IsFileInAnotherBay      (const string & path, int exceptSlot, int exceptDrive,
                                                       int & outSlot, int & outDrive) const;
    bool                      IsDirectoryInAnotherBay (const string & directory, int exceptSlot, int exceptDrive) const;

    //  The bay with this disk in it, or null when the disk has left it.
    DiskBay                 * FindBay                 (int slot, int drive, uint64_t imageId);
    DiskBay                 * FindImage               (uint64_t imageId);

    uint64_t                  TakeNextMediaId         ();
    uint64_t                  TakeNextQuestionId      ()       { return ++m_lastQuestionId; }

    //  Which medium a bay has, as DiskImage::GetImageId gives it, or zero for
    //  an empty bay.
    uint64_t                  GetMountedImageId       (int slot, int drive) const;

    //  Whether the machine has a drive at the bay. Every bay has a drive until
    //  SetDriveAttached detaches it. Safe on any thread.
    void                      SetDriveAttached        (int slot, int drive, bool attached);
    bool                      IsDriveAttached         (int slot, int drive) const;

    //  The token that says which thread may use the bays.
    ThreadOwnership         & GetOwnership            ()       { return m_ownership; }
    const ThreadOwnership   & GetOwnership            () const { return m_ownership; }

    //  Reverse execution keeps guest writes in memory while it records, and a
    //  replay re-runs a past the host already saw. The store's components
    //  check these before writing a file or taking up a changed one.
    void                      SetFlushHold            (bool isHeld)      { *m_isFlushHeld = isHeld; }
    bool                      IsFlushHeld             () const           { return *m_isFlushHeld; }
    void                      SetReplaying            (bool isReplaying) { m_isReplaying = isReplaying; }
    bool                      IsReplaying             () const           { return m_isReplaying; }

    //  The same flag, for the hard disk and 3.5-inch drives, which can be
    //  destroyed after the store.
    std::shared_ptr<const bool>  GetFlushHold         () const           { return m_isFlushHeld; }

    //  Called after a disk is mounted, ejected, swapped for a changed file, or
    //  has its write protection changed in its file, except during a replay.
    void                      SetMediaChangeListener  (std::function<void ()> listener) { m_mediaChangeListener = std::move (listener); }
    void                      NotifyMediaChanged      () const;

    //  Moves on every write to a bay's path, mount state, format, salvage
    //  verdict, image or write-protect cause, so an unmoved generation means
    //  no bay's status changed. Starts at 1, so the first publish builds the
    //  bay table.
    uint64_t                  GetStatusGeneration     () const { return m_statusGeneration; }
    void                      MarkStatusChanged       ()       { m_statusGeneration++; }

    //  Write-protect flags set on a mounted image without saving it: the
    //  user's setting, and the file's read-only and permission state.
    void                      SetUserWriteProtectFlag (int slot, int drive, bool isProtected);
    bool                      SetFileWriteProtect     (int slot, int drive, bool isReadOnly, bool hasNoPermission);

private:
    //  On the heap: the bays would fill most of the stack frame of a function
    //  with a store in it.
    std::unique_ptr<DiskBay[][kDriveCount]>  m_bays = std::make_unique<DiskBay[][kDriveCount]> (kSlotCount);

    uint64_t                 m_lastMediaId      = 0;
    uint64_t                 m_lastQuestionId   = 0;
    uint64_t                 m_statusGeneration = 1;
    std::function<void ()>   m_mediaChangeListener;
    std::shared_ptr<bool>    m_isFlushHeld      = std::make_shared<bool> (false);
    bool                     m_isReplaying      = false;
    ThreadOwnership          m_ownership;

    std::array<std::array<std::atomic<bool>, kDriveCount>, kSlotCount>  m_detached {};
};
