#include "Pch.h"

#include "Devices/Disk/Store/ChangeInbox.h"

#include "Devices/Disk/Store/DiskBayTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChangeInbox::Note
//
//  A path that no bay has is not an error. A directory watch reports every
//  file under it, and an intent can be stated for an image that isn't mounted.
//
////////////////////////////////////////////////////////////////////////////////

void ChangeInbox::Note (const string & path, int64_t atMs, ExternalChangeIntent intent, bool isFromCassoExplorer)
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_noted[path] = NotedChange { atMs, intent, isFromCassoExplorer };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangeInbox::Drain
//
//  Only mounted bays match; a retained disk is not in a bay, so no bay's record
//  changes for it. The lock is taken only to swap the inbox, so a watcher
//  thread is never blocked by a bay.
//
////////////////////////////////////////////////////////////////////////////////

void ChangeInbox::Drain (DiskBayTable & bays)
{
    {
        std::lock_guard<std::mutex>  lock (m_mutex);



        m_drained.swap (m_noted);
    }

    for (const auto & [path, change] : m_drained)
    {
        for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                DiskBay  & entry = bays.GetBay (slot, drive);



                if (entry.mounted && MountedImageState::IsSamePath (entry.path, path))
                {
                    entry.sharedState.NoteChange (change.atMs, change.intent, change.isFromCassoExplorer);
                }
            }
        }
    }

    m_drained.clear();
}
