#include "Pch.h"

#include "Ui/Settings/SettingsRowPanel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::SetPlace
//
//  The page's rectangle below anything the page has above the list, such as
//  an infobar.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsRowPanel::SetPlace (const RECT & base, const DxuiDpiScaler & scaler)
{
    m_base   = base;
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::SetColumnsPx
//
//  The measured width of the label column and of the list. Before the first
//  measurement both have a default.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsRowPanel::SetColumnsPx (int labelPx, int listWidthPx)
{
    m_labelPx     = labelPx;
    m_listWidthPx = listWidthPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetRowRect
//
//  A row in the list, in page coordinates. The rows touch, so the selected
//  one joins the panel's outline.
//
////////////////////////////////////////////////////////////////////////////////

RECT SettingsRowPanel::GetRowRect (int row) const
{
    int   pitch = m_scaler.ToPx (kRowPitchDp);
    int   left  = m_base.left + m_scaler.ToPx (kPagePadDp);
    int   top   = m_base.top  + m_scaler.ToPx (kPagePadDp) + (row - m_firstRow) * pitch;
    RECT  rect  = { left, top, left + GetListWidthPx(), top + pitch };



    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetRowLabelRect
//
//  Where a row's label is, inside the row's left end.
//
////////////////////////////////////////////////////////////////////////////////

RECT SettingsRowPanel::GetRowLabelRect (int row) const
{
    RECT  rect  = GetRowRect (row);
    int   width = (m_labelPx > 0) ? m_labelPx : m_scaler.ToPx (kDefaultLabelDp);



    rect.left  += m_scaler.ToPx (DxuiComboBox::kTextInsetDip);
    rect.right  = rect.left + width;

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetRowValueRect
//
//  Where a row's control is: centered in the row's height, and placed so a
//  dropdown's text starts just past the label.
//
////////////////////////////////////////////////////////////////////////////////

RECT SettingsRowPanel::GetRowValueRect (int row) const
{
    RECT  rowRect = GetRowRect (row);
    RECT  label   = GetRowLabelRect (row);
    int   height  = m_scaler.ToPx (kRowHeightDp);
    int   top     = (rowRect.top + rowRect.bottom - height) / 2;
    int   left    = label.right + m_scaler.ToPx (kLabelGapDp) - m_scaler.ToPx (DxuiComboBox::kTextInsetDip);
    RECT  rect    = { left, top, rowRect.right - m_scaler.ToPx (kRowInsetDp) * 2, top + height };



    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetListWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int SettingsRowPanel::GetListWidthPx() const
{
    return (m_listWidthPx > 0) ? m_listWidthPx : m_scaler.ToPx (kDefaultListDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetListBottomPx
//
////////////////////////////////////////////////////////////////////////////////

int SettingsRowPanel::GetListBottomPx() const
{
    return GetRowRect (std::max (m_rows, 1) - 1).bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetDetailLeftPx
//
//  Where the selected row's options start, past the list and the gap.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsRowPanel::GetDetailLeftPx() const
{
    return m_base.left + m_scaler.ToPx (kPagePadDp) + GetListWidthPx() + m_scaler.ToPx (kPanelGapDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::MeasureTextPx
//
//  A line's width in the face and size the rows are drawn in.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsRowPanel::MeasureTextPx (const std::wstring & str) const
{
    float    widthDip = 0.0f;
    HRESULT  hr       = DxuiTextRenderer::MeasureLineDip (str.c_str(), kTextDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, widthDip);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return (int) std::ceil (m_scaler.ToPxf (widthDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::GetPressedRow
//
//  A press on another row, its control included, selects that row and moves
//  the focus to its control without opening it. A press on the selected
//  row's control goes to the control, and one on its label focuses it.
//
//  In a dialog the window focuses the control under a press before the
//  page gets the press, and that focus selects the row. SetNewlyFocusedRow
//  specifies that row, so the press is treated as one on another row.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsRowPanel::GetPressedRow (const DxuiMouseEvent & ev, int selectedRow)
{
    POINT  pt      = ev.positionDip;
    int    pressed = -1;



    if (ev.kind == DxuiMouseEventKind::Move)
    {
        m_newlyFocused = -1;
    }

    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left)
    {
        return pressed;
    }

    for (int row = m_firstRow; row < m_rows && pressed < 0; row++)
    {
        RECT  rowRect   = GetRowRect (row);
        RECT  labelRect = GetRowLabelRect (row);

        if (!PtInRect (&rowRect, pt))
        {
            continue;
        }

        if (row != selectedRow || row == m_newlyFocused || PtInRect (&labelRect, pt))
        {
            pressed = row;
        }

        break;
    }

    return pressed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel::PaintOutline
//
//  One rounded outline around the panel and the selected row in the list, so
//  the row reads as a tab of the panel.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsRowPanel::PaintOutline (IDxuiPainter & painter, const IDxuiTheme & theme, int selectedRow, const RECT & panelRect) const
{
    constexpr int            kPanelRadiusDp   = 6;
    constexpr float          kOutlineBrighten = 0.3f;   // how far the outline is mixed from the selection color toward the text color
    RECT                     row              = GetRowRect (selectedRow);
    RECT                     panel            = panelRect;
    float                    thickness        = m_scaler.ToPxf (1.0f);
    int                      inset            = m_scaler.ToPx (kRowInsetDp);
    uint32_t                 argb             = DxuiColor::Mix (theme.ContentSelection(), theme.Foreground(), kOutlineBrighten);
    std::vector<DxuiPointF>  points;



    if (panel.right <= panel.left)
    {
        return;
    }

    // Clockwise from the panel's top left. With the row in view, the points
    // on the panel's left side step out around the row and back, so one
    // outline encloses both. A row level with the panel's top or bottom
    // replaces that corner with no step.
    row.top    += inset;
    row.bottom -= inset;

    if (row.bottom > row.top)
    {
        panel.top    = std::min (panel.top,    row.top);
        panel.bottom = std::max (panel.bottom, row.bottom);
    }

    points.push_back ({ (float) panel.left,  (float) panel.top    });
    points.push_back ({ (float) panel.right, (float) panel.top    });
    points.push_back ({ (float) panel.right, (float) panel.bottom });
    points.push_back ({ (float) panel.left,  (float) panel.bottom });

    if (row.bottom > row.top)
    {
        if (row.bottom < panel.bottom)
        {
            points.push_back ({ (float) panel.left, (float) row.bottom });
        }
        else
        {
            points.pop_back();
        }

        points.push_back ({ (float) row.left, (float) row.bottom });
        points.push_back ({ (float) row.left, (float) row.top    });

        if (row.top > panel.top)
        {
            points.push_back ({ (float) panel.left, (float) row.top });
        }
        else
        {
            points.erase (points.begin());
        }
    }

    for (const DxuiRoundedOutline::Segment & segment : DxuiRoundedOutline::GetSegments (points, m_scaler.ToPxf ((float) kPanelRadiusDp)))
    {
        painter.DrawLine (segment.from.x, segment.from.y, segment.to.x, segment.to.y, thickness, argb);
    }
}
