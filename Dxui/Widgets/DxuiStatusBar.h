#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStatusBar
//
//  A strip of text fields along the bottom of a window.
//
//  Fixed fields keep their width; one stretch field takes what is left, and a
//  field whose text does not fit is elided at its tail rather than overflowing
//  into its neighbor. The band is as tall as the menu bar's strip, so a window
//  with both reads as one set of chrome.
//
//  A field can also hold a meter at its right end, or be a meter itself,
//  filled from its left with its text over the fill, and run an action when
//  it is pressed, such as opening a popup above it.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiStatusBar : public IDxuiControl
{
public:
    struct Field
    {
        std::wstring  text;
        int           widthDip = 0;
        bool          stretch  = false;

        //  A width in pixels, used instead of widthDip when not negative, for
        //  a field that has to line up with an edge elsewhere in the window.
        int           widthPx  = -1;

        //  Placed right after the flowing field before it, as wide as its
        //  text, with a short divider after it: File Explorer's item count
        //  and selection. Flowing fields come first; an empty one takes no
        //  room and draws no divider. Its own rectangle is not used. A
        //  flowing field listed after the stretch field is drawn with the
        //  others, and the stretch field's text starts past it.
        bool          flow     = false;

        //  The field's room is for a control the host draws over it, so no
        //  text is drawn there. A flowing field's text is cut short before it.
        bool          isReserved = false;

        //  A meter along the field's right end, meterWidthDip wide, filled
        //  to meter (0 to 1) in meterArgb; the text takes the rest. A
        //  negative meter draws none.
        float         meter         = -1.0f;
        uint32_t      meterArgb     = 0;
        int           meterWidthDip = 0;

        //  The whole field as a meter: its background filled from the left to
        //  fill (0 to 1), blending from fillFromArgb at the left edge to
        //  fillToArgb at the fill's end, with the text drawn over it in
        //  white with a shadow so it reads over the fill and the band alike.
        //  A negative fill draws none, and the text as usual.
        float         fill          = -1.0f;
        uint32_t      fillFromArgb  = 0;
        uint32_t      fillToArgb    = 0;

        //  A thin bar along the field's bottom, under its text, filled from
        //  the left to bar (0 to 1), blending from barFromArgb at the left
        //  edge to barToArgb at the bar's end. The text stays as usual. A
        //  negative bar draws none.
        float         bar           = -1.0f;
        uint32_t      barFromArgb   = 0;
        uint32_t      barToArgb     = 0;

        //  Called with the field's rectangle, in the bounds' pixels, when the
        //  field is pressed; a field without one ignores the mouse.
        std::function<void (const RECT &)>  onClick;

        //  Painted over the field's cell after its text, as for an effect
        //  that marks work under way.
        std::function<void (IDxuiPainter &, const RECT &)>  overlay;

        //  A fixed field that is narrowed, to no less than its text, when the
        //  stretch field's text would otherwise be cut short. An empty one
        //  can go to no width. Not for a bar with flowing fields.
        bool          canNarrow     = false;
    };

    DxuiStatusBar() = default;
    ~DxuiStatusBar() override = default;

    void  SetFields  (std::vector<Field> fields);
    void  SetText    (size_t index, std::wstring text);
    void  SetMeter   (size_t index, float fraction, uint32_t argb);
    void  SetFill    (size_t index, float fraction, uint32_t fromArgb, uint32_t toArgb);
    void  SetBar     (size_t index, float fraction, uint32_t fromArgb, uint32_t toArgb);
    void  SetOverlay (size_t index, std::function<void (IDxuiPainter &, const RECT &)> overlay);
    void  SetWidth   (size_t index, int widthDip);

    //  The width in DIPs a fixed field needs to show the widest of texts
    //  whole at the bar's font, padding included, or 0 when the renderer
    //  cannot measure.
    static int  MeasureFieldWidthDip (IDxuiTextRenderer & text, const std::vector<std::wstring> & texts);

    //  The field under a point in the bounds' pixels, or -1.
    int   FindFieldAt (POINT point) const;

    //  The line along the top and the lines between fields; on by default.
    void  SetDividers (bool dividers) { m_dividers = dividers; }

    //  How far the flowing fields start from the band's left edge.
    void  SetLeadDip  (float dip)     { m_leadDip  = dip; }

    size_t               GetFieldCount () const             { return m_fields.size(); }
    const Field &        GetField      (size_t index) const { return m_fields[index]; }

    //  The band's height in DIPs.
    static int  GetBandDp();

    //  One field's rectangle after the last layout, in the bounds' pixels.
    RECT  GetFieldRect (size_t index) const;

    //  Whether a field's text was cut short to fit at the last paint.
    bool  IsElided     (size_t index) const { return index < m_elided.size() && m_elided[index]; }

    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }
    std::wstring        GetAccessibleName () const override;

    static constexpr int       kFieldPadDip    = 8;
    static constexpr float     kFlowGapDip     = 10.0f;   // text to divider, divider to the next field
    static constexpr float     kFlowRuleDip    = 12.0f;   // the divider's height
    static constexpr float     kFontDip        = 12.0f;
    static constexpr int       kMeterHeightDip = 8;
    static constexpr int       kShadowReachDip = 3;
    static constexpr float     kBarHeightDip   = 3.0f;
    static constexpr float     kBarInsetDip    = 2.0f;
    static constexpr uint32_t  kFillTextArgb   = 0xFFFFFFFFu;

private:
    void   PaintMeter         (IDxuiPainter & painter, const Field & field, const RECT & fieldRect, const IDxuiTheme & theme) const;
    void   PaintBar           (IDxuiPainter & painter, const Field & field, const RECT & fieldRect) const;

    //  Where flowing text has to end: the left edge of the first reserved
    //  field that has any width, or the band's right edge.
    float  GetFlowLimitPx     (float padPx) const;

    void   FitStretchField    (IDxuiTextRenderer & text);
    int    FindStretchField   () const;

    //  The room the non-empty flowing fields after `index` take, each one's
    //  text and divider.
    float  MeasureFlowAfterPx (IDxuiTextRenderer & text, size_t index, float fontPx, float stepPx) const;

    std::vector<Field>  m_fields;
    std::vector<RECT>   m_fieldRects;
    std::vector<bool>   m_elided;
    DxuiDpiScaler       m_scaler;
    bool                m_dividers = true;
    float               m_leadDip  = (float) kFieldPadDip;
};
