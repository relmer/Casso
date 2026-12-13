#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackSample
//
//  What the Apple read in one revolution at one quarter-track position: the
//  four bytes of the scan data, and the strength computed from them. The
//  strength is 0 for a position with no data and 1 for one that reads as
//  well as a whole track of 16 sectors.
//
////////////////////////////////////////////////////////////////////////////////

struct QuarterTrackSample
{
    int    position    = 0;
    int    nibbleUnits = 0;
    int    prologues   = 0;
    int    goodFields  = 0;
    bool   hasNoSync   = false;
    bool   isScanned   = false;
    float  strength    = 0.0f;
};





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackFindingKind, QuarterTrackFinding
//
//  An off-center track is a whole track whose strongest position within two
//  quarter steps is not the whole-track position. offsetQuarters is that
//  position minus the whole-track one, from -2 to +2, and the strengths are
//  the whole-track position's and the strongest one's. A track 0 mismatch is
//  the first and final reads of track 0 differing: the strengths are the
//  first read's and the final read's, and the offset is 0.
//
////////////////////////////////////////////////////////////////////////////////

enum class QuarterTrackFindingKind : Byte
{
    OffCenterTrack,
    Track0Mismatch
};



struct QuarterTrackFinding
{
    QuarterTrackFindingKind  kind             = QuarterTrackFindingKind::OffCenterTrack;
    int                      track            = 0;
    int                      offsetQuarters   = 0;
    float                    expectedStrength = 0.0f;
    float                    foundStrength    = 0.0f;
};





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan
//
//  The quarter-track scan, test id 3. It reads and never writes. For each of
//  140 positions the Apple reads one revolution and counts the valid nibbles
//  divided by 32, the D5 AA 96 prologues, and the address fields with a good
//  checksum. The results area is the 8-byte header, then 140 positions of 4
//  bytes (nibbles / 32, prologues, good fields, flags with bit 0 set when no
//  sync was found), then 4 more bytes: the final re-read of track 0, taken
//  after the arm steps back from the last position. A scan that ended early
//  has no re-read, and a position past its last is 4 zero bytes. CMDDTSCANR is
//  the first position, then 4 bytes for each position of the group. The
//  re-read is a CMDDTSCANR of position 140 alone.
//
//  A sample's strength is the weighted sum of three ratios, each capped at 1:
//  the nibble count against a full revolution, the prologues against 16, and
//  the good fields against 16. The good fields have the most weight, because
//  noise from a position with no data has nibbles but no good fields.
//
////////////////////////////////////////////////////////////////////////////////

class QuarterTrackScan : public IAppleDiagnostic
{
public:
    static constexpr Byte    kTestId                = 3;
    static constexpr Byte    kModuleId              = 6;
    static constexpr int     kTrackCount            = 35;
    static constexpr int     kPositionsPerTrack     = 4;
    static constexpr int     kPositionCount         = kTrackCount * kPositionsPerTrack;
    static constexpr int     kRereadPosition        = kPositionCount;
    static constexpr size_t  kBytesPerPosition      = 4;
    static constexpr size_t  kResultsHeaderSize     = 8;
    static constexpr size_t  kPositionsSize         = (size_t) kPositionCount * kBytesPerPosition;
    static constexpr size_t  kResultsAreaSize       = kResultsHeaderSize + kPositionsSize;
    static constexpr size_t  kResultsAreaFullSize   = kResultsAreaSize + kBytesPerPosition;
    static constexpr Byte    kMaxStatus             = 5;
    static constexpr Byte    kNoSyncFlag            = 0x01;
    static constexpr Byte    kKnownFlags            = kNoSyncFlag;

    //  A revolution of a DOS 3.3 track has about 6,300 valid nibbles, which is
    //  196 units of 32. A position with 192 or more units counts as full.
    static constexpr int     kFullNibbleUnits       = 192;
    static constexpr int     kFullPrologues         = 16;
    static constexpr int     kFullGoodFields        = 16;

    static constexpr float   kNibbleWeight          = 0.2f;
    static constexpr float   kPrologueWeight        = 0.3f;
    static constexpr float   kGoodFieldWeight       = 0.5f;

    //  A position has data from this strength up, which is 8 of the 16
    //  sectors with a good address field and the nibbles to match.
    static constexpr float   kDataStrength          = 0.5f;

    //  A neighbor is stronger than the whole-track position by at least this
    //  much to flag the track as off center, so a few missed fields on a
    //  position don't.
    static constexpr float   kOffCenterMargin       = 0.2f;

    //  The farthest position from a whole track that is a candidate for the
    //  track's data: half a track.
    static constexpr int     kMaxOffsetQuarters     = 2;

    //  The final re-read of track 0 differs from the first when their
    //  strengths are this far apart.
    static constexpr float   kTrack0MismatchDelta   = 0.25f;

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Quarter-track scan"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return false; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    static HRESULT  DecodePositions (std::span<const Byte> payload, int & outFirstPosition, std::vector<QuarterTrackSample> & outSamples);
    static HRESULT  DecodeSamples   (std::span<const Byte> results, std::vector<QuarterTrackSample> & outSamples, QuarterTrackSample & outReread);
    static void     FindFindings    (const std::vector<QuarterTrackSample> & samples, const QuarterTrackSample & reread, std::vector<QuarterTrackFinding> & outFindings);

    static float        ComputeStrength  (int nibbleUnits, int prologues, int goodFields, bool hasNoSync);
    static std::string  GetFindingText   (const QuarterTrackFinding & finding);

private:
    static constexpr size_t  kOffsetTestId  = 0;
    static constexpr size_t  kOffsetStatus  = 1;
    static constexpr size_t  kOffsetSlot    = 2;
    static constexpr size_t  kOffsetDrive   = 3;
    static constexpr size_t  kOffsetData    = kResultsHeaderSize;

    static constexpr size_t  kByteNibbles   = 0;
    static constexpr size_t  kBytePrologues = 1;
    static constexpr size_t  kByteFields    = 2;
    static constexpr size_t  kByteFlags     = 3;

    static void  ReadSample      (std::span<const Byte> bytes, int position, QuarterTrackSample & outSample);
    static bool  IsNeighborsHalf (const std::vector<QuarterTrackSample> & samples, int whole, int side, int distance);
};
