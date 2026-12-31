#include "Pch.h"

#include "CassoExplorer/Model/DiskHistory.h"

#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::Build
//
//  The writes come first, since a read from before the latest one, in any drive,
//  is left out.
//
////////////////////////////////////////////////////////////////////////////////

DiskHistory DiskHistory::Build (const DriveRunsByDrive & runs, const std::string & diskId, const DriveSet * drives)
{
    DiskHistory  history;



    for (bool isWritePass : { true, false })
    {
        for (const auto & [driveId, driveRuns] : runs)
        {
            bool  isShown = drives == nullptr || drives->contains (driveId);

            for (const DiagnosticRun & run : driveRuns)
            {
                if (run.diskId != diskId || diskId.empty())
                {
                    continue;
                }

                if (isWritePass)
                {
                    history.AddRun (run, driveId, isShown);
                }

                for (const DiagnosticReport & report : run.reports)
                {
                    DiskRead  read { driveId, run.id, run.timestamp, {} };
                    HRESULT   hr   = (!isWritePass && isShown && report.testId == ReadTestData::kTestId) ? ReadTestData::Decode (report.results, read.data) : E_FAIL;

                    if (SUCCEEDED (hr))
                    {
                        history.AddRead (read);
                    }
                }
            }
        }
    }

    std::stable_sort (history.m_writes.begin(), history.m_writes.end(), [] (const DiskWrite & a, const DiskWrite & b) { return a.timestamp > b.timestamp; });
    std::stable_sort (history.m_reads.begin(),  history.m_reads.end(),  [] (const DiskRead & a,  const DiskRead & b)  { return a.timestamp > b.timestamp; });

    history.Judge();

    return history;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::AddRun
//
////////////////////////////////////////////////////////////////////////////////

void DiskHistory::AddRun (const DiagnosticRun & run, const std::string & driveId, bool isShown)
{
    bool  hasWritten = std::any_of (run.reports.begin(), run.reports.end(), [] (const DiagnosticReport & report)
    {
        return (report.testId == TrackVerifyTest::kTestId || report.testId == StepperTest::kTestId) && report.status == DiagnosticStatus::Complete;
    });



    if (hasWritten)
    {
        m_lastWrite = (std::max) (m_lastWrite, run.timestamp);
    }

    if (hasWritten && isShown)
    {
        m_writes.push_back (DiskWrite { driveId, run.id, run.timestamp, DriveTestTreeModel::GetRunText (run), GetWriteHealth (run) });
    }

    if (isShown)
    {
        m_newestText = (run.timestamp >= m_newest) ? DriveTestTreeModel::GetRunText (run) : m_newestText;
        m_newest     = (std::max) (m_newest, run.timestamp);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::GetWriteHealth
//
//  The disk's part of a run that wrote on it: a surface test's verdict, or the
//  worst format and verify. The drive's speed and stepper don't count, and a
//  surface test that found a drive fault has no result for the disk.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DiskHistory::GetWriteHealth (const DiagnosticRun & run)
{
    const DiagnosticReport    * surface = SurfaceTest::FindReport (run);
    SurfaceData                 data;
    HRESULT                     hr      = (surface != nullptr) ? SurfaceTest::Decode (surface->results, data) : E_FAIL;
    std::vector<DriveHealth>    healths;



    for (const DiagnosticReport & report : run.reports)
    {
        if (report.testId == TrackVerifyTest::kTestId)
        {
            healths.push_back (DriveTestTreeModel::GetReportHealth (report));
        }
    }

    if (SUCCEEDED (hr))
    {
        healths = { (data.verdict == SurfaceVerdict::DriveFault) ? DriveHealth::Untested : DriveTestTreeModel::GetSurfaceHealth (data.verdict) };
    }

    return DriveTestTreeModel::GetWorstHealth (healths);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::AddRead
//
////////////////////////////////////////////////////////////////////////////////

void DiskHistory::AddRead (const DiskRead & read)
{
    auto  found      = std::find_if (m_reads.begin(), m_reads.end(), [&read] (const DiskRead & each) { return each.driveId == read.driveId; });
    bool  isOlder    = read.timestamp < m_lastWrite;
    bool  isComplete = read.data.status == DiagnosticStatus::Complete;
    bool  isEmpty    = read.data.GetCounts().GetRead() == 0;



    m_hasOlderReads = m_hasOlderReads || isOlder;

    if (isOlder || isEmpty)
    {
        return;
    }

    if (found == m_reads.end())
    {
        m_reads.push_back (read);
    }
    else if (std::pair (isComplete, read.timestamp) >= std::pair (found->data.status == DiagnosticStatus::Complete, found->timestamp))
    {
        *found = read;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::Judge
//
//  Only reads that completed count. Two drives with errors in the same places
//  are enough for the disk, whatever the others read.
//
////////////////////////////////////////////////////////////////////////////////

void DiskHistory::Judge()
{
    std::vector<const DiskRead *>  complete;
    std::vector<const DiskRead *>  failed;
    bool                           isDisk      = false;
    bool                           isProtected = false;



    for (const DiskRead & read : m_reads)
    {
        if (read.data.status == DiagnosticStatus::Complete)
        {
            complete.push_back (&read);
        }
    }

    for (const DiskRead * read : complete)
    {
        if (!read->data.GetCounts().HasError())
        {
            continue;
        }

        for (const DiskRead * other : failed)
        {
            ReadComparison  comparison = ReadTestVerdict::Compare (read->data, other->data);

            isDisk      = isDisk      || comparison == ReadComparison::Disk;
            isProtected = isProtected || comparison == ReadComparison::Protected;
        }

        failed.push_back (read);
    }

    if (complete.empty())
    {
        m_finding = DiskFinding::None;
    }
    else if (failed.empty())
    {
        m_finding = DiskFinding::Clean;
    }
    else if (complete.size() == 1)
    {
        m_finding = DiskFinding::Errors;
    }
    else if (isProtected)
    {
        m_finding = DiskFinding::Protected;
    }
    else if (isDisk)
    {
        m_finding = DiskFinding::Disk;
    }
    else if (failed.size() == 1)
    {
        m_finding      = DiskFinding::Drive;
        m_suspectDrive = failed.front()->driveId;
    }
    else
    {
        m_finding = DiskFinding::Undetermined;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::GetHealth
//
//  The disk's health, so errors that are a drive's don't count. With no read
//  since the latest write, it is that write's. It is Untested when the only
//  errors are on tracks that may be copy-protected.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DiskHistory::GetHealth() const
{
    DriveHealth  health = m_writes.empty() ? DriveHealth::Untested : m_writes.front().health;



    switch (m_finding)
    {
        case DiskFinding::Clean:
        case DiskFinding::Drive:
            health = DriveHealth::Good;
            break;

        case DiskFinding::Undetermined:
            health = DriveHealth::Warning;
            break;

        case DiskFinding::Errors:
        case DiskFinding::Protected:
        case DiskFinding::Disk:
            health = DriveHealth::Untested;

            for (const DiskRead & read : m_reads)
            {
                health = (std::max) (health, DriveTestTreeModel::GetReadHealth (read.data));
            }

            break;

        case DiskFinding::None:
            break;
    }

    return health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHistory::GetCommonErrors
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> DiskHistory::GetCommonErrors (size_t read) const
{
    std::vector<Byte>  common (ReadTestData::kSectorCount, 0);



    for (size_t other = 0; other < m_reads.size(); other++)
    {
        std::vector<Byte>  shared = (other == read) ? std::vector<Byte>() : ReadTestVerdict::GetCommonErrors (m_reads[read].data, m_reads[other].data);

        for (size_t at = 0; at < shared.size(); at++)
        {
            common[at] |= shared[at];
        }
    }

    return common;
}
