#include "Pch.h"

#include "CassoExplorer/WizardrySpellGrid.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::SetRow
//
//  The focused cell moves to the other row when its row is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellGrid::SetRow (bool isMage, bool isShown, const std::array<std::wstring, WizardryCharacter::kSpellLevels> & cells)
{
    RowData &  row = m_rows[isMage ? 0 : 1];



    row.isShown = isShown;
    row.cells   = cells;

    if (m_focus.isValid && !m_rows[m_focus.isMage ? 0 : 1].isShown)
    {
        m_focus.isMage  = !m_focus.isMage;
        m_focus.isValid = m_rows[m_focus.isMage ? 0 : 1].isShown;
    }

    m_hover = Cell();
    Report();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::GetShownKinds
//
//  True for Mage, false for Priest, in the order the rows are drawn.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<bool> WizardrySpellGrid::GetShownKinds() const
{
    std::vector<bool>  kinds;



    if (m_rows[0].isShown)
    {
        kinds.push_back (true);
    }

    if (m_rows[1].isShown)
    {
        kinds.push_back (false);
    }

    return kinds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::GetHeightDip
//
//  The heading row and the Mage and Priest rows. The height is the same
//  before the rows are filled, so the sheet reserves the full grid.
//
////////////////////////////////////////////////////////////////////////////////

int WizardrySpellGrid::GetHeightDip() const
{
    return kRowHeightDip * 3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::Layout
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellGrid::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::GetCellRect
//
//  Row 0 is the heading row; level -1 is the label column.
//
////////////////////////////////////////////////////////////////////////////////

RECT WizardrySpellGrid::GetCellRect (int shownRow, int level) const
{
    int  rowHeight = m_scaler.ToPx (kRowHeightDip);
    int  cellsLeft = m_boundsDip.left + m_scaler.ToPx (kLabelWidthDip);
    int  cellsWide = (std::max) (0, (int) m_boundsDip.right - cellsLeft);
    int  top       = m_boundsDip.top + shownRow * rowHeight;



    if (level < 0)
    {
        return RECT { m_boundsDip.left, top, cellsLeft, top + rowHeight };
    }

    //  Seven equal columns across the rest of the width.
    return RECT { cellsLeft + cellsWide * level / WizardryCharacter::kSpellLevels, top,
                  cellsLeft + cellsWide * (level + 1) / WizardryCharacter::kSpellLevels, top + rowHeight };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::HitTest
//
////////////////////////////////////////////////////////////////////////////////

WizardrySpellGrid::Cell WizardrySpellGrid::HitTest (POINT pt) const
{
    std::vector<bool>  kinds = GetShownKinds();
    Cell               cell;



    for (size_t row = 0; row < kinds.size(); row++)
    {
        for (int level = 0; level < WizardryCharacter::kSpellLevels; level++)
        {
            RECT  rect = GetCellRect ((int) row + 1, level);

            if (PtInRect (&rect, pt))
            {
                cell = Cell { true, kinds[row], level };
            }
        }
    }

    return cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::Paint
//
//  The focus outline is inside the cell's edge. An outline around the cell
//  would overlap the next cells, which are painted over it.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellGrid::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT            hr     = S_OK;
    std::vector<bool>  kinds  = GetShownKinds();
    float              font   = m_scaler.ToPxf (theme.BodyFont().sizeDip);
    int                inset  = m_scaler.ToPx (kCellInsetDip);
    float              radius = m_scaler.ToPxf (kCellRadiusDip);
    auto               draw   = [&] (const std::wstring & s, const RECT & r, uint32_t argb, DxuiTextHAlign align)
    {
        hr = text.DrawString (s.c_str(), (float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), argb, font,
                              theme.BodyFont().face, align, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    };



    draw (L"Spell level", GetCellRect (0, -1), theme.ForegroundMuted(), DxuiTextHAlign::Left);

    for (int level = 0; level < WizardryCharacter::kSpellLevels; level++)
    {
        draw (std::format (L"{}", level + 1), GetCellRect (0, level), theme.ForegroundMuted(), DxuiTextHAlign::Center);
    }

    for (size_t row = 0; row < kinds.size(); row++)
    {
        const RowData &  data = m_rows[kinds[row] ? 0 : 1];

        draw (kinds[row] ? L"Mage" : L"Priest", GetCellRect ((int) row + 1, -1), theme.ForegroundMuted(), DxuiTextHAlign::Left);

        for (int level = 0; level < WizardryCharacter::kSpellLevels; level++)
        {
            RECT                  rect   = GetCellRect ((int) row + 1, level);
            Cell                  cell   = { true, kinds[row], level };
            const std::wstring  & value  = data.cells[(size_t) level];
            bool                  active = cell == m_hover || (m_focused && cell == m_focus);

            InflateRect (&rect, -inset, -inset);
            painter.FillRoundedRect ((float) rect.left, (float) rect.top, (float) (rect.right - rect.left), (float) (rect.bottom - rect.top), radius,
                                     active ? theme.SelectionBackground() : theme.HoverBackground());

            if (m_focused && m_focusCueVisible && cell == m_focus)
            {
                painter.OutlineRoundedRect ((float) rect.left, (float) rect.top, (float) (rect.right - rect.left), (float) (rect.bottom - rect.top), radius,
                                            m_scaler.ToPxf (theme.FocusRingWidthDip()), theme.FocusRing());
            }

            draw (value, rect, (value == L"-") ? theme.ForegroundMuted() : theme.Foreground(), DxuiTextHAlign::Center);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::OnMouse
//
//  The pointer over a cell makes it the active cell; a press focuses it.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellGrid::OnMouse (const DxuiMouseEvent & ev)
{
    Cell  cell = HitTest (ev.positionDip);



    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        cell = Cell();
    }

    m_hover = cell;

    if (ev.kind == DxuiMouseEventKind::Down && cell.isValid)
    {
        m_focus = cell;
    }

    Report();

    return ev.kind == DxuiMouseEventKind::Down && cell.isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::OnKey
//
//  Left and Right move across the levels, Up and Down between the kinds.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellGrid::OnKey (const DxuiKeyEvent & ev)
{
    std::vector<bool>  kinds = GetShownKinds();
    bool               taken = true;



    if (ev.kind != DxuiKeyEventKind::Down || ev.alt || ev.ctrl || !m_focused || !m_focus.isValid)
    {
        return false;
    }

    switch (ev.vk)
    {
        case VK_LEFT:  m_focus.level = (std::max) (0, m_focus.level - 1);                                break;
        case VK_RIGHT: m_focus.level = (std::min) (WizardryCharacter::kSpellLevels - 1, m_focus.level + 1); break;
        case VK_UP:    m_focus.isMage = (kinds.size() > 1) ? true  : m_focus.isMage;                      break;
        case VK_DOWN:  m_focus.isMage = (kinds.size() > 1) ? false : m_focus.isMage;                      break;
        default:       taken = false;                                                                     break;
    }

    Report();

    return taken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::OnFocusChanged
//
//  Focus arriving starts on the first cell of the first row shown.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellGrid::OnFocusChanged (bool focused)
{
    std::vector<bool>  kinds = GetShownKinds();



    m_focused = focused;

    if (focused && !m_focus.isValid && !kinds.empty())
    {
        m_focus = Cell { true, kinds[0], 0 };
    }

    Report();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid::Report
//
//  The cell under the pointer, or the focused cell, or none.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellGrid::Report()
{
    Cell  active = m_hover.isValid ? m_hover : (m_focused ? m_focus : Cell());



    if (active == m_reported)
    {
        return;
    }

    m_reported = active;

    if (m_onCell)
    {
        m_onCell (active);
    }
}





