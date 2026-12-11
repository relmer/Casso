#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Sha1Digest
//
//  SHA-1 over bytes in memory, written from FIPS 180-4, for the checksums in
//  a CHD file's header. Bytes are added in pieces and the digest taken once
//  at the end.
//
////////////////////////////////////////////////////////////////////////////////

class Sha1Digest
{
public:
    static constexpr size_t  kDigestBytes = 20;

    using Digest = std::array<Byte, kDigestBytes>;

    Sha1Digest();

    void    Append (std::span<const Byte> bytes);
    Digest  Finish ();

    static Digest  Compute (std::span<const Byte> bytes);

private:
    static constexpr size_t  kBlockBytes  = 64;
    static constexpr size_t  kLengthBytes = 8;
    static constexpr size_t  kStateWords  = 5;

    void  ProcessBlock (const Byte * block);

    std::array<uint32_t, kStateWords>  m_state  = {};
    std::array<Byte, kBlockBytes>      m_block  = {};
    size_t                             m_filled = 0;
    uint64_t                           m_total  = 0;
};
