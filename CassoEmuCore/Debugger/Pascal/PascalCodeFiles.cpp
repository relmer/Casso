#include "Pch.h"

#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/IDebugTarget.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles::Update
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeFiles::Update (const IDebugTarget & target)
{
    uint64_t                       stamp = target.GetMountedDisksStamp();
    std::vector<DebugMountedDisk>  disks;



    if (m_stamp == stamp)
    {
        return;
    }

    target.ReadMountedDisks (disks);
    SetDisks (disks);

    m_stamp = stamp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles::SetDisks
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeFiles::SetDisks (const std::vector<DebugMountedDisk> & disks)
{
    m_files.clear();

    for (const DebugMountedDisk & disk : disks)
    {
        PascalVolume   volume (disk.sectors);
        VolumeListing  listing;
        HRESULT        hr = PascalVolume::IsFound (disk.sectors) ? volume.Enumerate (listing) : E_FAIL;

        if (FAILED (hr))
        {
            continue;
        }

        for (const FileEntry & entry : listing.entries)
        {
            FilePayload      payload;
            PascalCodeImage  image;
            std::string      error;

            if (entry.type != PascalVolume::kKindCode)
            {
                continue;
            }

            hr = volume.Read (FilePath::FromName (entry.name), payload);

            if (SUCCEEDED (hr))
            {
                hr = PascalCodeImage::Read (payload.bytes, image, error);
            }

            if (SUCCEEDED (hr))
            {
                image.SetSource (listing.volumeName, entry.name);
                m_files.push_back (std::move (image));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles::FindSegment
//
////////////////////////////////////////////////////////////////////////////////

const PascalCodeImage * PascalCodeFiles::FindSegment (int number, const std::string & hash) const
{
    std::pair<int, std::string>  segment = { number, hash };



    return FindFile ({ &segment, 1 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles::FindFile
//
////////////////////////////////////////////////////////////////////////////////

const PascalCodeImage * PascalCodeFiles::FindFile (std::span<const std::pair<int, std::string>> segments) const
{
    const PascalCodeImage * best      = nullptr;
    size_t                  bestCount = 0;



    for (const PascalCodeImage & file : m_files)
    {
        size_t  count    = 0;
        bool    hasFirst = false;

        for (size_t i = 0; i < segments.size(); i++)
        {
            const PascalCodeSegment * segment = file.FindSegment (segments[i].first);
            bool                      isSame  = segment != nullptr && segment->hash == segments[i].second;

            count   += isSame ? 1 : 0;
            hasFirst = hasFirst || (isSame && i == 0);
        }

        if (hasFirst && count > bestCount)
        {
            best      = &file;
            bestCount = count;
        }
    }

    return best;
}
