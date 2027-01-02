#include "Pch.h"

#include "ShortcutCaptureField.h"

#include "Shell/Input/ShortcutText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetShownText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShortcutCaptureField::GetShownText() const
{
    std::wstring  modifiers = ShortcutText::FormatModifiers (m_modifiers);



    if (!modifiers.empty())
    {
        return modifiers;
    }

    return m_text.empty() ? m_placeholder : m_text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutCaptureField::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutCaptureField::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT       hr       = S_OK;
    float         x        = (float) m_boundsDip.left;
    float         y        = (float) m_boundsDip.top;
    float         w        = (float) (m_boundsDip.right - m_boundsDip.left);
    float         h        = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float         pad      = m_scaler.ToPxf (kPadDip);
    float         radius   = m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip);
    std::wstring  shown    = GetShownText();
    bool          isHint   = m_text.empty() && shown == m_placeholder;
    uint32_t      textArgb = isHint ? theme.ForegroundMuted() : theme.Foreground();
    uint32_t      edgeArgb = (theme.Foreground() & 0x00FFFFFFu) | 0x30000000u;



    if (w <= pad * 2.0f || h <= 0.0f)
    {
        return;
    }

    if (!m_enabled)
    {
        textArgb = theme.ForegroundDisabled();
    }
    else if (m_isFocused)
    {
        edgeArgb = theme.FocusRing();
    }

    painter.FillRoundedRect    (x, y, w, h, radius, m_enabled ? theme.BackgroundElevated() : theme.Background());
    painter.OutlineRoundedRect (x, y, w, h, radius, 1.0f, edgeArgb);

    hr = text.DrawString (shown.c_str(), x + pad, y, w - pad * 2.0f, h, textArgb, m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouse
//
//  A press inside is handled, so the window moves the focus here.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutCaptureField::OnMouse (const DxuiMouseEvent & ev)
{
    return m_enabled && ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && PtInRect (&m_boundsDip, ev.positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadModifiers
//
////////////////////////////////////////////////////////////////////////////////

DxuiKeyStroke ShortcutCaptureField::ReadModifiers()
{
    return { 0, DxuiInputState::IsKeyDown (VK_CONTROL), DxuiInputState::IsKeyDown (VK_MENU), DxuiInputState::IsKeyDown (VK_SHIFT) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutCaptureField::OnKey (const DxuiKeyEvent & ev)
{
    bool           isPassed     = !ev.ctrl && !ev.alt && (ev.vk == VK_TAB || ev.vk == VK_RETURN || ev.vk == VK_ESCAPE);
    bool           isModifier   = ShortcutText::IsModifierKey (ev.vk);
    bool           isShiftOrAlt = ev.vk == VK_SHIFT || ev.vk == VK_MENU;
    bool           isWindowsKey = DxuiInputState::IsKeyDown (VK_LWIN) || DxuiInputState::IsKeyDown (VK_RWIN);
    DxuiKeyStroke  stroke       = { ev.vk, ev.ctrl, ev.alt, ev.shift };



    if (!m_isFocused || !m_enabled || ev.kind != DxuiKeyEventKind::Down || isPassed)
    {
        return false;
    }

    if (m_isOneKey)
    {
        stroke = { ev.vk };
    }

    if (m_onStroke && (m_isOneKey ? !isShiftOrAlt : !isModifier))
    {
        m_onStroke (stroke, isWindowsKey);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnChar
//
//  The character of a key that OnKey read is discarded.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutCaptureField::OnChar (wchar_t ch)
{
    UNREFERENCED_PARAMETER (ch);

    return m_isFocused;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutCaptureField::OnFocusChanged (bool focused)
{
    m_isFocused = focused;
    m_modifiers = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
//  Reads the modifiers here because no message is sent to a control for a key
//  that goes up.
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutCaptureField::Tick (int64_t nowMs)
{
    DxuiKeyStroke  modifiers;



    UNREFERENCED_PARAMETER (nowMs);

    if (m_isFocused && m_enabled && !m_isOneKey)
    {
        modifiers = ReadModifiers();
    }

    if (modifiers != m_modifiers)
    {
        m_modifiers = modifiers;
        DxuiFrameRequest::NoteNow();
    }
}
