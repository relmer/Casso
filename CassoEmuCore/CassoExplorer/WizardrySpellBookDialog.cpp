#include "Pch.h"

#include "CassoExplorer/WizardrySpellBookDialog.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBookDialog::Show (HWND owner, const IDxuiTheme * theme, RosterEditSession & session, size_t edit)
{
    HRESULT                    hr        = S_OK;
    WizardrySpellBookDialog    dialog;
    DxuiWindow::CreateParams   params;
    uint64_t                   before    = session.GetEdit (edit).edited.spellsKnown;
    bool                       isChanged = false;
    bool                       isOk      = false;



    dialog.m_theme   = theme;
    dialog.m_session = &session;
    dialog.m_edit    = edit;
    dialog.m_known   = before;

    params.title                    = std::format (L"Spell book of {}", session.GetEdit (edit).edited.name);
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

    isOk = dialog.ShowModalDialog (IDOK) == IDOK;
    CBR (isOk);

    for (const WizardrySpell & spell : WizardrySpells::GetSpells (session.GetGame()))
    {
        bool  wasKnown = ((before >> spell.index) & 1) != 0;
        bool  isKnown  = ((dialog.m_known >> spell.index) & 1) != 0;

        if (wasKnown != isKnown)
        {
            session.SetSpellKnown (edit, spell.index, isKnown);
            isChanged = true;
        }
    }

Error:
    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::OnCreate()
{
    ExplorerTextStyles::Apply (m_prompt, ExplorerTextStyles::kFormLabel);
    m_prompt.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_prompt.SetText      (L"Check each known spell. Space checks or clears the selected spell.");

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetColumns             ({ DxuiListView::Column { L"Spell", 0 }, DxuiListView::Column { L"Meaning", 0 }, DxuiListView::Column { L"Kind", 0 },
                                     DxuiListView::Column { L"Level", 0 }, DxuiListView::Column { L"Roll", 0 }, DxuiListView::Column { L"Effect", 0 },
                                     DxuiListView::Column { L"Target", 0 }, DxuiListView::Column { L"Where", 0, true } });
    m_list.SetKeyboardColumnNav   (true);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOnCheckToggled      ([this] (int row)
    {
        if (row >= 0 && (size_t) row < m_rowSpells.size())
        {
            m_known ^= 1ull << m_rowSpells[(size_t) row];
            FillList();
        }
    });

    m_body = CreateDialogContent<AppleFilePropertiesPanel>();
    m_body->Init ({ { &m_prompt, {}, false, AppleFilePropertiesPanel::kRowHeightDip, true }, { nullptr, { { &m_list } }, true, s_kListDip, true } });
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    FillList();
    m_list.SetSelectedRow (0);
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::FillList
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    int                                           selected = m_list.GetSelectedRow();



    m_rowSpells.clear();

    for (const WizardrySpell & spell : WizardrySpells::GetSpells (m_session->GetGame()))
    {
        DxuiListView::Cell  name { spell.name };

        name.check = ((m_known >> spell.index) & 1) != 0 ? DxuiListView::Cell::Check::On : DxuiListView::Cell::Check::Off;

        rows.push_back ({ std::move (name), DxuiListView::Cell { spell.meaning }, DxuiListView::Cell { WizardrySpells::GetKindName (spell.isMage) },
                          DxuiListView::Cell { std::format (L"{}", spell.level) }, DxuiListView::Cell { spell.roll }, DxuiListView::Cell { spell.effect },
                          DxuiListView::Cell { spell.target }, DxuiListView::Cell { spell.where } });
        m_rowSpells.push_back (spell.index);
    }

    m_list.SetRows (std::move (rows));
    m_list.FitAllColumnsToContent();

    if (selected >= 0)
    {
        m_list.SetSelectedRow (selected);
    }

    Invalidate();
}
