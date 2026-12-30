#include "Pch.h"

#include "CassoExplorer/Window/DriveCellTips.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::~DriveCellTips
//
////////////////////////////////////////////////////////////////////////////////

DriveCellTips::~DriveCellTips()
{
    m_tooltip.HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::SetHost
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::SetHost (DxuiHwndSource * popupHost, const DxuiScrollPanel * panel)
{
    m_panel = panel;

    m_tooltip.SetPopupHost (popupHost);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::Layout
//
//  A tip is taken down when its cell may have moved.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::Layout (const DxuiDpiScaler & scaler)
{
    m_scaler = scaler;

    m_tooltip.Layout (m_tooltip.GetBounds(), scaler);

    Hide();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::PaintSelection
//
//  A frame in the focus color around the selected cell, with the keyboard on
//  the control and the window's focus rectangle visible.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::PaintSelection (IDxuiPainter & painter, const IDxuiTheme & theme, bool isCueShown)
{
    RECT  cell = {};



    m_tooltip.SetTheme (theme);

    if (m_isFocused && isCueShown && m_selectedCol < m_cells.GetTipCols() && m_selectedRow < m_cells.GetTipRows())
    {
        cell = m_cells.GetTipRect (m_selectedCol, m_selectedRow);

        painter.OutlineRoundedRect ((float) cell.left, (float) cell.top, (float) (cell.right - cell.left), (float) (cell.bottom - cell.top),
                                    m_scaler.ToPxf (kSelectionRadiusDip), m_scaler.ToPxf (kSelectionDip), theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::PaintFramedCell
//
//  A rounded cell with a frame `linePx` wide. The frame is a fill with the
//  cell's fill inside it, because an outline drawn over a fill covers the
//  corners twice and makes them square.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::PaintFramedCell (IDxuiPainter & painter, const RECT & cell, float radiusPx, float linePx, uint32_t frame, uint32_t fill)
{
    float  x      = (float) cell.left;
    float  y      = (float) cell.top;
    float  width  = (float) (cell.right - cell.left);
    float  height = (float) (cell.bottom - cell.top);



    painter.FillRoundedRect (x, y, width, height, radiusPx, frame);

    if (fill != frame)
    {
        painter.FillRoundedRect (x + linePx, y + linePx, width - 2.0f * linePx, height - 2.0f * linePx, (std::max) (radiusPx - linePx, 0.0f), fill);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IDriveTipCells::TryFindTipCell
//
////////////////////////////////////////////////////////////////////////////////

bool IDriveTipCells::TryFindTipCell (POINT point, int & outCol, int & outRow) const
{
    bool  isFound = false;



    for (int row = 0; !isFound && row < GetTipRows(); row++)
    {
        for (int col = 0; !isFound && col < GetTipCols(); col++)
        {
            RECT  cell = GetTipRect (col, row);

            if (PtInRect (&cell, point))
            {
                outCol  = col;
                outRow  = row;
                isFound = true;
            }
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::HandleMouse
//
//  A press also selects its cell, so the arrow keys go on from it. A point
//  outside the panel's viewport is on no cell.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::HandleMouse (const DxuiMouseEvent & ev)
{
    POINT  point    = ev.positionDip;
    RECT   view     = (m_panel != nullptr) ? m_panel->GetViewportPx() : RECT {};
    bool   isInView = ev.kind != DxuiMouseEventKind::Leave && (m_panel == nullptr || PtInRect (&view, point));
    int    foundCol = -1;
    int    foundRow = -1;



    if (!isInView || !m_cells.TryFindTipCell (point, foundCol, foundRow))
    {
        Hide();
        return;
    }

    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_selectedCol = foundCol;
        m_selectedRow = foundRow;
    }

    Show (foundCol, foundRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::HandleKey
//
//  Escape takes the tip down, and is left for the window when none is shown.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveCellTips::HandleKey (const DxuiKeyEvent & ev)
{
    bool  isDown    = ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt;
    int   lastCol   = m_cells.GetTipCols() - 1;
    int   lastRow   = m_cells.GetTipRows() - 1;
    int   col       = m_selectedCol;
    int   row       = m_selectedRow;
    bool  isHandled = true;



    if (!isDown || lastCol < 0 || lastRow < 0)
    {
        return false;
    }

    if (ev.vk == VK_ESCAPE)
    {
        isHandled = IsShown();

        Hide();
        return isHandled;
    }

    switch (ev.vk)
    {
        case VK_LEFT:  col--;              break;
        case VK_RIGHT: col++;              break;
        case VK_UP:    row--;              break;
        case VK_DOWN:  row++;              break;
        case VK_HOME:  col = 0;            break;
        case VK_END:   col = lastCol;      break;
        default:       isHandled = false;  break;
    }

    if (isHandled)
    {
        m_selectedCol = std::clamp (col, 0, lastCol);
        m_selectedRow = std::clamp (row, 0, lastRow);

        Show (m_selectedCol, m_selectedRow);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::HandleFocus
//
//  The selected cell's tip appears with the focus rectangle, so a page that opens
//  with the focus on the control has no tip open.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::HandleFocus (bool isFocused, bool isCueShown)
{
    if (isFocused && !m_isFocused && m_cells.GetTipCols() > 0 && m_cells.GetTipRows() > 0)
    {
        m_selectedCol = std::clamp (m_selectedCol, 0, m_cells.GetTipCols() - 1);
        m_selectedRow = std::clamp (m_selectedRow, 0, m_cells.GetTipRows() - 1);

        if (isCueShown)
        {
            Show (m_selectedCol, m_selectedRow);
        }
    }
    else if (!isFocused && m_isFocused)
    {
        Hide();
    }

    m_isFocused = isFocused;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::GetSelectedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveCellTips::GetSelectedText() const
{
    bool  hasCell = m_selectedCol < m_cells.GetTipCols() && m_selectedRow < m_cells.GetTipRows();



    return hasCell ? m_cells.GetTipText (m_selectedCol, m_selectedRow) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::Update
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::Update()
{
    if (IsShown())
    {
        Show (m_shownCol, m_shownRow);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::Hide
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::Hide()
{
    if (IsShown())
    {
        m_shownCol = -1;
        m_shownRow = -1;

        m_tooltip.HideImmediate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips::Show
//
//  A cell that is gone takes the tip down.
//
////////////////////////////////////////////////////////////////////////////////

void DriveCellTips::Show (int col, int row)
{
    if (col >= m_cells.GetTipCols() || row >= m_cells.GetTipRows())
    {
        Hide();
        return;
    }

    m_shownCol = col;
    m_shownRow = row;

    m_tooltip.RequestShowNow (m_cells.GetTipRect (col, row), m_cells.GetTipText (col, row), (int64_t) GetTickCount64());
}
