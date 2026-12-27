#include "Pch.h"

#include "CassoExplorer/Window/DrivePage.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::DrivePage
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::DrivePage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Open
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::Open (const std::string & driveId)
{
    m_driveId = driveId;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateControls
//
//  The model is set from the catalog first. The drive's commands are enabled
//  while the drive is detected on a connected computer.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::CreateControls()
{
    DiagnosticStore                  & store       = *m_services.store;
    const Drive                      * drive       = store.FindDrive (m_driveId);
    const Computer                   * computer    = nullptr;
    bool                               isConnected = false;
    const DriveRunsByDrive           & runs        = m_services.getRuns();
    auto                               found       = runs.find (m_driveId);
    DiskDiagnosis                      diagnosis;



    m_tiles.clear();
    m_groups.clear();

    m_suiteButton     = nullptr;
    m_quickButton     = nullptr;
    m_noTests         = nullptr;
    m_missing         = nullptr;
    m_diagnosis       = nullptr;

    if (drive == nullptr)
    {
        return;
    }

    diagnosis   = DiskDiagnosis::Build (runs, store.GetCatalog());
    computer    = drive->computerId.empty() ? nullptr : store.FindComputer (drive->computerId);
    isConnected = m_services.connections->GetConnectedComputerIds().contains (drive->computerId);

    m_model.Set (*drive, computer, isConnected, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>(), m_services.getRunState (m_driveId), diagnosis);
    m_model.SetDiagnosis (store.GetCatalog(), diagnosis);

    CreateHeader (m_model.GetHeader(), [this] (const std::wstring & label) { Rename (label); }, nullptr);

    if (!m_model.HasTests())
    {
        m_noTests = CreateLabel (m_model.GetNoTestsText(), DxuiTextRole::Muted);
        return;
    }

    if (!m_model.GetDiagnosisText().empty())
    {
        m_diagnosis = CreateLabel (m_model.GetDiagnosisText());
    }

    if (!m_model.GetMissingText().empty())
    {
        m_missing = CreateLabel (m_model.GetMissingText(), DxuiTextRole::Muted);
    }

    for (const DriveCheckTile & tile : m_model.GetTiles())
    {
        DriveTestTile  * control = m_panel->CreateChild<DriveTestTile>();



        control->Set (tile.name, tile.detailText, tile.health);

        m_tiles.push_back (control);
    }

    for (const DriveActionButton & each : m_model.GetButtons())
    {
        if (each.action == DriveAction::FullSuite)
        {
            m_suiteButton = CreateActionButton (each);
            m_suiteLabel  = each.label;

            m_suiteButton->SetVariant (DxuiButton::Variant::Primary);
        }

        if (each.action == DriveAction::QuickSuite)
        {
            m_quickButton = CreateActionButton (each);
            m_quickLabel  = each.label;
        }
    }

    m_groups.push_back (CreateGroup (DrivePageModel::GetSingleTestsHeadingText(), false));
    m_groups.push_back (CreateGroup (DrivePageModel::GetDiskTestsHeadingText(),   true));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateGroup
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::Group DrivePage::CreateGroup (const std::wstring & heading, bool isDiskTests)
{
    Group  group;



    group.heading = CreateSectionHeading (heading);

    for (const DriveActionButton & each : m_model.GetButtons())
    {
        bool  isSuite = each.action == DriveAction::FullSuite || each.action == DriveAction::QuickSuite;

        if (!isSuite && each.isDiskTest == isDiskTests)
        {
            group.buttons.push_back (CreateActionButton (each));
            group.labels.push_back  (each.label);
        }
    }

    return group;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateActionButton
//
//  A button that calls the action handler with the command, and is a stop.
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * DrivePage::CreateActionButton (const DriveActionButton & each)
{
    DxuiButton  * button = m_panel->CreateChild<DxuiButton> (each.label);
    DriveAction   action = each.action;



    button->SetEnabled (each.isEnabled);
    button->SetOnClick ([this, action]()
    {
        if (m_onAction)
        {
            m_onAction (action);
        }
    });

    AddStop (*button);

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceControls
//
//  The header, the tiles in two columns, and the groups of buttons. A drive
//  with no tests has the note under the header.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::PlaceControls (int left, int right, int top)
{
    int  tileGap   = ToPx (kTileGapDip);
    int  rowH      = ToPx (kRowHeightDip);
    int  tileH     = ToPx (DriveTestTile::kHeightDip);
    int  tileW     = (std::max) (0, (right - left - tileGap) / kTileColumns);
    int  buttonW   = 0;
    int  quickL    = 0;
    int  textH     = 0;



    if (m_noTests == nullptr && m_groups.empty())
    {
        return;
    }

    top = PlaceHeader (left, right, top) + ToPx (kSectionGapDip);

    if (m_noTests != nullptr)
    {
        m_panel->PlaceChild (*m_noTests, RECT { left, top, right, top + rowH });
        return;
    }

    for (DxuiLabel * label : { m_diagnosis, m_missing })
    {
        if (label != nullptr)
        {
            textH = GetTextHeightPx (*label, right - left);

            m_panel->PlaceChild (*label, RECT { left, top, right, top + textH });
            top += textH + ToPx (kSectionGapDip);
        }
    }

    for (size_t index = 0; index < m_tiles.size(); index++)
    {
        int  column = (int) index % kTileColumns;
        int  row    = (int) index / kTileColumns;
        int  tileX  = left + column * (tileW + tileGap);
        int  tileY  = top + row * (tileH + tileGap);



        m_panel->PlaceChild (*m_tiles[index], RECT { tileX, tileY, tileX + tileW, tileY + tileH });
    }

    top += ((int) (m_tiles.size() + kTileColumns - 1) / kTileColumns) * (tileH + tileGap) - tileGap + ToPx (kSectionGapDip);

    if (m_suiteButton != nullptr && m_quickButton != nullptr)
    {
        buttonW = GetButtonWidthPx (m_suiteLabel);
        quickL  = left + buttonW + ToPx (kButtonGapDip);

        m_panel->PlaceChild (*m_suiteButton, RECT { left, top, left + buttonW, top + rowH });
        m_panel->PlaceChild (*m_quickButton, RECT { quickL, top, quickL + GetButtonWidthPx (m_quickLabel), top + rowH });
        top += rowH + ToPx (kSectionGapDip);
    }

    for (const Group & group : m_groups)
    {
        top = PlaceGroup (group, left, right, top) + ToPx (kSectionGapDip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceGroup
//
//  The buttons are in a row that wraps at the right edge. Returns the bottom of
//  the last row.
//
////////////////////////////////////////////////////////////////////////////////

int DrivePage::PlaceGroup (const Group & group, int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  x       = left;
    int  buttonW = 0;



    m_panel->PlaceChild (*group.heading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (size_t index = 0; index < group.buttons.size(); index++)
    {
        buttonW = GetButtonWidthPx (group.labels[index]);

        if (x > left && x + buttonW > right)
        {
            x    = left;
            top += rowH + gap;
        }

        m_panel->PlaceChild (*group.buttons[index], RECT { x, top, x + buttonW, top + rowH });
        x += buttonW + ToPx (kButtonGapDip);
    }

    return top + rowH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Rename
//
//  The label is changed and saved when a rename ends, and the window
//  refreshes its tree.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::Rename (const std::wstring & label)
{
    HRESULT  hr = S_OK;



    hr = m_services.store->RenameDrive (m_driveId, TextEncoding::WideToUtf8 (label));
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    m_services.onChanged (std::wstring());

Error:
    return;
}





