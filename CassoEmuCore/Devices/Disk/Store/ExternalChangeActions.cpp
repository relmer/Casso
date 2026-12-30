#include "Pch.h"

#include "Devices/Disk/Store/ExternalChangeActions.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayPolicy.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskFileOps.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/WriteEndQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::ResolvePendingChange
//
//  The answer to a question this store asked.
//
//  THE BYTES ARE READ AGAIN HERE RATHER THAN KEPT FROM THE QUESTION. The user
//  may have run two more builds while the prompt sat on the screen, and the
//  version they mean is the one they just built -- not the one that was on disk
//  when the question was composed.
//
//  AN INSERT DURING A SAVE RUNS AFTER IT. The question is outstanding until
//  then, so the save writes the copy with the bay on its file, and the reload
//  reports it. An eject or a mount that ends first clears the question, and the
//  answer is dropped. Saves are then deferred until the insert is over.
//
//  AN ANSWER DURING A GUEST WRITE RUNS AT THE END OF IT, with the question
//  outstanding until then. A save in the middle of a sector fails, and an
//  insert would put the rest of the write on another disk. The motor can be on.
//
//  A DISK THE USER PICKED OVER ITS FILE IS ONLY IN MEMORY until its copy is
//  written, so an eject or an insert before that saves it.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::ResolvePendingChange (int slot, int drive, uint64_t questionId, ChangeAction chosen, const string & savePath)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());



    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return;
    }

    {
        Entry         & entry     = m_bays.GetBay (slot, drive);
        uint64_t        imageId   = (entry.image != nullptr) ? entry.image->GetImageId() : 0;
        BayQuestion     question  = entry.sharedState.GetQuestion();
        bool            hasNoPath = chosen == ChangeAction::PreserveCopy && savePath.empty();
        BaySituation    situation = MakeAnswer (entry, question, hasNoPath ? ChangeAction::Ignore : chosen);
        BayStep         step      = BayStep::Done;



        //  AN ANSWER TO A QUESTION THAT IS OVER IS DROPPED. Mount and eject
        //  both close the question, so a disk that left the drive while the
        //  dialog was up takes its question with it. The bay's open question
        //  can be about another disk, or about later writes to the same one,
        //  and its dialog is on screen or queued.
        if (!question.IsOpen() || question.id != questionId)
        {
            return;
        }

        situation.isBusy       = m_flusher.IsSaving (imageId);
        situation.isWriting    = m_writeEnds.IsWriting (slot, drive);
        situation.isBehindLive = m_writeEnds.IsBehindLive();
        step                   = BayPolicy::Decide (situation);

        if (step == BayStep::Wait && (situation.isWriting || situation.isBehindLive))
        {
            m_writeEnds.Run (slot, drive, [this, slot, drive, questionId, chosen, savePath]
            {
                ResolvePendingChange (slot, drive, questionId, chosen, savePath);
            });
            return;
        }

        if (step == BayStep::Wait)
        {
            m_flusher.RunAfterSaves (imageId, [this, slot, drive, questionId, chosen, savePath]
            {
                ResolvePendingChange (slot, drive, questionId, chosen, savePath);
            });
            return;
        }

        entry.sharedState.GetQuestion().Close();

        if (!entry.mounted || entry.image == nullptr)
        {
            return;
        }

        //  As Casso closes, an answer is applied without waiting for the end of
        //  a write, so end it here. The copy then has all of it, and it can't
        //  make a discarded disk dirty again.
        entry.image->EndPendingWrite();

        if (question.kind == QuestionKind::Version)
        {
            if (IsInsert (chosen))
            {
                m_flusher.DeferSaves (imageId);
            }
            else if (chosen == ChangeAction::KeepHeld)
            {
                entry.sharedState.SetOnlyInMemory (true);
            }

            ReadForAnswer (entry, chosen);
        }
        else if (step == BayStep::SaveCopy)
        {
            SaveForAnswer (entry, question, savePath);
        }
        else
        {
            FinishSaveAnswer (entry, question, step, S_OK, string());
        }
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::MakeAnswer
//
//  The bay's side of BayPolicy's situation for an answer. The file's side is
//  known only after a read of it.
//
////////////////////////////////////////////////////////////////////////////////

BaySituation ExternalChangeActions::MakeAnswer (const Entry & entry, const BayQuestion & question, ChangeAction chosen)
{
    BaySituation  situation;



    situation.event          = BayEvent::Answer;
    situation.file           = BayFile::Changed;
    situation.question       = question.kind;
    situation.isEjecting     = question.isEjecting;
    situation.isInserting    = !question.insertPath.empty();
    situation.isEjectStarted = entry.isEjecting;
    situation.answer         = chosen;
    situation.isDirty        = entry.image != nullptr && entry.image->IsDirty();
    situation.hasCopy        = entry.sharedState.IsPreservedWritten();
    situation.isOnlyInMemory = DiskFlusher::GetMemoryOnly (entry) != MemoryOnly::No;

    return situation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::IsInsert
//
////////////////////////////////////////////////////////////////////////////////

bool ExternalChangeActions::IsInsert (ChangeAction chosen)
{
    return chosen == ChangeAction::ReloadInPlace || chosen == ChangeAction::Restart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::ReadForAnswer
//
//  The file the answer is about, read on the I/O queue with its
//  writability, and the answer applied in the completion while the same disk is
//  in the bay. The guest can start a write during the read. The identity is
//  from before the read, for the reason in DiskMounter::ReadMountFile.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::ReadForAnswer (Entry & entry, ChangeAction chosen)
{
    shared_ptr<AnswerJob>  job = std::make_shared<AnswerJob>();
    DiskFileOps            ops = m_files.GetFileOps();



    job->slot    = entry.slot;
    job->drive   = entry.drive;
    job->imageId = entry.image->GetImageId();
    job->chosen  = chosen;
    job->path    = entry.path;

    job->lastSeenMs = entry.sharedState.GetPending().lastSeenMs;

    if (IsInsert (chosen) && entry.sharedState.IsPreservedWritten())
    {
        job->copyPath     = entry.sharedState.GetPreservedPath();
        job->copyIdentity = entry.sharedState.GetPreservedIdentity();
    }

    m_hooks.ioQueue->Post ([job, ops]
    {
        job->isCopyIntact = job->copyPath.empty() || ops.IsCopyIntact (job->copyPath, job->copyIdentity);

        job->current = ops.ReadIdentity (job->path);
        job->hrRead  = ops.Read (job->path, job->bytes);
        DiskFileOps::ProbeWritability (job->path, job->isReadOnly, job->isDenied);
    },
    [this, job]
    {
        m_writeEnds.Run (job->slot, job->drive, [this, job] { ApplyAnswer (*job); });
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::ApplyAnswer
//
//  The answer, after the file is read. The guest can write to the disk while
//  the question is on screen or the file is read, and an insert replaces the
//  image, so unsaved writes go to the preserved copy first. An open write on a
//  flux track is one of them, and it is committed here.
//
//  AN EARLIER COPY CAN BE GONE, or have another program's changes. The guest's
//  writes are then in no file, so the disk is dirty again and goes to a copy as
//  it does after a new write.
//
//  With an eject requested by then there is no insert over unsaved writes. The
//  eject's save starts when saves resume, and it writes the copy.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::ApplyAnswer (const AnswerJob & job)
{
    Entry  * entry = m_bays.FindBay (job.slot, job.drive, job.imageId);
    BayStep  step  = BayStep::Done;



    if (entry != nullptr)
    {
        BayQuestion   question;
        BaySituation  situation;



        if (IsInsert (job.chosen) && SUCCEEDED (job.hrRead))
        {
            entry->image->CommitPendingWrite();
        }

        if (!job.isCopyIntact)
        {
            entry->sharedState.SetPreservedLost();
            entry->image->MarkDirty();
        }

        question.kind  = QuestionKind::Version;
        situation      = MakeAnswer (*entry, question, job.chosen);
        situation.file = FAILED (job.hrRead) ? BayFile::Gone : BayFile::Changed;
        step           = BayPolicy::Decide (situation);
    }

    if (IsInsert (job.chosen) && step == BayStep::SaveCopy)
    {
        CopyBeforeInsert (*entry, job.chosen);
    }
    else
    {
        if (step != BayStep::Done)
        {
            CarryOutAnswer (job, (step == BayStep::AskLostFile) ? ChangeAction::Deleted : job.chosen);
        }
        else if (entry != nullptr && !IsInsert (job.chosen))
        {
            CarryOutAnswer (job, ChangeAction::Ignore);
        }

        if (IsInsert (job.chosen))
        {
            m_flusher.ResumeSaves (job.imageId);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::CarryOutAnswer
//
//  The answer is about the version that was read. A change found since then is
//  pending again after it, unless the disk is on another file by then.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::CarryOutAnswer (const AnswerJob & job, ChangeAction action)
{
    Entry          & entry   = m_bays.GetBay (job.slot, job.drive);
    PendingChange    later   = entry.sharedState.GetPending();
    bool             isLater = later.seen && later.lastSeenMs != job.lastSeenMs;



    if (IsInsert (job.chosen))
    {
        m_driveBlock.PutBackInDrive (job.slot, job.drive);
    }

    //  THE USER DID THE INSERTING, so no program is given as the author.
    //  A question is put only for a change with no stated intent, and an
    //  intent stated while the question is on screen does not change the
    //  author.
    CarryOutChangeAction (job.slot, job.drive, action, job.bytes, ChangeAuthor::AnotherProgram, job.current);

    if (isLater && entry.mounted && MountedImageState::IsSamePath (entry.path, job.path))
    {
        entry.sharedState.NoteChange (later.lastSeenMs, later.intent, later.fromCassoExplorer);
    }

    //  A new write-protect state is a media change too: the reload above
    //  reported one before the state was set.
    if (entry.mounted && m_bays.SetFileWriteProtect (job.slot, job.drive, job.isReadOnly, job.isDenied))
    {
        m_bays.NotifyMediaChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::CopyBeforeInsert
//
//  Writes the guest's version to the preserved copy on the I/O queue, at the
//  path in the question, before an insert replaces the image. As for a
//  conflict's copy, the disk is out of the drive until the insert is over.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::CopyBeforeInsert (Entry & entry, ChangeAction chosen)
{
    int           slot           = entry.slot;
    int           drive          = entry.drive;
    uint64_t      imageId        = entry.image->GetImageId();
    bool          hasEarlierCopy = entry.sharedState.IsPreservedWritten();
    ActionResult  result;



    result.action   = chosen;
    result.original = entry.path;

    m_driveBlock.TakeOutOfDrive (slot, drive);

    m_flusher.SaveLoadedImage (entry, entry.sharedState.GetPreservedPath(),
                               [this, slot, drive, imageId, result, hasEarlierCopy] (HRESULT hr, const string & path, const ImageIdentity & identity)
    {
        ActionResult  copied = result;



        copied.preservedPath = path;
        copied.hrPreserve    = hr;
        copied.copyIdentity  = identity;

        FinishInsertCopy (slot, drive, imageId, copied, hasEarlierCopy);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::FinishInsertCopy
//
//  After the copy the file is read again, since another program can change it
//  during the copy. That read's completion inserts it, or writes the copy
//  again after a write during this one. The reload's report states the copy.
//
//  AN EJECT REQUESTED DURING THE COPY ENDS THE INSERT, and the eject reports
//  the copy. After a failed copy the disk is back in the drive with its writes,
//  and the failure is a question: the eject's when there is one, and otherwise
//  FinishAction's.
//
//  When a reverse step has taken the disk out of the bay, the copy is reported
//  here, unless an earlier copy is at its path. That one was
//  reported by the question or the step.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::FinishInsertCopy (int slot, int drive, uint64_t imageId, ActionResult result, bool hasEarlierCopy)
{
    Entry  * entry     = m_bays.FindBay (slot, drive, imageId);
    bool     isCopied  = SUCCEEDED (result.hrPreserve);
    bool     isReading = false;
    BayStep  step      = BayStep::Done;



    if (entry != nullptr)
    {
        BayQuestion   question;
        BaySituation  situation;



        entry->sharedState.SetPreservedPath (result.preservedPath);

        if (isCopied)
        {
            entry->sharedState.SetPreservedWritten (result.copyIdentity);
            entry->sharedState.SetCopyUnreported   (true);
        }
        else
        {
            m_driveBlock.PutBackInDrive (slot, drive);
        }

        question.kind  = QuestionKind::Version;
        situation      = MakeAnswer (*entry, question, result.action);
        situation.save = isCopied ? SaveResult::Saved : SaveResult::Failed;
        step           = BayPolicy::Decide (situation);
        isReading      = isCopied && step != BayStep::Done;
    }
    else if (isCopied && !hasEarlierCopy)
    {
        m_flusher.ReportMovedCopy (slot, drive, result.original, result.preservedPath, imageId);
    }

    if (step == BayStep::AskWhereToSave)
    {
        FinishAction (slot, drive, *entry, result);
    }

    if (isReading)
    {
        ReadForAnswer (*entry, result.action);
    }
    else
    {
        m_flusher.ResumeSaves (imageId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::SaveForAnswer
//
//  "Save as..." for a save that failed or for a file that is gone: the image
//  is serialized here and committed on the I/O queue. An answer that finishes
//  an eject saves a disk whose format can't store its writes as WOZ.
//
//  ONE SAVE OF A DISK AT A TIME, and this is one. It starts after a save in
//  flight, and later saves are deferred until the bay is on the new file. A
//  save to the old file that ended after the move would mark the disk as saved
//  with its last writes not in the new file.
//
//  The guest can start a write during the save in flight, and the copy would
//  have half a sector, so the copy waits for the end of it.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::SaveForAnswer (Entry & entry, const BayQuestion & question, const string & savePath)
{
    int       slot    = entry.slot;
    int       drive   = entry.drive;
    uint64_t  imageId = entry.image->GetImageId();



    m_flusher.RunAfterSaves (imageId, [this, slot, drive, imageId, question, savePath]
    {
        m_writeEnds.Run (slot, drive, [this, slot, drive, imageId, question, savePath]
        {
            Entry  * bay = m_bays.FindBay (slot, drive, imageId);



            if (bay != nullptr && m_flusher.IsSaving (imageId))
            {
                SaveForAnswer (*bay, question, savePath);
            }
            else if (bay != nullptr)
            {
                StartAnswerCopy (*bay, question, savePath);
            }
        });
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::StartAnswerCopy
//
//  SaveForAnswer's copy, with no save of the disk in flight.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::StartAnswerCopy (Entry & entry, const BayQuestion & question, const string & savePath)
{
    int       slot    = entry.slot;
    int       drive   = entry.drive;
    uint64_t  imageId = entry.image->GetImageId();



    m_flusher.DeferSaves (imageId);

    m_flusher.SaveAnswerCopy (entry, savePath, question.isEjecting, [this, slot, drive, imageId, question] (HRESULT hr, const string & written)
    {
        Entry         * bay = m_bays.FindBay (slot, drive, imageId);
        BaySituation    situation;



        if (bay != nullptr)
        {
            situation      = MakeAnswer (*bay, question, ChangeAction::PreserveCopy);
            situation.save = FAILED (hr) ? SaveResult::Failed : SaveResult::Saved;

            FinishSaveAnswer (*bay, question, BayPolicy::Decide (situation), hr, written);
        }

        m_flusher.ResumeSaves (imageId);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::FinishSaveAnswer
//
//  The end of an answer about where to save a disk, after its copy or at once
//  when there is none. The bay is on the copy already.
//
//  After a failed copy the disk is in the drive with its writes, and the
//  question is put again in the terms of the first. Its answer is then read as
//  an answer to the same question.
//
//  A discard drops the writes ahead of the eject, whose save would otherwise
//  raise the same question.
//
//  With any other answer the disk stays in the drive. The reserved path was for
//  the question, so it is released.
//
//  Closing an infobar is no answer about the disk's file, so a change to it stays
//  pending.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::FinishSaveAnswer (Entry & entry, const BayQuestion & question, BayStep step, HRESULT hr, const string & written)
{
    MountedImageState  & state   = entry.sharedState;
    int                  slot    = entry.slot;
    int                  drive   = entry.drive;
    bool                 isLost  = question.kind == QuestionKind::LostFile;



    //  Another question can be up by the end of the copy.
    if (question.isEjecting)
    {
        state.GetQuestion() = BayQuestion();
    }

    if (step == BayStep::AskWhereToSave && question.isInfobar)
    {
        (void) m_questions.TryOfferSave (entry, question.cause, hr, question.insertPath, BayQuestionPoster::Unput::Notice);
    }
    else if (step == BayStep::DiscardAndInsert)
    {
        m_lifecycle.InsertAfterDiscard (slot, drive, question.insertPath);
    }
    else if (step == BayStep::AskWhereToSave)
    {
        state.GetQuestion() = BayQuestion();
        (void) m_questions.TryAskWhereToSave (entry, written, hr, question.cause, question.isEjecting, BayQuestionPoster::Unput::Notice);
    }
    else if (step == BayStep::AskLostFile)
    {
        (void) m_questions.TryAskLostFileAgain (entry, question.loss, written, hr);
    }
    else if (step == BayStep::DiscardAndEject && isLost)
    {
        m_lifecycle.EjectLostImage (slot, drive);
    }
    else
    {
        if (step == BayStep::DiscardAndEject)
        {
            entry.image->ClearDirty();
            state.SetOnlyInMemory (false);
        }

        if (!isLost && !(question.isInfobar && step == BayStep::Done))
        {
            state.ClearPending();
        }

        state.ReleaseUnwrittenReservation();

        if (step == BayStep::DiscardAndEject || step == BayStep::MoveToCopyAndEject)
        {
            m_lifecycle.Eject (slot, drive, nullptr);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::CarryOutChangeAction
//
//  Doing what was decided.
//
//  ONE SHAPE WHETHER THE POLICY DECIDED IT OR THE USER DID. An answer chosen in
//  a dialog arrives here as the same value the policy would have produced, so
//  there is no second implementation of "take it up" that can drift from the
//  first.
//
//  KEEPHELD FINISHES LATER, in the completion of the copy it writes. Every
//  other action is over when this returns.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::CarryOutChangeAction (int slot, int drive, ChangeAction action,
                                           const vector<Byte> & bytes, ChangeAuthor author,
                                           const ImageIdentity & identity)
{
    Entry         & entry   = m_bays.GetBay (slot, drive);
    uint64_t        imageId = (entry.image != nullptr) ? entry.image->GetImageId() : 0;
    ActionResult    result;
    HRESULT         hr      = S_OK;



    result.action   = action;
    result.author   = author;
    result.original = entry.path;
    result.modified = identity.recorded ? (uint64_t) identity.stamp.modifiedUnix : 0;

    if (action == ChangeAction::KeepHeld)
    {
        KeepWhenIdle (slot, drive, imageId, result);
        return;
    }

    if (action == ChangeAction::ReloadInPlace || action == ChangeAction::Restart)
    {
        hr = m_lifecycle.MountExternallyModifiedDisk (slot, drive, bytes, identity);

        result.isTakenUp   = SUCCEEDED (hr);
        result.isRestarted = result.isTakenUp && action == ChangeAction::Restart;

        //  The bytes passed a trial load and then failed the real one.
        //  Nothing was swapped, so the mounted disk is the one from before,
        //  and the user gets the question about an unusable file.
        if (!result.isTakenUp)
        {
            result.action = ChangeAction::Unusable;
        }
    }
    else if (action == ChangeAction::Ignore)
    {
        //  THE NAME GOES BACK WHEN THE QUESTION DOES. It was reserved to put
        //  the question, and it includes the time of the question. Used for a
        //  later copy, it would have the wrong time, and another file may have
        //  the name by then.
        entry.sharedState.ReleaseUnwrittenReservation();
    }

    FinishAction (slot, drive, entry, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::KeepWhenIdle
//
//  A save in flight can move the bay onto its preserved copy, so StartKeep runs
//  after it. The guest can start a write during that save, and the copy would
//  have half a sector.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::KeepWhenIdle (int slot, int drive, uint64_t imageId, const ActionResult & result)
{
    m_flusher.RunAfterSaves (imageId, [this, slot, drive, imageId, result]
    {
        if (m_writeEnds.IsWriting (slot, drive))
        {
            m_writeEnds.Run (slot, drive, [this, slot, drive, imageId, result] { KeepWhenIdle (slot, drive, imageId, result); });
        }
        else
        {
            StartKeep (slot, drive, imageId, result);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::StartKeep
//
//  The user chose the disk that is in the drive, so it gets a separate file and
//  the bay moves onto it. The original has whatever the other program wrote.
//
//  WRITTEN NOW RATHER THAN AT SOME LATER FLUSH. A disk with no guest writes is
//  not dirty, so without a file at this point a quit or an eject would discard
//  the version the user chose, with no message.
//
//  A flush may have written the copy already, under the name in the question.
//  Then only its identity is read. The same file is written again when the
//  guest has written since, or when the copy has been deleted. A copy that
//  another program changed, or that is in another drive, isn't this disk any
//  more, so the disk goes to a new file.
//
//  THE DISK STAYS IN THE DRIVE. The image is not replaced, so a guest write
//  during the copy makes it dirty and the next save writes it to the copy.
//  Taking the disk out would cut off a write the guest is in the middle of,
//  since an answer can arrive while the motor is on. Saves are deferred until
//  the bay is on the copy, because one before that would compare the changed
//  file with the bay's identity and move the bay itself.
//
//  Nothing is done when another disk is in the bay, or when the save in flight
//  before this moved the bay onto its copy.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::StartKeep (int slot, int drive, uint64_t imageId, const ActionResult & result)
{
    Entry                      * entry       = m_bays.FindBay (slot, drive, imageId);
    DiskFileOps                  ops         = m_files.GetFileOps();
    shared_ptr<ImageIdentity>    identity    = std::make_shared<ImageIdentity>();
    shared_ptr<bool>             isIntact    = std::make_shared<bool> (false);
    ImageIdentity                written;
    BayQuestion                  question;
    string                       path;
    bool                         isWritten   = false;
    bool                         isElsewhere = false;
    int                          otherSlot   = -1;
    int                          otherDrive  = -1;



    if (entry == nullptr || entry->path != result.original)
    {
        return;
    }

    entry->image->CommitPendingWrite();

    question.kind = QuestionKind::Version;
    path          = entry->sharedState.GetPreservedPath();
    written       = entry->sharedState.GetPreservedIdentity();
    isWritten     = BayPolicy::Decide (MakeAnswer (*entry, question, result.action)) == BayStep::MoveToCopy;
    isElsewhere   = m_bays.IsFileInAnotherBay (path, slot, drive, otherSlot, otherDrive);

    m_flusher.DeferSaves (imageId);

    if (isWritten && !isElsewhere)
    {
        m_hooks.ioQueue->Post ([ops, path, written, identity, isIntact]
        {
            *isIntact = ops.Exists (path) && ops.IsCopyIntact (path, written);
            *identity = written.recorded ? written : ops.ReadIdentity (path);
        },
        [this, slot, drive, imageId, result, path, identity, isIntact]
        {
            Entry  * bay = m_bays.FindBay (slot, drive, imageId);



            if (bay != nullptr && !*isIntact)
            {
                m_writeEnds.Run (slot, drive, [this, slot, drive, imageId, path, result] { WriteKeptCopy (slot, drive, imageId, path, result); });
            }
            else
            {
                FinishKeep (slot, drive, imageId, result, S_OK, path, *identity);
            }
        });
    }
    else
    {
        WriteKeptCopy (slot, drive, imageId, path, result);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::WriteKeptCopy
//
//  StartKeep's copy, with saves of the disk already deferred.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::WriteKeptCopy (int slot, int drive, uint64_t imageId, const string & path, const ActionResult & result)
{
    Entry  * entry = m_bays.FindBay (slot, drive, imageId);



    if (entry == nullptr)
    {
        m_flusher.ResumeSaves (imageId);
    }
    else
    {
        m_flusher.SaveLoadedImage (*entry, path, [this, slot, drive, imageId, result] (HRESULT hr, const string & written, const ImageIdentity & after)
        {
            FinishKeep (slot, drive, imageId, result, hr, written, after);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::FinishKeep
//
//  After the copy: the bay moves onto it. Only the file behind the disk changes.
//  Repointing also drops the pending change, since the file it referred to is
//  not this bay's any more. Nothing here applies to another disk in the bay by
//  then.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::FinishKeep (int slot, int drive, uint64_t imageId, ActionResult result, HRESULT hr,
                                        const string & path, const ImageIdentity & identity)
{
    Entry    * entry     = m_bays.FindBay (slot, drive, imageId);
    HRESULT    hrRepoint = S_OK;



    if (entry != nullptr)
    {
        result.preservedPath = path;
        result.isPreserved   = SUCCEEDED (hr);
        result.hrPreserve    = hr;

        if (result.isPreserved)
        {
            hrRepoint = m_repoint.RepointBayToFile (slot, drive, path, identity);
            IGNORE_RETURN_VALUE (hrRepoint, S_OK);

            entry->sharedState.ClearPreserved();
        }
        else
        {
            entry->sharedState.SetPreservedPath (path);
        }

        FinishAction (slot, drive, *entry, result);
    }

    m_flusher.ResumeSaves (imageId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::AskAboutLostFile
//
//  The change is dealt with once the question is up. When nobody can get the
//  question, as for a debugger client's answer, its text is in a notice and
//  the change is pending, so the change monitor puts the question later.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::AskAboutLostFile (Entry & entry, ChangeAction loss, bool isCopyCurrent)
{
    MountedImageState  & state = entry.sharedState;
    bool                 isUp  = false;



    state.SetOnlyInMemory (true);
    state.SetFileLost     (true);
    state.SetChangeFound  (ChangeFound::WhileRunning);

    isUp = m_questions.TryAskLostFile (entry, loss, isCopyCurrent, BayQuestionPoster::Unput::Notice);

    if (isUp)
    {
        state.ClearPending();
    }
    else if (!state.GetPending().seen)
    {
        state.NoteChange (0, ExternalChangeIntent::Unstated);
    }

    if (isUp && isCopyCurrent)
    {
        state.SetCopyUnreported (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::DecideAfterAction
//
//  Whether an action that is over leads to a question: about a copy that
//  could not be written, or about a file that is gone or can't be loaded.
//
////////////////////////////////////////////////////////////////////////////////

BayStep ExternalChangeActions::DecideAfterAction (const ActionResult & result)
{
    BaySituation  situation;



    situation.event = BayEvent::ChangeFound;
    situation.save  = FAILED (result.hrPreserve)                ? SaveResult::Failed : SaveResult::NotTried;
    situation.file  = result.action == ChangeAction::Deleted    ? BayFile::Gone
                    : result.action == ChangeAction::Unusable   ? BayFile::Unusable
                    : FAILED (result.hrPreserve)                ? BayFile::Changed
                                                                : BayFile::Same;

    return BayPolicy::Decide (situation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeActions::FinishAction
//
//  The bay's record of the change, the restart, and the question or the report.
//
//  A REPORT IS RAISED ONCE AND ABSORBS WHAT FOLLOWS. Three builds before the
//  developer turns back to the emulator are three pick-ups and one report: the
//  contents reloaded are always the most recent.
//
//  A RELOAD DURING AN EJECT IS NOT REPORTED. The drive is empty right after it,
//  so only a copy of the guest's version is, once the eject is over.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeActions::FinishAction (int slot, int drive, Entry & entry, ActionResult result)
{
    BayStep           step             = DecideAfterAction (result);
    bool              isPreserveFailed = step == BayStep::AskWhereToSave;
    bool              isLost           = step == BayStep::AskLostFile && m_hooks.askSink;
    bool              isReloadReported = result.isTakenUp && !entry.isEjecting;
    SaveFailureCause  cause            = SaveFailureCause::ExternalChange;
    bool              isCopyCurrent    = entry.sharedState.IsPreservedWritten() && entry.image != nullptr && !entry.image->IsDirty();



    if (m_hooks.fileChangeSink && result.action != ChangeAction::Ignore)
    {
        m_hooks.fileChangeSink (slot, drive, result.original, result.modified, isPreserveFailed ? ChangeAction::Conflict : result.action);
    }

    if (!isPreserveFailed && !isLost)
    {
        entry.sharedState.ClearPending();
    }

    //  Whatever was decided, the conflict is over: either the copy was taken
    //  up as the bay's file or the external version went in beside it.
    //
    //  THE PATH AND THE FACT TRAVEL TOGETHER. A bay holds a reserved name from
    //  the moment a question is put, and holds the name it tried after a write
    //  that failed, so the reserved path indicates where a copy would go and
    //  only `IsPreservedWritten` indicates whether one is there.
    if (result.isTakenUp)
    {
        result.preservedPath = entry.sharedState.GetPreservedPath();
        result.isPreserved   = result.isPreserved || entry.sharedState.IsPreservedWritten();

        entry.sharedState.ClearPreserved();
    }

    if (result.isRestarted && m_hooks.restartCallback)
    {
        m_hooks.restartCallback();
    }

    //  A COPY THAT COULD NOT BE WRITTEN IS A QUESTION, not a notice: it offers
    //  somewhere else to put the file, and a notice has nowhere to put an
    //  answer. It leaves the drive exactly as it was either way.
    if (isPreserveFailed)
    {
        //  The version the user chose is in no file, whether or not the guest
        //  wrote to it.
        if (result.action == ChangeAction::KeepHeld)
        {
            entry.sharedState.SetOnlyInMemory (true);

            if (DiskFlusher::GetMemoryOnly (entry) != MemoryOnly::No)
            {
                cause = SaveFailureCause::OnlyInMemory;
            }
        }

        (void) m_questions.TryAskWhereToSave (entry, result.preservedPath, result.hrPreserve, cause, false, BayQuestionPoster::Unput::Notice);
        return;
    }

    //  A FILE FOUND MISSING WHILE ACTING IS A QUESTION TOO. The bytes passed a
    //  trial load and failed the real one, or the re-read behind an answer
    //  found the file gone -- either way what is left is the same offer the
    //  watcher would have made: save the disk somewhere, or let it go. Sent to
    //  the notice bar instead, its buttons did nothing at all; the bar routes
    //  no answers.
    //
    //  A copy with every guest write in it is stated in the question.
    if (isLost)
    {
        AskAboutLostFile (entry, result.action, isCopyCurrent);
        return;
    }

    //  EVERY TIME, NOT ONLY THE FIRST. The sink re-words a notice already up
    //  for this bay rather than raising a second, so absorbing further changes
    //  costs nothing -- and reporting only the first left the bar saying
    //  something that had stopped being true.
    if (result.isPreserved && !isReloadReported)
    {
        m_flusher.ReportMovedCopy (slot, drive, result.original, result.preservedPath);
    }
    else if (m_hooks.reportSink && (isReloadReported || !result.isTakenUp))
    {
        ChangePrompt  report;

        //  THE RELOAD IS REPORTED AHEAD OF PRESERVING, because a conflict that
        //  reloaded did both and the reload is the headline; the copy is a
        //  clause on the end of it.
        if (result.isTakenUp)
        {
            report = ChangePrompt::ComposeReloadReport (result.original, drive, result.isRestarted,
                                                        m_hooks.machineName, result.author,
                                                        result.preservedPath, result.isPreserved);
        }
        else
        {
            report = ChangePrompt::Compose (result.original, drive, result.action);
        }

        if (!report.title.empty())
        {
            m_hooks.reportSink (slot, drive, report);
        }
    }

    return;
}
