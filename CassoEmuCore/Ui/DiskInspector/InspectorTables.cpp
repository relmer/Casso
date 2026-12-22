#include "Pch.h"

#include "Ui/DiskInspector/InspectorTables.h"
#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Ui/DiskInspector/FileMapText.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Shell/InspectorStatusPublisher.h"
#include "Ui/DiskInspector/SectorAccess.h"
#include "Core/NumberFormat.h"





//  An em dash stands for a value that does not apply.
static constexpr LPCWSTR  s_kpszNone = s_kpszEmDash;
static constexpr LPCWSTR  s_kpszChanged = L", changed since the file was read";
static constexpr size_t   s_kMaxAlignTable = 4'000'000;

//  Columns of the Fields table, as GetFieldColumns lists them.
static constexpr int      s_kSectorColumn       = 2;
static constexpr int      s_kVolumeColumn       = 3;
static constexpr int      s_kTrackColumn        = 4;
static constexpr int      s_kAddressCheckColumn = 6;

enum FindingColumn
{
    kFindingSeverity,
    kFindingText,
    kFindingCategory,
    kFindingTrack,
    kFindingSector,
    kFindingCell,
};





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetFindingColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> InspectorTables::GetFindingColumns()
{
    return { L"Severity", L"Finding", L"Category", L"Track", L"Sector", L"Cell" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetTrackColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> InspectorTables::GetTrackColumns()
{
    return { L"Track", L"Recorded", L"Shared with", L"Class", L"Sectors good", L"Nibbles", L"Length", L"Longest sync",
             L"Sector 0", L"RPM", L"Cell timing", L"Findings", L"Hits", L"Edited", L"Reach", L"Written", L"Nibbles read",
             L"Sectors read", L"Sectors written" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetFieldColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> InspectorTables::GetFieldColumns()
{
    return { L"Cell", L"Angle", L"Sector", L"Volume", L"Track", L"Address marks", L"Address checksum", L"Gap",
             L"Data marks", L"Data checksum", L"Encoding", L"Sync before", L"Findings" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetSearchHitColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> InspectorTables::GetSearchHitColumns()
{
    return { L"Track", L"Sector", L"Field", L"Place", L"File" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::BuildSearchHits
//
//  A nibble hit lies in the address or data field whose nibbles contain its
//  first one, or else in a gap; a hit in sector data lies in its sector's
//  data field.
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> InspectorTables::BuildSearchHits (const vector<SearchHit> & hits, const DiskAnalysis * analysis, const FileMap * map)
{
    vector<TableRow>  rows;
    size_t            i     = 0;
    size_t            s     = 0;
    int               half  = 0;
    int               cell  = -1;
    int               count = 0;



    for (i = 0; i < hits.size(); i++)
    {
        const SearchHit &  hit   = hits[i];
        TableRow           row;
        std::wstring       field = L"Gap";
        std::wstring       place = (hit.offset >= 0) ? std::format (L"Byte ${:02X}", hit.offset) : std::format (L"Nibble ${:X}", hit.firstNibble);
        std::wstring       owner;

        row.quarterTrack = hit.quarterTrack;
        row.sectorIndex  = hit.sectorIndex;
        row.finding      = static_cast<int> (i);

        //  The sector whose address or data field contains a nibble hit.
        for (s = 0; hit.track != nullptr && hit.offset < 0 && row.sectorIndex < 0 && s < hit.track->sectors.size(); s++)
        {
            for (int f : { hit.track->sectors[s].addressField, hit.track->sectors[s].dataField })
            {
                count = static_cast<int> (hit.track->framed.nibbles.size());

                if (f >= 0 && count > 0 && (hit.firstNibble - hit.track->fields[f].firstNibble + count) % count < hit.track->fields[f].nibbleCount)
                {
                    row.sectorIndex = static_cast<int> (s);
                    field           = (hit.track->fields[f].role == FieldRole::Address) ? L"Address" : L"Data";
                }
            }
        }

        field = (hit.offset >= 0) ? std::wstring (L"Data") : field;

        if (map != nullptr && hit.track != nullptr && row.sectorIndex >= 0 && hit.quarterTrack % DiskImage::kQuarterTracksPerWholeTrack == 0)
        {
            cell  = map->GetCellOf (hit.quarterTrack / DiskImage::kQuarterTracksPerWholeTrack, hit.track->sectors[row.sectorIndex].sector, half);
            owner = (cell >= 0 && !map->cells[cell].owners.empty()) ? FileMapText::FormatOwners (*map, cell) : std::wstring();
        }

        if (analysis != nullptr && InspectorSearch::IsOutOfDate (hit, *analysis))
        {
            place += L" (out of date)";
        }

        row.cells =
        {
            FormatQuarterTrackCell (hit.quarterTrack),
            (hit.track != nullptr && row.sectorIndex >= 0) ? InspectorFormat::FormatSector (hit.track->sectors[row.sectorIndex].sector) : std::wstring (s_kpszNone),
            field,
            place,
            owner,
        };

        rows.push_back (std::move (row));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::BuildFindings
//
//  The most severe first and in the disk's order, quarter track then cell,
//  within each severity, unless another column sorts them; a finding whose
//  category is not in the mask is left out.
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> InspectorTables::BuildFindings (const DiskAnalysis & analysis, uint32_t categoryMask, int sortColumn, bool isDescending)
{
    vector<TableRow>  rows;
    size_t            i    = 0;



    for (i = 0; i < analysis.findings.size(); i++)
    {
        const Finding &  f   = analysis.findings[i];
        TableRow         row;

        if ((categoryMask & (1u << static_cast<int> (f.category))) == 0)
        {
            continue;
        }

        row.quarterTrack = f.quarterTrack;
        row.field        = f.field;
        row.finding      = static_cast<int> (i);
        row.sector       = f.sector;
        row.severity     = static_cast<int> (FindingFormatter::GetSeverity (f));
        row.cells        = { FindingFormatter::FormatSeverity (FindingFormatter::GetSeverity (f)),
                             FindingFormatter::Format (f),
                             FindingFormatter::FormatCategory (f.category),
                             f.quarterTrack >= 0 ? InspectorFormat::FormatQuarterTrack (f.quarterTrack) : std::wstring (s_kpszNone),
                             f.sector >= 0       ? InspectorFormat::FormatSector (f.sector)             : std::wstring (s_kpszNone),
                             f.hasCell           ? NumberFormat::FormatInteger (f.cell)                 : std::wstring (s_kpszNone) };

        rows.push_back (std::move (row));
    }

    //  The most severe first, in disk order within each severity, and by
    //  severity when that column sorts; another column sorts by its text.
    if (sortColumn <= kFindingSeverity)
    {
        std::stable_sort (rows.begin(), rows.end(), [isDescending] (const TableRow & a, const TableRow & b)
        {
            return isDescending ? a.severity < b.severity : a.severity > b.severity;
        });
    }
    else if (sortColumn <= kFindingCell)
    {
        std::stable_sort (rows.begin(), rows.end(), [sortColumn, isDescending] (const TableRow & a, const TableRow & b)
        {
            return isDescending ? IsLess (b.cells[sortColumn], a.cells[sortColumn]) : IsLess (a.cells[sortColumn], b.cells[sortColumn]);
        });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AlignFindings
//
//  The longest run of findings both lists have in the same order stays
//  paired; the rest each get a blank row across from them. Lists too long
//  for that table are paired in order by a merge on the keys instead.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AlignFindings (vector<TableRow> & inOutA, vector<TableRow> & inOutB)
{
    const size_t      n     = inOutA.size();
    const size_t      m     = inOutB.size();
    vector<TableRow>  outA;
    vector<TableRow>  outB;
    size_t            i     = 0;
    size_t            j     = 0;
    TableRow          blank;



    auto  isSame = [&] (size_t a, size_t b)
    {
        const vector<std::wstring> &  x = inOutA[a].cells;
        const vector<std::wstring> &  y = inOutB[b].cells;

        return x.size() > kFindingSector && y.size() > kFindingSector &&
               std::equal (x.begin() + kFindingText, x.begin() + kFindingSector + 1, y.begin() + kFindingText);
    };



    blank.cells.assign (GetFindingColumns().size(), std::wstring());

    if ((n + 1) * (m + 1) <= s_kMaxAlignTable)
    {
        vector<uint32_t>  lcs ((n + 1) * (m + 1), 0);

        auto  at = [&] (size_t a, size_t b) -> uint32_t & { return lcs[a * (m + 1) + b]; };

        for (size_t a = n; a-- > 0;)
        {
            for (size_t b = m; b-- > 0;)
            {
                at (a, b) = isSame (a, b) ? at (a + 1, b + 1) + 1 : std::max (at (a + 1, b), at (a, b + 1));
            }
        }

        while (i < n || j < m)
        {
            if (i < n && j < m && isSame (i, j) && at (i, j) == at (i + 1, j + 1) + 1)
            {
                outA.push_back (std::move (inOutA[i++]));
                outB.push_back (std::move (inOutB[j++]));
            }
            else if (j >= m || (i < n && at (i + 1, j) >= at (i, j + 1)))
            {
                outA.push_back (std::move (inOutA[i++]));
                outB.push_back (blank);
            }
            else
            {
                outA.push_back (blank);
                outB.push_back (std::move (inOutB[j++]));
            }
        }
    }
    else
    {
        while (i < n || j < m)
        {
            if (i < n && j < m && isSame (i, j))
            {
                outA.push_back (std::move (inOutA[i++]));
                outB.push_back (std::move (inOutB[j++]));
            }
            else if (j >= m || (i < n && inOutA[i].severity >= inOutB[j].severity))
            {
                outA.push_back (std::move (inOutA[i++]));
                outB.push_back (blank);
            }
            else
            {
                outA.push_back (blank);
                outB.push_back (std::move (inOutB[j++]));
            }
        }
    }

    inOutA = std::move (outA);
    inOutB = std::move (outB);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatEdited
//
//  The Tracks tab's Edited column: the record's sectors with unsaved changes,
//  and "saved" once a save changed the record, apart from the marks for
//  guest writes (FR-097, FR-109).
//
////////////////////////////////////////////////////////////////////////////////

static std::wstring FormatEdited (int slot, const EditController * edits, const std::set<int> * appliedSlots)
{
    int           pending   = (edits != nullptr && slot >= 0) ? edits->CountChangedSectors (slot) : 0;
    bool          isApplied = appliedSlots != nullptr && appliedSlots->contains (slot);
    std::wstring  text;



    text = (pending > 0) ? InspectorText::FormatCount (pending, L"unsaved sector", L"unsaved sectors") : std::wstring();
    text = isApplied ? (text.empty() ? std::wstring (L"Saved") : text + L", saved") : text;

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::BuildTracks
//
//  All 160 quarter tracks (FR-047). A quarter track that shares its record
//  with others lists them; the measurements are its record's. With the
//  drive's counts, each record the guest wrote since the disk was inserted
//  and each quarter track's read visits. Each row's severity is its record's
//  most severe finding's.
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> InspectorTables::BuildTracks (const DiskAnalysis & analysis, const FindMarks * marks, const EditController * edits, const std::set<int> * appliedSlots,
                                               const DriveHeadState * drive)
{
    static constexpr double  kNominalCells = 51200.0;



    vector<TableRow>  rows;
    int               qt   = 0;



    for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
    {
        const QuarterTrackEntry &  e     = analysis.entries[qt];
        const TrackAnalysis *      track = (e.slot >= 0 && e.slot < static_cast<int> (analysis.tracks.size())) ? analysis.tracks[e.slot].get() : nullptr;
        bool                       has   = track != nullptr && track->framed.cellCount > 0;
        bool                       flux  = has && track->framed.isFlux;
        bool                       wrote = drive != nullptr && e.slot >= 0 && e.slot < static_cast<int> (drive->recordWriteCounts.size()) && drive->recordWriteCounts[e.slot] > 0;
        uint32_t                   reads = (drive != nullptr) ? drive->nibblesTaken[qt] : 0;
        int                        sRead = 0;
        int                        sWrit = 0;
        TableRow                   row;

        //  How many of its sectors the guest read and wrote (FR-161).
        if (has && drive != nullptr && drive->access != nullptr)
        {
            for (uint32_t count : SectorAccess::CountReads (*track, drive->access->reads[static_cast<size_t> (qt)]))
            {
                sRead += (count > 0) ? 1 : 0;
            }

            for (uint32_t count : SectorAccess::CountWrites (*track, drive->access->writes[static_cast<size_t> (qt)]))
            {
                sWrit += (count > 0) ? 1 : 0;
            }
        }

        row.quarterTrack = qt;

        for (size_t f = 0; has && f < track->findings.size(); f++)
        {
            row.severity = std::max (row.severity, static_cast<int> (FindingFormatter::GetSeverity (track->findings[f])));
        }

        row.cells        =
        {
            FormatQuarterTrackCell (qt),
            FormatContent (e),
            FormatSharesWith (e),
            InspectorText::FormatTrackClass (e.trackClass),
            (e.sectorsFound > 0) ? std::format (L"{} of {}", e.sectorsGood, e.sectorsFound) :
            (e.rw18Found > 0)    ? std::format (L"{} of {} RW18", e.rw18Good, e.rw18Found) : std::wstring (s_kpszNone),
            has  ? NumberFormat::FormatInteger (track->framed.nibbles.size()) : std::wstring (s_kpszNone),
            has  ? NumberFormat::FormatInteger (track->framed.cellCount) + L" (" + InspectorFormat::FormatPercent (track->framed.cellCount / kNominalCells - 1.0) + L")"
                 : std::wstring (s_kpszNone),
            (has && track->measurements.longestSync.count > 0) ? std::to_wstring (track->measurements.longestSync.count) : std::wstring (s_kpszNone),
            (has && track->measurements.sector0Angle >= 0) ? InspectorFormat::FormatDegrees (track->measurements.sector0Angle) : std::wstring (s_kpszNone),
            flux ? std::format (L"{:.1f}", track->measurements.rpm) : std::wstring (s_kpszNone),
            flux ? InspectorFormat::FormatPercent (track->measurements.deviation) : std::wstring (s_kpszNone),
            (e.findingCount > 0) ? std::to_wstring (e.findingCount) : std::wstring(),
            (marks != nullptr && marks->GetTrackHits (track) > 0) ? std::to_wstring (marks->GetTrackHits (track)) : std::wstring(),
            FormatEdited (e.slot, edits, appliedSlots),
            e.isBeyondHeadReach ? L"Beyond the head's reach" : L"",
            wrote ? L"Written" : L"",
            (reads > 0) ? NumberFormat::FormatInteger (reads) : std::wstring(),
            (sRead > 0) ? std::to_wstring (sRead) : std::wstring(),
            (sWrit > 0) ? std::to_wstring (sWrit) : std::wstring(),
        };

        rows.push_back (std::move (row));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::BuildFields
//
//  Each address field, and each data field with none, in passing order
//  (FR-042). A row for an address field also describes its data field.
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> InspectorTables::BuildFields (const DiskAnalysis & analysis, int quarterTrack)
{
    const QuarterTrackEntry &  e      = analysis.entries[quarterTrack];
    const TrackAnalysis *      track  = (e.slot >= 0 && e.slot < static_cast<int> (analysis.tracks.size())) ? analysis.tracks[e.slot].get() : nullptr;
    vector<TableRow>           rows;
    DecodeChecks               checks = analysis.settings.GetChecksForTrack (track != nullptr ? track->context.physicalTrack : 0);
    size_t                     f      = 0;
    size_t                     s      = 0;



    for (f = 0; track != nullptr && f < track->fields.size(); f++)
    {
        const LocatedField &                                 field = track->fields[f];
        const LocatedField *                                 data  = nullptr;
        const LocatedField *                                 addr  = nullptr;
        TableRow                                             row;
        int                                                  count = 0;
        std::array<AddressPart, AddressDecoder::kPartCount>  parts;

        if (field.role == FieldRole::Data && field.pairedField >= 0)
        {
            continue;
        }

        addr = (field.role == FieldRole::Address) ? &field : nullptr;
        data = (field.role == FieldRole::Data) ? &field : (field.pairedField >= 0 ? &track->fields[field.pairedField] : nullptr);

        for (const Finding & finding : track->findings)
        {
            count += (finding.field == static_cast<int> (f) || (field.pairedField >= 0 && finding.field == field.pairedField)) ? 1 : 0;
        }

        for (s = 0; s < track->sectors.size(); s++)
        {
            if (track->sectors[s].addressField == static_cast<int> (f) || track->sectors[s].dataField == static_cast<int> (f))
            {
                row.sectorIndex = static_cast<int> (s);
            }
        }

        row.quarterTrack = quarterTrack;
        row.field        = static_cast<int> (f);
        row.cells        =
        {
            NumberFormat::FormatInteger (field.startCell),
            InspectorFormat::FormatDegrees (TrackAnalyzer::GetAngle (*track, field.startCell)),
            addr != nullptr ? InspectorFormat::FormatSector (addr->sector) : std::wstring (s_kpszNone),
            addr != nullptr ? std::to_wstring (addr->volume) : std::wstring (s_kpszNone),
            addr != nullptr ? std::to_wstring (addr->track)  : std::wstring (s_kpszNone),
            addr != nullptr ? FormatMarks (addr->prologueFound) + L" / " + FormatMarks (std::span<const Byte> (addr->epilogueFound.data(), addr->hasEpilogueTail ? 3 : 2))
                            : std::wstring (s_kpszNone),
            addr == nullptr ? std::wstring (s_kpszNone) : (checks.isAddressChecksumOn ? FormatChecksum (addr->checksumStored, addr->checksumComputed, addr->isAddressChecksumGood) : FormatUnchecked (addr->checksumStored, addr->checksumComputed)),
            (data != nullptr && addr != nullptr) ? std::to_wstring (data->firstNibble - (addr->firstNibble + addr->nibbleCount)) : std::wstring (s_kpszNone),
            data != nullptr ? FormatMarks (data->prologueFound) + L" / " + FormatMarks (std::span<const Byte> (data->epilogueFound.data(), data->hasEpilogueTail ? 3 : 2))
                            : L"No data field",
            data == nullptr ? std::wstring (s_kpszNone) : (checks.isDataChecksumOn ? FormatChecksum (data->data.storedChecksum, data->data.computedChecksum, data->data.isChecksumGood) : FormatUnchecked (data->data.storedChecksum, data->data.computedChecksum)),
            field.kind == DiskFieldKind::Rw18 ? L"RW18" : field.kind == DiskFieldKind::Sixteen ? L"6-and-2" : L"5-and-3",
            (f < track->fieldGaps.size() && track->fieldGaps[f].syncBefore.count > 0)
                ? std::format (L"{} {} {}", track->fieldGaps[f].syncBefore.count, s_kpszMultiplyX, track->fieldGaps[f].syncBefore.widthCells)
                : std::wstring (s_kpszNone),
            count > 0 ? std::to_wstring (count) : std::wstring(),
        };

        //  An address field's volume, track, sector or checksum that is
        //  wrong is in the error color.
        if (addr != nullptr && AddressDecoder::FindParts (*track, analysis.summary.commonVolume, addr->bodyNibble, parts) >= 0)
        {
            row.badCells |= parts[static_cast<size_t> (AddressPartKind::Volume)].isWrong ? (1u << s_kVolumeColumn) : 0u;
            row.badCells |= parts[static_cast<size_t> (AddressPartKind::Track)].isWrong ? (1u << s_kTrackColumn) : 0u;
            row.badCells |= parts[static_cast<size_t> (AddressPartKind::Sector)].isWrong ? (1u << s_kSectorColumn) : 0u;
            row.badCells |= (checks.isAddressChecksumOn && parts[static_cast<size_t> (AddressPartKind::Checksum)].isWrong) ? (1u << s_kAddressCheckColumn) : 0u;
        }

        rows.push_back (std::move (row));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::CountCategories
//
////////////////////////////////////////////////////////////////////////////////

std::array<int, InspectorTables::kCategoryCount> InspectorTables::CountCategories (const DiskAnalysis & analysis)
{
    std::array<int, kCategoryCount>  counts = {};



    for (const Finding & f : analysis.findings)
    {
        counts[static_cast<int> (f.category)]++;
    }

    return counts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetAllCategories
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorTables::GetAllCategories()
{
    return (1u << kCategoryCount) - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::IsAlignmentNoteShown
//
//  A WOZ whose INFO says its tracks were not imaged in sync (FR-047).
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTables::IsAlignmentNoteShown (const DiskAnalysis & analysis)
{
    return analysis.copy != nullptr && analysis.copy->format == DiskFormat::Woz && !analysis.copy->woz.info.isSynchronized;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatQuarterTrackCell
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatQuarterTrackCell (int quarterTrack)
{
    return InspectorFormat::FormatQuarterTrack (quarterTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatContent
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatContent (const QuarterTrackEntry & entry)
{
    std::wstring  text;



    switch (entry.content)
    {
        case QuarterTrackContent::Nothing:   text = L"Nothing";    break;
        case QuarterTrackContent::BitTrack:  text = L"Bit track";  break;
        case QuarterTrackContent::FluxTrack: text = L"Flux track"; break;
        case QuarterTrackContent::Damaged:   text = L"Damaged";    break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatSharesWith
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatSharesWith (const QuarterTrackEntry & entry)
{
    return entry.sharesWith.empty() ? std::wstring() : InspectorFormat::FormatQuarterTrackList (entry.sharesWith);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatChecksum
//
//  The stored value, then the computed one when they differ.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatChecksum (Byte stored, Byte computed, bool isGood)
{
    return isGood ? InspectorFormat::FormatHexByte (stored) + L" good"
                  : InspectorFormat::FormatHexByte (stored) + L", computed " + InspectorFormat::FormatHexByte (computed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatMarks
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatMarks (std::span<const Byte> found)
{
    return InspectorFormat::FormatByteSequence (found);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::IsLess
//
//  Numbers sort by value, a leading "$" marking hex and commas ignored, and
//  before text; text sorts without regard to case.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTables::IsLess (const std::wstring & a, const std::wstring & b)
{
    double  x      = 0;
    double  y      = 0;
    bool    isNumA = TryParseNumber (a, x);
    bool    isNumB = TryParseNumber (b, y);
    bool    isLess = false;



    if (isNumA && isNumB)
    {
        isLess = x < y;
    }
    else if (isNumA != isNumB)
    {
        isLess = isNumA;
    }
    else
    {
        isLess = _wcsicmp (a.c_str(), b.c_str()) < 0;
    }

    return isLess;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::TryParseNumber
//
//  The number a cell starts with: hex after a "$", otherwise decimal with
//  commas ignored, as in "51,007 (+0.4%)" or "-5.0%".
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTables::TryParseNumber (const std::wstring & s, double & outValue)
{
    std::wstring  digits;
    bool          isHex  = !s.empty() && s[0] == L'$';
    size_t        i      = isHex ? 1 : 0;
    int           value  = 0;
    bool          isNum  = false;



    for (; i < s.size() && (IsNumberChar (s[i]) || s[i] == L',' || s[i] == L'.' || s[i] == L'+' || s[i] == L'-'); i++)
    {
        if (s[i] != L',')
        {
            digits += s[i];
        }
    }

    if (isHex)
    {
        isNum    = InspectorFormat::TryParseHex (digits, value);
        outValue = value;
    }
    else if (!digits.empty() && ((digits[0] >= L'0' && digits[0] <= L'9') || ((digits[0] == L'+' || digits[0] == L'-') && digits.size() > 1)))
    {
        outValue = _wtof (digits.c_str());
        isNum    = true;
    }

    return isNum;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::IsNumberChar
//
//  A decimal or hex digit.
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorTables::IsNumberChar (wchar_t ch)
{
    return (ch >= L'0' && ch <= L'9') || (ch >= L'A' && ch <= L'F') || (ch >= L'a' && ch <= L'f');
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatUnchecked
//
//  A checksum the decode settings do not check still shows both values
//  (FR-020).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatUnchecked (Byte stored, Byte computed)
{
    return L"Not checked (" + InspectorFormat::FormatHexByte (stored) + L", computed " + InspectorFormat::FormatHexByte (computed) + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetImageColumns
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> InspectorTables::GetImageColumns()
{
    return { L"Item", L"Value" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::BuildImage
//
//  The Image tab (FR-050): the file, then for a WOZ its checksum, INFO,
//  META, maps, records, records no map refers to and chunks, and for a
//  sector image its order; then the file's problems (FR-051). A section
//  starts with a row with only its title. For the disk in a drive, `live`
//  and `drive` mark each value Casso changed since the file was read with
//  its current value, each record the guest added, and a save (FR-071).
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> InspectorTables::BuildImage (const ImageDetails & image, const DiskCopy * live, const DriveHeadState * drive)
{
    vector<TableRow>  rows;
    bool              isProDos = image.format == DiskFormat::Po;
    bool              isSaved  = drive != nullptr && drive->saveCount > 0;
    std::wstring      crc;



    AddRow (rows, L"File", L"");
    AddRow (rows, L"File name", TextEncoding::Utf8ToWide (image.fileName));
    AddRow (rows, L"Format",    FormatImageFormat (image));
    AddRow (rows, L"Size",      NumberFormat::FormatInteger (image.fileSize) + L" bytes");
    AddRow (rows, L"Read-only", image.isReadOnly ? L"Yes" : L"No");

    if (image.isWoz)
    {
        crc = image.isCrcMatch ? std::format (L"Matches (${:08X})", image.layout.storedCrc)
                               : std::format (L"Stored ${:08X}, computed ${:08X}", image.layout.storedCrc, image.layout.computedCrc);

        AddRow (rows, L"Checksum", (live != nullptr) ? L"Checked when the file was read: " + crc : crc);
        AddInfoRows   (rows, image.info, drive);
        AddMetaRows   (rows, image.layout);
        AddStampRows  (rows, image);
        AddMapRows    (rows, L"TMAP", image.layout.tmap);

        if (image.layout.hasFluxMap)
        {
            AddMapRows (rows, L"FLUX", image.layout.flux);
        }

        AddRecordRows (rows, image.layout, live);
        AddChunkRows  (rows, image.layout);
    }
    else if (image.format == DiskFormat::Dsk || image.format == DiskFormat::Do || isProDos)
    {
        AddRow (rows, L"Sector order", isProDos ? L"ProDOS order" : L"DOS order");
    }

    if (isSaved)
    {
        AddRow (rows, L"Saved", image.isWoz ? L"Casso has saved the disk since the file was read. The save rewrote the file as WOZ 2, or WOZ 2.1 with flux tracks, "
                                              L"so its track records are now at new locations."
                                            : L"Casso has saved the disk since the file was read, and the save rewrote the file.");
    }

    if (!image.problems.empty())
    {
        AddRow (rows, L"Problems", L"");

        for (const Finding & problem : image.problems)
        {
            AddRow (rows, L"", FindingFormatter::Format (problem));
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddInfoRows
//
//  Every INFO field the file's version has.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddInfoRows (vector<TableRow> & inOut, const WozInfo & info, const DriveHeadState * drive)
{
    static constexpr LPCWSTR  kBootFormats[] = { L"Unknown", L"16-sector", L"13-sector", L"16-sector and 13-sector" };
    static constexpr LPCWSTR  kMachines[]    = { L"][", L"][+", L"//e", L"//c", L"//e Enhanced", L"IIgs", L"//c+", L"///", L"///+" };
    static constexpr double   kTickNs        = 125.0;



    std::wstring  hardware;
    size_t        bit      = 0;



    AddRow (inOut, L"INFO", L"");
    AddRow (inOut, L"Version",           std::to_wstring (info.version));
    AddRow (inOut, L"Disk type",         info.diskType == WozLoader::kDiskType35 ? L"3.5\"" : info.diskType == WozLoader::kDiskType525 ? L"5.25\"" : std::to_wstring (info.diskType));
    if (drive != nullptr && drive->writeProtect.imageFlag != info.isWriteProtected)
    {
        AddRow (inOut, L"Write protected", (drive->writeProtect.imageFlag ? std::wstring (L"Yes") : std::wstring (L"No")) + s_kpszChanged);
    }
    else
    {
        AddRow (inOut, L"Write protected", info.isWriteProtected ? L"Yes" : L"No");
    }

    AddRow (inOut, L"Synchronized",      info.isSynchronized ? L"Yes" : L"No");
    AddRow (inOut, L"Cleaned",           info.isCleaned ? L"Yes" : L"No");
    AddRow (inOut, L"Creator",           TextEncoding::Utf8ToWide (info.creator));

    if (info.hasVersion2Fields)
    {
        for (bit = 0; bit < std::size (kMachines); bit++)
        {
            hardware += ((info.compatibleHardware >> bit) & 1) ? (hardware.empty() ? L"" : L", ") + std::wstring (kMachines[bit]) : L"";
        }

        AddRow (inOut, L"Sides",               std::to_wstring (info.sides));
        AddRow (inOut, L"Boot sector format",  info.bootSectorFormat < std::size (kBootFormats) ? kBootFormats[info.bootSectorFormat] : std::to_wstring (info.bootSectorFormat));
        AddRow (inOut, L"Optimal bit timing",  std::format (L"{} ({:.3f} {}s)", info.optimalBitTiming, info.optimalBitTiming * kTickNs / 1000.0, s_kpszMicro));
        AddRow (inOut, L"Compatible hardware", hardware.empty() ? L"Unknown" : hardware);
        AddRow (inOut, L"Required RAM",        info.requiredRamK == 0 ? L"Unknown" : std::format (L"{}K", info.requiredRamK));
        AddRow (inOut, L"Largest track",       std::format (L"{} blocks", info.largestTrack));
    }

    if (info.hasVersion3Fields)
    {
        AddRow (inOut, L"Flux block",          std::to_wstring (info.fluxBlock));
        AddRow (inOut, L"Largest flux track",  std::format (L"{} blocks", info.largestFluxTrack));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddMetaRows
//
//  Every META entry, in file order.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddMetaRows (vector<TableRow> & inOut, const WozFileLayout & layout)
{
    if (!layout.metaEntries.empty())
    {
        AddRow (inOut, L"META", L"");
    }

    for (const WozMetaEntry & entry : layout.metaEntries)
    {
        AddRow (inOut, TextEncoding::Utf8ToWide (entry.key), TextEncoding::Utf8ToWide (entry.value));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddStampRows
//
//  The format stamp's section: where it came from, what wrote it and when,
//  the capture's facts, and how many tracks it lists and how many changed
//  after the capture. A stamp Casso can't read has one row with the reason.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddStampRows (vector<TableRow> & inOut, const ImageDetails & image)
{
    const FormatStamp  & stamp   = image.stamp;
    int                  changed = 0;
    std::wstring         capture;



    if (image.stampState == StampState::Absent)
    {
        return;
    }

    AddRow (inOut, L"Format stamp", L"");

    if (image.stampState == StampState::Unreadable)
    {
        AddRow (inOut, L"Stamp", L"Written by a later version of Casso, or damaged, so Casso doesn't use it");
        return;
    }

    for (const StampTrack & track : stamp.tracks)
    {
        changed += track.isChangedAfterCapture ? 1 : 0;
    }

    AddRow (inOut, L"Source",     stamp.source == StampSource::Capture ? L"CassoLink capture" : L"Disk inspector");
    AddRow (inOut, L"Written by", TextEncoding::Utf8ToWide (stamp.writer));
    AddRow (inOut, L"Written",    TextEncoding::Utf8ToWide (stamp.written));
    AddRow (inOut, L"Tracks",     std::format (L"{}, {} changed after the stamp was written", stamp.tracks.size(), changed));

    if (stamp.hasCapture)
    {
        capture = std::format (L"{} reads", stamp.capture.reads);
        capture += stamp.capture.hasRevolution ? std::format (L", revolution {:.0f} cycles", stamp.capture.revolutionCycles) : L"";
        capture += stamp.capture.isSynchronized ? L", tracks placed relative to track 0" : L"";

        AddRow (inOut, L"Capture", capture);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddMapRows
//
//  A map as the file has it, each run of quarter tracks with the same
//  entry on one row.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddMapRows (vector<TableRow> & inOut, LPCWSTR title, const std::array<Byte, WozFileLayout::kMapEntries> & map)
{
    size_t  start = 0;
    size_t  qt    = 0;



    AddRow (inOut, title, L"");

    for (qt = 1; qt <= map.size(); qt++)
    {
        if (qt == map.size() || map[qt] != map[start])
        {
            AddRow (inOut, InspectorFormat::FormatQuarterTrack (static_cast<int> (start)) + ((qt - 1 > start) ? L"-" + InspectorFormat::FormatQuarterTrack (static_cast<int> (qt - 1)) : L""),
                    map[start] == WozFileLayout::kNoTrack ? L"No track (255)" : std::format (L"Record {}", map[start]));

            if (map[start] != WozFileLayout::kNoTrack)
            {
                inOut.back().quarterTrack = static_cast<int> ((start + qt - 1) / 2);
            }

            start = qt;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FindRecordRing
//
//  The middle of the first run of quarter tracks mapped to a record, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int InspectorTables::FindRecordRing (const std::array<Byte, WozFileLayout::kMapEntries> & map, size_t record)
{
    size_t  first = 0;
    size_t  last  = 0;



    while (first < map.size() && map[first] != record)
    {
        first++;
    }

    last = first;

    while (last + 1 < map.size() && map[last + 1] == record)
    {
        last++;
    }

    return (first < map.size()) ? static_cast<int> ((first + last) / 2) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddRecordRows
//
//  Each record the file has, in the fields its version stores, and then
//  the records no map refers to. A v2 record with every field zero is an
//  unused slot, not a record, and is left out.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddRecordRows (vector<TableRow> & inOut, const WozFileLayout & layout, const DiskCopy * live)
{
    vector<bool>  isFlux (std::max (layout.records.size(), layout.v1Records.size()), false);
    size_t        r      = 0;
    size_t        now    = 0;
    bool          isHad  = false;



    for (Byte entry : layout.flux)
    {
        if (layout.hasFluxMap && entry < isFlux.size())
        {
            isFlux[entry] = true;
        }
    }

    AddRow (inOut, L"Track records", L"");

    for (r = 0; r < layout.records.size(); r++)
    {
        const WozTrackRecordFields &  rec = layout.records[r];

        now = GetRecordLength (live, r, rec.bitOrByteCount);

        if (rec.startBlock != 0 || rec.blockCount != 0 || rec.bitOrByteCount != 0)
        {
            AddRow (inOut, std::format (L"Record {}", r), std::format (L"Start block {}, {} blocks, {} {}", rec.startBlock, rec.blockCount,
                                                                          NumberFormat::FormatInteger (now), isFlux[r] ? L"bytes" : L"bits")
                                                          + (now != rec.bitOrByteCount ? s_kpszChanged : L""));
            inOut.back().quarterTrack = FindRecordRing (layout.tmap, r);
        }
    }

    for (r = 0; r < layout.v1Records.size(); r++)
    {
        const WozV1RecordFields &  rec = layout.v1Records[r];

        now = GetRecordLength (live, r, rec.bitCount);

        AddRow (inOut, std::format (L"Record {}", r), std::format (L"{} bytes used, {} bits, splice point {}, splice nibble ${:02X}, splice bit count {}",
                                                                      NumberFormat::FormatInteger (rec.bytesUsed), NumberFormat::FormatInteger (now),
                                                                      rec.splicePoint, rec.spliceNibble, rec.spliceBitCount)
                                                      + (now != rec.bitCount ? s_kpszChanged : L""));
        inOut.back().quarterTrack = FindRecordRing (layout.tmap, r);
    }

    //  Records the guest wrote where the file had none. An empty track, there
    //  for the guest to format, is not listed (FR-005).
    for (r = 0; live != nullptr && r < live->tracks.size(); r++)
    {
        isHad = (r < layout.records.size() && (layout.records[r].blockCount != 0 || layout.records[r].bitOrByteCount != 0)) ||
                (r < layout.v1Records.size() && layout.v1Records[r].bitCount != 0);
        now   = GetRecordLength (live, r, 0);

        if (!isHad && now > 0 && live->tracks[r]->guestWriteCount > 0)
        {
            AddRow (inOut, std::format (L"Record {}", r), std::format (L"{} {}, added since the file was read", NumberFormat::FormatInteger (now),
                                                                          live->tracks[r]->kind == TrackKind::Flux ? L"bytes" : L"bits"));
        }
    }

    if (!layout.unreferenced.empty())
    {
        AddRow (inOut, L"Records no map refers to", L"");
    }

    for (const WozUnreferencedRecord & rec : layout.unreferenced)
    {
        AddRow (inOut, std::format (L"Record {}", rec.index), NumberFormat::FormatInteger (rec.bitOrByteCount) + L" bits or bytes");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddChunkRows
//
//  Every chunk's ID and size in file order, WRIT and unknown ones included.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddChunkRows (vector<TableRow> & inOut, const WozFileLayout & layout)
{
    std::wstring  id;



    AddRow (inOut, L"Chunks", L"");

    for (const WozChunkEntry & chunk : layout.chunks)
    {
        id.clear();

        for (Byte ch : chunk.id)
        {
            id.push_back ((ch >= 0x20 && ch < 0x7F) ? static_cast<wchar_t> (ch) : L'?');
        }

        AddRow (inOut, id, std::format (L"{} bytes at offset {}", NumberFormat::FormatInteger (chunk.size), NumberFormat::FormatInteger (chunk.offset)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::FormatImageFormat
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InspectorTables::FormatImageFormat (const ImageDetails & image)
{
    std::wstring  text;



    switch (image.format)
    {
        case DiskFormat::Woz: text = image.info.version >= 3 ? L"WOZ 2.1" : image.info.version == 2 ? L"WOZ 2" : L"WOZ 1"; break;
        case DiskFormat::Po:  text = L"ProDOS-order sector image";                                                      break;
        case DiskFormat::Nib: text = L"Nibble image";                                                                   break;
        case DiskFormat::App: text = L"Trackstar image";                                                                break;
        case DiskFormat::D13: text = L"13-sector image";                                                                break;
        default:              text = L"DOS-order sector image";                                                         break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::AddRow
//
////////////////////////////////////////////////////////////////////////////////

void InspectorTables::AddRow (vector<TableRow> & inOut, const std::wstring & item, const std::wstring & value)
{
    TableRow  row;



    row.cells = { item, value };
    inOut.push_back (std::move (row));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTables::GetRecordLength
//
//  A record's length now: its bits, or its bytes on a flux record, or
//  `stored` without the disk in the drive.
//
////////////////////////////////////////////////////////////////////////////////

size_t InspectorTables::GetRecordLength (const DiskCopy * live, size_t record, size_t stored)
{
    const TrackCopy *  track = (live != nullptr && record < live->tracks.size()) ? live->tracks[record].get() : nullptr;



    return (track == nullptr) ? stored : (track->kind == TrackKind::Flux) ? track->fluxBytes.size() : track->bitCount;
}
