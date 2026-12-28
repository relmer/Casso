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



    *this = ComputerPageModel();

    for (const Computer & computer : catalog.computers)
    {
        found = (computer.id == computerId) ? &computer : found;
    }

    if (found == nullptr)
    {
        return;
    }

    m_isValid        = true;
    m_isConnected    = !connectedLink.empty();
    m_computerId     = found->id;
    m_label          = found->label;
    m_modelText      = TextEncoding::Utf8ToWide (found->model);
    m_connectionText = m_isConnected ? L"Connected through " + TextEncoding::Utf8ToWide (connectedLink) : std::wstring (L"Not connected");

    AddRows (catalog, detected, runs);
    BuildHeader();
    BuildStatus();

    for (const std::string & otherId : DriveAssignment::GetComputersOfModel (catalog, found->model))
    {
        for (const Computer & computer : catalog.computers)
        {
            if (computer.id == otherId && otherId != computerId)
            {
                m_computerOptions.push_back (ComputerOption { otherId, GetComputerOptionText (computer), false });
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
    const DiskDiagnosis         diagnosis = DiskDiagnosis::Build (runs, catalog);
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
            row.lastTestText = (found != runs.end()) ? DriveTestTreeModel::GetLastTestText (found->second) : std::wstring();
            row.health       = DriveTestTreeModel::GetDriveHealth (*current, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>(), diagnosis);
        }

        row.healthText   = DriveTestTreeModel::GetHealthText (row.health);

        row.lastTestText = row.lastTestText.empty() ? std::wstring (L"Never") : row.lastTestText;

        if (row.isBuiltIn)
        {
            row.builtInText = (current != nullptr) ? TextEncoding::Utf8ToWide (current->label) : std::wstring();
        }
        else
        {
            row.options = GetDriveOptions (catalog, m_computerId, place);

            for (size_t index = 0; index < row.options.size(); index++)
            {
                row.selectedIndex = (current != nullptr && row.options[index].driveId == current->id) ? (int) index : row.selectedIndex;
            }
        }

        m_rows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::BuildHeader
//
//  The label, then the model and the connection, with a link to pick another
//  computer while the computer is connected.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPageModel::BuildHeader()
{
    m_header          = DriveHeaderModel();
    m_header.title    = TextEncoding::Utf8ToWide (m_label);

    if (!m_modelText.empty())
    {
        m_header.parts.push_back (m_modelText);
    }

    m_header.parts.push_back (m_connectionText);

    if (HasComputerPicker())
    {
        m_header.linkText = kNotThisText;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::BuildStatus
//
//  The drives that have a row are counted: good ones, and ones that need a
//  look. The dot is the worst health of them.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPageModel::BuildStatus()
{
    size_t                    good      = 0;
    size_t                    attention = 0;
    std::vector<DriveHealth>  healths;



    for (const ComputerDriveRow & row : m_rows)
    {
        good      += (row.health == DriveHealth::Good) ? 1 : 0;
        attention += (row.health == DriveHealth::Warning || row.health == DriveHealth::Bad) ? 1 : 0;

        healths.push_back (row.health);
    }

    m_statusText   = GetStatusText (good, attention);
    m_statusHealth = DriveTestTreeModel::GetWorstHealth (healths);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetStatusText
//
//  "1 drive healthy, 1 needs a look", "2 drives need a look", or "No drives
//  tested yet".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ComputerPageModel::GetStatusText (size_t goodCount, size_t attentionCount)
{
    std::wstring  good      = std::to_wstring (goodCount) + ((goodCount == 1) ? L" drive healthy" : L" drives healthy");
    std::wstring  attention = std::to_wstring (attentionCount) + ((attentionCount == 1) ? L" needs a look" : L" need a look");
    std::wstring  only      = std::to_wstring (attentionCount) + ((attentionCount == 1) ? L" drive needs a look" : L" drives need a look");
    std::wstring  text      = L"No drives tested yet";



    if (goodCount > 0 && attentionCount > 0)
    {
        text = good + L", " + attention;
    }
    else if (goodCount > 0)
    {
        text = good;
    }
    else if (attentionCount > 0)
    {
        text = only;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetComputerOptionText
//
//  The label, and the model in parentheses when the label is something else.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ComputerPageModel::GetComputerOptionText (const Computer & computer)
{
    std::wstring  label  = TextEncoding::Utf8ToWide (computer.label);
    std::wstring  model  = TextEncoding::Utf8ToWide (computer.model);
    bool          isSame = model.empty() || model == label;



    return isSame ? label : label + L" (" + model + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetDrivesHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ComputerPageModel::GetDrivesHeadingText()
{
    return L"Drives";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetColumnHeadings
//
//  The headings of the table's columns, in order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> ComputerPageModel::GetColumnHeadings()
{
    return { L"Position", L"Drive", L"Health", L"Last test" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel::GetDriveOptions
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ComputerDriveOption> ComputerPageModel::GetDriveOptions (const DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position)
{
    std::vector<ComputerDriveOption>  options;



    for (const DriveChoice & choice : DriveAssignment::GetDrivesForPosition (catalog, computerId, position))
    {
        options.push_back (ComputerDriveOption { choice.driveId, GetDriveOptionText (catalog, choice), false });
    }

    options.push_back (ComputerDriveOption { std::string(), kNewDriveText, true });

    return options;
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





