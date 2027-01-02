#include "Pch.h"

#include "Devices/Disk/Inspector/DiskCopy.h"





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackMap::MakeFromImage
//
//  Both maps of quarter tracks to records: the record read at each quarter
//  track, and the one the map has for it even when that record is empty.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const QuarterTrackMap> QuarterTrackMap::MakeFromImage (const DiskImage & image)
{
    auto  layout = std::make_shared<QuarterTrackMap>();
    int   qt     = 0;



    layout->generation = image.GetLayoutGeneration();
    layout->trackCount = image.GetTrackCount();

    for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
    {
        layout->playedSlot[qt] = image.ResolveQuarterTrack (qt);
        layout->mappedSlot[qt] = image.GetMappedSlot (qt);
    }

    return layout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy::MakeFromImage
//
//  Every record, the track layout, and everything about the file the
//  inspector shows. The caller makes it where
//  nothing can change the image meanwhile.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DiskCopy> DiskCopy::MakeFromImage (const DiskImage & image, uint64_t mediaId, const std::string & fileName, uint64_t fileSize, bool isReadOnly)
{
    auto                                    copy   = std::make_shared<DiskCopy>();
    std::shared_ptr<const QuarterTrackMap>  layout = QuarterTrackMap::MakeFromImage (image);
    int                                     slot   = 0;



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
    copy->playedSlot           = layout->playedSlot;
    copy->mappedSlot           = layout->mappedSlot;
    copy->layoutGeneration     = layout->generation;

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

    for (slot = 0; slot < layout->trackCount; slot++)
    {
        copy->tracks.push_back (TrackCopy::MakeFromImage (image, slot));
    }

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy::MakeUpdated
//
//  Records not in `newer` are shared with this copy. A record the layout adds
//  that `newer` lacks is an empty one, so no entry of tracks is null.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DiskCopy> DiskCopy::MakeUpdated (const vector<std::shared_ptr<const TrackCopy>> & newer, const QuarterTrackMap * layout, std::set<int> & outSlots, std::set<int> & outQuarterTracks) const
{
    auto  copy  = std::make_shared<DiskCopy> (*this);
    int   qt    = 0;
    int   slot  = 0;
    int   count = 0;



    outSlots.clear();
    outQuarterTracks.clear();

    if (layout != nullptr)
    {
        for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
        {
            if (layout->playedSlot[qt] != playedSlot[qt] || layout->mappedSlot[qt] != mappedSlot[qt])
            {
                outQuarterTracks.insert (qt);
                outSlots.insert ({ playedSlot[qt], mappedSlot[qt], layout->playedSlot[qt], layout->mappedSlot[qt] });
            }
        }

        copy->playedSlot       = layout->playedSlot;
        copy->mappedSlot       = layout->mappedSlot;
        copy->layoutGeneration = layout->generation;
        copy->tracks.resize (layout->trackCount);

        for (slot = static_cast<int> (tracks.size()); slot < layout->trackCount; slot++)
        {
            auto  empty = std::make_shared<TrackCopy>();

            empty->slot        = slot;
            copy->tracks[slot] = empty;
        }
    }

    count = static_cast<int> (copy->tracks.size());

    for (const std::shared_ptr<const TrackCopy> & track : newer)
    {
        if (track != nullptr && track->slot >= 0 && track->slot < count)
        {
            copy->tracks[track->slot] = track;
            outSlots.insert (track->slot);
        }
    }

    std::erase_if (outSlots, [count] (int s) { return s < 0 || s >= count; });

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
