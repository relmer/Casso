#include "Pch.h"

#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/ClientWorkQueue.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/HistoryEnd.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayPolicy.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/ChangeInbox.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskChangesInFlight.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Devices/Disk/Store/WriteEndQueue.h"
#include "Devices/Disk/UnsavedDiskReport.h"
#include "Devices/Disk/WozRealSpeedTag.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::AreWritesSaved
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::AreWritesSaved (Entry & entry)
{
    return !entry.mounted
        || entry.image == nullptr
        || (!entry.image->IsDirty() && !entry.sharedState.IsOnlyInMemory())
        || IsRecoveryCurrent (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsRecoveryCurrent
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsRecoveryCurrent (Entry & entry)
{
    return entry.image != nullptr
        && entry.sharedState.IsRecoveryCurrent (entry.image->GetImageId(), entry.image->GetTrackGenerations())
        && IsRecoveryCopyIntact (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::GetMemoryOnly
//
////////////////////////////////////////////////////////////////////////////////

MemoryOnly DiskFlusher::GetMemoryOnly (const Entry & entry)
{
    MemoryOnly  memory = MemoryOnly::No;



    if (entry.mounted && entry.image != nullptr)
    {
        if (entry.sharedState.IsFileLost())
        {
            memory = MemoryOnly::FileLost;
        }
        else if (entry.sharedState.IsOnlyInMemory() && !entry.image->IsDirty())
        {
            memory = MemoryOnly::KeptVersion;
        }
    }

    return memory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::GetMemoryOnly, for a file
//
////////////////////////////////////////////////////////////////////////////////

MemoryOnly DiskFlusher::GetMemoryOnly (const string & path) const
{
    MemoryOnly  memory = MemoryOnly::No;



    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            const Entry  & entry = m_bays.GetBay (slot, drive);



            if (entry.mounted && MountedImageState::IsSamePath (entry.path, path))
            {
                memory = GetMemoryOnly (entry);
            }
        }
    }

    return memory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FormatOnlyInMemory
//
//  A machine switch, a state load and an insert each report the decline in a
//  separate message, so the notice here is only about the save.
//
////////////////////////////////////////////////////////////////////////////////

wstring DiskFlusher::FormatOnlyInMemory (const string & path, MemoryOnly memory, FlushMoment moment)
{
    wstring  notice;



    if (moment == FlushMoment::Ejecting)
    {
        notice = OnlyInMemoryText::FormatNotEjected (path, memory);
    }
    else if (moment == FlushMoment::ShuttingDown)
    {
        notice = OnlyInMemoryText::FormatLost (path, memory);
    }
    else
    {
        notice = OnlyInMemoryText::FormatNotSaved (path, memory);
    }

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ReportPreserveFailure
//
//  The guest's version could not be written beside the file that displaced it.
//
//  IT IS THE SAME FAILURE THE WATCHER SIDE ALREADY ASKS ABOUT, so it is asked
//  the same way. Which of the two ends notices a collision first is a matter of
//  timing the user cannot see, and it used to decide whether they were offered
//  somewhere else to put the disk or merely told the write had not happened.
//
//  THE ROUTE DIFFERS BY WHAT IS STILL STANDING. While the machine runs the
//  question is posted and answered later, and nothing is lost while it stands
//  -- the image keeps its dirty bit and a later flush retries. An eject is
//  asked the same way but does not go ahead until the answer comes, because
//  emptying the bay is what would destroy a disk that has nowhere else to be.
//  A shutdown has no pump to deliver a posted question and no CPU thread to act
//  on the answer, but it runs on the UI thread with its apartment still up, so
//  it asks through a blocking dialog instead and writes the copy itself.
//
//  WITH NO QUESTION POSSIBLE, THE DISK STAYS IN THE DRIVE. The guest's version
//  is in no file, so an eject is declined, and the notice states that the disk
//  is in the drive and that another eject raises the question again. At a quit
//  there is no drive for the disk, and the notice states that the changes are
//  lost.
//
//  A save for a debugger client reports nothing here. Its caller has the
//  result.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReportPreserveFailure (Entry & entry, BaySituation situation,
                                            const string & attemptedPath, HRESULT hrKeep,
                                            const string & original)
{
    MountedImageState  & state      = entry.sharedState;
    FlushMoment          moment     = situation.moment;
    bool                 isEjecting = moment == FlushMoment::Ejecting;
    MemoryOnly           memory     = BayPolicy::IsLeaving (moment) ? GetMemoryOnly (entry) : MemoryOnly::No;
    SaveFailureCause     cause      = isEjecting ? SaveFailureCause::Ejecting : SaveFailureCause::ExternalChange;
    BayStep              step       = BayStep::Done;
    wstring              notice;



    situation.isQuestionOpen = state.GetQuestion().IsBlocking();
    situation.isNews         = state.ShouldReportSaveFailure (string());
    step                     = BayPolicy::Decide (situation);

    if (memory != MemoryOnly::No)
    {
        cause  = isEjecting ? SaveFailureCause::OnlyInMemoryEjecting : SaveFailureCause::OnlyInMemory;
        notice = FormatOnlyInMemory (original, memory, moment);
    }
    else if (moment == FlushMoment::ShuttingDown || isEjecting)
    {
        notice = DiskStoreMessages::FormatPreserveFailureMessage (original, attemptedPath, hrKeep, entry.drive, moment);
    }
    else
    {
        notice = DiskStoreMessages::FormatExternalChangeMessage (original);
    }

    if (step == BayStep::Rescue)
    {
        //  The last chance there is. A copy written here is written by this
        //  call rather than by an answer that will never arrive.
        situation.save = RescueOnTheWayOut (entry, original, false) ? SaveResult::Rescued : SaveResult::RescueFailed;
        step           = BayPolicy::Decide (situation);
    }
    else if (step == BayStep::AskWhereToSave && !m_questions.TryAskWhereToSave (entry, attemptedPath, hrKeep, cause, isEjecting))
    {
        //  With no question up, a notice takes its place, and an eject is
        //  declined, because the disk's writes are in no file.
        situation.canAsk = false;
        step             = BayPolicy::Decide (situation);
    }

    if (step == BayStep::Notify)
    {
        EhmNotifyUser (notice.c_str());
    }

    if (moment == FlushMoment::GoingBehindLive)
    {
        state.MarkSaveFailureReported (string());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::RescueOnTheWayOut
//
//  Asks where to put a disk that is about to go, and puts it there.
//
//  SYNCHRONOUS, BECAUSE IT IS THE LAST THING THAT RUNS. No answer is coming
//  back later at this point -- the pump has gone and so has the thread that
//  would act on one -- so the asking and the writing both happen here, inside
//  the call that found the problem.
//
//  THE DIALOG OPENS AGAIN AFTER A FILE THAT CAN'T BE WRITTEN, with a notice
//  about that file, as at exit for a hard disk. Only a cancel ends it with the
//  disk in no file, and the caller reports that loss.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::RescueOnTheWayOut (Entry & entry, const string & original, bool isUnserializable)
{
    HRESULT  hr       = S_OK;
    string   offered  = isUnserializable ? BayFileAccess::MakeRecoveryPath (original, 0) : original;
    string   chosen;
    bool     isChosen = true;
    bool     isSaved  = false;



    while (isChosen && !isSaved)
    {
        chosen.clear();
        isChosen = m_hooks.rescueSink && m_hooks.rescueSink (offered, chosen) && !chosen.empty();

        if (isChosen)
        {
            hr      = WriteRescuedDisk (entry, chosen);
            isSaved = SUCCEEDED (hr);

            if (!isSaved)
            {
                EhmNotifyUser (ChangePrompt::FormatNotSaved (chosen).c_str());
            }
        }
    }

    return isSaved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WriteRescuedDisk
//
//  Writes the disk to the file the user picked at exit. This fails for the
//  file of a disk in another drive, as in SaveAnswerCopy. The bay moves onto
//  the file, so the next launch opens it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::WriteRescuedDisk (Entry & entry, const string & chosen)
{
    HRESULT       hr         = S_OK;
    HRESULT       hrRepoint  = S_OK;
    string        written    = chosen;
    bool          isNative   = false;
    int           otherSlot  = -1;
    int           otherDrive = -1;
    bool          isInUse    = m_bays.IsFileInAnotherBay (chosen, entry.slot, entry.drive, otherSlot, otherDrive);
    vector<Byte>  held;



    CBREx (!isInUse, HRESULT_FROM_WIN32 (ERROR_BUSY));

    hr       = entry.image->Serialize (held);
    isNative = SUCCEEDED (hr);

    //  A disk whose format cannot store its writes goes out as WOZ, the one
    //  format that stores them whole.
    if (isNative)
    {
        hr = CommitFile (chosen, held, CommitMode::Replace);
        CHR (hr);
    }
    else
    {
        hr = WriteWozCopy (entry, chosen, held, written);
        CHR (hr);

        entry.image->ConvertToWoz();
    }

    entry.image->MarkSaved (held);
    entry.sharedState.SetOnlyInMemory (false);
    entry.sharedState.SetPreservedPath (string());

    hrRepoint = m_repoint.RepointBayToFile (entry.slot, entry.drive, written, m_files.ReadIdentity (written));
    IGNORE_RETURN_VALUE (hrRepoint, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::AskBeforeEject
//
//  The question an eject raises when its save to the disk's file failed and
//  no recovery copy has the writes. The eject waits for the answer, which
//  finishes it either way.
//
//  A DISK WHOSE FORMAT CANNOT STORE ITS WRITES IS OFFERED A WOZ COPY, at the
//  name the failed recovery copy had, so the picker opens on a .woz name.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::AskBeforeEject (Entry & entry, const FlushOutcome & outcome)
{
    const string      & copyPath  = entry.sharedState.GetPreservedPath();
    string              attempted = entry.path;
    HRESULT             reason    = outcome.saveError;
    SaveFailureCause    cause     = SaveFailureCause::Unwritable;



    if (outcome.isUnserializable)
    {
        cause     = SaveFailureCause::Unserializable;
        attempted = outcome.recoveryPath;
        reason    = outcome.recoveryError;
    }
    else if (GetMemoryOnly (entry) != MemoryOnly::No)
    {
        cause     = SaveFailureCause::OnlyInMemoryEjecting;
        attempted = copyPath.empty() ? entry.path : copyPath;
    }

    return m_questions.TryAskWhereToSave (entry, attempted, reason, cause, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WriteWozCopy
//
//  The bay's image, as WOZ, at the path the user chose with its extension
//  changed to .woz. A sector format cannot store what the guest wrote, so a
//  file with that format's extension would misstate its contents. Another
//  file at the .woz name is not replaced; see DiskFileOps::CommitWozCopy.
//
//  outBytes and outPath are the file's contents and its path.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::WriteWozCopy (Entry & entry, const string & path, vector<Byte> & outBytes, string & outPath)
{
    HRESULT  hr = S_OK;



    outPath = fs::path (path).replace_extension (".woz").string();

    hr = WozLoader::Serialize (*entry.image, outBytes);
    CHR (hr);

    hr = m_files.GetFileOps().CommitWozCopy (path, outBytes, outPath);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SaveAnswerCopy
//
//  Writes the copy for a Save as answer. A native copy moves the bay
//  onto the new file, the same outcome as keeping the disk in any other
//  question. An image that does not serialize natively is written as WOZ. Then
//  the disk is a WOZ and the bay moves onto the file too, except that finishing
//  an eject the bay stays on its file, and the WOZ becomes the recovery copy,
//  marked as reported. The commit runs on the I/O queue, and done receives the
//  file written or attempted.
//
//  Another drive's file is not a place to save. Each drive would save over the
//  other's disk.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SaveAnswerCopy (Entry & entry, const string & savePath, bool isEjecting, PathDone done)
{
    struct AnswerJob
    {
        int                slot        = 0;
        int                drive       = 0;
        uint64_t           imageId     = 0;
        bool               isWoz       = false;
        string             outPath;
        vector<Byte>       bytes;
        vector<uint64_t>   generations;
        HRESULT            hr          = S_OK;
        ImageIdentity      after;
    };

    shared_ptr<AnswerJob>  job        = std::make_shared<AnswerJob>();
    DiskFileOps            ops        = m_files.GetFileOps();
    int                    otherSlot  = -1;
    int                    otherDrive = -1;



    job->slot       = entry.slot;
    job->drive      = entry.drive;
    job->imageId    = entry.image->GetImageId();
    job->generations = entry.image->GetTrackGenerations();
    job->outPath     = savePath;
    job->hr          = entry.image->Serialize (job->bytes);
    job->isWoz       = FAILED (job->hr);

    if (job->isWoz)
    {
        job->outPath = fs::path (savePath).replace_extension (".woz").string();
        job->hr      = WozLoader::Serialize (*entry.image, job->bytes);
    }

    if (m_bays.IsFileInAnotherBay (job->outPath, entry.slot, entry.drive, otherSlot, otherDrive))
    {
        job->hr = HRESULT_FROM_WIN32 (ERROR_BUSY);
    }

    if (FAILED (job->hr))
    {
        done (job->hr, job->outPath);
    }
    else
    {
        m_hooks.ioQueue->Post ([job, ops, savePath]
        {
            job->hr = job->isWoz ? ops.CommitWozCopy (savePath, job->bytes, job->outPath)
                                 : ops.Commit (job->outPath, job->bytes, CommitMode::Replace);

            if (SUCCEEDED (job->hr))
            {
                job->after = ops.ReadIdentity (job->outPath);
            }
        },
        [this, job, isEjecting, done]
        {
            Entry    * bay       = m_bays.FindBay (job->slot, job->drive, job->imageId);
            HRESULT    hrRepoint = S_OK;



            if (bay != nullptr && SUCCEEDED (job->hr) && job->isWoz && isEjecting)
            {
                bay->sharedState.SetRecovery (job->outPath, job->imageId, job->generations, job->after);
                bay->sharedState.MarkSaveFailureReported (job->outPath);
            }
            else if (bay != nullptr && SUCCEEDED (job->hr))
            {
                if (job->isWoz)
                {
                    bay->image->ConvertToWoz();
                }

                ApplyWritten (*bay->image, job->bytes, job->generations);
                NoteWritten  (job->imageId, job->generations);

                bay->sharedState.SetPreservedPath (string());

                hrRepoint = m_repoint.RepointBayToFile (bay->slot, bay->drive, job->outPath, job->after);
                IGNORE_RETURN_VALUE (hrRepoint, S_OK);
            }

            done (job->hr, job->outPath);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::TryWriteRecoveryImage
//
//  Serializes the live image to WOZ and lands it beside the original. WOZ is
//  chosen deliberately over the denibblized sector buffer: that buffer has
//  zeros exactly where the unreadable track should be, so writing it would
//  discard the one thing the refusal was protecting. WozLoader::Serialize takes
//  the per-track bit streams verbatim and is format-agnostic, so a .dsk-sourced
//  mount round-trips whole.
//
//  ONE COPY PER MOUNT. A copy this mount wrote, and that nothing has changed
//  or mounted since, is the session's: when the guest has written nothing
//  since, nothing is written, and otherwise the copy is replaced, the same way
//  an ordinary save replaces the original. Any other file at a recovery name
//  is never overwritten: a new copy takes the first free name.
//
//  The bay's state is read here and the files are read and written in the
//  job. done receives the copy's path, or, when the write failed, the path of
//  the failed write.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::TryWriteRecoveryImage (Entry & entry, PathDone done)
{
    HRESULT       hrWoz = E_FAIL;
    vector<Byte>  wozBytes;



    if (entry.image != nullptr)
    {
        hrWoz = WozLoader::Serialize (*entry.image, wozBytes);
    }

    WriteRecovery (entry, hrWoz, wozBytes, (entry.image != nullptr) ? entry.image->GetTrackGenerations() : vector<uint64_t>(), std::move (done));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WriteRecovery
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::WriteRecovery (Entry & entry, HRESULT hrWoz, const vector<Byte> & wozBytes, const vector<uint64_t> & generations, PathDone done)
{
    shared_ptr<RecoveryJob>    job        = std::make_shared<RecoveryJob>();
    const MountedImageState  & state      = entry.sharedState;
    DiskFileOps                ops        = m_files.GetFileOps();
    bool                       canCopy    = entry.image != nullptr && !entry.path.empty();
    int                        otherSlot  = -1;
    int                        otherDrive = -1;



    job->done = std::move (done);

    if (!canCopy)
    {
        job->hr = E_FAIL;
        CompleteRecovery (job);
    }
    else
    {
        job->slot         = entry.slot;
        job->drive        = entry.drive;
        job->imageId      = entry.image->GetImageId();
        job->generations  = generations;
        job->imagePath    = entry.path;
        job->copyPath     = state.GetRecoveryPath();
        job->copyIdentity = state.GetRecoveryIdentity();
        job->isElsewhere  = !job->copyPath.empty() && m_bays.IsFileInAnotherBay (job->copyPath, entry.slot, entry.drive, otherSlot, otherDrive);
        job->isCurrent    = state.IsRecoveryCurrent (job->imageId, job->generations);
        job->isNameFixed  = m_hooks.flushSink && m_hooks.fileIo == nullptr;
        job->hrWoz        = hrWoz;
        job->wozBytes     = wozBytes;

        m_hooks.ioQueue->Post ([job, ops] { RunRecoveryWork (*job, ops); },
                                 [this, job] { CompleteRecovery (job); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::RunRecoveryWork
//
//  I/O thread: whether the copy this mount wrote is as it was written, and
//  the write when one is due.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::RunRecoveryWork (RecoveryJob & job, const DiskFileOps & ops)
{
    bool  isIntact = !job.copyPath.empty() && !job.isElsewhere &&
                     (!job.copyIdentity.recorded || ops.ReadIdentity (job.copyPath).Matches (job.copyIdentity));



    if (isIntact && job.isCurrent)
    {
        job.outPath = job.copyPath;
    }
    else if (FAILED (job.hrWoz))
    {
        job.hr = job.hrWoz;
    }
    else if (isIntact)
    {
        job.outPath   = job.copyPath;
        job.hr        = ops.Commit (job.copyPath, job.wozBytes, CommitMode::Replace);
        job.isWritten = true;
    }
    else
    {
        job.hr        = ops.WriteNewRecoveryImage (job.imagePath, job.wozBytes, job.isNameFixed, job.outPath);
        job.isWritten = true;
    }

    if (job.isWritten && SUCCEEDED (job.hr))
    {
        job.after = ops.ReadIdentity (job.outPath);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::CompleteRecovery
//
//  A copy written becomes the bay's recovery copy, while the disk is in it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::CompleteRecovery (const shared_ptr<RecoveryJob> & job)
{
    Entry  * entry = m_bays.FindBay (job->slot, job->drive, job->imageId);



    if (entry != nullptr && job->isWritten && SUCCEEDED (job->hr))
    {
        entry->sharedState.SetRecovery (job->outPath, job->imageId, job->generations, job->after);
    }

    if (SUCCEEDED (job->hr))
    {
        NoteWritten (job->imageId, job->generations);
    }

    if (job->done)
    {
        job->done (job->hr, job->outPath);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsRecoveryCopyIntact
//
//  Whether the bay's recovery copy is as this mount wrote it: its identity
//  matches the identity read after the write, or there is none (a flush sink
//  has no file to stat), and no other bay has it mounted.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsRecoveryCopyIntact (const Entry & entry)
{
    const MountedImageState  & state       = entry.sharedState;
    const ImageIdentity      & recorded    = state.GetRecoveryIdentity();
    bool                       isSame      = !recorded.recorded || m_files.ReadIdentity (state.GetRecoveryPath()).Matches (recorded);
    int                        otherSlot   = -1;
    int                        otherDrive  = -1;
    bool                       isElsewhere = m_bays.IsFileInAnotherBay (state.GetRecoveryPath(), entry.slot, entry.drive, otherSlot, otherDrive);



    return isSame && !isElsewhere;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WriteNewRecoveryImage
//
//  Writes a recovery copy at the first free recovery name, never over a file
//  that is there: a name that is taken, or taken between the check and the
//  write, steps to the next one.
//
//  With a flush sink and no file seam there is no file to collide with, so
//  the first name is used.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::WriteNewRecoveryImage (const Entry & entry, const vector<Byte> & wozBytes, string & outPath)
{
    return m_files.GetFileOps().WriteNewRecoveryImage (entry.path, wozBytes, m_hooks.flushSink && m_hooks.fileIo == nullptr, outPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FlushEntry
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushEntry (Entry & entry, FlushMoment moment)
{
    HRESULT       hr = S_OK;
    FlushOutcome  outcome;



    hr = FlushEntry (entry, moment, outcome);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushEntry, with what a failed save produced
//
//  The save and its report. outOutcome indicates the save's error and the
//  recovery copy written, if any, for a caller that acts on the result. With
//  the inline queue the save is over when Save returns; with a threaded one
//  this waits for its completion.
//
//  The caller can be on the thread the guest runs on, so a guest write can't
//  end during the wait. An answer that is waiting for the end of one is
//  applied first.
//
//  ONLY WHAT THIS SAVE PRODUCED IS WRITTEN TO outOutcome. A remount of the same
//  file saves twice into one outcome, and the second save, with nothing left
//  to write, must not erase the copy the first one moved the guest's version
//  to.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushEntry (Entry & entry, FlushMoment moment, FlushOutcome & outOutcome)
{
    HRESULT             hr   = S_OK;
    shared_ptr<IoWait>  wait = std::make_shared<IoWait>();
    WriteEndBypass      bypass (m_writeEnds, entry.slot, entry.drive);



    Save (entry, moment, [wait] (HRESULT hrSave, const FlushOutcome & outcome)
    {
        wait->hr      = hrSave;
        wait->outcome = outcome;
        wait->isDone  = true;
    });

    hr = WaitForIo (*wait);
    MergeOutcome (wait->outcome, outOutcome);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::MergeOutcome
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::MergeOutcome (const FlushOutcome & from, FlushOutcome & into)
{
    if (FAILED (from.saveError))
    {
        into.saveError = from.saveError;
    }

    if (from.isUnserializable)
    {
        into.isUnserializable = true;
    }

    if (!from.recoveryPath.empty() || FAILED (from.recoveryError))
    {
        into.recoveryPath  = from.recoveryPath;
        into.recoveryError = from.recoveryError;
    }

    if (!from.movedTo.empty())
    {
        into.movedFrom   = from.movedFrom;
        into.movedTo     = from.movedTo;
        into.movedMemory = from.movedMemory;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::Save
//
//  A failure to save a DIRTY image is never silent. Callers that do not act
//  on the result drop it (Eject and PowerCycle are void; the shell and
//  SoftReset ignore it), so the loss is reported from the save's completion,
//  through the shared EHM notifier. The image is dirty after a failure, so a
//  later save retries.
//
//  ONE SAVE OF A DISK AT A TIME. Two saves of one disk in flight could land
//  in either order, and the older bytes could replace the newer ones. A save
//  requested meanwhile is queued, and starts when the one in flight is over.
//  A request with nothing to save is queued the same way, because its caller
//  acts on the file in done and the save in flight has yet to complete.
//
//  A SAVE FOR THE USER STARTS AT THE END OF A GUEST WRITE. Half a sector can't be
//  saved to a sector format.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::Save (Entry & entry, FlushMoment moment, SaveDone done)
{
    uint64_t      imageId   = (entry.image != nullptr) ? entry.image->GetImageId() : 0;
    bool          isWaiting = entry.image != nullptr && m_waiting.contains (imageId);
    BayStep       step      = BayStep::Done;
    FlushOutcome  outcome;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!isWaiting)
    {
        step = DecideSave (entry, moment);
    }

    if (isWaiting)
    {
        m_waiting[imageId].push_back (SaveRequest { moment, std::move (done), nullptr, IsUnattended() });
    }
    else if (step == BayStep::Wait)
    {
        SaveRequest  request { moment, std::move (done), nullptr, IsUnattended() };

        m_writeEnds.Run (entry.slot, entry.drive, [this, imageId, request]
        {
            std::vector<SaveRequest>  waiting { request };



            StartWaitingSaves (imageId, waiting);
        });
    }
    else if (step == BayStep::Save || step == BayStep::SaveCopy || (step == BayStep::Fail && BayPolicy::IsClosing (moment)))
    {
        m_waiting[imageId];
        StartSave (entry, moment, std::move (done));
    }
    else if (step == BayStep::CheckCopy)
    {
        CheckCopy (entry, moment, std::move (done));
    }
    else if (done)
    {
        //  Behind live an explicit save isn't run. See BayPolicy.
        outcome.saveError = (step == BayStep::Fail) ? HRESULT_FROM_WIN32 (ERROR_BUSY) : S_OK;
        done (outcome.saveError, outcome);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::CheckCopy
//
//  The save of a clean disk whose writes are in a copy only. With the copy gone
//  or changed, the save starts over with the disk dirty and writes another one.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::CheckCopy (Entry & entry, FlushMoment moment, SaveDone done)
{
    DiskFileOps         ops      = m_files.GetFileOps();
    uint64_t            imageId  = entry.image->GetImageId();
    string              path     = entry.sharedState.GetPreservedPath();
    ImageIdentity       written  = entry.sharedState.GetPreservedIdentity();
    shared_ptr<bool>    isIntact = std::make_shared<bool> (true);
    SaveRequest         request  { moment, std::move (done), nullptr, IsUnattended() };



    DeferSaves (imageId);

    m_hooks.ioQueue->Post ([ops, path, written, isIntact] { *isIntact = ops.IsCopyIntact (path, written); },
                           [this, imageId, isIntact, request]
    {
        Entry                     * bay     = m_bays.FindImage (imageId);
        std::vector<SaveRequest>    waiting { request };



        if (bay == nullptr || *isIntact)
        {
            FinishSave (imageId, S_OK, FlushOutcome(), waiting.front().done);
        }
        else
        {
            bay->sharedState.SetPreservedLost();
            bay->image->MarkDirty();

            waiting.insert (waiting.end(), m_waiting[imageId].begin(), m_waiting[imageId].end());
            m_waiting.erase (imageId);
            StartWaitingSaves (imageId, waiting);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::DeferSaves
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::DeferSaves (uint64_t imageId)
{
    ASSERT (!m_waiting.contains (imageId));

    m_waiting[imageId];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ResumeSaves
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ResumeSaves  (uint64_t imageId)
{
    std::vector<SaveRequest>  waiting;
    auto                      it      = m_waiting.find (imageId);



    if (it != m_waiting.end())
    {
        waiting = std::move (it->second);
        m_waiting.erase (it);
    }

    StartWaitingSaves (imageId, waiting);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::RunAfterSaves
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::RunAfterSaves (uint64_t imageId, std::function<void()> next)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (m_waiting.contains (imageId))
    {
        m_waiting[imageId].push_back (SaveRequest { FlushMoment::Background, nullptr, std::move (next), IsUnattended() });
    }
    else
    {
        next();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::MakeSave
//
//  BayPolicy's situation for a save of the bay, before the file is compared.
//  The disk's side only: a replaced disk's question or a stated change can
//  come up before the completion, which reads them again.
//
////////////////////////////////////////////////////////////////////////////////

BaySituation DiskFlusher::MakeSave (const Entry & entry, FlushMoment moment) const
{
    const MountedImageState  & state   = entry.sharedState;
    BaySituation               situation;



    situation.event            = BayEvent::Save;
    situation.moment           = moment;
    situation.isDirty          = entry.image->IsDirty();
    situation.isOnlyInMemory   = state.IsOnlyInMemory();
    situation.hasCopy          = state.IsPreservedWritten();
    situation.isFileReadOnly   = IsFileReadOnly (entry);
    situation.isFileNewer      = state.IsFileNewer();
    situation.isProtected      = entry.image->IsWriteProtected();
    situation.isScratch        = !m_hooks.isFileBacked;
    situation.isEjectStarted   = entry.isEjecting;
    situation.isDiscarded      = !state.GetDiscardedFor().empty();
    situation.isBehindLive     = m_isBehindLive;
    situation.isFlushHeld      = m_bays.IsFlushHeld();
    situation.isReplaying      = m_bays.IsReplaying();

    NoteAnswers (situation, state);

    return situation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::NoteAnswers
//
//  The user's side of a save's situation: the open question, the intent stated
//  with a change, and whether a question can be put.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::NoteAnswers (BaySituation & situation, const MountedImageState & state) const
{
    const PendingChange  & pending = state.GetPending();



    situation.isQuestionOpen   = state.GetQuestion().IsBlocking();
    situation.question         = state.GetQuestion().kind;
    situation.isEjecting       = state.GetQuestion().isEjecting;
    situation.intent           = pending.seen ? pending.intent : ExternalChangeIntent::Unstated;
    situation.isReportDeferred = m_copyReportDeferrals != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::DecideSave
//
//  Whether the bay has anything to save. With nothing to save there is no
//  error. There is deliberately no way to force a save past this. The one
//  former use of one changed a write-protect flag, and SetImageWriteProtect
//  patches that flag's byte instead of rebuilding the whole image.
//
//  A write open on a flux track is not in the image until it is committed, and
//  the image is not dirty before that. A disk that isn't to be saved even when
//  dirty, such as in a replay, has no commit here. Nor does one whose save
//  waits for the end of the write.
//
//  There is deliberately no warning here about overwriting an image whose
//  stored checksum did not validate at load. A checksum mismatch
//  write-protects the image, so there is no save and the file is never
//  rewritten. The mismatch is reported at mount instead, which is earlier.
//
////////////////////////////////////////////////////////////////////////////////

BayStep DiskFlusher::DecideSave (Entry & entry, FlushMoment moment)
{
    BayStep       step      = BayStep::Done;
    BaySituation  situation;



    if (entry.mounted && entry.image != nullptr)
    {
        situation                = MakeSave (entry, moment);
        situation.isDirty        = true;
        situation.isOnlyInMemory = false;
        situation.isWriting      = m_writeEnds.IsWriting (entry.slot, entry.drive);
        step                     = BayPolicy::Decide (situation);
    }

    if (step != BayStep::Done && step != BayStep::Wait)
    {
        entry.image->CommitPendingWrite();

        //  Going back marks each track it loads as dirty.
        if (m_isBehindLive)
        {
            entry.image->ClearDirtyIfSaved();
        }


        step = BayPolicy::Decide (MakeSave (entry, moment));

        if (step == BayStep::DropWrites)
        {
            entry.image->ClearDirty();
        }
    }

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsSaveDue
//
//  Whether the guest wrote to the disk after its tracks were at `generations`,
//  or is partway through a write. A disk that is write protected is never saved,
//  so protection waits until this is false.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsSaveDue (const Entry & entry, const vector<uint64_t> & generations) const
{
    BaySituation  situation = MakeSave (entry, FlushMoment::Running);
    BayStep       step      = BayStep::Done;



    situation.isDirty   = situation.isDirty && entry.image->GetTrackGenerations() != generations;
    situation.isWriting = m_writeEnds.IsWriting (entry.slot, entry.drive);
    step                = BayPolicy::Decide (situation);

    return step == BayStep::Wait || step == BayStep::Save || step == BayStep::SaveCopy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SaveBeforeProtect
//
//  The guest can write to the disk while its save is in flight. The disk is
//  then saved again.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SaveBeforeProtect (Entry & entry, std::function<void (HRESULT)> done)
{
    uint64_t          imageId     = entry.image->GetImageId();
    vector<uint64_t>  generations = entry.image->GetTrackGenerations();



    Save (entry, FlushMoment::Running, [this, imageId, generations, done] (HRESULT hr, const FlushOutcome & outcome)
    {
        Entry  * saved = m_bays.FindImage (imageId);



        UNREFERENCED_PARAMETER (outcome);

        if (SUCCEEDED (hr) && saved != nullptr && IsSaveDue (*saved, generations))
        {
            SaveBeforeProtect (*saved, done);
        }
        else
        {
            done (hr);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsFileReadOnly
//
//  Whether the bay's file can't be written, by its attribute or its
//  permissions. A dirty disk on one had its writes before the file became
//  read-only, such as between a state's save and its load.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsFileReadOnly (const Entry & entry)
{
    WriteProtectInfo  info = entry.image->GetWriteProtectInfo();



    return (info.readOnlyFile || info.noPermission) && entry.sharedState.GetIdentity().recorded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::StartSave
//
//  Serializes the image on this thread, so no other thread reads it, and
//  posts the file work with the bytes. The track generations are taken with
//  the bytes: the completion marks the image saved only when the guest has
//  not written since.
//
//  Serialization fails rather than emitting a buffer with zeros where a
//  track could not be read. The work then only checks the file, and the
//  completion writes a recovery copy.
//
//  A disk whose file is read-only, or has writes from later in the machine's
//  history, goes to a new file instead, and the bay moves there with it.
//
//  A disk that became a WOZ in a copy is not written to a file of its former
//  format, which the bay can be on until a question about the file is answered.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::StartSave (Entry & entry, FlushMoment moment, SaveDone done)
{
    shared_ptr<SaveJob>  job         = std::make_shared<SaveJob>();
    DiskFileOps          ops         = m_files.GetFileOps();
    bool                 isConverted = entry.image->GetSourceFormat() == DiskFormat::Woz && entry.format != DiskFormat::Woz;



    job->slot        = entry.slot;
    job->drive       = entry.drive;
    job->imageId     = entry.image->GetImageId();
    job->moment      = moment;
    job->done        = std::move (done);
    job->path        = entry.path;
    job->recorded    = entry.sharedState.GetIdentity();
    job->situation   = MakeSave (entry, moment);
    job->isHistoryCut = entry.sharedState.IsHistoryCut();

    job->isOnlyInMemory = !job->situation.isDirty && job->situation.isOnlyInMemory;

    if (BayPolicy::Decide (job->situation) == BayStep::SaveCopy)
    {
        PreserveAfterChange (entry, job);
    }
    else if (BayPolicy::Decide (job->situation) == BayStep::Fail)
    {
        FailInPlaceSave (entry, job, IsNewer (job->situation) ? STG_E_NOTCURRENT : E_ACCESSDENIED);
    }
    else
    {
        job->hasTarget   = m_hooks.flushSink || !entry.path.empty();
        job->hrSerialize = isConverted ? E_FAIL : entry.image->Serialize (job->bytes);
        job->generations = entry.image->GetTrackGenerations();

        if (FAILED (job->hrSerialize))
        {
            job->hrWoz = WozLoader::Serialize (*entry.image, job->wozBytes);
        }

        m_hooks.ioQueue->Post ([job, ops] { RunSaveWork (*job, ops); },
                               [this, job] { CompleteSave (job); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::RunSaveWork
//
//  I/O thread. Immediately before committing, and whatever any watcher has
//  or has not reported, the file is compared with the bay's identity from
//  its mount or last save. THIS IS THE GUARANTEE AND NOTIFICATION IS ONLY
//  PROMPTNESS: a
//  missed notification, an unwatchable share, a change that arrived while
//  the machine was busy -- all of them end here, one stat before the write.
//
//  A BAY THAT NEVER RECORDED AN IDENTITY IS NOT CHECKED. MountFromBytes has
//  no file behind it, and a test that redirects reads into memory has none
//  either; comparing against a stat that never ran would refuse writes that
//  nothing has endangered.
//
//  Never write in place: a save that fails midway would otherwise have
//  already truncated the user's image, trading a stale file for no file at
//  all. The commit goes through a temporary.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::RunSaveWork (SaveJob & job, const DiskFileOps & ops)
{
    bool           isCommitting = false;
    ImageIdentity  current;



    if (job.recorded.recorded)
    {
        current         = ops.ReadIdentity (job.path);
        job.isChanged   = !job.recorded.Matches (current);
        job.isFileThere = current.recorded;
    }

    isCommitting = !job.isChanged && SUCCEEDED (job.hrSerialize) && job.hasTarget
                && !(job.isOnlyInMemory && job.isFileThere);

    if (isCommitting)
    {
        job.hrCommit = ops.Commit (job.path, job.bytes, CommitMode::Replace);
    }

    if (!job.isChanged && SUCCEEDED (job.hrSerialize) && SUCCEEDED (job.hrCommit) && job.recorded.recorded)
    {
        job.after = ops.ReadIdentity (job.path);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::CompleteSave
//
//  What the work found, applied to the bay while the disk is in it: a
//  preserved copy when another program changed the file, a recovery copy
//  when the image did not serialize, the report of a failed commit, or the
//  record of a save that landed. At a client's close with copies, a failed
//  commit is followed by a preserved copy.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::CompleteSave (const shared_ptr<SaveJob> & job)
{
    Entry         * entry     = m_bays.FindBay (job->slot, job->drive, job->imageId);
    BaySituation  & situation = job->situation;
    BayStep         step      = BayStep::Done;
    FlushOutcome    outcome;



    //  The file is back with the bay's identity.
    if (entry != nullptr && !job->isChanged && job->isFileThere)
    {
        entry->sharedState.SetFileLost (false);
    }

    if (!job->isChanged && SUCCEEDED (job->hrSerialize) && SUCCEEDED (job->hrCommit))
    {
        NoteWritten (job->imageId, job->generations);

        if (job->recorded.recorded && !(job->isOnlyInMemory && job->isFileThere))
        {
            m_writeNotes.NoteFileWritten (job->path, job->imageId, job->after);
        }
    }

    if (entry != nullptr)
    {
        situation.file     = !job->isChanged ? BayFile::Same : job->isFileThere ? BayFile::Changed : BayFile::Gone;
        situation.canStore = SUCCEEDED (job->hrSerialize);
        step               = BayPolicy::Decide (situation);
    }

    //  The work wrote the file already when that is the step.
    if (step == BayStep::Save)
    {
        situation.save = SUCCEEDED (job->hrCommit) ? SaveResult::Saved : SaveResult::Failed;
        step           = BayPolicy::Decide (situation);
    }

    if (step == BayStep::SaveCopy)
    {
        PreserveAfterChange (*entry, job);
    }
    else if (step == BayStep::SaveRecovery)
    {
        SaveUnserializable (*entry, job);
    }
    else if (step == BayStep::Fail && situation.save == SaveResult::NotTried)
    {
        FailInPlaceSave (*entry, job, job->isChanged ? STG_E_NOTCURRENT : job->hrSerialize);
    }
    else if (entry != nullptr && situation.save == SaveResult::Failed)
    {
        outcome.saveError = job->hrCommit;

        ReportSaveFailure (*entry, situation, outcome);
        FinishSave (job->imageId, job->hrCommit, outcome, job->done);
    }
    else
    {
        if (entry != nullptr)
        {
            RecordSave (*entry, *job);
        }

        FinishSave (job->imageId, S_OK, outcome, job->done);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::RecordSave
//
//  After a save lands. The file now has a freshly computed CRC that matches
//  it, so the mismatch is no longer true of what is on disk -- and the
//  warning must not repeat on every later eject or power cycle.
//
//  The bytes become the image's saved state only when the guest has not
//  written since they were taken. Otherwise the image stays dirty, and the
//  next save writes the newer tracks.
//
//  The file this store just wrote is a change to it. Without the identity
//  refresh, the next save would compare the file against the mount-time
//  identity, find this commit, and decline as for another program's change.
//  NOT SEPARABLE FROM RunSaveWork's CHECK: the two are one mechanism, and the
//  first one alone breaks the second save of every ordinary session.
//
//  Only for a bay that had an identity to begin with, so a mount from bytes
//  does not acquire one by being saved.
//
//  WHEN THE STAT AFTER THE WRITE FAILS, the bay has the identity from before the
//  save. The next save then finds a difference and writes a copy. With no
//  identity it would write over the file with no check.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::RecordSave (Entry & entry, const SaveJob & job)
{
    entry.image->SetSourceCrcMismatch (false);

    ApplyWritten (*entry.image, job.bytes, job.generations);

    entry.sharedState.ClearRecovery();
    entry.sharedState.SetOnlyInMemory (false);
    m_bays.MarkStatusChanged();

    if (!entry.image->IsDirty())
    {
        m_questions.CloseOffer (entry);
    }

    if (job.recorded.recorded)
    {
        entry.sharedState.SetIdentity (job.after.recorded ? job.after : job.recorded);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ReleaseLiveCopy
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReleaseLiveCopy (MountedImageState & state, int slot, int drive, const string & original)
{
    if (state.IsPreservedWritten())
    {
        AddMovedCopy (MovedCopy { slot, drive, original, state.GetPreservedPath(), 0, false, MemoryOnly::No, true });
        state.ClearPreserved();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::PreserveAfterChange
//
//  THE SAME CONFLICT THE WATCHER FINDS, discovered at the other end.
//  Notification failed, or the change landed while this write was already
//  under way, and the guest's version is about to go over a version this
//  store never took up.
//
//  THE FILE STAYS WITH WHOEVER CHANGED IT. The guest's version moves to a
//  separate file and the bay follows it; the original has what the other
//  program wrote and is not touched here at all. The watcher path applies
//  exactly this rule, so one collision produces the same two files whichever
//  end found it.
//
//  The copy is written under the name shown in a question on screen, when
//  there is one. The name is reserved once, wherever that happens first.
//
//  A disk whose file is read-only gets its copy here too, and so does one
//  whose file has writes from later in the machine's history.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::PreserveAfterChange (Entry & entry, const shared_ptr<SaveJob> & job)
{
    string    original      = entry.path;
    bool      isAsked       = entry.sharedState.GetQuestion().IsBlocking();
    string    preservedPath = entry.sharedState.GetPreservedPath();
    bool      isCaptured    = IsCaptureUsed (*job) && SUCCEEDED (job->hrSerialize) && !job->generations.empty();
    CopyDone  finish;



    if (m_isBehindLive)
    {
        ReleaseLiveCopy (entry.sharedState, entry.slot, entry.drive, original);
        preservedPath = entry.sharedState.GetPreservedPath();
    }

    job->situation.target = SaveTarget::Copy;
    job->hasEarlierCopy   = entry.sharedState.IsPreservedWritten();
    job->isFileLost       = isAsked && entry.sharedState.GetQuestion().kind == QuestionKind::LostFile;

    finish = [this, job, original, isAsked] (HRESULT hrKeep, const string & triedPath, const ImageIdentity & identity)
    {
        FinishPreserve (job, original, isAsked, hrKeep, triedPath, identity);
    };

    if (isCaptured)
    {
        WriteDiskCopy (entry, preservedPath, job->bytes, job->generations, finish);
    }
    else if (IsCaptureUsed (*job) && SUCCEEDED (job->hrWoz) && !job->generations.empty())
    {
        WriteWozVersion (entry, job->hrWoz, job->wozBytes, job->generations, finish);
    }
    else
    {
        SaveLoadedImage (entry, preservedPath, finish);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FailInPlaceSave
//
//  The end of a save that can't write the disk's file and doesn't write
//  another. The writes are in memory if Casso stays open after a client's
//  close, and in the saved state after a machine switch.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::FailInPlaceSave (Entry & entry, const shared_ptr<SaveJob> & job, HRESULT hrFail)
{
    FlushOutcome  outcome;



    outcome.saveError = hrFail;

    if (job->isChanged && !job->isFileThere)
    {
        entry.sharedState.SetFileLost (true);
    }

    FinishSave (job->imageId, hrFail, outcome, job->done);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FinishPreserve
//
//  A preserve that did not happen stops the save. The image is DIRTY AFTER
//  IT, which is the difference between declining and losing: the guest's
//  writes are in memory and can be saved once there is somewhere to put
//  them. STG_E_NOTCURRENT indicates precisely this -- the object changed
//  since it was last read.
//
//  The name of the copy is set on the bay whether or not the write landed,
//  so a retry goes to the file in the notice.
//
//  WITH A QUESTION ALREADY ON SCREEN, THE ANSWER SETTLES WHAT HAPPENS NEXT.
//  Writing the copy is not optional -- the guest's work would be gone
//  otherwise -- but moving the bay and reporting happen when the user
//  answers. Doing them here settled the matter underneath an open dialog,
//  which left the user being asked about a file the bay no longer had. The
//  copy is on disk under the name that dialog is showing, so either answer
//  does what it states.
//
//  WITH NO QUESTION ON SCREEN, THE SAVE PUTS ONE UP when there is one to put,
//  as the change monitor does when it finds the change first. Otherwise the bay
//  moves to the copy and the copy is reported.
//
//  ANOTHER DISK CAN BE IN THE BAY BY NOW, or none: a discard or a reverse step
//  can run during the copy. The copy is reported here then, unless an earlier
//  copy is at its path. That one was reported by the question or the step.
//
//  AT A CLIENT'S CLOSE NO ANSWER IS COMING. The bay moves to the copy with a
//  question on screen too, and the caller reports the copy.
//
//  A save from live can end after LeaveNewerFiles, with the disk at an earlier
//  point by then. The copy has the later writes, so the disk is older than
//  that file too.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::FinishPreserve (const shared_ptr<SaveJob> & job, const string & original, bool isAsked,
                                    HRESULT hrKeep, const string & triedPath, const ImageIdentity & identity)
{
    Entry       * entry     = m_bays.FindBay (job->slot, job->drive, job->imageId);
    FlushOutcome  outcome;
    HRESULT       hr        = S_OK;
    HRESULT       hrMove    = S_OK;
    MemoryOnly    memory    = job->isOnlyInMemory ? MemoryOnly::KeptVersion : MemoryOnly::No;
    bool          isClosing = BayPolicy::IsClosing (job->moment);
    bool          isOlder   = entry != nullptr && entry->sharedState.IsFileNewer() && !job->situation.isFileNewer;
    BaySituation  situation = job->situation;
    BayStep       step      = BayStep::Done;
    wstring       saved;



    if (entry != nullptr)
    {
        if (job->isChanged && !job->isFileThere)
        {
            entry->sharedState.SetFileLost (true);
        }

        if (entry->sharedState.IsFileLost())
        {
            memory = MemoryOnly::FileLost;
        }

        entry->sharedState.SetPreservedPath (triedPath);
    }

    situation.save = SUCCEEDED (hrKeep) ? SaveResult::Saved : SaveResult::Failed;

    //  The disk was not only in memory when an earlier copy is in a file, and at
    //  any other moment it stays in the drive.
    saved = (BayPolicy::IsLeaving (job->moment) && !job->hasEarlierCopy) ? OnlyInMemoryText::FormatSaved (original, triedPath)
                                                              : DiskStoreMessages::FormatCopySavedMessage (job->drive, original, triedPath);

    if (entry != nullptr && FAILED (hrKeep) && (situation.isFileReadOnly || IsNewer (situation)))
    {
        outcome.saveError = hrKeep;
        ReportSaveFailure (*entry, situation, outcome);
        hr = hrKeep;
    }
    else if (entry != nullptr && FAILED (hrKeep))
    {
        ReportPreserveFailure (*entry, situation, triedPath, hrKeep, original);
        hr = STG_E_NOTCURRENT;
    }
    else if (entry != nullptr)
    {
        //  On disk under a separate name, so the bay has nothing unsaved.
        entry->sharedState.SetPreservedWritten (identity);
        entry->image->SetSourceCrcMismatch (false);
        m_bays.MarkStatusChanged();

        //  The intent stated with the change can be in the inbox, when this
        //  save is ahead of the change monitor. A replay takes up no change.
        if (!m_bays.IsReplaying())
        {
            m_inbox.Drain (m_bays);
        }

        //  With a question up when the copy started, its answer settles what
        //  the bay does, although it can be over by now.
        NoteAnswers (situation, entry->sharedState);

        situation.isQuestionOpen = isAsked;
        step                     = BayPolicy::Decide (situation);

        if (step == BayStep::AskVersion && !m_questions.TryAskVersion (*entry))
        {
            situation.canAsk = false;
            step             = BayPolicy::Decide (situation);
        }

        //  The question on screen about a file that is gone reads as though the
        //  disk exists in memory only; a second dialog states the copy.
        if (step == BayStep::Done && isAsked && entry->sharedState.GetQuestion().kind == QuestionKind::LostFile)
        {
            EhmNotifyUser (saved.c_str());
        }
        else if (step == BayStep::Done)
        {
            //  The answer to any other question reports the copy, and so does
            //  a stated reload. An eject or a mount before that reports it
            //  instead.
            entry->sharedState.SetCopyUnreported (true, isAsked ? memory : MemoryOnly::No);
        }
    }

    if (step == BayStep::MoveToCopy)
    {
        hrMove = m_repoint.RepointBayToFile (entry->slot, entry->drive, triedPath, identity);
        IGNORE_RETURN_VALUE (hrMove, S_OK);

        if (isOlder)
        {
            entry->sharedState.SetFileNewer (true);
        }

        //  The copy can be written, so the drive's disk can be too. Behind live
        //  a media change would drop the history after this point.
        if (situation.isFileReadOnly && !m_isBehindLive && m_bays.SetFileWriteProtect (entry->slot, entry->drive, false, false))
        {
            m_bays.NotifyMediaChanged();
        }

        //  Composed from the path the bay HAD, since that is the file the
        //  message is about and the repoint above has already moved it.
        if (!isClosing)
        {
            ReportPreservedCopy (*job, original, triedPath, memory, outcome);
        }
    }
    else if (entry == nullptr && SUCCEEDED (hrKeep) && !job->hasEarlierCopy && !isClosing)
    {
        if (job->isFileLost)
        {
            EhmNotifyUser (saved.c_str());
        }
        else
        {
            ReportPreservedCopy (*job, original, triedPath, memory, outcome);
        }
    }

    FinishSave (job->imageId, hr, outcome, job->done);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ReportPreservedCopy
//
//  Before a mount, the mount reports the copy, in a text that depends on its
//  end. That text is about a changed file, so the copy of a disk whose file is
//  read-only, or newer than the disk, has a separate report. A file that is
//  gone is neither.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReportPreservedCopy (const SaveJob & job, const string & original, const string & copy, MemoryOnly memory, FlushOutcome & outcome)
{
    if (IsNewer (job.situation) && memory != MemoryOnly::FileLost)
    {
        AddMovedCopy (MovedCopy { job.slot, job.drive, original, copy, job.imageId, false, MemoryOnly::No, true, job.isHistoryCut });
    }
    else if (job.situation.isFileReadOnly && memory != MemoryOnly::FileLost)
    {
        AddMovedCopy (MovedCopy { job.slot, job.drive, original, copy, job.imageId, true });
    }
    else if (job.moment == FlushMoment::Replacing)
    {
        outcome.movedFrom   = original;
        outcome.movedTo     = copy;
        outcome.movedMemory = memory;
    }
    else
    {
        ReportMovedCopy (job.slot, job.drive, original, copy, job.imageId, memory);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ReportMovedCopy
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReportMovedCopy (int slot, int drive, const string & original, const string & copy, uint64_t imageId, MemoryOnly memory)
{
    AddMovedCopy (MovedCopy { slot, drive, original, copy, imageId, false, memory });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::AddMovedCopy
//
//  A copy of the copy, when another program changed that one too, is reported
//  once, against the first file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::AddMovedCopy (const MovedCopy & added)
{
    bool  isKnown = false;



    for (MovedCopy & moved : m_movedCopies)
    {
        if (moved.slot == added.slot && moved.drive == added.drive && DiskFileOps::IsSameFile (moved.copy, added.original))
        {
            moved.copy    = added.copy;
            moved.imageId = added.imageId;
            isKnown       = true;
        }
    }

    if (!isKnown)
    {
        m_movedCopies.push_back (added);
    }

    SendCopyReports();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::DeferCopyReports / ResumeCopyReports
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::DeferCopyReports()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_copyReportDeferrals++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ResumeCopyReports
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ResumeCopyReports()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());
    ASSERT (m_copyReportDeferrals > 0);

    m_copyReportDeferrals--;

    SendCopyReports();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::TakeDeferredCopy
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::TakeDeferredCopy (int slot, int drive, const string & path, string & outOriginal, MemoryOnly & outMemory)
{
    auto  found   = std::find_if (m_movedCopies.begin(), m_movedCopies.end(), [&] (const MovedCopy & moved)
    {
        return !moved.isReadOnly && !moved.isFileNewer && moved.slot == slot && moved.drive == drive && DiskFileOps::IsSameFile (path, moved.copy);
    });
    bool  isFound = found != m_movedCopies.end();



    if (isFound)
    {
        outOriginal = found->original;
        outMemory   = found->memory;

        m_movedCopies.erase (found);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SendCopyReports
//
//  THE TEXT IS COMPOSED FROM THE BAY AS IT IS NOW: on the copy, empty, or with
//  another disk in it. A disk that reverse execution put back on its first file
//  is the disk that was copied, so it is reported as saved, not as replaced.
//
//  The report for a read-only or newer file states that the copy is in the
//  drive. When it isn't, the notice states the copy alone.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SendCopyReports()
{
    std::vector<MovedCopy>  copies;



    if (m_copyReportDeferrals == 0)
    {
        copies.swap (m_movedCopies);
    }

    for (const MovedCopy & moved : copies)
    {
        const Entry   & entry      = m_bays.GetBay (moved.slot, moved.drive);
        bool            isOnCopy   = entry.mounted && DiskFileOps::IsSameFile (entry.path, moved.copy);
        bool            isSameDisk = moved.imageId != 0 && m_bays.FindBay (moved.slot, moved.drive, moved.imageId) != nullptr;
        ChangePrompt    prompt;



        if ((moved.isReadOnly || moved.isFileNewer) && !isOnCopy)
        {
            EhmNotifyUser (DiskStoreMessages::FormatCopySavedMessage (moved.drive, moved.original, moved.copy).c_str());
            continue;
        }

        if (moved.isFileNewer)
        {
            prompt = ChangePrompt::ComposeNewerFileReport (moved.original, moved.drive, moved.copy, moved.isCut);
        }
        else if (moved.isReadOnly)
        {
            prompt = ChangePrompt::ComposeReadOnlyReport (moved.original, moved.drive, moved.copy);
        }
        else if (entry.mounted && !isOnCopy && !isSameDisk)
        {
            prompt = ChangePrompt::ComposeReplacedReport (moved.original, moved.drive, moved.copy, entry.path, moved.memory);
        }
        else
        {
            prompt = ChangePrompt::ComposeConflictReport (moved.original, moved.drive, moved.copy, isOnCopy, moved.memory);
        }

        if (m_hooks.reportSink)
        {
            m_hooks.reportSink (moved.slot, moved.drive, prompt);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SaveUnserializable
//
//  An image that would not serialize, in a file nobody changed: the session
//  is preserved losslessly beside the original before the loss is reported,
//  and the report includes the copy, because a save that cannot land is
//  exactly when the session's only lossless copy of the disk is the one
//  beside the original.
//
//  Before a client's eject, a written copy counts as saved, and the eject that
//  follows reports it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SaveUnserializable (Entry & entry, const shared_ptr<SaveJob> & job)
{
    PathDone  finish;



    finish = [this, job] (HRESULT hrCopy, const string & copyPath)
    {
        Entry       * bay     = m_bays.FindBay (job->slot, job->drive, job->imageId);
        bool          isSaved = job->moment == FlushMoment::EjectingForClient && SUCCEEDED (hrCopy);
        FlushOutcome  outcome;



        outcome.saveError        = job->hrSerialize;
        outcome.isUnserializable = true;
        outcome.recoveryError    = hrCopy;
        outcome.recoveryPath     = copyPath;

        job->situation.target = SaveTarget::Recovery;
        job->situation.save   = SUCCEEDED (hrCopy) ? SaveResult::Saved : SaveResult::Failed;

        if (bay != nullptr)
        {
            ReportSaveFailure (*bay, job->situation, outcome);
        }

        FinishSave (job->imageId, isSaved ? S_OK : job->hrSerialize, outcome, job->done);
    };

    if (IsCaptureUsed (*job))
    {
        WriteRecovery (entry, job->hrWoz, job->wozBytes, job->generations, finish);
    }
    else
    {
        TryWriteRecoveryImage (entry, finish);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FinishSave
//
//  The save is over: its done function receives the result, and the saves
//  requested while it was in flight start, in the order of the requests. A
//  disk that has left its bay has nothing left to save.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::FinishSave (uint64_t imageId, HRESULT hr, const FlushOutcome & outcome, SaveDone & done)
{
    std::vector<SaveRequest>  waiting;
    auto                      it      = m_waiting.find (imageId);



    if (it != m_waiting.end())
    {
        waiting = std::move (it->second);
        m_waiting.erase (it);
    }

    if (done)
    {
        done (hr, outcome);
    }

    StartWaitingSaves (imageId, waiting);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::StartWaitingSaves
//
//  The saves requested while a save was in flight or saves were deferred, in
//  the order of the requests. This can run in the completion of a debugger
//  client's save, so a request for the user, and the other way around, is
//  started as it was made.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::StartWaitingSaves (uint64_t imageId, std::vector<SaveRequest> & waiting)
{
    for (SaveRequest & request : waiting)
    {
        if (m_hooks.clientWork != nullptr)
        {
            m_hooks.clientWork->Run (request.isUnattended, [&] { StartWaitingSave (imageId, request); });
        }
        else
        {
            StartWaitingSave (imageId, request);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::StartWaitingSave
//
//  An automatic save requested at live is skipped once the machine is behind
//  live, because the image is at an earlier point in history by then.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::StartWaitingSave (uint64_t imageId, SaveRequest & request)
{
    Entry         * entry     = m_bays.FindImage (imageId);
    BaySituation    situation;



    situation.event        = BayEvent::Save;
    situation.moment       = request.moment;
    situation.isDirty      = true;
    situation.isAutomatic  = request.moment == FlushMoment::Background || request.moment == FlushMoment::GoingBehindLive;
    situation.isBehindLive = m_isBehindLive;

    if (request.next)
    {
        RunAfterSaves (imageId, std::move (request.next));
    }
    else if (entry != nullptr && BayPolicy::Decide (situation) != BayStep::Done)
    {
        Save (*entry, request.moment, std::move (request.done));
    }
    else if (request.done)
    {
        request.done (S_OK, FlushOutcome());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsUnattended
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsUnattended() const
{
    return m_hooks.clientWork != nullptr && m_hooks.clientWork->IsUnattended();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WaitForIo
//
//  For a caller that uses a result before it returns. With the inline queue
//  the work is done; with a threaded one the store's thread drains until it
//  is, for at most s_kSyncIoTimeoutMs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::WaitForIo (const IoWait & wait)
{
    HRESULT  hr = S_OK;



    if (!wait.isDone)
    {
        hr = m_hooks.ioQueue->WaitUntil ([&wait] () { return wait.isDone; }, s_kSyncIoTimeoutMs);
        CHR (hr);
    }

    CBREx (wait.isDone, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

    hr = wait.hr;
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportSaveFailure
//
//  Tells the user a dirty image could not be saved, through the shared EHM
//  notifier. The recovery copy's path is in the text when one was written.
//
//  A FAILED SAVE NOBODY ASKED FOR IS REPORTED ONCE PER MOUNT. Every spindown
//  saves again, and a failure reported at every one buries the user in the
//  same notice. A new recovery copy is news, and so is the first failure with
//  no copy. Every failure of a save the user asked for is reported.
//
//  WITH NO COPY, THE REPORT IS AN INFOBAR with a button that saves the disk to
//  another file. The notice is for a store with nowhere to put one.
//
//  A save for a debugger client reports nothing here. Its caller has the
//  result.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReportSaveFailure (Entry & entry, BaySituation situation, const FlushOutcome & outcome)
{
    MountedImageState  & state    = entry.sharedState;
    FlushMoment          moment   = situation.moment;
    string               copyPath = SUCCEEDED (outcome.recoveryError) ? outcome.recoveryPath : string();
    MemoryOnly           memory   = MemoryOnly::No;
    SaveFailureCause     cause    = outcome.isUnserializable ? SaveFailureCause::Unserializable : SaveFailureCause::Unwritable;
    BayStep              step     = BayStep::Done;
    wstring              notice;



    situation.isNews = state.ShouldReportSaveFailure (copyPath);
    step             = BayPolicy::Decide (situation);

    if (step == BayStep::Rescue)
    {
        situation.save = RescueOnTheWayOut (entry, entry.path, outcome.isUnserializable) ? SaveResult::Rescued : SaveResult::RescueFailed;
        step           = BayPolicy::Decide (situation);
    }
    else if (step == BayStep::AskWhereToSave && !AskBeforeEject (entry, outcome))
    {
        situation.canAsk = false;
        step             = BayPolicy::Decide (situation);
    }
    else if (step == BayStep::OfferSave)
    {
        if (m_questions.TryOfferSave (entry, cause, outcome.isUnserializable ? outcome.recoveryError : outcome.saveError, string()))
        {
            state.MarkSaveFailureReported (string());
        }
        else
        {
            situation.canAsk = false;
            step             = BayPolicy::Decide (situation);
        }
    }

    if (step == BayStep::Notify)
    {
        if (BayPolicy::IsLeaving (moment) && !outcome.isUnserializable)
        {
            memory = GetMemoryOnly (entry);
        }

        notice = (memory != MemoryOnly::No) ? FormatOnlyInMemory (entry.path, memory, moment)
                                            : DiskStoreMessages::FormatFlushLossMessage (entry.path, outcome, moment);
        EhmNotifyUser (notice.c_str());
        state.MarkSaveFailureReported (copyPath);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::DoesPathExist
//
//  Whether something is already sitting at a path.
//
//  THROUGH THE FILE SEAM WHEN ONE IS INSTALLED, so a test that keeps its files
//  in memory is asked about the world it actually has. Reaching past it to the
//  filesystem would let the collision loop below hand out a name a test already
//  used.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::DoesPathExist (const string & path) const
{
    return m_files.GetFileOps().Exists (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FindFreePreservedPath
//
//  A preserved-copy name nothing is sitting at yet.
//
//  THE LOOP IS THE POINT. A one-second timestamp cannot keep the promise that
//  repeated conflicts accumulate rather than overwrite each other, and two
//  conflicts on one image inside a second is exactly what a build loop makes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FindFreePreservedPath (const string & imagePath, string & outPath) const
{
    return m_files.GetFileOps().FindFreePreservedPath (imagePath, PreservedCopy::MakeStamp (m_hooks.timestamp ? m_hooks.timestamp() : time (nullptr)), outPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::CommitFile
//
//  A write whose result its caller uses before it returns: a salvaged copy,
//  a copy chosen in an answer. It runs on the I/O queue, and this waits for
//  it.
//
//  THROUGH THE FLUSH SINK WHEN ONE IS INSTALLED, so a test captures every
//  write in one place. Otherwise through DurableCommit, over the file seam when
//  the shell installed one and over a local Win32DiskFileIo when not, so a
//  copy or an image is never found half-written. A half-written preserved copy
//  is worthless at the moment the user opens it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::CommitFile (const string & path, const vector<Byte> & bytes, CommitMode mode)
{
    HRESULT             hr   = S_OK;
    shared_ptr<IoWait>  wait = std::make_shared<IoWait>();
    DiskFileOps         ops  = m_files.GetFileOps();



    m_hooks.ioQueue->Post ([wait, ops, path, bytes, mode] { wait->hr = ops.Commit (path, bytes, mode); },
                             [wait] { wait->isDone = true; });

    hr = WaitForIo (*wait);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SaveLoadedImage
//
//  SERIALIZED FROM THE MOUNTED IMAGE, NOT COPIED FROM THE FILE. The copy
//  exists because the file no longer has this version.
//
//  A name already reserved is used as it is. Choosing a fresh one here is
//  what let a question and a save disagree about where the copy went.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SaveLoadedImage (Entry & entry, const string & path, CopyDone done)
{
    vector<Byte>  bytes;
    HRESULT       hr = (entry.image != nullptr) ? entry.image->Serialize (bytes) : E_FAIL;



    if (FAILED (hr) && entry.image != nullptr)
    {
        hr = WozLoader::Serialize (*entry.image, bytes);
        WriteWozVersion (entry, hr, bytes, entry.image->GetTrackGenerations(), std::move (done));
    }
    else if (FAILED (hr))
    {
        if (done)
        {
            done (hr, path, ImageIdentity());
        }
    }
    else
    {
        WriteDiskCopy (entry, path, bytes, entry.image->GetTrackGenerations(), std::move (done));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WriteDiskCopy
//
//  A copy this mount wrote, at `path`, is written again. It has to be as it was
//  written, and in no other drive. Any other file at `path` is another
//  program's or another disk's, so the copy goes to a new file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::WriteDiskCopy (Entry & entry, const string & path, const vector<Byte> & source, const vector<uint64_t> & generations, CopyDone done)
{
    struct CopyJob
    {
        int            slot        = 0;
        int            drive       = 0;
        uint64_t       imageId     = 0;
        string         imagePath;
        string         stamp;
        string         target;
        bool           isEarlier   = false;
        ImageIdentity  copyIdentity;
        vector<Byte>   bytes;
        HRESULT        hr          = S_OK;
        ImageIdentity  after;
    };



    shared_ptr<CopyJob>        job         = std::make_shared<CopyJob>();
    const MountedImageState  & state       = entry.sharedState;
    DiskFileOps                ops         = m_files.GetFileOps();
    int                        otherSlot   = -1;
    int                        otherDrive  = -1;
    bool                       isElsewhere = m_bays.IsFileInAnotherBay (path, entry.slot, entry.drive, otherSlot, otherDrive);



    job->slot         = entry.slot;
    job->drive        = entry.drive;
    job->imageId      = entry.image->GetImageId();
    job->imagePath    = entry.path;
    job->stamp        = PreservedCopy::MakeStamp (m_hooks.timestamp ? m_hooks.timestamp() : time (nullptr));
    job->target       = isElsewhere ? string() : path;
    job->isEarlier    = !isElsewhere && state.IsPreservedWritten() && MountedImageState::IsSamePath (path, state.GetPreservedPath());
    job->copyIdentity = state.GetPreservedIdentity();
    job->bytes        = source;

    m_hooks.ioQueue->Post ([job, ops]
    {
        if (job->isEarlier && ops.IsCopyIntact (job->target, job->copyIdentity))
        {
            job->hr = ops.Commit (job->target, job->bytes, CommitMode::Replace);
        }
        else
        {
            job->hr = ops.WriteNewPreservedCopy (job->imagePath, job->stamp, job->bytes, job->target);
        }

        if (SUCCEEDED (job->hr))
        {
            job->after = ops.ReadIdentity (job->target);
        }
    },
    [this, job, generations, done]
    {
        Entry  * bay = m_bays.FindBay (job->slot, job->drive, job->imageId);



        if (SUCCEEDED (job->hr))
        {
            NoteWritten (job->imageId, generations);
        }

        if (bay != nullptr && SUCCEEDED (job->hr))
        {
            ApplyWritten (*bay->image, job->bytes, generations);
        }

        if (done)
        {
            done (job->hr, job->target, job->after);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::WriteWozVersion
//
//  The copy of a disk its format can't store, in the recovery copy beside its
//  file. The bay moves onto the copy or its disk is replaced, so the disk
//  becomes a WOZ. The next save would fail in the format it had.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::WriteWozVersion (Entry & entry, HRESULT hrWoz, const vector<Byte> & wozBytes, const vector<uint64_t> & generations, CopyDone done)
{
    shared_ptr<vector<Byte>>  bytes   = std::make_shared<vector<Byte>> (wozBytes);
    int                       slot    = entry.slot;
    int                       drive   = entry.drive;
    uint64_t                  imageId = entry.image->GetImageId();



    WriteRecovery (entry, hrWoz, wozBytes, generations, [this, bytes, slot, drive, imageId, generations, done] (HRESULT hr, const string & path)
    {
        Entry          * bay = m_bays.FindBay (slot, drive, imageId);
        ImageIdentity    identity;



        if (bay != nullptr && SUCCEEDED (hr))
        {
            identity = bay->sharedState.GetRecoveryIdentity();
            bay->image->ConvertToWoz();
            ApplyWritten (*bay->image, *bytes, generations);
        }

        if (done)
        {
            done (hr, path, identity);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ApplyWritten
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ApplyWritten (DiskImage & image, const vector<Byte> & bytes, const vector<uint64_t> & generations)
{
    if (image.GetTrackGenerations() == generations)
    {
        image.MarkSaved (bytes);
    }
    else
    {
        image.SetSourceOutdated();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::NoteWritten
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::NoteWritten (uint64_t imageId, const vector<uint64_t> & generations)
{
    std::erase_if (m_unsavedAtLeave, [&] (const UnsavedDisk & disk) { return disk.imageId == imageId && disk.generations == generations; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Flush / FlushAll
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::Flush (int slot, int drive)
{
    HRESULT   hr = S_OK;



    CBRAEx (slot >= 0 && slot < DiskBayTable::kSlotCount && drive >= 0 && drive < DiskBayTable::kDriveCount, E_INVALIDARG);

    hr = FlushEntry (m_bays.GetBay (slot, drive), FlushMoment::Running);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Flush, through the I/O queue
//
//  The save of one bay a person asked for, with done called on the store's
//  thread when it is over.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::Flush (int slot, int drive, std::function<void (HRESULT)> done)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        done (E_INVALIDARG);
    }
    else
    {
        Save (m_bays.GetBay (slot, drive), FlushMoment::Running, [done] (HRESULT hr, const FlushOutcome & outcome)
        {
            UNREFERENCED_PARAMETER (outcome);

            done (hr);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetImageWriteProtect
//
//  Change a mounted WOZ or 2IMG image's write-protect flag in its backing
//  file, by patching the one byte that has it. The flag lives inside the file,
//  so the change has to be written; the question is how much of the file is
//  rewritten for it. The answer here is one byte, plus a WOZ's header CRC.
//
//  The path this replaces sent the flag through DiskImage::Serialize, the full
//  rebuild-from-model writer. Everything that writer could not reproduce was
//  lost on a menu click -- no guest write, no emulation, just a click -- and
//  it fired in both directions, so un-protecting a preservation dump before
//  writing to it rewrote it too. Now the guarantee does not depend on the
//  writer reproducing every field: the bytes are never parsed, so they cannot
//  be damaged.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::SetImageWriteProtect (int slot, int drive, bool writeProtected)
{
    HRESULT             hr        = S_OK;
    shared_ptr<IoWait>  wait      = std::make_shared<IoWait>();
    bool                isWriting = m_writeEnds.IsWriting (slot, drive);



    CBREx (!isWriting, HRESULT_FROM_WIN32 (ERROR_BUSY));

    SetImageWriteProtect (slot, drive, writeProtected, [wait] (HRESULT hrSet)
    {
        wait->hr     = hrSet;
        wait->isDone = true;
    });

    hr = WaitForIo (*wait);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetImageWriteProtect, through the I/O queue
//
//  The checks run here; the save of guest writes, the read, the patch and
//  the commit run on the I/O queue; the live image and the bay's identity
//  follow the file in the completion, and only once the file has changed, so
//  after a failed write the two agree.
//
//  A damaged image is declined outright. Patching the flag byte recomputes
//  the header checksum, and that checksum failing to match IS the damage
//  report -- so the one write that is otherwise harmless is the one write
//  that would destroy the evidence.
//
//  Guest writes go out FIRST, while the image accepts a save. Patching the
//  flag byte afterwards edits a file that already has them; doing it the
//  other way round would strand them behind the gate this call is about to
//  close. This all happens after the end of a guest write, since protection
//  would cut the write off.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SetImageWriteProtect (int slot, int drive, bool writeProtected, std::function<void (HRESULT)> done)
{
    HRESULT   hr        = S_OK;
    bool      isValid   = DiskBayTable::IsValidBay (slot, drive);
    bool      isDamaged = false;
    bool      hasPath   = false;
    bool      hasFlag   = false;
    bool      isTwoImg  = false;
    uint64_t  imageId   = 0;
    string    path;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    CBRAEx (isValid, E_INVALIDARG);

    {
        Entry &  entry = m_bays.GetBay (slot, drive);

        CBREx (entry.mounted && entry.image != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_READY));
        isTwoImg = entry.image->IsTwoImg();
        hasFlag  = isTwoImg || entry.format == DiskFormat::Woz;
        CBRAEx (hasFlag, E_INVALIDARG);
        hasPath = !entry.path.empty();
        CBR (hasPath);

        isDamaged = entry.image->IsDamaged();
        CBRN (!isDamaged, DiskStoreMessages::FormatDamagedImageMessage (entry.path, entry.image->HasDamagedTracks()).c_str());

        imageId = entry.image->GetImageId();
        path    = entry.path;

        SaveBeforeProtect (entry, [this, slot, drive, imageId, path, isTwoImg, writeProtected, done] (HRESULT hrSave)
        {
            const Entry  * saved = m_bays.FindBay (slot, drive, imageId);



            if (FAILED (hrSave))
            {
                done (hrSave);
            }
            else
            {
                //  The save can move the bay onto a copy.
                DeferSaves (imageId);
                PatchWriteProtectFlag (slot, drive, imageId,
                                       (saved != nullptr) ? saved->path : path,
                                       (saved != nullptr) ? saved->image->IsTwoImg() : isTwoImg,
                                       writeProtected, done);
            }
        });
    }

Error:
    if (FAILED (hr))
    {
        done (hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PatchWriteProtectFlag
//
//  I/O thread: the file is read, its WOZ INFO flag byte set and the header CRC
//  recomputed, or its 2IMG lock bit set, and the bytes committed. In the completion, while the same
//  disk is in the bay, the live image's flag follows the file, and the
//  bay's identity moves with this store's write, as after a save, so the
//  next poll does not report a change the user made from the Disk menu as
//  one made outside Casso. Saves of the disk start only after that, so a save
//  compares the file with the identity after the patch.
//
//  A FILE ANOTHER PROGRAM CHANGED IS NOT PATCHED. The job compares the file
//  with the bay's identity first, as a save does; patching it would write
//  over the change with the flag set, and moving the identity to the patched
//  file would hide the change from the reload, which picks it up instead. The
//  change is noted here, since the watcher can have missed it.
//
//  A guest write during the job is not in the file, and a protected disk is
//  never saved. The change starts over, with a save.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::PatchWriteProtectFlag (int slot, int drive, uint64_t imageId, const string & path,
                                            bool isTwoImg, bool writeProtected, std::function<void (HRESULT)> done)
{
    struct PatchJob
    {
        HRESULT           hr        = S_OK;
        bool              isChanged = false;
        ImageIdentity     recorded;
        ImageIdentity     after;
        vector<uint64_t>  generations;
    };

    shared_ptr<PatchJob>  job  = std::make_shared<PatchJob>();
    DiskFileOps           ops  = m_files.GetFileOps();
    Entry               * disk = m_bays.FindBay (slot, drive, imageId);



    if (disk != nullptr)
    {
        job->recorded    = disk->sharedState.GetIdentity();
        job->generations = disk->image->GetTrackGenerations();
    }

    m_hooks.ioQueue->Post ([job, ops, path, isTwoImg, writeProtected]
    {
        vector<Byte>  bytes;



        job->isChanged = job->recorded.recorded && !job->recorded.Matches (ops.ReadIdentity (path));
        job->hr        = job->isChanged ? E_CHANGED_STATE : S_OK;

        if (SUCCEEDED (job->hr))
        {
            job->hr = ops.Read (path, bytes);
        }

        if (SUCCEEDED (job->hr))
        {
            job->hr = isTwoImg ? TwoImgContainer::SetLocked (bytes, writeProtected) : WozLoader::SetWriteProtectFlag (bytes, writeProtected);
        }

        if (SUCCEEDED (job->hr))
        {
            job->hr = ops.Commit (path, bytes, CommitMode::Replace);
        }

        if (SUCCEEDED (job->hr))
        {
            job->after = ops.ReadIdentity (path);
        }
    },
    [this, job, slot, drive, imageId, path, writeProtected, done]
    {
        Entry  * entry   = m_bays.FindBay (slot, drive, imageId);
        bool     isAgain = false;



        if (FAILED (job->hr) && !job->isChanged)
        {
            EhmNotifyUser (DiskStoreMessages::FormatFlushLossMessage (path, job->hr).c_str());
        }
        else if (job->isChanged && entry != nullptr)
        {
            //  A stated intent can be in the inbox.
            m_inbox.Drain (m_bays);

            if (!entry->sharedState.GetPending().seen)
            {
                entry->sharedState.NoteChange (0, ExternalChangeIntent::Unstated);
            }
        }
        else if (SUCCEEDED (job->hr) && entry != nullptr)
        {
            isAgain = writeProtected && IsSaveDue (*entry, job->generations);

            if (entry->sharedState.GetIdentity().recorded)
            {
                entry->sharedState.SetIdentity (job->after);
                m_writeNotes.NoteFileWritten (path, imageId, job->after);
            }
        }

        if (SUCCEEDED (job->hr) && entry != nullptr && !isAgain)
        {
            entry->image->SetImageWriteProtected (writeProtected);
            m_bays.MarkStatusChanged();
            m_bays.NotifyMediaChanged();
        }

        ResumeSaves (imageId);

        if (isAgain)
        {
            SetImageWriteProtect (slot, drive, writeProtected, done);
        }
        else
        {
            done (job->hr);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetImageRealSpeed
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::SetImageRealSpeed (int slot, int drive, bool isRealSpeed)
{
    HRESULT             hr   = S_OK;
    shared_ptr<IoWait>  wait = std::make_shared<IoWait>();



    SetImageRealSpeed (slot, drive, isRealSpeed, [wait] (HRESULT hrSet)
    {
        wait->hr     = hrSet;
        wait->isDone = true;
    });

    hr = WaitForIo (*wait);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetImageRealSpeed, through the I/O queue
//
//  The checks run here, and the file work in PatchRealSpeedKey. With a save
//  of the disk in flight, the file work starts after it, because the save
//  would otherwise replace the file without the key. Behind live that wait
//  is declined, because a save requested there could write guest writes from
//  the past.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SetImageRealSpeed (int slot, int drive, bool isRealSpeed, std::function<void (HRESULT)> done)
{
    HRESULT   hr         = S_OK;
    bool      isValid    = DiskBayTable::IsValidBay (slot, drive);
    bool      isWritable = false;
    bool      isSaving   = false;
    bool      isBlocked  = false;
    uint64_t  imageId    = 0;
    string    path;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    CBRAEx (isValid, E_INVALIDARG);

    {
        Entry &  entry = m_bays.GetBay (slot, drive);

        isWritable = entry.mounted && entry.image != nullptr && entry.format == DiskFormat::Woz && !entry.path.empty();
        CBR (isWritable);

        isWritable = !entry.image->IsWriteProtected();
        CBR (isWritable);

        imageId   = entry.image->GetImageId();
        path      = entry.path;
        isSaving  = IsSaving (imageId);
        isBlocked = isSaving && m_bays.IsFlushHeld();
        CBREx (!isBlocked, HRESULT_FROM_WIN32 (ERROR_BUSY));

        if (isSaving)
        {
            Save (entry, FlushMoment::Running, [this, slot, drive, imageId, path, isRealSpeed, done] (HRESULT hrSave, const FlushOutcome & outcome)
            {
                const Entry  * saved = m_bays.FindBay (slot, drive, imageId);



                UNREFERENCED_PARAMETER (outcome);

                if (FAILED (hrSave))
                {
                    done (hrSave);
                }
                else
                {
                    //  The save can move the bay onto a copy.
                    DeferSaves (imageId);
                    PatchRealSpeedKey (slot, drive, imageId, (saved != nullptr) ? saved->path : path, isRealSpeed, done);
                }
            });
        }
        else
        {
            DeferSaves (imageId);
            PatchRealSpeedKey (slot, drive, imageId, path, isRealSpeed, done);
        }
    }

Error:
    if (FAILED (hr))
    {
        done (hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PatchRealSpeedKey
//
//  I/O thread: the file is read, its real speed key set, and the bytes
//  committed. In the completion, while the same disk is in the bay, the bay's
//  file identity is updated to match, as after a save. A file already changed
//  outside Casso is not written, since that would hide the change from the
//  monitor. Saves of the disk are deferred by the caller, and start after the
//  completion.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::PatchRealSpeedKey (int slot, int drive, uint64_t imageId, const string & path,
                                     bool isRealSpeed, std::function<void (HRESULT)> done)
{
    struct PatchJob
    {
        HRESULT        hr = S_OK;
        ImageIdentity  recorded;
        ImageIdentity  after;
        vector<Byte>   bytes;
    };

    shared_ptr<PatchJob>  job   = std::make_shared<PatchJob>();
    DiskFileOps           ops   = m_files.GetFileOps();
    Entry               * entry = m_bays.FindBay (slot, drive, imageId);



    if (entry != nullptr)
    {
        job->recorded = entry->sharedState.GetIdentity();
    }

    m_hooks.ioQueue->Post ([job, ops, path, isRealSpeed]
    {
        bool  isChanged = job->recorded.recorded && !job->recorded.Matches (ops.ReadIdentity (path));



        job->hr = isChanged ? E_CHANGED_STATE : S_OK;

        if (SUCCEEDED (job->hr))
        {
            job->hr = ops.Read (path, job->bytes);
        }

        if (SUCCEEDED (job->hr))
        {
            job->hr = WozRealSpeedTag::Write (job->bytes, isRealSpeed);
        }

        if (SUCCEEDED (job->hr))
        {
            job->hr = ops.Commit (path, job->bytes, CommitMode::Replace);
        }

        if (SUCCEEDED (job->hr))
        {
            job->after = ops.ReadIdentity (path);
        }
    },
    [this, job, slot, drive, imageId, path, done]
    {
        Entry        * bay = m_bays.FindBay (slot, drive, imageId);
        WozMetadata    meta;



        if (SUCCEEDED (job->hr) && bay != nullptr)
        {
            if (bay->sharedState.GetIdentity().recorded)
            {
                bay->sharedState.SetIdentity (job->after);
                m_writeNotes.NoteFileWritten (path, imageId, job->after);
            }

            //  The next save re-serializes the image, so the image needs the
            //  key too.
            meta    = bay->image->GetWozMetadata();
            job->hr = WozRealSpeedTag::CopyCassTo (job->bytes, meta);

            if (SUCCEEDED (job->hr))
            {
                bay->image->SetWozMetadata (meta);
            }
        }

        ResumeSaves (imageId);
        done (job->hr);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushAll
//
//  MOST FLUSHES HAPPEN WITH THE MACHINE RUNNING, AND NOBODY ASKED FOR THEM.
//  After a spindown, a machine switch or a soft reset, every bay and every
//  pump is in place, so a failure among them is a question like any other.
//  Only the last flush of the process is different, which is why it goes
//  through a separate call.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushAll()
{
    return FlushEveryBay (FlushMoment::Background);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushAllForReplace
//
//  The flush before the disks in the drives are replaced, by a machine switch
//  or a state. A disk whose file changed goes to a new file with a report and
//  no question, because it is replaced whatever the answer is.
//
//  The flush reports a failure to the user. A disk with a current recovery copy
//  counts as saved.
//
//  Behind live the disks' files already have the newest writes, and a disk's
//  bay has an older version, so nothing is written. A disk whose newest writes
//  are in no file declines the replacement.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushAllForReplace (std::string & outUnsavedPath, bool isStateSaved)
{
    CopyReportDeferral  reports   (*this);
    HRESULT             hr        = S_OK;
    HRESULT             hrFlush   = S_OK;
    bool                isUnsaved = false;



    outUnsavedPath.clear();

    hrFlush = FlushEveryBay (isStateSaved ? FlushMoment::ReplacingInState : FlushMoment::ReplacingAll);

    if (m_isBehindLive && !m_waiting.empty())
    {
        hrFlush = m_hooks.ioQueue->WaitUntil ([this] { return m_waiting.empty(); }, s_kSyncIoTimeoutMs);
    }

    if (!m_unsavedAtLeave.empty())
    {
        isUnsaved      = true;
        outUnsavedPath = m_unsavedAtLeave.front().path;
    }

    for (int slot = 0; slot < DiskBayTable::kSlotCount && !isUnsaved && !m_isBehindLive; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount && !isUnsaved; drive++)
        {
            Entry  & entry = m_bays.GetBay (slot, drive);



            if (!AreWritesSaved (entry))
            {
                isUnsaved      = true;
                outUnsavedPath = entry.path;
            }
        }
    }

    CBREx (!isUnsaved, FAILED (hrFlush) ? hrFlush : STG_E_CANTSAVE);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushAllForShutdown
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushAllForShutdown()
{
    return FlushEveryBay (FlushMoment::ShuttingDown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushForClientEject
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushForClientEject (int slot, int drive)
{
    HRESULT  hr      = S_OK;
    bool     isValid = DiskBayTable::IsValidBay (slot, drive);



    CBRAEx (isValid, E_INVALIDARG);

    hr = FlushEntry (m_bays.GetBay (slot, drive), FlushMoment::EjectingForClient);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::FindMoveReason
//
////////////////////////////////////////////////////////////////////////////////

ImageMoveReason DiskFlusher::FindMoveReason (const string & path, const ImageIdentity & recorded, bool isNewer) const
{
    ImageIdentity    now    = m_files.GetFileOps().ReadIdentity (path);
    ImageMoveReason  reason = ImageMoveReason::NotWritten;



    if (isNewer)
    {
        reason = ImageMoveReason::FileNewer;
    }
    else if (!now.recorded)
    {
        reason = ImageMoveReason::FileNotOpened;
    }
    else if (recorded.recorded && !recorded.Matches (now))
    {
        reason = ImageMoveReason::FileChanged;
    }

    return reason;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushAllForClose
//
//  A disk's new file is the bay's path after the flush, or the recovery copy of
//  a disk its format can't store. It can also be a copy written before the
//  close, with the question about the changed file on screen or yet to open.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::FlushAllForClose (bool isCopyAllowed, std::vector<UnsavedDiskReport> & outDisks)
{
    FlushMoment  moment = isCopyAllowed ? FlushMoment::ClosingWithCopies : FlushMoment::ClosingInPlace;



    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            Entry                    & entry   = m_bays.GetBay (slot, drive);
            const MountedImageState  & state   = entry.sharedState;
            UnsavedDiskReport          report  { entry.path, std::string() };
            bool                       isCut   = state.IsHistoryCut() || m_isBehindLive;
            ImageIdentity              before  = state.GetIdentity();
            bool                       isNewer = state.IsFileNewer() || state.IsHistoryCut() || m_isBehindLive;
            HRESULT                    hr      = FlushEntry (entry, moment);
            bool                       hasCopy = state.IsCopyUnreported() || (state.GetQuestion().IsBlocking() && state.IsPreservedWritten());



            if (SUCCEEDED (hr) && entry.path != report.path)
            {
                report.copyPath = entry.path;
            }
            else if (SUCCEEDED (hr) && hasCopy)
            {
                report.copyPath = state.GetPreservedPath();
            }
            else if (FAILED (hr) && IsRecoveryCurrent (entry))
            {
                report.copyPath = state.GetRecoveryPath();
            }
            else if (FAILED (hr) && entry.image != nullptr && !entry.image->IsDirty())
            {
                report.memory = GetMemoryOnly (entry);
            }

            if (report.IsSaved())
            {
                report.reason = FindMoveReason (report.path, before, isNewer);
                report.isCut  = isCut;
            }

            if (FAILED (hr) || report.IsSaved())
            {
                outDisks.push_back (report);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushAllUnlessHeld
//
//  The motor spinning down, a reset and a power cycle flush through here.
//  While the machine is behind live in its recorded history, or a replay is
//  running, the guest's writes are machine state that a step can still
//  change, so these moments leave the file alone.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushAllUnlessHeld()
{
    HRESULT  hr = S_OK;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    BAIL_OUT_IF (!IsAutomaticSaveDue(), S_OK);

    hr = FlushAll();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsAutomaticSaveDue
//
//  Whether an automatic save of a disk with writes would run now.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsAutomaticSaveDue() const
{
    BaySituation  situation;



    situation.event       = BayEvent::Save;
    situation.moment      = FlushMoment::Background;
    situation.isDirty     = true;
    situation.isAutomatic = true;
    situation.isFlushHeld = m_bays.IsFlushHeld();
    situation.isReplaying = m_bays.IsReplaying();

    return BayPolicy::Decide (situation) != BayStep::Done;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveAllUnlessHeld
//
//  The motor spinning down. The same moment and the same rules as
//  FlushAllUnlessHeld, but the file work is posted and this returns at once,
//  so the CPU thread does not wait on the disk's file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SaveAllUnlessHeld()
{
    int  slot  = 0;
    int  drive = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (IsAutomaticSaveDue())
    {
        for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                Save (m_bays.GetBay (slot, drive), FlushMoment::Background, nullptr);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveBeforeHistory
//
//  The disks are saved while the machine is live, so each disk's file has its
//  newest version wherever reverse execution goes. The bytes are taken here,
//  and the completions run in the wait, before the machine moves. When the wait
//  runs out the step goes ahead: the save in flight writes the bytes taken
//  here, and one queued behind it is skipped.
//
//  AN INSERT IN PROGRESS ENDS FIRST, so it is a change to the machine at live. One
//  that ended after the step would replace a disk from the past. An insert that
//  takes longer than the wait is canceled.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::SaveBeforeHistory()
{
    HRESULT          hr    = S_OK;
    shared_ptr<int>  left  = std::make_shared<int> (DiskBayTable::kSlotCount * DiskBayTable::kDriveCount);
    int              slot  = 0;
    int              drive = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_changes.FinishAll (s_kLeaveLiveTimeoutMs, MountFailure::BehindLive);

    m_livePosition = (m_hooks.position != nullptr) ? *m_hooks.position : 0;

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            Save (m_bays.GetBay (slot, drive), FlushMoment::GoingBehindLive, [left] (HRESULT, const FlushOutcome &) { (*left)--; });
        }
    }

    if (*left > 0)
    {
        hr = m_hooks.ioQueue->WaitUntil ([left] { return *left == 0; }, s_kLeaveLiveTimeoutMs);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteBehindLive
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::NoteBehindLive()
{
    int  slot  = 0;
    int  drive = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_isBehindLive = false;
    m_unsavedAtLeave.clear();
    m_liveDisks.clear();

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            Entry  & entry = m_bays.GetBay (slot, drive);

            if (entry.mounted && entry.image != nullptr)
            {
                LiveDisk &  live = m_liveDisks.emplace_back();



                live.imageId = entry.image->GetImageId();
                live.tracks.Capture (*entry.image, nullptr);
            }

            if (!AreWritesSaved (entry))
            {
                UnsavedDisk  disk { entry.image->GetImageId(), entry.path, entry.image->GetTrackGenerations(), slot, drive };



                disk.error = SerializeUnsaved (*entry.image, disk);
                m_unsavedAtLeave.push_back (std::move (disk));
            }
        }
    }

    m_isBehindLive = true;
    m_writeEnds.SetBehindLive (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReturnToLive
//
//  Loading a machine snapshot marks each track it changes as dirty. A disk
//  back at the version in its file is clean again, so it isn't written twice.
//  One left at an earlier point, where the user discarded the history after it,
//  is dirty, and the next save writes it.
//
//  A disk whose writes from live are in no file is reported through the hooks.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReturnToLive()
{
    int                       slot  = 0;
    int                       drive = 0;
    std::vector<UnsavedDisk>  lost;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (m_isBehindLive)
    {
        m_isBehindLive = false;

        lost = TakeUnsavedAtLeave();

        for (const UnsavedDisk & disk : lost)
        {
            if (m_hooks.lostWriteSink)
            {
                m_hooks.lostWriteSink (disk.slot, disk.drive, disk.path, disk.bytes, disk.isWoz, disk.error);
            }
        }

        for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                Entry  & entry = m_bays.GetBay (slot, drive);

                if (entry.mounted && entry.image != nullptr)
                {
                    entry.image->ClearDirtyIfSaved();

                    if (IsOlderThanLive (entry))
                    {
                        entry.sharedState.SetFileNewer  (true);
                        entry.sharedState.SetHistoryCut (true);
                    }

                    //  Its file was written since from a later insert of it, so
                    //  the disk is in no file.
                    if (entry.sharedState.IsFileNewer())
                    {
                        entry.image->SetSourceOutdated();
                        entry.image->MarkDirty();
                    }

                    if (entry.image->IsDirty())
                    {
                        ReleaseLiveCopy (entry.sharedState, slot, drive, entry.path);
                    }
                }
            }
        }

        m_liveDisks.clear();
        m_writeEnds.SetBehindLive (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsLiveVersion
//
//  A write open on a flux track was committed by the save at live, so it is
//  committed ahead of the comparison.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsLiveVersion (Entry & entry) const
{
    DiskTrackSnapshot  now;



    entry.image->CommitPendingWrite();
    now.Capture (*entry.image, nullptr);

    return std::ranges::any_of (m_liveDisks, [&entry, &now] (const LiveDisk & live)
    {
        return live.imageId == entry.image->GetImageId() && live.tracks.HasSameTracks (now);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsOlderThanLive
//
//  A machine short of that position is live there because the later history was
//  dropped, and its disk is the one to save. A write open on a flux track was
//  committed by the save at live, so it is committed ahead of the comparison.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsOlderThanLive (Entry & entry) const
{
    bool               isAtEnd = m_hooks.position != nullptr && *m_hooks.position >= m_livePosition;
    bool               isOlder = false;
    DiskTrackSnapshot  now;



    if (isAtEnd && entry.image->IsDirty())
    {
        entry.image->CommitPendingWrite();
        now.Capture (*entry.image, nullptr);

        for (const LiveDisk & live : m_liveDisks)
        {
            isOlder = isOlder || (live.imageId == entry.image->GetImageId() && !live.tracks.HasSameTracks (now));
        }
    }

    return isOlder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsSameAsFile
//
//  Compared with the file's bytes from its last read or save, so this does no
//  file work. A WOZ file from another program can have the disk's tracks in
//  other bytes than Casso writes. A file another program changed since is found
//  by the next save.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsSameAsFile (const Entry & entry)
{
    HRESULT            hr         = S_OK;
    bool               isCurrent  = entry.image->IsSourceCurrent();
    bool               isSame     = false;
    vector<Byte>       disk;
    DiskImage          onFile;
    DiskTrackSnapshot  diskTracks;
    DiskTrackSnapshot  fileTracks;



    BAIL_OUT_IF (!isCurrent, S_OK);

    hr     = entry.image->Serialize (disk);
    isSame = SUCCEEDED (hr) && disk == entry.image->GetSourceBytes();

    BAIL_OUT_IF (isSame || entry.format != DiskFormat::Woz, S_OK);

    onFile.LoadFromBytes (entry.format, entry.image->GetSourceBytes(), entry.path);

    BAIL_OUT_IF (!onFile.IsLoaded(), S_OK);

    diskTracks.Capture (*entry.image, nullptr);
    fileTracks.Capture (onFile, nullptr);

    isSame = diskTracks.HasSameTracks (fileTracks);

Error:
    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ReturnToBranchFile
//
//  No event comes for a file while another branch is in use, so its contents
//  are compared at each switch. A bay already on the file has the change events
//  for it, and is compared with the bytes from its last read or save.
//
//  A save in flight was started for the branch before, and its completion can
//  move the bay to a new file. With one that takes too long, the disk goes to a
//  new file.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFlusher::ReturnToBranchFile (int slot, int drive, const string & path)
{
    HRESULT        hr        = S_OK;
    Entry        & entry     = m_bays.GetBay (slot, drive);
    bool           hasDisk   = entry.mounted && entry.image != nullptr && !entry.path.empty() && m_hooks.isFileBacked;
    uint64_t       imageId   = hasDisk ? entry.image->GetImageId() : 0;
    bool           isSaving  = false;
    bool           isOnFile  = false;
    bool           isSame    = false;
    bool           canMove   = false;
    DiskFormat     format    = entry.format;
    ImageIdentity  identity;
    vector<Byte>   bytes;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    BAIL_OUT_IF (!hasDisk || path.empty(), S_OK);

    if (IsSaving (imageId))
    {
        hr = m_hooks.ioQueue->WaitUntil ([this, imageId] { return !IsSaving (imageId); }, s_kLeaveLiveTimeoutMs);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    isSaving = IsSaving (imageId);
    isOnFile = MountedImageState::IsSamePath (entry.path, path);

    if (!isSaving && isOnFile && !entry.sharedState.IsFileNewer())
    {
        isSame = IsSameAsFile (entry);

        if (isSame)
        {
            bytes = entry.image->GetSourceBytes();
            entry.image->MarkSaved (bytes);
        }
    }
    else if (!isSaving)
    {
        hr     = ReadBranchFile (path, identity, bytes);
        isSame = SUCCEEDED (hr) && TryMatchFile (entry, path, bytes);
        IGNORE_RETURN_VALUE (hr, S_OK);

        //  A new file is of the format of the bay's path.
        hr      = DiskSourceFormat::GetSourceFormatByExtension (path, format);
        canMove = isSame || (!isOnFile && SUCCEEDED (hr) && format == entry.format);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (canMove)
    {
        ReleaseLiveCopy (entry.sharedState, slot, drive, entry.path);

        entry.format = entry.image->GetSourceFormat();

        hr = m_repoint.RepointBayToFile (slot, drive, path, identity);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (!isSame)
    {
        entry.sharedState.SetFileNewer  (true);
        entry.sharedState.SetHistoryCut (false);
        entry.image->SetSourceOutdated();
        entry.image->MarkDirty();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::ReadBranchFile
//
//  The identity is from before the read, so a change during the read is found
//  as one made after it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::ReadBranchFile (const string & path, ImageIdentity & outIdentity, vector<Byte> & outBytes)
{
    struct FileRead
    {
        IoWait         wait;
        ImageIdentity  identity;
        vector<Byte>   bytes;
    };

    HRESULT               hr   = S_OK;
    shared_ptr<FileRead>  read = std::make_shared<FileRead>();
    DiskFileOps           ops  = m_files.GetFileOps();



    m_hooks.ioQueue->Post ([read, ops, path]
    {
        read->identity = ops.ReadIdentity (path);
        read->wait.hr  = ops.Read         (path, read->bytes);
    },
    [read] { read->wait.isDone = true; });

    hr = WaitForIo (read->wait);
    CHR (hr);

    outIdentity = read->identity;
    outBytes    = std::move (read->bytes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::TryMatchFile
//
//  A disk that a branch saved as a WOZ is a WOZ in memory. Another branch can
//  have it in a sector file, which the tracks of that branch serialize to.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::TryMatchFile (Entry & entry, const string & path, const vector<Byte> & bytes)
{
    HRESULT            hr         = S_OK;
    DiskFormat         before     = entry.image->GetSourceFormat();
    DiskFormat         format     = before;
    bool               isSectors  = false;
    bool               isSame     = false;
    MountDiagnosis     diagnosis;
    vector<Byte>       disk;
    DiskImage          onFile;
    DiskTrackSnapshot  tracks;
    DiskTrackSnapshot  tracksOnFile;



    hr = DiskSourceFormat::ResolveFormat (path, bytes, format, diagnosis);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    isSectors = format == DiskFormat::Dsk || format == DiskFormat::Do || format == DiskFormat::Po;
    BAIL_OUT_IF (format != before && format != DiskFormat::Woz && !isSectors, S_OK);

    entry.image->SetSourceFormat (format);

    hr     = entry.image->Serialize (disk);
    isSame = SUCCEEDED (hr) && disk == bytes;

    if (!isSame && format == DiskFormat::Woz)
    {
        onFile.LoadFromBytes (format, bytes, path);
        tracks.Capture       (*entry.image, nullptr);
        tracksOnFile.Capture (onFile, nullptr);

        isSame = onFile.IsLoaded() && tracks.HasSameTracks (tracksOnFile);
    }

    if (isSame)
    {
        entry.image->MarkSaved (bytes);
    }
    else
    {
        entry.image->SetSourceFormat (before);
    }

Error:
    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::LeaveNewerFiles
//
//  A save from live that is in flight here can put later writes in the file, so
//  its disk counts as one that differs.
//
//  When the later history was discarded, a disk with every write from live goes
//  to its file. That can be the case only when the save at live failed.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::LeaveNewerFiles (HistoryEnd end)
{
    bool  isAny = false;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            Entry  & entry    = m_bays.GetBay (slot, drive);
            bool     hasBay   = entry.mounted && entry.image != nullptr && !entry.path.empty();
            bool     isSaving = hasBay && IsSaving (entry.image->GetImageId());
            bool     isLive   = hasBay && end == HistoryEnd::Discarded && IsLiveVersion (entry);



            if (isLive)
            {
                continue;
            }

            //  ReturnToLive marks a disk clean that matches the bytes from
            //  before the save.
            if (isSaving)
            {
                entry.image->SetSourceOutdated();
            }

            if (hasBay && (isSaving || !IsSameAsFile (entry)))
            {
                entry.sharedState.SetFileNewer (true);
                entry.sharedState.SetHistoryCut (end == HistoryEnd::NotReplayed);
                entry.image->MarkDirty();

                isAny = true;
            }
        }
    }

    return isAny;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SerializeUnsaved
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::SerializeUnsaved (const DiskImage & image, UnsavedDisk & outDisk)
{
    HRESULT  hr = image.Serialize (outDisk.bytes);



    outDisk.isWoz = FAILED (hr);

    if (outDisk.isWoz)
    {
        hr = WozLoader::Serialize (image, outDisk.bytes);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::IsBackInBay
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::IsBackInBay (const UnsavedDisk & disk)
{
    const Entry  * entry = m_bays.FindImage (disk.imageId);
    HRESULT        hr    = S_OK;
    UnsavedDisk    now;



    BAIL_OUT_IF (entry == nullptr, S_OK);

    hr = SerializeUnsaved (*entry->image, now);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return entry != nullptr && !now.bytes.empty() && now.isWoz == disk.isWoz && now.bytes == disk.bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SaveUnsavedDisk
//
//  A save of the disk that is in flight has the same bytes, so it goes first.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::SaveUnsavedDisk (const UnsavedDisk & disk)
{
    HRESULT  hr      = S_OK;
    HRESULT  hrBytes = FAILED (disk.error) ? disk.error : STG_E_CANTSAVE;
    string   saved;
    bool     isDue   = !disk.bytes.empty();



    CBREx (isDue, hrBytes);

    if (IsSaving (disk.imageId))
    {
        hr = m_hooks.ioQueue->WaitUntil ([this, &disk] { return !IsSaving (disk.imageId); }, s_kSyncIoTimeoutMs);
        IGNORE_RETURN_VALUE (hr, S_OK);

        isDue = std::ranges::any_of (m_unsavedAtLeave, [&disk] (const UnsavedDisk & unsaved) { return unsaved.imageId == disk.imageId; });
        BAIL_OUT_IF (!isDue, S_OK);
    }

    hr = SaveLostDisk (disk, string(), saved);
    CHR (hr);

    AddMovedCopy (MovedCopy { disk.slot, disk.drive, disk.path, saved, 0, false, MemoryOnly::No, true });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::SaveLostDisk
//
//  The bytes are in the format of the disk's file, or WOZ, so the saved file has
//  that format's extension whatever the user typed. A file at that other name is
//  not replaced.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::SaveLostDisk (const UnsavedDisk & disk, const string & chosen, string & outPath)
{
    HRESULT             hr          = S_OK;
    shared_ptr<IoWait>  wait        = std::make_shared<IoWait>();
    shared_ptr<string>  target      = std::make_shared<string>();
    DiskFileOps         ops         = m_files.GetFileOps();
    string              stamp       = PreservedCopy::MakeStamp (m_hooks.timestamp ? m_hooks.timestamp() : time (nullptr));
    bool                isNameFixed = m_hooks.flushSink && m_hooks.fileIo == nullptr;
    fs::path            named       = chosen;
    int                 otherSlot   = -1;
    int                 otherDrive  = -1;
    bool                isInUse     = false;



    if (!chosen.empty())
    {
        named.replace_extension (disk.isWoz ? fs::path (".woz") : fs::path (disk.path).extension());
        isInUse = m_bays.IsFileInAnotherBay (named.string(), -1, -1, otherSlot, otherDrive);
    }

    CBREx (!isInUse, HRESULT_FROM_WIN32 (ERROR_BUSY));

    m_hooks.ioQueue->Post ([wait, target, ops, stamp, disk, chosen, named, isNameFixed]
    {
        if (chosen.empty() && disk.isWoz)
        {
            wait->hr = ops.WriteNewRecoveryImage (disk.path, disk.bytes, isNameFixed, *target);
        }
        else if (chosen.empty())
        {
            wait->hr = ops.WriteNewPreservedCopy (disk.path, stamp, disk.bytes, *target);
        }
        else if (disk.isWoz)
        {
            wait->hr = ops.CommitWozCopy (chosen, disk.bytes, *target);
        }
        else
        {
            *target  = named.string();
            wait->hr = ops.Commit (*target, disk.bytes, DiskFileOps::IsSameFile (*target, chosen) ? CommitMode::Replace : CommitMode::CreateNew);
        }
    },
    [wait] { wait->isDone = true; });

    hr = WaitForIo (*wait);
    CHR (hr);

    outPath = *target;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::TakeUnsavedAtLeave
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DiskFlusher::UnsavedDisk> DiskFlusher::TakeUnsavedAtLeave()
{
    HRESULT                   hr = S_OK;
    std::vector<UnsavedDisk>  unsaved;
    std::vector<UnsavedDisk>  lost;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    std::erase_if (m_unsavedAtLeave, [this] (const UnsavedDisk & disk) { return IsBackInBay (disk); });
    unsaved = m_unsavedAtLeave;

    for (UnsavedDisk & disk : unsaved)
    {
        hr = SaveUnsavedDisk (disk);

        if (FAILED (hr))
        {
            disk.error = hr;
            lost.push_back (disk);
        }
    }

    m_unsavedAtLeave.clear();

    return lost;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushEveryBay
//
//  What both of the above are, once the moment is decided.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFlusher::FlushEveryBay (FlushMoment moment)
{
    HRESULT   hr      = S_OK;
    HRESULT   hrFirst = S_OK;
    int       slot    = 0;
    int       drive   = 0;



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            hr = FlushEntry (m_bays.GetBay (slot, drive), moment);

            if (FAILED (hr) && SUCCEEDED (hrFirst))
            {
                hrFirst = hr;
            }
        }
    }

    return hrFirst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFlusher::AreAllWritesSaved
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFlusher::AreAllWritesSaved()
{
    int   slot    = 0;
    int   drive   = 0;
    bool  isSaved = true;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            isSaved = isSaved && AreWritesSaved (m_bays.GetBay (slot, drive));
        }
    }

    return isSaved;
}
