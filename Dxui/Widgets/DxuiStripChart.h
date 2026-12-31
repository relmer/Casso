#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiDpiScaler.h"
#include "Widgets/DxuiColorFade.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripChart
//
//  A line of values over the last windowMs, newest at the right edge, with an
//  optional band of target values. Bands set with SetBands are filled in
//  order behind the line, so a later one covers an earlier one. One that is
//  lit has light over it, in its glow color, that fades out past its edges. A
//  band that changes fades to its new color. The target band is then an
//  outline over them. Marks set with SetMarks are dashed lines across the plot,
//  each with a label. The caller passes each value's time, and the clock is
//  read only for the fades. A new value or a changed band invalidates the
//  chart and nothing else does: Paint clears the flag unless a band is partway
//  through a fade, and the owner repaints while IsInvalidated is true or
//  through the callback from SetOnInvalidate. No input and no focus.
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

    using ColorFn      = std::function<uint32_t (const IDxuiTheme & theme)>;
    using InvalidateFn = std::function<void()>;

    struct Band
    {
        double   low     = 0.0;
        double   high    = 0.0;
        ColorFn  colorFn;
        ColorFn  glowFn;
        bool     isLit   = false;
    };

    //  A dashed line at a value, with its label at the left end, above the line
    //  or below it.
    struct Mark
    {
        double        value   = 0.0;
        std::wstring  label;
        bool          isAbove = false;

        bool  operator== (const Mark &) const = default;
    };

    static constexpr int64_t   kDefaultWindowMs  = 60000;
    static constexpr float     kLineThicknessDip = 1.5f;
    static constexpr float     kInsetDip         = 2.0f;
    static constexpr float     kGlowSpreadDip    = 14.0f;
    static constexpr float     kGlowStrength     = 0.45f;
    static constexpr float     kDashDip          = 5.0f;
    static constexpr float     kMarkFontDip      = 11.0f;
    static constexpr float     kMarkHeightDip    = 16.0f;
    static constexpr float     kMarkPadDip       = 6.0f;
    static constexpr uint32_t  kMarkBackAlpha    = 0xC0u;
    static constexpr uint32_t  kBandAlpha        = 0x40u;
    static constexpr int       kAlphaShift       = 24;
    static constexpr uint32_t  kRgbMask          = 0x00FFFFFFu;
    static constexpr uint32_t  kAlphaMask        = 0xFF000000u;
    static constexpr float     kAlphaMax         = 255.0f;

    void  SetWindowMs     (int64_t windowMs);
    void  SetValueRange   (double lowest, double highest);
    void  SetTargetBand   (double low, double high);
    void  ClearTargetBand ();
    void  SetBands        (std::vector<Band> bands);
    void  SetMarks        (std::vector<Mark> marks);
    void  Add             (int64_t timeMs, double value);
    void  Clear           ();
    void  SetOnInvalidate (InvalidateFn fn) { m_onInvalidate = std::move (fn); }

    int64_t                     GetWindowMs   () const { return m_windowMs; }
    bool                        IsInvalidated () const { return m_isInvalidated; }
    bool                        HasTargetBand () const { return m_hasBand; }
    const std::deque<Sample> &  GetSamples    () const { return m_samples; }
    const std::vector<Mark>  &  GetMarks      () const { return m_marks; }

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
    void  Invalidate ();
    void  PaintBands (IDxuiPainter & painter, const IDxuiTheme & theme, float left, float top, float width, float height);
    void  PaintMarks (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float width, float height) const;

    std::deque<Sample>  m_samples;
    std::vector<Band>   m_bands;
    std::vector<Mark>   m_marks;
    DxuiColorFade       m_bandFade;
    DxuiColorFade       m_glowFade;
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
