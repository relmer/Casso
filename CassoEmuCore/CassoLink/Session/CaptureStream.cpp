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
//  CaptureStream::Decode
//
////////////////////////////////////////////////////////////////////////////////

bool CaptureStream::Decode (std::span<const Byte> encoded, size_t count, Byte moduleVersion, std::vector<Byte> & outBytes)
{
    size_t     at       = 2;
    size_t     distance = 0;
    ptrdiff_t  move     = 0;
    size_t     from     = 0;
    bool       valid    = encoded.size() >= 2;



    outBytes.clear();
    outBytes.reserve (count);

    distance = valid ? (size_t) (encoded[0] | (encoded[1] << 8)) : 0;

    while (valid && outBytes.size() < count && at < encoded.size())
    {
        Byte  value = encoded[at++];
        Byte  token = 0;

        if (value != s_kEscape)
        {
            outBytes.push_back (value);
            continue;
        }

        valid = at < encoded.size();
        token = valid ? encoded[at++] : 0;

        if (valid && token == s_kEscape)
        {
            valid = at < encoded.size();

            if (valid)
            {
                move += (int8_t) encoded[at++];
                valid = GetPredecessor (outBytes.size(), distance, move, from);
            }
        }
        else if (valid && token < s_kRepeatToken)
        {
            valid = GetPredecessor (outBytes.size(), distance, move, from);

            for (size_t each = 0; valid && each < (size_t) token + s_kCopyBase; each++)
            {
                outBytes.push_back (outBytes[from + each]);
            }
        }
        else if (valid)
        {
            valid = at < encoded.size();

            if (valid)
            {
                outBytes.insert (outBytes.end(), (size_t) (token & s_kCountMask) + s_kRepeatBase, encoded[at++]);
            }
        }
    }

    valid = valid && outBytes.size() == count && CaptureMarks::Apply (encoded, moduleVersion, at, outBytes);

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream::GetPredecessor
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