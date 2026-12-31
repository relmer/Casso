#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutCaptureField
//
//  A field that reads a key combination rather than text. While it has the
//  keyboard, each key pressed is passed to the callback with the Ctrl, Alt, and
//  Shift keys that are down, and the field's text is those modifiers.
//
//  Tab, Enter, and Esc without Ctrl or Alt are not read, so they move the focus
//  and press OK and Cancel, as in any other field.
//
////////////////////////////////////////////////////////////////////////////////

class ShortcutCaptureField : public IDxuiControl
{
public:
    using StrokeFn = std::function<void (const DxuiKeyStroke & stroke, bool isWindowsKeyDown)>;

    ShortcutCaptureField () { m_focusable = true; }
    ~ShortcutCaptureField() override = default;

    void                  SetOnStroke    (StrokeFn onStroke)        { m_onStroke    = std::move (onStroke); }
    void                  SetPlaceholder (std::wstring placeholder) { m_placeholder = std::move (placeholder); }

    //  The text while no modifier is down, or empty for the placeholder.
    void                  SetText        (std::wstring text)        { m_text        = std::move (text); }
    const std::wstring  & GetText        () const                   { return m_text; }

    //  Reads one key: the stroke has no modifiers, and Ctrl or a Windows key
    //  pressed alone is a stroke too. Shift and Alt alone are not, since
    //  Shift+Tab and Alt+Tab begin with them.
    void                  SetOneKey      (bool isOneKey)            { m_isOneKey    = isOneKey; }

    bool                  IsFocused      () const                   { return m_isFocused; }

    //  The text the field is drawn with now.
    std::wstring          GetShownText   () const;

    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent & ev) override;
    bool                OnChar            (wchar_t ch) override;
    void                OnFocusChanged    (bool focused) override;
    void                Tick              (int64_t nowMs) override;
    std::wstring        GetAccessibleName () const override { return m_text.empty() ? m_placeholder : m_text; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::TextInput; }

private:
    static constexpr float  kFontDip = 13.0f;
    static constexpr float  kPadDip  = 8.0f;

    static DxuiKeyStroke  ReadModifiers ();

    StrokeFn       m_onStroke;
    std::wstring   m_placeholder;
    std::wstring   m_text;
    DxuiKeyStroke  m_modifiers;             // the modifiers that are down, with no key
    DxuiDpiScaler  m_scaler;
    bool           m_isOneKey  = false;
    bool           m_isFocused = false;
};
