#include "Pch.h"

#include "Ui/DiskInspector/InspectorText.h"
#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Devices/Disk/Rw18Format.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Stamp/FormatStampJson.h"
#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Devices/Disk/Inspector/FileMap/FileMap.h"
#include "Devices/Disk/Inspector/Repair/FileSystemCheck.h"
#include "Ui/DiskInspector/FileMapText.h"
#include "Ui/DiskInspector/PlatterGeometry.h"
#include "Core/NumberFormat.h"





//  Between items on a line.
static const std::wstring  s_kSeparator = std::wstring (L" ") + s_kpszMiddleDot + L" ";





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::BuildStampChips
//
//  One chip when the image's format stamp lists address or data prologs
//  other than the standard ones. The marks themselves are in the preview's
//  Format stamp section.
//
////////////////////////////////////////////////////////////////////////////////

vector<SummaryChip> InspectorText::BuildStampChips (const ImageDetails & image)
{
    vector<SummaryChip>  chips;
    bool                 isAddressCustom = false;
    bool                 isDataCustom    = false;



    if (image.stampState != StampState::Readable)
    {
        return chips;
    }

    for (const StampTrack & track : image.stamp.tracks)
    {
        isAddressCustom = isAddressCustom || HasCustomMark (track.addressPrologs);
        isDataCustom    = isDataCustom    || HasCustomMark (track.dataPrologs);
    }

    if (isAddressCustom || isDataCustom)
    {
        chips.push_back ({ SummaryChipKind::StampMarks,
                           isAddressCustom && isDataCustom ? L"Uses nonstandard address and data marks"
                         : isAddressCustom                 ? L"Uses nonstandard address marks"
                         :                                   L"Uses nonstandard data marks",
                           false });
    }

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::HasCustomMark
//
//  Whether any prolog is other than D5 AA 96, D5 AA B5 or D5 AA AD.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorText::HasCustomMark (const vector<vector<Byte>> & prologs)
{
    static const vector<Byte>  kStandard[] = { { 0xD5, 0xAA, 0x96 }, { 0xD5, 0xAA, 0xB5 }, { 0xD5, 0xAA, 0xAD } };



    return std::ranges::any_of (prologs, [] (const vector<Byte> & prolog) { return std::ranges::find (kStandard, prolog) == std::end (kStandard); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::BuildChips
//
//  In display order; a chip with a count of zero is left out, and so is the
//  volume chip on a disk with no standard sectors (FR-018).
//
////////////////////////////////////////////////////////////////////////////////

vector<SummaryChip> InspectorText::BuildChips (const DiskSummary & summary)
{
    vector<SummaryChip>  chips;
    std::wstring         good;



    chips.push_back ({ SummaryChipKind::Format, FormatDiskFormat (summary.format, summary.rw18Tracks > 0), false });

    if (summary.tracksWithData > 0)
    {
        chips.push_back ({ SummaryChipKind::TracksWithData, FormatCount (summary.tracksWithData, L"track with data", L"tracks with data"), false });
    }

    if (summary.sectorsFound > 0)
    {
        good = std::format (L"{} of {} sectors good", NumberFormat::FormatInteger (summary.sectorsGood), NumberFormat::FormatInteger (summary.sectorsFound));

        if (summary.sectorsNotChecked > 0)
        {
            good += std::format (L", {} not checked", NumberFormat::FormatInteger (summary.sectorsNotChecked));
        }

        if (summary.sectorsUnverified > 0)
        {
            good += std::format (L", {} unverified", NumberFormat::FormatInteger (summary.sectorsUnverified));
        }

        chips.push_back ({ SummaryChipKind::SectorsGood, good, summary.badSectors > 0 });
    }

    if (summary.rw18Found > 0)
    {
        good = std::format (L"{} of {} RW18 sectors good", NumberFormat::FormatInteger (summary.rw18Good), NumberFormat::FormatInteger (summary.rw18Found));
        chips.push_back ({ SummaryChipKind::Rw18Sectors, good, summary.rw18Good < summary.rw18Found });
    }

    if (summary.badSectors > 0)
    {
        chips.push_back ({ SummaryChipKind::BadSectors, FormatCount (summary.badSectors, L"bad sector", L"bad sectors"), true });
    }

    if (summary.nonstandardTracks > 0)
    {
        chips.push_back ({ SummaryChipKind::Nonstandard, FormatCount (summary.nonstandardTracks, L"nonstandard track", L"nonstandard tracks"), false });
    }

    if (summary.unformattedTracks > 0)
    {
        chips.push_back ({ SummaryChipKind::Unformatted, FormatCount (summary.unformattedTracks, L"unformatted track", L"unformatted tracks"), false });
    }

    if (summary.fluxTracks > 0)
    {
        chips.push_back ({ SummaryChipKind::Flux, FormatCount (summary.fluxTracks, L"flux track", L"flux tracks"), false });
    }

    if (summary.damagedTracks > 0)
    {
        chips.push_back ({ SummaryChipKind::Damaged, FormatCount (summary.damagedTracks, L"damaged track", L"damaged tracks"), true });
    }

    if (summary.commonVolume >= 0 && summary.sectorsFound > 0)
    {
        chips.push_back ({ SummaryChipKind::Volume, std::format (L"Volume {}", summary.commonVolume), false });
    }

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::BuildBlockChips
//
//  An image of one volume has its file system, its volume name, its blocks,
//  its blocks in use, its files, not counting directories, and any
//  cross-linked blocks. A partitioned image has its partitions and its
//  blocks. Blocks in use are counted rather than free blocks, as the blocks
//  of an image past its volume's end are free on the map.
//
////////////////////////////////////////////////////////////////////////////////

vector<SummaryChip> InspectorText::BuildBlockChips (const BlockInspectorModel & model)
{
    vector<SummaryChip>                 chips;
    BlockInspectorModel::VolumeCounts   counts;
    bool                                hasVolume  = false;
    uint32_t                            first      = 0;
    int                                 partitions = 0;
    uint32_t                            blocks     = model.GetBlockCount();
    std::wstring                        volume;



    for (const BlockBand & band : model.GetBands())
    {
        //  A volume nested in a partition, such as DOS Master's, isn't one of
        //  the image's partitions.
        if (!band.isMap && !band.isNested)
        {
            first = partitions == 0 ? band.first : first;
            partitions++;
        }
    }

    hasVolume = partitions <= 1 && model.CountVolume (first, counts);

    if (partitions > 1)
    {
        chips.push_back ({ SummaryChipKind::Partitions, FormatCount (partitions, L"partition", L"partitions"), false });
    }
    else
    {
        chips.push_back ({ SummaryChipKind::Format, FormatFileSystem (counts.fileSystem), false });
    }

    if (hasVolume && !counts.volumeName.empty())
    {
        volume = counts.fileSystem == BlockFileSystem::ProDos || counts.fileSystem == BlockFileSystem::Sos ? L"/" + counts.volumeName : counts.volumeName;
        chips.push_back ({ SummaryChipKind::Volume, volume, false });
    }

    //  A ProDOS volume smaller than its image, such as a 140K volume in a
    //  32 MB partition, is counted at its size.
    if (hasVolume && (counts.fileSystem == BlockFileSystem::ProDos || counts.fileSystem == BlockFileSystem::Sos) &&
        counts.blocks != 0 && counts.blocks < blocks)
    {
        blocks = counts.blocks;
    }

    chips.push_back ({ SummaryChipKind::Blocks, FormatCount (static_cast<int> (blocks), L"block", L"blocks"), false });

    if (hasVolume && counts.fileSystem != BlockFileSystem::None)
    {
        chips.push_back ({ SummaryChipKind::BlocksUsed, counts.isSectors ? FormatCount (counts.used, L"sector used", L"sectors used") : FormatCount (counts.used, L"block used", L"blocks used"), false });
        chips.push_back ({ SummaryChipKind::Files, FormatCount (counts.files, L"file", L"files"), false });
    }

    if (hasVolume && counts.fileSystem != BlockFileSystem::None && counts.crossed > 0)
    {
        chips.push_back ({ SummaryChipKind::CrossLinked, counts.isSectors ? FormatCount (counts.crossed, L"cross-linked sector", L"cross-linked sectors") : FormatCount (counts.crossed, L"cross-linked block", L"cross-linked blocks"), true });
    }

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::BuildChips
//
//  The same with the file-system verdict after the format, in the
//  error color for Bad; a disk with nothing recorded doesn't get one.
//
////////////////////////////////////////////////////////////////////////////////

vector<SummaryChip> InspectorText::BuildChips (const DiskSummary & summary, FileSystemVerdict verdict)
{
    vector<SummaryChip>  chips = BuildChips (summary);
    std::wstring         text  = L"File system: " + FileSystemCheck::FormatVerdict (verdict);



    //  The chip is short: no file system as it is, and possible
    //  inconsistencies as the one word.
    if (verdict == FileSystemVerdict::None)
    {
        text = FileSystemCheck::FormatVerdict (verdict);
    }
    else if (verdict == FileSystemVerdict::Suspect)
    {
        text = L"Inconsistencies";
    }



    if (summary.tracksWithData > 0)
    {
        chips.insert (chips.begin() + 1, { SummaryChipKind::FileSystem, text, verdict == FileSystemVerdict::Bad });
    }

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::BuildChips
//
////////////////////////////////////////////////////////////////////////////////

vector<SummaryChip> InspectorText::BuildChips (const DiskAnalysis & analysis)
{
    vector<SummaryChip>  chips = BuildChips (analysis.summary, analysis.verdict);



    AddFileSystemChip (analysis.fileMaps, analysis.bootKind, chips);

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatMapFileSystem
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatMapFileSystem (MapFileSystem fileSystem)
{
    std::wstring  text;



    switch (fileSystem)
    {
        case MapFileSystem::None:                         break;
        case MapFileSystem::Dos33:  text = L"DOS 3.3";      break;
        case MapFileSystem::ProDos: text = L"ProDOS";       break;
        case MapFileSystem::Pascal: text = L"Apple Pascal"; break;
        case MapFileSystem::Cpm:    text = L"CP/M";         break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::AddFileSystemChip
//
//  First, as a block image's file system is. A disk with two file systems,
//  such as DOS 3.3 and ProDOS, has both in the one chip: "DOS 3.3 + ProDOS".
//
//  SOS and ProDOS have one volume format, so a volume with the SOS loader in
//  its first sector is SOS's. An Apple /// disk with no file system gets a
//  chip with its machine.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorText::AddFileSystemChip (const vector<FileMap> & fileMaps, BootSectorKind bootKind, vector<SummaryChip> & ioChips)
{
    std::wstring  text;



    for (const FileMap & map : fileMaps)
    {
        bool          isSos = map.fileSystem == MapFileSystem::ProDos && bootKind == BootSectorKind::Sos;
        std::wstring  name  = isSos ? FormatFileSystem (BlockFileSystem::Sos) : FormatMapFileSystem (map.fileSystem);

        if (!name.empty() && text.find (name) == std::wstring::npos)
        {
            text += (text.empty() ? L"" : L" + ") + name;
        }
    }

    if (text.empty() && bootKind != BootSectorKind::Other)
    {
        text = L"Apple ///";
    }

    if (!text.empty())
    {
        ioChips.insert (ioChips.begin(), { SummaryChipKind::FileSystemName, text, false });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatFileSystem
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatFileSystem (BlockFileSystem fileSystem)
{
    std::wstring  text = L"No file system";



    switch (fileSystem)
    {
        case BlockFileSystem::None:                      break;
        case BlockFileSystem::ProDos: text = L"ProDOS";  break;
        case BlockFileSystem::Sos:    text = L"SOS";     break;
        case BlockFileSystem::Pascal: text = L"Pascal";  break;
        case BlockFileSystem::Hfs:    text = L"HFS";     break;
        case BlockFileSystem::Dos33:  text = L"DOS 3.3"; break;
        case BlockFileSystem::Cpm:    text = L"CP/M";    break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::MakeReadAsCpmChip
//
////////////////////////////////////////////////////////////////////////////////

SummaryChip InspectorText::MakeReadAsCpmChip()
{
    SummaryChip  chip;



    chip.kind   = SummaryChipKind::ReadAsCpm;
    chip.text   = L"Read as CP/M";
    chip.isInfo = true;

    return chip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::MakeReadAsCpmTitleChip
//
//  The same chip for the caption, after the title, with its tip.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTitleChip InspectorText::MakeReadAsCpmTitleChip()
{
    DxuiTitleChip  chip;



    chip.text = MakeReadAsCpmChip().text;
    chip.tip  = kpszReadAsCpmTip;
    chip.kind = DxuiTitleChipKind::Info;

    return chip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatWindowTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatWindowTitle (const std::wstring & path, bool isWriteProtected, bool hasEdits, const std::wstring & mount, size_t & outMarkAt)
{
    std::wstring  title = L"Disk inspector - ";



    title    += isWriteProtected ? std::wstring (s_kpszLock) + L" " : std::wstring();
    title    += path;
    outMarkAt = hasEdits ? title.size() : std::wstring::npos;
    title    += mount.empty() ? std::wstring() : L" (mounted in " + mount + L")";

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatUnsavedChanges
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatUnsavedChanges (int count, LPCWSTR singular, LPCWSTR plural, const std::wstring & fileName)
{
    return L"There are unsaved changes to " + FormatCount (count, singular, plural) + L" in " + fileName + L".";
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatDiskFormat
//
//  A disk with standard tracks and RW18 tracks has both, as "16-sector and
//  RW18".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatDiskFormat (DiskFormatClass format, bool hasRw18)
{
    std::wstring  text;
    bool          isStandard = format == DiskFormatClass::ThirteenAndSixteen || format == DiskFormatClass::Sixteen || format == DiskFormatClass::Thirteen;



    switch (format)
    {
        case DiskFormatClass::NothingRecorded:    text = L"Nothing recorded";   break;
        case DiskFormatClass::ThirteenAndSixteen: text = L"13- and 16-sector"; break;
        case DiskFormatClass::Sixteen:            text = L"16-sector";          break;
        case DiskFormatClass::Thirteen:           text = L"13-sector";          break;
        case DiskFormatClass::Rw18:               text = L"RW18";               break;
        case DiskFormatClass::Nonstandard:        text = L"Nonstandard";        break;
        case DiskFormatClass::Unformatted:        text = L"Unformatted";        break;
        case DiskFormatClass::Damaged:            text = L"Damaged";            break;
    }

    if (isStandard && hasRw18)
    {
        text += L" and RW18";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatOrdinal
//
//  1st, 2nd, 3rd, 4th ... 11th, 12th, 13th ... 21st.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatOrdinal (int n)
{
    static constexpr int  kTens     = 10;
    static constexpr int  kHundreds = 100;



    LPCWSTR  suffix = L"th";
    int      teen   = n % kHundreds;



    if (teen < 11 || teen > 13)
    {
        switch (n % kTens)
        {
            case 1: suffix = L"st"; break;
            case 2: suffix = L"nd"; break;
            case 3: suffix = L"rd"; break;
            default:                break;
        }
    }

    return std::to_wstring (n) + suffix;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatCount
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatCount (int count, LPCWSTR singular, LPCWSTR plural)
{
    return NumberFormat::FormatInteger (static_cast<uint64_t> (count)) + L" " + (count == 1 ? singular : plural);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatTrackTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatTrackTitle (int quarterTrack)
{
    return L"Track " + InspectorFormat::FormatQuarterTrack (quarterTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatTrackClass
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatTrackClass (TrackClass trackClass)
{
    std::wstring  text;



    switch (trackClass)
    {
        case TrackClass::NothingRecorded:    text = L"Nothing recorded"; break;
        case TrackClass::Damaged:            text = L"Damaged";          break;
        case TrackClass::Sixteen:            text = L"16-sector";        break;
        case TrackClass::Thirteen:           text = L"13-sector";        break;
        case TrackClass::ThirteenAndSixteen: text = L"13- and 16-sector"; break;
        case TrackClass::Unformatted:        text = L"Unformatted";      break;
        case TrackClass::Nonstandard:        text = L"Nonstandard";      break;
        case TrackClass::Rw18:               text = L"RW18";             break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatTrackLine
//
//  "51,007 cells · 6,352 nibbles · 16 sectors, 16 good · flux" (FR-032).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatTrackLine (const TrackAnalysis * track)
{
    std::wstring  text = L"Nothing recorded on this quarter track";



    if (track != nullptr && track->framed.cellCount > 0)
    {
        text = NumberFormat::FormatInteger (track->framed.cellCount) + L" cells" + s_kSeparator
             + NumberFormat::FormatInteger (track->framed.nibbles.size()) + L" nibbles" + s_kSeparator
             + (track->sectorsFound > 0
                ? FormatCount (track->sectorsFound, L"sector", L"sectors") +
                  (track->sectorsBad > 0 ? std::format (L", {} bad", track->sectorsBad) : std::wstring()) +
                  (track->sectorsUnverified > 0 ? std::format (L", {} unverified", track->sectorsUnverified) : std::wstring())
                : track->rw18Found > 0
                ? FormatCount (track->rw18Found, L"RW18 sector", L"RW18 sectors") +
                  (track->rw18Good < track->rw18Found ? std::format (L", {} bad", track->rw18Found - track->rw18Good) : std::wstring()) +
                  (track->rw18Id >= 0 ? s_kSeparator + std::wstring (L"ID nibble ") + InspectorFormat::FormatHexByte (track->rw18Id) : std::wstring())
                : std::wstring (L"no standard sectors"));

        if (track->framed.isFlux)
        {
            text += s_kSeparator + std::wstring (L"flux");
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatMeasureLine
//
//  "300.6 RPM (199.6 ms per revolution) · mean cell 3.93µs (+0.5%) · longest sync 40
//  nibbles at cell 12,400", the turn and cell items on flux tracks only.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatMeasureLine (const TrackAnalysis & track)
{
    static constexpr double  kTicksPerMs = 8000.0;



    const TrackMeasurements &  m    = track.measurements;
    vector<std::wstring>       items;
    std::wstring               text;



    if (track.framed.isFlux && m.turnTicks > 0)
    {
        items.push_back (std::format (L"{:.1f} RPM ({:.1f} ms per revolution)", m.rpm, m.turnTicks / kTicksPerMs));
        items.push_back (L"mean cell " + InspectorFormat::FormatMicroseconds (m.meanCellTicks) + L" (" + InspectorFormat::FormatPercent (m.deviation) + L")");
    }

    if (m.longestSync.count > 0)
    {
        items.push_back (std::format (L"longest sync {} at cell {}", FormatCount (m.longestSync.count, L"nibble", L"nibbles"),
                                      NumberFormat::FormatInteger (m.longestSync.startCell)));
    }

    for (const std::wstring & item : items)
    {
        text += (text.empty() ? L"" : s_kSeparator) + item;
    }

    if (!text.empty() && text[0] >= L'a' && text[0] <= L'z')
    {
        text[0] = static_cast<wchar_t> (text[0] - L'a' + L'A');
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatSectorTooltip
//
//  "Sector $5", the address field's volume and track, and which checksum
//  failed (FR-039).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatSectorTooltip (const AnalyzedSector & sector, const TrackAnalysis & track)
{
    const LocatedField &  address = track.fields[sector.addressField];
    std::wstring          text;



    text = std::format (L"Sector {}\nAddress field: volume {}, track {}", InspectorFormat::FormatSector (sector.sector), address.volume, address.track);

    switch (sector.state)
    {
        case SectorState::BadAddress:  text += L"\nAddress field checksum error"; break;
        case SectorState::BadData:     text += L"\nData field checksum error";    break;
        case SectorState::NoDataField: text += L"\nNo data field";                break;
        case SectorState::Unverified:  text += L"\nUnverified";                   break;
        default:                                                                    break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatAccessCounts
//
//  How many times the guest read, wrote and scanned a sector, one to a line, as
//  "Read: 2 times" over "Scanned: 1 time", leaving out each that is 0; empty when
//  all three are (FR-161).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatAccessCounts (uint32_t reads, uint32_t writes, uint32_t scans)
{
    std::wstring  text;



    for (const std::pair<LPCWSTR, uint32_t> & item : { std::pair<LPCWSTR, uint32_t> { L"Read", reads }, { L"Written", writes }, { L"Scanned", scans } })
    {
        if (item.second > 0)
        {
            text += (text.empty() ? L"" : L"\n") + std::format (L"{}: {} {}", item.first, NumberFormat::FormatInteger (item.second), (item.second == 1) ? L"time" : L"times");
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatSelection
//
//  What is selected, for the status band: "Selected: LOADER.OBJ0, data
//  sector 5 of 5 at track 21, sector $3" for a sector of a file, "Selected:
//  track 17, sector $3" for any other sector, "Selected: 8 nibbles from
//  offset $1A3 on track 17" for nibbles, and "Selected: track 17" for a
//  track alone. Sectors are numbered as the sector buttons number them.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatSelection (const TrackAnalysis * track, int quarterTrack, int sectorIndex, int firstNibble, int nibbleCount,
                                             const FileMap * map)
{
    std::wstring  where  = L"track " + InspectorFormat::FormatQuarterTrack (quarterTrack);
    std::wstring  owners;
    int           half   = 0;
    int           cell   = -1;
    int           sector = -1;



    if (track != nullptr && sectorIndex >= 0 && sectorIndex < static_cast<int> (track->sectors.size()))
    {
        sector = track->sectors[static_cast<size_t> (sectorIndex)].sector;
        cell   = (map != nullptr && quarterTrack % DiskImage::kQuarterTracksPerWholeTrack == 0)
               ? map->GetCellOf (quarterTrack / DiskImage::kQuarterTracksPerWholeTrack, sector, half) : -1;
        owners = (cell >= 0 && !map->cells[static_cast<size_t> (cell)].owners.empty()) ? FileMapText::FormatOwners (*map, cell) + L" at " : L"";

        return L"Selected: " + owners + where + L", sector " + InspectorFormat::FormatSector (static_cast<Byte> (sector));
    }

    if (track != nullptr && nibbleCount > 0)
    {
        return std::format (L"Selected: {} from offset {} on {}", FormatCount (nibbleCount, L"nibble", L"nibbles"), InspectorFormat::FormatHexOffset (firstNibble), where);
    }

    return L"Selected: " + where;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatNoSectors
//
//  What the sector row shows in place of buttons.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatNoSectors (const QuarterTrackEntry & entry)
{
    return (entry.content == QuarterTrackContent::Nothing) ? L"No track" : L"No sectors in the standard format";
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeaderItem::MakeResult
//
//  A check's result, all of it in the error color when it is "Bad".
//
////////////////////////////////////////////////////////////////////////////////

HeaderItem HeaderItem::MakeResult (LPCWSTR label, const std::wstring & value)
{
    HeaderItem  item = { label, value };



    if (value == L"Bad")
    {
        item.badStart  = 0;
        item.badLength = value.size();
    }

    return item;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeaderItem::MakeCheck
//
////////////////////////////////////////////////////////////////////////////////

HeaderItem HeaderItem::MakeCheck (LPCWSTR label, bool isPresent, bool isChecked, bool isGood)
{
    LPCWSTR     mark = !isPresent ? s_kpszEmptySet : !isChecked ? L"?" : isGood ? s_kpszCheckMark : s_kpszBallotX;
    HeaderItem  item = { L"", std::wstring (mark) + L" " + label };



    if (isPresent && isChecked && !isGood)
    {
        item.badStart  = 0;
        item.badLength = item.value.size();
    }

    return item;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::BuildSectorHeader
//
//  The Sector data header's lines (FR-040): the sector, its volume and its
//  encoding; its address and data checks; and where the file system puts
//  it, as a ProDOS or Pascal block or a DOS 3.3 sector under the standard
//  skew. A disk without one of those file systems has no third line.
//
////////////////////////////////////////////////////////////////////////////////

SectorHeader InspectorText::BuildSectorHeader (const AnalyzedSector & sector, const TrackAnalysis & track, MapFileSystem fileSystem, int commonVolume)
{
    const LocatedField &                                 address     = track.fields[sector.addressField];
    SectorHeader                                         lines;
    std::wstring                                         trackText;
    HeaderItem                                           location;
    HeaderItem                                           volume;
    std::array<AddressPart, AddressDecoder::kPartCount>  parts;
    bool                                                 isRw18      = sector.kind == DiskFieldKind::Rw18;
    bool                                                 hasParts    = !isRw18 && AddressDecoder::FindParts (track, commonVolume, address.bodyNibble, parts) >= 0;
    bool                                                 isTrackBad  = false;
    bool                                                 isSectorBad = false;
    bool                                                 isSkewed    = sector.kind == DiskFieldKind::Sixteen && sector.dosOrderIndex >= 0;



    //  The track is in the error color when it is neither whole track the
    //  record is read as, and the sector when it is past the format's last.
    trackText = std::format (L"Track {}", address.track);
    location  = { L"", std::format (L"{}, sector {}", trackText, InspectorFormat::FormatSector (sector.sector)) };

    isTrackBad  = address.track != track.context.physicalTrack && address.track != track.context.alsoTrack;
    isSectorBad = isRw18 ? sector.sector >= Rw18Format::kSectors : hasParts && parts[static_cast<size_t> (AddressPartKind::Sector)].isWrong;

    if (isTrackBad)
    {
        location.badStart  = 0;
        location.badLength = isSectorBad ? location.value.size() : trackText.size();
    }
    else if (isSectorBad)
    {
        location.badStart  = trackText.size() + 2;
        location.badLength = location.value.size() - location.badStart;
    }

    //  So is a volume other than the disk's.
    volume = { L"Volume", std::to_wstring (address.volume) };

    if (hasParts && parts[static_cast<size_t> (AddressPartKind::Volume)].isWrong)
    {
        volume.badStart  = 0;
        volume.badLength = volume.value.size();
    }

    lines[0].push_back (location);

    if (isRw18)
    {
        lines[0].push_back ({ L"", L"RW18" });

        if (sector.dataField >= 0)
        {
            lines[0].push_back ({ L"ID nibble", InspectorFormat::FormatHexByte (track.fields[sector.dataField].prologueFound[0]) });
        }

        lines[2].push_back ({ L"Pages", std::format (L"{}, {}, and {}", Rw18Format::GetPage (sector.sector, 0), Rw18Format::GetPage (sector.sector, 1),
                                                     Rw18Format::GetPage (sector.sector, Rw18Format::kPagesPerSector - 1)) });
    }
    else
    {
        lines[0].push_back (volume);
        lines[0].push_back ({ L"", sector.kind == DiskFieldKind::Sixteen ? L"6-and-2" : L"5-and-3" });
    }

    lines[1].push_back (HeaderItem::MakeCheck (L"Address", true, sector.isAddressCheck, sector.isAddressGood));
    lines[1].push_back (HeaderItem::MakeCheck (L"Data", sector.dataField >= 0, sector.isDataCheck, sector.isDataGood));

    if (isSkewed && (fileSystem == MapFileSystem::ProDos || fileSystem == MapFileSystem::Pascal))
    {
        lines[2].push_back ({ L"Block", std::format (L"{}, {} half", sector.prodosBlock, sector.prodosHalf == 0 ? L"first" : L"second") });
    }
    else if (isSkewed && fileSystem == MapFileSystem::Dos33)
    {
        lines[2].push_back ({ L"DOS sector", InspectorFormat::FormatSector (sector.dosOrderIndex) });
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatRw18PageLabel
//
//  The label over one page of an RW18 sector in the Sector data tab.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatRw18PageLabel (int sector, int part, bool isChecksumBad)
{
    return std::format (L"Sector ${:02X}, page {}{}", sector, Rw18Format::GetPage (sector, part), isChecksumBad ? L", checksum failed" : L"");
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatNoSectorData
//
//  What the Sector data tab shows when there are no bytes to show (FR-040).
//  A sector with no data field keeps its header; the caller adds this text
//  after it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatNoSectorData (const QuarterTrackEntry & entry, const TrackAnalysis * track)
{
    std::wstring  text;



    if (entry.content == QuarterTrackContent::Damaged)
    {
        text = L"This quarter track is damaged: " + FindingFormatter::FormatDamageReason (entry.damageReason) + L".";
    }
    else if (entry.content == QuarterTrackContent::Nothing || track == nullptr)
    {
        text = L"Nothing recorded on this quarter track.";
    }
    else if (track->sectors.empty())
    {
        text = L"No standard sectors on this track. The Nibbles tab shows what is recorded on it.";
    }
    else
    {
        text = L"This sector has no data field.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatNibbleKind
//
//  A failed address field is an address field whose checksum failed, never
//  a data field (FR-023).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatNibbleKind (NibbleKind kind, bool isFailedChecksum)
{
    std::wstring  text;



    switch (kind)
    {
        case NibbleKind::Sync:            text = L"Sync";             break;
        case NibbleKind::AddressPrologue: text = L"Address prologue"; break;
        case NibbleKind::AddressField:    text = L"Address field";    break;
        case NibbleKind::AddressEpilogue: text = L"Address epilogue"; break;
        case NibbleKind::DataPrologue:    text = L"Data prologue";    break;
        case NibbleKind::DataField:       text = L"Data field";       break;
        case NibbleKind::DataEpilogue:    text = L"Data epilogue";    break;
        case NibbleKind::Other:           text = L"Other";            break;
        case NibbleKind::Noise:           text = L"Noise";            break;
    }

    if (isFailedChecksum)
    {
        text += L", checksum failed";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatStripReadout
//
//  The cells in the strip's view, as "Cells 12,400-13,016" (FR-034), then the drive's state when the head is on the selected
//  track (FR-066).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatStripReadout (uint32_t firstCell, uint32_t lastCell, const std::wstring & driveState)
{
    return L"Cells " + NumberFormat::FormatInteger (firstCell) + L"-" + NumberFormat::FormatInteger (lastCell)
         + (driveState.empty() ? std::wstring() : s_kSeparator + driveState);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatSelection
//
//  A run of nibbles' length in nibbles and cells, and on a flux track in
//  time (FR-043).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatSelection (const TrackAnalysis & track, int firstNibble, int nibbleCount)
{
    const FramedTrack &  framed = track.framed;
    size_t               n      = framed.nibbles.size();
    uint32_t             count  = framed.cellCount;
    uint32_t             start  = 0;
    uint32_t             cells  = 0;
    uint32_t             k      = 0;
    double               ticks  = 0;
    std::wstring         text;



    if (n > 0 && count > 0 && firstNibble >= 0 && nibbleCount > 0)
    {
        start = framed.nibbles[static_cast<size_t> (firstNibble) % n].startCell % count;
        cells = (framed.nibbles[static_cast<size_t> (firstNibble + nibbleCount) % n].startCell % count + count - start) % count;
        cells = (cells == 0) ? count : cells;
        text  = FormatCount (nibbleCount, L"nibble", L"nibbles") + s_kSeparator + FormatCount (static_cast<int> (cells), L"cell", L"cells");

        if (framed.isFlux && framed.cellTicks.size() >= count)
        {
            for (k = 0; k < cells; k++)
            {
                ticks += framed.cellTicks[(start + k) % count];
            }

            text += s_kSeparator + InspectorFormat::FormatMicroseconds (ticks);
        }

        text += L" selected";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorText::FormatWriteProtect
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorText::FormatWriteProtect (const WriteProtectInfo & info, const std::wstring & program)
{
    std::wstring  causes;



    auto  add = [&causes] (bool isCause, LPCWSTR text) { causes += isCause ? (causes.empty() ? L"" : L"; ") + std::wstring (text) : L""; };

    add (info.imageFlag,        L"the image's write-protect flag is set");
    add (info.userSetting,      L"write protection is on for this drive");
    add (info.readOnlyFile,     L"the file is read-only");
    add (info.noPermission,     (program + L" cannot write the file").c_str());
    add (info.checksumMismatch, L"the image's checksum does not match its contents");
    add (info.damagedTracks,    L"the image has damaged track records");

    return causes;
}
