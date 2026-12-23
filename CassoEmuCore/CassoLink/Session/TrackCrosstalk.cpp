#include "Pch.h"

#include "CassoLink/Session/TrackCrosstalk.h"
#include "Devices/Disk/DiskFieldFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::IsReadOf
//
//  A read of the track has its address fields (HaveFields) and most of its
//  bits, with fewer than kMostOtherBits in a row that the track doesn't
//  have. The other way around, the read's longest noise is allowed for. That
//  check is for a half track formatted with the track's address fields and
//  empty sectors: the track can have all of its bits, in its empty sectors,
//  and data that it doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackCrosstalk::IsReadOf (std::span<const uint8_t> position, std::span<const uint8_t> whole, double & outShare)
{
    std::vector<Field>  mine;
    std::vector<Field>  theirs;
    std::vector<Byte>   noise;
    Match               match;
    Match               missing;
    bool                isRead  = false;



    outShare = 0.0;

    if (position.size() < kWindowBits || whole.size() < kWindowBits)
    {
        return false;
    }

    ListFields (position, mine);
    ListFields (whole, theirs);

    if (!HaveFields (mine, theirs))
    {
        return false;
    }

    noise   = FindNoise (position);
    match   = FindBits (position, noise, ListWindows (whole));
    missing = FindBits (whole, FindNoise (whole), ListWindows (position));

    isRead   = match.share >= kLeastShare && match.longest < kMostOtherBits && missing.longest < kMostOtherBits + GetLongest (noise);
    outShare = isRead ? match.share : 0.0;

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::HaveFields
//
//  Whether a position has kLeastFields or more of a track's address fields
//  and at least one in kFieldShare of them, and no more than kMostOthers that
//  the track doesn't have, their checksums right. An address field is
//  compared by its nibbles, as Ultima IV's checksums are never right. A
//  sector that decodes must be in the track too, with the same data.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackCrosstalk::HaveFields (const std::vector<Field> & position, const std::vector<Field> & whole)
{
    size_t  shared = 0;
    size_t  others = 0;



    for (const Field & field : position)
    {
        bool  hasHeader = std::any_of (whole.begin(), whole.end(), [&field] (const Field & each) { return each.header == field.header; });
        bool  hasData   = std::any_of (whole.begin(), whole.end(), [&field] (const Field & each) { return each.header == field.header && each.data == field.data; });

        if (!field.data.empty() && !hasData)
        {
            return false;
        }

        shared += hasHeader ? 1 : 0;
        others += (field.isGood && !hasHeader) ? 1 : 0;
    }

    return shared >= kLeastFields && shared * kFieldShare >= whole.size() && others <= kMostOthers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::ListFields
//
//  The address fields that start in one turn of a stream, 16-sector,
//  13-sector and RDOS's. The bits are framed as a drive's latch does, each
//  byte from the first one bit after the byte before, for kTurns turns, and
//  the fields are those of the middle one, so a field across the end of the
//  turn is whole and the framing has settled.
//
////////////////////////////////////////////////////////////////////////////////

void TrackCrosstalk::ListFields (std::span<const uint8_t> bits, std::vector<Field> & outFields)
{
    std::vector<Byte>    bytes;
    std::vector<size_t>  starts;     // each byte's first bit
    Byte                 value = 0;
    size_t               count = bits.size();



    outFields.clear();

    for (size_t at = 0; at < count * kTurns; at++)
    {
        value = (Byte) ((value << 1) | bits[at % count]);

        if ((value & kWholeByte) != 0)
        {
            bytes.push_back (value);
            starts.push_back (at + 1 - CHAR_BIT);
            value = 0;
        }
    }

    for (size_t at = 0; at + kHeaderBytes <= bytes.size(); at++)
    {
        auto   isAt = [&bytes, at] (const Byte (&prolog)[kPrologBytes]) { return std::equal (std::begin (prolog), std::end (prolog), bytes.begin() + (ptrdiff_t) at); };
        bool   is13 = isAt (kProlog13) || isAt (kPrologRdos);
        Field  field;
        Byte   sum  = 0;

        if (starts[at] < count || starts[at] >= 2 * count || !(is13 || isAt (kProlog16)))
        {
            continue;
        }

        field.header.assign (bytes.begin() + (ptrdiff_t) at, bytes.begin() + (ptrdiff_t) (at + kHeaderBytes));

        for (size_t nibble = kPrologBytes; nibble < kHeaderBytes; nibble += 2)
        {
            sum ^= DiskFieldFormat::Decode44 (field.header[nibble], field.header[nibble + 1]);
        }

        field.isGood = sum == 0;

        if (field.isGood)
        {
            ReadData (bytes, at + kHeaderBytes, is13, field.data);
        }

        outFields.push_back (std::move (field));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::ReadData
//
//  The nibbles of the data field after an address field's values, which end
//  at `at`, and its checksum nibble. Empty when no D5 AA AD starts within
//  kDataWithin bytes or the field doesn't decode with a right checksum.
//
////////////////////////////////////////////////////////////////////////////////

void TrackCrosstalk::ReadData (std::span<const Byte> bytes, size_t at, bool isThirteen, std::vector<Byte> & outData)
{
    DiskFieldKind    kind  = isThirteen ? DiskFieldKind::Thirteen : DiskFieldKind::Sixteen;
    size_t           body  = (size_t) DiskFieldFormat::GetBodyLength (kind);
    size_t           end   = std::min (bytes.size(), at + kDataWithin + kPrologBytes);
    auto             found = std::search (bytes.begin() + (ptrdiff_t) std::min (at, end), bytes.begin() + (ptrdiff_t) end, std::begin (kPrologData), std::end (kPrologData));
    size_t           first = (size_t) (found - bytes.begin()) + kPrologBytes;
    DataFieldDecode  decode;



    outData.clear();

    if (found == bytes.begin() + (ptrdiff_t) end || first + body + 1 > bytes.size())
    {
        return;
    }

    DiskFieldFormat::DecodeData (kind, bytes.subspan (first, body), bytes[first + body], decode);

    if (decode.isChecksumGood && decode.invalidNibbles.empty())
    {
        outData.assign (bytes.begin() + (ptrdiff_t) first, bytes.begin() + (ptrdiff_t) (first + body + 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::ListWindows
//
//  The kWindowBits bits from each bit of a stream, which wraps past its end,
//  sorted.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint64_t> TrackCrosstalk::ListWindows (std::span<const uint8_t> bits)
{
    std::vector<uint64_t>  windows;
    uint64_t               window = 0;



    for (size_t at = 0; at < bits.size() + kWindowBits - 1; at++)
    {
        window = (window << 1) | bits[at % bits.size()];

        if (at + 1 >= kWindowBits)
        {
            windows.push_back (window);
        }
    }

    std::sort (windows.begin(), windows.end());

    return windows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::FindNoise
//
//  Whether each bit of a stream is in a run of kNoiseZeros zero bits or more,
//  which a stream has where the drive reads noise: 1 for one that is. The
//  marks in this class are bytes, as each element of a std::vector<bool>
//  takes several calls in a Debug build.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> TrackCrosstalk::FindNoise (std::span<const uint8_t> bits)
{
    std::vector<Byte>  noise (bits.size(), 0);
    size_t             zeros = 0;



    for (size_t at = 0; at < 2 * bits.size(); at++)
    {
        zeros = bits[at % bits.size()] == 0 ? std::min (zeros + 1, bits.size()) : 0;

        for (size_t back = 0; zeros >= kNoiseZeros && back < (zeros == kNoiseZeros ? zeros : 1); back++)
        {
            noise[(at - back) % bits.size()] = 1;
        }
    }

    return noise;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::GetLongest
//
//  The most bits marked in a row, across the stream's end too.
//
////////////////////////////////////////////////////////////////////////////////

size_t TrackCrosstalk::GetLongest (const std::vector<Byte> & marked)
{
    const Byte  * marks   = marked.data();
    size_t        count   = marked.size();
    size_t        longest = 0;
    size_t        run     = 0;



    for (size_t at = 0; at < 2 * count; at++)
    {
        run     = marks[at % count] != 0 ? run + 1 : 0;
        longest = run > longest ? run : longest;
    }

    return std::min (longest, count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::FindBits
//
//  The bits of a stream, other than its noise, that are in kWindowBits bits
//  in a row that another stream has anywhere.
//
////////////////////////////////////////////////////////////////////////////////

TrackCrosstalk::Match TrackCrosstalk::FindBits (std::span<const uint8_t> bits, const std::vector<Byte> & noise, const std::vector<uint64_t> & windows)
{
    size_t             count  = bits.size();
    std::vector<Byte>  starts (count, 0);         // a window the other stream has starts at the bit
    std::vector<Byte>  others (count, 0);         // neither noise nor found
    uint64_t           window = 0;
    size_t             left   = 0;                // the bits left of the last window found
    size_t             live   = 0;
    size_t             found  = 0;
    Match              match;



    for (size_t at = 0; at < count + kWindowBits - 1; at++)
    {
        window = (window << 1) | bits[at % count];

        if (at + 1 >= kWindowBits)
        {
            starts[at + 1 - kWindowBits] = HasWindow (windows, window) ? 1 : 0;
        }
    }

    //  The first turn is for a window across the stream's end.
    for (size_t at = 0; at < 2 * count; at++)
    {
        size_t  bit     = at % count;
        bool    isFound = false;

        left    = starts[bit] != 0 ? kWindowBits : left;
        isFound = left > 0;
        left   -= isFound ? 1 : 0;

        if (at >= count && noise[bit] == 0)
        {
            live++;
            found       += isFound ? 1 : 0;
            others[bit]  = isFound ? 0 : 1;
        }
    }

    match.share   = live == 0 ? 0.0 : (double) found / (double) live;
    match.longest = GetLongest (others);

    return match;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk::HasWindow
//
//  Whether sorted windows contain one, by a binary search. It is called for
//  each bit of a stream, and std::binary_search makes several calls for each
//  step in a Debug build.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackCrosstalk::HasWindow (const std::vector<uint64_t> & windows, uint64_t window)
{
    const uint64_t  * sorted = windows.data();
    size_t            count  = windows.size();
    size_t            low    = 0;
    size_t            high   = count;



    while (low < high)
    {
        size_t  middle = low + (high - low) / 2;

        if (sorted[middle] < window)
        {
            low = middle + 1;
        }
        else
        {
            high = middle;
        }
    }

    return low < count && sorted[low] == window;
}
