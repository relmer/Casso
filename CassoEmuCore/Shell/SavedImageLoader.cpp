#include "Pch.h"

#include "Shell/SavedImageLoader.h"
#include "Shell/StateSaveProgress.h"

#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/ISavedImageDrive.h"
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

HRESULT SavedImageLoader::Collect (MachineStorage & storage, std::vector<SavedImage> & outImages, StateSaveProgress * progress)
{
    HRESULT  hr    = S_OK;
    int      count = 0;



    outImages.clear();

    storage.VisitImageDrives ([&count] (ISavedImageDrive & drive, bool, int, int) { count += drive.HasImage() ? 1 : 0; });

    if (progress != nullptr)
    {
        progress->SetImages (count);
    }

    storage.VisitImageDrives ([&hr, &outImages, progress] (ISavedImageDrive & drive, bool, int slot, int index)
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

        CBREx (found != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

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

void SavedImageLoader::Flush()
{
    m_storage.VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int)
    {
        HRESULT  hr = drive.Flush();



        IGNORE_RETURN_VALUE (hr, S_OK);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::Mount
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SavedImageLoader::Mount()
{
    HRESULT  hr = S_OK;



    m_storage.VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { drive.BeginRestore(); });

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

void SavedImageLoader::Finish (StateLoadKind kind, std::vector<RestoredImage> & outRestored)
{
    outRestored.clear();

    m_storage.VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { drive.CommitRestore(); });

    for (size_t i = 0; i < m_images.size(); i++)
    {
        outRestored.push_back (ReturnToFile (*m_drives[i], m_images[i], kind));
    }

    m_storage.MatchHardDiskImages();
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

RestoredImage SavedImageLoader::ReturnToFile (ISavedImageDrive & drive, const SavedImage & saved, StateLoadKind kind)
{
    HRESULT          hr       = S_OK;
    HRESULT          hrSave   = S_OK;
    IDiskFileIo    & fileIo   = m_storage.GetBlockMediaFileIo();
    bool             isLocked = false;
    RestoredImage    restored;



    restored.isHardDisk = saved.kind == SavedImageKind::HardDisk;
    restored.slot       = saved.slot;
    restored.drive      = saved.drive;
    restored.path       = saved.path;

    hr = drive.ReturnSavedToFile (fileIo, m_storage.ProbeBlockMedia (saved.path), saved.hasUnflushedWrites);
    BAIL_OUT_IF (SUCCEEDED (hr), S_OK);

    isLocked            = hr == HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT);
    restored.file       = (hr == STG_E_NOTCURRENT) ? RestoredImageFile::Changed : RestoredImageFile::Unavailable;
    restored.isInMemory = true;

    if (saved.hasUnflushedWrites && !isLocked)
    {
        hrSave              = drive.SaveBesideFile (fileIo, restored.newPath);
        restored.isInMemory = FAILED (hrSave);
    }
    else if (restored.file == RestoredImageFile::Changed && kind == StateLoadKind::AutomaticResume && TryUseFile (saved))
    {
        restored.file       = RestoredImageFile::Used;
        restored.isInMemory = false;
    }

    hr = S_OK;

Error:
    return restored;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader::TryUseFile
//
//  After a failure, the drive has the state's disk.
//
////////////////////////////////////////////////////////////////////////////////

bool SavedImageLoader::TryUseFile (const SavedImage & saved)
{
    HRESULT       hr         = S_OK;
    bool          isHardDisk = saved.kind == SavedImageKind::HardDisk;
    std::wstring  error;



    hr = m_storage.ReloadImage (isHardDisk, saved.slot, saved.drive, saved.path, error);

    return SUCCEEDED (hr);
}
