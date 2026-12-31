#pragma once

#include "Pch.h"
#include "Core/DxuiDpiScaler.h"
#include "Core/IDxuiControl.h"
#include "Render/IDxuiPainter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusDot
//
//  A filled circle that marks a status, such as the health of a drive. Every
//  status dot is kDiameterDip across, so a tree row and a page that display the
//  same status draw the same mark. Draw is the one place the circle is made.
//
//  As a control, the dot is centered in its bounds, and the color is
//  resolved from the theme at paint time, so it follows a theme change.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiStatusDot : public IDxuiControl
{
public:
    using ColorFn = std::function<uint32_t (const IDxuiTheme & theme)>;

    static constexpr float  kDiameterDip = 10.0f;

    //  Draws the dot centered on (cxPx, cyPx).
    static void   Draw          (IDxuiPainter & painter, const DxuiDpiScaler & scaler, float cxPx, float cyPx, uint32_t argb);
    static float  GetDiameterPx (const DxuiDpiScaler & scaler);

    void  SetColorFn (ColorFn fn) { m_colorFn = std::move (fn); }

    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    ColorFn        m_colorFn;
    DxuiDpiScaler  m_scaler;
};
