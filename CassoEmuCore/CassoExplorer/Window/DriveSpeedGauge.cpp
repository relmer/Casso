#include "Pch.h"

#include "CassoExplorer/Window/DriveSpeedGauge.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::SetRange
//
//  A range with no width is ignored.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::SetRange (double lowest, double highest)
{
    if (highest > lowest)
    {
        m_lowest  = lowest;
        m_highest = highest;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::SetTargetBand
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::SetTargetBand (double low, double high)
{
    m_bandLow  = (std::min) (low, high);
    m_bandHigh = (std::max) (low, high);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::SetValue
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::SetValue (double value)
{
    m_value    = value;
    m_hasValue = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::ClearValue
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::ClearValue()
{
    m_value    = 0.0;
    m_hasValue = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::GetValueX
//
////////////////////////////////////////////////////////////////////////////////

float DriveSpeedGauge::GetValueX (double value, float left, float width) const
{
    double  fraction = (value - m_lowest) / (m_highest - m_lowest);



    fraction = std::clamp (fraction, 0.0, 1.0);

    return left + (float) fraction * width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::Paint
//
//  The track centered in the bounds, the band over it, a tick under it at
//  each whole value, and the needle across the whole height.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::Paint (IDxuiPainter & painter, IDxuiTextRenderer & /*text*/, const IDxuiTheme & theme)
{
    RECT      bounds   = GetBounds();
    float     inset    = m_scaler.ToPxf (kInsetDip);
    float     trackH   = m_scaler.ToPxf (kTrackHeightDip);
    float     tickH    = m_scaler.ToPxf (kTickHeightDip);
    float     needleW  = m_scaler.ToPxf (kNeedleWidthDip);
    float     left     = (float) bounds.left + inset;
    float     width    = (float) (bounds.right - bounds.left) - 2.0f * inset;
    float     top      = (float) bounds.top;
    float     height   = (float) (bounds.bottom - bounds.top);
    float     trackTop = top + (height - trackH) / 2.0f;
    float     bandLeft = 0.0f;
    float     x        = 0.0f;
    uint32_t  bandArgb = (kBandAlpha << kAlphaShift) | (theme.Accent() & kRgbMask);



    if (!IsVisible() || width <= 0.0f || height <= 0.0f)
    {
        return;
    }

    painter.FillRect    (left, trackTop, width, trackH, theme.ControlBackground());
    painter.OutlineRect (left, trackTop, width, trackH, 1.0f, theme.Border());

    if (m_bandHigh > m_bandLow)
    {
        bandLeft = GetValueX (m_bandLow, left, width);
        painter.FillRect (bandLeft, trackTop, GetValueX (m_bandHigh, left, width) - bandLeft, trackH, bandArgb);
    }

    for (double tick = std::ceil (m_lowest); tick <= m_highest; tick += 1.0)
    {
        x = GetValueX (tick, left, width);
        painter.DrawLine (x, trackTop + trackH, x, trackTop + trackH + tickH, 1.0f, theme.ForegroundMuted());
    }

    if (m_hasValue)
    {
        x = GetValueX (m_value, left, width);
        painter.FillRect (x - needleW / 2.0f, top, needleW, height, theme.Foreground());
    }
}





