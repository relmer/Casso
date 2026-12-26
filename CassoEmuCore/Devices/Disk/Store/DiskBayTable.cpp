#include "Pch.h"

#include "Devices/Disk/Store/DiskBayTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::DiskBayTable
//
////////////////////////////////////////////////////////////////////////////////

DiskBayTable::DiskBayTable()
{
    int  slot  = 0;
    int  drive = 0;



    //  Each entry learns where it lives, once, so anything holding one can
    //  name the drive without being told.
    for (slot = 0; slot < kSlotCount; slot++)
    {
        for (drive = 0; drive < kDriveCount; drive++)
        {
            m_bays[slot][drive].slot  = slot;
            m_bays[slot][drive].drive = drive;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBay
//
////////////////////////////////////////////////////////////////////////////////

DiskBay & DiskBayTable::GetBay (int slot, int drive)
{
    return m_bays[slot][drive];
}


const DiskBay & DiskBayTable::GetBay (int slot, int drive) const
{
    return m_bays[slot][drive];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::IsFileInAnotherBay
//
//  Whether some OTHER bay is already reading and writing this file.
//
//  EVERY SLOT, NOT JUST THIS ONE. Two controllers are as capable of holding one
//  file between them as two drives on one controller are, and the damage is
//  identical.
//
//  A BAY WITH NO PATH IS NOT A MATCH. An empty bay and a bay built from bytes
//  that never came off disk both carry nothing to compare, and an empty string
//  matches another empty string.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBayTable::IsFileInAnotherBay (
    const string  & path,
    int             exceptSlot,
    int             exceptDrive,
    int           & outSlot,
    int           & outDrive) const
{
    int   slot  = 0;
    int   drive = 0;
    bool  found = false;



    outSlot  = -1;
    outDrive = -1;

    if (path.empty())
    {
        return false;
    }

    for (slot = 0; slot < kSlotCount && !found; slot++)
    {
        for (drive = 0; drive < kDriveCount && !found; drive++)
        {
            const DiskBay &  other = m_bays[slot][drive];

            if (slot == exceptSlot && drive == exceptDrive)
            {
                continue;
            }

            if (other.mounted && MountedImageState::IsSamePath (other.path, path))
            {
                outSlot  = slot;
                outDrive = drive;
                found    = true;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsValidBay
//
//  Whether (slot, drive) names a real bay. The one place the fixed array's
//  bounds are stated, so an accessor cannot get the check subtly wrong.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBayTable::IsValidBay (int slot, int drive)
{
    return slot  >= 0 && slot  < kSlotCount
        && drive >= 0 && drive < kDriveCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::IsDirectoryInAnotherBay
//
//  Whether a bay other than (exceptSlot, exceptDrive) has a disk mounted from
//  `directory`.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBayTable::IsDirectoryInAnotherBay (const string & directory, int exceptSlot, int exceptDrive) const
{
    bool  stillUsed  = false;
    int   otherSlot  = 0;
    int   otherDrive = 0;



    for (otherSlot = 0; otherSlot < kSlotCount; otherSlot++)
    {
        for (otherDrive = 0; otherDrive < kDriveCount; otherDrive++)
        {
            bool  isSelf = (otherSlot == exceptSlot && otherDrive == exceptDrive);

            if (!isSelf && m_bays[otherSlot][otherDrive].mounted)
            {
                string  other = MountedImageState::GetDirectory (m_bays[otherSlot][otherDrive].path);

                stillUsed = stillUsed || MountedImageState::IsSamePath (other, directory);
            }
        }
    }

    return stillUsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::TakeNextMediaId
//
//  A media id no bay has had before in this session.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskBayTable::TakeNextMediaId()
{
    return ++m_lastMediaId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NotifyMediaChanged
//
////////////////////////////////////////////////////////////////////////////////

void DiskBayTable::NotifyMediaChanged() const
{
    if (m_mediaChangeListener && !m_isReplaying)
    {
        m_mediaChangeListener();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::FindBay
//
////////////////////////////////////////////////////////////////////////////////

DiskBay * DiskBayTable::FindBay (int slot, int drive, uint64_t imageId)
{
    DiskBay  & bay = m_bays[slot][drive];



    if (bay.mounted && bay.image != nullptr && bay.image->GetImageId() == imageId)
    {
        return &bay;
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::FindImage
//
////////////////////////////////////////////////////////////////////////////////

DiskBay * DiskBayTable::FindImage (uint64_t imageId)
{
    DiskBay  * found = nullptr;
    int        slot  = 0;
    int        drive = 0;



    for (slot = 0; slot < kSlotCount && found == nullptr; slot++)
    {
        for (drive = 0; drive < kDriveCount && found == nullptr; drive++)
        {
            found = FindBay (slot, drive, imageId);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::SetUserWriteProtectFlag
//
//  The user's write-protect setting on the mounted image. Nothing is saved:
//  unsaved writes remain in the image when the setting turns on.
//
////////////////////////////////////////////////////////////////////////////////

void DiskBayTable::SetUserWriteProtectFlag (int slot, int drive, bool isProtected)
{
    if (IsValidBay (slot, drive) && m_bays[slot][drive].image != nullptr)
    {
        m_bays[slot][drive].image->SetUserWriteProtected (isProtected);
        MarkStatusChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::SetFileWriteProtect
//
//  The backing file's read-only and permission state on the mounted image.
//  Returns whether the state is a new one. The guest's next write goes to the
//  disk or not by it, so reverse execution needs a new state in its history as
//  a media change.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBayTable::SetFileWriteProtect (int slot, int drive, bool isReadOnly, bool hasNoPermission)
{
    WriteProtectInfo  before;
    bool              hasImage = IsValidBay (slot, drive) && m_bays[slot][drive].image != nullptr;
    bool              isNew    = false;



    if (hasImage)
    {
        before = m_bays[slot][drive].image->GetWriteProtectInfo();
        isNew  = before.readOnlyFile != isReadOnly || before.noPermission != hasNoPermission;

        m_bays[slot][drive].image->SetFileWriteProtect (isReadOnly, hasNoPermission);
        MarkStatusChanged();
    }

    return isNew;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::GetMountedImageId
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskBayTable::GetMountedImageId (int slot, int drive) const
{
    uint64_t  imageId = 0;



    if (IsValidBay (slot, drive))
    {
        const DiskBay  & bay = m_bays[slot][drive];

        if (bay.mounted && bay.image != nullptr)
        {
            imageId = bay.image->GetImageId();
        }
    }

    return imageId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::SetDriveAttached
//
//  A drive's connector on a card, or the //c's disk port, with or without a
//  drive on it. Mounts read the flags on the CPU thread and the shell writes
//  them, so they are atomic.
//
////////////////////////////////////////////////////////////////////////////////

void DiskBayTable::SetDriveAttached (int slot, int drive, bool attached)
{
    if (IsValidBay (slot, drive))
    {
        m_detached[(size_t) slot][(size_t) drive] = !attached;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBayTable::IsDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBayTable::IsDriveAttached (int slot, int drive) const
{
    return !IsValidBay (slot, drive) || !m_detached[(size_t) slot][(size_t) drive];
}
