#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Md5
//
//  MD5 as RFC 1321 defines it, over bytes in memory. DWARF 5 records an MD5
//  for each source file in the line program's file table, and the debugger
//  hashes a candidate file to tell whether it is the one the program was
//  compiled from.
//
//  THE TEXT HASH NORMALIZES LINE ENDINGS FIRST, as Sha1 does, so a file
//  checked out with Windows line endings matches a hash taken over Unix ones.
//
//  For identifying files, not for security.
//
////////////////////////////////////////////////////////////////////////////////

class Md5
{
public:
    static constexpr size_t  kDigestBytes = 16;

    using Digest = std::array<uint8_t, kDigestBytes>;

    static Digest       Compute        (std::span<const uint8_t> bytes);
    static std::string  ToHex          (const Digest & digest);

    //  Thirty-two lowercase hex digits for text with its line endings
    //  normalized.
    static std::string  ComputeTextHex (std::string_view text);

private:
    static constexpr size_t  kBlockBytes = 64;
    static constexpr size_t  kRoundCount = 64;

    using State = std::array<uint32_t, 4>;

    static void      ProcessBlock (const uint8_t * block, State & state);
    static uint32_t  RotateLeft   (uint32_t value, int bits);
};
