#include "Pch.h"

#include "CassoExplorer/WizardryJoinDialog.h"
#include "CassoExplorer/Model/WizardryListKeys.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::Init (const Parts & parts)
{
    m_parts = parts;

    Adopt (*parts.heading);
    Adopt (*parts.list);
    Adopt (*parts.reason);

    if (parts.noMap != nullptr)
    {
        Adopt (*parts.noMap);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::SetMap
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::SetMap (Paragraph && map)
{
    m_picture        = DxuiTextPicture();
    m_picture.bgra   = std::move (map.picture);
    m_picture.width  = map.width;
    m_picture.height = map.height;
    m_picture.pingX  = map.pingX;
    m_picture.pingY  = map.pingY;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::TickPing
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::TickPing (int64_t nowMs)
{
    return m_ping.TickPing (nowMs, m_picture.pingX >= 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  line      = scaler.ToPx (kLineDip);
    int  listRight = (m_parts.noMap != nullptr) ? (int) boundsPx.left + scaler.ToPx (kListWidthDip) : (int) boundsPx.right;
    int  listEnd   = boundsPx.bottom - scaler.ToPx (kReasonDip);



    SetBounds (boundsPx);
    m_scaler   = scaler;
    m_mapPlace = RECT { listRight + scaler.ToPx (kGapDip), boundsPx.top, boundsPx.right, boundsPx.bottom };

    m_parts.heading->Layout (RECT { boundsPx.left, boundsPx.top, listRight, boundsPx.top + line }, scaler);
    m_parts.list->Layout    (RECT { boundsPx.left, boundsPx.top + line, listRight, listEnd }, scaler);
    m_parts.reason->Layout  (RECT { boundsPx.left, listEnd, listRight, boundsPx.bottom }, scaler);

    if (m_parts.noMap != nullptr)
    {
        m_parts.noMap->Layout (m_mapPlace, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::Paint
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiPanel::Paint (painter, text, theme);

    PaintMap (text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::PaintMap
//
//  The picture as the preview pane draws one, in the middle of its place and
//  small enough for its width and height, and the ping over it.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::PaintMap (IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    HRESULT  hr     = S_OK;
    float    place  = (float) (m_mapPlace.right - m_mapPlace.left);
    float    room   = (float) (m_mapPlace.bottom - m_mapPlace.top);
    float    width  = place;
    float    scale  = 0.0f;
    float    left   = 0.0f;
    float    top    = 0.0f;



    if (m_picture.bgra.empty() || place <= 0.0f || room <= 0.0f)
    {
        return;
    }

    width = (std::min) (place, room * (float) m_picture.width / (float) m_picture.height);
    scale = DxuiTextPictures::GetPictureScale (m_picture, width, m_scaler.ToPxf (1.0f));
    left  = (float) m_mapPlace.left + (place - (float) m_picture.width * scale) / 2.0f;
    top   = (float) m_mapPlace.top + (room - (float) m_picture.height * scale) / 2.0f;

    DxuiTextPictures::PaintPicture (text, m_picture, left, top, width, m_scaler.ToPxf (1.0f));

    hr = text.PushClipRect (left, top, (float) m_picture.width * scale, (float) m_picture.height * scale);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_ping.PaintPing (text, theme, m_scaler, m_picture.pingX, m_picture.pingY, left, top, scale);

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::OnMouse
//
//  The list has the pointer while it drags, wherever the pointer goes; a
//  press in the list focuses it.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT   bounds = m_parts.list->GetBounds();
    POINT  point  = { ev.positionDip.x, ev.positionDip.y };
    bool   taken  = false;



    if (m_onMouse)
    {
        m_onMouse (ev);
    }

    if (!m_parts.list->IsInteracting() && ev.kind != DxuiMouseEventKind::Leave && !PtInRect (&bounds, point))
    {
        m_parts.list->SetHoveredRow (-1);
        return false;
    }

    taken = m_parts.list->AsControl().OnMouse (ev);

    if (taken && ev.kind == DxuiMouseEventKind::Down && m_onPressed)
    {
        m_onPressed (m_parts.list);
    }

    return taken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::OnKey
//
//  Alt and the list's access key focus the list.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::OnKey (const DxuiKeyEvent & ev)
{
    if (ev.kind == DxuiKeyEventKind::Down && ev.alt && !ev.ctrl && ev.vk == m_accessKey && m_onPressed)
    {
        m_onPressed (m_parts.list);
        return true;
    }

    return DxuiPanel::OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::OnDescendantKey
//
//  The arrows, Home, End, Page Up and Page Down in the focused list move
//  between parties.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isMove = ev.kind == DxuiKeyEventKind::Down && !ev.alt && !ev.ctrl && WizardryListKeys::IsMoveKey (ev.vk);



    if (!isMove || !m_parts.list->IsListFocused() || !m_onListKey)
    {
        return false;
    }

    return m_onListKey (ev.vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR WizardryJoinPanel::GetCursorForPoint (POINT clientPx) const
{
    RECT  bounds = m_parts.list->GetBounds();



    if (PtInRect (&bounds, clientPx))
    {
        return m_parts.list->AsControl().GetCursorForPoint (clientPx);
    }

    return DxuiPanel::GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinDialog::Show (HWND owner, const IDxuiTheme * theme, const RosterEditSession & session, size_t edit, size_t & outMember)
{
    HRESULT                   hr       = S_OK;
    WizardryJoinDialog        dialog;
    DxuiWindow::CreateParams  params;
    bool                      isChosen = false;



    dialog.m_theme   = theme;
    dialog.m_session = &session;
    dialog.m_edit    = edit;
    dialog.m_parties = session.GetOutParties (edit);

    params.title                    = std::format (L"{}: Join party", session.GetEdit (edit).edited.name);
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

    isChosen = dialog.ShowModalDialog (IDOK) == IDOK && dialog.m_row >= 0 && dialog.m_parties[(size_t) dialog.m_row].canJoin;

    if (isChosen)
    {
        outMember = dialog.m_parties[(size_t) dialog.m_row].members.front();
    }

Error:
    return isChosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::OnCreate
//
//  The first party the character can join is selected.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::OnCreate()
{
    auto  first = std::find_if (m_parties.begin(), m_parties.end(), [] (const RosterEditSession::OutParty & party) { return party.canJoin; });



    ExplorerTextStyles::Apply (m_heading, ExplorerTextStyles::kFormLabel);
    ExplorerTextStyles::Apply (m_reason,  ExplorerTextStyles::kFormNote);
    ExplorerTextStyles::Apply (m_noMap,   ExplorerTextStyles::kFormNote);

    m_heading.SetTextAlign (DxuiTextHAlign::Left,   DxuiTextVAlign::Center);
    m_reason.SetTextAlign  (DxuiTextHAlign::Left,   DxuiTextVAlign::Center);
    m_noMap.SetTextAlign   (DxuiTextHAlign::Center, DxuiTextVAlign::Center);
    m_heading.SetText      (L"Parties:");

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetColumns             ({ DxuiListView::Column { L"Party", 0, true, DxuiTextHAlign::Left, true, false, false, DxuiElide::Tail },
                                     DxuiListView::Column { L"Location", s_kPlaceDip } });
    m_list.SetAlwaysShowSelection (true);
    m_list.SetOutlineFocusedRow   (true);
    m_list.SetOnSelectionChanged  ([this] (int row) { SelectParty (row); });

    m_body = CreateDialogContent<WizardryJoinPanel>();
    m_body->Init ({ &m_heading, &m_list, &m_reason, &m_noMap });
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });
    m_body->SetOnListKey      ([this] (WPARAM vk) { return OnListKey (vk); });
    m_body->SetOnMouse        ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });

    m_tip.SetPopupHost (GetPopupHost());
    m_tip.SetTheme     (*m_theme);
    SetDialogTickIntervalMs (s_kTickMs);

    m_ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    FillList();
    SelectParty ((first == m_parties.end()) ? 0 : (int) (first - m_parties.begin()));
    SetInitialFocus (&m_list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::FillList
//
//  A party the character can't join is in muted text.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;



    for (const RosterEditSession::OutParty & party : m_parties)
    {
        DxuiListView::Cell  names { party.names };
        DxuiListView::Cell  place { party.location };

        names.dim = !party.canJoin;
        place.dim = !party.canJoin;

        rows.push_back ({ std::move (names), std::move (place) });
    }

    m_list.SetRows (std::move (rows));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::SelectParty
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::SelectParty (int row)
{
    Paragraph     map;
    std::wstring  noMap;
    bool          hasMap = false;



    if (row < 0 || (size_t) row >= m_parties.size())
    {
        m_ok->SetEnabled (m_row >= 0 && m_parties[(size_t) m_row].canJoin);
        return;
    }

    const RosterEditSession::OutParty  & party = m_parties[(size_t) row];

    m_row = row;
    m_list.SetSelectedRow (row);

    hasMap = m_session->MakePartyMap (party.members.front(), map, noMap);

    m_body->SetMap     (std::move (map));
    m_noMap.SetText    (noMap);
    m_noMap.SetVisible (!hasMap);
    m_reason.SetText   (party.reason);
    m_ok->SetEnabled   (party.canJoin);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::OnListKey
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinDialog::OnListKey (WPARAM vk)
{
    std::vector<bool>  isItem (m_parties.size(), true);
    int                row = WizardryListKeys::GetTargetRow (isItem, m_row, vk, m_list.GetVisibleRowCapacity());



    if (row < 0)
    {
        return false;
    }

    SelectParty (row);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::ShowTip
//
//  With the pointer over a cell cut short, the tip has the whole text.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t       now    = (int64_t) GetTickCount64();
    RECT          bounds = m_list.GetBounds();
    POINT         pt     = { ev.positionDip.x, ev.positionDip.y };
    RECT          cell   = {};
    std::wstring  full;
    int           row    = -1;



    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return;
    }

    if (PtInRect (&bounds, pt) && m_list.GetClippedCellText (pt.x - bounds.left, pt.y - bounds.top, full))
    {
        row = m_list.HitTestRow (pt.x - bounds.left, pt.y - bounds.top);
    }

    if (row < 0 || !m_list.GetCellTextRectPx (row, 0, cell))
    {
        m_tip.RequestHide (now);
        return;
    }

    OffsetRect (&cell, bounds.left, bounds.top);
    m_tip.RequestShow (cell, full, now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::OnDialogTick()
{
    int64_t  now = (int64_t) GetTickCount64();



    m_tip.Tick (now);

    if (m_body != nullptr && m_body->TickPing (now))
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::Paint
//
//  The margins in the character editor's margin shade.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}





