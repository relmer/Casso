#include "Pch.h"

#include "Debugger/Pascal/PascalListingFinder.h"
#include "Debugger/Pascal/PascalDiskFiles.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Machines/Apple2/Common/PascalVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingFinder::SetDisks
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingFinder::SetDisks (const std::vector<DebugMountedDisk> & disks)
{
    //  SOS's type for a file of text with no header is Pascal's for an information
    //  file, which isn't a listing.
    static constexpr Byte  kKinds[] = { PascalVolume::kKindText, PascalVolume::kKindData, PascalVolume::kKindInfo };



    m_found.clear();
    m_volumes.clear();

    for (const PascalDiskVolume & volume : PascalDiskFiles::Read (disks, kKinds))
    {
        m_volumes.insert (volume.name);

        for (const PascalDiskFile & file : volume.files)
        {
            PascalDiskListing  found;

            if (TryReadText (file.kind, file.bytes, found.text))
            {
                found.volume = volume.name;
                found.path   = volume.name + ":" + file.name;
                found.date   = file.date;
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
