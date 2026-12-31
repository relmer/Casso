#include "Pch.h"

#include "CassoExplorer/Window/DriveTestTile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::~DriveTestTile
//
////////////////////////////////////////////////////////////////////////////////

DriveTestTile::~DriveTestTile()
{
    m_tooltip.HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::Set
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::Set (const std::wstring & title, const std::wstring & status, DriveHealth health)
{
    m_title  = title;
    m_status = status;
    m_health = health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::SetTip
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::SetTip (const std::wstring & tip, DxuiHwndSource * popupHost)
{
    m_tip = tip;

    //  Less than the time the window ticks its controls after the pointer moves.
    m_tooltip.SetDwellOpenMs (kTipDwellMs);
    m_tooltip.SetPopupHost   (popupHost);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::GetTextInsetPx
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestTile::GetTextInsetPx (const DxuiDpiScaler & scaler)
{
    return scaler.ToPx (kPadDip) + (int) std::ceil (DxuiStatusDot::GetDiameterPx (scaler)) + scaler.ToPx (kDotGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::Layout
//
//
//  A tip is hidden when the card may have moved.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    m_tooltip.Layout (m_tooltip.GetBounds(), scaler);
    m_tooltip.HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::Paint
//
//
//  A card with the control fill and the content edge. The status has the width
//  it needs, and the title has the rest.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float  kHalf     = 0.5f;
    HRESULT          hr        = S_OK;
    float            x         = (float) m_boundsDip.left;
    float            y         = (float) m_boundsDip.top;
    float            w         = (float) (m_boundsDip.right - m_boundsDip.left);
    float            h         = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float            radius    = m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip);
    float            edgePx    = (std::max) (1.0f, m_scaler.ToPxf (1.0f));
    float            pad       = m_scaler.ToPxf ((float) kPadDip);
    float            lineH     = m_scaler.ToPxf ((float) kLineDip);
    float            dotPx     = DxuiStatusDot::GetDiameterPx (m_scaler);
    float            top       = y + pad;
    float            textX     = x + (float) GetTextInsetPx (m_scaler);
    float            room      = (std::max) (0.0f, x + w - pad - textX);
    float            statusW   = 0.0f;
    float            statusH   = 0.0f;
    bool             isLit     = m_isHovered && m_onOpen != nullptr;
    bool             hasRing   = m_isFocused && IsFocusCueVisible();



    m_tooltip.SetTheme (theme);

    painter.FillRoundedRect    (x, y, w, h, radius, isLit ? theme.HoverBackground() : theme.ControlBackground());
    painter.OutlineRoundedRect (x, y, w, h, radius, hasRing ? 2.0f * edgePx : edgePx, hasRing ? theme.FocusRing() : theme.ContentEdge());

    DxuiStatusDot::Draw (painter, m_scaler, x + pad + dotPx * kHalf, top + lineH * kHalf, DriveTestTreeModel::GetHealthColor (m_health, theme));

    hr      = text.MeasureString (m_status.c_str(), m_scaler.ToPxf (kStatusDip), DxuiTheme::GetUiFace(), statusW, statusH);
    statusW = SUCCEEDED (hr) ? (std::min) (std::ceil (statusW), room) : room * kHalf;

    hr = text.DrawString (m_title.c_str(), textX, top, room - statusW, lineH, theme.Foreground(), m_scaler.ToPxf (m_titleDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (m_status.c_str(), textX + room - statusW, top, statusW, lineH, theme.ForegroundMuted(), m_scaler.ToPxf (kStatusDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::OnMouse
//
//
//  The card opens on the release, so a press that moves off it does nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTile::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds   = GetBounds();
    bool  isInside = ev.kind != DxuiMouseEventKind::Leave && PtInRect (&bounds, ev.positionDip);
    bool  isLeft   = ev.button == DxuiMouseButton::Left;



    if (isInside != m_isHovered)
    {
        m_isHovered = isInside;

        ShowTip (isInside);
    }

    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_isPressed = isInside && isLeft && m_onOpen != nullptr;

        return m_isPressed;
    }

    if (ev.kind == DxuiMouseEventKind::Up && isLeft && m_isPressed)
    {
        m_isPressed = false;

        if (isInside)
        {
            ShowTip (false);
            m_onOpen();
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTile::OnKey (const DxuiKeyEvent & ev)
{
    bool  isPress = ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt && (ev.vk == VK_RETURN || ev.vk == VK_SPACE);



    if (!isPress || m_onOpen == nullptr)
    {
        return false;
    }

    ShowTip (false);
    m_onOpen();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::OnFocusChanged (bool isFocused)
{
    m_isFocused = isFocused;

    ShowTip (isFocused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DriveTestTile::GetCursorForPoint (POINT clientPx) const
{
    RECT  bounds = GetBounds();



    return (m_onOpen != nullptr && PtInRect (&bounds, clientPx)) ? IDC_HAND : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::ShowTip
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::ShowTip (bool isShown)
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
