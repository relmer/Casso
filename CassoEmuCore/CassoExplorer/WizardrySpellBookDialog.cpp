#include "Pch.h"

#include "CassoExplorer/WizardrySpellBookDialog.h"
#include "CassoExplorer/WizardryCharacterDialog.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::Init
//
//  The Mage page's list comes before the Priest page's in Tab order.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookPanel::Init (const Parts & parts)
{
    m_parts = parts;

    for (DxuiLabel * label : { parts.prompt, parts.detail, parts.facts })
    {
        Adopt (*label);
    }

    for (const Page & page : parts.pages)
    {
        Adopt (*page.title);
        Adopt (*page.count);
        Adopt (*page.list);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::Layout
//
//  The line of advice, the card with its two equal pages, and the detail
//  under the card: the spell and its effect, wrapped, then its facts on the
//  last line.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  line     = scaler.ToPx (kLineDip);
    int  gap      = scaler.ToPx (kGapDip);
    int  hairline = (std::max) (1, scaler.ToPx (1));
    int  detail   = scaler.ToPx (kDetailLineDip);
    int  cardTop  = boundsPx.top + line + gap;
    int  cardEnd  = boundsPx.bottom - kDetailLines * detail - gap;
    int  middle   = (boundsPx.left + boundsPx.right) / 2;



    SetBounds (boundsPx);
    m_scaler  = scaler;
    m_card    = RECT { boundsPx.left, cardTop, boundsPx.right, cardEnd };
    m_divider = RECT { middle, cardTop, middle + hairline, cardEnd };

    m_parts.prompt->Layout (RECT { boundsPx.left, boundsPx.top, boundsPx.right, boundsPx.top + line }, scaler);
    m_parts.detail->Layout (RECT { boundsPx.left, cardEnd + gap, boundsPx.right, boundsPx.bottom - detail }, scaler);
    m_parts.facts->Layout  (RECT { boundsPx.left, boundsPx.bottom - detail, boundsPx.right, boundsPx.bottom }, scaler);

    LayoutPage (m_parts.pages[0], RECT { boundsPx.left, cardTop, middle, cardEnd }, scaler);
    LayoutPage (m_parts.pages[1], RECT { middle + hairline, cardTop, boundsPx.right, cardEnd }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::LayoutPage
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookPanel::LayoutPage (const Page & page, const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  pad    = scaler.ToPx (kPadDip);
    int  left   = boundsPx.left + pad;
    int  right  = boundsPx.right - pad;
    int  top    = boundsPx.top + pad;
    int  titleX = left + scaler.ToPx (kPageTitleDip);
    int  line   = scaler.ToPx (kLineDip);



    page.title->Layout (RECT { left, top, titleX, top + line }, scaler);
    page.count->Layout (RECT { titleX, top, right, top + line }, scaler);
    page.list->Layout  (RECT { left, top + line + scaler.ToPx (kGapDip), right, boundsPx.bottom - pad }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::Paint
//
//  The card in the list's surface color with the theme's border, and a
//  hairline between the pages. The rules under the level headings are drawn
//  after the lists, over their background.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float  x      = (float) m_card.left;
    float  y      = (float) m_card.top;
    float  width  = (float) (m_card.right - m_card.left);
    float  height = (float) (m_card.bottom - m_card.top);
    float  radius = m_scaler.ToPxf (kCardRadiusDip);



    painter.FillRoundedRect    (x, y, width, height, radius, WizardryCharacterPanel::GetInsetColor (theme));
    painter.OutlineRoundedRect (x, y, width, height, radius, (std::max) (1.0f, m_scaler.ToPxf (1.0f)), theme.Border());
    painter.FillRect ((float) m_divider.left, (float) m_divider.top, (float) (m_divider.right - m_divider.left), (float) (m_divider.bottom - m_divider.top), theme.Border());

    DxuiPanel::Paint (painter, text, theme);

    PaintHeadingRules (painter, theme, 0);
    PaintHeadingRules (painter, theme, 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::PaintHeadingRules
//
//  A hairline along the bottom of each level heading in view, across the
//  page up to its scroll bar. The rows' places are relative to the list's
//  top-left, and a row partly out of view is clipped at the list's bounds.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookPanel::PaintHeadingRules (IDxuiPainter & painter, const IDxuiTheme & theme, int page) const
{
    const DxuiListView  & list     = *m_parts.pages[page].list;
    RECT                  bounds   = list.GetBounds();
    int                   hairline = (std::max) (1, m_scaler.ToPx (1));



    painter.PushClipRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top));

    for (int row = 0; row < list.GetRowCount(); row++)
    {
        bool  isHeading = m_isItemRow && !m_isItemRow (page, row);
        RECT  cell      = {};

        if (!isHeading || !list.GetCellRectPx (row, 0, cell))
        {
            continue;
        }

        painter.FillRect ((float) (bounds.left + cell.left), (float) (bounds.top + cell.bottom - hairline), (float) (cell.right - cell.left), (float) hairline, theme.Border());
    }

    painter.PopClipRect();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::OnMouse
//
//  A list has the pointer while it drags, wherever the pointer goes; a
//  press in a list focuses it. A level heading is never pressed, hovered or
//  selected.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBookPanel::OnMouse (const DxuiMouseEvent & ev)
{
    POINT  point = { ev.positionDip.x, ev.positionDip.y };
    bool   taken = false;



    if (m_onMouse)
    {
        m_onMouse (ev);
    }

    for (int index = 0; index < 2; index++)
    {
        DxuiListView               * list   = m_parts.pages[index].list;
        RECT                         bounds = list->GetBounds();
        std::function<bool (int)>    isItem = [this, index] (int row) { return !m_isItemRow || m_isItemRow (index, row); };

        if (!list->IsInteracting() && !PtInRect (&bounds, point))
        {
            continue;
        }

        taken = WizardryCharacterPanel::IsHeadingPress (*list, ev, isItem) || list->AsControl().OnMouse (ev);

        if (list->GetHoveredRow() >= 0 && !isItem (list->GetHoveredRow()))
        {
            list->SetHoveredRow (-1);
        }

        if (taken && ev.kind == DxuiMouseEventKind::Down && m_onPressed)
        {
            m_onPressed (list);
        }

        return taken;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::OnDescendantKey
//
//  Left and Right move focus to the other page; the arrows, Home, End,
//  Page Up and Page Down move between the focused page's spells.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBookPanel::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isPlain = ev.kind == DxuiKeyEventKind::Down && !ev.alt && !ev.ctrl;
    bool  isArrow = isPlain && (ev.vk == VK_LEFT || ev.vk == VK_RIGHT);



    for (int page = 0; page < 2; page++)
    {
        if (isPlain && m_onListKey && m_parts.pages[page].list->IsListFocused() && WizardryListKeys::IsMoveKey (ev.vk))
        {
            return m_onListKey (page, ev.vk);
        }
    }

    if (!isArrow || !m_onPressed)
    {
        return false;
    }

    m_onPressed (m_parts.pages[(ev.vk == VK_LEFT) ? 0 : 1].list);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookPanel::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR WizardrySpellBookPanel::GetCursorForPoint (POINT clientPx) const
{
    for (const Page & page : m_parts.pages)
    {
        RECT  bounds = page.list->GetBounds();

        if (PtInRect (&bounds, clientPx))
        {
            return page.list->AsControl().GetCursorForPoint (clientPx);
        }
    }

    return DxuiPanel::GetCursorForPoint (clientPx);
}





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
    dialog.m_before  = before;

    params.title                    = std::format (L"{}'s spell book", session.GetEdit (edit).edited.name);
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { s_kWidthDip, s_kHeightDip };
    params.minSizeDip               = { s_kWidthDip, s_kHeightDip };
    params.resizable                = false;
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
    WizardrySpellBookPanel::Parts  parts;



    for (DxuiLabel * label : { &m_prompt, &m_facts, &m_titles[0], &m_titles[1], &m_counts[0], &m_counts[1] })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kPropertiesLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        label->SetElide     (DxuiElide::Tail);
    }

    for (DxuiLabel * title : { &m_titles[0], &m_titles[1] })
    {
        ExplorerTextStyles::Apply (*title, ExplorerTextStyles::kPropertiesName);
        title->SetFontSizeDip (s_kTitleFontDip);
    }

    m_titles[0].SetFontWeight (DxuiFontWeight::Normal);
    m_titles[1].SetFontWeight (DxuiFontWeight::Normal);
    m_prompt.SetText    (L"Study up, test on Thursday.");

    //  The detail's first lines wrap rather than end in an ellipsis.
    ExplorerTextStyles::Apply (m_detail, ExplorerTextStyles::kFormLabel);
    m_detail.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_titles[0].SetText (WizardrySpells::GetKindName (true));
    m_titles[1].SetText (WizardrySpells::GetKindName (false));

    SetUpList (m_lists[0], 0);
    SetUpList (m_lists[1], 1);

    parts = { &m_prompt, &m_detail, &m_facts, { { &m_titles[0], &m_counts[0], &m_lists[0] }, { &m_titles[1], &m_counts[1], &m_lists[1] } } };

    m_body = CreateDialogContent<WizardrySpellBookPanel>();
    m_body->Init (parts);
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_body->SetIsItemRow      ([this] (int page, int row) { return IsItemRow (page, row); });
    m_body->SetOnListKey      ([this] (int page, WPARAM vk) { return OnListKey (page, vk); });
    m_body->SetOnMouse        ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });

    m_tip.SetPopupHost (GetPopupHost());
    m_tip.SetTheme     (*m_theme);
    SetDialogTickIntervalMs (s_kTipTickMs);

    AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    FillPages();
    OnSelection (1, 1);
    OnSelection (0, 1);
    SetInitialFocus (&m_lists[0]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::SetUpList
//
//  One column across the page, with the check box, the spell, and its muted
//  meaning and effect. No column header.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::SetUpList (DxuiListView & list, int page)
{
    list.SetTheme               (m_theme);
    list.SetOwnerWindow         (GetHwnd());
    list.SetShowHeader          (false);
    list.SetColumns             ({ DxuiListView::Column { L"Spell", 0, true, DxuiTextHAlign::Left, true, false, false, DxuiElide::Tail } });
    list.SetAlwaysShowSelection (true);
    list.SetOutlineFocusedRow   (true);
    list.SetRowBackground       (WizardryCharacterPanel::GetInsetColor (*m_theme));
    list.SetOnSelectionChanged  ([this, page] (int row) { OnSelection (page, row); });
    list.SetOnCheckToggled      ([this, page] (int row) { OnToggle (page, row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::FillPages
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::FillPages()
{
    FillPage (0);
    FillPage (1);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::FillPage
//
//  A muted heading for each spell level with its casts, then the level's
//  spells. The casts are what OK writes: the record's while no check has
//  changed, and the game's formula once one has.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::FillPage (int page)
{
    const WizardryCharacter                       & c        = m_session->GetEdit (m_edit).edited;
    bool                                            isMage   = page == 0;
    WizardryLevelRules::SpellPoints                 mage     = {};
    WizardryLevelRules::SpellPoints                 priest   = {};
    std::vector<std::vector<DxuiListView::Cell>>    rows;
    std::vector<int>                              & spells   = m_rowSpells[page];
    int                                             known    = 0;
    int                                             total    = 0;



    WizardryLevelRules::GetSpellPoints (m_session->GetGame(), c.kind, c.level, m_known, mage, priest);
    spells.clear();

    for (int level = 1; level <= WizardryCharacter::kSpellLevels; level++)
    {
        size_t              at      = (size_t) level - 1;
        int                 most    = isMage ? mage[at] : priest[at];
        int                 current = (m_known == m_before) ? (isMage ? c.mageSp[at] : c.priestSp[at]) : most;
        DxuiListView::Cell  title   { WizardryCharacterText::GetLevelHeadingText (level, current, most) };

        title.dim = true;
        rows.push_back ({ title });
        spells.push_back (s_kNoSpell);

        for (const WizardrySpell & spell : WizardrySpells::GetSpells (m_session->GetGame()))
        {
            bool                isKnown = ((m_known >> spell.index) & 1) != 0;
            size_t              mutedAt = 0;
            DxuiListView::Cell  cell;

            if (spell.isMage != isMage || spell.level != level)
            {
                continue;
            }

            cell.text      = WizardryCharacterText::GetSpellRowText (spell.name, spell.meaning, spell.effect, mutedAt);
            cell.dimRanges = { { (int) mutedAt, (int) cell.text.size() } };
            cell.check     = isKnown ? DxuiListView::Cell::Check::On : DxuiListView::Cell::Check::Off;
            known         += isKnown ? 1 : 0;
            total++;

            rows.push_back ({ cell });
            spells.push_back (spell.index);
        }
    }

    m_counts[page].SetText (WizardryCharacterText::GetKnowsCountText (known, total));
    m_lists[page].SetRows (std::move (rows));

    if (m_rows[page] >= 0)
    {
        m_lists[page].SetSelectedRow (m_rows[page]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::OnSelection
//
//  A level heading can't be selected: the selection moves on to the next
//  spell in the direction it moved, or the other way at the end.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::OnSelection (int page, int row)
{
    const std::vector<int>  & spells = m_rowSpells[page];
    int                       count  = (int) spells.size();
    int                       step   = (row < m_rows[page]) ? -1 : 1;
    int                       next   = row;



    if (row < 0 || row >= count)
    {
        return;
    }

    for (int pass = 0; pass < 2 && (next < 0 || next >= count || spells[(size_t) next] == s_kNoSpell); pass++)
    {
        next = row;

        while (next >= 0 && next < count && spells[(size_t) next] == s_kNoSpell)
        {
            next += step;
        }

        step = -step;
    }

    if (next < 0 || next >= count)
    {
        return;
    }

    m_rows[page] = next;
    m_lists[page].SetSelectedRow (next);
    ShowDetail (spells[(size_t) next]);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::OnToggle
//
//  The page's count and the level's casts follow the check at once.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::OnToggle (int page, int row)
{
    if (row < 0 || (size_t) row >= m_rowSpells[page].size() || m_rowSpells[page][(size_t) row] == s_kNoSpell)
    {
        return;
    }

    m_known ^= 1ull << m_rowSpells[page][(size_t) row];
    FillPages();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::ShowDetail
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::ShowDetail (int spell)
{
    const WizardrySpell  * found = WizardrySpells::FindSpell (m_session->GetGame(), spell);



    if (found == nullptr)
    {
        return;
    }

    m_detail.SetText (WizardryCharacterText::GetSpellTitleLine (found->name, found->meaning) + L"\n" + found->effect);
    m_facts.SetText  (WizardryCharacterText::GetSpellFactsLine (found->isMage, found->level, found->where, found->target, found->roll));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::IsItemRow
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBookDialog::IsItemRow (int page, int row) const
{
    return row >= 0 && (size_t) row < m_rowSpells[page].size() && m_rowSpells[page][(size_t) row] != s_kNoSpell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::OnListKey
//
//  A key that moves in a page selects the spell it lands on.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBookDialog::OnListKey (int page, WPARAM vk)
{
    std::vector<bool>  isItem;
    int                row    = -1;



    for (int spell : m_rowSpells[page])
    {
        isItem.push_back (spell != s_kNoSpell);
    }

    row = WizardryListKeys::GetTargetRow (isItem, m_rows[page], vk, m_lists[page].GetVisibleRowCapacity());

    if (row < 0)
    {
        return false;
    }

    OnSelection (page, row);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::ShowTip
//
//  With the pointer over a row cut short, the tip has the whole row.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t       now  = (int64_t) GetTickCount64();
    POINT         pt   = { ev.positionDip.x, ev.positionDip.y };
    std::wstring  full;



    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return;
    }

    for (DxuiListView & list : m_lists)
    {
        RECT  bounds = list.GetBounds();
        RECT  cell   = {};
        int   x      = pt.x - bounds.left;
        int   y      = pt.y - bounds.top;
        int   row    = -1;

        if (!PtInRect (&bounds, pt) || !list.GetClippedCellText (x, y, full))
        {
            continue;
        }

        row = list.HitTestRow (x, y);

        if (row >= 0 && list.GetCellTextRectPx (row, 0, cell))
        {
            OffsetRect (&cell, bounds.left, bounds.top);
            m_tip.RequestShow (cell, full, now);
            return;
        }
    }

    m_tip.RequestHide (now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::OnDialogTick()
{
    m_tip.Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog::Paint
//
//  The margins around the card in the character editor's margin shade.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBookDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}





