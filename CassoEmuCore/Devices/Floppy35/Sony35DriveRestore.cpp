#include "Pch.h"

#include "Devices/Floppy35/Sony35Drive.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/SavedImage.h"
#include "Devices/Floppy35/Sony35BlockDisk.h"
#include "Devices/Floppy35/Sony35WozDisk.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::SaveImage
//
//  A track written since the last flush is in the drive's state, and the file
//  doesn't have it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::SaveImage (SavedImage & outImage)
{
    HRESULT  hr      = S_OK;
    bool     hasDisk = HasDisk();



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = m_disk->SaveImage (outImage);
    CHR (hr);

    outImage.hasUnflushedWrites = outImage.hasUnflushedWrites || !m_dirty.empty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::BeginRestore
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::BeginRestore()
{
    m_setAside = std::make_unique<SetAsideDisk>();

    m_setAside->disk        = std::move (m_disk);
    m_setAside->sides       = m_sides;
    m_setAside->tracks      = std::move (m_tracks);
    m_setAside->dirty       = std::move (m_dirty);
    m_setAside->mediaId     = m_mediaId;
    m_setAside->keyframes   = std::move (m_keyframes);
    m_setAside->isWritten   = m_isWritten;
    m_setAside->fileIo      = m_fileIo;
    m_setAside->fileVersion = m_fileVersion;

    m_mediaId   = kEmptyMediaId;
    m_isWritten = false;
    m_tracks.clear();
    m_dirty.clear();
    m_keyframes.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::UndoRestore
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::UndoRestore()
{
    if (m_setAside != nullptr)
    {
        m_disk        = std::move (m_setAside->disk);
        m_sides       = m_setAside->sides;
        m_tracks      = std::move (m_setAside->tracks);
        m_dirty       = std::move (m_setAside->dirty);
        m_mediaId     = m_setAside->mediaId;
        m_keyframes   = std::move (m_setAside->keyframes);
        m_isWritten   = m_setAside->isWritten;
        m_fileIo      = m_setAside->fileIo;
        m_fileVersion = m_setAside->fileVersion;

        m_setAside.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::CommitRestore
//
//  With history on, the disk the load replaced goes in the history, as an
//  ejected disk does: a copy in memory of one on a file.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::CommitRestore()
{
    HRESULT                   hr         = S_OK;
    bool                      hasDisk    = m_setAside != nullptr && m_setAside->disk != nullptr;
    bool                      isOnFile   = hasDisk && !m_setAside->disk->IsInMemory();
    bool                      isKept     = hasDisk && GetHistoryPosition().has_value();
    bool                      hasChanged = false;
    std::string               path;
    ReplayBlockMedia          copy;
    Sony35DiskHistory::Entry  entry;



    if (isKept && isOnFile)
    {
        hr = m_setAside->disk->CopyForReplay (copy);

        if (SUCCEEDED (hr))
        {
            hr = Sony35DiskHistory::MakeDisk (copy, entry.disk);
        }

        isKept = SUCCEEDED (hr);
    }

    if (isOnFile)
    {
        path       = m_setAside->disk->GetPath();
        hasChanged = m_setAside->disk->HasChangedOnHost();

        m_setAside->disk->Release();

        if (m_setAside->fileIo != nullptr)
        {
            m_fileVersions->Close (*m_setAside->fileIo, path, hasChanged);
        }
    }

    if (isKept)
    {
        if (!isOnFile)
        {
            entry.disk = std::move (m_setAside->disk);
        }

        entry.mediaId     = m_setAside->mediaId;
        entry.keyframes   = std::move (m_setAside->keyframes);
        entry.isWritten   = m_setAside->isWritten;
        entry.fileVersion = m_setAside->fileVersion;

        m_history.Add (std::move (entry));
    }

    m_setAside.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::MountSaved
//
//  No version of the file is the disk's until ReturnSavedToFile puts it on the
//  file, so the disk isn't written over a file another program changed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::MountSaved (const SavedImage & saved, std::shared_ptr<const std::vector<Byte>> content)
{
    HRESULT                           hr       = S_OK;
    bool                              isUsable = !HasDisk() && content != nullptr && saved.kind != SavedImageKind::HardDisk;
    std::unique_ptr<Sony35WozDisk>    woz;
    std::unique_ptr<Sony35BlockDisk>  blocks;



    CBREx (isUsable, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (saved.kind == SavedImageKind::Floppy35Woz)
    {
        woz = std::make_unique<Sony35WozDisk>();
        hr  = woz->MountSaved (saved, *content);
        CHR (hr);

        m_disk = std::move (woz);
    }
    else
    {
        blocks = std::make_unique<Sony35BlockDisk>();
        hr     = blocks->MountSaved (saved, std::move (content));
        CHR (hr);

        m_disk = std::move (blocks);
    }

    m_sides       = m_disk->GetSides();
    m_mediaId     = m_nextMediaId++;
    m_isWritten   = false;
    m_fileVersion = 0;

    m_tracks.clear();
    m_dirty.clear();
    m_keyframes.clear();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::ReturnSavedToFile
//
//  The tracks that weren't flushed at the save go to the disk in memory first,
//  since a flush after the save put them in the file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites)
{
    HRESULT  hr      = S_OK;
    bool     hasDisk = HasDisk();



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    m_offFileId = m_mediaId;

    hr = m_disk->Flush (m_tracks, m_dirty);
    CHR (hr);

    hr = m_disk->ReturnSavedToFile (fileIo, hostProtect, hasUnflushedWrites);
    CHR (hr);

    m_offFileId   = kNoMediaId;
    m_fileIo      = &fileIo;
    m_fileVersion = m_fileVersions->Open (fileIo, GetImagePath());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::SaveBesideFile
//
//  A block image is saved in ProDOS order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::SaveBesideFile (IDiskFileIo & fileIo, std::string & outNewPath)
{
    HRESULT       hr        = S_OK;
    HRESULT       hrRemove  = S_OK;
    bool          hasDisk   = HasDisk();
    bool          isWriting = false;
    std::string   path;
    std::wstring  error;



    outNewPath.clear();

    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = PreservedCopy::FindPathBeside (fileIo, GetImagePath(), m_disk->IsWoz() ? ".woz" : ".po", path);
    CHR (hr);

    isWriting = true;

    hr = SaveToFile (fileIo, path, error);
    CHR (hr);

    outNewPath = path;

Error:
    if (FAILED (hr) && isWriting)
    {
        hrRemove = fileIo.Remove (path);
        IGNORE_RETURN_VALUE (hrRemove, S_OK);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::SaveToFile
//
//  The tracks written since the last flush go to the file. The disk gets its
//  state from before the flush back, with those tracks unflushed, so the
//  drive's state is the same before and after the save. A flush here would be
//  a change no instruction made: a replay across it wouldn't match the next
//  keyframe, and behind live it would fork history. The next flush writes the
//  tracks to the file again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::SaveToFile (IDiskFileIo & fileIo, const std::string & path, std::wstring & outError)
{
    HRESULT        hr       = S_OK;
    HRESULT        hrSave   = S_OK;
    bool           hasDisk  = HasDisk();
    bool           isOnFile = hasDisk && !m_disk->IsInMemory();
    bool           hasDirty = !m_dirty.empty();
    std::string    oldPath  = GetImagePath();
    std::set<int>  dirty    = m_dirty;
    StateWriter    before;



    (void) outError;

    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    if (hasDirty)
    {
        before.SetKeyframe (true);

        hr = m_disk->SaveState (before);
        CHR (hr);
    }

    //  Tracks written since the last flush. A disk on a file that changed
    //  takes them and doesn't write the file, which is the failure here.
    hr = m_disk->Flush (m_tracks, m_dirty);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hrSave = m_disk->SaveToNewFile (fileIo, path);

    if (hasDirty)
    {
        StateReader  reader (before.GetBytes());



        hr = m_disk->LoadState (reader);
        CHRA (hr);

        m_dirty = std::move (dirty);
    }

    hr = hrSave;
    CHR (hr);

    if (isOnFile)
    {
        m_fileVersions->Close (fileIo, oldPath, true);
    }

    m_offFileId   = kNoMediaId;
    m_fileIo      = &fileIo;
    m_fileVersion = m_fileVersions->Open (fileIo, path);

    //  The keyframes have the earlier path, and a state file's disk has only
    //  the new one.
    m_isWritten = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::FlushOrSaveBeside
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::FlushOrSaveBeside (IDiskFileIo & fileIo, std::string & outNewPath)
{
    HRESULT  hr = S_OK;



    outNewPath.clear();

    BAIL_OUT_IF (!HasDisk(), S_OK);

    hr = m_disk->Flush (m_tracks, m_dirty);

    if (FAILED (hr) && !m_disk->IsInMemory())
    {
        hr = SaveBesideFile (fileIo, outNewPath);
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::MoveToMemory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::MoveToMemory (IDiskFileIo & fileIo)
{
    HRESULT      hr      = S_OK;
    bool         hasDisk = HasDisk();
    std::string  path    = GetImagePath();



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));
    BAIL_OUT_IF (m_disk->IsInMemory(), S_OK);

    hr = m_disk->MoveToMemory (fileIo);
    CHR (hr);

    m_fileVersions->Close (fileIo, path, true);
    m_offFileId = m_mediaId;

    hr = m_disk->Flush (m_tracks, m_dirty);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::ReplaceDisk
//
//  With history on, the insert puts the earlier disk in the history, and a
//  failure takes it back from there. After a success, the user has
//  picked the changed file, and the earlier disk goes to a new file if the
//  machine goes on from before the change.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::ReplaceDisk (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, std::wstring & outError)
{
    HRESULT   hr         = S_OK;
    HRESULT   hrSeat     = S_OK;
    uint64_t  mediaId    = m_mediaId;
    bool      hasHistory = GetHistoryPosition().has_value();



    hr = FlushDisk (false);
    CHR (hr);

    if (!hasHistory)
    {
        BeginRestore();
    }

    hr = Insert (fileIo, path, hostProtect, outError);

    if (FAILED (hr) && hasHistory)
    {
        hrSeat = SeatDisk (mediaId);
        IGNORE_RETURN_VALUE (hrSeat, S_OK);
    }
    else if (FAILED (hr))
    {
        UndoRestore();
    }
    else
    {
        CommitRestore();
        m_offFileId = kNoMediaId;
    }

    CHR (hr);

Error:
    return hr;
}





