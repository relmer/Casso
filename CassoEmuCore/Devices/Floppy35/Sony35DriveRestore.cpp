#include "Pch.h"

#include "Devices/Floppy35/Sony35Drive.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/SavedImage.h"
#include "Devices/Floppy35/Gcr35Track.h"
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
//  Sony35Drive::ComputeContentsId
//
//  From the tracks as the disk has them. A keyframe from before a flush has the
//  tracks the guest wrote apart from the disk, so they are put on it first.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Sony35Drive::ComputeContentsId()
{
    HRESULT            hr       = S_OK;
    uint64_t           contents = 0;
    std::vector<Byte>  bits;
    StateWriter        writer;



    BAIL_OUT_IF (!HasDisk(), S_OK);

    hr = PutTracks (true);
    CHR (hr);

    for (int track = 0; track < Gcr35Track::kTracks; track++)
    {
        for (int side = 0; side < m_disk->GetSides(); side++)
        {
            m_disk->ReadTrack (track, side, bits);
            writer.WriteBytes (bits.data(), bits.size());
        }
    }

    contents = writer.ComputeHash();

Error:
    return contents;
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
    m_setAside->fileIo      = m_fileIo;
    m_setAside->fileVersion = m_fileVersion;

    m_mediaId   = kEmptyMediaId;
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
    m_fileIo    = &fileIo;

    SetUnsaved (hasUnflushedWrites, ImageMoveReason::FileChanged);

    hr = PutTracks (IsFlushHeld());
    CHR (hr);

    hr = m_disk->ReturnSavedToFile (fileIo, hostProtect, hasUnflushedWrites);
    CHR (hr);

    ClearUnsaved();

    m_offFileId   = kNoMediaId;
    m_fileVersion = m_fileVersions->Open (fileIo, GetImagePath());

Error:
    m_reason = FAILED (hr) ? GetReasonInMemory (hr) : m_reason;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::KeepInMemory
//
//  The tracks that weren't flushed at the save go to the disk in memory first,
//  so only a later write by the guest is a new one. A track that fails is
//  put on the disk by the next flush.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35Drive::KeepInMemory (IDiskFileIo & fileIo)
{
    HRESULT  hr = S_OK;



    if (HasDisk())
    {
        hr = PutTracks (IsFlushHeld());
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_fileIo    = &fileIo;
        m_offFileId = m_mediaId;

        m_keptIds[m_mediaId] = false;
        SetUnsaved (false, ImageMoveReason::TemporaryMachine);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::LeaveNewerFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::LeaveNewerFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool & outIsMoved)
{
    HRESULT  hr        = S_OK;
    bool     isUnsaved = HasDisk() && m_disk->IsInMemory() && (m_mediaId == m_offFileId || m_keptIds.contains (m_mediaId));



    outIsMoved = false;

    BAIL_OUT_IF (!HasDisk() || isUnsaved, S_OK);

    hr = MoveToMemory (fileIo);
    CHR (hr);

    m_disk->ForgetFile();

    hr         = ReturnSavedToFile (fileIo, hostProtect, true);
    outIsMoved = FAILED (hr);

    if (hr == STG_E_NOTCURRENT)
    {
        m_reason = ImageMoveReason::FileNewer;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::ReturnToBranchFile
//
//  A disk in memory since its file changed or didn't open stays there: that
//  was reported, and the user picks where it goes. ReturnToFile saves a disk
//  from history whose file another program changed since. The tracks that weren't
//  flushed at the live end go to the disk for the comparison, and are unflushed
//  again after it, as in SaveToFile, so the drive's state is the live end's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::ReturnToBranchFile (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, bool & outIsMoved)
{
    HRESULT              hr       = S_OK;
    HRESULT              hrMove   = S_OK;
    bool                 isKept   = HasDisk() && m_keptIds.contains (m_mediaId);
    bool                 isPicked = HasDisk() && m_disk->IsInMemory() && m_mediaId == m_unsavedId && !IsOlderThanFile() && path == GetImagePath();
    bool                 isPast   = HasDisk() && m_disk->IsInMemory() && m_mediaId != m_offFileId && path == GetImagePath();
    bool                 hasDirty = !m_dirty.empty();
    bool                 hasRaw   = m_hasFlushedTracks;
    std::set<int>        dirty    = m_dirty;
    ISony35Disk::Tracks  tracks   = m_tracks;
    StateWriter          before;



    outIsMoved = false;

    BAIL_OUT_IF (!HasDisk() || isKept || isPicked, S_OK);
    BAIL_OUT_IF (isPast && m_fileVersions->IsChangedSince (fileIo, path, m_fileVersion), S_OK);

    if (hasDirty)
    {
        before.SetKeyframe (true);

        hr = m_disk->SaveState (before);
        CHR (hr);
    }

    hr = MoveToMemory (fileIo);
    CHR (hr);

    m_disk->UseFile (path);

    hrMove     = ReturnSavedToFile (fileIo, hostProtect, true);
    outIsMoved = FAILED (hrMove);

    if (hrMove == STG_E_NOTCURRENT)
    {
        m_reason = ImageMoveReason::FileNewer;
    }

    if (hasDirty)
    {
        StateReader  reader (before.GetBytes());



        hr = m_disk->LoadState (reader);
        CHRA (hr);

        m_tracks           = std::move (tracks);
        m_dirty            = std::move (dirty);
        m_hasFlushedTracks = hasRaw;
    }

    hr = hrMove;
    CHR (hr);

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
    HRESULT       hr      = S_OK;
    bool          hasDisk = HasDisk();
    std::string   path    = GetImagePath();
    std::wstring  error;



    outNewPath.clear();

    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    hr = PreservedCopy::WriteBeside (fileIo, path, m_disk->IsWoz() ? ".woz" : ".po", m_copyFolder, [&] (const std::string & newPath) { return SaveToFile (fileIo, newPath, error); }, outNewPath);
    CHR (hr);

Error:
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
    HRESULT              hr         = S_OK;
    HRESULT              hrSave     = S_OK;
    bool                 hasDisk    = HasDisk();
    bool                 isOnFile   = hasDisk && !m_disk->IsInMemory();
    bool                 hasChanged = isOnFile && m_disk->HasChangedOnHost();
    bool                 hasDirty   = !m_dirty.empty();
    bool                 hasRaw     = m_hasFlushedTracks;
    std::string          oldPath    = GetImagePath();
    std::set<int>        dirty      = m_dirty;
    ISony35Disk::Tracks  tracks     = m_tracks;
    StateWriter          before;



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
    hr = PutTracks (IsFlushHeld());
    IGNORE_RETURN_VALUE (hr, S_OK);

    hrSave = m_disk->SaveToNewFile (fileIo, path);

    if (hasDirty)
    {
        StateReader  reader (before.GetBytes());



        hr = m_disk->LoadState (reader);
        CHRA (hr);

        m_tracks           = std::move (tracks);
        m_dirty            = std::move (dirty);
        m_hasFlushedTracks = hasRaw;
    }

    hr = hrSave;
    CHR (hr);

    if (isOnFile)
    {
        m_fileVersions->Leave (fileIo, oldPath, hasChanged);
    }

    ClearUnsaved();
    m_keptIds.erase (m_mediaId);

    m_offFileId   = kNoMediaId;
    m_fileIo      = &fileIo;
    m_fileVersion = m_fileVersions->Open (fileIo, path);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::FlushOrSaveBeside
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::FlushOrSaveBeside (IDiskFileIo & fileIo, ImageFlush flush, std::string & outNewPath, ImageMoveReason & outReason)
{
    HRESULT  hr        = S_OK;
    bool     isNewFile = false;



    outNewPath.clear();

    BAIL_OUT_IF (!HasDisk(), S_OK);

    hr = PutTracks (IsFlushHeld());
    BAIL_OUT_IF (IsFlushHeld(), hr);

    isNewFile = (FAILED (hr) && !m_disk->IsInMemory()) || IsFlushedToNewFile (flush);
    outReason = m_disk->IsInMemory() ? m_reason
              : m_hasFailed          ? ImageMoveReason::NotWritten
                                     : ImageMoveReason::FileChanged;

    if (flush == ImageFlush::InPlace)
    {
        hr = (SUCCEEDED (hr) && IsFlushedToNewFile (ImageFlush::Whole)) ? STG_E_NOTCURRENT : hr;
    }
    else if (isNewFile)
    {
        m_hasLater = false;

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
    HRESULT      hr         = S_OK;
    bool         hasDisk    = HasDisk();
    bool         hasWrites  = HasPendingWrites();
    bool         hasChanged = false;
    std::string  path       = GetImagePath();



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_NOT_READY));
    BAIL_OUT_IF (m_disk->IsInMemory(), S_OK);

    hasChanged = m_disk->HasChangedOnHost();

    hr = m_disk->MoveToMemory (fileIo);
    CHR (hr);

    m_fileVersions->Leave (fileIo, path, hasChanged);
    m_offFileId = m_mediaId;

    SetUnsaved (hasWrites, ImageMoveReason::FileChanged);

    hr = PutTracks (IsFlushHeld());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35Drive::ReplaceDisk
//
//  The disk's writes that are in no file go to a new one first. With history
//  on, the disk then goes in the history, and a failure takes it back from
//  there and puts it back on its file, if it was on one. After a success, the
//  user has picked the changed file, and the earlier disk goes to a new file
//  if the machine goes on from before the change.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35Drive::ReplaceDisk (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, std::wstring & outError)
{
    HRESULT          hr         = S_OK;
    HRESULT          hrSeat     = S_OK;
    uint64_t         mediaId    = m_mediaId;
    bool             hasHistory = GetHistoryPosition().has_value();
    std::string      oldPath    = GetImagePath();
    std::string      newPath;
    std::string      movedPath;
    ImageMoveReason  reason     = ImageMoveReason::FileChanged;



    hr = FlushOrSaveBeside (fileIo, ImageFlush::Writes, newPath, reason);
    CHRF (hr, outError = ChangePrompt::FormatNotChanged (oldPath));

    if (hasHistory)
    {
        hr = RemoveDisk();
        CHR (hr);
    }
    else
    {
        BeginRestore();
    }

    hr = Insert (fileIo, path, hostProtect, outError);

    if (FAILED (hr) && hasHistory)
    {
        hrSeat = SeatDisk (mediaId);

        if (SUCCEEDED (hrSeat))
        {
            hrSeat = ReturnToFile (fileIo, movedPath);
        }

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

    //  ReturnToFile makes a new file only for a disk whose file changed.
    if (!movedPath.empty())
    {
        newPath = movedPath;
        reason  = ImageMoveReason::FileChanged;
    }

    if (!newPath.empty() && m_onMove)
    {
        m_onMove (oldPath, newPath, reason, FAILED (hr));
    }

    CHR (hr);

Error:
    return hr;
}





