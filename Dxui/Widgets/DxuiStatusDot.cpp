#include "Pch.h"

#include "Widgets/DxuiStatusDot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusDot::Draw
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusDot::Draw (IDxuiPainter & painter, const DxuiDpiScaler & scaler, float cxPx, float cyPx, uint32_t argb)
{
    constexpr float  kHalf = 0.5f;



    painter.FillCircle (cxPx, cyPx, GetDiameterPx (scaler) * kHalf, argb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusDot::GetDiameterPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStatusDot::GetDiameterPx (const DxuiDpiScaler & scaler)
{
    return scaler.ToPxf (kDiameterDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusDot::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusDot::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusDot::Paint
//
//  A dot with no color function is not drawn.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusDot::Paint (IDxuiPainter & painter, IDxuiTextRenderer &, const IDxuiTheme & theme)
{
    constexpr float  kHalf = 0.5f;
    float            cx    = (float) (m_boundsDip.left + m_boundsDip.right) * kHalf;
    float            cy    = (float) (m_boundsDip.top + m_boundsDip.bottom) * kHalf;



    if (!m_colorFn)
    {
        return;
    }

    Draw (painter, m_scaler, cx, cy, m_colorFn (theme));
}
