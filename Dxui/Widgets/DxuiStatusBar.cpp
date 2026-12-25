#include "Pch.h"

#include "DxuiStatusBar.h"

#include "Core/DxuiTextElide.h"
#include "Theme/DxuiTheme.h"
#include "Widgets/DxuiMenuBar.h"
#include "Widgets/DxuiShadowedText.h"
#include "Render/IDxuiPainter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetBandDp
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStatusBar::GetBandDp()
{
    return DxuiMenuBar::GetStripHeightPx (DxuiDpiScaler::kBaseDpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetFields
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetFields (std::vector<Field> fields)
{
    m_fields = std::move (fields);
    m_fieldRects.assign (m_fields.size(), RECT {});

    Layout (m_boundsDip, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetText (size_t index, std::wstring text)
{
    if (index < m_fields.size())
    {
        m_fields[index].text = std::move (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetOverlay
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetOverlay (size_t index, std::function<void (IDxuiPainter &, const RECT &)> overlay)
{
    if (index < m_fields.size())
    {
        m_fields[index].overlay = std::move (overlay);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetMeter
//
//  The fill is clamped to the meter; a negative fraction hides it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetMeter (size_t index, float fraction, uint32_t argb)
{
    if (index < m_fields.size())
    {
        m_fields[index].meter     = (fraction < 0.0f) ? -1.0f : (std::min) (fraction, 1.0f);
        m_fields[index].meterArgb = argb;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetFill
//
//  The fill is clamped to the field; a negative fraction removes it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetFill (size_t index, float fraction, uint32_t fromArgb, uint32_t toArgb)
{
    if (index < m_fields.size())
    {
        m_fields[index].fill         = (fraction < 0.0f) ? -1.0f : (std::min) (fraction, 1.0f);
        m_fields[index].fillFromArgb = fromArgb;
        m_fields[index].fillToArgb   = toArgb;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetBar
//
//  The bar is clamped to the field; a negative fraction removes it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetBar (size_t index, float fraction, uint32_t fromArgb, uint32_t toArgb)
{
    if (index < m_fields.size())
    {
        m_fields[index].bar         = (fraction < 0.0f) ? -1.0f : (std::min) (fraction, 1.0f);
        m_fields[index].barFromArgb = fromArgb;
        m_fields[index].barToArgb   = toArgb;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::SetWidth
//
//  Takes effect at the next layout.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::SetWidth (size_t index, int widthDip)
{
    if (index < m_fields.size())
    {
        m_fields[index].widthDip = widthDip;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::MeasureFieldWidthDip
//
//  Measured at the font's DIP size, so the width is in DIPs; rounded up so
//  the widest text is never elided, with the padding on both sides.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStatusBar::MeasureFieldWidthDip (IDxuiTextRenderer & text, const std::vector<std::wstring> & texts)
{
    HRESULT  hr      = S_OK;
    float    widest  = 0.0f;
    float    width   = 0.0f;
    float    height  = 0.0f;



    for (const std::wstring & candidate : texts)
    {
        hr = text.MeasureString (candidate.c_str(), kFontDip, DxuiTheme::kBodyFace, width, height);
        CHR (hr);

        widest = (std::max) (widest, width);
    }

    CBR (widest > 0.0f);

Error:
    return SUCCEEDED (hr) ? (int) std::ceil (widest) + 2 * kFieldPadDip : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetFieldRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiStatusBar::GetFieldRect (size_t index) const
{
    return (index < m_fieldRects.size()) ? m_fieldRects[index] : RECT {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::FindFieldAt
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStatusBar::FindFieldAt (POINT point) const
{
    for (size_t i = 0; i < m_fieldRects.size(); i++)
    {
        const RECT &  r = m_fieldRects[i];

        if (point.x >= r.left && point.x < r.right && point.y >= r.top && point.y < r.bottom)
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::Layout
//
//  Fixed fields first, then the stretch field gets the remainder. With no
//  stretch field the fixed ones sit from the left and the rest is empty; with
//  more than one, only the first stretches and the others are treated as
//  fixed, so the widths always add up.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int     totalPx   = boundsDip.right - boundsDip.left;
    int     fixedPx   = 0;
    int     stretchAt = -1;
    int     x         = boundsDip.left;
    size_t  i         = 0;



    SetBounds (boundsDip);
    m_scaler = scaler;
    m_fieldRects.assign (m_fields.size(), RECT {});

    for (i = 0; i < m_fields.size(); i++)
    {
        if (m_fields[i].stretch && stretchAt < 0)
        {
            stretchAt = (int) i;
        }
        else
        {
            fixedPx += (m_fields[i].widthPx >= 0) ? m_fields[i].widthPx : m_scaler.ToPx (m_fields[i].widthDip);
        }
    }

    for (i = 0; i < m_fields.size(); i++)
    {
        int  widthPx = ((int) i == stretchAt) ? (std::max) (totalPx - fixedPx, 0)
                                              : (m_fields[i].widthPx >= 0) ? m_fields[i].widthPx : m_scaler.ToPx (m_fields[i].widthDip);

        m_fieldRects[i] = RECT { x, boundsDip.top, x + widthPx, boundsDip.bottom };
        x += widthPx;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::FindStretchField
//
//  The first field that stretches, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStatusBar::FindStretchField() const
{
    auto  found = std::ranges::find_if (m_fields, [] (const Field & field) { return field.stretch; });



    return (found != m_fields.end()) ? (int) (found - m_fields.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::FitStretchField
//
//  When the stretch field's text is wider than its room, spare width is
//  taken from the fields that can narrow, from the left, until it fits. The
//  layout runs first, so each field has its full width again once the text
//  is short.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::FitStretchField (IDxuiTextRenderer & text)
{
    int               stretchAt = FindStretchField();
    float             fontPx    = m_scaler.ToPxf (kFontDip);
    float             padPx     = m_scaler.ToPxf ((float) kFieldPadDip) * 2.0f;
    int               needed    = 0;
    int               room      = 0;
    int               spare     = 0;
    int               x         = m_boundsDip.left;
    std::vector<int>  widths;
    auto              getNeeded = [&] (const Field & field)
    {
        HRESULT  hr    = S_OK;
        float    textW = 0.0f;
        float    textH = 0.0f;



        if (field.text.empty())
        {
            return 0;
        }

        hr = text.MeasureString (field.text.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);
        return SUCCEEDED (hr) ? (int) std::ceil (textW + padPx) : INT_MAX;
    };



    if (stretchAt < 0 || std::ranges::none_of (m_fields, [] (const Field & field) { return field.canNarrow; }))
    {
        return;
    }

    Layout (m_boundsDip, m_scaler);

    for (size_t i = 0; i < m_fieldRects.size(); i++)
    {
        widths.push_back (m_fieldRects[i].right - m_fieldRects[i].left);
    }

    room   = widths[(size_t) stretchAt];
    needed = getNeeded (m_fields[(size_t) stretchAt]);

    for (size_t i = 0; i < m_fields.size() && needed != INT_MAX && room < needed; i++)
    {
        if (m_fields[i].canNarrow)
        {
            spare      = std::clamp (widths[i] - getNeeded (m_fields[i]), 0, needed - room);
            widths[i] -= spare;
            room      += spare;
        }
    }

    widths[(size_t) stretchAt] = room;

    for (size_t i = 0; i < m_fieldRects.size(); i++)
    {
        m_fieldRects[i].left  = x;
        m_fieldRects[i].right = x + widths[i];
        x                    += widths[i];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::Paint
//
//  The band, a divider along its top, a divider between fields, and each
//  field's text elided to fit. A field that is a meter has its fill drawn
//  first and its text over it with a shadow, so the text reads on the fill's
//  colors and on the band alike.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float    padPx   = m_scaler.ToPxf ((float) kFieldPadDip);
    float    fontPx  = m_scaler.ToPxf (kFontDip);
    float    lineW   = (float) (std::max) (1L, std::lround (m_scaler.ToPxf (1.0f)));
    float    flowX   = (float) m_boundsDip.left + m_scaler.ToPxf (m_leadDip);
    float    gapPx   = m_scaler.ToPxf (kFlowGapDip);
    float    ruleH   = m_scaler.ToPxf (kFlowRuleDip);
    float    limitX  = GetFlowLimitPx (padPx);
    float    textW   = 0.0f;
    float    textH   = 0.0f;
    size_t   i       = 0;
    HRESULT  hr      = S_OK;



    FitStretchField (text);

    painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                      (float) (m_boundsDip.right - m_boundsDip.left),
                      (float) (m_boundsDip.bottom - m_boundsDip.top), theme.StatusBackground());

    if (m_dividers)
    {
        painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                          (float) (m_boundsDip.right - m_boundsDip.left), lineW, theme.Divider());
    }

    m_elided.assign (m_fields.size(), false);

    for (i = 0; i < m_fields.size() && i < m_fieldRects.size(); i++)
    {
        const RECT &  r      = m_fieldRects[i];
        float         left   = (float) r.left + padPx;
        float         boxW   = 0.0f;
        std::wstring  shown;

        //  A field after flowing ones starts past their text, which is as
        //  wide as it is rather than as wide as their rectangles. A field
        //  further right starts there too when their text runs past its left
        //  edge, and the field's text is cut short to the room left. The
        //  flowing fields listed after this one are drawn there as well.
        left = (std::max) (left, flowX + (m_fields[i].flow ? 0.0f : MeasureFlowAfterPx (text, i, fontPx, gapPx + lineW + gapPx)));
        boxW = (float) r.right - padPx - left;

        if (i > 0 && m_dividers)
        {
            painter.FillRect ((float) r.left, (float) r.top + lineW * 4.0f, lineW,
                              (float) (r.bottom - r.top) - lineW * 8.0f, theme.Divider());
        }

        if (m_fields[i].meter >= 0.0f)
        {
            PaintMeter (painter, m_fields[i], r, theme);
            boxW -= m_scaler.ToPxf ((float) (m_fields[i].meterWidthDip + kFieldPadDip));
        }

        if (m_fields[i].fill >= 0.0f)
        {
            painter.FillHorizontalGradientRect ((float) r.left, (float) r.top + lineW,
                                                (float) (r.right - r.left) * m_fields[i].fill,
                                                (float) (r.bottom - r.top) - lineW,
                                                m_fields[i].fillFromArgb, m_fields[i].fillToArgb);
        }

        if (m_fields[i].bar >= 0.0f)
        {
            PaintBar (painter, m_fields[i], r);
        }

        if (m_fields[i].text.empty())
        {
            continue;
        }

        //  A flowing field follows the one before it, as wide as its text,
        //  or as wide as the room left before a reserved field.
        if (m_fields[i].flow)
        {
            if (flowX >= limitX)
            {
                m_elided[i] = true;
                continue;
            }

            shown       = DxuiTextElide::ToWidth (text, m_fields[i].text, fontPx, DxuiTheme::GetUiFace(), limitX - flowX, DxuiElide::Tail);
            m_elided[i] = shown != m_fields[i].text;

            hr = text.MeasureString (shown.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);

            if (FAILED (hr))
            {
                continue;
            }

            hr = text.DrawString (shown.c_str(), flowX, (float) r.top, textW + 1.0f,
                                  (float) (r.bottom - r.top), theme.ForegroundMuted(), fontPx,
                                  DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::CenterOnCapHeight,
                                  DxuiFontWeight::Normal, false);
            IGNORE_RETURN_VALUE (hr, S_OK);

            flowX += std::ceil (textW) + gapPx;

            if (!m_elided[i])
            {
                painter.FillRect (std::floor (flowX), (float) r.top + ((float) (r.bottom - r.top) - ruleH) * 0.5f,
                                  lineW, ruleH, theme.ForegroundMuted());
            }

            flowX += lineW + gapPx;
            continue;
        }

        if (boxW <= 0.0f)
        {
            continue;
        }

        shown       = DxuiTextElide::ToWidth (text, m_fields[i].text, fontPx, DxuiTheme::GetUiFace(), boxW, DxuiElide::Tail);
        m_elided[i] = shown != m_fields[i].text;

        if (m_fields[i].fill >= 0.0f)
        {
            DxuiShadowedText::PaintShadowed (text, shown.c_str(), left, (float) r.top, boxW,
                                             (float) (r.bottom - r.top), kFillTextArgb, fontPx,
                                             DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::CenterOnCapHeight,
                                             (std::max) (1, m_scaler.ToPx (kShadowReachDip)));
            continue;
        }

        hr = text.DrawString (shown.c_str(), left, (float) r.top, boxW,
                              (float) (r.bottom - r.top), theme.ForegroundMuted(), fontPx,
                              DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::CenterOnCapHeight,
                              DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (m_fields[i].overlay)
        {
            m_fields[i].overlay (painter, r);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::PaintMeter
//
//  A track at the field's right end, inset by the field padding and centered
//  on the band, with the filled part from its left.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::PaintMeter (IDxuiPainter & painter, const Field & field, const RECT & fieldRect, const IDxuiTheme & theme) const
{
    float  padPx   = m_scaler.ToPxf ((float) kFieldPadDip);
    float  widthPx = m_scaler.ToPxf ((float) field.meterWidthDip);
    float  highPx  = m_scaler.ToPxf ((float) kMeterHeightDip);
    float  lineW   = (float) (std::max) (1L, std::lround (m_scaler.ToPxf (1.0f)));
    float  left    = (float) fieldRect.right - padPx - widthPx;
    float  top     = (float) fieldRect.top + ((float) (fieldRect.bottom - fieldRect.top) - highPx) / 2.0f;



    if (widthPx <= 0.0f || left < (float) fieldRect.left)
    {
        return;
    }

    painter.FillRect    (left, top, widthPx, highPx, theme.ControlBackground());
    painter.FillRect    (left, top, widthPx * field.meter, highPx, field.meterArgb);
    painter.OutlineRect (left, top, widthPx, highPx, lineW, theme.Border());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::PaintBar
//
//  A thin strip near the field's bottom, inset by the field padding at each
//  side, filled from its left; at least a pixel tall at any DPI.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStatusBar::PaintBar (IDxuiPainter & painter, const Field & field, const RECT & fieldRect) const
{
    float  padPx   = m_scaler.ToPxf ((float) kFieldPadDip);
    float  highPx  = (float) (std::max) (1L, std::lround (m_scaler.ToPxf (kBarHeightDip)));
    float  insetPx = (float) std::lround (m_scaler.ToPxf (kBarInsetDip));
    float  trackPx = (float) (fieldRect.right - fieldRect.left) - 2.0f * padPx;
    float  top     = (float) fieldRect.bottom - insetPx - highPx;



    if (trackPx <= 0.0f || field.bar <= 0.0f)
    {
        return;
    }

    painter.FillHorizontalGradientRect ((float) fieldRect.left + padPx, top, trackPx * field.bar, highPx,
                                        field.barFromArgb, field.barToArgb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::OnMouse
//
//  A left press on a field with a click action runs it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiStatusBar::OnMouse (const DxuiMouseEvent & ev)
{
    int  index = FindFieldAt (ev.positionDip);



    if (index < 0 || !m_fields[(size_t) index].onClick)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        m_fields[(size_t) index].onClick (m_fieldRects[(size_t) index]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiStatusBar::GetCursorForPoint (POINT clientPx) const
{
    int  index = FindFieldAt (clientPx);



    return (index >= 0 && m_fields[(size_t) index].onClick) ? IDC_HAND : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetFlowLimitPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStatusBar::GetFlowLimitPx (float padPx) const
{
    for (size_t i = 0; i < m_fields.size() && i < m_fieldRects.size(); i++)
    {
        if (m_fields[i].isReserved && m_fieldRects[i].right > m_fieldRects[i].left)
        {
            return (float) m_fieldRects[i].left - padPx;
        }
    }

    return (float) m_boundsDip.right - padPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::MeasureFlowAfterPx
//
//  `stepPx` is the room one flowing field takes past its text: the gap, the
//  divider, and the gap after it.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStatusBar::MeasureFlowAfterPx (IDxuiTextRenderer & text, size_t index, float fontPx, float stepPx) const
{
    float    totalPx = 0.0f;
    float    textW   = 0.0f;
    float    textH   = 0.0f;
    size_t   i       = 0;
    HRESULT  hr      = S_OK;



    for (i = index + 1; i < m_fields.size(); i++)
    {
        if (!m_fields[i].flow || m_fields[i].text.empty())
        {
            continue;
        }

        hr = text.MeasureString (m_fields[i].text.c_str(), fontPx, DxuiTheme::GetUiFace(), textW, textH);

        if (SUCCEEDED (hr))
        {
            totalPx += std::ceil (textW) + stepPx;
        }
    }

    return totalPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar::GetAccessibleName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiStatusBar::GetAccessibleName() const
{
    std::wstring  name;



    for (const Field & field : m_fields)
    {
        if (field.text.empty())
        {
            continue;
        }

        if (!name.empty())
        {
            name += L", ";
        }

        name += field.text;
    }

    return name;
}
