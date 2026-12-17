#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdBitReader
//
//  Bits read most significant first, as a CHD file's compressed map and its
//  Huffman codec pack them. A read past the end has zero bits, and is
//  reported by HasOverrun, so a damaged stream is detected after it is read
//  rather than at each read.
//
////////////////////////////////////////////////////////////////////////////////

class ChdBitReader
{
public:
    static constexpr int  kMaxReadBits = 32;

    explicit ChdBitReader (std::span<const Byte> bytes) : m_bytes (bytes) {}

    uint32_t  Read       (int count);
    uint32_t  Peek       (int count) const;
    void      Skip       (int count);
    void      AlignToByte();
    bool      HasOverrun () const { return m_bit > (uint64_t) m_bytes.size() * 8; }

    //  The bytes read so far, a partial byte counted whole.
    size_t    GetBytesRead () const { return (size_t) ((m_bit + 7) / 8); }

private:
    std::span<const Byte>  m_bytes;
    uint64_t               m_bit = 0;
};
