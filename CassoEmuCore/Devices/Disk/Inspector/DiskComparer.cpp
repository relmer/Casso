#include "Pch.h"

#include "Devices/Disk/Inspector/DiskComparer.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/Rw18Format.h"
#include "Devices/Disk/Inspector/DiskCopy.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"





static constexpr int       s_kVoteLength = 8;
static constexpr int       s_kPerTrack   = DiskImage::kQuarterTracksPerWholeTrack;
static constexpr uint16_t  s_kFarCost    = 0xFFFF;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparison::GetListed
//
////////////////////////////////////////////////////////////////////////////////

vector<Difference> DiskComparison::GetListed (const ComparisonOptions & options) const
{
    vector<Difference>  listed;



    for (const Difference & d : differences)
    {
        bool  isHidden = (options.isIgnoringSync && d.isSyncOnly) || (options.isIgnoringVolumes && d.kind == DifferenceKind::Volume) ||
                         (options.isIgnoringDates && d.kind == DifferenceKind::FileDates);

        if (!isHidden)
        {
            listed.push_back (d);
        }
    }

    return listed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparison::Count
//
//  When either side is a sector image, the same sector data is all a track
//  can match, so it counts as identical.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparison::Count (int & outIdentical, int & outDiffer, int & outOnlyInA, int & outOnlyInB, int & outNotCompared) const
{
    outIdentical   = 0;
    outDiffer      = 0;
    outOnlyInA     = 0;
    outOnlyInB     = 0;
    outNotCompared = 0;

    for (const TrackComparison & t : tracks)
    {
        TrackVerdict  verdict = (isSectorsOnly && t.verdict == TrackVerdict::SameSectorData) ? TrackVerdict::Identical : t.verdict;

        switch (verdict)
        {
            case TrackVerdict::NothingRecorded:
            case TrackVerdict::StandardLayout:                       break;
            case TrackVerdict::Identical:       outIdentical++;      break;
            case TrackVerdict::OnlyInA:         outOnlyInA++;        break;
            case TrackVerdict::OnlyInB:         outOnlyInB++;        break;
            case TrackVerdict::NotCompared:     outNotCompared++;    break;
            default:                            outDiffer++;         break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::Compare
//
////////////////////////////////////////////////////////////////////////////////

DiskComparison DiskComparer::Compare (const DiskAnalysis & a, const DiskAnalysis & b, const SideNames * names)
{
    DiskComparison                                                 out;
    std::array<vector<Difference>, DiskImage::kQuarterTrackCount>  perTrack;
    std::array<int, DiskImage::kQuarterTrackCount>                 order = {};
    int                                                            qt    = 0;



    out.tracks.resize (DiskImage::kQuarterTrackCount);
    out.isSectorsOnly = IsSectorImage (a) || IsSectorImage (b);
    out.names         = (names != nullptr) ? *names : GetSideNames (a, b);
    std::iota (order.begin(), order.end(), 0);

    //  The quarter tracks are compared at once across the cores, each into
    //  a list of its differences, then the lists are joined in disk order.
    std::for_each (std::execution::par, order.begin(), order.end(), [&] (int q) { CompareQuarterTrack (a, b, q, out.isSectorsOnly, out.tracks[q], perTrack[q]); });

    for (qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
    {
        out.differences.insert (out.differences.end(), perTrack[qt].begin(), perTrack[qt].end());
    }

    CompareFiles (a, b, out);

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::Recompare
//
//  The listed quarter tracks compared again over an earlier result, their
//  differences put back in disk order, and the files compared again whole,
//  since a changed track can change any file (FR-122).
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::Recompare (const DiskAnalysis & a, const DiskAnalysis & b, const std::set<int> & quarterTracks, DiskComparison & inOutComparison,
                              const SideNames * names)
{
    vector<Difference>  kept;



    inOutComparison.tracks.resize (DiskImage::kQuarterTrackCount);
    inOutComparison.isSectorsOnly = IsSectorImage (a) || IsSectorImage (b);
    inOutComparison.names         = (names != nullptr) ? *names : GetSideNames (a, b);

    for (const Difference & d : inOutComparison.differences)
    {
        if (d.quarterTrack >= 0 && !quarterTracks.contains (d.quarterTrack))
        {
            kept.push_back (d);
        }
    }

    for (int qt : quarterTracks)
    {
        if (qt >= 0 && qt < DiskImage::kQuarterTrackCount)
        {
            inOutComparison.tracks[qt] = TrackComparison();
            CompareQuarterTrack (a, b, qt, inOutComparison.isSectorsOnly, inOutComparison.tracks[qt], kept);
        }
    }

    std::stable_sort (kept.begin(), kept.end(), [] (const Difference & x, const Difference & y) { return x.quarterTrack < y.quarterTrack; });

    inOutComparison.differences = std::move (kept);
    inOutComparison.files.clear();
    inOutComparison.fileNote.clear();
    CompareFiles (a, b, inOutComparison);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::CompareQuarterTrack
//
//  Against a sector image, which has whole tracks only, every other quarter
//  track is set aside.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::CompareQuarterTrack (const DiskAnalysis & a, const DiskAnalysis & b, int qt, bool isSectorsOnly, TrackComparison & t, vector<Difference> & inOutDiffs)
{
    const QuarterTrackEntry &  entryA  = a.entries[qt];
    const QuarterTrackEntry &  entryB  = b.entries[qt];
    const TrackAnalysis *      trackA  = (entryA.slot >= 0 && entryA.slot < static_cast<int> (a.tracks.size())) ? a.tracks[entryA.slot].get() : nullptr;
    const TrackAnalysis *      trackB  = (entryB.slot >= 0 && entryB.slot < static_cast<int> (b.tracks.size())) ? b.tracks[entryB.slot].get() : nullptr;
    bool                       isA     = entryA.content != QuarterTrackContent::Nothing;
    bool                       isB     = entryB.content != QuarterTrackContent::Nothing;



    t.quarterTrack = qt;
    t.slotA        = entryA.slot;
    t.slotB        = entryB.slot;

    if (!isA && !isB)
    {
        t.verdict = TrackVerdict::NothingRecorded;
    }
    else if (qt % s_kPerTrack != 0 && (isSectorsOnly || (IsStandardLayout (a, qt) && IsStandardLayout (b, qt))))
    {
        t.verdict = TrackVerdict::StandardLayout;
    }
    else if (entryA.content == QuarterTrackContent::Damaged || entryB.content == QuarterTrackContent::Damaged)
    {
        t.verdict     = TrackVerdict::NotCompared;
        t.damagedSide = (entryA.content == QuarterTrackContent::Damaged) ? 0 : 1;
    }
    else if (isA != isB)
    {
        t.verdict = isA ? TrackVerdict::OnlyInA : TrackVerdict::OnlyInB;
        inOutDiffs.push_back ({ isA ? DifferenceKind::TrackOnlyInA : DifferenceKind::TrackOnlyInB, qt });
    }
    else if (trackA == nullptr || trackB == nullptr)
    {
        t.verdict = TrackVerdict::NotCompared;
        t.reason  = L"Still being analyzed";
    }
    else if (isSectorsOnly)
    {
        CompareSectorData (*trackA, *trackB, qt, t, inOutDiffs);
    }
    else
    {
        CompareTrack (*trackA, *trackB, qt, t, inOutDiffs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetSideNames
//
//  Each side's file name. When the file names match, each is followed by
//  the nearest folder, counting up from the file, where the two paths
//  differ: "damaged.dsk (walk-shimmer)" and "damaged.dsk (backup)". Paths
//  that match throughout result in the same names.
//
////////////////////////////////////////////////////////////////////////////////

SideNames DiskComparer::GetSideNames (const DiskAnalysis & a, const DiskAnalysis & b)
{
    return GetSideNames ((a.copy != nullptr) ? std::filesystem::path (a.copy->fileName) : std::filesystem::path(),
                         (b.copy != nullptr) ? std::filesystem::path (b.copy->fileName) : std::filesystem::path());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetSideNames
//
////////////////////////////////////////////////////////////////////////////////

SideNames DiskComparer::GetSideNames (const std::filesystem::path & pathA, const std::filesystem::path & pathB)
{
    const std::filesystem::path  paths[2] = { pathA, pathB };
    SideNames                    names;



    names.a = paths[0].filename().wstring();
    names.b = paths[1].filename().wstring();

    for (std::filesystem::path pa = paths[0].parent_path(), pb = paths[1].parent_path();
         names.a == names.b && !names.a.empty() && (pa.has_filename() || pb.has_filename());
         pa = pa.parent_path(), pb = pb.parent_path())
    {
        if (pa.filename() != pb.filename())
        {
            names.a += L" (" + (pa.has_filename() ? pa.filename().wstring() : pa.wstring()) + L")";
            names.b += L" (" + (pb.has_filename() ? pb.filename().wstring() : pb.wstring()) + L")";
        }

        if (pa == pa.parent_path() && pb == pb.parent_path())
        {
            break;
        }
    }

    names.a = names.a.empty() ? SideNames().a : names.a;
    names.b = names.b.empty() ? SideNames().b : names.b;

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::IsSectorImage
//
//  A .dsk, .do, .po or .d13 file: sector data only, laid out on tracks by the
//  nibblizer, so its sync, gaps, volume numbers and timing are invented.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::IsSectorImage (const DiskAnalysis & disk)
{
    DiskFormat  format = (disk.copy != nullptr) ? disk.copy->format : DiskFormat::Woz;



    return format == DiskFormat::Dsk || format == DiskFormat::Do || format == DiskFormat::Po || format == DiskFormat::D13;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::IsStandardLayout
//
//  A quarter track with nothing, or the record its disk has at the
//  whole track below or above (FR-118).
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::IsStandardLayout (const DiskAnalysis & disk, int quarterTrack)
{
    int  slot  = disk.entries[quarterTrack].slot;
    int  below = quarterTrack / s_kPerTrack * s_kPerTrack;
    int  above = below + s_kPerTrack;



    return disk.entries[quarterTrack].content == QuarterTrackContent::Nothing || slot == disk.entries[below].slot ||
           (above < DiskImage::kQuarterTrackCount && slot == disk.entries[above].slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::CompareTrack
//
//  The strongest verdict that applies, and the differences at that level: none
//  for the same cells but the timing runs that differ, the sync and zero
//  cell hunks for the same nibbles, the sectors for sectors that differ, and
//  every hunk where neither side has standard sectors. A volume number that
//  differs is listed whatever the verdict.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::CompareTrack (const TrackAnalysis & a, const TrackAnalysis & b, int quarterTrack, TrackComparison & inOut, vector<Difference> & inOutDiffs)
{
    int                 rotation     = 0;
    bool                isTimingSame = true;
    bool                isFluxA      = a.framed.isFlux;
    bool                isFluxB      = b.framed.isFlux;
    vector<Difference>  sectorDiffs;
    int                 differing    = CompareSectors (a, b, quarterTrack, sectorDiffs);



    inOut.isFluxOnOneSide = isFluxA != isFluxB;
    inOut.cellCount       = a.framed.cellCount;

    if (IsSameCells (a, b, rotation, isTimingSame))
    {
        inOut.rotationCells  = rotation;
        inOut.isTimingDiffer = !isTimingSame;
        inOut.verdict        = (rotation == 0 && isTimingSame && !inOut.isFluxOnOneSide) ? TrackVerdict::Identical : TrackVerdict::SameCells;

        if (!isTimingSame)
        {
            ListTiming (a, b, quarterTrack, rotation, inOutDiffs);
        }
    }
    else if (IsSameNibbles (a, b))
    {
        inOut.verdict         = TrackVerdict::SameNibbles;
        inOut.rotationNibbles = Align (a, b);
        inOut.lengthChange    = static_cast<int> (b.framed.cellCount) - static_cast<int> (a.framed.cellCount);
        ListNibbles (a, b, quarterTrack, inOutDiffs);
    }
    else if (HasSectors (a) || HasSectors (b))
    {
        vector<Difference>  nibbleDiffs;

        inOut.sectorsDiffer = differing;
        inOut.verdict       = (differing == 0) ? TrackVerdict::SameSectorData : TrackVerdict::SectorsDiffer;

        ListNibbles (a, b, quarterTrack, nibbleDiffs);

        //  With the same sector data, a run of nibbles that differs outside
        //  every field is listed, as nibbles one image has between sectors. A
        //  run in a field is a sector's difference, listed as its volume or
        //  its sector; with sectors that differ, the sectors are listed.
        for (size_t i = 0; differing == 0 && i < nibbleDiffs.size(); i++)
        {
            const Difference &  d = nibbleDiffs[i];

            if (IsOutsideFields (a, d.firstNibbleA, d.nibbleCountA) && IsOutsideFields (b, d.firstNibbleB, d.nibbleCountB))
            {
                inOutDiffs.push_back (d);
            }
        }

        for (Difference & d : sectorDiffs)
        {
            if (d.kind == DifferenceKind::SectorBytes)
            {
                CountSectorBits (a, nibbleDiffs, d);
            }

            if (d.kind != DifferenceKind::Volume)
            {
                inOutDiffs.push_back (d);
            }
        }
    }
    else
    {
        inOut.verdict = TrackVerdict::NibblesDiffer;
        ListNibbles (a, b, quarterTrack, inOutDiffs);
    }

    for (const Difference & d : sectorDiffs)
    {
        if (d.kind == DifferenceKind::Volume)
        {
            inOutDiffs.push_back (d);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::CompareSectorData
//
//  Each sector's bytes and checksum results, and each sector on one side
//  only. Volume numbers are left out, since a sector image doesn't store them.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::CompareSectorData (const TrackAnalysis & a, const TrackAnalysis & b, int quarterTrack, TrackComparison & inOut, vector<Difference> & inOutDiffs)
{
    vector<Difference>  sectorDiffs;
    int                 differing = CompareSectors (a, b, quarterTrack, sectorDiffs);



    inOut.cellCount     = a.framed.cellCount;
    inOut.sectorsDiffer = differing;
    inOut.verdict       = (differing == 0) ? TrackVerdict::SameSectorData : TrackVerdict::SectorsDiffer;

    for (const Difference & d : sectorDiffs)
    {
        if (d.kind != DifferenceKind::Volume)
        {
            inOutDiffs.push_back (d);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::IsOutsideFields
//
//  Whether none of `count` nibbles from `first` is in an address or a data
//  field. An empty run is outside them.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::IsOutsideFields (const TrackAnalysis & track, int first, int count)
{
    size_t  size      = track.framed.nibbles.size();
    bool    isOutside = true;



    for (int n = 0; isOutside && size > 0 && first >= 0 && n < count; n++)
    {
        size_t  at = static_cast<size_t> (first + n) % size;

        isOutside = at >= track.fieldOfNibble.size() || track.fieldOfNibble[at] < 0;
    }

    return isOutside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::IsSameCells
//
//  The same loop of cells at some rotation, found as A's cells inside B's
//  taken twice; on two flux tracks, each cell's time within the tolerance.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::IsSameCells (const TrackAnalysis & a, const TrackAnalysis & b, int & outRotation, bool & outIsTimingSame)
{
    const FramedTrack &  fa      = a.framed;
    const FramedTrack &  fb      = b.framed;
    uint32_t             n       = fa.cellCount;
    bool                 isSame  = n > 0 && n == fb.cellCount && fa.cells.size() >= n && fb.cells.size() >= n;
    vector<Byte>         doubled;



    outRotation     = 0;
    outIsTimingSame = true;

    if (isSame)
    {
        doubled.assign (fb.cells.begin(), fb.cells.begin() + n);
        doubled.insert (doubled.end(), fb.cells.begin(), fb.cells.begin() + n);

        auto  found = std::search (doubled.begin(), doubled.end(), std::boyer_moore_horspool_searcher (fa.cells.begin(), fa.cells.begin() + n));

        isSame      = found != doubled.end();
        outRotation = isSame ? static_cast<int> (found - doubled.begin()) : 0;
    }

    for (uint32_t c = 0; isSame && fa.isFlux && fb.isFlux && outIsTimingSame && c < n; c++)
    {
        double  ta = fa.cellTicks[c];
        double  tb = fb.cellTicks[(c + outRotation) % n];

        outIsTimingSame = std::abs (ta - tb) <= kTimingTolerance * std::max (ta, tb);
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::IsSameNibbles
//
//  The same nibbles in the same order at some rotation, sync nibbles aside,
//  so only sync widths and counts, extra zero cells, rotation or length
//  differ. A's nibbles are found in B's taken twice, so the answer is the
//  same whichever image is A.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::IsSameNibbles (const TrackAnalysis & a, const TrackAnalysis & b)
{
    vector<Byte>  na;
    vector<Byte>  nb;
    vector<Byte>  doubled;
    bool          isSame = false;



    for (size_t i = 0; i < a.framed.nibbles.size(); i++)
    {
        if (a.nibbleKinds[i] != NibbleKind::Sync)
        {
            na.push_back (a.framed.nibbles[i].value);
        }
    }

    for (size_t i = 0; i < b.framed.nibbles.size(); i++)
    {
        if (b.nibbleKinds[i] != NibbleKind::Sync)
        {
            nb.push_back (b.framed.nibbles[i].value);
        }
    }

    if (!na.empty() && na.size() == nb.size())
    {
        doubled = nb;
        doubled.insert (doubled.end(), nb.begin(), nb.end());
        isSame  = std::search (doubled.begin(), doubled.end(), std::boyer_moore_horspool_searcher (na.begin(), na.end())) != doubled.end();
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::CompareSectors
//
//  Sectors paired by number and encoding, repeats in passing order (FR-120):
//  each pair's bytes and checksum results, and each unpaired sector. A
//  volume number that differs is its own difference, one for the track.
//
////////////////////////////////////////////////////////////////////////////////

int DiskComparer::CompareSectors (const TrackAnalysis & a, const TrackAnalysis & b, int quarterTrack, vector<Difference> & inOutDiffs)
{
    vector<bool>  isPaired  (b.sectors.size(), false);
    int           differing = 0;
    int           volumeA   = -1;
    int           volumeB   = -1;



    for (const AnalyzedSector & sa : a.sectors)
    {
        int  match = -1;

        for (size_t j = 0; match < 0 && j < b.sectors.size(); j++)
        {
            match = (!isPaired[j] && b.sectors[j].sector == sa.sector && b.sectors[j].kind == sa.kind) ? static_cast<int> (j) : -1;
        }

        if (match < 0)
        {
            inOutDiffs.push_back ({ DifferenceKind::SectorOnlyInA, quarterTrack, sa.sector });
            inOutDiffs.back().cell = GetSectorCell (a, sa);
            differing++;
            continue;
        }

        isPaired[match] = true;

        const AnalyzedSector  & sb     = b.sectors[match];
        std::span<const Byte>   spanA  = (sa.dataField >= 0) ? a.fields[sa.dataField].GetSectorBytes() : std::span<const Byte>();
        std::span<const Byte>   spanB  = (sb.dataField >= 0) ? b.fields[sb.dataField].GetSectorBytes() : std::span<const Byte>();
        const Byte            * bytesA = (sa.dataField >= 0) ? spanA.data() : nullptr;
        const Byte            * bytesB = (sb.dataField >= 0) ? spanB.data() : nullptr;
        int                     size   = (sa.kind == DiskFieldKind::Rw18) ? Rw18Format::kSectorBytes : DiskFieldFormat::kSectorBytes;
        int                     count  = 0;
        int                     first  = -1;
        int                     last   = -1;

        for (int k = 0; bytesA != nullptr && bytesB != nullptr && k < size; k++)
        {
            first  = (bytesA[k] != bytesB[k] && first < 0) ? k : first;
            last   = (bytesA[k] != bytesB[k]) ? k : last;
            count += (bytesA[k] != bytesB[k]) ? 1 : 0;
        }

        if (count > 0 || (bytesA == nullptr) != (bytesB == nullptr))
        {
            Difference  d { DifferenceKind::SectorBytes, quarterTrack, sa.sector };

            d.count       = (bytesA == nullptr || bytesB == nullptr) ? size : count;
            d.firstOffset = (first < 0) ? 0 : first;
            d.lastOffset  = (last < 0) ? size - 1 : last;
            d.cell        = (first >= 0) ? GetByteCell (a, sa, first) : GetSectorCell (a, sa);
            inOutDiffs.push_back (d);
            differing++;
        }
        else if (sa.state != sb.state)
        {
            inOutDiffs.push_back ({ DifferenceKind::SectorChecksum, quarterTrack, sa.sector });
            inOutDiffs.back().cell = GetSectorCell (a, sa);
            differing++;
        }

        if (sa.addressField >= 0 && sb.addressField >= 0)
        {
            volumeA = (volumeA < 0) ? a.fields[sa.addressField].volume : volumeA;
            volumeB = (volumeB < 0) ? b.fields[sb.addressField].volume : volumeB;
        }
    }

    for (size_t j = 0; j < b.sectors.size(); j++)
    {
        if (!isPaired[j])
        {
            inOutDiffs.push_back ({ DifferenceKind::SectorOnlyInB, quarterTrack, b.sectors[j].sector });
            inOutDiffs.back().cell = GetSectorCell (b, b.sectors[j]);
            differing++;
        }
    }

    if (volumeA >= 0 && volumeB >= 0 && volumeA != volumeB)
    {
        Difference  d { DifferenceKind::Volume, quarterTrack };

        d.count       = volumeA;
        d.firstOffset = volumeB;
        inOutDiffs.push_back (d);
    }

    return differing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::FindPairedSector
//
//  The nth sector of A with a number and encoding pairs with the nth of B.
//
////////////////////////////////////////////////////////////////////////////////

int DiskComparer::FindPairedSector (const TrackAnalysis & a, int sectorIndex, const TrackAnalysis & b)
{
    int     paired = -1;
    int     nth    = 0;
    size_t  i      = 0;



    if (sectorIndex >= 0 && sectorIndex < static_cast<int> (a.sectors.size()))
    {
        const AnalyzedSector &  sa = a.sectors[sectorIndex];

        for (i = 0; i < static_cast<size_t> (sectorIndex); i++)
        {
            nth += (a.sectors[i].sector == sa.sector && a.sectors[i].kind == sa.kind) ? 1 : 0;
        }

        for (i = 0; paired < 0 && i < b.sectors.size(); i++)
        {
            if (b.sectors[i].sector == sa.sector && b.sectors[i].kind == sa.kind && nth-- == 0)
            {
                paired = static_cast<int> (i);
            }
        }
    }

    return paired;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetByteCell
//
//  The first cell of the earliest nibble with any of a data byte's bits: its
//  low bits' nibble, which comes before its high bits', in 6-and-2. The
//  sector's start for a sector with no data field.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskComparer::GetByteCell (const TrackAnalysis & track, const AnalyzedSector & sector, int byte)
{
    static constexpr int  kDataPrologNibbles = 3;



    int          count  = static_cast<int> (track.framed.nibbles.size());
    int          high   = 0;
    vector<int>  low;
    int          first  = 0;
    uint32_t     cell   = GetSectorCell (track, sector);



    if (sector.dataField >= 0 && count > 0 && sector.kind == DiskFieldKind::Rw18)
    {
        Rw18Format::GetByteNibbles (byte, high, first);
        cell = track.framed.nibbles[(track.fields[sector.dataField].bodyNibble + high) % count].startCell;
    }
    else if (sector.dataField >= 0 && count > 0)
    {
        DiskFieldFormat::GetByteNibbles (sector.kind, byte, high, low);

        first = high;

        for (int n : low)
        {
            first = std::min (first, n);
        }

        cell = track.framed.nibbles[(track.fields[sector.dataField].firstNibble + kDataPrologNibbles + first) % count].startCell;
    }

    return cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetSectorCell
//
//  Where a sector starts: its address field's first cell, or its data
//  field's for a sector found by its data alone.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskComparer::GetSectorCell (const TrackAnalysis & track, const AnalyzedSector & sector)
{
    int  field  = (sector.addressField >= 0) ? sector.addressField : sector.dataField;
    int  nibble = (field >= 0) ? track.fields[field].firstNibble : -1;



    return (nibble >= 0 && nibble < static_cast<int> (track.framed.nibbles.size())) ? track.framed.nibbles[nibble].startCell : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::ListNibbles
//
//  Each hunk of the aligned nibbles that differs, marked when every nibble
//  in it, on both sides, is sync. More edits than the limit leave the rest
//  of the track as one hunk. Both runs start at the address field the two
//  images are aligned on, so nibbles one image has before it are compared
//  at the end of the runs, where they are, and not against the other
//  track's last nibbles.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::ListNibbles (const TrackAnalysis & a, const TrackAnalysis & b, int quarterTrack, vector<Difference> & inOutDiffs)
{
    size_t        nA       = std::max<size_t> (a.framed.nibbles.size(), 1);
    size_t        nB       = std::max<size_t> (b.framed.nibbles.size(), 1);
    int           firstA   = GetAlignedNibble (a, b);
    int           firstB   = static_cast<int> ((static_cast<size_t> (firstA) + static_cast<size_t> (Align (a, b))) % nB);
    vector<Byte>  na       = GetNibbles (a, firstA);
    vector<Byte>  nb       = GetNibbles (b, firstB);
    vector<Hunk>  hunks;



    if (!Diff (na, nb, hunks))
    {
        hunks = { { 0, static_cast<int> (na.size()), 0, static_cast<int> (nb.size()) } };
    }

    for (const Hunk & h : hunks)
    {
        Difference  d      { DifferenceKind::Nibbles, quarterTrack };
        bool        isSync = true;

        for (int i = h.firstA; isSync && i < h.firstA + h.countA; i++)
        {
            isSync = a.nibbleKinds[(static_cast<size_t> (i) + firstA) % nA] == NibbleKind::Sync;
        }

        for (int i = h.firstB; isSync && i < h.firstB + h.countB; i++)
        {
            isSync = b.nibbleKinds[(static_cast<size_t> (i) + firstB) % nB] == NibbleKind::Sync;
        }

        d.firstNibbleA = static_cast<int> ((static_cast<size_t> (h.firstA) + firstA) % nA);
        d.nibbleCountA = h.countA;
        d.firstNibbleB = static_cast<int> ((static_cast<size_t> (h.firstB) + firstB) % nB);
        d.nibbleCountB = h.countB;
        d.cell         = (d.firstNibbleA < static_cast<int> (a.framed.nibbles.size())) ? a.framed.nibbles[d.firstNibbleA].startCell : 0;
        d.isSyncOnly   = isSync;

        uint32_t  startA = GetNibbleCell (a, d.firstNibbleA);
        uint32_t  startB = GetNibbleCell (b, d.firstNibbleB);
        uint32_t  cellsA = std::max<uint32_t> (a.framed.cellCount, 1);
        uint32_t  cellsB = std::max<uint32_t> (b.framed.cellCount, 1);
        uint32_t  endA   = GetNibbleCell (a, static_cast<int> ((static_cast<size_t> (h.firstA + h.countA) + firstA) % nA));
        uint32_t  endB   = GetNibbleCell (b, static_cast<int> ((static_cast<size_t> (h.firstB + h.countB) + firstB) % nB));

        std::span<const Byte>  turnA  = std::span<const Byte> (a.framed.cells).first (std::min<size_t> (a.framed.cells.size(), a.framed.cellCount));
        std::span<const Byte>  turnB  = std::span<const Byte> (b.framed.cells).first (std::min<size_t> (b.framed.cells.size(), b.framed.cellCount));

        FindBits (turnA, startA, (endA + cellsA - startA) % cellsA, turnB, startB, (endB + cellsB - startB) % cellsB, d);
        inOutDiffs.push_back (d);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::CountSectorBits
//
//  The bits that change in the nibble hunks inside a sector's data field,
//  or -1 when any of them were not compared.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::CountSectorBits (const TrackAnalysis & a, const vector<Difference> & nibbleDiffs, Difference & inOut)
{
    int  first = -1;
    int  end   = -1;



    for (const AnalyzedSector & s : a.sectors)
    {
        if (first < 0 && s.sector == inOut.sector && s.dataField >= 0)
        {
            first = a.fields[s.dataField].firstNibble;
            end   = first + a.fields[s.dataField].nibbleCount;
        }
    }

    if (first < 0)
    {
        return;
    }

    inOut.bitsChanged = 0;

    for (const Difference & d : nibbleDiffs)
    {
        if (d.firstNibbleA >= first && d.firstNibbleA < end && inOut.bitsChanged >= 0)
        {
            inOut.bitsChanged = (d.bitsChanged < 0) ? -1 : inOut.bitsChanged + d.bitsChanged;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::ListTiming
//
//  Each run of cells whose times differ by more than the tolerance.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::ListTiming (const TrackAnalysis & a, const TrackAnalysis & b, int quarterTrack, int rotation, vector<Difference> & inOutDiffs)
{
    uint32_t  n     = a.framed.cellCount;
    int       start = -1;



    for (uint32_t c = 0; c <= n; c++)
    {
        bool  isDiffer = false;

        if (c < n)
        {
            double  ta = a.framed.cellTicks[c];
            double  tb = b.framed.cellTicks[(c + rotation) % n];

            isDiffer = std::abs (ta - tb) > kTimingTolerance * std::max (ta, tb);
        }

        if (isDiffer && start < 0)
        {
            start = static_cast<int> (c);
        }
        else if (!isDiffer && start >= 0)
        {
            Difference  d { DifferenceKind::Timing, quarterTrack };

            d.cell  = static_cast<uint32_t> (start);
            d.count = static_cast<int> (c) - start;
            inOutDiffs.push_back (d);
            start = -1;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetAlignedNibble
//
//  The first nibble of the address field Align pairs the images on: A's
//  first in passing order whose sector B also has, or 0 with none.
//
////////////////////////////////////////////////////////////////////////////////

int DiskComparer::GetAlignedNibble (const TrackAnalysis & a, const TrackAnalysis & b)
{
    int  nibble = -1;



    for (const AnalyzedSector & sa : a.sectors)
    {
        for (const AnalyzedSector & sb : b.sectors)
        {
            if (nibble < 0 && sa.sector == sb.sector && sa.kind == sb.kind && sa.addressField >= 0 && sb.addressField >= 0)
            {
                nibble = a.fields[sa.addressField].firstNibble;
            }
        }
    }

    return std::max (nibble, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::Align
//
//  On the first address field in A's passing order whose sector B also
//  has; with none, the offset most shared 8-nibble runs propose.
//
////////////////////////////////////////////////////////////////////////////////

int DiskComparer::Align (const TrackAnalysis & a, const TrackAnalysis & b)
{
    size_t                        nA       = a.framed.nibbles.size();
    size_t                        nB       = b.framed.nibbles.size();
    int                           rotation = 0;
    bool                          isFound  = false;
    std::unordered_map<uint64_t, vector<int>>  grams;
    std::unordered_map<int, int>  votes;
    int                           best     = 0;



    for (const AnalyzedSector & sa : a.sectors)
    {
        for (const AnalyzedSector & sb : b.sectors)
        {
            if (!isFound && sa.sector == sb.sector && sa.kind == sb.kind && sa.addressField >= 0 && sb.addressField >= 0)
            {
                int  ia = a.fields[sa.addressField].firstNibble;
                int  ib = b.fields[sb.addressField].firstNibble;

                rotation = static_cast<int> ((static_cast<size_t> (ib) + nB - static_cast<size_t> (ia) % std::max<size_t> (nB, 1)) % std::max<size_t> (nB, 1));
                isFound  = true;
            }
        }
    }

    auto  gram = [] (const TrackAnalysis & t, size_t at, size_t n)
    {
        uint64_t  key = 0;

        for (int k = 0; k < s_kVoteLength; k++)
        {
            key = (key << 8) | t.framed.nibbles[(at + k) % n].value;
        }

        return key;
    };

    for (size_t i = 0; !isFound && nA >= s_kVoteLength && i < nA; i++)
    {
        grams[gram (a, i, nA)].push_back (static_cast<int> (i));
    }

    for (size_t j = 0; !isFound && nB >= s_kVoteLength && j < nB; j++)
    {
        auto  found = grams.find (gram (b, j, nB));

        for (int i : (found != grams.end()) ? found->second : vector<int>())
        {
            int  offset = static_cast<int> ((j + nB - static_cast<size_t> (i) % nB) % nB);

            if (++votes[offset] > best)
            {
                best     = votes[offset];
                rotation = offset;
            }
        }
    }

    return rotation;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::Diff
//
//  The edit distance between the runs, within a band of kMaxEdits nibbles
//  either side of the diagonal through both ends: a match costs nothing,
//  and a changed, inserted or deleted nibble costs one. Read back from the
//  end, a tie goes to the diagonal, so a changed nibble is paired with the
//  one at its place rather than with a neighbor of the same value.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::Diff (std::span<const Byte> a, std::span<const Byte> b, vector<Hunk> & outHunks)
{
    int               n      = static_cast<int> (a.size());
    int               m      = static_cast<int> (b.size());
    int               lo     = std::min (0, m - n) - kMaxEdits;
    int               hi     = std::max (0, m - n) + kMaxEdits;
    int               width  = hi - lo + 1;
    vector<uint16_t>  cost   (static_cast<size_t> (n + 1) * static_cast<size_t> (width), s_kFarCost);
    int               i      = 0;
    int               j      = 0;
    bool              isOpen = false;



    outHunks.clear();

    for (i = 0; i <= n; i++)
    {
        for (j = std::max (0, i + lo); j <= std::min (m, i + hi); j++)
        {
            uint32_t  best = (i == 0 && j == 0) ? 0u : s_kFarCost;

            if (i > 0 && j > 0)
            {
                best = std::min<uint32_t> (best, GetCost (cost, width, lo, i - 1, j - 1) + (a[i - 1] != b[j - 1] ? 1u : 0u));
            }

            if (i > 0)
            {
                best = std::min<uint32_t> (best, GetCost (cost, width, lo, i - 1, j) + 1u);
            }

            if (j > 0)
            {
                best = std::min<uint32_t> (best, GetCost (cost, width, lo, i, j - 1) + 1u);
            }

            cost[static_cast<size_t> (i) * width + (j - i - lo)] = static_cast<uint16_t> (std::min<uint32_t> (best, s_kFarCost - 1u));
        }
    }

    //  Walk back from the end, collecting each run of edits as a hunk.
    i = n;
    j = m;

    while (i > 0 || j > 0)
    {
        uint32_t  here     = GetCost (cost, width, lo, i, j);
        bool      isChange = i > 0 && j > 0 && a[i - 1] != b[j - 1];
        bool      isDiag   = i > 0 && j > 0 && GetCost (cost, width, lo, i - 1, j - 1) + (isChange ? 1u : 0u) == here;
        bool      isDelete = !isDiag && i > 0 && GetCost (cost, width, lo, i - 1, j) + 1u == here;

        if (isDiag && !isChange)
        {
            isOpen = false;
            i--;
            j--;
            continue;
        }

        if (!isOpen)
        {
            outHunks.push_back ({ i, 0, j, 0 });
            isOpen = true;
        }

        if (isDiag)
        {
            i--;
            j--;
            outHunks.back().countA++;
            outHunks.back().countB++;
        }
        else if (isDelete)
        {
            i--;
            outHunks.back().countA++;
        }
        else
        {
            j--;
            outHunks.back().countB++;
        }

        outHunks.back().firstA = i;
        outHunks.back().firstB = j;
    }

    std::reverse (outHunks.begin(), outHunks.end());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetCost
//
//  A cell of Diff's band, or the far cost for one outside it.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskComparer::GetCost (const vector<uint16_t> & cost, int width, int lo, int i, int j)
{
    int  k = j - i - lo;



    return (k >= 0 && k < width) ? cost[static_cast<size_t> (i) * width + static_cast<size_t> (k)] : s_kFarCost;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::FindBits
//
//  Each window starts kBitMargin cells before its run and ends that far
//  after, wrapping around the track, so the cells that match either side
//  pin the alignment at both ends.
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::FindBits (std::span<const Byte> cellsA, uint32_t startA, uint32_t lengthA, std::span<const Byte> cellsB, uint32_t startB, uint32_t lengthB,
                             Difference & inOut)
{
    uint32_t      nA     = static_cast<uint32_t> (cellsA.size());
    uint32_t      nB     = static_cast<uint32_t> (cellsB.size());
    uint32_t      margin = static_cast<uint32_t> (kBitMargin);
    vector<Byte>  winA;
    vector<Byte>  winB;
    vector<Hunk>  hunks;
    uint32_t      k      = 0;



    inOut.bitsChanged = -1;

    if (nA == 0 || nB == 0 || lengthA > static_cast<uint32_t> (kMaxBitRun) || lengthB > static_cast<uint32_t> (kMaxBitRun))
    {
        return;
    }

    for (k = 0; k < lengthA + 2 * margin; k++)
    {
        winA.push_back (cellsA[(startA + nA - margin % nA + k) % nA]);
    }

    for (k = 0; k < lengthB + 2 * margin; k++)
    {
        winB.push_back (cellsB[(startB + nB - margin % nB + k) % nB]);
    }

    Diff (winA, winB, hunks);

    inOut.bitsChanged = 0;
    inOut.firstBitA   = static_cast<int> (startA);
    inOut.firstBitB   = static_cast<int> (startB);
    inOut.bitCountA   = 0;
    inOut.bitCountB   = 0;

    if (hunks.empty())
    {
        return;
    }

    for (const Hunk & hunk : hunks)
    {
        inOut.bitsChanged += std::max (hunk.countA, hunk.countB);
    }

    inOut.firstBitA = static_cast<int> ((startA + nA - margin % nA + static_cast<uint32_t> (hunks.front().firstA)) % nA);
    inOut.firstBitB = static_cast<int> ((startB + nB - margin % nB + static_cast<uint32_t> (hunks.front().firstB)) % nB);
    inOut.bitCountA = hunks.back().firstA + hunks.back().countA - hunks.front().firstA;
    inOut.bitCountB = hunks.back().firstB + hunks.back().countB - hunks.front().firstB;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetNibbleCell
//
//  The cell a nibble starts at, or the track's cell count past its last.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskComparer::GetNibbleCell (const TrackAnalysis & track, int nibble)
{
    bool  isIn = nibble >= 0 && nibble < static_cast<int> (track.framed.nibbles.size());



    return isIn ? track.framed.nibbles[static_cast<size_t> (nibble)].startCell : track.framed.cellCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetNibbles
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> DiskComparer::GetNibbles (const TrackAnalysis & track, int rotation)
{
    size_t        n   = track.framed.nibbles.size();
    vector<Byte>  out (n, 0);



    for (size_t i = 0; i < n; i++)
    {
        out[i] = track.framed.nibbles[(i + static_cast<size_t> (rotation)) % n].value;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::CompareFiles
//
//  A's shown volume against B's volume of the same file system; files paired
//  by path, repeats in catalog order (FR-120).
//
////////////////////////////////////////////////////////////////////////////////

void DiskComparer::CompareFiles (const DiskAnalysis & a, const DiskAnalysis & b, DiskComparison & inOut)
{
    const FileMap *  mapA = nullptr;
    const FileMap *  mapB = nullptr;



    for (const FileMap & map : a.fileMaps)
    {
        mapA = (mapA == nullptr && map.notMapped == NotMappedReason::None) ? &map : mapA;
    }

    for (const FileMap & map : b.fileMaps)
    {
        mapB = (mapB == nullptr && mapA != nullptr && map.fileSystem == mapA->fileSystem) ? &map : mapB;
    }

    if (mapA == nullptr || mapB == nullptr)
    {
        inOut.fileNote = (mapA == nullptr) ? inOut.names.Get (0) + L" has no volume the file map reads, so its files are not compared"
                                           : inOut.names.Get (1) + L" has no volume with the file system of " + inOut.names.a + L", so their files are not compared";
    }
    else
    {
        //  On the heap: each source has a table for every track.
        auto          sourceA = std::make_unique<SectorSource> (a);
        auto          sourceB = std::make_unique<SectorSource> (b);
        vector<bool>  isUsed  (mapB->files.size(), false);

        for (size_t i = 0; i < mapA->files.size(); i++)
        {
            const MappedFile &  fa    = mapA->files[i];
            int                 match = -1;
            FilePair            pair;

            if (fa.isDeleted)
            {
                continue;
            }

            for (size_t j = 0; match < 0 && j < mapB->files.size(); j++)
            {
                match = (!isUsed[j] && !mapB->files[j].isDeleted && mapB->files[j].path == fa.path) ? static_cast<int> (j) : -1;
            }

            pair.path  = fa.path;
            pair.fileA = static_cast<int> (i);
            pair.fileB = match;

            if (match < 0)
            {
                pair.outcome = DifferenceKind::FileOnlyInA;
                inOut.differences.push_back ({ DifferenceKind::FileOnlyInA, -1, -1, -1, 0, -1, 0, 0, 0, -1, false, fa.path });
            }
            else
            {
                const MappedFile                & fb      = mapB->files[match];
                vector<Byte>                      bytesA;
                vector<Byte>                      bytesB;
                vector<std::pair<size_t, int>>    startsA;
                bool                              isReadA = ReadContents (*mapA, *sourceA, fa, bytesA, &startsA);
                bool                              isReadB = ReadContents (*mapB, *sourceB, fb, bytesB);

                isUsed[match] = true;
                pair.isSame   = true;

                if (!isReadA || !isReadB)
                {
                    pair.isSame  = false;
                    pair.outcome = DifferenceKind::FileNotCompared;
                    pair.reason  = std::format (L"The copy in {} has a bad or missing sector, or its chain is broken", inOut.names.Get (isReadA ? 1 : 0));
                    inOut.differences.push_back ({ DifferenceKind::FileNotCompared, -1, -1, -1, 0, -1, 0, 0, 0, -1, false, fa.path, pair.reason });
                }
                else
                {
                    size_t  common = std::min (bytesA.size(), bytesB.size());
                    int     count  = 0;
                    int     first  = -1;

                    for (size_t k = 0; k < common; k++)
                    {
                        first  = (bytesA[k] != bytesB[k] && first < 0) ? static_cast<int> (k) : first;
                        count += (bytesA[k] != bytesB[k]) ? 1 : 0;
                    }

                    if (count > 0)
                    {
                        pair.isSame  = false;
                        pair.outcome = DifferenceKind::FileContents;
                        inOut.differences.push_back ({ DifferenceKind::FileContents, -1, -1, -1, 0, -1, 0, 0, count, first, false, fa.path });
                    }

                    pair.differingCells = GetDifferingCells (startsA, bytesA, bytesB);

                    if (bytesA.size() != bytesB.size())
                    {
                        pair.isSame = false;
                        inOut.differences.push_back ({ DifferenceKind::FileLength, -1, -1, -1, 0, -1, 0, 0, static_cast<int> (bytesB.size()) - static_cast<int> (bytesA.size()),
                                                       -1, false, fa.path });
                    }

                    if (fa.type != fb.type || fa.isLocked != fb.isLocked)
                    {
                        pair.isSame = false;
                        inOut.differences.push_back ({ DifferenceKind::FileAttributes, -1, -1, -1, 0, -1, 0, 0, 0, -1, false, fa.path });
                    }

                    if (fa.created != fb.created || fa.modified != fb.modified)
                    {
                        inOut.differences.push_back ({ DifferenceKind::FileDates, -1, -1, -1, 0, -1, 0, 0, 0, -1, false, fa.path });
                    }
                }
            }

            inOut.files.push_back (pair);
        }

        for (size_t j = 0; j < mapB->files.size(); j++)
        {
            if (!isUsed[j] && !mapB->files[j].isDeleted)
            {
                FilePair  pair;

                pair.path    = mapB->files[j].path;
                pair.fileB   = static_cast<int> (j);
                pair.outcome = DifferenceKind::FileOnlyInB;
                inOut.files.push_back (pair);
                inOut.differences.push_back ({ DifferenceKind::FileOnlyInB, -1, -1, -1, 0, -1, 0, 0, 0, -1, false, pair.path });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::ReadContents
//
//  A file's data in file order, each hole as zeros of its unit (a sector,
//  a block, or a CP/M allocation block), cut to the size its entry records
//  where that is in bytes, and where each cell's bytes start when asked.
//  False when its chain is broken or a sector of it cannot be read.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::ReadContents (const FileMap & map, const SectorSource & source, const MappedFile & file, vector<Byte> & outBytes,
                                 vector<std::pair<size_t, int>> * outStarts)
{
    size_t  hole   = (map.fileSystem == MapFileSystem::Dos33) ? 256u : (map.fileSystem == MapFileSystem::Cpm) ? 1024u : 512u;
    bool    isRead = file.chainReason == ChainReason::None;



    outBytes.clear();

    for (const FilePlace & place : file.sectors)
    {
        if (!isRead || (place.cell >= 0 && place.role != SectorRole::FileData))
        {
            continue;
        }

        if (place.cell < 0)
        {
            outBytes.insert (outBytes.end(), hole, Byte (0));
        }
        else
        {
            if (outStarts != nullptr)
            {
                outStarts->push_back ({ outBytes.size(), place.cell });
            }

            isRead = ReadCell (map, source, place.cell, outBytes);
        }
    }

    if (isRead && map.fileSystem != MapFileSystem::Dos33 && file.recordedSize > 0 && file.recordedSize < outBytes.size())
    {
        outBytes.resize (static_cast<size_t> (file.recordedSize));
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::GetDifferingCells
//
//  Each of A's cells whose bytes differ from B's at the same offsets, or
//  that reach past the end of B's contents.
//
////////////////////////////////////////////////////////////////////////////////

vector<int> DiskComparer::GetDifferingCells (const vector<std::pair<size_t, int>> & starts, const vector<Byte> & a, const vector<Byte> & b)
{
    vector<int>  cells;
    size_t       end   = 0;
    bool         isOff = false;



    for (size_t i = 0; i < starts.size(); i++)
    {
        end   = (i + 1 < starts.size()) ? starts[i + 1].first : a.size();
        isOff = false;

        for (size_t k = starts[i].first; !isOff && k < std::min (end, a.size()); k++)
        {
            isOff = k >= b.size() || a[k] != b[k];
        }

        if (isOff)
        {
            cells.push_back (starts[i].second);
        }
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskComparer::ReadCell
//
//  A cell's bytes: a DOS 3.3 or CP/M sector, or both halves of a block.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskComparer::ReadCell (const FileMap & map, const SectorSource & source, int cell, vector<Byte> & inOut)
{
    bool  isBlock = map.fileSystem == MapFileSystem::ProDos || map.fileSystem == MapFileSystem::Pascal;
    bool  isRead  = true;



    for (int half = 0; isRead && half < (isBlock ? 2 : 1); half++)
    {
        const SectorSource::Sector &  sector = source.GetPhysical (map.GetTrack (cell), map.GetPhysical (cell, half));

        isRead = SectorSource::IsReadable (sector.result) && sector.bytes != nullptr;

        if (isRead)
        {
            inOut.insert (inOut.end(), sector.bytes, sector.bytes + SectorSource::kBytes);
        }
    }

    return isRead;
}
