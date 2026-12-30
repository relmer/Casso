#include "Pch.h"

#include "Debugger/Pascal/PascalDiskFiles.h"

#include "Debugger/IDebugTarget.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/VolumeTypes.h"





//  A folder has a block of a disk to itself, so a disk has fewer folders than
//  blocks. A damaged disk can have a folder in itself.
static constexpr size_t  s_kMostFolders = 280;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDiskFiles::Read
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalDiskVolume> PascalDiskFiles::Read (const std::vector<DebugMountedDisk> & disks, std::span<const Byte> kinds)
{
    std::vector<PascalDiskVolume>  volumes;



    for (const DebugMountedDisk & disk : disks)
    {
        PascalDiskVolume  volume;

        if (TryReadVolume (disk.sectors, kinds, volume))
        {
            volumes.push_back (std::move (volume));
        }
    }

    return volumes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDiskFiles::TryReadVolume
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDiskFiles::TryReadVolume (const std::vector<Byte> & sectors, std::span<const Byte> kinds, PascalDiskVolume & outVolume)
{
    VolumeKind                kind    = VolumeImage::DetectFilesystem (sectors);
    std::unique_ptr<IVolume>  volume;
    std::vector<std::string>  folders = { std::string() };
    bool                      isRead  = false;



    if (kind == VolumeKind::Pascal || kind == VolumeKind::ProDos)
    {
        volume = VolumeImage::CreateVolume (kind, sectors);
    }

    for (size_t i = 0; volume != nullptr && i < folders.size() && i < s_kMostFolders; i++)
    {
        std::string    folder  = folders[i];
        VolumeListing  listing;
        HRESULT        hr      = volume->EnumerateDirectory (FilePath::Parse (folder), listing);

        if (FAILED (hr))
        {
            continue;
        }

        outVolume.name = (i == 0) ? listing.volumeName : outVolume.name;
        isRead         = isRead || i == 0;

        for (const FileEntry & entry : listing.entries)
        {
            std::string  name = folder.empty() ? entry.name : folder + "/" + entry.name;
            FilePayload  payload;

            if (entry.isDirectory)
            {
                folders.push_back (std::move (name));
                continue;
            }

            if (!std::ranges::contains (kinds, entry.type))
            {
                continue;
            }

            hr = volume->Read (folder.empty() ? FilePath::FromName (entry.name) : FilePath::Parse (name), payload);

            if (SUCCEEDED (hr))
            {
                outVolume.files.push_back ({ std::move (name), entry.type, PascalVolume::FromProDosDate (payload.modifiedDate), std::move (payload.bytes) });
            }
        }
    }

    return isRead;
}
