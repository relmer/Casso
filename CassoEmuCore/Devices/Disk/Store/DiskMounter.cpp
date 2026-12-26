#include "Pch.h"

#include "Devices/Disk/Store/DiskMounter.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayPolicy.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/BayWatchRegistry.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskFileOps.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskSalvager.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/RetainedMedia.h"
#include "Devices/Disk/Store/WriteEndQueue.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MountFromBytes
//
//  Test-friendly mount path that bypasses the host filesystem. The
//  virtualPath is used purely as the round-trip identifier; production
//  code uses Mount() which reads from disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::MountFromBytes (
    int                    slot,
    int                    drive,
    const string        &  virtualPath,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes)
{
    MountDiagnosis  ignored;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return MountFromBytes (slot, drive, virtualPath, fmt, bytes, ignored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountFromBytes
//
//  The same mount, saying why it refused. A load that fails is classified from
//  the bytes it was given, which is where the answer is: the store knows how
//  many bytes arrived and which container the name promised, and the WOZ
//  loader knows whether its header was ever there.
//
//  A mount that succeeds calls the bay-change sink with Inserted, as Mount
//  does, so a controller attached by that sink reads the new image. The save
//  of the disk it replaces runs on the I/O queue, and this waits for it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::MountFromBytes (
    int                    slot,
    int                    drive,
    const string        &  virtualPath,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes,
    MountDiagnosis      &  outDiagnosis)
{
    HRESULT               hr   = S_OK;
    shared_ptr<MountJob>  job  = std::make_shared<MountJob>();
    shared_ptr<bool>      done = std::make_shared<bool> (false);



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    job->slot   = slot;
    job->drive  = drive;
    job->path   = virtualPath;
    job->format = fmt;
    job->bytes  = bytes;
    job->done   = [done] (HRESULT, const MountDiagnosis &) { *done = true; };

    ReplaceBay (job, [this, job] (HRESULT hrReplace) { FinishMountFromBytes (job, hrReplace); });

    hr = WaitForIo (*done);
    CHR (hr);

    hr = job->result;
    CHR (hr);

Error:
    outDiagnosis = job->diagnosis;
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishMountFromBytes
//
//  The replace is over: its guest copy is reported, then the insert.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::FinishMountFromBytes (const shared_ptr<MountJob> & job, HRESULT hr)
{
    ReportReplaceOutcome (job->slot, job->drive, job->path, hr, job->outcome);

    if (SUCCEEDED (hr))
    {
        m_events.EmitBayChange (job->slot, job->drive, BayChange::Inserted);
    }

    job->result = hr;
    job->done (hr, job->diagnosis);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplaceBay
//
//  A mount over a bay, in its order: the new image is built from its bytes
//  first, and after a load that fails the disk is in the drive; then the disk in
//  the bay is saved, and the two are swapped only when the save left no write
//  outside a file.
//
//  A file is checked again for another bay just before the swap. The read and
//  the save come between the first check and the swap, and a mount of the same
//  file into the other drive can complete in that time.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::ReplaceBay (const shared_ptr<MountJob> & job, std::function<void (HRESULT)> done)
{
    HRESULT                            hr         = S_OK;
    bool                               isValid    = DiskBayTable::IsValidBay (job->slot, job->drive);
    bool                               isAttached = false;
    shared_ptr<unique_ptr<DiskImage>>  loaded     = std::make_shared<unique_ptr<DiskImage>>();



    job->diagnosis              = MountDiagnosis();
    job->diagnosis.format       = job->format;
    job->diagnosis.fileByteSize = job->bytes.size();

    CBRAEx (isValid, E_INVALIDARG);

    isAttached                  = m_bays.IsDriveAttached (job->slot, job->drive);
    job->diagnosis.missingDrive = job->drive;
    CBRFEx (isAttached, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST), job->diagnosis.failure = MountFailure::NoDrive);

    hr = LoadImage (job->format, job->bytes, job->path, *loaded, job->diagnosis);
    CHR (hr);

    SaveBeforeReplace (job, [this, job, loaded, done] (HRESULT hrSave)
    {
        if (SUCCEEDED (hrSave) && job->isFromFile)
        {
            hrSave = CheckInNoOtherBay (*job);
        }

        if (SUCCEEDED (hrSave))
        {
            hrSave = CheckNotCanceled (*job);
        }

        if (SUCCEEDED (hrSave))
        {
            NoteUnreportedCopy (*job);
            SwapInImage (m_bays.GetBay (job->slot, job->drive), std::move (*loaded), job->path, job->format);
        }

        NoteKeptDisk (*job, hrSave);
        done (hrSave);
    });

Error:
    if (FAILED (hr))
    {
        if (isValid)
        {
            NoteKeptDisk (*job, hr);
        }

        done (hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteUnreportedCopy
//
//  A conflict's copy written before the mount, with no reload or question to
//  report it, is reported with the mount, as one its save writes is. So is a
//  copy with its report deferred, from a save in flight when the mount was
//  requested. When another program changed that copy, the mount's save wrote a
//  copy of it, and the mount's report is about the last copy and the first
//  file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::NoteUnreportedCopy (MountJob & job)
{
    const Entry  & entry = m_bays.GetBay (job.slot, job.drive);
    string         original;



    if (!job.outcome.movedTo.empty())
    {
        if (m_flusher.TakeDeferredCopy (job.slot, job.drive, job.outcome.movedFrom, original, job.outcome.movedMemory))
        {
            job.outcome.movedFrom = original;
        }
    }
    else if (entry.mounted && entry.sharedState.IsCopyUnreported())
    {
        job.outcome.movedFrom   = entry.path;
        job.outcome.movedTo     = entry.sharedState.GetPreservedPath();
        job.outcome.movedMemory = entry.sharedState.GetCopyMemory();
    }
    else if (entry.mounted && m_flusher.TakeDeferredCopy (job.slot, job.drive, entry.path, original, job.outcome.movedMemory))
    {
        job.outcome.movedFrom = original;
        job.outcome.movedTo   = entry.path;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteKeptDisk
//
//  A disk that stays in the drive is stated in the decline's text.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::NoteKeptDisk (MountJob & job, HRESULT hr)
{
    if (FAILED (hr) && m_bays.GetBay (job.slot, job.drive).mounted && job.diagnosis.keptPath.empty())
    {
        job.diagnosis.keptPath = m_bays.GetBay (job.slot, job.drive).path;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveBeforeReplace
//
//  The save before a mount over the bay. After it, the mount goes ahead when
//  every guest write is in a file, and otherwise declines with UnsavedWrites,
//  with the save's error when the save failed. An answer about the disk that
//  is waiting for the end of a guest write is applied before the save. A disk
//  whose changes the user discarded for this file isn't saved.
//
//  THE DISK IS IN THE DRIVE DURING THE SAVE, so the guest can write to it. The
//  disk is then saved again. A write open on a flux track is one of them, and
//  the image isn't dirty until it is committed.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::SaveBeforeReplace (const shared_ptr<MountJob> & job, std::function<void (HRESULT)> done)
{
    Entry             & entry       = m_bays.GetBay (job->slot, job->drive);
    WriteEndBypass      bypass (m_writeEnds, job->slot, job->drive);
    uint64_t            imageId     = 0;
    vector<uint64_t>    generations;



    if (!entry.mounted || entry.image == nullptr)
    {
        done (S_OK);
    }
    else if (IsDiscardedFor (entry, job->path))
    {
        done (DecideReplace (*job));
    }
    else
    {
        imageId     = entry.image->GetImageId();
        generations = entry.image->GetTrackGenerations();

        m_flusher.Save (entry, FlushMoment::Replacing, [this, job, imageId, generations, done] (HRESULT hrSave, const FlushOutcome & outcome)
        {
            DiskFlusher::MergeOutcome (outcome, job->outcome);

            if (SUCCEEDED (hrSave) && IsWrittenInSave (*job, imageId, generations))
            {
                SaveBeforeReplace (job, done);
            }
            else
            {
                done (DecideReplace (*job));
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::IsWrittenInSave
//
//  Whether the disk needs another save before a mount over it. `generations`
//  are the disk's from before the save that is over.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskMounter::IsWrittenInSave (const MountJob & job, uint64_t imageId, const vector<uint64_t> & generations)
{
    Entry         * entry     = m_bays.FindBay (job.slot, job.drive, imageId);
    BaySituation    situation;
    BayStep         step      = BayStep::Release;



    if (entry != nullptr)
    {
        entry->image->CommitPendingWrite();

        situation                 = MakeReplace (*entry, job);
        situation.isWrittenInSave = entry->image->GetTrackGenerations() != generations;
        step                      = BayPolicy::Decide (situation);
    }

    return step == BayStep::Save;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::MakeReplace
//
//  BayPolicy's situation for a mount over the disk in the bay, after its save.
//
////////////////////////////////////////////////////////////////////////////////

BaySituation DiskMounter::MakeReplace (Entry & entry, const MountJob & job)
{
    bool          isSameFile = DiskFileOps::IsSameFile (entry.path, job.path);
    BaySituation  situation;



    situation.event          = BayEvent::Insert;
    situation.isDirty        = entry.image->IsDirty();
    situation.isOnlyInMemory = entry.sharedState.IsOnlyInMemory();
    situation.hasCopy        = !isSameFile && m_flusher.IsRecoveryCurrent (entry);
    situation.save           = FAILED (job.outcome.saveError) ? SaveResult::Failed : SaveResult::NotTried;
    situation.isQuestionOpen = entry.sharedState.GetQuestion().IsBlocking();
    situation.isNews         = !entry.sharedState.IsSaveFailureReported();
    situation.isSameFile     = isSameFile;
    situation.isDiscarded    = IsDiscardedFor (entry, job.path);

    return situation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::IsDiscardedFor
//
////////////////////////////////////////////////////////////////////////////////

bool DiskMounter::IsDiscardedFor (const Entry & entry, const string & path)
{
    const string  & discardedFor = entry.sharedState.GetDiscardedFor();



    return !discardedFor.empty() && DiskFileOps::IsSameFile (discardedFor, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DecideReplace
//
//  Whether the disk in the bay can be replaced after its save: it is clean and
//  in a file, or the new file is another one and the recovery copy is current.
//  A remount of the same file does not count a recovery copy, because
//  re-reading the file would replace the session with the file's older content.
//
//  With no infobar, the caller reports the decline.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::DecideReplace (MountJob & job)
{
    HRESULT           hr         = S_OK;
    Entry           & entry      = m_bays.GetBay (job.slot, job.drive);
    bool              isSameFile = false;
    bool              isOffered  = false;
    BayStep           step       = BayStep::Release;
    SaveFailureCause  cause      = job.outcome.isUnserializable ? SaveFailureCause::Unserializable : SaveFailureCause::Unwritable;
    BaySituation      situation;



    if (entry.mounted && entry.image != nullptr)
    {
        situation  = MakeReplace (entry, job);
        isSameFile = situation.isSameFile;
        step       = BayPolicy::Decide (situation);
    }

    if (step == BayStep::OfferSave || step == BayStep::OfferSaveOrDiscard)
    {
        isOffered        = m_questions.TryOfferSave (entry, cause, job.outcome.saveError, step == BayStep::OfferSave ? string() : job.path);
        situation.canAsk = false;
        step             = BayPolicy::Decide (situation);
    }

    if (step == BayStep::Release && situation.isDiscarded)
    {
        entry.image->ClearDirty();
    }
    else if (step != BayStep::Release)
    {
        job.diagnosis.failure       = MountFailure::UnsavedWrites;
        job.diagnosis.saveError     = job.outcome.saveError;
        job.diagnosis.keptPath      = entry.path;
        job.diagnosis.isSameFile    = isSameFile;
        job.diagnosis.occupiedDrive = entry.drive;
        job.diagnosis.keptMemory    = m_flusher.GetMemoryOnly (entry);
        job.diagnosis.wasReported   = entry.sharedState.IsSaveFailureReported();
        job.diagnosis.isInInfobar   = isOffered;

        entry.sharedState.MarkSaveFailureReported (string());
    }

    CBREx (step == BayStep::Release, FAILED (job.outcome.saveError) ? job.outcome.saveError : E_PENDING);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckInNoOtherBay
//
//  ONE FILE, ONE DRIVE: a file another bay has is declined with
//  AlreadyMounted.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::CheckInNoOtherBay (MountJob & job)
{
    HRESULT  hr        = S_OK;
    int      otherSlot = -1;
    bool     elsewhere = m_bays.IsFileInAnotherBay (job.path, job.slot, job.drive, otherSlot, job.diagnosis.occupiedDrive);



    CBRFEx (!elsewhere, E_INVALIDARG,
            job.diagnosis.failure = MountFailure::AlreadyMounted);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckNotCanceled
//
//  Declines a mount from a file when the machine went behind live or started a
//  replay after the command, or when the mount was canceled. Ahead of the save of
//  the disk in the drive, which would be a disk from the past, and again ahead of
//  the swap.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::CheckNotCanceled (MountJob & job)
{
    HRESULT       hr     = S_OK;
    MountFailure  reason = (job.change != nullptr) ? m_changes.FindReason (*job.change) : MountFailure::None;



    CBRFEx (reason == MountFailure::None, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE),
            job.diagnosis.failure = reason);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount
//
//  Production mount path. ONE FILE, ONE DRIVE. Two bays on one file each have a
//  separate DiskImage, and a save writes the whole image, so from the guest's
//  first write each drive overwrites whatever the other saved. A file already
//  in another drive is ejected from it first, so the disk moves.
//
//  THE SAME FILE BACK INTO THE SAME DRIVE IS NOT THIS. Re-mounting is how a
//  machine switch and a reload put the disk back, so the bay being mounted
//  into is the one bay this does not look at.
//
//  THE FILE IN THE BAY IS SAVED BEFORE IT IS READ. Reading first would load
//  the file without the writes the save is about to put in it, and the next
//  save would write that older disk back over them. When nothing is unsaved
//  after the save and the file is as the bay last read or wrote it, the
//  mounted image is the file, so it stays: nothing is read or swapped, and
//  the history does not get a media change.
//
//  The saves, the stat and the read run on the I/O queue, and done runs when
//  the mount is over.
//
//  The path is made full and normalized first. A changed file and the check
//  for another bay are matched by the path's text, so a relative path or one
//  with `..` in it would not match.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::Mount (int slot, int drive, const string & path, MountDone done)
{
    HRESULT               hr      = S_OK;
    shared_ptr<MountJob>  job     = std::make_shared<MountJob>();
    bool                  isValid = DiskBayTable::IsValidBay (slot, drive);
    bool                  isImage = false;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    job->slot       = slot;
    job->drive      = drive;
    job->path       = m_files.GetFileOps().GetFullPath (path);
    job->isFromFile = true;
    job->done       = std::move (done);
    job->change     = m_changes.Start();

    m_flusher.DeferCopyReports();

    CBRAEx (isValid, E_INVALIDARG);

    isImage = ImageClassifier::IsImageExtension (fs::path (job->path).extension().wstring());
    CBRF (isImage, job->diagnosis.failure = MountFailure::UnknownExtension);

    EjectFromOtherBay (job, [this, job] (HRESULT hrEject)
    {
        if (FAILED (hrEject))
        {
            FinishMount (job, hrEject);
        }
        else
        {
            StartFileMount (job);
        }
    });

Error:
    if (FAILED (hr))
    {
        FinishMount (job, hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectFromOtherBay
//
//  Ejects the file from the other drive that has it, then calls next. The
//  eject saves that disk's writes to the file before the mount reads it. An
//  eject that is declined, or that waits for the answer to a question, does
//  not empty the other drive, and the mount is declined with AlreadyMounted.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::EjectFromOtherBay (const shared_ptr<MountJob> & job, std::function<void (HRESULT)> next)
{
    int   otherSlot  = -1;
    int   otherDrive = -1;
    bool  elsewhere  = m_bays.IsFileInAnotherBay (job->path, job->slot, job->drive, otherSlot, otherDrive);



    if (!elsewhere)
    {
        next (S_OK);
    }
    else
    {
        m_lifecycle.Eject (otherSlot, otherDrive, [this, job, next] (bool isEjected)
        {
            UNREFERENCED_PARAMETER (isEjected);

            next (CheckInNoOtherBay (*job));
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartFileMount
//
//  A mount of the file the bay already has saves the bay's disk first. Any
//  other file is read right away.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::StartFileMount (const shared_ptr<MountJob> & job)
{
    const Entry  & entry = m_bays.GetBay (job->slot, job->drive);



    job->isSameFile = entry.mounted && DiskFileOps::IsSameFile (entry.path, job->path);

    if (job->isSameFile)
    {
        SaveBeforeReplace (job, [this, job] (HRESULT hrSave) { CheckSameFile (job, hrSave); });
    }
    else
    {
        ReadMountFile (job);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckSameFile
//
//  After the save before a remount of the bay's file: the file is stat'd on
//  the I/O queue, and a file that matches the bay's identity, over a clean
//  disk, is not read again. The save can move the bay to a guest copy, and the
//  bay's identity is then the copy's, so the file is read.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::CheckSameFile (const shared_ptr<MountJob> & job, HRESULT hr)
{
    DiskFileOps  ops = m_files.GetFileOps();



    if (FAILED (hr))
    {
        FinishMount (job, hr);
    }
    else
    {
        m_hooks.ioQueue->Post ([job, ops] { job->identity = ops.ReadIdentity (job->path); },
                         [this, job]
        {
            Entry  & entry       = m_bays.GetBay (job->slot, job->drive);
            bool     isUnchanged = entry.mounted && entry.image != nullptr
                                && DiskFileOps::IsSameFile (entry.path, job->path)
                                && !entry.image->IsDirty()
                                && !entry.sharedState.IsFileNewer()
                                && entry.sharedState.GetIdentity().recorded
                                && entry.sharedState.GetIdentity().Matches (job->identity);



            if (isUnchanged)
            {
                FinishMount (job, S_OK);
            }
            else
            {
                ReadMountFile (job);
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadMountFile
//
//  The file's bytes, read on the I/O queue, and its identity, stat'd before the
//  read. Another program can change the file between the two. The bay then has
//  the older identity, and the next save finds the change. A stat after the
//  read would be of the new version, and the save would write over it. The
//  loader is selected by the file's header or its extension.
//
//  THE BAY'S FILE IS READ AGAIN AFTER A GUEST WRITE during the read. The write
//  isn't in the bytes, so the disk is saved first, as for any mount of the
//  file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::ReadMountFile (const shared_ptr<MountJob> & job)
{
    DiskFileOps  ops = m_files.GetFileOps();



    m_hooks.ioQueue->Post ([job, ops]
    {
        job->identity = ops.ReadIdentity (job->path);
        job->result   = ops.Read (job->path, job->bytes);

        if (SUCCEEDED (job->result))
        {
            DiskFileOps::ProbeWritability (job->path, job->isReadOnly, job->isDenied);
        }
    },
    [this, job]
    {
        Entry    & entry     = m_bays.GetBay (job->slot, job->drive);
        bool       isWritten = false;
        HRESULT    hrCancel  = CheckNotCanceled (*job);



        if (SUCCEEDED (hrCancel) && job->isSameFile && entry.image != nullptr)
        {
            entry.image->CommitPendingWrite();
            isWritten = entry.image->IsDirty();
        }

        if (FAILED (hrCancel))
        {
            job->result = hrCancel;
        }
        else if (FAILED (job->result))
        {
            job->diagnosis.failure = MountFailure::FileUnreadable;
        }
        else
        {
            job->result = DiskSourceFormat::ResolveFormat (job->path, job->bytes, job->format, job->diagnosis);
        }

        if (FAILED (job->result))
        {
            FinishMount (job, job->result);
        }
        else if (isWritten)
        {
            StartFileMount (job);
        }
        else
        {
            ReplaceBay (job, [this, job] (HRESULT hrReplace) { FinishMountFromFile (job, hrReplace); });
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishMountFromFile
//
//  The identity is set on the bay only on success, so after a failed mount
//  an empty bay has no stamp. Mount registers the watch: it is orchestration
//  rather than platform work, so it lives here and not in whatever built the
//  watcher. The bay change is emitted here rather than by the caller, so a
//  command-line mount, a picker mount and a machine-switch remount all react
//  alike, and the media change after it, because reverse execution
//  snapshots the machine there and the drive's head state must already be
//  what the guest runs on.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::FinishMountFromFile (const shared_ptr<MountJob> & job, HRESULT hr)
{
    if (SUCCEEDED (hr))
    {
        m_bays.GetBay (job->slot, job->drive).sharedState.Mount (job->identity);
        m_bays.SetFileWriteProtect (job->slot, job->drive, job->isReadOnly, job->isDenied);
        m_watches.BeginWatching (job->slot, job->drive);
        m_events.EmitBayChange (job->slot, job->drive, BayChange::Inserted);
        m_bays.NotifyMediaChanged();
    }

    FinishMount (job, hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishMount
//
//  A file mount is over: a guest copy the save moved is reported, and done
//  runs with the result. After a failed one the disk is in the drive with its
//  changes, and a later mount saves them.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::FinishMount (const shared_ptr<MountJob> & job, HRESULT hr)
{
    m_changes.End (job->change);

    if (DiskBayTable::IsValidBay (job->slot, job->drive))
    {
        m_bays.GetBay (job->slot, job->drive).sharedState.SetDiscardedFor (string());

        NoteKeptDisk (*job, hr);
        ReportReplaceOutcome (job->slot, job->drive, job->path, hr, job->outcome);
    }

    m_flusher.ResumeCopyReports();

    job->result = hr;

    if (job->done)
    {
        job->done (hr, job->diagnosis);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount, waiting
//
//  The mount above, for a caller that uses the result before it returns.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::Mount (int slot, int drive, const string & path,
                               MountDiagnosis & outDiagnosis)
{
    HRESULT                     hr        = S_OK;
    shared_ptr<bool>            isDone    = std::make_shared<bool> (false);
    shared_ptr<HRESULT>         result    = std::make_shared<HRESULT> (S_OK);
    shared_ptr<MountDiagnosis>  diagnosis = std::make_shared<MountDiagnosis>();



    Mount (slot, drive, path, [isDone, result, diagnosis] (HRESULT hrMount, const MountDiagnosis & mounted)
    {
        *result    = hrMount;
        *diagnosis = mounted;
        *isDone    = true;
    });

    hr = WaitForIo (*isDone);
    CHR (hr);

    hr = *result;
    CHR (hr);

Error:
    outDiagnosis = *diagnosis;
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::LoadImage
//
//  The image the bytes make, built apart from every bay, so the bay is as it
//  was when the file does not load. On failure, outDiagnosis indicates why.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::LoadImage (DiskFormat fmt, const vector<Byte> & bytes, const string & path,
                                   unique_ptr<DiskImage> & outImage, MountDiagnosis & outDiagnosis)
{
    HRESULT                 hr       = S_OK;
    bool                    isLoaded = false;
    bool                    is525    = true;
    WozLoader::Description  about;



    if (fmt == DiskFormat::Woz)
    {
        WozLoader::Describe (bytes, about);

        //  A file that isn't a WOZ at all fails in the loader, with its reason.
        is525 = !about.isWoz || about.diskType == WozLoader::kDiskType525;
    }

    CBRFEx (is525, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), outDiagnosis.failure = MountFailure::Not525);

    outImage = make_unique<DiskImage>();
    outImage->LoadFromBytes (fmt, bytes, path);

    isLoaded = outImage->IsLoaded();

    if (!isLoaded)
    {
        outImage.reset();
        outDiagnosis = DiskSourceFormat::ClassifyLoadFailure (fmt, bytes);
    }

    CBR (isLoaded);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::SwapInImage
//
//  Puts a loaded image in a bay. The disk that was there is retired, its
//  watch dropped first because the watch is keyed by its directory, and the
//  salvage question is settled once, here, where the cost is paid by a mount
//  the user already asked for. Undamaged images settle it for free; a damaged
//  one is decoded once instead of on every menu draw.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::SwapInImage (Entry & entry, unique_ptr<DiskImage> loaded,
                                  const string & path, DiskFormat fmt)
{
    SalvageAssessment  assessment;
    HRESULT            hrAssess = S_OK;



    if (entry.mounted)
    {
        m_watches.EndWatching (entry.slot, entry.drive);
        m_media.RetireBay (entry);
    }

    entry.image   = std::move (loaded);
    entry.path    = path;
    entry.format  = fmt;
    entry.mounted = true;

    hrAssess             = m_salvager.AssessSalvage (entry.slot, entry.drive, assessment);
    entry.salvageOffered = SUCCEEDED (hrAssess) && assessment.isOffered;

    m_bays.MarkStatusChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::ReportReplaceOutcome
//
//  Reports a guest copy the save before a mount moved off a file another
//  program changed. The text depends on how the mount ended: the same file
//  reloaded, another file inserted, or no swap at all, with the bay on the
//  copy, emptied by an eject, or with another disk in it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskMounter::ReportReplaceOutcome (int slot, int drive, const string & newPath, HRESULT hr,
                                           const FlushOutcome & outcome)
{
    ChangePrompt  prompt;



    if (outcome.movedTo.empty() || !m_hooks.reportSink)
    {
        return;
    }

    if (FAILED (hr))
    {
        m_flusher.ReportMovedCopy (slot, drive, outcome.movedFrom, outcome.movedTo, 0, outcome.movedMemory);
        return;
    }

    if (DiskFileOps::IsSameFile (outcome.movedFrom, newPath))
    {
        prompt = ChangePrompt::ComposeReloadReport (outcome.movedFrom, drive, false, m_hooks.machineName,
                                                    ChangeAuthor::AnotherProgram, outcome.movedTo, true);
    }
    else
    {
        prompt = ChangePrompt::ComposeReplacedReport (outcome.movedFrom, drive, outcome.movedTo, newPath, outcome.movedMemory);
    }

    m_hooks.reportSink (slot, drive, prompt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount
//
//  Production mount path. Reads the file from the host filesystem then
//  routes through the appropriate loader, by its header or its extension.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::Mount (int slot, int drive, const string & path)
{
    MountDiagnosis  ignored;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return Mount (slot, drive, path, ignored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountRestored
//
//  Puts a disk saved in a machine state back in its bay: the image is built
//  from the bytes in the state, so the machine resumes with the disk it had
//  at the save. The bay has the file's path, which is where a later guest
//  write is flushed, and the file is watched from here like any mounted image.
//
//  THE BAY GETS THE FILE'S IDENTITY AT THE SAVE, not the one the file has now.
//  A file with another identity was written after the save. When its bytes are
//  the state's bytes, the write was Casso's flush of this disk, as at exit,
//  where the state is saved before the flush. The bay then gets the file's
//  current identity and has nothing left to flush. With any other bytes, or no
//  file, a change is noted and the change monitor puts up the prompt at its next
//  pass. A flush before that pass finds the identities differ and writes to a
//  new file, so the changed file is never overwritten.
//
//  A state without an identity gets the file's current one. When it has
//  unflushed writes, only the file's bytes indicate whether they are in the
//  file. With any other bytes the bay gets an identity no file has, and the
//  disk is treated as one whose file changed.
//
//  THE IMAGE IS LOADED FIRST, so the bay is as it was when the bytes do not
//  load. A disk in the bay is retired without a save, so the caller saves
//  first, and the swap does not happen while a guest write is in no file.
//
//  The path is made full and normalized, as Mount does. A state saved before
//  that can have another form.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::MountRestored (
    int                    slot,
    int                    drive,
    const string        &  path,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes,
    const ImageIdentity &  savedIdentity,
    bool                   hasUnflushedWrites)
{
    HRESULT                hr           = S_OK;
    HRESULT                hrRead       = S_OK;
    bool                   isValid      = DiskBayTable::IsValidBay (slot, drive);
    bool                   isSafeToSwap = false;
    bool                   isAttached   = false;
    bool                   isCurrent    = true;
    bool                   isUnwritten  = hasUnflushedWrites;
    bool                   isCompared   = false;
    vector<Byte>           fileBytes;
    string                 fullPath     = m_files.GetFileOps().GetFullPath (path);
    unique_ptr<DiskImage>  loaded;
    MountDiagnosis         diagnosis;
    ImageIdentity          identity;
    BaySituation           situation;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    CBRAEx (isValid, E_INVALIDARG);

    isAttached = m_bays.IsDriveAttached (slot, drive);
    CBREx (isAttached, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST));

    hr = LoadImage (fmt, bytes, fullPath, loaded, diagnosis);
    CHR (hr);

    {
        Entry &             entry   = m_bays.GetBay (slot, drive);
        CopyReportDeferral  reports (m_flusher);

        situation.event   = BayEvent::Insert;
        situation.canAsk  = false;
        situation.isDirty = !m_flusher.AreWritesSaved (entry);

        isSafeToSwap = BayPolicy::Decide (situation) == BayStep::Release;
        CBREx (isSafeToSwap, E_UNEXPECTED);

        if (entry.mounted && entry.sharedState.IsCopyUnreported())
        {
            m_flusher.ReportMovedCopy (slot, drive, entry.path, entry.sharedState.GetPreservedPath(), 0, entry.sharedState.GetCopyMemory());
        }

        SwapInImage (entry, std::move (loaded), fullPath, fmt);
    }

    identity   = m_files.ReadIdentity (fullPath);
    isCompared = savedIdentity.recorded ? !savedIdentity.Matches (identity) : hasUnflushedWrites;

    if (isCompared)
    {
        hrRead    = m_files.ReadImageFile (fullPath, fileBytes);
        isCurrent = identity.recorded && SUCCEEDED (hrRead) && fileBytes == bytes;

        if (isCurrent)
        {
            isUnwritten = false;
        }
        else
        {
            identity          = savedIdentity;
            identity.recorded = true;
        }
    }

    if (isUnwritten)
    {
        m_bays.GetBay (slot, drive).image->MarkDirty();
    }

    if (identity.recorded)
    {
        m_bays.GetBay (slot, drive).sharedState.Mount (identity);
        m_watches.BeginWatching (slot, drive);
    }

    if (!isCurrent)
    {
        m_bays.GetBay (slot, drive).sharedState.SetChangeFound (ChangeFound::OnStateLoad);
        m_notes.NoteExternalChange (fullPath, ExternalChangeIntent::Unstated);
    }

    m_events.EmitBayChange (slot, drive, BayChange::Inserted);
    m_bays.NotifyMediaChanged();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMounter::WaitForIo
//
//  For a caller that uses a result before it returns. With the inline queue
//  the work is done; with a threaded one the store's thread drains until it
//  is, for at most s_kSyncIoTimeoutMs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskMounter::WaitForIo (const bool & isDone)
{
    HRESULT  hr = S_OK;



    if (!isDone)
    {
        hr = m_hooks.ioQueue->WaitUntil ([&isDone] () { return isDone; }, s_kSyncIoTimeoutMs);
        CHR (hr);
    }

    CBREx (isDone, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

Error:
    return hr;
}
