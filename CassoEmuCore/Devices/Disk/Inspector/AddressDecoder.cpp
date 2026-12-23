#include "Pch.h"

#include "Devices/Disk/Inspector/AddressDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AddressDecoder::FindPart
//
//  The decoded part of the address field that contains this nibble, if the
//  nibble is in an address field's body. A 13-sector field numbers its
//  sectors 0 to 12, and a 16-sector field 0 to 15. A record centered on a
//  half track accepts either whole track it lies between.
//
////////////////////////////////////////////////////////////////////////////////

bool AddressDecoder::FindPart (const TrackAnalysis & track, int commonVolume, int nibble, AddressPart & out)
{
    int     size      = static_cast<int> (track.fieldOfNibble.size());
    int     fieldIdx  = -1;
    int     offset    = 0;
    int     part      = 0;
    int     sectors   = 0;
    bool    isFound   = false;



    out = AddressPart();

    if (size == 0 || nibble < 0)
    {
        return false;
    }

    fieldIdx = track.fieldOfNibble[static_cast<size_t> (nibble % size)];

    if (fieldIdx < 0 || fieldIdx >= static_cast<int> (track.fields.size()))
    {
        return false;
    }

    const LocatedField &  field = track.fields[static_cast<size_t> (fieldIdx)];

    offset = ((nibble % size) - field.bodyNibble % size + size) % size;
    part   = offset / kPartNibbles;

    //  An RW18 address field has one nibble for each part and no volume.
    if (field.role != FieldRole::Address || field.kind == DiskFieldKind::Rw18 || part >= kPartCount)
    {
        return false;
    }

    out.kind        = static_cast<AddressPartKind> (part);
    out.firstNibble = (field.bodyNibble + part * kPartNibbles) % size;
    sectors         = (field.kind == DiskFieldKind::Thirteen) ? 13 : 16;

    switch (out.kind)
    {
        case AddressPartKind::Volume:
            out.value      = field.volume;
            out.isWrong    = commonVolume >= 0 && field.volume != commonVolume;
            out.label      = std::format (L"Volume {}", field.volume);
            out.shortLabel = std::format (L"V{}", field.volume);
            out.detail     = out.isWrong ? std::format (L"Volume {}, disk is volume {}", field.volume, commonVolume) : out.label;
            break;

        case AddressPartKind::Track:
            out.value      = field.track;
            out.isWrong    = field.track != track.context.physicalTrack && field.track != track.context.alsoTrack;
            out.label      = std::format (L"Track {}", field.track);
            out.shortLabel = std::format (L"T{}", field.track);
            out.detail     = out.isWrong ? std::format (L"Track {}, on track {}", field.track, track.context.physicalTrack) : out.label;
            break;

        case AddressPartKind::Sector:
            out.value      = field.sector;
            out.isWrong    = field.sector >= sectors;
            out.label      = std::format (L"Sector ${:X}", field.sector);
            out.shortLabel = std::format (L"S${:02X}", field.sector);
            out.detail     = out.isWrong ? std::format (L"Sector ${:X}, past the last sector ${:X}", field.sector, sectors - 1) : out.label;
            break;

        case AddressPartKind::Checksum:
            out.value      = field.checksumStored;
            out.isWrong    = !field.isAddressChecksumGood;
            out.label      = std::format (L"Checksum ${:02X}", field.checksumStored);
            out.shortLabel = std::format (L"C=${:02X}", field.checksumStored);
            out.detail     = out.isWrong ? std::format (L"Checksum ${:02X}, computed ${:02X}", field.checksumStored, field.checksumComputed) : out.label;
            break;
    }

    isFound = true;

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddressDecoder::FindParts
//
//  All four parts of the address field whose body contains this nibble,
//  volume first. Returns the field's first body nibble, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int AddressDecoder::FindParts (const TrackAnalysis & track, int commonVolume, int nibble, std::array<AddressPart, kPartCount> & out)
{
    int          size  = static_cast<int> (track.fieldOfNibble.size());
    int          body  = -1;
    AddressPart  first;



    if (!FindPart (track, commonVolume, nibble, first))
    {
        return -1;
    }

    body = (first.firstNibble - static_cast<int> (first.kind) * kPartNibbles + size) % size;

    for (int p = 0; p < kPartCount; p++)
    {
        FindPart (track, commonVolume, (body + p * kPartNibbles) % size, out[static_cast<size_t> (p)]);
    }

    return body;
}
