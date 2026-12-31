#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Widgets/DxuiSeverityBadge.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiSegmentedControl
//
//  A capsule divided into segments, one of them selected, as iOS's
//  segmented control. The segments are equal widths when every label fits
//  in one, and otherwise each is sized to its label. The selected segment sits under a raised pill, and a
//  new selection slides the pill from where it is to the new segment; with
//  the system's animations off it jumps. A click selects the segment under
//  it, and Left, Right, Home and End move the selection while the control
//  has focus. A disabled segment is drawn dimmed and can't be selected by a
//  click or a key. The host calls Tick each frame while WantsTick is true.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiSegmentedControl : public IDxuiControl
{
public:
    using ChangeFn = std::function<void (int newIndex)>;

    static constexpr float    kLabelFontDip = 13.0f;
    static constexpr int64_t  kSlideMs      = 220;

    DxuiSegmentedControl();
    ~DxuiSegmentedControl() override = default;

    // Replaces the segments, all enabled, and selects the first, with no
    // slide.
    void  SetSegments (std::vector<std::wstring> labels);

    // A count badge after a segment's label, in a severity's color, the label
    // and the badge centered together; an empty count removes it. An error
    // color other than 0 takes the theme's place. Cleared by SetSegments.
    void  SetBadge (int index, const std::wstring & count, DxuiSeverity severity, uint32_t errorArgb = 0);

    // SetSelected selects a disabled segment too.
    void  SetSegmentEnabled (int index, bool isEnabled);
    bool  IsSegmentEnabled  (int index) const;

    // A selection made by the host jumps the pill unless isAnimated.
    void  SetSelected (int index, bool isAnimated = false);
    void  SetOnChange (ChangeFn fn) { m_change = std::move (fn); }
    void  SetFocused  (bool focused) { m_focused = focused; }

    // The control the Tab order places this one just ahead of.
    void  SetTabAnchor (const IDxuiControl * anchor) { m_tabAnchor = anchor; }

    // Whether a selection slides the pill; seeded from the system's
    // animation setting.
    void  SetAnimationsEnabled (bool on) { m_animationsEnabled = on; }

    // The narrowest width, in pixels, at which every segment's label fits on
    // one line, measured without a renderer. At that width each segment is
    // as wide as its label, its badge, and a pad at each end.
    int   GetMinWidthPx (const DxuiDpiScaler & scaler) const;

    const std::vector<std::wstring> & GetSegments   () const { return m_labels;   }
    int                               GetSelected   () const { return m_selected; }
    int                               GetHoverIndex () const { return m_hover;    }
    bool                              IsFocused     () const { return m_focused;  }

    // Where the pill is, in segments from the first: a whole number at rest,
    // between two while it slides.
    float  GetPillPosition () const { return m_pillPos; }
    bool   WantsTick       () const { return m_isSliding; }

    // A segment's left edge and width in pixels, by index, with a fraction
    // for a place between two segments.
    struct Span
    {
        float  left  = 0.0f;
        float  width = 0.0f;
    };

    Span   GetSegmentSpan (float position) const;

    int    HitTest       (int x, int y) const;
    void   SetMouseHover (int x, int y);
    bool   OnLButtonDown (int x, int y);
    bool   OnLButtonUp   (int x, int y);
    bool   OnKey         (WPARAM vk);

    //
    //  IDxuiControl overrides
    //
    void                  Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                  Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                  OnMouse           (const DxuiMouseEvent & ev) override;
    bool                  OnKey             (const DxuiKeyEvent   & ev) override;
    void                  OnFocusChanged    (bool focused) override { SetFocused (focused); }
    const IDxuiControl  * GetTabAnchor      () const override { return m_tabAnchor; }
    void                  Tick              (int64_t nowMs) override;
    std::wstring          GetAccessibleName () const override;
    DxuiAccessibleRole    GetAccessibleRole () const override { return DxuiAccessibleRole::TabStrip; }

private:
    void   Commit          (int newIndex);
    void   StartSlide      ();
    void   MeasureSegments ();
    float  GetSegmentWidth (size_t index) const;
    int    FindEnabled     (int from, int step) const;
    void   PaintBadgedLabel (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, int index, float left, float top, float width, float height,
                             uint32_t color, float fontPx);

    static constexpr float  s_kBadgeDip    = 16.0f;
    static constexpr float  s_kBadgeGapDip = 6.0f;

    std::vector<std::wstring>  m_labels;
    std::vector<bool>          m_isSegmentEnabled;
    std::vector<float>         m_naturalDip;
    float                      m_totalDip          = 0.0f;
    std::vector<std::wstring>  m_badges;
    std::vector<DxuiSeverity>  m_badgeSeverities;
    uint32_t                   m_badgeErrorArgb    = 0;
    ChangeFn                   m_change;
    int                        m_selected          = -1;
    int                        m_hover             = -1;
    int                        m_pressed           = -1;
    bool                       m_focused           = false;
    const IDxuiControl       * m_tabAnchor         = nullptr;
    bool                       m_animationsEnabled = true;
    bool                       m_isSliding         = false;
    float                      m_pillPos           = 0.0f;
    float                      m_slideFrom         = 0.0f;
    int64_t                    m_slideStartMs      = -1;
    DxuiDpiScaler              m_scaler;
};
