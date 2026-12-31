#pragma once

#include "Pch.h"

#include "../CaptureTestTracks.h"
#include "CassoLink/Diagnostics/SectorRecovery.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryTestTrack
//
//  A 16-sector track's bits, for tests of the recovery scan, and captures of
//  it as the capture module stores them. A capture is two passes of the
//  track, and each pass can have bits flipped, dropped, and added.
//
////////////////////////////////////////////////////////////////////////////////

class RecoveryTestTrack
{
public:
    static constexpr int     kSectors      = NibbleFormat::kSectorsPerTrack;
    static constexpr size_t  kFieldBits    = NibbleFormat::kDataNibbleCount * 8;
    static constexpr Byte    kVolume       = 254;
    static constexpr size_t  kCaptureBytes = 13568;

    enum class EditKind { Flip, Drop, Add };

    //  A change to the bit at `at`. An added bit goes ahead of it.
    struct Edit
    {
        EditKind  kind = EditKind::Flip;
        size_t    at   = 0;
    };

    using SectorData = SectorRecovery::SectorData;
    using Edits      = std::vector<Edit>;

    //  Sector n of a test track has bytes made from the track and n. `stride`
    //  is what is added to a sector's number for the next one's.
    explicit RecoveryTestTrack (int track, int stride = 1)
    {
        for (int place = 0; place < kSectors; place++)
        {
            int  sector = place * stride % kSectors;

            m_data[(size_t) sector] = MakeData (track, sector);
        }

        Build (track, stride);
    }

    RecoveryTestTrack (int track, const std::array<SectorData, kSectors> & data)
        : m_data (data)
    {
        Build (track, 1);
    }


    static SectorData  MakeData (int track, int sector)
    {
        SectorData  data;
        uint32_t    seed = (uint32_t) (track * 1009 + sector * 37 + 5);



        for (Byte & each : data)
        {
            seed = seed * 1664525u + 1013904223u;
            each = (Byte) (seed >> 24);
        }

        return data;
    }


    const SectorData  & GetData     (int sector) const { return m_data[(size_t) sector]; }
    size_t              GetBitCount ()           const { return m_bits.size(); }

    //  The first bit of a sector's data field after its prologue, and of its
    //  address field, prologue included.
    size_t  GetFieldAt   (int sector) const { return m_fieldAt[(size_t) sector]; }
    size_t  GetAddressAt (int sector) const { return m_addressAt[(size_t) sector]; }


    //  A capture that starts `startBit` into a pass, with the edits of its
    //  first pass and of its second. The last part of a revolution has the
    //  first pass's edits again.
    std::vector<Byte>  Capture (const Edits & first, const Edits & second, size_t startBit = 0) const
    {
        std::vector<uint8_t>  bits;
        std::vector<Byte>     bytes;



        AppendPass (first,  startBit, bits);
        AppendPass (second, 0,        bits);
        AppendPass (first,  0,        bits);

        bytes = Latch (bits);
        bytes.resize (std::min (bytes.size(), kCaptureBytes));

        return bytes;
    }


    //  The bytes the drive's latch has as the bits pass: a byte starts at a 1.
    //  One followed by a zero bit has its top bit clear, as the module marks it.
    static std::vector<Byte>  Latch (std::span<const uint8_t> bits)
    {
        static constexpr Byte  kTopBit = 0x80;

        std::vector<Byte>  bytes;
        Byte               latch = 0;



        for (size_t at = 0; at < bits.size(); at++)
        {
            latch = (Byte) ((latch << 1) | bits[at]);

            if ((latch & kTopBit) != 0)
            {
                bool  isMarked = at + 1 < bits.size() && bits[at + 1] == 0;

                bytes.push_back ((Byte) (isMarked ? latch & ~kTopBit : latch));
                latch = 0;
            }
        }

        return bytes;
    }


private:
    void  Build (int track, int stride)
    {
        static constexpr int  kGap1      = 14;
        static constexpr int  kGap2      = 6;
        static constexpr int  kSyncZeros = 2;

        std::vector<Byte>  body;
        Byte               checksum = 0;



        for (int place = 0; place < kSectors; place++)
        {
            int   sector    = place * stride % kSectors;
            Byte  address[] = { kVolume, (Byte) track, (Byte) sector, DiskFieldFormat::ComputeAddressChecksum (kVolume, (Byte) track, (Byte) sector) };

            PutRun (0xFF, kGap1, kSyncZeros);
            m_addressAt[(size_t) sector] = m_bits.size();
            Put ({ 0xD5, 0xAA, 0x96 });

            for (Byte value : address)
            {
                Byte  odd  = 0;
                Byte  even = 0;

                DiskFieldFormat::Encode44 (value, odd, even);
                Put ({ odd, even });
            }

            Put ({ 0xDE, 0xAA, 0xEB });
            PutRun (0xFF, kGap2, kSyncZeros);
            Put ({ 0xD5, 0xAA, 0xAD });
            m_fieldAt[(size_t) sector] = m_bits.size();

            DiskFieldFormat::EncodeData (DiskFieldKind::Sixteen, m_data[(size_t) sector], body, checksum);
            Put (body);
            Put ({ checksum, 0xDE, 0xAA, 0xEB });
        }
    }


    void  Put (const std::vector<Byte> & bytes)
    {
        for (Byte each : bytes)
        {
            CaptureTestTracks::PutByte (m_bits, each, 0);
        }
    }


    void  PutRun (Byte value, int count, size_t zeros)
    {
        for (int each = 0; each < count; each++)
        {
            CaptureTestTracks::PutByte (m_bits, value, zeros);
        }
    }


    void  AppendPass (const Edits & edits, size_t startBit, std::vector<uint8_t> & ioBits) const
    {
        for (size_t at = startBit; at < m_bits.size(); at++)
        {
            uint8_t  bit       = m_bits[at];
            bool     isDropped = false;

            for (const Edit & edit : edits)
            {
                if (edit.at != at)
                {
                    continue;
                }

                bit       = edit.kind == EditKind::Flip ? (uint8_t) (bit ^ 1) : bit;
                isDropped = isDropped || edit.kind == EditKind::Drop;

                if (edit.kind == EditKind::Add)
                {
                    ioBits.push_back (1);
                }
            }

            if (!isDropped)
            {
                ioBits.push_back (bit);
            }
        }
    }


    std::array<SectorData, kSectors>  m_data      = {};
    std::array<size_t, kSectors>      m_fieldAt   = {};
    std::array<size_t, kSectors>      m_addressAt = {};
    std::vector<uint8_t>              m_bits;
};
