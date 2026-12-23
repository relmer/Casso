#include "Pch.h"

#include "Devices/Disk/FloppyDiskHistory.h"
#include "Devices/Disk/MountedImageState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyDiskHistory::Observe
//
//  Records the disk now in a drive. An empty path is an empty drive and
//  changes nothing, so an eject followed by an insert counts as a swap. The
//  same disk again, as a machine switch remounts it, changes nothing either.
//
////////////////////////////////////////////////////////////////////////////////

void FloppyDiskHistory::Observe (int slot, int drive, const std::string & path)
{
    Entry  & entry = m_entries[{ slot, drive }];



    if (path.empty() || MountedImageState::IsSamePath (entry.current, path))
    {
        return;
    }

    if (!entry.current.empty())
    {
        entry.previous = entry.current;
    }

    entry.current = path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyDiskHistory::GetSwapCandidate
//
//  The most recent disk seen in the drive that is not in it now: the one
//  before the mounted disk, or with the drive empty, the last one it had.
//  Empty when there is none.
//
////////////////////////////////////////////////////////////////////////////////

std::string FloppyDiskHistory::GetSwapCandidate (int slot, int drive, const std::string & mountedPath) const
{
    auto  it = m_entries.find ({ slot, drive });



    if (it == m_entries.end())
    {
        return std::string();
    }

    if (mountedPath.empty())
    {
        return it->second.current;
    }

    if (MountedImageState::IsSamePath (it->second.current, mountedPath))
    {
        return it->second.previous;
    }

    return it->second.current;
}
