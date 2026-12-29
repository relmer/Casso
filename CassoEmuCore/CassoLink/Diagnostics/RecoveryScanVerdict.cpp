#include "Pch.h"

#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"

#include "CassoLink/Diagnostics/ReadTestVerdict.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanData::GetCounts
//
////////////////////////////////////////////////////////////////////////////////

RecoveryCounts RecoveryScanData::GetCounts() const
{
    RecoveryCounts  counts;



    for (SectorClass each : classes)
    {
        DiskRecoveryScan::AddCount (each, counts);
    }

    return counts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanData::GetMissing
//
////////////////////////////////////////////////////////////////////////////////

ReadCounts RecoveryScanData::GetMissing() const
{
    RecoveryCounts  counts = GetCounts();
    ReadCounts      missing;



    missing.unreadable = counts.unreadable;
    missing.notRead    = counts.notRead;

    return missing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanData::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RecoveryScanData::Decode (const DiagnosticReport & report, RecoveryScanData & outData)
{
    HRESULT  hr = S_OK;



    outData = RecoveryScanData();

    hr = DiskRecoveryScan::DecodeClasses (report.results, outData.classes);
    CHR (hr);

    DiskRecoveryScan::DecodeAngles  (report.results, outData.pitch, outData.angles);
    DiskRecoveryScan::DecodeEffort  (report.results, outData.effort);
    DiskRecoveryScan::DecodeSectors (report.results, outData.sectors);

    outData.status = report.status;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetHeading
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetHeading (const RecoveryScanData & data)
{
    RecoveryCounts  counts = data.GetCounts();
    std::wstring    text;



    if (data.status == DiagnosticStatus::NoDisk)
    {
        text = L"There's no disk to read";
    }
    else if (counts.notRead == (int) DiskRecoveryScan::kSectorCount)
    {
        text = L"Nothing was read";
    }
    else if (data.status != DiagnosticStatus::Complete)
    {
        text = L"The scan didn't finish";
    }
    else if (counts.unreadable > 0)
    {
        text = GetCount (counts.unreadable, L"sector", L"sectors") + L" couldn't be recovered";
    }
    else if (counts.recovered + counts.reconstructed > 0)
    {
        text = L"Every sector was recovered";
    }
    else
    {
        text = L"Every sector was read";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetDetail
//
//  A sentence for each class that the disk has sectors of. A scan that was
//  stopped before the second read has no good sectors, so its text starts with
//  the sectors that were read once.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetDetail (const RecoveryScanData & data)
{
    RecoveryCounts  counts = data.GetCounts();
    std::wstring    effort = GetEffortText (data);
    std::wstring    text;



    if (data.status == DiagnosticStatus::NoDisk)
    {
        return L"The drive is empty, its door is open, or the disk isn't formatted for an Apple II.";
    }

    if (counts.good > 0 || counts.readOnce == 0)
    {
        text = std::format (L"{} of {} sectors are good.", counts.good, DiskRecoveryScan::kSectorCount);
    }

    text += counts.readOnce > 0      ? L" " + GetCount (counts.readOnce,      L"sector was", L"sectors were") + L" read only once."                                         : L"";
    text += counts.recovered > 0     ? L" " + GetCount (counts.recovered,     L"sector was", L"sectors were") + L" recovered from several reads that match."                : L"";
    text += counts.reconstructed > 0 ? L" " + GetCount (counts.reconstructed, L"sector was", L"sectors were") + L" reconstructed, and may have errors."                     : L"";
    text += counts.unreadable > 0    ? L" " + GetCount (counts.unreadable,    L"sector is",  L"sectors are")  + L" unreadable."                                             : L"";
    text += counts.notRead > 0       ? L" " + GetCount (counts.notRead,       L"sector wasn't", L"sectors weren't") + L" read."                                             : L"";
    text += effort.empty()           ? L"" : L"\n\n" + effort;

    return text.starts_with (L' ') ? text.substr (1) : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RecoveryScanVerdict::Row> RecoveryScanVerdict::GetRows (const RecoveryScanData & data)
{
    std::vector<Row>  rows;



    for (int track = 0; track < DiskRecoveryScan::kTrackCount; track++)
    {
        AddRow (data, track, SectorClass::Unreadable,    L"unreadable",    rows);
        AddRow (data, track, SectorClass::Reconstructed, L"reconstructed", rows);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::AddRow
//
//  The track's sectors of one class, if it has any.
//
////////////////////////////////////////////////////////////////////////////////

void RecoveryScanVerdict::AddRow (const RecoveryScanData & data, int track, SectorClass sectorClass, const wchar_t * kind, std::vector<Row> & ioRows)
{
    std::vector<int>  sectors;
    std::wstring      value;



    for (int sector = 0; sector < DiskRecoveryScan::kSectorsPerTrack; sector++)
    {
        if (data.classes[RecoveryScanData::GetIndex (track, sector)] == sectorClass)
        {
            sectors.push_back (sector);
        }
    }

    if (sectors.empty())
    {
        return;
    }

    value = sectors.size() == DiskRecoveryScan::kSectorsPerTrack ? std::wstring (L"All sectors")
                                                                 : (sectors.size() == 1 ? L"Sector " : L"Sectors ") + ReadTestVerdict::JoinRanges (ReadTestVerdict::GetRanges (sectors));

    ioRows.push_back (Row { std::format (L"Track {}, {}", track, kind), value });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetEffortText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetEffortText (const RecoveryScanData & data)
{
    const DiskRecoveryScan::Effort  & effort  = data.effort;
    int                               retries = *std::max_element (effort.retries.begin(), effort.retries.end());
    int                               turns   = *std::max_element (effort.turns.begin(), effort.turns.end());
    int                               tracks  = (int) std::count_if (effort.turns.begin(), effort.turns.end(), [] (Byte each) { return each > 0; });
    std::wstring                      text;



    if (retries > 0)
    {
        text = std::format (L"The sectors that failed were read again up to {}.", GetCount (retries, L"time", L"times"));
    }

    if (tracks > 0)
    {
        text += text.empty() ? L"" : L" ";
        text += std::format (L"{} then read for {}{} turns of the disk{}.", GetCount (tracks, L"track was", L"tracks were"), tracks > 1 ? L"up to " : L"", turns, tracks > 1 ? L" each" : L"");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetSectorText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetSectorText (const RecoveryScanData & data, int track, int sector)
{
    size_t        at      = RecoveryScanData::GetIndex (track, sector);
    SectorClass   each    = data.classes[at];
    int           retries = data.effort.retries[at];
    int           turns   = data.effort.turns[(size_t) track];
    bool          hasFail = each == SectorClass::Recovered || each == SectorClass::Reconstructed || each == SectorClass::Unreadable;
    std::wstring  text    = std::format (L"Track {}, sector {}\n{}", track, sector, GetClassText (each));



    if (hasFail && retries > 0)
    {
        text += L"\nRead again " + GetCount (retries, L"time", L"times");
    }

    if (hasFail && turns > 0)
    {
        text += std::format (L"\nTrack read for {} turns", turns);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetClassText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetClassText (SectorClass sectorClass)
{
    const wchar_t  * text = L"Not read";



    switch (sectorClass)
    {
        case SectorClass::ReadOnce:      text = L"Read once";                     break;
        case SectorClass::Good:          text = L"Good";                          break;
        case SectorClass::Recovered:     text = L"Recovered";                     break;
        case SectorClass::Reconstructed: text = L"Reconstructed, may have errors"; break;
        case SectorClass::Unreadable:    text = L"Unreadable";                    break;
        case SectorClass::NotRead:       break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetPhaseText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetPhaseText (const RecoveryProgress & progress)
{
    int           last = DiskRecoveryScan::kTrackCount - 1;
    std::wstring  text;



    switch (progress.phase)
    {
        case RecoveryPhase::NotStarted:
        case RecoveryPhase::ReadingOnce: text = std::format (L"Reading track {} of {}", progress.track, last);                                                        break;
        case RecoveryPhase::Rereading:   text = std::format (L"Retrying track {}", progress.track);                                                                   break;
        case RecoveryPhase::Confirming:  text = std::format (L"Reading track {} of {} a second time", progress.track, last);                                          break;
        case RecoveryPhase::Capturing:   text = std::format (L"Recovering track {}, turn {} of {}", progress.track, progress.revolutions, progress.revolutionLimit);  break;
        case RecoveryPhase::Finished:    text = L"Finishing";                                                                                                         break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetCountText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetCountText (const RecoveryScanData & data)
{
    RecoveryCounts  counts = data.GetCounts();



    return std::format (L"{} of {} sectors read", (int) DiskRecoveryScan::kSectorCount - counts.notRead - counts.unreadable, DiskRecoveryScan::kSectorCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetErrorsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetErrorsText (const RecoveryScanData & data)
{
    RecoveryCounts  counts = data.GetCounts();
    int             saved  = counts.recovered + counts.reconstructed;



    return counts.unreadable + saved > 0 ? std::format (L"{} recovered, {} so far", GetCount (saved, L"sector", L"sectors"), GetCount (counts.unreadable, L"unreadable sector", L"unreadable sectors")) : L"No unreadable sectors so far";
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict::GetCount
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RecoveryScanVerdict::GetCount (int count, const wchar_t * one, const wchar_t * many)
{
    return std::format (L"{} {}", count, count == 1 ? one : many);
}
