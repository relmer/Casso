#include "Pch.h"

#include "CassoExplorer/Window/DriveTestBadge.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::~DriveTestBadge
//
////////////////////////////////////////////////////////////////////////////////

DriveTestBadge::~DriveTestBadge()
{
    m_tooltip.HideImmediate();
}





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
//  DriveTestBadge::SetTip
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::SetTip (const std::wstring & tip, DxuiHwndSource * popupHost)
{
    m_tip = tip;

    //  Less than the time the window ticks its controls after the pointer moves.
    m_tooltip.SetDwellOpenMs (kTipDwellMs);
    m_tooltip.SetPopupHost   (popupHost);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::Layout
//
//  A tip is hidden when the badge may have moved.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    m_tooltip.Layout (m_tooltip.GetBounds(), scaler);
    m_tooltip.HideImmediate();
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
    constexpr float  kHalf       = 0.5f;
    constexpr float  kFocusEdges = 2.0f;
    HRESULT          hr          = S_OK;
    float            x           = (float) m_boundsDip.left;
    float            y           = (float) m_boundsDip.top;
    float            w           = (float) (m_boundsDip.right - m_boundsDip.left);
    float            h           = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float            radius      = h * kHalf;
    float            edgePx      = (std::max) (1.0f, m_scaler.ToPxf (1.0f));
    uint32_t         color       = (m_kind == DriveBadgeKind::Success) ? DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme) : theme.WarningAccent();
    bool             hasRing     = m_isFocused && IsFocusCueVisible();



    m_tooltip.SetTheme (theme);

    BAIL_OUT_IF (m_kind == DriveBadgeKind::None, S_OK);

    painter.FillRoundedRect    (x, y, w, h, radius, GetTint (color, kFillAlpha));
    painter.OutlineRoundedRect (x, y, w, h, radius, hasRing ? kFocusEdges * edgePx : edgePx, hasRing ? theme.FocusRing() : GetTint (color, kEdgeAlpha));

    hr = text.DrawString (m_text.c_str(), x, y, w, h, theme.Foreground(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestBadge::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds   = GetBounds();
    bool  isInside = ev.kind != DxuiMouseEventKind::Leave && PtInRect (&bounds, ev.positionDip);



    if (isInside != m_isHovered)
    {
        m_isHovered = isInside;

        ShowTip (isInside);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::OnFocusChanged (bool isFocused)
{
    m_isFocused = isFocused;

    ShowTip (isFocused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge::ShowTip
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestBadge::ShowTip (bool isShown)
{
    int64_t  nowMs = (int64_t) GetTickCount64();



    if (isShown && !m_tip.empty())
    {
        m_tooltip.RequestShow (GetBounds(), m_tip, nowMs);
    }
    else
    {
        m_tooltip.HideImmediate();
    }
}
