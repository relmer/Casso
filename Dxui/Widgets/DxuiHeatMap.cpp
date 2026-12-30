#include "Pch.h"

#include "Widgets/DxuiHeatMap.h"

#include "Render/IDxuiPainter.h"
#include "Theme/DxuiColor.h"
#include "Theme/IDxuiTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::DxuiHeatMap
//
//  A Tab stop.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHeatMap::DxuiHeatMap()
{
    m_focusable = true;

    m_values.assign ((size_t) m_rows * (size_t) m_cols, kNoValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::SetGrid
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::SetGrid (int rows, int cols)
{
    m_rows = std::max (rows, 1);
    m_cols = std::max (cols, 1);

    m_values.assign ((size_t) m_rows * (size_t) m_cols, kNoValue);

    SetSelectedCell (kNoCell, kNoCell);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::SetValue
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::SetValue (int row, int col, float value)
{
    if (IsInGrid (row, col))
    {
        m_values[(size_t) row * (size_t) m_cols + (size_t) col] = std::clamp (value, 0.0f, 1.0f);

        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::ClearValue
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::ClearValue (int row, int col)
{
    if (IsInGrid (row, col))
    {
        m_values[(size_t) row * (size_t) m_cols + (size_t) col] = kNoValue;

        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::ClearValues
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::ClearValues()
{
    std::fill (m_values.begin(), m_values.end(), kNoValue);

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::SetSelectedCell
//
//  A cell outside the grid clears the selection. The callback is called only
//  when the selection changes.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::SetSelectedCell (int row, int col)
{
    bool  isInGrid = IsInGrid (row, col);
    int   newRow   = isInGrid ? row : kNoCell;
    int   newCol   = isInGrid ? col : kNoCell;



    if (newRow != m_selectedRow || newCol != m_selectedCol)
    {
        m_selectedRow = newRow;
        m_selectedCol = newCol;

        Invalidate();

        if (m_onSelect)
        {
            m_onSelect (m_selectedRow, m_selectedCol);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetValue
//
////////////////////////////////////////////////////////////////////////////////

float DxuiHeatMap::GetValue (int row, int col) const
{
    return IsInGrid (row, col) ? m_values[(size_t) row * (size_t) m_cols + (size_t) col] : kNoValue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::HasValue
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHeatMap::HasValue (int row, int col) const
{
    return GetValue (row, col) >= 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetValueColor
//
//  The control background at 0 to the accent color at 1, blended per channel.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DxuiHeatMap::GetValueColor (float value, const IDxuiTheme & theme)
{
    uint32_t  color = theme.Background();



    if (value >= 0.0f)
    {
        color = DxuiColor::Lerp (theme.ControlBackground(), theme.Accent(), std::min (value, 1.0f));
    }

    return color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetPlot
//
//  The area the cells fill: the bounds less the inset.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::GetPlot (float & outLeft, float & outTop, float & outWidth, float & outHeight) const
{
    float  inset = m_scaler.ToPxf (kInsetDip);



    outLeft   = (float) m_boundsDip.left + inset;
    outTop    = (float) m_boundsDip.top  + inset;
    outWidth  = std::max ((float) (m_boundsDip.right  - m_boundsDip.left) - 2.0f * inset, 0.0f);
    outHeight = std::max ((float) (m_boundsDip.bottom - m_boundsDip.top)  - 2.0f * inset, 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetCellRect
//
//  The grid's cells are equal, and each is the plot's share rounded to
//  pixels.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiHeatMap::GetCellRect (int row, int col) const
{
    RECT   rect    = {};
    float  left    = 0.0f;
    float  top     = 0.0f;
    float  width   = 0.0f;
    float  height  = 0.0f;
    float  cellW   = 0.0f;
    float  cellH   = 0.0f;



    if (IsInGrid (row, col))
    {
        GetPlot (left, top, width, height);

        cellW = width  / (float) m_cols;
        cellH = height / (float) m_rows;

        rect.left   = (int) std::lround (left + cellW * (float) col);
        rect.top    = (int) std::lround (top  + cellH * (float) row);
        rect.right  = (int) std::lround (left + cellW * (float) (col + 1));
        rect.bottom = (int) std::lround (top  + cellH * (float) (row + 1));
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetCellAt
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::GetCellAt (int x, int y, int & outRow, int & outCol) const
{
    float  left     = 0.0f;
    float  top      = 0.0f;
    float  width    = 0.0f;
    float  height   = 0.0f;
    float  fx       = (float) x;
    float  fy       = (float) y;
    bool   isInside = false;



    outRow = kNoCell;
    outCol = kNoCell;

    GetPlot (left, top, width, height);

    isInside = width > 0.0f && height > 0.0f && fx >= left && fx < left + width && fy >= top && fy < top + height;

    if (isInside)
    {
        outCol = std::min ((int) ((fx - left) / (width  / (float) m_cols)), m_cols - 1);
        outRow = std::min ((int) ((fy - top)  / (height / (float) m_rows)), m_rows - 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetCellText
//
//  "Row 3, column 2: 75%", or "no data" in place of the percentage.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiHeatMap::GetCellText (int row, int col) const
{
    float         value   = GetValue (row, col);
    std::wstring  text;



    if (IsInGrid (row, col))
    {
        text = (value >= 0.0f)
             ? std::format (L"Row {}, column {}: {}%", row + 1, col + 1, (int) std::lround (value * 100.0f))
             : std::format (L"Row {}, column {}: no data", row + 1, col + 1);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::IsInGrid
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHeatMap::IsInGrid (int row, int col) const
{
    return row >= 0 && row < m_rows && col >= 0 && col < m_cols;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::Invalidate
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::Invalidate()
{
    m_isInvalidated = true;

    if (m_onInvalidate)
    {
        m_onInvalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::Paint
//
//  The background and border, then each cell inset by half the gap on every
//  side, then the selected cell's outline: the focus ring while the control
//  has focus and its cue is visible, otherwise a thin outline in the body
//  color. Clears the invalidated flag.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::Paint (IDxuiPainter & painter, IDxuiTextRenderer & /*text*/, const IDxuiTheme & theme)
{
    RECT      bounds    = GetBounds();
    RECT      cell      = {};
    float     x         = (float) bounds.left;
    float     y         = (float) bounds.top;
    float     w         = (float) (bounds.right  - bounds.left);
    float     h         = (float) (bounds.bottom - bounds.top);
    float     halfGap   = m_scaler.ToPxf (kCellGapDip) / 2.0f;
    uint32_t  fill      = 0;
    bool      hasFocus  = m_isFocused && IsFocusCueVisible();



    m_isInvalidated = false;

    if (!IsVisible() || w <= 0.0f || h <= 0.0f)
    {
        return;
    }

    painter.FillRect    (x, y, w, h, theme.Background());
    painter.OutlineRect (x, y, w, h, 1.0f, theme.Border());

    for (int row = 0; row < m_rows; row++)
    {
        for (int col = 0; col < m_cols; col++)
        {
            cell = GetCellRect (row, col);
            fill = GetValueColor (GetValue (row, col), theme);
            fill = m_isFaded ? m_fade.GetColor ((size_t) (row * m_cols + col), fill) : fill;

            painter.FillRect ((float) cell.left + halfGap,
                              (float) cell.top  + halfGap,
                              (float) (cell.right  - cell.left) - 2.0f * halfGap,
                              (float) (cell.bottom - cell.top)  - 2.0f * halfGap,
                              fill);
        }
    }

    m_isInvalidated = m_fade.IsActive();

    if (IsInGrid (m_selectedRow, m_selectedCol))
    {
        cell = GetCellRect (m_selectedRow, m_selectedCol);

        painter.OutlineRect ((float) cell.left,
                             (float) cell.top,
                             (float) (cell.right  - cell.left),
                             (float) (cell.bottom - cell.top),
                             m_scaler.ToPxf (hasFocus ? kFocusRingDip : kSelectionDip),
                             hasFocus ? theme.FocusRing() : theme.Foreground());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::OnMouse
//
//  A left press on a cell selects it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHeatMap::OnMouse (const DxuiMouseEvent & ev)
{
    int   row     = kNoCell;
    int   col     = kNoCell;
    bool  handled = false;



    if (m_enabled && ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        GetCellAt (ev.positionDip.x, ev.positionDip.y, row, col);

        handled = row != kNoCell;

        if (handled)
        {
            SetSelectedCell (row, col);
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::OnKey
//
//  Arrows move one cell and stop at the edges. Home and End go to the first
//  and last cell of the row, and with Ctrl to the first and last cell of the
//  grid. With no cell selected, an arrow selects the first cell.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHeatMap::OnKey (const DxuiKeyEvent & ev)
{
    int   row          = m_selectedRow;
    int   col          = m_selectedCol;
    bool  hasSelection = IsInGrid (m_selectedRow, m_selectedCol);
    bool  handled      = m_enabled && m_isFocused && ev.kind == DxuiKeyEventKind::Down;



    if (handled)
    {
        switch (ev.vk)
        {
            case VK_LEFT:   col = std::max (col - 1, 0);          break;
            case VK_RIGHT:  col = std::min (col + 1, m_cols - 1); break;
            case VK_UP:     row = std::max (row - 1, 0);          break;
            case VK_DOWN:   row = std::min (row + 1, m_rows - 1); break;
            case VK_HOME:   col = 0;                              break;
            case VK_END:    col = m_cols - 1;                     break;
            default:        handled = false;                      break;
        }
    }

    if (handled && ev.ctrl && ev.vk == VK_HOME)
    {
        row = 0;
    }
    else if (handled && ev.ctrl && ev.vk == VK_END)
    {
        row = m_rows - 1;
    }

    if (handled && !hasSelection && !ev.ctrl)
    {
        row = 0;
        col = 0;
    }

    if (handled)
    {
        SetSelectedCell (row, col);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::OnFocusChanged
//
//  Focus with no cell selected selects the first.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHeatMap::OnFocusChanged (bool focused)
{
    m_isFocused = focused;

    if (focused && m_selectedRow == kNoCell)
    {
        SetSelectedCell (0, 0);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap::GetAccessibleName
//
//  The selected cell's text, or "Heat map" with no selection.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiHeatMap::GetAccessibleName() const
{
    return IsInGrid (m_selectedRow, m_selectedCol) ? GetCellText (m_selectedRow, m_selectedCol) : std::wstring (L"Heat map");
}
