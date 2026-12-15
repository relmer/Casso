#pragma once

#include "Pch.h"

#include "CassoLink/Session/RawWriteStream.h"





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
//  An experiment for a disk whose tracks 5 and 6 are one ring of data, as
//  Archon's and Arcticfox's are: their loaders read the ring at 5, 5.5 and 6.
//  The steps erase 4.75 to 6.25 with no flux, write the ring at each listed
//  position, in order, then write the image's other tracks, so that no write
//  passes over the ring after it.
//
////////////////////////////////////////////////////////////////////////////////

class FatTrackWrite
{
public:
    static constexpr int  kFirstErase = 19;     // 4.75
    static constexpr int  kLastErase  = 25;     // 6.25
    static constexpr int  kRingTrack  = 20;     // the image's track 5, the ring's bits
    static constexpr int  kBelow      = 16;     // track 4, the last track written below the ring
    static constexpr int  kAbove      = 28;     // track 7, the first above it
    static constexpr int  kFirstRead  = 18;     // 4.5
    static constexpr int  kLastRead   = 27;     // 6.75

    //  Rings and tracks are fitted to a turn this many cells short of the
    //  measured one, about 2%. A write fitted to the whole turn runs past the
    //  seam when the motor turns a little slower, and destroys the sector
    //  that follows it.
    static constexpr size_t  kSeamMarginCells = 1000;

    //  The steps for a WOZ, NIB or NB2 file, each fitted to a turn of
    //  `turn` cells. E_INVALIDARG for no ring position or one past the
    //  module's, ERROR_INVALID_DATA for a file with no track 5, a ring
    //  that doesn't fit the turn, or arcs between tracks 4 and 7. With
    //  `erases`, the erases are at those positions in place of kFirstErase
    //  to kLastErase.
    static HRESULT  BuildSteps (std::span<const Byte> fileBytes, std::span<const int> rings, size_t turn, std::vector<FatTrackStep> & outSteps, std::span<const int> erases = {});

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
};
