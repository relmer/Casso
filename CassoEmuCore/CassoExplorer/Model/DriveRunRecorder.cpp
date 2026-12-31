#include "Pch.h"

#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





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
//  The user can rename the disk. A disk the user picked by its label has its
//  ID on it when a run has read it or written it there.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveRunRecorder::AddDisk (const DiagnosticRun & run)
{
    HRESULT     hr    = S_OK;
    TestDisk  * disk  = m_store.FindDisk (run.diskId);
    bool        isNew = !run.diskId.empty() && disk == nullptr;



    if (disk != nullptr && disk->isByName && !run.isDiskPicked)
    {
        hr = m_store.SetDiskWritten (run.diskId);
        CHR (hr);
    }

    BAIL_OUT_IF (!isNew, S_OK);

    hr = m_store.AddDisk (run.diskId, DiskAssignment::GetNextLabel (m_store.GetCatalog()), false);
    CHR (hr);

Error:
    return hr;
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





