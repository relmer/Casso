#include "Pch.h"

#include "Ui/Debugger/Panes/CharacterSetView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::GetDotPx
//
//  A glyph's cell is its dots and one gap; the dot is the widest whole number
//  of pixels that puts sixteen cells in the width, and at least one.
//
////////////////////////////////////////////////////////////////////////////////

int CharacterSetView::GetDotPx (int widthPx, const DxuiDpiScaler & scaler)
{
    int  cell = widthPx / kColumns;
    int  dot  = (cell - scaler.ToPx (kGapDip)) / kDots;



    return std::max (1, dot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::GetCellWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int CharacterSetView::GetCellWidthPx() const
{
    return GetDotPx ((int) (m_boundsDip.right - m_boundsDip.left), m_scaler) * kDots + m_scaler.ToPx (kGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::GetCellHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CharacterSetView::GetCellHeightPx() const
{
    return GetDotPx ((int) (m_boundsDip.right - m_boundsDip.left), m_scaler) * DiagnosticsCharacterSet::kRowCount + m_scaler.ToPx (kGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::GetPreferredHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CharacterSetView::GetPreferredHeightPx (int widthPx, const DxuiDpiScaler & scaler) const
{
    constexpr int  kRows = DiagnosticsCharacterSet::kGlyphCount / kColumns;
    int            dot   = GetDotPx (widthPx, scaler);



    return kRows * (dot * DiagnosticsCharacterSet::kRowCount + scaler.ToPx (kGapDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::TryGetCodeAt
//
////////////////////////////////////////////////////////////////////////////////

bool CharacterSetView::TryGetCodeAt (POINT point, int & code) const
{
    constexpr int  kRows  = DiagnosticsCharacterSet::kGlyphCount / kColumns;
    int            cellW  = GetCellWidthPx();
    int            cellH  = GetCellHeightPx();
    int            x      = (int) (point.x - m_boundsDip.left);
    int            y      = (int) (point.y - m_boundsDip.top);
    int            column = 0;
    int            row    = 0;



    if (!m_visible || x < 0 || y < 0 || cellW <= 0 || cellH <= 0)
    {
        return false;
    }

    column = x / cellW;
    row    = y / cellH;

    if (column >= kColumns || row >= kRows)
    {
        return false;
    }

    code = row * kColumns + column;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::TryGetTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool CharacterSetView::TryGetTipAt (POINT point, std::wstring & text) const
{
    int  code = 0;



    if (!TryGetCodeAt (point, code))
    {
        return false;
    }

    text = std::format (L"Character code ${:02X} ({})", code, code);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CharacterSetView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_scaler    = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView::Paint
//
//  A run of lit dots in a row is one rectangle. A glyph that does not fit
//  in the bounds is left out rather than squeezed.
//
////////////////////////////////////////////////////////////////////////////////

void CharacterSetView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    int   dot   = GetDotPx ((int) (m_boundsDip.right - m_boundsDip.left), m_scaler);
    int   cellW = GetCellWidthPx();
    int   cellH = GetCellHeightPx();
    int   left  = 0;
    int   top   = 0;
    int   first = 0;
    int   last  = 0;
    Byte  bits  = 0;



    UNREFERENCED_PARAMETER (text);

    if (!m_visible)
    {
        return;
    }

    for (int code = 0; code < DiagnosticsCharacterSet::kGlyphCount; code++)
    {
        left = (int) m_boundsDip.left + (code % kColumns) * cellW;
        top  = (int) m_boundsDip.top  + (code / kColumns) * cellH;

        if (left + dot * kDots > m_boundsDip.right || top + dot * DiagnosticsCharacterSet::kRowCount > m_boundsDip.bottom)
        {
            continue;
        }

        painter.FillRect ((float) left, (float) top, (float) (dot * kDots), (float) (dot * DiagnosticsCharacterSet::kRowCount), theme.ControlBackground());

        for (int row = 0; row < DiagnosticsCharacterSet::kRowCount; row++)
        {
            bits = m_set.rows[(size_t) code * DiagnosticsCharacterSet::kRowCount + (size_t) row];

            for (int dotIndex = 0; dotIndex < kDots; dotIndex++)
            {
                if (((bits >> dotIndex) & 1) == 0)
                {
                    continue;
                }

                first = dotIndex;
                last  = dotIndex;

                while (last + 1 < kDots && ((bits >> (last + 1)) & 1) != 0)
                {
                    last++;
                }

                painter.FillRect ((float) (left + first * dot), (float) (top + row * dot), (float) ((last - first + 1) * dot), (float) dot, theme.Foreground());
                dotIndex = last;
            }
        }
    }
}
