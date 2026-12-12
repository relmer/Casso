#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiDpiScaler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart
//
//  A line of values over the last windowMs, newest at the right edge, with an
//  optional band of target values. The caller passes each value's time, so
//  no clock is read. Adding a value invalidates the chart and
//  nothing else does: Paint clears the flag, and the owner repaints while
//  IsInvalidated is true or through the callback from SetOnInvalidate. No
//  input and no focus.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiStripChart : public IDxuiControl
{
public:
    struct Sample
    {
        int64_t  timeMs = 0;
        double   value  = 0.0;
    };

    using InvalidateFn = std::function<void()>;

    static constexpr int64_t   kDefaultWindowMs  = 60000;
    static constexpr float     kLineThicknessDip = 1.5f;
    static constexpr float     kInsetDip         = 2.0f;
    static constexpr uint32_t  kBandAlpha        = 0x40u;
    static constexpr int       kAlphaShift       = 24;
    static constexpr uint32_t  kRgbMask          = 0x00FFFFFFu;

    void  SetWindowMs     (int64_t windowMs);
    void  SetValueRange   (double lowest, double highest);
    void  SetTargetBand   (double low, double high);
    void  ClearTargetBand ();
    void  Add             (int64_t timeMs, double value);
    void  Clear           ();
    void  SetOnInvalidate (InvalidateFn fn) { m_onInvalidate = std::move (fn); }

    int64_t                     GetWindowMs   () const { return m_windowMs; }
    bool                        IsInvalidated () const { return m_isInvalidated; }
    bool                        HasTargetBand () const { return m_hasBand; }
    const std::deque<Sample> &  GetSamples    () const { return m_samples; }

    //  Where a value falls in a plot top and height pixels tall: the top for
    //  the highest value in the range and the bottom for the lowest, and
    //  clamped to them for a value outside it.
    float  GetValueY (double value, float top, float height) const;

    //  Where a sample's time falls in a plot left and width pixels wide: the
    //  right edge for the newest time and the left edge for a time the whole
    //  window before it.
    float  GetTimeX  (int64_t timeMs, int64_t newestMs, float left, float width) const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;


private:
    void  Invalidate();

    std::deque<Sample>  m_samples;
    int64_t             m_windowMs      = kDefaultWindowMs;
    double              m_lowest        = 0.0;
    double              m_highest       = 1.0;
    double              m_bandLow       = 0.0;
    double              m_bandHigh      = 0.0;
    bool                m_hasBand       = false;
    bool                m_isInvalidated = true;
    InvalidateFn        m_onInvalidate;
    DxuiDpiScaler       m_scaler;
};
