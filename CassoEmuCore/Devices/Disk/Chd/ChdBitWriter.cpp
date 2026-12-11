#include "Pch.h"

#include "Devices/Disk/Chd/ChdBitWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitWriter::Write
//
//  The low `count` bits of `value`, the highest first. `m_used` is the bits
//  of the last byte already written.
//
////////////////////////////////////////////////////////////////////////////////

void ChdBitWriter::Write (uint32_t value, int count)
{
    constexpr int  kByteBits = 8;



    for (int i = count - 1; i >= 0; i--)
    {
        if (m_used == 0)
        {
            m_bytes.push_back (0);
        }

        m_bytes.back() |= (Byte) (((value >> i) & 1) << (kByteBits - 1 - m_used));
        m_used           = (m_used + 1) % kByteBits;
    }
}
