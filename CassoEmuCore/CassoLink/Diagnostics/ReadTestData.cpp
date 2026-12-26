#include "Pch.h"

#include "CassoLink/Diagnostics/ReadTestData.h"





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

    for (size_t track = 0; track < angles.size(); track++)
    {
        angles[track].Encode (area.subspan (kOffsetAngles + track * TrackAngle::kEncodedSize));
    }

    owners.Encode (outResults);
    SectorOwners::AppendText (comparedRunId, outResults);
    SectorOwners::AppendText (comparedLabel, outResults);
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
    HRESULT       hr       = S_OK;
    bool          isWhole  = results.size() >= kOffsetOwners;
    bool          isRead   = isWhole && results[kOffsetTestId] == kTestId;
    bool          isKnown  = true;
    bool          hasTexts = false;
    size_t        at       = kOffsetOwners;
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

    for (size_t track = 0; track < data.angles.size(); track++)
    {
        data.angles[track] = TrackAngle::Decode (results.subspan (kOffsetAngles + track * TrackAngle::kEncodedSize));
    }

    hr = data.owners.Decode (results, at);
    CHR (hr);

    hasTexts = SectorOwners::TryReadText (results, at, data.comparedRunId) && SectorOwners::TryReadText (results, at, data.comparedLabel);
    CBREx (hasTexts, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outData = std::move (data);

Error:
    return hr;
}





