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
//  DiskAssignment::IsOtherSide
//
////////////////////////////////////////////////////////////////////////////////

bool DiskAssignment::IsOtherSide (const DiagnosticCatalogData & catalog, const std::string & diskId, const std::string & otherId)
{
    return !otherId.empty() && std::any_of (catalog.disks.begin(), catalog.disks.end(), [&] (const TestDisk & disk) { return disk.id == diskId && disk.otherSideId == otherId; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::ListWholeDisks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const TestDisk *> DiskAssignment::ListWholeDisks (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<std::string> & runIds)
{
    std::vector<const TestDisk *>  disks;



    for (const TestDisk & disk : catalog.disks)
    {
        bool  isWhole = std::any_of (runIds.begin(), runIds.end(), [&] (const std::string & runId)
        {
            const DiagnosticRun  * run = FindRun (runs, runId);

            return run != nullptr && run->diskId == disk.id && IsForWholeDisk (catalog, *run);
        });

        if (isWhole)
        {
            disks.push_back (&disk);
        }
    }

    return disks;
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
//  DiskAssignment::GetNextLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskAssignment::GetNextLabel (const DiagnosticCatalogData & catalog)
{
    std::string  label;
    int          number  = 0;
    bool         isTaken = true;



    while (isTaken)
    {
        number++;
        label   = std::format ("Scratch disk {}", number);
        isTaken = std::any_of (catalog.disks.begin(), catalog.disks.end(), [&label] (const TestDisk & disk) { return disk.label == label; });
    }

    return label;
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

    if (IsForWholeDisk (store.GetCatalog(), run) && !IsOtherSide (store.GetCatalog(), run.diskId, diskId))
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





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAssignment::ApplyAll
//
//
//  A disk that is merged into another has every one of its runs changed, so its
//  other runs in the list are done.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskAssignment::ApplyAll (DiagnosticStore & store, const DriveRunsByDrive & runs, const std::vector<std::string> & runIds, const DiskChoice & choice, std::string & outDiskId)
{
    HRESULT                hr     = S_OK;
    DiskChoice             next   = choice;
    std::set<std::string>  merged;



    for (const std::string & runId : runIds)
    {
        const DiagnosticRun  * run     = FindRun (runs, runId);
        const TestDisk       * now     = nullptr;
        bool                   isFound = run != nullptr;

        CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

        if (merged.contains (run->diskId))
        {
            continue;
        }

        hr = Apply (store, runs, runId, next, outDiskId);
        CHR (hr);

        next.diskId = outDiskId;

        //  The ID of a disk that was merged finds the disk it was merged into.
        now = store.FindDisk (run->diskId);

        if (now != nullptr && now->id != run->diskId)
        {
            merged.insert (run->diskId);
        }
    }

Error:
    return hr;
}
