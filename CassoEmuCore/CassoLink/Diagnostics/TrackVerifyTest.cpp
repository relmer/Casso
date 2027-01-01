#include "Pch.h"

#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/SectorInterleave.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::IsResultValid
//
//  0 through 7, or NotTested. NeighborDamage and NeighborMisread can also have
//  the kind of the failed read, which is any other failure.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::IsResultValid (Byte value)
{
    Byte  kind       = value & kKindMask;
    Byte  readError  = value >> kReadErrorShift;
    bool  isNeighbor = kind == (Byte) VerifyResult::NeighborDamage || kind == (Byte) VerifyResult::NeighborMisread;
    bool  isReadKind = readError < (Byte) VerifyResult::NeighborDamage || readError == (Byte) VerifyResult::NoDataField;



    return value <= kMaxResult || value == (Byte) VerifyResult::NotTested || (isNeighbor && isReadKind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::GetKind
//
////////////////////////////////////////////////////////////////////////////////

VerifyResult TrackVerifyTest::GetKind (VerifyResult result)
{
    return result == VerifyResult::NotTested ? result : (VerifyResult) ((Byte) result & kKindMask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::GetReadError
//
////////////////////////////////////////////////////////////////////////////////

VerifyResult TrackVerifyTest::GetReadError (VerifyResult result)
{
    return result == VerifyResult::NotTested ? VerifyResult::Pass : (VerifyResult) ((Byte) result >> kReadErrorShift);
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
//  TrackVerifyTest::HasFailure
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::HasFailure (const VerifySector & sector)
{
    return sector.failures > 0 || IsFailure (sector.result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::DecodeTrack
//
//  The CMDDTTRACK payload: the track, 16 result bytes, and a count
//  (GetOtherTrackFields). ERROR_INVALID_DATA for a payload of another size, a track past the last, or a result byte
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

        if (IsFailure (sector.result))
        {
            sector.failedResult = sector.result;
        }

        outSectors.push_back (sector);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::DecodeLatest
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackVerifyTest::DecodeLatest (std::span<const Byte> results, std::vector<VerifySector> & outSectors)
{
    HRESULT                    hr      = S_OK;
    std::vector<VerifySector>  second;
    bool                       hasHalf = false;



    hr = DecodeSectors (results, outSectors);
    CHR (hr);

    hr = DecodeSecondHalf (results, second, hasHalf);
    CHR (hr);

    for (size_t at = 0; at < second.size(); at++)
    {
        if (second[at].result != VerifyResult::NotTested)
        {
            outSectors[at].result = second[at].result;
        }

        if (IsFailure (second[at].result))
        {
            outSectors[at].failedResult = second[at].result;
        }
    }

Error:
    if (FAILED (hr))
    {
        outSectors.clear();
    }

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
//  Each sector counts once. A sector that failed counts by the kind of its
//  latest failure, whatever its latest result is. The failure counts of all
//  sectors are added, and are capped individually at kMaxFailureCount.
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::ComputeTotals (const std::vector<VerifySector> & sectors, VerifyTotals & outTotals)
{
    outTotals = VerifyTotals {};

    for (const VerifySector & sector : sectors)
    {
        outTotals.totalFailures    += std::min (sector.failures, kMaxFailureCount);
        outTotals.sectorsPassed    += sector.result == VerifyResult::Pass      ? 1 : 0;
        outTotals.sectorsNotTested += sector.result == VerifyResult::NotTested ? 1 : 0;
        outTotals.sectorsFailed    += HasFailure (sector)                      ? 1 : 0;

        switch (GetKind (IsFailure (sector.result) ? sector.result : sector.failedResult))
        {
            case VerifyResult::Missing:            outTotals.missing++;            break;
            case VerifyResult::BadAddressChecksum: outTotals.badAddressChecksum++; break;
            case VerifyResult::BadDataChecksum:    outTotals.badDataChecksum++;    break;
            case VerifyResult::DataMismatch:       outTotals.dataMismatch++;       break;
            case VerifyResult::NeighborDamage:     outTotals.neighborDamage++;     break;
            case VerifyResult::NeighborMisread:    outTotals.neighborMisread++;    break;
            case VerifyResult::NoDataField:        outTotals.noDataField++;        break;
            default:                                                               break;
        }
    }

    outTotals.sectorsTested = (int) sectors.size() - outTotals.sectorsNotTested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::Decode
//
//  The header and both arrays, validated by DecodeSectors. The summary is
//  the count of sectors that passed every pass out of the tested ones. The slot and drive are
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



    hr = DecodeLatest (results, sectors);
    CHR (hr);

    ComputeTotals (sectors, totals);

    slotValid  = results[kOffsetSlot]  >= DriveUnderTest::kMinSlot  && results[kOffsetSlot]  <= DriveUnderTest::kMaxSlot;
    driveValid = results[kOffsetDrive] >= DriveUnderTest::kMinDrive && results[kOffsetDrive] <= DriveUnderTest::kMaxDrive;

    outReport.testId  = kTestId;
    outReport.status  = (DiagnosticStatus) results[kOffsetStatus];
    outReport.summary = std::format ("{} of {} sectors passed", totals.sectorsTested - totals.sectorsFailed, totals.sectorsTested);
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





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::BuildRequest
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::BuildRequest (Byte drive, int firstTrack, int lastTrack, int pass, Byte pattern, Byte flags, const DiskId & diskId, std::vector<Byte> & outRequest)
{
    outRequest = { drive, (Byte) firstTrack, (Byte) lastTrack, (Byte) pass, pattern, flags };
    outRequest.insert (outRequest.end(), diskId.begin(), diskId.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::GetMidpointPass
//
//  The pass after the first half of the passes, so a run of 2 passes has a
//  pass in each half and a run of 5 has 2 in the first and 3 in the second.
//
////////////////////////////////////////////////////////////////////////////////

int TrackVerifyTest::GetMidpointPass (int passes)
{
    return (passes >= 2) ? passes / 2 + 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::GetPassFlags
//
////////////////////////////////////////////////////////////////////////////////

Byte TrackVerifyTest::GetPassFlags (int pass, int passes)
{
    Byte  flags = kFlagInPlace;



    if (pass <= 1)
    {
        flags = 0;
    }
    else if (pass == GetMidpointPass (passes))
    {
        flags = kFlagMidpoint;
    }

    return flags;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::BuildDiskIdSector
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::BuildDiskIdSector (const DiskId & diskId, std::span<Byte> outSector)
{
    std::fill (outSector.begin(), outSector.end(), (Byte) 0);

    std::copy_n (kDiskIdSignature, kDiskIdSignatureSize, outSector.begin());
    std::copy (diskId.begin(), diskId.end(), outSector.begin() + (std::ptrdiff_t) kDiskIdSignatureSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::TryReadDiskId
//
//  A sector shorter than the signature and the ID, or without the
//  signature, has no ID, and neither does an ID of all zeros, which the
//  Apple doesn't take as one.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::TryReadDiskId (std::span<const Byte> sector, DiskId & outDiskId)
{
    bool  isLongEnough = sector.size() >= kDiskIdSignatureSize + outDiskId.size();
    bool  hasSignature = isLongEnough && std::equal (sector.begin(), sector.begin() + (std::ptrdiff_t) kDiskIdSignatureSize, kDiskIdSignature);
    bool  hasId        = false;



    outDiskId = {};

    if (hasSignature)
    {
        std::copy_n (sector.begin() + (std::ptrdiff_t) kDiskIdSignatureSize, outDiskId.size(), outDiskId.begin());
        hasId = std::any_of (outDiskId.begin(), outDiskId.end(), [] (Byte value) { return value != 0; });
    }

    return hasId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::SplitFailures
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::SplitFailures (std::vector<VerifySector> & firstHalf, std::vector<VerifySector> & secondHalf)
{
    size_t  count = std::min (firstHalf.size(), secondHalf.size());
    int     first = 0;
    int     later = 0;



    for (size_t at = 0; at < count; at++)
    {
        first = IsFailure (firstHalf[at].result)  ? 1 : 0;
        later = IsFailure (secondHalf[at].result) ? 1 : 0;

        if (firstHalf[at].failures == first + later)
        {
            firstHalf[at].failures  = first;
            secondHalf[at].failures = later;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::DecodeSecondHalf
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackVerifyTest::DecodeSecondHalf (std::span<const Byte> results, std::vector<VerifySector> & outSectors, bool & outHasSecondHalf)
{
    HRESULT  hr         = S_OK;
    bool     hasArea    = results.size() >= kAppleAreaSize;
    bool     isResultOk = true;



    outSectors.clear();
    outHasSecondHalf = false;

    hr = DecodeSectors (results, outSectors);
    CHR (hr);

    outHasSecondHalf = hasArea && results[kOffsetHalf] == kSecondHalf;
    BAIL_OUT_IF (!outHasSecondHalf, S_OK);

    for (size_t at = 0; at < (size_t) kSectorCount; at++)
    {
        isResultOk = isResultOk && IsResultValid (results[kOffsetSecondHalf + at]);
    }

    CBREx (isResultOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < (size_t) kSectorCount; at++)
    {
        outSectors[at].result       = (VerifyResult) results[kOffsetSecondHalf + at];
        outSectors[at].failedResult = IsFailure (outSectors[at].result) ? outSectors[at].result : VerifyResult::Pass;
    }

Error:
    if (FAILED (hr) || !outHasSecondHalf)
    {
        outSectors.clear();
        outHasSecondHalf = false;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::BuildSavedResults
//
//  BuildResults' area, grown to kSavedAreaSize, with the second half after
//  the counts and the findings at kOffsetFindings. A volume name longer than
//  kVolumeNameMax is cut there.
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::BuildSavedResults (
    const std::vector<VerifySector>  & sectors,
    const std::vector<VerifySector>  & secondHalf,
    bool                               hasSecondHalf,
    const VerifyFindings             & findings,
    Byte                               status,
    Byte                               slot,
    Byte                               drive,
    Byte                               pattern,
    std::vector<Byte>                & outResults)
{
    size_t  at       = 0;
    size_t  nameSize = (std::min) (findings.volumeName.size(), kVolumeNameMax);



    BuildResults (sectors, status, slot, drive, pattern, outResults);

    outResults.resize (kSavedAreaSize, 0);
    std::fill_n (outResults.begin() + (std::ptrdiff_t) kOffsetSecondHalf, kSectorCount, (Byte) VerifyResult::NotTested);

    if (hasSecondHalf)
    {
        outResults[kOffsetHalf] = (Byte) kSecondHalf;

        for (const VerifySector & sector : secondHalf)
        {
            at = (size_t) (sector.track * kSectorsPerTrack + sector.sector);

            if (at < (size_t) kSectorCount)
            {
                outResults[kOffsetSecondHalf + at] = (Byte) sector.result;
            }
        }
    }

    outResults[kOffsetFindings]     = findings.isOxideShedding ? 1 : 0;
    outResults[kOffsetFindings + 1] = (Byte) findings.leaveFormat;
    outResults[kOffsetFindings + 2] = (Byte) findings.formatOutcome;
    outResults[kOffsetFindings + 3] = (Byte) findings.volumeNumber;
    outResults[kOffsetCause]        = (Byte) findings.cause;
    outResults[kOffsetCause + 1]    = (Byte) (std::min) (findings.spotCount, kMaxFailureCount);
    outResults[kOffsetCause + 2]    = (Byte) findings.spotTrack;
    outResults[kOffsetCause + 3]    = (Byte) findings.spotSector;

    std::copy_n (findings.volumeName.begin(), nameSize, outResults.begin() + (std::ptrdiff_t) (kOffsetFindings + 4));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::DecodeFindings
//
//  An area too short to have them, as the Apple's is, decodes to the
//  defaults. A format, outcome, or cause byte that isn't defined decodes to
//  None, and so does the cause of an area that ends before it.
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::DecodeFindings (std::span<const Byte> results, VerifyFindings & outFindings)
{
    bool         hasFindings = results.size() >= kOffsetCause;
    bool         hasCause    = results.size() >= kSavedAreaSize;
    Byte         cause       = hasCause ? results[kOffsetCause] : 0;
    Byte         format      = 0;
    Byte         outcome     = 0;
    const Byte * name        = nullptr;
    size_t       nameSize    = 0;



    outFindings = VerifyFindings {};

    if (!hasFindings)
    {
        return;
    }

    format  = results[kOffsetFindings + 1];
    outcome = results[kOffsetFindings + 2];
    name    = results.data() + kOffsetFindings + 4;

    while (nameSize < kVolumeNameMax && name[nameSize] != 0)
    {
        nameSize++;
    }

    outFindings.isOxideShedding = results[kOffsetFindings] != 0;
    outFindings.leaveFormat     = (format  <= (Byte) VerifyLeaveFormat::Dos33)    ? (VerifyLeaveFormat) format     : VerifyLeaveFormat::None;
    outFindings.formatOutcome   = (outcome <= (Byte) VerifyFormatOutcome::Failed) ? (VerifyFormatOutcome) outcome : VerifyFormatOutcome::NotRun;
    outFindings.volumeNumber    = results[kOffsetFindings + 3];
    outFindings.cause           = (cause   <= (Byte) FailureCause::Undetermined)  ? (FailureCause) cause           : FailureCause::None;
    outFindings.spotCount       = hasCause ? results[kOffsetCause + 1] : 0;
    outFindings.spotTrack       = hasCause ? results[kOffsetCause + 2] : 0;
    outFindings.spotSector      = hasCause ? results[kOffsetCause + 3] : 0;
    outFindings.volumeName.assign ((const char *) name, nameSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::IsOxideShedding
//
//  A track whose 16 sectors all passed on the first pass had nothing wrong
//  with the surface then. Failures there that rise from pass to pass are
//  the surface wearing during the run: the count of failing sectors on
//  those tracks must rise on each of the last kOxideRises passes, the first
//  pass counting as 0, and reach kOxideMinFailures. A pass with too few
//  results counts as none.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::IsOxideShedding (const std::vector<std::vector<VerifyResult>> & passes)
{
    std::array<bool, kTrackCount>  isClean  = {};
    std::vector<int>               counts;
    int                            rises    = 0;
    bool                           isWhole  = false;
    bool                           isShed   = false;



    if (passes.size() < (size_t) kOxideRises + 1 || passes.front().size() < (size_t) kSectorCount)
    {
        return false;
    }

    for (int track = 0; track < kTrackCount; track++)
    {
        isClean[(size_t) track] = std::all_of (passes.front().begin() + track * kSectorsPerTrack, passes.front().begin() + (track + 1) * kSectorsPerTrack,
                                               [] (VerifyResult result) { return result == VerifyResult::Pass; });
    }

    for (const std::vector<VerifyResult> & pass : passes)
    {
        int  count = 0;



        isWhole = pass.size() >= (size_t) kSectorCount;

        for (int at = 0; at < kSectorCount && isWhole; at++)
        {
            if (isClean[(size_t) (at / kSectorsPerTrack)] && IsFailure (pass[(size_t) at]))
            {
                count++;
            }
        }

        counts.push_back (count);
    }

    for (size_t at = counts.size() - kOxideRises; at < counts.size(); at++)
    {
        if (counts[at] > counts[at - 1])
        {
            rises++;
        }
    }

    isShed = rises == kOxideRises && counts.back() >= kOxideMinFailures;

    return isShed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::IsVolumeNameValid
//
////////////////////////////////////////////////////////////////////////////////

bool TrackVerifyTest::IsVolumeNameValid (const std::string & name)
{
    BlankDiskSpec  spec;



    spec.contents   = BlankDiskContents::ProDos;
    spec.format     = DiskFormat::Po;
    spec.volumeName = name;

    return BlankDiskBuilder::CheckSpec (spec) == BlankDiskVerdict::Ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::BuildEmptyVolume
//
//  ProDosSkeleton and Dos33Skeleton build the volumes as Casso's create
//  disk does, and ProDosSkeleton::InstallNoSystemLoader puts Casso's block
//  0 in the ProDOS volume. The ID sector is written last; neither volume
//  uses its sector.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TrackVerifyTest::BuildEmptyVolume (VerifyLeaveFormat format, const std::string & volumeName, int volumeNumber, const DiskId & diskId, std::vector<Byte> & outImage)
{
    HRESULT  hr          = S_OK;
    bool     isNameValid = IsVolumeNameValid (volumeName);
    bool     isNumberOk  = volumeNumber >= kMinVolumeNumber && volumeNumber <= kMaxVolumeNumber;
    size_t   idOffset    = 0;



    outImage.assign ((size_t) NibbleFormat::kImageByteSize, 0);

    if (format == VerifyLeaveFormat::ProDos)
    {
        CBRAEx (isNameValid, E_INVALIDARG);

        hr = ProDosSkeleton::Write (outImage, volumeName);
        CHR (hr);

        ProDosSkeleton::InstallNoSystemLoader (outImage);
    }
    else
    {
        CBRAEx (format == VerifyLeaveFormat::Dos33, E_INVALIDARG);
        CBRAEx (isNumberOk, E_INVALIDARG);

        hr = Dos33Skeleton::Write (outImage, (Byte) volumeNumber);
        CHR (hr);
    }

    idOffset = (size_t) (kDiskIdTrack * kSectorsPerTrack + SectorInterleave::GetDosFileIndexForPhysicalSector (kDiskIdSector)) * DiskCheckReply::kSectorBytes;

    BuildDiskIdSector (diskId, std::span<Byte> (outImage).subspan (idOffset, DiskCheckReply::kSectorBytes));

Error:
    if (FAILED (hr))
    {
        outImage.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest::GetImageSector
//
//  A track or sector past the image's end is zeros.
//
////////////////////////////////////////////////////////////////////////////////

void TrackVerifyTest::GetImageSector (const std::vector<Byte> & image, int track, int sector, std::array<Byte, DiskCheckReply::kSectorBytes> & outData)
{
    size_t  offset = 0;



    outData.fill (0);

    if (track < 0 || track >= kTrackCount || sector < 0 || sector >= kSectorsPerTrack)
    {
        return;
    }

    offset = (size_t) (track * kSectorsPerTrack + SectorInterleave::GetDosFileIndexForPhysicalSector (sector)) * DiskCheckReply::kSectorBytes;

    if (offset + DiskCheckReply::kSectorBytes <= image.size())
    {
        std::copy_n (image.begin() + (std::ptrdiff_t) offset, outData.size(), outData.begin());
    }
}





