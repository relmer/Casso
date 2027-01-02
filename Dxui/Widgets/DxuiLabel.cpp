#include "Pch.h"

#include "Widgets/DxuiLabel.h"

#include "Core/DxuiTip.h"
#include "Render/DxuiTextRenderer.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/IDxuiTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::Paint  (theme-less)
//
//  Legacy theme-less paint. Draws with the pinned explicit color (SetColor);
//  role resolution needs a theme, so consumers that use this overload must
//  set an explicit color. A label that never pinned a color has nothing but
//  the fallback white here, which is why this overload is the wrong one to
//  reach for: pass the theme and the label follows it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiLabel::Paint (IDxuiTextRenderer & text) const
{
    DrawResolved (text, m_argb, (m_fontDip > 0.0f) ? m_fontDip : s_kFallbackFontDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::Paint  (themed)
//
//  Resolves the color from the semantic role (unless an explicit color was
//  pinned) and the font size from the theme's body font when left at the
//  sentinel, so a plain label carries no color or size of its own and tracks
//  the active theme automatically.
//
//  A disabled label, such as the one beside a field out of use, takes the
//  disabled color whatever its role.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiLabel::Paint (IDxuiPainter & /*painter*/, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    uint32_t  argb = !IsEnabled()     ? theme.ForegroundDisabled()
                   : m_colorFn        ? m_colorFn (theme)
                   : m_useThemeRole   ? (uint32_t) theme.TextColor (m_role)
                                      : m_argb;
    float     dip  = (m_fontDip > 0.0f) ? m_fontDip : theme.BodyFont().sizeDip;



    DrawResolved (text, argb, dip);

    if (m_isRequired && IsEnabled())
    {
        DrawRequiredMark (text, theme.ErrorForeground(), dip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::DrawRequiredMark
//
//  The mark is drawn just past the text, where the text ends on its line,
//  for a label aligned left; the text is one line in every dialog that
//  marks its fields. The mark has its measured width, so a label as wide
//  as its text has the mark too.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiLabel::DrawRequiredMark (IDxuiTextRenderer & text, uint32_t argb, float fontDip) const
{
    HRESULT  hr        = S_OK;
    float    fontPx    = m_scaler.ToPxf (fontDip);
    float    width     = 0.0f;
    float    height    = 0.0f;
    float    markWidth = 0.0f;
    float    left      = 0.0f;



    m_markRect = {};

    if (m_hAlign != DxuiTextHAlign::Left || m_text.empty())
    {
        return;
    }

    hr = text.MeasureString (m_text.c_str(), fontPx, m_fontFace.c_str(), width, height);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.MeasureString (kRequiredMark, fontPx, m_fontFace.c_str(), markWidth, height);
    IGNORE_RETURN_VALUE (hr, S_OK);

    left = (float) m_boundsDip.left + width;

    m_markRect = { (LONG) left, m_boundsDip.top, (LONG) std::ceil (left + markWidth) + 1, m_boundsDip.bottom };

    hr = text.DrawString (kRequiredMark,
                          left,
                          (float) m_boundsDip.top,
                          std::ceil (markWidth) + 1.0f,
                          (float) (m_boundsDip.bottom - m_boundsDip.top),
                          argb,
                          fontPx,
                          m_fontFace.c_str(),
                          DxuiTextHAlign::Left,
                          m_vAlign,
                          m_weight,
                          false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::DrawResolved
//
//  With an elision set, the text is one line, cut to the label's width,
//  rather than wrapped onto lines below. With SetElideHeight it is wrapped
//  and cut to the label's height.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiLabel::DrawResolved (IDxuiTextRenderer & text, uint32_t argb, float fontDip) const
{
    HRESULT       hr = S_OK;
    std::wstring  shown;



    if (m_elide != DxuiElide::None)
    {
        shown = DxuiTextElide::ToWidth (text, m_text, m_scaler.ToPxf (fontDip), m_fontFace.c_str(),
                                        (float) (m_boundsDip.right - m_boundsDip.left), m_elide);

        hr = text.DrawString (shown.c_str(),
                              (float) m_boundsDip.left,
                              (float) m_boundsDip.top,
                              (float) (m_boundsDip.right  - m_boundsDip.left),
                              (float) (m_boundsDip.bottom - m_boundsDip.top),
                              argb,
                              m_scaler.ToPxf (fontDip),
                              m_fontFace.c_str(),
                              m_hAlign,
                              m_vAlign,
                              m_weight,
                              false);
        IGNORE_RETURN_VALUE (hr, S_OK);
        return;
    }

    if (m_elideHeight)
    {
        shown = DxuiTextElide::ToHeight (text, m_text, m_scaler.ToPxf (fontDip), m_fontFace.c_str(),
                                         (float) (m_boundsDip.right - m_boundsDip.left), (float) (m_boundsDip.bottom - m_boundsDip.top));
    }

    hr = text.DrawString (m_elideHeight ? shown.c_str() : m_text.c_str(),
                          (float) m_boundsDip.left,
                          (float) m_boundsDip.top,
                          (float) (m_boundsDip.right  - m_boundsDip.left),
                          (float) (m_boundsDip.bottom - m_boundsDip.top),
                          argb,
                          m_scaler.ToPxf (fontDip),
                          m_fontFace.c_str(),
                          m_hAlign,
                          m_vAlign,
                          m_weight);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::MeasureWrappedDip
//
//  The font resolves as in the theme-less Paint: the label's size, or the
//  fallback size at the sentinel.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiLabel::MeasureWrappedDip (float widthDip, float & outHeightDip) const
{
    float  fontDip = (m_fontDip > 0.0f) ? m_fontDip : s_kFallbackFontDip;



    return DxuiTextRenderer::MeasureWrappedDip (m_text.c_str(), fontDip, m_fontFace.c_str(), m_weight, widthDip, outHeightDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::TryGetTip
//
//  The required mark's tip over the mark as it was last drawn; elsewhere,
//  the label's tip text or function.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiLabel::TryGetTip (POINT pointPx, DxuiTip & tip) const
{
    if (m_isRequired && IsVisible() && IsEnabled() && PtInRect (&m_markRect, pointPx))
    {
        tip        = DxuiTip();
        tip.text   = kRequiredTip;
        tip.anchor = m_markRect;
        return true;
    }

    return IDxuiControl::TryGetTip (pointPx, tip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::GetWrappedHeightDip
//
////////////////////////////////////////////////////////////////////////////////

float DxuiLabel::GetWrappedHeightDip() const
{
    HRESULT  hr       = S_OK;
    float    widthDip = (float) (m_boundsDip.right - m_boundsDip.left) / m_scaler.ToPxf (1.0f);
    float    textDip  = 0.0f;



    if (!m_text.empty() && widthDip > 0.0f)
    {
        hr = MeasureWrappedDip (widthDip, textDip);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return textDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiLabel::IsHeightCutOff
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiLabel::IsHeightCutOff() const
{
    return m_scaler.ToPxf (GetWrappedHeightDip()) > (float) (m_boundsDip.bottom - m_boundsDip.top);
}
