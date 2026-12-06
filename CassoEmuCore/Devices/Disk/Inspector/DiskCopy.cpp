#include "Pch.h"

#include "Devices/Disk/Inspector/DiskCopy.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy::MakeFromImage
//
//  Every record, both maps of quarter tracks to records (what each quarter
//  track plays, and what the map gives it even when that has nothing), and
//  everything about the file the inspector shows. The caller makes it where
//  nothing can change the image meanwhile.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DiskCopy> DiskCopy::MakeFromImage (const DiskImage & image, uint64_t mediaId, const std::string & fileName, uint64_t fileSize, bool isReadOnly)
{
    auto  copy = std::make_shared<DiskCopy>();
    int   slot = 0;
    int   qt   = 0;



    copy->mediaId              = mediaId;
    copy->format               = image.GetSourceFormat();
    copy->fileName             = fileName;
    copy->fileSize             = fileSize;
    copy->isReadOnly           = isReadOnly;
    copy->damagedTracks        = image.GetDamagedTracks();
    copy->damagedQuarterTracks = image.GetDamagedQuarterTrackEntries();
    copy->hasCrcMismatch       = image.HasSourceCrcMismatch();
    copy->woz                  = image.GetWozMetadata();
    copy->writeProtect         = image.GetWriteProtectInfo();

    for (const WozMetaEntry & entry : copy->woz.layout.metaEntries)
    {
        if (entry.key == kUnreadableKey)
        {
            ParseSectorList (entry.value, copy->unreadable);
        }
        else if (entry.key == kUnconfirmedKey)
        {
            ParseSectorList (entry.value, copy->unconfirmed);
        }
    }

    for (slot = 0; slot < image.GetTrackCount(); slot++)
    {
        copy->tracks.push_back (TrackCopy::MakeFromImage (image, slot));
    }

    for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
    {
        copy->playedSlot[qt] = image.ResolveQuarterTrack (qt);
        copy->mappedSlot[qt] = image.GetMappedSlot (qt);
    }

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy::ParseSectorList
//
//  An entry that isn't two numbers is skipped.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCopy::ParseSectorList (const std::string & value, vector<std::pair<int, int>> & outSectors)
{
    size_t  start = 0;



    while (start <= value.size())
    {
        size_t       bar    = value.find ('|', start);
        std::string  entry  = value.substr (start, (bar == std::string::npos) ? std::string::npos : bar - start);
        int          track  = -1;
        int          sector = -1;

        if (sscanf_s (entry.c_str(), "%d.%d", &track, &sector) == 2 && track >= 0 && sector >= 0)
        {
            outSectors.push_back ({ track, sector });
        }

        if (bar == std::string::npos)
        {
            break;
        }

        start = bar + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy::ParseSectorListFile
//
//  CassoLinkDiskTransfer::FormatUnreadableList writes the file. Other
//  comment lines, such as a recovered sector's, are skipped.
//
////////////////////////////////////////////////////////////////////////////////

void DiskCopy::ParseSectorListFile (const std::string & text, vector<std::pair<int, int>> & outUnreadable, vector<std::pair<int, int>> & outUnconfirmed)
{
    std::istringstream  lines (text);
    std::string         line;



    while (std::getline (lines, line))
    {
        int  track  = -1;
        int  sector = -1;

        if (sscanf_s (line.c_str(), "# unreliable %d %d", &track, &sector) == 2)
        {
            outUnconfirmed.push_back ({ track, sector });
        }
        else if (!line.starts_with ("#") && sscanf_s (line.c_str(), "%d %d", &track, &sector) == 2)
        {
            outUnreadable.push_back ({ track, sector });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy::IsSlotDamaged
//
////////////////////////////////////////////////////////////////////////////////

bool DiskCopy::IsSlotDamaged (int slot) const
{
    return std::any_of (damagedTracks.begin(), damagedTracks.end(), [slot] (const DamagedTrack & d) { return d.trkIndex == slot; });
}
