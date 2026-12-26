#pragma once

#include "Pch.h"


class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSwitchBar
//
//  The Apple //c case-top control strip, reproduced as a chrome band that sits
//  between the emulator viewport and the joystick/paddle/mouse drive bar. It
//  models the four things silk-screened across the top-left / top-right of a
//  real //c case:
//
//      [ reset ]   | 80/40   | keyboard          disk use | power |
//        button      switch    switch               LED      LED
//
//  The bar body is painted in the //c's platinum case color. The
//  reset button is momentary and only "live" while Ctrl is held (hardware
//  Control-Reset); the 80/40 and keyboard buttons are LATCHING — each stays
//  pressed in until clicked again, drawn sunk into the case (a shadowed, lowered
//  key) when in and proud (a raised, highlit key) when out. The disk-use LED
//  lights on drive activity, the power LED is lit whenever the machine is on.
//
//  On the Apple /// Plus the band has one switch, the text interlace switch,
//  drawn and latched like the //c's two switches. SetHasInterlaceSwitch selects
//  that layout.
//
//  Like the drive widgets, this control is manually hit-tested and actioned
//  by EmulatorShell rather than through the Dxui auto-input path; it exposes
//  GetPartAt/HitTest for that routing. It reads CassoTheme only for text color
//  fallbacks; the case palette is fixed so the strip always reads as the //c
//  case regardless of the active UI theme.
//
////////////////////////////////////////////////////////////////////////////////

class Apple2cSwitchBar : public IDxuiControl
{
public:
    enum class Part
    {
        None,
        Reset,
        EightyForty,
        Keyboard,
        Interlace,
    };

    void  SetTextRenderer (IDxuiTextRenderer * pText) { m_textRenderer = pText; }

    void  Hide            ()
    {
        SetBounds (RECT {});

        m_resetRect     = {};
        m_eightyRect    = {};
        m_kbdRect       = {};
        m_interlaceRect = {};
    }

    // Whether the band has the Apple /// Plus's text interlace switch in place
    // of the //c's parts. Takes effect at the next Layout.
    void  SetHasInterlaceSwitch (bool has) { m_hasInterlaceSwitch = has; }

    // Latching-switch + indicator state, fed by the shell. "In" == pressed
    // in (active): 80/40 in selects 80-column startup ($C060), keyboard in
    // selects the Dvorak layout.
    // The reset tip says which machine it resets, so the bar is told the
    // display name the command bar already carries.
    void  SetMachineDisplayName (const std::wstring & displayName);

    void  SetEightyFortyIn (bool in) { m_eightyFortyIn = in; }
    void  SetKeyboardIn    (bool in) { m_keyboardIn    = in; }
    void  SetInterlaceIn   (bool in) { m_interlaceIn   = in; }
    void  SetDiskActive    (bool on) { m_diskActive    = on; }
    void  SetPowerOn       (bool on) { m_powerOn       = on; }

    bool  IsEightyFortyIn  () const { return m_eightyFortyIn; }
    bool  IsKeyboardIn     () const { return m_keyboardIn; }
    bool  IsInterlaceIn    () const { return m_interlaceIn; }

    // Interaction state: the owner drives it (see the class comment).
    //  Each setter answers whether the strip now looks different, because the
    //  shell presents no frame on its own while the screen is static: a key
    //  that sank with no frame to show it is a switch that looks dead.
    bool  SetHovered    (bool hovered)
    {
        bool  changed = (m_hovered != hovered) || (!hovered && m_hoverPart != Part::None);

        m_hovered = hovered;
        if (!hovered) { m_hoverPart = Part::None; }
        return changed;
    }

    bool  SetHoverPoint (int x, int y)
    {
        Part  part    = GetPartAt (x, y);
        bool  changed = (m_hoverPart != part);

        m_hoverPart = part;
        return changed;
    }

    bool  SetPressedPart (Part part)
    {
        bool  changed = (m_pressedPart != part);

        m_pressedPart = part;
        return changed;
    }

    Part  GetPartAt (int x, int y) const;
    bool  HitTest   (int x, int y) const  { return GetPartAt (x, y) != Part::None; }

    const wchar_t * GetTooltipTextAt (int x, int y) const;

    // IDxuiControl. boundsDip is the FULL band rect (left..right x top..bottom)
    // rather than a center anchor: the strip fills the whole band and anchors
    // its two groups to the left and right edges.
    void  Layout    (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    //  The strip's bounds are under the pointer, and a part's tip is the
    //  strip's, anchored on the strip.
    bool  IsHitAt   (POINT pointPx) const override { RECT bounds = GetBounds(); return IsVisible() && PtInRect (&bounds, pointPx) != FALSE; }
    bool  TryGetTip (POINT pointPx, DxuiTip & tip) const override;

private:
    // Metrics (dp at 96 DPI; scaled per-DPI in Layout).
    static constexpr int  kEdgePadDp   = 16;   // left / right band inset
    static constexpr int  kResetWDp    = 52;   // reset button
    static constexpr int  kResetHDp    = 24;
    static constexpr int  kGroupGapDp  = 18;   // reset -> first switch
    static constexpr int  kKeyWDp      = 8;    // latching-switch key (thin; LEDs share this size)
    static constexpr int  kKeyHDp      = 25;
    static constexpr int  kLabelGapDp  = 7;    // key/LED -> its label
    static constexpr int  kSwitchGapDp = 20;   // switch cluster -> switch cluster
    static constexpr int  kLedWDp      = 8;    // indicator LED -- same size as the latching switches
    static constexpr int    kLedHDp         = 25;
    static constexpr int    kIndGapDp       = 18;   // disk-use cluster -> power cluster
    static constexpr float  kFontDip        = 12.5f;
    static constexpr float  kFallbackCharPx = 6.6f;

    // The real //c case switches are slanted parallelograms (top edge kicked
    // right, matching the italic silk-screen labels). kSlantTan is tan of that
    // lean; the raised/sunk click cue is carried by directional shading, not a
    // positional gap (see PaintSlantCap).
    static constexpr float kSlantTan   = 0.176f;   // ~10 degrees

    // Cap / LED paint tuning (fractions of the cap or lamp box unless noted).
    static constexpr float  kRimDip            = 1.0f;   // molded cap rim / LED border, in dips
    static constexpr float  kBevelHeightFrac   = 0.13f;  // shadow-bevel thickness, fraction of cap height
    static constexpr float  kBevelWidthFrac    = 0.32f;  // ...capped to this fraction of the narrow cap width
    static constexpr float  kLedGlowAlpha      = 60.0f;  // peak glow alpha (0..255) at the innermost ring; matches the monitor power lamp's attenuated bloom
    static constexpr float  kLedGlowExpandFrac = 0.32f;  // outermost glow-ring expansion, fraction of lamp height
    static constexpr float  kLedSpecularFrac   = 0.4f;   // specular size, fraction of the lamp box
    static constexpr float  kLedSpecularInset  = 1.5f;   // specular offset from the top-left, in dips
    static constexpr int    kGlowRings         = 6;      // nested glow rectangles

    // Case palette — fixed (theme-independent) so the strip always reads as the
    // //c case. kCase is the //c's platinum case body color.
    static constexpr uint32_t  kCase      = 0xFFD8D3C6;   // //c platinum case body
    static constexpr uint32_t  kCaseHi    = 0xFFE7E2D5;   // top bevel highlight
    static constexpr uint32_t  kCaseLo    = 0xFFBAB5A6;   // bottom bevel shadow
    static constexpr uint32_t  kCaseEdge  = 0xFF8F8A7A;   // molded edge stroke
    static constexpr uint32_t  kLabel     = 0xFF6E6A5C;   // silk-screen gray-brown

    static constexpr uint32_t  kCap       = 0xFFE8E3D6;   // reset cap face (flat cream)
    static constexpr uint32_t  kCapHi     = 0xFFF4F0E5;   // faint top sheen on the cap
    static constexpr uint32_t  kCapEdge   = 0xFF98917F;
    static constexpr uint32_t  kCapText   = 0xFF5A5647;   // reset silk-screen ink (dark)

    // The cap fills its slot; a thin rim just seats it in the case. Depth is
    // carried by directional shading in PaintSlantCap, not a dark recess fill.
    static constexpr uint32_t  kSocketRim = 0xFF9A9484;   // thin rim around the cap
    // Raised caps (reset + OUT switches) share the cream kCap/kCapHi face; a
    // latched-in switch keeps that cream but a step darker, reading as recessed.
    static constexpr uint32_t  kKeyFaceIn   = 0xFFD4D1C7;   // cap face top, in (soft recess)
    static constexpr uint32_t  kKeyLoIn     = 0xFFC9C5BA;   // cap face bottom, in
    static constexpr uint32_t  kShadeProud  = 0x4E000000;   // bottom/right bevel on a raised cap
    static constexpr uint32_t  kShadePushed = 0x84000000;   // deeper top/left bevel on a sunk switch
    static constexpr uint32_t  kShadowNil   = 0x00000000;   // transparent far edge

    static constexpr uint32_t  kLedOff       = 0xFF25281F;   // dark LED (idle)
    static constexpr uint32_t  kLedGreen     = 0xFF3CE070;   // lit green (power / disk use)
    static constexpr uint32_t  kLedGreenGlow = 0xFF2FBF5F;
    static constexpr uint32_t  kLedRim       = 0xFF15140F;
    static constexpr uint32_t  kLedSpecular  = 0x66FFFFFF;   // white specular catch on a lit lamp

    static constexpr uint32_t  kHoverWash = 0x18FFFFFF;

    static constexpr const wchar_t * kFontFamily = DxuiTheme::kSystemFace;
    static constexpr const wchar_t * kLabelEighty   = L"80/40";
    static constexpr const wchar_t * kLabelKeyboard = L"keyboard";
    static constexpr const wchar_t * kLabelDiskUse  = L"disk use";
    static constexpr const wchar_t * kLabelPower    = L"power";
    static constexpr const wchar_t * kLabelReset    = L"reset";
    static constexpr const wchar_t * kLabelInterlace = L"interlace";

    // Assembled rather than a literal: the machine name is not known until
    // runtime, and the open Apple glyph arrives as a named constant, which
    // cannot join a string literal at compile time. Rebuilt whenever the name
    // changes and held so the tooltip can be handed a pointer.
    void  RebuildResetTip() const;

    // Answers before SetMachineDisplayName has ever been called, which is the
    // state the bar is in for the first frames after a machine is built.
    const wchar_t * ResetTip() const
    {
        if (m_resetTip.empty())
        {
            RebuildResetTip();
        }

        return m_resetTip.c_str();
    }

    std::wstring          m_machineName;
    mutable std::wstring  m_resetTip;
    static constexpr wchar_t  kTipEighty[] =
        L"80/40 column switch. Pressed in selects 80-column startup.\n"
        L"Software reads it at $C060. Takes effect when a disk boots.";
    static constexpr wchar_t  kTipKeyboard[] =
        L"Keyboard layout switch. Pressed in selects the Dvorak layout.\n"
        L"Out is the standard QWERTY layout.";
    static constexpr wchar_t  kTipInterlace[] =
        L"Text interlace switch. Pressed in selects the interlaced, 384-line picture.\n"
        L"Out is the standard 192-line picture.";

    float  MeasureLabel    (const wchar_t * text, float fontPx) const;
    void   LayoutInterlace (const RECT & bounds);

    // Painters for the composable pieces.
    void  PaintResetButton (IDxuiPainter & p, IDxuiTextRenderer & text, const RECT & r);
    void  PaintKey         (IDxuiPainter & p, const RECT & keyRect, bool pressedIn, bool hovered);
    void  PaintLed         (IDxuiPainter & p, const RECT & r, bool lit);
    void  PaintLabel       (IDxuiTextRenderer & text, const RECT & r, const wchar_t * s, float fontPx);

    // Paints a slanted (parallelogram) cap lit from the top-left. Raised, it is
    // highlit top-left / shadowed bottom-right. Pressed with deepPress (the
    // latching switches) it darkens under a dominant top-left shadow; pressed
    // without it (the momentary reset) the lighting simply flips to shadow
    // top-left / highlight bottom-right, keeping the face light.
    void  PaintSlantCap    (IDxuiPainter & p, const RECT & r, bool pressedIn,
                            bool deepPress, bool hovered, uint32_t faceHi, uint32_t faceLo);

    // Low-level slanted-fill primitives shared by the cap/LED painters. Every
    // piece shares one shear field: a point at height y shifts right by
    // (refBottom - y) * tan. ShearFill draws one parallelogram strip; ShearGrad
    // / ShearGradH stack strips with an interpolated color for a gradient.
    static void      ShearFill  (IDxuiPainter & p, float xL, float yTop, float w, float h,
                                 float tan, float refBottom, uint32_t argb);
    static void      ShearGrad  (IDxuiPainter & p, float xL, float yTop, float w, float h,
                                 float tan, float refBottom, uint32_t top, uint32_t bot, int strips);
    static void      ShearGradH (IDxuiPainter & p, float xL, float yTop, float w, float h,
                                 float tan, float refBottom, uint32_t left, uint32_t right, int cols);

    RECT                 m_resetRect      = {};
    RECT                 m_eightyRect     = {};   // clickable: key + label
    RECT                 m_kbdRect        = {};
    RECT                 m_eightyKey      = {};   // just the key glyph
    RECT                 m_kbdKey         = {};
    RECT                 m_eightyLabel    = {};
    RECT                 m_kbdLabel       = {};
    RECT                 m_interlaceRect  = {};
    RECT                 m_interlaceKey   = {};
    RECT                 m_interlaceLabel = {};
    RECT                 m_diskLed        = {};
    RECT                 m_diskLabel      = {};
    RECT                 m_powerLed       = {};
    RECT                 m_powerLabel     = {};
    UINT                 m_dpi            = 96;
    IDxuiTextRenderer  * m_textRenderer   = nullptr;

    bool  m_eightyFortyIn      = false;
    bool  m_keyboardIn         = false;
    bool  m_interlaceIn        = false;
    bool  m_hasInterlaceSwitch = false;
    bool  m_diskActive         = false;
    bool  m_powerOn            = true;
    bool  m_hovered            = false;
    Part  m_hoverPart          = Part::None;
    Part  m_pressedPart        = Part::None;
};
