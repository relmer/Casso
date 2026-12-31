#include "Pch.h"

#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::InitRun
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::InitRun (StepperRun & outRun)
{
    outRun = StepperRun {};

    outRun.tracks.resize    ((size_t) kTrackCount);
    outRun.positions.resize ((size_t) kPositionCount);

    for (int track = 0; track < kTrackCount; track++)
    {
        outRun.tracks[(size_t) track].stage    = kStageTracks;
        outRun.tracks[(size_t) track].position = track * kPositionsPerTrack;
    }

    for (int position = 0; position < kPositionCount; position++)
    {
        outRun.positions[(size_t) position].stage    = kStageQuarters;
        outRun.positions[(size_t) position].position = position;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::ReadRead
//
//  0xFF, 0xFF is a read not made, and a position byte of 0xFF one with no
//  fields.
//
////////////////////////////////////////////////////////////////////////////////

StepRead StepperTest::ReadRead (std::span<const Byte> bytes)
{
    StepRead  read;



    read.isMade = !(bytes[0] == kNotRead && bytes[1] == kNotRead);

    if (read.isMade)
    {
        read.goodFields = bytes[0];
        read.position   = (bytes[1] == kNotRead) ? StepRead::kNoPosition : (int) bytes[1];
    }

    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::ReadSets
//
//  A track's or a position's bytes: the reads from above, then for a
//  position those from below, each below, at, and above. A result is tested
//  when any read was made.
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::ReadSets (std::span<const Byte> bytes, bool hasBelow, StepResult & outResult)
{
    size_t  reads = hasBelow ? outResult.fromAbove.size() + outResult.fromBelow.size() : outResult.fromAbove.size();



    outResult.isTested = false;

    for (size_t at = 0; at < reads; at++)
    {
        StepRead  read = ReadRead (bytes.subspan (at * kReadSize, kReadSize));

        if (at < outResult.fromAbove.size())
        {
            outResult.fromAbove[at] = read;
        }
        else
        {
            outResult.fromBelow[at - outResult.fromAbove.size()] = read;
        }

        outResult.isTested = outResult.isTested || read.isMade;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::WriteRead
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::WriteRead (const StepRead & read, std::vector<Byte> & ioResults, size_t at)
{
    ioResults[at]     = read.isMade ? (Byte) read.goodFields : kNotRead;
    ioResults[at + 1] = (read.isMade && read.position != StepRead::kNoPosition) ? (Byte) read.position : kNotRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::WriteSets
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::WriteSets (const StepResult & result, bool hasBelow, std::vector<Byte> & ioResults, size_t at)
{
    for (const StepRead & read : result.fromAbove)
    {
        WriteRead (read, ioResults, at);
        at += kReadSize;
    }

    if (hasBelow)
    {
        for (const StepRead & read : result.fromBelow)
        {
            WriteRead (read, ioResults, at);
            at += kReadSize;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::BuildResults
//
//  The pass is 2 when a position was tested, as after stage 1, and 1
//  otherwise. A run with fewer tracks or positions than the area has the
//  rest not read.
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::BuildResults (const StepperRun & run, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults)
{
    bool  hasPosition = CountTested (run.positions) > 0;



    outResults.assign (kResultsAreaSize, kNotRead);
    std::fill (outResults.begin(), outResults.begin() + kResultsHeaderSize, (Byte) 0);

    outResults[0]             = kTestId;
    outResults[kOffsetStatus] = status;
    outResults[kOffsetSlot]   = slot;
    outResults[kOffsetDrive]  = drive;
    outResults[kOffsetPass]   = hasPosition ? kStageQuarters + 1 : kStageTracks + 1;

    for (size_t track = 0; track < run.tracks.size() && track < (size_t) kTrackCount; track++)
    {
        WriteSets (run.tracks[track], false, outResults, kOffsetTracks + track * kTrackSize);
    }

    for (size_t position = 0; position < run.positions.size() && position < (size_t) kPositionCount; position++)
    {
        WriteSets (run.positions[position], true, outResults, kOffsetPositions + position * kPositionSize);
    }

    WriteRead (run.track0First, outResults, kOffsetTrack0);
    WriteRead (run.track0Last,  outResults, kOffsetTrack0 + kReadSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::DecodeResults
//
//  ERROR_INVALID_DATA for a results area too short for the stepper test's
//  data.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StepperTest::DecodeResults (std::span<const Byte> results, StepperRun & outRun)
{
    HRESULT  hr      = S_OK;
    bool     isWhole = results.size() >= kResultsAreaSize;



    InitRun (outRun);

    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t track = 0; track < outRun.tracks.size(); track++)
    {
        ReadSets (results.subspan (kOffsetTracks + track * kTrackSize, kTrackSize), false, outRun.tracks[track]);
    }

    for (size_t position = 0; position < outRun.positions.size(); position++)
    {
        ReadSets (results.subspan (kOffsetPositions + position * kPositionSize, kPositionSize), true, outRun.positions[position]);
    }

    outRun.track0First = ReadRead (results.subspan (kOffsetTrack0, kReadSize));
    outRun.track0Last  = ReadRead (results.subspan (kOffsetTrack0 + kReadSize, kReadSize));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::DecodeReply
//
//  One CMDSTSTEPR into the run: a track's reads, a position's, or one read of
//  track 0, by the payload's length. ERROR_INVALID_DATA for any
//  other length, or a track or position out of range. The run must have
//  come from InitRun or DecodeResults.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StepperTest::DecodeReply (std::span<const Byte> payload, StepperRun & ioRun)
{
    HRESULT  hr        = S_OK;
    bool     isSized   = ioRun.tracks.size() == (size_t) kTrackCount && ioRun.positions.size() == (size_t) kPositionCount;
    bool     hasData   = !payload.empty();
    bool     isInRange = false;
    size_t   index     = 0;



    CBRAEx (isSized, E_INVALIDARG);
    CBREx (hasData, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    index = payload[0];

    if (payload.size() == 1 + kReadSize)
    {
        isInRange = payload[0] == kTrack0First || payload[0] == kTrack0Last;
        CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        (payload[0] == kTrack0First ? ioRun.track0First : ioRun.track0Last) = ReadRead (payload.subspan (1, kReadSize));
    }
    else if (payload.size() == 1 + kTrackSize)
    {
        isInRange = index < ioRun.tracks.size();
        CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        ReadSets (payload.subspan (1), false, ioRun.tracks[index]);
    }
    else
    {
        isInRange = payload.size() == 1 + kPositionSize && index < ioRun.positions.size();
        CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        ReadSets (payload.subspan (1), true, ioRun.positions[index]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::CountTested
//
////////////////////////////////////////////////////////////////////////////////

int StepperTest::CountTested (const std::vector<StepResult> & results)
{
    return (int) std::count_if (results.begin(), results.end(), [] (const StepResult & result) { return result.isTested; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::IsGoodRead
//
//  A read made, with kMinGoodFields or more fields, that found `position`.
//
////////////////////////////////////////////////////////////////////////////////

bool StepperTest::IsGoodRead (const StepRead & read, int position)
{
    return read.isMade && read.goodFields >= kMinGoodFields && read.position == position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::HasTested
//
////////////////////////////////////////////////////////////////////////////////

bool StepperTest::HasTested (const StepperRun & run)
{
    auto  isTested = [] (const StepResult & result) { return result.isTested; };



    return run.track0First.isMade
        || std::any_of (run.tracks.begin(),    run.tracks.end(),    isTested)
        || std::any_of (run.positions.begin(), run.positions.end(), isTested);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::FindAtResult
//
//  A read at the center that found another position with enough fields is a
//  missed step. Otherwise the center failing both ways is unreadable. In
//  stage 1 a side failing both ways is a short step, and any other failure
//  that differs by direction sets outIsDirectional. A read not made is not
//  a failure. Stage 0 reads from one direction only, so only its center is
//  judged.
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::FindAtResult (const StepResult & result, std::vector<StepFinding> & outFindings, bool & outIsDirectional)
{
    auto              isFailed  = [&result] (const StepRead & read) { return read.isMade && !IsGoodRead (read, result.position); };
    const StepRead  & aboveAt   = result.fromAbove[StepResult::kAt];
    const StepRead  & belowAt   = result.fromBelow[StepResult::kAt];
    bool              isStage1  = result.stage == kStageQuarters;
    bool              isMissed  = false;
    bool              anyFailed = false;
    int               found     = StepRead::kNoPosition;



    outIsDirectional = false;

    for (const StepRead * read : { &aboveAt, &belowAt })
    {
        if (!isMissed && read->isMade && read->goodFields >= kMinGoodFields && read->position != result.position)
        {
            isMissed = true;
            found    = read->position;
        }
    }

    if (isMissed)
    {
        outFindings.push_back ({ StepFindingKind::MissedStep, result.position, found });
        return;
    }

    if (isFailed (aboveAt) && (isFailed (belowAt) || !isStage1))
    {
        outFindings.push_back ({ StepFindingKind::Unreadable, result.position, StepRead::kNoPosition });
        return;
    }

    if (!isStage1)
    {
        return;
    }

    if ((isFailed (result.fromAbove[StepResult::kBelow]) && isFailed (result.fromBelow[StepResult::kBelow]))
     || (isFailed (result.fromAbove[StepResult::kAbove]) && isFailed (result.fromBelow[StepResult::kAbove])))
    {
        outFindings.push_back ({ StepFindingKind::ShortStep, result.position, StepRead::kNoPosition });
        return;
    }

    for (size_t at = 0; at < result.fromAbove.size(); at++)
    {
        anyFailed = anyFailed || isFailed (result.fromAbove[at]) || isFailed (result.fromBelow[at]);
    }

    outIsDirectional = anyFailed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::IsReadOneWay
//
//  Whether the read at the center fails in just one direction. The head reads
//  a track half a track away when it arrives from that track's side, so an arm
//  that stops a quarter step short from each direction reads its center in one
//  direction only.
//
////////////////////////////////////////////////////////////////////////////////

bool StepperTest::IsReadOneWay (const StepResult & result)
{
    const StepRead  & above = result.fromAbove[StepResult::kAt];
    const StepRead  & below = result.fromBelow[StepResult::kAt];



    return above.isMade && below.isMade && IsGoodRead (above, result.position) != IsGoodRead (below, result.position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::GetMiss
//
//  Each position is written after the head moves outward, so the reads made
//  after it moves inward are from where it stops after a change of direction. When
//  the outward side fails and the inward side reads, the head stopped short of
//  the position. When the inward side fails and the outward side reads, it
//  went past.
//
////////////////////////////////////////////////////////////////////////////////

StepMiss StepperTest::GetMiss (const StepResult & result)
{
    const StepRead  & below     = result.fromBelow[StepResult::kBelow];
    const StepRead  & above     = result.fromBelow[StepResult::kAbove];
    bool              isBelowOk = IsGoodRead (below, result.position);
    bool              isAboveOk = IsGoodRead (above, result.position);



    if (!below.isMade || !above.isMade || isBelowOk == isAboveOk)
    {
        return StepMiss::Unknown;
    }

    return isAboveOk ? StepMiss::Undershoot : StepMiss::Overshoot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::GetMostMissed
//
//  The miss more than half of the findings have, or Unknown.
//
////////////////////////////////////////////////////////////////////////////////

StepMiss StepperTest::GetMostMissed (const std::vector<StepFinding> & findings)
{
    for (StepMiss miss : { StepMiss::Undershoot, StepMiss::Overshoot })
    {
        size_t  count = (size_t) std::count_if (findings.begin(), findings.end(), [miss] (const StepFinding & each) { return each.miss == miss; });



        if (count * 2 > findings.size())
        {
            return miss;
        }
    }

    return StepMiss::Unknown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::FindFindings
//
//  Each tested track and position, then the direction-dependent positions:
//  one backlash finding when they are kBacklashShare or more of the
//  positions tested, or a finding for each: a short step when its center reads
//  in one direction only (IsReadOneWay). Then track 0, when both its
//  reads were made: a fault when either failed.
//
////////////////////////////////////////////////////////////////////////////////

void StepperTest::FindFindings (const StepperRun & run, std::vector<StepFinding> & outFindings)
{
    std::vector<StepFinding>  directional;
    int                       tested        = 0;
    bool                      isDirectional = false;



    outFindings.clear();

    for (const StepResult & track : run.tracks)
    {
        if (track.isTested)
        {
            FindAtResult (track, outFindings, isDirectional);
        }
    }

    for (const StepResult & position : run.positions)
    {
        if (!position.isTested)
        {
            continue;
        }

        tested++;

        FindAtResult (position, outFindings, isDirectional);

        if (isDirectional)
        {
            directional.push_back ({ IsReadOneWay (position) ? StepFindingKind::ShortStep : StepFindingKind::DirectionDependent, position.position, StepRead::kNoPosition, GetMiss (position) });
        }
    }

    if (!directional.empty() && (double) directional.size() >= kBacklashShare * (double) tested)
    {
        outFindings.push_back ({ StepFindingKind::Backlash, 0, StepRead::kNoPosition, GetMostMissed (directional) });
    }
    else
    {
        outFindings.insert (outFindings.end(), directional.begin(), directional.end());
    }

    if (run.track0First.isMade && run.track0Last.isMade && (!IsGoodRead (run.track0First, 0) || !IsGoodRead (run.track0Last, 0)))
    {
        outFindings.push_back ({ StepFindingKind::TrackZero, 0, run.track0Last.position });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::FormatPosition
//
//  "17" for a whole track, and "17.25" for a quarter track.
//
////////////////////////////////////////////////////////////////////////////////

std::string StepperTest::FormatPosition (int position)
{
    if (position % kPositionsPerTrack == 0)
    {
        return std::format ("{}", position / kPositionsPerTrack);
    }

    return std::format ("{}", (double) position / kPositionsPerTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::GetFindingText
//
//  One line for the list of findings. A finding whose miss is known has the
//  miss in place of its kind.
//
////////////////////////////////////////////////////////////////////////////////

std::string StepperTest::GetFindingText (const StepFinding & finding)
{
    std::string  where = FormatPosition (finding.position);
    std::string  what  = (finding.kind == StepFindingKind::Backlash) ? std::string() : " track " + where;



    if (finding.miss == StepMiss::Undershoot)
    {
        return std::format ("The head undershoots{}: it stops short after changing direction", what);
    }

    if (finding.miss == StepMiss::Overshoot)
    {
        return std::format ("The head overshoots{}: it goes too far after changing direction", what);
    }

    switch (finding.kind)
    {
        case StepFindingKind::ShortStep:          return std::format ("Short step at track {}", where);
        case StepFindingKind::DirectionDependent: return std::format ("Track {} reads differently after moving inward than after moving outward", where);
        case StepFindingKind::Backlash:           return "The head stops in a different place moving inward than moving outward";
        case StepFindingKind::MissedStep:         return std::format ("Track {} reads as track {}", where, FormatPosition (finding.foundPosition));
        case StepFindingKind::Unreadable:         return std::format ("Track {} can't be read", where);
        case StepFindingKind::TrackZero:          return "Track 0 wasn't found again at the end of the test";
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::GetHealthyText
//
////////////////////////////////////////////////////////////////////////////////

std::string StepperTest::GetHealthyText()
{
    return "Every step lands correctly";
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepperTest::Decode
//
//  The summary is the healthy text with no findings, or the count of
//  findings. The slot and drive are copied when they are in range.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StepperTest::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT                   hr         = S_OK;
    StepperRun                run;
    std::vector<StepFinding>  findings;
    bool                      slotValid  = false;
    bool                      driveValid = false;



    hr = DecodeResults (results, run);
    CHR (hr);

    FindFindings (run, findings);

    slotValid  = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    outReport.testId  = kTestId;
    outReport.status  = (DiagnosticStatus) results[kOffsetStatus];
    outReport.summary = findings.empty() ? GetHealthyText() : std::format ("{} {}", findings.size(), findings.size() == 1 ? "finding" : "findings");

    outReport.results.assign (results.begin(), results.end());

    if (slotValid)
    {
        outReport.drive.slot = results[kOffsetSlot];
    }

    if (driveValid)
    {
        outReport.drive.drive = results[kOffsetDrive];
    }

Error:
    return hr;
}
