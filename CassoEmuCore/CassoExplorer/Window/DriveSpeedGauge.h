#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge
//
//  A horizontal scale of drive speeds, with the green, yellow, and red bands
//  of GetSpeedBands, glowing where the reading is, an outline around the
//  target band, a tick at each whole RPM, and a glowing needle at the latest
//  reading. No needle until a reading is set. The glow fades from one band to
//  the next. No input and no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedGauge : public IDxuiControl
{
public:
    static constexpr float     kTrackHeightDip = 12.0f;
    static constexpr float     kNeedleWidthDip = 3.0f;
    static constexpr float     kNeedleDip      = 24.0f;
    static constexpr float     kTickHeightDip  = 4.0f;
    static constexpr float     kInsetDip       = 6.0f;
    static constexpr float     kTargetLineDip  = 1.5f;
    static constexpr int       kDimPercent     = 30;
    static constexpr int       kLitPercent     = 100;
    static constexpr float     kGlowSpreadDip  = 11.0f;
    static constexpr float     kGlowStrength   = 0.65f;
    static constexpr float     kCoreStrength   = 0.45f;
    static constexpr float     kNeedleGlowDip  = 9.0f;
    static constexpr float     kNeedleStrength = 0.75f;
    static constexpr uint32_t  kCoreArgb       = 0xFFFFFFFFu;
    static constexpr int       kNoBand         = -1;
    static constexpr int       kTextPercent    = 65;

    void  SetRange      (double lowest, double highest);
    void  SetTargetBand (double low, double high);
    void  SetValue      (double value);
    void  ClearValue    ();

    //  The bands of the speed's health from the lowest speed to the highest:
    //  red, yellow, green, yellow, and red. The band at litBand is
    //  litPercent of its color over the control background, and the others
    //  are dimPercent. GetSpeedBand is the index of the band a speed is in.
    static std::vector<DxuiStripChart::Band>  GetSpeedBands (double lowest, double highest, int litBand, int dimPercent, int litPercent);
    static int                                GetSpeedBand  (double rpm);

    //  The color of a lit band and of the light around it: the health's
    //  color, or for good, whose color is dark, the brighter read color.
    static uint32_t  GetGlowColor (DriveHealth health, const IDxuiTheme & theme);

    //  The color of a speed's text: the color of its health, or the label's
    //  text role with no reading. Good's color is too close to the background
    //  for text, so its text is the read color, kTextPercent of it over the
    //  theme's text color.
    static DxuiLabel::ColorFn  GetSpeedColorFn (bool hasReading, double rpm);

    bool    HasValue () const { return m_hasValue; }
    double  GetValue () const { return m_value; }

    //  Where a value falls on a scale left and width pixels wide, clamped to
    //  its ends.
    float  GetValueX (double value, float left, float width) const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  PaintBands (IDxuiPainter & painter, const IDxuiTheme & theme, float left, float top, float width, float height);

    DxuiDpiScaler  m_scaler;
    double         m_lowest   = 0.0;
    double         m_highest  = 1.0;
    double         m_bandLow  = 0.0;
    double         m_bandHigh = 0.0;
    double         m_value    = 0.0;
    bool           m_hasValue = false;
    DxuiColorFade  m_bandFade;
    DxuiColorFade  m_glowFade;
};
