#include "Pch.h"

#include "Ui/DiskInspector/SplitToggleButton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SplitToggleButton::IsHit
//
////////////////////////////////////////////////////////////////////////////////

bool SplitToggleButton::IsHit (POINT point) const
{
    return IsShown() && PtInRect (&m_rect, point) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SplitToggleButton::IsPress
//
////////////////////////////////////////////////////////////////////////////////

bool SplitToggleButton::IsPress (const DxuiMouseEvent & ev) const
{
    return ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && IsHit (ev.positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SplitToggleButton::Paint
//
//  One square, its four sides and a line across its middle or down it.
//
////////////////////////////////////////////////////////////////////////////////

void SplitToggleButton::Paint (IDxuiPainter & painter, bool isAcross, uint32_t background, uint32_t ink, const DxuiDpiScaler & scaler) const
{
    float  x     = (float) m_rect.left;
    float  y     = (float) m_rect.top;
    float  size  = (float) std::min (m_rect.right - m_rect.left, m_rect.bottom - m_rect.top);
    float  inset = size * kInset;
    float  line  = std::max (1.0f, scaler.ToPxf (1.0f));
    float  w     = size - 2.0f * inset;



    if (!IsShown())
    {
        return;
    }

    painter.FillRoundedRect (x, y, size, size, scaler.ToPxf (kRadiusDip), DxuiColor::Mix (background, ink, kFillShare));

    painter.FillRect (x + inset,            y + inset,            w,    line, ink);
    painter.FillRect (x + inset,            y + inset + w - line, w,    line, ink);
    painter.FillRect (x + inset,            y + inset,            line, w,    ink);
    painter.FillRect (x + inset + w - line, y + inset,            line, w,    ink);

    if (isAcross)
    {
        painter.FillRect (x + inset, y + inset + (w - line) / 2.0f, w, line, ink);
    }
    else
    {
        painter.FillRect (x + inset + (w - line) / 2.0f, y + inset, line, w, ink);
    }
}
