#include "Pch.h"
#include "Theme/DxuiTheme.h"

#include "DxuiButton.h"
#include "Core/DxuiFocusRing.h"
#include "Theme/DxuiColor.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Core/DxuiEvents.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::SetLabel
//
//  Stores the label with a single ampersand stripped (Win32 accelerator
//  convention). Captures the character after the first single `&` as
//  the lowercase accelerator key. `&&` is preserved as a literal `&`.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiButton::SetLabel (const std::wstring & label)
{
    std::wstring  out;
    wchar_t       accel = 0;
    size_t        i     = 0;



    out.reserve (label.size());

    while (i < label.size())
    {
        if (label[i] == L'&' && i + 1 < label.size())
        {
            if (label[i + 1] == L'&')
            {
                out.push_back (L'&');
                i += 2;
                continue;
            }

            if (accel == 0)
            {
                accel = (wchar_t) towlower (label[i + 1]);
            }

            out.push_back (label[i + 1]);
            i += 2;
            continue;
        }

        out.push_back (label[i]);
        ++i;
    }

    m_label       = std::move (out);
    m_accelerator = accel;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::HitTest
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiButton::HitTest (int x, int y) const
{
    bool  isHit = false;



    isHit = m_visible && m_enabled &&
            x >= m_boundsDip.left && x < m_boundsDip.right &&
            y >= m_boundsDip.top  && y < m_boundsDip.bottom;

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::SetMouse
//
////////////////////////////////////////////////////////////////////////////////

void DxuiButton::SetMouse (int x, int y, bool down)
{
    if (!m_visible || !m_enabled)
    {
        m_hover   = false;
        m_pressed = false;
        return;
    }

    m_hover   = HitTest (x, y);
    m_pressed = m_hover && down;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::Click
//
////////////////////////////////////////////////////////////////////////////////

void DxuiButton::Click()
{
    if (!m_visible || !m_enabled)
    {
        return;
    }

    if (m_click)
    {
        m_click();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::OnKey
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiButton::OnKey (WPARAM vk)
{
    bool  isActivateKey = false;



    isActivateKey = m_visible && m_enabled && m_focused &&
                    (vk == VK_RETURN || vk == VK_SPACE);

    if (isActivateKey)
    {
        Click();
    }

    return isActivateKey;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::Paint
//
//  Draws the button in one of three variants: standard, primary, or link.
//
//  Link exits early and is the whole job when it applies -- accent-colored
//  left-aligned text with no fill and no border, i.e. a hyperlink. It shares
//  this class rather than being its own widget because it is a button in every
//  respect except its chrome.
//
//  Hover and pressed states are derived by LIGHTENING or darkening the base
//  color rather than by reading three separate theme swatches. That is what
//  keeps a custom or user-authored theme from having to define an interaction
//  palette to look right; it only has to define the base.
//
//  The primary variant forces white text and checks it against a minimum
//  contrast RATIO rather than assuming the accent is dark, so a light accent
//  color does not produce an unreadable button.
//
//  Disabled state masks ALPHA rather than substituting a color, so it follows
//  whatever the theme's button colors are.
//
//  The focus ring insets NEGATIVELY -- it is drawn just outside the bounds, so
//  it never eats into the button's own edge or its label. The link variant is
//  the exception: its ring is a rounded rect measured to the drawn text, since
//  a link's bounds are the row it was given rather than the shape the user
//  sees.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiButton::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr float     s_kFocusRingPx      = 1.5f;
    constexpr float     s_kFocusInsetPx     = -2.0f;
    constexpr float     s_kEmphasisPx       = 1.5f;
    constexpr uint32_t  s_kDisabledMask     = 0x80FFFFFF;
    constexpr uint32_t  s_kPrimaryTextArgb  = 0xFFFFFFFFu;
    constexpr float     s_kPrimaryTextRatio = 4.5f;
    constexpr float     s_kPrimaryHover     = 0.12f;
    constexpr float     s_kPrimaryPressed   = 0.82f;
    constexpr float     s_kLinkHover        = 0.25f;



    HRESULT  hr           = S_OK;
    uint32_t idle         = theme.ButtonIdle();
    uint32_t hover        = theme.ButtonHover();
    uint32_t pressed      = theme.ButtonPressed();
    uint32_t textColor    = theme.ButtonText();
    uint32_t borderColor  = theme.ButtonBorder();
    uint32_t color        = 0;
    float    fontDip      = m_scaler.ToPxf (13.0f);
    float    autoBorderPx = m_scaler.ToPxf (1.0f);
    bool     isLink       = (m_variant == Variant::Link);



    BAIL_OUT_IF (!m_visible, S_OK);

    //
    //  Link variant: accent-colored text, no fill / border, left-aligned
    //  (a clickable hyperlink). The consumer wires SetOnClick to open the URL.
    //  It paints nothing else, so this is the whole job when it applies.
    //
    if (isLink)
    {
        uint32_t  linkColor = (m_linkColor != 0) ? m_linkColor : theme.Accent();

        if (m_hover || m_pressed)
        {
            linkColor = DxuiColor::Lighten (linkColor, s_kLinkHover);
        }

        if (!m_enabled)
        {
            linkColor = (linkColor & s_kDisabledMask);
        }

        std::wstring   drawn = DxuiTextElide::ToWidth (text, m_label, fontDip, DxuiTheme::GetUiFace(),
                                                       (float) (m_boundsDip.right - m_boundsDip.left),
                                                       m_elide);
        float          textL = (float) m_boundsDip.left;

        //  Centered: the text, its underline and its ring start where the
        //  centered run does.
        if (m_isLinkCentered)
        {
            float  runW = 0.0f;
            float  runH = 0.0f;

            text.MeasureString (drawn.c_str(), fontDip, DxuiTheme::GetUiFace(), runW, runH);
            textL += (std::max) (0.0f, ((float) (m_boundsDip.right - m_boundsDip.left) - runW) / 2.0f);
        }

        hr = text.DrawString (drawn.c_str(),
                              textL,
                              (float) m_boundsDip.top,
                              (float) m_boundsDip.right - textL,
                              (float) (m_boundsDip.bottom - m_boundsDip.top),
                              linkColor,
                              fontDip,
                              DxuiTheme::GetUiFace(),
                              DxuiTextHAlign::Left,
                              DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        //  The underline runs under the text, a pixel below its baseline's
        //  box, while the pointer is on the link.
        if (m_isUnderlinedOnHover && (m_hover || m_pressed) && m_enabled)
        {
            float  runW = 0.0f;
            float  runH = 0.0f;

            text.MeasureString (drawn.c_str(), fontDip, DxuiTheme::GetUiFace(), runW, runH);
            painter.FillRect (textL, ((float) (m_boundsDip.top + m_boundsDip.bottom) + runH) / 2.0f, runW, m_scaler.ToPxf (1.0f), linkColor);
        }

        //
        //  The ring hugs the TEXT, not the box. A link's box is whatever the
        //  layout gave it -- for a path row, the whole content width -- so a
        //  ring drawn on the bounds is a large square frame around a short
        //  run of words, which reads as a text field rather than as focus,
        //  and collides with whatever sits on the next row.
        //
        if (m_focused && IsFocusCueVisible())
        {
            DxuiFocusRing::AroundRun (painter, text, drawn, fontDip, DxuiTheme::GetUiFace(),
                                      textL,
                                      textL,
                                      (float) m_boundsDip.top,
                                      (float) (m_boundsDip.bottom - m_boundsDip.top),
                                      0.0f,
                                      m_scaler,
                                      theme.FocusRing());
        }
    }

    BAIL_OUT_IF (isLink, S_OK);

    if (m_variant == Variant::Primary || m_variant == Variant::Danger)
    {
        // White label on this fill, so the fill must clear the WCAG
        // 1.4.3 text-contrast threshold (4.5:1) against white.
        idle      = DxuiColor::ComputeAccentForWhiteContrast (m_variant == Variant::Danger ? theme.ErrorForeground() : theme.Accent(), s_kPrimaryTextRatio);
        idle      = DxuiColor::Lighten (idle, m_fillLighten);
        hover    = DxuiColor::Lighten (idle, s_kPrimaryHover);
        pressed   = DxuiColor::Darken  (idle, s_kPrimaryPressed);
        textColor = s_kPrimaryTextArgb;
    }

    color = m_pressed ? pressed : (m_hover ? hover : idle);

    if (!m_enabled)
    {
        color     = (color     & 0x00FFFFFF) | (((color     >> 24) / 2) << 24);
        textColor = (textColor & s_kDisabledMask);
    }

    //  A toolbar button draws nothing behind its label until the pointer is
    //  on it or it is checked, as a toolbar's entries do.
    if (m_variant == Variant::Toolbar)
    {
        bool  active = m_enabled && (m_hover || m_pressed || m_emphasis);

        color       = !active ? 0u : ((m_pressed || m_emphasis) ? pressed : hover);
        borderColor = active ? borderColor : 0u;
    }

    painter.FillRoundedRect ((float) m_boundsDip.left,
                             (float) m_boundsDip.top,
                             (float) (m_boundsDip.right  - m_boundsDip.left),
                             (float) (m_boundsDip.bottom - m_boundsDip.top),
                             m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                             color);

    if (m_emphasis && m_variant != Variant::Toolbar)
    {
        painter.OutlineRoundedRect ((float) m_boundsDip.left,
                                    (float) m_boundsDip.top,
                                    (float) (m_boundsDip.right  - m_boundsDip.left),
                                    (float) (m_boundsDip.bottom - m_boundsDip.top),
                                    m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                    m_scaler.ToPxf (s_kEmphasisPx),
                                    theme.Accent());
    }
    else if (borderColor != 0)
    {
        // Themed buttons always paint a 1dip border so the
        // shape is legible against the panel background even when the
        // button fill is similar to the surface.
        painter.OutlineRoundedRect ((float) m_boundsDip.left,
                                    (float) m_boundsDip.top,
                                    (float) (m_boundsDip.right  - m_boundsDip.left),
                                    (float) (m_boundsDip.bottom - m_boundsDip.top),
                                    m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                    autoBorderPx,
                                    borderColor);
    }

    {
        const wchar_t * face  = (m_face != nullptr) ? m_face : DxuiTheme::GetUiFace();
        float           size  = (m_fontSizeDip > 0.0f) ? m_scaler.ToPxf (m_fontSizeDip) : fontDip;
        std::wstring    drawn = DxuiTextElide::ToWidth (text, m_label, size, face,
                                                        (float) (m_boundsDip.right - m_boundsDip.left),
                                                        m_elide);

        hr = text.DrawString (drawn.c_str(),
                          (float) m_boundsDip.left,
                          (float) m_boundsDip.top,
                          (float) (m_boundsDip.right  - m_boundsDip.left),
                          (float) (m_boundsDip.bottom - m_boundsDip.top),
                          textColor,
                          size,
                          face,
                          DxuiTextHAlign::Center,
                          DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (m_focused && IsFocusCueVisible())
    {
        float  focusInset = m_scaler.ToPxf (s_kFocusInsetPx);
        float  focusThick = m_scaler.ToPxf (s_kFocusRingPx);

        painter.OutlineRoundedRect ((float) m_boundsDip.left + focusInset,
                                    (float) m_boundsDip.top  + focusInset,
                                    (float) (m_boundsDip.right  - m_boundsDip.left) - focusInset * 2.0f,
                                    (float) (m_boundsDip.bottom - m_boundsDip.top)  - focusInset * 2.0f,
                                    m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                    focusThick,
                                    theme.FocusRing());
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::Layout  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

void DxuiButton::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::OnMouse
//
//  The IDxuiControl entry point: unpacks the event and forwards to the
//  per-gesture handlers, which take plain coordinates and are testable without
//  framework events.
//
//  A move only updates hover and is reported unhandled, so the pointer
//  crossing the button does not consume moves other widgets want.
//
//  Only the left button acts; a right-click belongs to the host.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiButton::OnMouse (const DxuiMouseEvent & ev)
{
    bool  prevHover   = m_hover;
    bool  prevPressed = m_pressed;
    bool  handled     = false;
    bool  fire        = false;



    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        SetMouse (ev.positionDip.x, ev.positionDip.y, m_pressed);
        handled = m_hover != prevHover || m_pressed != prevPressed;
        break;
    case DxuiMouseEventKind::Down:
        if (ev.button == DxuiMouseButton::Left)
        {
            SetMouse (ev.positionDip.x, ev.positionDip.y, true);
            handled = m_pressed;
        }

        break;
    case DxuiMouseEventKind::Up:
        if (ev.button == DxuiMouseButton::Left)
        {
            fire = m_pressed && HitTest (ev.positionDip.x, ev.positionDip.y);
            SetMouse (ev.positionDip.x, ev.positionDip.y, false);
            if (fire)
            {
                Click();
            }

            handled = fire;
        }

        break;
    default:
        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::GetCursorForPoint  (IDxuiControl override)
//
//  A link-styled button reads as a hyperlink, so advertise the hand cursor
//  while the pointer is over it. Other variants keep the default arrow.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiButton::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = nullptr;



    if (m_variant == Variant::Link && HitTest (clientPx.x, clientPx.y))
    {
        cursor = IDC_HAND;
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiButton::OnKey  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiButton::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = false;



    if (ev.kind == DxuiKeyEventKind::Down)
    {
        handled = OnKey (ev.vk);
    }

    return handled;
}
