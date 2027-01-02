#include "Pch.h"

#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::InitRun
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTest::InitRun (AlignmentRun & outRun)
{
    outRun = AlignmentRun {};

    outRun.tracks.resize (kTrackCount);

    for (size_t index = 0; index < kTrackCount; index++)
    {
        outRun.tracks[index].track = kTestTracks[index];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::ReadRead
//
//  0xFF in the prologues byte is a read not made: a read stops at 64
//  prologues, so a read made never has 0xFF there.
//
////////////////////////////////////////////////////////////////////////////////

AlignRead AlignmentTest::ReadRead (std::span<const Byte> bytes)
{
    constexpr size_t  kLower     = 0;
    constexpr size_t  kTrack     = 1;
    constexpr size_t  kHigher    = 2;
    constexpr size_t  kOther     = 3;
    constexpr size_t  kPrologues = 4;
    AlignRead         read;



    read.isMade = bytes[kPrologues] != kNotRead;

    if (read.isMade)
    {
        read.lowerFields  = bytes[kLower];
        read.trackFields  = bytes[kTrack];
        read.higherFields = bytes[kHigher];
        read.otherFields  = bytes[kOther];
        read.prologues    = bytes[kPrologues];
    }

    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::ReadTrack
//
//  A track's 10 reads, from below and then from above. A track is tested
//  when any read was made.
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTest::ReadTrack (std::span<const Byte> bytes, AlignTrack & outTrack)
{
    outTrack.isTested = false;

    for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
    {
        outTrack.fromBelow[offset] = ReadRead (bytes.subspan (offset * kReadSize, kReadSize));
        outTrack.fromAbove[offset] = ReadRead (bytes.subspan ((AlignTrack::kOffsetCount + offset) * kReadSize, kReadSize));
        outTrack.isTested          = outTrack.isTested || outTrack.fromBelow[offset].isMade || outTrack.fromAbove[offset].isMade;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::WriteRead
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTest::WriteRead (const AlignRead & read, std::vector<Byte> & ioResults, size_t at)
{
    const Byte  bytes[kReadSize] = { (Byte) read.lowerFields, (Byte) read.trackFields, (Byte) read.higherFields, (Byte) read.otherFields, (Byte) read.prologues };



    for (size_t index = 0; index < kReadSize; index++)
    {
        ioResults[at + index] = read.isMade ? bytes[index] : kNotRead;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::BuildResults
//
//  The results area of a run, as the Apple stores it, with the header's
//  status, slot, and drive.
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTest::BuildResults (const AlignmentRun & run, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults)
{
    size_t  at = 0;



    outResults.assign (kResultsAreaSize, kNotRead);
    std::fill (outResults.begin(), outResults.begin() + kResultsHeaderSize, (Byte) 0);

    outResults[0]             = kTestId;
    outResults[kOffsetStatus] = status;
    outResults[kOffsetSlot]   = slot;
    outResults[kOffsetDrive]  = drive;

    for (size_t index = 0; index < run.tracks.size() && index < kTrackCount; index++)
    {
        at = kOffsetTracks + index * kTrackSize;

        for (size_t offset = 0; offset < AlignTrack::kOffsetCount; offset++)
        {
            WriteRead (run.tracks[index].fromBelow[offset], outResults, at + offset * kReadSize);
            WriteRead (run.tracks[index].fromAbove[offset], outResults, at + (AlignTrack::kOffsetCount + offset) * kReadSize);
        }
    }

    WriteRead (run.track0Last, outResults, kOffsetTrack0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::DecodeResults
//
//  ERROR_INVALID_DATA for a results area too short for the alignment
//  test's data.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AlignmentTest::DecodeResults (std::span<const Byte> results, AlignmentRun & outRun)
{
    HRESULT  hr      = S_OK;
    bool     isWhole = results.size() >= kResultsAreaSize;



    InitRun (outRun);

    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t index = 0; index < kTrackCount; index++)
    {
        ReadTrack (results.subspan (kOffsetTracks + index * kTrackSize, kTrackSize), outRun.tracks[index]);
    }

    outRun.track0Last = ReadRead (results.subspan (kOffsetTrack0, kReadSize));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::DecodeReply
//
//  One CMDSTALIGNR into the run: a test track's reads, or kEndTrack and the
//  read of track 0 at the end. ERROR_INVALID_DATA for any other length or a
//  track that isn't a test track. The run must have come from InitRun or
//  DecodeResults.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AlignmentTest::DecodeReply (std::span<const Byte> payload, AlignmentRun & ioRun)
{
    HRESULT  hr         = S_OK;
    bool     isSized    = ioRun.tracks.size() == kTrackCount;
    bool     isEnd      = payload.size() == 1 + kReadSize && payload[0] == kEndTrack;
    bool     isTrack    = payload.size() == 1 + kTrackSize;
    bool     isKnown    = false;
    size_t   index      = 0;



    CBRAEx (isSized, E_INVALIDARG);

    if (isEnd)
    {
        ioRun.track0Last = ReadRead (payload.subspan (1, kReadSize));
    }
    else
    {
        CBREx (isTrack, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (index = 0; index < kTrackCount; index++)
        {
            if (kTestTracks[index] == (int) payload[0])
            {
                isKnown = true;
                break;
            }
        }

        CBREx (isKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        ReadTrack (payload.subspan (1), ioRun.tracks[index]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetGoodFields
//
////////////////////////////////////////////////////////////////////////////////

int AlignmentTest::GetGoodFields (const AlignRead & read)
{
    return read.lowerFields + read.trackFields + read.higherFields + read.otherFields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetNeighborShare
//
//  The share of a full read that comes from a track's neighbor, from 0 to 1.
//  Where the two tracks are equally strong, a head reads few fields of
//  either, so the fields missing from a full read count half to each.
//
////////////////////////////////////////////////////////////////////////////////

double AlignmentTest::GetNeighborShare (int neighborFields, int trackFields)
{
    constexpr double  kEvenShare = 0.5;
    int               missing    = std::max (kFullFields - neighborFields - trackFields, 0);
    int               total      = neighborFields + trackFields + missing;



    return (neighborFields + kEvenShare * missing) / total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetEdgeOffset
//
//  The head's offset in quarter steps at one edge of a track, from the reads
//  a quarter step and two quarter steps past it in one direction. A centered
//  head has the change to the neighbor at two quarter steps, a total share
//  of kCenteredShare. Positive is toward the higher tracks. False for an
//  edge with no neighbor, the outside of the first track and the inside of
//  the last one, and for reads not made.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetEdgeOffset (const AlignTrack & track, const AlignReads & reads, bool isUpperEdge, double & outQuarterSteps)
{
    constexpr double   kCenteredShare = 0.5;
    const AlignRead  & nearRead       = reads[isUpperEdge ? kAboveQuarter : kBelowQuarter];
    const AlignRead  & farRead        = reads[isUpperEdge ? kAboveHalfway : kBelowHalfway];
    int                lastEdge       = isUpperEdge ? kTestTracks.back() : kTestTracks.front();
    bool               hasEdge        = track.isTested && track.track != lastEdge && nearRead.isMade && farRead.isMade;
    double             share          = 0.0;



    if (!hasEdge)
    {
        return false;
    }

    for (const AlignRead * read : { &nearRead, &farRead })
    {
        share += GetNeighborShare (isUpperEdge ? read->higherFields : read->lowerFields, read->trackFields);
    }

    outQuarterSteps = isUpperEdge ? share - kCenteredShare : kCenteredShare - share;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryJoinEdges
//
//  The head's offset from the edges on the two sides of the tracks. The
//  reads go two quarter steps from a track, so the edge the head is away
//  from measures half a quarter step at most. Past that, the other edge is
//  the offset; within it, the offset is the mean of the two. False when
//  neither edge has a read.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryJoinEdges (const EdgeSums & edges, double & outQuarterSteps)
{
    constexpr double  kTwoEdgeLimit = 0.5;
    double            lower         = (edges.counts[0] > 0) ? edges.sums[0] / edges.counts[0] : 0.0;
    double            upper         = (edges.counts[1] > 0) ? edges.sums[1] / edges.counts[1] : 0.0;
    bool              hasBoth       = edges.counts[0] > 0 && edges.counts[1] > 0;



    outQuarterSteps = (std::fabs (lower) > std::fabs (upper)) ? lower : upper;

    if (hasBoth && std::fabs (outQuarterSteps) <= kTwoEdgeLimit)
    {
        outQuarterSteps = (lower + upper) / 2;
    }

    return edges.counts[0] > 0 || edges.counts[1] > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::AddEdges
//
//  A track's two edges in one direction, the lower one first.
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTest::AddEdges (const AlignTrack & track, bool isFromBelow, EdgeSums & ioEdges)
{
    double  offset = 0.0;



    for (size_t edge = 0; edge < std::size (ioEdges.sums); edge++)
    {
        if (TryGetEdgeOffset (track, isFromBelow ? track.fromBelow : track.fromAbove, edge != 0, offset))
        {
            ioEdges.sums[edge] += offset;
            ioEdges.counts[edge]++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetTrackOffset
//
//  The head's offset in quarter steps at one track, after the arm came up
//  to it from below or down from above.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetTrackOffset (const AlignTrack & track, bool isFromBelow, double & outQuarterSteps)
{
    EdgeSums  edges;



    AddEdges (track, isFromBelow, edges);

    return TryJoinEdges (edges, outQuarterSteps);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetDirectionOffset
//
//  The head's offset in quarter steps after the arm moves in one direction,
//  from every edge of every tested track.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetDirectionOffset (const AlignmentRun & run, bool isFromBelow, double & outQuarterSteps)
{
    EdgeSums  edges;



    for (const AlignTrack & track : run.tracks)
    {
        AddEdges (track, isFromBelow, edges);
    }

    return TryJoinEdges (edges, outQuarterSteps);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetCentering
//
//  The mean of the offsets from the two directions. Positive is toward the
//  higher tracks. False unless both directions have reads.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetCentering (const AlignmentRun & run, double & outQuarterSteps)
{
    double  below      = 0.0;
    double  above      = 0.0;
    bool    isMeasured = TryGetDirectionOffset (run, true, below) && TryGetDirectionOffset (run, false, above);



    outQuarterSteps = isMeasured ? (below + above) / 2 : 0.0;

    return isMeasured;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetRepeatability
//
//  The difference, in quarter steps, between the offsets from the two
//  directions. False unless both have reads.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetRepeatability (const AlignmentRun & run, double & outQuarterSteps)
{
    double  below      = 0.0;
    double  above      = 0.0;
    bool    isMeasured = TryGetDirectionOffset (run, true, below) && TryGetDirectionOffset (run, false, above);



    outQuarterSteps = isMeasured ? std::fabs (below - above) : 0.0;

    return isMeasured;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetTrackZeroLevel
//
//  Track 0's three reads at the track: from below, from above, and at the
//  end. Red when one wasn't made or found more fields of other tracks than
//  of track 0; yellow when one found fewer than kTrackZeroShare of a full
//  read's fields.
//
////////////////////////////////////////////////////////////////////////////////

AlignLevel AlignmentTest::GetTrackZeroLevel (const AlignmentRun & run)
{
    const AlignTrack  * zero  = nullptr;
    AlignLevel          level = AlignLevel::Green;



    for (const AlignTrack & track : run.tracks)
    {
        if (track.track == 0 && track.isTested)
        {
            zero = &track;
        }
    }

    if (zero == nullptr)
    {
        return AlignLevel::Red;
    }

    for (const AlignRead * read : { &zero->fromBelow[kAtTrack], &zero->fromAbove[kAtTrack], &run.track0Last })
    {
        int  others = GetGoodFields (*read) - read->trackFields;



        if (!read->isMade || read->trackFields == 0 || read->trackFields < others)
        {
            return AlignLevel::Red;
        }

        if (read->trackFields < kTrackZeroShare * kFullFields)
        {
            level = AlignLevel::Yellow;
        }
    }

    return level;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::IsUsable
//
//  Every tested track read at the track, from below, with kMinUsableFields
//  of its fields, and at least one track tested.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::IsUsable (const AlignmentRun & run)
{
    bool  hasTested = false;



    for (const AlignTrack & track : run.tracks)
    {
        if (!track.isTested)
        {
            continue;
        }

        if (track.fromBelow[kAtTrack].trackFields < kMinUsableFields)
        {
            return false;
        }

        hasTested = true;
    }

    return hasTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetLevel
//
////////////////////////////////////////////////////////////////////////////////

AlignLevel AlignmentTest::GetLevel (double quarterSteps, double limit, double redLimit)
{
    double  size = std::fabs (quarterSteps);



    if (size < limit)
    {
        return AlignLevel::Green;
    }

    return (size < redLimit) ? AlignLevel::Yellow : AlignLevel::Red;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::Evaluate
//
//  The three findings of a usable run. A finding that can't be computed
//  from the reads is yellow, and not measured.
//
////////////////////////////////////////////////////////////////////////////////

void AlignmentTest::Evaluate (const AlignmentRun & run, AlignmentResult & outResult)
{
    AlignFinding  & centering = outResult.findings[(size_t) AlignFindingKind::Centering];
    AlignFinding  & repeat    = outResult.findings[(size_t) AlignFindingKind::Repeatability];
    AlignFinding  & zero      = outResult.findings[(size_t) AlignFindingKind::TrackZero];



    outResult = AlignmentResult {};

    centering.kind = AlignFindingKind::Centering;
    repeat.kind    = AlignFindingKind::Repeatability;
    zero.kind      = AlignFindingKind::TrackZero;

    outResult.isUsable = IsUsable (run);

    if (!outResult.isUsable)
    {
        return;
    }

    centering.isMeasured = TryGetCentering (run, centering.quarterSteps);
    centering.level      = centering.isMeasured ? GetLevel (centering.quarterSteps, kCenteredLimit, kOffCenterRedLimit) : AlignLevel::Yellow;

    repeat.isMeasured = TryGetRepeatability (run, repeat.quarterSteps);
    repeat.level      = repeat.isMeasured ? GetLevel (repeat.quarterSteps, kRepeatLimit, kRepeatRedLimit) : AlignLevel::Yellow;

    zero.isMeasured = true;
    zero.level      = GetTrackZeroLevel (run);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetWorstLevel
//
//  Red for a disk that couldn't be used.
//
////////////////////////////////////////////////////////////////////////////////

AlignLevel AlignmentTest::GetWorstLevel (const AlignmentResult & result)
{
    AlignLevel  worst = AlignLevel::Green;



    if (!result.isUsable)
    {
        return AlignLevel::Red;
    }

    for (const AlignFinding & finding : result.findings)
    {
        worst = std::max (worst, finding.level);
    }

    return worst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetFindingText
//
//  One status line. An offset is in quarter tracks, the arm's finest step.
//  Track 0 is the outermost, so the higher tracks are toward the hub.
//
////////////////////////////////////////////////////////////////////////////////

std::string AlignmentTest::GetFindingText (const AlignFinding & finding)
{
    const char  * direction = (finding.quarterSteps > 0) ? "inward" : "outward";



    switch (finding.kind)
    {
        case AlignFindingKind::Centering:
            if (!finding.isMeasured)
            {
                return "This disk can't be used to measure whether the head is centered";
            }

            return (finding.level == AlignLevel::Green) ? std::string ("Head is centered") : std::format ("Head is off center by about {:.1f} quarter tracks, {}", std::abs (finding.quarterSteps), direction);

        case AlignFindingKind::Repeatability:
            if (!finding.isMeasured)
            {
                return "This disk can't be used to measure whether the head stops in the same place each time";
            }

            return std::format ("Head stops {:.2f} quarter tracks apart moving inward and outward (limit {:.1f})", finding.quarterSteps, kRepeatLimit);

        case AlignFindingKind::TrackZero:
            switch (finding.level)
            {
                case AlignLevel::Green:  return "Track 0 reads the same every time";
                case AlignLevel::Yellow: return "Track 0 reads weakly at times";
                case AlignLevel::Red:    return "Track 0 doesn't read the same every time";
            }

            break;
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetUnusableText
//
////////////////////////////////////////////////////////////////////////////////

std::string AlignmentTest::GetUnusableText()
{
    return "This disk can't be used for the alignment test. Use a disk without copy protection, written by a drive known to be good.";
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::GetSummaryText
//
//  "Alignment is good" and the difference between the two directions when
//  every finding is green, the unusable text for a disk that couldn't be used,
//  and otherwise each finding that isn't green.
//
////////////////////////////////////////////////////////////////////////////////

std::string AlignmentTest::GetSummaryText (const AlignmentResult & result)
{
    const AlignFinding  & repeat  = result.findings[(size_t) AlignFindingKind::Repeatability];
    std::string           summary;



    if (!result.isUsable)
    {
        return GetUnusableText();
    }

    for (const AlignFinding & finding : result.findings)
    {
        if (finding.level != AlignLevel::Green)
        {
            summary += summary.empty() ? GetFindingText (finding) : "; " + GetFindingText (finding);
        }
    }

    if (summary.empty())
    {
        summary = "Alignment is good" + (repeat.isMeasured ? ". " + GetFindingText (repeat) : std::string());
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::Decode
//
//  The summary is GetSummaryText's. The slot and drive are copied when they
//  are in range.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AlignmentTest::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT          hr         = S_OK;
    AlignmentRun     run;
    AlignmentResult  result;
    bool             slotValid  = false;
    bool             driveValid = false;



    hr = DecodeResults (results, run);
    CHR (hr);

    Evaluate (run, result);

    slotValid  = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    outReport.testId  = kTestId;
    outReport.status  = (DiagnosticStatus) results[kOffsetStatus];
    outReport.summary = GetSummaryText (result);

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





