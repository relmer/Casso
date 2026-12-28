#include "Pch.h"

#include "CassoLink/Diagnostics/ReadTestData.h"

#include "CassoLink/CassoLinkCodec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::GetCounts
//
////////////////////////////////////////////////////////////////////////////////

ReadCounts ReadTestData::GetCounts() const
{
    ReadCounts  counts;



    for (ReadClass each : classes)
    {
        switch (each)
        {
            case ReadClass::NotRead:     counts.notRead++;     break;
            case ReadClass::Good:        counts.good++;        break;
            case ReadClass::Weak:        counts.weak++;        break;
            case ReadClass::Unreadable:  counts.unreadable++;  break;
        }
    }

    return counts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::HasChecksums
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestData::HasChecksums() const
{
    return std::any_of (checksums.begin(), checksums.end(), [] (Word each) { return each != 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::FindTracksWithNoData
//
//  A copy-protected disk can have tracks with other address marks, with no
//  format, or with another track's sectors. The Apple doesn't find an address
//  field for any sector there. A disk with a DOS 3.3 or ProDOS catalog has a
//  format on every track, so there such a track is an error.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestData::FindTracksWithNoData (const SectorSet & hasMarks)
{
    static constexpr size_t  kPerTrack = (size_t) kSectorsPerTrack;



    noData &= ~hasMarks;

    for (size_t first = 0; first < kSectorCount && !owners.isKnown; first += kPerTrack)
    {
        bool  hasData = false;

        for (size_t at = first; at < first + kPerTrack; at++)
        {
            hasData = hasData || hasMarks[at] || classes[at] != ReadClass::Unreadable;
        }

        for (size_t at = first; at < first + kPerTrack && !hasData; at++)
        {
            noData.set (at);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::GetProtectedTracks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> ReadTestData::GetProtectedTracks() const
{
    std::vector<int>  tracks;



    for (int track = 0; track < kTrackCount; track++)
    {
        bool  isProtected = true;

        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            isProtected = isProtected && GetClass (track, sector) == ReadClass::Unreadable && noData[GetIndex (track, sector)];
        }

        if (isProtected)
        {
            tracks.push_back (track);
        }
    }

    return tracks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::IsOnlyProtected
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestData::IsOnlyProtected() const
{
    int         sectors = (int) GetProtectedTracks().size() * kSectorsPerTrack;
    ReadCounts  counts  = GetCounts();



    return sectors > 0 && counts.weak == 0 && counts.unreadable == sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::ComputeChecksum
//
////////////////////////////////////////////////////////////////////////////////

Word ReadTestData::ComputeChecksum (std::span<const Byte> sector)
{
    bool  isEmpty  = std::all_of (sector.begin(), sector.end(), [&sector] (Byte each) { return each == sector.front(); });
    Word  checksum = isEmpty ? (Word) 0 : CassoLinkCodec::ComputeCrc (sector);



    return (isEmpty || checksum != 0) ? checksum : (Word) 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::Encode
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestData::Encode (std::vector<Byte> & outResults) const
{
    std::span<Byte>  area;



    outResults.assign (kOffsetOwners, 0);

    outResults[kOffsetTestId] = kTestId;
    outResults[kOffsetStatus] = (Byte) status;
    outResults[kOffsetSlot]   = slot;
    outResults[kOffsetDrive]  = drive;

    for (size_t at = 0; at < kSectorCount; at++)
    {
        outResults[kHeaderSize + at]     = (Byte) classes[at];
        outResults[kOffsetFailures + at] = failures[at];
    }

    area = outResults;

    pitch.Encode (area.subspan (kOffsetAngles));

    for (size_t track = 1; track < angles.size(); track++)
    {
        angles[track].Encode (area.subspan (kOffsetAngles + track * TrackAngle::kEncodedSize));
    }

    owners.Encode (outResults);
    SectorOwners::AppendText (comparedRunId, outResults);
    SectorOwners::AppendText (comparedLabel, outResults);

    for (Word checksum : checksums)
    {
        outResults.push_back ((Byte) checksum);
        outResults.push_back ((Byte) (checksum >> 8));
    }

    SectorOwners::AppendText (owners.volumeName, outResults);

    for (size_t at = 0; at < kSectorCount; at += 8)
    {
        Byte  bits = 0;

        for (size_t bit = 0; bit < 8; bit++)
        {
            bits |= noData[at + bit] ? (Byte) (1 << bit) : (Byte) 0;
        }

        outResults.push_back (bits);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestData::Decode
//
//  ERROR_INVALID_DATA for an area that is too short, is another test's, or has
//  a class that isn't defined.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ReadTestData::Decode (std::span<const Byte> results, ReadTestData & outData)
{
    HRESULT       hr           = S_OK;
    bool          isWhole      = results.size() >= kOffsetOwners;
    bool          isRead       = isWhole && results[kOffsetTestId] == kTestId;
    bool          isKnown      = true;
    bool          hasTexts     = false;
    bool          hasChecksums = false;
    size_t        at           = kOffsetOwners;
    ReadTestData  data;



    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    data.status = (DiagnosticStatus) results[kOffsetStatus];
    data.slot   = results[kOffsetSlot];
    data.drive  = results[kOffsetDrive];

    for (size_t index = 0; index < kSectorCount; index++)
    {
        Byte  value = results[kHeaderSize + index];

        isKnown              = isKnown && value <= (Byte) ReadClass::Unreadable;
        data.classes[index]  = (ReadClass) value;
        data.failures[index] = results[kOffsetFailures + index];
    }

    CBREx (isKnown, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    data.pitch = SectorPitch::Decode (results.subspan (kOffsetAngles));

    for (size_t track = 1; track < data.angles.size(); track++)
    {
        data.angles[track] = TrackAngle::Decode (results.subspan (kOffsetAngles + track * TrackAngle::kEncodedSize));
    }

    hr = data.owners.Decode (results, at);
    CHR (hr);

    hasTexts = SectorOwners::TryReadText (results, at, data.comparedRunId) && SectorOwners::TryReadText (results, at, data.comparedLabel);
    CBREx (hasTexts, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hasChecksums = results.size() > at;
    isWhole      = !hasChecksums || results.size() - at >= kChecksumsSize;
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t index = 0; index < kSectorCount && hasChecksums; index++)
    {
        data.checksums[index] = (Word) (results[at + index * 2] | (results[at + index * 2 + 1] << 8));
    }

    at += hasChecksums ? kChecksumsSize : 0;

    if (results.size() > at)
    {
        hasTexts = SectorOwners::TryReadText (results, at, data.owners.volumeName);
        CBREx (hasTexts, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

    if (results.size() > at)
    {
        isWhole = results.size() - at >= kNoDataSize;
        CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (size_t index = 0; index < kSectorCount; index++)
        {
            data.noData[index] = ((results[at + index / 8] >> (index % 8)) & 1) != 0;
        }
    }

    outData = std::move (data);

Error:
    return hr;
}





