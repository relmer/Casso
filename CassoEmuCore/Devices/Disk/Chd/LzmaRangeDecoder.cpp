#include "Pch.h"

#include "Devices/Disk/Chd/LzmaRangeDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::ReadByte
//
////////////////////////////////////////////////////////////////////////////////

Byte LzmaRangeDecoder::ReadByte()
{
    if (m_at >= m_in.size())
    {
        m_isOverrun = true;
        return 0;
    }

    return m_in[m_at++];
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::Init
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LzmaRangeDecoder::Init()
{
    constexpr int  kCodeBytes = 4;



    HRESULT  hr      = S_OK;
    Byte     first   = ReadByte();
    bool     isFirst = first == 0;



    CBREx (isFirst, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (int i = 0; i < kCodeBytes; i++)
    {
        m_code = (m_code << kByteBits) | ReadByte();
    }

    CBREx (m_code != m_range, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::Normalize
//
////////////////////////////////////////////////////////////////////////////////

void LzmaRangeDecoder::Normalize()
{
    if (m_range < kTopValue)
    {
        m_range <<= kByteBits;
        m_code    = (m_code << kByteBits) | ReadByte();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::DecodeBit
//
//  The range splits at the probability of a 0; the probability moves a
//  32nd of the way toward the bit decoded.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LzmaRangeDecoder::DecodeBit (uint16_t & prob)
{
    constexpr uint32_t  kProbMax = 1u << kProbBits;



    uint32_t  bound = (m_range >> kProbBits) * prob;
    uint32_t  bit   = 0;



    if (m_code < bound)
    {
        m_range  = bound;
        prob    += (uint16_t) ((kProbMax - prob) >> kMoveBits);
    }
    else
    {
        m_range -= bound;
        m_code  -= bound;
        prob    -= (uint16_t) (prob >> kMoveBits);
        bit      = 1;
    }

    Normalize();

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::DecodeDirect
//
//  Bits of even odds, most significant first.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LzmaRangeDecoder::DecodeDirect (int count)
{
    uint32_t  value = 0;



    for (int i = 0; i < count; i++)
    {
        uint32_t  bit = 0;

        m_range >>= 1;

        if (m_code >= m_range)
        {
            m_code -= m_range;
            bit     = 1;
        }

        value = (value << 1) | bit;

        Normalize();
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::DecodeTree
//
//  A number of `bits` bits, most significant first, each bit's probability
//  chosen by the bits before it.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LzmaRangeDecoder::DecodeTree (uint16_t * probs, int bits)
{
    uint32_t  m = 1;



    for (int i = 0; i < bits; i++)
    {
        m = (m << 1) + DecodeBit (probs[m]);
    }

    return m - (1u << bits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder::DecodeReverseTree
//
//  As DecodeTree, least significant bit first.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LzmaRangeDecoder::DecodeReverseTree (uint16_t * probs, int bits)
{
    uint32_t  m     = 1;
    uint32_t  value = 0;



    for (int i = 0; i < bits; i++)
    {
        uint32_t  bit = DecodeBit (probs[m]);

        m      = (m << 1) + bit;
        value |= bit << i;
    }

    return value;
}
