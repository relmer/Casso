#include "Pch.h"

#include "Devices/Disk/Chd/ChdBitReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitReader::Peek
//
//  The next `count` bits, the first in the highest place, without moving
//  past them.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ChdBitReader::Peek (int count) const
{
    constexpr int     kByteBits   = 8;
    constexpr size_t  kWindowSize = sizeof (uint64_t);



    uint64_t  window = 0;
    size_t    first  = (size_t) (m_bit / kByteBits);
    int       offset = (int) (m_bit % kByteBits);



    if (count == 0)
    {
        return 0;
    }

    //  Eight bytes from the one the next bit is in, zeros past the end: at
    //  most 7 bits of offset and a 32-bit read.
    for (size_t i = 0; i < kWindowSize; i++)
    {
        size_t  at = first + i;

        window = (window << kByteBits) | ((at < m_bytes.size()) ? m_bytes[at] : 0);
    }

    return (uint32_t) ((window << offset) >> (kWindowSize * kByteBits - (size_t) count));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitReader::Skip
//
////////////////////////////////////////////////////////////////////////////////

void ChdBitReader::Skip (int count)
{
    m_bit += (uint64_t) count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitReader::AlignToByte
//
////////////////////////////////////////////////////////////////////////////////

void ChdBitReader::AlignToByte()
{
    constexpr uint64_t  kByteBits = 8;



    m_bit = (m_bit + kByteBits - 1) / kByteBits * kByteBits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitReader::Read
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ChdBitReader::Read (int count)
{
    uint32_t  value = Peek (count);



    Skip (count);

    return value;
}
