#pragma once

#include "Pch.h"





struct Rw18SectorDecode
{
    vector<Byte>  bytes;
    Byte          storedChecksum   = 0;
    Byte          computedChecksum = 0;
    bool          isStoredValid    = false;
    bool          isChecksumGood   = false;
    vector<int>   invalidNibbles;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18Format
//
//  RW18, Roland Gustafsson's track format for Broderbund: six sectors of 768
//  bytes on a track, so a track has 18 pages of 256 bytes. Sector s has pages
//  s, s + 6 and s + 12.
//
//  An address field is D5 9D, three nibbles for the track, the sector and a
//  check value, and AA. The exclusive OR of the three 6-bit values is
//  zero. A data field starts within a few nibbles of the address
//  field: one ID nibble, which differs between titles and disk sides, 1,024
//  nibbles in 256 groups of four, a checksum nibble and D4. In group i, the
//  first nibble has the top two bits of byte i of each of the sector's three
//  pages, the first page's in bits 5 and 4, and the other three nibbles have
//  the low six bits of byte i of each page. The checksum is the exclusive OR
//  of the 1,024 6-bit values. The address, data and checksum nibbles are from
//  the standard 6-and-2 translate table; the marks and the ID nibble are not.
//
////////////////////////////////////////////////////////////////////////////////

class Rw18Format
{
public:
    static constexpr Byte  kMark0            = 0xD5;
    static constexpr Byte  kMark1            = 0x9D;
    static constexpr Byte  kAddressEnd       = 0xAA;
    static constexpr Byte  kDataEnd          = 0xD4;
    static constexpr int   kMarkNibbles      = 2;
    static constexpr int   kAddressNibbles   = 3;
    static constexpr int   kAddressLength    = kMarkNibbles + kAddressNibbles + 1;
    static constexpr int   kSectors          = 6;
    static constexpr int   kPagesPerSector   = 3;
    static constexpr int   kPagesPerTrack    = kSectors * kPagesPerSector;
    static constexpr int   kPageBytes        = 256;
    static constexpr int   kSectorBytes      = kPagesPerSector * kPageBytes;
    static constexpr int   kGroupNibbles     = 1 + kPagesPerSector;
    static constexpr int   kBodyNibbles      = kPageBytes * kGroupNibbles;
    static constexpr int   kDataLength       = 1 + kBodyNibbles + 1 + 1;
    static constexpr int   kIdSearchNibbles  = 3;

    static int   GetPage         (int sector, int part);
    static void  GetByteNibbles  (int byte, int & outHigh, int & outLow);
    static void  GetNibbleBytes  (int nibble, vector<int> & outBytes);
    static void  DecodeSector    (std::span<const Byte> body, Byte checksumNibble, Rw18SectorDecode & out);
};
