#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CauseChecklist.h"
#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"

class DiagnosticStore;
class DriveTestConnections;
enum class DiskFormat;
struct ReadCounts;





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
//  chooseDisk opens the dialog that picks a run's disk, and setDisk changes it
//  with no dialog. Both return true when the run's disk was changed.
//  openReadTest opens the read test of a drive for a disk, which can be empty.
//
//  saveImage saves a disk image of a run's data where the user picks, and the
//  path with the run. showImage opens the folder of one. openCause opens the
//  checklist that finds the cause of a drive's or a disk's failures.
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
    std::function<bool (const std::string & driveId)>           isTesting;
    std::function<void (const std::string & driveId)>           openVerify;
    std::function<bool (const std::vector<std::string> & runIds)>                       chooseDisk;
    std::function<bool (const std::vector<std::string> & runIds, const DiskChoice & choice)>  setDisk;
    std::function<void (const std::string & driveId, const std::string & diskId)>       openReadTest;
    std::function<void (const std::string & path)>              showImage;
    std::function<void (const CauseTopic & topic)>              openCause;

    using BuildImageFn = std::function<HRESULT (DiskFormat format, std::vector<Byte> & outImage)>;

    std::function<void (const std::string & runId, const BuildImageFn & build, const ReadCounts & counts)>  saveImage;
};
