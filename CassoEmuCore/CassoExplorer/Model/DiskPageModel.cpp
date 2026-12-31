#include "Pch.h"

#include "CassoExplorer/Model/DiskPageModel.h"

#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveHistoryRows.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel::IsOnManyComputers
//
////////////////////////////////////////////////////////////////////////////////

bool DiskPageModel::IsOnManyComputers (const DiagnosticCatalogData & catalog, const DiskHistory & history)
{
    std::set<std::string>  computers;



    for (const Drive & drive : catalog.drives)
    {
        bool  hasRead  = std::any_of (history.GetReads().begin(),  history.GetReads().end(),  [&drive] (const DiskRead & read)   { return read.driveId == drive.id; });
        bool  hasWrite = std::any_of (history.GetWrites().begin(), history.GetWrites().end(), [&drive] (const DiskWrite & write) { return write.driveId == drive.id; });

        if (!drive.computerId.empty() && (hasRead || hasWrite))
        {
            computers.insert (drive.computerId);
        }
    }

    return computers.size() > 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel::GetDriveLabel
//
//  With tests on two computers, the label includes the computer, since both can
//  have a drive with the same name.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskPageModel::GetDriveLabel (const DiagnosticCatalogData & catalog, const std::string & driveId) const
{
    std::wstring  label    = TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDriveLabel (catalog, driveId));
    auto          drive    = std::find_if (catalog.drives.begin(), catalog.drives.end(), [&driveId] (const Drive & each) { return each.id == driveId; });
    auto          computer = catalog.computers.end();



    if (m_isOnManyComputers && drive != catalog.drives.end())
    {
        computer = std::find_if (catalog.computers.begin(), catalog.computers.end(), [&drive] (const Computer & each) { return each.id == drive->computerId; });
    }

    if (computer != catalog.computers.end())
    {
        label += L", " + TextEncoding::Utf8ToWide (computer->label);
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel::Set
//
////////////////////////////////////////////////////////////////////////////////

void DiskPageModel::Set (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const DriveTestSelection & selection)
{
    std::vector<const TestDisk *>  sides     = DiskTreeNodes::ListSides  (catalog, selection.diskId);
    std::set<std::string>          drives    = DiskTreeNodes::ListDrives (catalog, selection);
    const TestDisk               * disk      = nullptr;
    const TestDisk               * otherSide = nullptr;
    DiskHistory                    whole;
    DiskHistory                    other;



    *this = DiskPageModel();

    for (const TestDisk * side : sides)
    {
        DiskHistory  history  = DiskHistory::Build (runs, side->id);
        bool         isChosen = (selection.kind == DriveTestNodeKind::Disk) ? disk == nullptr || history.GetNewest() > whole.GetNewest() : side->id == selection.diskId;

        if (isChosen)
        {
            otherSide = disk != nullptr ? disk  : otherSide;
            other     = disk != nullptr ? whole : other;
            disk      = side;
            whole     = history;
        }
        else
        {
            otherSide = side;
            other     = history;
        }
    }

    if (disk == nullptr)
    {
        return;
    }

    m_diskId  = disk->id;
    m_history = DiskHistory::Build (runs, disk->id, &drives);

    m_isOnManyComputers = IsOnManyComputers (catalog, m_history);

    SetHeader  (catalog, *disk, selection, whole);
    SetVerdict (catalog);
    SetCause   (catalog, runs);

    for (const DiskRead & read : m_history.GetReads())
    {
        ReadCounts    counts = read.data.GetCounts();
        std::wstring  text   = counts.HasError() ? ReadTestVerdict::GetCountsText (counts) : std::wstring (L"no errors");

        text += counts.notRead > 0 ? std::format (L", {} not read", counts.notRead) : L"";

        m_captions.push_back (GetDriveLabel (catalog, read.driveId) + L": " + text);
    }

    for (const DiskWrite & write : m_history.GetWrites())
    {
        m_writes.push_back (Write { std::format (L"{}, {}: {}", write.text, GetDriveLabel (catalog, write.driveId), DriveTestTreeModel::GetHealthText (write.health)), write.health });
    }

    if (otherSide != nullptr && !other.GetNewest().empty())
    {
        std::wstring  result = (other.GetHealth() == DriveHealth::Untested) ? DriveHistoryRows::kNoResultText : DriveTestTreeModel::GetHealthText (other.GetHealth());

        m_otherSide = std::format (L"{}: {}. Last test: {}.", DiskTreeNodes::GetSideText (catalog, *otherSide), result, other.GetNewestText());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel::SetHeader
//
////////////////////////////////////////////////////////////////////////////////

void DiskPageModel::SetHeader (const DiagnosticCatalogData & catalog, const TestDisk & disk, const DriveTestSelection & selection, const DiskHistory & wholeSide)
{
    size_t  reads    = wholeSide.GetReads().size();
    auto    computer = std::find_if (catalog.computers.begin(), catalog.computers.end(), [&selection] (const Computer & each) { return each.id == selection.computerId; });



    m_header.title = TextEncoding::Utf8ToWide (disk.label);

    m_header.parts.push_back (DiskTreeNodes::GetSideText (disk.side));

    if (selection.kind == DriveTestNodeKind::DiskDrive)
    {
        m_header.parts.push_back (GetDriveLabel (catalog, selection.driveId));
    }
    else if (selection.kind == DriveTestNodeKind::DiskComputer)
    {
        m_header.parts.push_back (computer != catalog.computers.end() ? TextEncoding::Utf8ToWide (computer->label) : std::wstring (L"Not attached"));
    }
    else if (reads > 0)
    {
        m_header.parts.push_back (reads == 1 ? std::wstring (L"Read in 1 drive") : std::format (L"Read in {} drives", reads));
    }

    if (disk.isByName)
    {
        m_header.parts.push_back (L"Never formatted by Casso Drive Test");
    }

    if (disk.isReference)
    {
        m_header.parts.push_back (L"Reference disk");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel::SetVerdict
//
//  One drive's read has the same text as its results page. For more, the text is
//  the comparison's, and for more than two drives it doesn't have the word
//  "both".
//
////////////////////////////////////////////////////////////////////////////////

void DiskPageModel::SetVerdict (const DiagnosticCatalogData & catalog)
{
    ReadComparison  comparison = ReadComparison::Undetermined;
    bool            isMany     = m_history.GetReads().size() > 2;
    std::wstring    suspect;



    switch (m_history.GetFinding())
    {
        case DiskFinding::Clean:         comparison = ReadComparison::BothClean;    break;
        case DiskFinding::Disk:          comparison = ReadComparison::Disk;         break;
        case DiskFinding::Drive:         comparison = ReadComparison::FirstDrive;   break;
        case DiskFinding::Protected:     comparison = ReadComparison::Protected;    break;
        case DiskFinding::Undetermined:  comparison = ReadComparison::Undetermined; break;
        default:                                                                    break;
    }

    m_health = (m_history.GetFinding() == DiskFinding::None) ? DriveHealth::Untested : m_history.GetHealth();

    if (m_history.GetReads().empty())
    {
        m_heading = L"No read tests";
        m_detail  = L"A read-only test that checks the disk and file system for errors.";
        return;
    }

    if (m_history.GetReads().size() == 1)
    {
        const ReadTestData  & data = m_history.GetReads().front().data;

        m_heading = ReadTestVerdict::GetHeading  (data);
        m_detail  = ReadTestVerdict::GetDetail   (data);
        m_next    = ReadTestVerdict::GetNextStep (data);
        return;
    }

    suspect   = GetDriveLabel (catalog, m_history.GetSuspectDrive());
    m_heading = ReadTestVerdict::GetCompareHeading  (comparison, suspect, suspect);
    m_detail  = ReadTestVerdict::GetCompareDetail   (comparison);
    m_next    = ReadTestVerdict::GetCompareNextStep (comparison);

    if (isMany && comparison == ReadComparison::BothClean)
    {
        m_heading = L"Every drive read this disk cleanly";
    }
    else if (isMany && comparison == ReadComparison::Disk)
    {
        m_detail = L"Two or more drives have errors in the same places, outlined in white. The surface may be damaged, or the recording may be weak.";
    }
    else if (isMany && comparison == ReadComparison::FirstDrive)
    {
        m_detail = L"The other drives read this disk with no errors.";
    }
    else if (isMany && comparison == ReadComparison::Protected)
    {
        m_detail = L"Some tracks have no standard data in two or more drives, which is common on copy-protected disks.";
    }
    else if (isMany && comparison == ReadComparison::Undetermined)
    {
        m_heading = L"The cause isn't clear yet";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel::SetCause
//
//  With errors in the read tests, those are the problem and the page has their
//  text. The tracks of a copy-protected disk aren't a problem. Otherwise the
//  verdict is that of the tests that wrote to the disk, when there is no read
//  test or when the disk isn't known to be fine.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPageModel::SetCause (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs)
{
    const std::vector<DiskRead>  & reads       = m_history.GetReads();
    bool                           isReadError = std::any_of (reads.begin(), reads.end(), [] (const DiskRead & each) { return each.data.GetCounts().HasError() && !each.data.IsOnlyProtected(); });
    CauseTopic                     topic       = { CauseSubject::Disk, std::string(), m_diskId, isReadError };
    CauseChecklist                 list;
    std::wstring                   failures;
    bool                           isWriteUsed = false;



    if (!CauseChecklist::HasResults (runs, topic))
    {
        return;
    }

    list.Set (topic, catalog, runs, {});

    isWriteUsed = !isReadError && (reads.empty() || list.GetHealth() != DriveHealth::Good);

    if (isWriteUsed)
    {
        for (const CauseStep & step : list.GetSteps())
        {
            failures += (step.state == CauseStepState::Failed) ? (failures.empty() ? L"" : L" ") + step.text + L"." : L"";
        }

        m_health  = list.GetHealth();
        m_heading = list.GetHeading();
        m_detail  = !list.GetDetail().empty() ? list.GetDetail() : failures;
        m_next.clear();
    }

    if (list.IsSettled() || (!isReadError && !isWriteUsed))
    {
        return;
    }

    m_cause     = list.GetOther().has_value() ? *list.GetOther()    : topic;
    m_causeText = list.GetOther().has_value() ? list.GetOtherText() : CauseChecklist::kOpenText;
}
