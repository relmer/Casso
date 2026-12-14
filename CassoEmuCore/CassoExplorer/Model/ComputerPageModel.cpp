#include "Pch.h"

#include "CassoExplorer/Model/ComputerPageModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::Set
//
//  An unknown computer id makes the model invalid and empty.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPageModel::Set (
    const DiagnosticCatalogData         & catalog,
    const std::string                   & computerId,
    const std::string                   & connectedLink,
    const std::vector<DetectedPosition> & detected,
    const DriveRunsByDrive              & runs)
{
    const Computer  * found    = nullptr;
    std::wstring      lastSeen;



    *this = ComputerPageModel();

    for (const Computer & computer : catalog.computers)
    {
        found = (computer.id == computerId) ? &computer : found;
    }

    if (found == nullptr)
    {
        return;
    }

    lastSeen = DriveTestTreeModel::FormatTimestamp (found->lastSeen);

    m_isValid        = true;
    m_isConnected    = !connectedLink.empty();
    m_computerId     = found->id;
    m_label          = found->label;
    m_modelText      = TextEncoding::Utf8ToWide (found->model);
    m_connectionText = m_isConnected ? L"Connected through " + TextEncoding::Utf8ToWide (connectedLink) : std::wstring (L"Not connected");
    m_lastSeenText   = lastSeen.empty() ? std::wstring (L"Never") : lastSeen;

    AddRows (catalog, detected, runs);

    for (const std::string & otherId : DriveAssignment::GetComputersOfModel (catalog, found->model))
    {
        for (const Computer & computer : catalog.computers)
        {
            if (computer.id == otherId && otherId != computerId)
            {
                m_computerOptions.push_back (ComputerOption { otherId, DriveTestTreeModel::GetComputerText (computer), false });
            }
        }
    }

    m_computerOptions.push_back (ComputerOption { std::string(), kNewComputerText, true });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::AddRows
//
//  The reported positions first, then the positions of attached drives that
//  were not reported, each place once, in position order.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPageModel::AddRows (
    const DiagnosticCatalogData         & catalog,
    const std::vector<DetectedPosition> & detected,
    const DriveRunsByDrive              & runs)
{
    std::vector<DrivePosition>  places;



    for (const DetectedPosition & each : detected)
    {
        places.push_back (each.position);
    }

    for (const Drive & drive : catalog.drives)
    {
        bool  isListed = std::any_of (places.begin(), places.end(), [&drive] (const DrivePosition & place) { return DriveAssignment::IsSamePlace (place, drive.position); });



        if (drive.computerId == m_computerId && !isListed)
        {
            places.push_back (drive.position);
        }
    }

    std::stable_sort (places.begin(), places.end(), [] (const DrivePosition & a, const DrivePosition & b)
    {
        return DriveTestTreeModel::IsPositionBefore (a, b);
    });

    for (const DrivePosition & place : places)
    {
        ComputerDriveRow  row;
        const Drive     * current = nullptr;



        row.position     = place;
        row.positionText = TextEncoding::Utf8ToWide (DriveAssignment::GetPositionLabel (place));
        row.isBuiltIn    = place.kind == DrivePositionKind::BuiltIn;

        for (const Drive & drive : catalog.drives)
        {
            bool  isThere = drive.computerId == m_computerId && DriveAssignment::IsSamePlace (drive.position, place);



            current = (isThere && current == nullptr) ? &drive : current;
        }

        if (current != nullptr)
        {
            auto  found = runs.find (current->id);



            row.driveId      = current->id;
            row.kindText     = DriveTestTreeModel::GetKindName (current->kind);
            row.lastTestText = (found != runs.end()) ? DriveTestTreeModel::GetLastTestText (found->second) : std::wstring();
            row.health       = DriveTestTreeModel::GetDriveHealth (*current, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>());
        }

        row.lastTestText = row.lastTestText.empty() ? std::wstring (L"Never") : row.lastTestText;

        if (row.isBuiltIn)
        {
            row.builtInText = (current != nullptr) ? TextEncoding::Utf8ToWide (current->label) : std::wstring();
        }
        else
        {
            for (const DriveChoice & choice : DriveAssignment::GetDrivesForPosition (catalog, m_computerId, place))
            {
                row.selectedIndex = (current != nullptr && choice.driveId == current->id) ? (int) row.options.size() : row.selectedIndex;

                row.options.push_back (ComputerDriveOption { choice.driveId, GetDriveOptionText (catalog, choice), false });
            }

            row.options.push_back (ComputerDriveOption { std::string(), kNewDriveText, true });
        }

        m_rows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetDriveOptionText
//
//  The drive's label and its place: "Disk ][ from Doug (on Apple //e)" for a
//  drive on a computer, or "(not attached)".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ComputerPageModel::GetDriveOptionText (const DiagnosticCatalogData & catalog, const DriveChoice & choice)
{
    std::wstring  text = TextEncoding::Utf8ToWide (choice.label);
    std::wstring  place;



    for (const Computer & computer : catalog.computers)
    {
        if (!choice.computerId.empty() && computer.id == choice.computerId)
        {
            place = TextEncoding::Utf8ToWide (computer.label);
        }
    }

    return text + (place.empty() ? std::wstring (L" (not attached)") : L" (on " + place + L")");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetNewDriveKind
//
//  A Disk II controller has Disk II drives. Any other position has an Apple
//  5.25 drive.
//
////////////////////////////////////////////////////////////////////////////////

DriveKind ComputerPageModel::GetNewDriveKind (const DrivePosition & position)
{
    bool  isDiskII = position.kind == DrivePositionKind::Slot && position.controller == DriveController::DiskII;



    return isDiskII ? DriveKind::DiskII : DriveKind::Apple525;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::PickDrive
//
//  A new drive that cannot be moved to the position is deleted again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ComputerPageModel::PickDrive (
    DiagnosticStore           & store,
    const std::string         & computerId,
    const DrivePosition       & position,
    const ComputerDriveOption & option,
    ComputerPickResult        & outResult)
{
    HRESULT             hr         = S_OK;
    HRESULT             hrDelete   = S_OK;
    ComputerPickResult  result;
    std::string         driveId    = option.driveId;
    const Drive       * drive      = nullptr;
    bool                isThere    = false;
    bool                hasDrive   = false;



    outResult = ComputerPickResult();

    if (option.isNewDrive)
    {
        driveId = store.AddDrive (DriveAssignment::GetPositionLabel (position), GetNewDriveKind (position), false);
    }

    drive    = store.FindDrive (driveId);
    hasDrive = drive != nullptr;
    CBREx (hasDrive, E_INVALIDARG);

    isThere = !option.isNewDrive && drive->computerId == computerId && DriveAssignment::IsSamePlace (drive->position, position);

    if (!isThere)
    {
        hr = DriveAssignment::MoveDrive (store, driveId, computerId, position);
        CHR (hr);

        result.isChanged = true;
    }

    result.selectDriveId = driveId;
    outResult            = result;

Error:
    if (FAILED (hr) && option.isNewDrive && !driveId.empty())
    {
        hrDelete = store.DeleteDrive (driveId);
        IGNORE_RETURN_VALUE (hrDelete, S_OK);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::PickComputer
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ComputerPageModel::PickComputer (
    DriveTestConnections  & connections,
    const std::string     & link,
    const ComputerOption  & option,
    const std::string     & now,
    std::string           & outComputerId)
{
    HRESULT  hr = S_OK;



    if (option.isNewComputer)
    {
        hr = connections.CreateComputer (link, now, outComputerId);
        CHR (hr);
    }
    else
    {
        hr = connections.UseComputer (link, option.computerId, now);
        CHR (hr);

        outComputerId = option.computerId;
    }

Error:
    return hr;
}





