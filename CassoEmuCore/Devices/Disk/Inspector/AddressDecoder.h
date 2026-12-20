#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/TrackAnalysis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AddressPart
//
//  One 4-and-4 pair of an address field's body, decoded: the volume, track,
//  sector or checksum. A part is wrong when its value is out of range or
//  differs from the track and disk: a volume other than the disk's most
//  common one, a track other than the one the record is on, a sector past
//  the format's last, or a failed checksum.
//
////////////////////////////////////////////////////////////////////////////////

enum class AddressPartKind
{
    Volume,
    Track,
    Sector,
    Checksum,
};


struct AddressPart
{
    AddressPartKind  kind        = AddressPartKind::Volume;
    int              firstNibble = -1;
    Byte             value       = 0;
    bool             isWrong     = false;
    std::wstring     label;
    std::wstring     shortLabel;
    std::wstring     detail;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AddressDecoder
//
//  Finds the address part that contains a nibble. Pure, for the platter, the
//  strip, the Nibbles view and the hover tip alike.
//
////////////////////////////////////////////////////////////////////////////////

class AddressDecoder
{
public:
    static constexpr int  kPartNibbles = 2;
    static constexpr int  kPartCount   = 4;

    static bool  FindPart  (const TrackAnalysis & track, int commonVolume, int nibble, AddressPart & out);
    static int   FindParts (const TrackAnalysis & track, int commonVolume, int nibble, std::array<AddressPart, kPartCount> & out);
};
