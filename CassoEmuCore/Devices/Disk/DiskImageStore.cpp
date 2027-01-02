#include "Pch.h"

#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/Store/BayPolicy.h"
#include "Devices/Disk/Store/DiskStoreMessages.h"
#include "Machines/Apple2/Common/WozCompatibility.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::DiskImageStore
//
//  The store's file work runs on the inline queue until SetIoQueue installs
//  another.
//
////////////////////////////////////////////////////////////////////////////////

DiskImageStore::DiskImageStore()
{
    m_hooks.ioQueue    = &m_clientWork;
    m_hooks.clientWork = &m_clientWork;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::Mount
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::Mount (int slot, int drive, const string & path)
{
    return m_mounter.Mount (slot, drive, path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::Mount, with a diagnosis
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::Mount (int slot, int drive, const string & path, MountDiagnosis & outDiagnosis)
{
    return m_mounter.Mount (slot, drive, path, outDiagnosis);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::Mount, through the I/O queue
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::Mount (int slot, int drive, const string & path, MountDone done)
{
    m_mounter.Mount (slot, drive, path, std::move (done));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::MountFromBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::MountFromBytes (int slot, int drive, const string & virtualPath, DiskFormat fmt, const vector<Byte> & bytes)
{
    return m_mounter.MountFromBytes (slot, drive, virtualPath, fmt, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::MountFromBytes, with a diagnosis
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::MountFromBytes (int slot, int drive, const string & virtualPath, DiskFormat fmt, const vector<Byte> & bytes, MountDiagnosis & outDiagnosis)
{
    return m_mounter.MountFromBytes (slot, drive, virtualPath, fmt, bytes, outDiagnosis);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::MountRestored
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::MountRestored (
    int                    slot,
    int                    drive,
    const string        &  path,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes,
    const ImageIdentity &  savedIdentity,
    bool                   hasUnflushedWrites)
{
    return m_mounter.MountRestored (slot, drive, path, fmt, bytes, savedIdentity, hasUnflushedWrites);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject
//
//  Saves the disk, then empties the bay.
//
//  THE DISK COMES OUT OF THE DRIVE FIRST, as from a real drive, so the guest
//  cannot write it while its save is in flight; a write then would make the
//  disk dirty again after the save and decline the eject. Its position in history
//  is where it left the drive. During a replay the guest's writes are not
//  saved, so the disk stays in the drive and the decline is immediate.
//
//  THE BAY IS EMPTIED ONLY WHEN EVERY GUEST WRITE IS IN A FILE: the disk's
//  file, or a recovery copy that is current. After a failed save, either a
//  question is up, and its answer finishes the eject, or a notice states why
//  the disk is in the drive. During a replay nothing is saved or reported, so
//  the decline is reported here.
//
//  The save runs on the I/O queue, and done runs when the eject is over, with
//  whether the bay is empty.
//
//  AN EJECT DOESN'T WAIT FOR THE END OF A GUEST WRITE. An answer that is waiting
//  for one is applied first, and it can empty the bay.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::Eject (int slot, int drive, EjectDone done)
{
    bool            isMounted = false;
    uint64_t        imageId   = 0;
    WriteEndBypass  bypass (m_writeEnds, slot, drive);



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    // An out-of-range bay and an empty one are both nothing to eject.
    isMounted = DiskBayTable::IsValidBay (slot, drive) && m_bays.GetBay (slot, drive).mounted;

    if (!isMounted)
    {
        if (done)
        {
            done (true);
        }
    }
    else
    {
        imageId = (m_bays.GetBay (slot, drive).image != nullptr) ? m_bays.GetBay (slot, drive).image->GetImageId() : 0;

        m_bays.GetBay (slot, drive).isEjecting = true;
        TakeOutOfDrive (slot, drive);
        m_flusher.DeferCopyReports();

        m_flusher.Save (m_bays.GetBay (slot, drive), FlushMoment::Ejecting,
                     [this, slot, drive, imageId, done] (HRESULT hr, const FlushOutcome & outcome)
        {
            UNREFERENCED_PARAMETER (outcome);

            FinishEject (slot, drive, imageId, hr);
            m_flusher.ResumeCopyReports();

            if (done)
            {
                done (!m_bays.GetBay (slot, drive).mounted);
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishEject
//
//  After the eject's save: the bay is emptied when the writes are in a
//  file, and otherwise the disk goes back in the drive, and the question's
//  answer finishes the eject, or the notice states why the disk is in the
//  drive. Nothing is done when another disk is in the bay by then. A disk
//  reloaded by a question's answer during the eject has a new image id and is
//  the disk being ejected: isEjecting is true until the bay is empty.
//
//  An earlier eject's question about where to save the disk ends when this
//  save lands. With the question answered, the answer finishes the eject.
//
//  A guest copy written before the eject with no report is reported after it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::FinishEject (int slot, int drive, uint64_t imageId, HRESULT hr)
{
    Entry         & entry  = m_bays.GetBay (slot, drive);
    bool            isSame = entry.mounted && (entry.image == nullptr || entry.image->GetImageId() == imageId || entry.isEjecting);
    BaySituation    situation;
    BayStep         step   = BayStep::Done;



    if (isSame)
    {
        situation.event          = BayEvent::Eject;
        situation.isDirty        = !m_flusher.AreWritesSaved (entry);
        situation.isEjecting     = entry.sharedState.GetQuestion().isEjecting;
        situation.isQuestionOpen = entry.sharedState.GetQuestion().IsBlocking();
        step                     = BayPolicy::Decide (situation);
    }

    if (isSame && step != BayStep::Release)
    {
        entry.isEjecting = false;
        PutBackInDrive (slot, drive);
    }

    if (step == BayStep::Fail && SUCCEEDED (hr))
    {
        EhmNotifyUser (DiskStoreMessages::FormatBehindLiveEjectMessage (drive).c_str());
    }

    if (step == BayStep::Release)
    {
        //  Before the path goes: the watch is keyed by the directory the
        //  image sits in, and there is no finding that from a cleared path.
        m_watches.EndWatching (slot, drive);

        if (entry.sharedState.IsCopyUnreported())
        {
            m_flusher.ReportMovedCopy (slot, drive, entry.path, entry.sharedState.GetPreservedPath(), imageId);
        }

        //  In memory while reverse execution may put it back.
        m_media.RetireBay (entry);

        //  The disk left. Emitted after the bay is empty, so the handler
        //  that detaches the controller runs in the post-eject state.
        EmitBayChange (slot, drive, BayChange::Ejected);

        m_bays.NotifyMediaChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeOutOfDrive
//
//  The drive's disk while an eject's save or a conflict's copy runs. The
//  controller's drive is pointed at no disk through the bay-change sink.
//  During a replay the disk stays in the drive.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::TakeOutOfDrive (int slot, int drive)
{
    Entry  & entry = m_bays.GetBay (slot, drive);



    if (!entry.isOutOfDrive && !m_bays.IsReplaying())
    {
        entry.isOutOfDrive = true;
        entry.outOfDriveAt = m_media.GetPosition();

        EmitBayChange (entry.slot, entry.drive, BayChange::OutOfDrive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PutBackInDrive
//
//  The controller's drive is pointed at the bay's disk again, unless an eject
//  of the disk is in progress. The guest had no disk to read until now, and a
//  replay has one, so this is a media change. Behind live it isn't, since a
//  change there discards the history after it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::PutBackInDrive (int slot, int drive)
{
    Entry  & entry = m_bays.GetBay (slot, drive);



    if (entry.isOutOfDrive && !entry.isEjecting)
    {
        entry.isOutOfDrive = false;

        EmitBayChange (entry.slot, entry.drive, BayChange::BackInDrive);

        if (!m_flusher.IsBehindLive())
        {
            m_bays.NotifyMediaChanged();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject, waiting
//
//  The eject above, for a caller that uses the bay's state when it returns.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::Eject (int slot, int drive)
{
    shared_ptr<bool>  isDone = std::make_shared<bool> (false);
    HRESULT           hr     = S_OK;



    Eject (slot, drive, [isDone] (bool isEjected) { UNREFERENCED_PARAMETER (isEjected); *isDone = true; });

    hr = WaitForIo (*isDone);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Every disk stays mounted and every dirty image is saved, so the guest's
//  writes survive a soft reset, unless the reverse-execution hold or a
//  replay is in force. Then the writes are machine state a step can change,
//  and the files are left alone. The saves are posted: the reset does not
//  use their result, and a failure is reported from its completion.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SoftReset()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_flusher.SaveAllUnlessHeld();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  FR-035 / data-model.md: unmount everything, flushing dirty as we go.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::PowerCycle()
{
    int   slot  = 0;
    int   drive = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            Eject (slot, drive);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasUnsavedWrites
//
//  Whether any mounted disk holds writes its file does not.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::HasUnsavedWrites() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return CountUnsavedDisks() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CountUnsavedDisks
//
//  How many mounted disks hold writes their files do not.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImageStore::CountUnsavedDisks() const
{
    int  count = 0;
    int  slot  = 0;
    int  drive = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            const DiskBay &  entry = m_bays.GetBay (slot, drive);

            if (entry.mounted && entry.image != nullptr && entry.image->IsDirty())
            {
                count++;
            }
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitHeldWrites
//
//  Writes every bay as it stands now, through the ordinary flush, which
//  replaces each file atomically.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::CommitHeldWrites()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_flusher.FlushAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiscardHeldWrites
//
//  Reloads every bay holding unsaved writes from its file, through the same
//  swap a changed file takes, so nothing is flushed on the way. A bay whose
//  file cannot be read keeps its writes and the first failure is returned.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::DiscardHeldWrites()
{
    HRESULT        hr       = S_OK;
    HRESULT        hrFirst  = S_OK;
    int            slot     = 0;
    int            drive    = 0;
    vector<Byte>   bytes;
    ImageIdentity  identity;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            Entry &  entry = m_bays.GetBay (slot, drive);

            if (!entry.mounted || entry.image == nullptr || entry.path.empty())
            {
                continue;
            }

            //  An open flux write is part of what is discarded.
            entry.image->EndPendingWrite();

            if (!entry.image->IsDirty())
            {
                continue;
            }

            identity = m_files.ReadIdentity  (entry.path);
            hr       = m_files.ReadImageFile (entry.path, bytes);

            if (SUCCEEDED (hr))
            {
                hr = MountExternallyModifiedDisk (slot, drive, bytes, identity);
            }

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
//  GetMediaId
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImageStore::GetMediaId (int slot, int drive) const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return 0;
    }

    {
        const Entry &  entry = m_bays.GetBay (slot, drive);

        return (entry.mounted && entry.image != nullptr) ? entry.image->GetImageId() : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetImage / IsMounted / GetSourcePath
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * DiskImageStore::GetImage (int slot, int drive)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    // Null for a bad bay is the same answer as for an empty one: no image.
    return DiskBayTable::IsValidBay (slot, drive) ? m_bays.GetBay (slot, drive).image.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetImageInDrive
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * DiskImageStore::GetImageInDrive (int slot, int drive)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return (DiskBayTable::IsValidBay (slot, drive) && !m_bays.GetBay (slot, drive).isOutOfDrive) ? m_bays.GetBay (slot, drive).image.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMounted
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsMounted (int slot, int drive) const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return DiskBayTable::IsValidBay (slot, drive) && m_bays.GetBay (slot, drive).mounted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSourcePath
//
////////////////////////////////////////////////////////////////////////////////

const string & DiskImageStore::GetSourcePath (int slot, int drive) const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    // Returns a reference, so a bad bay yields the member empty string rather
    // than a temporary.
    return DiskBayTable::IsValidBay (slot, drive) ? m_bays.GetBay (slot, drive).path : m_emptyPath;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMountedSourcePaths
//
//  Every mounted entry's backing path with its bay. Entries mounted from
//  bytes with an empty virtual path are skipped -- there is no host file to
//  collide with.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DiskImageStore::MountedSource> DiskImageStore::GetMountedSourcePaths() const
{
    std::vector<MountedSource>  result;
    int                         slot   = 0;
    int                         drive  = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            const Entry &  entry = m_bays.GetBay (slot, drive);

            if (entry.mounted && !entry.path.empty())
            {
                result.push_back (MountedSource{ entry.path, slot, drive });
            }
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBayStatus
//
//  A copy of the bay, with nothing in it for an empty or invalid bay.
//
////////////////////////////////////////////////////////////////////////////////

BayStatus DiskImageStore::GetBayStatus (int slot, int drive) const
{
    BayStatus  status;
    bool       isValid = DiskBayTable::IsValidBay (slot, drive);



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (isValid)
    {
        const Entry &  entry = m_bays.GetBay (slot, drive);

        if (entry.mounted)
        {
            status.isMounted        = true;
            status.path             = entry.path;
            status.format           = entry.format;
            status.writeProtect     = (entry.image != nullptr) ? entry.image->GetWriteProtectInfo() : WriteProtectInfo();
            status.isSalvageOffered = entry.salvageOffered;
            status.wozRequirements  = (entry.image != nullptr) ? WozCompatibility::ReadRequirements (entry.image->GetWozMetadata()) : WozRequirements();
        }
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetUserWriteProtect
//
//  The user's write-protect setting, from a command. A protected disk is
//  never saved, so protecting saves the disk first, at Running, as an
//  explicit save, which writes under the flush hold too.
//
//  This fails partway through a guest write, since the write can't end before
//  the call returns.
//
//  AFTER A FAILED SAVE THE DISK IS WRITABLE, with its writes. The media change
//  it reports makes the boundary keyframe at this position record the drive
//  unprotected, so a replay of the journaled protect ends as the live machine
//  did.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::SetUserWriteProtect (int slot, int drive, bool isProtected)
{
    HRESULT              hr        = S_OK;
    shared_ptr<bool>     isDone    = std::make_shared<bool> (false);
    shared_ptr<HRESULT>  result    = std::make_shared<HRESULT> (S_OK);
    bool                 isWriting = isProtected && m_writeEnds.IsWriting (slot, drive);



    CBREx (!isWriting, HRESULT_FROM_WIN32 (ERROR_BUSY));

    SetUserWriteProtect (slot, drive, isProtected, [isDone, result] (HRESULT hrSet)
    {
        *result = hrSet;
        *isDone = true;
    });

    hr = WaitForIo (*isDone);
    CHR (hr);

    hr = *result;
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetUserWriteProtect, through the I/O queue
//
//  The protect's save runs on the I/O queue, after the end of a guest write,
//  and the flag is set in its completion, when the save succeeded. A replay sets
//  the flag at the command, so the drive is a media change at the command and
//  again at the completion.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetUserWriteProtect (int slot, int drive, bool isProtected, std::function<void (HRESULT)> done)
{
    HRESULT  hr        = S_OK;
    bool     isValid   = DiskBayTable::IsValidBay (slot, drive);
    bool     isMounted = false;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    CBRAEx (isValid, E_INVALIDARG);

    isMounted = m_bays.GetBay (slot, drive).mounted && m_bays.GetBay (slot, drive).image != nullptr;
    BAIL_OUT_IF (!isMounted, S_OK);

    if (isProtected)
    {
        m_flusher.SaveBeforeProtect (m_bays.GetBay (slot, drive), [this, slot, drive, done] (HRESULT hrSave)
        {
            if (SUCCEEDED (hrSave))
            {
                SetUserWriteProtectFlag (slot, drive, true);
            }

            m_bays.NotifyMediaChanged();
            done (hrSave);
        });

        m_bays.NotifyMediaChanged();

        BAIL_OUT_IF (true, S_OK);
    }

    SetUserWriteProtectFlag (slot, drive, false);

Error:
    if (!isMounted || !isProtected || FAILED (hr))
    {
        done (hr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetSharedState
//
//  What a bay knows about its image beyond the bytes.
//
//  NULL FOR AN OUT-OF-RANGE BAY rather than a reference to a shared empty, so a
//  caller cannot write into a placeholder and believe it recorded something.
//
////////////////////////////////////////////////////////////////////////////////

MountedImageState * DiskImageStore::GetSharedState (int slot, int drive)
{
    MountedImageState *  state = nullptr;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (DiskBayTable::IsValidBay (slot, drive))
    {
        state = &m_bays.GetBay (slot, drive).sharedState;
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetSharedState  (const)
//
//  The same answer for a caller that only reads it.
//
////////////////////////////////////////////////////////////////////////////////

const MountedImageState * DiskImageStore::GetSharedState (int slot, int drive) const
{
    const MountedImageState *  state = nullptr;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (DiskBayTable::IsValidBay (slot, drive))
    {
        state = &m_bays.GetBay (slot, drive).sharedState;
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::MountExternallyModifiedDisk
//
//  Swaps a mounted image's contents for the ones on disk.
//
//  IT DOES NOT FLUSH, AND THAT IS THE WHOLE POINT. The ordinary remount path
//  flushes what the bay held before loading, which here would write the old
//  disk straight over the change that prompted the swap.
//
//  THE NEW BYTES LOAD INTO A FRESH IMAGE FIRST, so a load that fails leaves the
//  mounted disk exactly as it was. The machine is running and what it holds is
//  known-good; there is no version of this worth half-doing.
//
//  With retention on, the outgoing disk is kept as an ejected one is, so
//  stepping back across the reload can put it back in the drive. It is kept
//  without the change this reload deals with and without the name of any copy
//  of the guest's writes made on the way. Put back with them, the change would
//  be acted on a second time, and the disk's next conflict saved over that
//  copy.
//
//  `identity` is the file's from before the read of `bytes`, for the reason in
//  DiskMounter::ReadMountFile.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::MountExternallyModifiedDisk (int slot, int drive, const vector<Byte> & bytes, const ImageIdentity & identity)
{
    HRESULT                  hr         = S_OK;
    Entry                  & entry      = m_bays.GetBay (slot, drive);
    DiskFormat               format     = entry.format;
    HRESULT                  hrFormat   = S_OK;
    MountDiagnosis           ignored;
    SalvageAssessment        assessment;
    HRESULT                  hrAssess   = S_OK;
    bool                     usable     = false;
    unique_ptr<DiskImage>    loaded     = make_unique<DiskImage> ();
    Entry                    outgoing;



    //  Another program can write a 2IMG payload in a different format.
    hrFormat = DiskSourceFormat::ResolveFormat (entry.path, bytes, format, ignored);

    if (FAILED (hrFormat))
    {
        format = entry.format;
    }

    loaded->LoadFromBytes (format, bytes, entry.path);

    usable = loaded->IsLoaded();
    CBR (usable);

    //  The drive's open write is a write to the outgoing contents. It is
    //  committed here, so it goes into the disk that is leaving, or into the
    //  copy for history, instead of into the one arriving.
    entry.image->EndPendingWrite();

    if (m_media.IsRetaining())
    {
        outgoing.image          = make_unique<DiskImage>();
        *outgoing.image         = std::move (*entry.image);
        outgoing.path           = entry.path;
        outgoing.format         = entry.format;
        outgoing.mounted        = true;
        outgoing.salvageOffered = entry.salvageOffered;
        outgoing.sharedState    = entry.sharedState;

        //  The identity stays the one recorded when this disk was loaded, so
        //  a flush of the disk once it is back still finds the file changed.
        outgoing.sharedState.ClearPending();
        outgoing.sharedState.ClearPreserved();

        m_media.RetireBay (outgoing);
    }

    //  THE CONTENTS MOVE, THE OBJECT STAYS. The controller holds a raw pointer
    //  to this DiskImage -- SetExternalDisk hands one over at mount -- so
    //  replacing the unique_ptr would leave the drive reading freed memory the
    //  instant a disk was reloaded. Assigning through keeps the address the
    //  drive was given.
    *entry.image = std::move (*loaded);
    entry.format = format;

    //  The identity is refreshed from the file the bytes came from, so the
    //  swap does not immediately look like another external change. The
    //  session a recovery copy was taken from is gone, so its record is too.
    entry.sharedState.SetIdentity (identity);
    entry.sharedState.SetOnlyInMemory (false);
    entry.sharedState.ClearRecovery();

    hrAssess             = m_salvager.AssessSalvage (slot, drive, assessment);
    entry.salvageOffered = SUCCEEDED (hrAssess) && assessment.isOffered;

    m_bays.MarkStatusChanged();

    //  The disk in the drive was replaced under the running machine. Swapped,
    //  not Inserted: the door opens and closes rather than only closing,
    //  because from the user's seat a disk came out and another went in.
    EmitBayChange (slot, drive, BayChange::Swapped);

    m_bays.NotifyMediaChanged();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::RepointBayToFile
//
//  Moves a bay onto a different file. The disk in the drive does not change.
//
//  A SAVE-AS RATHER THAN A MOUNT. Nothing is loaded and nothing is swapped, so
//  a guest reading the drive sees no interruption; only the file this bay will
//  read and write from here on is different.
//
//  THE WATCH MOVES WITH IT, and the old file stops being this bay's business.
//  Two disks out of one folder share a watch, so the common case of a
//  timestamped copy beside its original costs nothing.
//
//  The new file's identity comes from the caller's job, so this does no file
//  I/O.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::RepointBayToFile (int slot, int drive, const string & newPath, const ImageIdentity & identity)
{
    HRESULT  hr     = S_OK;
    bool     usable = DiskBayTable::IsValidBay (slot, drive) && !newPath.empty();



    CBR (usable);

    {
        Entry &  entry = m_bays.GetBay (slot, drive);

        CBR (entry.mounted && entry.image != nullptr);

        //  Before the path moves, while EndWatching can still tell which
        //  directory this bay was using.
        m_watches.EndWatching (slot, drive);

        entry.path = m_files.GetFileOps().GetFullPath (newPath);

        //  A disk its last file's format couldn't store is a WOZ in a .woz.
        if (entry.image->GetSourceFormat() == DiskFormat::Woz)
        {
            entry.format = DiskFormat::Woz;
        }

        m_questions.CloseOffer (entry);

        //  A fresh identity for the new file, and nothing pending against the
        //  old one. Mount is what records both.
        entry.sharedState.Mount (entry.sharedState.MakeIdentity (identity));

        m_bays.MarkStatusChanged();
        m_watches.BeginWatching (slot, drive);

        if (m_hooks.bayMovedSink)
        {
            m_hooks.bayMovedSink (slot, drive, entry.path);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::InsertAfterDiscard
//
//  Marks the disk's changes as discarded for this file and mounts it. The disk
//  and its changes are in the drive until the new image is read, so a file
//  that can't be read discards nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::InsertAfterDiscard (int slot, int drive, const string & path)
{
    m_bays.GetBay (slot, drive).sharedState.SetDiscardedFor (path);

    if (m_hooks.insertSink)
    {
        m_hooks.insertSink (slot, drive, path);
    }
    else
    {
        Mount (slot, drive, path, nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::EjectLostImage
//
//  Empties a bay whose file has gone.
//
//  IT DOES NOT FLUSH, AND THAT IS THE WHOLE DIFFERENCE FROM Eject. The ordinary
//  eject persists a dirty image first, which here would mean writing the disk
//  back to a path the user has just been told no longer exists -- recreating
//  the file they deleted, or failing and reporting a second problem about the
//  first one.
//
//  WHATEVER THE USER WANTED SAVED IS ALREADY SAVED by the time this runs. The
//  offer comes first and this is what follows it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::EjectLostImage (int slot, int drive)
{
    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return;
    }

    {
        Entry &  entry = m_bays.GetBay (slot, drive);

        m_watches.EndWatching (slot, drive);

        //  RetireBay frees the disk, and the drive ends an open flux write on
        //  it once the bay change below arrives.
        if (entry.image != nullptr)
        {
            entry.image->EndPendingWrite();
        }

        m_media.RetireBay (entry);
    }

    //  A file that vanished empties the drive the same as a user eject, and
    //  the door and its sound follow the same way.
    EmitBayChange (slot, drive, BayChange::Ejected);

    m_bays.NotifyMediaChanged();

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetFlushHold / IsFlushHeld
//
//  The flag is set while the machine is behind live. A reverse step can take a
//  disk out of its bay and a later one put it back, so the reports of guest
//  copies are deferred until the machine is live again.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetFlushHold (bool isHeld)
{
    bool  wasHeld = m_bays.IsFlushHeld();



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_bays.SetFlushHold (isHeld);

    if (isHeld && !wasHeld)
    {
        m_flusher.DeferCopyReports();
    }
    else if (!isHeld && wasHeld)
    {
        m_flusher.ResumeCopyReports();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::IsFlushHeld
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsFlushHeld() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_bays.IsFlushHeld();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetFlushHold
//
//  The flag itself, for the hard disk and 3.5-inch drives. Only the thread that
//  has the store's token reads it.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const bool> DiskImageStore::GetFlushHold() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_bays.GetFlushHold();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetReplaying / IsReplaying
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetReplaying (bool isReplaying)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_bays.SetReplaying (isReplaying);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::IsReplaying
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsReplaying() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_bays.IsReplaying();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetMediaRetention and the retained media
//
//  Forward to RetainedMedia.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetMediaRetention (bool isOn)
{
    m_media.SetMediaRetention (isOn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::IsRetainingMedia
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsRetainingMedia() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_media.IsRetaining();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetRetainedMediaCount
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskImageStore::GetRetainedMediaCount() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_media.GetRetainedCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::CanSeatMedia
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::CanSeatMedia (int slot, int drive, uint64_t mediaId) const
{
    return m_media.CanSeatMedia (slot, drive, mediaId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SeatMedia
//
//  When this takes a disk out of the bay and its guest copy has no report, the
//  copy is reported, with the bay's disk in the text once the machine is live.
//  The retained disk has no record of the copy, so there is one report.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::SeatMedia (int slot, int drive, uint64_t mediaId, bool & outChanged)
{
    HRESULT   hr           = S_OK;
    bool      isValid      = DiskBayTable::IsValidBay (slot, drive);
    bool      isUnreported = isValid && m_bays.GetBay (slot, drive).sharedState.IsCopyUnreported();
    uint64_t  imageId      = 0;
    string    original;
    string    copy;



    if (isUnreported)
    {
        original = m_bays.GetBay (slot, drive).path;
        copy     = m_bays.GetBay (slot, drive).sharedState.GetPreservedPath();
        imageId  = m_bays.GetMountedImageId (slot, drive);
    }

    hr = m_media.SeatMedia (slot, drive, mediaId, outChanged);
    CHR (hr);

    if (outChanged && isUnreported)
    {
        m_flusher.ReportMovedCopy (slot, drive, original, copy, imageId);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::ReportSeatedMedia
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::ReportSeatedMedia (int slot, int drive, uint64_t previousMediaId)
{
    m_media.ReportSeatedMedia (slot, drive, previousMediaId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::PruneRetainedMedia
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::PruneRetainedMedia (uint64_t oldestPosition)
{
    m_media.PruneRetainedMedia (oldestPosition);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetPositionSource
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetPositionSource (const uint64_t * source)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_media.SetPositionSource (source);
    m_hooks.position = source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetPosition
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImageStore::GetPosition() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_media.GetPosition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetMediaChangeListener
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetMediaChangeListener (std::function<void()> listener)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_bays.SetMediaChangeListener (std::move (listener));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::NotifyMediaChanged
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::NotifyMediaChanged() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_bays.NotifyMediaChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetWriteEndQueue
//
////////////////////////////////////////////////////////////////////////////////

WriteEndQueue & DiskImageStore::GetWriteEndQueue()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_writeEnds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetFlusher / GetSalvager / GetChangeActions /
//  GetChangeMonitor
//
//  Each component checks the store's token in its members.
//
////////////////////////////////////////////////////////////////////////////////

DiskFlusher & DiskImageStore::GetFlusher()
{
    return m_flusher;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetSalvager
//
////////////////////////////////////////////////////////////////////////////////

DiskSalvager & DiskImageStore::GetSalvager()
{
    return m_salvager;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetChangeActions
//
////////////////////////////////////////////////////////////////////////////////

ExternalChangeActions & DiskImageStore::GetChangeActions()
{
    return m_changeActions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetChangeMonitor
//
////////////////////////////////////////////////////////////////////////////////

ExternalChangeMonitor & DiskImageStore::GetChangeMonitor()
{
    return m_changeMonitor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetViewerMediaId
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImageStore::GetViewerMediaId (int slot, int drive) const
{
    return DiskBayTable::IsValidBay (slot, drive) ? m_bays.GetBay (slot, drive).mediaId : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetDriveAttached / IsDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetDriveAttached (int slot, int drive, bool attached)
{
    m_bays.SetDriveAttached (slot, drive, attached);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::IsDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsDriveAttached (int slot, int drive) const
{
    return m_bays.IsDriveAttached (slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::IsSalvageOffered
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsSalvageOffered (int slot, int drive) const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return false;
    }

    return m_bays.GetBay (slot, drive).salvageOffered;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::NoteStateRestored
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::NoteStateRestored (int slot, int drive)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (DiskBayTable::IsValidBay (slot, drive) && m_bays.GetBay (slot, drive).image != nullptr)
    {
        EmitBayChange (slot, drive, BayChange::Restored);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetStatusGeneration / MarkStatusChanged
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImageStore::GetStatusGeneration() const
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return m_bays.GetStatusGeneration();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::MarkStatusChanged
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::MarkStatusChanged()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_bays.MarkStatusChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetUserWriteProtectFlag / SetFileWriteProtect
//
//  Nothing is saved: unsaved writes remain in the image when the user's
//  setting turns on.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetUserWriteProtectFlag (int slot, int drive, bool isProtected)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_bays.SetUserWriteProtectFlag (slot, drive, isProtected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetFileWriteProtect
//
//  The guest's next write goes to the disk or not by this state, so reverse
//  execution needs a new state in its history as a media change.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetFileWriteProtect (int slot, int drive, bool isReadOnly, bool hasNoPermission)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (m_bays.SetFileWriteProtect (slot, drive, isReadOnly, hasNoPermission))
    {
        m_bays.NotifyMediaChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetIoQueue / DrainIo / GetIoQueue
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetIoQueue (IDiskIoQueue * queue)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_clientWork.SetTarget ((queue != nullptr) ? *queue : m_inlineQueue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::DrainIo
//
//  The machine calls this between instructions, so in a replay too. A replay
//  runs what already happened, so nothing new happens during one.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::DrainIo()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!m_bays.IsReplaying())
    {
        m_hooks.ioQueue->DrainCompletions();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::FinishDiskChanges
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::FinishDiskChanges()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_changes.FinishAll (s_kSyncIoTimeoutMs, MountFailure::FileUnreadable);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::GetIoQueue
//
////////////////////////////////////////////////////////////////////////////////

IDiskIoQueue & DiskImageStore::GetIoQueue()
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    return *m_hooks.ioQueue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore's hook setters
//
//  One per field of DiskStoreHooks.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetFlushSink (DiskStoreHooks::FlushSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.flushSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetImageReader
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetImageReader (DiskStoreHooks::ImageReader reader)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.imageReader = std::move (reader);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetIdentityReader
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetIdentityReader (DiskStoreHooks::IdentityReader reader)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.identityReader = std::move (reader);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetImageWatcher
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetImageWatcher (IImageWatcher * watcher)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.watcher = watcher;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetFileIo
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetFileIo (IDiskFileIo * fileIo)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.fileIo = fileIo;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetCopyFolder
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetCopyFolder (const string & folder)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.copyFolder = folder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetFileBacked
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetFileBacked (bool isFileBacked)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.isFileBacked = isFileBacked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetMachineName
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetMachineName (const string & name)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.machineName = name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetMachineRestartCallback
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetMachineRestartCallback (std::function<void()> cb)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.restartCallback = std::move (cb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetChangeReportSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetChangeReportSink (DiskStoreHooks::ReportSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.reportSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetAskSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetAskSink (DiskStoreHooks::AskSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.askSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetRescueSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetRescueSink (DiskStoreHooks::RescueSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.rescueSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetBayChangeSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetBayChangeSink (DiskStoreHooks::BayChangeSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.bayChangeSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetBayMovedSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetBayMovedSink (DiskStoreHooks::BayMovedSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.bayMovedSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetLostWriteSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetLostWriteSink (DiskStoreHooks::LostWriteSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.lostWriteSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetQuestionOverSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetQuestionOverSink (DiskStoreHooks::QuestionOver sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.questionOverSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetInsertSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetInsertSink (DiskStoreHooks::InsertSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.insertSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetDriveWriting
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetDriveWriting (DiskStoreHooks::DriveWriting isDriveWriting)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.isDriveWriting = std::move (isDriveWriting);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetDecisionSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetDecisionSink (DiskStoreHooks::DecisionSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.decisionSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetDiskLoadSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetDiskLoadSink (DiskStoreHooks::DiskLoadSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.diskLoadSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetFileChangeSink
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetFileChangeSink (DiskStoreHooks::FileChangeSink sink)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.fileChangeSink = std::move (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetClock
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetClock (std::function<int64_t()> clock)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.clock = std::move (clock);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::SetTimestampSource
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetTimestampSource (std::function<time_t()> source)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    m_hooks.timestamp = std::move (source);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::EmitBayChange
//
//  Tells the shell a bay's disk changed.
//
//  EVERY MUTATION PATH ENDS HERE. Mount, user eject, pick-up, lost file -- the
//  door and its sounds are lit from this one call, so a new path that moves a
//  disk cannot forget to. A null sink is a headless or test session with no
//  drive on screen, and does nothing.
//
//  The bay's viewer medium moves on with every change but the disk leaving
//  the drive for an eject's save and coming back: the disk is the same one.
//  With another disk in the drive, or none, an infobar about it is over.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::EmitBayChange (int slot, int drive, BayChange change)
{
    bool  isSameDisk = change == BayChange::OutOfDrive || change == BayChange::BackInDrive;



    if (DiskBayTable::IsValidBay (slot, drive) && !isSameDisk)
    {
        m_bays.GetBay (slot, drive).mediaId = m_bays.TakeNextMediaId();
    }

    if (!isSameDisk && change != BayChange::Restored && m_hooks.questionOverSink)
    {
        m_hooks.questionOverSink (slot, drive);
    }

    if (DiskBayTable::IsValidBay (slot, drive) && !isSameDisk)
    {
        EmitDiskLoad (slot, drive, change);
    }

    if (m_hooks.bayChangeSink)
    {
        m_hooks.bayChangeSink (slot, drive, change);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::EmitDiskLoad
//
//  A mount over a disk is one bay change, of the disk that came out and the one
//  that went in. The same file again is only the one that went in.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::EmitDiskLoad (int slot, int drive, BayChange change)
{
    Entry   & entry     = m_bays.GetBay (slot, drive);
    string    removed   = std::exchange (entry.removedPath, string());
    bool      isEject   = change == BayChange::Ejected;
    bool      isRemoved = isEject || (!removed.empty() && !MountedImageState::IsSamePath (removed, entry.path));



    if (!m_hooks.diskLoadSink || change == BayChange::Restored)
    {
        return;
    }

    if (isRemoved)
    {
        m_hooks.diskLoadSink (slot, drive, false, removed);
    }

    if (!isEject)
    {
        m_hooks.diskLoadSink (slot, drive, true, entry.path);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageStore::WaitForIo
//
//  For a caller that uses a result before it returns. With the inline queue
//  the work is done; with a threaded one the store's thread drains until it
//  is, for at most s_kSyncIoTimeoutMs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::WaitForIo (const bool & isDone)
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
