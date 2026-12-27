#include "Pch.h"

#include "Widgets/DxuiStripChart.h"
#include "Widgets/DxuiGlow.h"

#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/DxuiTheme.h"
#include "Theme/IDxuiTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::SetWindowMs
//
//  A window under 1 ms is 1 ms. Samples older than the window are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::SetWindowMs (int64_t windowMs)
{
    m_windowMs = std::max<int64_t> (windowMs, 1);

    if (!m_samples.empty())
    {
        while (m_samples.front().timeMs < m_samples.back().timeMs - m_windowMs)
        {
            m_samples.pop_front();
        }
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::SetValueRange
//
//  The values at the plot's bottom and top. A range that is empty or
//  reversed is ignored.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::SetValueRange (double lowest, double highest)
{
    if (highest > lowest)
    {
        m_lowest  = lowest;
        m_highest = highest;

        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::SetTargetBand
//
//  Low and high in either order.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::SetTargetBand (double low, double high)
{
    m_bandLow  = std::min (low, high);
    m_bandHigh = std::max (low, high);
    m_hasBand  = true;

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::ClearTargetBand
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::ClearTargetBand()
{
    m_hasBand = false;

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::SetBands
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::SetBands (std::vector<Band> bands)
{
    m_bands = std::move (bands);

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::SetMarks
//
//  The marks the chart already has don't repaint it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::SetMarks (std::vector<Mark> marks)
{
    if (marks != m_marks)
    {
        m_marks = std::move (marks);

        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::Add
//
//  Appends the sample and drops each one more than the window before it. A
//  time earlier than the newest sample's is treated as equal to it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::Add (int64_t timeMs, double value)
{
    if (!m_samples.empty() && timeMs < m_samples.back().timeMs)
    {
        timeMs = m_samples.back().timeMs;
    }

    m_samples.push_back (Sample { timeMs, value });

    while (m_samples.front().timeMs < timeMs - m_windowMs)
    {
        m_samples.pop_front();
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::Clear
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::Clear()
{
    m_samples.clear();

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::Invalidate
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::Invalidate()
{
    m_isInvalidated = true;

    if (m_onInvalidate)
    {
        m_onInvalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::GetValueY
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStripChart::GetValueY (double value, float top, float height) const
{
    double  fraction = (value - m_lowest) / (m_highest - m_lowest);



    fraction = std::clamp (fraction, 0.0, 1.0);

    return top + height - (float) fraction * height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::GetTimeX
//
////////////////////////////////////////////////////////////////////////////////

float DxuiStripChart::GetTimeX (int64_t timeMs, int64_t newestMs, float left, float width) const
{
    double  fraction = (double) (newestMs - timeMs) / (double) m_windowMs;



    fraction = std::clamp (fraction, 0.0, 1.0);

    return left + width - (float) fraction * width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::Paint
//
//  The background and border, the bands, the target band in the accent color
//  at low alpha, or as an outline over the bands, the marks, then a line
//  through the samples in the accent color. Clears the invalidated flag.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT      bounds    = GetBounds();
    float     inset     = m_scaler.ToPxf (kInsetDip);
    float     thickness = m_scaler.ToPxf (kLineThicknessDip);
    float     x         = (float) bounds.left;
    float     y         = (float) bounds.top;
    float     w         = (float) (bounds.right  - bounds.left);
    float     h         = (float) (bounds.bottom - bounds.top);
    float     plotLeft  = x + inset;
    float     plotTop   = y + inset;
    float     plotW     = w - 2.0f * inset;
    float     plotH     = h - 2.0f * inset;
    float     bandTop   = 0.0f;
    float     bandBase  = 0.0f;
    uint32_t  bandArgb  = (kBandAlpha << kAlphaShift) | (theme.Accent() & kRgbMask);
    int64_t   newestMs  = 0;



    m_isInvalidated = false;

    if (!IsVisible() || plotW <= 0.0f || plotH <= 0.0f)
    {
        return;
    }

    painter.FillRect    (x, y, w, h, theme.ControlBackground());
    painter.OutlineRect (x, y, w, h, 1.0f, theme.Border());

    PaintBands (painter, theme, plotLeft, plotTop, plotW, plotH);

    if (m_hasBand)
    {
        bandTop  = GetValueY (m_bandHigh, plotTop, plotH);
        bandBase = GetValueY (m_bandLow,  plotTop, plotH);

        if (m_bands.empty())
        {
            painter.FillRect (plotLeft, bandTop, plotW, bandBase - bandTop, bandArgb);
        }
        else
        {
            painter.OutlineRect (plotLeft, bandTop, plotW, bandBase - bandTop, 1.0f, theme.ForegroundMuted());
        }
    }

    PaintMarks (painter, text, theme, plotLeft, plotTop, plotW, plotH);

    if (m_samples.empty())
    {
        return;
    }

    newestMs = m_samples.back().timeMs;

    for (size_t at = 1; at < m_samples.size(); at++)
    {
        const Sample  & from = m_samples[at - 1];
        const Sample  & to   = m_samples[at];

        painter.DrawLine (GetTimeX (from.timeMs, newestMs, plotLeft, plotW),
                          GetValueY (from.value, plotTop, plotH),
                          GetTimeX (to.timeMs,   newestMs, plotLeft, plotW),
                          GetValueY (to.value,   plotTop, plotH),
                          thickness,
                          theme.Accent());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::PaintBands
//
//  Every band, then the light of the lit ones over them. The alpha of a glow
//  color is how far the light has faded in or out.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::PaintBands (IDxuiPainter & painter, const IDxuiTheme & theme, float left, float top, float width, float height)
{
    float     bandTop = 0.0f;
    float     bandH   = 0.0f;
    float     spread  = m_scaler.ToPxf (kGlowSpreadDip);
    uint32_t  glow    = 0;



    if (m_bands.empty())
    {
        return;
    }

    for (size_t index = 0; index < m_bands.size(); index++)
    {
        const Band  & band = m_bands[index];

        bandTop = GetValueY (band.high, top, height);
        bandH   = GetValueY (band.low,  top, height) - bandTop;

        painter.FillRect (left, bandTop, width, bandH, m_bandFade.GetColor (index, band.colorFn (theme)));
    }

    painter.PushClipRect (left, top, width, height);

    for (size_t index = 0; index < m_bands.size(); index++)
    {
        const Band  & band = m_bands[index];

        glow = band.glowFn ? band.glowFn (theme) & kRgbMask : 0;
        glow = m_glowFade.GetColor (index, band.isLit ? glow | kAlphaMask : glow);

        if ((glow & kAlphaMask) != 0)
        {
            bandTop = GetValueY (band.high, top, height);
            bandH   = GetValueY (band.low,  top, height) - bandTop;

            DxuiGlow::DrawBeam (painter, left, bandTop, width, bandH, spread, glow, kGlowStrength * (float) (glow >> kAlphaShift) / kAlphaMax);
        }
    }

    painter.PopClipRect();

    m_isInvalidated = m_bandFade.IsActive();
    m_isInvalidated = m_glowFade.IsActive() || m_isInvalidated;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart::PaintMarks
//
//  A label that doesn't fit between its line and the plot's edge is moved
//  inside the plot. A dim backing separates it from the bands and the target's
//  outline.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripChart::PaintMarks (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float width, float height) const
{
    float  dash   = m_scaler.ToPxf (kDashDip);
    float  labelH = m_scaler.ToPxf (kMarkHeightDip);
    float  pad    = m_scaler.ToPxf (kMarkPadDip);
    float  font   = m_scaler.ToPxf (kMarkFontDip);
    float  lineY  = 0.0f;
    float  labelY = 0.0f;
    float  labelW = 0.0f;
    float  textH  = 0.0f;



    for (const Mark & mark : m_marks)
    {
        HRESULT  hrMeasure = text.MeasureString (mark.label.c_str(), font, DxuiTheme::GetUiFace(), labelW, textH);



        lineY  = GetValueY (mark.value, top, height);
        labelY = std::clamp (mark.isAbove ? lineY - labelH : lineY, top, std::max (top, top + height - labelH));

        for (float x = 0.0f; x < width; x += 2.0f * dash)
        {
            painter.DrawLine (left + x, lineY, left + std::min (x + dash, width), lineY, 1.0f, theme.ForegroundMuted());
        }

        if (SUCCEEDED (hrMeasure))
        {
            painter.FillRect (left + pad / 2.0f, labelY + 1.0f, labelW + pad, labelH - 2.0f, (kMarkBackAlpha << kAlphaShift) | (theme.ControlBackground() & kRgbMask));
        }

        text.DrawString (mark.label.c_str(), left + pad, labelY, width - 2.0f * pad, labelH, theme.Foreground(), font, DxuiTheme::GetUiFace(),
                         DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }
}
