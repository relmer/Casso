#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"

class DiagnosticStore;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoice
//
//  The disk the user picked for a run: one in the catalog, or a new one with
//  the label when diskId is empty.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskChoice
{
    std::string  diskId;
    std::string  label;
    DiskSide     side = DiskSide::A;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment
//
//  Changes the disk of a run. A run with no disk, or with one the user
//  picked, is changed alone. The ID a run read from its disk is on every run of
//  that disk, so changing it makes that disk and the one picked one disk.
//
//  A read that was compared with a read in another drive is on the same disk, so
//  the compared run is changed too when it has no disk.
//
////////////////////////////////////////////////////////////////////////////////

class DiskAssignment
{
public:
    static HRESULT  Apply (DiagnosticStore & store, const DriveRunsByDrive & runs, const std::string & runId, const DiskChoice & choice, std::string & outDiskId);

    //  True when every run of the run's disk is changed with it.
    static bool  IsForWholeDisk (const DiagnosticCatalogData & catalog, const DiagnosticRun & run);

    static const DiagnosticRun  * FindRun (const DriveRunsByDrive & runs, const std::string & runId);

private:
    static HRESULT  FindOrAdd (DiagnosticStore & store, const DiskChoice & choice, std::string & outDiskId);
    static HRESULT  Assign    (DiagnosticStore & store, const DiagnosticRun & run, const std::string & diskId);

    static std::string  GetComparedRunId (const DiagnosticRun & run);
};
