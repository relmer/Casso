#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiTextElide.h"





class DxuiButton : public IDxuiControl
{
public:
    using ClickFn = std::function<void()>;

    DxuiButton() { m_focusable = true; }
    explicit DxuiButton  (const std::wstring & label) { m_focusable = true; SetLabel (label); }
    ~DxuiButton() override = default;

    void     Layout          (const RECT & rect) { SetBounds (rect); }
    void     SetLabel        (const std::wstring & label);
    wchar_t  GetAccelerator  () const { return m_accelerator; }
    void     SetOnClick      (ClickFn click) { m_click = std::move (click); }
    bool     HasClickHandler () const { return (bool) m_click; }

    // Win32 command id (IDOK / IDCANCEL / IDYES / ...). A modal DxuiWindow
    // discovers its buttons by id: the default (Enter) button, the IDCANCEL
    // (Escape / close-box) button, and -- for any command button without a
    // custom click handler -- an auto-wired click that calls EndDialog(id).
    void  SetCommandId    (int id) { m_commandId = id; }
    int   GetCommandId    () const { return m_commandId; }

    // Visual variant. Default uses the theme's neutral button tokens;
    // Primary fills with the theme accent (darkened to a WCAG 4.5:1
    // contrast against its white label). Danger fills the same way with the
    // theme's error color, for an action that destroys data. Link renders as accent-colored
    // text with no fill/border (a clickable hyperlink); the consumer wires
    // SetOnClick to open the URL. A button cannot be given an arbitrary,
    // non-theme color -- every fill/text derives from IDxuiTheme. Toolbar
    // is flat and borderless until hovered, pressed or emphasized, as a
    // toolbar's entries are; emphasis then reads as checked.
    enum class Variant { Default, Primary, Danger, Link, Toolbar };
    void     SetVariant  (Variant variant) { m_variant = variant; }
    Variant  GetVariant  () const { return m_variant; }

    // A Link's text color in place of the theme's accent, such as the error
    // color for a link to a problem; 0 for the accent. And an underline under
    // a Link's text while the pointer is on it, for a link that must read as
    // one. Neither by default.
    void  SetLinkColor        (uint32_t argb)   { m_linkColor = argb; }
    void  SetUnderlineOnHover (bool isUnderlined) { m_isUnderlinedOnHover = isUnderlined; }

    // A Link's text centered in its box rather than at its left edge, for a
    // link under centered text.
    void  SetLinkCentered     (bool isCentered) { m_isLinkCentered = isCentered; }

    // Lightens a Primary or Danger fill toward white by a fraction from 0 to
    // 1, for a fill that pulses. 0 by default.
    void  SetFillLighten      (float amount)    { m_fillLighten = amount; }

    // How the label is trimmed when it does not fit the button's box. Off by
    // default: most buttons are sized to their label, and a caller that has
    // to show something longer than its box -- a path, a filename -- says so.
    // The fitting is measured, not counted, so it holds for any face or DPI.
    void  SetElide    (DxuiElide mode)   { m_elide = mode; }
    // Emphasizes a Default button (e.g. a dialog's default action) with a
    // themed accent outline, without promoting it to Primary.
    void  SetEmphasis  (bool on) { m_emphasis = on; }
    bool  IsEmphasized () const { return m_emphasis; }

    // A button that is switched on and off, as a toolbar's toggles are: its
    // emphasis is its checked state, and it reports the checkbox role.
    void  SetIsToggle  (bool isToggle) { m_isToggle = isToggle; }
    bool  IsToggle     () const        { return m_isToggle; }

    //  The label's face and size in DIPs, for a label that is an icon font's
    //  glyph. Null and 0 keep the body face at 13.
    void  SetGlyphFont (const wchar_t * face, float sizeDip) { m_face = face; m_fontSizeDip = sizeDip; }
    void  SetMouse     (int x, int y, bool down);
    void  SetFocused   (bool focused) { m_focused = focused; }
    bool  IsFocused    () const { return m_focused; }
    void  SetEnabled   (bool enabled) { IDxuiControl::SetEnabled (enabled); m_enabled = enabled; if (!enabled) { m_hover = false; m_pressed = false; } }
    bool  IsEnabled    () const { return m_enabled; }
    void  SetVisible   (bool visible) { IDxuiControl::SetVisible (visible); m_visible = visible; if (!visible) { m_hover = false; m_pressed = false; m_focused = false; } }
    bool  IsVisible    () const { return m_visible; }
    bool  HitTest      (int x, int y) const;
    void  Click        ();
    bool  OnKey        (WPARAM vk);
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    //
    //  IDxuiControl overrides — additive shims so DxuiButton slots
    //  into DxuiPanel trees. Forward to the existing widget API; the
    //  legacy entry points remain callable for direct consumers.
    //
    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    bool                OnKey             (const DxuiKeyEvent   & ev) override;
    void                OnFocusChanged    (bool focused) override { SetFocused (focused); }
    std::wstring        GetAccessibleName () const override { return m_label; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return m_isToggle ? DxuiAccessibleRole::Checkbox : DxuiAccessibleRole::Button; }

private:
    std::wstring     m_label;
    wchar_t          m_accelerator         = 0;
    ClickFn          m_click;
    bool             m_hover               = false;
    bool             m_pressed             = false;
    bool             m_focused             = false;
    bool             m_enabled             = true;
    bool             m_visible             = true;
    DxuiDpiScaler    m_scaler;
    Variant          m_variant             = Variant::Default;
    uint32_t         m_linkColor           = 0;
    bool             m_isUnderlinedOnHover = false;
    bool             m_isLinkCentered      = false;
    DxuiElide        m_elide               = DxuiElide::None;
    bool             m_emphasis            = false;
    float            m_fillLighten         = 0.0f;
    bool             m_isToggle            = false;
    const wchar_t  * m_face                = nullptr;
    float            m_fontSizeDip         = 0.0f;
    int              m_commandId           = 0;
};
