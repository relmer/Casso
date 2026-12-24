#include "Pch.h"

#include "CassoLink/Diagnostics/SectorRecovery.h"
#include "Devices/Disk/DiskFieldFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::HasData
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::HasData (SectorClass sectorClass)
{
    return sectorClass != SectorClass::NotRead && sectorClass != SectorClass::Unreadable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::AddRead
//
////////////////////////////////////////////////////////////////////////////////

void SectorRecovery::AddRead (const SectorData & data)
{
    m_reads.push_back ({ kAppleRead, data });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::AddField
//
//  A pass whose field decodes is also a read of the whole sector.
//
////////////////////////////////////////////////////////////////////////////////

void SectorRecovery::AddField (int capture, std::span<const Byte> nibbles)
{
    SectorData  data;
    size_t      count = std::min (nibbles.size(), kPassNibbles);



    m_passes.push_back ({ capture, std::vector<Byte> (nibbles.begin(), nibbles.begin() + (ptrdiff_t) count) });

    if (TryDecode (nibbles, data))
    {
        m_reads.push_back ({ capture, data });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::Classify
//
////////////////////////////////////////////////////////////////////////////////

SectorClass SectorRecovery::Classify (SectorData & outData) const
{
    SectorClass  result = SectorClass::Unreadable;
    Vote         all;
    Vote         even;
    Vote         odd;



    outData.fill (0);

    if (TryGetRepeatedRead (outData))
    {
        return SectorClass::Good;
    }

    if (!m_passes.empty())
    {
        all  = CountVote ([]     (int)         { return true; });
        even = CountVote ([this] (int capture) { return GetCaptureRank (capture) % 2 == 0; });
        odd  = CountVote ([this] (int capture) { return GetCaptureRank (capture) % 2 != 0; });
    }

    if (TryGetSeparateMatch (even, odd, outData))
    {
        result = SectorClass::Recovered;
    }
    else if (TryGetOnlyVersion (all, even, odd, outData))
    {
        result = m_passes.empty() ? SectorClass::ReadOnce : SectorClass::Reconstructed;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::TryGetRepeatedRead
//
//  The data two or more whole reads have. Two versions read equally often
//  have nothing to choose between them, so neither is returned.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::TryGetRepeatedRead (SectorData & outData) const
{
    const SectorData  * best   = nullptr;
    ptrdiff_t           most   = 1;
    bool                isTied = false;



    for (const Read & read : m_reads)
    {
        ptrdiff_t  count = std::count_if (m_reads.begin(), m_reads.end(), [&read] (const Read & other) { return other.data == read.data; });

        if (count > most)
        {
            best   = &read.data;
            most   = count;
            isTied = false;
        }
        else if (best != nullptr && count == most && read.data != *best)
        {
            isTied = true;
        }
    }

    if (best == nullptr || isTied)
    {
        return false;
    }

    outData = *best;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::TryGetSeparateMatch
//
//  Two combinations with no capture in common that pass and match: the
//  votes of the two halves of the captures, or one whole read and the vote
//  of every capture but the read's.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::TryGetSeparateMatch (const Vote & even, const Vote & odd, SectorData & outData) const
{
    bool  isMatch = even.isGood && odd.isGood && even.data == odd.data;



    if (isMatch)
    {
        outData = even.data;
    }

    for (size_t at = 0; !isMatch && !m_passes.empty() && at < m_reads.size(); at++)
    {
        int   mine = m_reads[at].capture;
        Vote  rest = CountVote ([mine] (int capture) { return capture != mine; });

        isMatch = rest.isGood && rest.data == m_reads[at].data;

        if (isMatch)
        {
            outData = rest.data;
        }
    }

    return isMatch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::TryGetOnlyVersion
//
//  The one version of the data that passes, from any whole read or vote.
//  With more than one, the vote of every capture is used when another read
//  or vote has the same data. Otherwise nothing is returned.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::TryGetOnlyVersion (const Vote & all, const Vote & even, const Vote & odd, SectorData & outData) const
{
    std::vector<SectorData>  versions;
    bool                     isOnly   = false;
    bool                     isBacked = false;



    for (const Vote & vote : { all, even, odd })
    {
        if (vote.isGood)
        {
            versions.push_back (vote.data);
        }
    }

    for (const Read & read : m_reads)
    {
        versions.push_back (read.data);
    }

    if (versions.empty())
    {
        return false;
    }

    //  The vote of every capture is first when it passes.
    isOnly   = std::count (versions.begin(), versions.end(), versions.front()) == (ptrdiff_t) versions.size();
    isBacked = all.isGood && std::count (versions.begin(), versions.end(), all.data) > 1;

    if (isOnly || isBacked)
    {
        outData = versions.front();
    }

    return isOnly || isBacked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::GetCaptureRank
//
//  A capture's place among the captures with a pass of this sector, so the
//  even and odd ones are two sets of about the same size.
//
////////////////////////////////////////////////////////////////////////////////

int SectorRecovery::GetCaptureRank (int capture) const
{
    std::set<int>  earlier;



    for (const Pass & pass : m_passes)
    {
        if (pass.capture < capture)
        {
            earlier.insert (pass.capture);
        }
    }

    return (int) earlier.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::CountVote
//
//  The data field as the passes of the captures `isIncluded` accepts have
//  it, bit by bit, decoded.
//
////////////////////////////////////////////////////////////////////////////////

SectorRecovery::Vote SectorRecovery::CountVote (const CaptureFilter & isIncluded) const
{
    Vote                 vote;
    std::vector<Stream>  streams;
    std::vector<Byte>    nibbles (NibbleFormat::kDataNibbleCount, 0);



    for (const Pass & pass : m_passes)
    {
        Stream  stream;

        if (!isIncluded (pass.capture))
        {
            continue;
        }

        stream.bits.reserve (pass.nibbles.size() * kByteBits);

        for (Byte nibble : pass.nibbles)
        {
            for (int bit = kByteBits - 1; bit >= 0; bit--)
            {
                stream.bits.push_back ((Byte) ((nibble >> bit) & 1));
            }
        }

        streams.push_back (std::move (stream));
    }

    if (streams.empty())
    {
        return vote;
    }

    for (size_t at = 0; at < kFieldBits; at++)
    {
        Byte  voted = GetMajority (streams, at);

        nibbles[at / kByteBits] = (Byte) ((nibbles[at / kByteBits] << 1) | (voted == 1 ? 1 : 0));

        RealignStreams (streams, at, voted);
    }

    vote.isGood = TryDecode (nibbles, vote.data);

    return vote;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::GetBit
//
//  The stream's bit for bit `at` of the field, with the stream moved by
//  `move` first.
//
////////////////////////////////////////////////////////////////////////////////

Byte SectorRecovery::GetBit (const Stream & stream, size_t at, ptrdiff_t move)
{
    ptrdiff_t  place = (ptrdiff_t) at + stream.offset + move;
    bool       isIn  = at >= stream.resumeAt && place >= 0 && place < (ptrdiff_t) stream.bits.size();



    return isIn ? stream.bits[(size_t) place] : kNoBit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::GetMajority
//
//  A tie is a 1, as a weak spot loses pulses more often than it adds them.
//  kNoBit when no stream has a bit there.
//
////////////////////////////////////////////////////////////////////////////////

Byte SectorRecovery::GetMajority (const std::vector<Stream> & streams, size_t at)
{
    int   counts[kNoBit + 1] = {};
    Byte  result             = kNoBit;



    for (const Stream & stream : streams)
    {
        if (!IsLost (stream))
        {
            counts[GetBit (stream, at)]++;
        }
    }

    if (counts[0] + counts[1] > 0)
    {
        result = counts[1] >= counts[0] ? (Byte) 1 : (Byte) 0;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::RealignStreams
//
//  Each stream that disagrees with the voted bit is compared with the bits
//  that follow in the streams with the same bit there.
//
////////////////////////////////////////////////////////////////////////////////

void SectorRecovery::RealignStreams (std::vector<Stream> & ioStreams, size_t at, Byte voted)
{
    std::array<Byte, kWindowBits + kMaxRealign + 1>  reference   = {};
    std::vector<Stream *>                            differing;
    std::vector<const Stream *>                      agreeing;



    if (voted == kNoBit)
    {
        return;
    }

    for (Stream & stream : ioStreams)
    {
        Byte  bit       = GetBit (stream, at);
        bool  isDiffer  = bit != kNoBit && bit != voted;

        stream.recent = (stream.recent << 1) | (isDiffer ? 1u : 0u);

        if (isDiffer)
        {
            differing.push_back (&stream);
        }
        else if (bit == voted && !IsLost (stream))
        {
            agreeing.push_back (&stream);
        }
    }

    if (differing.empty() || agreeing.empty())
    {
        return;
    }

    for (size_t ahead = 0; ahead < reference.size(); ahead++)
    {
        int  counts[kNoBit + 1] = {};

        for (const Stream * stream : agreeing)
        {
            counts[GetBit (*stream, at + ahead)]++;
        }

        reference[ahead] = counts[0] + counts[1] == 0 ? kNoBit : counts[1] >= counts[0] ? (Byte) 1 : (Byte) 0;
    }

    for (Stream * stream : differing)
    {
        Realign (reference, at, *stream);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::Realign
//
//  The move, up to kMaxRealign bits either way, after which the stream's
//  next kWindowBits bits match the reference best: the bits that match, plus
//  the ones that match before the first that doesn't, since a stream often
//  has another dropped bit a few bits later. A move forward passes over
//  bits the stream added. A move back is for bits it dropped, and the stream
//  has no bit until after them. A stream with one wrong bit matches best
//  where it is.
//
////////////////////////////////////////////////////////////////////////////////

void SectorRecovery::Realign (std::span<const Byte> reference, size_t at, Stream & ioStream)
{
    int  stay     = 0;
    int  best     = 0;
    int  bestMove = 0;



    auto  score = [&reference, &ioStream, at] (int move)
    {
        size_t  first   = move < 0 ? (size_t) -move : move == 0 ? 1 : 0;
        int     matches = 0;
        int     run     = 0;

        for (size_t ahead = first; ahead < first + kWindowBits; ahead++)
        {
            Byte  bit     = GetBit (ioStream, at + ahead, move);
            bool  isMatch = bit != kNoBit && bit == reference[ahead];

            run     += isMatch && run == (int) (ahead - first) ? 1 : 0;
            matches += isMatch ? 1 : 0;
        }

        return matches + run;
    };

    stay = score (0);
    best = stay + kMinGain - 1;

    for (int distance = 1; distance <= kMaxRealign; distance++)
    {
        for (int move : { distance, -distance })
        {
            int  found = score (move);

            if (found > best)
            {
                best     = found;
                bestMove = move;
            }
        }
    }

    ioStream.offset += bestMove;

    if (bestMove < 0)
    {
        ioStream.resumeAt = at + (size_t) -bestMove;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::TryDecode
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::TryDecode (std::span<const Byte> nibbles, SectorData & outData)
{
    DataFieldDecode  decode;
    bool             isGood = false;



    if (nibbles.size() < NibbleFormat::kDataNibbleCount)
    {
        return false;
    }

    DiskFieldFormat::DecodeData (DiskFieldKind::Sixteen, nibbles.first (DiskFieldFormat::kBodyLength62), nibbles[DiskFieldFormat::kBodyLength62], decode);

    isGood = decode.isChecksumGood && decode.invalidNibbles.empty();

    if (isGood)
    {
        outData = decode.bytes;
    }

    return isGood;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::FindFields
//
//  The bytes are the capture module's, with the top bit clear on a byte that
//  zero bits followed, so it is set again here. The zero bits themselves are
//  not put in the streams: a data field has them only when its bytes are out
//  of step with the disk's, and the marks are not reliable enough to place
//  them, so the vote's realignment restores them.
//
////////////////////////////////////////////////////////////////////////////////

void SectorRecovery::FindFields (std::span<const Byte> capture, int track, std::vector<CapturedField> & outFields)
{
    std::vector<Byte>  bytes (capture.begin(), capture.end());
    AddressField       current;
    AddressField       last;
    size_t             span       = 0;
    int                stride     = 1;
    size_t             at         = 0;
    bool               hasCurrent = false;
    bool               hasLast    = false;



    outFields.clear();

    for (Byte & each : bytes)
    {
        each |= kTopBit;
    }

    span   = MeasureSpan   (bytes);
    stride = MeasureStride (bytes, track, span);

    while (at + kPrologueNibbles <= bytes.size())
    {
        CapturedField  field;
        size_t         first   = at + kPrologueNibbles;
        size_t         end     = std::min (bytes.size(), first + kPassNibbles);
        bool           isFound = false;

        if (IsPrologueAt (bytes, at, NibbleFormat::kAddressProlog2) && first + kAddressNibbles <= bytes.size())
        {
            current    = ReadAddress (bytes, at, track);
            hasCurrent = true;

            if (current.isGood)
            {
                last    = current;
                hasLast = current.isOurs;
            }

            at = first + kAddressNibbles;
            continue;
        }

        if (!IsPrologueAt (bytes, at, NibbleFormat::kDataProlog2))
        {
            at++;
            continue;
        }

        if (hasCurrent && current.isGood && at - current.at <= kMaxToData)
        {
            field.sector = current.sector;
            isFound      = current.isOurs;
        }
        else
        {
            field.isByPlace = true;
            isFound         = hasLast && TryPlace (last, at, span, stride, field.sector);
        }

        if (isFound)
        {
            field.nibbles.assign (bytes.begin() + (ptrdiff_t) first, bytes.begin() + (ptrdiff_t) end);
            outFields.push_back (std::move (field));
        }

        hasCurrent = false;
        at         = first;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::IsPrologueAt
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::IsPrologueAt (std::span<const Byte> bytes, size_t at, Byte third)
{
    return at + kPrologueNibbles <= bytes.size() && bytes[at] == NibbleFormat::kProlog0 && bytes[at + 1] == NibbleFormat::kProlog1 && bytes[at + 2] == third;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::ReadAddress
//
//  The caller has checked that the prologue and its field are in the bytes.
//
////////////////////////////////////////////////////////////////////////////////

SectorRecovery::AddressField SectorRecovery::ReadAddress (std::span<const Byte> bytes, size_t at, int track)
{
    AddressField         field;
    std::array<Byte, 4>  values = {};



    for (size_t each = 0; each < values.size(); each++)
    {
        size_t  pair = at + kPrologueNibbles + 2 * each;

        values[each] = DiskFieldFormat::Decode44 (bytes[pair], bytes[pair + 1]);
    }

    field.at     = at;
    field.sector = values[2];
    field.isGood = DiskFieldFormat::ComputeAddressChecksum (values[0], values[1], values[2]) == values[3];
    field.isOurs = values[1] == track && values[2] < NibbleFormat::kSectorsPerTrack;

    return field;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::MeasureSpan
//
//  The bytes from one sector to the next: the middle one of the distances
//  between data prologues that are no more than about a sector apart.
//
////////////////////////////////////////////////////////////////////////////////

size_t SectorRecovery::MeasureSpan (std::span<const Byte> bytes)
{
    std::vector<size_t>  distances;
    size_t               previous = SIZE_MAX;
    size_t               limit    = kNominalSpan + kNominalSpan / 4;



    for (size_t at = 0; at + kPrologueNibbles <= bytes.size(); at++)
    {
        if (!IsPrologueAt (bytes, at, NibbleFormat::kDataProlog2))
        {
            continue;
        }

        if (previous != SIZE_MAX && at - previous <= limit && at - previous > NibbleFormat::kDataNibbleCount)
        {
            distances.push_back (at - previous);
        }

        previous = at;
    }

    if (distances.size() < kMinMeasured)
    {
        return kNominalSpan;
    }

    std::sort (distances.begin(), distances.end());

    return distances[distances.size() / 2];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::MeasureStride
//
//  What is added to a sector's number for the next one's around the track,
//  from the address fields one sector apart. DOS 3.3 and ProDOS
//  number them in order, a stride of 1.
//
////////////////////////////////////////////////////////////////////////////////

int SectorRecovery::MeasureStride (std::span<const Byte> bytes, int track, size_t span)
{
    std::array<int, NibbleFormat::kSectorsPerTrack>  counts  = {};
    AddressField                                     previous;
    bool                                             hasOne  = false;
    int                                              stride  = 1;



    for (size_t at = 0; at + kPrologueNibbles + kAddressNibbles <= bytes.size(); at++)
    {
        AddressField  field;

        if (!IsPrologueAt (bytes, at, NibbleFormat::kAddressProlog2))
        {
            continue;
        }

        field = ReadAddress (bytes, at, track);

        if (!field.isGood || !field.isOurs)
        {
            continue;
        }

        if (hasOne && at - previous.at <= span + span / 4)
        {
            counts[(size_t) (field.sector - previous.sector + NibbleFormat::kSectorsPerTrack) % counts.size()]++;
        }

        previous = field;
        hasOne   = true;
    }

    for (int each = 1; each < (int) counts.size(); each++)
    {
        if (counts[(size_t) each] > counts[(size_t) stride])
        {
            stride = each;
        }
    }

    return stride;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery::TryPlace
//
//  The sector of a data field at `dataAt`, by the sectors that fit between
//  the last good address field and it. False when the distance isn't within
//  a quarter of a sector of a whole number of them.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorRecovery::TryPlace (const AddressField & last, size_t dataAt, size_t span, int stride, int & outSector)
{
    size_t  distance = dataAt - last.at;
    size_t  later    = 0;
    size_t  whole    = 0;
    size_t  error    = 0;
    bool    isPlaced = distance > kAddressToData;



    if (isPlaced)
    {
        distance -= kAddressToData;
        later     = (distance + span / 2) / span;
        whole     = later * span;
        error     = distance > whole ? distance - whole : whole - distance;
        isPlaced  = later > 0 && later < (size_t) NibbleFormat::kSectorsPerTrack && error <= span / 4;
    }

    if (isPlaced)
    {
        outSector = (last.sector + (int) later * stride) % NibbleFormat::kSectorsPerTrack;
    }

    return isPlaced;
}





