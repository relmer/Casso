#include "Pch.h"

#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWriteBitMatch.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/FluxBitView.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/TrackBitReader.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FromBits
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::FromBits (std::span<const uint8_t> bits, RawWriteStream & outStream)
{
    std::vector<size_t>   starts;
    std::vector<uint8_t>  framed;
    std::vector<uint8_t>  rotated;
    size_t                first     = FindByteStart (bits);
    size_t                runAt     = 0;
    size_t                runLength = 0;
    size_t                seamCell  = 0;
    bool                  sync      = false;



    framed.assign (bits.begin() + (ptrdiff_t) first, bits.end());
    framed.insert (framed.end(), bits.begin(), bits.begin() + (ptrdiff_t) first);

    Split (framed, outStream, starts);

    outStream.seamCell    = first;
    outStream.sourceCells = bits.size();

    //  The write starts at the seam, so the end of the write overlaps sync
    //  bytes or junk rather than a sector.
    if (!outStream.FindSeam (runAt, runLength, sync))
    {
        return;
    }

    rotated.assign (framed.begin() + (ptrdiff_t) starts[runAt], framed.end());
    rotated.insert (rotated.end(), framed.begin(), framed.begin() + (ptrdiff_t) starts[runAt]);

    seamCell = (first + starts[runAt]) % bits.size();

    Split (rotated, outStream, starts);

    outStream.seamCell    = seamCell;
    outStream.sourceCells = bits.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindByteStart
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteStream::FindByteStart (std::span<const uint8_t> bits)
{
    size_t  count = bits.size();
    size_t  shift = 0;



    //  A byte starts at a one bit when none is being shifted in, and ends
    //  with its eighth bit; the first turn settles the framing.
    for (size_t at = 0; at < 2 * count; at++)
    {
        uint8_t  bit = bits[at % count];

        if (shift == 0 && bit == 0)
        {
            continue;
        }

        if (shift == 0 && at >= count)
        {
            return at - count;
        }

        shift = (shift + 1) % kBitsPerByte;
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::Split
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::Split (std::span<const uint8_t> bits, RawWriteStream & outStream, std::vector<size_t> & outStarts)
{
    size_t  at = 0;



    outStream.values.clear();
    outStream.zeros.clear();
    outStarts.clear();

    while (at < bits.size())
    {
        Byte    value = 0;
        size_t  zeros = 0;

        outStarts.push_back (at);

        for (size_t i = 0; i < kBitsPerByte; i++)
        {
            value = (Byte) ((value << 1) | ((at < bits.size() && bits[at] != 0) ? 1 : 0));
            at++;
        }

        while (at < bits.size() && bits[at] == 0 && zeros < kMaxZeros)
        {
            zeros++;
            at++;
        }

        outStream.values.push_back (value);
        outStream.zeros.push_back ((Byte) zeros);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindSyncs
//
//  A data prolog can have zero bits after it, as The Coveted Mirror's do, so
//  its bytes aren't sync bytes either. Its $AD and a first data byte of $AD
//  would otherwise be a run of filler.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::FindSyncs (std::vector<bool> & outSyncs) const
{
    size_t  count = values.size();



    outSyncs.assign (count, false);

    for (size_t at = 0; at < count; at++)
    {
        outSyncs[at] = IsSyncByte (at);
    }

    for (size_t at = 0; at < count; at++)
    {
        size_t  length = IsDataProlog (at) ? s_kPrologBytes + GetDataLength (at) : 0;

        for (size_t i = 0; i < length; i++)
        {
            outSyncs[(at + i) % count] = false;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindSyncRun
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::FindSyncRun (size_t & outAt, size_t & outLength) const
{
    size_t             count = values.size();
    std::vector<bool>  syncs;



    outAt     = 0;
    outLength = 0;

    FindSyncs (syncs);

    for (size_t at = 0; at < count; at++)
    {
        size_t  run = 0;

        if (!syncs[at] || syncs[(at + count - 1) % count])
        {
            continue;
        }

        while (run < count && syncs[(at + run) % count])
        {
            run++;
        }

        if (run < count && IsDataProlog ((at + run) % count))
        {
            continue;
        }

        if (run > outLength)
        {
            outAt     = at;
            outLength = run;
        }
    }

    return outLength > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindSeam
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::FindSeam (size_t & outAt, size_t & outLength, bool & outSync) const
{
    size_t               count  = values.size();
    size_t               most   = 0;
    size_t               group  = 0;
    std::vector<size_t>  prologs;



    outSync = FindSyncRun (outAt, outLength) && outLength >= kSyncRun;

    if (outSync || count == 0)
    {
        return count != 0;
    }

    for (size_t at = 0; at < count; at++)
    {
        if (values[at] == s_kPrologFirst && values[(at + 1) % count] == s_kPrologSecond && values[(at + 2) % count] == s_kPrologSecond)
        {
            prologs.push_back (at);
        }
    }

    if (prologs.empty())
    {
        return outLength > 0;
    }

    //  The prolog with the most prologs in the s_kGroupBytes from it.
    for (size_t i = 0; i < prologs.size(); i++)
    {
        size_t  within = 0;

        for (size_t other : prologs)
        {
            within += (other + count - prologs[i]) % count < s_kGroupBytes ? 1 : 0;
        }

        if (within > most)
        {
            most  = within;
            group = prologs[i];
        }
    }

    outAt     = group;
    outLength = 0;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FromNibbles
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::FromNibbles (std::span<const Byte> nibbles, RawWriteStream & outStream)
{
    size_t  length = FindRevolution (nibbles);
    size_t  at     = 0;



    outStream.values.assign (nibbles.begin(), nibbles.begin() + length);
    outStream.zeros.assign  (length, 0);

    while (at < length)
    {
        size_t  run = 0;

        while (at + run < length && nibbles[at + run] == s_kSyncValue)
        {
            run++;
        }

        if (run >= kSyncRun)
        {
            std::fill_n (outStream.zeros.begin() + at, run, (Byte) kSyncZeros);
        }

        at += std::max<size_t> (run, 1);
    }

    outStream.seamCell    = 0;
    outStream.sourceCells = outStream.GetCellCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindRevolution
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteStream::FindRevolution (std::span<const Byte> nibbles)
{
    for (size_t length = s_kMinRevolution; length + s_kMatchBytes <= nibbles.size(); length++)
    {
        if (std::equal (nibbles.begin(), nibbles.begin() + s_kMatchBytes, nibbles.begin() + length))
        {
            return length;
        }
    }

    return nibbles.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::TryFromSlot
//
//  A flux slot has no bit buffer, so its bits come from the flux
//  decoded at the controller's cell, which is what a drive reads from it.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::TryFromSlot (const DiskImage & image, int slot, RawWriteStream & outStream, bool & outVariedBitRate)
{
    FluxBitView                fluxView;
    TrackBitReader::TrackBits  source  = TrackBitReader::GetTrackBits (image, slot, fluxView);
    std::vector<uint8_t>       bits;
    bool                       hasBits = source.bits != nullptr && source.bitCount > 0;



    outVariedBitRate = false;

    if (hasBits)
    {
        TrackBitReader::UnpackBits (*source.bits, 0, source.bitCount, bits);
        FromBits (bits, outStream);

        outVariedBitRate = image.GetTrackKind (slot) == TrackKind::Flux && fluxView.HasVariedBitRate();
    }

    return hasBits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::GetCellCount
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteStream::GetCellCount() const
{
    size_t  cells = values.size() * kBitsPerByte;



    for (Byte count : zeros)
    {
        cells += count;
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FitToTurn
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::FitToTurn (size_t cells, RawWriteFit & outFit)
{
    RawWriteStream  original = *this;
    size_t          bestAt   = 0;
    size_t          bestRun  = 0;
    size_t          fillerAt = 0;
    bool            sync     = false;



    outFit       = RawWriteFit();
    outFit.cells = GetCellCount();
    outFit.turn  = cells;

    //  A track shorter than the turn is lengthened at the seam, and only a
    //  sync run is trimmed.
    if (!FindSeam (bestAt, bestRun, sync))
    {
        return false;
    }

    FitAtSeam (cells, bestAt, bestRun, sync, false, outFit);

    //  A track too long for the turn has its end written over its start. When the
    //  seam is in a sync run, the overlap lands on what follows the run, a
    //  field or marker such as Lode Runner's D4 D5 D6 on track 0, so the seam
    //  is moved to a filler run that takes it. A seam at a prolog, as
    //  Karateka's tracks have, doesn't move: their runs of one byte are data.
    if (!outFit.fits && sync && original.FindFiller (outFit.written - outFit.longest, fillerAt))
    {
        *this = std::move (original);

        FitAtSeam (cells, fillerAt, 0, false, false, outFit);
    }
    else if (!outFit.fits)
    {
        //  With no filler to take the overlap, bytes are cut from the end,
        //  the bytes just before the seam, so the overlap ends ahead of the
        //  sync bytes and marker at the start.
        *this = std::move (original);

        FitAtSeam (cells, bestAt, bestRun, sync, true, outFit);
    }

    return outFit.fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindFiller
//
//  The first byte of the longest run of one byte, with the same zero bits
//  after each, when the run's cells are more than `overlap` and
//  s_kFillerSlack more. Filler is such a run outside a standard data field
//  that has a sync run starting within s_kFillerSyncBytes bytes after it
//  and no data prolog between. A write's end can overlap filler without
//  changing what a loader reads.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::FindFiller (size_t overlap, size_t & outAt) const
{
    size_t  count     = values.size();
    size_t  bestCells = 0;



    outAt = 0;

    for (size_t at = 0; at < count; at++)
    {
        size_t  before = (at + count - 1) % count;
        size_t  run    = 0;
        size_t  cells  = 0;

        if ((values[before] == values[at] && zeros[before] == zeros[at]) || IsInDataField (at))
        {
            continue;
        }

        while (run < count && values[(at + run) % count] == values[at] && zeros[(at + run) % count] == zeros[at])
        {
            cells += kBitsPerByte + zeros[(at + run) % count];
            run++;
        }

        if (cells > bestCells && IsSyncRunSoonAfter ((at + run) % count))
        {
            bestCells = cells;
            outAt     = at;
        }
    }

    return count > 0 && bestCells > overlap + s_kFillerSlack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsSyncRunSoonAfter
//
//  A write's end that wraps onto a filler run splices the stream there, so
//  bytes after the splice read in frame only from the next sync run. A
//  filler inside a long field, such as Karateka's run of FB on track 0, has
//  none before the data its loader reads.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsSyncRunSoonAfter (size_t at) const
{
    size_t  count = values.size();
    size_t  run   = 0;



    for (size_t ahead = 0; ahead < std::min (count, s_kFillerSyncBytes + kSyncRun); ahead++)
    {
        size_t  index = (at + ahead) % count;

        if (run == 0 && (ahead > s_kFillerSyncBytes || IsDataProlog (index)))
        {
            return false;
        }

        run = IsSyncByte (index) ? run + 1 : 0;

        if (run >= kSyncRun)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsInDataField
//
//  Whether a byte is in the data (GetDataLength) or the epilog after the
//  nearest data prolog before it (IsDataProlog): a run of one byte there,
//  such as a sector of zeros, is data.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsInDataField (size_t at) const
{
    constexpr size_t  kLongestField = s_kPrologBytes + s_kThirteenBytes + s_kEpilogBytes;



    size_t  count = values.size();



    for (size_t back = s_kPrologBytes; back < std::min (count, kLongestField); back++)
    {
        size_t  prolog = (at + count - back) % count;

        if (IsDataProlog (prolog))
        {
            return back < s_kPrologBytes + GetDataLength (prolog) + s_kEpilogBytes;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::GetDataLength
//
//  A field's data ends at its DE AA epilog. AA is never a data byte, so the
//  first DE AA is the epilog. A protected disk can have another epilog. The
//  data then ends at the sync run ahead of the next D5 AA prolog, or at a
//  standard field's length when that is shorter, so that $FF data at the
//  end of a field isn't taken for a gap.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteStream::GetDataLength (size_t prolog) const
{
    size_t  count   = values.size();
    size_t  first   = prolog + s_kPrologBytes;
    size_t  longest = IsThirteenSectorField (prolog) ? s_kThirteenBytes : s_kDataBytes;
    size_t  syncs   = 0;



    for (size_t i = 0; i <= std::min (count, s_kThirteenBytes); i++)
    {
        size_t  at     = (first + i) % count;
        Byte    second = values[(at + 1) % count];

        if (values[at] == s_kEpilogFirst && second == s_kPrologSecond)
        {
            return i;
        }

        if (values[at] == s_kPrologFirst && second == s_kPrologSecond)
        {
            return std::min (i - syncs, longest);
        }

        syncs = IsSyncByte (at) ? syncs + 1 : 0;
    }

    return longest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsThirteenSectorField
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsThirteenSectorField (size_t prolog) const
{
    size_t  count = values.size();



    for (size_t back = 1; back < std::min (count, s_kAddressReach); back++)
    {
        size_t  at = (prolog + count - back) % count;

        if (values[at] == s_kPrologFirst && values[(at + 1) % count] == s_kPrologSecond)
        {
            return values[(at + 2) % count] == s_kThirteenThird;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsDataProlog
//
//  D5 AA B5 begins a 13-sector disk's address fields and Ultima IV's data
//  fields. It is a data prolog when the DE AA epilog is a 16-sector data
//  field's length after it, or a byte less, since a capture can miss a byte.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsDataProlog (size_t at) const
{
    size_t  count     = values.size();
    Byte    third     = values[(at + 2) % count];
    bool    isProlog  = values[at] == s_kPrologFirst && values[(at + 1) % count] == s_kPrologSecond;
    bool    hasEpilog = false;



    if (!isProlog || third != s_kThirteenThird)
    {
        return isProlog && third == s_kDataThird;
    }

    for (size_t length = s_kDataBytes - 1; length <= s_kDataBytes; length++)
    {
        size_t  end = (at + s_kPrologBytes + length) % count;

        hasEpilog = hasEpilog || (values[end] == s_kEpilogFirst && values[(end + 1) % count] == s_kPrologSecond);
    }

    return hasEpilog;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FitAtSeam
//
//  The stream turned to start at the seam, a sync run of `run` bytes from
//  `at`, or the byte at `at` for none, and fitted to the turn. With
//  `cutEnd`, bytes past the longest fit are cut from the end.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::FitAtSeam (size_t cells, size_t bestAt, size_t bestRun, bool sync, bool cutEnd, RawWriteFit & outFit)
{
    constexpr size_t  kSyncCells = kBitsPerByte + kSyncZeros;



    size_t  count     = values.size();
    size_t  middle    = 0;
    size_t  headSyncs = 0;
    size_t  tailSyncs = 0;
    size_t  headCells = 0;
    size_t  total     = 0;
    size_t  low       = cells + s_kOverlapCells - s_kLeadInCells - s_kLeadOutCells;



    outFit.addedSyncs = 0;
    outFit.tailSyncs  = 0;
    outFit.weakCells  = 0;
    outFit.gapSyncs   = 0;
    outFit.cutBytes   = 0;
    outFit.cutCells   = 0;

    middle = (bestAt + bestRun / 2) % count;

    for (size_t i = 0; i < middle; i++)
    {
        seamCell += kBitsPerByte + zeros[i];
    }

    if (sourceCells > 0)
    {
        seamCell %= sourceCells;
    }

    std::rotate (values.begin(), values.begin() + (ptrdiff_t) middle, values.end());
    std::rotate (zeros.begin(),  zeros.begin()  + (ptrdiff_t) middle, zeros.end());

    headSyncs = sync ? bestRun - bestRun / 2 : 0;
    tailSyncs = sync ? bestRun / 2 : 0;
    total     = GetCellCount();

    for (size_t i = 0; i < headSyncs; i++)
    {
        headCells += kBitsPerByte + zeros[i];
    }

    //  The overlap must fall on sync bytes rather than on the first byte after
    //  them. With no sync run the seam is at a prolog, and a short run has too
    //  few sync bytes ahead of the seam, so sync bytes are added.
    while (headSyncs < s_kSeamSyncs || total < low)
    {
        values.insert (values.begin(), s_kSyncValue);
        zeros.insert  (zeros.begin(),  (Byte) kSyncZeros);
        total     += kSyncCells;
        headCells += kSyncCells;
        headSyncs++;
        outFit.addedSyncs++;
    }

    //  The end of the write overlaps the stream by the cells past the turn,
    //  short of the last s_kResyncSyncs sync bytes ahead of the seam.
    while (total > GetLongestFit (cells, headCells) && tailSyncs > s_kTailSyncs)
    {
        total -= kBitsPerByte + zeros.back();

        values.pop_back();
        zeros.pop_back();
        tailSyncs--;
        outFit.tailSyncs++;
    }

    //  Then filler from the gaps between sectors, evenly.
    while (total > GetLongestFit (cells, headCells))
    {
        bool  dropped = DropGapFiller (headSyncs, values.size() - tailSyncs, total);

        if (!dropped)
        {
            break;
        }

        outFit.gapSyncs++;
    }

    //  A weak-bit stretch is a long run of zero bits, which reads as noise at
    //  any length, so the longest runs are shortened last. A protection can
    //  time a stretch, so it is shortened only when the gaps are spent.
    while (total > GetLongestFit (cells, headCells))
    {
        auto    longest = std::max_element (zeros.begin(), zeros.end());
        size_t  spare   = (longest != zeros.end() && *longest > s_kWeakZeros) ? *longest - s_kWeakZeros : 0;
        size_t  cut     = std::min (spare, total - GetLongestFit (cells, headCells));

        if (cut == 0)
        {
            break;
        }

        *longest         = (Byte) (*longest - cut);
        total           -= cut;
        outFit.weakCells += cut;
    }

    //  With nothing left to drop, the last bytes are cut rather than let the
    //  end of the write run over the sync bytes and marker at the start.
    while (cutEnd && total > GetLongestFit (cells, headCells) && values.size() > headSyncs)
    {
        size_t  byteCells = kBitsPerByte + zeros.back();

        total           -= byteCells;
        outFit.cutCells += byteCells;
        outFit.cutBytes++;

        values.pop_back();
        zeros.pop_back();
    }

    //  The timed turn isn't exact, so a track that fits within a few cells
    //  can run its end past the sync bytes ahead of the seam: Zork II's track
    //  19 fit by one cell and lost the sector after its seam. Sync bytes
    //  between sectors are dropped for a margin of 1/s_kMarginShare of the
    //  turn, where there are enough.
    while (total + cells / s_kMarginShare > GetLongestFit (cells, headCells) && total <= GetLongestFit (cells, headCells))
    {
        bool  dropped = DropGapFiller (headSyncs, values.size() - tailSyncs, total);

        if (!dropped)
        {
            break;
        }

        outFit.gapSyncs++;
    }

    outFit.written     = total;
    outFit.longest     = GetLongestFit (cells, headCells);
    outFit.seamCell    = seamCell;
    outFit.sourceCells = sourceCells > 0 ? sourceCells : outFit.cells;
    outFit.leadCells   = outFit.addedSyncs * kSyncCells;
    outFit.fits        = total <= outFit.longest && outFit.cutBytes == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DropGapFiller
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::DropGapFiller (size_t first, size_t end, size_t & ioTotal)
{
    size_t             bestAt    = 0;
    size_t             bestSpare = 0;
    size_t             at        = first;
    std::vector<bool>  gapSyncs;



    FindSyncs (gapSyncs);

    while (at < end)
    {
        size_t  run        = 0;
        size_t  syncs      = 0;
        size_t  syncAt     = end;
        size_t  plainAt    = end;
        size_t  plainSpare = 0;
        size_t  syncSpare  = 0;

        //  A byte with zero bits after it inside a sector's data isn't a
        //  sync byte (FindSyncs), and ends the run.
        while (at + run < end && values[at + run] == values[at] && (gapSyncs[at + run] || zeros[at + run] == 0))
        {
            size_t &  firstAt = gapSyncs[at + run] ? syncAt : plainAt;

            firstAt = std::min (firstAt, at + run);
            syncs  += gapSyncs[at + run] ? 1 : 0;
            run++;
        }

        //  A run's bytes with no zero bits after are filler only when it is
        //  a gap, and not the end of a data field.
        if (syncs > 0 && plainAt != end && !IsInDataField (at))
        {
            plainSpare = run - syncs;
        }

        syncSpare = syncs > s_kGapSyncs ? syncs - s_kGapSyncs : 0;

        if (plainSpare + syncSpare > bestSpare)
        {
            bestSpare = plainSpare + syncSpare;
            bestAt    = plainSpare > 0 ? plainAt : syncAt;
        }

        at += std::max<size_t> (run, 1);
    }

    if (bestSpare == 0)
    {
        return false;
    }

    ioTotal -= kBitsPerByte + zeros[bestAt];

    values.erase (values.begin() + (ptrdiff_t) bestAt);
    zeros.erase  (zeros.begin()  + (ptrdiff_t) bestAt);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::GetLongestFit
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteStream::GetLongestFit (size_t cells, size_t headCells)
{
    constexpr size_t  kResyncCells = s_kResyncSyncs * (kBitsPerByte + kSyncZeros);



    size_t  overlap = (headCells > kResyncCells) ? headCells - kResyncCells : 0;



    return cells + overlap - s_kLeadOutCells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::ToBits
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::ToBits (std::vector<uint8_t> & outBits) const
{
    outBits.clear();

    for (size_t i = 0; i < values.size(); i++)
    {
        for (size_t bit = 0; bit < kBitsPerByte; bit++)
        {
            outBits.push_back ((uint8_t) ((values[i] >> (kBitsPerByte - 1 - bit)) & 1));
        }

        outBits.insert (outBits.end(), zeros[i], 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::ToWrittenBits
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::ToWrittenBits (std::vector<uint8_t> & outBits) const
{
    std::vector<Byte>  stream;
    size_t             count = 0;



    outBits.clear();

    if (!BuildModuleStream (stream, count))
    {
        return;
    }

    for (size_t i = 0; i < count; i++)
    {
        for (size_t bit = 0; bit < kBitsPerByte; bit++)
        {
            outBits.push_back ((uint8_t) ((stream[i] >> (kBitsPerByte - 1 - bit)) & 1));
        }

        outBits.insert (outBits.end(), stream[kMaxBytes + i], 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::BuildModuleStream
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::BuildModuleStream (std::vector<Byte> & outStream, size_t & outCount) const
{
    std::vector<Byte>  moduleValues;
    std::vector<Byte>  moduleZeros;



    outStream.clear();
    outCount = 0;

    AppendModuleBytes (moduleValues, moduleZeros);

    if (moduleValues.empty() || moduleValues.size() > kMaxBytes)
    {
        return false;
    }

    outCount = moduleValues.size();

    moduleValues.resize (kMaxBytes, 0);
    moduleZeros.resize  (kMaxBytes, 0);

    outStream = std::move (moduleValues);
    outStream.insert (outStream.end(), moduleZeros.begin(), moduleZeros.end());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::AppendModuleBytes
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::AppendModuleBytes (std::vector<Byte> & ioValues, std::vector<Byte> & ioZeros) const
{
    for (size_t i = 0; i < values.size(); i++)
    {
        size_t  count  = zeros[i];
        Byte    filler = count >= s_kWeakZeros ? s_kWeakFlux : (Byte) 0;

        ioValues.push_back (values[i]);
        ioZeros.push_back  ((Byte) (count % kBitsPerByte));

        //  A weak-bit stretch keeps one flux change each eight cells: a real
        //  drive's read amplifier, given none for that long, takes time to
        //  settle again and loses the data between weak stretches. Seven
        //  cells with no change still read as noise.
        for (size_t eight = 0; eight < count / kBitsPerByte; eight++)
        {
            ioValues.push_back (filler);
            ioZeros.push_back  (0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::MakeErase
//
//  Sync bytes in runs as an ordinary track's gaps are: thousands of $FF in a
//  row arrived damaged on every try over a real //c's serial port at 115,200
//  baud. It is a little shorter than the track, so FitToTurn lengthens it at
//  its seam to the turn.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::MakeErase (size_t cells, RawWriteStream & outStream)
{
    size_t  count = cells * s_kErasePercent / 100 / (kBitsPerByte + kSyncZeros);



    outStream.values.clear();
    outStream.zeros.clear();

    for (size_t i = 0; i < count; i++)
    {
        bool  end = i % s_kEraseRun == s_kEraseRun - 1 || i == count - 1;

        outStream.values.push_back (end ? s_kEraseEnd : s_kSyncValue);
        outStream.zeros.push_back  (end ? (Byte) 0 : (Byte) kSyncZeros);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::MakeNoFluxErase
//
//  The module omits the self-sync bytes around a stream that starts with a
//  0, so the turn has no flux changes but those of the write current turned
//  on and off.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::MakeNoFluxErase (size_t cells, RawWriteStream & outStream)
{
    constexpr size_t  kByteCells = kBitsPerByte + kModuleZeros;



    size_t  length = cells + cells * s_kEraseExtra / 100;
    size_t  count  = (length + kByteCells - 1) / kByteCells;



    outStream.values.assign (count, (Byte) 0);
    outStream.zeros.assign  (count, (Byte) kModuleZeros);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsRawImage
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsRawImage (std::span<const Byte> fileBytes)
{
    static constexpr Byte  kWoz1[] = { 'W', 'O', 'Z', '1' };
    static constexpr Byte  kWoz2[] = { 'W', 'O', 'Z', '2' };



    bool  woz = fileBytes.size() >= std::size (kWoz1) && (std::equal (std::begin (kWoz1), std::end (kWoz1), fileBytes.begin()) || std::equal (std::begin (kWoz2), std::end (kWoz2), fileBytes.begin()));



    return woz || fileBytes.size() == NibbleImageCodec::kNibImageSize || fileBytes.size() == NibbleImageCodec::kNb2ImageSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::GetImageTracks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RawWriteStream::GetImageTracks (std::span<const Byte> fileBytes, std::vector<RawWriteTrack> & outTracks, std::vector<RawWriteSkip> & outSkipped, int & outTooLong)
{
    HRESULT    hr = S_OK;
    DiskImage  image;



    hr = ListImageTracks (fileBytes, image, outTracks, outSkipped, outTooLong);
    CHR (hr);

    FatTrackWrite::PlanImage (image, outTracks);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::ListImageTracks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RawWriteStream::ListImageTracks (std::span<const Byte> fileBytes, DiskImage & outImage, std::vector<RawWriteTrack> & outTracks, std::vector<RawWriteSkip> & outSkipped, int & outTooLong)
{
    HRESULT                        hr        = S_OK;
    std::vector<Byte>              raw (fileBytes.begin(), fileBytes.end());
    std::vector<Byte>              moduleStream;
    std::vector<RawWriteSkip>      empty;
    std::vector<RawWriteArcPlan>   plans;
    std::vector<RawWriteArcGroup>  groups;
    std::vector<RawWriteTrack>     planned;
    size_t                         trackSize = fileBytes.size() / NibbleImageCodec::kTrackCount;
    size_t                         count     = 0;
    bool                           nib       = fileBytes.size() == NibbleImageCodec::kNibImageSize || fileBytes.size() == NibbleImageCodec::kNb2ImageSize;
    bool                           known     = IsRawImage (fileBytes);



    outTracks.clear();
    outSkipped.clear();
    outTooLong = -1;
    CBREx (known, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (nib)
    {
        for (int track = 0; track < NibbleImageCodec::kTrackCount; track++)
        {
            RawWriteTrack  entry;

            entry.position = track * DiskImage::kQuarterTracksPerWholeTrack;
            FromNibbles (fileBytes.subspan ((size_t) track * trackSize, trackSize), entry.stream);
            outTracks.push_back (std::move (entry));
        }
    }
    else
    {
        hr = WozLoader::Load (raw, outImage);
        CHR (hr);

        for (int position = 0; position < kWritablePositions; position++)
        {
            int            slot     = outImage.ResolveQuarterTrack (position);
            int            whole    = position - position % DiskImage::kQuarterTracksPerWholeTrack;
            int            next     = whole + DiskImage::kQuarterTracksPerWholeTrack;
            bool           distinct = position == whole || (slot != outImage.ResolveQuarterTrack (whole) && (next >= DiskImage::kQuarterTrackCount || slot != outImage.ResolveQuarterTrack (next)));
            RawWriteTrack  entry;

            if (slot < 0 || !distinct)
            {
                continue;
            }

            if (!TryFromSlot (outImage, slot, entry.stream, entry.hasVariedBitRate))
            {
                empty.push_back ({ position, RawWriteSkip::Reason::NoBits });
                continue;
            }

            entry.position = position;
            outTracks.push_back (std::move (entry));
        }

        //  The positions of a plan are written as its arcs, so they are
        //  taken out of the tracks. The tracks beside them are compared with
        //  them too.
        hr = RawWriteArcs::PlanImage (fileBytes, plans, groups);
        CHR (hr);

        for (const RawWriteArcPlan & plan : plans)
        {
            std::ranges::copy_if (outTracks, std::back_inserter (planned), [&plan] (const RawWriteTrack & track) { return IsInPlan (plan, track.position); });
            std::erase_if (outTracks, [&plan] (const RawWriteTrack & track) { return IsInPlan (plan, track.position); });
        }

        DropOffCenterReads  (outTracks, outSkipped, planned);
        DropHalfTrackCopies (outTracks);

        outSkipped.insert (outSkipped.end(), empty.begin(), empty.end());
        std::ranges::sort (outSkipped, {}, &RawWriteSkip::position);

        for (const RawWriteArcPlan & plan : plans)
        {
            AddPlan (plan, outTracks);
        }
    }

    for (const RawWriteTrack & track : outTracks)
    {
        if (track.plan == nullptr && !track.stream.BuildModuleStream (moduleStream, count))
        {
            outTooLong = track.position;
            CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsInPlan
//
//  From the lowest of a plan's positions and erases to the highest.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsInPlan (const RawWriteArcPlan & plan, int position)
{
    int  first = plan.erased.empty() ? plan.positions.front() : std::min (plan.positions.front(), plan.erased.front());
    int  last  = plan.erased.empty() ? plan.positions.back()  : std::max (plan.positions.back(),  plan.erased.back());



    return position >= first && position <= last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::AddPlan
//
//  The plan's erases, in order, and then its arcs, ahead of the first track
//  above them. A piece of a run after the first has no erases, and goes ahead
//  of the first track above the run, after the pieces before it.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::AddPlan (const RawWriteArcPlan & plan, std::vector<RawWriteTrack> & ioTracks)
{
    std::vector<RawWriteTrack>  added;
    RawWriteTrack               arcs;
    int                         last  = plan.erased.empty() ? plan.positions.back() : plan.erased.back();
    auto                        above = std::find_if (ioTracks.begin(), ioTracks.end(), [last] (const RawWriteTrack & track) { return track.position > last; });



    for (int position : plan.erased)
    {
        RawWriteTrack  erase;

        erase.position = position;
        erase.isErase  = true;

        MakeErase (plan.turn, erase.stream);
        added.push_back (std::move (erase));
    }

    arcs.position = plan.arcs.front().position;
    arcs.plan     = std::make_shared<const RawWriteArcPlan> (plan);
    added.push_back (std::move (arcs));

    ioTracks.insert (above, std::make_move_iterator (added.begin()), std::make_move_iterator (added.end()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DropOffCenterReads
//
//  A quarter position that is only the whole tracks beside it read off
//  center isn't written, since its write would overwrite them. A whole track
//  beside a half track that is written, with no sector of its own and mostly
//  that half track's edge, as Karateka's track 3 beside 2.5, is the blank
//  between them on the disk that was read: it is erased with sync bytes
//  before the half track is written, rather than written after it over the
//  half track's edge. Each decision is made before the list changes.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::DropOffCenterReads (std::vector<RawWriteTrack> & ioTracks, std::vector<RawWriteSkip> & outSkipped, std::span<const RawWriteTrack> planned)
{
    std::set<int>                          dropped;
    std::set<int>                          copies;
    std::vector<bool>                      otherBytes;
    std::set<int>                          erasedAll;
    std::map<int, std::vector<int>>        erasesBefore;
    std::vector<RawWriteTrack>             kept;
    int                                    perTrack = DiskImage::kQuarterTracksPerWholeTrack;



    outSkipped.clear();

    auto  find = [&ioTracks, &dropped] (int position) -> const RawWriteStream *
    {
        for (const RawWriteTrack & track : ioTracks)
        {
            if (track.position == position && !dropped.contains (position))
            {
                return &track.stream;
            }
        }

        return nullptr;
    };

    auto  findWhole = [&find, &planned] (int position) -> const RawWriteStream *
    {
        auto  inPlan = std::ranges::find (planned, position, &RawWriteTrack::position);

        return inPlan != planned.end() ? &inPlan->stream : find (position);
    };


    for (const RawWriteTrack & track : ioTracks)
    {
        int                     whole = track.position - track.position % perTrack;
        const RawWriteStream  * below = findWhole (whole);
        const RawWriteStream  * above = findWhole (whole + perTrack);
        bool                    other = false;

        if (track.position == whole)
        {
            continue;
        }

        //  The tests of IsOffCenterRead and IsOtherTrack, on one comparison
        //  with the tracks beside it.
        FindOtherBytes (track.stream, below, above, otherBytes);
        other = IsMostlyOther (track.stream, otherBytes);

        if (!other && !HasOtherSector (track.stream, otherBytes) && HasSectorStarts (track.stream, below, above))
        {
            dropped.insert (track.position);
        }
        else if (!other)
        {
            copies.insert (track.position);
        }
    }

    for (const RawWriteTrack & track : ioTracks)
    {
        const RawWriteStream  * below   = find (track.position - perTrack / 2);
        const RawWriteStream  * above   = find (track.position + perTrack / 2);
        int                     first   = below != nullptr ? track.position - perTrack / 2 : track.position + perTrack / 2;
        int                     between = below != nullptr ? track.position - 1 : track.position + 1;

        if (track.position % perTrack != 0 || (below == nullptr && above == nullptr))
        {
            continue;
        }

        //  A whole track also read a quarter track toward the half track, a
        //  read dropped above as one of it, is wider than the half track's
        //  edge, so it is written.
        if (dropped.contains (between))
        {
            continue;
        }

        if (IsOffCenterRead (track.stream, below, above) && IsHalfTrackEdge (track.stream, below, above))
        {
            dropped.insert (track.position);
            erasedAll.insert (track.position);
            erasesBefore[first].push_back (track.position);
        }
    }

    for (const RawWriteTrack & track : ioTracks)
    {
        for (int erased : erasesBefore[track.position])
        {
            RawWriteTrack  erase;

            erase.position = erased;
            erase.isErase  = true;

            for (const RawWriteTrack & source : ioTracks)
            {
                if (source.position == erased)
                {
                    MakeErase (source.stream.GetCellCount(), erase.stream);
                }
            }

            kept.push_back (std::move (erase));
        }

        if (!dropped.contains (track.position))
        {
            kept.push_back (track);
            kept.back().isMostlyCopy = copies.contains (track.position);
        }
        else if (!erasedAll.contains (track.position))
        {
            outSkipped.push_back ({ track.position, RawWriteSkip::Reason::OffCenterRead });
        }
    }

    ioTracks = std::move (kept);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DropHalfTrackCopies
//
//  A half track that a drive reads from three positions, 0.25, 0.5 and 0.75,
//  is at all three in the image. A write at 0.5 is read at 0.25 and 0.75 too.
//  Written at all three, only the last write survives, a quarter track off
//  center and a half track from the next track's first write, at 1.25.
//
//  A stream at a whole track isn't in the list at the positions beside it
//  (ListImageTracks). Two or three positions in a row with no whole track
//  always include the half track.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::DropHalfTrackCopies (std::vector<RawWriteTrack> & ioTracks)
{
    int            perTrack = DiskImage::kQuarterTracksPerWholeTrack;
    int            half     = perTrack / 2;
    std::set<int>  copies;



    for (const RawWriteTrack & track : ioTracks)
    {
        int   middle  = track.position - track.position % perTrack + half;
        auto  halfway = std::ranges::find (ioTracks, middle, &RawWriteTrack::position);

        if (track.position % 2 != 0 && halfway != ioTracks.end() && track.stream.values == halfway->stream.values && track.stream.zeros == halfway->stream.zeros)
        {
            copies.insert (track.position);
        }
    }

    std::erase_if (ioTracks, [&copies] (const RawWriteTrack & track) { return copies.contains (track.position); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FormatPosition
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::FormatPosition (int position)
{
    int  perTrack = DiskImage::kQuarterTracksPerWholeTrack;



    return (position % perTrack == 0) ? std::to_string (position / perTrack) : std::format ("{:g}", position / (double) perTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DescribeTrack
//
//  As "Raw write of track 2.5: 51040 bits, 51190 fit a turn of 51250. Added
//  6 sync bytes at the seam." A track that doesn't fit wraps, or has its
//  last bytes cut, and the line has the excess.
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::DescribeTrack (const RawWriteTrack & track, const RawWriteFit & fit)
{
    std::string               text    = std::format ("Raw write of track {}: {}{} bits, {} fit a turn of {}.", FormatPosition (track.position), track.isErase ? "an erase of sync bytes, " : "",
                                                     fit.written, fit.longest, fit.turn);
    std::vector<std::string>  dropped;



    if (track.fatPart == FatTrackPart::Erase)
    {
        return std::format ("Raw write of track {}: erased.", FormatPosition (track.position));
    }

    if (fit.cutBytes > 0)
    {
        text += std::format (" Too long by {} bits: left out the last {} bytes.", fit.written + fit.cutCells - fit.longest, fit.cutBytes);
    }
    else if (!fit.fits)
    {
        text += std::format (" Too long by {} bits, so it wraps.", fit.written - fit.longest);
    }

    if (fit.addedSyncs > 0)
    {
        text += std::format (" Added {} sync bytes at the seam.", fit.addedSyncs);
    }

    if (fit.tailSyncs > 0)
    {
        dropped.push_back (std::format ("{} sync bytes at the end", fit.tailSyncs));
    }

    if (fit.weakCells > 0)
    {
        dropped.push_back (std::format ("{} bits from weak-bit runs", fit.weakCells));
    }

    if (fit.gapSyncs > 0)
    {
        dropped.push_back (std::format ("{} sync bytes between sectors", fit.gapSyncs));
    }

    for (size_t each = 0; each < dropped.size(); each++)
    {
        text += (each == 0) ? " Dropped " : (each + 1 == dropped.size()) ? " and " : ", ";
        text += dropped[each];
    }

    text += dropped.empty() ? "" : ".";

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DescribeOverruns
//
//  As "These tracks are too long for this drive: 1 by 117 bits, 4 by 18
//  bits. They will wrap around." Tracks whose last bytes are cut are
//  listed apart: "This track is too long for this drive: 6 by 40
//  bits. Its last bytes will be left out."
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::DescribeOverruns (const std::vector<RawWriteTrack> & tracks, size_t cells)
{
    std::vector<std::string>  wraps;
    std::vector<std::string>  cuts;
    std::string               text;
    std::string               cutText;



    for (const RawWriteTrack & track : tracks)
    {
        RawWriteStream  stream = track.stream;
        RawWriteFit     fit;

        if (track.plan != nullptr || track.fatPart == FatTrackPart::Erase || stream.FitToTurn (cells, fit))
        {
            continue;
        }

        (fit.cutBytes > 0 ? cuts : wraps).push_back (std::format ("{} by {} bits", FormatPosition (track.position), fit.written + fit.cutCells - fit.longest));
    }

    if (!wraps.empty())
    {
        text = wraps.size() == 1 ? "This track is too long for this drive: " : "These tracks are too long for this drive: ";

        for (size_t each = 0; each < wraps.size(); each++)
        {
            text += (each == 0 ? "" : ", ") + wraps[each];
        }

        text += wraps.size() == 1 ? ". It will wrap around." : ". They will wrap around.";
    }

    if (!cuts.empty())
    {
        cutText = cuts.size() == 1 ? "This track is too long for this drive: " : "These tracks are too long for this drive: ";

        for (size_t each = 0; each < cuts.size(); each++)
        {
            cutText += (each == 0 ? "" : ", ") + cuts[each];
        }

        text += (text.empty() ? "" : " ") + cutText + (cuts.size() == 1 ? ". Its last bytes will be left out." : ". Their last bytes will be left out.");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DescribeUnfitTracks
//
//  As "Tracks 0, 1 are too long for this drive and wrapped around. Track 4
//  is too long for this drive and was truncated to fit. This copy may not
//  work." The positions are quarter tracks.
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::DescribeUnfitTracks (const std::vector<int> & wrapped, const std::vector<int> & cut)
{
    std::string  wrappedList;
    std::string  cutList;
    std::string  text;



    for (size_t each = 0; each < wrapped.size(); each++)
    {
        wrappedList += std::format ("{}{}", each == 0 ? "" : ", ", wrapped[each] / 4.0);
    }

    for (size_t each = 0; each < cut.size(); each++)
    {
        cutList += std::format ("{}{}", each == 0 ? "" : ", ", cut[each] / 4.0);
    }

    if (!wrapped.empty())
    {
        text = (wrapped.size() == 1 ? "Track " : "Tracks ") + wrappedList + (wrapped.size() == 1 ? " is" : " are") + " too long for this drive and wrapped around.";
    }

    if (!cut.empty())
    {
        text += std::string (text.empty() ? "" : " ") + (cut.size() == 1 ? "Track " : "Tracks ") + cutList + (cut.size() == 1 ? " is too long for this drive and was truncated to fit." : " are too long for this drive and were truncated to fit.");
    }

    if (!text.empty())
    {
        text += " This copy may not work.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DescribeSkipped
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::DescribeSkipped (const std::vector<RawWriteSkip> & skipped)
{
    std::vector<int>  offCenter;
    std::vector<int>  noBits;
    std::string       first;
    std::string       second;



    for (const RawWriteSkip & skip : skipped)
    {
        (skip.reason == RawWriteSkip::Reason::NoBits ? noBits : offCenter).push_back (skip.position);
    }

    first  = DescribeReason (offCenter, "it is an off-center read of the tracks beside it", "they are off-center reads of the tracks beside them");
    second = DescribeReason (noBits, "it is a flux track with no data", "they are flux tracks with no data");

    return first + (first.empty() || second.empty() ? "" : " ") + second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DescribeVariedBitRate
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::DescribeVariedBitRate (const std::vector<RawWriteTrack> & tracks)
{
    std::string  list;
    size_t       count = 0;



    for (const RawWriteTrack & track : tracks)
    {
        if (track.hasVariedBitRate)
        {
            list += (list.empty() ? "" : ", ") + FormatPosition (track.position);
            count++;
        }
    }

    return list.empty() ? list : std::format ("The bit rate of {} {} varies along the track, and a raw write has one bit rate. Copy protection that depends on the bit rate fails on the copy.",
                                              count == 1 ? "track" : "tracks", list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::DescribeReason
//
//  As "Tracks 2.25, 2.75 are not written in a raw write: " and the reason.
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteStream::DescribeReason (const std::vector<int> & positions, const char * pszOne, const char * pszMany)
{
    std::string  list;
    bool         one  = positions.size() == 1;



    for (int position : positions)
    {
        list += (list.empty() ? "" : ", ") + FormatPosition (position);
    }

    return list.empty() ? list : std::format ("{} {} {} not written in a raw write: {}.", one ? "Track" : "Tracks", list, one ? "is" : "are", one ? pszOne : pszMany);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::GetSharedPart
//
//  The part of a stream's s_kChunkBytes-byte chunks with minValues different
//  bytes or more that is found in either neighbor, with outChunks how many
//  there are. Each neighbor is looked at around twice so a chunk that wraps
//  is found.
//
////////////////////////////////////////////////////////////////////////////////

double RawWriteStream::GetSharedPart (const RawWriteStream & stream, const RawWriteStream * below, const RawWriteStream * above, size_t minValues, size_t & outChunks)
{
    std::vector<Byte>  turns[2];
    size_t             found = 0;



    outChunks = 0;

    for (size_t i = 0; i < 2; i++)
    {
        const RawWriteStream  * side = i == 0 ? below : above;

        if (side != nullptr)
        {
            turns[i] = side->values;
            turns[i].insert (turns[i].end(), side->values.begin(), side->values.end());
        }
    }

    for (size_t at = 0; at + s_kChunkBytes <= stream.values.size(); at += s_kChunkBytes)
    {
        auto  first = stream.values.begin() + (ptrdiff_t) at;
        auto  last  = first + (ptrdiff_t) s_kChunkBytes;
        bool  hit   = false;

        if (std::set<Byte> (first, last).size() < minValues)
        {
            continue;
        }

        for (const std::vector<Byte> & turn : turns)
        {
            hit = hit || std::search (turn.begin(), turn.end(), first, last) != turn.end();
        }

        outChunks++;
        found += hit ? 1 : 0;
    }

    return outChunks == 0 ? 0.0 : (double) found / (double) outChunks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsHalfTrackEdge
//
//  Most of a track of sync bytes is found in any other track with long runs
//  of them, so its data is compared apart from them. Lode Runner's track 33
//  is nine tenths sync bytes, and none of its data is in track 32.5. Over
//  half of the data of Karateka's track 3 is in track 2.5.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsHalfTrackEdge (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above)
{
    size_t  chunks    = 0;
    size_t  data      = 0;
    double  share     = GetSharedPart (track, below, above, 1, chunks);
    double  dataShare = GetSharedPart (track, below, above, s_kDataValues, data);



    return share >= s_kBleedShare && (data < s_kMinDataChunks || dataShare >= s_kDataShare);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsOffCenterRead
//
//  Each D5 AA in the stream, with the bytes after it, has to be in a track
//  beside it, and so does the rest.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsOffCenterRead (const RawWriteStream & quarter, const RawWriteStream * below, const RawWriteStream * above)
{
    return HasSectorStarts (quarter, below, above) && !HasOtherData (quarter, below, above);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::HasSectorStarts
//
//  Sectors are looked for apart from the rest because a slip in framing after
//  a weak-bit stretch changes the bytes for a while, but a sector starts at
//  its prolog. Each stream is looked at around twice, so a sector that wraps
//  past its end is found too. A read half a track off center has a few bytes
//  misread, as Hard Hat Mack's track 34.5 has, so a few of its starts can
//  differ by a few bytes (s_kMisreadStarts and s_kMisreadBytes).
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::HasSectorStarts (const RawWriteStream & quarter, const RawWriteStream * below, const RawWriteStream * above)
{
    std::vector<Byte>  turns[2];
    std::vector<Byte>  own     = quarter.values;
    size_t             count   = quarter.values.size();
    size_t             starts  = 0;
    size_t             misread = 0;
    bool               hasSide = below != nullptr || above != nullptr;



    //  With no track beside it, a stream can't be a read of one.
    if (!hasSide)
    {
        return false;
    }

    for (size_t i = 0; i < 2; i++)
    {
        const RawWriteStream  * side = i == 0 ? below : above;

        if (side != nullptr)
        {
            turns[i] = side->values;
            turns[i].insert (turns[i].end(), side->values.begin(), side->values.end());
        }
    }

    own.insert (own.end(), quarter.values.begin(), quarter.values.end());

    for (size_t at = 0; at < count && count >= s_kSectorBytes; at++)
    {
        auto  first = own.begin() + (ptrdiff_t) at;
        auto  last  = first + (ptrdiff_t) s_kSectorBytes;
        bool  found = false;

        if (own[at] != s_kPrologFirst || own[at + 1] != s_kPrologSecond)
        {
            continue;
        }

        for (const std::vector<Byte> & turn : turns)
        {
            found = found || std::search (turn.begin(), turn.end(), first, last) != turn.end();
        }

        starts++;

        if (found)
        {
            continue;
        }

        misread++;

        for (const std::vector<Byte> & turn : turns)
        {
            for (size_t i = 0; i + s_kSectorBytes <= turn.size() && !found; i++)
            {
                found = turn[i] == s_kPrologFirst && turn[i + 1] == s_kPrologSecond
                        && std::inner_product (first, last, turn.begin() + (ptrdiff_t) i, (size_t) 0, std::plus<>(), std::not_equal_to<>()) <= s_kMisreadBytes;
            }
        }

        if (!found)
        {
            return false;
        }
    }

    return (double) misread <= s_kMisreadStarts * (double) starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::HasOtherData
//
//  Whether a stream has data that isn't in the tracks beside it, below and
//  above, either of which can be null. An off-center read has misread bits, so
//  some of its bytes match neither track. The data is different only when more
//  than s_kOtherShare of a sector's bytes, or of the whole stream's, are
//  readable bytes found in neither track.
//
//  In captures of disks, a sector of an off-center read had up to 40% of its
//  bytes unmatched, and a sector that was only on the quarter track had 90%
//  or more. An off-center read of a track three quarters of a track away
//  isn't in the tracks beside it either, but 8% or more of its bytes are
//  unreadable. Tracks with different data had 1% or fewer.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::HasOtherData (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above)
{
    std::vector<bool>  other;



    FindOtherBytes (track, below, above, other);

    return HasOtherSector (track, other) || IsMostlyOther (track, other);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::HasOtherSector
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::HasOtherSector (const RawWriteStream & track, const std::vector<bool> & other)
{
    size_t  count    = track.values.size();
    size_t  inSector = 0;
    size_t  length   = 0;



    for (size_t at = 0; at < count; at++)
    {
        if (track.values[at] != s_kPrologFirst || track.values[(at + 1) % count] != s_kPrologSecond)
        {
            continue;
        }

        length   = track.GetSectorLength (at);
        inSector = 0;

        for (size_t i = 0; i < length; i++)
        {
            inSector += other[(at + i) % count] ? 1 : 0;
        }

        if (length >= s_kMinSector && (double) inSector > s_kOtherShare * (double) length)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsOtherTrack
//
//  The part of HasOtherData for the whole stream. One damaged sector in a
//  copy of a track beside it doesn't make it another track.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsOtherTrack (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above)
{
    std::vector<bool>  other;



    FindOtherBytes (track, below, above, other);

    return IsMostlyOther (track, other);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::IsMostlyOther
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteStream::IsMostlyOther (const RawWriteStream & track, const std::vector<bool> & other)
{
    size_t  count      = track.values.size();
    size_t  different  = 0;
    size_t  unreadable = 0;



    for (size_t at = 0; at < count; at++)
    {
        different  += other[at] ? 1 : 0;
        unreadable += RawWriteBitMatch::IsReadable (track, at) ? 0 : 1;
    }

    return (double) different > s_kOtherShare * (double) count && (double) unreadable <= s_kUnreadable * (double) count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::FindOtherBytes
//
//  Sync bytes aren't included, since read off center they can have more or
//  fewer zero bits after them.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteStream::FindOtherBytes (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above, std::vector<bool> & outOther)
{
    RawWriteBitMatch  beside;



    if (below != nullptr)
    {
        beside.Add (*below);
    }

    if (above != nullptr)
    {
        beside.Add (*above);
    }

    beside.FindUnmatched (track, outOther);

    for (size_t at = 0; at < track.values.size(); at++)
    {
        outOther[at] = outOther[at] && !track.IsSyncByte (at);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream::GetSectorLength
//
//  The bytes from a D5 AA prolog up to the next one, or a data field's bytes
//  with its prolog and epilog when that is fewer.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteStream::GetSectorLength (size_t prolog) const
{
    size_t  count   = values.size();
    size_t  data    = IsThirteenSectorField (prolog) ? s_kThirteenBytes : s_kDataBytes;
    size_t  longest = std::min (count, s_kPrologBytes + data + s_kEpilogBytes);



    for (size_t length = s_kPrologBytes; length < longest; length++)
    {
        size_t  at = (prolog + length) % count;

        if (values[at] == s_kPrologFirst && values[(at + 1) % count] == s_kPrologSecond)
        {
            return length;
        }
    }

    return longest;
}
