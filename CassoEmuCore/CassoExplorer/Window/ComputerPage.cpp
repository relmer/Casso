#include "Pch.h"

#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::ComputerPage
//
////////////////////////////////////////////////////////////////////////////////

ComputerPage::ComputerPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::Open (const std::string & computerId)
{
    m_computerId = computerId;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::Refresh
//
//  The rebuild waits for ApplyPending, since the call may come from a
//  handler of one of the page's controls.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateControls
//
//  The model is set from the catalog first, so every rebuild reflects the
//  store.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateControls()
{
    std::string  link = m_services.connections->FindLinkOfComputer (m_computerId);



    m_info.clear();
    m_rows.clear();

    m_model.Set (m_services.store->GetCatalog(),
                 m_computerId,
                 link,
                 m_services.connections->GetPositionsOfComputer (m_computerId),
                 m_services.getRuns());

    if (!m_model.IsValid())
    {
        m_drivesHeading = nullptr;
        return;
    }

    CreateInfoRows();

    m_drivesHeading = CreateHeading (L"Drives");

    for (size_t index = 0; index < m_model.GetRows().size(); index++)
    {
        CreateDriveRow (m_model.GetRows()[index], index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateInfoRows
//
//  The label's text box, the model, the connection, the last seen time, and
//  the computer picker when the computer is connected.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateInfoRows()
{
    DxuiTextInput              * input  = m_panel->CreateChild<DxuiTextInput>();
    DxuiComboBox               * picker = nullptr;
    std::vector<std::wstring>    items;



    input->SetTheme        (m_host.GetTheme());
    input->SetHwnd         (m_host.GetHwnd());
    input->SetTextRenderer (m_host.GetTextRenderer());
    input->SetMaxLength    ((size_t) kMaxLabelLength);
    input->SetText         (TextEncoding::Utf8ToWide (m_model.GetLabel()));
    input->SetOnChange     ([this] (const std::wstring & text) { Rename (text); });

    m_info.push_back (InfoRow { CreateLabel (L"Label"), input });
    AddStop (*input);

    m_info.push_back (InfoRow { CreateLabel (L"Model"),      CreateLabel (m_model.GetModelText()) });
    m_info.push_back (InfoRow { CreateLabel (L"Connection"), CreateLabel (m_model.GetConnectionText()) });
    m_info.push_back (InfoRow { CreateLabel (L"Last seen"),  CreateLabel (m_model.GetLastSeenText()) });

    if (m_model.HasComputerPicker())
    {
        picker = m_panel->CreateChild<DxuiComboBox>();

        for (const ComputerOption & option : m_model.GetComputerOptions())
        {
            items.push_back (option.text);
        }

        picker->SetPopupHost   (m_host.GetPopupHost());
        picker->SetItems       (items);
        picker->SetPlaceholder (L"This is a different computer...");
        picker->SetSelected    (-1);
        picker->SetSelect      ([this] (int index) { PickComputer (index); });

        m_info.push_back (InfoRow { nullptr, picker });
        AddStop (*picker);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::CreateDriveRow
//
//  The position, a fixed text for a built-in drive or a drop-down for any
//  other, the kind, the health dot, and the last test date.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::CreateDriveRow (const ComputerDriveRow & row, size_t index)
{
    DriveRowControls            controls;
    DxuiComboBox              * combo = nullptr;
    std::vector<std::wstring>   items;



    controls.position = CreateLabel (row.positionText);

    if (row.isBuiltIn)
    {
        controls.drive = CreateLabel (row.builtInText);
    }
    else
    {
        combo = m_panel->CreateChild<DxuiComboBox>();

        for (const ComputerDriveOption & option : row.options)
        {
            items.push_back (option.text);
        }

        combo->SetPopupHost (m_host.GetPopupHost());
        combo->SetItems     (items);
        combo->SetSelected  (row.selectedIndex);
        combo->SetSelect    ([this, index] (int optionIndex) { PickDrive (index, optionIndex); });

        controls.drive = combo;

        AddStop (*combo);
    }

    controls.kind   = CreateLabel (row.kindText, DxuiTextRole::Muted);
    controls.health = CreateLabel (s_kpszBlackCircle);
    controls.health->SetColor (DriveTestTreeModel::GetHealthArgb (row.health));
    controls.lastTest = CreateLabel (row.lastTestText, DxuiTextRole::Muted);

    m_rows.push_back (controls);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PlaceControls (int left, int right, int top)
{
    int  gap       = ToPx (kRowGapDip);
    int  columnGap = ToPx (kColumnGapDip);
    int  rowH      = ToPx (kRowHeightDip);
    int  captionW  = ToPx (kCaptionWidthDip);
    int  fieldLeft = left + captionW;
    int  x         = 0;



    if (m_drivesHeading == nullptr)
    {
        return;
    }

    for (const InfoRow & row : m_info)
    {
        bool  isBox   = dynamic_cast<DxuiTextInput *> (row.field) != nullptr || dynamic_cast<DxuiComboBox *> (row.field) != nullptr;
        int   fieldR  = isBox ? (std::min) (right, fieldLeft + ToPx (kLabelWidthDip)) : right;
        int   boxLeft = (row.caption != nullptr) ? fieldLeft : left;



        if (row.caption != nullptr)
        {
            m_panel->PlaceChild (*row.caption, RECT { left, top, fieldLeft, top + rowH });
        }

        m_panel->PlaceChild (*row.field, RECT { boxLeft, top, fieldR, top + rowH });
        top += rowH + gap;
    }

    top += ToPx (kSectionGapDip) - gap;

    m_panel->PlaceChild (*m_drivesHeading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (const DriveRowControls & row : m_rows)
    {
        x = left;

        m_panel->PlaceChild (*row.position, RECT { x, top, x + ToPx (kPositionWidthDip), top + rowH });
        x += ToPx (kPositionWidthDip) + columnGap;

        m_panel->PlaceChild (*row.drive, RECT { x, top, x + ToPx (kDriveWidthDip), top + rowH });
        x += ToPx (kDriveWidthDip) + columnGap;

        m_panel->PlaceChild (*row.kind, RECT { x, top, x + ToPx (kKindWidthDip), top + rowH });
        x += ToPx (kKindWidthDip) + columnGap;

        m_panel->PlaceChild (*row.health, RECT { x, top, x + ToPx (kDotWidthDip), top + rowH });
        x += ToPx (kDotWidthDip) + columnGap;

        m_panel->PlaceChild (*row.lastTest, RECT { x, top, x + ToPx (kLastTestWidthDip), top + rowH });
        top += rowH + gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PickDrive
//
//  The change is saved, the page is rebuilt for the new places, and the
//  window refreshes its tree, selecting a drive that was just made.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PickDrive (size_t rowIndex, int optionIndex)
{
    HRESULT             hr        = S_OK;
    ComputerPickResult  result;
    bool                isValid   = rowIndex < m_model.GetRows().size();
    bool                hasOption = false;



    CBRA (isValid);

    hasOption = optionIndex >= 0 && optionIndex < (int) m_model.GetRows()[rowIndex].options.size();
    CBRA (hasOption);

    hr = ComputerPageModel::PickDrive (*m_services.store,
                                       m_computerId,
                                       m_model.GetRows()[rowIndex].position,
                                       m_model.GetRows()[rowIndex].options[(size_t) optionIndex],
                                       result);
    CHR (hr);

    if (result.isChanged)
    {
        hr = m_services.store->Save();
        CHR (hr);
    }

Error:
    RequestRebuild();

    if (SUCCEEDED (hr) && result.isChanged)
    {
        m_services.onChanged (m_model.GetRows()[rowIndex].options[(size_t) optionIndex].isNewDrive ? DriveTestTreeModel::MakeDriveNodeId (result.selectDriveId) : std::wstring());
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::PickComputer
//
//  The connection takes another computer, or a new one, and the window opens
//  that computer's page.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::PickComputer (int optionIndex)
{
    HRESULT      hr          = S_OK;
    std::string  link        = m_services.connections->FindLinkOfComputer (m_computerId);
    std::string  computerId;
    bool         hasOption   = optionIndex >= 0 && optionIndex < (int) m_model.GetComputerOptions().size();



    CBRA (hasOption);

    hr = ComputerPageModel::PickComputer (*m_services.connections,
                                          link,
                                          m_model.GetComputerOptions()[(size_t) optionIndex],
                                          m_services.getNow(),
                                          computerId);
    CHR (hr);

Error:
    RequestRebuild();

    if (SUCCEEDED (hr))
    {
        m_services.onChanged (DriveTestTreeModel::MakeComputerNodeId (computerId));
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPage::Rename
//
//  Each edit changes the label and saves it, and the window refreshes its
//  tree. The page is not rebuilt, since the text box has the focus.
//
////////////////////////////////////////////////////////////////////////////////

void ComputerPage::Rename (const std::wstring & label)
{
    HRESULT  hr = S_OK;



    hr = m_services.store->RenameComputer (m_computerId, TextEncoding::WideToUtf8 (label));
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    m_services.onChanged (std::wstring());

Error:
    return;
}





