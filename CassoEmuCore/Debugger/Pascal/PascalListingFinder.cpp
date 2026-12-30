#include "Pch.h"

#include "Debugger/Pascal/PascalListingFinder.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingFinder::SetDisks
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingFinder::SetDisks (const std::vector<DebugMountedDisk> & disks)
{
    m_found.clear();
    m_volumes.clear();

    for (const DebugMountedDisk & disk : disks)
    {
        PascalVolume   volume (disk.sectors);
        VolumeListing  listing;
        HRESULT        hr = PascalVolume::IsFound (disk.sectors) ? volume.Enumerate (listing) : E_FAIL;

        if (FAILED (hr))
        {
            continue;
        }

        m_volumes.insert (listing.volumeName);

        for (const FileEntry & entry : listing.entries)
        {
            FilePayload        payload;
            PascalDiskListing  found;

            if (entry.type != PascalVolume::kKindText && entry.type != PascalVolume::kKindData)
            {
                continue;
            }

            hr = volume.Read (FilePath::FromName (entry.name), payload);

            if (SUCCEEDED (hr) && TryReadText (entry.type, payload.bytes, found.text))
            {
                found.volume = listing.volumeName;
                found.path   = listing.volumeName + ":" + entry.name;
                found.date   = PascalVolume::FromProDosDate (payload.modifiedDate);
                m_found.push_back (std::move (found));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingFinder::TryReadText
//
//  A file whose name doesn't end in .TEXT is a data file, and the lines are in it
//  with no header.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingFinder::TryReadText (Byte kind, std::span<const Byte> bytes, std::string & outText)
{
    if (kind == PascalVolume::kKindText)
    {
        PascalVolume::DecodeText (bytes, outText);
    }
    else
    {
        outText.assign (bytes.begin(), bytes.end());
        outText.resize ((std::min) (outText.size(), outText.find ('\0')));
    }

    return PascalListingReader::IsListing (outText);
}
