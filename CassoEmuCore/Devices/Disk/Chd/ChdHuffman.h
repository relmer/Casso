#pragma once

#include "Pch.h"

class ChdBitReader;





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman
//
//  The static Huffman codes of MAME's CHD format: a code length per symbol,
//  read either as a run-length list (the compressed map's 16 codes) or
//  through a separate small Huffman code (the `huff` codec's 256), and
//  canonical codes assigned from the longest length down. A code is decoded
//  by looking up its longest length's worth of bits.
//
////////////////////////////////////////////////////////////////////////////////

class ChdHuffman
{
public:
    ChdHuffman (int codes, int maxBits);

    HRESULT   ImportTreeRle     (ChdBitReader & reader);
    HRESULT   ImportTreeHuffman (ChdBitReader & reader);
    uint32_t  DecodeOne         (ChdBitReader & reader) const;

    //  The `huff` codec: a tree for 256 byte values, then `out.size()` codes.
    static HRESULT  DecodeBytes (std::span<const Byte> in, std::span<Byte> out);

private:
    static constexpr int  kLookupBitsShift = 5;
    static constexpr int  kLookupBitsMask  = 0x1F;
    static constexpr int  kMaxCodeLength   = 32;

    HRESULT  AssignCanonicalCodes ();
    void     BuildLookup          ();

    int                     m_codes   = 0;
    int                     m_maxBits = 0;
    std::vector<Byte>       m_lengths;
    std::vector<uint32_t>   m_bits;
    std::vector<uint32_t>   m_lookup;
};
