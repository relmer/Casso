#include "Pch.h"

#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetHeading
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetHeading (const ReadTestData & data)
{
    ReadCounts    counts = data.GetCounts();
    std::wstring  text;



    if (!data.GetProtectedTracks().empty())
    {
        text = kProtected;
    }
    else if (counts.unreadable > 0)
    {
        std::vector<int>  tracks = ErrorPattern::Find (data).GetTracks();

        text = GetTracksText (tracks) + (tracks.size() == 1 ? L" doesn't read fully" : L" don't read fully");
    }
    else if (data.status == DiagnosticStatus::NoDisk)
    {
        text = L"There's no disk to read";
    }
    else if (counts.GetRead() == 0)
    {
        text = L"Nothing was read";
    }
    else if (counts.notRead > 0 || data.status != DiagnosticStatus::Complete)
    {
        text = L"The test didn't finish";
    }
    else if (counts.weak > 0)
    {
        text = (counts.weak == 1) ? L"This disk reads but has a weak sector" : L"This disk reads but has some weak sectors";
    }
    else
    {
        text = L"This disk reads cleanly";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetCountsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetCountsText (const ReadCounts & counts)
{
    std::wstring  text;



    text += counts.unreadable > 0 ? GetCount (counts.unreadable, L"unreadable sector", L"unreadable sectors") : L"";
    text += counts.unreadable > 0 && counts.weak > 0 ? L", " : L"";
    text += counts.weak > 0 ? GetCount (counts.weak, L"weak sector", L"weak sectors") : L"";

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetErrorText
//
//  Empty for no errors.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetErrorText (int unreadable, int weak)
{
    std::wstring  text;



    if (unreadable > 0 && weak > 0)
    {
        text = std::format (L"{} unreadable and {} {} weak.", GetCount (unreadable, L"sector is", L"sectors are"), weak, weak == 1 ? L"is" : L"are");
    }
    else if (unreadable > 0)
    {
        text = GetCount (unreadable, L"sector is", L"sectors are") + L" unreadable.";
    }
    else if (weak > 0)
    {
        text = GetCount (weak, L"sector was", L"sectors were") + L" read only after a retry.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetDetail
//
//  The pattern of the errors isn't in the text of a disk with protected tracks,
//  since those tracks are most of it. Tracks that GetTracksText only counts
//  are listed here.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetDetail (const ReadTestData & data)
{
    ReadCounts        counts   = data.GetCounts();
    std::wstring      text;
    std::wstring      pattern  = GetPatternText (ErrorPattern::Find (data));
    std::vector<int>  tracks   = data.GetProtectedTracks();
    std::wstring      others   = GetErrorText (counts.unreadable - (int) tracks.size() * ReadTestData::kSectorsPerTrack, counts.weak);
    bool              isClean  = data.IsOnlyProtected() && counts.good > 0 && counts.notRead == 0;
    bool              isLong   = false;



    if (data.status == DiagnosticStatus::NoDisk)
    {
        return L"The drive is empty, its door is open, or the disk isn't formatted for an Apple II.";
    }

    if (!tracks.empty())
    {
        isLong   = GetRanges (tracks).size() > kMaxRanges;
        text     = std::wstring (kMayBeInvalid) + L" " + GetTracksText (tracks) + (tracks.size() == 1 ? L" has" : L" have") + L" no standard data";
        text    += isLong  ? L": " + GetTrackListText (tracks) + L"." : L".";
        text    += isClean ? L" The other tracks have no errors." : !others.empty() ? L" On the other tracks, " + others : L"";
        pattern  = L"";
    }
    else if (counts.HasError())
    {
        tracks = ErrorPattern::Find (data).GetTracks();
        text   = GetErrorText (counts.unreadable, counts.weak);
        text  += GetRanges (tracks).size() > kMaxRanges ? L" The errors are on " + GetTrackListText (tracks) + L"." : L"";
    }
    else if (counts.notRead == 0 && data.status == DiagnosticStatus::Complete)
    {
        text = std::format (L"All {} sectors were read twice with no retries.", counts.good);
    }
    else if (counts.notRead == 0)
    {
        text = std::format (L"All {} sectors were read with no retries, but some were read only once.", counts.good);
    }

    text += pattern.empty() ? L"" : L" " + pattern;

    if (counts.notRead > 0)
    {
        text += std::format (L"{}{} of {} sectors were read.", text.empty() ? L"" : L" ", counts.GetRead(), ReadTestData::kSectorCount);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetNextStep
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetNextStep (const ReadTestData & data)
{
    if (data.status == DiagnosticStatus::NoDisk)
    {
        return L"Check the disk and the drive door, then run the test again.";
    }

    if (data.IsOnlyProtected())
    {
        return kProtectedNext;
    }

    return data.GetCounts().HasError() ? L"Next, read this disk in another drive to find out whether the disk or the drive is at fault." : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetPatternText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetPatternText (const ErrorPattern & pattern)
{
    const wchar_t  * text = L"";



    switch (pattern.GetKind())
    {
        case ErrorKind::Line:       text = L"The errors line up across the tracks, so the disk may be scratched or creased."; break;
        case ErrorKind::Spot:       text = L"The errors are in one spot.";               break;
        case ErrorKind::Ring:       text = L"The errors cover whole tracks.";            break;
        case ErrorKind::Scattered:  text = L"The errors are scattered.";                 break;
        case ErrorKind::None:       break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetReadText
//
//  A file's sectors are found from its index, so they are unknown for a file
//  whose index wasn't read.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetReadText (const ReadTestData & data, size_t file)
{
    int           sectors = 0;
    int           read    = 0;
    std::wstring  text;



    for (size_t at = 0; at < data.owners.owners.size(); at++)
    {
        bool  isOwned = data.owners.owners[at] == (Word) file;

        sectors += isOwned ? 1 : 0;
        read    += isOwned && data.classes[at] != ReadClass::NotRead ? 1 : 0;
    }

    if (read == 0)
    {
        text = L"Not read";
    }
    else if (read < sectors)
    {
        text = std::format (L"{} of {} sectors read", read, sectors);
    }
    else
    {
        text = GetCount (sectors, L"sector", L"sectors");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetRows
//
//  The affected files, or that there are none, then the parts of the disk that
//  aren't files. A disk with no errors has every file.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ReadTestVerdict::Row> ReadTestVerdict::GetRows (const ReadTestData & data)
{
    AffectedFiles::Result  found  = AffectedFiles::Find (data.owners, data.classes);
    ReadCounts             counts = data.GetCounts();
    std::vector<Row>       rows;



    if (counts.GetRead() == 0)
    {
        return rows;
    }

    if (!found.isKnown)
    {
        rows.push_back ({ L"Files", L"Couldn't be checked" });
        return rows;
    }

    if (!counts.HasError())
    {
        for (size_t file = 0; file < data.owners.files.size(); file++)
        {
            rows.push_back ({ TextEncoding::Utf8ToWide (data.owners.files[file]), GetReadText (data, file), (int) file });
        }

        return rows;
    }

    if (found.IsOnlyFreeSpace())
    {
        rows.push_back ({ L"Files affected", L"None, all in free space" });
        return rows;
    }

    for (const AffectedFile & file : found.files)
    {
        auto          place = std::find (data.owners.files.begin(), data.owners.files.end(), file.name);
        std::wstring  value = file.unreadable > 0 ? std::format (L"{} unreadable", file.unreadable) : L"";

        value += file.weak > 0 ? std::format (L"{}{} weak", value.empty() ? L"" : L", ", file.weak) : L"";

        rows.push_back ({ TextEncoding::Utf8ToWide (file.name), value, (int) (place - data.owners.files.begin()) });
    }

    for (const auto & [name, errors] : { std::pair (L"Catalog", found.catalogErrors), std::pair (L"Free-space map", found.freeMapErrors), std::pair (L"Boot area", found.bootErrors),
                                          std::pair (L"Free space", found.freeErrors) })
    {
        if (errors > 0)
        {
            rows.push_back ({ name, GetCount (errors, L"sector with errors", L"sectors with errors") });
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::HasErrorNear
//
//  The same sector, or the one on either side of it. A weak place near the end
//  of a sector can fail its neighbor in another drive.
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestVerdict::HasErrorNear (const ReadTestData & data, int track, int sector)
{
    bool  hasError = false;



    for (int offset = -1; offset <= 1; offset++)
    {
        hasError = hasError || IsError (data.GetClass (track, (sector + offset + ReadTestData::kSectorsPerTrack) % ReadTestData::kSectorsPerTrack));
    }

    return hasError;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetCommonErrors
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> ReadTestVerdict::GetCommonErrors (const ReadTestData & first, const ReadTestData & second)
{
    std::vector<Byte>  common (ReadTestData::kSectorCount, 0);



    for (int track = 0; track < ReadTestData::kTrackCount; track++)
    {
        for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
        {
            bool  inFirst  = IsError (first.GetClass (track, sector))  && HasErrorNear (second, track, sector);
            bool  inSecond = IsError (second.GetClass (track, sector)) && HasErrorNear (first, track, sector);

            common[ReadTestData::GetIndex (track, sector)] = inFirst || inSecond ? 1 : 0;
        }
    }

    return common;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::Compare
//
//  The disk is at fault when at least half of the errors of the test with fewer
//  of them are in the other test too. A drive is the suspect when it has
//  errors and the other doesn't. Tracks with no standard data in both drives are
//  the disk's protection, and not a fault of either.
//
////////////////////////////////////////////////////////////////////////////////

ReadComparison ReadTestVerdict::Compare (const ReadTestData & first, const ReadTestData & second)
{
    ReadComparison     comparison   = ReadComparison::Undetermined;
    bool               areComplete  = first.status == DiagnosticStatus::Complete && second.status == DiagnosticStatus::Complete;
    ReadCounts         firstCounts  = first.GetCounts();
    ReadCounts         secondCounts = second.GetCounts();
    std::vector<Byte>  common       = GetCommonErrors (first, second);
    int                shared[2]    = {};
    int                errors[2]    = { firstCounts.weak + firstCounts.unreadable, secondCounts.weak + secondCounts.unreadable };
    int                fewer        = errors[0] <= errors[1] ? 0 : 1;



    for (size_t at = 0; at < common.size(); at++)
    {
        shared[0] += common[at] != 0 && IsError (first.classes[at])  ? 1 : 0;
        shared[1] += common[at] != 0 && IsError (second.classes[at]) ? 1 : 0;
    }

    if (!areComplete)
    {
        comparison = ReadComparison::Undetermined;
    }
    else if (!first.GetProtectedTracks().empty() && !second.GetProtectedTracks().empty())
    {
        comparison = ReadComparison::Protected;
    }
    else if (errors[0] == 0 && errors[1] == 0)
    {
        comparison = ReadComparison::BothClean;
    }
    else if (errors[1] == 0)
    {
        comparison = ReadComparison::FirstDrive;
    }
    else if (errors[0] == 0)
    {
        comparison = ReadComparison::SecondDrive;
    }
    else if (shared[fewer] >= errors[fewer] * kSameShare)
    {
        comparison = ReadComparison::Disk;
    }

    return comparison;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetCompareHeading
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetCompareHeading (ReadComparison comparison, const std::wstring & firstLabel, const std::wstring & secondLabel)
{
    std::wstring  text;



    switch (comparison)
    {
        case ReadComparison::BothClean:     text = L"Both drives read this disk cleanly";                     break;
        case ReadComparison::Disk:          text = L"It's the disk, not the drive";                           break;
        case ReadComparison::FirstDrive:    text = std::format (L"It's probably the drive: {}", firstLabel);  break;
        case ReadComparison::SecondDrive:   text = std::format (L"It's probably the drive: {}", secondLabel); break;
        case ReadComparison::Protected:     text = kProtected;                                                break;
        case ReadComparison::Undetermined:  text = L"The cause isn't clear yet";                                 break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetCompareDetail
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetCompareDetail (ReadComparison comparison)
{
    std::wstring  text;



    switch (comparison)
    {
        case ReadComparison::Disk:
            text = L"Both drives have errors in the same places, outlined in white. The surface may be damaged, or the recording may be weak.";
            break;

        case ReadComparison::FirstDrive:
        case ReadComparison::SecondDrive:
            text = L"The other drive read this disk with no errors.";
            break;

        case ReadComparison::Protected:
            text = std::wstring (kMayBeInvalid) + L" Some tracks have no standard data in either drive.";
            break;

        case ReadComparison::Undetermined:
            text = L"The errors are in different places, or one of the tests didn't finish.";
            break;

        case ReadComparison::BothClean:
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetCompareNextStep
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetCompareNextStep (ReadComparison comparison)
{
    std::wstring  text;



    switch (comparison)
    {
        case ReadComparison::Disk:
            text = L"Save a disk image first. Then run the read/write test to see if the disk can be reused. The test erases the disk.";
            break;

        case ReadComparison::FirstDrive:
        case ReadComparison::SecondDrive:
            text = L"Clean that drive's head and run its full suite with a scratch disk.";
            break;

        case ReadComparison::Protected:
            text = kProtectedNext;
            break;

        case ReadComparison::Undetermined:
            text = L"Clean the heads of both drives, then read the disk in each one again.";
            break;

        case ReadComparison::BothClean:
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetTracksText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetTracksText (const std::vector<int> & tracks)
{
    std::vector<std::wstring>  ranges = GetRanges (tracks);



    if (ranges.size() > kMaxRanges)
    {
        return std::format (L"{} tracks", tracks.size());
    }

    return (tracks.size() == 1 ? L"Track " : L"Tracks ") + JoinRanges (ranges);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetErrorAreaText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetErrorAreaText (const std::vector<int> & tracks)
{
    return L"Errors on " + GetTrackListText (tracks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetTrackListText
//
//  A disk protected on every other track has too many numbers to read as a
//  list.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetTrackListText (const std::vector<int> & tracks)
{
    constexpr int  kEveryOther  = 2;
    bool           isEveryOther = tracks.size() > kMaxRanges;



    for (size_t at = 1; at < tracks.size(); at++)
    {
        isEveryOther = isEveryOther && tracks[at] == tracks[at - 1] + kEveryOther;
    }

    if (isEveryOther)
    {
        return std::format (L"every other track from {} to {}", tracks.front(), tracks.back());
    }

    return (tracks.size() == 1 ? L"track " : L"tracks ") + JoinRanges (GetRanges (tracks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetRanges
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> ReadTestVerdict::GetRanges (const std::vector<int> & numbers)
{
    std::vector<std::wstring>  ranges;



    for (size_t at = 0; at < numbers.size();)
    {
        size_t  end = at;

        while (end + 1 < numbers.size() && numbers[end + 1] == numbers[end] + 1)
        {
            end++;
        }

        ranges.push_back (end == at ? std::format (L"{}", numbers[at]) : std::format (L"{} to {}", numbers[at], numbers[end]));
        at = end + 1;
    }

    return ranges;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::JoinRanges
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::JoinRanges (const std::vector<std::wstring> & ranges)
{
    std::wstring  text;



    for (size_t at = 0; at < ranges.size(); at++)
    {
        bool  isLast = at + 1 == ranges.size();

        text += at == 0 ? L"" : isLast && ranges.size() == 2 ? L" and " : isLast ? L", and " : L", ";
        text += ranges[at];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetClassText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetClassText (ReadClass readClass)
{
    const wchar_t  * text = L"Not read";



    switch (readClass)
    {
        case ReadClass::Good:        text = L"Good";                     break;
        case ReadClass::Weak:        text = L"Weak, read after a retry"; break;
        case ReadClass::Unreadable:  text = L"Unreadable";               break;
        case ReadClass::NotRead:     break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetOwnerText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetOwnerText (const SectorOwners & owners, size_t at)
{
    std::wstring  text;
    Word          owner = owners.owners.at (at);



    if (owner < owners.files.size())
    {
        return TextEncoding::Utf8ToWide (owners.files[owner]);
    }

    switch (owner)
    {
        case SectorOwners::kFree:     text = L"Free space";     break;
        case SectorOwners::kCatalog:  text = L"Catalog";        break;
        case SectorOwners::kFreeMap:  text = L"Free-space map"; break;
        case SectorOwners::kBoot:     text = L"Boot area";      break;
        default:                      break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetSectorText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetSectorText (const ReadTestData & data, int track, int sector)
{
    size_t        at       = ReadTestData::GetIndex (track, sector);
    std::wstring  text     = std::format (L"Track {}, sector {}\n{}", track, sector, GetClassText (data.classes[at]));
    std::wstring  owner    = GetOwnerText (data.owners, at);
    int           failures = data.failures[at];



    text += failures > 0   ? L"\n" + GetCount (failures, L"failed read", L"failed reads") : L"";
    text += owner.empty()  ? L"" : L"\n" + owner;

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdict::GetCount
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestVerdict::GetCount (int count, const wchar_t * one, const wchar_t * many)
{
    return std::format (L"{} {}", count, count == 1 ? one : many);
}





