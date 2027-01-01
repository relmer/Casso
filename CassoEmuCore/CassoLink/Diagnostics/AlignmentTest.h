#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AlignRead
//
//  One read of the alignment test at one position: whether the Apple made
//  it, the address fields with a good checksum by their track byte (the
//  test track's lower neighbor, the test track, its higher neighbor, and any
//  other), and the address field prologues.
//
////////////////////////////////////////////////////////////////////////////////

struct AlignRead
{
    bool  isMade       = false;
    int   lowerFields  = 0;
    int   trackFields  = 0;
    int   higherFields = 0;
    int   otherFields  = 0;
    int   prologues    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AlignTrack
//
//  The reads of one test track, at 2 and 1 quarter steps below it, at it,
//  and 1 and 2 quarter steps above it, in that order: fromBelow after the
//  arm came up to each position, and fromAbove after it came down.
//
////////////////////////////////////////////////////////////////////////////////

struct AlignTrack
{
    static constexpr size_t  kOffsetCount = 5;

    using Reads = std::array<AlignRead, kOffsetCount>;

    int    track     = 0;
    bool   isTested  = false;
    Reads  fromBelow {};
    Reads  fromAbove {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentRun
//
//  An alignment test's reads: each test track's, and track 0 read again at
//  the end.
//
////////////////////////////////////////////////////////////////////////////////

struct AlignmentRun
{
    std::vector<AlignTrack>  tracks;
    AlignRead                track0Last;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AlignLevel, AlignFindingKind, AlignFinding
//
//  The three findings of the alignment test, each green, yellow, or red.
//  quarterSteps is the centering estimate for Centering, positive toward
//  the higher tracks, and the difference between the two directions for
//  Repeatability. isMeasured is false when the finding can't be computed
//  from the reads.
//
////////////////////////////////////////////////////////////////////////////////

enum class AlignLevel : Byte
{
    Green,
    Yellow,
    Red
};



enum class AlignFindingKind : Byte
{
    Centering,
    Repeatability,
    TrackZero
};



struct AlignFinding
{
    AlignFindingKind  kind         = AlignFindingKind::Centering;
    AlignLevel        level        = AlignLevel::Green;
    bool              isMeasured   = false;
    double            quarterSteps = 0.0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentResult
//
//  The outcome of a run: whether the disk could be used, and with one that
//  could, the three findings in the order of AlignFindingKind.
//
////////////////////////////////////////////////////////////////////////////////

struct AlignmentResult
{
    static constexpr size_t  kFindingCount = 3;

    bool                                     isUsable = false;
    std::array<AlignFinding, kFindingCount>  findings {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest
//
//  The alignment test, test id 6, in the step test module. It writes
//  nothing, and runs on a disk without copy protection written by a drive
//  known to be good. See StepTest.s for the reads the Apple makes.
//
//  The results area is the 8-byte header, then each test track's reads,
//  50 bytes each, then the read of track 0 at the end. A read is 5 bytes:
//  the fields of the lower neighbor, the track and the higher neighbor,
//  other fields, and prologues; 0xFF in all 5 is a read not made.
//  CMDSTALIGNR is a track and its 50 bytes, or kEndTrack and one read.
//
//  The centering estimate is where the reads change from a track to its
//  neighbor. A real head reads only the track at a quarter step from it, and
//  changes to the neighbor within about a quarter step of halfway, where a
//  centered head reads few fields of either. So at each edge of a track the
//  neighbor's shares of the reads at 1 and 2 quarter steps are added: a half
//  for a centered head, and one more for each quarter step toward that
//  neighbor.
//
//  The thresholds are provisional until the test runs on a disk from another
//  drive.
//
////////////////////////////////////////////////////////////////////////////////

class AlignmentTest : public IAppleDiagnostic
{
public:
    static constexpr Byte    kTestId            = 6;
    static constexpr Byte    kModuleId          = 7;
    static constexpr size_t  kTrackCount        = 8;
    static constexpr int     kPositionsPerTrack = 4;
    static constexpr int     kHalfway           = 2;
    static constexpr int     kRevolutions       = 4;
    static constexpr size_t  kReadSize          = 5;
    static constexpr size_t  kTrackSize         = 2 * AlignTrack::kOffsetCount * kReadSize;
    static constexpr size_t  kResultsHeaderSize = 8;
    static constexpr size_t  kOffsetTracks      = kResultsHeaderSize;
    static constexpr size_t  kOffsetTrack0      = kOffsetTracks + kTrackCount * kTrackSize;
    static constexpr size_t  kResultsAreaSize   = kOffsetTrack0 + kReadSize;
    static constexpr Byte    kEndTrack          = 0xFF;
    static constexpr Byte    kNotRead           = 0xFF;
    static constexpr size_t  kAtTrack           = 2;
    static constexpr size_t  kBelowHalfway      = 0;
    static constexpr size_t  kBelowQuarter      = 1;
    static constexpr size_t  kAboveQuarter      = 3;
    static constexpr size_t  kAboveHalfway      = 4;
    static constexpr int     kSectorsPerTrack   = 16;
    static constexpr int     kFullFields        = kRevolutions * kSectorsPerTrack;

    static constexpr std::array<int, kTrackCount>  kTestTracks = { 0, 1, 2, 16, 17, 32, 33, 34 };

    //  A disk can be used when every test track's read at the track, from
    //  below, has this many of its fields, a revolution's worth. The module
    //  stops at a track with fewer (ALUSE in StepTest.s).
    static constexpr int     kMinUsableFields   = 16;

    //  The head is centered within this many quarter steps, and off center
    //  in red from the second limit. Provisional, until the test runs on
    //  real drives.
    static constexpr double  kCenteredLimit     = 0.5;
    static constexpr double  kOffCenterRedLimit = 1.0;

    //  The offsets from the two directions are green within this many
    //  quarter steps of each other, and red from the second limit.
    //  Provisional, until the test runs on real drives.
    static constexpr double  kRepeatLimit       = 0.5;
    static constexpr double  kRepeatRedLimit    = 1.0;

    //  Track 0 reads well with this share of a full read's fields, 4
    //  revolutions of 16 sectors, all of them track 0. Provisional, until
    //  the test runs on real drives.
    static constexpr double  kTrackZeroShare    = 0.75;

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Alignment test"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return false; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    static void     InitRun       (AlignmentRun & outRun);
    static HRESULT  DecodeResults (std::span<const Byte> results, AlignmentRun & outRun);
    static HRESULT  DecodeReply   (std::span<const Byte> payload, AlignmentRun & ioRun);
    static void     BuildResults  (const AlignmentRun & run, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults);

    static void        Evaluate            (const AlignmentRun & run, AlignmentResult & outResult);
    static bool        IsUsable            (const AlignmentRun & run);
    static bool        TryGetCentering     (const AlignmentRun & run, double & outQuarterSteps);
    static bool        TryGetRepeatability (const AlignmentRun & run, double & outQuarterSteps);
    static bool        TryGetTrackOffset   (const AlignTrack & track, bool isFromBelow, double & outQuarterSteps);
    static AlignLevel  GetTrackZeroLevel   (const AlignmentRun & run);
    static AlignLevel  GetWorstLevel       (const AlignmentResult & result);
    static int         GetGoodFields       (const AlignRead & read);

    static std::string  GetFindingText  (const AlignFinding & finding);
    static std::string  GetUnusableText ();
    static std::string  GetSummaryText  (const AlignmentResult & result);

private:
    static constexpr size_t  kOffsetStatus = 1;
    static constexpr size_t  kOffsetSlot   = 2;
    static constexpr size_t  kOffsetDrive  = 3;

    using AlignReads = AlignTrack::Reads;

    //  The offsets at the lower and upper edges of one or more tracks.
    struct EdgeSums
    {
        double  sums[2]   = {};
        int     counts[2] = {};
    };

    static AlignRead   ReadRead              (std::span<const Byte> bytes);
    static void        ReadTrack             (std::span<const Byte> bytes, AlignTrack & outTrack);
    static void        WriteRead             (const AlignRead & read, std::vector<Byte> & ioResults, size_t at);
    static AlignLevel  GetLevel              (double quarterSteps, double limit, double redLimit);
    static double      GetNeighborShare      (int neighborFields, int trackFields);
    static bool        TryGetEdgeOffset      (const AlignTrack & track, const AlignReads & reads, bool isUpperEdge, double & outQuarterSteps);
    static bool        TryJoinEdges          (const EdgeSums & edges, double & outQuarterSteps);
    static void        AddEdges              (const AlignTrack & track, bool isFromBelow, EdgeSums & ioEdges);
    static bool        TryGetDirectionOffset (const AlignmentRun & run, bool isFromBelow, double & outQuarterSteps);
};
