#include "Pch.h"

#include "CassoLink/Session/CassoLinkCapture.h"
#include "CassoLink/Session/CaptureStream.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MakeStream
//
//  The position's stream (BuildStream), made once for each set of reads:
//  whether to read a track again, the next track's marker and the WOZ all
//  come from the stream of the same reads. A plain track's is its first
//  read's revolution (MakePlainStream), unless `raw`, which makes every
//  stream from the reads as they are; a stream that isn't a plain track's
//  is the raw one.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::MakeStream (const Position & position, Stream & outStream, bool & outUnstable, bool tolerant, bool raw)
{
    uint64_t    key  = HashReads (position, tolerant, raw);
    MadeStream  made;
    bool        have = false;



    {
        std::lock_guard<std::mutex>  lock (s_madeLock);
        auto                         found = s_made.find (key);

        if (found != s_made.end())
        {
            made = found->second;
            have = true;
        }
    }

    if (!have)
    {
        if (raw)
        {
            made.made = BuildStream (position, made.stream, made.unstable, tolerant);
        }
        else if (IsPlainTrack (position))
        {
            made.made = MakePlainStream (position, made.stream);
        }
        else
        {
            made.made = MakeStream (position, made.stream, made.unstable, tolerant, true);
        }

        std::lock_guard<std::mutex>  lock (s_madeLock);

        if (s_made.size() >= s_kMadeStreams)
        {
            s_made.clear();
        }

        s_made[key] = made;
    }

    outStream   = std::move (made.stream);
    outUnstable = made.unstable;

    return made.made;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::HashReads
//
//  A 64-bit FNV-1a hash of a position's number, its reads and their delays,
//  and the tolerant and raw flags: what a stream is made from.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CassoLinkCapture::HashReads (const Position & position, bool tolerant, bool raw)
{
    uint64_t  hash = s_kFnvBasis;



    auto  mix = [&hash] (uint64_t value)
    {
        hash = (hash ^ value) * s_kFnvPrime;
    };

    mix ((uint64_t) position.position);
    mix (tolerant ? 1 : 0);
    mix (raw ? 1 : 0);
    mix (position.reads.size());

    for (const std::vector<Byte> & read : position.reads)
    {
        mix (read.size());

        for (Byte value : read)
        {
            mix (value);
        }
    }

    for (Byte delay : position.delays)
    {
        mix (delay);
    }

    return hash;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::BuildStream
//
//  The stream from the first read (BuildFrom). When that stream is unstable,
//  or the first read doesn't repeat, a bad read can be the cause: a read
//  that skipped bytes aligns with no other. The stream is then made from the
//  whole read most others align to and those reads (ChooseReference), when
//  that stream is stable. Its start is the first read's byte the revolution
//  starts at, when the first read aligns to it; otherwise the track isn't
//  placed relative to the one before (PlaceTracks).
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::BuildStream (const Position & position, Stream & outStream, bool & outUnstable, bool tolerant)
{
    Position                chosen;
    Position                first;
    Stream                  other;
    std::vector<Alignment>  alignments;
    bool                    otherUnstable = false;
    bool                    firstUnstable = false;
    bool                    made          = BuildFrom (position, outStream, outUnstable, tolerant);



    if ((!made || outUnstable) && ChooseReference (position, chosen) && BuildFrom (chosen, other, otherUnstable, tolerant) && !otherUnstable)
    {
        if (chosen.reads[0] != position.reads[0])
        {
            first.position = position.position;
            first.reads.push_back (position.reads[0]);
            first.delays.push_back (position.delays.empty() ? 0 : position.delays[0]);

            AlignAll (first, other.bytes, alignments, firstUnstable);

            other.placed = !alignments.empty();
            other.start  = other.placed ? alignments[0].from : 0;
        }

        outStream   = std::move (other);
        outUnstable = false;
        made        = true;
    }

    return made;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::BuildFrom
//
//  The first read's revolution; each byte weak where a later read of the
//  same length differs, and a sync byte where every revolution of every
//  read marks it; and the bits. False when the first read doesn't repeat.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::BuildFrom (const Position & position, Stream & outStream, bool & outUnstable, bool tolerant)
{
    Marks  marks;



    if (!CollectMarks (position, outStream, marks, outUnstable, tolerant))
    {
        return false;
    }

    //  A stream that decodes fewer sectors than its first read's revolution
    //  is reported unstable.
    outUnstable     = outUnstable || HasLostSectors (position, outStream.bytes);
    outStream.quiet = IsQuiet (outStream.bytes, outStream.weak, marks);

    CountZeros (outStream.bytes, outStream.weak, marks, outStream.timed, position.reads.size() > kWholeReads, outStream.zeros, outStream.unsure, outStream.unsureData);
    ToBits (outStream, outStream.bits, outStream.starts);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ChooseReference
//
//  The reads to make an unstable position's stream from: the whole read
//  that the most whole reads align to when it starts the reads
//  (CollectAligned), the lowest such read on a tie, then the whole reads that
//  align to it and every read at kZeroBitDelay, in order. False when no read
//  has more than half the whole reads aligned to it, counting itself, or
//  when the first read does and they all align.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::ChooseReference (const Position & position, Position & outChosen)
{
    size_t            whole     = 0;
    size_t            reference = SIZE_MAX;
    std::set<size_t>  best;
    bool              chosen    = false;



    for (size_t read = 0; read < position.reads.size(); read++)
    {
        Position             trial;
        std::vector<size_t>  order;
        std::set<size_t>     aligned;

        if (!IsWholeRead (position, read))
        {
            continue;
        }

        whole++;

        trial.position = position.position;
        order.push_back (read);

        for (size_t each = 0; each < position.reads.size(); each++)
        {
            if (each != read)
            {
                order.push_back (each);
            }
        }

        for (size_t each : order)
        {
            trial.reads.push_back (position.reads[each]);
            trial.delays.push_back (each < position.delays.size() ? position.delays[each] : 0);
        }

        CollectAligned (trial, aligned);

        if (aligned.size() > best.size())
        {
            best.clear();

            for (size_t each : aligned)
            {
                best.insert (order[each]);
            }

            reference = read;
        }
    }

    chosen = reference != SIZE_MAX && best.size() * 2 > whole && !(reference == 0 && best.size() == whole);

    if (chosen)
    {
        outChosen          = Position();
        outChosen.position = position.position;

        for (size_t each = 0; each <= position.reads.size(); each++)
        {
            //  The reference first, then the rest in order.
            size_t  read = (each == 0) ? reference : each - 1;

            if ((each > 0 && read == reference) || (IsWholeRead (position, read) && !best.contains (read)))
            {
                continue;
            }

            outChosen.reads.push_back (position.reads[read]);
            outChosen.delays.push_back (read < position.delays.size() ? position.delays[read] : 0);
        }
    }

    return chosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CollectAligned
//
//  The whole reads that align to the first read's revolution, as the stream
//  aligns them (AlignStream) or, when fewer align so, as a track with a
//  stretch the drive reads as noise aligns them (AlignNoisy), whichever
//  aligns more.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::CollectAligned (const Position & position, std::set<size_t> & outAligned)
{
    Stream                  stream;
    std::vector<Alignment>  alignments;
    std::set<size_t>        noisy;
    bool                    unstable = false;



    outAligned.clear();

    if (AlignStream (position, stream, alignments, unstable))
    {
        for (const Alignment & alignment : alignments)
        {
            if (IsWholeRead (position, alignment.read))
            {
                outAligned.insert (alignment.read);
            }
        }
    }

    if (unstable || outAligned.empty())
    {
        if (AlignNoisy (position, stream, alignments, unstable))
        {
            for (const Alignment & alignment : alignments)
            {
                if (IsWholeRead (position, alignment.read))
                {
                    noisy.insert (alignment.read);
                }
            }
        }

        if (noisy.size() > outAligned.size())
        {
            outAligned = std::move (noisy);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsWholeRead
//
//  Whether a read is one of a track's whole reads, not one at kZeroBitDelay
//  for counting zero bits.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsWholeRead (const Position & position, size_t read)
{
    return !(read < position.delays.size() && position.delays[read] == kZeroBitDelay);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::HasLostSectors
//
//  Whether a whole track's stream decodes fewer sectors (CountSectors) than
//  one revolution of the track's first read (FindReference). False for a
//  position between tracks and for a first read that doesn't repeat.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::HasLostSectors (const Position & position, std::span<const Byte> stream)
{
    size_t  start     = 0;
    size_t  length    = 0;
    bool    thirteen  = false;
    int     addressed = 0;
    int     first     = 0;
    int     track     = position.position / 4;



    if (position.position % 4 != 0 || position.reads.empty() || !FindReference (position.reads[0], start, length))
    {
        return false;
    }

    first = CountSectors (std::span<const Byte> (position.reads[0]).subspan (start, length), track, thirteen, addressed);

    return CountSectors (stream, track, thirteen, addressed) < first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MakePlainStream
//
//  A plain track's stream (IsPlainTrack): its first read's revolution, from
//  the start BuildStream's has, and the zero bits CheckPlainReads settles
//  after each sync byte that ends a gap and none after any other byte. A
//  byte of a gap's junk is weak where the stream of the first kWholeReads
//  reads as they are (BuildStream) marks it weak; no other byte is. Those marks are
//  taken only from a stream that isn't unstable, with the same start and a
//  length within s_kPlainRawShift bytes of the track's. A gap's marks are
//  taken from the place in that stream that has the gap's junk, up to
//  s_kPlainRawShift bytes from the gap's place (FindRawShift); a gap whose
//  junk is at no such place has no weak bytes. It is quiet, so no more
//  reads are made to count its zero bits.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::MakePlainStream (const Position & position, Stream & outStream)
{
    PlainTurn  turn;
    Position   first;
    Stream     raw;
    uint8_t    syncZeros = 0;
    bool       unstable  = false;
    bool       hasRaw    = false;
    bool       made      = false;



    outStream          = Stream();
    outStream.position = position.position;
    outStream.quiet    = true;

    made = CheckPlainReads (position, syncZeros) && ReadPlainTurn (position.reads[0], position.position / 4, turn);

    if (made)
    {
        CutToWholeReads (position, first);

        hasRaw = MakeStream (first, raw, unstable, true, true) && !unstable && raw.start == turn.start && IsRawNearLength (raw.bytes.size(), turn.revolution.size());
    }

    outStream.start = turn.start;
    outStream.bytes = turn.revolution;
    outStream.weak.assign (outStream.bytes.size(), false);
    outStream.zeros.assign (outStream.bytes.size(), 0);

    for (size_t at = 0; at < outStream.zeros.size() && at < turn.syncs.size(); at++)
    {
        outStream.zeros[at] = turn.syncs[at] ? syncZeros : (uint8_t) 0;
    }

    for (size_t gap = 0; hasRaw && gap < turn.junk.size(); gap++)
    {
        size_t  length = outStream.bytes.size();
        int     shift  = 0;

        if (!FindRawShift (raw, outStream.bytes, turn.junk[gap], turn.junkAt[gap], shift))
        {
            continue;
        }

        for (size_t each = 0; each < turn.junk[gap].size(); each++)
        {
            size_t  at = (turn.junkAt[gap] + each) % length;

            outStream.weak[at] = raw.weak[(size_t) ((ptrdiff_t) at + shift)];
        }
    }

    ToBits (outStream, outStream.bits, outStream.starts);

    return made;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsRawNearLength
//
//  Whether the raw stream's revolution is at most s_kPlainRawShift bytes
//  longer or shorter than the plain track's. Where the raw stream frames the
//  revolution with a byte more or fewer, the bytes after that place are that
//  much later or earlier than the plain track's.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsRawNearLength (size_t rawLength, size_t plainLength)
{
    size_t  difference = rawLength > plainLength ? rawLength - plainLength : plainLength - rawLength;



    return difference <= s_kPlainRawShift;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindRawShift
//
//  Whether the raw stream has a gap's junk, `junk` at `junkAt` in the plain
//  track's revolution `plain`, up to s_kPlainRawShift bytes from that place,
//  and that shift: 0 first, then 1, then -1. A shift that puts a byte
//  outside the raw stream doesn't match.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::FindRawShift (const Stream & raw, const std::vector<Byte> & plain, const std::vector<Byte> & junk, size_t junkAt, int & outShift)
{
    static constexpr int  kShifts[] = { 0, 1, -1 };
    size_t                length    = plain.size();
    bool                  found     = false;



    for (size_t which = 0; !found && which < std::size (kShifts); which++)
    {
        bool  same = true;

        for (size_t each = 0; same && each < junk.size(); each++)
        {
            size_t     in = (junkAt + each) % length;
            ptrdiff_t  at = (ptrdiff_t) in + kShifts[which];

            same = at >= 0 && (size_t) at < raw.bytes.size() && (raw.bytes[(size_t) at] | 0x80) == (plain[in] | 0x80);
        }

        if (same)
        {
            found    = true;
            outShift = kShifts[which];
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CollectMarks
//
//  The first read's revolution, from a stable start (FindReference), made the
//  consensus of every revolution of every read aligned to it (AlignAll,
//  MakeConsensus), and every revolution aligned to that. A byte is weak
//  where at least half of the alignments, from at least two reads, put it
//  in a stretch that differs, longer than the few bytes a write splice
//  frames differently on each pass. Both revolutions of one read off speed
//  don't make a stretch weak. Each
//  byte's marks come from the alignments that read it the same. A track
//  whose reads don't align so, or don't repeat, is aligned as one with a
//  stretch the drive reads as noise (AlignNoisy) when every read aligns
//  that way. A read with no revolution that aligns makes the stream
//  unstable. With tolerant, and for a track read more than kWholeReads
//  times, as one with a quiet baseline is, a track aligned as noisy is one
//  even when a read doesn't align, if most do: a track with no sync bytes
//  is framed anew after each stretch of noise, so a pass can frame the
//  bytes at the revolution's start otherwise than the first read did, and
//  such a track is read again. False when the first read doesn't repeat.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::CollectMarks (const Position & position, Stream & outStream, Marks & outMarks, bool & outUnstable, bool tolerant)
{
    size_t                  length        = 0;
    std::vector<Alignment>  alignments;
    std::vector<int>        differs;
    std::vector<int>        differing;
    std::vector<size_t>     counted;
    bool                    hasStream     = AlignStream (position, outStream, alignments, outUnstable);
    bool                    noisy         = false;
    Stream                  noisyStream;
    std::vector<Alignment>  noisyAlignments;
    bool                    noisyUnstable = false;
    std::set<size_t>        aligned;
    int                     weakReads     = s_kWeakReads;
    size_t                  ordinary      = 0;



    if (!hasStream || outUnstable)
    {
        noisy = AlignNoisy (position, noisyStream, noisyAlignments, noisyUnstable);

        for (const Alignment & alignment : noisyAlignments)
        {
            aligned.insert (alignment.read);
        }

        //  Reads at kZeroBitDelay are for counting zero bits, so only the
        //  whole reads count toward a track read more than kWholeReads times.
        size_t  whole = (size_t) std::count_if (position.reads.begin(), position.reads.end(), [&position, first = position.reads.data()] (const std::vector<Byte> & read)
            { size_t index = (size_t) (&read - first); return !(index < position.delays.size() && position.delays[index] == kZeroBitDelay); });
        size_t  wholeAligned = (size_t) std::count_if (aligned.begin(), aligned.end(), [&position] (size_t read)
            { return !(read < position.delays.size() && position.delays[read] == kZeroBitDelay); });

        tolerant = tolerant || whole > kWholeReads;
        noisy    = noisy && (!noisyUnstable || (tolerant && wholeAligned * 2 > whole));

        //  A noisy stream with fewer sectors than the first read's revolution
        //  started at a repeat short of a revolution, so the aligned stream
        //  is used instead.
        noisy    = noisy && !(hasStream && HasLostSectors (position, noisyStream.bytes));
    }

    if (noisy)
    {
        outStream       = std::move (noisyStream);
        outStream.noisy = true;
        alignments      = std::move (noisyAlignments);
        outUnstable     = false;
        hasStream       = true;
    }

    if (!hasStream)
    {
        return false;
    }

    length = outStream.bytes.size();
    outStream.weak.assign (length, false);
    differs.assign (length, 0);
    differing.assign (length, 0);
    counted.assign (length, SIZE_MAX);

    for (int delay = 0; delay < 3; delay++)
    {
        outMarks.set[delay].assign (length, 0);
        outMarks.read[delay].assign (length, 0);
    }

    for (const Alignment & alignment : alignments)
    {
        const std::vector<Byte>  & bytes    = position.reads[alignment.read];
        Byte                       code     = alignment.read < position.delays.size() ? position.delays[alignment.read] : 0;
        int                        delay    = (code == 1) ? 1 : (code == kZeroBitDelay ? 2 : 0);
        bool                       zeroBits = code == kZeroBitDelay;

        //  A read at kZeroBitDelay samples a protected stretch with other
        //  timing than the whole reads, and there are more of them, so weak
        //  bytes are found from the whole reads only.
        ordinary += zeroBits ? 0 : 1;

        for (size_t at = 0; at < length; at++)
        {
            int  mine = alignment.map[at];

            differs[at] += (alignment.stretch[at] && !zeroBits) ? 1 : 0;

            if (alignment.stretch[at] && !zeroBits && counted[at] != alignment.read)
            {
                differing[at]++;
                counted[at] = alignment.read;
            }

            if (mine >= 0 && (bytes[(size_t) mine] | 0x80) == (outStream.bytes[at] | 0x80))
            {
                outMarks.set[delay][at]  += CaptureStream::IsSync (bytes[(size_t) mine]) ? 1 : 0;
                outMarks.read[delay][at] += 1;
            }
        }
    }

    if (!noisy)
    {
        CollectParts (position, outStream.bytes, alignments, outMarks);
    }

    //  The first read's revolution never differs from itself, so with two
    //  reads aligned, one that differs is enough.
    weakReads = (noisy && aligned.size() == 2) ? 1 : weakReads;

    for (size_t at = 0; at < length; at++)
    {
        outStream.weak[at] = differing[at] >= weakReads && (size_t) differs[at] * 2 >= ordinary;
    }

    MarkProtectedEndings (outStream.bytes, differing, outStream.weak);

    //  A //c's IWM reads a write splice otherwise on each pass, so a stretch
    //  each pass reads otherwise is random only with a quiet baseline, and
    //  only that baseline lets the moments a byte was caught be followed;
    //  both take a track read more than kWholeReads times.
    if (noisy)
    {
        FitNoise (position, alignments, outStream);
    }

    if (position.reads.size() > kWholeReads && IsQuiet (outStream.bytes, outStream.weak, outMarks))
    {
        if (!noisy)
        {
            MarkRandom (position, outStream.bytes, alignments, outStream.weak);
        }

        TimeZeros (position, outStream.bytes, alignments, outStream.timed);
    }

    if (!noisy)
    {
        KeepSteadyBytes (position, alignments, outStream.bytes, outStream.weak);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::KeepSteadyBytes
//
//  A lone weak byte that the reads give as one value far more often than any
//  other is written as that value. Apventure to Atlantis checks for E2 after
//  an address field on track 0, and a drive reads E2 there on about half its
//  passes and a different E_ byte on the rest. Written as weak, the byte is
//  never E2 and the disk doesn't boot. A stretch of weak bytes is left weak,
//  since a protection there checks that the bytes change. So is a byte after
//  the first of a protected ending (FindProtectedEndings), where Ultima IV
//  has its weak bits. Reads at kZeroBitDelay are counted with the whole
//  reads: three whole reads are too few to find the most common value, and
//  a lone byte is read the same way at either delay.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::KeepSteadyBytes (const Position & position, const std::vector<Alignment> & alignments, std::vector<Byte> & ioBytes, std::vector<bool> & ioWeak)
{
    size_t             n          = ioBytes.size();
    std::vector<bool>  protection = FindProtectedEndings (ioBytes);



    for (size_t at = 0; n > 2 && at < n; at++)
    {
        int   counts[256] = {};
        int   top         = 0;
        int   second      = 0;
        Byte  value       = 0;

        if (!ioWeak[at] || protection[at] || ioWeak[(at + n - 1) % n] || ioWeak[(at + 1) % n])
        {
            continue;
        }

        for (const Alignment & alignment : alignments)
        {
            int  mine = alignment.map[at];

            if (mine >= 0)
            {
                counts[position.reads[alignment.read][(size_t) mine] | 0x80]++;
            }
        }

        for (int each = 0x80; each < 256; each++)
        {
            if (counts[each] > top)
            {
                second = top;
                top    = counts[each];
                value  = (Byte) each;
            }
            else if (counts[each] > second)
            {
                second = counts[each];
            }
        }

        if (top >= s_kSteadyReads && top >= second * s_kSteadyShare)
        {
            ioBytes[at] = value;
            ioWeak[at]  = false;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::MarkProtectedEndings
//
//  After an address field whose ending isn't DE AA, the bytes up to the next
//  sync byte are the protection's, as Ultima IV's weak bits after its track
//  0 checksum are. A drive whose head reads them more steadily than another
//  differs on fewer than half its reads there, and on a track read three
//  times a byte can differ on one: a byte after the ending's first that any
//  read differs on is weak. When the ending has one, a byte that is the same
//  on every read is weak too if it has more zero bits in a row than a drive
//  reads as zeros (HasUnreadableZeros). A floppy with a written copy of
//  Ultima IV reads as 80 there on every whole read, and ToBits writes 80 as
//  88, so the protection got 88 on every pass and the capture didn't boot.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::MarkProtectedEndings (const std::vector<Byte> & bytes, const std::vector<int> & differing, std::vector<bool> & ioWeak)
{
    size_t             n       = bytes.size();
    std::vector<bool>  endings = FindProtectedEndings (bytes);



    for (size_t first = 0; first < n; first++)
    {
        size_t  count  = 0;
        bool    isWeak = false;

        if (!endings[first] || endings[(first + n - 1) % n])
        {
            continue;
        }

        while (count < n && endings[(first + count) % n])
        {
            isWeak = isWeak || differing[(first + count) % n] > 0;
            count++;
        }

        for (size_t each = 0; isWeak && each < count; each++)
        {
            size_t  at = (first + each) % n;

            ioWeak[at] = ioWeak[at] || differing[at] > 0 || HasUnreadableZeros (bytes[at]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::HasUnreadableZeros
//
//  Whether a byte has more than s_kReadableZeros zero bits in a row, which a
//  drive reads as random bits.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::HasUnreadableZeros (Byte value)
{
    size_t  zeros = 0;
    size_t  most  = 0;



    for (int bit = 0; bit < 8; bit++)
    {
        zeros = (((value | 0x80) >> bit) & 1) != 0 ? 0 : zeros + 1;
        most  = std::max (most, zeros);
    }

    return most > s_kReadableZeros;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindProtectedEndings
//
//  For each byte, whether it is one of a protection's after an address
//  field: after a field whose ending isn't DE AA, the bytes from the
//  ending's second up to the next sync byte.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<bool> CassoLinkCapture::FindProtectedEndings (const std::vector<Byte> & bytes)
{
    size_t             n       = bytes.size();
    size_t             field   = 3 + s_kAddressNibbles;
    std::vector<bool>  endings (n, false);



    for (size_t at = 0; n > field + s_kSpliceBytes && at < n; at++)
    {
        size_t  ending      = at + field;
        bool    isProtected = IsAddressPrologAt (bytes, at)
                              && ((bytes[ending % n] | 0x80) != s_kEpilog0 || (bytes[(ending + 1) % n] | 0x80) != s_kEpilog1);

        for (size_t k = 1; isProtected && k < s_kSpliceBytes && (bytes[(ending + k) % n] | 0x80) != s_kSyncByte; k++)
        {
            endings[(ending + k) % n] = true;
        }
    }

    return endings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindDiffering
//
//  The stretches most reads differ on, each as the bytes before and after
//  it: the bytes the alignments mark as differing, read with more or fewer,
//  or missing, within s_kConsensusGap of each other.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::FindDiffering (const Position & position, const std::vector<Byte> & revolution, const std::vector<Alignment> & alignments, std::vector<std::pair<size_t, size_t>> & outStretches)
{
    size_t               length = revolution.size();
    std::vector<size_t>  marked (length, 0);
    std::vector<size_t>  seen   (length, SIZE_MAX);
    std::set<size_t>     readers;
    std::vector<size_t>  region;



    outStretches.clear();

    for (const Alignment & alignment : alignments)
    {
        const std::vector<Byte>  & bytes = position.reads[alignment.read];

        for (size_t at = 0; at < length; at++)
        {
            int   mine = alignment.map[at];
            bool  odd  = mine < 0 || (bytes[(size_t) mine] | 0x80) != (revolution[at] | 0x80);

            odd = odd || (at > 0 && mine >= 0 && alignment.map[at - 1] >= 0 && mine - alignment.map[at - 1] > 1);

            if (odd && seen[at] != alignment.read)
            {
                marked[at]++;
                seen[at] = alignment.read;
            }
        }

        readers.insert (alignment.read);
    }

    for (size_t at = 1; at + 1 < length; at++)
    {
        if (marked[at] * 2 > readers.size())
        {
            region.push_back (at);
        }
    }

    for (size_t first = 0; first < region.size(); )
    {
        size_t  last = first;

        while (last + 1 < region.size() && region[last + 1] - region[last] <= s_kConsensusGap)
        {
            last++;
        }

        outStretches.push_back ({ region[first] - 1, region[last] + 1 });
        first = last + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::TryGetVersion
//
//  An alignment's version of a stretch: the read's bytes between those of
//  the stretch's neighbors, when the alignment reads both neighbors the
//  same.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::TryGetVersion (const Position & position, const std::vector<Byte> & revolution, const Alignment & alignment, size_t before, size_t after, std::vector<Byte> & outBytes)
{
    const std::vector<Byte>  & bytes = position.reads[alignment.read];
    int                        lo    = alignment.map[before];
    int                        hi    = alignment.map[after];



    outBytes.clear();

    if (lo < 0 || hi <= lo || (bytes[(size_t) lo] | 0x80) != (revolution[before] | 0x80) || (bytes[(size_t) hi] | 0x80) != (revolution[after] | 0x80))
    {
        return false;
    }

    for (int at = lo + 1; at < hi; at++)
    {
        outBytes.push_back (bytes[(size_t) at] | 0x80);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindReference
//
//  A revolution of a read that starts and ends in stretches every pass reads
//  nearly the same. The length is the one at which the read differs from
//  itself least (FindLength), then from the first start, in steps of
//  s_kStartStep, whose kAlignBytes bytes have several values, once in the
//  revolution (IsUnique), the start repeats within s_kAnchorMismatch bytes
//  within s_kWindowDrift of that length, the drift a write splice between
//  the two can add. A start in a write splice, whose bytes are
//  framed differently on each pass, doesn't repeat and is skipped. The
//  starts begin at the read's first byte framed as on the disk (FindFramed).
//  A track of empty sectors whose every address field is followed by bytes
//  the drive reads as noise has no window with several values that repeats
//  so closely, so when no start does, the start that differs least is taken,
//  with up to s_kLooseMismatch bytes differing: one that differs more has
//  more of that noise. A start's first s_kExactBytes repeat exactly, as a
//  revolution that begins in noise joins its end to its start a byte off.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::FindReference (std::span<const Byte> read, size_t & outStart, size_t & outLength)
{
    size_t  estimate = FindLength (read);
    size_t  room     = estimate + s_kWindowDrift + kAlignBytes;
    size_t  first    = FindFramed (read, read.size() > room ? read.size() - room : 0);
    size_t  fewest   = SIZE_MAX;
    bool    found    = false;
    auto    differ   = [&] (size_t start, size_t mismatch, size_t & outRepeat) -> size_t
    {
        std::set<Byte>  values;
        size_t          least = SIZE_MAX;

        for (size_t at = 0; at < kAlignBytes; at++)
        {
            values.insert (read[start + at] | 0x80);
        }

        for (size_t length = estimate - s_kWindowDrift; values.size() >= s_kAnchorValues && length <= estimate + s_kWindowDrift; length++)
        {
            size_t  count = CountDiffer (read, start, read, start + length, mismatch);
            bool    exact = std::equal (read.begin() + (ptrdiff_t) start, read.begin() + (ptrdiff_t) (start + s_kExactBytes), read.begin() + (ptrdiff_t) (start + length),
                                        [] (Byte a, Byte b) { return (a | 0x80) == (b | 0x80); });

            if (exact && count <= mismatch && count < least)
            {
                least     = count;
                outRepeat = length;
            }
        }

        return (least != SIZE_MAX && IsUnique (read, start, outRepeat)) ? least : SIZE_MAX;
    };



    outStart  = 0;
    outLength = 0;

    for (size_t start = first; estimate > 0 && !found && start + room <= read.size(); start += s_kStartStep)
    {
        found    = differ (start, s_kAnchorMismatch, outLength) != SIZE_MAX;
        outStart = start;
    }

    for (size_t start = first; estimate > 0 && !found && start + room <= read.size(); start += s_kStartStep)
    {
        size_t  repeat = 0;
        size_t  count  = differ (start, s_kLooseMismatch, repeat);

        if (count < fewest)
        {
            fewest    = count;
            outStart  = start;
            outLength = repeat;
        }
    }

    found = found || fewest != SIZE_MAX;

    if (!found)
    {
        outStart  = 0;
        outLength = 0;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindFramed
//
//  The first byte after the read's first run of s_kFramingSyncs or more sync
//  bytes that ends before `limit`. A read begins wherever the disk is when
//  the program starts it, so the latch frames its first bytes from a bit in
//  the middle of a byte, until sync bytes frame them as on the disk. 1, past
//  the first byte, when the read has no such run.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::FindFramed (std::span<const Byte> read, size_t limit)
{
    size_t  end    = std::min (limit, read.size());
    size_t  framed = 0;
    size_t  run    = 0;



    for (size_t at = 0; framed == 0 && at < end; at++)
    {
        bool  sync = (read[at] | 0x80) == s_kSyncByte;

        framed = (!sync && run >= s_kFramingSyncs) ? at : 0;
        run    = sync ? run + 1 : 0;
    }

    return framed == 0 ? 1 : framed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindLength
//
//  The revolution's length, near enough: the distance from an address
//  field to the same field again (FindRepeat) when the read has one;
//  otherwise, of the lengths from
//  s_kShortestRevolution to s_kLongestRevolution, the one at which the
//  fewest of every s_kSampleStep'th byte of the read's first s_kSampleBytes
//  differ from all the bytes within s_kSampleDrift of the byte that length
//  later, as each write splice can shift the rest by a byte. 0 when even
//  that one differs in more than one sample in s_kNoiseShare, as noise from
//  an unformatted track does.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::FindLength (std::span<const Byte> read)
{
    size_t  field   = 0;
    size_t  best    = FindRepeat (read, field);
    size_t  fewest  = SIZE_MAX;
    size_t  samples = 0;



    if (best != 0)
    {
        return best;
    }

    for (size_t length = s_kShortestRevolution; length <= s_kLongestRevolution && length < read.size(); length++)
    {
        size_t  end    = std::min (s_kSampleBytes, read.size() - length);
        size_t  differ = 0;
        size_t  count  = 0;

        for (size_t at = s_kSampleDrift; at < end && differ < fewest; at += s_kSampleStep)
        {
            bool  same = false;

            for (size_t other = at + length - s_kSampleDrift; !same && other <= at + length + s_kSampleDrift && other < read.size(); other++)
            {
                same = (read[at] | 0x80) == (read[other] | 0x80);
            }

            differ += same ? 0 : 1;
            count++;
        }

        if (differ < fewest)
        {
            fewest  = differ;
            best    = length;
            samples = count;
        }
    }

    return (fewest * s_kNoiseShare <= samples) ? best : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindRepeat
//
//  The bytes from the read's first address field to the same s_kMarkerBytes
//  bytes again, marks ignored, between s_kShortestRevolution and
//  s_kLongestRevolution later: a revolution, as an address field is once on
//  its track. A shift-tolerant sample matches at almost any length on a
//  track of one value repeated, which a protected disk's filler is. A field
//  whose bytes come back sooner than a revolution is skipped: D5 AA B5 is
//  some disks' data prolog, and the data fields of empty sectors match. outAt
//  is the field's place in the read. 0 for a read with no address field that
//  repeats.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::FindRepeat (std::span<const Byte> read, size_t & outAt)
{
    size_t  length = 0;



    outAt = 0;

    for (size_t at = 0; length == 0 && at + s_kLongestRevolution + s_kMarkerBytes <= read.size(); at++)
    {
        Byte  first  = read[at]     | 0x80;
        Byte  second = read[at + 1] | 0x80;
        Byte  third  = read[at + 2] | 0x80;
        bool  disk   = first == s_kProlog0     && second == s_kProlog1 && (third == s_kAddress16 || third == s_kAddress13);
        bool  rdos   = first == s_kRdosProlog0 && second == s_kProlog1 && third == s_kRdosAddress;

        if ((!disk && !rdos) || FindRepeatAt (read, at, 1, s_kShortestRevolution) != 0)
        {
            continue;
        }

        length = FindRepeatAt (read, at, s_kShortestRevolution, s_kLongestRevolution + 1);
        outAt  = at;
    }

    return length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindRepeatAt
//
//  The first distance from `from` up to, not including, `to` at which the
//  s_kMarkerBytes bytes at `at` occur again, marks ignored, or 0.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::FindRepeatAt (std::span<const Byte> read, size_t at, size_t from, size_t to)
{
    size_t  found = 0;



    for (size_t later = from; found == 0 && later < to && at + later + s_kMarkerBytes <= read.size(); later++)
    {
        size_t  same = 0;

        while (same < s_kMarkerBytes && (read[at + same] | 0x80) == (read[at + later + same] | 0x80))
        {
            same++;
        }

        found = same == s_kMarkerBytes ? later : 0;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountDiffer
//
//  The bytes of kAlignBytes from `a` at aAt that differ from those of `b`
//  at bAt, marks ignored, counting no further than one past `limit`. Raw
//  pointers mean the loop doesn't call a function in a Debug build.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::CountDiffer (std::span<const Byte> a, size_t aAt, std::span<const Byte> b, size_t bAt, size_t limit)
{
    const Byte  * mine   = a.data() + aAt;
    const Byte  * theirs = b.data() + bAt;
    size_t        differ = 0;



    for (size_t at = 0; at < kAlignBytes && differ <= limit; at++)
    {
        differ += ((mine[at] | 0x80) != (theirs[at] | 0x80)) ? 1 : 0;
    }

    return differ;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsUnique
//
//  Whether a start's kAlignBytes bytes are nowhere else in its revolution,
//  so each revolution of a read has one place to align from. A window in an
//  empty sector, or in a sector with the same data as another, isn't. Two
//  address fields can differ in as few as two bytes, so the test is exact;
//  FindAnchors' looser match can find a window more than once, and
//  CollectMarks takes the best alignment of each revolution.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsUnique (std::span<const Byte> read, size_t start, size_t length)
{
    const Byte  * bytes  = read.data();
    size_t        size   = read.size();
    bool          unique = true;



    //  Most places differ in the first byte, and are passed over without a
    //  call.
    for (size_t other = start + kAlignBytes / 2; unique && other + s_kWindowDrift < start + length && other + kAlignBytes <= size; other++)
    {
        unique = ((bytes[start] ^ bytes[other]) & 0x7F) != 0 || CountDiffer (read, start, read, other, 0) > 0;
    }

    return unique;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsAboveBase
//
//  Whether `set` marks of `read` are more than a byte with no zero bits
//  after it has, by s_kMinimumGain and by s_kDeviations standard deviations.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsAboveBase (double set, double read, double base)
{
    double  margin = 0.0;



    if (read < s_kMinimumReads)
    {
        return false;
    }

    margin = std::max (s_kMinimumGain, s_kDeviations * std::sqrt (base * (1.0 - base) / read));

    return set / read > base + margin;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsSameStream
//
//  Two revolutions, the second the first started elsewhere, aligned with
//  bytes more or fewer allowed, but for one byte in kSameShare.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsSameStream (std::span<const Byte> a, std::span<const Byte> b)
{
    std::vector<Byte>    twice (b.begin(), b.end());
    std::vector<size_t>  anchors;
    std::vector<int>     map;
    std::vector<bool>    stretch;
    size_t               differ = 0;



    if (a.size() < kAlignBytes || b.size() < kAlignBytes || a.size() > b.size() + s_kBand || b.size() > a.size() + s_kBand)
    {
        return false;
    }

    twice.insert (twice.end(), b.begin(), b.end());

    for (size_t from : FindAnchors (a, twice))
    {
        if (Align (a, twice, from, map, differ, stretch) && differ * kSameShare <= a.size())
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountZeros
//
//  The marks of a byte with no zero bits after it are measured on the
//  track's bytes that aren't FF, as a controller's timing sets them:
//  a Disk II marks such a byte about one time in a hundred at 8 cycles and
//  a //c's IWM about one time in four. The runs of s_kShortestRun or more FF
//  are counted together, as a track's sync bytes are written at once and a
//  single run has too few marks: three zero bits when nearly all are set at
//  12 cycles, two when more are set at 12 than the baseline allows, one when
//  more are set at 8, and none otherwise. Runs with no read at 12 and more
//  set at 8 are runs of sync bytes, two. A byte of a run that its reads at
//  10 cycles count no zero bits after is counted alone. On a track that
//  isn't quiet, the pooled sync bytes' marks at 10 cycles set the share
//  from which a byte counted alone has two zero bits (GetTwoZeroBitCutoff),
//  and a byte whose share is near it is unsure (IsNearCutoff). Any other
//  byte is counted as 0, as is an FF among an address field's values, which a
//  volume or checksum of $FF has, or in a data field's nibbles: a byte the
//  latch reads again before the next one starts is read twice.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::CountZeros (const std::vector<Byte> & bytes, const std::vector<bool> & weak, const Marks & marks, const std::vector<int> & timed, bool fine,
                                   std::vector<uint8_t> & outZeros, size_t & outUnsure, size_t & outUnsureData)
{
    size_t                                  length    = bytes.size();
    double                                  base[2]   = {};
    double                                  single[2] = {};
    double                                  set[2]    = {};
    double                                  read[2]   = {};
    size_t                                  at        = 0;
    int                                     zeros     = 0;
    std::vector<std::pair<size_t, size_t>>  runs;
    std::vector<bool>                       values (length, false);
    std::vector<bool>                       pooled (length, false);
    std::vector<bool>                       inData (length, false);
    std::vector<bool>                       bodies;
    bool                                    quiet     = false;
    bool                                    isIwm     = false;
    size_t                                  shortest  = fine ? s_kShortestRun : s_kPooledRun;
    double                                  syncSet   = 0.0;
    double                                  syncRead  = 0.0;
    double                                  cutoff    = s_kTwoZeroBitShare;



    outZeros.assign (length, 0);
    outUnsure     = 0;
    outUnsureData = 0;

    for (size_t each = 0; each + 2 < length; each++)
    {
        Byte    first  = bytes[each]     | 0x80;
        Byte    second = bytes[each + 1] | 0x80;
        Byte    third  = bytes[each + 2] | 0x80;
        bool    disk   = first == s_kProlog0     && second == s_kProlog1 && (third == s_kAddress16 || third == s_kAddress13);
        bool    rdos   = first == s_kRdosProlog0 && second == s_kProlog1 && third == s_kRdosAddress;
        size_t  data   = disk ? FindDataField (bytes, each, DiskFieldKind::Sixteen) : SIZE_MAX;

        if (disk || rdos)
        {
            std::fill (values.begin() + (ptrdiff_t) each + 3, values.begin() + (ptrdiff_t) std::min (length, each + 3 + s_kAddressValues), true);
        }

        for (size_t nibble = 0; data != SIZE_MAX && nibble < NibbleFormat::kDataNibbleCount && data + nibble < length; nibble++)
        {
            inData[data + nibble] = true;
        }
    }

    for (int delay = 0; delay < 2; delay++)
    {
        double  set  = 0.0;
        double  read = 0.0;

        for (size_t each = 0; each < length; each++)
        {
            if ((bytes[each] | 0x80) != s_kSyncByte && !weak[each])
            {
                set  += marks.set[delay][each];
                read += marks.read[delay][each];
            }
        }

        base[delay] = (set + 1.0) / (read + 2.0);
        single[delay] = base[delay];
    }

    //  With a quiet baseline, a byte some reads mark is most likely followed
    //  by zero bits, so the baseline for a byte's marks is taken from the
    //  bytes that one read at most marks.
    quiet = fine && base[0] <= s_kQuietBase;
    isIwm = fine && base[0] > s_kQuietBase;

    for (int delay = 0; quiet && delay < 2; delay++)
    {
        double  set  = 0.0;
        double  read = 0.0;

        for (size_t each = 0; each < length; each++)
        {
            if ((bytes[each] | 0x80) != s_kSyncByte && !weak[each] && marks.set[delay][each] <= 1)
            {
                set  += marks.set[delay][each];
                read += marks.read[delay][each];
            }
        }

        single[delay] = (set + 1.0) / (read + 2.0);
    }

    //  With a quiet baseline, a run of FF that fewer than half its reads at
    //  8 and at 12 cycles mark is a protection's data, not sync bytes, and
    //  each of its bytes is counted from the byte's marks. So is a run
    //  shorter than s_kShortestRun on a track read kWholeReads times, as a
    //  4-and-4 track's $FF is two FF bytes; its bytes have no zero bits. A
    //  longer one there is unsure, as sync bytes caught at the same moment on
    //  every pass are marked as seldom, and only more reads separate the two.
    while (at < length)
    {
        size_t  end        = at;
        int     runSet[2]  = {};
        int     runRead[2] = {};
        bool    isData     = false;
        bool    dataLike   = false;

        while (end < length && (bytes[end] | 0x80) == s_kSyncByte && !values[end] && !inData[end] && !weak[end])
        {
            for (int delay = 0; delay < 2; delay++)
            {
                runSet[delay]  += marks.set[delay][end];
                runRead[delay] += marks.read[delay][end];
            }

            end++;
        }

        isData   = (quiet || (base[0] <= s_kQuietBase && end - at < s_kShortestRun)) && runSet[0] * 2 < runRead[0] && (runRead[1] == 0 || runSet[1] * 2 < runRead[1]);
        isData   = isData || (end > at && IsFourAndFourRun (bytes, at, end, true));
        dataLike = !fine && base[0] <= s_kQuietBase && end - at >= s_kShortestRun && runSet[0] * 2 < runRead[0] && (runRead[1] == 0 || runSet[1] * 2 < runRead[1]);

        outUnsure += dataLike ? end - at : 0;

        if (end - at >= shortest && !isData)
        {
            runs.push_back ({ at, end });

            for (size_t each = at; each < end; each++)
            {
                for (int delay = 0; delay < 2; delay++)
                {
                    set[delay]  += marks.set[delay][each];
                    read[delay] += marks.read[delay][each];
                }
            }
        }

        at = std::max (end, at + 1);
    }

    if (read[1] > 0.0 && set[1] / read[1] >= s_kThreeZeroShare)
    {
        zeros = 3;
    }
    else if (IsAboveBase (set[1], read[1], base[1]))
    {
        zeros = 2;
    }
    else if (IsAboveBase (set[0], read[0], base[0]))
    {
        zeros = (read[1] > 0.0) ? 1 : 2;
    }

    for (const auto & [first, end] : runs)
    {
        std::fill (outZeros.begin() + (ptrdiff_t) first, outZeros.begin() + (ptrdiff_t) end, (uint8_t) zeros);
        std::fill (pooled.begin() + (ptrdiff_t) first, pooled.begin() + (ptrdiff_t) end, true);

        //  The last byte of a run, before the field it frames, can be a
        //  plain FF that fewer than half the reads at 8 and at 12 cycles mark.
        pooled[end - 1] = !quiet || marks.read[0][end - 1] == 0 || marks.set[0][end - 1] * 2 >= marks.read[0][end - 1] || (marks.read[1][end - 1] > 0 && marks.set[1][end - 1] * 2 >= marks.read[1][end - 1]);

        //  On a track that isn't quiet, the reads at 10 cycles mark a sync
        //  byte nearly every time and a plain FF almost never, as the last
        //  byte before a field often is. A byte of the run with kZeroBitReads
        //  catches there that count no zero bits after it (CountZeroBits) is
        //  counted alone.
        for (size_t each = first; isIwm && each < end; each++)
        {
            pooled[each] = pooled[each] && !(marks.read[2][each] >= kZeroBitReads && CountZeroBits (bytes, marks, each, s_kTwoZeroBitShare) == 0);
        }
    }

    //  On a track that isn't quiet, the share of catches at 10 cycles that
    //  mark a byte followed by two zero bits is taken from the track's
    //  sync bytes, the pooled bytes of its runs counted as two.
    for (const auto & [first, end] : runs)
    {
        for (size_t each = first; isIwm && zeros == 2 && each < end; each++)
        {
            syncSet  += pooled[each] ? marks.set[2][each]  : 0;
            syncRead += pooled[each] ? marks.read[2][each] : 0;
        }
    }

    cutoff = GetTwoZeroBitCutoff (syncSet, syncRead);

    //  A byte no read marks has no zero bits after it, whatever the moments
    //  of its catches allow. On a track read kWholeReads times, a byte its
    //  reads at 8 or at 12 cycles mark more often than the baseline would is
    //  unsure: it has zero bits after it, and more reads can count them.
    for (size_t each = 0; each < length; each++)
    {
        bool  alone  = !pooled[each] && !values[each];
        bool  marked = marks.set[0][each] + marks.set[1][each] > 0;
        bool  known  = alone && quiet && each < timed.size() && timed[each] >= 0 && (timed[each] == 0 || marked);
        bool  unsure = false;

        outZeros[each] = (alone && quiet) ? CountByteZeros (marks, each, single)   : outZeros[each];
        outZeros[each] = (alone && isIwm) ? CountZeroBits (bytes, marks, each, cutoff) : outZeros[each];
        outZeros[each] = known ? (uint8_t) timed[each] : outZeros[each];
        unsure         = !fine && alone && base[0] <= s_kQuietBase && (IsMarkedOften (marks.set[0][each], marks.read[0][each], base[0]) || IsMarkedOften (marks.set[1][each], marks.read[1][each], base[1]));
        unsure         = unsure || (alone && base[0] > s_kQuietBase && IsZeroBitCandidate (marks, each));
        unsure         = unsure || (alone && base[0] > s_kQuietBase && IsNearCutoff (bytes, marks, each, cutoff));

        outUnsure     += unsure ? 1 : 0;
        outUnsureData += (unsure && inData[each]) ? 1 : 0;
    }

    CountEndingZeros (bytes, weak, marks, outZeros);

    //  An address field's body and a 4-and-4 nibble have no zero bits: a
    //  chance mark at 8 cycles there is passed over. A byte with kZeroBitReads
    //  reads at 10 cycles is counted from those alone, wherever it is.
    bodies = FindAddressBodies (bytes);

    for (size_t each = 0; each < length; each++)
    {
        bool  inField = (bytes[each] | 0x80) != s_kSyncByte && IsFourAndFourRun (bytes, each, each + 1, false);
        bool  counted = isIwm && marks.read[2][each] >= kZeroBitReads;

        outZeros[each] = ((bodies[each] || inField) && !counted) ? 0 : outZeros[each];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountEndingZeros
//
//  Two zero bits after a byte at an address field's ending
//  (FindAddressEndings) that every read at 8 cycles marks, at least
//  s_kEndingMarks of them. A //c marks a byte by chance too often for the
//  zero bits after most bytes to be counted from a few reads, but a
//  protection such as Ultima IV's times the data latch a few cells after
//  its address fields' first ending byte, and its check passes with two.
//  A read at 12 cycles marks a byte followed by two zero bits only about
//  half the time, so one zero bit and two look alike in a track's few reads.
//  A protection times every address field of its track, so a byte marked
//  after only a few of them is chance. An RWTS such as Microsoft Adventure's
//  reads the byte after DF at once, and two zero bits there make it read DF
//  twice and fail. An FF is passed over: 4-and-4 nibbles in a long data
//  field, as on Karateka's track 0, pass for an address field, and the FF
//  after them is data that a loader reads twice with two zero bits. A byte
//  with kZeroBitReads reads at 10 cycles is counted from those reads alone
//  (CountZeroBits): they mark a byte followed by two zero bits nearly
//  every time, and a //c's reads at 8 cycles mark one byte in ten by chance.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::CountEndingZeros (const std::vector<Byte> & bytes, const std::vector<bool> & weak, const Marks & marks, std::vector<uint8_t> & ioZeros)
{
    std::vector<bool>  endings      = FindAddressEndings (bytes);
    std::vector<bool>  counted      (bytes.size(), false);
    size_t             fields       = 0;
    size_t             markedFields = 0;
    bool               fieldMarked  = false;



    for (size_t each = 0; each < bytes.size(); each++)
    {
        bool  marked = marks.read[0][each] >= s_kEndingMarks && marks.set[0][each] == marks.read[0][each] && marks.read[2][each] < kZeroBitReads;
        bool  first  = endings[each] && (each == 0 || !endings[each - 1]);

        fields       += first ? 1 : 0;
        fieldMarked   = first ? false : fieldMarked;
        counted[each] = endings[each] && !weak[each] && ioZeros[each] == 0 && marked && (bytes[each] | 0x80) != s_kSyncByte;

        markedFields += (counted[each] && !fieldMarked) ? 1 : 0;
        fieldMarked   = fieldMarked || counted[each];
    }

    for (size_t each = 0; markedFields * s_kEndingFieldShare >= fields && each < bytes.size(); each++)
    {
        ioZeros[each] = counted[each] ? s_kEndingZeros : ioZeros[each];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountByteZeros
//
//  The zero bits after a byte outside a run of sync bytes, from the byte's
//  marks: one when the reads at 8 cycles mark it more often than the
//  baseline would but in one byte in s_kChanceBytes (IsMarkedOften), and two
//  when the reads at 12 do too, or when every read at 8 marks it and one at
//  12 does: a byte followed by one zero bit is marked at 8 cycles about
//  half the time, and at 12 almost never. A protection's bytes, such as an epilog's
//  EB or a data field's E7 timing bytes, can be followed by zero bits that
//  a sector's reader doesn't see but the protection times.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t CassoLinkCapture::CountByteZeros (const Marks & marks, size_t at, const double (&base)[2])
{
    bool  at8  = IsMarkedOften (marks.set[0][at], marks.read[0][at], base[0]);
    bool  at12 = IsMarkedOften (marks.set[1][at], marks.read[1][at], base[1]);
    bool  all8 = at8 && marks.set[0][at] == marks.read[0][at] && marks.set[1][at] > 0;



    return at8 ? ((at12 || all8) ? 2 : 1) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountZeroBits
//
//  The zero bits after a byte outside a run of sync bytes on a track a //c
//  read, from its catches at 10 cycles. A //c's IWM marks a byte with no
//  zero bits after it in about one catch of ten at 8 cycles, and far more
//  often between some pairs of bytes, so those catches count nothing. At 10
//  cycles it marks such a byte in about one catch of a hundred thousand, a
//  byte followed by one zero bit in about three of eight, and one followed
//  by two in more than eight of ten. At 12 it marks a byte with none never,
//  and one followed by a zero bit in about one catch of twelve. So a byte
//  has a zero bit after it with s_kZeroBitMarks marks at 10 cycles, or with
//  one there and one at 12, and two zero bits when the share of its
//  kZeroBitReads catches or more at 10 that mark it is `cutoff` or more, the
//  track's (GetTwoZeroBitCutoff). An FF outside a run of sync bytes is
//  data, such as Karateka's track 0 field has, and gets one zero bit at
//  most: with two, a loader that reads the field as fast as the bytes
//  arrive reads the FF twice.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t CassoLinkCapture::CountZeroBits (const std::vector<Byte> & bytes, const Marks & marks, size_t at, double cutoff)
{
    int   set10  = marks.set[2][at];
    int   read10 = marks.read[2][at];
    bool  one    = set10 >= s_kZeroBitMarks || (set10 > 0 && marks.set[1][at] > 0);
    bool  two    = one && read10 >= kZeroBitReads && set10 >= read10 * cutoff - s_kShareSlack && (bytes[at] | 0x80) != s_kSyncByte;



    return one ? (two ? 2 : 1) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::GetTwoZeroBitCutoff
//
//  The share of a byte's catches at 10 cycles from which it is counted with
//  two zero bits after it, for a track whose sync bytes, counted as two,
//  have `syncSet` marks in `syncRead` catches there. Reads mark a byte
//  followed by two zero bits about 0.99 of the time on an emulated //c,
//  0.90 to 0.93 on a real one and 0.85 on an emulated //e, and one
//  followed by one zero bit about s_kOneZeroBitShare of the time, so a
//  fixed share is wrong for some machine. The cutoff is where a byte's
//  share is as likely from one zero bit as from two, with the sync bytes'
//  share as the second, at most s_kMostTwoZeroBitShare, and clamped from
//  s_kLowestCutoff to s_kHighestCutoff. With fewer than s_kCutoffCatches
//  catches, or a share under s_kLeastTwoZeroBitShare, it is
//  s_kTwoZeroBitShare: the sync bytes of a 13-sector disk have one zero bit
//  after them, and those of a protected disk can have either, so their
//  share is not a two-zero-bit share.
//
////////////////////////////////////////////////////////////////////////////////

double CassoLinkCapture::GetTwoZeroBitCutoff (double syncSet, double syncRead)
{
    double  p1     = s_kOneZeroBitShare;
    double  p2     = (syncRead > 0.0) ? std::min (syncSet / syncRead, s_kMostTwoZeroBitShare) : 0.0;
    double  misses = 0.0;
    double  hits   = 0.0;



    if (syncRead < s_kCutoffCatches || p2 < s_kLeastTwoZeroBitShare - s_kShareSlack)
    {
        return s_kTwoZeroBitShare;
    }

    misses = std::log ((1.0 - p1) / (1.0 - p2));
    hits   = std::log (p2 / p1);

    return std::clamp (misses / (hits + misses), s_kLowestCutoff, s_kHighestCutoff);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsNearCutoff
//
//  Whether a byte outside the sync bytes, counted with a zero bit after it
//  from kZeroBitReads catches or more at 10 cycles, has a share of marks
//  there within s_kCutoffBand of `cutoff`: more reads can settle whether
//  it is followed by one zero bit or two, as a read marks a byte's zero
//  bits in all its catches or in none of them more often than by chance.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsNearCutoff (const std::vector<Byte> & bytes, const Marks & marks, size_t at, double cutoff)
{
    int   set10  = marks.set[2][at];
    int   read10 = marks.read[2][at];
    bool  one    = set10 >= s_kZeroBitMarks || (set10 > 0 && marks.set[1][at] > 0);



    return one && read10 >= kZeroBitReads && (bytes[at] | 0x80) != s_kSyncByte && IsShareNearCutoff (set10, read10, cutoff);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsShareNearCutoff
//
//  Whether `set` marks in `read` catches are within s_kCutoffBand of
//  `cutoff`.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsShareNearCutoff (int set, int read, double cutoff)
{
    return read > 0 && std::abs ((double) set / read - cutoff) <= s_kCutoffBand + s_kShareSlack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::CountUnsure
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::CountUnsure (const Position & position)
{
    Stream  stream;
    bool    unstable = false;



    return MakeStream (position, stream, unstable, true) ? stream.unsure : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsZeroBitCandidate
//
//  Whether more reads could find a zero bit after a byte on a track a //c
//  read: one catch at 10 cycles marks it, and none at 12.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsZeroBitCandidate (const Marks & marks, size_t at)
{
    return marks.set[2][at] == 1 && marks.set[1][at] == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsFourAndFourRun
//
//  Whether the bytes from first to end have s_kFourAndFourBytes 4-and-4
//  bytes (1x1x1x1x) on both sides of them, or with either, on one side, the
//  revolution continuing at its start. A 4-and-4 field writes a value of $FF
//  as FF FF, and a loader that reads the field as fast as the bytes arrive
//  reads a byte twice when zero bits follow it. A gap of sync bytes starts
//  after an epilog such as DE AA EB and ends at a prolog's D5, neither of
//  them 4-and-4, so a run of FF on one side of a field's marker is its data.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsFourAndFourRun (const std::vector<Byte> & bytes, size_t first, size_t end, bool either)
{
    static constexpr Byte  kFourAndFour = 0xAA;
    size_t                 length       = bytes.size();
    bool                   fits         = length > end - first + 2 * s_kFourAndFourBytes;
    bool                   before       = fits;
    bool                   after        = fits;



    auto  isFourAndFour = [&bytes, length] (size_t at) { return ((bytes[at % length] | 0x80) & kFourAndFour) == kFourAndFour; };

    for (size_t each = 0; fits && each < s_kFourAndFourBytes; each++)
    {
        before = before && isFourAndFour (first + length - 1 - each);
        after  = after  && isFourAndFour (end + each);
    }

    return either ? (before || after) : (before && after);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsQuiet
//
//  Whether the reads at 8 cycles mark the track's bytes that aren't FF or
//  weak no more often than s_kQuietBase, as a Disk II's do and a //c's IWM's
//  don't.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsQuiet (const std::vector<Byte> & bytes, const std::vector<bool> & weak, const Marks & marks)
{
    double  set  = 0.0;
    double  read = 0.0;



    for (size_t each = 0; each < bytes.size(); each++)
    {
        if ((bytes[each] | 0x80) != s_kSyncByte && !weak[each])
        {
            set  += marks.set[0][each];
            read += marks.read[0][each];
        }
    }

    return (set + 1.0) / (read + 2.0) <= s_kQuietBase;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsMarkedOften
//
//  Whether `set` marks or more of `read` come by chance, with each read
//  marking a byte at the baseline's share, in no more than one byte in
//  s_kChanceBytes: the binomial distribution's tail.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsMarkedOften (int set, int read, double base)
{
    double  tail = 0.0;
    double  term = 0.0;



    if (set <= 0 || read <= 0)
    {
        return false;
    }

    for (int count = set; count <= read; count++)
    {
        term = 1.0;

        for (int each = 0; each < count; each++)
        {
            term = term * (double) (read - each) / (double) (each + 1);
        }

        tail += term * std::pow (base, count) * std::pow (1.0 - base, read - count);
    }

    return tail * s_kChanceBytes <= 1.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::ToBits
//
//  Each byte's eight bits, two zero bits after a sync byte, and a weak byte
//  as eight zero bits and its weakZeros. The first weak byte of a stretch
//  starts with a one: on the disk, flux follows the zero bits after the
//  byte before at once, and a protection that reads the data latch a few
//  cells after that byte checks that a new byte has begun. The drive reads
//  noise after the zeros that follow. A controller reads a run of more
//  than s_kReadableZeros zero bits as random bits. A byte read at a write
//  splice, such as C0, ends in six: the zero bit of its eight after
//  s_kReadableZeros in a row is written as a one, so the splice is as long
//  as on the disk and every byte after it on the track is the same time
//  from the bytes before it as on the disk. A byte with three zeros in a
//  row, such as E2, reads the same on every pass, and a protection checks
//  for it, so it is written as read. A sync byte's zero bits past s_kMaxSyncZeros are left out.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::ToBits (const Stream & stream, std::vector<uint8_t> & outBits, std::vector<size_t> & outStarts)
{
    size_t  zeros = 0;



    outBits.clear();
    outStarts.clear();

    for (size_t at = 0; at < stream.bytes.size(); at++)
    {
        Byte  value = stream.bytes[at] | 0x80;

        outStarts.push_back (outBits.size());

        if (stream.weak[at])
        {
            bool  starts = at == 0 || !stream.weak[at - 1];

            outBits.push_back (starts ? 1 : 0);
            outBits.insert (outBits.end(), 7 + (at < stream.weakZeros.size() ? stream.weakZeros[at] : 0), (uint8_t) 0);
            zeros = 0;
            continue;
        }

        for (int bit = 0; bit < 8 + stream.zeros[at]; bit++)
        {
            uint8_t  one = bit >= 8 ? 0 : (uint8_t) ((value >> (7 - bit)) & 1);

            bool     inByte = bit < 8;

            zeros = one != 0 ? 0 : zeros + 1;
            one   = (inByte && zeros > s_kReadableZeros) ? 1 : one;
            zeros = one != 0 ? 0 : zeros;

            if (zeros <= s_kMaxSyncZeros)
            {
                outBits.push_back (one);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindDataField
//
//  The first nibble of the data field after the address field of a format at
//  `at`: the bytes after the first prolog within s_kDataWithin of the
//  address field's end, marks ignored. A 16-sector field's is D5 then AA, or
//  BB as Archon's, then any byte, and a 13-sector field's is D5 AA AD. A
//  byte read at the data field's write splice can be a D5. SIZE_MAX when `at`
//  isn't an address field or the data field doesn't fit.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::FindDataField (std::span<const Byte> bytes, size_t at, DiskFieldKind kind)
{
    size_t  data    = SIZE_MAX;
    size_t  nibbles = (size_t) DiskFieldFormat::GetBodyLength (kind) + 1;
    bool    address = IsAddressAt (bytes, at, kind);
    bool    is16    = kind == DiskFieldKind::Sixteen;



    for (size_t each = at + s_kMarkerBytes; address && data == SIZE_MAX && each < at + s_kMarkerBytes + s_kDataWithin; each++)
    {
        bool  fits   = each + s_kPrologBytes + nibbles <= bytes.size();
        Byte  second = fits ? (Byte) (bytes[each + 1] | 0x80) : 0;
        Byte  third  = fits ? (Byte) (bytes[each + 2] | 0x80) : 0;
        bool  marks  = is16 ? second == s_kProlog1 || second == s_kOtherProlog1 : second == s_kProlog1 && third == s_kData;
        bool  prolog = fits && (bytes[each] | 0x80) == s_kProlog0 && marks;

        data = prolog ? each + 3 : data;
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::RepairFields
//
//  Each 16-sector data field of the revolution whose nibbles don't decode,
//  taken from a read whose copy of the field does: the read's same address
//  field, all s_kMarkerBytes of it, and the data field after it. A field
//  across the revolution's end continues at its start. A revolution aligned
//  to a read can slip by a few bytes in a run of repeated values and put
//  another place's byte in the consensus. True when a field is taken from a
//  read.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::RepairFields (const Position & position, std::vector<Byte> & ioRevolution)
{
    DataFieldDecode    sector;
    std::vector<Byte>  nibbles (NibbleFormat::kDataNibbleCount);
    std::vector<Byte>  around  (ioRevolution);
    size_t             length   = ioRevolution.size();
    bool               repaired = false;



    auto  decodes = [&sector, &nibbles] (std::span<const Byte> bytes, size_t data)
    {
        std::transform (bytes.begin() + (ptrdiff_t) data, bytes.begin() + (ptrdiff_t) (data + nibbles.size()), nibbles.begin(), [] (Byte value) { return (Byte) (value | 0x80); });

        DiskFieldFormat::DecodeData (DiskFieldKind::Sixteen, std::span<const Byte> (nibbles).first (DiskFieldFormat::kBodyLength62), nibbles[DiskFieldFormat::kBodyLength62], sector);

        return sector.isChecksumGood && sector.invalidNibbles.empty();
    };

    around.insert (around.end(), ioRevolution.begin(), ioRevolution.begin() + (ptrdiff_t) std::min (length, s_kMarkerBytes + s_kDataWithin + 3 + nibbles.size()));

    for (size_t at = 0; at < length; at++)
    {
        size_t  data  = FindDataField (around, at, DiskFieldKind::Sixteen);
        bool    fixed = data == SIZE_MAX || decodes (around, data);

        for (size_t read = 0; !fixed && read < position.reads.size(); read++)
        {
            const std::vector<Byte>  & bytes = position.reads[read];

            for (size_t other = 0; !fixed && other + s_kMarkerBytes <= bytes.size(); other++)
            {
                bool    same   = std::equal (around.begin() + (ptrdiff_t) at, around.begin() + (ptrdiff_t) (at + s_kMarkerBytes), bytes.begin() + (ptrdiff_t) other,
                                             [] (Byte mine, Byte read) { return (mine | 0x80) == (read | 0x80); });
                size_t  theirs = same ? FindDataField (bytes, other, DiskFieldKind::Sixteen) : SIZE_MAX;

                if (theirs != SIZE_MAX && decodes (bytes, theirs))
                {
                    for (size_t each = 0; each < nibbles.size(); each++)
                    {
                        ioRevolution[(data + each) % length] = bytes[theirs + each];
                        around[(data + each) % length]       = bytes[theirs + each];
                        around[data + each]                  = bytes[theirs + each];
                    }

                    fixed    = true;
                    repaired = true;
                }
            }
        }
    }

    return repaired;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsAddressAt
//
//  Whether the prolog of an address field of a format is at a byte, with
//  room for the field after it.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsAddressAt (std::span<const Byte> bytes, size_t at, DiskFieldKind kind)
{
    Byte  third = kind == DiskFieldKind::Thirteen ? s_kAddress13 : s_kAddress16;



    return at + s_kMarkerBytes <= bytes.size() && (bytes[at] | 0x80) == s_kProlog0 && (bytes[at + 1] | 0x80) == s_kProlog1 && (bytes[at + 2] | 0x80) == third;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindNextField
//
//  The next 16-sector address field after the one at a byte, within
//  s_kNextWithin bytes, or SIZE_MAX.
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoLinkCapture::FindNextField (std::span<const Byte> bytes, size_t at)
{
    size_t  next = SIZE_MAX;



    for (size_t each = at + s_kMarkerBytes; next == SIZE_MAX && each < at + s_kNextWithin && each < bytes.size(); each++)
    {
        next = IsAddressAt (bytes, each, DiskFieldKind::Sixteen) ? each : next;
    }

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::RepairProlog
//
//  A sector whose data field has no prolog, or another prolog than most of
//  the track's data fields have, replaced from its address field to the next
//  by a read's copy with that prolog. A read that enters a sector out of
//  step frames its whole data field as other bytes, with no prolog; and a
//  read can misread a prolog written at a write splice and read the field
//  after it right. A vote among three reads doesn't settle either one: two
//  reads can frame a sector alike, and the reads of a splice all differ.
//  When most of the track's data fields decode, the copy must decode too.
//  A sector across the revolution's end isn't replaced. True when a sector
//  is replaced, and outSectors has its number.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::RepairProlog (const Position & position, std::vector<Byte> & ioRevolution, std::vector<int> & outSectors)
{
    using Prolog = std::array<Byte, s_kPrologBytes>;

    DataFieldDecode           sector;
    std::vector<Byte>         nibbles    (NibbleFormat::kDataNibbleCount);
    std::map<Prolog, size_t>  counts;
    Prolog                    usual      = {};
    size_t                    most       = 0;
    size_t                    fields     = 0;
    size_t                    decoding   = 0;
    bool                      mustDecode = false;
    bool                      repaired   = false;



    auto  getProlog = [] (std::span<const Byte> bytes, size_t data)
    {
        Prolog  prolog = {};

        for (size_t each = 0; each < s_kPrologBytes; each++)
        {
            prolog[each] = (Byte) (bytes[data - s_kPrologBytes + each] | 0x80);
        }

        return prolog;
    };

    auto  decodes = [&sector, &nibbles] (std::span<const Byte> bytes, size_t data)
    {
        std::transform (bytes.begin() + (ptrdiff_t) data, bytes.begin() + (ptrdiff_t) (data + nibbles.size()), nibbles.begin(), [] (Byte value) { return (Byte) (value | 0x80); });

        DiskFieldFormat::DecodeData (DiskFieldKind::Sixteen, std::span<const Byte> (nibbles).first (DiskFieldFormat::kBodyLength62), nibbles[DiskFieldFormat::kBodyLength62], sector);

        return sector.isChecksumGood && sector.invalidNibbles.empty();
    };

    for (size_t at = 0; at < ioRevolution.size(); at++)
    {
        size_t  data = FindDataField (ioRevolution, at, DiskFieldKind::Sixteen);

        if (data != SIZE_MAX)
        {
            counts[getProlog (ioRevolution, data)]++;
            fields++;
            decoding += decodes (ioRevolution, data) ? 1 : 0;
        }
    }

    for (const auto & [prolog, count] : counts)
    {
        if (count > most)
        {
            most  = count;
            usual = prolog;
        }
    }

    //  With no prolog most fields have, nothing is known to be wrong.
    if (most * 2 <= fields)
    {
        return false;
    }

    mustDecode = decoding * 2 > fields;

    for (size_t at = 0; at < ioRevolution.size(); at++)
    {
        size_t  data  = IsAddressAt (ioRevolution, at, DiskFieldKind::Sixteen) ? FindDataField (ioRevolution, at, DiskFieldKind::Sixteen) : SIZE_MAX;
        size_t  next  = IsAddressAt (ioRevolution, at, DiskFieldKind::Sixteen) ? FindNextField (ioRevolution, at) : SIZE_MAX;
        bool    fixed = next == SIZE_MAX || (data != SIZE_MAX && getProlog (ioRevolution, data) == usual);

        for (size_t read = 0; !fixed && read < position.reads.size(); read++)
        {
            const std::vector<Byte>  & bytes = position.reads[read];

            for (size_t other = 0; !fixed && other + s_kMarkerBytes <= bytes.size(); other++)
            {
                bool    same      = std::equal (ioRevolution.begin() + (ptrdiff_t) at, ioRevolution.begin() + (ptrdiff_t) (at + s_kMarkerBytes), bytes.begin() + (ptrdiff_t) other,
                                                [] (Byte mine, Byte theirs) { return (mine | 0x80) == (theirs | 0x80); });
                size_t  theirs    = same ? FindDataField (bytes, other, DiskFieldKind::Sixteen) : SIZE_MAX;
                size_t  theirNext = same ? FindNextField (bytes, other) : SIZE_MAX;

                if (theirs == SIZE_MAX || theirNext == SIZE_MAX || getProlog (bytes, theirs) != usual || (mustDecode && !decodes (bytes, theirs)))
                {
                    continue;
                }

                ioRevolution.erase  (ioRevolution.begin() + (ptrdiff_t) (at + s_kMarkerBytes), ioRevolution.begin() + (ptrdiff_t) next);
                ioRevolution.insert (ioRevolution.begin() + (ptrdiff_t) (at + s_kMarkerBytes), bytes.begin() + (ptrdiff_t) (other + s_kMarkerBytes), bytes.begin() + (ptrdiff_t) theirNext);

                outSectors.push_back ((((ioRevolution[at + 7] | 0x80) << 1) | 1) & (ioRevolution[at + 8] | 0x80));

                fixed    = true;
                repaired = true;
            }
        }
    }

    return repaired;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::UniteSyncZeros
//
//  The zero bits after a sync byte, one or two, the same on every track:
//  the count most tracks' marks give. A disk's sync bytes are written by one
//  formatter, but a //c's IWM marks a byte followed by one zero bit and one
//  followed by two nearly alike, so a few tracks of each capture come out
//  with the other count, and each such sync byte moves every byte after it
//  on its track by a bit. The bits are made again. A track read again with a
//  quiet baseline, whose zero bits are timed (TimeZeros), is skipped:
//  its marks measure each sync byte, and a protected disk can have tracks
//  with each count.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::UniteSyncZeros (std::map<int, Stream> & ioStreams)
{
    int      votes[3] = {};
    uint8_t  zeros    = 2;



    //  A sync byte here is one in a run of s_kUnitedRun FF or more; a shorter
    //  run, or a lone FF, is data, as Karateka's track 0 field has.
    auto  isSync = [] (const Stream & stream, size_t at)
    {
        size_t  length = stream.bytes.size();
        size_t  run    = 1;

        auto  isFF = [&stream, length] (size_t here) { return (stream.bytes[here % length] | 0x80) == s_kSyncByte; };

        for (size_t back = 1; run < s_kUnitedRun && back < length && isFF (at + length - back); back++)
        {
            run++;
        }

        for (size_t ahead = 1; run < s_kUnitedRun && ahead < length && isFF (at + ahead); ahead++)
        {
            run++;
        }

        return isFF (at) && !stream.weak[at] && stream.zeros[at] >= 1 && stream.zeros[at] <= 2 && run >= s_kUnitedRun;
    };

    for (const auto & [position, stream] : ioStreams)
    {
        size_t  counts[3] = {};

        if (!stream.timed.empty())
        {
            continue;
        }

        for (size_t at = 0; at < stream.bytes.size(); at++)
        {
            bool  sync = isSync (stream, at);

            counts[sync ? stream.zeros[at] : 0]++;
        }

        if (counts[1] + counts[2] > 0)
        {
            votes[counts[1] > counts[2] ? 1 : 2]++;
        }
    }

    zeros = votes[1] > votes[2] ? 1 : 2;

    for (auto & [position, stream] : ioStreams)
    {
        if (!stream.timed.empty())
        {
            continue;
        }

        for (size_t at = 0; at < stream.bytes.size(); at++)
        {
            bool  sync = isSync (stream, at);

            stream.zeros[at] = sync ? zeros : stream.zeros[at];
        }

        ToBits (stream, stream.bits, stream.starts);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::IsDataRun
//
//  Whether the run of FF of `count` bytes from `first` is data, not sync
//  bytes: the stream's zero bits are counted, some byte has one or more
//  after it, and fewer than half the run's bytes do. Lode Runner's track
//  31.5 has a run of 32 in a sector. On a track whose sync bytes come in
//  shorter runs, as a raw write's erase has, that run is otherwise the
//  longest, and FitGap stretches the sector.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::IsDataRun (std::span<const Byte> bytes, std::span<const uint8_t> zeros, size_t first, size_t count)
{
    size_t  length = bytes.size();
    size_t  synced = 0;



    if (length == 0 || zeros.size() != length || std::none_of (zeros.begin(), zeros.end(), [] (uint8_t each) { return each > 0; }))
    {
        return false;
    }

    for (size_t at = first; at < first + count; at++)
    {
        synced += zeros[at % length] > 0 ? 1 : 0;
    }

    return synced * 2 < count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindGap
//
//  The track's gap: its longest run of sync bytes, s_kGapSyncs or more,
//  where the formatter's write began and ended. outEnd is past outFirst, and
//  past the stream's end for a run across it. False for a track without
//  one.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkCapture::FindGap (const Stream & stream, size_t & outFirst, size_t & outEnd)
{
    size_t  length  = stream.bytes.size();
    size_t  run     = 0;
    size_t  longest = 0;



    outFirst = 0;
    outEnd   = 0;

    for (size_t at = 0; at < 2 * length; at++)
    {
        size_t  here = at % length;
        bool    sync = (stream.bytes[here] | 0x80) == s_kSyncByte && !stream.weak[here];

        run = (sync && run < length) ? run + 1 : 0;

        if (run > longest && !IsDataRun (stream.bytes, stream.zeros, at + 1 - run, run))
        {
            longest  = run;
            outEnd   = at + 1;
            outFirst = outEnd - run;
        }
    }

    outEnd   = outEnd - (outFirst / length) * length;
    outFirst = outFirst % length;

    return longest >= s_kGapSyncs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FitGap
//
//  The track made `bits` long, the bits a revolution of the drive has
//  (TimeRevolution), by the zero bits of the sync bytes in its runs of
//  s_kGapSyncs or more, up to s_kMaxSyncZeros each, the longest run first.
//  A sync byte may have none but the last s_kResyncBytes of a run, which
//  frame the bytes after it again: a gap's noise and sync bytes are read in another time than they
//  take on the disk, and every byte after the gap is that much off. A gap
//  is often two runs with a stray byte between. A track aligned as noisy
//  has its weak stretches fitted first (FitWeakZeros): their length is
//  only FitNoise's estimate from the share of one bits the noise has, which
//  made Lode Runner's track 30 a fifth of a turn too long. Nothing changes
//  for a track with neither, or with no revolution timed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::FitGap (Stream & ioStream, double bits)
{
    size_t                                  first   = 0;
    size_t                                  end     = 0;
    size_t                                  length  = ioStream.bytes.size();
    size_t                                  run     = 0;
    ptrdiff_t                               missing = 0;
    ptrdiff_t                               start   = 0;
    std::vector<std::pair<size_t, size_t>>  runs;



    if (bits <= 0.0)
    {
        return;
    }

    missing = (ptrdiff_t) std::llround (bits) - (ptrdiff_t) ioStream.bits.size();
    start   = missing;

    if (ioStream.noisy && ioStream.weakZeros.size() == length)
    {
        FitWeakZeros (ioStream.weak, ioStream.weakZeros, missing);
    }

    if (!FindGap (ioStream, first, end))
    {
        if (missing != start)
        {
            ToBits (ioStream, ioStream.bits, ioStream.starts);
        }

        return;
    }

    //  Each run, as its length and its first byte, starting after the gap so
    //  a run across the stream's end is whole.
    for (size_t at = end; at < end + length + 1; at++)
    {
        size_t  here = at % length;
        bool    sync = at < end + length && (ioStream.bytes[here] | 0x80) == s_kSyncByte && !ioStream.weak[here];

        if (sync)
        {
            run++;
            continue;
        }

        if (run >= s_kGapSyncs && !IsDataRun (ioStream.bytes, ioStream.zeros, at - run, run))
        {
            runs.push_back ({ run, at - run });
        }

        run = 0;
    }

    std::sort (runs.rbegin(), runs.rend());

    for (const auto & [count, runStart] : runs)
    {
        bool  changed = true;

        while (missing != 0 && changed)
        {
            changed = false;

            for (size_t at = runStart; at < runStart + count && missing != 0; at++)
            {
                uint8_t  & zeros = ioStream.zeros[at % length];

                if (missing > 0 && zeros < s_kMaxSyncZeros)
                {
                    zeros++;
                    missing--;
                    changed = true;
                }
                else if (missing < 0 && zeros > (at + s_kResyncBytes >= runStart + count ? 1 : 0))
                {
                    zeros--;
                    missing++;
                    changed = true;
                }
            }
        }
    }

    ToBits (ioStream, ioStream.bits, ioStream.starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FitWeakZeros
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::FitWeakZeros (const std::vector<bool> & weak, std::vector<uint8_t> & ioWeakZeros, ptrdiff_t & ioMissing)
{
    size_t  count   = std::min (weak.size(), ioWeakZeros.size());
    bool    changed = true;



    while (ioMissing != 0 && changed)
    {
        changed = false;

        for (size_t at = 0; at < count && ioMissing != 0; at++)
        {
            uint8_t  & zeros = ioWeakZeros[at];

            if (!weak[at])
            {
                continue;
            }

            if (ioMissing > 0 && zeros < UINT8_MAX)
            {
                zeros++;
                ioMissing--;
                changed = true;
            }
            else if (ioMissing < 0 && zeros > 0)
            {
                zeros--;
                ioMissing++;
                changed = true;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture::FindGapMarker
//
//  The address field before the revolution's gap, all s_kMarkerBytes of it,
//  when it is nowhere else in the revolution: a read that waits on it starts
//  after the gap. FindMarker's when the revolution has no gap or the field
//  isn't unique.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCapture::FindGapMarker (const std::vector<Byte> & revolution, std::vector<Byte> & outMarker)
{
    Stream  stream;
    size_t  first  = 0;
    size_t  end    = 0;
    size_t  length = revolution.size();



    outMarker.clear();

    stream.bytes = revolution;
    stream.weak.assign (length, false);

    if (FindGap (stream, first, end))
    {
        std::vector<Byte>  bytes;

        for (Byte value : revolution)
        {
            bytes.push_back (value | 0x80);
        }

        bytes.insert (bytes.end(), bytes.begin(), bytes.begin() + (ptrdiff_t) std::min (length, s_kMarkerBytes));

        for (size_t back = 1; outMarker.empty() && back < length; back++)
        {
            size_t  at     = (first + length - back) % length;
            bool    prolog = bytes[at] == s_kProlog0 && bytes[at + 1] == s_kProlog1 && (bytes[at + 2] == s_kAddress16 || bytes[at + 2] == s_kAddress13);
            size_t  count  = 0;

            for (size_t other = 0; prolog && other < length; other++)
            {
                count += std::equal (bytes.begin() + (ptrdiff_t) at, bytes.begin() + (ptrdiff_t) (at + s_kMarkerBytes), bytes.begin() + (ptrdiff_t) other) ? 1 : 0;
            }

            if (prolog && count == 1)
            {
                outMarker.assign (bytes.begin() + (ptrdiff_t) at, bytes.begin() + (ptrdiff_t) (at + s_kMarkerBytes));
            }
        }
    }

    if (outMarker.empty())
    {
        FindMarker (revolution, outMarker);
    }
}
