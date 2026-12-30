#include "Pch.h"

#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "CassoLink/Diagnostics/ResultsBytes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceData::GetSpotTracks
//
////////////////////////////////////////////////////////////////////////////////

int SurfaceData::GetSpotTracks() const
{
    return (int) std::count_if (spots.begin(), spots.end(), [] (Word sectors) { return sectors != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceData::GetSpotSectors
//
////////////////////////////////////////////////////////////////////////////////

int SurfaceData::GetSpotSectors() const
{
    int  count = 0;



    for (Word sectors : spots)
    {
        count += std::popcount (sectors);
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::Evaluate
//
//  A drive fault comes first, since the errors after one can be the drive's. A
//  stopped test has a drive fault it found, and no other verdict.
//
////////////////////////////////////////////////////////////////////////////////

SurfaceData SurfaceTest::Evaluate (const SurfaceInput & input)
{
    SurfaceData  data;
    int          spotTracks = 0;



    data.isDriveVerified = input.isDriveVerified;
    data.isSpeedOutside  = input.isSpeedOutside;
    data.lastGoodRpm     = input.lastGoodRpm;
    data.startRpm        = input.startRpm;
    data.endRpm          = input.endRpm;
    data.otherTracks     = std::popcount (input.otherTracks);
    data.isSpeedFault    = IsSpeedChange (input.lastGoodRpm, input.startRpm) || IsSpeedChange (input.lastGoodRpm, input.endRpm) || IsSpeedChange (input.startRpm, input.endRpm);

    AddTracks (input, data);

    spotTracks = data.GetSpotTracks();

    if (data.isSpeedFault || data.isSpeedOutside || data.otherTracks > 0)
    {
        data.verdict = SurfaceVerdict::DriveFault;
    }
    else if (!input.isFinished)
    {
        data.verdict = SurfaceVerdict::NotFinished;
    }
    else if (spotTracks >= kAcrossTracks)
    {
        data.verdict = SurfaceVerdict::FailsAcross;
    }
    else if (spotTracks > 0)
    {
        data.verdict = SurfaceVerdict::BadSpots;
    }
    else
    {
        data.verdict = (data.onceTracks > 0) ? SurfaceVerdict::Unclear : SurfaceVerdict::Good;
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::IsSpeedChange
//
//  True for two speeds that differ by more than 1%. A speed that wasn't
//  measured is 0.
//
////////////////////////////////////////////////////////////////////////////////

bool SurfaceTest::IsSpeedChange (double from, double to)
{
    return from > 0.0 && to > 0.0 && std::abs (to - from) > from * kMaxSpeedChange;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::AddTracks
//
//  Each track's failing layouts, over the halves of every pattern in the order
//  they were written.
//
////////////////////////////////////////////////////////////////////////////////

void SurfaceTest::AddTracks (const SurfaceInput & input, SurfaceData & ioData)
{
    int     midpoint = TrackVerifyTest::GetMidpointPass (input.passes);
    size_t  half     = (midpoint > 0) ? (size_t) midpoint - 1 : 0;



    for (int track = 0; track < SurfaceData::kTrackCount; track++)
    {
        int   layouts = 0;
        Word  last    = 0;



        for (const std::vector<SurfaceInput::PassResults> & passes : input.patterns)
        {
            for (Word failing : { GetFailing (passes, 0, half, track), GetFailing (passes, half, passes.size(), track) })
            {
                layouts += (failing != 0) ? 1 : 0;
                last     = (failing != 0) ? failing : last;
            }
        }

        ioData.onceTracks           += (layouts > 0 && layouts < kRepeatLayouts) ? 1 : 0;
        ioData.spots[(size_t) track] = (layouts >= kRepeatLayouts) ? last : (Word) 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::GetFailing
//
//  The sectors of the track that failed in any of passes first to end - 1.
//
////////////////////////////////////////////////////////////////////////////////

Word SurfaceTest::GetFailing (const std::vector<SurfaceInput::PassResults> & passes, size_t first, size_t end, int track)
{
    Word    failing = 0;
    size_t  base    = (size_t) (track * TrackVerifyTest::kSectorsPerTrack);



    for (size_t pass = first; pass < end && pass < passes.size(); pass++)
    {
        for (size_t sector = 0; sector < (size_t) TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            bool  isFailure = passes[pass].size() > base + sector && TrackVerifyTest::IsFailure (passes[pass][base + sector]);



            failing |= isFailure ? (Word) (1 << sector) : (Word) 0;
        }
    }

    return failing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::Encode
//
//  The version, the verdict, and the flags, then the speeds in hundredths of a
//  turn, the two counts, and each track's failing sectors, a word each.
//
////////////////////////////////////////////////////////////////////////////////

void SurfaceTest::Encode (const SurfaceData & data, std::vector<Byte> & outResults)
{
    outResults.assign (kHeaderSize, 0);

    outResults[kOffsetVersion] = kVersion;
    outResults[kOffsetVerdict] = (Byte) data.verdict;
    outResults[kOffsetFlags]   = (Byte) ((data.isDriveVerified ? kFlagVerified : 0) | (data.isSpeedFault ? kFlagSpeedFault : 0) | (data.isSpeedOutside ? kFlagSpeedOutside : 0));

    ResultsBytes::AppendWord (outResults, (uint32_t) std::lround (data.lastGoodRpm * kRpmScale));
    ResultsBytes::AppendWord (outResults, (uint32_t) std::lround (data.startRpm    * kRpmScale));
    ResultsBytes::AppendWord (outResults, (uint32_t) std::lround (data.endRpm      * kRpmScale));
    ResultsBytes::AppendWord (outResults, (uint32_t) data.otherTracks);
    ResultsBytes::AppendWord (outResults, (uint32_t) data.onceTracks);

    for (Word sectors : data.spots)
    {
        ResultsBytes::AppendWord (outResults, sectors);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::Decode
//
//  ERROR_INVALID_DATA for another version, another size, or a verdict that isn't
//  defined.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SurfaceTest::Decode (std::span<const Byte> results, SurfaceData & outData)
{
    HRESULT                           hr        = S_OK;
    bool                              isSize    = results.size() == kHeaderSize + kWordCount * ResultsBytes::kWordSize;
    bool                              isValid   = isSize && results[kOffsetVersion] == kVersion && results[kOffsetVerdict] <= (Byte) SurfaceVerdict::Unclear;
    std::array<uint32_t, kWordCount>  words     = {};
    size_t                            at        = 0;



    outData = {};

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t index = 0; index < kWordCount; index++)
    {
        words[index] = ResultsBytes::ReadWord (results, kHeaderSize + index * ResultsBytes::kWordSize);
    }

    outData.verdict         = (SurfaceVerdict) results[kOffsetVerdict];
    outData.isDriveVerified = (results[kOffsetFlags] & kFlagVerified)     != 0;
    outData.isSpeedFault    = (results[kOffsetFlags] & kFlagSpeedFault)   != 0;
    outData.isSpeedOutside  = (results[kOffsetFlags] & kFlagSpeedOutside) != 0;
    outData.lastGoodRpm     = words[at++] / kRpmScale;
    outData.startRpm        = words[at++] / kRpmScale;
    outData.endRpm          = words[at++] / kRpmScale;
    outData.otherTracks     = (int) words[at++];
    outData.onceTracks      = (int) words[at++];

    for (Word & sectors : outData.spots)
    {
        sectors = (Word) words[at++];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::FindReport
//
////////////////////////////////////////////////////////////////////////////////

const DiagnosticReport * SurfaceTest::FindReport (const DiagnosticRun & run)
{
    auto  found = std::find_if (run.reports.begin(), run.reports.end(), [] (const DiagnosticReport & report) { return report.testId == kTestId; });



    return (found != run.reports.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::TryDecode
//
////////////////////////////////////////////////////////////////////////////////

bool SurfaceTest::TryDecode (const DiagnosticRun & run, SurfaceData & outData)
{
    const DiagnosticReport  * report = FindReport (run);
    HRESULT                   hr     = (report != nullptr) ? Decode (report->results, outData) : E_FAIL;



    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::IsDiskFault
//
////////////////////////////////////////////////////////////////////////////////

bool SurfaceTest::IsDiskFault (const DiagnosticRun & run)
{
    SurfaceData  data;
    bool         isDecoded = TryDecode (run, data);



    return isDecoded && data.isDriveVerified && (data.verdict == SurfaceVerdict::BadSpots || data.verdict == SurfaceVerdict::FailsAcross);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::IsDriveFault
//
////////////////////////////////////////////////////////////////////////////////

bool SurfaceTest::IsDriveFault (const DiagnosticRun & run)
{
    SurfaceData  data;
    bool         isDecoded = TryDecode (run, data);



    return isDecoded && data.verdict == SurfaceVerdict::DriveFault;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::GetHeading
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SurfaceTest::GetHeading (const SurfaceData & data)
{
    int           sectors = data.GetSpotSectors();
    std::wstring  text;



    switch (data.verdict)
    {
        case SurfaceVerdict::NotFinished: text = L"The surface test didn't finish";                                                            break;
        case SurfaceVerdict::Good:        text = L"This disk is good";                                                                         break;
        case SurfaceVerdict::BadSpots:    text = (sectors == 1) ? L"This disk has a bad sector" : std::format (L"This disk has {} bad sectors", sectors); break;
        case SurfaceVerdict::FailsAcross: text = L"This disk is failing across its surface";                                                   break;
        case SurfaceVerdict::DriveFault:  text = L"The drive has a problem";                                                                   break;
        case SurfaceVerdict::Unclear:     text = L"The errors didn't repeat";                                                                  break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::GetSpeedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SurfaceTest::GetSpeedText (const SurfaceData & data)
{
    std::wstring  text;



    if (data.isSpeedOutside)
    {
        text = L"The drive's speed is outside the range the tests allow.";
    }
    else if (IsSpeedChange (data.lastGoodRpm, data.startRpm))
    {
        text = std::format (L"The drive's speed is {:.1f} RPM. In its last good result it was {:.1f} RPM.", data.startRpm, data.lastGoodRpm);
    }
    else if (data.isSpeedFault)
    {
        text = std::format (L"The drive's speed changed from {:.1f} to {:.1f} RPM during the test.", data.startRpm, data.endRpm);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::GetDetail
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SurfaceTest::GetDetail (const SurfaceData & data)
{
    int           tracks = data.GetSpotTracks();
    std::wstring  text;



    switch (data.verdict)
    {
        case SurfaceVerdict::Good:
            text = L"Every sector passed every pattern.";
            break;

        case SurfaceVerdict::BadSpots:
            text = L"The same places failed more than once. The rest of the disk passed.";
            break;

        case SurfaceVerdict::FailsAcross:
            text = std::format (L"{} of {} tracks have errors that repeat.", tracks, SurfaceData::kTrackCount);
            break;

        case SurfaceVerdict::DriveFault:
            text = GetSpeedText (data);

            if (data.otherTracks > 0)
            {
                text += text.empty() ? L"" : L" ";
                text += std::format (L"The head was over the wrong track on {} {}.", data.otherTracks, data.otherTracks == 1 ? L"track" : L"tracks");
            }

            break;

        case SurfaceVerdict::Unclear:
            text = std::format (L"{} {} had errors only once, so the disk or the drive may be at fault.", data.onceTracks, data.onceTracks == 1 ? L"track" : L"tracks");
            break;

        default:
            break;
    }

    if (data.verdict == SurfaceVerdict::BadSpots && data.onceTracks > 0)
    {
        text = std::format (L"The same places failed more than once. {} other {} had errors only once.", data.onceTracks, data.onceTracks == 1 ? L"track" : L"tracks");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::GetRows
//
//  The failing sectors of each track, for a verdict that is about the disk.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SurfaceTest::Row> SurfaceTest::GetRows (const SurfaceData & data)
{
    std::vector<Row>  rows;
    bool              isDisk = data.verdict == SurfaceVerdict::BadSpots || data.verdict == SurfaceVerdict::FailsAcross;



    for (int track = 0; track < SurfaceData::kTrackCount && isDisk; track++)
    {
        std::vector<int>  sectors;



        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            if ((data.spots[(size_t) track] >> sector) & 1)
            {
                sectors.push_back (sector);
            }
        }

        if (sectors.size() == (size_t) TrackVerifyTest::kSectorsPerTrack)
        {
            rows.push_back (Row { std::format (L"Track {}", track), L"All sectors" });
        }
        else if (!sectors.empty())
        {
            rows.push_back (Row { std::format (L"Track {}", track), (sectors.size() == 1 ? L"Sector " : L"Sectors ") + ReadTestVerdict::JoinRanges (ReadTestVerdict::GetRanges (sectors)) });
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest::GetNextText
//
//  A disk's verdict from a drive that isn't verified has the warning.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SurfaceTest::GetNextText (const SurfaceData & data, const std::wstring & referenceDisk)
{
    bool          isDisk = data.verdict == SurfaceVerdict::BadSpots || data.verdict == SurfaceVerdict::FailsAcross;
    std::wstring  text;



    if (data.verdict == SurfaceVerdict::DriveFault)
    {
        text = L"Next, run the full suite on this drive. Test the disk again once the drive passes.";
    }
    else if (data.verdict == SurfaceVerdict::Unclear)
    {
        text = referenceDisk.empty() ? std::wstring (L"Next, run the read/write test on a disk you know is good.") : std::format (L"Next, run the read/write test on your reference disk, \"{}\".", referenceDisk);
    }
    else if (isDisk && !data.isDriveVerified)
    {
        text = L"This drive isn't verified, so the errors may be the drive's fault and not the disk's.";
    }

    return text;
}
