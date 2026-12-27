#include "Pch.h"

#include "CassoLink/Diagnostics/DiskMatch.h"

#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch::Compare
//
////////////////////////////////////////////////////////////////////////////////

DiskMatch DiskMatch::Compare (const ReadTestData & a, const ReadTestData & b)
{
    DiskMatch  match;
    bool       hasNames = !a.owners.volumeName.empty() && !b.owners.volumeName.empty();



    match.hasSameName  = hasNames && a.owners.volumeName == b.owners.volumeName;
    match.hasOtherName = hasNames && a.owners.volumeName != b.owners.volumeName;

    for (size_t at = 0; at < a.checksums.size(); at++)
    {
        bool  isClean    = a.classes[at] == ReadClass::Good && b.classes[at] == ReadClass::Good;
        bool  isBoot     = a.owners.owners[at] == SectorOwners::kBoot || b.owners.owners[at] == SectorOwners::kBoot;
        bool  isCompared = isClean && !isBoot && (a.checksums[at] != 0 || b.checksums[at] != 0);

        match.clean    += isClean    ? 1 : 0;
        match.compared += isCompared ? 1 : 0;
        match.matched  += isCompared && a.checksums[at] == b.checksums[at] ? 1 : 0;
    }

    return match;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch::FindForDisk
//
//  The disk's newest read that has enough sectors to compare is used, since an
//  older one may be from before the disk was written again.
//
////////////////////////////////////////////////////////////////////////////////

DiskMatch DiskMatch::FindForDisk (const std::string & diskId, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data, const std::string & skippedRunId)
{
    std::string  newest;
    DiskMatch    found;



    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            if (run.diskId != diskId || run.id == skippedRunId || run.timestamp < newest)
            {
                continue;
            }

            for (const DiagnosticReport & report : run.reports)
            {
                ReadTestData  earlier;
                HRESULT       hr    = (report.testId == ReadTestData::kTestId) ? ReadTestData::Decode (report.results, earlier) : E_FAIL;
                DiskMatch     match = SUCCEEDED (hr) ? Compare (data, earlier) : DiskMatch();

                if (match.IsComparable())
                {
                    newest = run.timestamp;
                    found  = match;
                }
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch::Find
//
//  The disk with the most matching sectors.
//
////////////////////////////////////////////////////////////////////////////////

DiskMatch DiskMatch::Find (const DiagnosticCatalogData & catalog, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data, const std::string & skippedRunId)
{
    DiskMatch  best;



    for (const TestDisk & disk : catalog.disks)
    {
        DiskMatch  match = FindForDisk (disk.id, runs, data, skippedRunId);

        if (match.IsSameData() && match.matched > best.matched)
        {
            best        = match;
            best.diskId = disk.id;
        }
    }

    return best;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch::IsAnotherDisk
//
////////////////////////////////////////////////////////////////////////////////

bool DiskMatch::IsAnotherDisk (const std::string & diskId, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data)
{
    DiskMatch  match = FindForDisk (diskId, runs, data, "");



    return match.IsComparable() && !match.IsSameData();
}
