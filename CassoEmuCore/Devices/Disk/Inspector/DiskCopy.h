#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/TrackCopy.h"





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackMap
//
//  How many track records a disk has and which one is read at each quarter
//  track. A guest's write between two tracks can add a record and move
//  quarter tracks to it, and moving through history can take it out again.
//  The generation is the image's count of its layout changes.
//
////////////////////////////////////////////////////////////////////////////////

struct QuarterTrackMap
{
    uint64_t                                        generation = 0;
    int                                             trackCount = 0;
    std::array<int, DiskImage::kQuarterTrackCount>  playedSlot = {};
    std::array<int, DiskImage::kQuarterTrackCount>  mappedSlot = {};

    static std::shared_ptr<const QuarterTrackMap>  MakeFromImage (const DiskImage & image);
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCopy
//
//  A whole disk as it was at one moment: every track record, which record
//  each quarter track plays, the records that could not be read, the file's
//  own structure, and the write-protect causes. Made on the thread that owns
//  the image (the emulation thread in Casso), then read anywhere; records the
//  guest has not touched since an earlier copy are shared with it.
//
////////////////////////////////////////////////////////////////////////////////

class DiskCopy
{
public:
    static std::shared_ptr<const DiskCopy>  MakeFromImage (const DiskImage & image, uint64_t mediaId, const std::string & fileName, uint64_t fileSize, bool isReadOnly);

    //  This disk with newer copies of some of its tracks and, unless it is
    //  null, a newer layout. outSlots gets every record to analyze again: the
    //  ones in `newer`, and the old and new ones of each changed quarter track.
    //  outQuarterTracks gets the changed quarter tracks.
    std::shared_ptr<const DiskCopy>  MakeUpdated (const vector<std::shared_ptr<const TrackCopy>> & newer, const QuarterTrackMap * layout, std::set<int> & outSlots, std::set<int> & outQuarterTracks) const;

    //  A WOZ META value of the original disk's sectors, as track.sector in
    //  decimal joined by |, added to outSectors.
    static void  ParseSectorList (const std::string & value, vector<std::pair<int, int>> & outSectors);

    //  The list saved beside an image: each line a track and a sector in
    //  decimal, and "# unreliable" before one no second read confirmed.
    static void  ParseSectorListFile (const std::string & text, vector<std::pair<int, int>> & outUnreadable, vector<std::pair<int, int>> & outUnconfirmed);

    static constexpr const char *  kUnreadableKey  = "unreadable_sectors";
    static constexpr const char *  kUnconfirmedKey = "unreliable_sectors";
    static constexpr const char *  kListSuffix     = ".unreadable.txt";      // the list beside an image

    uint64_t                                        mediaId          = 0;
    DiskFormat                                      format           = DiskFormat::Dsk;
    std::string                                     fileName;
    uint64_t                                        fileSize         = 0;
    bool                                            isReadOnly       = false;
    std::array<int, DiskImage::kQuarterTrackCount>  playedSlot       = {};
    std::array<int, DiskImage::kQuarterTrackCount>  mappedSlot       = {};
    uint64_t                                        layoutGeneration = 0;
    vector<std::shared_ptr<const TrackCopy>>        tracks;
    vector<DamagedTrack>                            damagedTracks;
    vector<DamagedQuarterTrack>                     damagedQuarterTracks;
    bool                                            hasCrcMismatch   = false;
    WozMetadata                                     woz;
    WriteProtectInfo                                writeProtect;
    vector<std::pair<int, int>>                     unreadable;    // the original disk's sectors written as zeros, by track and DOS 3.3 sector
    vector<std::pair<int, int>>                     unconfirmed;   // the original disk's sectors read only once

    bool  IsSlotDamaged (int slot) const;
};
