#include "Pch.h"

#include "Rw18TestEncoder.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder::GetPageByte
//
////////////////////////////////////////////////////////////////////////////////

Byte Rw18TestEncoder::GetPageByte (int track, int page, int i)
{
    static constexpr int  kPageStep  = 37;
    static constexpr int  kTrackStep = 11;
    static constexpr int  kByteStep  = 3;



    return static_cast<Byte> (i * kByteStep + page * kPageStep + track * kTrackStep);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder::FillSector
//
//  Sector s has pages s, s + 6 and s + 12 of its track, one after another.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TestEncoder::FillSector (int track, int sector, vector<Byte> & outBytes)
{
    int  part = 0;
    int  i    = 0;



    outBytes.assign (kSectorBytes, 0);

    for (part = 0; part < kPages; part++)
    {
        for (i = 0; i < kPageBytes; i++)
        {
            outBytes[part * kPageBytes + i] = GetPageByte (track, sector + part * kSectors, i);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder::AddSync
//
//  Sync nibbles are FF with two extra zero cells.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TestEncoder::AddSync (vector<Nibble> & inOut, int count)
{
    static constexpr Byte  kSync        = 0xFF;
    static constexpr int   kNibbleCells = 8;
    static constexpr int   kSyncExtra   = InspectorTrackBuilder::kSyncWidth - kNibbleCells;



    int  i = 0;



    for (i = 0; i < count; i++)
    {
        inOut.push_back ({ kSync, kSyncExtra });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder::AddSector
//
//  One sector's address field, two sync nibbles, its data field and the sync
//  after it, with the plan's fault when this is its sector.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TestEncoder::AddSector (vector<Nibble> & inOut, const Rw18TrackPlan & plan, int sector)
{
    static constexpr Byte  kMark0      = 0xD5;
    static constexpr Byte  kMark1      = 0x9D;
    static constexpr Byte  kAddressEnd = 0xAA;
    static constexpr Byte  kDataEnd    = 0xD4;
    static constexpr int   kGapSync    = 2;
    static constexpr int   kLowBits    = 6;
    static constexpr Byte  kLowMask    = 0x3F;
    static constexpr int   kTopPair    = 2;



    Rw18Fault     fault    = (sector == plan.faultSector) ? plan.fault : Rw18Fault::None;
    Byte          track    = static_cast<Byte> (plan.track + (fault == Rw18Fault::WrongTrackNumber ? 1 : 0));
    Byte          check    = static_cast<Byte> (track ^ sector ^ (fault == Rw18Fault::BadAddressCheck ? 1 : 0));
    Byte          id       = (fault == Rw18Fault::WrongId) ? kWrongId : plan.id;
    Byte          checksum = 0;
    Byte          top      = 0;
    Byte          value    = 0;
    size_t        body     = 0;
    size_t        faultAt  = 0;
    vector<Byte>  bytes;
    int           i        = 0;
    int           part     = 0;



    FillSector (plan.track, sector, bytes);

    inOut.push_back ({ kMark0, 0 });
    inOut.push_back ({ kMark1, 0 });
    inOut.push_back ({ DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, track), 0 });
    inOut.push_back ({ DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, static_cast<Byte> (sector)), 0 });
    inOut.push_back ({ DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, check), 0 });
    inOut.push_back ({ kAddressEnd, 0 });

    AddSync (inOut, kGapSync);

    inOut.push_back ({ id, 0 });
    body = inOut.size();

    for (i = 0; i < kPageBytes; i++)
    {
        top = 0;

        for (part = 0; part < kPages; part++)
        {
            top = static_cast<Byte> ((top << kTopPair) | (bytes[part * kPageBytes + i] >> kLowBits));
        }

        checksum ^= top;
        inOut.push_back ({ DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, top), 0 });

        for (part = 0; part < kPages; part++)
        {
            value     = bytes[part * kPageBytes + i] & kLowMask;
            checksum ^= value;
            inOut.push_back ({ DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, value), 0 });
        }
    }

    inOut.push_back ({ DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, checksum), 0 });
    inOut.push_back ({ kDataEnd, 0 });

    //  The faulted nibble has the low six bits of byte kFaultGroup of the
    //  sector's page kFaultPart.
    faultAt = body + static_cast<size_t> (kFaultGroup) * (1 + kPages) + 1 + kFaultPart;

    if (fault == Rw18Fault::BadDataNibble)
    {
        value = DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, inOut[faultAt].value);
        inOut[faultAt].value = DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, static_cast<Byte> (value ^ 1));
    }
    else if (fault == Rw18Fault::NibbleOutsideTable)
    {
        inOut[faultAt].value = kOutsideNibble;
    }

    AddSync (inOut, plan.syncNibbles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder::AppendTrack
//
//  The track's sectors in descending order, as the real disks have them, and
//  rotated so that it starts rotateBy nibbles in.
//
////////////////////////////////////////////////////////////////////////////////

void Rw18TestEncoder::AppendTrack (InspectorTrackBuilder & builder, const Rw18TrackPlan & plan)
{
    vector<Nibble>  nibbles;
    int             sector = 0;
    size_t          i      = 0;
    size_t          count  = 0;



    AddSync (nibbles, plan.syncNibbles);

    for (sector = kSectors - 1; sector >= 0; sector--)
    {
        if (sector == plan.faultSector && plan.fault == Rw18Fault::MissingSector)
        {
            continue;
        }

        AddSector (nibbles, plan, sector);

        if (sector == plan.faultSector && plan.fault == Rw18Fault::RepeatedSector)
        {
            Rw18TrackPlan  again = plan;

            again.fault = Rw18Fault::None;
            AddSector (nibbles, again, sector);
        }
    }

    count = nibbles.size();

    for (i = 0; i < count; i++)
    {
        const Nibble &  nibble = nibbles[(i + static_cast<size_t> (plan.rotateBy)) % count];

        builder.AppendNibble (nibble.value, nibble.extra);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Rw18TestEncoder::MakeDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Rw18TestEncoder::MakeDisk (const Rw18TrackPlan & plan, vector<Byte> & outBytes)
{
    static constexpr int  kQuartersPerTrack = 4;



    HRESULT                    hr     = S_OK;
    vector<WozSyntheticTrack>  tracks (kTracks);
    int                        t      = 0;



    for (t = 0; t < kTracks; t++)
    {
        InspectorTrackBuilder  builder;
        Rw18TrackPlan          good;

        good.track = static_cast<Byte> (t);
        good.id    = plan.id;

        if (t == 0)
        {
            builder.AppendStandardTrack (DiskFieldKind::Sixteen, kVolume, 0, InspectorTrackBuilder::FillPattern);
        }
        else
        {
            AppendTrack (builder, (t == plan.track) ? plan : good);
        }

        builder.PackBits (tracks[t].data);
        tracks[t].bitCount      = builder.GetCellCount();
        tracks[t].quarterTracks = { kQuartersPerTrack * t };
    }

    hr = WozLoader::BuildSyntheticV21 (tracks, outBytes);
    CHR (hr);

Error:
    return hr;
}
