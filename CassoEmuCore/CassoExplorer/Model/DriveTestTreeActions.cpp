#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "Core/TextEncoding.h"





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
//  is built in, Export report..., and Delete. A run has Move to another
//  drive... and Delete.
//  Delete is disabled for a computer that is connected and a drive that is
//  detected, Move to... when the drive has nowhere to go, and Move to
//  another drive... when the run has no other drive. The Not attached group
//  and a node that is not in the catalog have no menu.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveTestMenuEntry> DriveTestTreeActions::GetMenu (
    const DiagnosticCatalogData & catalog,
    const DriveTestSelection    & selection,
    const ComputerLinks         & links)
{
    std::vector<DriveTestMenuEntry>  entries;
    const Drive                    * drive     = FindDrive (catalog, selection.driveId);
    bool                             canDelete = CanDelete (catalog, selection, links);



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

                AddEntry (entries, DriveTestTreeAction::ExportReport, L"E&xport report...", L"Ctrl+Shift+E", true);
                AddEntry (entries, DriveTestTreeAction::Delete, L"&Delete", L"Del", canDelete);
            }

            break;

        case DriveTestNodeKind::Run:
            if (drive != nullptr)
            {
                AddEntry (entries, DriveTestTreeAction::MoveToAnotherDrive, L"Move to &another drive...", L"", !GetRunMoveTargets (catalog, drive->id).empty());
                AddEntry (entries, DriveTestTreeAction::Delete,             L"&Delete",                   L"Del", canDelete);
            }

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
//  A computer or a drive in the catalog, built in or not.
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

    return canRename;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::CanDelete
//
//  A run, and a drive that is not detected, and a computer that is not
//  connected.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::CanDelete (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection, const ComputerLinks & links)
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
            canDelete = drive != nullptr && !drive->isDetected;
            break;

        case DriveTestNodeKind::Run:
            canDelete = FindDrive (catalog, selection.driveId) != nullptr;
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
    bool                        isOther  = drive.computerId != computer.id;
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
//  DriveTestTreeActions::GetRunMoveTargets
//
//  Every drive but the run's that has tests, grouped by computer in catalog
//  order, then the drives that are not attached.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RunMoveTarget> DriveTestTreeActions::GetRunMoveTargets (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    std::vector<RunMoveTarget>  targets;
    RunMoveTarget               target;
    bool                        isKnown  = FindDrive (catalog, driveId) != nullptr;
    bool                        isOther  = false;
    bool                        hasTests = false;



    if (!isKnown)
    {
        return targets;
    }

    for (size_t group = 0; group <= catalog.computers.size(); group++)
    {
        bool  isNotAttached = group == catalog.computers.size();



        for (const Drive & drive : catalog.drives)
        {
            isOther  = drive.id != driveId;
            hasTests = drive.kind != DriveKind::Unidisk35 && drive.kind != DriveKind::Apple35;

            if (!isOther || !hasTests)
            {
                continue;
            }

            if (isNotAttached ? !drive.computerId.empty() : drive.computerId != catalog.computers[group].id)
            {
                continue;
            }

            target.driveId   = drive.id;
            target.groupText = isNotAttached ? std::wstring (kNotAttachedText) : TextEncoding::Utf8ToWide (catalog.computers[group].label);
            target.driveText = TextEncoding::Utf8ToWide (drive.label);

            targets.push_back (target);
        }
    }

    return targets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions::TryGetDropTarget
//
//  A computer other than the drive's, at the position TryChoosePosition
//  returns, or Not attached for a drive that is attached. A built-in drive
//  has no target, and no other node does.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeActions::TryGetDropTarget (
    const DiagnosticCatalogData & catalog,
    const std::string           & driveId,
    const DriveTestSelection    & node,
    DriveMoveTarget             & outTarget)
{
    const Drive      * drive    = FindDrive (catalog, driveId);
    const Computer   * computer = nullptr;
    DriveMoveTarget    target;
    bool               isFound  = false;
    bool               canMove  = drive != nullptr && !drive->isBuiltIn;



    if (canMove && node.kind == DriveTestNodeKind::Computer)
    {
        computer = FindComputer (catalog, node.computerId);
        isFound  = computer != nullptr && TryChoosePosition (catalog, *drive, *computer, target.position, target.text);

        target.computerId = node.computerId;
    }
    else if (canMove && node.kind == DriveTestNodeKind::NotAttached)
    {
        isFound              = !drive->computerId.empty();
        target.isNotAttached = true;
        target.text          = kNotAttachedText;
    }

    if (isFound)
    {
        outTarget = std::move (target);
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
//  DriveTestTreeActions::MoveRun
//
//  The drive must be one GetRunMoveTargets returns for the run's drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestTreeActions::MoveRun (
    DiagnosticStore   & store,
    const std::string & fromDriveId,
    const std::string & runId,
    const std::string & toDriveId,
    std::wstring      & outSelectId)
{
    HRESULT                     hr       = S_OK;
    std::vector<RunMoveTarget>  targets  = GetRunMoveTargets (store.GetCatalog(), fromDriveId);
    bool                        isListed = false;



    for (const RunMoveTarget & each : targets)
    {
        isListed = isListed || each.driveId == toDriveId;
    }

    CBREx (isListed, kCannotMove);

    hr = store.MoveRun (fromDriveId, runId, toDriveId);
    CHR (hr);

    outSelectId = DriveTestTreeModel::MakeRunNodeId (toDriveId, runId);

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
//  DriveTestTreeActions::Delete
//
//  A run's file is deleted. A drive is deleted with its runs. A computer is
//  deleted with its built-in drives and their runs, and its other drives are
//  not attached afterward. ERROR_BUSY for a computer that is connected, a
//  drive that is detected, and a node that is not in the catalog.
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

        outSelectId = DriveTestTreeModel::MakeDriveNodeId (selection.driveId);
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
//  DriveTestTreeActions::GetDeleteText
//
//  The question for a run, a drive, or a computer, and what is deleted with
//  it. Empty for any other node.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeActions::GetDeleteText (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const DriveTestSelection & selection)
{
    const Drive     * drive    = FindDrive (catalog, selection.driveId);
    const Computer  * computer = FindComputer (catalog, selection.computerId);
    auto              found    = runs.find (selection.driveId);
    size_t            runCount = (found != runs.end()) ? found->second.size() : 0;
    size_t            builtIn  = 0;
    size_t            external = 0;
    std::wstring      text;



    if (selection.kind == DriveTestNodeKind::Run && drive != nullptr)
    {
        text = L"Delete this run from " + Quote (drive->label) + L"?";

        for (size_t index = 0; index < runCount; index++)
        {
            const DiagnosticRun  & run = found->second[index];



            if (run.id == selection.runId)
            {
                text = L"Delete the run from " + DriveTestTreeModel::FormatTimestamp (run.timestamp) + L" on " + Quote (drive->label) + L"?";
            }
        }
    }
    else if (selection.kind == DriveTestNodeKind::Drive && drive != nullptr)
    {
        text = L"Delete the drive " + Quote (drive->label);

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
    else if (selection.kind == DriveTestNodeKind::Computer && computer != nullptr)
    {
        builtIn  = CountDrives (catalog, computer->id, true);
        external = CountDrives (catalog, computer->id, false);
        text     = L"Delete the computer " + Quote (computer->label) + L"?";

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
