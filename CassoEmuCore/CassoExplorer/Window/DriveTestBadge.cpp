#include "Pch.h"

#include "CassoExplorer/Window/DriveTestBadge.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::Set
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::Set (const std::wstring & text, DriveBadgeKind kind)
{
    m_text = text;
    m_kind = kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::GetTint
//
//  The color with its alpha set to a fraction, so the surface under it is visible.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestBadge::GetTint (uint32_t argb, float alpha)
{
    constexpr float     kChannelMax = 255.0f;
    constexpr uint32_t  kAlphaShift = 24;
    uint32_t            level       = (uint32_t) std::lround (alpha * kChannelMax);



    return (argb & 0x00FFFFFFu) | (level << kAlphaShift);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::Paint
//
//  The fill and the edge are the tint of the badge's color, and the text has
//  the theme's text color.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float  kHalf  = 0.5f;
    HRESULT          hr     = S_OK;
    float            x      = (float) m_boundsDip.left;
    float            y      = (float) m_boundsDip.top;
    float            w      = (float) (m_boundsDip.right - m_boundsDip.left);
    float            h      = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float            radius = h * kHalf;
    float            edgePx = (std::max) (1.0f, m_scaler.ToPxf (1.0f));
    uint32_t         color  = (m_kind == DriveBadgeKind::Success) ? DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme) : theme.WarningAccent();



    BAIL_OUT_IF (m_kind == DriveBadgeKind::None, S_OK);

    painter.FillRoundedRect    (x, y, w, h, radius, GetTint (color, kFillAlpha));
    painter.OutlineRoundedRect (x, y, w, h, radius, edgePx, GetTint (color, kEdgeAlpha));

    hr = text.DrawString (m_text.c_str(), x, y, w, h, theme.Foreground(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}
