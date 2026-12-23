#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureMarkers
//
//  A 16-sector address field in a capture's bytes, whose top bits are clear
//  for the bytes the read marked, and the marker that has a read wait on it.
//
////////////////////////////////////////////////////////////////////////////////

struct CaptureMarkers
{
    static constexpr size_t  kMarkerBytes = 11;      // an address field without its epilog


    //  The first address field of `sector` at or after `from`, SIZE_MAX for
    //  none, with each byte's mark ignored.
    static size_t  FindSector (const std::vector<Byte> & bytes, size_t from, int sector)
    {
        auto  get = [&bytes] (size_t at) { return (Byte) (bytes[at] | 0x80); };



        for (size_t at = from; at + kMarkerBytes <= bytes.size(); at++)
        {
            bool  prolog = get (at) == 0xD5 && get (at + 1) == 0xAA && get (at + 2) == 0x96;

            if (prolog && (((get (at + 7) << 1) | 1) & get (at + 8)) == sector)
            {
                return at;
            }
        }

        return SIZE_MAX;
    }


    //  The first kMarkerBytes of an address field, its epilog's left out, as
    //  the disk's latch has them.
    static std::vector<Byte>  MakeMarker (Byte volume, Byte track, Byte sector)
    {
        std::vector<Byte>  marker = { 0xD5, 0xAA, 0x96 };



        for (Byte value : { volume, track, sector, (Byte) (volume ^ track ^ sector) })
        {
            marker.push_back ((Byte) ((value >> 1) | 0xAA));
            marker.push_back ((Byte) (value | 0xAA));
        }

        return marker;
    }
};
