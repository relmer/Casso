#pragma once

#include "Pch.h"

struct RawWriteTrack;
class  RawWriteStream;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteBitMatch
//
//  Finds a stream's bytes in the tracks beside it, by their bits. Bits are
//  compared rather than bytes because one misread bit moves the framing of
//  every byte after it up to the next sync bytes.
//
//  A byte is found when it is in a kWindowBits-bit stretch that is also in one
//  of the tracks added. So a misread bit costs the bytes within a window of
//  it, and no more.
//
////////////////////////////////////////////////////////////////////////////////

class RawWriteBitMatch
{
public:
    static constexpr size_t  kWindowBits = 64;

    //  Adds a track to look in. A stream is one turn, so a stretch that wraps
    //  past its end is found too.
    void  Add            (const RawWriteStream & track);

    //  Whether each byte of a stream is readable and isn't in a track added.
    void  FindUnmatched  (const RawWriteStream & stream, std::vector<bool> & outUnmatched);

    //  Whether a byte is one a drive can read reliably: its top bit is set,
    //  and no more than kMaxZeroRun zero bits in a row are in it or after it.
    static bool  IsReadable (const RawWriteStream & stream, size_t at);

private:
    static constexpr size_t  kMaxZeroRun = 2;
    static constexpr Byte    kTopBit     = 0x80;

    //  The kWindowBits bits from each bit of a stream.
    static void  ListWindows (const RawWriteStream & stream, std::vector<uint64_t> & outWindows);

    std::vector<uint64_t>  m_windows;
    bool                   m_isSorted = true;
};
