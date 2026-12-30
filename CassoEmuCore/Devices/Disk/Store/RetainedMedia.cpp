#include "Pch.h"

#include "Devices/Disk/Store/RetainedMedia.h"
#include "Devices/Disk/Store/BayWatchRegistry.h"
#include "Devices/Disk/Store/DiskBayTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetMediaRetention
//
////////////////////////////////////////////////////////////////////////////////

void RetainedMedia::SetMediaRetention (bool isOn)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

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

bool RetainedMedia::CanSeatMedia (int slot, int drive, uint64_t mediaId) const
{
    bool  canSeat = false;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!DiskBayTable::IsValidBay (slot, drive))
    {
        return false;
    }

    canSeat = mediaId == 0 || m_bays.GetMountedImageId (slot, drive) == mediaId;

    for (const Entry & kept : m_retained)
    {
        canSeat = canSeat || kept.image->GetImageId() == mediaId;
    }

    return canSeat;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SeatMedia
//
//  Puts the kept disk with mediaId in the bay, keeping whatever the bay held,
//  or empties the bay for zero. Used to load a machine snapshot, so it flushes
//  nothing and reports no bay change: the disks move back to where they were,
//  with the writes they had, and nothing about the files changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RetainedMedia::SeatMedia (int slot, int drive, uint64_t mediaId, bool & outChanged)
{
    HRESULT  hr      = S_OK;
    bool     canSeat = CanSeatMedia (slot, drive, mediaId);
    size_t   index   = 0;
    Entry    kept;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    outChanged = false;

    CBREx (canSeat, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    BAIL_OUT_IF (m_bays.GetMountedImageId (slot, drive) == mediaId, S_OK);

    {
        Entry &  entry = m_bays.GetBay (slot, drive);

        if (entry.mounted)
        {
            m_watches.EndWatching (slot, drive);
            RetireBay (entry);
            entry.removedPath.clear();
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

        m_bays.MarkStatusChanged();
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
//  empty, and an insert for a bay holding a disk it did not hold before, as
//  a mount over an occupied bay emits.
//
////////////////////////////////////////////////////////////////////////////////

void RetainedMedia::ReportSeatedMedia (
    int       slot,
    int       drive,
    uint64_t  previousMediaId)
{
    uint64_t  mediaId = m_bays.GetMountedImageId (slot, drive);



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    if (!DiskBayTable::IsValidBay (slot, drive) || mediaId == previousMediaId)
    {
        return;
    }

    m_events.EmitBayChange (slot, drive, (mediaId == 0) ? BayChange::Ejected : BayChange::Inserted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteFileWritten
//
////////////////////////////////////////////////////////////////////////////////

void RetainedMedia::NoteFileWritten (const string & path, uint64_t mediaId, const ImageIdentity & identity)
{
    int  slot  = 0;
    int  drive = 0;



    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            NoteNewerFile (m_bays.GetBay (slot, drive), path, mediaId, identity);
        }
    }

    for (Entry & kept : m_retained)
    {
        NoteNewerFile (kept, path, mediaId, identity);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteNewerFile
//
////////////////////////////////////////////////////////////////////////////////

void RetainedMedia::NoteNewerFile (Entry & entry, const string & path, uint64_t mediaId, const ImageIdentity & identity)
{
    if (entry.mounted && entry.image != nullptr && MountedImageState::IsSamePath (entry.path, path))
    {
        entry.sharedState.SetIdentity (identity);

        if (entry.image->GetImageId() != mediaId)
        {
            entry.sharedState.SetFileNewer (true);
        }
    }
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

void RetainedMedia::PruneRetainedMedia (uint64_t oldestPosition)
{
    ASSERT_THREAD_OWNERSHIP (m_bays.GetOwnership());

    std::erase_if (m_retained, [oldestPosition] (const Entry & kept) { return kept.retiredAt < oldestPosition; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RetireBay
//
//  Empties a bay. With retention on, its disk and the bay's state for it move
//  to the retained list, stamped with the position at which the bay was
//  emptied, or, for a disk an eject took out before its save, the position at
//  which it came out of the drive.
//
////////////////////////////////////////////////////////////////////////////////

void RetainedMedia::RetireBay (Entry & entry)
{
    Entry  kept;



    //  A drive partway through a write has a pointer to the image, and would
    //  finish the write after the image is freed.
    if (entry.image != nullptr)
    {
        entry.image->EndPendingWrite();
    }

    if (m_isRetaining && entry.image != nullptr)
    {
        kept.image          = std::move (entry.image);
        kept.path           = entry.path;
        kept.format         = entry.format;
        kept.mounted        = true;
        kept.salvageOffered = entry.salvageOffered;
        kept.sharedState    = entry.sharedState;
        kept.retiredAt      = entry.isOutOfDrive ? entry.outOfDriveAt : GetPosition();

        //  Put back by reverse execution, the disk has no dialog up for it,
        //  so no question goes with it, and no name its next copy would
        //  replace.
        kept.sharedState.ClearQuestion();

        m_retained.push_back (std::move (kept));
    }

    entry.image.reset();
    entry.removedPath    = std::exchange (entry.path, string());
    entry.mounted        = false;
    entry.salvageOffered = false;
    entry.isOutOfDrive   = false;
    entry.isEjecting     = false;
    entry.sharedState.Eject();

    m_bays.MarkStatusChanged();
}
