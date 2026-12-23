#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalk
//
//  A Disk II head is wider than a quarter track, so between two tracks it
//  reads one of them with a weaker signal. Such a read has the track's
//  address fields and most of its bits, and wrong bits in places. IsReadOf
//  is the check for one. It is false for data written between the tracks, as
//  a half track of Karateka, an arc of a spiral or a quarter track's sector.
//
//  The limits are from the positions between tracks in 69 captures. Reads of
//  a track had 64% or more of its address fields, 90% or more of their bits
//  in it, and 704 bits or fewer in a row that it doesn't have. An arc of
//  A.E.'s spiral or of Archon's ring had one of the address fields beside it
//  or none, or sectors with other data. The bits alone aren't enough: up to
//  98% of an arc's are in the track beside it.
//
////////////////////////////////////////////////////////////////////////////////

class TrackCrosstalk
{
public:
    //  Whether the stream of a position between two tracks, as the bits of a
    //  turn, is a read of a whole track beside it. outShare is the part of its
    //  bits that the track has, 0 when it isn't a read of the track.
    static bool  IsReadOf (std::span<const uint8_t> position, std::span<const uint8_t> whole, double & outShare);

private:
    //  An address field, prolog and values, and its data field's nibbles,
    //  empty when they don't decode.
    struct Field
    {
        std::vector<Byte>  header;
        std::vector<Byte>  data;
        bool               isGood = false;   // the address checksum is right
    };

    //  The bits of one stream found in another.
    struct Match
    {
        double  share   = 0.0;     // of the bits that aren't noise
        size_t  longest = 0;       // the most in a row that aren't found
    };

    static void                   ListFields  (std::span<const uint8_t> bits, std::vector<Field> & outFields);
    static void                   ReadData    (std::span<const Byte> bytes, size_t at, bool isThirteen, std::vector<Byte> & outData);
    static bool                   HaveFields  (const std::vector<Field> & position, const std::vector<Field> & whole);
    static std::vector<uint64_t>  ListWindows (std::span<const uint8_t> bits);
    static std::vector<Byte>      FindNoise   (std::span<const uint8_t> bits);
    static size_t                 GetLongest  (const std::vector<Byte> & marked);
    static Match                  FindBits    (std::span<const uint8_t> bits, const std::vector<Byte> & noise, const std::vector<uint64_t> & windows);
    static bool                   HasWindow   (const std::vector<uint64_t> & windows, uint64_t window);

    static constexpr size_t  kWindowBits    = 64;       // the bits in a row that must be the same for them to be found
    static constexpr size_t  kNoiseZeros    = 12;       // the zero bits in a row that a stream has for noise
    static constexpr size_t  kLeastFields   = 4;        // the address fields a read has of its track, at least
    static constexpr size_t  kFieldShare    = 2;        // and at least one of this many of the track's
    static constexpr size_t  kMostOthers    = 1;        // the address fields the track doesn't have: one can be misread and its checksum right
    static constexpr double  kLeastShare    = 0.875;
    static constexpr size_t  kMostOtherBits = 1024;     // under half of a sector, the shortest that is 2,744 bits

    static constexpr Byte    kProlog16[]    = { 0xD5, 0xAA, 0x96 };
    static constexpr Byte    kProlog13[]    = { 0xD5, 0xAA, 0xB5 };
    static constexpr Byte    kPrologRdos[]  = { 0xD4, 0xAA, 0xB7 };
    static constexpr Byte    kPrologData[]  = { 0xD5, 0xAA, 0xAD };
    static constexpr Byte    kWholeByte     = 0x80;     // the top bit of a byte the latch has whole
    static constexpr size_t  kPrologBytes   = 3;
    static constexpr size_t  kHeaderBytes   = 11;       // the prolog and four 4-and-4 values
    static constexpr size_t  kDataWithin    = 48;       // the bytes after a header that its data field's prolog starts within
    static constexpr int     kTurns         = 3;        // framed in a row, for the bytes of the middle one
};
