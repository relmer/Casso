#include "Pch.h"

#include "CassoExplorer/Window/DriveSpeedGauge.h"
#include "CassoLink/Diagnostics/DriveSuite.h"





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
//  DriveSpeedGauge::GetSpeedBands
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiStripChart::Band> DriveSpeedGauge::GetSpeedBands (double lowest, double highest, int litBand, int dimPercent, int litPercent)
{
    struct Band
    {
        double       low;
        double       high;
        DriveHealth  health;
    };

    const Band                         ranges[] =
    {
        { lowest,                     DriveSuite::kYellowLowRpm,  DriveHealth::Bad     },
        { DriveSuite::kYellowLowRpm,  DriveSuite::kGreenLowRpm,   DriveHealth::Warning },
        { DriveSuite::kGreenLowRpm,   DriveSuite::kGreenHighRpm,  DriveHealth::Good    },
        { DriveSuite::kGreenHighRpm,  DriveSuite::kYellowHighRpm, DriveHealth::Warning },
        { DriveSuite::kYellowHighRpm, highest,                    DriveHealth::Bad     },
    };
    std::vector<DxuiStripChart::Band>  bands;



    for (const Band & range : ranges)
    {
        DriveHealth                    health  = range.health;
        bool                           isLit   = (int) bands.size() == litBand;
        int                            percent = isLit ? litPercent : dimPercent;
        DxuiStripChart::Band           band    = { range.low, range.high };



        band.colorFn = [health, isLit, percent] (const IDxuiTheme & theme)
        {
            uint32_t  color = isLit ? GetGlowColor (health, theme) : DriveTestTreeModel::GetHealthColor (health, theme);



            return DriveTestTreeModel::Fade (color, theme.ControlBackground(), percent);
        };

        band.glowFn = [health] (const IDxuiTheme & theme) { return GetGlowColor (health, theme); };
        band.isLit  = isLit;

        bands.push_back (std::move (band));
    }

    return bands;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::GetSpeedBand
//
////////////////////////////////////////////////////////////////////////////////

int DriveSpeedGauge::GetSpeedBand (double rpm)
{
    constexpr int  kLowRed     = 0;
    constexpr int  kLowYellow  = 1;
    constexpr int  kGreen      = 2;
    constexpr int  kHighYellow = 3;
    constexpr int  kHighRed    = 4;
    DriveHealth    health      = DriveTestTreeModel::GetSpeedHealth (rpm);
    bool           isSlow      = rpm < DriveSuite::kNominalRpm;



    return (health == DriveHealth::Good)    ? kGreen
         : (health == DriveHealth::Warning) ? (isSlow ? kLowYellow : kHighYellow)
                                            : (isSlow ? kLowRed    : kHighRed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::GetGlowColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveSpeedGauge::GetGlowColor (DriveHealth health, const IDxuiTheme & theme)
{
    return (health == DriveHealth::Good) ? DriveTestTreeModel::GetReadColor (theme) : DriveTestTreeModel::GetHealthColor (health, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::GetSpeedColorFn
//
////////////////////////////////////////////////////////////////////////////////

DxuiLabel::ColorFn DriveSpeedGauge::GetSpeedColorFn (bool hasReading, double rpm)
{
    DriveHealth         health = DriveTestTreeModel::GetSpeedHealth (rpm);
    DxuiLabel::ColorFn  fn;



    if (hasReading)
    {
        fn = [health] (const IDxuiTheme & theme)
        {
            return (health == DriveHealth::Good) ? DriveTestTreeModel::Fade (DriveTestTreeModel::GetReadColor (theme), theme.Foreground(), kTextPercent)
                                                 : DriveTestTreeModel::GetHealthColor (health, theme);
        };
    }

    return fn;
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
//  The track centered in the bounds, the speed bands over it, then the one
//  with the reading and its light, the target's outline, a tick under the
//  track at each whole value, and the needle.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::Paint (IDxuiPainter & painter, IDxuiTextRenderer & /*text*/, const IDxuiTheme & theme)
{
    RECT      bounds   = GetBounds();
    float     inset    = m_scaler.ToPxf (kInsetDip);
    float     trackH   = m_scaler.ToPxf (kTrackHeightDip);
    float     tickH    = m_scaler.ToPxf (kTickHeightDip);
    float     needleW  = m_scaler.ToPxf (kNeedleWidthDip);
    float     needleH  = m_scaler.ToPxf (kNeedleDip);
    float     left     = (float) bounds.left + inset;
    float     width    = (float) (bounds.right - bounds.left) - 2.0f * inset;
    float     top      = (float) bounds.top;
    float     height   = (float) (bounds.bottom - bounds.top);
    float     trackTop = top + (height - trackH) / 2.0f;
    float     needleY  = trackTop + (trackH - needleH) / 2.0f;
    float     bandLeft = 0.0f;
    float     x        = 0.0f;



    if (!IsVisible() || width <= 0.0f || height <= 0.0f)
    {
        return;
    }

    PaintBands (painter, theme, left, trackTop, width, trackH);

    if (m_bandHigh > m_bandLow)
    {
        bandLeft = GetValueX (m_bandLow, left, width);
        painter.OutlineRect (bandLeft, trackTop, GetValueX (m_bandHigh, left, width) - bandLeft, trackH, m_scaler.ToPxf (kTargetLineDip), theme.Foreground());
    }

    for (double tick = std::ceil (m_lowest); tick <= m_highest; tick += 1.0)
    {
        x = GetValueX (tick, left, width);
        painter.DrawLine (x, trackTop + trackH, x, trackTop + trackH + tickH, 1.0f, theme.ForegroundMuted());
    }

    if (m_hasValue)
    {
        x = GetValueX (m_value, left, width) - needleW / 2.0f;

        DxuiGlow::DrawHalo (painter, x, needleY, needleW, needleH, 0.0f, m_scaler.ToPxf (kNeedleGlowDip), theme.Foreground(), kNeedleStrength);
        painter.FillRect   (x, needleY, needleW, needleH, theme.Foreground());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge::PaintBands
//
//  Every band and the track's border, then the light around each band that has
//  any, then those bands again with a bright line along the center. The alpha of
//  a glow color is how far the light has faded in or out.
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedGauge::PaintBands (IDxuiPainter & painter, const IDxuiTheme & theme, float left, float top, float width, float height)
{
    std::vector<DxuiStripChart::Band>  bands  = GetSpeedBands (m_lowest, m_highest, m_hasValue ? GetSpeedBand (m_value) : kNoBand, kDimPercent, kLitPercent);
    float                              spread = m_scaler.ToPxf (kGlowSpreadDip);
    float                              x      = 0.0f;
    float                              w      = 0.0f;
    float                              level  = 0.0f;
    uint32_t                           fill   = 0;
    uint32_t                           glow   = 0;



    for (size_t index = 0; index < bands.size(); index++)
    {
        x = GetValueX (bands[index].low,  left, width);
        w = GetValueX (bands[index].high, left, width) - x;

        painter.FillRect (x, top, w, height, m_bandFade.GetColor (index, bands[index].colorFn (theme)));
    }

    painter.OutlineRect (left, top, width, height, 1.0f, theme.Border());

    for (size_t index = 0; index < bands.size(); index++)
    {
        glow  = bands[index].glowFn (theme);
        glow  = m_glowFade.GetColor (index, bands[index].isLit ? glow | DxuiStripChart::kAlphaMask : glow & DxuiStripChart::kRgbMask);
        level = (float) (glow >> DxuiStripChart::kAlphaShift) / DxuiStripChart::kAlphaMax;

        if (level > 0.0f)
        {
            x    = GetValueX (bands[index].low,  left, width);
            w    = GetValueX (bands[index].high, left, width) - x;
            fill = m_bandFade.GetColor (index, bands[index].colorFn (theme));

            DxuiGlow::DrawHalo (painter, x, top, w, height, 0.0f, spread, glow, kGlowStrength * level);
            painter.FillRect   (x, top, w, height, fill);
            DxuiGlow::DrawBeam (painter, x, top, w, height, 0.0f, kCoreArgb, kCoreStrength * level);
        }
    }
}
