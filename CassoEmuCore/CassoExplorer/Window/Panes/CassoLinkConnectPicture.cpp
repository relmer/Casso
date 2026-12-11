#include "Pch.h"

#include "CassoExplorer/Window/Panes/CassoLinkConnectPicture.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture::IsDotLit
//
//  Each step changes one dot. The cycle has four phases of kDotCount steps:
//  light left to right, clear left to right, light right to left, and clear
//  right to left.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkConnectPicture::IsDotLit (int dot, int64_t elapsedMs)
{
    int64_t  inCycle = (elapsedMs > 0) ? elapsedMs % kCycleMs : 0;
    int      step    = (int) (inCycle / kDotStepMs);
    int      phase   = step / kDotCount;
    int      changed = step % kDotCount + 1;
    bool     isLit   = false;



    switch (phase)
    {
    case 0:  isLit = dot <  changed;             break;
    case 1:  isLit = dot >= changed;             break;
    case 2:  isLit = dot >= kDotCount - changed; break;
    default: isLit = dot <  kDotCount - changed; break;
    }

    return isLit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture::GetWidthDip
//
//  Two icons, the dots, and a gap between each pair of neighbors.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkConnectPicture::GetWidthDip()
{
    return kIconDip * 2 + kDotDip * kDotCount + kDotGapDip * (kDotCount + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture::Layout
//
//  The icons are fetched at the size they are drawn at.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnectPicture::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);

    m_scaler = scaler;

    m_icons.SetDpi    (scaler.GetDpi());
    m_icons.SetSizePx (scaler.ToPx (kIconDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture::Paint
//
//  The picture is centered in the bounds. Lit dots are in the accent color
//  of a Primary button and the others in the disabled text color, both read
//  from the theme at each paint.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnectPicture::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float  kPrimaryTextRatio = 4.5f;



    RECT      bounds  = GetBounds();
    float     iconPx  = m_scaler.ToPxf ((float) kIconDip);
    float     dotPx   = m_scaler.ToPxf ((float) kDotDip);
    float     gapPx   = m_scaler.ToPxf ((float) kDotGapDip);
    float     widthPx = m_scaler.ToPxf ((float) GetWidthDip());
    float     left    = (float) bounds.left + ((float) (bounds.right - bounds.left) - widthPx) / 2.0f;
    float     top     = (float) bounds.top  + ((float) (bounds.bottom - bounds.top) - iconPx) / 2.0f;
    float     centerY = top + iconPx / 2.0f;
    float     dotX    = left + iconPx + gapPx + dotPx / 2.0f;
    uint32_t  litArgb = DxuiColor::ComputeAccentForWhiteContrast (theme.Accent(), kPrimaryTextRatio);
    uint32_t  offArgb = theme.ForegroundDisabled();



    if (!IsVisible())
    {
        return;
    }

    DrawIcon (text, IShellIcons::Kind::AppleMachine, left, top, iconPx);

    for (int i = 0; i < kDotCount; i++)
    {
        painter.FillCircle (dotX, centerY, dotPx / 2.0f, IsDotLit (i, m_elapsedMs) ? litArgb : offArgb);
        dotX += dotPx + gapPx;
    }

    DrawIcon (text, IShellIcons::Kind::ThisPc, left + widthPx - iconPx, top, iconPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture::GetClearRowsBelow
//
//  A pixel more than a quarter opaque counts as art, so a faint shadow under
//  the art isn't taken for its bottom.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkConnectPicture::GetClearRowsBelow (const DxuiIconImage & icon)
{
    constexpr uint32_t  kArtAlpha = 64;



    for (int row = icon.height - 1; row >= 0; row--)
    {
        for (int column = 0; column < icon.width; column++)
        {
            size_t  pixel = (size_t) row * (size_t) icon.width + (size_t) column;

            if (pixel < icon.bgraPremul.size() && (icon.bgraPremul[pixel] >> 24) > kArtAlpha)
            {
                return icon.height - 1 - row;
            }
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPicture::DrawIcon
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnectPicture::DrawIcon (IDxuiTextRenderer & text, IShellIcons::Kind kind, float leftPx, float topPx, float sizePx)
{
    HRESULT                               hr      = S_OK;
    std::shared_ptr<const DxuiIconImage>  icon    = m_icons.GetForKind (kind);
    bool                                  isDrawn = (icon != nullptr) && !icon->bgraPremul.empty();



    BAIL_OUT_IF (!isDrawn, S_OK);

    //  The art's bottom is put at the bottom of the square, so the bottoms of
    //  the apple and the PC are level.
    topPx += sizePx * (float) GetClearRowsBelow (*icon) / (float) icon->height;

    hr = text.DrawIconBitmap (icon->bgraPremul.data(), icon->width, icon->height, leftPx, topPx, sizePx, sizePx);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}
