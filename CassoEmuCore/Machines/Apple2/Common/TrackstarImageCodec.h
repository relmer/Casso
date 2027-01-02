#pragma once

#include "Pch.h"

class DiskImage;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackstarImageCodec
//
//  Trackstar disk images (.app) to and from packed bit streams. A file has
//  40 whole tracks, or 80 tracks that alternate whole and half tracks, each in
//  a fixed 6,656-byte block:
//
//      +$0000   46  ASCII description, padded with spaces, same on every track
//      +$002E   82  zeroes
//      +$0080    1  $00 for a 40-track image, $01 for an 80-track image
//      +$0081 6525  nibble data, stored in descending order
//      +$19FE    2  length of the nibble data, or zero where the capture failed
//
////////////////////////////////////////////////////////////////////////////////

class TrackstarImageCodec
{
public:
    static constexpr size_t  kTrackBlockSize    = 6656;
    static constexpr size_t  kDescriptionSize   = 46;
    static constexpr size_t  kReservedSize      = 82;
    static constexpr size_t  kTrackFlagOffset   = 0x80;
    static constexpr size_t  kDataOffset        = 0x81;
    static constexpr size_t  kLengthOffset      = 0x19FE;
    static constexpr size_t  kMaxDataSize       = kLengthOffset - kDataOffset;
    static constexpr int     kFortyTracks       = 40;
    static constexpr int     kEightyTracks      = 80;
    static constexpr size_t  kFortyTrackSize    = kTrackBlockSize * kFortyTracks;
    static constexpr size_t  kEightyTrackSize   = kTrackBlockSize * kEightyTracks;
    static constexpr Byte    kFortyTrackFlag    = 0x00;
    static constexpr Byte    kEightyTrackFlag   = 0x01;
    static constexpr Byte    kPadByte           = 0xFF;
    static constexpr Byte    kDescriptionPad    = 0x20;

    //  Whether the bytes are a Trackstar image: one of the two sizes, and every
    //  track block's flag and length consistent with it.
    static bool     IsTrackstarImage (const vector<Byte> & raw);

    //  Tracks in the file, 40 or 80; ERROR_BAD_LENGTH for any other size.
    static HRESULT  ResolveTrackCount (size_t imageByteSize, int & outTrackCount);

    static HRESULT  Load             (const vector<Byte> & raw, DiskImage & out);

    //  Tracks that match sourceBytes are copied whole; the rest are derived.
    static HRESULT  Serialize        (const DiskImage     &  img,
                                      const vector<Byte>  &  sourceBytes,
                                      vector<Byte>        &  out);

    //  Whether a guest wrote data between the tracks Serialize would write.
    static bool     HasWriteBetweenTracks (const DiskImage & img, const vector<Byte> & sourceBytes);

    //  The description field, with the padding trimmed.
    static string   GetDescription   (const vector<Byte> & raw);

    //  Replaces the description on every track. ERROR_INVALID_DATA for text
    //  longer than the field or outside printable ASCII.
    static HRESULT  SetDescription   (const string & description, vector<Byte> & inOut);

private:
    static constexpr int  kBitsPerByte = 8;

    static size_t   GetStoredLength          (const vector<Byte> & raw, size_t blockOffset);
    static int      GetQuarterTracksPerEntry (int trackCount);
    static size_t   GetSourceTrack           (const vector<Byte> & sourceBytes, size_t blockOffset, vector<Byte> & outBytes);
    static bool     DoesSourceMatch          (const DiskImage     &  img,
                                              int                    slot,
                                              const vector<Byte>  &  sourceBits);
    static HRESULT  WriteDerivedBlock        (const DiskImage  &  img,
                                              int                 slot,
                                              size_t              sourceLength,
                                              Byte                trackFlag,
                                              const Byte       *  description,
                                              Byte             *  block);
};
