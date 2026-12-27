#include "Pch.h"

#include "CassoLink/Session/CaptureStream.h"
#include "CassoLink/Session/CaptureMarks.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::FindRevolution
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::FindRevolution (std::span<const Byte> bytes, size_t & outLength)
{
    outLength = 0;

    for (size_t length = kMinRevolutionBytes; length + kMatchBytes <= bytes.size(); length++)
    {
        size_t  at         = 0;
        size_t  mismatches = 0;
        size_t  overlap    = bytes.size() - length;

        while (at < kMatchBytes && (bytes[at] | s_kTopBit) == (bytes[at + length] | s_kTopBit))
        {
            at++;
        }

        if (at < kMatchBytes)
        {
            continue;
        }

        for (; at < overlap; at++)
        {
            mismatches += ((bytes[at] | s_kTopBit) != (bytes[at + length] | s_kTopBit)) ? 1 : 0;
        }

        if (mismatches * s_kMismatchShare <= overlap)
        {
            outLength = length;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::IsSameChunk
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::IsSameChunk (std::span<const Byte> values, size_t from, size_t to)
{
    return std::memcmp (values.data() + from, values.data() + to, s_kChunkBytes) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::CountRepeats
//
//  The chunks from `start` that are found again `length` bytes on, or close to it.
//  outExact has the ones found exactly there.
//
////////////////////////////////////////////////////////////////////////////////

int CaptureStream::CountRepeats (std::span<const Byte> values, size_t start, size_t length, int & outChunks, int & outExact)
{
    int  found = 0;



    outChunks = 0;
    outExact  = 0;

    for (size_t at = start; at + length + s_kChunkBytes + s_kMaxSlip <= values.size(); at += s_kChunkBytes)
    {
        bool  isExact = IsSameChunk (values, at, at + length);
        bool  isFound = isExact;

        for (size_t slip = 1; slip <= s_kMaxSlip && !isFound; slip++)
        {
            isFound = IsSameChunk (values, at, at + length - slip) || IsSameChunk (values, at, at + length + slip);
        }

        outChunks++;
        outExact += isExact ? 1 : 0;
        found    += isFound ? 1 : 0;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::FindUnevenRevolution
//
//  Tracks with the same data in every sector repeat most of their chunks a
//  sector out too, so the length with the largest share of repeats is the revolution.
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::FindUnevenRevolution (std::span<const Byte> bytes, size_t & outStart, size_t & outLength)
{
    std::vector<Byte>  values (bytes.begin(), bytes.end());
    double             best = 0.0;



    outStart  = 0;
    outLength = 0;

    for (Byte & value : values)
    {
        value |= s_kTopBit;
    }

    for (size_t start = 0; start <= s_kMaxStart && best == 0.0; start += s_kChunkBytes)
    {
        for (size_t length = kMinRevolutionBytes; length <= s_kMaxTurnBytes && start + length + s_kChunkBytes <= values.size(); length++)
        {
            int     chunks = 0;
            int     exact  = 0;
            int     found  = 0;
            double  share  = 0.0;

            if (!IsSameChunk (values, start, start + length))
            {
                continue;
            }

            found = CountRepeats (values, start, length, chunks, exact);
            share = chunks >= s_kMinChunks && found * 4 >= chunks * 3 ? (double) (found + exact) / chunks : 0.0;

            if (share > best)
            {
                best      = share;
                outStart  = start;
                outLength = length;
            }
        }
    }

    return best > 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::Decode
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::Decode (std::span<const Byte> encoded, size_t count, Byte moduleVersion, std::vector<Byte> & outBytes)
{
    Predecessors  from;
    size_t        at    = 2;
    bool          valid = encoded.size() >= 2;



    outBytes.clear();

    from.length = valid ? (size_t) (encoded[0] | (encoded[1] << 8)) : 0;
    valid       = valid && DecodeValues (encoded, at, count, from, {}, outBytes) && CaptureMarks::Apply (encoded, moduleVersion, at, outBytes);

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::DecodeTurn
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::DecodeTurn (std::span<const Byte> encoded, size_t count, Byte moduleVersion, std::span<const Byte> stored, std::vector<Byte> & outBytes, size_t & outPlace)
{
    Predecessors  from;
    size_t        at    = 4;
    bool          valid = encoded.size() >= 4;



    outBytes.clear();
    outPlace = kNoPlace;

    if (valid)
    {
        from.length      = (size_t) (encoded[0] | (encoded[1] << 8));
        from.place       = (size_t) (encoded[2] | (encoded[3] << 8));
        from.storedBytes = stored.size();
        outPlace         = from.place;
    }

    valid = valid && DecodeValues (encoded, at, count, from, stored, outBytes) && CaptureMarks::Apply (encoded, moduleVersion, at, outBytes);

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::DecodeValues
//
//  The values from ioAt, until `count` are given. Where the predecessor
//  changes from the stored turn to the read, the move is cleared, as the
//  module clears it.
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::DecodeValues (std::span<const Byte> encoded, size_t & ioAt, size_t count, const Predecessors & from, std::span<const Byte> stored, std::vector<Byte> & outBytes)
{
    size_t     readFrom = from.place != kNoPlace ? GetReadPage (from.length) * kPageBytes : SIZE_MAX;
    ptrdiff_t  move     = 0;
    size_t     source   = 0;
    bool       isStored = false;
    bool       valid    = true;



    outBytes.reserve (count);

    while (valid && outBytes.size() < count && ioAt < encoded.size())
    {
        Byte    value  = encoded[ioAt++];
        Byte    token  = 0;
        size_t  copies = 0;

        if (outBytes.size() >= readFrom)
        {
            move     = 0;
            readFrom = SIZE_MAX;
        }

        if (value != s_kEscape)
        {
            outBytes.push_back (value);
            continue;
        }

        valid = ioAt < encoded.size();
        token = valid ? encoded[ioAt++] : 0;

        if (valid && token == s_kEscape)
        {
            valid = ioAt < encoded.size();

            if (valid)
            {
                move += (int8_t) encoded[ioAt++];
                valid = GetPredecessor (outBytes.size(), from, move, source, isStored);
            }
        }
        else if (valid && token < s_kRepeatToken)
        {
            copies = (size_t) token + s_kCopyBase;
            valid  = GetPredecessor (outBytes.size(), from, move, source, isStored);
            valid  = valid && (!isStored || source + copies <= stored.size());

            for (size_t each = 0; valid && each < copies; each++)
            {
                outBytes.push_back (isStored ? stored[source + each] : outBytes[source + each]);
            }
        }
        else if (valid)
        {
            valid = ioAt < encoded.size();

            if (valid)
            {
                outBytes.insert (outBytes.end(), (size_t) (token & s_kCountMask) + s_kRepeatBase, encoded[ioAt++]);
            }
        }
    }

    return valid && outBytes.size() == count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::GetPredecessor
//
//  On a page before GetReadPage, with a place in the stored turn, the
//  predecessor is the stored turn's byte at the place plus `at`, moved: when
//  the page's 256 predecessors are all in the stored turn, else none. From
//  that page on, or with no place, it is the byte a revolution earlier.
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::GetPredecessor (size_t at, const Predecessors & from, ptrdiff_t move, size_t & outAt, bool & outStored)
{
    size_t     page     = at / kPageBytes;
    bool       isStored = from.place != kNoPlace && page < GetReadPage (from.length);
    ptrdiff_t  base     = (ptrdiff_t) (from.place + page * kPageBytes) + move;
    bool       valid    = false;



    outAt     = 0;
    outStored = isStored;

    if (isStored)
    {
        valid = base >= 0 && (size_t) base + kPageBytes <= from.storedBytes;
        outAt = valid ? (size_t) base + at % kPageBytes : 0;
    }
    else
    {
        valid = GetPredecessor (at, from.length, move, outAt);
    }

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::GetPredecessor
//
//  The byte `length` bytes before `at`, moved by `move`. False when the read
//  has no revolution, or the place is before the read's first byte or not
//  before `at`.
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::GetPredecessor (size_t at, size_t length, ptrdiff_t move, size_t & outAt)
{
    ptrdiff_t  place = (ptrdiff_t) at - (ptrdiff_t) length + move;
    bool       valid = length > 0 && place >= 0 && place < (ptrdiff_t) at;



    outAt = valid ? (size_t) place : 0;

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::GetReadPage
//
////////////////////////////////////////////////////////////////////////////////

size_t CaptureStream::GetReadPage (size_t length)
{
    return length == 0 ? SIZE_MAX / kPageBytes : length / kPageBytes + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::BuildRevolution
//
////////////////////////////////////////////////////////////////////////////////

void CaptureStream::BuildRevolution (std::span<const Byte> bytes, size_t length, std::vector<uint8_t> & outBits)
{
    outBits.clear();

    for (size_t at = 0; at < length && at < bytes.size(); at++)
    {
        AppendByte (bytes, at, length, outBits);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::AppendByte
//
////////////////////////////////////////////////////////////////////////////////

void CaptureStream::AppendByte (std::span<const Byte> bytes, size_t at, size_t length, std::vector<uint8_t> & ioBits)
{
    Byte  value = bytes[at] | s_kTopBit;
    bool  sync  = IsSync (bytes[at]) && (at + length >= bytes.size() || IsSync (bytes[at + length]));



    for (int bit = 7; bit >= 0; bit--)
    {
        ioBits.push_back ((uint8_t) ((value >> bit) & 1));
    }

    if (sync)
    {
        ioBits.push_back (0);
        ioBits.push_back (0);
    }
}