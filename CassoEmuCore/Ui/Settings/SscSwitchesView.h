#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/SscSwitches.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SscSwitchArt
//
//  The drawing of the card's two DIP switch banks, in pixels, so its
//  geometry can be checked without a renderer. Each bank has a caption above its body;
//  the body has ON printed along its top edge and each switch's number below
//  its slot. A switch's slider sits in the top half of its slot when ON and
//  the bottom half when OFF.
//
////////////////////////////////////////////////////////////////////////////////

struct SscSwitchArtRect
{
    float  x = 0.0f;
    float  y = 0.0f;
    float  w = 0.0f;
    float  h = 0.0f;

    bool  Contains (float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct SscSwitchArtSwitch
{
    SscBank           bank   = SscBank::Sw1;
    int               number = 1;
    SscSwitchArtRect  slot;
    SscSwitchArtRect  slider;
    SscSwitchArtRect  label;
};

struct SscSwitchArtBank
{
    SscBank           bank = SscBank::Sw1;
    SscSwitchArtRect  caption;
    SscSwitchArtRect  body;
    SscSwitchArtRect  onMark;
};

struct SscSwitchArt
{
    std::array<SscSwitchArtBank, 2>  banks;
    std::vector<SscSwitchArtSwitch>  switches;
    float                            cornerRadius  = 0.0f;
    float                            markFontPx    = 0.0f;
    float                            captionFontPx = 0.0f;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SscSwitchesView
//
//  The Super Serial Card's DIP switches as they look on the card: two blue
//  banks of seven, SW1 and SW2, with white sliders. Clicking a switch flips
//  it; the page stages the change, so the settings above follow it.
//
////////////////////////////////////////////////////////////////////////////////

class SscSwitchesView : public IDxuiControl
{
public:
    using ToggleFn = std::function<void (SscBank bank, int number)>;

    // Size in DIPs, for the page's layout.
    static constexpr int  kWidthDip  = 300;
    static constexpr int  kHeightDip = 80;

    void                SetSwitches   (const SscSwitches & switches) { m_switches = switches; }
    void                SetOnToggle   (ToggleFn fn)                   { m_onToggle = std::move (fn); }

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    std::wstring        GetAccessibleName () const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }

    // The art for a view whose top-left is (left, top), `pxPerDip` pixels to
    // the DIP. In a view wider than kWidthDip (`widthPx`), SW2 is at its
    // right edge.
    static SscSwitchArt  BuildArt (float left, float top, float pxPerDip, float widthPx = 0.0f);

    // The switch at (x, y), or false when there is none.
    static bool          HitTest  (const SscSwitchArt & art, float x, float y, SscBank & bank, int & number);

    // The art as laid out, a switch's position, and a flip as a click makes.
    SscSwitchArt  GetArt () const { return BuildArt(); }
    bool          IsOn   (SscBank bank, int number) const { return m_switches.IsOn (bank, number); }
    void          Toggle (SscBank bank, int number) { if (m_onToggle) { m_onToggle (bank, number); } }

private:
    SscSwitchArt  BuildArt () const;

    DxuiDpiScaler  m_scaler;
    SscSwitches    m_switches = SscSwitches::MakeDefault();
    ToggleFn       m_onToggle;
    int            m_hover    = -1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SscSwitchStop
//
//  One switch of an SscSwitchesView as a tab stop: Space flips it, as on a
//  checkbox. The view draws the switch; this draws the focus ring around it.
//
////////////////////////////////////////////////////////////////////////////////

class SscSwitchStop : public IDxuiControl
{
public:
    SscSwitchStop() { SetFocusable (true); }

    void  SetSwitch (SscSwitchesView * view, SscBank bank, int number) { m_view = view; m_bank = bank; m_number = number; }

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override { SetBounds (boundsPx); m_scaler = scaler; }
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnKey             (const DxuiKeyEvent & ev) override;
    void                OnFocusChanged    (bool focused) override { m_focused = focused; }
    std::wstring        GetAccessibleName () const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Checkbox; }

    bool  IsFocused () const { return m_focused; }

private:
    SscSwitchesView  * m_view    = nullptr;
    SscBank            m_bank    = SscBank::Sw1;
    int                m_number  = 1;
    bool               m_focused = false;
    DxuiDpiScaler      m_scaler;
};
