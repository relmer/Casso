#include "Pch.h"

#include "Ui/Debugger/Panes/XmodemFrame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetChecksum
//
////////////////////////////////////////////////////////////////////////////////

Byte XmodemFrame::GetChecksum (std::span<const Byte> data)
{
    return std::accumulate (data.begin(), data.end(), (Byte) 0, [] (Byte sum, Byte value) { return (Byte) (sum + value); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetCrc
//
////////////////////////////////////////////////////////////////////////////////

Word XmodemFrame::GetCrc (std::span<const Byte> data)
{
    constexpr Word  kPolynomial = 0x1021;
    constexpr Word  kTopBit     = 0x8000;
    constexpr int   kByteBits   = 8;
    Word            crc         = 0;



    for (Byte value : data)
    {
        crc = (Word) (crc ^ (value << kByteBits));

        for (int bit = 0; bit < kByteBits; bit++)
        {
            crc = (Word) (((crc & kTopBit) != 0) ? (crc << 1) ^ kPolynomial : crc << 1);
        }
    }

    return crc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::IsFrame
//
////////////////////////////////////////////////////////////////////////////////

bool XmodemFrame::IsFrame (std::span<const Byte> bytes, bool isCrc, bool & outIsWhole)
{
    constexpr int  kByteBits = 8;
    size_t         size      = 0;
    Byte           last      = 0;



    outIsWhole = false;

    if (bytes.empty() || !IsStart (bytes.front()) || (bytes.size() >= kHeadBytes && (Byte) (bytes[1] ^ bytes[2]) != 0xFF))
    {
        return false;
    }

    size = kHeadBytes + GetDataBytes (bytes);

    if (bytes.size() <= size)
    {
        return true;
    }

    //  The byte after the data is all of a checksum, or the first half of a CRC.
    if (bytes.size() == size + 1)
    {
        std::span<const Byte>  data = bytes.subspan (kHeadBytes, size - kHeadBytes);

        last       = bytes[size];
        outIsWhole = (Byte) (GetCrc (data) >> kByteBits) != last && (last == GetChecksum (data) || !isCrc);
        return true;
    }

    outIsWhole = bytes.size() == size + kCrcBytes;

    return outIsWhole;
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string XmodemFrame::Format (std::span<const Byte> bytes)
{
    bool    isWhole = false;
    bool    isGood  = false;
    bool    isCrc   = false;
    size_t  size    = 0;



    if (bytes.size() < kHeadBytes || !IsFrame (bytes, false, isWhole))
    {
        return std::string();
    }

    size  = kHeadBytes + GetDataBytes (bytes);
    isCrc = HasCrc (bytes);

    if (bytes.size() <= size)
    {
        return std::format ("XMODEM block {}, not all of it", bytes[1]);
    }

    std::span<const Byte>  data = bytes.subspan (kHeadBytes, size - kHeadBytes);

    isGood = isCrc ? GetCrc (data) == (Word) ((bytes[size] << 8) | bytes[size + 1]) : GetChecksum (data) == bytes[size];

    return std::format ("XMODEM block {}, {} {}", bytes[1], isCrc ? "CRC" : "checksum", isGood ? "good" : "bad");
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetControlName
//
////////////////////////////////////////////////////////////////////////////////

const char * XmodemFrame::GetControlName (Byte value)
{
    switch (value)
    {
    case 0x04: return "EOT";
    case 0x06: return "ACK";
    case 0x15: return "NAK";
    case 0x18: return "CAN";
    default:   return nullptr;
    }
}
