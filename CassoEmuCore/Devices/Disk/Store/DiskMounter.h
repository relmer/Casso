#pragma once

#include "Pch.h"

#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/Store/DiskBay.h"
#include "Devices/Disk/Store/DiskChangesInFlight.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"

class  BayFileAccess;
class  BayQuestionPoster;
class  BayWatchRegistry;
class  DiskBayTable;
class  DiskSalvager;
class  RetainedMedia;
class  WriteEndQueue;
struct DiskStoreHooks;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter
//
//  The disk store's mounts: from a file or from bytes, over an empty bay or
//  over a disk, and a machine state's disk put back. The read, the save of
//  the disk in the bay and the stat of a remounted file run on the store's
//  I/O queue, and each step continues in the one before's completion.
//
////////////////////////////////////////////////////////////////////////////////

class DiskMounter
{
public:
    using Entry     = DiskBay;
    using MountDone = std::function<void (HRESULT hr, const MountDiagnosis & diagnosis)>;

    DiskMounter (DiskBayTable         & bays,
                 const DiskStoreHooks & hooks,
                 const BayFileAccess  & files,
                 DiskFlusher          & flusher,
                 DiskSalvager         & salvager,
                 BayWatchRegistry     & watches,
                 RetainedMedia        & media,
                 IImageChangeNotes    & notes,
                 IBayLifecycle        & lifecycle,
                 IBayChangeEvents     & events,
                 WriteEndQueue        & writeEnds,
                 BayQuestionPoster    & questions,
                 DiskChangesInFlight  & changes) :
        m_bays      (bays),
        m_hooks     (hooks),
        m_files     (files),
        m_flusher   (flusher),
        m_salvager  (salvager),
        m_watches   (watches),
        m_media     (media),
        m_notes     (notes),
        m_lifecycle (lifecycle),
        m_events    (events),
        m_writeEnds (writeEnds),
        m_questions (questions),
        m_changes   (changes)
    {
    }

    //  The mounts. The overload with a done function runs the file work on
    //  the I/O queue and calls done when the mount is over; the others
    //  return the result. The diagnosis is set to None on success.
    HRESULT       Mount             (int slot, int drive, const string & path);
    HRESULT       Mount             (int slot, int drive, const string & path,
                                     MountDiagnosis & outDiagnosis);
    void          Mount             (int slot, int drive, const string & path, MountDone done);
    HRESULT       MountFromBytes    (int slot, int drive, const string & virtualPath,
                                     DiskFormat fmt, const vector<Byte> & bytes);
    HRESULT       MountFromBytes    (int slot, int drive, const string & virtualPath,
                                     DiskFormat fmt, const vector<Byte> & bytes,
                                     MountDiagnosis & outDiagnosis);

    //  A machine state's disk back in its bay, built from the bytes the state
    //  has rather than read from path. savedIdentity is the file's identity at
    //  the save, or a default one for an older state (see the .cpp).
    HRESULT       MountRestored     (int slot, int drive, const string & path,
                                     DiskFormat fmt, const vector<Byte> & bytes,
                                     const ImageIdentity & savedIdentity, bool hasUnflushedWrites);

    //  Puts a loaded image in a bay, retiring the disk that was there.
    void          SwapInImage       (Entry & entry, unique_ptr<DiskImage> loaded,
                                     const string & path, DiskFormat fmt);

private:
    //  How long a caller that uses a result waits for it.
    static constexpr DWORD  s_kSyncIoTimeoutMs = 30000;

    //  A mount's state from step to step while its file work is posted.
    struct MountJob
    {
        int             slot       = 0;
        int             drive      = 0;
        string          path;
        DiskFormat      format     = DiskFormat::Dsk;
        bool            isFromFile = false;
        bool            isSameFile = false;
        vector<Byte>    bytes;
        ImageIdentity   identity;
        MountDiagnosis  diagnosis;
        FlushOutcome    outcome;
        HRESULT         result     = S_OK;
        bool            isReadOnly = false;
        bool            isDenied   = false;
        MountDone       done;

        //  For a mount from a file. One from bytes has no step that waits.
        shared_ptr<DiskAction>  change;
    };

    //  A mount over a bay, in its order: load the new image, save the disk in
    //  the bay, and swap them only when the save left no write outside a file.
    //  LoadImage builds the image without touching the bay; SaveBeforeReplace
    //  saves and DecideReplace declines with UnsavedWrites; SwapInImage
    //  retires the old disk and seats the new one; ReportReplaceOutcome
    //  reports a guest copy the save moved.
    static HRESULT  LoadImage            (DiskFormat fmt, const vector<Byte> & bytes, const string & path,
                                          unique_ptr<DiskImage> & outImage, MountDiagnosis & outDiagnosis);
    void            SaveBeforeReplace    (const shared_ptr<MountJob> & job, std::function<void (HRESULT)> done);
    HRESULT         DecideReplace        (MountJob & job);
    BaySituation    MakeReplace          (Entry & entry, const MountJob & job);
    bool            IsWrittenInSave      (const MountJob & job, uint64_t imageId, const vector<uint64_t> & generations);
    static bool     IsDiscardedFor       (const Entry & entry, const string & path);
    HRESULT         CheckInNoOtherBay    (MountJob & job);
    HRESULT         CheckNotCanceled     (MountJob & job);
    void            ReplaceBay           (const shared_ptr<MountJob> & job, std::function<void (HRESULT)> done);
    void            NoteKeptDisk         (MountJob & job, HRESULT hr);
    void            NoteUnreportedCopy   (MountJob & job);
    void            ReportReplaceOutcome (int slot, int drive, const string & newPath, HRESULT hr,
                                          const FlushOutcome & outcome);

    //  Mount's steps after the checks: the file out of any other drive, the
    //  stat of a remounted file, the read, and the end of a mount from a file
    //  or from bytes.
    void            EjectFromOtherBay    (const shared_ptr<MountJob> & job, std::function<void (HRESULT)> next);
    void            StartFileMount       (const shared_ptr<MountJob> & job);
    void            CheckSameFile        (const shared_ptr<MountJob> & job, HRESULT hr);
    void            ReadMountFile        (const shared_ptr<MountJob> & job);
    void            FinishMountFromFile  (const shared_ptr<MountJob> & job, HRESULT hr);
    void            FinishMountFromBytes (const shared_ptr<MountJob> & job, HRESULT hr);
    void            FinishMount          (const shared_ptr<MountJob> & job, HRESULT hr);

    //  Returns once isDone is set, for a caller that uses the result.
    HRESULT         WaitForIo            (const bool & isDone);

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
    const BayFileAccess   & m_files;
    DiskFlusher           & m_flusher;
    DiskSalvager          & m_salvager;
    BayWatchRegistry      & m_watches;
    RetainedMedia         & m_media;
    IImageChangeNotes     & m_notes;
    IBayLifecycle         & m_lifecycle;
    WriteEndQueue         & m_writeEnds;
    BayQuestionPoster     & m_questions;
    IBayChangeEvents      & m_events;
    DiskChangesInFlight   & m_changes;
};
