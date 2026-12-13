#include "Pch.h"

#include "CassoLink/Diagnostics/QuarterTrackScan.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::ComputeStrength
//
//  The weighted sum of the nibble count, the prologues, and the good fields,
//  each as a ratio of its full count and capped at 1. 0 for a position where
//  no sync was found.
//
////////////////////////////////////////////////////////////////////////////////

float QuarterTrackScan::ComputeStrength (int nibbleUnits, int prologues, int goodFields, bool hasNoSync)
{
    float  nibbleRatio   = std::clamp ((float) nibbleUnits / (float) kFullNibbleUnits, 0.0f, 1.0f);
    float  prologueRatio = std::clamp ((float) prologues   / (float) kFullPrologues,   0.0f, 1.0f);
    float  fieldRatio    = std::clamp ((float) goodFields  / (float) kFullGoodFields,  0.0f, 1.0f);
    float  strength      = 0.0f;



    if (!hasNoSync)
    {
        strength = kNibbleWeight * nibbleRatio + kPrologueWeight * prologueRatio + kGoodFieldWeight * fieldRatio;
    }

    return std::clamp (strength, 0.0f, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::ReadSample
//
//  The 4 bytes of one position. 4 zero bytes are a position that is not scanned.
//
////////////////////////////////////////////////////////////////////////////////

void QuarterTrackScan::ReadSample (std::span<const Byte> bytes, int position, QuarterTrackSample & outSample)
{
    outSample = QuarterTrackSample {};

    outSample.position    = position;
    outSample.nibbleUnits = bytes[kByteNibbles];
    outSample.prologues   = bytes[kBytePrologues];
    outSample.goodFields  = bytes[kByteFields];
    outSample.hasNoSync   = (bytes[kByteFlags] & kNoSyncFlag) != 0;
    outSample.isScanned   = (bytes[kByteNibbles] | bytes[kBytePrologues] | bytes[kByteFields] | bytes[kByteFlags]) != 0;

    if (outSample.isScanned)
    {
        outSample.strength = ComputeStrength (outSample.nibbleUnits, outSample.prologues, outSample.goodFields, outSample.hasNoSync);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::DecodePositions
//
//  The CMDDTSCANR payload: the first position, then 4 bytes for each
//  position. ERROR_INVALID_DATA for a payload with no position or a partial
//  one, a first position past the re-read position, a group that runs past
//  it, or a flags byte with an undefined bit. The outputs are cleared first.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT QuarterTrackScan::DecodePositions (std::span<const Byte> payload, int & outFirstPosition, std::vector<QuarterTrackSample> & outSamples)
{
    HRESULT  hr          = S_OK;
    size_t   dataSize    = 0;
    size_t   count       = 0;
    bool     hasData     = payload.size() > 1;
    bool     isWhole     = false;
    bool     isInRange   = false;
    bool     isFlagsOk   = true;



    outFirstPosition = 0;
    outSamples.clear();

    CBREx (hasData, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    dataSize = payload.size() - 1;
    isWhole  = (dataSize % kBytesPerPosition) == 0;
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    count     = dataSize / kBytesPerPosition;
    isInRange = (size_t) payload[0] + count <= (size_t) kRereadPosition + 1;
    CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < count; at++)
    {
        isFlagsOk = isFlagsOk && (payload[1 + at * kBytesPerPosition + kByteFlags] & ~kKnownFlags) == 0;
    }

    CBREx (isFlagsOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outFirstPosition = payload[0];
    outSamples.resize (count);

    for (size_t at = 0; at < count; at++)
    {
        ReadSample (payload.subspan (1 + at * kBytesPerPosition, kBytesPerPosition), outFirstPosition + (int) at, outSamples[at]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::DecodeSamples
//
//  The 140 positions of a whole results area, and the final re-read of track
//  0 when the area has it. ERROR_INVALID_DATA for an area shorter than the
//  header and 140 positions, another test's id, an undefined status, or a
//  flags byte with an undefined bit. Bytes after the re-read are ignored.
//  outReread is not scanned when the area ends before it or it is all zero.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT QuarterTrackScan::DecodeSamples (std::span<const Byte> results, std::vector<QuarterTrackSample> & outSamples, QuarterTrackSample & outReread)
{
    HRESULT  hr          = S_OK;
    bool     isWholeSize = results.size() >= kResultsAreaSize;
    bool     hasReread   = results.size() >= kResultsAreaFullSize;
    bool     isScan      = false;
    bool     statusKnown = false;
    bool     isFlagsOk   = true;
    size_t   fullCount   = (size_t) kPositionCount + (hasReread ? 1 : 0);



    outSamples.clear();
    outReread = QuarterTrackSample {};

    CBREx (isWholeSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isScan      = results[kOffsetTestId] == kTestId;
    statusKnown = results[kOffsetStatus] <= kMaxStatus;

    CBREx (isScan,      HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (statusKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < fullCount; at++)
    {
        isFlagsOk = isFlagsOk && (results[kOffsetData + at * kBytesPerPosition + kByteFlags] & ~kKnownFlags) == 0;
    }

    CBREx (isFlagsOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outSamples.resize ((size_t) kPositionCount);

    for (int at = 0; at < kPositionCount; at++)
    {
        ReadSample (results.subspan (kOffsetData + (size_t) at * kBytesPerPosition, kBytesPerPosition), at, outSamples[(size_t) at]);
    }

    if (hasReread)
    {
        ReadSample (results.subspan (kOffsetData + kPositionsSize, kBytesPerPosition), kRereadPosition, outReread);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::FindFindings
//
//  For each whole track whose position was scanned, the strongest scanned
//  position within half a track: a finding when it is at least kDataStrength
//  and exceeds the whole-track position's strength by kOffCenterMargin. A
//  tie goes to the position nearer the whole track. Then the track 0
//  mismatch when the first read and the re-read were both scanned and their
//  strengths are kTrack0MismatchDelta apart. The findings are in track
//  order, with the mismatch last.
//
////////////////////////////////////////////////////////////////////////////////

void QuarterTrackScan::FindFindings (const std::vector<QuarterTrackSample> & samples, const QuarterTrackSample & reread, std::vector<QuarterTrackFinding> & outFindings)
{
    int                  count          = (int) samples.size();
    int                  whole          = 0;
    int                  candidate      = 0;
    int                  strongest      = 0;
    float                strongestValue = 0.0f;
    float                firstValue     = 0.0f;
    bool                 isStronger     = false;
    bool                 isOffCenter    = false;
    bool                 isMismatch     = false;
    QuarterTrackFinding  finding;



    outFindings.clear();

    for (int track = 0; track < kTrackCount; track++)
    {
        whole = track * kPositionsPerTrack;

        if (whole >= count || !samples[(size_t) whole].isScanned)
        {
            continue;
        }

        strongest      = whole;
        strongestValue = -1.0f;

        for (int distance = 1; distance <= kMaxOffsetQuarters; distance++)
        {
            for (int side : { -1, 1 })
            {
                candidate = whole + side * distance;

                if (candidate < 0 || candidate >= count || !samples[(size_t) candidate].isScanned)
                {
                    continue;
                }

                //  Halfway to the next track, a read that comes from that
                //  track doesn't count for this one.
                if (IsNeighborsHalf (samples, whole, side, distance))
                {
                    continue;
                }

                isStronger = samples[(size_t) candidate].strength > strongestValue;

                if (isStronger)
                {
                    strongest      = candidate;
                    strongestValue = samples[(size_t) candidate].strength;
                }
            }
        }

        isOffCenter = strongest != whole
                   && strongestValue >= kDataStrength
                   && strongestValue - samples[(size_t) whole].strength >= kOffCenterMargin;

        if (isOffCenter)
        {
            finding.kind             = QuarterTrackFindingKind::OffCenterTrack;
            finding.track            = track;
            finding.offsetQuarters   = strongest - whole;
            finding.expectedStrength = samples[(size_t) whole].strength;
            finding.foundStrength    = strongestValue;

            outFindings.push_back (finding);
        }
    }

    if (count > 0 && samples[0].isScanned && reread.isScanned)
    {
        firstValue = samples[0].strength;
        isMismatch = std::abs (firstValue - reread.strength) >= kTrack0MismatchDelta;

        if (isMismatch)
        {
            finding.kind             = QuarterTrackFindingKind::Track0Mismatch;
            finding.track            = 0;
            finding.offsetQuarters   = 0;
            finding.expectedStrength = firstValue;
            finding.foundStrength    = reread.strength;

            outFindings.push_back (finding);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::IsNeighborsHalf
//
//  Whether the position `distance` quarter steps to `side` of `whole` is the
//  halfway point to the next track, and the read there is that track's: the
//  quarter step between them reads data too, and the track's whole position
//  reads at least as strong. A track written at the halfway point has no
//  data a quarter step from it toward either track.
//
////////////////////////////////////////////////////////////////////////////////

bool QuarterTrackScan::IsNeighborsHalf (const std::vector<QuarterTrackSample> & samples, int whole, int side, int distance)
{
    int   neighbor  = whole + side * kPositionsPerTrack;
    int   candidate = whole + side * distance;
    int   between   = candidate + side;
    bool  isHalf    = distance == kPositionsPerTrack / 2;



    return isHalf && neighbor >= 0 && neighbor < (int) samples.size()
        && samples[(size_t) neighbor].isScanned && samples[(size_t) between].isScanned
        && samples[(size_t) between].strength >= kDataStrength
        && samples[(size_t) neighbor].strength >= samples[(size_t) candidate].strength;
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::GetFindingText
//
//  One line for the list of findings.
//
////////////////////////////////////////////////////////////////////////////////

std::string QuarterTrackScan::GetFindingText (const QuarterTrackFinding & finding)
{
    float  center = (float) finding.track + (float) finding.offsetQuarters / (float) kPositionsPerTrack;



    if (finding.kind == QuarterTrackFindingKind::Track0Mismatch)
    {
        return "Track 0 read differently at the end of the scan than at the start";
    }

    return std::format ("Track {} is centered at track {:.2f}", finding.track, center);
}





////////////////////////////////////////////////////////////////////////////////
//
//  QuarterTrackScan::Decode
//
//  The header and the positions, validated by DecodeSamples. The summary is
//  the count of findings. The slot and drive are copied when they are in
//  range.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT QuarterTrackScan::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT                          hr         = S_OK;
    bool                             slotValid  = false;
    bool                             driveValid = false;
    QuarterTrackSample               reread;
    std::vector<QuarterTrackSample>  samples;
    std::vector<QuarterTrackFinding> findings;



    hr = DecodeSamples (results, samples, reread);
    CHR (hr);

    FindFindings (samples, reread, findings);

    slotValid  = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    outReport.testId = kTestId;
    outReport.status = (DiagnosticStatus) results[kOffsetStatus];

    if (findings.empty())
    {
        outReport.summary = "No findings";
    }
    else
    {
        outReport.summary = std::format ("{} {}", findings.size(), findings.size() == 1 ? "finding" : "findings");
    }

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
