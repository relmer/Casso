#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"

class DiagnosticStore;





////////////////////////////////////////////////////////////////////////////////
//
//  DetectedPosition
//
//  A drive position a connection reported, with the kind of drive in it.
//
////////////////////////////////////////////////////////////////////////////////

struct DetectedPosition
{
    DrivePosition  position;
    DriveKind      kind = DriveKind::Apple525;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ConnectionResult
//
//  driveIds has one drive for each detected position, in the same order.
//  newDriveIds is the drives created for positions that had none.
//
////////////////////////////////////////////////////////////////////////////////

struct ConnectionResult
{
    std::string               computerId;
    bool                      isNewComputer = false;
    std::vector<std::string>  driveIds;
    std::vector<std::string>  newDriveIds;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveChoice
//
//  A drive that fits a position, with where it is now. computerId is empty
//  for a drive that is not attached.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveChoice
{
    std::string    driveId;
    std::string    label;
    std::string    computerId;
    DrivePosition  position;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment
//
//  The rules for which drive is at which position of which computer. The
//  rules change the store's catalog in memory and do not save it.
//
////////////////////////////////////////////////////////////////////////////////

class DriveAssignment
{
public:
    static std::string  GetPositionLabel (const DrivePosition & position);
    static bool         IsSamePlace      (const DrivePosition & a, const DrivePosition & b);

    static std::vector<std::string>  GetComputersOfModel (const DiagnosticCatalogData & catalog, const std::string & model);
    static std::string               FindLastComputer    (const DiagnosticCatalogData & catalog, const std::string & model);

    static std::string  CreateComputer (DiagnosticStore                       & store,
                                        const std::string                     & label,
                                        const std::string                     & model,
                                        const std::vector<DetectedPosition>   & detected);

    static HRESULT  Connect     (DiagnosticStore                     & store,
                                 const std::string                   & model,
                                 const std::string                   & now,
                                 const std::vector<DetectedPosition> & detected,
                                 ConnectionResult                    & outResult);
    static HRESULT  UseComputer (DiagnosticStore                     & store,
                                 const std::string                   & computerId,
                                 const std::string                   & now,
                                 const std::vector<DetectedPosition> & detected,
                                 ConnectionResult                    & outResult);

    static HRESULT  MoveDrive          (DiagnosticStore & store, const std::string & driveId, const std::string & computerId, const DrivePosition & position);
    static HRESULT  MoveToNotAttached  (DiagnosticStore & store, const std::string & driveId);

    static std::vector<DriveChoice>  GetDrivesForPosition (const DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position);

    //  Whether the drive can be on the computer. A drive known to be an
    //  emulator's, or a real Apple's, goes only to a computer known to be the
    //  same kind. A drive of neither goes anywhere.
    static bool  IsSameKindOfComputer (const Drive & drive, const Computer & computer);

    //  Records whether the computer is emulated, and so are the drives on it.
    static void  SetEmulated (DiagnosticStore & store, const std::string & computerId, bool isEmulated);

private:
    static constexpr HRESULT  kNotFound   = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    static constexpr HRESULT  kCannotMove = HRESULT_FROM_WIN32 (ERROR_INVALID_OPERATION);

    static bool  DoesKindFit (DriveKind kind, const DrivePosition & position);

    static Drive  * FindDriveAt (DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position);
    static void     Detach      (Drive & drive);
};
