#pragma once

#include "Pch.h"

#include "Core/ThreadOwnership.h"
#include "Devices/Disk/BayChange.h"
#include "Devices/Disk/BayStatus.h"
#include "Devices/Disk/ClientWorkQueue.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskIoQueue.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/ChangeInbox.h"
#include "Devices/Disk/Store/BayWatchRegistry.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskChangesInFlight.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskMounter.h"
#include "Devices/Disk/Store/DiskSalvager.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/Store/RetainedMedia.h"
#include "Devices/Disk/Store/WriteEndQueue.h"

class IDiskFileIo;
class IImageWatcher;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore
//
//  Mount/Eject coordinator. Owns the DiskImage instances mounted across
//  every (slot, drive) pair, and the components that work on them:
//
//      DiskBayTable           the bays themselves, and the thread token
//      BayFileAccess          every read, stat and write of a file
//      DiskMounter            mounts from a file, from bytes, or from a state
//      DiskFlusher            writing dirty images back
//      DiskSalvager           salvaged copies of damaged disks
//      ExternalChangeMonitor  changes made to an image's file outside Casso
//      ExternalChangeActions  what such a change leads to
//      BayWatchRegistry       the folder watches behind the monitor
//      RetainedMedia          disks kept in memory after they leave a bay
//
//  Auto-flush invariants (FR-025):
//      Eject(slot, drive) -- flush dirty image, then release.
//      FlushAll()         -- flush every dirty mount; called on machine
//                            switch and on emulator exit / PowerCycle.
//      SoftReset()        -- flush dirty, without unmounting, unless the
//                            reverse-execution hold or a replay is in force.
//      PowerCycle()       -- unmount everything (auto-flush each).
//
//  One thread uses the store at a time: the thread with its ThreadOwnership
//  token, which starts as the constructing thread and passes to the CPU
//  thread while it runs. Every public member checks it, except
//  ExternalChangeMonitor::NoteExternalChange, SetDriveAttached and
//  IsDriveAttached, which any thread may call, and GetThreadOwnership, which
//  returns the token itself.
//
////////////////////////////////////////////////////////////////////////////////

class DiskImageStore : private IBayRepoint, private IBayLifecycle, private IDriveBlock, private IBayChangeEvents
{
public:
    using EjectDone = IBayLifecycle::EjectDone;
    using MountDone = DiskMounter::MountDone;

    DiskImageStore();

    //  The token that indicates which thread may use the store, shared with
    //  every drive wired to it.
    ThreadOwnership           & GetThreadOwnership        ()       { return m_bays.GetOwnership(); }
    const ThreadOwnership     & GetThreadOwnership        () const { return m_bays.GetOwnership(); }

    HRESULT                     Mount                     (int slot, int drive, const string & path);
    HRESULT                     MountFromBytes            (int slot, int drive, const string & virtualPath,
                                                           DiskFormat fmt, const vector<Byte> & bytes);

    //  The same two mounts, reporting why a refusal happened. The diagnosis is
    //  set to None on success.
    HRESULT                     Mount                     (int slot, int drive, const string & path,
                                                           MountDiagnosis & outDiagnosis);
    HRESULT                     MountFromBytes            (int slot, int drive, const string & virtualPath,
                                                           DiskFormat fmt, const vector<Byte> & bytes,
                                                           MountDiagnosis & outDiagnosis);

    //  Mount and Eject with their file work on the I/O queue: done runs when
    //  it is over, on the store's thread. The overloads without done return
    //  once it has run.
    void                        Mount                     (int slot, int drive, const string & path, MountDone done);
    void                        Eject                     (int slot, int drive, EjectDone done) override;
    void                        Eject                     (int slot, int drive);
    void                        SoftReset                 ();
    void                        PowerCycle                ();

    //  A machine state's disk back in its bay, built from the bytes the state
    //  has rather than read from path. savedIdentity is the file's identity at
    //  the save, or a default one for an older state (see DiskMounter).
    HRESULT                     MountRestored             (int slot, int drive, const string & path,
                                                           DiskFormat fmt, const vector<Byte> & bytes,
                                                           const ImageIdentity & savedIdentity = ImageIdentity(),
                                                           bool hasUnflushedWrites = false);

    //  Reverse execution keeps guest writes in memory while it records: the
    //  disk is machine state then, and the file is written only by an eject,
    //  a machine switch, exit or an explicit save. Commit writes every bay as
    //  it is now, or fails with the machine behind live; discard reloads every
    //  bay that has unsaved writes from its file.
    void                        SetFlushHold              (bool isHeld);
    bool                        IsFlushHeld               () const;
    std::shared_ptr<const bool> GetFlushHold              () const;
    bool                        HasUnsavedWrites          () const;
    int                         CountUnsavedDisks         () const;
    HRESULT                     CommitHeldWrites          ();
    HRESULT                     DiscardHeldWrites         ();

    //  Set while a replay re-runs history. No flush of any kind and no reload
    //  of a changed file happens then: the replay is recomputing a past the
    //  host already saw, and the host file is never written from it.
    void                        SetReplaying              (bool isReplaying);
    bool                        IsReplaying               () const;

    //  Which medium a bay has, as DiskImage::GetImageId gives it, or zero for
    //  an empty bay. A machine snapshot records these, and loading one puts
    //  the same media back in the same bays.
    uint64_t                    GetMediaId                (int slot, int drive) const;

    //  With retention on, a disk that leaves a bay is kept in memory, with
    //  any unsaved writes, so a snapshot taken while it was in the drive can
    //  put it back. Turning retention off releases every kept disk.
    void                        SetMediaRetention         (bool isOn);
    bool                        IsRetainingMedia          () const;
    size_t                      GetRetainedMediaCount     () const;

    //  Whether SeatMedia could put mediaId in the bay, and putting it there:
    //  the bay's current disk is kept (or dropped, without retention) and the
    //  kept disk with that identity takes its place. Zero empties the bay.
    //  Nothing is flushed and nothing is reported as a bay change.
    bool                        CanSeatMedia              (int slot, int drive, uint64_t mediaId) const;
    HRESULT                     SeatMedia                 (int slot, int drive, uint64_t mediaId, bool & outChanged);

    //  Emits the bay change that took a bay from previousMediaId to the disk
    //  it has now, after SeatMedia, which emits none. A bay with the same
    //  disk emits nothing.
    void                        ReportSeatedMedia         (int slot, int drive, uint64_t previousMediaId);

    //  Drops kept disks that left their bay before oldestPosition, which no
    //  snapshot in history can contain.
    void                        PruneRetainedMedia        (uint64_t oldestPosition);

    //  The machine's instruction count, which stamps when a disk left its bay.
    void                        SetPositionSource         (const uint64_t * source);
    uint64_t                    GetPosition               () const;

    //  Called after a disk is mounted, ejected, swapped for a changed file, or
    //  has its write protection changed in its file: the change reverse
    //  execution records as a boundary in history. Not called while
    //  replaying, nor for SeatMedia.
    void                        SetMediaChangeListener    (std::function<void ()> listener);
    void                        NotifyMediaChanged        () const;

    DiskFlusher               & GetFlusher                ();
    DiskSalvager              & GetSalvager               ();
    ExternalChangeActions     & GetChangeActions          ();
    ExternalChangeMonitor     & GetChangeMonitor          ();
    WriteEndQueue             & GetWriteEndQueue          ();

    DiskImage                 * GetImage                  (int slot, int drive);

    //  The image the drive reads: the bay's, or none while an eject's save
    //  has the disk out of the drive.
    DiskImage                 * GetImageInDrive           (int slot, int drive);

    //  Moves on every change of a bay's disk and every restored machine
    //  state, so a viewer knows to analyze the disk again.
    uint64_t                    GetViewerMediaId          (int slot, int drive) const;
    bool                        IsMounted                 (int slot, int drive) const;
    const string              & GetSourcePath             (int slot, int drive) const;

    //  Whether the machine has a drive at the bay: a Disk II connector with a
    //  drive on it, or the //c's disk port with a Disk IIc. A mount into a
    //  bay with no drive fails with MountFailure::NoDrive. Every bay has a
    //  drive until SetDriveAttached detaches it. Safe on any thread.
    void                        SetDriveAttached          (int slot, int drive, bool attached);
    bool                        IsDriveAttached           (int slot, int drive) const;

    //  Set once at mount. Free to call: no decoding.
    bool                        IsSalvageOffered          (int slot, int drive) const;

    //  A machine state was restored and a mounted disk's tracks may have
    //  changed under it (FR-069).
    void                        NoteStateRestored         (int slot, int drive);

    //  One mounted image's backing path with its bay.
    struct MountedSource
    {
        string  path;
        int     slot  = 0;
        int     drive = 0;
    };

    std::vector<MountedSource>  GetMountedSourcePaths     () const;

    //  One bay's status for display, built on the thread with the store's
    //  token. The generation moves on every write to a bay's path, mount
    //  state, format, salvage verdict, image or write-protect cause, so an
    //  unmoved generation means no bay's status changed.
    BayStatus                   GetBayStatus              (int slot, int drive) const;
    uint64_t                    GetStatusGeneration       () const;
    void                        MarkStatusChanged         ();

    //  Write-protect flags set on the mounted image without saving it: the
    //  user's setting, and the file's read-only and permission state.
    void                        SetUserWriteProtectFlag   (int slot, int drive, bool isProtected);
    void                        SetFileWriteProtect       (int slot, int drive, bool isReadOnly, bool hasNoPermission);

    //  The user's write-protect setting, from a command. Protecting saves the
    //  disk first, because a protected disk is never saved; after a failed
    //  save the disk is writable, with its writes.
    HRESULT                     SetUserWriteProtect       (int slot, int drive, bool isProtected);
    void                        SetUserWriteProtect       (int slot, int drive, bool isProtected, std::function<void (HRESULT)> done);

    //  Null for an out-of-range bay.
    MountedImageState         * GetSharedState            (int slot, int drive);
    const MountedImageState   * GetSharedState            (int slot, int drive) const;

    //  Where the store's file I/O runs, the inline queue when null. The queue
    //  is the caller's and must outlive the store's use of it.
    void                        SetIoQueue                (IDiskIoQueue * queue);

    //  Applies the results of finished file I/O, on the thread with the
    //  store's token. During a replay they wait for the end of it.
    void                        DrainIo                   ();

    //  Finishes the inserts in progress, or cancels one that takes longer than a
    //  mount that waits. For a machine switch and a state load, ahead of
    //  anything that reads the drives or replaces the disks in them.
    void                        FinishDiskChanges         ();

    //  For a change that a caller makes in several steps of file work.
    DiskChangesInFlight       & GetChangesInFlight        ()       { return m_changes; }

    //  The queue the store's file work runs on, for a caller whose file work
    //  goes with a disk operation and is to run in order with it.
    IDiskIoQueue              & GetIoQueue                ();

    //  Whether the store's work in progress is for a debugger client.
    ClientWorkQueue           & GetClientWork             ()       { return m_clientWork; }
    const ClientWorkQueue     & GetClientWork             () const { return m_clientWork; }

    //  The fields of DiskStoreHooks, one setter each. SetFileBacked (false) is
    //  for a store whose disks have no file to save to, such as a scratch
    //  machine's: its saves write nothing and clear the dirty bits.
    void                        SetFlushSink              (DiskStoreHooks::FlushSink sink);
    void                        SetImageReader            (DiskStoreHooks::ImageReader reader);
    void                        SetIdentityReader         (DiskStoreHooks::IdentityReader reader);
    void                        SetImageWatcher           (IImageWatcher * watcher);
    void                        SetFileIo                 (IDiskFileIo * fileIo);
    void                        SetCopyFolder             (const string & folder);
    void                        SetFileBacked             (bool isFileBacked);
    void                        SetMachineName            (const string & name);
    void                        SetMachineRestartCallback (std::function<void ()> cb);
    void                        SetChangeReportSink       (DiskStoreHooks::ReportSink sink);
    void                        SetAskSink                (DiskStoreHooks::AskSink sink);
    void                        SetRescueSink             (DiskStoreHooks::RescueSink sink);
    void                        SetBayChangeSink          (DiskStoreHooks::BayChangeSink sink);
    void                        SetDiskLoadSink           (DiskStoreHooks::DiskLoadSink sink);
    void                        SetBayMovedSink           (DiskStoreHooks::BayMovedSink sink);
    void                        SetLostWriteSink          (DiskStoreHooks::LostWriteSink sink);
    void                        SetQuestionOverSink       (DiskStoreHooks::QuestionOver sink);
    void                        SetInsertSink             (DiskStoreHooks::InsertSink sink);
    void                        SetDriveWriting           (DiskStoreHooks::DriveWriting isDriveWriting);
    void                        SetDecisionSink           (DiskStoreHooks::DecisionSink sink);
    void                        SetFileChangeSink         (DiskStoreHooks::FileChangeSink sink);
    void                        SetClock                  (std::function<int64_t ()> clock);
    void                        SetTimestampSource        (std::function<time_t ()> source);

private:
    using Entry = DiskBay;

    //  How long a caller that uses a result before it returns waits for it.
    static constexpr DWORD  s_kSyncIoTimeoutMs = 30000;

    HRESULT                     RepointBayToFile            (int slot, int drive, const string & newPath,
                                                             const ImageIdentity & identity) override;
    void                        EjectLostImage              (int slot, int drive) override;
    void                        InsertAfterDiscard          (int slot, int drive, const string & path) override;
    HRESULT                     MountExternallyModifiedDisk (int slot, int drive, const vector<Byte> & bytes,
                                                             const ImageIdentity & identity) override;

    //  Every path that changes a bay calls this, so the door and its sounds
    //  follow every change.
    void                        EmitBayChange               (int slot, int drive, BayChange change) override;
    void                        EmitDiskLoad                (int slot, int drive, BayChange change);

    //  Eject's step after the save, and the disk out of the drive while an
    //  eject's save or a conflict's copy runs.
    void                        FinishEject                 (int slot, int drive, uint64_t imageId, HRESULT hr);
    void                        TakeOutOfDrive              (int slot, int drive) override;
    void                        PutBackInDrive              (int slot, int drive) override;

    //  Returns once isDone is set, for a caller that uses the result.
    HRESULT                     WaitForIo                   (const bool & isDone);

    DiskStoreHooks              m_hooks;
    DiskBayTable                m_bays;
    InlineDiskIoQueue           m_inlineQueue;
    ClientWorkQueue             m_clientWork     { m_inlineQueue };
    BayFileAccess               m_files          { m_hooks };
    DiskSalvager                m_salvager       { m_bays, m_hooks, m_files };
    ChangeInbox                 m_changeInbox;
    BayQuestionPoster           m_questions      { m_bays, m_hooks };
    WriteEndQueue               m_writeEnds      { m_bays, m_hooks };
    DiskChangesInFlight         m_changes        { m_bays, m_hooks, m_writeEnds };
    DiskFlusher                 m_flusher        { m_bays, m_hooks, m_files, m_changeInbox, m_questions, *this, m_writeEnds, m_media, m_changes };
    ExternalChangeActions       m_changeActions  { m_bays, m_hooks, m_files, m_flusher, m_questions, *this, *this, *this, m_writeEnds };
    ExternalChangeMonitor       m_changeMonitor  { m_bays, m_hooks, m_files, m_flusher, m_changeInbox, m_questions, m_changeActions, *this, m_writeEnds };
    BayWatchRegistry            m_watches        { m_bays, m_hooks, m_changeMonitor };
    RetainedMedia               m_media          { m_bays, m_watches, *this };
    DiskMounter                 m_mounter        { m_bays, m_hooks, m_files, m_flusher, m_salvager, m_watches, m_media, m_changeMonitor, *this, *this, m_writeEnds, m_questions, m_changes };
    string                      m_emptyPath;
};
