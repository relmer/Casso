#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/TestDiskId.h"

class DiagnosticStore;
struct DiagnosticRun;
class DriveTestConnections;
struct Drive;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunRecorder
//
//  Saves a run that ended under the drive it ran on. The connection the run
//  was on is matched to its computer, and the drive is the computer's drive
//  that has the run's drive number. The run is built by DriveRunBuilder and
//  written to the store, and the catalog is saved, since a run's id comes
//  from the catalog's counter.
//
////////////////////////////////////////////////////////////////////////////////

class DriveRunRecorder
{
public:
    DriveRunRecorder (DiagnosticStore & store, DriveTestConnections & connections);

    //  ERROR_NOT_FOUND for a connection that has no computer or a computer
    //  that has no drive with the run's number. outDriveId is the drive the
    //  run was saved under.
    HRESULT  Record (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model, const std::string & now, std::string & outDriveId);

    //  Saves a run that is already built, such as a full suite's, under the
    //  computer's drive with the number. The run has its id once saved.
    //  ERROR_NOT_FOUND as Record has it.
    HRESULT  RecordRun (const std::string & link, int driveNumber, DiagnosticRun & run, std::string & outDriveId);

    //  The disk that a diagnosis requests again in the drive, or the disk of
    //  the drive's newest run that has one, from every drive's runs in
    //  `runs`, or no disk. A newer read of a disk with other data is of
    //  another disk, so there is no last disk after it.
    KnownDisk  FindLastDisk (const std::string & link, int driveNumber, const DriveRunsByDrive & runs);

private:
    const Drive  * FindDrive (const std::string & computerId, int driveNumber) const;

    //  Adds the run's disk to the catalog, with a label, when it isn't there.
    HRESULT        AddDisk   (const DiagnosticRun & run);

    static bool    HasNewerReadOfAnother (const std::string & diskId, const std::string & timestamp, const std::vector<DiagnosticRun> & driveRuns, const DriveRunsByDrive & runs);

    DiagnosticStore       & m_store;
    DriveTestConnections  & m_connections;
};
