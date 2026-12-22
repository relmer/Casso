#include "Pch.h"

#include "Devices/Disk/Chd/Sha1Digest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SHA-1's initial hash value and round constants, from FIPS 180-4.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr uint32_t  s_kInitialState[] =
{
    0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u,
};

static constexpr uint32_t  s_kRoundConstants[] =
{
    0x5A827999u, 0x6ED9EBA1u, 0x8F1BBCDCu, 0xCA62C1D6u,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Sha1Digest::Sha1Digest
//
////////////////////////////////////////////////////////////////////////////////

Sha1Digest::Sha1Digest()
{
    std::copy (std::begin (s_kInitialState), std::end (s_kInitialState), m_state.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sha1Digest::Compute
//
////////////////////////////////////////////////////////////////////////////////

Sha1Digest::Digest Sha1Digest::Compute (std::span<const Byte> bytes)
{
    Sha1Digest  digest;



    digest.Append (bytes);

    return digest.Finish();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sha1Digest::Append
//
////////////////////////////////////////////////////////////////////////////////

void Sha1Digest::Append (std::span<const Byte> bytes)
{
    size_t  at = 0;



    m_total += bytes.size();

    while (at < bytes.size())
    {
        size_t  take = std::min (kBlockBytes - m_filled, bytes.size() - at);

        std::copy (bytes.begin() + (ptrdiff_t) at, bytes.begin() + (ptrdiff_t) (at + take), m_block.begin() + (ptrdiff_t) m_filled);

        m_filled += take;
        at       += take;

        if (m_filled == kBlockBytes)
        {
            ProcessBlock (m_block.data());
            m_filled = 0;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sha1Digest::Finish
//
//  A 1 bit, zeros to 8 bytes short of a block, then the length in bits,
//  big-endian.
//
////////////////////////////////////////////////////////////////////////////////

Sha1Digest::Digest Sha1Digest::Finish()
{
    constexpr Byte  kEndMarker = 0x80;
    constexpr int   kByteBits  = 8;



    uint64_t  bits = m_total * kByteBits;
    Digest    out  = {};



    m_block[m_filled++] = kEndMarker;

    if (m_filled > kBlockBytes - kLengthBytes)
    {
        std::fill (m_block.begin() + (ptrdiff_t) m_filled, m_block.end(), (Byte) 0);
        ProcessBlock (m_block.data());
        m_filled = 0;
    }

    std::fill (m_block.begin() + (ptrdiff_t) m_filled, m_block.end(), (Byte) 0);

    for (size_t i = 0; i < kLengthBytes; i++)
    {
        m_block[kBlockBytes - 1 - i] = (Byte) (bits >> (i * kByteBits));
    }

    ProcessBlock (m_block.data());

    for (size_t i = 0; i < kDigestBytes; i++)
    {
        out[i] = (Byte) (m_state[i / 4] >> ((3 - i % 4) * kByteBits));
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sha1Digest::ProcessBlock
//
////////////////////////////////////////////////////////////////////////////////

void Sha1Digest::ProcessBlock (const Byte * block)
{
    constexpr size_t  kRounds      = 80;
    constexpr size_t  kBlockWords  = 16;
    constexpr size_t  kRoundsInSet = 20;



    std::array<uint32_t, kRounds>  w = {};
    uint32_t                       a = m_state[0];
    uint32_t                       b = m_state[1];
    uint32_t                       c = m_state[2];
    uint32_t                       d = m_state[3];
    uint32_t                       e = m_state[4];



    for (size_t t = 0; t < kBlockWords; t++)
    {
        w[t] = ((uint32_t) block[t * 4] << 24) | ((uint32_t) block[t * 4 + 1] << 16) | ((uint32_t) block[t * 4 + 2] << 8) | (uint32_t) block[t * 4 + 3];
    }

    for (size_t t = kBlockWords; t < kRounds; t++)
    {
        w[t] = _rotl (w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16], 1);
    }

    for (size_t t = 0; t < kRounds; t++)
    {
        size_t    set  = t / kRoundsInSet;
        uint32_t  f    = (set == 0) ? ((b & c) | (~b & d))
                       : (set == 2) ? ((b & c) | (b & d) | (c & d))
                                    : (b ^ c ^ d);
        uint32_t  temp = _rotl (a, 5) + f + e + s_kRoundConstants[set] + w[t];

        e = d;
        d = c;
        c = _rotl (b, 30);
        b = a;
        a = temp;
    }

    m_state[0] += a;
    m_state[1] += b;
    m_state[2] += c;
    m_state[3] += d;
    m_state[4] += e;
}
