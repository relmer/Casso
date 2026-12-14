#include "Pch.h"

#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::IsResultValid
//
//  0 through 5, or NotTested.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::IsResultValid (Byte value)
{
    return value <= kMaxResult || value == (Byte) VerifyResult::NotTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::IsFailure
//
//  Every result but Pass and NotTested.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::IsFailure (VerifyResult result)
{
    return result != VerifyResult::Pass && result != VerifyResult::NotTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::DecodeTrack
//
//  The CMDDTTRACK payload: the track, then 16 result bytes. ERROR_INVALID_DATA
//  for a payload of another size, a track past the last, or a result byte
//  that isn't defined. The outputs are cleared first.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackVerifyTest::DecodeTrack (std::span<const Byte> payload, int & outTrack, std::array<VerifyResult, kSectorsPerTrack> & outResults)
{
    HRESULT  hr          = S_OK;
    bool     isWholeSize = payload.size() == kTrackPayloadSize;
    bool     isTrackOk   = false;
    bool     isResultOk  = true;



    outTrack = 0;
    outResults.fill (VerifyResult::NotTested);

    CBREx (isWholeSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isTrackOk = payload[0] < kTrackCount;
    CBREx (isTrackOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < (size_t) kSectorsPerTrack; at++)
    {
        isResultOk = isResultOk && IsResultValid (payload[1 + at]);
    }

    CBREx (isResultOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outTrack = payload[0];

    for (size_t at = 0; at < (size_t) kSectorsPerTrack; at++)
    {
        outResults[at] = (VerifyResult) payload[1 + at];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::DecodeSectors
//
//  The 560 sectors of a whole results area, in track order and then physical
//  sector order. ERROR_INVALID_DATA for an area shorter than the header and
//  both arrays, another test's id, an undefined status or pattern, or an
//  undefined result byte. Bytes after the arrays are ignored.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackVerifyTest::DecodeSectors (std::span<const Byte> results, std::vector<VerifySector> & outSectors)
{
    HRESULT  hr          = S_OK;
    bool     isWholeSize = results.size() >= kResultsAreaSize;
    bool     isVerify    = false;
    bool     statusKnown = false;
    bool     patternOk   = false;
    bool     isResultOk  = true;
    Byte     pattern     = 0;



    outSectors.clear();

    CBREx (isWholeSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    pattern     = (Byte) (results[kOffsetPattern] & ~kNeighborCheckBit);
    isVerify    = results[kOffsetTestId] == kTestId;
    statusKnown = results[kOffsetStatus] <= kMaxStatus;
    patternOk   = pattern <= kMaxPattern;

    CBREx (isVerify,    HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (statusKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (patternOk,   HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < (size_t) kSectorCount; at++)
    {
        isResultOk = isResultOk && IsResultValid (results[kOffsetResults + at]);
    }

    CBREx (isResultOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outSectors.reserve ((size_t) kSectorCount);

    for (int at = 0; at < kSectorCount; at++)
    {
        VerifySector  sector;

        sector.track    = at / kSectorsPerTrack;
        sector.sector   = at % kSectorsPerTrack;
        sector.result   = (VerifyResult) results[kOffsetResults + (size_t) at];
        sector.failures = results[kOffsetFailures + (size_t) at];

        outSectors.push_back (sector);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::BuildResults
//
//  The inverse of DecodeSectors. A failure count above kMaxFailureCount is
//  stored as kMaxFailureCount.
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::BuildResults (const std::vector<VerifySector> & sectors, Byte status, Byte slot, Byte drive, Byte pattern, std::vector<Byte> & outResults)
{
    size_t  at = 0;



    outResults.assign (kResultsAreaSize, 0);
    std::fill_n (outResults.begin() + (std::ptrdiff_t) kOffsetResults, kSectorCount, (Byte) VerifyResult::NotTested);

    outResults[kOffsetTestId]  = kTestId;
    outResults[kOffsetStatus]  = status;
    outResults[kOffsetSlot]    = slot;
    outResults[kOffsetDrive]   = drive;
    outResults[kOffsetPattern] = pattern;

    for (const VerifySector & sector : sectors)
    {
        at = (size_t) (sector.track * kSectorsPerTrack + sector.sector);

        if (at < (size_t) kSectorCount)
        {
            outResults[kOffsetResults  + at] = (Byte) sector.result;
            outResults[kOffsetFailures + at] = (Byte) (std::min) (sector.failures, kMaxFailureCount);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::ComputeTotals
//
//  Each sector counts once by its latest result. The failure counts of all
//  sectors are added, whatever the latest result is, and are capped
//  individually at kMaxFailureCount.
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::ComputeTotals (const std::vector<VerifySector> & sectors, VerifyTotals & outTotals)
{
    outTotals = VerifyTotals {};

    for (const VerifySector & sector : sectors)
    {
        outTotals.totalFailures += std::min (sector.failures, kMaxFailureCount);

        switch (sector.result)
        {
            case VerifyResult::Pass:               outTotals.sectorsPassed++;      break;
            case VerifyResult::Missing:            outTotals.missing++;            break;
            case VerifyResult::BadAddressChecksum: outTotals.badAddressChecksum++; break;
            case VerifyResult::BadDataChecksum:    outTotals.badDataChecksum++;    break;
            case VerifyResult::DataMismatch:       outTotals.dataMismatch++;       break;
            case VerifyResult::NeighborDamage:     outTotals.neighborDamage++;     break;
            default:                               outTotals.sectorsNotTested++;   break;
        }
    }

    outTotals.sectorsTested = (int) sectors.size() - outTotals.sectorsNotTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::Decode
//
//  The header and both arrays, validated by DecodeSectors. The summary is
//  the count of passed sectors out of the tested ones. The slot and drive are
//  copied when they are in range.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackVerifyTest::Decode (std::span<const Byte> results, DiagnosticReport & outReport) const
{
    HRESULT                    hr         = S_OK;
    bool                       slotValid  = false;
    bool                       driveValid = false;
    VerifyTotals               totals;
    std::vector<VerifySector>  sectors;



    hr = DecodeSectors (results, sectors);
    CHR (hr);

    ComputeTotals (sectors, totals);

    slotValid  = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    outReport.testId  = kTestId;
    outReport.status  = (DiagnosticStatus) results[kOffsetStatus];
    outReport.summary = std::format ("{} of {} sectors passed", totals.sectorsPassed, totals.sectorsTested);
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
