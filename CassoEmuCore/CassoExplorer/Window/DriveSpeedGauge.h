#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedGauge
//
//  A horizontal scale of drive speeds, with the target band filled in the
//  accent color, a tick at each whole RPM, and a needle at the latest
//  reading. No needle until a reading is set. No input and no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedGauge : public IDxuiControl
{
public:
    static constexpr float     kTrackHeightDip = 12.0f;
    static constexpr float     kNeedleWidthDip = 3.0f;
    static constexpr float     kTickHeightDip  = 4.0f;
    static constexpr float     kInsetDip       = 6.0f;
    static constexpr uint32_t  kBandAlpha      = 0x80u;
    static constexpr int       kAlphaShift     = 24;
    static constexpr uint32_t  kRgbMask        = 0x00FFFFFFu;

    void  SetRange      (double lowest, double highest);
    void  SetTargetBand (double low, double high);
    void  SetValue      (double value);
    void  ClearValue    ();

    bool    HasValue () const { return m_hasValue; }
    double  GetValue () const { return m_value; }

    //  Where a value falls on a scale left and width pixels wide, clamped to
    //  its ends.
    float  GetValueX (double value, float left, float width) const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    DxuiDpiScaler  m_scaler;
    double         m_lowest   = 0.0;
    double         m_highest  = 1.0;
    double         m_bandLow  = 0.0;
    double         m_bandHigh = 0.0;
    double         m_value    = 0.0;
    bool           m_hasValue = false;
};
