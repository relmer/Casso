#include "Pch.h"

#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CaptureStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::AlignNoisy
//
//  A track with a stretch that has no flux, which the drive reads as noise:
//  a different count of bytes on each pass, so a revolution's bytes don't
//  repeat at one length and the bytes after the stretch are framed anew.
//  The revolution is the first read's from a start in the bytes that do
//  repeat (FindNoisyStart), and every revolution of every read is aligned
//  to it by the windows of kAlignBytes found once in it (AnchorRead), so
//  the bytes between two of them can be a stretch that differs of any
//  length (MapGap). A read with no whole revolution aligned makes the stream
//  unstable. False when the first read doesn't repeat.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::AlignNoisy (const Position & position, Stream & outStream, std::vector<Alignment> & outAlignments, bool & outUnstable)
{
    size_t                                start  = 0;
    size_t                                length = 0;
    std::unordered_map<uint64_t, size_t>  places;   // each window's place in the revolution, SIZE_MAX for one found twice
    std::vector<Byte>                     ring;     // the revolution, marks ignored, and its first bytes again
    bool                                  found  = !position.reads.empty() && FindNoisyStart (position.reads[0], start, length);



    outStream          = Stream();
    outStream.position = position.position;
    outUnstable        = false;

    outAlignments.clear();

    if (!found)
    {
        return false;
    }

    outStream.start = start;
    outStream.bytes.assign (position.reads[0].begin() + (ptrdiff_t) start, position.reads[0].begin() + (ptrdiff_t) (start + length));

    for (size_t at = 0; at < length + kAlignBytes - 1; at++)
    {
        ring.push_back (outStream.bytes[at % length] | 0x80);
    }

    for (size_t at = 0; at < length; at++)
    {
        uint64_t  hash  = HashWindow (ring, at);
        auto      known = places.find (hash);

        if (known == places.end())
        {
            places.emplace (hash, at);
        }
        else
        {
            known->second = SIZE_MAX;
        }
    }

    for (size_t read = 0; read < position.reads.size(); read++)
    {
        size_t  before = outAlignments.size();

        AnchorRead (ring, places, read, position.reads[read], position.reads.size() > kWholeReads, outAlignments);

        outUnstable = outUnstable || outAlignments.size() == before;

    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MarkRandom
//
//  Each stretch most reads differ on (FindDiffering) that every revolution
//  read otherwise, from s_kRandomPasses revolutions or more, made weak: a
//  few bits with no flux, which the drive reads as random bits. The bytes
//  a write splice frames differently are framed one of a few ways, so some
//  revolutions read them alike.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::MarkRandom (const Position & position, const std::vector<Byte> & revolution, const std::vector<Alignment> & alignments, std::vector<bool> & ioWeak)
{
    std::vector<std::pair<size_t, size_t>>  stretches;



    FindDiffering (position, revolution, alignments, stretches);

    for (const auto & [before, after] : stretches)
    {
        std::set<std::vector<Byte>>  versions;
        size_t                       voters = 0;

        for (const Alignment & alignment : alignments)
        {
            std::vector<Byte>  theirs;

            if (TryGetVersion (position, revolution, alignment, before, after, theirs))
            {
                versions.insert (std::move (theirs));
                voters++;
            }
        }

        if (voters >= s_kRandomPasses && versions.size() == voters)
        {
            std::fill (ioWeak.begin() + (ptrdiff_t) before + 1, ioWeak.begin() + (ptrdiff_t) after, true);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::TimeZeros
//
//  The zero bits after each byte of a stream from the moments the reads
//  caught their bytes. The capture loop catches a byte up to a poll's
//  s_kPollCycles after it is whole, and marks it when the latch has it at
//  the second read too, 8 or 12 cycles later; a byte stays in the latch
//  s_kHoldCycles and s_kZeroCycles more for each zero bit after it. The next
//  poll is a fixed number of cycles after the catch, so the zero bits after
//  a byte move the moment its next byte is caught by a known amount, and a
//  count that fits one byte's marks better can fit the bytes after it worse.
//  So the counts are the sequence for the whole stream that the marks make
//  likeliest: each revolution's moments are equally likely, a count is as
//  likely as the share of them that fit the byte's mark, a mark none fits is
//  s_kMissOdds, and a byte other than a sync byte has at most s_kMaxZeros.
//  The s_kBeamWidth likeliest sequences so far are followed, and one with
//  the same moments as a likelier one is dropped. -1 for a byte that fits
//  too few revolutions.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::TimeZeros (const Position & position, const std::vector<Byte> & bytes, const std::vector<Alignment> & alignments, std::vector<int> & outZeros)
{
    struct Hypothesis
    {
        std::vector<uint8_t>  phases;
        double                score;
        size_t                node;
    };

    size_t                               length  = bytes.size();
    std::vector<uint8_t>                 phases (alignments.size(), s_kAllPhases);
    std::vector<Hypothesis>              beam;
    std::vector<std::pair<size_t, int>>  trail;
    std::vector<int>                     chosen (length, 0);
    size_t                               placed  = length;
    double                               miss    = std::log (s_kMissOdds);
    auto                                 delay   = [&] (const Alignment & alignment) { return s_kWaitCycles[(alignment.read < position.delays.size() && position.delays[alignment.read] == 1) ? 1 : 0]; };
    auto                                 limit   = [&] (size_t at) { return (int) ((bytes[at] | 0x80) == s_kSyncByte ? s_kMaxSyncZeros : s_kMaxZeros); };
    auto                                 marked  = [&] (const Alignment & alignment, size_t at) { return CaptureStream::IsSync (position.reads[alignment.read][(size_t) alignment.map[at]]); };
    auto                                 fits    = [] (int phase, int zeros, int wait, bool mark) { return (phase + wait < s_kHoldCycles + s_kZeroCycles * zeros) == mark; };
    auto                                 next    = [&] (const Alignment & alignment, size_t at, uint8_t from, int zeros) -> uint8_t
    {
        int      wait  = delay (alignment);
        bool     mark  = marked (alignment, at);
        int      gap   = wait + s_kLoopTail - ((alignment.map[at] % s_kPageBytes == s_kPageBytes - 1) ? 1 : 0);
        uint8_t  to    = 0;

        for (int phase = 0; phase < s_kPollCycles; phase++)
        {
            int  moved = phase + gap - s_kByteCycles - s_kZeroCycles * zeros;

            if ((from & (1 << phase)) == 0 || !fits (phase, zeros, wait, mark))
            {
                continue;
            }

            while (moved < 0)
            {
                moved += s_kPollCycles;
            }

            to |= (uint8_t) (moved < s_kPollCycles ? (1 << moved) : 0);
        }

        return to;
    };
    auto                                 count   = [&] (size_t at, int zeros, const std::vector<uint8_t> & from) -> int
    {
        int  count = 0;

        for (size_t each = 0; each < alignments.size(); each++)
        {
            const Alignment  & alignment = alignments[each];
            bool               mark      = alignment.map[at] >= 0 && marked (alignment, at);
            bool               any       = false;

            for (int phase = 0; alignment.map[at] >= 0 && phase < s_kPollCycles && !any; phase++)
            {
                any = (from[each] & (1 << phase)) != 0 && fits (phase, zeros, delay (alignment), mark);
            }

            count += any ? 1 : 0;
        }

        return count;
    };
    auto                                 weigh   = [&] (size_t at, int zeros, const std::vector<uint8_t> & from) -> double
    {
        double  sum = 0.0;

        for (size_t each = 0; each < alignments.size(); each++)
        {
            const Alignment  & alignment = alignments[each];
            int                possible  = 0;
            int                fitting   = 0;

            for (int phase = 0; alignment.map[at] >= 0 && phase < s_kPollCycles; phase++)
            {
                bool  known = (from[each] & (1 << phase)) != 0;

                possible += known ? 1 : 0;
                fitting  += (known && fits (phase, zeros, delay (alignment), marked (alignment, at))) ? 1 : 0;
            }

            sum += possible == 0 ? 0.0 : fitting == 0 ? miss : std::log ((double) fitting / (double) possible);
        }

        return sum;
    };
    auto                                 advance = [&] (size_t at, int zeros, const std::vector<uint8_t> & from) -> std::vector<uint8_t>
    {
        std::vector<uint8_t>  to (alignments.size(), s_kAllPhases);

        for (size_t each = 0; each < alignments.size(); each++)
        {
            const Alignment  & alignment = alignments[each];
            bool               broken    = alignment.map[at] < 0 || at + 1 >= length || alignment.map[at + 1] != alignment.map[at] + 1;
            uint8_t            moved     = broken ? 0 : next (alignment, at, from[each], zeros);

            to[each] = moved == 0 ? s_kAllPhases : moved;
        }

        return to;
    };



    outZeros.assign (length, -1);
    beam.push_back ({ phases, 0.0, SIZE_MAX });

    for (size_t at = 0; at < length; at++)
    {
        std::vector<Hypothesis>         grown;
        std::set<std::vector<uint8_t>>  seen;

        for (const Hypothesis & hypothesis : beam)
        {
            for (int zeros = 0; zeros <= limit (at); zeros++)
            {
                trail.push_back ({ hypothesis.node, zeros });
                grown.push_back ({ advance (at, zeros, hypothesis.phases), hypothesis.score + weigh (at, zeros, hypothesis.phases), trail.size() - 1 });
            }
        }

        std::stable_sort (grown.begin(), grown.end(), [] (const Hypothesis & x, const Hypothesis & y) { return x.score > y.score; });

        beam.clear();

        for (Hypothesis & hypothesis : grown)
        {
            if (beam.size() < s_kBeamWidth && seen.insert (hypothesis.phases).second)
            {
                beam.push_back (std::move (hypothesis));
            }
        }
    }

    for (size_t node = beam.front().node; node != SIZE_MAX; node = trail[node].first)
    {
        chosen[--placed] = trail[node].second;
    }

    for (size_t at = 0; at < length; at++)
    {
        int  present = 0;
        int  fit     = count (at, chosen[at], phases);

        for (const Alignment & alignment : alignments)
        {
            present += alignment.map[at] >= 0 ? 1 : 0;
        }

        outZeros[at] = (present > 0 && fit * s_kFitOf >= present * s_kFitNeeded) ? chosen[at] : -1;
        phases       = advance (at, chosen[at], phases);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindNoisyStart
//
//  The first start, from the read's first byte framed as on the disk
//  (FindFramed) and kAlignBytes on, in steps of s_kStartStep, whose
//  kAlignBytes bytes have several values and repeat within
//  s_kAnchorMismatch bytes between s_kShortestNoisy and
//  s_kLongestRevolution later, with the kAlignBytes before it repeating at
//  the same length, and that are nowhere else in that length or in the
//  s_kShortestNoisy bytes after their repeat. The revolution so starts and
//  ends in bytes every pass reads alike.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::FindNoisyStart (std::span<const Byte> read, size_t & outStart, size_t & outLength)
{
    bool  found = false;



    outStart  = 0;
    outLength = 0;

    for (size_t start = FindFramed (read, read.size()) + kAlignBytes; !found && start + s_kLongestRevolution + kAlignBytes <= read.size(); start += s_kStartStep)
    {
        std::set<Byte>  values;
        size_t          length = 0;

        for (size_t at = 0; at < kAlignBytes; at++)
        {
            values.insert (read[start + at] | 0x80);
        }

        if (values.size() <= 1)
        {
            continue;
        }

        for (length = s_kShortestNoisy; length <= s_kLongestRevolution; length++)
        {
            if (CountDiffer (read, start, read, start + length, 0) == 0 &&
                CountDiffer (read, start - kAlignBytes, read, start + length - kAlignBytes, 0) == 0)
            {
                break;
            }
        }

        //  A window in a sector with the same data as one a few sectors
        //  earlier repeats that much short of a revolution, and its copy at
        //  the repeat is found again those sectors later. A revolution's
        //  window is found again no sooner than s_kShortestNoisy later.
        found     = length <= s_kLongestRevolution && IsUnique (read, start, length) && IsUnique (read, start + length, s_kShortestNoisy);
        outStart  = start;
        outLength = length;
    }

    if (!found)
    {
        outStart  = 0;
        outLength = 0;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::AnchorRead
//
//  Each whole revolution of a read aligned to the revolution in `ring`: the
//  read's windows found in `places` put each byte of the read at its place
//  in the revolution, and a window more than half a revolution from the
//  place of the one before it begins another revolution (MapAnchored). The
//  windows at a wrong place are dropped (DropLoneHits, DropMisplacedHits). A
//  track with no sync bytes is framed anew after each stretch of noise, so a
//  pass can frame the bytes at the revolution's start otherwise than the
//  first read did. With allowPart, for a track read more than kWholeReads
//  times, as one with a quiet baseline is, a read with no whole revolution
//  has its revolution that covers the most, when its windows span
//  s_kCoveredNeeded in s_kCoveredOf of the revolution. A //c's IWM marks
//  bytes at random, so its reads aren't read again, and a part of one isn't
//  taken.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::AnchorRead (std::span<const Byte> ring, const std::unordered_map<uint64_t, size_t> & places, size_t read,
                                   std::span<const Byte> bytes, bool allowPart, std::vector<Alignment> & ioAlignments)
{
    ptrdiff_t                               length  = (ptrdiff_t) (ring.size() + 1 - kAlignBytes);
    ptrdiff_t                               offset  = 0;
    std::vector<std::pair<size_t, size_t>>  found;    // every window of the read found in the revolution, as its place in the read and in the revolution
    std::vector<std::pair<size_t, size_t>>  hits;     // the windows of the revolution being aligned
    size_t                                  wholes  = 0;
    size_t                                  covered = 0;
    Alignment                               widest;
    auto                                    flush   = [&] ()
    {
        Alignment  alignment;
        size_t     low       = SIZE_MAX;
        size_t     high      = 0;

        alignment.read = read;

        DropMisplacedHits (hits);

        for (const auto & [at, place] : hits)
        {
            low  = std::min (low, place);
            high = std::max (high, place + kAlignBytes);
        }

        if (!hits.empty() && MapAnchored (ring, bytes, hits, alignment))
        {
            ioAlignments.push_back (std::move (alignment));
            wholes++;
        }
        else if (!hits.empty() && high - low > covered)
        {
            covered = high - low;
            widest  = std::move (alignment);
        }

        hits.clear();
    };



    for (size_t at = 0; at + kAlignBytes <= bytes.size(); at++)
    {
        auto  known = places.find (HashWindow (bytes, at));



        if (known == places.end() || known->second == SIZE_MAX || CountDiffer (ring, known->second, bytes, at, 0) > 0)
        {
            continue;
        }

        found.push_back ({ at, known->second });
    }

    DropLoneHits ((size_t) length, found);

    for (const auto & hit : found)
    {
        ptrdiff_t  here = (ptrdiff_t) hit.first - (ptrdiff_t) hit.second;



        if (!hits.empty() && std::abs (here - offset) > length / 2)
        {
            flush();
        }

        offset = here;
        hits.push_back (hit);
    }

    flush();

    if (allowPart && wholes == 0 && covered * s_kCoveredOf >= (size_t) length * s_kCoveredNeeded)
    {
        ioAlignments.push_back (std::move (widest));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::DropLoneHits
//
//  The windows of a read that were found in a revolution of `length` bytes,
//  less each run of windows whose offset in the read is more than
//  length / s_kLoneFarOf from the offset of the last window left in, when the
//  window after it has an offset within kAlignBytes of that window's. The
//  last window left in is compared, not the last one found: next to a run
//  that is dropped, the run after it is far from it too, and isn't lone. A
//  window that occurs once in the revolution can occur again in the read, and
//  its place there isn't the revolution's; the bytes around it can't be
//  mapped from it. After a drift, where a stretch with no flux changes its
//  length from one pass to the next, every window has the new offset, so the
//  window after the run is also far from the one before it, and the run
//  stays. Windows overlap, so a window that occurs again is followed by
//  others with the same offset, and the run is dropped whole.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::DropLoneHits (size_t length, std::vector<std::pair<size_t, size_t>> & ioHits)
{
    ptrdiff_t                               tooFar = (ptrdiff_t) (length / s_kLoneFarOf);
    std::vector<std::pair<size_t, size_t>>  remaining;
    ptrdiff_t                               latest = 0;    // the offset of the last window left in
    size_t                                  first  = 0;
    auto                                    offset = [&] (size_t at) { return (ptrdiff_t) ioHits[at].first - (ptrdiff_t) ioHits[at].second; };



    while (first < ioHits.size())
    {
        size_t  end  = first + 1;
        bool    lone = false;

        while (end < ioHits.size() && std::abs (offset (end) - offset (end - 1)) <= (ptrdiff_t) kAlignBytes)
        {
            end++;
        }

        lone = !remaining.empty() && end < ioHits.size() &&
               std::abs (offset (end)   - latest) <= (ptrdiff_t) kAlignBytes &&
               std::abs (offset (first) - latest) > tooFar;

        if (!lone)
        {
            remaining.insert (remaining.end(), ioHits.begin() + first, ioHits.begin() + end);
            latest = offset (end - 1);
        }

        first = end;
    }

    ioHits = std::move (remaining);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::DropMisplacedHits
//
//  The windows of one revolution of a read, less those that can't be where
//  they were found. They are taken as runs, each of windows with one offset,
//  and the runs left are the series with the most windows in which each run
//  can follow the one before it (CanFollow). A window that occurs once in the
//  revolution can occur elsewhere in the read, nearer than DropLoneHits
//  looks: on a track of empty sectors, a sector read with a wrong bit in the
//  first read is like no other in the revolution, and like the wrong ones in
//  the next read. With such a window left in, the read has no bytes for the
//  gap beside it, or a sector or more of bytes from another place, and all of
//  the gap is taken as a stretch that differs.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::DropMisplacedHits (std::vector<std::pair<size_t, size_t>> & ioHits)
{
    struct HitRun
    {
        size_t  first  = 0;
        size_t  end    = 0;
        size_t  most   = 0;           // the windows of the best series that ends with this run
        size_t  before = SIZE_MAX;    // and the run before it there
    };

    std::vector<HitRun>                     runs;
    std::vector<std::pair<size_t, size_t>>  remaining;
    size_t                                  best = SIZE_MAX;



    for (size_t first = 0; first < ioHits.size(); )
    {
        size_t  end = first + 1;

        while (end < ioHits.size() && ioHits[end].second > ioHits[end - 1].second && ioHits[end].first - ioHits[end - 1].first == ioHits[end].second - ioHits[end - 1].second)
        {
            end++;
        }

        runs.push_back ({ first, end, end - first, SIZE_MAX });
        first = end;
    }

    for (size_t at = 0; at < runs.size(); at++)
    {
        size_t  windows = runs[at].end - runs[at].first;

        for (size_t earlier = 0; earlier < at; earlier++)
        {
            if (runs[earlier].most + windows > runs[at].most && CanFollow (ioHits[runs[earlier].end - 1], ioHits[runs[at].first]))
            {
                runs[at].most   = runs[earlier].most + windows;
                runs[at].before = earlier;
            }
        }

        best = (best == SIZE_MAX || runs[at].most > runs[best].most) ? at : best;
    }

    for (size_t at = best; at != SIZE_MAX; at = runs[at].before)
    {
        for (size_t hit = runs[at].end; hit > runs[at].first; hit--)
        {
            remaining.push_back (ioHits[hit - 1]);
        }
    }

    std::reverse (remaining.begin(), remaining.end());

    ioHits = std::move (remaining);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CanFollow
//
//  Whether a window of a read can be the next after another in the same
//  revolution: it is after it in both, and the counts of bytes between them
//  are within kAlignBytes of each other, or neither is more than s_kGapRatio
//  times the other. A stretch with no flux is read in another count of bytes
//  on each pass, and in captured disks the counts were within an eighth of
//  each other. Between two windows with one at the wrong place, one count was
//  less than half the other.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::CanFollow (const std::pair<size_t, size_t> & before, const std::pair<size_t, size_t> & after)
{
    bool    inOrder    = after.first > before.first && after.second > before.second;
    size_t  read       = inOrder && after.first  > before.first  + kAlignBytes ? after.first  - before.first  - kAlignBytes : 0;
    size_t  revolution = inOrder && after.second > before.second + kAlignBytes ? after.second - before.second - kAlignBytes : 0;
    size_t  fewer      = std::min (read, revolution);
    size_t  more       = std::max (read, revolution);



    return inOrder && (more - fewer <= kAlignBytes || more <= fewer * s_kGapRatio);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MapAnchored
//
//  A revolution of a read aligned by its windows found in the revolution:
//  each window's bytes mapped to the read's, and each gap between them
//  mapped from both sides (MapGap). False for a part of a revolution, one
//  whose windows end more than kAlignBytes from the revolution's start or
//  end.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::MapAnchored (std::span<const Byte> ring, std::span<const Byte> bytes, const std::vector<std::pair<size_t, size_t>> & hits, Alignment & outAlignment)
{
    size_t   length = ring.size() + 1 - kAlignBytes;
    size_t   first  = SIZE_MAX;
    size_t   last   = 0;
    int    * map    = nullptr;



    outAlignment.map.assign (length, -1);
    outAlignment.stretch.assign (length, false);
    outAlignment.from   = hits.front().first - std::min (hits.front().first, hits.front().second);
    outAlignment.differ = 0;

    map = outAlignment.map.data();

    for (const auto & [at, place] : hits)
    {
        for (size_t each = 0; each < kAlignBytes && place + each < length; each++)
        {
            map[place + each] = (int) (at + each);
        }

        first = std::min (first, place);
        last  = std::max (last, std::min (place + kAlignBytes, length) - 1);
    }

    for (size_t gap = first; gap <= last; gap++)
    {
        size_t  end = gap;

        if (outAlignment.map[gap] >= 0)
        {
            continue;
        }

        while (end <= last && outAlignment.map[end] < 0)
        {
            end++;
        }

        MapGap (ring, bytes, gap, end, outAlignment);

        gap = end;
    }

    for (size_t at = 0; at < length; at++)
    {
        int   mine = outAlignment.map[at];
        bool  odd  = outAlignment.stretch[at] || (mine >= 0 && (bytes[(size_t) mine] | 0x80) != ring[at]);

        outAlignment.differ += odd ? 1 : 0;
    }

    return first < kAlignBytes && last + kAlignBytes >= length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MapGap
//
//  The revolution's bytes from `first` to `end`, which no window of the read
//  matched, between two that did. From each side, each byte the read has the
//  same is mapped. A gap with as many bytes in the read as in the
//  revolution is mapped byte for byte; one with more or fewer has its
//  middle unmapped. A middle longer than s_kSpliceBytes is compared piece by
//  piece (MarkDiffering), as good bytes can be between two places the read
//  differs, such as a sector's whole address field.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::MapGap (std::span<const Byte> ring, std::span<const Byte> bytes, size_t first, size_t end, Alignment & ioAlignment)
{
    std::vector<int>  & map   = ioAlignment.map;
    int                 low   = map[first - 1];
    int                 high  = map[end];
    bool                alike = high - low == (int) (end - first) + 1;
    size_t              from  = first;
    size_t              to    = end;
    size_t              split = 0;



    while (from < to && low + (int) (from - first) + 1 < high && (bytes[(size_t) (low + (int) (from - first) + 1)] | 0x80) == ring[from])
    {
        map[from] = low + (int) (from - first) + 1;
        from++;
    }

    while (to > from && high - (int) (end - to) - 1 > map[from - 1] && (bytes[(size_t) (high - (int) (end - to) - 1)] | 0x80) == ring[to - 1])
    {
        map[to - 1] = high - (int) (end - to) - 1;
        to--;
    }

    for (size_t at = from; alike && at < to; at++)
    {
        map[at] = low + (int) (at - first) + 1;
    }

    //  The bytes left that the read has as the same bits, framed otherwise,
    //  as a run of one value the latch frames from wherever the noise before
    //  it ends, are mapped byte for byte from the side they match, and aren't
    //  a stretch that differs. The revolution can have more bytes with those
    //  bits than the read, as CountSameBits passes over zero bits, and those
    //  past the read's last byte there aren't mapped. It can have the read's
    //  bits twice, at both ends, and they are mapped to the later end only.
    if (!alike && to > from)
    {
        int                    before = map[from - 1];
        int                    after  = to < end ? map[to] : high;
        std::span<const Byte>  mine   = ring.subspan (from, to - from);
        std::span<const Byte>  theirs = after > before + 1 ? bytes.subspan ((size_t) before + 1, (size_t) (after - before - 1)) : std::span<const Byte>();
        size_t                 tail   = std::min (theirs.size(), CountSameBits (mine, theirs, true) / 8);
        std::span<const Byte>  rest   = theirs.first (theirs.size() - tail);
        size_t                 head   = std::min (rest.size(), CountSameBits (mine.first (mine.size() - tail), rest, false) / 8);

        for (size_t each = 0; each < tail; each++)
        {
            map[to - 1 - each] = after - 1 - (int) each;
        }

        for (size_t each = 0; each < head; each++)
        {
            map[from + each] = before + 1 + (int) each;
        }

        to   -= tail;
        from += head;
    }

    //  Bytes found only once in what is left of the gap, in the revolution
    //  and in the read, split it in two, as data between two stretches of
    //  noise can be like data elsewhere on the track.
    if (!alike && to > from + 2 * kAlignBytes && TryMapInside (ring, bytes, from, to, to < end ? map[to] : high, ioAlignment, split))
    {
        if (split > from)
        {
            MapGap (ring, bytes, from, split, ioAlignment);
        }

        if (to > split + kAlignBytes)
        {
            MapGap (ring, bytes, split + kAlignBytes, to, ioAlignment);
        }

        return;
    }

    if (to - from > s_kSpliceBytes)
    {
        MarkDiffering (ring, bytes, from, to, map[from - 1], to < end ? map[to] : high, ioAlignment);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MarkDiffering
//
//  The part of a gap MapGap could not match from either side, the
//  revolution's bytes from `from` to `to`, compared bit by bit with the
//  read's bytes between `before` and `after`. The latch frames a byte from
//  the first one bit it reads, so on a track with no sync bytes a single bit
//  read otherwise has every byte after it framed otherwise, as 96 96 96 for
//  D2 D2 D2. Where the bits differ, the comparison goes on from the nearest
//  place where the next s_kSameBits bits are the same. The bytes there are
//  mapped, and those between, the ones that differ, are a stretch when they
//  are more than s_kSpliceBytes in a row. As many of them in the read as in
//  the revolution are mapped byte for byte. On captured disks, any
//  s_kSameBits from 24 to 96 left about the same bytes out of the stretches.
//  Two reads of noise can have that many bits the same by chance, but a byte
//  is weak when half the revolutions differ there, so one such run doesn't
//  matter.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::MarkDiffering (std::span<const Byte> ring, std::span<const Byte> bytes, size_t from, size_t to, int before, int after, Alignment & ioAlignment)
{
    std::vector<int>                                 & map    = ioAlignment.map;
    std::string                                        mine   = UnpackBits (ring.subspan (from, to - from));
    std::string                                        theirs = UnpackBits (after > before + 1 ? bytes.subspan ((size_t) before + 1, (size_t) (after - before - 1)) : std::span<const Byte>());
    std::vector<int>                                   place (mine.size(), -1);   // the read's bit each of the revolution's is the same as
    std::vector<std::pair<std::string_view, size_t>>   windows;                   // each s_kSameBits bits of the read, and where they start
    size_t                                             i      = 0;
    size_t                                             j      = 0;
    size_t                                             count  = to - from;
    int                                                last   = before;



    for (size_t at = 0; at + s_kSameBits <= theirs.size(); at++)
    {
        windows.push_back ({ std::string_view (theirs).substr (at, s_kSameBits), at });
    }

    std::sort (windows.begin(), windows.end());

    while (i < mine.size() && j < theirs.size())
    {
        if (mine[i] == theirs[j])
        {
            place[i++] = (int) j++;
            continue;
        }

        if (!FindSameBits (mine, windows, i, j))
        {
            break;
        }
    }

    std::fill (map.begin() + (ptrdiff_t) from, map.begin() + (ptrdiff_t) to, -1);

    for (size_t first = 0; first < count; )
    {
        size_t  end  = first;
        bool    same = false;

        while (end < count && std::find (place.begin() + (ptrdiff_t) (end * 8), place.begin() + (ptrdiff_t) (end * 8 + 8), -1) != place.begin() + (ptrdiff_t) (end * 8 + 8))
        {
            end++;
        }

        same = end == first;

        if (same)
        {
            int  read = before + 1 + place[first * 8] / 8;

            map[from + first] = read > last ? read : -1;
            last              = std::max (last, read);
            end               = first + 1;
        }
        else if (end - first > s_kSpliceBytes)
        {
            std::fill (ioAlignment.stretch.begin() + (ptrdiff_t) (from + first), ioAlignment.stretch.begin() + (ptrdiff_t) (from + end), true);
        }

        first = end;
    }

    for (size_t first = from; first < to; first++)
    {
        size_t  end = first;

        while (end < to && map[end] < 0)
        {
            end++;
        }

        for (size_t at = first; map[end] - map[first - 1] == (int) (end - first) + 1 && at < end; at++)
        {
            map[at] = map[at - 1] + 1;
        }

        first = end;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindSameBits
//
//  The nearest place after ioMine and ioTheirs, counting the bits passed over
//  in both, where the next s_kSameBits bits of `mine` are one of the read's
//  windows. False when there isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::FindSameBits (std::string_view mine, const std::vector<std::pair<std::string_view, size_t>> & windows, size_t & ioMine, size_t & ioTheirs)
{
    size_t  best   = SIZE_MAX;
    size_t  mineAt = 0;
    size_t  readAt = 0;



    for (size_t skip = 0; skip < best && ioMine + skip + s_kSameBits <= mine.size(); skip++)
    {
        std::string_view  window = mine.substr (ioMine + skip, s_kSameBits);
        auto              found  = std::lower_bound (windows.begin(), windows.end(), std::pair<std::string_view, size_t> (window, ioTheirs));

        if (found != windows.end() && found->first == window && skip + found->second - ioTheirs < best)
        {
            best   = skip + found->second - ioTheirs;
            mineAt = ioMine + skip;
            readAt = found->second;
        }
    }

    if (best != SIZE_MAX)
    {
        ioMine   = mineAt;
        ioTheirs = readAt;
    }

    return best != SIZE_MAX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::UnpackBits
//
//  Each byte's eight bits as '0' and '1', marks ignored.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkCapture::UnpackBits (std::span<const Byte> bytes)
{
    std::string  bits;



    for (Byte value : bytes)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            bits.push_back ((((value | 0x80) >> bit) & 1) != 0 ? '1' : '0');
        }
    }

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::TryMapInside
//
//  The first window of kAlignBytes, s_kInsideStep apart, in the revolution's
//  bytes from `from` to `to` that has two values or more and is once within
//  s_kInsideDrift bytes of itself there, and once in the read's bytes
//  between the one mapped before `from` and `after`, within s_kInsideDrift
//  bytes of its place counted from the nearer end: mapped, with outSplit its
//  place. A track can have the same data more than once, and noise is read
//  in a different count of bytes on each pass.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::TryMapInside (std::span<const Byte> ring, std::span<const Byte> bytes, size_t from, size_t to, int after, Alignment & ioAlignment, size_t & outSplit)
{
    int     before = ioAlignment.map[from - 1];
    bool    found  = false;



    outSplit = 0;

    for (size_t at = from; !found && at + kAlignBytes <= to; at += s_kInsideStep)
    {
        std::set<Byte>  values;
        size_t          mine     = 0;
        size_t          theirs   = 0;
        size_t          place    = 0;
        int             estimate = (at - from < to - at) ? before + 1 + (int) (at - from) : after - (int) (to - at);
        size_t          low      = std::max (from, at > s_kInsideDrift ? at - s_kInsideDrift : 0);
        size_t          high     = std::min (to, at + s_kInsideDrift + kAlignBytes);

        for (size_t each = 0; each < kAlignBytes; each++)
        {
            values.insert (ring[at + each]);
        }

        for (size_t other = low; values.size() > 1 && mine <= 1 && other + kAlignBytes <= high; other++)
        {
            mine += CountDiffer (ring, at, ring, other, 0) == 0 ? 1 : 0;
        }

        for (int other = std::max (before + 1, estimate - (int) s_kInsideDrift); values.size() > 1 && mine == 1 && theirs <= 1 && other + (int) kAlignBytes <= std::min (after, estimate + (int) (s_kInsideDrift + kAlignBytes)); other++)
        {
            bool  same = CountDiffer (ring, at, bytes, (size_t) other, 0) == 0;

            theirs += same ? 1 : 0;
            place   = same ? (size_t) other : place;
        }

        found = mine == 1 && theirs == 1;

        for (size_t each = 0; found && each < kAlignBytes; each++)
        {
            ioAlignment.map[at + each] = (int) (place + each);
        }

        outSplit = found ? at : 0;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountSameBits
//
//  The bits of `a`, eight to a byte, marks ignored, that `b` has the same
//  from their starts, or from their ends with fromEnd. A zero bit either one
//  has and the other doesn't is passed over when the s_kSkipLook bits after
//  it are the same, as a latch that frames a byte otherwise passes over the
//  zero bits before it.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::CountSameBits (std::span<const Byte> a, std::span<const Byte> b, bool fromEnd)
{
    size_t  aBits = a.size() * 8;
    size_t  bBits = b.size() * 8;
    size_t  i     = 0;
    size_t  j     = 0;
    auto    get   = [fromEnd] (std::span<const Byte> bytes, size_t bit) -> int
    {
        size_t  at = fromEnd ? bytes.size() * 8 - 1 - bit : bit;

        return ((bytes[at / 8] | 0x80) >> (7 - at % 8)) & 1;
    };
    auto    same  = [&] (size_t aAt, size_t bAt) -> bool
    {
        bool  alike = aAt + s_kSkipLook <= aBits && bAt + s_kSkipLook <= bBits;

        for (size_t each = 0; alike && each < s_kSkipLook; each++)
        {
            alike = get (a, aAt + each) == get (b, bAt + each);
        }

        return alike;
    };



    while (i < aBits && j < bBits)
    {
        int  aBit = get (a, i);
        int  bBit = get (b, j);

        if (aBit == bBit)
        {
            i++;
            j++;
        }
        else if (aBit == 0 && same (i + 1, j))
        {
            i++;
        }
        else if (bBit == 0 && same (i, j + 1))
        {
            j++;
        }
        else
        {
            break;
        }
    }

    return i;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::HashWindow
//
//  FNV-1a of the kAlignBytes bytes at `at`, marks ignored.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CassoLinkCapture::HashWindow (std::span<const Byte> bytes, size_t at)
{
    const Byte  * window = bytes.data() + at;
    uint64_t      hash   = s_kFnvBasis;



    for (size_t each = 0; each < kAlignBytes; each++)
    {
        hash = (hash ^ (Byte) (window[each] | 0x80)) * s_kFnvPrime;
    }

    return hash;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FitNoise
//
//  Each weak stretch of a track aligned as noisy made as long in bits as the
//  passes read it: the median of the bytes each alignment has between the
//  bytes on either side, at the bits a byte of noise takes. A byte of noise
//  is a one bit, seven bits at random, and the zero bits before the next one
//  bit, so with p the share of ones among the seven, it takes 8 + (1 - p) / p
//  bits on average. A byte the loop stored twice, as a byte followed by
//  more zero bits than a loop's length is, is counted once. The bits past a
//  weak byte's eight are its weakZeros.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::FitNoise (const Position & position, const std::vector<Alignment> & alignments, Stream & ioStream)
{
    size_t  length = ioStream.bytes.size();
    size_t  end    = 0;



    ioStream.weakZeros.assign (length, 0);

    for (size_t first = 1; first < length; first = std::max (end, first + 1))
    {
        std::vector<double>  counts;
        double               ones   = 0.0;
        double               bits   = 0.0;
        double               share  = 0.0;
        double               median = 0.0;
        size_t               count  = 0;
        size_t               extra  = 0;

        end = first;

        if (!ioStream.weak[first] || ioStream.weak[first - 1])
        {
            continue;
        }

        while (end < length && ioStream.weak[end])
        {
            end++;
        }

        for (const Alignment & alignment : alignments)
        {
            const std::vector<Byte>  & bytes = position.reads[alignment.read];
            int                        low   = alignment.map[first - 1];
            int                        high  = end < length ? alignment.map[end] : -1;

            if (low < 0 || high <= low)
            {
                continue;
            }

            counts.push_back (0.0);

            for (int at = low + 1; at < high; at++)
            {
                bool  again = at > low + 1 && CaptureStream::IsSync (bytes[(size_t) at - 1]) && (bytes[(size_t) at] | 0x80) == (bytes[(size_t) at - 1] | 0x80);

                if (again)
                {
                    continue;
                }

                counts.back() += 1.0;

                for (int bit = 0; bit < s_kNoiseBits; bit++)
                {
                    ones += (bytes[(size_t) at] >> bit) & 1;
                }

                bits += s_kNoiseBits;
            }
        }

        if (counts.empty() || ones == 0.0)
        {
            continue;
        }

        std::sort (counts.begin(), counts.end());

        median = counts[counts.size() / 2];
        share  = ones / bits;
        count = end - first;
        extra = (size_t) std::max (0.0, std::round (median * (8.0 + (1.0 - share) / share)) - 8.0 * (double) count);

        for (size_t at = 0; at < count; at++)
        {
            ioStream.weakZeros[first + at] = (uint8_t) std::min<size_t> (UINT8_MAX, extra / count + (at < extra % count ? 1 : 0));
        }
    }
}
