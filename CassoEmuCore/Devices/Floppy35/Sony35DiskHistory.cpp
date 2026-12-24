#include "Pch.h"

#include "Devices/Floppy35/Sony35DiskHistory.h"

#include "Devices/Disk/PackedImage.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Sony35BlockDisk.h"
#include "Devices/Floppy35/Sony35WozDisk.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::Add
//
////////////////////////////////////////////////////////////////////////////////

void Sony35DiskHistory::Add (Entry && entry)
{
    m_entries.push_back (std::move (entry));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::Has
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35DiskHistory::Has (uint64_t mediaId) const
{
    return std::any_of (m_entries.begin(), m_entries.end(), [mediaId] (const Entry & entry) { return entry.mediaId == mediaId; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::TryTake
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35DiskHistory::TryTake (uint64_t mediaId, Entry & outEntry)
{
    auto  found   = std::find_if (m_entries.begin(), m_entries.end(), [mediaId] (const Entry & entry) { return entry.mediaId == mediaId; });
    bool  isFound = found != m_entries.end();



    if (isFound)
    {
        outEntry = std::move (*found);
        m_entries.erase (found);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::Prune
//
//  A disk on its file is as it was at a point in history, and the file can have
//  later writes. A disk that isn't released writes its file when it is deleted.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35DiskHistory::Prune (std::span<const uint64_t> ids, const ReleaseListener & onRelease)
{
    for (Entry & entry : m_entries)
    {
        PruneKeyframes (entry.keyframes, ids);
    }

    std::erase_if (m_entries, [&onRelease] (Entry & entry)
    {
        bool         isUnused   = entry.keyframes.empty();
        bool         isOnFile   = isUnused && !entry.disk->IsInMemory();
        bool         hasChanged = isOnFile && entry.disk->HasChangedOnHost();
        std::string  path       = entry.disk->GetPath();



        if (isOnFile)
        {
            entry.disk->Release();
            onRelease (path, hasChanged);
        }

        return isUnused;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::PruneKeyframes
//
////////////////////////////////////////////////////////////////////////////////

void Sony35DiskHistory::PruneKeyframes (std::vector<uint64_t> & keyframes, std::span<const uint64_t> ids)
{
    std::erase_if (keyframes, [ids] (uint64_t id) { return !std::binary_search (ids.begin(), ids.end(), id); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::ReleaseFiles
//
//  Nothing is written: each disk is as it was at a point in history, and its
//  file can have later writes. A disk that can't be copied to memory is
//  released with its file.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35DiskHistory::ReleaseFiles (const ReleaseListener & onRelease)
{
    std::erase_if (m_entries, [&onRelease] (Entry & entry)
    {
        bool         isOnFile   = !entry.disk->IsInMemory();
        bool         hasChanged = isOnFile && entry.disk->HasChangedOnHost();
        std::string  path       = entry.disk->GetPath();
        HRESULT      hr         = isOnFile ? MoveToMemory (entry.disk) : S_OK;



        if (FAILED (hr))
        {
            entry.disk->Release();
            entry.disk.reset();
        }

        if (isOnFile)
        {
            onRelease (path, hasChanged);
        }

        return FAILED (hr);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::MoveToMemory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35DiskHistory::MoveToMemory (std::unique_ptr<ISony35Disk> & disk)
{
    HRESULT                       hr = S_OK;
    ReplayBlockMedia              copy;
    std::unique_ptr<ISony35Disk>  inMemory;



    hr = disk->CopyForReplay (copy);
    CHR (hr);

    hr = MakeDisk (copy, inMemory);
    CHR (hr);

    disk->Release();
    disk = std::move (inMemory);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::GetBytes
//
//  An 800K or 400K disk for each entry.
//
////////////////////////////////////////////////////////////////////////////////

size_t Sony35DiskHistory::GetBytes() const
{
    size_t  bytes = 0;



    for (const Entry & entry : m_entries)
    {
        bytes += (size_t) ((entry.disk->GetSides() > 1) ? Gcr35Track::kBlocksTwoSides : Gcr35Track::kBlocksOneSide) * Gcr35Track::kDataBytes;
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::Save
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35DiskHistory::Save (std::span<const uint64_t> ids, std::vector<uint64_t> & ioKeyframeIds, std::vector<SavedImageHistory::RetainedDisk> & outSaved)
{
    HRESULT  hr = S_OK;



    outSaved.clear();

    for (Entry & entry : m_entries)
    {
        ReplayBlockMedia  copy;
        bool              isUsed = MarkKeyframes (entry.mediaId, entry.keyframes, ids, ioKeyframeIds);



        if (!isUsed)
        {
            continue;
        }

        hr = entry.disk->CopyForReplay (copy);
        CHR (hr);

        if (entry.packed == nullptr)
        {
            hr = PackedImage::Pack (*copy.content, entry.packed);
            CHR (hr);
        }

        SavedImageHistory::RetainedDisk  & saved = outSaved.emplace_back();

        saved.paths   = copy.formerPaths;
        saved.protect = copy.protect;
        saved.isWoz   = copy.isWoz;
        saved.image   = entry.packed;
        saved.mediaId = entry.mediaId;
        saved.paths.push_back (copy.path);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::Restore
//
//  Contents that aren't a 3.5-inch disk are bad data.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35DiskHistory::Restore (const SavedImageHistory::RetainedDisk & saved, uint64_t firstId, std::span<const uint64_t> keyframeIds, Entry & outEntry)
{
    HRESULT            hr      = S_OK;
    bool               hasDisk = saved.image != nullptr && !saved.paths.empty();
    bool               isDisk  = false;
    std::vector<Byte>  content;
    ReplayBlockMedia   copy;



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = saved.image->Unpack (content);
    CHR (hr);

    isDisk = saved.isWoz || content.size() == (size_t) Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes
                         || content.size() == (size_t) Gcr35Track::kBlocksOneSide  * Gcr35Track::kDataBytes;
    CBREx (isDisk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    copy.path        = saved.paths.back();
    copy.formerPaths = SavedImageHistory::GetFormerPaths (saved.paths, copy.path);
    copy.protect     = saved.protect;
    copy.isWoz       = saved.isWoz;
    copy.content     = std::make_shared<const std::vector<Byte>> (std::move (content));

    hr = MakeDisk (copy, outEntry.disk);
    CHREx (hr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outEntry.mediaId     = saved.mediaId;
    outEntry.keyframes   = FindKeyframes (saved.mediaId, firstId, keyframeIds);
    outEntry.fileVersion = 0;
    outEntry.packed      = saved.image;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::FindKeyframes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint64_t> Sony35DiskHistory::FindKeyframes (uint64_t mediaId, uint64_t firstId, std::span<const uint64_t> keyframeIds)
{
    std::vector<uint64_t>  found;



    for (size_t i = 0; i < keyframeIds.size(); i++)
    {
        if (keyframeIds[i] == mediaId)
        {
            found.push_back (firstId + i);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::MarkKeyframes
//
//  Returns whether any of the keyframes is in `ids`.
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35DiskHistory::MarkKeyframes (uint64_t mediaId, std::span<const uint64_t> keyframes, std::span<const uint64_t> ids, std::vector<uint64_t> & ioKeyframeIds)
{
    bool  isAny = false;



    for (size_t i = 0; i < ids.size(); i++)
    {
        if (std::binary_search (keyframes.begin(), keyframes.end(), ids[i]))
        {
            ioKeyframeIds[i] = mediaId;
            isAny            = true;
        }
    }

    return isAny;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::CopyForReplay
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35DiskHistory::CopyForReplay (std::vector<ReplayBlockMedia> & outCopies)
{
    HRESULT  hr = S_OK;



    outCopies.clear();

    for (Entry & entry : m_entries)
    {
        ReplayBlockMedia  copy;



        hr = entry.disk->CopyForReplay (copy);
        CHR (hr);

        copy.mediaId = entry.mediaId;
        outCopies.push_back (std::move (copy));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::MountCopies
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35DiskHistory::MountCopies (const std::vector<ReplayBlockMedia> & copies)
{
    HRESULT  hr = S_OK;



    m_entries.clear();

    for (const ReplayBlockMedia & copy : copies)
    {
        Entry  entry;



        hr = MakeDisk (copy, entry.disk);
        CHR (hr);

        entry.mediaId = copy.mediaId;
        m_entries.push_back (std::move (entry));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35DiskHistory::MakeDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35DiskHistory::MakeDisk (const ReplayBlockMedia & copy, std::unique_ptr<ISony35Disk> & outDisk)
{
    HRESULT                           hr = S_OK;
    std::wstring                      error;
    std::unique_ptr<Sony35WozDisk>    woz;
    std::unique_ptr<Sony35BlockDisk>  blocks;



    if (copy.isWoz)
    {
        woz = std::make_unique<Sony35WozDisk>();
        hr  = woz->Load (nullptr, copy.path, *copy.content, copy.protect, error);
        CHR (hr);

        woz->SetFormerPaths (copy.formerPaths);
        outDisk = std::move (woz);
    }
    else
    {
        blocks = std::make_unique<Sony35BlockDisk>();
        hr     = blocks->MountReplayCopy (copy);
        CHR (hr);

        outDisk = std::move (blocks);
    }

Error:
    return hr;
}
