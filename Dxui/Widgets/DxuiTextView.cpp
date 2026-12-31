#include "Pch.h"
#include "Theme/DxuiTheme.h"

#include "DxuiTextView.h"
#include "Widgets/DxuiPopupMenu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::SetRows
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::SetRows (std::vector<Row> rows)
{
    m_layout.SetRows (std::move (rows));
    m_selection.Reset();
    m_pictures.ClearOutline();
    m_scroll.ResetTopLine();
    m_scroll.ResetLeftColumn();

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::SetPicture
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::SetPicture (int row, std::shared_ptr<const Picture> picture)
{
    std::shared_ptr<const Picture>  before;
    bool                            isRow      = row >= 0 && row < (int) m_layout.GetRows().size();
    bool                            isSameSize = false;



    if (!isRow)
    {
        return;
    }

    before     = m_layout.GetRows()[(size_t) row].picture;
    isSameSize = before != nullptr && picture != nullptr && before->width == picture->width && before->height == picture->height;

    m_layout.SetPicture (row, std::move (picture));

    if (!isSameSize)
    {
        Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::SetProportional
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::SetProportional (bool proportional)
{
    if (m_layout.SetProportional (proportional))
    {
        Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::SetNoWrap
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::SetNoWrap (bool noWrap)
{
    if (!m_layout.SetNoWrap (noWrap))
    {
        return;
    }

    m_scroll.ResetLeftColumn();

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::SetCellSize
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::SetCellSize (int widthPx, int heightPx)
{
    m_layout.SetCellSize (widthPx, heightPx);

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::GetTextColumns
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTextView::GetTextColumns (bool scrollbar) const
{
    int  width = (int) (m_boundsDip.right - m_boundsDip.left) - m_scaler.ToPx (s_kPadDip) * 2;



    width -= scrollbar ? m_scaler.ToPx (s_kScrollbarWidthDip) : 0;

    return (m_layout.GetCellWidthPx() > 0) ? (std::max) (1, (int) ((float) width / m_layout.GetCellAdvance())) : 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::Rebuild
//
//  The drawn lines, laid out again narrower if they turn out to require the
//  scrollbar.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::Rebuild()
{
    const std::vector<DxuiTextLayout::Line> &  lines   = m_layout.GetLines();
    int                                        topLine = m_scroll.GetTopLine();
    DxuiTextLayout::Line                       top     = (topLine >= 0 && topLine < (int) lines.size()) ? lines[(size_t) topLine] : DxuiTextLayout::Line();
    float                                      perDip  = m_scaler.ToPxf (1.0f);



    m_layout.ClearLines();
    m_scroll.SetHorzScrollbarVisible (false);

    if (!m_layout.HasCells())
    {
        return;
    }

    //  Proportional text is laid out once its characters are measured, by
    //  their places rather than by cells.
    if (m_layout.IsProportional())
    {
        if (!m_layout.IsMeasured())
        {
            return;
        }

        m_layout.BuildProportionalLines ((float) GetTextColumns (false) * m_layout.GetCellAdvance(), perDip);

        if (m_scroll.IsScrollbarVisible())
        {
            m_layout.BuildProportionalLines ((float) GetTextColumns (true) * m_layout.GetCellAdvance(), perDip);
        }
    }
    else
    {
        m_layout.BuildColumnCells();
        m_layout.BuildLines (GetTextColumns (false), perDip);

        if (m_scroll.IsScrollbarVisible())
        {
            m_layout.BuildLines (GetTextColumns (true), perDip);
        }

        //  The horizontal bar takes a line of height, which can bring on the
        //  vertical bar, which takes columns, so the layout runs twice.
        for (int pass = 0; m_layout.IsNoWrap() && pass < 2; pass++)
        {
            m_scroll.SetHorzScrollbarVisible (m_layout.GetContentColumns() > GetTextColumns (m_scroll.IsScrollbarVisible()));
        }
    }

    //  A new wrap moves every line, so the top is the line that now has the
    //  text the old top started with. After a zoom, the zoom's line is put
    //  back at its distance from the top, in lines of the new size.
    if (m_zoomAnchor.has_value() && !m_layout.GetLines().empty())
    {
        int  cellPx = m_layout.GetCellHeightPx();
        int  rows   = (cellPx > 0) ? m_zoomAnchor->offsetPx / cellPx : 0;

        m_scroll.SetTopLine ((std::max) (0, m_layout.FindLine (m_zoomAnchor->line) - rows));
        m_zoomAnchor.reset();
    }
    else
    {
        m_scroll.SetTopLine (m_layout.FindLine (top));
    }

    m_scroll.SetLeftColumn (m_scroll.GetLeftColumn());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::SetZoom
//
//  A new size is measured again on the next paint, unless the host set the
//  cells itself, so the line to keep in place is found now and restored by
//  the Rebuild that follows the measurement. A second zoom before that
//  paint uses the first one's line.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::SetZoom (float zoom, std::optional<POINT> anchor)
{
    const std::vector<DxuiTextLayout::Line> &  lines    = m_layout.GetLines();
    int                                        cellPx   = m_layout.GetCellHeightPx();
    int                                        offsetPx = 0;
    size_t                                     index    = 0;



    if (zoom == m_zoom || zoom <= 0.0f)
    {
        return;
    }

    if (!m_zoomAnchor.has_value() && !lines.empty())
    {
        if (anchor.has_value() && cellPx > 0)
        {
            offsetPx = (std::max) (0, (int) anchor->y - (int) GetTextOrigin().y);
        }

        index        = (std::min) ((size_t) (std::max) (0, m_scroll.GetTopLine()) + (size_t) (cellPx > 0 ? offsetPx / cellPx : 0), lines.size() - 1);
        m_zoomAnchor = ZoomAnchor { lines[index], offsetPx };
    }

    m_zoom = zoom;
    m_layout.ClearMeasurement();
    m_layout.ResetCellSize();

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;

    if (!m_layout.IsCellPinned() && m_layout.GetMeasuredDpi() != scaler.GetDpi())
    {
        m_layout.ResetCellSize();
        m_layout.ClearMeasurement();
    }

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::Measure
//
//  What Paint measures, done ahead of it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::Measure (IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiFontHandle  font = m_layout.IsProportional() ? theme.BodyFont() : theme.MonospaceFont();



    EnsureCellSize (text, theme);

    if (m_layout.IsProportional() && !m_layout.IsMeasured() && m_layout.GetCellWidthPx() > 0)
    {
        font.sizeDip = m_scaler.ToPxf (font.sizeDip * m_zoom);

        m_layout.MeasureCharacters (text, font);
        Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::GetContentHeightPx
//
//  Zero before the text is measured.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTextView::GetContentHeightPx() const
{
    int  bar   = m_scroll.IsHorzScrollbarVisible() ? m_scaler.ToPx (s_kScrollbarWidthDip) : 0;
    int  lineH = m_layout.GetCellHeightPx();



    return (lineH > 0) ? m_layout.GetLineCount() * lineH + m_scaler.ToPx (s_kPadDip) * 2 + bar : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::EnsureCellSize
//
//  Measured at the size the face is drawn at, so cells and glyphs match.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::EnsureCellSize (IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiFontHandle  font = m_layout.IsProportional() ? theme.BodyFont() : theme.MonospaceFont();



    if (m_layout.MeasureCellSize (text, m_scaler.ToPxf (font.sizeDip * m_zoom), font.face, m_scaler.GetDpi()))
    {
        Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiFontHandle  font = m_layout.IsProportional() ? theme.BodyFont() : theme.MonospaceFont();



    font.sizeDip *= m_zoom;

    EnsureCellSize (text, theme);

    painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                      (float) (m_boundsDip.right - m_boundsDip.left), (float) (m_boundsDip.bottom - m_boundsDip.top),
                      theme.ContentBackground());

    if (m_layout.GetCellWidthPx() <= 0 || m_layout.GetCellHeightPx() <= 0)
    {
        return;
    }

    font.sizeDip = m_scaler.ToPxf (font.sizeDip);

    if (m_layout.IsProportional() && !m_layout.IsMeasured() && m_layout.GetCellWidthPx() > 0)
    {
        m_layout.MeasureCharacters (text, font);
        Rebuild();
    }

    m_painter.Paint (painter, text, theme, font, m_iconFace, m_textStrength);
    m_scroll.Paint (painter, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::DoColumnsFit
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextView::DoColumnsFit() const
{
    return m_layout.DoColumnsFit ((float) GetTextColumns (m_scroll.IsScrollbarVisible()) * m_layout.GetCellAdvance());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::DoLongRowsFit
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextView::DoLongRowsFit() const
{
    return m_layout.DoLongRowsFit ((float) GetTextColumns (m_scroll.IsScrollbarVisible()) * m_layout.GetCellAdvance());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::OnMouse
//
//  The wheel and a press on a scrollbar scroll, the wheel and a drag on a
//  map picture zoom and pan it, and a press and drag elsewhere select. The
//  release of a right-click is left to the window, which opens the menu.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextView::OnMouse (const DxuiMouseEvent & ev)
{
    POINT  point   = ev.positionDip;
    bool   handled = false;
    bool   onBar   = false;



    switch (ev.kind)
    {
    case DxuiMouseEventKind::Wheel:
        //  Ctrl with the wheel over a zoomable picture zooms it, so the wheel
        //  alone scrolls past a map.
        handled = (ev.ctrl && !ev.wheelHorizontal && m_pictures.Zoom (point, ev.wheelDelta)) || m_scroll.OnWheel (ev);
        break;

    case DxuiMouseEventKind::Down:
        onBar = ev.button == DxuiMouseButton::Left && m_scroll.TryStartDrag (point, handled);

        if (ev.button == DxuiMouseButton::Right)
        {
            handled = m_contextMenu && PtInRect (&m_boundsDip, point) != FALSE;
        }
        else if (ev.button == DxuiMouseButton::Left && !onBar && GetLinkRowAt (point) >= 0)
        {
            m_pressedLink = GetLinkRowAt (point);
            handled       = true;
        }
        else if (ev.button == DxuiMouseButton::Left && !onBar && m_pictures.TryStartPan (point))
        {
            handled = true;
        }
        else if (ev.button == DxuiMouseButton::Left && !onBar)
        {
            m_selection.OnPress (point, ev.shift, (int64_t) GetTickCount64());
            handled = true;
        }

        break;

    case DxuiMouseEventKind::Move:
        if (m_pictures.IsPanning())
        {
            m_pictures.Pan (point);
            handled = true;
        }
        else if (!m_scroll.TryDrag (point, handled) && m_selection.OnDrag (point))
        {
            handled = true;
        }

        break;

    case DxuiMouseEventKind::Up:
        if (ev.button == DxuiMouseButton::Right)
        {
            break;
        }

        if (m_pressedLink >= 0)
        {
            if (GetLinkRowAt (point) == m_pressedLink)
            {
                m_onRowClick (m_pressedLink);
            }

            m_pressedLink = -1;
            handled       = true;
        }
        else if (m_pictures.IsPanning())
        {
            m_pictures.EndPan();
            handled = true;
        }
        else if (!m_scroll.TryEndDrag (handled) && m_selection.OnRelease())
        {
            handled = true;
        }

        break;

    default:
        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::TryGetContextMenu  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextView::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    if (!m_contextMenu || (!request.isKeyboard && !PtInRect (&m_boundsDip, request.pointPx)))
    {
        return false;
    }

    outItems = m_contextMenu();
    outAt    = request.isKeyboard ? GetTextOrigin() : request.pointPx;

    return !outItems.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiTextView::GetCursorForPoint (POINT clientPx) const
{
    return (GetLinkRowAt (clientPx) >= 0) ? IDC_HAND : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::GetLinkRowAt
//
//  The link row whose lines are under the point, or -1. A row is a link
//  only while a row click function is set.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTextView::GetLinkRowAt (POINT point) const
{
    POINT                        origin = GetTextOrigin();
    int                          lineH  = m_layout.GetCellHeightPx();
    int                          shown  = m_layout.GetLineCount() - m_scroll.GetTopLine();
    DxuiTextSelection::Position  pos;
    bool                         inside = false;



    inside = m_onRowClick && lineH > 0
          && point.x >= m_boundsDip.left && point.x < m_boundsDip.right
          && point.y >= origin.y && point.y < origin.y + shown * lineH;

    if (!inside)
    {
        return -1;
    }

    pos = m_selection.HitTest (point);

    return (pos.row >= 0 && pos.row < (int) m_layout.GetRows().size() && m_layout.GetRows()[(size_t) pos.row].link) ? pos.row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::GetTipAt
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextView::GetTipAt (POINT point, RECT & outSpan) const
{
    POINT         origin = GetTextOrigin();
    int           lineH  = m_layout.GetCellHeightPx();
    int           index  = (lineH > 0 && point.y >= origin.y) ? m_scroll.GetTopLine() + (point.y - origin.y) / lineH : -1;
    std::wstring  tip;



    if (!PtInRect (&m_boundsDip, point) || index < 0 || index >= m_layout.GetLineCount())
    {
        return tip;
    }

    const DxuiTextLayout::Line &  line = m_layout.GetLines()[(size_t) index];
    const Row &                   row  = m_layout.GetRows()[(size_t) line.row];
    float                         left = (float) origin.x - (float) m_scroll.GetLeftColumn() * m_layout.GetCellAdvance()
                                       + m_layout.GetLineShift (index, GetTextColumns (m_scroll.IsScrollbarVisible()));

    for (const DxuiTextLayout::Span & span : row.spans)
    {
        bool   isLast = span.cell == (int) row.cells.size() - 1;
        int    first  = isLast ? line.start : 0;
        int    end    = isLast ? line.start + line.length : span.start + span.length;
        int    from   = (std::max) (first, span.start);
        int    to     = (std::min) (end, span.start + span.length);
        float  x      = left + m_layout.GetCellX (row, span.cell);
        RECT   drawn  = {};

        if (span.tip.empty() || from >= to || (!isLast && !line.first))
        {
            continue;
        }

        drawn.left   = (LONG) (x + m_layout.GetCharsPx (line.row, span.cell, first, from));
        drawn.right  = (LONG) (x + m_layout.GetCharsPx (line.row, span.cell, first, to));
        drawn.top    = origin.y + (index - m_scroll.GetTopLine()) * lineH;
        drawn.bottom = drawn.top + lineH;

        if (PtInRect (&drawn, point))
        {
            tip     = span.tip;
            outSpan = drawn;
            break;
        }
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::QueryCommand
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextView::QueryCommand (DxuiStandardCommand command, bool & outEnabled) const
{
    bool  handled = false;



    if (command == DxuiStandardCommand::Copy)
    {
        outEnabled = m_selection.HasSelection();
        handled    = true;
    }
    else if (command == DxuiStandardCommand::SelectAll)
    {
        outEnabled = !m_layout.GetRows().empty();
        handled    = true;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView::InvokeCommand
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextView::InvokeCommand (DxuiStandardCommand command)
{
    bool  enabled = false;
    bool  handled = QueryCommand (command, enabled);



    if (handled && enabled && command == DxuiStandardCommand::Copy)
    {
        m_selection.CopySelection (m_hwnd);
    }
    else if (handled && enabled && command == DxuiStandardCommand::SelectAll)
    {
        m_selection.SelectAll();
    }

    return handled;
}
