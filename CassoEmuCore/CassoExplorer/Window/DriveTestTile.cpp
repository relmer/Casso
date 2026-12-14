#include "Pch.h"

#include "CassoExplorer/Window/DriveTestTile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::Set
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::Set (const std::wstring & title, const std::wstring & detail, DriveHealth health)
{
    m_title  = title;
    m_detail = detail;
    m_health = health;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTile::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile::Paint
//
//  A card with the control fill and the content edge. The two lines are
//  centered in the card, with the dot at the first one's left, and the
//  second line starts under the first one's text.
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
    float            textX     = x + pad + dotPx + m_scaler.ToPxf ((float) kDotGapDip) - dotPx * kHalf;
    float            top       = y + (h - 2.0f * lineH) * kHalf;
    float            textW     = (std::max) (0.0f, x + w - pad - textX);



    painter.FillRoundedRect    (x, y, w, h, radius, theme.ControlBackground());
    painter.OutlineRoundedRect (x, y, w, h, radius, edgePx, theme.ContentEdge());

    DxuiStatusDot::Draw (painter, m_scaler, x + pad + dotPx * kHalf, top + lineH * kHalf, DriveTestTreeModel::GetHealthColor (m_health, theme));

    hr = text.DrawString (m_title.c_str(), textX, top, textW, lineH, theme.Foreground(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (m_detail.c_str(), textX, top + lineH, textW, lineH, theme.ForegroundMuted(), m_scaler.ToPxf (kDetailDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}
