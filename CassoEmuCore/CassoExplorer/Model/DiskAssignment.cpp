#include "Pch.h"

#include "CassoExplorer/Model/DiskAssignment.h"

#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/TestDiskId.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::FindRun
//
////////////////////////////////////////////////////////////////////////////////

const DiagnosticRun * DiskAssignment::FindRun (const DriveRunsByDrive & runs, const std::string & runId)
{
    const DiagnosticRun  * found = nullptr;



    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            found = (run.id == runId) ? &run : found;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::IsForWholeDisk
//
////////////////////////////////////////////////////////////////////////////////

bool DiskAssignment::IsForWholeDisk (const DiagnosticCatalogData & catalog, const DiagnosticRun & run)
{
    bool  isInCatalog = std::any_of (catalog.disks.begin(), catalog.disks.end(), [&run] (const TestDisk & disk) { return disk.id == run.diskId; });



    return isInCatalog && !run.isDiskPicked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::GetComparedRunId
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskAssignment::GetComparedRunId (const DiagnosticRun & run)
{
    std::string  id;



    for (const DiagnosticReport & report : run.reports)
    {
        ReadTestData  data;
        HRESULT       hr = (report.testId == ReadTestData::kTestId) ? ReadTestData::Decode (report.results, data) : E_FAIL;

        if (SUCCEEDED (hr))
        {
            id = data.comparedRunId;
        }
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::FindOrAdd
//
//  The entry of the side that was picked, which is added when the disk has only
//  its other side.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskAssignment::FindOrAdd (DiagnosticStore & store, const DiskChoice & choice, std::string & outDiskId)
{
    HRESULT           hr      = S_OK;
    const TestDisk  * disk    = store.FindDisk (choice.diskId);
    std::string       newId   = TestDiskId::ToText (TestDiskId::Make());
    bool              isNew   = choice.diskId.empty();
    bool              isFound = isNew || disk != nullptr;



    CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    if (isNew)
    {
        hr = store.AddDiskByName (newId, choice.label, choice.side);
        CHR (hr);

        outDiskId = newId;
    }
    else if (disk->side == choice.side)
    {
        outDiskId = disk->id;
    }
    else if (!disk->otherSideId.empty())
    {
        outDiskId = disk->otherSideId;
    }
    else
    {
        hr = store.AddOtherSide (disk->id, newId);
        CHR (hr);

        outDiskId = newId;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::Assign
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskAssignment::Assign (DiagnosticStore & store, const DiagnosticRun & run, const std::string & diskId)
{
    HRESULT        hr      = S_OK;
    DiagnosticRun  changed = run;



    BAIL_OUT_IF (run.diskId == diskId, S_OK);

    if (IsForWholeDisk (store.GetCatalog(), run))
    {
        hr = store.MergeDisk (run.diskId, diskId);
        CHR (hr);
    }
    else
    {
        changed.diskId       = diskId;
        changed.isDiskPicked = true;

        hr = store.SaveRun (changed);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::Apply
//
//  The catalog is saved first, so a saved run never has a disk that isn't in the
//  file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskAssignment::Apply (DiagnosticStore & store, const DriveRunsByDrive & runs, const std::string & runId, const DiskChoice & choice, std::string & outDiskId)
{
    HRESULT                hr       = S_OK;
    const DiagnosticRun  * run      = FindRun (runs, runId);
    const DiagnosticRun  * compared = nullptr;
    std::string            diskId;
    bool                   isFound  = run != nullptr;



    CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    compared = FindRun (runs, GetComparedRunId (*run));

    hr = FindOrAdd (store, choice, diskId);
    CHR (hr);

    hr = store.Save();
    CHR (hr);

    hr = Assign (store, *run, diskId);
    CHR (hr);

    if (compared != nullptr && compared->diskId.empty())
    {
        hr = Assign (store, *compared, diskId);
        CHR (hr);
    }

    hr = store.Save();
    CHR (hr);

    outDiskId = diskId;

Error:
    return hr;
}
