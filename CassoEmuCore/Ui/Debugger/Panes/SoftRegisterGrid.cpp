#include "Pch.h"

#include "Ui/Debugger/Panes/SoftRegisterGrid.h"

#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/SoftRegisterLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::SoftRegisterGrid
//
////////////////////////////////////////////////////////////////////////////////

SoftRegisterGrid::SoftRegisterGrid()
{
    m_focusable = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::SetCells
//
//  The selection stays on its position while the cells change, so a stop
//  that changes a value does not move it. A selection past the new end goes
//  to the last cell.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::SetCells (std::vector<Cell> cells)
{
    int  count = (int) cells.size();



    m_cells    = std::move (cells);
    m_selected = (count == 0) ? -1 : (std::clamp) (m_selected, 0, count - 1);

    Reflow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::SetTextZoom
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::SetTextZoom (float zoom)
{
    m_zoom = (zoom > 0.0f) ? zoom : 1.0f;

    Reflow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::SetSelected
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::SetSelected (int position)
{
    int  count = (int) m_cells.size();



    m_selected = (count == 0) ? -1 : (std::clamp) (position, 0, count - 1);

    RevealSelected();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::GetSelectedIndex
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> SoftRegisterGrid::GetSelectedIndex() const
{
    if (m_selected < 0 || m_selected >= (int) m_cells.size())
    {
        return std::nullopt;
    }

    return m_cells[(size_t) m_selected].index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::Layout
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    Reflow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::Reflow
//
//  The cell width is the widest cell's text in the pane's monospaced face,
//  its padding and a gap. The first column starts where the pane's text
//  does. When the rows are taller than the control, the scrollbar takes its
//  width from the columns, which may then be fewer.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::Reflow()
{
    float  fontPx    = m_scaler.ToPxf (DensePaneList::kFontDip * m_zoom);
    int    padPx     = m_scaler.ToPx  (DensePaneList::kPadDip);
    int    barPx     = m_scaler.ToPx  (kScrollbarDip);
    int    count     = (int) m_cells.size();
    int    widthPx   = 0;
    int    textWidth = (int) std::ceil ((float) SoftRegisterLayout::kCellChars * kAdvanceEm * fontPx);



    m_rowPx       = (std::max) (1, (int) std::lround (m_scaler.ToPxf (DensePaneList::kRowDip * m_zoom)));
    m_cellWidthPx = textWidth + 2 * padPx + m_scaler.ToPx (kGapDip);
    m_leftPx      = (std::max) (0, DxuiPaneMetrics::GetContentTextInsetPx (m_scaler) - padPx);
    widthPx       = (int) (m_boundsDip.right - m_boundsDip.left) - m_leftPx;

    m_columns = SoftRegisterLayout::GetColumnCount (widthPx, m_cellWidthPx, count);
    m_rows    = SoftRegisterLayout::GetRowCount    (count, m_columns);

    m_hasScrollbar = GetContentHeightPx() > GetViewHeightPx();

    if (m_hasScrollbar)
    {
        m_columns = SoftRegisterLayout::GetColumnCount (widthPx - barPx, m_cellWidthPx, count);
        m_rows    = SoftRegisterLayout::GetRowCount    (count, m_columns);
    }

    m_scrollTop = (std::clamp) (m_scrollTop, 0, (std::max) (0, GetContentHeightPx() - GetViewHeightPx()));

    SyncScrollbar();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::SyncScrollbar
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::SyncScrollbar()
{
    int             barPx = m_scaler.ToPx (kScrollbarDip);
    DxuiScrollInfo  info;



    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMin  = 0;
    info.nMax  = GetContentHeightPx();
    info.nPage = (UINT) (std::max) (0, GetViewHeightPx());
    info.nPos  = m_scrollTop;

    m_scrollbar.Configure     (DxuiScrollbar::Orientation::Vertical, barPx, barPx, m_rowPx);
    m_scrollbar.SetTrack      ({ m_boundsDip.right - barPx, m_boundsDip.top, m_boundsDip.right, m_boundsDip.bottom });
    m_scrollbar.SetScrollInfo (info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::ScrollTo
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::ScrollTo (int top)
{
    m_scrollTop = (std::clamp) (top, 0, (std::max) (0, GetContentHeightPx() - GetViewHeightPx()));

    SyncScrollbar();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::RevealSelected
//
//  Scrolls just far enough to bring the selected cell's row into view.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::RevealSelected()
{
    int  row    = (m_rows > 0 && m_selected >= 0) ? m_selected % m_rows : 0;
    int  top    = row * m_rowPx;
    int  bottom = top + m_rowPx;



    if (top < m_scrollTop)
    {
        ScrollTo (top);
    }
    else if (bottom > m_scrollTop + GetViewHeightPx())
    {
        ScrollTo (bottom - GetViewHeightPx());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::TryGetCellRect
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::TryGetCellRect (int position, RECT & rect) const
{
    int  column = (m_rows > 0) ? position / m_rows : 0;
    int  row    = (m_rows > 0) ? position % m_rows : 0;
    int  left   = (int) m_boundsDip.left + m_leftPx + column * m_cellWidthPx;
    int  top    = (int) m_boundsDip.top  + row * m_rowPx - m_scrollTop;



    if (position < 0 || position >= (int) m_cells.size() || m_rows <= 0)
    {
        return false;
    }

    rect = { left, top, left + m_cellWidthPx - m_scaler.ToPx (kGapDip), top + m_rowPx };

    return rect.bottom > m_boundsDip.top && rect.top < m_boundsDip.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::TryGetValueRect
//
//  From the first digit to the cell's end.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::TryGetValueRect (int position, RECT & rect) const
{
    float  fontPx = m_scaler.ToPxf (DensePaneList::kFontDip * m_zoom);
    int    lead   = m_scaler.ToPx (DensePaneList::kPadDip) + (int) std::ceil ((float) SoftRegisterLayout::kValueLeadChars * kAdvanceEm * fontPx);
    RECT   cell   = {};



    if (!TryGetCellRect (position, cell))
    {
        return false;
    }

    rect = { cell.left + lead, cell.top, cell.right, cell.bottom };

    return rect.left < rect.right;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::GetCellAt
//
////////////////////////////////////////////////////////////////////////////////

int SoftRegisterGrid::GetCellAt (POINT clientPx) const
{
    int  barPx    = m_hasScrollbar ? m_scaler.ToPx (kScrollbarDip) : 0;
    int  x        = clientPx.x - (int) m_boundsDip.left - m_leftPx;
    int  y        = clientPx.y - (int) m_boundsDip.top + m_scrollTop;
    int  column   = 0;
    int  row      = 0;
    int  position = 0;



    if (m_rows <= 0 || x < 0 || y < 0 || clientPx.x >= m_boundsDip.right - barPx || clientPx.y >= m_boundsDip.bottom)
    {
        return -1;
    }

    column   = x / m_cellWidthPx;
    row      = y / m_rowPx;
    position = column * m_rows + row;

    return (row < m_rows && column < m_columns && position < (int) m_cells.size()) ? position : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::ActivateSelected
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::ActivateSelected()
{
    std::optional<size_t>  index = GetSelectedIndex();



    if (index.has_value() && m_onActivate)
    {
        m_onActivate (*index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::TryGetTipAt (POINT clientPx, DxuiTip & tip) const
{
    int   position = GetCellAt (clientPx);
    RECT  cell     = {};



    if (position < 0 || m_cells[(size_t) position].tip.empty() || !TryGetCellRect (position, cell))
    {
        return false;
    }

    tip.text      = m_cells[(size_t) position].tip;
    tip.placement = DxuiTip::Placement::AtAnchor;
    tip.anchor    = cell;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::Paint
//
//  Each cell's text in the monospaced face, in the changed color when its
//  register changed since the last stop. The selected cell has a fill, and a
//  focus rectangle once a key has moved the focus here.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT   hr       = S_OK;
    RECT      bounds   = GetBounds();
    float     fontPx   = m_scaler.ToPxf (DensePaneList::kFontDip * m_zoom);
    float     padPx    = m_scaler.ToPxf (DensePaneList::kPadDip);
    float     viewX    = (float) bounds.left;
    float     viewY    = (float) bounds.top;
    float     viewW    = (float) (bounds.right - bounds.left);
    float     viewH    = (float) (bounds.bottom - bounds.top);
    uint32_t  selected = m_isFocused ? theme.ContentSelection() : theme.ContentSelectionInactive();
    RECT      cell     = {};



    painter.FillRect (viewX, viewY, viewW, viewH, theme.ContentBackground());
    painter.PushClip (viewX, viewY, viewW, viewH);

    for (int position = 0; position < (int) m_cells.size(); position++)
    {
        const Cell  & each = m_cells[(size_t) position];
        float         x    = 0.0f;
        float         y    = 0.0f;
        float         w    = 0.0f;
        float         h    = 0.0f;

        if (!TryGetCellRect (position, cell))
        {
            continue;
        }

        x = (float) cell.left;
        y = (float) cell.top;
        w = (float) (cell.right - cell.left);
        h = (float) (cell.bottom - cell.top);

        if (position == m_selected)
        {
            painter.FillRect (x, y, w, h, selected);
        }
        else if (position == m_hover)
        {
            painter.FillRect (x, y, w, h, theme.ContentHover());
        }

        hr = text.DrawString (each.text.c_str(), x + padPx, y, w - 2.0f * padPx, h, each.isChanged ? m_changedArgb : theme.Foreground(),
                              fontPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (position == m_selected && m_isFocused && IsFocusCueVisible())
        {
            painter.OutlineRect (x, y, w, h, kFocusEdgePx, theme.FocusRing());
        }
    }

    painter.PopClip();

    if (m_hasScrollbar)
    {
        m_scrollbar.Paint (painter, theme.ForegroundMuted());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::Tick
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterGrid::Tick (int64_t nowMs)
{
    (void) m_scrollbar.Tick (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::IsOverScrollbar
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::IsOverScrollbar (POINT clientPx) const
{
    return m_hasScrollbar && m_scrollbar.HitTest (clientPx.x, clientPx.y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::HandlePress
//
//  A press selects the cell under it. A second press on the same cell within
//  the double-click time calls the activate function.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::HandlePress (POINT at)
{
    int       position = GetCellAt (at);
    uint64_t  nowMs    = GetTickCount64();
    bool      isDouble = position >= 0 && position == m_clickCell && nowMs - m_clickMs <= GetDoubleClickTime();



    if (IsOverScrollbar (at))
    {
        m_scrollbar.OnMouseDown (at.x, at.y);
        ScrollTo (m_scrollbar.GetScrollPos());
        return true;
    }

    if (position < 0)
    {
        return true;
    }

    SetSelected (position);

    m_clickCell = isDouble ? -1 : position;
    m_clickMs   = nowMs;

    if (isDouble)
    {
        ActivateSelected();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::OnMouse (const DxuiMouseEvent & ev)
{
    POINT  at     = ev.positionDip;
    bool   isOver = PtInRect (&m_boundsDip, at) != FALSE;
    bool   isLeft = ev.button == DxuiMouseButton::Left;



    if (ev.kind == DxuiMouseEventKind::Up && m_scrollbar.IsDragging())
    {
        m_scrollbar.OnMouseUp();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move)
    {
        if (m_scrollbar.IsDragging())
        {
            m_scrollbar.OnMouseMove (at.x, at.y);
            ScrollTo (m_scrollbar.GetScrollPos());
            return true;
        }

        m_hover = isOver ? GetCellAt (at) : -1;
        (void) m_scrollbar.SetHover (IsOverScrollbar (at), at);
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        m_hover = -1;
        return false;
    }

    if (!isOver)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal)
    {
        ScrollTo (m_scrollTop - (int) std::lround (ev.wheelDelta * (float) (kWheelRows * m_rowPx)));
        return true;
    }

    return ev.kind == DxuiMouseEventKind::Down && isLeft && HandlePress (at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid::OnKey
//
//  The arrows, Home, End, Page Up and Page Down move the selection; Enter
//  and F2 call the activate function. A key with Ctrl or Alt is the window's.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterGrid::OnKey (const DxuiKeyEvent & ev)
{
    int   count   = (int) m_cells.size();
    bool  isMove  = ev.vk == VK_UP    || ev.vk == VK_DOWN || ev.vk == VK_LEFT || ev.vk == VK_RIGHT ||
                    ev.vk == VK_HOME  || ev.vk == VK_END  || ev.vk == VK_PRIOR || ev.vk == VK_NEXT;
    bool  isEdit  = ev.vk == VK_RETURN || ev.vk == VK_F2;



    if (ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt || count == 0 || (!isMove && !isEdit))
    {
        return false;
    }

    if (isEdit)
    {
        ActivateSelected();
        return true;
    }

    SetSelected (SoftRegisterLayout::GetNeighbor (m_selected, ev.vk, m_rows, count));
    return true;
}
