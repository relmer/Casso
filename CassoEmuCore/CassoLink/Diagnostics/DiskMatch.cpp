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



    for (size_t at = 0; at < a.checksums.size(); at++)
    {
        bool  isCompared = a.checksums[at] != 0 && b.checksums[at] != 0;

        match.compared += isCompared ? 1 : 0;
        match.matched  += isCompared && a.checksums[at] == b.checksums[at] ? 1 : 0;
    }

    return match;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskMatch::Find
//
//  Each disk's newest read that has enough sectors to compare is used, since an
//  older one may be from before the disk was written again. The disk with the
//  most matching sectors is the one found.
//
////////////////////////////////////////////////////////////////////////////////

DiskMatch DiskMatch::Find (const DiagnosticCatalogData & catalog, const DiskDiagnosis::RunsByDrive & runs, const ReadTestData & data, const std::string & skippedRunId)
{
    std::map<std::string, std::pair<std::string, DiskMatch>>  newest;
    DiskMatch                                                 best;



    for (const auto & [driveId, driveRuns] : runs)
    {
        for (const DiagnosticRun & run : driveRuns)
        {
            for (const DiagnosticReport & report : run.reports)
            {
                ReadTestData  earlier;
                DiskMatch     match;
                bool          isRead = report.testId == ReadTestData::kTestId && !run.diskId.empty() && run.id != skippedRunId;
                HRESULT       hr     = isRead ? ReadTestData::Decode (report.results, earlier) : E_FAIL;

                if (FAILED (hr) || run.timestamp < newest[run.diskId].first)
                {
                    continue;
                }

                match = Compare (data, earlier);

                if (match.compared >= kMinCompared)
                {
                    newest[run.diskId] = { run.timestamp, match };
                }
            }
        }
    }

    for (const TestDisk & disk : catalog.disks)
    {
        const DiskMatch  & match = newest[disk.id].second;

        if (match.compared > 0 && match.matched * 100 >= match.compared * kMinPercent && match.matched > best.matched)
        {
            best        = match;
            best.diskId = disk.id;
        }
    }

    return best;
}
