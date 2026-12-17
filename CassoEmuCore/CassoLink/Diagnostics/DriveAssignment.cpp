#include "Pch.h"

#include "CassoLink/Diagnostics/DriveAssignment.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::GetPositionLabel
//
//  "Built-in", "External", or "Slot 6, drive 2".
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveAssignment::GetPositionLabel (const DrivePosition & position)
{
    std::string  label;



    switch (position.kind)
    {
        case DrivePositionKind::BuiltIn:
            label = "Built-in";
            break;

        case DrivePositionKind::External:
            label = "External";
            break;

        case DrivePositionKind::Slot:
            label = "Slot " + std::to_string (position.slot) + ", drive " + std::to_string (position.driveNumber);
            break;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::IsSamePlace
//
//  Positions match on kind, and on slot and drive number for a slot. The
//  controller is not part of the place.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveAssignment::IsSamePlace (const DrivePosition & a, const DrivePosition & b)
{
    bool  isSame = a.kind == b.kind;



    if (isSame && a.kind == DrivePositionKind::Slot)
    {
        isSame = a.slot == b.slot && a.driveNumber == b.driveNumber;
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::GetComputersOfModel
//
//  The ids of the known computers of a model, most recently connected first.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DriveAssignment::GetComputersOfModel (const DiagnosticCatalogData & catalog, const std::string & model)
{
    std::vector<const Computer *>  matches;
    std::vector<std::string>       ids;



    for (const Computer & computer : catalog.computers)
    {
        if (computer.model == model)
        {
            matches.push_back (&computer);
        }
    }

    std::stable_sort (matches.begin(), matches.end(), [] (const Computer * a, const Computer * b) { return a->lastConnection > b->lastConnection; });

    for (const Computer * computer : matches)
    {
        ids.push_back (computer->id);
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::FindLastComputer
//
//  The id of the computer of this model that connected last, or an empty
//  string for a model with no computer. A tie goes to the computer added
//  first.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveAssignment::FindLastComputer (const DiagnosticCatalogData & catalog, const std::string & model)
{
    std::vector<std::string>  ids = GetComputersOfModel (catalog, model);



    return ids.empty() ? std::string() : ids.front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::CreateComputer
//
//  Adds a computer and a built-in drive for each built-in position in
//  detected. Returns the computer's id.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveAssignment::CreateComputer (
    DiagnosticStore                     & store,
    const std::string                   & label,
    const std::string                   & model,
    const std::vector<DetectedPosition> & detected)
{
    std::string  computerId = store.AddComputer (label, model);



    for (const DetectedPosition & each : detected)
    {
        std::string  driveId;
        Drive      * drive = nullptr;



        if (each.position.kind != DrivePositionKind::BuiltIn)
        {
            continue;
        }

        driveId = store.AddDrive (GetPositionLabel (each.position), each.kind, true);
        drive   = store.FindDrive (driveId);

        drive->computerId = computerId;
        drive->position   = each.position;
    }

    return computerId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::FindDriveAt
//
//  Null when no drive is attached to the computer at the position.
//
////////////////////////////////////////////////////////////////////////////////

Drive * DriveAssignment::FindDriveAt (DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position)
{
    Drive  * found = nullptr;



    for (Drive & drive : catalog.drives)
    {
        bool  isThere = !drive.computerId.empty() && drive.computerId == computerId && IsSamePlace (drive.position, position);



        if (isThere && found == nullptr)
        {
            found = &drive;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::Detach
//
////////////////////////////////////////////////////////////////////////////////

void DriveAssignment::Detach (Drive & drive)
{
    drive.computerId.clear();

    drive.position   = DrivePosition();
    drive.isDetected = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::UseComputer
//
//  Sets the computer's last connection time. Each detected position is
//  assigned the drive it had last time, or a new drive labeled by its
//  position. A drive of the computer that was not detected stays on the
//  computer, with isDetected false.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveAssignment::UseComputer (
    DiagnosticStore                     & store,
    const std::string                   & computerId,
    const std::string                   & now,
    const std::vector<DetectedPosition> & detected,
    ConnectionResult                    & outResult)
{
    HRESULT                 hr       = S_OK;
    Computer              * computer = store.FindComputer (computerId);
    DiagnosticCatalogData & catalog  = store.GetCatalog();
    ConnectionResult        result;
    bool                    isFound  = computer != nullptr;



    CBREx (isFound, kNotFound);

    computer->lastConnection = now;
    computer->lastSeen       = now;
    result.computerId        = computerId;

    for (Drive & drive : catalog.drives)
    {
        if (drive.computerId == computerId)
        {
            drive.isDetected = false;
        }
    }

    for (const DetectedPosition & each : detected)
    {
        Drive       * drive   = FindDriveAt (catalog, computerId, each.position);
        std::string   driveId;



        if (drive == nullptr)
        {
            driveId = store.AddDrive (GetPositionLabel (each.position), each.kind, each.position.kind == DrivePositionKind::BuiltIn);
            drive   = store.FindDrive (driveId);

            drive->computerId = computerId;
            drive->position   = each.position;

            result.newDriveIds.push_back (driveId);
        }
        else
        {
            driveId = drive->id;
        }

        drive->position.controller = each.position.controller;
        drive->isDetected          = true;

        result.driveIds.push_back (driveId);
    }

    outResult = std::move (result);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::Connect
//
//  Matches a connection to the computer of this model that connected last,
//  or creates one labeled with the model, then assigns the drives.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveAssignment::Connect (
    DiagnosticStore                     & store,
    const std::string                   & model,
    const std::string                   & now,
    const std::vector<DetectedPosition> & detected,
    ConnectionResult                    & outResult)
{
    HRESULT           hr         = S_OK;
    ConnectionResult  result;
    std::string       computerId = FindLastComputer (store.GetCatalog(), model);
    bool              isNew      = computerId.empty();



    if (isNew)
    {
        computerId = CreateComputer (store, model, model, detected);
    }

    hr = UseComputer (store, computerId, now, detected, result);
    CHR (hr);

    result.isNewComputer = isNew;
    outResult            = std::move (result);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::MoveDrive
//
//  Moves a drive to a position on a computer. A drive at the position
//  becomes not attached. A built-in drive does not move, and no other drive
//  moves to a built-in position.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveAssignment::MoveDrive (
    DiagnosticStore     & store,
    const std::string   & driveId,
    const std::string   & computerId,
    const DrivePosition & position)
{
    HRESULT                 hr            = S_OK;
    Drive                 * drive         = store.FindDrive (driveId);
    Computer              * computer      = store.FindComputer (computerId);
    DiagnosticCatalogData & catalog       = store.GetCatalog();
    Drive                 * occupant      = nullptr;
    bool                    isDetected    = false;
    bool                    driveFound    = drive != nullptr;
    bool                    computerFound = computer != nullptr;
    bool                    canMove       = false;
    bool                    isTargetOk    = position.kind != DrivePositionKind::BuiltIn;



    CBREx (driveFound,    kNotFound);
    CBREx (computerFound, kNotFound);

    canMove = !drive->isBuiltIn && IsSameKindOfComputer (*drive, *computer);
    CBREx (canMove,    kCannotMove);
    CBREx (isTargetOk, E_INVALIDARG);

    occupant = FindDriveAt (catalog, computerId, position);

    if (occupant == drive)
    {
        isDetected = drive->isDetected;
    }
    else if (occupant != nullptr)
    {
        isDetected = occupant->isDetected;

        Detach (*occupant);
    }

    drive->computerId  = computerId;
    drive->position    = position;
    drive->isDetected  = isDetected;

    if (computer->isEmulated.has_value())
    {
        drive->isEmulated = computer->isEmulated;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::MoveToNotAttached
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveAssignment::MoveToNotAttached (DiagnosticStore & store, const std::string & driveId)
{
    HRESULT  hr         = S_OK;
    Drive  * drive      = store.FindDrive (driveId);
    bool     driveFound = drive != nullptr;
    bool     canMove    = false;



    CBREx (driveFound, kNotFound);

    canMove = !drive->isBuiltIn;
    CBREx (canMove, kCannotMove);

    Detach (*drive);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::DoesKindFit
//
//  A built-in position fits only the computer's built-in drive, which is
//  checked by the caller. A Disk II fits a slot with a Disk II controller. A
//  5.25-inch drive fits any slot or the external position. A 3.5-inch drive
//  fits a slot with an IWM or the external position.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveAssignment::DoesKindFit (DriveKind kind, const DrivePosition & position)
{
    bool  isSlot     = position.kind == DrivePositionKind::Slot;
    bool  isExternal = position.kind == DrivePositionKind::External;
    bool  fits       = false;



    switch (kind)
    {
        case DriveKind::DiskII:
            fits = isSlot && position.controller == DriveController::DiskII;
            break;

        case DriveKind::Apple525:
            fits = isSlot || isExternal;
            break;

        case DriveKind::Unidisk35:
        case DriveKind::Apple35:
            fits = (isSlot && position.controller == DriveController::Iwm) || isExternal;
            break;

        case DriveKind::BuiltIn525:
            break;
    }

    return fits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::GetDrivesForPosition
//
//  The drives that can go at a position of a computer, each with where it is
//  now, in catalog order. The computer's built-in drive is the only one that
//  fits its built-in position. A drive from an emulator doesn't fit a real
//  Apple, nor the reverse.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveChoice> DriveAssignment::GetDrivesForPosition (const DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position)
{
    std::vector<DriveChoice>  choices;
    const Computer          * computer = nullptr;



    for (const Computer & each : catalog.computers)
    {
        computer = (each.id == computerId) ? &each : computer;
    }

    for (const Drive & drive : catalog.drives)
    {
        bool  fits = false;



        if (drive.isBuiltIn)
        {
            fits = position.kind == DrivePositionKind::BuiltIn && drive.computerId == computerId;
        }
        else
        {
            fits = DoesKindFit (drive.kind, position) && (computer == nullptr || IsSameKindOfComputer (drive, *computer));
        }

        if (fits)
        {
            DriveChoice  choice;



            choice.driveId    = drive.id;
            choice.label      = drive.label;
            choice.computerId = drive.computerId;
            choice.position   = drive.position;

            choices.push_back (std::move (choice));
        }
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::IsSameKindOfComputer
//
////////////////////////////////////////////////////////////////////////////////

bool DriveAssignment::IsSameKindOfComputer (const Drive & drive, const Computer & computer)
{
    return !drive.isEmulated.has_value() || drive.isEmulated == computer.isEmulated;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveAssignment::SetEmulated
//
////////////////////////////////////////////////////////////////////////////////

void DriveAssignment::SetEmulated (DiagnosticStore & store, const std::string & computerId, bool isEmulated)
{
    Computer  * computer = store.FindComputer (computerId);



    if (computer == nullptr)
    {
        return;
    }

    computer->isEmulated = isEmulated;

    for (Drive & drive : store.GetCatalog().drives)
    {
        if (drive.computerId == computerId)
        {
            drive.isEmulated = isEmulated;
        }
    }
}
