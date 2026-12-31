#pragma once

#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RunDropTarget
//
//
//  Where dropped runs go: to a drive, or to one side of a disk. nodeId is the
//  row that is marked while the runs are over it.
//
////////////////////////////////////////////////////////////////////////////////

struct RunDropTarget
{
    std::string   driveId;
    DiskChoice    disk;
    std::wstring  nodeId;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RunDrop
//
//
//  The rules for runs that are dragged in the drive test tree. Runs dropped on a
//  drive or a row under it are that drive's afterward. Runs dropped on a side of a
//  disk, or a row under it, are on that side afterward. A disk with two sides
//  takes them on the side they are on now, or on side A.
//
//  Changing the disk of a run whose disk has an ID changes every run of that
//  disk, so that has a prompt.
//
////////////////////////////////////////////////////////////////////////////////

class RunDrop
{
public:
    static bool  TryGetTarget (const DiagnosticCatalogData           & catalog,
                               const DriveRunsByDrive                & runs,
                               const std::vector<DriveTestSelection> & dragged,
                               const DriveTestSelection              & over,
                               RunDropTarget                         & outTarget);

    //  Empty when only the dragged runs move.
    static std::wstring  GetPrompt (const DiagnosticCatalogData           & catalog,
                                    const DriveRunsByDrive                & runs,
                                    const std::vector<DriveTestSelection> & dragged,
                                    const RunDropTarget                   & target);

    static std::vector<std::string>  ListRunIds (const std::vector<DriveTestSelection> & dragged);

private:
    static bool  TryGetDrive (const DiagnosticCatalogData & catalog, const std::vector<DriveTestSelection> & dragged, const DriveTestSelection & over, RunDropTarget & outTarget);
    static bool  TryGetDisk  (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<DriveTestSelection> & dragged, const DriveTestSelection & over, RunDropTarget & outTarget);
};
