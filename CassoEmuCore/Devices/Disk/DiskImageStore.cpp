#include "Pch.h"

#include "Devices/Disk/DiskImageStore.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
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

HRESULT DiskImageStore::MountFromBytes (
    int                    slot,
    int                    drive,
    const string        &  virtualPath,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes)
{
    MountDiagnosis  ignored;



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
//  does, so a controller attached by that sink reads the new image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::MountFromBytes (
    int                    slot,
    int                    drive,
    const string        &  virtualPath,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes,
    MountDiagnosis      &  outDiagnosis)
{
    HRESULT   hr = S_OK;



    hr = LoadIntoBay (slot, drive, virtualPath, fmt, bytes, outDiagnosis);
    CHR (hr);

    EmitBayChange (slot, drive, BayChange::Inserted);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadIntoBay
//
//  Replaces a bay's image with one loaded from bytes, flushing the old one
//  first. When the flush fails, the bay has the old image and its writes. When
//  the loader cannot load the bytes, the bay ends empty.
//
//  THE OLD IMAGE IS FREED BEFORE THE LOAD, so a bay that had a disk and ends
//  empty calls the bay-change sink with Ejected. Without that call, a
//  controller attached to the old image reads freed memory after a failed
//  remount.
//
//  A WOZ image of any disk but a 5.25-inch one is refused before the bay is
//  touched, as a file in another bay is: the bay keeps its disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::LoadIntoBay (
    int                    slot,
    int                    drive,
    const string        &  virtualPath,
    DiskFormat             fmt,
    const vector<Byte>  &  bytes,
    MountDiagnosis      &  outDiagnosis)
{
    HRESULT                 hr         = S_OK;
    bool                    wasMounted = false;
    bool                    is525      = true;
    bool                    isAttached = false;
    WozLoader::Description  about;



    outDiagnosis              = MountDiagnosis();
    outDiagnosis.format       = fmt;
    outDiagnosis.fileByteSize = bytes.size();

    CBRAEx (slot >= 0 && slot < DiskBayTable::kSlotCount && drive >= 0 && drive < DiskBayTable::kDriveCount, E_INVALIDARG);

    isAttached                = IsDriveAttached (slot, drive);
    outDiagnosis.missingDrive = drive;
    CBRFEx (isAttached, HRESULT_FROM_WIN32 (ERROR_DEV_NOT_EXIST), outDiagnosis.failure = MountFailure::NoDrive);

    if (fmt == DiskFormat::Woz)
    {
        WozLoader::Describe (bytes, about);

        //  A file that isn't a WOZ at all fails in the loader, with its reason.
        is525 = !about.isWoz || about.diskType == WozLoader::kDiskType525;
    }

    CBRFEx (is525, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), outDiagnosis.failure = MountFailure::Not525);

    {
        DiskBay &   entry = m_bays.GetBay (slot, drive);

        wasMounted = entry.mounted;

        //  The watch is keyed by the old image's directory, so it is dropped
        //  before the path changes; Mount watches the new one on success.
        if (wasMounted)
        {
            hr = m_flusher.FlushBeforeReplace (entry);

            if (FAILED (hr))
            {
                outDiagnosis.failure = MountFailure::NotSaved;
                outDiagnosis.problem = TextEncoding::WideToNarrow (ChangePrompt::FormatNotChanged (entry.path));
            }

            CHR (hr);

            m_watches.EndWatching (slot, drive);
            RetireBay (entry);
        }

        entry.image   = make_unique<DiskImage> ();
        entry.path    = virtualPath;
        entry.format  = fmt;
        entry.mounted = true;

        entry.image->LoadFromBytes (fmt, bytes, virtualPath);

        // A format the loader rejects leaves the slot empty rather than
        // half-mounted.
        if (!entry.image->IsLoaded())
        {
            entry.image.reset();
            entry.path.clear();
            entry.mounted        = false;
            entry.salvageOffered = false;
            outDiagnosis         = DiskSourceFormat::ClassifyLoadFailure (fmt, bytes);
            hr = E_FAIL;

            if (wasMounted)
            {
                entry.sharedState.Eject();
                EmitBayChange (slot, drive, BayChange::Ejected);
            }
        }
        else
        {
            // Decide the salvage question once, here, where the cost is paid
            // by a mount the user already asked for. Undamaged images settle
            // it for free; a damaged one is decoded once instead of on every
            // menu draw.
            SalvageAssessment  assessment;
            HRESULT            hrAssess = m_salvager.AssessSalvage (slot, drive, assessment);

            entry.salvageOffered = SUCCEEDED (hrAssess) && assessment.isOffered;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount
//
//  Production mount path. Reads the file from the host filesystem then
//  routes through the appropriate loader, by its header or its extension.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::Mount (int slot, int drive, const string & path)
{
    MountDiagnosis  ignored;



    return Mount (slot, drive, path, ignored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mount
//
//  The same mount, saying why it refused. The two failures BEFORE any loader
//  runs are settled here and nowhere else: a name no loader claims, and bytes
//  that never arrived. Neither is visible further in -- the loaders are handed
//  a buffer and a format, and by then the file name and the read are history.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::Mount (int slot, int drive, const string & path,
                               MountDiagnosis & outDiagnosis)
{
    HRESULT       hr         = S_OK;
    DiskFormat    fmt        = DiskFormat::Dsk;
    bool          elsewhere  = false;
    bool          isImage    = ImageClassifier::IsImageExtension (fs::path (path).extension().wstring());
    int           otherSlot  = -1;
    vector<Byte>  bytes;



    outDiagnosis = MountDiagnosis();

    //  ONE FILE, ONE DRIVE. Two bays on one file each hold their own
    //  DiskImage, and a flush writes the whole image, so from the guest's
    //  first write each drive overwrites whatever the other saved. A file
    //  already in another drive is ejected from it first, so the disk moves.
    //
    //  THE SAME FILE BACK INTO THE SAME DRIVE IS NOT THIS. Re-mounting is how
    //  a machine switch and a reload put the disk back, so the bay being
    //  mounted into is the one bay this does not look at.
    elsewhere = m_bays.IsFileInAnotherBay (path, slot, drive, otherSlot, outDiagnosis.occupiedDrive);

    if (elsewhere)
    {
        Eject (otherSlot, outDiagnosis.occupiedDrive);
        elsewhere = m_bays.IsFileInAnotherBay (path, slot, drive, otherSlot, outDiagnosis.occupiedDrive);
    }

    //  The eject waits when its flush put a question up, and the disk stays
    //  in the other drive until the user answers.
    CBRFEx (!elsewhere, E_INVALIDARG,
            outDiagnosis.failure = MountFailure::AlreadyMounted);

    CBRF (isImage, outDiagnosis.failure = MountFailure::UnknownExtension);

    hr = m_files.ReadImageFile (path, bytes);
    CHRF (hr, outDiagnosis.failure = MountFailure::FileUnreadable);

    hr = DiskSourceFormat::ResolveFormat (path, bytes, fmt, outDiagnosis);
    CHR (hr);

    hr = LoadIntoBay (slot, drive, path, fmt, bytes, outDiagnosis);
    CHR (hr);

    //  Recorded AFTER the read and only on success, matching the command
    //  line's read-then-stamp order. A stamp taken before the read could
    //  describe a file the loaded bytes did not come from, and a stamp
    //  recorded for a mount that failed would sit on an empty bay.
    m_bays.GetBay (slot, drive).sharedState.Mount (m_files.ReadIdentity (path));

    //  Mount registers the watch. It is orchestration rather than platform
    //  work, so it lives here and not in whatever built the watcher.
    m_watches.BeginWatching (slot, drive);

    //  A disk went in. The shell wires the controller and lights the door from
    //  here rather than from the path that called Mount, so a command-line
    //  mount and a picker mount and a machine-switch remount all react alike.
    EmitBayChange (slot, drive, BayChange::Inserted);

    //  After the bay change, which points the drive at the new disk: reverse
    //  execution snapshots the machine here, and the drive's head state must
    //  already be what the guest will run on.
    m_bays.NotifyMediaChanged();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountRestored
//
//  Puts a disk saved in a machine state back in its bay: the image is built
//  from the bytes in the state, so the machine resumes with the disk it had
//  at the save. The bay has the file's path, which is where a later guest
//  write is flushed, and the file is watched from here like any mounted image.
//  A disk the bay had is retired without a flush; the caller flushes first
//  when the writes are needed.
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
//  A state without an identity gets the file's current one, and
//  hasUnflushedWrites is not used: nothing indicates whether the file changed.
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
    HRESULT        hr          = S_OK;
    HRESULT        hrRead      = S_OK;
    bool           isValid     = DiskBayTable::IsValidBay (slot, drive);
    bool           isCurrent   = true;
    bool           isUnwritten = hasUnflushedWrites && savedIdentity.recorded;
    ImageIdentity  identity;
    vector<Byte>   fileBytes;



    CBRAEx (isValid, E_INVALIDARG);

    {
        DiskBay &  entry = m_bays.GetBay (slot, drive);

        if (entry.mounted)
        {
            m_watches.EndWatching (slot, drive);
            RetireBay (entry);
        }
    }

    hr = MountFromBytes (slot, drive, path, fmt, bytes);
    CHR (hr);

    identity = m_files.ReadIdentity (path);

    if (savedIdentity.recorded && !savedIdentity.Matches (identity))
    {
        hrRead    = m_files.ReadImageFile (path, fileBytes);
        isCurrent = identity.recorded && SUCCEEDED (hrRead) && fileBytes == bytes;

        if (isCurrent)
        {
            isUnwritten = false;
        }
        else
        {
            identity = savedIdentity;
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
        m_changeMonitor.NoteExternalChange (path, ExternalChangeIntent::Unstated);
    }

    EmitBayChange (slot, drive, BayChange::Inserted);
    m_bays.NotifyMediaChanged();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSalvageOffered
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsSalvageOffered (int slot, int drive) const
{
    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return false;
    }

    return m_bays.GetBay (slot, drive).salvageOffered;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject
//
//  Auto-flush dirty before releasing. Honors FR-025.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::Eject (int slot, int drive)
{
    HRESULT   hr = S_OK;



    // An out-of-range bay and an empty one are both nothing to eject.
    if (DiskBayTable::IsValidBay (slot, drive) && m_bays.GetBay (slot, drive).mounted)
    {
        DiskBay &   entry = m_bays.GetBay (slot, drive);

        // Flush failures are reported to the user by FlushEntry itself; the
        // eject proceeds either way, because refusing to unmount would leave
        // the user with no way to get the disk out.
        hr = m_flusher.FlushEntry (entry, FlushMoment::Ejecting);
        IGNORE_RETURN_VALUE (hr, S_OK);

        //  EXCEPT WHEN THE FLUSH PUT A QUESTION UP, which it does only when
        //  the guest's version has nowhere to go and this eject is what would
        //  destroy it. The disk stays until the answer comes, and the answer
        //  finishes what this call started -- both of the answers it offers
        //  end with the drive empty, so nothing is stuck.
        if (entry.sharedState.IsEjectWhenAnswered())
        {
            return;
        }

        //  Before the path goes: the watch is keyed by the directory the
        //  image sits in, and there is no finding that from a cleared path.
        m_watches.EndWatching (slot, drive);

        //  Kept in memory while reverse execution may still put it back.
        RetireBay (entry);

        //  The disk left. Emitted after the bay is empty, so the handler that
        //  detaches the controller sees the post-eject state.
        EmitBayChange (slot, drive, BayChange::Ejected);

        m_bays.NotifyMediaChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Keeps every disk mounted and flushes every dirty image, so a soft reset
//  does not lose the guest's writes, unless the reverse-execution hold or a
//  replay is in force. Then the writes are machine state a step can still
//  change, and the files are left alone.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SoftReset()
{
    HRESULT   hr = m_flusher.FlushAllUnlessHeld();



    IGNORE_RETURN_VALUE (hr, S_OK);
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
//  GetImage / IsMounted / GetSourcePath
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * DiskImageStore::GetImage (int slot, int drive)
{
    // Null for a bad bay is the same answer as for an empty one: no image.
    return DiskBayTable::IsValidBay (slot, drive) ? m_bays.GetBay (slot, drive).image.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetViewerMediaId
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImageStore::GetViewerMediaId (int slot, int drive) const
{
    return DiskBayTable::IsValidBay (slot, drive) ? m_bays.GetBay (slot, drive).mediaId : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteStateRestored
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::NoteStateRestored (int slot, int drive)
{
    if (DiskBayTable::IsValidBay (slot, drive) && m_bays.GetBay (slot, drive).image != nullptr)
    {
        m_bays.GetBay (slot, drive).mediaId = m_bays.TakeNextMediaId();
        EmitBayChange (slot, drive, BayChange::Restored);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMounted
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsMounted (int slot, int drive) const
{
    return DiskBayTable::IsValidBay (slot, drive) && m_bays.GetBay (slot, drive).mounted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetDriveAttached (int slot, int drive, bool attached)
{
    if (DiskBayTable::IsValidBay (slot, drive))
    {
        m_detached[(size_t) slot][(size_t) drive] = !attached;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::IsDriveAttached (int slot, int drive) const
{
    return !DiskBayTable::IsValidBay (slot, drive) || !m_detached[(size_t) slot][(size_t) drive];
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSourcePath
//
////////////////////////////////////////////////////////////////////////////////

const string & DiskImageStore::GetSourcePath (int slot, int drive) const
{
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



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            const DiskBay &  entry = m_bays.GetBay (slot, drive);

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



    if (DiskBayTable::IsValidBay (slot, drive))
    {
        state = &m_bays.GetBay (slot, drive).sharedState;
    }

    return state;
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
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::EmitBayChange (int slot, int drive, BayChange change)
{
    if (slot >= 0 && slot < DiskBayTable::kSlotCount && drive >= 0 && drive < DiskBayTable::kDriveCount)
    {
        m_bays.GetBay (slot, drive).mediaId = m_bays.TakeNextMediaId();
    }

    if (m_hooks.bayChangeSink)
    {
        m_hooks.bayChangeSink (slot, drive, change);
    }

    return;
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
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::MountExternallyModifiedDisk (int slot, int drive, const vector<Byte> & bytes)
{
    HRESULT                  hr         = S_OK;
    DiskBay                & entry      = m_bays.GetBay (slot, drive);
    DiskFormat               format     = entry.format;
    HRESULT                  hrFormat   = S_OK;
    MountDiagnosis           ignored;
    SalvageAssessment        assessment;
    HRESULT                  hrAssess   = S_OK;
    bool                     usable     = false;
    unique_ptr<DiskImage>    loaded     = make_unique<DiskImage> ();
    DiskBay                  outgoing;



    //  Another program can write a 2IMG payload in a different format.
    hrFormat = DiskSourceFormat::ResolveFormat (entry.path, bytes, format, ignored);

    if (FAILED (hrFormat))
    {
        format = entry.format;
    }

    loaded->LoadFromBytes (format, bytes, entry.path);

    usable = loaded->IsLoaded();
    CBR (usable);

    //  Kept whole: a write still open on a flux track goes into the outgoing
    //  disk before its contents move to the copy kept for history.
    if (m_isRetaining)
    {
        entry.image->CommitPendingWrite();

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

        RetireBay (outgoing);
    }

    //  THE CONTENTS MOVE, THE OBJECT STAYS. The controller holds a raw pointer
    //  to this DiskImage -- SetExternalDisk hands one over at mount -- so
    //  replacing the unique_ptr would leave the drive reading freed memory the
    //  instant a disk was reloaded. Assigning through keeps the address the
    //  drive was given.
    *entry.image = std::move (*loaded);
    entry.format = format;

    //  The identity is refreshed from the file the bytes came from, so the
    //  swap does not immediately look like another external change.
    entry.sharedState.SetIdentity (m_files.ReadIdentity (entry.path));
    entry.mediaId = m_bays.TakeNextMediaId();

    hrAssess             = m_salvager.AssessSalvage (slot, drive, assessment);
    entry.salvageOffered = SUCCEEDED (hrAssess) && assessment.isOffered;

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
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::RepointBayToFile (int slot, int drive, const string & newPath)
{
    HRESULT  hr     = S_OK;
    bool     usable = DiskBayTable::IsValidBay (slot, drive) && !newPath.empty();
    string   oldPath;



    CBR (usable);

    {
        DiskBay &  entry = m_bays.GetBay (slot, drive);

        CBR (entry.mounted && entry.image != nullptr);

        //  Before the path moves, while EndWatching can still tell which
        //  directory this bay was using.
        m_watches.EndWatching (slot, drive);

        oldPath    = entry.path;
        entry.path = newPath;

        //  A fresh identity for the new file, and nothing pending against the
        //  old one. Mount is what records both.
        entry.sharedState.Mount (m_files.ReadIdentity (newPath));

        m_watches.BeginWatching (slot, drive);
    }

    if (m_hooks.repointSink)
    {
        m_hooks.repointSink (slot, drive, oldPath, newPath);
    }

Error:
    return hr;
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
        DiskBay &  entry = m_bays.GetBay (slot, drive);

        m_watches.EndWatching (slot, drive);

        RetireBay (entry);
    }

    //  A file that vanished empties the drive the same as a user eject, and
    //  the door and its sound follow the same way.
    EmitBayChange (slot, drive, BayChange::Ejected);

    m_bays.NotifyMediaChanged();

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasUnsavedWrites
//
//  Whether any mounted disk has writes its file does not.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::HasUnsavedWrites() const
{
    return CountUnsavedDisks() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CountUnsavedDisks
//
//  How many mounted disks have writes their files do not.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImageStore::CountUnsavedDisks() const
{
    int  count = 0;
    int  slot  = 0;
    int  drive = 0;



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
    return m_flusher.FlushAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiscardHeldWrites
//
//  Reloads every bay that has unsaved writes from its file, through the same
//  swap a changed file takes, so nothing is flushed on the way. A bay whose
//  file cannot be read keeps its writes and the first failure is returned.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::DiscardHeldWrites()
{
    HRESULT       hr      = S_OK;
    HRESULT       hrFirst = S_OK;
    int           slot    = 0;
    int           drive   = 0;
    vector<Byte>  bytes;



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            DiskBay &  entry = m_bays.GetBay (slot, drive);

            if (!entry.mounted || entry.image == nullptr || !entry.image->IsDirty() || entry.path.empty())
            {
                continue;
            }

            hr = m_files.ReadImageFile (entry.path, bytes);

            if (SUCCEEDED (hr))
            {
                hr = MountExternallyModifiedDisk (slot, drive, bytes);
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
    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return 0;
    }

    {
        const DiskBay &  entry = m_bays.GetBay (slot, drive);

        return (entry.mounted && entry.image != nullptr) ? entry.image->GetImageId() : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMediaRetention
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::SetMediaRetention (bool isOn)
{
    m_isRetaining = isOn;

    if (!isOn)
    {
        m_retained.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CanSeatMedia
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImageStore::CanSeatMedia (int slot, int drive, uint64_t mediaId) const
{
    bool  canSeat = false;



    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return false;
    }

    canSeat = mediaId == 0 || GetMediaId (slot, drive) == mediaId;

    for (const DiskBay & kept : m_retained)
    {
        canSeat = canSeat || kept.image->GetImageId() == mediaId;
    }

    return canSeat;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SeatMedia
//
//  Puts the kept disk with mediaId in the bay, keeping whatever the bay had,
//  or empties the bay for zero. Used to load a machine snapshot, so it flushes
//  nothing and reports no bay change: the disks move back to where they were,
//  with the writes they had, and nothing about the files changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageStore::SeatMedia (int slot, int drive, uint64_t mediaId, bool & outChanged)
{
    HRESULT  hr      = S_OK;
    bool     canSeat = CanSeatMedia (slot, drive, mediaId);
    size_t   index   = 0;
    DiskBay  kept;



    outChanged = false;

    CBREx (canSeat, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    BAIL_OUT_IF (GetMediaId (slot, drive) == mediaId, S_OK);

    {
        DiskBay &  entry = m_bays.GetBay (slot, drive);

        if (entry.mounted)
        {
            m_watches.EndWatching (slot, drive);
            RetireBay (entry);
        }

        outChanged = true;

        BAIL_OUT_IF (mediaId == 0, S_OK);

        while (m_retained[index].image->GetImageId() != mediaId)
        {
            index++;
        }

        kept = std::move (m_retained[index]);
        m_retained.erase (m_retained.begin() + static_cast<ptrdiff_t> (index));

        entry.image          = std::move (kept.image);
        entry.path           = kept.path;
        entry.format         = kept.format;
        entry.mounted        = true;
        entry.salvageOffered = kept.salvageOffered;
        entry.sharedState    = kept.sharedState;

        m_watches.BeginWatching (slot, drive);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportSeatedMedia
//
//  SeatMedia emits no bay change, which suits a step through history. When
//  the shell's drives have to match the seated disks, as after a state load
//  that failed, the caller emits the change here: an eject for a bay left
//  empty, and an insert for a bay with a disk it did not have before, as a
//  mount over an occupied bay emits.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::ReportSeatedMedia (
    int       slot,
    int       drive,
    uint64_t  previousMediaId)
{
    uint64_t  mediaId = GetMediaId (slot, drive);



    if (!DiskBayTable::IsValidBay (slot, drive) || mediaId == previousMediaId)
    {
        return;
    }

    EmitBayChange (slot, drive, (mediaId == 0) ? BayChange::Ejected : BayChange::Inserted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PruneRetainedMedia
//
//  A disk that left its bay before the oldest snapshot is in none of them,
//  so nothing can put it back. One that left at the oldest snapshot's
//  position can still be in it: a changed file is taken up from the drive's
//  tick, partway through an instruction and before the position counts that
//  instruction, so the disk it replaces leaves at the position of the
//  snapshot taken at the instruction's start.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::PruneRetainedMedia (uint64_t oldestPosition)
{
    std::erase_if (m_retained, [oldestPosition] (const DiskBay & kept) { return kept.retiredAt < oldestPosition; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RetireBay
//
//  Empties a bay. With retention on, its disk is kept with everything the bay
//  knew about it, stamped with the position it left at.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageStore::RetireBay (DiskBay & entry)
{
    DiskBay  kept;



    if (m_isRetaining && entry.image != nullptr)
    {
        kept.image          = std::move (entry.image);
        kept.path           = entry.path;
        kept.format         = entry.format;
        kept.mounted        = true;
        kept.salvageOffered = entry.salvageOffered;
        kept.sharedState    = entry.sharedState;
        kept.retiredAt      = (m_positionSource != nullptr) ? *m_positionSource : 0;

        m_retained.push_back (std::move (kept));
    }

    entry.image.reset();
    entry.path.clear();
    entry.mounted        = false;
    entry.salvageOffered = false;
    entry.sharedState.Eject();
}
