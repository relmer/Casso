#include "Pch.h"

#include "Devices/Floppy35/Sony35DiskHistory.h"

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
////////////////////////////////////////////////////////////////////////////////

void Sony35DiskHistory::Prune (std::span<const uint64_t> ids)
{
    for (Entry & entry : m_entries)
    {
        PruneKeyframes (entry.keyframes, ids);
    }

    std::erase_if (m_entries, [] (const Entry & entry) { return entry.keyframes.empty(); });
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
//  A disk that can't be copied to memory is released with its file.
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

    hr = disk->Detach();
    CHR (hr);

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
