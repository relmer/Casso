#include "Pch.h"

#include "CassoExplorer/Window/DiskFileList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::SetRows
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::SetRows (const std::vector<Row> & rows)
{
    m_rows   = rows;
    m_chosen = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::SetSummary
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::SetSummary (const std::wstring & summary, ResizeFn onResized)
{
    m_summary   = summary;
    m_onResized = std::move (onResized);
    m_isOpen    = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::SetOpen
//
//  The chosen file isn't chosen after the list closes, since its row is out of
//  view.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::SetOpen (bool isOpen)
{
    if (isOpen == m_isOpen || m_summary.empty())
    {
        return;
    }

    if (!isOpen && m_chosen >= 0)
    {
        Choose (-1);
    }

    m_isOpen = isOpen;

    if (m_onResized)
    {
        m_onResized();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::PaintSummary
//
//  The line has an arrow at the left, which points down when the list is open.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::PaintSummary (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    RECT   bounds = GetBounds();
    float  left   = (float) bounds.left;
    float  width  = (float) (bounds.right - bounds.left);
    float  rowH   = (float) m_scaler.ToPx (kRowDip);
    float  pad    = m_scaler.ToPxf (kPadDip);
    float  arrow  = m_scaler.ToPxf (kArrowDip);
    float  half   = arrow * 0.5f;
    float  thick  = (std::max) (1.0f, m_scaler.ToPxf (1.0f));
    float  x      = left + pad + half;
    float  y      = (float) bounds.top + rowH * 0.5f;
    float  textX  = left + 2.0f * pad + arrow;



    painter.FillRect (left, (float) bounds.top, width, (float) (std::max) (1, m_scaler.ToPx (1)), theme.Border());

    if (m_isOpen)
    {
        DxuiStroke::Segment (painter, x - half, y - half * 0.5f, x, y + half * 0.5f, thick, theme.Foreground());
        DxuiStroke::Segment (painter, x + half, y - half * 0.5f, x, y + half * 0.5f, thick, theme.Foreground());
    }
    else
    {
        DxuiStroke::Segment (painter, x - half * 0.5f, y - half, x + half * 0.5f, y, thick, theme.Foreground());
        DxuiStroke::Segment (painter, x - half * 0.5f, y + half, x + half * 0.5f, y, thick, theme.Foreground());
    }

    text.DrawString (m_summary.c_str(), textX, (float) bounds.top, left + width - textX, rowH, theme.Foreground(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                     DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   bounds = GetBounds();
    float  left   = (float) bounds.left;
    float  width  = (float) (bounds.right - bounds.left);
    float  rowH   = (float) m_scaler.ToPx (kRowDip);
    float  pad    = m_scaler.ToPxf (kPadDip);
    float  font   = m_scaler.ToPxf (kFontDip);
    float  line   = (float) (std::max) (1, m_scaler.ToPx (1));
    float  room   = width - 2.0f * pad;



    if (!IsVisible())
    {
        return;
    }

    if (!m_summary.empty())
    {
        PaintSummary (painter, text, theme);
    }

    for (size_t at = 0; m_isOpen && at < m_rows.size(); at++)
    {
        const Row           & row      = m_rows[at];
        bool                  isChosen = (int) at == m_chosen;
        float                 y        = (float) bounds.top + (at + GetFirstLine()) * rowH;
        const std::wstring  & value    = isChosen && !m_chosenText.empty() ? m_chosenText : row.value;
        float                 valueW   = 0.0f;
        float                 valueH   = 0.0f;
        float                 nameW    = 0.0f;
        std::wstring          name;
        HRESULT               hr       = S_OK;

        //  The name has the rest of the row's width.
        hr     = text.MeasureString (value.c_str(), font, DxuiTheme::GetUiFace(), valueW, valueH);
        valueW = FAILED (hr) ? room * (1.0f - kValueShare) : (std::min) (std::ceil (valueW), room * kValueShare);
        nameW  = room - valueW - pad;
        name   = DxuiTextElide::ToWidth (text, row.name, font, DxuiTheme::GetUiFace(), nameW, DxuiElide::Tail);

        painter.FillRect (left, y, width, line, theme.Border());

        if (isChosen)
        {
            painter.FillRoundedRect (left, y + line, width, rowH - line, m_scaler.ToPxf (kRadiusDip), theme.SelectionBackground());
        }

        text.DrawString (name.c_str(), left + pad, y, nameW, rowH, theme.Foreground(), font, DxuiTheme::GetUiFace(),
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        text.DrawString (value.c_str(), left + pad + room - valueW, y, valueW, rowH, isChosen ? theme.Foreground() : theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    if (m_isFocused && IsFocusCueVisible())
    {
        painter.OutlineRoundedRect (left, (float) bounds.top, width, (float) (bounds.bottom - bounds.top), m_scaler.ToPxf (kRadiusDip), line, theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileList::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds  = GetBounds();
    bool  isPress = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && PtInRect (&bounds, ev.positionDip);
    int   row     = isPress ? (ev.positionDip.y - bounds.top) / (std::max) (1, m_scaler.ToPx (kRowDip)) : -1;
    bool  isLine  = isPress && row < GetFirstLine();
    bool  isRow   = false;



    row  -= GetFirstLine();
    isRow = isPress && m_isOpen && row >= 0 && row < (int) m_rows.size() && m_rows[(size_t) row].id != kNoId;

    if (isLine)
    {
        SetOpen (!m_isOpen);
    }
    else if (isRow)
    {
        Choose (row == m_chosen ? -1 : row);
    }

    return isLine || isRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileList::OnKey (const DxuiKeyEvent & ev)
{
    bool  isDown    = ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt;
    int   last      = (int) m_rows.size() - 1;
    int   row       = m_chosen;
    bool  isHandled = isDown;



    if (!isDown)
    {
        return false;
    }

    if (!m_summary.empty() && (ev.vk == VK_RIGHT || ev.vk == VK_LEFT))
    {
        SetOpen (ev.vk == VK_RIGHT);
        return true;
    }

    if (!m_summary.empty() && m_chosen < 0 && (ev.vk == VK_SPACE || ev.vk == VK_RETURN))
    {
        SetOpen (!m_isOpen);
        return true;
    }

    if (!m_isOpen)
    {
        return false;
    }

    switch (ev.vk)
    {
        case VK_UP:      row = m_chosen < 0 ? FindRow (last, -1) : FindRow (m_chosen - 1, -1);  break;
        case VK_DOWN:    row = FindRow (m_chosen + 1, 1);                                       break;
        case VK_HOME:    row = FindRow (0, 1);                                                  break;
        case VK_END:     row = FindRow (last, -1);                                              break;
        case VK_SPACE:
        case VK_RETURN:  row = m_chosen < 0 ? FindRow (0, 1) : -1;                              break;
        default:         isHandled = false;                                                     break;
    }

    if (isHandled && row != m_chosen && (row >= 0 || ev.vk == VK_SPACE || ev.vk == VK_RETURN))
    {
        Choose (row);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::FindRow
//
//  The first row with an id from `from` in steps of `step`, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int DiskFileList::FindRow (int from, int step) const
{
    int  row = from;



    while (row >= 0 && row < (int) m_rows.size() && m_rows[(size_t) row].id == kNoId)
    {
        row += step;
    }

    return row < (int) m_rows.size() ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::Choose
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileList::Choose (int row)
{
    m_chosen = row;

    if (m_onChoose)
    {
        m_onChoose (GetChosenId());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList::GetAccessibleName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskFileList::GetAccessibleName() const
{
    return m_chosen >= 0 ? m_rows[(size_t) m_chosen].name + L", " + m_rows[(size_t) m_chosen].value : m_summary.empty() ? std::wstring (L"Files") : m_summary;
}





