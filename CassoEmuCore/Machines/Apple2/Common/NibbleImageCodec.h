#pragma once

#include "Pch.h"

class DiskImage;





////////////////////////////////////////////////////////////////////////////////
//
//  NibbleImageCodec
//
//  Nibble bytes to and from packed bit streams, for headerless nibble disk
//  images (.nib / .nb2). A peer of WozLoader, not of Nibblizer and
//  Denibblizer: those convert SECTORS, and this converts the raw byte stream
//  a drive would read.
//
////////////////////////////////////////////////////////////////////////////////

class NibbleImageCodec
{
public:
    static constexpr int     kTrackCount    = 35;
    static constexpr size_t  kNibTrackSize  = 6656;
    static constexpr size_t  kNb2TrackSize  = 6384;
    static constexpr size_t  kNibImageSize  = kNibTrackSize * kTrackCount;
    static constexpr size_t  kNb2ImageSize  = kNb2TrackSize * kTrackCount;
    static constexpr Byte    kSyncNibble    = 0xFF;
    static constexpr size_t  kBitsPerNibble = 8;
    static constexpr size_t  kSelfSyncZeros = 2;      // the zero cells after each $FF of a gap, as a drive writes sync

    //  Track size a file's total length implies; ERROR_BAD_LENGTH for any other.
    static HRESULT  ResolveGeometry (size_t imageByteSize, size_t & outTrackSize);

    //  The track size a new image gets from its name.
    static size_t  GetTrackSizeForPath (const std::string & path);

    //  Whether the bytes yield a nibble anywhere. Deliberately weak: the
    //  format carries nothing else to check against.
    static bool     HasAnyNibble    (const vector<Byte> & raw);

    static HRESULT  Load            (const vector<Byte> & raw, DiskImage & out);

    //  Clean tracks are copied from sourceBytes; dirty tracks are re-derived.
    static HRESULT  Serialize       (const DiskImage     &  img,
                                     const vector<Byte>  &  sourceBytes,
                                     vector<Byte>        &  out);

    //  A NEW image at a named track size. Creating has no file to measure, so
    //  the size is told rather than found; every track is derived.
    static HRESULT  Build           (const DiskImage     &  img,
                                     size_t                 trackSize,
                                     vector<Byte>        &  out);

    //  The bytes a drive would read off one track slot, in order.
    static HRESULT  DeriveTrack     (const DiskImage & img, int track, vector<Byte> & outNibbles);

    //  One track's bytes as cells, in an image's slot or in a buffer.
    static void     LoadTrack       (const Byte * block, size_t count, DiskImage & out, int slot);
    static size_t   PackBlock       (const Byte * block, size_t count, vector<Byte> & outBits);

    //  Adds or removes gap sync until a derived track is `count` bytes.
    static void     FitToLength     (vector<Byte> & nibbles, size_t count);

private:
    //  The shared lay-out: copy clean tracks when there are source bytes,
    //  derive every other, pad each block to trackSize.
    static HRESULT  Render          (const DiskImage     &  img,
                                     const vector<Byte>  &  sourceBytes,
                                     size_t                 trackSize,
                                     vector<Byte>        &  out);

    static bool     IsFieldPrologue (Byte first, Byte second, Byte third);
    static void     RotateGapToEnd  (vector<Byte> & nibbles);
    static size_t   FindGapSync     (const Byte * block, size_t count, vector<Byte> & outIsGapSync);
    static void     PackTrack       (const Byte * block, const Byte * isGapSync, size_t count, Byte * outBits);
};
