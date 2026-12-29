#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::FindComputer
//
////////////////////////////////////////////////////////////////////////////////

const Computer * DriveTestTreeActions::FindComputer (const DiagnosticCatalogData & catalog, const std::string & id)
{
    const Computer  * found = nullptr;



    for (const Computer & computer : catalog.computers)
    {
        if (computer.id == id && found == nullptr)
        {
            found = &computer;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::FindDrive
//
////////////////////////////////////////////////////////////////////////////////

const Drive * DriveTestTreeActions::FindDrive (const DiagnosticCatalogData & catalog, const std::string & id)
{
    const Drive  * found = nullptr;



    for (const Drive & drive : catalog.drives)
    {
        if (drive.id == id && found == nullptr)
        {
            found = &drive;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::FindDisk
//
////////////////////////////////////////////////////////////////////////////////

const TestDisk * DriveTestTreeActions::FindDisk (const DiagnosticCatalogData & catalog, const std::string & id)
{
    auto  found = std::find_if (catalog.disks.begin(), catalog.disks.end(), [&id] (const TestDisk & disk) { return disk.id == id; });



    return (found != catalog.disks.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::FindDriveAt
//
//  The drive attached to the computer at the position, or null.
//
////////////////////////////////////////////////////////////////////////////////

const Drive * DriveTestTreeActions::FindDriveAt (const DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position)
{
    const Drive  * found = nullptr;



    for (const Drive & drive : catalog.drives)
    {
        bool  isThere = !drive.computerId.empty() && drive.computerId == computerId && DriveAssignment::IsSamePlace (drive.position, position);



        if (isThere && found == nullptr)
        {
            found = &drive;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::AddEntry
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeActions::AddEntry (
    std::vector<DriveTestMenuEntry> & entries,
    DriveTestTreeAction               action,
    const wchar_t                   * label,
    const wchar_t                   * accelerator,
    bool                              isEnabled)
{
    DriveTestMenuEntry  entry;



    entry.action      = action;
    entry.label       = label;
    entry.accelerator = accelerator;
    entry.isEnabled   = isEnabled;

    entries.push_back (std::move (entry));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetMenu
//
//  A computer has Rename and Delete. A drive has Rename, Move to... unless it
//  is built in, Replace with... when it is also attached, Export report...,
//  and Delete. A run has Choose disk..., Move to..., Export report..., and
//  Delete, and under its drive a row that moves it and the later runs when
//  there are any. A disk has Rename, Swap sides, and Delete, and its sides have
//  the first two. The Disks group has the order of its disks.
//  Delete is disabled for a node CanDelete returns false for, and Move to...
//  when the drive or run has nowhere to go. The Not
//  attached group and a node that is not in the catalog have no menu.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveTestMenuEntry> DriveTestTreeActions::GetMenu (
    const DiagnosticCatalogData & catalog,
    const DriveTestSelection    & selection,
    const ComputerLinks         & links,
    bool                          isTesting,
    bool                          hasLaterRuns)
{
    std::vector<DriveTestMenuEntry>  entries;
    const Drive                    * drive      = FindDrive (catalog, selection.driveId);
    bool                             canDelete  = CanDelete (catalog, selection, links, isTesting);
    bool                             canMoveRun = !GetRunMoveTargets (catalog, selection.driveId).empty();



    switch (selection.kind)
    {
        case DriveTestNodeKind::Computer:
            if (FindComputer (catalog, selection.computerId) != nullptr)
            {
                AddEntry (entries, DriveTestTreeAction::Rename, L"&Rename", L"F2", true);
                AddEntry (entries, DriveTestTreeAction::Delete, L"&Delete", L"Del", canDelete);
            }

            break;

        case DriveTestNodeKind::Drive:
            if (drive != nullptr)
            {
                AddEntry (entries, DriveTestTreeAction::Rename, L"&Rename", L"F2", true);

                if (!drive->isBuiltIn)
                {
                    AddEntry (entries, DriveTestTreeAction::MoveTo, L"&Move to...", L"", !GetDriveMoveTargets (catalog, drive->id).empty());
                }

                if (!GetReplacements (catalog, drive->id).empty())
                {
                    AddEntry (entries, DriveTestTreeAction::ReplaceWith, L"Re&place with...", L"", true);
                }

                AddEntry (entries, DriveTestTreeAction::ExportReport, L"E&xport report...", L"Ctrl+Shift+E", true);
                AddEntry (entries, DriveTestTreeAction::Delete, L"&Delete", L"Del", canDelete);
            }

            break;

        case DriveTestNodeKind::Run:
            if (drive != nullptr)
            {
                AddEntry (entries, DriveTestTreeAction::ChooseDisk, L"&Choose disk...", L"", true);
                AddEntry (entries, DriveTestTreeAction::MoveTo, L"&Move to...", L"", canMoveRun);

                if (hasLaterRuns && selection.diskId.empty())
                {
                    AddEntry (entries, DriveTestTreeAction::MoveLaterTo, L"Move this and &later runs to...", L"", canMoveRun);
                }

                AddEntry (entries, DriveTestTreeAction::ExportReport, L"E&xport report...", L"Ctrl+Shift+E", true);
                AddEntry (entries, DriveTestTreeAction::Delete, L"&Delete", L"Del", canDelete);
            }

            break;

        case DriveTestNodeKind::Disk:
            if (FindDisk (catalog, selection.diskId) != nullptr)
            {
                AddEntry (entries, DriveTestTreeAction::Rename, L"&Rename", L"F2", CanRename (catalog, selection));
                AddEntry (entries, DriveTestTreeAction::SwapSides, GetSwapText (catalog, selection.diskId), L"", true);
                AddEntry (entries, DriveTestTreeAction::Delete, L"&Delete", L"Del", canDelete);
            }

            break;

        case DriveTestNodeKind::DiskSide:
            if (FindDisk (catalog, selection.diskId) != nullptr)
            {
                AddEntry (entries, DriveTestTreeAction::Rename, L"&Rename", L"F2", true);
                AddEntry (entries, DriveTestTreeAction::SwapSides, GetSwapText (catalog, selection.diskId), L"", true);
            }

            break;

        case DriveTestNodeKind::Disks:
            AddEntry (entries, DriveTestTreeAction::SortByLatest, L"Sort by &latest test", L"", true);
            AddEntry (entries, DriveTestTreeAction::SortByName,   L"Sort by &name",        L"", true);

            entries[0].isChosen = catalog.diskOrder == DiskOrder::LatestTest;
            entries[1].isChosen = catalog.diskOrder == DiskOrder::Name;
            break;

        default:
            break;
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::CanRename
//
//  A computer, a side of a disk, or a drive in the catalog, built in or not. A
//  whole disk is renamed when its sides have one label; two labels are changed
//  on the sides' rows.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::CanRename (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection)
{
    bool  canRename = false;



    if (selection.kind == DriveTestNodeKind::Computer)
    {
        canRename = FindComputer (catalog, selection.computerId) != nullptr;
    }
    else if (selection.kind == DriveTestNodeKind::Drive)
    {
        canRename = FindDrive (catalog, selection.driveId) != nullptr;
    }
    else if (selection.kind == DriveTestNodeKind::Disk)
    {
        canRename = FindDisk (catalog, selection.diskId) != nullptr && !DiskTreeNodes::HasTwoLabels (catalog, selection.diskId);
    }
    else if (selection.kind == DriveTestNodeKind::DiskSide)
    {
        canRename = FindDisk (catalog, selection.diskId) != nullptr;
    }

    return canRename;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::CanDelete
//
//  A run, a disk, a computer that is not connected, and a drive with no test
//  running on it. A built-in drive that is detected can't be deleted, because
//  its computer always has it.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::CanDelete (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection, const ComputerLinks & links, bool isTesting)
{
    const Drive  * drive     = nullptr;
    bool           canDelete = false;



    switch (selection.kind)
    {
        case DriveTestNodeKind::Computer:
            canDelete = FindComputer (catalog, selection.computerId) != nullptr && !links.contains (selection.computerId);
            break;

        case DriveTestNodeKind::Drive:
            drive     = FindDrive (catalog, selection.driveId);
            canDelete = drive != nullptr && !isTesting && (!drive->isBuiltIn || !drive->isDetected);
            break;

        case DriveTestNodeKind::Run:
            canDelete = FindDrive (catalog, selection.driveId) != nullptr;
            break;

        case DriveTestNodeKind::Disk:
            canDelete = FindDisk (catalog, selection.diskId) != nullptr;
            break;

        default:
            break;
    }

    return canDelete;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::TryNormalizeLabel
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::TryNormalizeLabel (const std::wstring & text, std::string & outLabel)
{
    constexpr const wchar_t  * kBlanks  = L" \t";
    size_t                     first    = text.find_first_not_of (kBlanks);
    size_t                     last     = text.find_last_not_of (kBlanks);
    bool                       isValid  = first != std::wstring::npos;
    std::wstring               trimmed;



    if (isValid)
    {
        trimmed = text.substr (first, last - first + 1);
        isValid = trimmed.size() <= kMaxLabelLength;
    }

    if (isValid)
    {
        outLabel = TextEncoding::WideToUtf8 (trimmed);
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::GetLabel (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection)
{
    const Computer  * computer = nullptr;
    const Drive     * drive    = nullptr;
    const TestDisk  * disk     = nullptr;
    std::wstring      label;



    if (selection.kind == DriveTestNodeKind::Computer)
    {
        computer = FindComputer (catalog, selection.computerId);
        label    = (computer != nullptr) ? TextEncoding::Utf8ToWide (computer->label) : std::wstring();
    }
    else if (selection.kind == DriveTestNodeKind::Drive)
    {
        drive = FindDrive (catalog, selection.driveId);
        label = (drive != nullptr) ? TextEncoding::Utf8ToWide (drive->label) : std::wstring();
    }
    else if (selection.kind == DriveTestNodeKind::Disk || selection.kind == DriveTestNodeKind::DiskSide)
    {
        disk  = FindDisk (catalog, selection.diskId);
        label = (disk != nullptr) ? TextEncoding::Utf8ToWide (disk->label) : std::wstring();
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::DoesFit
//
//  Whether the drive is one of the drives that fit the position of the
//  computer.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::DoesFit (const DiagnosticCatalogData & catalog, const Drive & drive, const Computer & computer, const DrivePosition & position)
{
    std::vector<DriveChoice>  choices = DriveAssignment::GetDrivesForPosition (catalog, computer.id, position);
    bool                      fits    = false;



    for (const DriveChoice & choice : choices)
    {
        fits = fits || choice.driveId == drive.id;
    }

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::TryChoosePosition
//
//  The position of the computer the drive moves to. The candidates are the
//  external position and the positions of the computer's drives, which are
//  the positions it is known to have. A candidate where no drive is
//  attached and the drive fits is chosen first. Failing that, one where a
//  drive of the same kind is attached is, and that drive is not attached
//  afterward. False when no candidate fits or the drive is on the computer
//  already.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::TryChoosePosition (
    const DiagnosticCatalogData & catalog,
    const Drive                 & drive,
    const Computer              & computer,
    DrivePosition               & outPosition,
    std::wstring                & outText)
{
    std::vector<DrivePosition>  candidates;
    DrivePosition               external;
    const Drive               * occupant = nullptr;
    bool                        isFree   = false;
    bool                        isMatch  = false;
    bool                        isChosen = false;
    bool                        isOther  = drive.computerId != computer.id && DriveAssignment::IsSameKindOfComputer (drive, computer);
    constexpr int               kPasses  = 2;



    if (!isOther)
    {
        return false;
    }

    external.kind       = DrivePositionKind::External;
    external.controller = DriveController::Iwm;

    candidates.push_back (external);

    for (const Drive & each : catalog.drives)
    {
        if (each.computerId == computer.id)
        {
            candidates.push_back (each.position);
        }
    }

    for (int pass = 0; pass < kPasses && !isChosen; pass++)
    {
        for (const DrivePosition & candidate : candidates)
        {
            occupant = FindDriveAt (catalog, computer.id, candidate);
            isFree   = occupant == nullptr;
            isMatch  = occupant != nullptr && occupant->kind == drive.kind;

            if (isChosen || candidate.kind == DrivePositionKind::BuiltIn || !(pass == 0 ? isFree : isMatch))
            {
                continue;
            }

            if (DoesFit (catalog, drive, computer, candidate))
            {
                outPosition = candidate;
                outText     = TextEncoding::Utf8ToWide (computer.label) + L" (" + TextEncoding::Utf8ToWide (DriveAssignment::GetPositionLabel (candidate));

                if (!isFree)
                {
                    outText += L", replaces " + Quote (occupant->label);
                }

                outText  += L")";
                isChosen  = true;
            }
        }
    }

    return isChosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetDriveMoveTargets
//
//  Each other computer the drive can move to, in catalog order, then Not
//  attached when the drive is attached. A built-in drive has no targets.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveMoveTarget> DriveTestTreeActions::GetDriveMoveTargets (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    std::vector<DriveMoveTarget>  targets;
    const Drive                 * drive  = FindDrive (catalog, driveId);
    DriveMoveTarget               target;



    if (drive == nullptr || drive->isBuiltIn)
    {
        return targets;
    }

    for (const Computer & computer : catalog.computers)
    {
        target = DriveMoveTarget();

        if (TryChoosePosition (catalog, *drive, computer, target.position, target.text))
        {
            target.computerId = computer.id;
            targets.push_back (target);
        }
    }

    if (!drive->computerId.empty())
    {
        target               = DriveMoveTarget();
        target.isNotAttached = true;
        target.text          = kNotAttachedText;

        targets.push_back (target);
    }

    return targets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::TryGetDropTarget
//
//  A computer other than the drive's, at the position TryChoosePosition
//  returns, or Not attached for a drive that is attached. A drive or run
//  node is taken as the computer its drive is attached to, or Not attached.
//  A built-in drive has no target, and a row under the Disks group isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::TryGetDropTarget (
    const DiagnosticCatalogData & catalog,
    const std::string           & driveId,
    const DriveTestSelection    & node,
    DriveMoveTarget             & outTarget,
    std::wstring                & outNodeId)
{
    const Drive         * drive    = FindDrive (catalog, driveId);
    const Drive         * under    = nullptr;
    const Computer      * computer = nullptr;
    DriveTestSelection    place    = node;
    DriveMoveTarget       target;
    bool                  isFound  = false;
    bool                  canMove  = drive != nullptr && !drive->isBuiltIn && node.diskId.empty();



    if (!node.driveId.empty())
    {
        under = FindDrive (catalog, node.driveId);

        place            = DriveTestSelection();
        place.kind       = (under != nullptr && !under->computerId.empty()) ? DriveTestNodeKind::Computer : DriveTestNodeKind::NotAttached;
        place.computerId = (under != nullptr) ? under->computerId : std::string();
        canMove          = canMove && under != nullptr;
    }

    if (canMove && place.kind == DriveTestNodeKind::Computer)
    {
        computer = FindComputer (catalog, place.computerId);
        isFound  = computer != nullptr && TryChoosePosition (catalog, *drive, *computer, target.position, target.text);

        target.computerId = place.computerId;
    }
    else if (canMove && place.kind == DriveTestNodeKind::NotAttached)
    {
        isFound              = !drive->computerId.empty();
        target.isNotAttached = true;
        target.text          = kNotAttachedText;
    }

    if (isFound)
    {
        outTarget = std::move (target);
        outNodeId = place.kind == DriveTestNodeKind::Computer ? DriveTestTreeModel::MakeComputerNodeId (place.computerId) : std::wstring (DriveTestTreeModel::kNotAttachedId);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::Rename
//
//  E_INVALIDARG for a label that is empty or too long.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::Rename (
    DiagnosticStore          & store,
    const DriveTestSelection & selection,
    const std::wstring       & label,
    std::wstring             & outSelectId)
{
    HRESULT      hr        = S_OK;
    std::string  normalized;
    bool         isValid   = TryNormalizeLabel (label, normalized);
    bool         canRename = CanRename (store.GetCatalog(), selection);



    CBREx (isValid,   E_INVALIDARG);
    CBREx (canRename, kNotFound);

    if (selection.kind == DriveTestNodeKind::Computer)
    {
        hr = store.RenameComputer (selection.computerId, normalized);
        CHR (hr);

        outSelectId = DriveTestTreeModel::MakeComputerNodeId (selection.computerId);
    }
    else if (selection.kind == DriveTestNodeKind::Disk)
    {
        for (const TestDisk * side : DiskTreeNodes::ListSides (store.GetCatalog(), selection.diskId))
        {
            hr = store.RenameDisk (side->id, normalized);
            CHR (hr);
        }

        outSelectId = DiskTreeNodes::MakeDiskId (selection.diskId);
    }
    else if (selection.kind == DriveTestNodeKind::DiskSide)
    {
        hr = store.RenameDisk (selection.diskId, normalized);
        CHR (hr);

        outSelectId = DiskTreeNodes::MakeSideId (selection.diskId);
    }
    else
    {
        hr = store.RenameDrive (selection.driveId, normalized);
        CHR (hr);

        outSelectId = DriveTestTreeModel::MakeDriveNodeId (selection.driveId);
    }

    hr = store.Save();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::MoveDrive
//
//  The target must be one GetDriveMoveTargets returns for the drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::MoveDrive (
    DiagnosticStore       & store,
    const std::string     & driveId,
    const DriveMoveTarget & target,
    std::wstring          & outSelectId)
{
    HRESULT                       hr       = S_OK;
    std::vector<DriveMoveTarget>  targets  = GetDriveMoveTargets (store.GetCatalog(), driveId);
    bool                          isListed = false;



    for (const DriveMoveTarget & each : targets)
    {
        bool  isSame = each.isNotAttached == target.isNotAttached
                       && each.computerId == target.computerId
                       && (each.isNotAttached || DriveAssignment::IsSamePlace (each.position, target.position));



        isListed = isListed || isSame;
    }

    CBREx (isListed, kCannotMove);

    if (target.isNotAttached)
    {
        hr = DriveAssignment::MoveToNotAttached (store, driveId);
    }
    else
    {
        hr = DriveAssignment::MoveDrive (store, driveId, target.computerId, target.position);
    }

    CHR (hr);

    hr = store.Save();
    CHR (hr);

    outSelectId = DriveTestTreeModel::MakeDriveNodeId (driveId);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetNodeIdAfterLeaving
//
//  The computer's node, or for no computer the Not attached node while a
//  drive is not attached, or no node.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::GetNodeIdAfterLeaving (const DiagnosticCatalogData & catalog, const std::string & computerId)
{
    std::wstring  nodeId;
    bool          hasDetached = false;



    if (!computerId.empty())
    {
        return DriveTestTreeModel::MakeComputerNodeId (computerId);
    }

    for (const Drive & drive : catalog.drives)
    {
        hasDetached = hasDetached || drive.computerId.empty();
    }

    if (hasDetached)
    {
        nodeId = DriveTestTreeModel::kNotAttachedId;
    }

    return nodeId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetReplacements
//
//  The entries of the position's drop-down on the computer's page, without the
//  drive that is there.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ComputerDriveOption> DriveTestTreeActions::GetReplacements (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    std::vector<ComputerDriveOption>  options;
    const Drive                     * drive = FindDrive (catalog, driveId);



    if (drive != nullptr && !drive->isBuiltIn && !drive->computerId.empty())
    {
        options = ComputerPageModel::GetDriveOptions (catalog, drive->computerId, drive->position);

        std::erase_if (options, [&driveId] (const ComputerDriveOption & each) { return each.driveId == driveId; });
    }

    return options;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::Replace
//
//  The option must be one GetReplacements returns for the drive. The drive that
//  takes its place is selected.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::Replace (
    DiagnosticStore           & store,
    const std::string         & driveId,
    const ComputerDriveOption & option,
    std::wstring              & outSelectId)
{
    HRESULT                           hr       = S_OK;
    std::vector<ComputerDriveOption>  options  = GetReplacements (store.GetCatalog(), driveId);
    const Drive                     * drive    = FindDrive (store.GetCatalog(), driveId);
    bool                              isListed = std::any_of (options.begin(), options.end(), [&option] (const ComputerDriveOption & each)
    {
        return each.isNewDrive == option.isNewDrive && each.driveId == option.driveId;
    });
    std::string                       computerId;
    DrivePosition                     position;
    ComputerPickResult                result;



    CBREx (isListed, kCannotMove);

    computerId = drive->computerId;
    position   = drive->position;

    hr = ComputerPageModel::PickDrive (store, computerId, position, option, result);
    CHR (hr);

    hr = store.Save();
    CHR (hr);

    outSelectId = DriveTestTreeModel::MakeDriveNodeId (result.selectDriveId);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::CanTakeRunsOf
//
//  A run was taken at a position, so one from a built-in drive is moved only to
//  another built-in drive. A 3.5-inch drive has no tests.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::CanTakeRunsOf (const Drive & drive, const Drive & from)
{
    bool  isOther     = drive.id != from.id;
    bool  isSamePlace = drive.isBuiltIn == from.isBuiltIn;
    bool  isSameKind  = DrivePageModel::IsTestable (drive.kind) && DrivePageModel::IsTestable (from.kind);
    bool  isMixed     = drive.isEmulated.has_value() && from.isEmulated.has_value() && *drive.isEmulated != *from.isEmulated;



    return isOther && isSamePlace && isSameKind && !isMixed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetRunMoveTargets
//
//  In catalog order, with the place of each drive in its text.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ComputerDriveOption> DriveTestTreeActions::GetRunMoveTargets (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    std::vector<ComputerDriveOption>  targets;
    const Drive                     * from = FindDrive (catalog, driveId);



    if (from == nullptr)
    {
        return targets;
    }

    for (const Drive & drive : catalog.drives)
    {
        if (CanTakeRunsOf (drive, *from))
        {
            DriveChoice  choice { drive.id, drive.label, drive.computerId, drive.position };



            targets.push_back (ComputerDriveOption { drive.id, ComputerPageModel::GetDriveOptionText (catalog, choice), false });
        }
    }

    return targets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetRunAndLater
//
//  The drive's runs are newest first.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DriveTestTreeActions::GetRunAndLater (const DriveRunsByDrive & runs, const std::string & driveId, const std::string & runId)
{
    std::vector<std::string>  ids;
    auto                      found   = runs.find (driveId);
    bool                      isFound = false;



    if (found == runs.end())
    {
        return ids;
    }

    for (const DiagnosticRun & run : found->second)
    {
        if (!isFound)
        {
            ids.push_back (run.id);
            isFound = run.id == runId;
        }
    }

    if (!isFound)
    {
        ids.clear();
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::TryGetRunDropTarget
//
//  A row under the Disks group isn't a target.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::TryGetRunDropTarget (
    const DiagnosticCatalogData & catalog,
    const std::string           & driveId,
    const DriveTestSelection    & node,
    std::string                 & outDriveId)
{
    const Drive  * from    = FindDrive (catalog, driveId);
    const Drive  * under   = FindDrive (catalog, node.driveId);
    bool           isDrive = node.diskId.empty() && !node.driveId.empty();
    bool           isFound = isDrive && from != nullptr && under != nullptr && CanTakeRunsOf (*under, *from);



    if (isFound)
    {
        outDriveId = under->id;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::MoveRuns
//
//  The drive must be one GetRunMoveTargets returns. It is selected afterward. A
//  run that can't be moved ends the move, and the ones before it have moved.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::MoveRuns (
    DiagnosticStore                & store,
    const std::string              & driveId,
    const std::vector<std::string> & runIds,
    const std::string              & toDriveId,
    std::wstring                   & outSelectId)
{
    HRESULT                           hr       = S_OK;
    std::vector<ComputerDriveOption>  targets  = GetRunMoveTargets (store.GetCatalog(), driveId);
    bool                              isListed = std::any_of (targets.begin(), targets.end(), [&toDriveId] (const ComputerDriveOption & each) { return each.driveId == toDriveId; });



    CBREx (isListed, kCannotMove);

    for (const std::string & runId : runIds)
    {
        hr = store.MoveRun (driveId, runId, toDriveId);
        CHR (hr);
    }

    outSelectId = DriveTestTreeModel::MakeDriveNodeId (toDriveId);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::Delete
//
//  A run's file is deleted. A drive is deleted with its runs, and a disk
//  without them. A computer is
//  deleted with its built-in drives and their runs, and its other drives are
//  not attached afterward. ERROR_BUSY for a computer that is connected, a
//  built-in drive that is detected, and a node that is not in the catalog. The
//  caller doesn't delete a drive while a test runs on it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::Delete (
    DiagnosticStore          & store,
    const DriveTestSelection & selection,
    const ComputerLinks      & links,
    std::wstring             & outSelectId)
{
    HRESULT       hr        = S_OK;
    const Drive * drive     = FindDrive (store.GetCatalog(), selection.driveId);
    std::string   computerId;
    bool          canDelete = CanDelete (store.GetCatalog(), selection, links);



    CBREx (canDelete, kCannotDelete);

    if (selection.kind == DriveTestNodeKind::Run)
    {
        hr = store.DeleteRun (selection.driveId, selection.runId);
        CHR (hr);

        outSelectId = selection.diskId.empty() ? DriveTestTreeModel::MakeDriveNodeId (selection.driveId) : DiskTreeNodes::MakeSideId (selection.diskId);
    }
    else if (selection.kind == DriveTestNodeKind::Disk)
    {
        hr = store.DeleteDisk (selection.diskId);
        CHR (hr);

        hr = store.Save();
        CHR (hr);

        outSelectId = store.GetCatalog().disks.empty() ? std::wstring() : DiskTreeNodes::kGroupId;
    }
    else if (selection.kind == DriveTestNodeKind::Drive)
    {
        computerId = drive->computerId;

        hr = store.DeleteDrive (selection.driveId);
        CHR (hr);

        hr = store.Save();
        CHR (hr);

        outSelectId = GetNodeIdAfterLeaving (store.GetCatalog(), computerId);
    }
    else
    {
        hr = store.DeleteComputer (selection.computerId);
        CHR (hr);

        hr = store.Save();
        CHR (hr);

        outSelectId = GetNodeIdAfterLeaving (store.GetCatalog(), std::string());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::DeleteRuns
//
//
//  The first run's drive is selected afterward, or its disk's side when it was
//  selected under the disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::DeleteRuns (DiagnosticStore & store, const std::vector<DriveTestSelection> & selected, std::wstring & outSelectId)
{
    HRESULT                hr      = S_OK;
    std::set<std::string>  deleted;
    bool                   hasRuns = !selected.empty();



    CBREx (hasRuns, kNotFound);

    for (const DriveTestSelection & each : selected)
    {
        if (deleted.insert (each.runId).second)
        {
            hr = store.DeleteRun (each.driveId, each.runId);
            CHR (hr);
        }
    }

    outSelectId = selected.front().diskId.empty() ? DriveTestTreeModel::MakeDriveNodeId (selected.front().driveId) : DiskTreeNodes::MakeSideId (selected.front().diskId);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetDeleteRunsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::GetDeleteRunsText (size_t count)
{
    return std::format (L"Delete these {} runs? This can't be undone.", count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetSwapText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DriveTestTreeActions::GetSwapText (const DiagnosticCatalogData & catalog, const std::string & diskId)
{
    const TestDisk  * disk = FindDisk (catalog, diskId);



    return (disk == nullptr || !disk->otherSideId.empty()) ? L"&Swap sides"
         : (disk->side == DiskSide::A)                     ? L"Change to &side B"
                                                           : L"Change to &side A";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::SwapSides
//
//
//  A disk's row has the ID of its side A, so the row's ID changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::SwapSides (DiagnosticStore & store, const DriveTestSelection & selection, std::wstring & outSelectId)
{
    HRESULT                        hr = S_OK;
    std::vector<const TestDisk *>  sides;



    hr = store.SwapSides (selection.diskId);
    CHR (hr);

    hr = store.Save();
    CHR (hr);

    sides       = DiskTreeNodes::ListSides (store.GetCatalog(), selection.diskId);
    outSelectId = (selection.kind == DriveTestNodeKind::Disk && !sides.empty()) ? DiskTreeNodes::MakeDiskId (sides.front()->id) : DiskTreeNodes::MakeSideId (selection.diskId);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::SetDiskOrder
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::SetDiskOrder (DiagnosticStore & store, DiskOrder order)
{
    store.SetDiskOrder (order);

    return store.Save();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::Quote
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::Quote (const std::string & label)
{
    return L"\"" + TextEncoding::Utf8ToWide (label) + L"\"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::CountDrives
//
//  The drives attached to the computer that are built in, or that are not.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveTestTreeActions::CountDrives (const DiagnosticCatalogData & catalog, const std::string & computerId, bool isBuiltIn)
{
    size_t  count = 0;



    for (const Drive & drive : catalog.drives)
    {
        if (drive.computerId == computerId && drive.isBuiltIn == isBuiltIn)
        {
            count++;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::CountRuns
//
//  The runs of both of a disk's sides.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveTestTreeActions::CountRuns (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::string & diskId)
{
    size_t  count = 0;



    for (const TestDisk * side : DiskTreeNodes::ListSides (catalog, diskId))
    {
        for (const auto & [driveId, driveRuns] : runs)
        {
            count += (size_t) std::count_if (driveRuns.begin(), driveRuns.end(), [side] (const DiagnosticRun & run) { return run.diskId == side->id; });
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::QuoteOnOneLine
//
//  A quoted label that a message box doesn't wrap in the middle. A line can
//  break at a space, and between the two brackets of "Disk ][".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::QuoteOnOneLine (const std::string & label)
{
    std::wstring  joined;



    for (wchar_t ch : Quote (label))
    {
        if (ch == L'[' && joined.ends_with (L']'))
        {
            joined += s_kchWordJoiner;
        }

        joined += (ch == L' ') ? s_kchNoBreakSpace : ch;
    }

    return joined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::GetDeleteText
//
//  The question for a run, a drive, a disk, or a computer, and what is deleted with
//  it. Empty for any other node.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::GetDeleteText (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const DriveTestSelection & selection)
{
    const Drive     * drive    = FindDrive (catalog, selection.driveId);
    const Computer  * computer = FindComputer (catalog, selection.computerId);
    const TestDisk  * disk     = FindDisk (catalog, selection.diskId);
    auto              found    = runs.find (selection.driveId);
    size_t            runCount = (found != runs.end()) ? found->second.size() : 0;
    size_t            builtIn  = 0;
    size_t            external = 0;
    std::wstring      text;



    if (selection.kind == DriveTestNodeKind::Run && drive != nullptr)
    {
        text = L"Delete this run from " + QuoteOnOneLine (drive->label) + L"?";

        for (size_t index = 0; index < runCount; index++)
        {
            const DiagnosticRun  & run = found->second[index];



            if (run.id == selection.runId)
            {
                text = L"Delete the run from " + DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (run.timestamp)) + L" on " + QuoteOnOneLine (drive->label) + L"?";
            }
        }
    }
    else if (selection.kind == DriveTestNodeKind::Drive && drive != nullptr)
    {
        text = L"Delete the drive " + QuoteOnOneLine (drive->label);

        if (runCount == 1)
        {
            text += L" and its saved run";
        }
        else if (runCount > 1)
        {
            text += L" and its " + std::to_wstring (runCount) + L" saved runs";
        }

        text += L"?";
    }
    else if (selection.kind == DriveTestNodeKind::Disk && disk != nullptr)
    {
        runCount = CountRuns (catalog, runs, disk->id);
        text     = L"Delete the disk " + QuoteOnOneLine (TextEncoding::WideToUtf8 (DiskTreeNodes::GetDiskText (catalog, disk->id))) + L"?";

        if (runCount > 0)
        {
            text += (runCount == 1) ? L" Its saved run stays under its drive." : L" Its " + std::to_wstring (runCount) + L" saved runs stay under their drives.";
        }
    }
    else if (selection.kind == DriveTestNodeKind::Computer && computer != nullptr)
    {
        builtIn  = CountDrives (catalog, computer->id, true);
        external = CountDrives (catalog, computer->id, false);
        text     = L"Delete the computer " + QuoteOnOneLine (computer->label) + L"?";

        if (builtIn > 0)
        {
            text += (builtIn == 1) ? L" Its built-in drive and the runs saved for it are deleted." : L" Its built-in drives and the runs saved for them are deleted.";
        }

        if (external > 0)
        {
            text += (external == 1) ? L" Its external drive is moved to Not attached." : L" Its external drives are moved to Not attached.";
        }
    }

    if (!text.empty())
    {
        text += L" This can't be undone.";
    }

    return text;
}
