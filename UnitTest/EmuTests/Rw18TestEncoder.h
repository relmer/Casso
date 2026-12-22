#pragma once

#include "Pch.h"

#include "InspectorTrackBuilder.h"





//  One thing wrong with one sector of a made-up RW18 track.
enum class Rw18Fault
{
    None,
    BadDataNibble,
    NibbleOutsideTable,
    WrongId,
    BadAddressCheck,
    WrongTrackNumber,
    MissingSector,
    RepeatedSector,
};


struct Rw18TrackPlan
{
    Byte       track        = 0;
    Byte       id           = 0xA9;
    Rw18Fault  fault        = Rw18Fault::None;
    int        faultSector  = 0;
    int        syncNibbles  = 24;
    int        rotateBy     = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder
//
//  Writes made-up RW18 tracks for the tests, from the format's description
//  and not from the decoder: an address field of D5 9D, the track, the
//  sector and their exclusive OR, each as a 6-and-2 nibble, then AA; two
//  sync nibbles; and a data field of the ID nibble, 256 groups of four
//  nibbles, the checksum nibble and D4. A group's first nibble has the top
//  two bits of one byte of each page, the first page's highest, and the
//  other three have each page's low six bits.
//
////////////////////////////////////////////////////////////////////////////////

class Rw18TestEncoder
{
public:
    static constexpr int   kSectors       = 6;
    static constexpr int   kPages         = 3;
    static constexpr int   kPageBytes     = 256;
    static constexpr int   kSectorBytes   = kPages * kPageBytes;
    static constexpr int   kTracks        = 35;
    static constexpr Byte  kVolume        = 254;
    static constexpr int   kFaultGroup    = 0x1F;
    static constexpr int   kFaultPart     = 1;
    static constexpr Byte  kWrongId       = 0xAD;
    static constexpr Byte  kOutsideNibble = 0xAA;

    //  Byte i of a track's page p, a different value for every byte of a
    //  page, so each group's first nibble takes every value over a track.
    static Byte     GetPageByte (int track, int page, int i);
    static void     FillSector  (int track, int sector, vector<Byte> & outBytes);
    static void     AppendTrack (InspectorTrackBuilder & builder, const Rw18TrackPlan & plan);

    //  A WOZ with a standard 16-sector track 0 and RW18 tracks 1 to 34. The
    //  plan's fault is on its track. The other tracks have no fault.
    static HRESULT  MakeDisk    (const Rw18TrackPlan & plan, vector<Byte> & outBytes);

private:
    struct Nibble
    {
        Byte  value = 0;
        int   extra = 0;
    };

    static void  AddSync    (vector<Nibble> & inOut, int count);
    static void  AddSector  (vector<Nibble> & inOut, const Rw18TrackPlan & plan, int sector);
};
