#include "Pch.h"

#include "DiskImageSession.h"
#include "Machines/Apple2/Common/InfocomSave.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/AppleIIIBootSector.h"
#include "Devices/Disk/DiskCommandResult.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/DurableCommit.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"
#include "Devices/Disk/Stamp/FormatStampJson.h"
#include "Devices/Disk/WozRealSpeedTag.h"




//
//  The META keys worth leading with, each under a label of our own.
//
//  A WOZ image's metadata is a bag of key/value pairs in whatever order its
//  writer emitted them, and the interesting ones are not first: `image_date`
//  and `contributor` come before `title` on several of the images this was
//  measured against. So the ones that identify the SOFTWARE are pulled to the
//  front, and everything else follows in the order the file stores it --
//  nothing is dropped, because a key nobody anticipated is exactly the sort of
//  thing somebody is looking for.
//
static constexpr const char *  s_kppszMetaHighlights[][2] =
{
    { "title",            "title"     },
    { "subtitle",         "subtitle"  },
    { "publisher",        "publisher" },
    { "developer",        "developer" },
    { "copyright",        "copyright" },
    { "version",          "version"   },
    { "language",         "language"  },
    { "requires_machine", "machine"   },
    { "requires_ram",     "RAM"       },
    { "notes",            "notes"     },
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::SplitMetaValues
//
//  The WOZ spec separates a field's values with |; each goes on a line.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::SplitMetaValues (std::string value)
{
    std::replace (value.begin(), value.end(), '|', '\n');

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeImageDate
//
//  The WOZ spec's UTC date, as 2022-05-26T20:50:59.621Z, in the local time
//  zone and the user's date and time formats with the zone's name, then the
//  file's text, in parentheses. A date in any other form is returned unchanged.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeImageDate (const std::string & value)
{
    SYSTEMTIME             utc     = {};
    SYSTEMTIME             local   = {};
    TIME_ZONE_INFORMATION  zone    = {};
    int                    year    = 0;
    int                    month   = 0;
    int                    day     = 0;
    int                    hour    = 0;
    int                    minute  = 0;
    int                    second  = 0;
    int                    fields  = sscanf_s (value.c_str(), "%d-%d-%dT%d:%d:%d", &year, &month, &day, &hour, &minute, &second);
    BOOL          hasZone  = FALSE;
    BOOL          hasTime  = FALSE;
    FILETIME      utcFile  = {};
    FILETIME      locFile  = {};
    int64_t       offset   = 0;
    wchar_t       date[80] = {};
    wchar_t       time[80] = {};
    bool          daylight = false;
    std::wstring  when;



    if (fields != 6 || value.empty() || value.back() != 'Z')
    {
        return value;
    }

    utc.wYear   = (WORD) year;
    utc.wMonth  = (WORD) month;
    utc.wDay    = (WORD) day;
    utc.wHour   = (WORD) hour;
    utc.wMinute = (WORD) minute;
    utc.wSecond = (WORD) second;

    hasZone = GetTimeZoneInformationForYear ((USHORT) year, nullptr, &zone);
    hasTime = SystemTimeToTzSpecificLocalTime (&zone, &utc, &local);

    if (!hasZone || !hasTime || !SystemTimeToFileTime (&utc, &utcFile) || !SystemTimeToFileTime (&local, &locFile))
    {
        return value;
    }

    //  Whichever of the zone's two names has the offset this date is at.
    offset   = ((int64_t) ULARGE_INTEGER { utcFile.dwLowDateTime, utcFile.dwHighDateTime }.QuadPart - (int64_t) ULARGE_INTEGER { locFile.dwLowDateTime, locFile.dwHighDateTime }.QuadPart) / 600000000;
    daylight = zone.DaylightDate.wMonth != 0 && offset == (int64_t) zone.Bias + zone.DaylightBias;

    if (GetDateFormatEx (LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, (int) std::size (date), nullptr) == 0
        || GetTimeFormatEx (LOCALE_NAME_USER_DEFAULT, 0, &local, nullptr, time, (int) std::size (time)) == 0)
    {
        return value;
    }

    //  The user's format may have a narrow no-break space before AM or PM,
    //  which this text's code page lacks.
    when = std::wstring (date) + L" " + time;
    std::replace (when.begin(), when.end(), L'\x202F', L' ');

    return TextEncoding::WideToNarrow (when) + " " + GetZoneName (zone, daylight) + "\n(" + value + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::GetZoneName
//
//  Windows has only a zone's full name; ICU, part of Windows since 1903, has
//  the short one for the user's locale. Where the locale has no short name,
//  ICU returns an offset, as GMT+2.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::GetZoneName (const TIME_ZONE_INFORMATION & zone, bool daylight)
{
    using OpenFn    = void * (__cdecl *) (const wchar_t *, int32_t, const char *, int, int *);
    using CloseFn   = void   (__cdecl *) (void *);
    using DisplayFn = int32_t (__cdecl *) (const void *, int, const char *, wchar_t *, int32_t, int *);

    static constexpr int  s_kShortStandard = 1;
    static constexpr int  s_kShortDaylight = 3;

    HMODULE    icu        = LoadLibraryExW (L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    OpenFn     open       = (icu != nullptr) ? (OpenFn)    GetProcAddress (icu, "ucal_open")                    : nullptr;
    CloseFn    close      = (icu != nullptr) ? (CloseFn)   GetProcAddress (icu, "ucal_close")                   : nullptr;
    DisplayFn  display    = (icu != nullptr) ? (DisplayFn) GetProcAddress (icu, "ucal_getTimeZoneDisplayName")  : nullptr;
    void     * calendar   = nullptr;
    int        status     = 0;
    int32_t    length     = 0;
    wchar_t    name[64]   = {};



    if (open != nullptr && close != nullptr && display != nullptr)
    {
        calendar = open (nullptr, 0, nullptr, 0, &status);

        if (status <= 0 && calendar != nullptr)
        {
            length = display (calendar, daylight ? s_kShortDaylight : s_kShortStandard, nullptr, name, (int32_t) std::size (name), &status);
        }

        if (calendar != nullptr)
        {
            close (calendar);
        }
    }

    if (icu != nullptr)
    {
        FreeLibrary (icu);
    }

    return TextEncoding::WideToNarrow ((status <= 0 && length > 0) ? std::wstring (name, (size_t) length)
                                                                  : std::wstring (daylight ? zone.DaylightName : zone.StandardName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeMachines
//
//  The WOZ spec's requires_machine codes, separated by |, as the machines'
//  names, one a line. A code the spec doesn't define is kept as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeMachines (const std::string & codes)
{
    static constexpr const char *  s_kppszMachines[][2] =
    {
        { "2",   "Apple ]["            },
        { "2+",  "Apple ][+"           },
        { "2e",  "Apple //e"           },
        { "2c",  "Apple //c"           },
        { "2e+", "Enhanced Apple //e"  },
        { "2gs", "Apple IIgs"          },
        { "2c+", "Apple //c Plus"      },
        { "3",   "Apple ///"           },
        { "3+",  "Apple /// Plus"      },
    };
    std::string  text;
    std::string  code;
    size_t       start = 0;
    size_t       bar   = 0;



    while (start <= codes.size())
    {
        bar   = codes.find ('|', start);
        bar   = (bar == std::string::npos) ? codes.size() : bar;
        code  = codes.substr (start, bar - start);
        start = bar + 1;

        if (code.empty())
        {
            continue;
        }

        for (const auto & machine : s_kppszMachines)
        {
            if (code == machine[0])
            {
                code = machine[1];
                break;
            }
        }

        text += (text.empty() ? "" : "\n") + code;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::FormatDetailLine
//
//  A value nobody recorded produces NOTHING, rather than a label followed by
//  empty space. That is what lets the callers below offer every field they know
//  how to read without also deciding, field by field, whether this particular
//  image answered -- and it keeps a listing of a sparse image from being mostly
//  blank labels.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::FormatDetailLine (const char * label, const std::string & value)
{
    HRESULT       hr           = S_OK;   // vestigial, for the bail
    const size_t  kLabelColumn = 16;
    bool          hasValue     = !value.empty();
    std::string   text;



    BAIL_OUT_IF (!hasValue, S_OK);

    text = std::string ("  ") + label;

    while (text.size() < kLabelColumn)
    {
        text += " ";
    }

    //  A label that fills the column still gets a gap before its value.
    if (text.size() > kLabelColumn || text.back() != ' ')
    {
        text += "  ";
    }

    //  A value of several lines has each line after the first under the
    //  first, in the value column.
    for (size_t at = 0, next = 0; at <= value.size(); at = next + 1)
    {
        next = value.find ('\n', at);
        next = (next == std::string::npos) ? value.size() : next;

        text += (at > 0 ? std::string (kLabelColumn, ' ') : std::string()) + value.substr (at, next - at) + "\n";
    }

Error:
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::FormatDetailHeading
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::FormatDetailHeading (const char * heading)
{
    return std::string (heading) + ":\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeWozChunks
//
//  What a WOZ image records about itself: who imaged it, what it is, how much
//  of the surface carries data, and -- for a commercially pressed disk -- its
//  title and publisher. An image set to load at real speed also has a load
//  speed line.
//
//  THE QUARTER-TRACK COUNT IS REAL INFORMATION AND NOT TRIVIA. The head steps
//  in quarter tracks; a disk written on half or quarter tracks is a copy
//  protection, deliberately unreadable by a drive that only visits whole ones.
//  When the positions carrying data outnumber the track slots behind them, the
//  image is telling the reader why an ordinary catalog was never going to work.
//
//  META arrives as UTF-8, which the format specifies, and is converted to the
//  code page the rest of these strings are in -- so the diagnostic reaching the
//  output boundary is in ONE encoding rather than a mixture the boundary would
//  then have to guess about.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeWozChunks (const std::vector<Byte> & fileBytes)
{
    HRESULT                 hr        = S_OK;   // vestigial, for the bail
    WozLoader::Description  woz;
    std::string             text;
    std::string             media;
    char                    note[160] = {};
    bool                    customs   = false;
    bool                    isReal    = false;



    WozLoader::Describe (fileBytes, woz);

    BAIL_OUT_IF (!woz.isWoz, S_OK);

    snprintf (note, sizeof (note), "WOZ %d, INFO chunk version %d",
              woz.wozVersion, woz.infoVersion);

    text += FormatDetailHeading ("WOZ info");
    text += FormatDetailLine ("format",  note);
    text += FormatDetailLine ("creator", woz.creator);

    media = (woz.diskType == WozLoader::kDiskType525) ? "5.25-inch"
          : (woz.diskType == WozLoader::kDiskType35)  ? "3.5-inch"
                                                      : "size not recorded";

    //  One fact a line, each under the one before.
    if (woz.writeProtected) { media += "\nwrite-protected"; }
    if (woz.synchronized)   { media += "\ntracks synchronized"; }
    if (woz.cleaned)        { media += "\ndrive noise cleaned"; }

    text += FormatDetailLine ("media", media);

    if (woz.hasBootSectorFormat)
    {
        const char *  boot =
            (woz.bootSectorFormat == WozLoader::kBootSector16)   ? "16-sector"
          : (woz.bootSectorFormat == WozLoader::kBootSector13)   ? "13-sector"
          : (woz.bootSectorFormat == WozLoader::kBootSectorBoth) ? "13- and 16-sector"
                                                                 : "not recorded";

        text += FormatDetailLine ("boots as", boot);
    }

    if (WozRealSpeedTag::TryRead (fileBytes, isReal) && isReal)
    {
        text += FormatDetailLine ("load speed", "real speed");
    }

    if (!woz.meta.empty())
    {
        text += FormatDetailHeading (kMetaHeading);
    }

    // The named fields first, then whatever else the image chose to record.
    for (const auto & highlight : s_kppszMetaHighlights)
    {
        for (const WozLoader::MetaField & field : woz.meta)
        {
            if (field.key == highlight[0])
            {
                std::string  value = TextEncoding::Utf8ToNarrow (field.value);

                text += FormatDetailLine (highlight[1], (field.key == "requires_machine") ? DescribeMachines (value) : SplitMetaValues (value));
                break;
            }
        }
    }

    for (const WozLoader::MetaField & field : woz.meta)
    {
        bool  highlighted = false;

        for (const auto & highlight : s_kppszMetaHighlights)
        {
            if (field.key == highlight[0])
            {
                highlighted = true;
                break;
            }
        }

        if (!highlighted && WozLoader::IsStandardMetaKey (field.key))
        {
            std::string  label = field.key;

            for (char & c : label)
            {
                c = (c == '_') ? ' ' : c;
            }

            std::string  value = TextEncoding::Utf8ToNarrow (field.value);

            text += FormatDetailLine (label.c_str(), (field.key == "image_date") ? DescribeImageDate (value) : SplitMetaValues (value));
        }
    }

    //  The keys the WOZ reference doesn't define, as the image has them.
    for (const WozLoader::MetaField & field : woz.meta)
    {
        if (!WozLoader::IsStandardMetaKey (field.key))
        {
            text += customs ? std::string() : FormatDetailHeading (kCustomHeading);
            text += FormatDetailLine (field.key.c_str(), TextEncoding::Utf8ToNarrow (field.value));
            customs = true;
        }
    }

    text += DescribeStamp (fileBytes);
    text += FormatDetailHeading ("Casso analysis");

    snprintf (note, sizeof (note),
              "%d tracks of bits, on %d of the 160 quarter-track positions",
              woz.trackSlotsWithData, woz.quarterTracksWithData);

    text += FormatDetailLine ("surface", note);

    //  Flux timing came with WOZ 2.1; an earlier image stores bits alone.
    if (woz.fluxSlotsWithData > 0)
    {
        snprintf (note, sizeof (note), "%d %s stored as flux timing", woz.fluxSlotsWithData, (woz.fluxSlotsWithData == 1) ? "track" : "tracks");
    }
    else
    {
        snprintf (note, sizeof (note), "%s", (woz.wozVersion < 2) ? "none, as WOZ 1 has no flux tracks" : "none");
    }

    text += FormatDetailLine ("flux", note);

Error:
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeStamp
//
//  A WOZ image's format stamp under its heading: where it came from, what
//  wrote it and when, the capture's reads, the address and data prologs it
//  lists other than the standard ones, and how many tracks changed after it
//  was written. Empty for an image without one.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeStamp (const std::vector<Byte> & fileBytes)
{
    static const std::vector<Byte>  kStandard[] = { { 0xD5, 0xAA, 0x96 }, { 0xD5, 0xAA, 0xB5 }, { 0xD5, 0xAA, 0xAD } };
    std::string                     text;
    std::string                     stored;
    std::string                     marks;
    StampState                      state       = StampState::Absent;
    FormatStamp                     stamp;
    std::set<std::string>           seen;
    int                             changed     = 0;



    FormatStampChunk::GetStampFromFile (fileBytes, stored, state, stamp);

    if (state == StampState::Absent)
    {
        return text;
    }

    text += FormatDetailHeading ("Format stamp");

    if (state == StampState::Unreadable)
    {
        text += FormatDetailLine ("stamp", "written by a later version of Casso");
        return text;
    }

    text += FormatDetailLine ("source",  stamp.source == StampSource::Capture ? "CassoLink capture" : "disk inspector");
    text += FormatDetailLine ("written", stamp.writer + ", " + stamp.written);

    if (stamp.hasCapture)
    {
        text += FormatDetailLine ("capture", std::to_string (stamp.capture.reads) + " reads" + (stamp.capture.isSynchronized ? ", tracks placed relative to track 0" : ""));
    }

    for (const StampTrack & track : stamp.tracks)
    {
        for (const std::vector<Byte> & mark : track.addressPrologs)
        {
            bool  isStandard = std::ranges::find (kStandard, mark) != std::end (kStandard);

            if (!isStandard && seen.insert ("address " + FormatStampJson::NibblesToText (mark)).second)
            {
                marks += (marks.empty() ? "" : "\n") + std::string ("address ") + FormatStampJson::NibblesToText (mark);
            }
        }

        for (const std::vector<Byte> & mark : track.dataPrologs)
        {
            bool  isStandard = std::ranges::find (kStandard, mark) != std::end (kStandard);

            if (!isStandard && seen.insert ("data " + FormatStampJson::NibblesToText (mark)).second)
            {
                marks += (marks.empty() ? "" : "\n") + std::string ("data ") + FormatStampJson::NibblesToText (mark);
            }
        }

        changed += track.isChangedAfterCapture ? 1 : 0;
    }

    text += FormatDetailLine ("tracks", std::to_string (stamp.tracks.size()) + (changed > 0 ? ", " + std::to_string (changed) + " changed since stamped" : std::string()));
    text += FormatDetailLine ("marks",  marks.empty() ? std::string ("standard") : marks);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeContainerHeader
//
//  A 2IMG or Disk Copy 4.2 image's header, as label and value lines under a
//  heading, as the WOZ chunks are listed. Empty for any other file.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeContainerHeader (const std::vector<Byte> & fileBytes)
{
    HRESULT           hr      = S_OK;   // vestigial, for the bail
    TwoImgHeader      twoImg;
    DiskCopy42Header  diskCopy;
    vector<Byte>      payload;
    std::string       error;
    std::string       text;



    if (TwoImgContainer::IsTwoImg (fileBytes))
    {
        hr = TwoImgContainer::Parse (fileBytes, twoImg, payload, error);
        CHR (hr);

        text += FormatDetailHeading ("2IMG header");
        text += FormatDetailLine ("creator", std::string (twoImg.creator.begin(), twoImg.creator.end()));
        text += FormatDetailLine ("order",   twoImg.format == TwoImgHeader::kFormatDosOrder    ? "DOS 3.3 sectors"
                                           : twoImg.format == TwoImgHeader::kFormatProDosOrder ? "ProDOS blocks"
                                                                                               : "nibbles");
        text += FormatDetailLine ("locked",  (twoImg.flags & TwoImgHeader::kFlagLocked) != 0 ? "yes" : "no");

        if ((twoImg.flags & TwoImgHeader::kFlagVolumeValid) != 0)
        {
            text += FormatDetailLine ("volume", std::to_string (twoImg.flags & 0xFF));
        }

        if (!twoImg.comment.empty())
        {
            text += FormatDetailLine ("comment", twoImg.comment);
        }

        if (!twoImg.creatorData.empty())
        {
            text += FormatDetailLine ("creator data", std::format ("{} bytes", twoImg.creatorData.size()));
        }
    }
    else if (DiskCopy42Container::IsDiskCopy42 (fileBytes))
    {
        hr = DiskCopy42Container::Parse (fileBytes, diskCopy, payload, error);
        CHR (hr);

        text += FormatDetailHeading ("Disk Copy 4.2 header");
        text += FormatDetailLine ("name",     diskCopy.name);
        text += FormatDetailLine ("size",     std::format ("{}K", diskCopy.dataSize / 1024));
        text += FormatDetailLine ("checksum", diskCopy.isDataChecksumBad ? "doesn't match the data; the image opens read-only" : "matches");
        text += FormatDetailLine ("tags",     std::format ("{} bytes", diskCopy.tagSize));
    }

Error:
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeSurface
//
//  What the decoded sectors show, which is a different question from what the
//  container claims.
//
//  "BOOTABLE, NO FILESYSTEM" IS THE TRUE ANSWER FOR A GREAT MANY DISKS and is
//  the one worth saying out loud. Track 0 sector 0 is what the drive's ROM
//  reads and jumps into; a disk whose first sector holds a program boots and
//  runs, whatever it does about files afterwards. This project's own demo disk is
//  exactly that, and reporting only "no filesystem" describes it as though it
//  were broken.
//
//  The per-track decode outcome comes from the read that already happened, so
//  it costs nothing and says the thing a copy-protected disk most wants
//  understood: the tracks are there, they simply are not standard sectors.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeSurface (const OpenedImage & opened, bool bootSector)
{
    int                     complete     = 0;
    int                     partial      = 0;
    int                     unformatted  = 0;
    int                     empty        = 0;
    int                     partialTrack = 0;
    int                     trackCount   = opened.report.GetTrackCount();
    int                     track        = 0;
    size_t                  i            = 0;
    bool                    bitStream    = trackCount > 0;
    bool                    trackZeroOk  = true;
    bool                    bootCode     = false;
    BootSectorKind          bootKind     = BootSectorKind::Other;
    std::string             text;
    char                    note[512]    = {};
    WozLoader::Description  woz;



    WozLoader::Describe (opened.fileBytes, woz);

    // Geometry belongs to a SECTOR-ORDER file and to nothing else. Printing it
    // for a bit-stream image would describe the buffer this tool decoded into
    // rather than the disk, and for a disk that decoded into almost none of it
    // that is an actively misleading thing to say.
    if (!bitStream)
    {
        snprintf (note, sizeof (note), "%d tracks, %d sectors, %d bytes per sector",
                  NibbleFormat::kTrackCount,
                  NibbleFormat::kSectorsPerTrack,
                  NibbleFormat::kSectorByteSize);

        text += FormatDetailLine ("geometry", note);
    }

    for (track = 0; track < trackCount; track++)
    {
        switch (opened.report.GetOutcome (track))
        {
            case TrackDecodeOutcome::Complete:    complete++;    break;
            case TrackDecodeOutcome::Partial:     partial++;     partialTrack = track; break;
            case TrackDecodeOutcome::Unformatted: unformatted++; break;
            default:                                             break;
        }

        //  A whole track with no track on it has nothing to decode.
        if (opened.report.GetOutcome (track) == TrackDecodeOutcome::Unformatted
            && (size_t) track < woz.wholeTrackHasData.size() && !woz.wholeTrackHasData[(size_t) track])
        {
            unformatted--;
            empty++;
        }
    }

    if (bitStream)
    {
        trackZeroOk = opened.report.GetOutcome (0) == TrackDecodeOutcome::Complete;

        // NO CAUSE IS ASSERTED, only the count. A track that will not decode
        // as standard sectors may be protected, may be a format this tool does
        // not read, or may be damaged, and nothing available here separates the
        // three. What IS worth saying is that the first of those is ordinary,
        // so a reader does not conclude their disk is broken.
        //  A count of zero goes unsaid. A partial track has sectors, but some
        //  are missing or appear twice; an unformatted one has none at all.
        std::string  decoded;

        snprintf (note, sizeof (note), "%d of %d whole tracks have all 16 standard sectors", complete, trackCount);
        decoded = note;

        //  One count a line, each under the one before.
        if (partial > 0)
        {
            if (partial == 1)
            {
                snprintf (note, sizeof (note), "\nTrack %d has only %d of its 16 sectors", partialTrack, std::popcount (opened.report.GetCoverage (partialTrack)));
            }
            else
            {
                snprintf (note, sizeof (note), "\n%d tracks have only some of their 16 sectors", partial);
            }

            decoded += note;
        }

        if (unformatted > 0)
        {
            snprintf (note, sizeof (note), "\n%d %s no sectors at all",
                      unformatted, (unformatted == 1) ? "track has" : "tracks have");
            decoded += note;
        }

        if (empty > 0)
        {
            snprintf (note, sizeof (note), "\n%d whole-track %s empty", empty, (empty == 1) ? "position is" : "positions are");
            decoded += note;
        }

        text += FormatDetailLine ("decoded", decoded);

        //  Tracks between the whole ones are evidence of copy protection;
        //  with none, an undecoded disk is only a possibility of it.
        if (woz.slotsOffWholeTracks > 0)
        {
            snprintf (note, sizeof (note), "%d quarter-track %s data, a common copy protection",
                      woz.positionsOffWholeTracks, (woz.positionsOffWholeTracks == 1) ? "position contains" : "positions contain");
            text += FormatDetailLine ("note", note);
        }
        else if (complete == 0)
        {
            text += FormatDetailLine ("note", "copy-protected disks often use their own track format");
        }
    }

    // ZEROS IN THE BUFFER MEAN TWO DIFFERENT THINGS and only one of them is
    // "blank". A track that decoded cleanly and holds zeros really is empty; a
    // track that never decoded reads back as zeros too, and calling that one
    // blank would tell somebody their bootable disk does not boot.
    if (bootSector && !trackZeroOk && !opened.report.IsSectorRecovered (0, 0))
    {
        text += FormatDetailLine ("boot sector", "track 0 doesn't have a standard sector 0, so its contents are unknown");
    }
    else if (bootSector)
    {
        for (i = 0; i < (size_t) NibbleFormat::kSectorByteSize && i < opened.sectors.size(); i++)
        {
            if (opened.sectors[i] != 0)
            {
                bootCode = true;
                break;
            }
        }

        bootKind = AppleIIIBootSector::GetKind (std::span<const Byte> (opened.sectors).first ((std::min) (opened.sectors.size(), (size_t) NibbleFormat::kSectorByteSize)));

        if (bootKind != BootSectorKind::Other)
        {
            text += FormatDetailLine (kFileSystemLabel, bootKind == BootSectorKind::Sos ? "none (SOS boot sector)" : "none (Apple /// boot sector)");
        }

        text += FormatDetailLine ("boot sector",
                                  bootCode ? "this disk is bootable (sector 0 contains boot code)"
                                           : "this disk is not bootable (sector 0 is blank)");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeUnrecognizedImage
//
//  What is left to say once neither filesystem is there, which on real disks is
//  a great deal.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeUnrecognizedImage (const OpenedImage & opened)
{
    std::string  saves = DescribeInfocomSaves (opened);



    return DescribeWozChunks (opened.fileBytes) + DescribeContainerHeader (opened.fileBytes) + saves + DescribeSurface (opened, saves.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribePartitions
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribePartitions (const std::vector<Byte> & fileBytes, const std::string & imagePath)
{
    HRESULT                      hr          = S_OK;
    PartitionLayoutKind          kind        = PartitionLayoutKind::None;
    std::vector<PartitionEntry>  entries;
    std::string                  text;
    std::string                  system;
    size_t                       systemWidth = 0;



    hr = PartitionAccess::List (fileBytes, imagePath, kind, entries);
    CHR (hr);
    BAIL_OUT_IF (entries.empty(), S_OK);

    for (const PartitionEntry & entry : entries)
    {
        systemWidth = (std::max) (systemWidth, strlen (GetPartitionSystem (entry)));
    }

    text = std::format ("{} partitions. Choose one with --partition and its number or volume name:\n\n",
                        PartitionLayout::GetLayoutName (kind));

    for (const PartitionEntry & entry : entries)
    {
        text += std::format ("  {:>3}  {:<{}}  {} ({})\n",
                             entry.partition.index,
                             GetPartitionSystem (entry),
                             systemWidth,
                             PartitionAccess::GetVolumeLabel (entry),
                             PartitionAccess::FormatSize (entry.byteCount));
    }

Error:
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::GetPartitionSystem
//
////////////////////////////////////////////////////////////////////////////////

const char * DiskImageSession::GetPartitionSystem (const PartitionEntry & entry)
{
    return entry.partition.volumeKind == VolumeKind::Unknown ? "-" : VolumeImage::GetSystemName (entry.partition.volumeKind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::ResolvePartition
//
//  A number selects that partition. Anything else is a volume name, matched
//  without regard to case, with or without a leading slash.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageSession::ResolvePartition (
    const std::vector<Byte>  & fileBytes,
    const std::string        & imagePath,
    const std::string        & partition,
    std::string              & outPath,
    std::string              & outError)
{
    HRESULT                              hr        = S_OK;
    PartitionLayoutKind                  kind      = PartitionLayoutKind::None;
    std::vector<PartitionEntry>          entries;
    std::vector<const PartitionEntry *>  matches;
    std::string                          wanted    = partition;
    bool                                 isNumber  = !partition.empty() && std::all_of (partition.begin(), partition.end(), [] (char c) { return c >= '0' && c <= '9'; });
    int                                  number    = isNumber ? atoi (partition.c_str()) : 0;
    bool                                 found     = false;
    bool                                 hasLayout = false;



    hr = PartitionAccess::List (fileBytes, imagePath, kind, entries);
    CHR (hr);

    hasLayout = !entries.empty();
    CBRF (hasLayout, outError = "has no partitions");

    if (!wanted.empty() && wanted[0] == '/')
    {
        wanted.erase (0, 1);
    }

    for (const PartitionEntry & entry : entries)
    {
        bool  isMatch = isNumber ? entry.partition.index == number
                                 : _stricmp (PartitionAccess::GetVolumeLabel (entry).c_str(), wanted.c_str()) == 0;

        if (isMatch)
        {
            matches.push_back (&entry);
        }
    }

    found = !matches.empty();
    CBRF (found, outError = std::format ("has no partition {}", partition));

    if (matches.size() > 1)
    {
        outError = std::format ("has more than one partition called {}. Choose one by its number:\n", partition);

        for (const PartitionEntry * match : matches)
        {
            outError += std::format ("  {:>3}  {}\n", match->partition.index, GetPartitionSystem (*match));
        }

        CBRF (false, S_OK);
    }

    outPath = imagePath + "|" + matches[0]->step;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeInfocomSaves
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeInfocomSaves (const OpenedImage & opened)
{
    std::vector<InfocomSave::Position>  positions;
    std::string                         text;



    InfocomSave::FindPositions (opened.sectors, positions);

    if (!positions.empty())
    {
        text = FormatDetailHeading ("Infocom saved game");

        for (const InfocomSave::Position & position : positions)
        {
            text += FormatDetailLine (std::format ("position {}", position.number).c_str(), InfocomSave::Describe (position));
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::OpenImage
//
//  Reads the image, normalizes its sector order, and identifies the filesystem.
//  Each failure explains itself rather than collapsing into one message,
//  because "cannot read the file" and "read it but do not recognize it" send
//  the user somewhere different.
//
//  IT ALSO RECORDS THE SIZE AND MODIFICATION TIME, HERE AND NOWHERE ELSE. The
//  staleness check compares what the file looked like when its contents were
//  taken against what it looks like at the moment of commit; a stamp taken any
//  later than this agrees with itself and closes no window at all.
//
//  A stamp the platform declines to give is recorded as ABSENT rather than as
//  zero, so a commit can refuse instead of silently comparing two zeros and
//  concluding nothing changed. Reading does not need it and is unaffected.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageSession::OpenImage (
    const std::string  & imagePath,
    OpenedImage        & outOpened,
    DiskCommandResult  & result,
    bool                 requireFilesystem)
{
    HRESULT         hr         = S_OK;
    bool            named      = !imagePath.empty();
    bool            identified = false;
    HRESULT         statHr     = S_OK;
    MountDiagnosis  diagnosis;
    vector<Byte>    fileBytes;



    outOpened.imagePath = imagePath;

    //  Unreachable through the runner, which reports missing operands before
    //  any command runs; kept for a caller reaching the session directly. The
    //  sentence matches the runner's; the usage block is the runner's to print.
    CBRFEx (named, E_INVALIDARG,
            (result.diagnostics += "Error: required parameter <image> missing\n",
             result.exitStatus   = DiskCommandResult::kNoOutput));

    //  The reason clause comes from the shared diagnosis rather than being
    //  written here, so the console and the emulator refuse the same file with
    //  the same sentence. The read failure is the one this function diagnoses
    //  itself: it owns the file I/O, and nothing further in ever sees it.
    hr = m_fileIo.ReadAllBytes (imagePath, fileBytes);
    CHRF (hr, (diagnosis.failure = MountFailure::FileUnreadable,
               result.Fail (imagePath, "", diagnosis.Describe())));

    statHr                    = m_fileIo.Stat (imagePath, outOpened.stamp);
    outOpened.stampRecorded   = SUCCEEDED (statHr);
    outOpened.fileBytes       = fileBytes;

    hr = VolumeImage::Load (fileBytes, imagePath, outOpened.sectors, outOpened.report, diagnosis);
    CHRF (hr, result.Fail (imagePath, "", diagnosis.Describe()));

    outOpened.kind = VolumeImage::DetectFilesystem (outOpened.sectors);

    //  A CP/M partition's geometry is in its map, not in its sectors.
    PartitionAccess::DetectCpmPartition (m_fileIo, imagePath, outOpened.cpm);

    if (outOpened.cpm.has_value())
    {
        outOpened.kind = VolumeKind::Cpm;
    }

    if (outOpened.kind == VolumeKind::Unknown)
    {
        outOpened.kind = m_chosenKind;
    }

    // THE STATUS AND THE STREAM BOTH STAY WHAT THEY WERE. A caller still
    // got no catalog, so this is still status 2 and still goes to the error
    // stream -- a script that pipes a listing must not suddenly find a
    // survey in the pipe. What changed is only how much the message says.
    identified = outOpened.kind != VolumeKind::Unknown || !requireFilesystem;

    if (!identified)
    {
        std::string  partitions = DescribePartitions (outOpened.fileBytes, imagePath);



        result.Fail (imagePath, "", kNoFilesystemText);
        result.diagnostics += partitions.empty() ? DescribeUnrecognizedImage (outOpened) : partitions;
        CBRF (identified, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::RefuseCommit
//
//  One place that turns a refused commit into what the user sees, so a path
//  cannot report the reason without also setting the status, or the other way
//  round.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageSession::RefuseCommit (
    const std::string  & imagePath,
    const std::string  & reason,
    DiskCommandResult  & result)
{
    result.diagnostics += DiskCommandResult::FormatFailure (imagePath, "", reason) + "\n";
    result.exitStatus   = DiskCommandResult::kNoOutput;

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeCommitFailure
//
//  By the step the commit reached. Before the write, the only failure is
//  finding no free name for the temporary; a failed flush is a failed write
//  of the temporary as far as the user can act on it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeCommitFailure (HRESULT hr, CommitPlan::Step step)
{
    std::string  sentence;



    switch (step)
    {
        case CommitPlan::Step::WriteTemporary:
        case CommitPlan::Step::FlushTemporary:
            sentence = DescribeTemporaryWriteFailure (hr);
            break;

        case CommitPlan::Step::Replace:
            sentence = DescribeReplaceFailure (hr);
            break;

        default:
            sentence = "already has that many temporary files beside it. Remove them and try again";
            break;
    }

    return sentence;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeReplaceFailure
//
//  WRITE PROTECTION ARRIVES HERE AND NOWHERE ELSE when it comes from the host
//  file's read-only attribute. Nothing about the image's contents says it may
//  not be written, so the volume layer computes a perfectly good new image and
//  the platform refuses at the last step. Reporting that as a generic failure
//  would leave the user with a refusal and no idea which of the two things to
//  fix.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeReplaceFailure (HRESULT hr)
{
    std::string  sentence = "could not be replaced. It may be read-only or in use";



    if (hr == HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED))
    {
        sentence = "is write-protected. Clear its read-only attribute "
                   "and try again. Nothing was written";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT))
    {
        sentence = "is on a write-protected disk, so nothing was written";
    }

    return sentence;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::DescribeTemporaryWriteFailure
//
//  The new bytes go to a temporary file in the image's folder first, so this
//  is the first write that touches the host filesystem, and the first place a
//  bad name or a bad folder shows up. The temporary's name is derived from the
//  image's, so a name Windows rejects is reported as the image's own name.
//
//  The Win32 code decides the sentence. A guess at the cause sends the user to
//  fix the wrong thing: a file name with a character Windows does not allow
//  was once reported as a read-only or full folder.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImageSession::DescribeTemporaryWriteFailure (HRESULT hr)
{
    std::string  sentence = "could not be written";



    if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_NAME))
    {
        sentence = "is not a valid file name";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_PATH_NOT_FOUND))
    {
        sentence = "could not be written. Its folder does not exist";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED))
    {
        sentence = "could not be written. Its folder is read-only, or you do not have "
                   "permission to write there";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_DISK_FULL) || hr == HRESULT_FROM_WIN32 (ERROR_HANDLE_DISK_FULL))
    {
        sentence = "could not be written. The disk is full";
    }

    return sentence;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::CommitImage
//
//  The whole of putting a computed image where the old one was, in the order
//  the guarantees require: refuse while somebody else has it, refuse if it
//  moved under us, write the new bytes somewhere they cannot be mistaken for
//  the image, and only then let them become the image in one step.
//
//  NOTHING HERE MAY LEAVE THE TARGET PART-WRITTEN, which is why the new bytes
//  never go near it. They go to a temporary beside it and arrive by an atomic
//  replace, so an interruption at any point leaves either the old image or the
//  new one, and never a mixture.
//
//  THE CLEANUP IS DRIVEN BY THE PLAN, NOT BY EACH FAILURE PATH. A removal
//  written beside each bail-out is a removal the next bail-out forgets: the
//  ordering rule is asked once, at the single exit, from a record of how far
//  the sequence actually got. That record tracks the furthest step ATTEMPTED,
//  because a write that failed halfway is exactly the case with a partial file
//  sitting there and exactly the case a reader assumes is clean.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageSession::CommitImage (
    const OpenedImage   & opened,
    const vector<Byte>  & newImageBytes,
    DiskCommandResult   & result)
{
    HRESULT               hr         = S_OK;
    bool                  held       = false;
    bool                  stale      = false;
    bool                  isWritable = true;
    std::string           flag;
    CommitPlan::Progress  progress;
    FileStamp             observed;



    // The probe comes first because it is the only check that costs nothing to
    // be wrong about: refusing before anything exists leaves no cleanup to get
    // right. It catches another TOOL holding the file and cannot catch this
    // emulator, which keeps no handle on a mounted image.
    progress.furthestAttempted = CommitPlan::Step::Probe;

    held = m_fileIo.IsHeldByAnotherProcess (opened.imagePath);
    CBRFEx (!held, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION),
            RefuseCommit (opened.imagePath, kInUseRefusalText, result));

    //  A WOZ or 2IMG image marked write-protected is write-protected in the
    //  emulated drives too.
    if (!opened.isNew)
    {
        flag       = VolumeImage::GetWriteProtectFlag (opened.fileBytes);
        isWritable = flag.empty();
    }

    CBRFEx (isWritable, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT),
            RefuseCommit (opened.imagePath, "is write-protected by " + flag + ", so nothing was written", result));

    progress.furthestAttempted = CommitPlan::Step::Reverify;

    //  A disk being made for the first time has nothing to have changed, so
    //  the check is skipped rather than failed. See OpenedImage::isNew.
    if (!opened.isNew)
    {
        CBRFEx (opened.stampRecorded, HRESULT_FROM_WIN32 (ERROR_CANT_ACCESS_FILE),
                RefuseCommit (opened.imagePath,
                              "could not be checked for changes when it was read, so it will "
                              "not be written over", result));

        hr = m_fileIo.Stat (opened.imagePath, observed);
        CHRF (hr, RefuseCommit (opened.imagePath,
                                "has gone away since it was read", result));

        stale = CommitPlan::IsStale (opened.stamp.sizeBytes, opened.stamp.modifiedUnix,
                                     observed.sizeBytes,     observed.modifiedUnix);

        // STG_E_NOTCURRENT says exactly this and nothing else -- the object
        // changed since it was last read. The Win32 table has no code for it,
        // and inventing a near-miss from it would read as a different problem
        // in a log.
        CBRFEx (!stale, STG_E_NOTCURRENT,
                RefuseCommit (opened.imagePath,
                              "changed since it was read. Nothing was written; read it "
                              "again and retry", result));
    }

    // The write, the metadata, the flush and the replace are DurableCommit's,
    // which removes its temporary on any failure. Which step it reached picks
    // the sentence, since each one fails for different reasons.
    hr = DurableCommit::Commit (m_fileIo, opened.imagePath, newImageBytes, m_invocationTag, CommitMode::Replace, progress);
    CHRF (hr, RefuseCommit (opened.imagePath, DescribeCommitFailure (hr, progress.furthestAttempted), result));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession::SaveAndCommit
//
//  The second half of every edit: render the new sector buffer back into the
//  container it came from, then put it where the old one was.
//
//  THE ORDER IS THE GUARANTEE. Rendering can still refuse -- a bit-stream image
//  whose edit lands on a track that cannot be re-encoded as standard sectors is
//  refused whole, never track by track -- and a refusal at that point has
//  touched nothing, because the commit has not begun. Committing first and
//  rendering afterwards is not a rearrangement of this; it is the half-written
//  image the all-or-nothing rule exists to forbid.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImageSession::SaveAndCommit (
    const OpenedImage          & opened,
    const vector<Byte>         & editedSectors,
    DiskCommandResult          & result,
    const std::optional<Byte>  & addressVolume)
{
    HRESULT       hr = S_OK;
    std::string   refusal;
    std::string   reason;
    vector<Byte>  newFileBytes;
    vector<Byte>  saved;



    hr     = VolumeImage::Save (opened.fileBytes, opened.imagePath, editedSectors,
                                newFileBytes, refusal);

    reason = refusal.empty()
           ? std::string ("could not be written back in the format it came from")
           : refusal;

    CHRF (hr, RefuseCommit (opened.imagePath, reason, result));

    if (addressVolume.has_value())
    {
        saved = std::move (newFileBytes);

        hr     = VolumeImage::SetAddressVolume (saved, opened.imagePath, *addressVolume, newFileBytes, refusal);
        reason = refusal.empty()
               ? std::string ("could not be rewritten with the new volume number")
               : refusal;

        CHRF (hr, RefuseCommit (opened.imagePath, reason, result));
    }

    hr = CommitImage (opened, newFileBytes, result);
    CHR (hr);

Error:
    return hr;
}
