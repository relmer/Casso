#include "Pch.h"

#include "CassoExplorer/Window/Panes/DriveTestHomeList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::SetRows
//
//  The keyboard stays on the same drive when it is in the new rows.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeList::SetRows (std::vector<DriveTestHomeRow> rows)
{
    std::string  driveId = (m_row >= 0 && m_row < (int) m_rows.size()) ? m_rows[(size_t) m_row].driveId : std::string();



    m_rows    = std::move (rows);
    m_row     = FindDriveRow (kNoRow, 1);
    m_hover   = kNoRow;
    m_pressed = kNoRow;

    for (int row = 0; row < (int) m_rows.size(); row++)
    {
        if (!driveId.empty() && m_rows[(size_t) row].driveId == driveId)
        {
            m_row = row;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::SetFocused
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeList::SetFocused (bool isFocused)
{
    m_isFocused = isFocused;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::GetHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestHomeList::GetHeightPx (const DxuiDpiScaler & scaler) const
{
    return (int) m_rows.size() * scaler.ToPx (kRowDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::GetRowRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveTestHomeList::GetRowRect (int row) const
{
    RECT  bounds = GetBounds();
    int   height = m_scaler.ToPx (kRowDip);



    return RECT { bounds.left, bounds.top + row * height, bounds.right, bounds.top + (row + 1) * height };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeList::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);

    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeList::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    for (int row = 0; row < (int) m_rows.size(); row++)
    {
        PaintRow (row, painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::PaintRow
//
//  A computer's row has its label. A drive's is indented under it, with the kind
//  after the label and the date at the right.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeList::PaintRow (int row, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float           kHalf   = 0.5f;
    HRESULT                   hr      = S_OK;
    const DriveTestHomeRow  & item    = m_rows[(size_t) row];
    RECT                      rect    = GetRowRect (row);
    float                     x       = (float) rect.left;
    float                     y       = (float) rect.top;
    float                     w       = (float) (rect.right - rect.left);
    float                     h       = (float) (rect.bottom - rect.top);
    float                     fontPx  = m_scaler.ToPxf (kFontDip);
    float                     radius  = m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip);
    float                     pad     = m_scaler.ToPxf ((float) kPadDip);
    float                     gap     = m_scaler.ToPxf ((float) kDotGapDip);
    float                     dotPx   = DxuiStatusDot::GetDiameterPx (m_scaler);
    float                     left    = x + pad;
    float                     dateW   = m_scaler.ToPxf ((float) kDateDip);
    float                     labelW  = 0.0f;
    float                     labelH  = 0.0f;
    float                     room    = 0.0f;



    if (item.IsComputer())
    {
        hr = text.DrawString (item.label.c_str(), left, y, w - 2.0f * pad, h, theme.HeadingForeground(), fontPx, DxuiTheme::GetUiFace(),
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
        return;
    }

    if (row == m_hover)
    {
        painter.FillRoundedRect (x, y, w, h, radius, theme.HoverBackground());
    }

    if (row == GetFocusRow() && IsFocusCueVisible())
    {
        painter.OutlineRoundedRect (x, y, w, h, radius, m_scaler.ToPxf (2.0f), theme.FocusRing());
    }

    left += m_scaler.ToPxf ((float) kIndentDip);

    DxuiStatusDot::Draw (painter, m_scaler, left + dotPx * kHalf, y + h * kHalf, DriveTestTreeModel::GetHealthColor (item.health, theme));

    left += dotPx + gap;
    room  = (std::max) (0.0f, x + w - pad - dateW - left);
    hr    = text.MeasureString (item.label.c_str(), fontPx, DxuiTheme::GetUiFace(), labelW, labelH);

    labelW = SUCCEEDED (hr) ? (std::min) (std::ceil (labelW), room) : room * kHalf;

    hr = text.DrawString (item.label.c_str(), left, y, labelW, h, theme.Foreground(), fontPx, DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (item.kind.c_str(), left + labelW + gap, y, (std::max) (0.0f, room - labelW - gap), h, theme.ForegroundMuted(), fontPx, DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString ((L"Last test " + item.lastTest).c_str(), x + w - pad - dateW, y, dateW, h, theme.ForegroundMuted(), fontPx, DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::OnMouse
//
//  A drive opens on the release, so a press that moves off its row does nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomeList::OnMouse (const DxuiMouseEvent & ev)
{
    int   row     = (ev.kind != DxuiMouseEventKind::Leave) ? HitTestDrive (ev.positionDip) : kNoRow;
    bool  isLeft  = ev.button == DxuiMouseButton::Left;
    int   pressed = m_pressed;



    m_hover = row;

    if (ev.kind == DxuiMouseEventKind::Down && isLeft)
    {
        m_pressed = row;

        if (row != kNoRow)
        {
            m_row = row;
        }

        return row != kNoRow;
    }

    if (ev.kind == DxuiMouseEventKind::Up && isLeft && pressed != kNoRow)
    {
        m_pressed = kNoRow;

        if (row == pressed)
        {
            OpenRow (row);
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestHomeList::OnKey (const DxuiKeyEvent & ev)
{
    int   next      = kNoRow;
    bool  isHandled = true;



    if (ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt)
    {
        return false;
    }

    switch (ev.vk)
    {
        case VK_UP:     next = FindDriveRow (m_row, -1);                  break;
        case VK_DOWN:   next = FindDriveRow (m_row, 1);                   break;
        case VK_HOME:   next = FindDriveRow (kNoRow, 1);                  break;
        case VK_END:    next = FindDriveRow ((int) m_rows.size(), -1);    break;
        case VK_RETURN:
        case VK_SPACE:  OpenRow (m_row);                                  break;
        default:        isHandled = false;                                break;
    }

    if (next != kNoRow)
    {
        m_row = next;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DriveTestHomeList::GetCursorForPoint (POINT clientPx) const
{
    return (HitTestDrive (clientPx) != kNoRow) ? IDC_HAND : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::GetAccessibleName
//
//  The drive with the keyboard, with its health, which the dot has as a color.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestHomeList::GetAccessibleName() const
{
    std::wstring  name = L"Tested drives";



    if (GetFocusRow() != kNoRow)
    {
        const DriveTestHomeRow  & row = m_rows[(size_t) m_row];



        name = row.label + L", " + DriveTestTreeModel::GetHealthText (row.health) + L", last test " + row.lastTest;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::OpenRow
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeList::OpenRow (int row)
{
    if (row >= 0 && row < (int) m_rows.size() && !m_rows[(size_t) row].IsComputer() && m_onOpen)
    {
        m_onOpen (m_rows[(size_t) row].driveId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::FindDriveRow
//
//  The nearest drive's row after `from` in the direction of `step`, or kNoRow.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestHomeList::FindDriveRow (int from, int step) const
{
    int  row = from + step;



    while (row >= 0 && row < (int) m_rows.size() && m_rows[(size_t) row].IsComputer())
    {
        row += step;
    }

    return (row >= 0 && row < (int) m_rows.size()) ? row : kNoRow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList::HitTestDrive
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestHomeList::HitTestDrive (POINT point) const
{
    RECT  bounds = GetBounds();
    int   row    = kNoRow;



    if (PtInRect (&bounds, point))
    {
        row = (int) (point.y - bounds.top) / m_scaler.ToPx (kRowDip);
    }

    return (row >= 0 && row < (int) m_rows.size() && !m_rows[(size_t) row].IsComputer()) ? row : kNoRow;
}





