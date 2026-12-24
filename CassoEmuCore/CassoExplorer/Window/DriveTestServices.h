#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"

class DiagnosticStore;
class DriveTestConnections;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestServices
//
//  What the pages of the drive test window use of the window: the store and
//  the connections they change, the saved runs of each drive, the time as
//  ISO 8601 UTC, and the call that reports a catalog change, so the window
//  refreshes its tree and selects the node whose id is given, if any. The
//  export call writes the health report of the drive whose id is given. The
//  run state is what a running test leaves the drive's page to start.
//  openVerify opens the format and verify of the drive whose id is given.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestServices
{
    DiagnosticStore                                           * store       = nullptr;
    DriveTestConnections                                      * connections = nullptr;
    std::function<const DriveRunsByDrive & ()>                  getRuns;
    std::function<std::string ()>                               getNow;
    std::function<void (const std::wstring & selectNodeId)>     onChanged;
    std::function<void (const std::string & driveId, const std::string & runId)>  exportReport;
    std::function<DriveRunState (const std::string & driveId)>  getRunState;
    std::function<void (const std::string & driveId)>           openVerify;
};
