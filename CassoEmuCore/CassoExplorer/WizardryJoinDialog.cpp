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
//  The whole map is visible at first.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::SetMap (Paragraph && map, Paragraph && legend)
{
    m_picture        = DxuiTextPicture();
    m_picture.bgra   = std::move (map.picture);
    m_picture.width  = map.width;
    m_picture.height = map.height;
    m_picture.pingX  = map.pingX;
    m_picture.pingY  = map.pingY;
    m_picture.zoom   = map.canZoom;
    m_map            = std::move (map);
    m_legend         = std::move (legend);
    m_outline        = RECT();

    m_view.Begin (GetMapKey());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::TickPing
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::TickPing (int64_t nowMs)
{
    return m_view.TickPing (nowMs, m_picture.pingX >= 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::CountLegendRows
//
////////////////////////////////////////////////////////////////////////////////

int WizardryJoinPanel::CountLegendRows() const
{
    return ((int) m_legend.runs.size() + kLegendColumns - 1) / kLegendColumns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::GetMapKey
//
////////////////////////////////////////////////////////////////////////////////

DxuiPictureMap::Key WizardryJoinPanel::GetMapKey() const
{
    return DxuiPictureMap::Key { 0, m_picture.width, m_picture.height, m_picture.pingX, m_picture.pingY };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::GetMapFrame
//
//  Where the map is drawn at its normal size: in the middle of its place,
//  above the legend and the line about the zoom, and small enough for the
//  room there. False with no map.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::GetMapFrame (DxuiPictureMap::Frame & outFrame) const
{
    float  legend = m_scaler.ToPxf ((float) ((CountLegendRows() + 1) * kLegendLineDip + kLegendGapDip));
    float  place  = (float) (m_mapPlace.right - m_mapPlace.left);
    float  room   = (float) (m_mapPlace.bottom - m_mapPlace.top) - legend;
    float  width  = place;



    if (m_picture.bgra.empty() || m_picture.width <= 0 || m_picture.height <= 0 || place <= 0.0f || room <= 0.0f)
    {
        return false;
    }

    width          = (std::min) (place, room * (float) m_picture.width / (float) m_picture.height);
    outFrame.scale = DxuiTextPictures::GetPictureScale (m_picture, width, m_scaler.ToPxf (1.0f));
    outFrame.left  = (float) m_mapPlace.left + (place - (float) m_picture.width * outFrame.scale) / 2.0f;
    outFrame.top   = (float) m_mapPlace.top + (room - (float) m_picture.height * outFrame.scale) / 2.0f;

    return outFrame.scale > 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::HitTestMap
//
//  The map's pixel at a point, through any zoom; false off the map.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::HitTestMap (POINT point, int & outX, int & outY) const
{
    DxuiPictureMap::Frame  frame;
    DxuiPictureMap::Key    key   = GetMapKey();
    float                  x     = 0.0f;
    float                  y     = 0.0f;



    if (!GetMapFrame (frame))
    {
        return false;
    }

    x = (float) point.x - frame.left;
    y = (float) point.y - frame.top;

    if (x < 0.0f || y < 0.0f || x >= (float) m_picture.width * frame.scale || y >= (float) m_picture.height * frame.scale)
    {
        return false;
    }

    outX = (int) (x / (frame.scale * m_view.GetZoom (key)) + m_view.GetOriginX (key));
    outY = (int) (y / (frame.scale * m_view.GetZoom (key)) + m_view.GetOriginY (key));

    return outX < m_picture.width && outY < m_picture.height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::GetMapTipAt
//
////////////////////////////////////////////////////////////////////////////////

const PictureTip * WizardryJoinPanel::GetMapTipAt (POINT point) const
{
    int  x = 0;
    int  y = 0;



    return HitTestMap (point, x, y) ? m_map.GetTipAt (x, y) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::SetOutline
//
//  The square under the pointer is outlined, as in the preview.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::SetOutline (POINT point)
{
    int  x = 0;
    int  y = 0;



    m_outline = RECT();

    if (HitTestMap (point, x, y) && m_map.GetTipAt (x, y) != nullptr)
    {
        m_outline.left   = m_map.tipLeft + (x - m_map.tipLeft) / m_map.tipCell * m_map.tipCell;
        m_outline.top    = m_map.tipTop  + (y - m_map.tipTop)  / m_map.tipCell * m_map.tipCell;
        m_outline.right  = m_outline.left + m_map.tipCell;
        m_outline.bottom = m_outline.top  + m_map.tipCell;
    }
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

    PaintMap    (text, theme);
    PaintLegend (text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::PaintMap
//
//  The picture as the preview pane draws one: a zoomed one is larger,
//  shifted by its origin, and clipped to the place it has at its normal
//  size. The outline and the ping are over it.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::PaintMap (IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    HRESULT                hr         = S_OK;
    DxuiPictureMap::Frame  frame;
    DxuiPictureMap::Key    key        = GetMapKey();
    float                  drawnScale = 0.0f;
    float                  left       = 0.0f;
    float                  top        = 0.0f;



    if (!GetMapFrame (frame) || m_picture.bgra.size() < (size_t) m_picture.width * (size_t) m_picture.height)
    {
        return;
    }

    drawnScale = frame.scale * m_view.GetZoom (key);
    left       = frame.left - m_view.GetOriginX (key) * drawnScale;
    top        = frame.top  - m_view.GetOriginY (key) * drawnScale;

    hr = text.PushClipRect (frame.left, frame.top, (float) m_picture.width * frame.scale, (float) m_picture.height * frame.scale);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawFramebuffer (m_picture.bgra.data(), m_picture.width, m_picture.height, left, top, (float) m_picture.width * drawnScale, (float) m_picture.height * drawnScale);
    IGNORE_RETURN_VALUE (hr, S_OK);

    PaintOutline (text, theme, left, top, drawnScale);
    m_view.PaintPing (text, theme, m_scaler, m_picture.pingX, m_picture.pingY, left, top, drawnScale);

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::PaintOutline
//
//  Four edges around the square under the pointer, with the map's top left
//  at `left` and `top`.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::PaintOutline (IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float scale) const
{
    HRESULT                              hr     = S_OK;
    float                                stroke = m_scaler.ToPxf (2.0f);
    float                                x      = left + (float) m_outline.left * scale - stroke;
    float                                y      = top  + (float) m_outline.top  * scale - stroke;
    float                                w      = (float) (m_outline.right - m_outline.left) * scale + 2.0f * stroke;
    float                                h      = (float) (m_outline.bottom - m_outline.top) * scale + 2.0f * stroke;
    std::array<std::array<float, 4>, 4>  edges  = { { { x, y, w, stroke }, { x, y + h - stroke, w, stroke }, { x, y, stroke, h }, { x + w - stroke, y, stroke, h } } };



    if (IsRectEmpty (&m_outline))
    {
        return;
    }

    for (const std::array<float, 4> & edge : edges)
    {
        hr = text.FillRect (edge[0], edge[1], edge[2], edge[3], theme.Accent());
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::PaintLegend
//
//  The legend's entries under the map, kLegendColumns to a row, each with an
//  outlined swatch of its color, then the line about the zoom.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinPanel::PaintLegend (IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    HRESULT                hr     = S_OK;
    DxuiPictureMap::Frame  frame;
    DxuiFontHandle         font   = theme.BodyFont();
    uint32_t               argb   = theme.TextColor (DxuiTextRole::Muted);
    float                  line   = m_scaler.ToPxf ((float) kLegendLineDip);
    float                  swatch = m_scaler.ToPxf ((float) kSwatchDip);
    float                  edge   = (std::max) (1.0f, m_scaler.ToPxf (1.0f));
    float                  left   = (float) m_mapPlace.left;
    float                  width  = (float) (m_mapPlace.right - m_mapPlace.left);
    float                  cell   = width / (float) kLegendColumns;
    float                  top    = (float) m_mapPlace.bottom - (float) (CountLegendRows() + 1) * line;



    if (!GetMapFrame (frame))
    {
        return;
    }

    font.sizeDip = m_scaler.ToPxf (font.sizeDip);

    for (size_t i = 0; i < m_legend.runs.size(); i++)
    {
        const Run  & entry = m_legend.runs[i];
        float        x     = left + (float) (i % kLegendColumns) * cell;
        float        y     = top  + (float) (i / kLegendColumns) * line;
        float        inset = (line - swatch) / 2.0f;

        hr = text.FillRect (x, y + inset, swatch, swatch, theme.Border());
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.FillRect (x + edge, y + inset + edge, swatch - 2.0f * edge, swatch - 2.0f * edge, entry.swatch);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (entry.text.c_str(), x + swatch + inset, y, cell - swatch - inset, line, argb, font, DxuiTextHAlign::Left, DxuiTextVAlign::Center, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    hr = text.DrawString (L"Use Ctrl+scroll to zoom", left, (float) m_mapPlace.bottom - line, width, line, argb, font, DxuiTextHAlign::Center, DxuiTextVAlign::Center, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel::OnMapMouse
//
//  Ctrl with the wheel zooms the map around the pointer, and a drag that
//  starts on it pans it wherever the pointer goes.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryJoinPanel::OnMapMouse (const DxuiMouseEvent & ev)
{
    DxuiPictureMap::Frame  frame;
    POINT                  point = ev.positionDip;
    int                    x     = 0;
    int                    y     = 0;
    bool                   isOn  = m_picture.zoom && HitTestMap (point, x, y) && GetMapFrame (frame);
    bool                   taken = false;



    if (ev.kind == DxuiMouseEventKind::Wheel && ev.ctrl && !ev.wheelHorizontal && isOn)
    {
        m_view.Zoom (GetMapKey(), frame, point, ev.wheelDelta);
        taken = true;
    }
    else if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && isOn)
    {
        m_view.StartPan (GetMapKey(), point);
        taken = true;
    }
    else if (ev.kind == DxuiMouseEventKind::Move && m_view.IsPanning() && GetMapFrame (frame))
    {
        m_view.Pan (frame, point);
        taken = true;
    }
    else if (ev.kind == DxuiMouseEventKind::Up && m_view.IsPanning())
    {
        m_view.EndPan();
        taken = true;
    }

    SetOutline ((ev.kind == DxuiMouseEventKind::Leave) ? POINT { -1, -1 } : point);

    return taken;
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



    if (!m_parts.list->IsInteracting() && OnMapMouse (ev))
    {
        taken = true;
    }

    if (m_onMouse)
    {
        m_onMouse (ev);
    }

    if (taken)
    {
        m_parts.list->SetHoveredRow (-1);
        return true;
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
    int   x      = 0;
    int   y      = 0;



    if (m_view.IsPanning() || (m_picture.zoom && HitTestMap (clientPx, x, y)))
    {
        return IDC_SIZEALL;
    }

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

    m_body->SetMap     (std::move (map), m_session->MakeMapLegend());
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
//  With the pointer over a square of the map, the square's tip. Over a cell
//  cut short, the tip has the whole text.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t             now    = (int64_t) GetTickCount64();
    RECT                bounds = m_list.GetBounds();
    POINT               pt     = { ev.positionDip.x, ev.positionDip.y };
    RECT                cell   = {};
    std::wstring        full;
    int                 row    = -1;
    const PictureTip  * square = m_body->GetMapTipAt (pt);



    if (ev.kind != DxuiMouseEventKind::Move)
    {
        m_tip.RequestHide (now);
        return;
    }

    if (square != nullptr && !square->lines.empty())
    {
        ShowMapTip (*square, pt);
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
    m_tip.SetFollowPointer (false);
    m_tip.SetSwatches      ({});
    m_tip.RequestShow      (cell, full, now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog::ShowMapTip
//
//  A line for each thing on the square, with a swatch of the color the map
//  draws it in, as the preview has.
//
////////////////////////////////////////////////////////////////////////////////

void WizardryJoinDialog::ShowMapTip (const PictureTip & tip, POINT point)
{
    std::wstring                    text;
    std::vector<DxuiTooltipSwatch>  swatches;



    for (size_t i = 0; i < tip.lines.size(); i++)
    {
        if (tip.lines[i].first != 0)
        {
            swatches.push_back (DxuiTooltipSwatch { (int) i, tip.lines[i].first });
        }

        text += (i > 0 ? L"\n" : L"") + tip.lines[i].second;
    }

    m_tip.SetFollowPointer           (true);
    m_tip.SetSwatches                (swatches);
    m_tip.RequestShowNowBelowPointer (point, text, (int64_t) GetTickCount64());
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





