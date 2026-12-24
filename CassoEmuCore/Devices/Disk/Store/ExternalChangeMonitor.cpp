#include "Pch.h"

#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayPolicy.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::GetNowMs
//
//  Milliseconds now.
//
//  INJECTED SO A TEST NEED NOT WAIT. The quiet period is a second, and a suite
//  that spent one proving every coalescing rule would be a suite nobody runs.
//
////////////////////////////////////////////////////////////////////////////////

int64_t ExternalChangeMonitor::GetNowMs() const
{
    int64_t  now = 0;



    if (m_hooks.clock)
    {
        now = m_hooks.clock();
    }
    else
    {
        now = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                  std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    return now;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::NoteExternalChange
//
//  Somebody says this image changed.
//
//  IT RECORDS AND RETURNS. The watcher calls this from its own thread and the
//  message channel from the UI thread, and only the thread that has the
//  store's token may read an image or swap it under a running guest. So the
//  change goes into an inbox, and ApplyPendingReload matches it to the bays.
//
//  A PATH NO BAY HOLDS IS NOT AN ERROR. A directory watch reports every file
//  under it, and an intent may be stated for an image nothing has mounted; both
//  are ordinary and both end here, silently.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::NoteExternalChange (const string & path, ExternalChangeIntent intent, bool fromCassoExplorer)
{
    int64_t  now = GetNowMs();



    {
        std::lock_guard<std::mutex>  lock (m_pendingMutex);



        m_changeInbox[path] = NotedChange { now, intent, fromCassoExplorer };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::ApplyPendingReload
//
//  Act on whatever has settled, on the thread that owns disk writes.
//
//  CALLED OFTEN AND DOES NOTHING ALMOST EVERY TIME. It is pumped from the
//  controller's idle callback and from motor spindown, so the common path is a
//  loop over sixteen bays that finds nothing pending and returns.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::ApplyPendingReload()
{
    int      readySlot[DiskBayTable::kSlotCount * DiskBayTable::kDriveCount]  = {};
    int      readyDrive[DiskBayTable::kSlotCount * DiskBayTable::kDriveCount] = {};
    int      readyCount                           = 0;
    int      slot                                 = 0;
    int      drive                                = 0;
    int      i                                    = 0;
    int64_t  now                                  = GetNowMs();



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    //  A replay must not take up a changed file: the disk it swaps in is not
    //  the one history recorded. The change stays pending for the live run.
    if (m_bays.IsReplaying())
    {
        return;
    }

    DrainChangeInbox();

    //  ONE CLOCK READING FOR THE WHOLE WALK, not one per bay. This runs sixty
    //  times a second forever, and the walk is a handful of comparisons; the
    //  clock read per bay cost far more than the work itself.
    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            const DiskBay &  entry = m_bays.GetBay (slot, drive);

            if (entry.mounted
             && entry.image != nullptr
             && entry.sharedState.IsSettled (now))
            {
                readySlot[readyCount]  = slot;
                readyDrive[readyCount] = drive;
                readyCount++;
            }
        }
    }

    for (i = 0; i < readyCount; i++)
    {
        ApplyPendingReloadToBay (readySlot[i], readyDrive[i]);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::DrainChangeInbox
//
//  Moves the changes noted since the last drain into the bays that have each
//  path, on the thread that has the store's token. Only mounted bays match; a
//  retained disk is not in a bay, so no bay's record changes for it. The lock is
//  taken only to swap the inbox, so a watcher thread never waits on a bay.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::DrainChangeInbox()
{
    int  slot  = 0;
    int  drive = 0;



    {
        std::lock_guard<std::mutex>  lock (m_pendingMutex);



        m_drainedChanges.swap (m_changeInbox);
    }

    for (const auto & [path, change] : m_drainedChanges)
    {
        for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                DiskBay &  entry = m_bays.GetBay (slot, drive);

                if (entry.mounted && MountedImageState::IsSamePath (entry.path, path))
                {
                    entry.sharedState.NoteChange (change.atMs, change.intent, change.fromCassoExplorer);
                }
            }
        }
    }

    m_drainedChanges.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::ApplyPendingReloadToBay
//
//  One bay's settled change, from noticing it to acting on it.
//
//  THE READ HAPPENS BEFORE THE DECISION, and that ordering is what lets the
//  policy rank "cannot be used" above everything else: whether the new bytes
//  can be this disk is not knowable without reading them.
//
//  The file work -- whether another program has the file open, its identity,
//  the read and whether the file exists -- is one job on the I/O queue, and
//  the decision is made in its completion, by ApplyChangedFile. One job per
//  bay is in flight at a time: this runs every frame while a change is
//  settled.
//
//  NOT WHILE A SAVE OF THE DISK IS IN FLIGHT. The job compares the file with
//  the bay's identity, which the save moves in its completion, so a job
//  posted before that would take the save's commit for another program's
//  change. A later pass posts it.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::ApplyPendingReloadToBay (int slot, int drive)
{
    DiskBay                & entry    = m_bays.GetBay (slot, drive);
    ExternalChangeIntent     intent   = ExternalChangeIntent::Unstated;
    bool                     explorer = false;
    shared_ptr<ReloadJob>    job;
    DiskFileOps              ops      = m_files.GetFileOps();



    if (m_isJobPosted[slot][drive] || !IsReloadDue (entry, intent, explorer))
    {
        return;
    }

    job                    = std::make_shared<ReloadJob>();
    job->slot              = slot;
    job->drive             = drive;
    job->imageId           = entry.image->GetImageId();
    job->path              = entry.path;
    job->intent            = intent;
    job->fromCassoExplorer = explorer;
    job->lastSeenMs        = entry.sharedState.GetPending().lastSeenMs;
    job->recorded          = entry.sharedState.GetIdentity();
    job->fileIo            = m_hooks.fileIo;
    job->stamp             = PreservedCopy::MakeStamp (m_hooks.timestamp ? m_hooks.timestamp() : time (nullptr));

    m_isJobPosted[slot][drive] = true;

    m_hooks.ioQueue->Post ([job, ops] { RunReloadWork (*job, ops); },
                           [this, job]
    {
        m_isJobPosted[job->slot][job->drive] = false;
        ApplyChangedFile (job);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::RunReloadWork
//
//  I/O thread. A file another program has open is left for a later pass;
//  otherwise the file is stat'd, and read when it differs from the bay's
//  identity.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::RunReloadWork (ReloadJob & job, const DiskFileOps & ops)
{
    job.isHeldElsewhere = job.fileIo != nullptr && job.fileIo->IsHeldByAnotherProcess (job.path);

    if (!job.isHeldElsewhere)
    {
        job.isChanged = !job.recorded.Matches (ops.ReadIdentity (job.path));
    }

    if (job.isChanged)
    {
        job.hrRead   = ops.Read (job.path, job.bytes);
        job.current  = ops.ReadIdentity (job.path);
        job.isExists = ops.Exists (job.path);
        DiskFileOps::ProbeWritability (job.path, job.isReadOnly, job.isDenied);

        //  The name a question would reserve for the guest's version, found
        //  here because finding it probes the folder.
        (void) ops.FindFreePreservedPath (job.path, job.stamp, job.freeName);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::ApplyChangedFile
//
//  The decision, after the file work. A CHANGE THAT TURNS OUT NOT TO BE ONE IS
//  DROPPED: a directory watch reports a write to any file in the folder and a
//  stated intent is only a hint, so the identity is what settles whether
//  anything happened. This is also what stops the store's commit from coming
//  back as another program's change.
//
//  A save or the copy for a KeepHeld answer can have started since the job was
//  posted. It changes the bay's identity or its file, so the change is pending
//  until a later pass, as in ApplyPendingReloadToBay. The change is pending
//  for the live run when a replay is running, as in ApplyPendingReload.
//
//  The copy for a "Save as..." answer does not defer the change, but it moves
//  the bay to the copy. The job then read a file that is not the bay's, and
//  nothing is done with it.
//
//  A CONFLICT BECOMES AN ORDINARY CHANGE BEFORE ANY OTHER DECISION. The guest's version goes to a separate file straight away, which is
//  the whole guarantee: once it is on disk nothing that follows can lose it, and
//  what follows is then the same decision any external change gets.
//
//  THE FILE ALWAYS STAYS WITH WHOEVER CHANGED IT, and the guest's version is
//  always the one that moves. The flush path applies the same rule from the
//  other end, so the outcome does not depend on which of the two found the
//  collision first.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::ApplyChangedFile (const shared_ptr<ReloadJob> & job)
{
    DiskBay       * entry = m_bays.FindBay (job->slot, job->drive, job->imageId);
    BaySituation    situation;
    BayStep         step  = BayStep::Wait;



    if (entry != nullptr && MountedImageState::IsSamePath (entry->path, job->path))
    {
        situation        = MakeSituation (*entry);
        situation.file   = job->isChanged ? BayFile::Changed : BayFile::Same;
        situation.intent = job->intent;
        situation.isBusy = situation.isBusy || job->isHeldElsewhere;
        step             = BayPolicy::Decide (situation);
    }

    if (step == BayStep::Done)
    {
        std::lock_guard<std::mutex>  guard (m_pendingMutex);

        entry->sharedState.ClearPending();
    }
    else if (step != BayStep::Wait)
    {
        //  An open write on a flux track is a guest write that is not in the
        //  image yet. It is committed here, as FlushEntry does, so it counts as
        //  a guest write and goes into the preserved copy rather than reading as
        //  clean and being spliced into the reloaded disk.
        entry->image->CommitPendingWrite();

        situation.file    = GetFile (*job, entry->path);
        situation.isDirty = entry->image->IsDirty();
        step              = BayPolicy::Decide (situation);

        if (step == BayStep::SaveCopy)
        {
            PreserveGuestCopyForConflict (*entry, job);
        }
        else
        {
            FinishChangedFile (*entry, *job, step, false, string());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::MakeSituation
//
//  The bay's side of BayPolicy's situation for a change to its file. A save of
//  the disk in flight moves the bay's identity in its completion, so the
//  change waits for it.
//
////////////////////////////////////////////////////////////////////////////////

BaySituation ExternalChangeMonitor::MakeSituation (const DiskBay & entry) const
{
    BaySituation  situation;



    situation.event          = BayEvent::ChangeFound;
    situation.isQuestionOpen = entry.sharedState.GetQuestion().IsOpen();
    situation.question       = entry.sharedState.GetQuestion().kind;
    situation.isDirty        = entry.image != nullptr && entry.image->IsDirty();
    situation.isEjectStarted = entry.isEjecting;
    situation.isBusy         = entry.image != nullptr && m_flusher.IsSaving (entry.image->GetImageId());
    situation.isReplaying    = m_bays.IsReplaying();

    return situation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::GetFile
//
//  What a changed file is, from its bytes. A file that is gone has a separate
//  message from one that is there and can't be loaded.
//
////////////////////////////////////////////////////////////////////////////////

BayFile ExternalChangeMonitor::GetFile (const ReloadJob & job, const string & path)
{
    BayFile  file = BayFile::Changed;



    if (FAILED (job.hrRead) || !IsLoadable (path, job.bytes))
    {
        file = job.isExists ? BayFile::Unusable : BayFile::Gone;
    }

    return file;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::FinishChangedFile
//
//  Applies the action for a change with no conflict, or with the guest's
//  version in a separate file. Some actions are a question to the user.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::FinishChangedFile (DiskBay & entry, const ReloadJob & job, BayStep step, bool isPreserved, const string & savePath)
{
    ChangeAction  action = (step == BayStep::Restart) ? ChangeAction::Restart : ChangeAction::ReloadInPlace;
    ChangeAuthor  author = ChangeAuthor::AnotherProgram;
    int           slot   = job.slot;
    int           drive  = job.drive;



    if (step == BayStep::AskVersion || step == BayStep::AskLostFile)
    {
        action = (step == BayStep::AskVersion) ? ChangeAction::Ask
               : job.isExists                  ? ChangeAction::Unusable
                                               : ChangeAction::Deleted;

        AskAboutChange (entry, action, job.freeName);
        return;
    }

    if (m_hooks.decisionSink)
    {
        m_hooks.decisionSink (entry.path, action, isPreserved, savePath);
    }

    //  THE AUTHOR COMES FROM THE JOB'S INTENT, read when the change was found
    //  due. The bay's record is refreshed by every later write, so its intent
    //  now can be a later author's.
    author = (job.intent == ExternalChangeIntent::Unstated) ? ChangeAuthor::AnotherProgram
           : job.fromCassoExplorer                          ? ChangeAuthor::CassoExplorer
                                                            : ChangeAuthor::CassoCli;

    m_actions.CarryOutChangeAction (slot, drive, action, job.bytes, author, job.current);

    //  The file's writability, probed in the job, on the disk the bay has
    //  after the change. A new write-protect state is a media change
    //  too: the reload above reported one before the state was set.
    if (m_bays.GetBay (slot, drive).mounted && m_bays.SetFileWriteProtect (slot, drive, job.isReadOnly, job.isDenied))
    {
        m_bays.NotifyMediaChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::IsReloadDue
//
//  Whether the bay's noticed change is settled and real, with the intent
//  stated for it.
//
//  WHILE A QUESTION STANDS THE USER OWNS THE BAY, and every later change
//  waits behind their answer -- a stated intent included. Applying one
//  underneath an open dialog swapped the disk out from under it, so
//  "keep your current version" came to mean the other program's version.
//
//  NOTHING IS LOST BY WAITING. `NoteChange` keeps refreshing the pending
//  record, and the answer re-reads the file when it arrives, so what lands is
//  the newest bytes rather than whatever stood when the question went up. One
//  consequence: a restart requested while a question is on screen reloads
//  without restarting, because the answer consumes the record that carried
//  the request.
//
//  IT ALSO STOPS THE READING. The reload reads the whole image and trial-loads
//  it before it reaches the point where an outstanding question is noticed,
//  and the change stays pending by design for as long as the user reads --
//  sixty full reads and nibblizations a second until they answer.
//
//  A file another program has open is deferred rather than declined,
//  indefinitely and silently: the pick-up happens once it is closed. Both
//  writers in this system commit atomically, but a text editor or a copy tool
//  need not, and the quiet period alone does not cover one that takes its
//  time. RunReloadWork checks for one, on the I/O thread.
//
////////////////////////////////////////////////////////////////////////////////

bool ExternalChangeMonitor::IsReloadDue (DiskBay & entry, ExternalChangeIntent & outIntent, bool & outFromExplorer)
{
    BaySituation  situation = MakeSituation (entry);
    bool          settled   = false;
    bool          isDue     = false;



    {
        std::lock_guard<std::mutex>  guard (m_pendingMutex);

        settled         = entry.mounted
                       && entry.image != nullptr
                       && entry.sharedState.IsSettled (GetNowMs());
        outIntent       = entry.sharedState.GetPending().intent;
        outFromExplorer = entry.sharedState.GetPending().fromCassoExplorer;
    }

    if (settled)
    {
        situation.file   = BayFile::Changed;
        situation.intent = outIntent;
        isDue            = BayPolicy::Decide (situation) != BayStep::Wait;
    }

    return isDue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::IsLoadable
//
//  Whether the file's bytes can be this disk. A trial load into a throwaway
//  image is the only honest answer -- plenty of files that will not load
//  have the right extension and length.
//
////////////////////////////////////////////////////////////////////////////////

bool ExternalChangeMonitor::IsLoadable (const string & path, const vector<Byte> & bytes)
{
    HRESULT         hr     = S_OK;
    DiskFormat      fmt    = DiskFormat::Dsk;
    bool            usable = false;
    MountDiagnosis  ignored;



    hr = DiskSourceFormat::ResolveFormat (path, bytes, fmt, ignored);

    if (SUCCEEDED (hr))
    {
        DiskImage  trial;

        trial.LoadFromBytes (fmt, bytes, path);
        usable = trial.IsLoaded();
    }

    return usable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::PreserveGuestCopyForConflict
//
//  Writes the guest's version to a separate file on the I/O queue, so the
//  change that follows is no longer a conflict. FinishConflictCopy is the
//  completion.
//
//  THE DISK IS OUT OF THE DRIVE WHILE THE COPY RUNS, as for an eject's save. The
//  reload after it replaces the image, so a guest write between the copy's bytes
//  and the reload would be in neither file. Saves of the disk are deferred, so
//  a flush, an eject or a mount starts after the reload, and
//  ApplyPendingReloadToBay doesn't post a second job.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::PreserveGuestCopyForConflict (DiskBay & entry, const shared_ptr<ReloadJob> & job)
{
    job->hasEarlierCopy = entry.sharedState.IsPreservedWritten();

    m_driveBlock.TakeOutOfDrive (job->slot, job->drive);
    m_flusher.DeferSaves (job->imageId);

    m_flusher.SaveLoadedImage (entry, entry.sharedState.GetPreservedPath(), [this, job] (HRESULT hr, const string & path, const ImageIdentity & identity)
    {
        UNREFERENCED_PARAMETER (identity);

        FinishConflictCopy (*job, hr, path);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::FinishConflictCopy
//
//  After the copy: the disk goes back in the drive, and the change is applied
//  in the same call, before the guest runs again. Nothing here applies to
//  another disk in the bay by then. With the disk out of the bay, the copy is
//  reported here, unless an earlier copy is at its path: that one was reported
//  when the bay was emptied.
//
//  AN EJECT REQUESTED DURING THE COPY ENDS THE CONFLICT. The bay is about to be
//  empty, so there is no reload and no question.
//
//  The bay is marked as having an unreported copy until a reload or a question
//  reports it. An eject, a mount, a reverse step or a save of later writes
//  before that reports it instead.
//
//  THE CHANGE IS LEFT PENDING IN THREE CASES, and a later pass reads the file
//  again. The image is dirty after a write during the copy, including one open
//  on a flux track; the next pass writes the copy again. A change noted during
//  the copy means the bytes in the job are not the file's latest. A replay
//  must not take up a changed file.
//
//  The saves requested during the copy start last, with the bay on the disk it
//  ends up with.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::FinishConflictCopy (ReloadJob & job, HRESULT hr, const string & savePath)
{
    DiskBay       * entry    = m_bays.FindBay (job.slot, job.drive, job.imageId);
    bool            isCopied = SUCCEEDED (hr);
    BayStep         step     = BayStep::Wait;
    BaySituation    situation;



    if (entry != nullptr)
    {
        m_driveBlock.PutBackInDrive (job.slot, job.drive);
        entry->sharedState.SetPreservedPath (savePath);

        if (isCopied)
        {
            entry->sharedState.SetPreservedWritten (true);
            entry->sharedState.SetCopyUnreported   (true);
            entry->image->CommitPendingWrite();
        }

        //  Saves are deferred until the end of this function, so none is in
        //  flight.
        situation        = MakeSituation (*entry);
        situation.file   = BayFile::Changed;
        situation.intent = job.intent;
        situation.save   = isCopied ? SaveResult::Saved : SaveResult::Failed;
        situation.isBusy = isCopied && entry->sharedState.GetPending().lastSeenMs != job.lastSeenMs;
        step             = BayPolicy::Decide (situation);
    }
    else if (isCopied && !job.hasEarlierCopy)
    {
        m_flusher.ReportMovedCopy (job.slot, job.drive, job.path, savePath, job.imageId);
    }

    if (step == BayStep::AskWhereToSave)
    {
        ReportFailedConflictCopy (*entry, hr, savePath);
    }
    else if (step != BayStep::Wait)
    {
        FinishChangedFile (*entry, job, step, true, savePath);
    }

    m_flusher.ResumeSaves (job.imageId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::ReportFailedConflictCopy
//
//  Nothing is mounted and nothing is overwritten. The pending change is DROPPED
//  RATHER THAN RETRIED: retrying costs a full image read and a failed write on
//  every idle tick, sixty times a second for as long as the folder stays full.
//  The next change to the file, or the next flush, starts another copy.
//
//  A QUESTION RATHER THAN A REPORT, because "Save as..." is an answer and a
//  notice has nowhere to put one. The question is outstanding on the bay, so a second
//  failure does not stack a second dialog on the first.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::ReportFailedConflictCopy (DiskBay & entry, HRESULT hr, const string & savePath)
{
    {
        std::lock_guard<std::mutex>  guard (m_pendingMutex);

        entry.sharedState.ClearPending();
    }

    if (m_hooks.decisionSink)
    {
        m_hooks.decisionSink (entry.path, ChangeAction::Conflict, false, savePath);
    }

    (void) m_questions.TryAskWhereToSave (entry, savePath, hr, SaveFailureCause::ExternalChange, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitor::AskAboutChange
//
//  Puts the question about a change to the user.
//
//  A question nothing can answer stays pending rather than resolving itself
//  by default. A headless host has no way to ask, and picking one of the
//  answers on the user's behalf is what the fallback exists for.
//
//  ONE QUESTION AT A TIME PER BAY. Asking cannot block -- the answer comes
//  from another thread -- so the change is still pending on the next idle
//  tick, and without this the user would be asked again sixty times a second
//  while reading the first one.
//
//  THE PRESERVED NAME IS RESERVED, NOT JUST CALCULATED. The name shown here is
//  the one the copy will take whoever writes it -- this bay's own flush may
//  get there first, while this question is still on screen. Working it out
//  again at that point produced a different name and left the dialog offering
//  a file nobody ever created.
//
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::AskAboutChange (DiskBay & entry, ChangeAction action, const string & freeName)
{
    bool  isLost = ExternalChangePolicy::IsFileLost (action);
    bool  isUp   = false;



    if (!m_questions.CanAsk (entry))
    {
        return;
    }

    if (entry.sharedState.GetPreservedPath().empty())
    {
        entry.sharedState.SetPreservedPath (freeName);
    }

    isUp = isLost ? m_questions.TryAskLostFile (entry, action, entry.sharedState.IsPreservedWritten())
                  : m_questions.TryAskVersion  (entry);

    if (isUp)
    {
        entry.sharedState.SetCopyUnreported (false);
    }

    if (isUp && isLost)
    {
        entry.sharedState.SetOnlyInMemory (true);
        entry.sharedState.SetFileLost     (true);
    }
}
