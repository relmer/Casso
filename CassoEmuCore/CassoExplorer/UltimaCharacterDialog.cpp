#include "Pch.h"

#include "CassoExplorer/UltimaCharacterDialog.h"
#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/UltimaCharacterText.h"
#include "CassoExplorer/Model/WizardryListKeys.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPanel::OnMouse
//
//  The inventory has the pointer while it drags, wherever the pointer goes.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT   bounds   = m_items != nullptr ? m_items->GetBounds() : RECT();
    POINT  point    = { ev.positionDip.x, ev.positionDip.y };
    bool   isInside = m_items != nullptr && (m_items->IsInteracting() || PtInRect (&bounds, point));



    if (isInside)
    {
        OnEveryMouse (ev);
        return m_items->OnMouse (ev);
    }

    if (m_items != nullptr)
    {
        m_items->ClearHover();
    }

    return CharacterPanel::OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, UltimaEditSession & session, IRosterWriteTarget & target,
                                  std::function<void()> onWritten)
{
    HRESULT                                  hr           = S_OK;
    std::unique_ptr<UltimaCharacterDialog>   dialog       = std::make_unique<UltimaCharacterDialog>();
    DxuiWindow::CreateParams                 params;
    SIZE                                     size         = { s_kWidthDip, s_kHeightDip };
    bool                                     hasCharacter = std::ranges::any_of (session.GetEntries(), [] (const UltimaEditSession::Entry & entry) { return entry.kind != UltimaEditSession::Entry::Kind::Party; });



    if (!hasCharacter)
    {
        return;
    }

    if (!session.HasParty())
    {
        size = { s_kSingleWidthDip, s_kSingleHeightDip };
    }

    dialog->m_theme   = theme;
    dialog->m_session = &session;
    dialog->m_target  = &target;
    dialog->m_onWritten = std::move (onWritten);

    params.title                    = title;
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = size;
    params.minSizeDip               = size;
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog->Create (params);

    if (FAILED (hr))
    {
        return;
    }

    dialog->SetTheme (theme);

    dialog->ShowModalDialog (IDOK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnCreate()
{
    CharacterPanel::Parts  parts;
    UltimaPageHost         host = { m_theme, GetHwnd(), GetTextRenderer(), GetPopupHost(), [this] (IDxuiControl * control) { FocusControl (control); }, [this]() { OnChanged(); } };



    CreateList();
    FillList();
    m_current = GetFirstEntry();
    m_character.Create (host, *m_session, m_current);
    m_page = &m_character;

    if (m_session->HasParty())
    {
        m_party.Create    (host, *m_session, 0);
        m_party.SetOnPage ([this]() { ShowPage (m_party); OnChanged(); });
    }

    parts      = m_page->GetParts();
    parts.list = m_session->HasParty() ? &m_list : nullptr;

    m_body = CreateDialogContent<UltimaCharacterPanel>();
    m_body->Init (parts);
    m_body->SetItemList       (m_page->GetItemList());
    m_body->SetOnChildPressed (host.focus);
    m_body->SetOnMouse        ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });
    m_body->SetIsItemRow      ([this] (int row) { return row >= 0 && (size_t) row < m_rowEntries.size() && m_rowEntries[(size_t) row].has_value(); });
    m_body->SetOnListKey      ([this] (WPARAM vk) { return OnListKey (vk); });
    m_body->SetTextRenderer   (GetTextRenderer());

    m_tip.SetPopupHost (GetPopupHost());
    m_tip.SetTheme     (*m_theme);
    SetDialogTickIntervalMs (s_kTipTickMs);

    m_undo = AddDialogButton (L"Undo changes", 0, DxuiButtonRow::Anchor::Left);
    m_undo->SetOnClick ([this]() { Undo(); });

    m_ok = AddDialogButton (L"OK", IDOK);
    m_ok->SetOnClick ([this]() { if (Commit()) { EndDialog (IDOK); m_onWritten(); } });
    AddDialogButton (L"Cancel", IDCANCEL)->SetOnClick ([this]() { Cancel(); });

    SetKeys();
    SelectEntry (m_current);
    SetInitialFocus (GetFirstControl());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::GetFirstControl
//
//  The list, or the page's first control in a game with no list.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * UltimaCharacterDialog::GetFirstControl()
{
    std::vector<IDxuiControl *>  order = m_page->GetTabOrder();
    IDxuiControl               * first = &m_list;



    if (!m_session->HasParty() && !order.empty())
    {
        first = order.front();
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::CreateList
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::CreateList()
{
    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOutlineFocusedRow   (true);
    m_list.SetRowBackground       (CharacterPanel::GetInsetColor (*m_theme));
    m_list.SetColumns             ({ DxuiListView::Column { L"Character", 0, true } });
    m_list.SetShowHeader          (false);
    m_list.SetOnSelectionChanged  ([this] (int row) { OnListSelection (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::SetKeys
//
//  The list, then the page's controls in its order. The dialog's buttons are
//  next, in their row's order.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::SetKeys()
{
    std::vector<std::pair<WPARAM, IDxuiControl *>>  keys  = m_page->GetAccessKeys();
    int                                             index = 1;



    m_list.SetTabIndex (0);

    for (IDxuiControl * control : m_page->GetTabOrder())
    {
        control->SetTabIndex (index++);
    }

    if (m_session->HasParty())
    {
        keys.push_back ({ 'N', &m_list });
    }

    keys.push_back ({ 'U', m_undo });

    SetAccessKeys (std::move (keys));
    SetGroupKeys  (m_page->GetGroupKeys());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::FillList
//
//  The party, the members in party order, then the other characters, under
//  headings.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::FillList()
{
    using Kind = UltimaEditSession::Entry::Kind;

    std::vector<std::vector<DxuiListView::Cell>>  rows;
    const std::vector<UltimaEditSession::Entry> & entries  = m_session->GetEntries();
    std::vector<size_t>                           others;



    m_rowEntries.clear();

    for (size_t i = 0; i < entries.size(); i++)
    {
        if (entries[i].kind == Kind::Other)
        {
            others.push_back (i);
        }
    }

    if (m_session->HasParty())
    {
        size_t              mutedAt = 0;
        DxuiListView::Cell  cell;

        cell.text      = UltimaCharacterText::GetPartyRow (m_session->CountMembers(), mutedAt);
        cell.treeDepth = 0;
        cell.dimRanges = { { (int) mutedAt, (int) cell.text.size() } };
        rows.push_back ({ cell });
        m_rowEntries.push_back (0);
    }

    for (const auto & [heading, group] : { std::pair { L"In the party", &m_session->GetMembers() }, std::pair { L"Not in the party", (const std::vector<size_t> *) &others } })
    {
        DxuiListView::Cell  title { heading };

        if (group->empty())
        {
            continue;
        }

        title.dim = true;
        rows.push_back ({ title });
        m_rowEntries.push_back (std::nullopt);

        for (size_t i : *group)
        {
            size_t              mutedAt = 0;
            DxuiListView::Cell  cell;

            cell.text      = UltimaCharacterText::GetListRow (m_session->GetName (i), entries[i].className, m_session->GetLevel (i), mutedAt);
            cell.treeDepth = 0;
            cell.dimRanges = { { (int) mutedAt, (int) cell.text.size() } };
            rows.push_back ({ cell });
            m_rowEntries.push_back (i);
        }
    }

    m_list.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::RefreshList
//
//  The list filled again, as after an edit of the name, or a change of the
//  members, which moves the selected row.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::RefreshList()
{
    FillList();
    m_listRow = (int) (std::ranges::find (m_rowEntries, std::optional<size_t> (m_current)) - m_rowEntries.begin());
    m_list.SetSelectedRow (m_listRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::GetIsItem
//
//  A flag for each row, set for one that isn't a heading.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<bool> UltimaCharacterDialog::GetIsItem() const
{
    std::vector<bool>  isItem;



    for (const std::optional<size_t> & entry : m_rowEntries)
    {
        isItem.push_back (entry.has_value());
    }

    return isItem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::GetItemRow
//
//  The entry at `row`, or for a heading, the next entry in the direction the
//  selection moved. With no entry there, or no row, it is the current one.
//
////////////////////////////////////////////////////////////////////////////////

int UltimaCharacterDialog::GetItemRow (int row) const
{
    int  step = row < m_listRow ? -1 : 1;
    int  next = row;



    while (next >= 0 && (size_t) next < m_rowEntries.size() && !m_rowEntries[(size_t) next].has_value())
    {
        next += step;
    }

    return next >= 0 && (size_t) next < m_rowEntries.size() ? next : m_listRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnListSelection
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnListSelection (int row)
{
    int  next = GetItemRow (row);



    m_list.SetSelectedRow (next);

    if (next != m_listRow)
    {
        SelectEntry (*m_rowEntries[(size_t) next]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::SelectEntry
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::SelectEntry (size_t entry)
{
    auto           row  = std::ranges::find (m_rowEntries, std::optional<size_t> (entry));
    IUltimaPage  & page = m_session->GetEntries()[entry].kind == UltimaEditSession::Entry::Kind::Party ? (IUltimaPage &) m_party : m_character;



    if (row == m_rowEntries.end())
    {
        return;
    }

    m_current = entry;
    m_listRow = (int) (row - m_rowEntries.begin());
    m_list.SetSelectedRow (m_listRow);

    page.Load (entry);

    if (&page != m_page)
    {
        ShowPage (page);
    }

    OnChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::ShowPage
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::ShowPage (IUltimaPage & page)
{
    m_page = &page;
    m_body->SetParts    (page.GetParts());
    m_body->SetItemList (page.GetItemList());
    SetKeys();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::GetFirstEntry
//
//  The first member, or with no member, the first character.
//
////////////////////////////////////////////////////////////////////////////////

size_t UltimaCharacterDialog::GetFirstEntry() const
{
    const std::vector<UltimaEditSession::Entry> & entries = m_session->GetEntries();
    size_t                                        first   = 0;



    while (first + 1 < entries.size() && entries[first].kind == UltimaEditSession::Entry::Kind::Party)
    {
        first++;
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnListKey
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::OnListKey (WPARAM vk)
{
    int  row = WizardryListKeys::GetTargetRow (GetIsItem(), m_listRow, vk, m_list.GetVisibleRowCapacity());



    if (row >= 0 && row != m_listRow)
    {
        SelectEntry (*m_rowEntries[(size_t) row]);
    }

    return row >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnChanged
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnChanged()
{
    m_page->Refresh();
    RefreshList();
    m_undo->SetEnabled (m_session->IsChanged (m_current));
    m_ok->SetEnabled   (m_session->CanCommit());

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Relayout()
{
    const DxuiDpiScaler  * scaler = GetScaler();



    if (scaler != nullptr)
    {
        Layout (GetBounds(), *scaler);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::ShowTip
//
//  The page has the text.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t       now    = (int64_t) GetTickCount64();
    POINT         point  = { ev.positionDip.x, ev.positionDip.y };
    RECT          bounds = {};
    std::wstring  text;



    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return;
    }

    if (m_page->TryGetTip (point, bounds, text))
    {
        m_tip.RequestShow (bounds, text, now);
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::OnDialogTick()
{
    m_tip.Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Paint
//
//  The margins around the card in a shade apart from the card's fill.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Commit
//
//  False, after a message box, when nothing could be written.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaCharacterDialog::Commit()
{
    IRosterWriteTarget::Outcome  outcome;



    if (!m_session->CanCommit())
    {
        return false;
    }

    outcome = m_session->Commit (*m_target);

    if (!outcome.succeeded)
    {
        DxuiMessageBox (GetHwnd(), m_theme, outcome.message.c_str(), L"Edit characters", MB_OK | MB_ICONWARNING);
    }

    return outcome.succeeded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Undo
//
//  The button is disabled after it, so the first control has the focus.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Undo()
{
    m_session->UndoChanges (m_current);
    SelectEntry (m_current);
    FocusControl (GetFirstControl());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog::Cancel
//
//  Cancel, Esc and the close box. Unsaved changes are discarded only after
//  the message box, where Enter and Esc go back to the editor.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaCharacterDialog::Cancel()
{
    std::wstring  question = m_session->GetDiscardQuestion();
    int           choice   = IDOK;



    if (!question.empty())
    {
        choice = DxuiMessageBox (GetHwnd(), m_theme, question.c_str(), L"Edit characters", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Discard", L"Keep editing" });
    }

    if (choice == IDOK)
    {
        EndDialog (IDCANCEL);
    }
}
