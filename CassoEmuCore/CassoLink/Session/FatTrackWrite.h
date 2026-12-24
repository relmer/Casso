#pragma once

#include "Pch.h"

#include "CassoLink/Session/RawWriteStream.h"

class DiskImage;





//  One write of a fat-track experiment, at its quarter-track position.
struct FatTrackStep
{
    enum class Kind
    {
        Erase,      // a turn with no flux changes
        Ring,       // the ring's bits
        Track,      // an ordinary track of the image
    };

    Kind            kind     = Kind::Track;
    int             position = 0;
    RawWriteStream  stream;
    RawWriteFit     fit;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWrite
//
//  A fat track is one track at every quarter-track position across two or
//  more whole tracks, as tracks 5 and 6 of Archon are: its loader reads the
//  ring at 5, 5.5 and 6. A disk image can have it as one stream or, as a
//  capture of a floppy does, as one stream for each time the head read it.
//
//  Of two writes a half track apart or less, the second can destroy the
//  first, and with two a full track apart nothing between them reads, so the
//  band is erased with no flux and the ring is written once, at its middle.
//
//  PlanImage does so for a raw image's write. BuildSteps is an experiment
//  with the ring and the erases at any positions, for tracks 5 and 6 only.
//
////////////////////////////////////////////////////////////////////////////////

class FatTrackWrite
{
public:
    static constexpr int  kRingTrack = 20;     // the image's track 5, the ring's bits
    static constexpr int  kTopTrack  = 24;     // track 6, the last the ring covers
    static constexpr int  kBelow     = 16;     // track 4, the last track written below the ring
    static constexpr int  kAbove     = 28;     // track 7, the first above it
    static constexpr int  kFirstRead = 18;     // 4.5
    static constexpr int  kLastRead  = 27;     // 6.75

    //  The steps for a WOZ, NIB or NB2 file, each fitted to a turn of
    //  `turn` cells. E_INVALIDARG for no ring position or one past the
    //  module's, ERROR_INVALID_DATA for a file with no track 5, a ring
    //  that doesn't fit the turn, or arcs between tracks 4 and 7. With
    //  `erases`, the erases are at those positions in place of PlanImage's
    //  for tracks 5 and 6.
    static HRESULT  BuildSteps (std::span<const Byte> fileBytes, std::span<const int> rings, size_t turn, std::vector<FatTrackStep> & outSteps, std::span<const int> erases = {});

    //  Replaces the tracks of each fat track that one ring can cover with
    //  the erases of its band and the ring, ahead of every other track: the
    //  outer erases are a half track from the whole tracks beside the band,
    //  which are written after them. The ring has the bits of the whole track
    //  with more good sectors, or the first when they have as many.
    //
    //  One ring reads from about a half track below it to a half track above,
    //  so it covers two whole tracks. A fat track of three or more is written
    //  as separate tracks and marked LeftOut. A fat track of two with another
    //  stream inside its band is written the same way, but isn't marked. A
    //  stream that covers one whole track, as an ordinary track's does, isn't
    //  a fat track.
    static void     PlanImage (const DiskImage & image, std::vector<RawWriteTrack> & ioTracks);

    //  Whether a track is one of a fat track's erases or its ring. No other
    //  track is lined up with one.
    static bool     IsBandStep (const RawWriteTrack & track);

    //  RawWriteStream::FitToTurn for a track to write. An erase with no flux
    //  is made again for the turn, and fits.
    static bool     FitTrack  (RawWriteTrack & ioTrack, size_t turn, RawWriteFit & outFit);

    //  One sentence for each fat track written as a ring, and the warning for
    //  those LeftOut. Each is empty when there are none.
    static std::string  DescribeRings   (const std::vector<RawWriteTrack> & tracks);
    static std::string  DescribeLeftOut (const std::vector<RawWriteTrack> & tracks);

    //  Quarter-track positions from a comma-separated list, as 19,22.
    //  False for an empty list or one with an entry that isn't a number.
    static bool     TryParsePositions (const std::string & text, std::vector<int> & outPositions);

    //  The distinct sectors, 0 to 15, whose address and data fields both
    //  verify in a capture's read, whose bytes have the top bit cleared for a
    //  nibble followed by an extra zero bit. Any track number in the address field
    //  counts, since the ring's track 6 is numbered 5.
    static int      CountSectors (std::span<const Byte> nibbles);

    //  A step for the log: its kind, position and cells.
    static std::string  DescribeStep (const FatTrackStep & step);

private:
    static constexpr int   kFullTrack       = 4;        // quarter tracks
    static constexpr int   kHalfTrack       = 2;
    static constexpr int   kRingTracks      = 2;        // the whole tracks one ring covers
    static constexpr Byte  kThirteenProlog2 = 0xB5;     // the third byte of a 13-sector address field's prolog

    using AddressField = std::array<Byte, 8>;

    //  A fat track of an image, by the first and last whole track it covers.
    struct Band
    {
        int  first = 0;
        int  last  = 0;
    };

    static void  FindBands         (const DiskImage & image, std::vector<Band> & outBands);

    //  The position after the last one in a row with `position`'s slot.
    static int   FindEnd           (const DiskImage & image, int position);

    //  Whether the stream at a position is another read of the same track:
    //  most address fields of each are in the other, and so is their data.
    static bool  IsSameTrack       (const DiskImage & image, const RawWriteStream & stream, int position);
    static bool  HasSameFields     (const RawWriteStream & stream, const RawWriteStream & other);

    //  The nibbles of each address field's volume, track, sector and checksum.
    static void  ListAddressFields (const RawWriteStream & stream, std::vector<AddressField> & outFields);

    //  The positions erased for a fat track, from its first and last whole
    //  track's positions.
    static void  ListErases        (int first, int last, std::vector<int> & outErases);

    //  Whether the image's tracks inside a band are only its whole tracks.
    static bool  CanWriteAsRing    (const Band & band, const std::vector<RawWriteTrack> & tracks);

    //  The lowest and highest position a track's write covers.
    static void  GetReach          (const RawWriteTrack & track, int & outFirst, int & outLast);

    //  The erases, in order, and then the ring at each position of `rings`.
    static void  AddBandSteps      (const RawWriteTrack & ring, std::span<const int> erases, std::span<const int> rings, std::vector<RawWriteTrack> & ioSteps);
};
