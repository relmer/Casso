#include "Pch.h"

#include "DriveStatus.h"


static const BayStatus         s_kEmptyBay;
static const DriveActivity     s_kNoActivity;
static const Floppy35Status    s_kNoFloppy35;
static const Floppy35Activity  s_kNoFloppy35Activity;
static const HardDiskStatus    s_kNoHardDisk;
static const HardDiskActivity  s_kNoHardDiskActivity;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStatus
//
////////////////////////////////////////////////////////////////////////////////

DriveStatus::DriveStatus() :
    m_bays       (std::make_shared<const BayTable>()),
    m_floppies35 (std::make_shared<const Floppy35Table>()),
    m_hardDisks  (std::make_shared<const HardDiskTable>())
{
}


DriveStatus::DriveStatus (
    uint64_t                               sequence,
    uint64_t                               bayGeneration,
    std::shared_ptr<const BayTable>        bays,
    bool                                   hasController,
    const ActivityTable                  & activity,
    std::shared_ptr<const Floppy35Table>   floppies35,
    const std::vector<Floppy35Activity>  & floppy35Activity,
    std::shared_ptr<const HardDiskTable>   hardDisks,
    const std::vector<HardDiskActivity>  & hardDiskActivity) :
    m_sequence         (sequence),
    m_bayGeneration    (bayGeneration),
    m_bays             (std::move (bays)),
    m_hasController    (hasController),
    m_activity         (activity),
    m_floppies35       (std::move (floppies35)),
    m_floppy35Activity (floppy35Activity),
    m_hardDisks        (std::move (hardDisks)),
    m_hardDiskActivity (hardDiskActivity)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBay
//
//  An empty bay for a slot or drive out of range.
//
////////////////////////////////////////////////////////////////////////////////

const BayStatus & DriveStatus::GetBay (int slot, int drive) const
{
    bool  isValid = slot  >= 0 && slot  < DiskBayTable::kSlotCount &&
                    drive >= 0 && drive < DiskBayTable::kDriveCount;



    return isValid ? (*m_bays)[slot * DiskBayTable::kDriveCount + drive] : s_kEmptyBay;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetActivity
//
//  No activity for a slot or drive out of range, or a slot with no card.
//
////////////////////////////////////////////////////////////////////////////////

const DriveActivity & DriveStatus::GetActivity (int slot, int drive) const
{
    bool  isValid = slot  >= 0 && slot  < DiskBayTable::kSlotCount &&
                    drive >= 0 && drive < DiskBayTable::kDriveCount;



    return isValid ? m_activity[slot * DiskBayTable::kDriveCount + drive] : s_kNoActivity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindFloppy35
//
//  The index of a 3.5-inch drive in both lists, or the size of the list for
//  an address with no drive.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveStatus::FindFloppy35 (int slot, int drive) const
{
    size_t  index = 0;



    while (index < m_floppies35->size() && ((*m_floppies35)[index].slot != slot || (*m_floppies35)[index].drive != drive))
    {
        index++;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFloppy35
//
////////////////////////////////////////////////////////////////////////////////

const Floppy35Status & DriveStatus::GetFloppy35 (int slot, int drive) const
{
    size_t  index = FindFloppy35 (slot, drive);



    return (index < m_floppies35->size()) ? (*m_floppies35)[index] : s_kNoFloppy35;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFloppy35Activity
//
////////////////////////////////////////////////////////////////////////////////

const Floppy35Activity & DriveStatus::GetFloppy35Activity (int slot, int drive) const
{
    size_t  index = FindFloppy35 (slot, drive);



    return (index < m_floppy35Activity.size()) ? m_floppy35Activity[index] : s_kNoFloppy35Activity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindHardDisk
//
//  The index of a hard disk in both lists, or the size of the list for an
//  address with no drive.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveStatus::FindHardDisk (int slot, int drive) const
{
    size_t  index = 0;



    while (index < m_hardDisks->size() && ((*m_hardDisks)[index].slot != slot || (*m_hardDisks)[index].drive != drive))
    {
        index++;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHardDisk
//
////////////////////////////////////////////////////////////////////////////////

const HardDiskStatus & DriveStatus::GetHardDisk (int slot, int drive) const
{
    size_t  index = FindHardDisk (slot, drive);



    return (index < m_hardDisks->size()) ? (*m_hardDisks)[index] : s_kNoHardDisk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHardDiskActivity
//
////////////////////////////////////////////////////////////////////////////////

const HardDiskActivity & DriveStatus::GetHardDiskActivity (int slot, int drive) const
{
    size_t  index = FindHardDisk (slot, drive);



    return (index < m_hardDiskActivity.size()) ? m_hardDiskActivity[index] : s_kNoHardDiskActivity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMountedSources
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DiskImageStore::MountedSource> DriveStatus::GetMountedSources() const
{
    std::vector<DiskImageStore::MountedSource>  sources;
    int                                         slot  = 0;
    int                                         drive = 0;



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            const BayStatus &  bay = GetBay (slot, drive);

            if (bay.isMounted && !bay.path.empty())
            {
                sources.push_back ({ bay.path, slot, drive });
            }
        }
    }

    return sources;
}