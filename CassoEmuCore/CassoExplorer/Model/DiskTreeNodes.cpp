#include "Pch.h"

#include "CassoExplorer/Model/DiskTreeNodes.h"

#include "CassoExplorer/Model/DiskHistory.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::Append
//
//  The disks start closed. An open disk has its sides and computers open.
//
////////////////////////////////////////////////////////////////////////////////

void DiskTreeNodes::Append (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, std::vector<DxuiTreeNode> & roots, const std::vector<RunningTest> & running)
{
    DxuiTreeNode  group;



    group.id        = kGroupId;
    group.label     = L"Disks";
    group.secondary = true;

    for (const TestDisk * disk : ListInOrder (catalog, runs))
    {
        DxuiTreeNode              node;
        std::vector<DriveHealth>  healths;

        node.id        = MakeDiskId (disk->id);
        node.label     = GetDiskText (catalog, disk->id);
        node.iconGlyph = s_kpszMdl2Save;
        node.expanded  = false;

        for (const TestDisk * side : ListSides (catalog, disk->id))
        {
            node.children.push_back (BuildSide (catalog, runs, *side, running));
            healths.push_back       (DriveTestTreeModel::GetDotHealth (node.children.back().statusDot));
        }

        node.statusDot = DriveTestTreeModel::GetStatusDot (DriveTestTreeModel::GetWorstHealth (healths));

        group.children.push_back (std::move (node));
    }

    if (!group.children.empty())
    {
        roots.push_back (std::move (group));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::ListInOrder
//
//
//  By label in File Explorer's order, or the disk tested last first. A disk
//  with no runs is after the others, and disks that tie are in the catalog's
//  order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const TestDisk *> DiskTreeNodes::ListInOrder (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs)
{
    std::vector<const TestDisk *>                       disks;
    std::unordered_map<std::string, std::string>        latestBySide;
    std::unordered_map<const TestDisk *, std::string>   latest;
    std::unordered_map<const TestDisk *, std::wstring>  labels;



    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            latestBySide[run.diskId] = (std::max) (latestBySide[run.diskId], run.timestamp);
        }
    }

    for (const TestDisk & disk : catalog.disks)
    {
        if (disk.IsFirstSide())
        {
            disks.push_back (&disk);

            labels[&disk] = GetDiskText (catalog, disk.id);
            latest[&disk] = (std::max) (latestBySide[disk.id], disk.otherSideId.empty() ? std::string() : latestBySide[disk.otherSideId]);
        }
    }

    std::stable_sort (disks.begin(), disks.end(), [&] (const TestDisk * a, const TestDisk * b)
    {
        return (catalog.diskOrder == DiskOrder::Name) ? StrCmpLogicalW (labels[a].c_str(), labels[b].c_str()) < 0 : latest[a] > latest[b];
    });

    return disks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::BuildSide
//
//  The computers are in the catalog's order, then Not attached. Only the ones
//  with a drive that tested this side have a row.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode DiskTreeNodes::BuildSide (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const TestDisk & disk, const std::vector<RunningTest> & running)
{
    DxuiTreeNode                                       node;
    std::vector<std::pair<std::string, std::wstring>>  computers;



    node.id        = MakeSideId  (disk.id);
    node.label     = GetSideText (catalog, disk);
    node.statusDot = DriveTestTreeModel::GetStatusDot (DiskHistory::Build (runs, disk.id).GetHealth());

    for (const Computer & computer : catalog.computers)
    {
        computers.push_back ({ computer.id, TextEncoding::Utf8ToWide (computer.label) });
    }

    computers.push_back ({ std::string(), L"Not attached" });

    for (const auto & [computerId, label] : computers)
    {
        DxuiTreeNode  computer;

        computer.id        = MakeComputerId (disk.id, computerId);
        computer.label     = label;
        computer.iconGlyph = computerId.empty() ? L"" : s_kpszMdl2ThisPc;
        computer.secondary = computerId.empty();

        for (const Drive * drive : DriveTestTreeModel::GetDrivesOf (catalog, computerId))
        {
            auto          found = runs.find (drive->id);
            DxuiTreeNode  child = BuildDrive (*drive, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>(), disk.id, running);

            if (!child.children.empty())
            {
                computer.children.push_back (std::move (child));
            }
        }

        if (!computer.children.empty())
        {
            node.children.push_back (std::move (computer));
        }
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::BuildDrive
//
//  The dot is the newest run's health.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode DiskTreeNodes::BuildDrive (const Drive & drive, const std::vector<DiagnosticRun> & runs, const std::string & diskId, const std::vector<RunningTest> & running)
{
    DxuiTreeNode                        node;
    DriveHealth                         latest  = DriveHealth::Untested;
    std::vector<const DiagnosticRun *>  ordered;



    for (const DiagnosticRun & run : runs)
    {
        if (run.diskId == diskId)
        {
            ordered.push_back (&run);
        }
    }

    std::stable_sort (ordered.begin(), ordered.end(), [] (const DiagnosticRun * a, const DiagnosticRun * b) { return a->timestamp > b->timestamp; });

    node.id        = MakeDriveId (diskId, drive.id);
    node.label     = DriveTestTreeModel::GetDriveText (drive);
    node.iconGlyph = s_kpszMdl2Save;
    node.expanded  = false;

    for (const RunningTest & test : running)
    {
        if (test.driveId == drive.id && test.diskId == diskId)
        {
            node.children.push_back (DriveTestTreeModel::MakeRunningNode (MakeRunningId (diskId, drive.id), test));
        }
    }

    for (const DiagnosticRun * run : ordered)
    {
        DxuiTreeNode  child;

        child.id        = MakeRunId (diskId, drive.id, run->id);
        child.label     = DriveTestTreeModel::GetRunText (*run);
        child.iconGlyph = s_kpszMdl2Document;
        child.statusDot = DriveTestTreeModel::GetStatusDot (DriveTestTreeModel::GetRunHealth (*run));

        node.children.push_back (std::move (child));
    }

    if (!ordered.empty())
    {
        latest = DriveTestTreeModel::GetRunHealth (*ordered.front());
    }

    node.statusDot = DriveTestTreeModel::GetStatusDot (latest);

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::ListSides
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const TestDisk *> DiskTreeNodes::ListSides (const DiagnosticCatalogData & catalog, const std::string & diskId)
{
    std::vector<const TestDisk *>  sides;



    for (const TestDisk & disk : catalog.disks)
    {
        if (disk.id == diskId || (!disk.otherSideId.empty() && disk.otherSideId == diskId))
        {
            sides.push_back (&disk);
        }
    }

    std::stable_sort (sides.begin(), sides.end(), [] (const TestDisk * a, const TestDisk * b) { return a->side < b->side; });

    return sides;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::GetSideText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::GetSideText (DiskSide side)
{
    return (side == DiskSide::A) ? L"Side A" : L"Side B";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::GetSideText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::GetSideText (const DiagnosticCatalogData & catalog, const TestDisk & disk)
{
    return HasTwoLabels (catalog, disk.id) ? std::format (L"{} (side {})", TextEncoding::Utf8ToWide (disk.label), (disk.side == DiskSide::A) ? L'A' : L'B')
                                           : GetSideText (disk.side);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::GetDiskText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::GetDiskText (const DiagnosticCatalogData & catalog, const std::string & diskId)
{
    std::vector<const TestDisk *>  sides = ListSides (catalog, diskId);
    std::wstring                   text;



    if (!sides.empty())
    {
        text = TextEncoding::Utf8ToWide (sides.front()->label);
    }

    if (HasTwoLabels (catalog, diskId))
    {
        text += L" / " + TextEncoding::Utf8ToWide (sides.back()->label);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::HasTwoLabels
//
////////////////////////////////////////////////////////////////////////////////

bool DiskTreeNodes::HasTwoLabels (const DiagnosticCatalogData & catalog, const std::string & diskId)
{
    std::vector<const TestDisk *>  sides = ListSides (catalog, diskId);



    return !sides.empty() && sides.front()->label != sides.back()->label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::FindDrive
//
////////////////////////////////////////////////////////////////////////////////

const Drive * DiskTreeNodes::FindDrive (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    auto  found = std::find_if (catalog.drives.begin(), catalog.drives.end(), [&driveId] (const Drive & drive) { return drive.id == driveId; });



    return (found != catalog.drives.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::ListAncestors
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DiskTreeNodes::ListAncestors (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection)
{
    std::vector<std::wstring>      ancestors;
    std::vector<const TestDisk *>  sides = ListSides (catalog, selection.diskId);
    const Drive                  * drive = FindDrive (catalog, selection.driveId);
    int                            depth = 0;



    switch (selection.kind)
    {
        case DriveTestNodeKind::Disk:          depth = 1; break;
        case DriveTestNodeKind::DiskSide:      depth = 2; break;
        case DriveTestNodeKind::DiskComputer:  depth = 3; break;
        case DriveTestNodeKind::DiskDrive:     depth = 4; break;
        case DriveTestNodeKind::Run:           depth = 5; break;
        case DriveTestNodeKind::Running:       depth = 5; break;
        default:                               break;
    }

    ancestors.push_back (kGroupId);
    ancestors.push_back (MakeDiskId     (sides.empty() ? selection.diskId : sides.front()->id));
    ancestors.push_back (MakeSideId     (selection.diskId));
    ancestors.push_back (MakeComputerId (selection.diskId, drive != nullptr ? drive->computerId : std::string()));
    ancestors.push_back (MakeDriveId    (selection.diskId, selection.driveId));
    ancestors.resize    ((size_t) depth);

    return ancestors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::ListDrives
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> DiskTreeNodes::ListDrives (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection)
{
    std::set<std::string>  drives;



    for (const Drive & drive : catalog.drives)
    {
        bool  isListed = selection.kind == DriveTestNodeKind::Disk || selection.kind == DriveTestNodeKind::DiskSide
                         || (selection.kind == DriveTestNodeKind::DiskComputer && drive.computerId == selection.computerId)
                         || drive.id == selection.driveId;

        if (isListed)
        {
            drives.insert (drive.id);
        }
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeId (DriveTestNodeKind kind, const std::vector<std::string> & parts)
{
    std::wstring  id;



    for (const Prefix & prefix : kPrefixes)
    {
        id = (prefix.kind == kind) ? prefix.text : id;
    }

    for (size_t index = 0; index < parts.size(); index++)
    {
        id += (index == 0) ? L"" : L"/";
        id += TextEncoding::Utf8ToWide (parts[index]);
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeDiskId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeDiskId (const std::string & diskId)
{
    return MakeId (DriveTestNodeKind::Disk, { diskId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeSideId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeSideId (const std::string & diskId)
{
    return MakeId (DriveTestNodeKind::DiskSide, { diskId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeComputerId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeComputerId (const std::string & diskId, const std::string & computerId)
{
    return MakeId (DriveTestNodeKind::DiskComputer, { diskId, computerId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeDriveId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeDriveId (const std::string & diskId, const std::string & driveId)
{
    return MakeId (DriveTestNodeKind::DiskDrive, { diskId, driveId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeRunId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeRunId (const std::string & diskId, const std::string & driveId, const std::string & runId)
{
    return MakeId (DriveTestNodeKind::Run, { diskId, driveId, runId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::MakeRunningId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskTreeNodes::MakeRunningId (const std::string & diskId, const std::string & driveId)
{
    return MakeId (DriveTestNodeKind::Running, { diskId, driveId });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes::TryParse
//
//  Only a computer's part can be empty, for Not attached. outSelection is set only
//  when the id is parsed.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskTreeNodes::TryParse (const std::wstring & nodeId, DriveTestSelection & outSelection)
{
    DriveTestSelection        selection;
    std::vector<std::string>  parts;
    size_t                    count     = 0;
    bool                      isParsed  = nodeId == kGroupId;



    selection.kind = isParsed ? DriveTestNodeKind::Disks : DriveTestNodeKind::None;

    for (const Prefix & prefix : kPrefixes)
    {
        if (nodeId.starts_with (prefix.text))
        {
            std::string  rest = TextEncoding::WideToUtf8 (nodeId.substr (wcslen (prefix.text)));
            size_t       from = 0;

            selection.kind = prefix.kind;
            count          = prefix.parts;

            for (size_t at = rest.find ('/'); at != std::string::npos; at = rest.find ('/', from))
            {
                parts.push_back (rest.substr (from, at - from));
                from = at + 1;
            }

            parts.push_back (rest.substr (from));
        }
    }

    if (count > 0 && parts.size() == count && !parts.front().empty())
    {
        selection.diskId     = parts.front();
        selection.computerId = (selection.kind == DriveTestNodeKind::DiskComputer) ? parts[1] : "";
        selection.driveId    = (count > 1 && selection.kind != DriveTestNodeKind::DiskComputer) ? parts[1] : "";
        selection.runId      = (count > 2) ? parts[2] : "";

        isParsed = selection.kind == DriveTestNodeKind::DiskComputer || std::none_of (parts.begin(), parts.end(), [] (const std::string & part) { return part.empty(); });
    }

    if (isParsed)
    {
        outSelection = std::move (selection);
    }

    return isParsed;
}
