#include "Pch.h"

#include "CassoExplorer/Window/DriveHistoryList.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::SetRows
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryList::SetRows (std::vector<DriveHistoryRow> rows)
{
    m_rows     = std::move (rows);
    m_selected = 0;
    m_hovered  = -1;
    m_pressed  = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryList::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);

    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::GetRowRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveHistoryList::GetRowRect (int row) const
{
    RECT  bounds = GetBounds();
    int   rowH   = m_scaler.ToPx (kRowDip);



    return RECT { bounds.left, bounds.top + row * rowH, bounds.right, bounds.top + (row + 1) * rowH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryList::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    for (int row = 0; row < (int) m_rows.size(); row++)
    {
        PaintRow (painter, text, theme, row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::PaintRow
//
//
//  A line above the row, and the fill of the row under the pointer. With the
//  keyboard on the list, the selected row has the focus frame.
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryList::PaintRow (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, int row) const
{
    constexpr float          kHalf  = 0.5f;
    const DriveHistoryRow  & run    = m_rows[(size_t) row];
    RECT                     rect   = GetRowRect (row);
    HRESULT                  hr     = S_OK;
    float                    left   = (float) rect.left;
    float                    top    = (float) rect.top;
    float                    width  = (float) (rect.right - rect.left);
    float                    height = (float) (rect.bottom - rect.top);
    float                    line   = (float) (std::max) (1, m_scaler.ToPx (1));
    float                    radius = m_scaler.ToPxf (kRadiusDip);
    float                    pad    = m_scaler.ToPxf ((float) kPadDip);
    float                    lineH  = m_scaler.ToPxf ((float) kLineDip);
    float                    dotPx  = DxuiStatusDot::GetDiameterPx (m_scaler);
    float                    textX  = left + 2.0f * pad + dotPx;
    float                    right  = left + width - pad;
    float                    first  = top + (height - 2.0f * lineH) * kHalf;
    float                    x      = textX;
    std::wstring             reason;



    painter.FillRect (left, top, width, line, theme.Border());

    if (row == m_hovered)
    {
        painter.FillRoundedRect (left, top + line, width, height - line, radius, theme.HoverBackground());
    }

    if (m_isFocused && IsFocusCueVisible() && row == m_selected)
    {
        painter.OutlineRoundedRect (left, top + line, width, height - line, radius, 2.0f * line, theme.FocusRing());
    }

    DxuiStatusDot::Draw (painter, m_scaler, left + pad + dotPx * kHalf, first + lineH * kHalf, DriveTestTreeModel::GetHealthColor (run.health, theme));

    for (const Column & column : { Column { &run.resultText, kResultDip, DxuiFontWeight::SemiBold }, Column { &run.dateText, kDateDip }, Column { &run.kindText, kKindDip }, Column { &run.diskText, 0 } })
    {
        float         columnW = (column.widthDip > 0) ? (std::min) (m_scaler.ToPxf ((float) column.widthDip), right - x) : right - x;
        std::wstring  value   = DxuiTextElide::ToWidth (text, *column.text, m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(), columnW, DxuiElide::Tail);



        hr = text.DrawString (value.c_str(), x, first, columnW, lineH, theme.Foreground(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, column.weight, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        x += columnW;
    }

    reason = DxuiTextElide::ToWidth (text, run.reasonText, m_scaler.ToPxf (kReasonDip), DxuiTheme::GetUiFace(), right - textX, DxuiElide::Tail);

    hr = text.DrawString (reason.c_str(), textX, first + lineH, right - textX, lineH, theme.ForegroundMuted(), m_scaler.ToPxf (kReasonDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::FindRow
//
////////////////////////////////////////////////////////////////////////////////

int DriveHistoryList::FindRow (POINT point) const
{
    RECT  bounds = GetBounds();
    int   row    = PtInRect (&bounds, point) ? (point.y - bounds.top) / (std::max) (1, m_scaler.ToPx (kRowDip)) : -1;



    return row < (int) m_rows.size() ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool DriveHistoryList::OnMouse (const DxuiMouseEvent & ev)
{
    int   row    = (ev.kind != DxuiMouseEventKind::Leave) ? FindRow (ev.positionDip) : -1;
    bool  isLeft = ev.button == DxuiMouseButton::Left;
    int   start  = m_pressed;



    m_hovered = row;

    if (ev.kind == DxuiMouseEventKind::Down && isLeft)
    {
        m_pressed  = row;
        m_selected = (row >= 0) ? row : m_selected;

        return row >= 0;
    }

    if (ev.kind == DxuiMouseEventKind::Up && isLeft && start >= 0)
    {
        m_pressed = -1;

        if (row == start)
        {
            OpenRow (row);
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DriveHistoryList::OnKey (const DxuiKeyEvent & ev)
{
    bool  isDown    = ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt;
    int   last      = (int) m_rows.size() - 1;
    int   row       = m_selected;
    bool  isHandled = true;



    if (!isDown || last < 0)
    {
        return false;
    }

    switch (ev.vk)
    {
        case VK_UP:      row--;                 break;
        case VK_DOWN:    row++;                 break;
        case VK_HOME:    row = 0;               break;
        case VK_END:     row = last;            break;
        case VK_SPACE:
        case VK_RETURN:  OpenRow (m_selected);  break;
        default:         isHandled = false;     break;
    }

    row = std::clamp (row, 0, last);

    if (row != m_selected)
    {
        m_selected = row;

        if (m_onReveal)
        {
            m_onReveal (GetRowRect (row));
        }
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::OpenRow
//
////////////////////////////////////////////////////////////////////////////////

void DriveHistoryList::OpenRow (int row)
{
    if (m_onOpen && row >= 0 && row < (int) m_rows.size())
    {
        m_onOpen (m_rows[(size_t) row].runId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DriveHistoryList::GetCursorForPoint (POINT clientPx) const
{
    return (FindRow (clientPx) >= 0) ? IDC_HAND : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList::GetAccessibleName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveHistoryList::GetAccessibleName() const
{
    std::wstring  name = L"Runs";



    if (m_selected < (int) m_rows.size())
    {
        const DriveHistoryRow  & row = m_rows[(size_t) m_selected];



        name = row.resultText + L", " + row.dateText + L", " + row.kindText + L", " + row.diskText + L", " + row.reasonText;
    }

    return name;
}
