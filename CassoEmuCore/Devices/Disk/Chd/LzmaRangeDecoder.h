#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaRangeDecoder
//
//  LZMA's range decoder, from the LZMA format specification: bits decoded
//  against 11-bit probabilities that adapt after each bit, bits of even
//  odds, and trees of probabilities for numbers of several bits. A read past
//  the end of the input reads zeros and is reported by HasOverrun.
//
////////////////////////////////////////////////////////////////////////////////

class LzmaRangeDecoder
{
public:
    static constexpr int       kProbBits = 11;
    static constexpr uint16_t  kProbInit = 1 << (kProbBits - 1);

    explicit LzmaRangeDecoder (std::span<const Byte> in) : m_in (in) {}

    //  The first byte is 0, and the next four start the code.
    HRESULT   Init               ();

    uint32_t  DecodeBit          (uint16_t & prob);
    uint32_t  DecodeDirect       (int count);
    uint32_t  DecodeTree         (uint16_t * probs, int bits);
    uint32_t  DecodeReverseTree  (uint16_t * probs, int bits);

    bool      HasOverrun         () const { return m_isOverrun; }

private:
    static constexpr int       kMoveBits = 5;
    static constexpr uint32_t  kTopValue = 1u << 24;
    static constexpr int       kByteBits = 8;

    Byte  ReadByte  ();
    void  Normalize ();

    std::span<const Byte>  m_in;
    size_t                 m_at        = 0;
    uint32_t               m_range     = 0xFFFFFFFFu;
    uint32_t               m_code      = 0;
    bool                   m_isOverrun = false;
};
