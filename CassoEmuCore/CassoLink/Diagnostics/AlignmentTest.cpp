#include "Pch.h"

#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/QuarterTrackScan.h"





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
//  AlignmentTest::GetStrength
//
//  QuarterTrackScan's strength measure for one revolution of the read: its
//  prologues and good fields over the revolutions read. The read doesn't
//  count valid nibbles, so a read with any prologue counts as full of them.
//
////////////////////////////////////////////////////////////////////////////////

float AlignmentTest::GetStrength (const AlignRead & read)
{
    bool  hasSync = read.prologues > 0;



    if (!read.isMade)
    {
        return 0.0f;
    }

    return QuarterTrackScan::ComputeStrength (hasSync ? QuarterTrackScan::kFullNibbleUnits : 0,
                                              read.prologues / kRevolutions,
                                              GetGoodFields (read) / kRevolutions,
                                              !hasSync);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetOffset
//
//  The head's offset in quarter steps from one read halfway between two
//  tracks: kAboveHalfway, between the test track and the next, or
//  kBelowHalfway, between the one before and the test track. The share of
//  the lower of the two is taken as linear in the offset, 1 a half track
//  below the read and 0 a half track above it. False for a read not made
//  or with fewer than kMinHalfwayFields fields of the two tracks.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetOffset (const AlignRead & read, size_t offset, double & outQuarterSteps)
{
    constexpr double  kEvenShare = 0.5;
    int               lower      = (offset == kAboveHalfway) ? read.trackFields  : read.lowerFields;
    int               higher     = (offset == kAboveHalfway) ? read.higherFields : read.trackFields;
    int               total      = lower + higher;
    double            lowerShare = 0.0;



    if (!read.isMade || total < kMinHalfwayFields)
    {
        return false;
    }

    lowerShare      = (double) lower / (double) total;
    outQuarterSteps = kPositionsPerTrack * (kEvenShare - lowerShare);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetCentering
//
//  The mean offset of every read halfway between two tracks, from both
//  directions, on every tested track. Positive is toward the higher
//  tracks. False when no read has enough fields for an offset.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetCentering (const AlignmentRun & run, double & outQuarterSteps)
{
    double  sum    = 0.0;
    int     count  = 0;
    double  offset = 0.0;



    for (const AlignTrack & track : run.tracks)
    {
        for (size_t at : { kBelowHalfway, kAboveHalfway })
        {
            for (const AlignRead * read : { &track.fromBelow[at], &track.fromAbove[at] })
            {
                if (track.isTested && TryGetOffset (*read, at, offset))
                {
                    sum += offset;
                    count++;
                }
            }
        }
    }

    outQuarterSteps = (count > 0) ? sum / count : 0.0;

    return count > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AlignmentTest::TryGetRepeatability
//
//  The mean difference, in quarter steps, between the offset from below and
//  the offset from above at each halfway read where both have one. False
//  with no such pair.
//
////////////////////////////////////////////////////////////////////////////////

bool AlignmentTest::TryGetRepeatability (const AlignmentRun & run, double & outQuarterSteps)
{
    double  sum   = 0.0;
    int     count = 0;
    double  below = 0.0;
    double  above = 0.0;



    for (const AlignTrack & track : run.tracks)
    {
        for (size_t at : { kBelowHalfway, kAboveHalfway })
        {
            if (track.isTested && TryGetOffset (track.fromBelow[at], at, below) && TryGetOffset (track.fromAbove[at], at, above))
            {
                sum += std::fabs (below - above);
                count++;
            }
        }
    }

    outQuarterSteps = (count > 0) ? sum / count : 0.0;

    return count > 0;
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
    constexpr int       kSectors   = 16;
    const AlignTrack  * zero       = nullptr;
    AlignLevel          level      = AlignLevel::Green;
    double              fullFields = (double) (kRevolutions * kSectors);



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

        if (read->trackFields < kTrackZeroShare * fullFields)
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
//  One status line. An offset is given in tracks, a quarter step being a
//  quarter of a track.
//
////////////////////////////////////////////////////////////////////////////////

std::string AlignmentTest::GetFindingText (const AlignFinding & finding)
{
    double        tracks    = std::fabs (finding.quarterSteps) / kPositionsPerTrack;
    const char  * direction = (finding.quarterSteps > 0) ? "higher" : "lower";



    switch (finding.kind)
    {
        case AlignFindingKind::Centering:
            if (!finding.isMeasured)
            {
                return "Head centering can't be measured on this disk";
            }

            return (finding.level == AlignLevel::Green) ? std::string ("Head is centered") : std::format ("Head is off center by about {:.2f} of a track, toward the {} tracks", tracks, direction);

        case AlignFindingKind::Repeatability:
            if (!finding.isMeasured)
            {
                return "Stepper repeatability can't be measured on this disk";
            }

            return (finding.level == AlignLevel::Green) ? std::string ("Stepper lands the same from both directions") : std::format ("Stepper lands about {:.2f} of a track differently going up than going down", tracks);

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
//  "Alignment is good" when every finding is green, the unusable text for a
//  disk that couldn't be used, and otherwise each finding that isn't green.
//
////////////////////////////////////////////////////////////////////////////////

std::string AlignmentTest::GetSummaryText (const AlignmentResult & result)
{
    std::string  summary;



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

    return summary.empty() ? std::string ("Alignment is good") : summary;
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





