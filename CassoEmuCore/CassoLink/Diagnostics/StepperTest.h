#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StepRead
//
//  One read of the stepper test at one position: whether the Apple made it,
//  the address fields with the stepper test's volume and a good checksum, and
//  the position most of those fields were written at, or kNoPosition with
//  none.
//
////////////////////////////////////////////////////////////////////////////////

struct StepRead
{
    static constexpr int  kNoPosition = -1;

    bool  isMade     = false;
    int   goodFields = 0;
    int   position   = kNoPosition;
};





////////////////////////////////////////////////////////////////////////////////
//
//  StepResult
//
//  The reads of one track in stage 0 or one position in stage 1. position is
//  the quarter track written: 4 times the track in stage 0. Each set has the
//  reads a quarter track below the position, at it, and a quarter track
//  above it. fromAbove has the reads after the arm came down to the
//  position, and fromBelow those after it came up; stage 0 reads only from
//  above.
//
////////////////////////////////////////////////////////////////////////////////

struct StepResult
{
    static constexpr size_t  kBelow = 0;
    static constexpr size_t  kAt    = 1;
    static constexpr size_t  kAbove = 2;

    int                      stage     = 0;
    int                      position  = 0;
    bool                     isTested  = false;
    std::array<StepRead, 3>  fromAbove {};
    std::array<StepRead, 3>  fromBelow {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  StepperRun
//
//  A stepper test's results: stage 0's 35 tracks, stage 1's 140 positions,
//  and the reads of track 0 before and after stage 0.
//
////////////////////////////////////////////////////////////////////////////////

struct StepperRun
{
    std::vector<StepResult>  tracks;
    std::vector<StepResult>  positions;
    StepRead                 track0First;
    StepRead                 track0Last;
};





////////////////////////////////////////////////////////////////////////////////
//
//  StepFindingKind, StepFinding
//
//  A short step is a position whose reads on one side fail whichever way the
//  arm came, or whose center reads one way only. Direction-dependent is a position whose reads fail one way and
//  not the other; backlash is enough of them across the run. A missed step is
//  a read at a position that finds another position's fields. Unreadable is
//  a position that fails at its center both ways. A track 0 fault is track 0
//  not read as track 0 before or after stage 0. position is a quarter track,
//  and foundPosition the one a missed step read. miss is how a finding from one
//  direction missed: the head stopped short of the position after a change of
//  direction, or went past it.
//
////////////////////////////////////////////////////////////////////////////////

enum class StepFindingKind : Byte
{
    ShortStep,
    DirectionDependent,
    Backlash,
    MissedStep,
    Unreadable,
    TrackZero
};



enum class StepMiss : Byte
{
    Unknown,
    Undershoot,
    Overshoot
};



struct StepFinding
{
    StepFindingKind  kind          = StepFindingKind::ShortStep;
    int              position      = 0;
    int              foundPosition = StepRead::kNoPosition;
    StepMiss         miss          = StepMiss::Unknown;
};





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest
//
//  The stepper test, test id 5, in the step test module. It writes, so it runs
//  only through the disk check. Stage 0 writes and reads whole tracks, and
//  stage 1 quarter tracks; see StepTest.s for what the Apple does at each.
//
//  The results area is the 8-byte header, then stage 0's 35 tracks of 6
//  bytes, stage 1's 140 positions of 12 bytes, and the two reads of track 0.
//  A read is 2 bytes: the good fields, then the position most of them have,
//  0xFF for none. 0xFF, 0xFF is a read not made. CMDSTSTEPR is a track or a
//  position, then its reads, or kTrack0First or kTrack0Last and one read.
//
//  The thresholds are provisional until the test runs on real drives.
//
////////////////////////////////////////////////////////////////////////////////

class StepperTest : public IAppleDiagnostic
{
public:
    static constexpr Byte    kTestId             = 5;
    static constexpr Byte    kModuleId           = 7;
    static constexpr Byte    kStageTracks        = 0;
    static constexpr Byte    kStageQuarters      = 1;
    static constexpr int     kTrackCount         = 35;
    static constexpr int     kPositionsPerTrack  = 4;
    static constexpr int     kPositionCount      = kTrackCount * kPositionsPerTrack;
    static constexpr size_t  kReadSize           = 2;
    static constexpr size_t  kTrackSize          = 3 * kReadSize;
    static constexpr size_t  kPositionSize       = 6 * kReadSize;
    static constexpr size_t  kResultsHeaderSize  = 8;
    static constexpr size_t  kOffsetTracks       = kResultsHeaderSize;
    static constexpr size_t  kOffsetPositions    = kOffsetTracks + (size_t) kTrackCount * kTrackSize;
    static constexpr size_t  kOffsetTrack0       = kOffsetPositions + (size_t) kPositionCount * kPositionSize;
    static constexpr size_t  kResultsAreaSize    = kOffsetTrack0 + 2 * kReadSize;
    static constexpr Byte    kTrack0First        = 0xFE;
    static constexpr Byte    kTrack0Last         = 0xFF;
    static constexpr Byte    kNotRead            = 0xFF;

    //  A read finds its position from this many good address fields of the
    //  16 written. Provisional, until the test runs on real drives.
    static constexpr int     kMinGoodFields      = 12;

    //  Direction-dependent positions are one backlash finding when they are
    //  at least this share of the positions tested. Provisional, until the
    //  test runs on real drives.
    static constexpr double  kBacklashShare      = 0.5;

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Stepper test"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return true; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    static HRESULT  DecodeResults (std::span<const Byte> results, StepperRun & outRun);
    static HRESULT  DecodeReply   (std::span<const Byte> payload, StepperRun & ioRun);
    static void     FindFindings  (const StepperRun & run, std::vector<StepFinding> & outFindings);
    static void     FindAtResult  (const StepResult & result, std::vector<StepFinding> & outFindings, bool & outIsDirectional);
    static bool     IsGoodRead    (const StepRead & read, int position);
    static bool     IsReadOneWay  (const StepResult & result);
    static StepMiss GetMiss       (const StepResult & result);
    static StepMiss GetMostMissed (const std::vector<StepFinding> & findings);
    static bool     HasTested     (const StepperRun & run);
    static int      CountTested   (const std::vector<StepResult> & results);

    static std::string  GetFindingText  (const StepFinding & finding);
    static std::string  GetHealthyText  ();
    static std::string  FormatPosition  (int position);

    //  A fresh run: every track and position with its position and stage, and
    //  nothing tested.
    static void  InitRun (StepperRun & outRun);

    //  The results area of a run, as the Apple stores it, with the header's
    //  status, slot, and drive.
    static void  BuildResults (const StepperRun & run, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults);

private:
    static constexpr size_t  kOffsetStatus = 1;
    static constexpr size_t  kOffsetSlot   = 2;
    static constexpr size_t  kOffsetDrive  = 3;

    static constexpr size_t  kOffsetPass   = 4;

    static StepRead  ReadRead   (std::span<const Byte> bytes);
    static void      ReadSets   (std::span<const Byte> bytes, bool hasBelow, StepResult & outResult);
    static void      WriteRead  (const StepRead & read, std::vector<Byte> & ioResults, size_t at);
    static void      WriteSets  (const StepResult & result, bool hasBelow, std::vector<Byte> & ioResults, size_t at);
};
