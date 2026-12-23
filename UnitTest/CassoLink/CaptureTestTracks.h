#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTestTracks
//
//  A track's bits, one per element, for a test of the raw capture, and the
//  WOZ track they make.
//
////////////////////////////////////////////////////////////////////////////////

struct CaptureTestTracks
{
    static void  PutByte (std::vector<uint8_t> & ioBits, Byte value, size_t zeros)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, (uint8_t) 0);
    }


    //  Random disk bytes with no zero bits between them.
    static void  PutBytes (std::vector<uint8_t> & ioBits, size_t count, uint32_t & ioSeed)
    {
        static constexpr Byte  kValues[] = { 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3 };



        for (size_t each = 0; each < count; each++)
        {
            ioSeed = ioSeed * 1664525u + 1013904223u;
            PutByte (ioBits, kValues[ioSeed >> 28], 0);
        }
    }


    //  One of WozLoader::BuildSyntheticV21's tracks.
    static WozSyntheticTrack  MakeTrack (const std::vector<uint8_t> & bits, const std::vector<int> & quarterTracks)
    {
        WozSyntheticTrack  track;



        track.data.assign ((bits.size() + 7) / 8, 0);
        track.bitCount      = bits.size();
        track.quarterTracks = quarterTracks;

        for (size_t bit = 0; bit < bits.size(); bit++)
        {
            track.data[bit / 8] |= (Byte) (bits[bit] << (7 - bit % 8));
        }

        return track;
    }
};
