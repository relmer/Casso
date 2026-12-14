#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"

class DiagnosticStore;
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

private:
    const Drive  * FindDrive (const std::string & computerId, int driveNumber) const;

    DiagnosticStore       & m_store;
    DriveTestConnections  & m_connections;
};
