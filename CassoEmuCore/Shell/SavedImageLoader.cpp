#include "Pch.h"

#include "Shell/SavedImageLoader.h"
#include "Shell/StateSaveProgress.h"

#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/PackedImage.h"
#include "Shell/MachineStorage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::SavedImageLoader
//
////////////////////////////////////////////////////////////////////////////////

SavedImageLoader::SavedImageLoader (MachineStorage & storage, const std::vector<SavedImage> & images) :
    m_storage (storage),
    m_images  (images)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Collect
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SavedImageLoader::Collect (MachineStorage & storage, std::vector<SavedImage> & outImages, std::string & outUnread, StateSaveProgress * progress)
{
    HRESULT  hr    = S_OK;
    int      count = 0;



    outImages.clear();
    outUnread.clear();

    storage.VisitImageDrives ([&count] (ISavedImageDrive & drive, bool, int, int) { count += drive.HasImage() ? 1 : 0; });

    if (progress != nullptr)
    {
        progress->SetImages (count);
    }

    storage.VisitImageDrives ([&hr, &outImages, &outUnread, progress] (ISavedImageDrive & drive, bool, int slot, int index)
    {
        SavedImage  image;



        if (FAILED (hr) || !drive.HasImage())
        {
            return;
        }

        image.slot  = slot;
        image.drive = index;
        hr          = drive.SaveImage (image);

        outImages.push_back (std::move (image));

        if (FAILED (hr))
        {
            outUnread = drive.GetImagePath();
        }

        if (progress != nullptr)
        {
            progress->AddImage();
        }
    });

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Prepare
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SavedImageLoader::Prepare()
{
    HRESULT             hr    = S_OK;
    ISavedImageDrive  * found = nullptr;



    for (const SavedImage & image : m_images)
    {
        std::vector<Byte>  content;



        found = nullptr;

        m_storage.VisitImageDrives ([&found, &image] (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)
        {
            if (isHardDisk == (image.kind == SavedImageKind::HardDisk) && slot == image.slot && index == image.drive)
            {
                found = &drive;
            }
        });

        CBRAEx (found != nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = image.image->Unpack (content);
        CHR (hr);

        m_drives.push_back   (found);
        m_contents.push_back (std::make_shared<const std::vector<Byte>> (std::move (content)));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Flush
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SavedImageLoader::Flush (std::string & outUnsaved)
{
    std::vector<MachineStorage::UnsavedImage>  unsaved;
    HRESULT                                    hr      = m_storage.FlushImages (ImageFlush::Whole, unsaved);



    outUnsaved = unsaved.empty() ? std::string() : unsaved.front().path;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Mount
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SavedImageLoader::Mount()
{
    HRESULT  hr = S_OK;



    m_storage.VisitImageDrives ([this] (ISavedImageDrive & drive, bool, int, int)
    {
        if (drive.HasImage() && !drive.IsInMemory())
        {
            m_filesBefore.push_back (drive.GetImagePath());
        }

        drive.BeginRestore();
    });

    for (size_t i = 0; i < m_images.size(); i++)
    {
        hr = m_drives[i]->MountSaved (m_images[i], std::move (m_contents[i]));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Undo
//
////////////////////////////////////////////////////////////////////////////////

void SavedImageLoader::Undo()
{
    m_storage.VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { drive.UndoRestore(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Finish
//
//  Every drive releases its earlier file first, since a disk can be in one
//  drive now and in another in the state.
//
////////////////////////////////////////////////////////////////////////////////

void SavedImageLoader::Finish (std::vector<RestoredImage> & outRestored)
{
    outRestored.clear();

    m_storage.VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { drive.CommitRestore(); });
    m_storage.NoteAllImagesChanged();

    for (size_t i = 0; i < m_images.size(); i++)
    {
        RestoredImage  restored;

        restored.isHardDisk = m_images[i].kind == SavedImageKind::HardDisk;
        restored.slot       = m_images[i].slot;
        restored.drive      = m_images[i].drive;
        restored.path       = m_images[i].path;

        if (IsKeptInMemory (restored.path))
        {
            m_drives[i]->KeepInMemory (m_storage.GetBlockMediaFileIo());
            restored.isInMemory = true;
        }
        else
        {
            ReturnToFile (m_storage, *m_drives[i], m_images[i].hasUnflushedWrites, restored);
        }

        outRestored.push_back (std::move (restored));
    }

    m_storage.MatchHardDiskImages();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::IsKeptInMemory
//
//  A temporary machine doesn't open a file that only the state has, so it
//  can't write to a disk that another Casso has in a drive.
//
////////////////////////////////////////////////////////////////////////////////

bool SavedImageLoader::IsKeptInMemory (const std::string & path) const
{
    bool  wasInDrive = std::any_of (m_filesBefore.begin(), m_filesBefore.end(), [&path] (const std::string & before)
    {
        return MountedImageState::IsSamePath (before, path);
    });



    return m_storage.IsTemporary() && !wasInDrive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::ReturnToFile
//
//  A disk with writes that its file doesn't have is saved to a new file when
//  the first one changed or is gone. When that file can't be written either,
//  or the first one is read-only, the disk stays in memory.
//
////////////////////////////////////////////////////////////////////////////////

void SavedImageLoader::ReturnToFile (MachineStorage & storage, ISavedImageDrive & drive, bool hasUnflushedWrites, RestoredImage & restored)
{
    IDiskFileIo  & fileIo   = storage.GetBlockMediaFileIo();
    HRESULT        hr       = drive.ReturnSavedToFile (fileIo, storage.ProbeBlockMedia (restored.path), hasUnflushedWrites);
    bool           isLocked = hr == HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT);



    if (SUCCEEDED (hr))
    {
        return;
    }

    restored.file = (hr == STG_E_NOTCURRENT) ? RestoredImageFile::Changed : RestoredImageFile::Unavailable;

    SaveBeside (storage, drive, hasUnflushedWrites && !isLocked, restored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::SaveBeside
//
////////////////////////////////////////////////////////////////////////////////

void SavedImageLoader::SaveBeside (MachineStorage & storage, ISavedImageDrive & drive, bool hasUnflushedWrites, RestoredImage & restored)
{
    HRESULT  hr = S_OK;



    restored.isInMemory = true;

    if (hasUnflushedWrites)
    {
        hr                  = drive.SaveBesideFile (storage.GetBlockMediaFileIo(), restored.newPath);
        restored.isInMemory = FAILED (hr);
    }
}





