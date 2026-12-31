#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/AffectedFiles.h"
#include "CassoLink/Diagnostics/ErrorPattern.h"
#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadComparison
//
//  What two read tests of one disk, in two drives, add up to. Undetermined is
//  for two drives with errors in different places, or a test that didn't
//  finish. Protected is for tracks with no standard data in both drives.
//
////////////////////////////////////////////////////////////////////////////////

enum class ReadComparison : Byte
{
    BothClean,
    Disk,
    FirstDrive,
    SecondDrive,
    Protected,
    Undetermined
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict
//
//  The text of a read test's results page. A comparison is of the two tests in
//  the order they ran: `first` is the earlier one.
//
//  No text has a cause for the errors, since a weak recording has the
//  same errors as a damaged surface.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTestVerdict
{
public:
    //  A row of the list under the verdict. sectors has the sectors of a file
    //  by index, for the picture to highlight, and is empty for the others.
    struct Row
    {
        std::wstring  name;
        std::wstring  value;
        int           file = -1;
    };

    static constexpr size_t  kMaxRanges = 4;

    static std::wstring      GetHeading         (const ReadTestData & data);
    static std::wstring      GetDetail          (const ReadTestData & data);
    static std::wstring      GetNextStep        (const ReadTestData & data);
    static std::vector<Row>  GetRows            (const ReadTestData & data);
    static std::wstring      GetPatternText     (const ErrorPattern & pattern);

    static ReadComparison    Compare            (const ReadTestData & first, const ReadTestData & second);
    static std::wstring      GetCompareHeading  (ReadComparison comparison, const std::wstring & firstLabel, const std::wstring & secondLabel);
    static std::wstring      GetCompareDetail   (ReadComparison comparison);
    static std::wstring      GetCompareNextStep (ReadComparison comparison);

    //  "3 unreadable sectors, 1 weak sector", without the kind that there are
    //  none of. Empty for no errors.
    static std::wstring      GetCountsText      (const ReadCounts & counts);

    //  A sector with an error in both tests, or beside one in the other.
    static std::vector<Byte> GetCommonErrors    (const ReadTestData & first, const ReadTestData & second);

    //  "Track 3", "Tracks 28 to 34", or "Tracks 3, 17, and 28 to 30", and a
    //  count of the tracks for more than kMaxRanges of them.
    static std::wstring      GetTracksText      (const std::vector<int> & tracks);

    //  The label of an outlined area: "Errors on tracks 28 to 34".
    static std::wstring      GetErrorAreaText   (const std::vector<int> & tracks);

    //  Every track: "tracks 1, 4, and 9 to 12", or "every other track from 1 to
    //  33".
    static std::wstring      GetTrackListText   (const std::vector<int> & tracks);

    //  "0 to 3", "5", and "9", and the list of them in one line.
    static std::vector<std::wstring>  GetRanges  (const std::vector<int> & numbers);
    static std::wstring               JoinRanges (const std::vector<std::wstring> & ranges);

    //  A sector's line: its track, sector, class, failed reads, and file.
    static std::wstring      GetSectorText      (const ReadTestData & data, int track, int sector);
    static std::wstring      GetClassText       (ReadClass readClass);
    static std::wstring      GetOwnerText       (const SectorOwners & owners, size_t at);

private:
    static constexpr double           kSameShare     = 0.5;
    static constexpr const wchar_t  * kProtected     = L"This disk may be copy-protected";
    static constexpr const wchar_t  * kMayBeInvalid  = L"These results may not be valid, because copy protection is often designed to cause read errors.";
    static constexpr const wchar_t  * kProtectedNext = L"These tracks aren't a sign of a bad disk or drive. To test the drive, read a disk that isn't copy-protected.";

    static bool          IsError      (ReadClass readClass) { return readClass == ReadClass::Weak || readClass == ReadClass::Unreadable; }
    static bool          HasErrorNear (const ReadTestData & data, int track, int sector);
    static std::wstring  GetCount     (int count, const wchar_t * one, const wchar_t * many);
    static std::wstring  GetReadText  (const ReadTestData & data, size_t file);
    static std::wstring  GetErrorText (int unreadable, int weak);
};

