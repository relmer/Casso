#include "Pch.h"

#include "Shell/ImageChangeMonitor.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedImageLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ImageChangeMonitor::Check
//
////////////////////////////////////////////////////////////////////////////////

void ImageChangeMonitor::Check (int64_t nowMs)
{
    if (nowMs < m_nextMs)
    {
        return;
    }

    m_nextMs = nowMs + kPollMs;

    m_storage.VisitImageDrives ([this, nowMs] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
    {
        CheckDrive (drive, isHardDisk, slot, index, nowMs);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageChangeMonitor::CheckDrive
//
//  A file that changes again starts the wait again. One that another program
//  has open is left until it is closed. A file that is back as it was, or a
//  disk that isn't on it now, ends the change.
//
////////////////////////////////////////////////////////////////////////////////

void ImageChangeMonitor::CheckDrive (ISavedImageDrive & drive, bool isHardDisk, int slot, int index, int64_t nowMs)
{
    IDiskFileIo  & fileIo    = m_storage.GetBlockMediaFileIo();
    bool           isWatched = drive.HasImage() && !drive.IsInMemory() && (!m_isPendingOnly || drive.HasPendingWrites());
    bool           isChanged = isWatched && drive.HasChangedOnHost();
    Change         now;
    std::string    host;
    HRESULT        hr        = S_OK;



    auto  found = std::find_if (m_changes.begin(), m_changes.end(), [isHardDisk, slot, index] (const Change & change)
    {
        return change.isHardDisk == isHardDisk && change.slot == slot && change.drive == index;
    });

    if (!isChanged)
    {
        if (found != m_changes.end())
        {
            m_changes.erase (found);
        }

        return;
    }

    now.isHardDisk = isHardDisk;
    now.slot       = slot;
    now.drive      = index;
    now.path       = drive.GetImagePath();
    now.sinceMs    = nowMs;

    host        = now.path.substr (0, now.path.find (ContainerPath::kPathSeparator));
    hr          = fileIo.Stat (host, now.stamp);
    now.hasFile = SUCCEEDED (hr);

    if (found == m_changes.end())
    {
        m_changes.push_back (std::move (now));
        return;
    }

    if (found->path               != now.path               || found->hasFile            != now.hasFile ||
        found->stamp.sizeBytes    != now.stamp.sizeBytes    || found->stamp.modifiedUnix != now.stamp.modifiedUnix)
    {
        *found = std::move (now);
        return;
    }

    if (!found->isReported && nowMs - found->sinceMs >= kSettleMs && !fileIo.IsHeldByAnotherProcess (host))
    {
        found->isReported = true;
        Report (drive, *found);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageChangeMonitor::Report
//
//  With its file gone, the disk is on it, so it goes on from there if the file
//  comes back. A disk that wasn't all in memory before the change can't be
//  compared to the file, since the rest is read from the changed one.
//
//  Moving a 3.5-inch disk to memory flushes its tracks, which changes the
//  drive's state, so history takes a boundary keyframe after it.
//
////////////////////////////////////////////////////////////////////////////////

void ImageChangeMonitor::Report (ISavedImageDrive & drive, const Change & change)
{
    bool           hasPending = drive.HasPendingWrites();
    bool           isWhole    = drive.IsWhole();
    HRESULT        hr         = S_OK;
    RestoredImage  image;



    image.isHardDisk = change.isHardDisk;
    image.slot       = change.slot;
    image.drive      = change.drive;
    image.path       = change.path;
    image.found      = ChangeFound::WhileRunning;

    if (!change.hasFile)
    {
        image.file       = RestoredImageFile::Unavailable;
        image.isInMemory = true;
    }
    else
    {
        hr = drive.MoveToMemory (m_storage.GetBlockMediaFileIo());

        if (SUCCEEDED (hr) && isWhole)
        {
            SavedImageLoader::ReturnToFile (m_storage, drive, hasPending, image);
        }
        else
        {
            image.file = RestoredImageFile::Changed;
        }

        if (SUCCEEDED (hr) && !isWhole)
        {
            SavedImageLoader::SaveBeside (m_storage, drive, hasPending, image);
        }

        m_storage.NotifyImageChanged();
    }

    m_storage.MatchHardDiskImages();

    if (image.file != RestoredImageFile::Same)
    {
        m_storage.ReportImage (image);
    }
}





