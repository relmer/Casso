#include "Pch.h"

#include "Devices/Disk/Rw18Format.h"
#include "Devices/Disk/DiskFieldFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18Format::GetPage
//
//  The track page that part 0, 1 or 2 of a sector is.
//
////////////////////////////////////////////////////////////////////////////////

int Rw18Format::GetPage (int sector, int part)
{
    return sector + part * kSectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18Format::GetByteNibbles
//
//  Where a sector byte's bits are in the data field's body, as nibble indexes
//  from the body's start: its top two bits, then its low six.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18Format::GetByteNibbles (int byte, int & outHigh, int & outLow)
{
    int  part  = byte / kPageBytes;
    int  group = byte % kPageBytes;



    outHigh = group * kGroupNibbles;
    outLow  = outHigh + 1 + part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18Format::GetNibbleBytes
//
//  The sector bytes a body nibble has bits of: byte i of all three pages for
//  a group's first nibble, byte i of one page for each of the others.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18Format::GetNibbleBytes (int nibble, vector<int> & outBytes)
{
    int  group  = nibble / kGroupNibbles;
    int  member = nibble % kGroupNibbles;
    int  part   = 0;



    outBytes.clear();

    if (member > 0)
    {
        outBytes.push_back ((member - 1) * kPageBytes + group);
        return;
    }

    for (part = 0; part < kPagesPerSector; part++)
    {
        outBytes.push_back (part * kPageBytes + group);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18Format::DecodeSector
//
//  A data field's 1,024 body nibbles and its checksum nibble, as the sector's
//  768 bytes, page after page. A nibble outside the table counts as zero and
//  is listed, so the other bytes are decoded. The checksum is not good
//  while one is listed.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18Format::DecodeSector (std::span<const Byte> body, Byte checksumNibble, Rw18SectorDecode & out)
{
    static constexpr Byte  kTopMask  = 0x03;
    static constexpr int   kTopShift = 6;
    static constexpr int   kPairBits = 2;



    size_t  count  = body.size();
    Byte    stored = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, checksumNibble);
    Byte    value  = 0;
    Byte    top    = 0;
    int     i      = 0;
    int     group  = 0;
    int     member = 0;
    int     shift  = 0;



    out = Rw18SectorDecode();
    out.bytes.assign (kSectorBytes, 0);

    for (i = 0; i < kBodyNibbles && static_cast<size_t> (i) < count; i++)
    {
        group  = i / kGroupNibbles;
        member = i % kGroupNibbles;
        value  = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, body[i]);

        if (value == DiskFieldFormat::kNotInTable)
        {
            out.invalidNibbles.push_back (i);
            value = 0;
        }

        out.computedChecksum ^= value;

        if (member == 0)
        {
            top = value;
            continue;
        }

        shift = (kPagesPerSector - member) * kPairBits;
        out.bytes[(member - 1) * kPageBytes + group] = static_cast<Byte> ((((top >> shift) & kTopMask) << kTopShift) | value);
    }

    out.isStoredValid  = stored != DiskFieldFormat::kNotInTable;
    out.storedChecksum = out.isStoredValid ? stored : 0;
    out.isChecksumGood = count >= static_cast<size_t> (kBodyNibbles)
                      && out.isStoredValid
                      && out.invalidNibbles.empty()
                      && out.storedChecksum == out.computedChecksum;
}
