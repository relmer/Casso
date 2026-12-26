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

    for (size_t at = 0; at < m_rows.size(); at++)
    {
        const Row           & row      = m_rows[at];
        bool                  isChosen = (int) at == m_chosen;
        float                 y        = (float) bounds.top + at * rowH;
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

    if (m_isFocused)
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
    bool  isRow   = row >= 0 && row < (int) m_rows.size() && m_rows[(size_t) row].id != kNoId;



    if (isRow)
    {
        Choose (row == m_chosen ? -1 : row);
    }

    return isRow;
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
    return m_chosen >= 0 ? m_rows[(size_t) m_chosen].name + L", " + m_rows[(size_t) m_chosen].value : L"Files";
}





