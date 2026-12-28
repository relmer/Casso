#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame
//
//  An XMODEM block as it is on the line: SOH and 128 bytes, or STX and 1,024,
//  after the block's number and its complement, with a checksum of one byte or
//  a CRC of two at the end.
//
////////////////////////////////////////////////////////////////////////////////

class XmodemFrame
{
public:
    static constexpr Byte  kSoh = 0x01;
    static constexpr Byte  kStx = 0x02;

    static bool    IsStart    (Byte value) { return value == kSoh || value == kStx; }

    //  Whether the bytes are the start of a block, or all of one. `isWhole`
    //  is set once the last of its bytes is there; `isCrc` is what the blocks
    //  before it had, for one with neither a good checksum nor a good CRC.
    static bool    IsFrame    (std::span<const Byte> bytes, bool isCrc, bool & outIsWhole);

    //  "XMODEM block 3, checksum good", or empty for bytes that aren't a block.
    static std::string  Format (std::span<const Byte> bytes);

    //  "ACK", "NAK", "EOT" or "CAN", or null.
    static const char * GetControlName (Byte value);

    //  Whether a whole block ends in two bytes of CRC.
    static bool    HasCrc     (std::span<const Byte> bytes) { return bytes.size() == kHeadBytes + GetDataBytes (bytes) + kCrcBytes; }

private:
    static constexpr size_t  kHeadBytes  = 3;
    static constexpr size_t  kShortBytes = 128;
    static constexpr size_t  kLongBytes  = 1024;
    static constexpr size_t  kCrcBytes   = 2;

    static size_t  GetDataBytes (std::span<const Byte> bytes) { return (bytes.front() == kStx) ? kLongBytes : kShortBytes; }
    static Byte    GetChecksum  (std::span<const Byte> data);
    static Word    GetCrc       (std::span<const Byte> data);
};
