#include "Pch.h"

#include "CassoExplorer/Window/DrivePage.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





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
    DxuiTextInput                    * input       = nullptr;



    m_info.clear();
    m_tiles.clear();
    m_buttons.clear();

    m_noTests = nullptr;

    if (drive == nullptr)
    {
        return;
    }

    computer    = drive->computerId.empty() ? nullptr : store.FindComputer (drive->computerId);
    isConnected = m_services.connections->GetConnectedComputerIds().contains (drive->computerId);

    m_model.Set (*drive, computer, isConnected, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>());

    input = m_panel->CreateChild<DxuiTextInput>();

    input->SetTheme        (m_host.GetTheme());
    input->SetHwnd         (m_host.GetHwnd());
    input->SetTextRenderer (m_host.GetTextRenderer());
    input->SetMaxLength    ((size_t) kMaxLabelLength);
    input->SetText         (TextEncoding::Utf8ToWide (m_model.GetLabel()));
    input->SetOnChange     ([this] (const std::wstring & text) { Rename (text); });

    m_info.push_back (InfoRow { CreateLabel (L"Label"), input });
    AddStop (*input);

    m_info.push_back (InfoRow { CreateLabel (L"Kind"),        CreateLabel (m_model.GetKindText()) });
    m_info.push_back (InfoRow { CreateLabel (L"Attached to"), CreateLabel (m_model.GetWhereText()) });
    m_info.push_back (InfoRow { CreateLabel (L"Last test"),   CreateLabel (m_model.GetLastTestText()) });

    if (!m_model.HasTests())
    {
        m_noTests = CreateLabel (m_model.GetNoTestsText(), DxuiTextRole::Muted);
        return;
    }

    for (const DriveCheckTile & tile : m_model.GetTiles())
    {
        TileControls  controls;



        controls.dot = CreateLabel (s_kpszBlackCircle);
        controls.dot->SetColor (DriveTestTreeModel::GetHealthArgb (tile.health));

        controls.name   = CreateLabel (tile.name);
        controls.status = CreateLabel (tile.healthText, DxuiTextRole::Muted);

        m_tiles.push_back (controls);
    }

    m_verified = InfoRow { CreateLabel (L"Verified"), CreateLabel (m_model.GetVerifiedText()) };

    for (const DriveActionButton & each : m_model.GetButtons())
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

        m_buttons.push_back (button);
        AddStop (*button);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceControls
//
//  The label, kind, place, and last test rows, then the tiles, the verified
//  row, and the commands in a row.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::PlaceControls (int left, int right, int top)
{
    int  gap       = ToPx (kRowGapDip);
    int  columnGap = ToPx (kColumnGapDip);
    int  rowH      = ToPx (kRowHeightDip);
    int  fieldLeft = left + ToPx (kCaptionWidthDip);
    int  x         = left;



    if (m_info.empty())
    {
        return;
    }

    for (size_t index = 0; index < m_info.size(); index++)
    {
        const InfoRow  & row     = m_info[index];
        bool             isBox   = dynamic_cast<DxuiTextInput *> (row.field) != nullptr;
        int              fieldR  = isBox ? (std::min) (right, fieldLeft + ToPx (kLabelWidthDip)) : right;



        //  The verified row comes after the tiles.
        if (index + 1 == m_info.size() && !m_tiles.empty())
        {
            top += ToPx (kSectionGapDip) - gap;

            for (const TileControls & tile : m_tiles)
            {
                x = left;

                m_panel->PlaceChild (*tile.dot,    RECT { x, top, x + ToPx (kDotWidthDip), top + rowH });
                x += ToPx (kDotWidthDip) + columnGap;

                m_panel->PlaceChild (*tile.name,   RECT { x, top, x + ToPx (kTileNameDip), top + rowH });
                x += ToPx (kTileNameDip) + columnGap;

                m_panel->PlaceChild (*tile.status, RECT { x, top, x + ToPx (kTileStatusDip), top + rowH });
                top += rowH + gap;
            }
        }

        m_panel->PlaceChild (*row.caption, RECT { left, top, fieldLeft, top + rowH });
        m_panel->PlaceChild (*row.field,   RECT { fieldLeft, top, fieldR, top + rowH });
        top += rowH + gap;
    }

    if (m_noTests != nullptr)
    {
        m_panel->PlaceChild (*m_noTests, RECT { left, top, right, top + rowH });
        return;
    }

    top += ToPx (kSectionGapDip) - gap;
    x    = left;

    for (DxuiButton * button : m_buttons)
    {
        m_panel->PlaceChild (*button, RECT { x, top, x + ToPx (kButtonWidthDip), top + rowH });
        x += ToPx (kButtonWidthDip) + columnGap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Rename
//
//  Each edit changes the label and saves it, and the window refreshes its
//  tree. The page is not rebuilt, since the text box has the focus.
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





