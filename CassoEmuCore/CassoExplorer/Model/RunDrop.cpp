#include "Pch.h"

#include "CassoExplorer/Model/RunDrop.h"

#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunDrop::TryGetTarget
//
////////////////////////////////////////////////////////////////////////////////

bool RunDrop::TryGetTarget (
    const DiagnosticCatalogData           & catalog,
    const DriveRunsByDrive                & runs,
    const std::vector<DriveTestSelection> & dragged,
    const DriveTestSelection              & over,
    RunDropTarget                         & outTarget)
{
    bool  areRuns = !dragged.empty() && std::all_of (dragged.begin(), dragged.end(), [] (const DriveTestSelection & each) { return each.kind == DriveTestNodeKind::Run; });



    return areRuns && (over.diskId.empty() ? TryGetDrive (catalog, dragged, over, outTarget) : TryGetDisk (catalog, runs, dragged, over, outTarget));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDrop::TryGetDrive
//
//
//  Every run is on the drive already or can move to it, and one of them moves.
//
////////////////////////////////////////////////////////////////////////////////

bool RunDrop::TryGetDrive (const DiagnosticCatalogData & catalog, const std::vector<DriveTestSelection> & dragged, const DriveTestSelection & over, RunDropTarget & outTarget)
{
    bool         isAllowed = !over.driveId.empty();
    bool         isMove    = false;
    std::string  driveId;



    for (const DriveTestSelection & run : dragged)
    {
        bool  canMove = DriveTestTreeActions::TryGetRunDropTarget (catalog, run.driveId, over, driveId);

        isAllowed = isAllowed && (canMove || run.driveId == over.driveId);
        isMove    = isMove || canMove;
    }

    if (isAllowed && isMove)
    {
        outTarget         = RunDropTarget();
        outTarget.driveId = over.driveId;
        outTarget.nodeId  = DriveTestTreeModel::MakeDriveNodeId (over.driveId);
    }

    return isAllowed && isMove;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDrop::TryGetDisk
//
////////////////////////////////////////////////////////////////////////////////

bool RunDrop::TryGetDisk (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<DriveTestSelection> & dragged, const DriveTestSelection & over, RunDropTarget & outTarget)
{
    std::vector<const TestDisk *>    sides  = DiskTreeNodes::ListSides (catalog, over.diskId);
    const DiagnosticRun            * first  = DiskAssignment::FindRun (runs, dragged.front().runId);
    const TestDisk                 * side   = nullptr;
    const TestDisk                 * now    = nullptr;
    bool                             isMove = false;



    for (const TestDisk & disk : catalog.disks)
    {
        now  = (first != nullptr && disk.id == first->diskId) ? &disk : now;
        side = (disk.id == over.diskId) ? &disk : side;
    }

    if (side == nullptr || sides.empty())
    {
        return false;
    }

    if (over.kind == DriveTestNodeKind::Disk)
    {
        side = (now != nullptr && now->side == sides.back()->side) ? sides.back() : sides.front();
    }

    isMove = std::any_of (dragged.begin(), dragged.end(), [&] (const DriveTestSelection & each)
    {
        const DiagnosticRun  * run = DiskAssignment::FindRun (runs, each.runId);

        return run != nullptr && run->diskId != side->id;
    });

    if (isMove)
    {
        outTarget        = RunDropTarget();
        outTarget.disk   = DiskChoice { side->id, side->label, side->side };
        outTarget.nodeId = (over.kind == DriveTestNodeKind::Disk) ? DiskTreeNodes::MakeDiskId (sides.front()->id) : DiskTreeNodes::MakeSideId (side->id);
    }

    return isMove;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDrop::GetPrompt
//
////////////////////////////////////////////////////////////////////////////////

std::wstring RunDrop::GetPrompt (
    const DiagnosticCatalogData           & catalog,
    const DriveRunsByDrive                & runs,
    const std::vector<DriveTestSelection> & dragged,
    const RunDropTarget                   & target)
{
    std::vector<std::string>  ids = ListRunIds (dragged);
    std::wstring              text;
    std::wstring              others;



    if (!target.driveId.empty())
    {
        return text;
    }

    for (const TestDisk * disk : DiskAssignment::ListWholeDisks (catalog, runs, ids))
    {
        size_t  total   = 0;
        size_t  inDrag  = 0;
        bool    isMoved = disk->id != target.disk.diskId && !DiskAssignment::IsOtherSide (catalog, disk->id, target.disk.diskId);

        for (const auto & [driveId, driveRuns] : runs)
        {
            for (const DiagnosticRun & run : driveRuns)
            {
                bool  isIt = run.diskId == disk->id;

                total  += isIt ? 1 : 0;
                inDrag += (isIt && std::find (ids.begin(), ids.end(), run.id) != ids.end()) ? 1 : 0;
            }
        }

        if (isMoved && total > inDrag)
        {
            others = (total - inDrag == 1) ? L"other run also moves" : std::format (L"other {} runs also move", total - inDrag);
            text  += std::format (L"{}Casso Drive Test recognizes \"{}\", so its {} to \"{}\".", text.empty() ? L"" : L"\n\n", TextEncoding::Utf8ToWide (disk->label), others, TextEncoding::Utf8ToWide (target.disk.label));
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunDrop::ListRunIds
//
//
//  A run that is selected both under its drive and under its disk is in the
//  list once.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> RunDrop::ListRunIds (const std::vector<DriveTestSelection> & dragged)
{
    std::vector<std::string>  ids;



    for (const DriveTestSelection & each : dragged)
    {
        if (std::find (ids.begin(), ids.end(), each.runId) == ids.end())
        {
            ids.push_back (each.runId);
        }
    }

    return ids;
}
