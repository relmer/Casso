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
//  that disk, so changing it makes that disk and the one picked one disk. A run
//  moved to the other side of its disk is changed alone.
//
//  A read that was compared with a read in another drive is on the same disk, so
//  the compared run is changed too when it has no disk.
//
////////////////////////////////////////////////////////////////////////////////

class DiskAssignment
{
public:
    static HRESULT  Apply (DiagnosticStore & store, const DriveRunsByDrive & runs, const std::string & runId, const DiskChoice & choice, std::string & outDiskId);

    //  The same for several runs. A new disk is added once.
    static HRESULT  ApplyAll (DiagnosticStore & store, const DriveRunsByDrive & runs, const std::vector<std::string> & runIds, const DiskChoice & choice, std::string & outDiskId);

    //  True when every run of the run's disk is changed with it.
    static bool  IsForWholeDisk (const DiagnosticCatalogData & catalog, const DiagnosticRun & run);

    //  Whether the two entries are the two sides of one disk.
    static bool  IsOtherSide (const DiagnosticCatalogData & catalog, const std::string & diskId, const std::string & otherId);

    //  The disks whose every run is changed with one of these runs.
    static std::vector<const TestDisk *>  ListWholeDisks (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<std::string> & runIds);

    static const DiagnosticRun  * FindRun (const DriveRunsByDrive & runs, const std::string & runId);

    //  The entry of the disk and side of the choice, which is added when it
    //  isn't in the catalog. The caller saves the store.
    static HRESULT  FindOrAdd (DiagnosticStore & store, const DiskChoice & choice, std::string & outDiskId);

    //  "Scratch disk" and the first number no disk has, for a new disk.
    static std::string  GetNextLabel (const DiagnosticCatalogData & catalog);

private:
    static HRESULT  Assign    (DiagnosticStore & store, const DiagnosticRun & run, const std::string & diskId);

    static std::string  GetComparedRunId (const DiagnosticRun & run);
};
