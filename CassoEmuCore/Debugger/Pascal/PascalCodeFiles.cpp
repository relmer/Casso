#include "Pch.h"

#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalDiskFiles.h"
#include "Machines/Apple2/Common/PascalVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeFiles::SetDisks
//
////////////////////////////////////////////////////////////////////////////////

void PascalCodeFiles::SetDisks (const std::vector<DebugMountedDisk> & disks)
{
    static constexpr Byte  kKinds[] = { PascalVolume::kKindCode };



    m_files.clear();

    for (const PascalDiskVolume & volume : PascalDiskFiles::Read (disks, kKinds))
    {
        for (const PascalDiskFile & file : volume.files)
        {
            PascalCodeImage  image;
            std::string      error;
            HRESULT          hr    = PascalCodeImage::Read (file.bytes, image, error);

            if (SUCCEEDED (hr))
            {
                image.SetSource (volume.name, file.name, file.date);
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
