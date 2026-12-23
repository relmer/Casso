#include "Pch.h"

#include "CassoLink/Session/RawWriteBitMatch.h"
#include "CassoLink/Session/RawWriteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteBitMatch::Add
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteBitMatch::Add (const RawWriteStream & track)
{
    std::vector<uint64_t>  windows;



    ListWindows (track, windows);

    m_windows.insert (m_windows.end(), windows.begin(), windows.end());
    m_isSorted = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteBitMatch::FindUnmatched
//
//  Only the windows that start at a byte are looked up, since a window is
//  several bytes long.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteBitMatch::FindUnmatched (const RawWriteStream & stream, std::vector<bool> & outUnmatched)
{
    std::vector<uint64_t>  windows;
    std::vector<bool>      found (stream.values.size(), false);
    size_t                 count = stream.values.size();
    size_t                 cell  = 0;



    if (!m_isSorted)
    {
        std::ranges::sort (m_windows);
        m_isSorted = true;
    }

    ListWindows (stream, windows);
    outUnmatched.assign (count, false);

    for (size_t at = 0; at < count && !windows.empty(); at++)
    {
        size_t  covered = 0;

        if (std::ranges::binary_search (m_windows, windows[cell]))
        {
            for (size_t next = at; covered < kWindowBits; next = (next + 1) % count)
            {
                found[next]  = true;
                covered     += RawWriteStream::kBitsPerByte + stream.zeros[next];
            }
        }

        cell += RawWriteStream::kBitsPerByte + stream.zeros[at];
    }

    for (size_t at = 0; at < count; at++)
    {
        outUnmatched[at] = !found[at] && IsReadable (stream, at);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteBitMatch::IsReadable
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteBitMatch::IsReadable (const RawWriteStream & stream, size_t at)
{
    Byte    value = stream.values[at];
    size_t  run   = 0;
    size_t  most  = stream.zeros[at];



    for (size_t bit = 0; bit < RawWriteStream::kBitsPerByte; bit++)
    {
        run  = (value & (kTopBit >> bit)) == 0 ? run + 1 : 0;
        most = std::max (most, run);
    }

    return (value & kTopBit) != 0 && most <= kMaxZeroRun;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteBitMatch::ListWindows
//
//  None for a stream shorter than a window.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteBitMatch::ListWindows (const RawWriteStream & stream, std::vector<uint64_t> & outWindows)
{
    std::vector<uint8_t>  bits;
    uint64_t              window = 0;



    outWindows.clear();
    stream.ToBits (bits);

    if (bits.size() < kWindowBits)
    {
        return;
    }

    for (size_t at = 0; at < kWindowBits - 1; at++)
    {
        window = (window << 1) | bits[at];
    }

    outWindows.reserve (bits.size());

    for (size_t at = 0; at < bits.size(); at++)
    {
        window = (window << 1) | bits[(at + kWindowBits - 1) % bits.size()];
        outWindows.push_back (window);
    }
}





