#include "Pch.h"

#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DiskMatch.h"
#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::DriveRunRecorder
//
////////////////////////////////////////////////////////////////////////////////

DriveRunRecorder::DriveRunRecorder (DiagnosticStore & store, DriveTestConnections & connections)
    : m_store       (store),
      m_connections (connections)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::Record
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveRunRecorder::Record (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model, const std::string & now, std::string & outDriveId)
{
    HRESULT          hr          = S_OK;
    std::string      computerId  = m_connections.FindComputerOfLink (link);
    const Drive    * drive       = nullptr;
    DiagnosticRun    run;
    bool             hasComputer = !computerId.empty();
    bool             hasDrive    = false;



    outDriveId.clear();

    CBREx (hasComputer, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    drive    = FindDrive (computerId, model.GetRunDrive());
    hasDrive = drive != nullptr;
    CBREx (hasDrive, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    hr = DriveRunBuilder::Build (model, kind, now, run);
    CHR (hr);

    run.computerId = computerId;
    run.driveId    = drive->id;

    hr = AddDisk (run);
    CHR (hr);

    hr = m_store.SaveRun (run);
    CHR (hr);

    hr = m_store.Save();
    CHR (hr);

    outDriveId = run.driveId;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::RecordRun
//
//  The run's computer and drive are set from the connection and the drive
//  number, and the run's id is assigned by the store.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveRunRecorder::RecordRun (const std::string & link, int driveNumber, DiagnosticRun & run, std::string & outDriveId)
{
    HRESULT          hr          = S_OK;
    std::string      computerId  = m_connections.FindComputerOfLink (link);
    const Drive    * drive       = nullptr;
    bool             hasComputer = !computerId.empty();
    bool             hasDrive    = false;



    outDriveId.clear();

    CBREx (hasComputer, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    drive    = FindDrive (computerId, driveNumber);
    hasDrive = drive != nullptr;
    CBREx (hasDrive, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    run.computerId = computerId;
    run.driveId    = drive->id;

    hr = AddDisk (run);
    CHR (hr);

    hr = m_store.SaveRun (run);
    CHR (hr);

    hr = m_store.Save();
    CHR (hr);

    outDriveId = run.driveId;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::AddDisk
//
//  The label is "Scratch disk" and the first number no disk has. The user
//  can rename the disk. A disk the user picked by its label has its ID on it
//  when a run has read it or written it there.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveRunRecorder::AddDisk (const DiagnosticRun & run)
{
    HRESULT      hr      = S_OK;
    TestDisk   * disk    = m_store.FindDisk (run.diskId);
    std::string  label;
    int          number  = 0;
    bool         isNew   = !run.diskId.empty() && disk == nullptr;
    bool         isTaken = true;



    if (disk != nullptr && disk->isByName && !run.isDiskPicked)
    {
        hr = m_store.SetDiskWritten (run.diskId);
        CHR (hr);
    }

    BAIL_OUT_IF (!isNew, S_OK);

    while (isTaken)
    {
        number++;
        label   = std::format ("Scratch disk {}", number);
        isTaken = std::any_of (m_store.GetCatalog().disks.begin(), m_store.GetCatalog().disks.end(), [&label] (const TestDisk & disk) { return disk.label == label; });
    }

    hr = m_store.AddDisk (run.diskId, label, false);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::HasNewerReadOfAnother
//
//  Whether a read test in the drive after `timestamp`, on a disk with no name,
//  returned other data than the disk has.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveRunRecorder::HasNewerReadOfAnother (const std::string & diskId, const std::string & timestamp, const std::vector<DiagnosticRun> & driveRuns, const DriveRunsByDrive & runs)
{
    bool  isAnother = false;



    for (const DiagnosticRun & run : driveRuns)
    {
        if (!run.diskId.empty() || run.timestamp <= timestamp)
        {
            continue;
        }

        for (const DiagnosticReport & report : run.reports)
        {
            ReadTestData  data;
            HRESULT       hr = (report.testId == ReadTestData::kTestId) ? ReadTestData::Decode (report.results, data) : E_FAIL;

            isAnother = isAnother || (SUCCEEDED (hr) && DiskMatch::IsAnotherDisk (diskId, runs, data));
        }
    }

    return isAnother;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::FindLastDisk
//
//  The disk that a diagnosis requests again in the drive comes before the
//  newest run's, since it is the one the user was requested to insert. With a
//  newer read of another disk in the drive, there is no last disk.
//
////////////////////////////////////////////////////////////////////////////////

KnownDisk DriveRunRecorder::FindLastDisk (const std::string & link, int driveNumber, const DriveRunsByDrive & runs)
{
    std::string        computerId = m_connections.FindComputerOfLink (link);
    const Drive      * drive      = computerId.empty() ? nullptr : FindDrive (computerId, driveNumber);
    auto               found      = (drive != nullptr) ? runs.find (drive->id) : runs.end();
    std::string        newest;
    const TestDisk   * disk       = nullptr;
    const TestDisk   * known      = nullptr;
    std::string        requested  = (drive != nullptr) ? DiskDiagnosis::Build (runs).GetRequestedDisk (drive->id) : std::string();



    if (found != runs.end())
    {
        for (const DiagnosticRun & run : found->second)
        {
            known = m_store.FindDisk (run.diskId);

            if (known != nullptr && run.timestamp >= newest)
            {
                newest = run.timestamp;
                disk   = known;
            }
        }
    }

    if (disk != nullptr && HasNewerReadOfAnother (disk->id, newest, found->second, runs))
    {
        disk = nullptr;
    }

    known = m_store.FindDisk (requested);
    disk  = (known != nullptr) ? known : disk;

    return (disk != nullptr) ? KnownDisk { disk->id, DiskDiagnosisText::GetDiskLabel (*disk), disk->isByName } : KnownDisk();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder::FindDrive
//
//  The computer's drive with the number, or null.
//
////////////////////////////////////////////////////////////////////////////////

const Drive * DriveRunRecorder::FindDrive (const std::string & computerId, int driveNumber) const
{
    const Drive  * found = nullptr;



    for (const Drive & drive : m_store.GetCatalog().drives)
    {
        if (drive.computerId == computerId && DriveTestConnections::GetDriveNumber (drive.position) == driveNumber)
        {
            found = &drive;
        }
    }

    return found;
}





