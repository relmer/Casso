#include "Pch.h"

#include "CassoExplorer/WizardrySlotCopyDialog.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "CassoExplorer/WizardryJoinDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotCopyDialog::Show (HWND owner, const IDxuiTheme * theme, const WizardrySlotSession & session, int slot, int & outTarget)
{
    HRESULT                   hr       = S_OK;
    WizardrySlotCopyDialog    dialog;
    DxuiWindow::CreateParams  params;
    bool                      isChosen = false;



    dialog.m_theme   = theme;
    dialog.m_session = &session;
    dialog.m_slot    = slot;

    for (int target = 0; target < WizardrySaveSlot::kSlots; target++)
    {
        if (target != slot)
        {
            dialog.m_targets.push_back (target);
        }
    }

    params.title                    = std::format (L"Copy slot {}", slot + 1);
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { s_kWidthDip, s_kHeightDip };
    params.minSizeDip               = { s_kWidthDip, s_kHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);
    CHRA (hr);

    dialog.SetTheme (theme);

    isChosen = dialog.ShowModalDialog (IDOK) == IDOK;

    if (isChosen)
    {
        outTarget = dialog.m_targets[(size_t) dialog.m_row];
    }

Error:
    return isChosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::OnCreate
//
//  The first free slot is selected, or the first slot with none free.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotCopyDialog::OnCreate()
{
    auto  first = std::find_if (m_targets.begin(), m_targets.end(), [this] (int target) { return m_session->IsFree (target); });



    ExplorerTextStyles::Apply (m_heading, ExplorerTextStyles::kFormLabel);
    ExplorerTextStyles::Apply (m_note,    ExplorerTextStyles::kFormNote);

    m_heading.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_note.SetTextAlign    (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_heading.SetText      (L"Copy to:");

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetColumns             ({ DxuiListView::Column { L"Slot", s_kSlotDip }, DxuiListView::Column { L"Saved game", 0, true } });
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOutlineFocusedRow   (true);
    m_list.SetOnSelectionChanged  ([this] (int row) { SelectSlot (row); });

    m_body = CreateDialogContent<WizardryJoinPanel>();
    m_body->Init ({ &m_heading, &m_list, &m_note, nullptr });
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_body->SetOnListKey      ([this] (WPARAM vk) { return OnListKey (vk); });
    SetAccessKeys ({ { 'T', &m_list } });

    AddDialogButton (L"Copy",   IDOK)->SetOnClick ([this]() { Copy(); });
    AddDialogButton (L"Cancel", IDCANCEL);

    FillList();
    SelectSlot ((first == m_targets.end()) ? 0 : (int) (first - m_targets.begin()));
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::FillList
//
//  A free slot's row is in muted text after its number.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotCopyDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;



    for (int target : m_targets)
    {
        DxuiListView::Cell  name     { WizardrySlotSession::GetSlotName (target) };
        DxuiListView::Cell  contents { m_session->DescribeSlot (target) };

        contents.dim = m_session->IsFree (target);

        rows.push_back ({ std::move (name), std::move (contents) });
    }

    m_list.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::SelectSlot
//
//  A click on empty space in the list doesn't move the selection.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotCopyDialog::SelectSlot (int row)
{
    if (row >= 0 && (size_t) row < m_targets.size())
    {
        m_row = row;
    }

    m_list.SetSelectedRow (m_row);
    m_note.SetText        (m_session->GetCopyNote (m_targets[(size_t) m_row]));

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::OnListKey
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySlotCopyDialog::OnListKey (WPARAM vk)
{
    std::vector<bool>  isItem (m_targets.size(), true);
    int                row = WizardryListKeys::GetTargetRow (isItem, m_row, vk, m_list.GetVisibleRowCapacity());



    if (row < 0)
    {
        return false;
    }

    SelectSlot (row);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::Copy
//
//  A slot with a saved game is chosen only after the message box, where
//  Enter and Esc go back to the list.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotCopyDialog::Copy()
{
    std::wstring  question = m_session->GetCopyQuestion (m_slot, m_targets[(size_t) m_row]);
    int           choice   = IDOK;



    if (!question.empty())
    {
        choice = DxuiMessageBox (GetHwnd(), m_theme, question.c_str(), L"Edit saved games", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Replace", L"Cancel" });
    }

    if (choice == IDOK)
    {
        EndDialog (IDOK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog::Paint
//
//  The margins in the character editor's margin shade.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySlotCopyDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}
