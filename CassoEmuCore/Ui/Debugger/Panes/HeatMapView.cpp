#include "Pch.h"

#include "Ui/Debugger/Panes/HeatMapView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetLevels
//
//  One level per address for each kind; empty vectors are a cold map.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetLevels (const std::vector<Byte> & execute, const std::vector<Byte> & read, const std::vector<Byte> & write)
{
    m_cells.SetLevels (execute, read, write);
    m_frame.MarkStale();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetPalette
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetPalette (const Palette & palette)
{
    if (m_cells.SetPalette (palette))
    {
        m_frame.MarkStale();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetMode
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetMode (Mode mode)
{
    m_cells.SetMode (mode);
    m_frame.MarkStale();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetOptions
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetOptions (const HeatMapOptions & options)
{
    m_cells.SetOptions (options);
    m_frame.MarkStale();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetSymbols
//
//  The same copy again changes nothing; another is marked and drawn.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetSymbols (std::shared_ptr<const HeatMapSymbols> symbols)
{
    if (m_cells.SetSymbols (std::move (symbols)))
    {
        m_frame.MarkStale();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::Layout
//
//  The map is laid out again at the pane's new bounds.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_grid.Layout (boundsPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetRegions
//
//  Regions arrive or go away as the current bank changes, which cuts the
//  map into sections or joins them, so it is laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetRegions (const std::vector<uint16_t> & regions)
{
    bool  wasEmpty = m_cells.GetRegions().empty();



    m_cells.SetRegions (regions);

    if (wasEmpty != regions.empty())
    {
        m_grid.PlaceAgain();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetMachineId
//
//  The sections of the system ROM's parts start where the machine's ROM
//  changes part, so a new machine cuts the map again.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetMachineId (const std::string & machineId)
{
    if (machineId == m_cells.GetMachineId())
    {
        return;
    }

    m_cells.SetMachineId (machineId);
    m_grid.OnMachineChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::IsPressed
//
//  A press on the map, or the scrollbar's thumb or the zoom being dragged.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::IsPressed() const
{
    return m_press.has_value() || m_controls.GetScrollbar().IsDragging() || m_controls.GetZoomWidget().IsDragging();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::TryGetTipAt
//
//  The tip is anchored on the cell the pick framed, so it sits clear of the
//  frame and follows the pick from cell to cell.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::TryGetTipAt (POINT point, RECT & anchor, std::wstring & text, std::vector<uint32_t> & swatches) const
{
    std::vector<DxuiTipBar>  bars;



    return TryGetTipAt (point, anchor, text, swatches, bars);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::TryGetTipAt
//
//  With a scale for each kind of access the cell had, and its level on it,
//  as a code view's heat tip draws them.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::TryGetTipAt (POINT point, RECT & anchor, std::wstring & text, std::vector<uint32_t> & swatches,
                               std::vector<DxuiTipBar> & bars) const
{
    std::optional<HeatMapBands::Place>  pick;
    TipLead                             lead;
    std::wstring                        contents;
    std::wstring                        rest;



    if (!m_visible || IsPressed() || m_controls.GetZoomWidget().HitTest (point) != HeatMapZoomWidget::Hit::None)
    {
        return false;
    }

    pick = m_picker.GetPickPlaceAt (point);

    if (!pick.has_value())
    {
        return false;
    }

    anchor   = m_grid.GetPlaceRect (*pick);
    InflateRect (&anchor, HeatMapSections::kStreetPx, HeatMapSections::kStreetPx);
    lead     = m_tips.GetTipLead (m_bands.GetAddressOf (*pick));
    text     = m_tips.GetTipText (m_bands.GetAddressOf (*pick));
    contents = m_tips.GetContentsLine (m_bands.GetAddressOf (*pick));
    rest     = contents.empty() ? text : text.substr (contents.size() + 1);

    //  The cell's contents come first, with no swatch. An untouched cell's
    //  next line already ends in "untouched", so the swatch goes on that line
    //  in place of a lead line.
    if (m_cells.GetCellKind (m_bands.GetAddressOf (*pick)) != CellKind::Untouched)
    {
        rest = lead.meaning + L"\n" + rest;
    }

    text = contents.empty() ? rest : contents + L"\n" + rest;
    swatches.assign (contents.empty() ? 1 : 2, 0);
    swatches.back() = lead.argb | 0xFF000000u;

    bars = m_cells.GetCellBars (m_bands.GetAddressOf (*pick));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::IsTipComplete
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::IsTipComplete (POINT point) const
{
    std::optional<HeatMapBands::Place>  pick    = m_picker.GetPickPlaceAt (point);
    Word                                address = 0;



    if (!pick.has_value() || !m_onHoverChanged)
    {
        return true;
    }

    address = m_bands.GetAddressOf (*pick);

    return m_tips.HasHoverAccess (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    const std::vector<uint32_t>  * frame  = nullptr;
    RECT                           map    = {};
    long                           width  = 0;
    long                           height = 0;
    HRESULT                        hr     = S_OK;



    if (!m_visible || m_boundsDip.right <= m_boundsDip.left)
    {
        return;
    }

    m_grid.MeasureGutter (text, theme);

    frame  = &m_frame.GetPixels (m_visible);
    map    = m_grid.GetMapRect();
    width  = map.right  - map.left;
    height = map.bottom - map.top;

    m_painter.PaintBar       (painter, text, theme);
    m_painter.PaintRowLabels (text, theme);

    if (width > 0 && height > 0 && frame->size() == (size_t) (width * height))
    {
        hr = text.DrawFramebuffer (frame->data(), (int) width, (int) height, (float) map.left, (float) map.top, (float) width, (float) height);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_painter.PaintOverlays (text, theme);

    if (m_bands.IsSplit())
    {
        m_painter.PaintSections (text, theme);
    }

    m_painter.PaintHeaders (text, theme);
    m_painter.PaintHover   (text, theme, m_isKeyFrame && m_isFocused);

    m_controls.PlaceZoomWidget (m_grid);
    m_controls.GetZoomWidget().Paint (text, theme, m_grid.GetCellPx(), m_grid.GetStartCellPx(), HeatMapGrid::kMaxCellPx);

    if (m_grid.HasVerticalScroll())
    {
        m_controls.GetScrollbar().Paint (painter, theme.ForegroundMuted());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnKey
//
//  The arrow, page, Home and End keys move the frame to another cell, as the
//  mouse does, and the map is scrolled so the cell is in view. Enter opens
//  the cell's address in a memory window, as a click does. With no cell
//  framed, the first key frames the first cell in view.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnKey (const DxuiKeyEvent & ev)
{
    std::optional<HeatMapBands::Place>  target;



    if (ev.kind != DxuiKeyEventKind::Down || m_bands.GetPlaced().empty())
    {
        return false;
    }

    if (ev.vk == VK_RETURN)
    {
        if (m_grid.GetHoverPlace().has_value() && m_onPickAddress)
        {
            m_onPickAddress (m_bands.GetAddressOf (*m_grid.GetHoverPlace()));
        }

        return m_grid.GetHoverPlace().has_value();
    }

    target = GetKeyTarget (ev);

    if (!target.has_value())
    {
        return false;
    }

    m_grid.ScrollToPlace (*target);
    SetHover (target);
    m_isKeyFrame = true;
    m_frame.MarkStale();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetKeyTarget
//
//  The cell a key moves the frame to: the arrows a cell or a row, an
//  instruction drawn as one cell at a time; Page Up and Page Down a map's
//  height of rows; Home and End the row's ends, or with Ctrl the map's;
//  Ctrl+Left and Ctrl+Right to the start of a block of kKeyChunk cells, as
//  in text they move a word. A
//  move past a range's first or last cell goes on into the range before or
//  after it, Up and Down to the same column. None for any other key.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<HeatMapBands::Place> HeatMapView::GetKeyTarget (const DxuiKeyEvent & ev) const
{
    std::optional<HeatMapBands::Place>    from     = m_grid.GetHoverPlace();
    std::optional<HeatMapPicker::Merged>  merged;
    long                                  columns  = 0;
    long                                  count    = 0;
    long                                  page     = 0;
    long                                  offset   = 0;
    bool                                  vertical = ev.vk == VK_UP || ev.vk == VK_DOWN || ev.vk == VK_PRIOR || ev.vk == VK_NEXT;
    HeatMapBands::Place                   target;



    //  With no cell framed, the first key frames the first cell in view,
    //  below any range's header at the top of the map.
    for (long y = m_grid.GetMapRect().top + 1; !from.has_value() && y < m_grid.GetMapRect().bottom; y += std::max (1, m_grid.GetPitch()))
    {
        from = m_grid.GetPlaceAt (POINT { m_grid.GetMapRect().left + 1, y });
    }

    if (!from.has_value() || from->band >= m_bands.GetPlaced().size())
    {
        return std::nullopt;
    }

    if (!m_grid.GetHoverPlace().has_value())
    {
        return from;
    }

    merged  = m_picker.GetMergedAt (*from);
    columns = m_bands.GetPlaced()[from->band].columns;
    count   = m_bands.GetAll()[from->band].count;
    page    = std::max (1L, (m_grid.GetMapRect().bottom - m_grid.GetMapRect().top) / std::max (1, m_grid.GetPitch())) * columns;
    offset  = from->offset;

    switch (ev.vk)
    {
    case VK_LEFT:  offset  = ev.ctrl ? (offset - 1) / kKeyChunk * kKeyChunk - ((offset == 0) ? 1 : 0) : offset - 1; break;
    case VK_RIGHT: offset  = ev.ctrl ? (offset / kKeyChunk + 1) * kKeyChunk : merged.has_value() ? merged->first.offset + merged->length : offset + 1; break;
    case VK_UP:    offset -= columns;                                                              break;
    case VK_DOWN:  offset += columns;                                                              break;
    case VK_PRIOR: offset -= page;                                                                 break;
    case VK_NEXT:  offset += page;                                                                 break;
    case VK_HOME:  offset  = ev.ctrl ? 0         : offset - offset % columns;                      break;
    case VK_END:   offset  = ev.ctrl ? count - 1 : offset - offset % columns + columns - 1;        break;
    default:       return std::nullopt;
    }

    target = HeatMapBands::Place { from->band, offset };

    if (ev.ctrl && (ev.vk == VK_HOME || ev.vk == VK_END))
    {
        target.band   = (ev.vk == VK_HOME) ? 0 : m_bands.GetPlaced().size() - 1;
        target.offset = (ev.vk == VK_HOME) ? 0 : (long) m_bands.GetAll()[target.band].count - 1;
    }
    else if (offset < 0 && from->band > 0)
    {
        target = GetCellInBand (from->band - 1, vertical ? from->offset % columns : LONG_MAX, false);
    }
    else if (offset >= count && from->band + 1 < m_bands.GetPlaced().size())
    {
        target = GetCellInBand (from->band + 1, vertical ? from->offset % columns : 0, true);
    }

    target.offset = std::clamp (target.offset, 0L, (long) m_bands.GetAll()[target.band].count - 1);
    merged        = m_picker.GetMergedAt (target);

    return merged.has_value() ? merged->first : target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetZoomPoint
//
//  The point a zoom by the keys or the bar's buttons keeps in place: the
//  center of the cell framed by the keys while it is on the map, as a wheel
//  zoom keeps the cell under the pointer. Otherwise the map's center.
//
////////////////////////////////////////////////////////////////////////////////

POINT HeatMapView::GetZoomPoint() const
{
    const RECT  & map   = m_grid.GetMapRect();
    POINT         point = { (map.left + map.right) / 2, (map.top + map.bottom) / 2 };
    RECT          cell  = {};



    if (m_isKeyFrame && m_grid.GetHoverPlace().has_value())
    {
        cell = m_grid.GetPlaceRect (*m_grid.GetHoverPlace());

        if (PtInRect (&map, POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 }) != FALSE)
        {
            point = POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 };
        }
    }

    return point;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetCellInBand
//
//  The cell at a column of a range's first or last row; a column past the
//  row's end is its last cell.
//
////////////////////////////////////////////////////////////////////////////////

HeatMapBands::Place HeatMapView::GetCellInBand (size_t band, long column, bool firstRow) const
{
    long  columns = std::max (1L, (long) m_bands.GetPlaced()[band].columns);
    long  count   = (long) m_bands.GetAll()[band].count;
    long  row     = firstRow ? 0 : (count - 1) / columns;



    return HeatMapBands::Place { band, std::min (count - 1, row * columns + std::min (column, columns - 1)) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnPress
//
//  A press on the scrollbar moves it, its thumb by a drag; one on the map
//  starts what is a click or a drag, which the release and the moves decide.
//  The view is chosen on the window's strip in the row of views.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnPress (const DxuiMouseEvent & ev)
{
    POINT  at = ev.positionDip;



    if (m_grid.HasVerticalScroll() && m_controls.GetScrollbar().HitTest (at.x, at.y))
    {
        m_controls.GetScrollbar().OnMouseDown (at.x, at.y);
        m_grid.ScrollBy (m_controls.GetScrollbar().GetScrollPos() - (int) m_grid.GetScrollTop());
        return true;
    }

    if (!m_grid.GetAddressAt (at).has_value())
    {
        return false;
    }

    m_press      = at;
    m_pressTop   = m_grid.GetScrollTop();
    m_isDragging = false;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnRelease
//
//  A press that never became a drag is a click on the cell it picked, for
//  what the keys held ask (GetPickAction).
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnRelease (const DxuiMouseEvent & ev)
{
    std::optional<Word>  picked;
    PickAction           action = PickAction::ShowMemory;



    if (m_controls.GetScrollbar().IsDragging())
    {
        m_controls.GetScrollbar().OnMouseUp();
        return true;
    }

    if (!m_press.has_value())
    {
        return false;
    }

    if (!m_isDragging)
    {
        picked = m_picker.GetPickAt (*m_press);
    }

    m_press.reset();
    m_isDragging = false;

    SetHover (m_picker.GetPickPlaceAt (ev.positionDip));

    if (!picked.has_value())
    {
        return true;
    }

    action = GetPickAction (ev.ctrl, ev.shift, ev.alt);

    if (action == PickAction::ShowMemory && m_onPickAddress)
    {
        m_onPickAddress (*picked);
    }
    else if (action != PickAction::ShowMemory && m_onPickAccess)
    {
        m_onPickAccess (*picked, action);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnDragOrHover
//
//  The scrollbar's thumb follows the mouse while it is dragged. With the
//  button down on the map, once the mouse has gone kDragDip the map follows
//  it up and down; otherwise the pick follows the mouse, and the scrollbar
//  under it widens.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnDragOrHover (const DxuiMouseEvent & ev)
{
    POINT  at = ev.positionDip;
    long   dx = 0;
    long   dy = 0;



    if (m_controls.GetScrollbar().IsDragging())
    {
        m_controls.GetScrollbar().OnMouseMove (at.x, at.y);
        m_grid.ScrollBy (m_controls.GetScrollbar().GetScrollPos() - (int) m_grid.GetScrollTop());
        return true;
    }

    if (!m_press.has_value())
    {
        std::optional<HeatMapBands::Place>  place   = m_picker.GetPickPlaceAt (at);
        bool                                isMoved = !m_lastMove.has_value() || m_lastMove->x != at.x || m_lastMove->y != at.y;



        m_lastMove = at;

        (void) m_controls.GetScrollbar().SetHover (m_grid.HasVerticalScroll() && m_controls.GetScrollbar().HitTest (at.x, at.y), at);

        //  A cell framed by the keys stays framed until the pointer moves to
        //  another cell. Windows also sends a move with the pointer in place,
        //  such as when a tip opens, and that move leaves the frame alone.
        if ((place.has_value() && isMoved) || !m_isKeyFrame)
        {
            m_isKeyFrame = false;
            SetHover (place);
        }

        return false;
    }

    dx = at.x - m_press->x;
    dy = at.y - m_press->y;

    if (!m_isDragging && std::max (std::abs (dx), std::abs (dy)) >= m_grid.GetScaler().ToPx (kDragDip))
    {
        m_isDragging = true;
        SetHover (std::nullopt);
    }

    if (!m_isDragging)
    {
        return true;
    }

    m_grid.DragTo (m_pressTop - dy, m_pressTop);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnWheel
//
//  Over the map or its scrollbar: Ctrl with the wheel zooms about the mouse;
//  the wheel alone scrolls up and down, a few rows a notch. The rows always
//  fit across, so Shift with the wheel, or a sideways wheel, is left for the
//  window.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnWheel (const DxuiMouseEvent & ev)
{
    long  pitch = m_grid.GetPitch();
    long  rows  = std::max (1L, (long) std::lround ((double) m_grid.GetScaler().ToPx (kWheelStepDip) / (double) pitch));
    int   step  = (int) std::lround (ev.wheelDelta * (float) (rows * pitch));



    //  Over the zoom's button or its panel, the wheel zooms about the map's
    //  middle, as the slider does.
    if (m_controls.GetZoomWidget().HitTest (ev.positionDip) != HeatMapZoomWidget::Hit::None && ev.wheelDelta != 0.0f && !ev.wheelHorizontal)
    {
        m_grid.ZoomAt ({ (m_grid.GetMapRect().left + m_grid.GetMapRect().right) / 2, (m_grid.GetMapRect().top + m_grid.GetMapRect().bottom) / 2 }, ev.wheelDelta);
        return true;
    }

    if (!m_grid.IsOverMap (ev.positionDip) || ev.wheelDelta == 0.0f || ev.wheelHorizontal)
    {
        return false;
    }

    if (ev.ctrl)
    {
        m_grid.ZoomAt (ev.positionDip, ev.wheelDelta);
    }
    else if (ev.shift)
    {
        return false;
    }
    else
    {
        m_grid.ScrollBy (-step);
    }

    SetHover (m_picker.GetPickPlaceAt (ev.positionDip));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnZoomWidget
//
//  A press on the zoom's button opens its panel or closes it; one on the
//  track zooms to the cell size there and drags the zoom along it until the
//  button comes up; one on Reset goes back to the starting zoom. A press
//  anywhere else closes the panel and goes on to the map. The mouse over the
//  widget frames no cell.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnZoomWidget (const DxuiMouseEvent & ev)
{
    using Hit = HeatMapZoomWidget::Hit;

    POINT  center = { (m_grid.GetMapRect().left + m_grid.GetMapRect().right) / 2, (m_grid.GetMapRect().top + m_grid.GetMapRect().bottom) / 2 };
    Hit    hit    = Hit::None;



    m_controls.PlaceZoomWidget (m_grid);
    hit = m_controls.GetZoomWidget().HitTest (ev.positionDip);

    if (m_controls.GetZoomWidget().IsDragging())
    {
        if (ev.kind == DxuiMouseEventKind::Move)
        {
            m_grid.ApplyCellPx (m_controls.GetZoomWidget().GetCellPxAt (ev.positionDip, HeatMapGrid::kMaxCellPx), center);
        }
        else if (ev.kind == DxuiMouseEventKind::Up)
        {
            m_controls.GetZoomWidget().SetDragging (false);
        }

        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up)
    {
        return hit != Hit::None;
    }

    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left)
    {
        return false;
    }

    switch (hit)
    {
    case Hit::Button:
        m_controls.GetZoomWidget().Toggle();
        return true;

    case Hit::Track:
        m_controls.GetZoomWidget().SetDragging (true);
        m_grid.ApplyCellPx (m_controls.GetZoomWidget().GetCellPxAt (ev.positionDip, HeatMapGrid::kMaxCellPx), center);
        return true;

    case Hit::Reset:
        m_grid.ResetZoom();
        return true;

    case Hit::Panel:
        return true;

    default:
        m_controls.GetZoomWidget().SetOpen (false);
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnFocusChanged
//
//  The zoom slider closes when the focus moves to another pane, as a menu
//  does, since a click there isn't routed to the map.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::OnFocusChanged (bool focused)
{
    m_isFocused = focused;
    m_frame.MarkStale();

    if (!focused)
    {
        m_controls.GetZoomWidget().SetOpen (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapView::OnMouse (const DxuiMouseEvent & ev)
{
    //  The zoom slider opens with the pointer over its button, and closes
    //  once the pointer moves away from it or off the map, except while its
    //  thumb is being dragged.
    if (ev.kind == DxuiMouseEventKind::Move && !m_controls.GetZoomWidget().IsDragging())
    {
        m_controls.PlaceZoomWidget (m_grid);
        m_controls.GetZoomWidget().OnHover (ev.positionDip);
    }
    else if (ev.kind == DxuiMouseEventKind::Leave && m_controls.GetZoomWidget().IsOpen() && !m_controls.GetZoomWidget().IsDragging())
    {
        m_controls.GetZoomWidget().SetOpen (false);
    }

    //  The pointer over the zoom frames no cell, and the move is left for the
    //  window, which shows the zoom's tip.
    if (ev.kind == DxuiMouseEventKind::Move && !IsPressed() && m_controls.GetZoomWidget().HitTest (ev.positionDip) != HeatMapZoomWidget::Hit::None)
    {
        if (!m_isKeyFrame)
        {
            SetHover (std::nullopt);
        }

        return false;
    }

    if (OnZoomWidget (ev))
    {
        return true;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Leave:
        if (!IsPressed())
        {
            SetHover (m_isKeyFrame ? m_grid.GetHoverPlace() : std::nullopt);
            m_lastMove.reset();
            (void) m_controls.GetScrollbar().SetHover (false);
        }

        return false;

    case DxuiMouseEventKind::Move:
        return OnDragOrHover (ev);

    case DxuiMouseEventKind::Down:
        return ev.button == DxuiMouseButton::Left && OnPress (ev);

    case DxuiMouseEventKind::Up:
        return ev.button == DxuiMouseButton::Left && OnRelease (ev);

    case DxuiMouseEventKind::Wheel:
        return OnWheel (ev);

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetPickAction
//
//  A plain click shows the address in memory. Ctrl shows the last writer in
//  the disassembly, and Shift with it the last reader; Alt with Ctrl goes
//  back through history to that write or read instead.
//
////////////////////////////////////////////////////////////////////////////////

HeatMapView::PickAction HeatMapView::GetPickAction (bool ctrl, bool shift, bool alt)
{
    if (!ctrl)
    {
        return PickAction::ShowMemory;
    }

    if (alt)
    {
        return shift ? PickAction::RewindToRead : PickAction::RewindToWrite;
    }

    return shift ? PickAction::ShowReader : PickAction::ShowWriter;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::SetHover
//
//  The cell framed, and whoever follows it told when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::SetHover (const std::optional<HeatMapBands::Place> & hover)
{
    std::optional<Word>  before = m_grid.GetHover();



    m_grid.SetHoverPlace (hover);

    if (m_grid.GetHover() != before && m_onHoverChanged)
    {
        m_onHoverChanged (m_grid.GetHover());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::ZoomAbout
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapView::ZoomAbout (Word address, int cellPx, float centering)
{
    RECT   map    = m_grid.GetMapRect();
    RECT   cell   = m_grid.GetCellRect (address);
    POINT  middle = { (map.left + map.right) / 2, (map.top + map.bottom) / 2 };
    POINT  at     = middle;



    if (map.right <= map.left || map.bottom <= map.top)
    {
        return;
    }

    if (!IsRectEmpty (&cell))
    {
        at.x = std::clamp ((cell.left + cell.right) / 2, map.left, map.right  - 1);
        at.y = std::clamp ((cell.top + cell.bottom) / 2, map.top,  map.bottom - 1);
    }

    m_grid.ApplyCellPx (cellPx, at);

    cell = m_grid.GetCellRect (address);

    if (!IsRectEmpty (&cell))
    {
        m_grid.ScrollBy ((int) std::lround ((double) ((cell.top + cell.bottom) / 2 - middle.y) * std::clamp (centering, 0.0f, 1.0f)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetBusiestCode
//
//  A window the size of the view at GetCodeZoomCapPx slides across memory,
//  and the one with the most bytes that ran is chosen, the hotter on a tie;
//  the address is the middle of its heat. A tight loop alone is chosen only
//  where nothing else ran near it. Code whose instructions can be drawn is
//  chosen over code run in a bank whose bytes aren't the ones on the map.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> HeatMapView::GetBusiestCode() const
{
    std::vector<Byte>          levels    = GetInstructionLevels();
    long                       size      = (long) levels.size();
    long                       span      = std::clamp (m_grid.GetCellsInViewAt (GetCodeZoomCapPx()), 1L, std::max (1L, size));
    long                       ran       = 0;
    long long                  heat      = 0;
    long                       bestRan   = 0;
    long long                  bestHeat  = 0;
    long                       bestStart = 0;



    for (long i = 0; i < size; i++)
    {
        ran  += (levels[i] > 0) ? 1 : 0;
        heat += levels[i];

        if (i >= span)
        {
            ran  -= (levels[i - span] > 0) ? 1 : 0;
            heat -= levels[i - span];
        }

        if (i + 1 >= span && (ran > bestRan || (ran == bestRan && heat > bestHeat)))
        {
            bestRan   = ran;
            bestHeat  = heat;
            bestStart = i + 1 - span;
        }
    }

    if (bestRan == 0)
    {
        return std::nullopt;
    }

    return static_cast<Word> (GetHeatCenter (levels, bestStart, std::min (span, size)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetInstructionLevels
//
//  The execute levels of the bytes of instructions that can be drawn, or of
//  every byte where there is no such instruction.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> HeatMapView::GetInstructionLevels() const
{
    const std::vector<Byte>  & execute = m_cells.GetExecuteLevels();
    std::vector<Byte>          levels (execute.size(), 0);
    bool                       isAny   = false;



    if (!m_cells.CanMerge())
    {
        return execute;
    }

    for (size_t i = 0; i < execute.size(); i++)
    {
        int  length = (execute[i] > 0) ? m_cells.GetMergeLength ((Word) i) : 0;



        for (size_t at = i; at < i + (size_t) length && at < execute.size(); at++)
        {
            levels[at] = execute[at];
            isAny      = true;
        }
    }

    return isAny ? levels : execute;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetBusiestData
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> HeatMapView::GetBusiestData() const
{
    static constexpr long      kIoFirst  = 0xC000;
    static constexpr long      kIoLast   = 0xCFFF;
    const std::vector<Byte>  & execute   = m_cells.GetExecuteLevels();
    const std::vector<Byte>  & read      = m_cells.GetReadLevels();
    const std::vector<Byte>  & write     = m_cells.GetWriteLevels();
    long                       size      = (long) std::min ({ execute.size(), read.size(), write.size() });
    long                       bestBoth  = -1;
    int                        bothHeat  = 0;
    long                       bestWrite = -1;
    int                        writeHeat = 0;



    for (long i = 0; i < size; i++)
    {
        if (execute[(size_t) i] > 0 || write[(size_t) i] == 0 || (i >= kIoFirst && i <= kIoLast) || m_cells.IsOperand ((Word) i))
        {
            continue;
        }

        if (read[(size_t) i] > 0 && read[(size_t) i] + write[(size_t) i] > bothHeat)
        {
            bestBoth = i;
            bothHeat = read[(size_t) i] + write[(size_t) i];
        }

        if (write[(size_t) i] > writeHeat)
        {
            bestWrite = i;
            writeHeat = write[(size_t) i];
        }
    }

    if (bestBoth >= 0)
    {
        return static_cast<Word> (bestBoth);
    }

    if (bestWrite >= 0)
    {
        return static_cast<Word> (bestWrite);
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetHeatCenter
//
//  The address at the middle of the heat in a stretch: each address counts
//  as many times as its level, so a stretch with code at one end has its
//  middle there.
//
////////////////////////////////////////////////////////////////////////////////

long HeatMapView::GetHeatCenter (const std::vector<Byte> & levels, long start, long count)
{
    long long  total    = 0;
    long long  weighted = 0;



    for (long i = start; i < start + count && i < (long) levels.size(); i++)
    {
        total    += levels[i];
        weighted += (long long) i * levels[i];
    }

    return (total == 0) ? start + count / 2 : (long) (weighted / total);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetCodeZoomPx
//
//  Down from GetCodeZoomCapPx to the smallest zoom that draws instructions
//  as text, the first at which the data cells are too narrow
//  for their bits, by the rule the painter draws a cell's lines by. A pane
//  that fits the bits at every zoom gets the smallest. Where instructions
//  are drawn as text only past the cap, as at a high display scale, the
//  smallest zoom that draws them is past it too.
//
////////////////////////////////////////////////////////////////////////////////

int HeatMapView::GetCodeZoomPx() const
{
    float  minFont = m_grid.GetScaler().ToPxf (HeatMapCellText::kMinDetailFontDip);
    float  pad     = m_grid.GetScaler().ToPxf ((float) HeatMapCellText::kDetailPadDip);
    int    merge   = m_picker.GetMergeCellPx();
    int    highest = std::clamp (std::max (GetCodeZoomCapPx(), merge), 1, HeatMapGrid::kMaxCellPx);
    int    lowest  = std::min (merge, highest);



    //  The theme's text size caps only the font, so the lines are found at
    //  the smallest font that is drawn.
    for (int cellPx = highest; cellPx > lowest; cellPx--)
    {
        if (HeatMapCellText::GetDetail (m_grid.GetNarrowestCellAt (cellPx), cellPx, minFont, minFont, pad).lines < 2)
        {
            return cellPx;
        }
    }

    return lowest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapView::GetValueZoomPx
//
//  Up from a zoom to the smallest at which every cell has its value.
//
////////////////////////////////////////////////////////////////////////////////

int HeatMapView::GetValueZoomPx (int fromPx) const
{
    float  minFont = m_grid.GetScaler().ToPxf (HeatMapCellText::kMinDetailFontDip);
    float  pad     = m_grid.GetScaler().ToPxf ((float) HeatMapCellText::kDetailPadDip);
    int    cellPx  = std::clamp (fromPx, 1, HeatMapGrid::kMaxCellPx);



    while (cellPx < HeatMapGrid::kMaxCellPx && HeatMapCellText::GetDetail (m_grid.GetNarrowestCellAt (cellPx), cellPx, minFont, minFont, pad).lines == 0)
    {
        cellPx++;
    }

    return cellPx;
}
