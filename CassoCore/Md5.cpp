#include "Pch.h"

#include "Md5.h"
#include "Sha1.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Md5::RotateLeft
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Md5::RotateLeft (uint32_t value, int bits)
{
    return (value << bits) | (value >> (32 - bits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Md5::ProcessBlock
//
//  One 512-bit block of sixteen little-endian words, then sixty-four rounds in
//  four groups of sixteen. Round i adds floor (2^32 * abs (sin (i + 1))), and
//  each group rotates by its own four amounts in turn.
//
////////////////////////////////////////////////////////////////////////////////

void Md5::ProcessBlock (const uint8_t * block, State & state)
{
    static constexpr int               kRotate[4][4]  = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
    static constexpr size_t            kIndexStart[4] = { 0, 1, 5, 0 };
    static constexpr size_t            kIndexStep[4]  = { 1, 5, 3, 7 };
    static constexpr double            kTwoTo32       = 4294967296.0;
    static constexpr size_t            kGroupRounds   = 16;
    static constexpr size_t            kGroupRotates  = 4;
    static constexpr size_t            kWordCount     = 16;
    static constexpr size_t            kWordBytes     = 4;
    static constexpr int               kByte1Shift    = 8;
    static constexpr int               kByte2Shift    = 16;
    static constexpr int               kByte3Shift    = 24;
    std::array<uint32_t, kWordCount>   words          = {};
    uint32_t                           a              = state[0];
    uint32_t                           b              = state[1];
    uint32_t                           c              = state[2];
    uint32_t                           d              = state[3];



    for (size_t i = 0; i < kWordCount; i++)
    {
        words[i] = (uint32_t) block[i * kWordBytes]                      | ((uint32_t) block[i * kWordBytes + 1] << kByte1Shift) |
                   ((uint32_t) block[i * kWordBytes + 2] << kByte2Shift) | ((uint32_t) block[i * kWordBytes + 3] << kByte3Shift);
    }

    for (size_t i = 0; i < kRoundCount; i++)
    {
        uint32_t  f     = 0;
        size_t    group = i / kGroupRounds;
        size_t    index = (kIndexStart[group] + kIndexStep[group] * i) % kWordCount;
        uint32_t  k     = (uint32_t) (long long) (std::fabs (std::sin ((double) (i + 1))) * kTwoTo32);



        switch (group)
        {
        case 0:   f = (b & c) | (~b & d);  break;
        case 1:   f = (d & b) | (~d & c);  break;
        case 2:   f = b ^ c ^ d;           break;
        default:  f = c ^ (b | ~d);        break;
        }

        f = f + a + k + words[index];
        a = d;
        d = c;
        c = b;
        b = b + RotateLeft (f, kRotate[group][i % kGroupRotates]);
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Md5::Compute
//
//  Whole blocks straight from the input, then the tail padded: a 1 bit, zeros,
//  and the message length in bits as a 64-bit little-endian number.
//
////////////////////////////////////////////////////////////////////////////////

Md5::Digest Md5::Compute (std::span<const uint8_t> bytes)
{
    static constexpr uint8_t              kPadMarker   = 0x80;
    static constexpr size_t               kLengthBytes = 8;
    State                                 state        = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 };
    size_t                                whole        = (bytes.size() / kBlockBytes) * kBlockBytes;
    uint64_t                              bitLength    = (uint64_t) bytes.size() * 8;
    std::array<uint8_t, kBlockBytes * 2>  tail         = {};
    size_t                                tailLength   = bytes.size() - whole;
    size_t                                tailBlocks   = (tailLength + 1 + kLengthBytes > kBlockBytes) ? 2 : 1;
    Digest                                digest       = {};



    for (size_t at = 0; at < whole; at += kBlockBytes)
    {
        ProcessBlock (bytes.data() + at, state);
    }

    std::copy (bytes.begin() + (ptrdiff_t) whole, bytes.end(), tail.begin());
    tail[tailLength] = kPadMarker;

    for (size_t i = 0; i < kLengthBytes; i++)
    {
        tail[(tailBlocks - 1) * kBlockBytes + kBlockBytes - kLengthBytes + i] = (uint8_t) (bitLength >> (i * 8));
    }

    for (size_t block = 0; block < tailBlocks; block++)
    {
        ProcessBlock (tail.data() + block * kBlockBytes, state);
    }

    for (size_t i = 0; i < kDigestBytes; i++)
    {
        digest[i] = (uint8_t) (state[i / 4] >> ((i % 4) * 8));
    }

    return digest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Md5::ToHex
//
////////////////////////////////////////////////////////////////////////////////

std::string Md5::ToHex (const Digest & digest)
{
    static constexpr char  kDigits[] = "0123456789abcdef";
    std::string            text;



    for (uint8_t value : digest)
    {
        text += kDigits[value >> 4];
        text += kDigits[value & 0x0F];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Md5::ComputeTextHex
//
////////////////////////////////////////////////////////////////////////////////

std::string Md5::ComputeTextHex (std::string_view text)
{
    std::string  normalized = Sha1::NormalizeLineEndings (text);



    return ToHex (Compute (std::span<const uint8_t> ((const uint8_t *) normalized.data(), normalized.size())));
}
