#include "Pch.h"

#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/Store/BayFileAccess.h"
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



    if (m_isJobPosted[slot][drive] || !IsReloadDue (entry, intent, explorer) || m_flusher.IsSaving (entry.image->GetImageId()))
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
    job->recorded          = entry.sharedState.GetIdentity();
    job->fileIo            = m_hooks.fileIo;
    job->stamp             = PreservedCopy::MakeStamp (m_hooks.timestamp ? m_hooks.timestamp() : time (nullptr));

    m_isJobPosted[slot][drive] = true;

    m_hooks.ioQueue->Post ([job, ops] { RunReloadWork (*job, ops); },
                           [this, job]
    {
        m_isJobPosted[job->slot][job->drive] = false;
        ApplyChangedFile (*job);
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
////////////////////////////////////////////////////////////////////////////////

void ExternalChangeMonitor::ApplyChangedFile (ReloadJob & job)
{
    DiskBay                          & entry     = m_bays.GetBay (job.slot, job.drive);
    int                                slot      = job.slot;
    int                                drive     = job.drive;
    bool                               usable    = false;
    bool                               preserved = false;
    ExternalChangeIntent               intent    = job.intent;
    ChangeAuthor                       author    = ChangeAuthor::AnotherProgram;
    ChangeAction                       action    = ChangeAction::Ignore;
    vector<Byte>                     & bytes     = job.bytes;
    ExternalChangePolicy::Situation    situation;
    string                             savePath;



    if (!entry.mounted || entry.image == nullptr || entry.image->GetImageId() != job.imageId || job.isHeldElsewhere)
    {
        return;
    }

    if (!job.isChanged)
    {
        std::lock_guard<std::mutex>  guard (m_pendingMutex);

        entry.sharedState.ClearPending();
        return;
    }

    usable = SUCCEEDED (job.hrRead) && IsLoadable (entry.path, bytes);

    //  An open write on a flux track is a guest write that is not in the image
    //  yet. It is committed here, as FlushEntry does, so it counts toward the
    //  conflict and goes into the preserved copy rather than reading as clean
    //  and being spliced into the reloaded disk.
    entry.image->CommitPendingWrite();

    situation.changeSeen = true;
    situation.usable     = usable;
    situation.intent     = intent;

    //  The guest's unsaved writes are what turns a pick-up into a conflict.
    //  They were deferred outright while there was nowhere to preserve them;
    //  now there is, so the flag goes to the policy and the conflict is
    //  resolved rather than postponed.
    situation.guestDirty  = entry.image->IsDirty();

    action = ExternalChangePolicy::Decide (situation);

    //  A CONFLICT IS RESOLVED INTO AN ORDINARY CHANGE, HERE, BEFORE ANYTHING
    //  ELSE IS DECIDED. The guest's version goes to a file of its own straight
    //  away, which is the whole guarantee: once it is on disk nothing that
    //  follows can lose it, and what follows is then the same decision any
    //  external change gets.
    //
    //  THE FILE ALWAYS STAYS WITH WHOEVER CHANGED IT, and the guest's version
    //  is always the one that moves. The flush path applies the same rule from
    //  the other end, so the outcome no longer depends on which of the two
    //  found the collision first -- it used to, and the winner was whichever
    //  side happened to be quicker.
    if (action == ChangeAction::Conflict)
    {
        if (!PreserveGuestCopyForConflict (slot, drive, entry, savePath))
        {
            return;
        }

        //  The guest wrote after the resume and before this pass, so the user
        //  picks a version, as for any change with no stated intent.
        if (intent == ExternalChangeIntent::ChangedSinceSave)
        {
            intent           = ExternalChangeIntent::Unstated;
            situation.intent = intent;
        }

        situation.guestDirty = false;
        action               = ExternalChangePolicy::Decide (situation);
        preserved            = true;
    }

    //  A file that is simply gone gets its own sentence rather than sharing
    //  one with a file that is present and unreadable.
    if (action == ChangeAction::Unusable && !job.isExists)
    {
        action = ChangeAction::Deleted;
    }

    if (ExternalChangePolicy::NeedsAnAnswer (action))
    {
        AskAboutChange (slot, drive, entry, action, job.freeName);
        return;
    }

    if (m_hooks.decisionSink)
    {
        m_hooks.decisionSink (entry.path, action, preserved, savePath);
    }

    //  THE INTENT THAT DECIDED IS THE INTENT THAT ATTRIBUTES. `intent` was read
    //  when the change was found due, and the record it came from is refreshed
    //  by every later write -- a read taken now would credit this reload to
    //  whoever wrote most recently rather than to whoever asked for it.
    author = (intent == ExternalChangeIntent::Unstated)         ? ChangeAuthor::AnotherProgram
           : (intent == ExternalChangeIntent::ChangedSinceSave) ? ChangeAuthor::BeforeResume
           : job.fromCassoExplorer                              ? ChangeAuthor::CassoExplorer
                                                                : ChangeAuthor::CassoCli;

    m_actions.CarryOutChangeAction (slot, drive, action, bytes, author, job.current);

    //  The file's writability, probed in the job, on the disk the bay has
    //  after the change. A new write-protect state is a media change
    //  too: the reload above reported one before the state was set.
    if (m_bays.GetBay (slot, drive).mounted && m_bays.SetFileWriteProtect (slot, drive, job.isReadOnly, job.isDenied))
    {
        m_bays.NotifyMediaChanged();
    }

    return;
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
    bool  settled = false;
    bool  isDue   = false;



    {
        std::lock_guard<std::mutex>  guard (m_pendingMutex);

        settled         = entry.mounted
                       && entry.image != nullptr
                       && entry.sharedState.IsSettled (GetNowMs());
        outIntent       = entry.sharedState.GetPending().intent;
        outFromExplorer = entry.sharedState.GetPending().fromCassoExplorer;
    }

    isDue = settled && !entry.sharedState.IsAskOutstanding();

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
//  Writes the guest's version to a separate file, so the change that
//  follows is no longer a conflict. False when the copy could not be written,
//  after the failure has been dealt with, and when another disk, or none, is
//  in the bay after the copy.
//
//  THE COPY'S WAIT RUNS OTHER COMPLETIONS, and an eject or a mount among
//  them can empty the bay or put another disk in it. Nothing after the wait
//  applies to that disk.
//
////////////////////////////////////////////////////////////////////////////////

bool ExternalChangeMonitor::PreserveGuestCopyForConflict (int slot, int drive, DiskBay & entry, string & outSavePath)
{
    HRESULT   hr      = S_OK;
    uint64_t  imageId = entry.image->GetImageId();



    outSavePath = entry.sharedState.GetPreservedPath();

    hr = m_flusher.SaveLoadedImage (entry, outSavePath);

    if (m_bays.FindBay (slot, drive, imageId) == nullptr)
    {
        return false;
    }

    entry.sharedState.SetPreservedPath (outSavePath);

    if (FAILED (hr))
    {
        //  Nothing is mounted and nothing is overwritten. The pending change
        //  is DROPPED RATHER THAN RETRIED: retrying costs a full image read
        //  and a failed write on every idle tick, sixty times a second for as
        //  long as the folder stays full. The next change to the file, or the
        //  next flush, tries again.
        {
            std::lock_guard<std::mutex>  guard (m_pendingMutex);

            entry.sharedState.ClearPending();
        }

        if (m_hooks.decisionSink)
        {
            m_hooks.decisionSink (entry.path, ChangeAction::Conflict, false, outSavePath);
        }

        //  ASKED RATHER THAN REPORTED, because "Save as..." is an answer and a
        //  notice has nowhere to put one. The bay is left with the question
        //  outstanding so a second failure does not stack a second dialog on
        //  the first.
        if (m_hooks.askSink && !entry.sharedState.IsAskOutstanding())
        {
            entry.sharedState.SetAskedAction (ChangeAction::Conflict);

            entry.sharedState.SetAskOutstanding (
                m_hooks.askSink (slot, drive,
                           ChangePrompt::ComposeSaveFailure (entry.path, drive,
                                                             outSavePath, hr,
                                                             SaveFailureCause::ExternalChange)));
        }

        return false;
    }

    //  It is on disk under its own name now, so the bay carries nothing
    //  unsaved and the change that follows is no longer a conflict.
    entry.sharedState.SetPreservedWritten (true);

    entry.image->ClearDirty();

    return true;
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

void ExternalChangeMonitor::AskAboutChange (int slot, int drive, DiskBay & entry, ChangeAction action, const string & freeName)
{
    string  reserved;



    if (!m_hooks.askSink || entry.sharedState.IsAskOutstanding())
    {
        return;
    }

    entry.sharedState.SetAskedAction (action);

    reserved = entry.sharedState.GetPreservedPath();

    if (reserved.empty())
    {
        reserved = freeName;
        entry.sharedState.SetPreservedPath (reserved);
    }

    entry.sharedState.SetAskOutstanding (
        m_hooks.askSink (slot, drive,
                   ChangePrompt::Compose (entry.path, drive, action,
                                          reserved,
                                          entry.sharedState.IsPreservedWritten())));
}
