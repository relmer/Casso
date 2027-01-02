#include "Pch.h"
#include "Core/DxuiSystemSettings.h"
#include "Theme/DxuiTheme.h"

#include "DxuiTextInput.h"
#include "Core/DxuiClipboard.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Core/DxuiEvents.h"
#include "Widgets/DxuiPopupMenu.h"
#include "Core/DxuiUnicodeSymbols.h"


static constexpr float     s_kPadRightDip         = 6.0f;
static constexpr float     s_kCaretWidthPx        = 1.0f;
static constexpr uint32_t  s_kFallbackBg          = 0xFF1A1F26;
static constexpr uint32_t  s_kFallbackFg          = 0xFFE8EEF4;
static constexpr uint32_t  s_kFallbackSel         = 0xFF335577;
static constexpr uint32_t  s_kFallbackEdge        = 0xFF445566;
static constexpr uint32_t  s_kFallbackFocus       = 0xFFAACCFF;
static constexpr uint32_t  s_kFallbackPlaceholder = 0xFF6A7585;





////////////////////////////////////////////////////////////////////////////////
//
//  HitTest
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::HitTest (int x, int y) const
{
    return m_enabled
        && x >= m_boundsDip.left && x < m_boundsDip.right
        && y >= m_boundsDip.top  && y < m_boundsDip.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMouseHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::SetMouseHover (int x, int y)
{
    m_hover = HitTest (x, y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnLButtonDown (int x, int y)
{
    bool  isHit  = HitTest (x, y);
    int   clicks = 0;



    m_focused = isHit;

    if (isHit)
    {
        m_dragging     = true;
        m_wordDragging = false;
        clicks         = CountClick (x, y);

        // Caret placement needs glyph measurement; with the host-supplied
        // renderer the caret lands under the cursor, without one the end of
        // the text is the safe fallback.
        m_caret  = (m_renderer != nullptr) ? CaretFromX (*m_renderer, x)
                                           : m_text.size();
        m_anchor = m_caret;

        if (clicks == kDoubleClickCount && m_renderer != nullptr)
        {
            SelectWordAt (GetCharIndexFromX (*m_renderer, x));
        }
        else if (clicks == kTripleClickCount)
        {
            m_anchor   = 0;
            m_caret    = m_text.size();
            m_dragging = false;
        }

        ResetBlink();
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnLButtonUp (int x, int y)
{
    bool  wasDragging = m_dragging;



    (void) x;
    (void) y;

    m_dragging     = false;
    m_wordDragging = false;

    return wasDragging;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CountClick
//
//  Counts a press as the next click of a multi-click when it lands within the
//  double-click time and rectangle of the previous press, the rule Windows
//  applies to WM_LBUTTONDBLCLK. Dxui windows do not register CS_DBLCLKS, so
//  the widget counts for itself. The count wraps after a triple click.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTextInput::CountClick (int x, int y)
{
    constexpr int  kHalf    = 2;
    int64_t        now      = m_clock ? m_clock() : (int64_t) GetTickCount64();
    UINT           timeMs   = (m_doubleClickMs != 0) ? m_doubleClickMs : (UINT) DxuiSystemSettings::Instance().GetDoubleClickMs();
    int            rectCx   = (m_doubleClickCx != 0) ? m_doubleClickCx : DxuiSystemSettings::Instance().GetDoubleClickSizePx().cx;
    int            rectCy   = (m_doubleClickCy != 0) ? m_doubleClickCy : DxuiSystemSettings::Instance().GetDoubleClickSizePx().cy;
    bool           isRepeat = m_clickCount > 0
                           && now - m_lastClickMs <= (int64_t) timeMs
                           && std::abs (x - m_lastClickPt.x) <= rectCx / kHalf
                           && std::abs (y - m_lastClickPt.y) <= rectCy / kHalf;



    m_clickCount    = (isRepeat && m_clickCount < kTripleClickCount) ? m_clickCount + 1 : 1;
    m_lastClickMs   = now;
    m_lastClickPt.x = x;
    m_lastClickPt.y = y;

    return m_clickCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectWordAt
//
//  Selects the run containing the character and records it as the anchor
//  of a word drag.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::SelectWordAt (size_t charIndex)
{
    GetWordSpan (m_text, charIndex, m_wordAnchorStart, m_wordAnchorEnd);

    m_anchor       = m_wordAnchorStart;
    m_caret        = m_wordAnchorEnd;
    m_wordDragging = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExtendWordSelection
//
//  Word drag: the selection covers the anchor word plus every whole word out
//  to the one under the pointer. Dragging before the anchor pins the far end
//  of the anchor word; dragging after it pins the near end.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::ExtendWordSelection (size_t charIndex)
{
    size_t  start = 0;
    size_t  end   = 0;



    GetWordSpan (m_text, charIndex, start, end);

    if (start < m_wordAnchorStart)
    {
        m_anchor = m_wordAnchorEnd;
        m_caret  = start;
    }
    else
    {
        m_anchor = m_wordAnchorStart;
        m_caret  = std::max (end, m_wordAnchorEnd);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseMove
//
//  Drag selection: the caret follows the cursor while the anchor stays at
//  the press point. Needs the measurement hook; inert without it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::OnMouseMove (int x, int y)
{
    (void) y;

    if (m_dragging && m_renderer != nullptr)
    {
        if (m_wordDragging)
        {
            ExtendWordSelection (GetCharIndexFromX (*m_renderer, x));
        }
        else
        {
            m_caret = CaretFromX (*m_renderer, x);
        }

        ResetBlink();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKey
//
//  Caret movement, editing, and the clipboard chords -- everything except the
//  characters themselves, which arrive through OnChar.
//
//  Selection is modeled as a caret plus an ANCHOR, and every movement key ends
//  the same way: move the caret, then collapse the anchor onto it UNLESS Shift
//  is held. That one rule produces the whole selection behavior, so there is
//  no separate "am I selecting" state to fall out of step with the keys.
//
//  Backspace and Delete both check for a selection FIRST. With a selection
//  live, either key deletes the selection rather than a single character,
//  which is what every text field does and what makes typing over selected
//  text work.
//
//  Ctrl+X reuses copy plus delete rather than having its own path, so cut and
//  copy can never disagree about what "the selection" is.
//
//  Nothing happens unless the control is focused AND enabled: a disabled field
//  must not silently accept edits it will not display.
//
//  Any consumed key resets the blink, so the caret stays solid while the user
//  is actively typing instead of flickering mid-word.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnKey (WPARAM vk)
{
    return OnKeyWithModifiers (vk, IsShiftKeyDown(), IsControlKeyDown(), IsAltKeyDown());
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyWithModifiers
//
//  OnKey with the modifier keys given, as a key event carries them.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnKeyWithModifiers (WPARAM vk, bool shift, bool ctrl, bool alt)
{
    HRESULT              hr       = S_OK;
    bool                 consumed = false;
    bool                 isActive = m_focused && m_enabled;
    DxuiStandardCommand  standard = DxuiStandardCommand::None;



    BAIL_OUT_IF (!isActive, S_OK);

    if (m_spin && !shift && !ctrl && (vk == VK_UP || vk == VK_DOWN))
    {
        m_spinPressed = (vk == VK_UP) ? 1 : -1;
        Step (m_spinPressed);
        consumed = true;
        BAIL_OUT_IF (consumed, S_OK);
    }

    standard = DxuiCommandRouter::TranslateKey (vk, ctrl, alt, shift);

    if (standard != DxuiStandardCommand::None)
    {
        consumed = InvokeCommand (standard);

        BAIL_OUT_IF (consumed, S_OK);
    }

    switch (vk)
    {
        case VK_LEFT:
            if (ctrl)
            {
                m_caret = GetWordBoundary (m_caret, false);
            }
            else if (m_caret > 0)
            {
                m_caret--;
            }

            if (!shift)
            {
                m_anchor = m_caret;
            }

            consumed = true;
            break;

        case VK_RIGHT:
            if (ctrl)
            {
                m_caret = GetWordBoundary (m_caret, true);
            }
            else if (m_caret < m_text.size())
            {
                m_caret++;
            }

            if (!shift)
            {
                m_anchor = m_caret;
            }

            consumed = true;
            break;

        case VK_HOME:
            m_caret = 0;
            if (!shift)
            {
                m_anchor = m_caret;
            }

            consumed = true;
            break;

        case VK_END:
            m_caret = m_text.size();
            if (!shift)
            {
                m_anchor = m_caret;
            }

            consumed = true;
            break;

        case VK_BACK:
            if (m_caret != m_anchor)
            {
                RecordEdit (EditKind::Other);
                DeleteSelection();
            }
            else if (m_caret > 0)
            {
                // Over a separator, to the character before it.
                if (m_caret > 1 && IsGroupSeparator (m_caret - 1))
                {
                    m_caret--;
                }

                RecordEdit (EditKind::Deleting);
                m_text.erase (m_caret - 1, 1);
                m_caret--;
                m_anchor = m_caret;
                FireChange();
            }

            consumed = true;
            break;

        case VK_DELETE:
            if (m_caret != m_anchor)
            {
                RecordEdit (EditKind::Other);
                DeleteSelection();
            }
            else if (m_caret < m_text.size())
            {
                // Over a separator, to the character after it.
                if (m_caret + 1 < m_text.size() && IsGroupSeparator (m_caret))
                {
                    m_caret++;
                    m_anchor = m_caret;
                }

                RecordEdit (EditKind::Deleting);
                m_text.erase (m_caret, 1);
                FireChange();
            }

            consumed = true;
            break;

        //  Cut, copy, paste and select all go through InvokeCommand, which
        //  menu commands also call.

        default:
            break;
    }

    if (consumed)
    {
        ResetBlink();
    }

Error:
    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnChar
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnChar (wchar_t ch)
{
    std::wstring  ins;
    // Control characters and DEL are not text; the key handler owns those.
    bool          isTypable = m_focused && m_enabled && ch >= 0x20 && ch != 0x7F;



    if (isTypable)
    {
        //  Typing over a selection starts a run of typing, so the replacement
        //  and the characters typed after it are taken back as one step.
        ins.assign (1, ch);
        RecordEdit (EditKind::Typing);
        InsertText (ins);
        ResetBlink();
    }

    return isTypable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Draws the field: chrome, horizontal scroll, selection band, text,
//  placeholder, and the blinking caret.
//
//  Horizontal scroll is RECOMPUTED here rather than maintained by the edit
//  operations, because it depends on measured text width -- which only the
//  renderer knows, and only at paint time. The four clamps are applied in
//  order and each fixes the previous one's overshoot:
//
//    caret left of view   scroll to the caret
//    caret right of view  scroll so the caret sits at the right edge
//    text ends early      pull back so no blank gap trails the text
//    negative             clamp to zero for text shorter than the field
//
//  That is what keeps the caret visible while typing past the right edge and
//  stops the field scrolling into empty space after a delete.
//
//  The selection band is positioned by MEASURING the substring before it and
//  the substring itself, since the renderer reports no per-character
//  positions. The same technique places the caret.
//
//  Text is drawn at a negative offset inside a clip rect rather than being
//  truncated to what fits, so the glyph shaping is identical whether or not
//  the field is scrolled.
//
//  The placeholder is drawn only when the text is EMPTY, and is deliberately
//  not scroll-adjusted -- it has no caret to follow.
//
//  Blink timing comes from GetCaretBlinkTime, so the field matches the user's
//  system setting (including "no blink"), with a fallback only for an invalid
//  zero from the OS.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    HRESULT      hr        = S_OK;
    float        x         = (float) m_boundsDip.left;
    float        y         = (float) m_boundsDip.top;
    float        w         = (float) (m_boundsDip.right  - m_boundsDip.left);
    float        h         = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float        fontPx    = m_scaler.ToPxf (m_fontDip);
    float        padL      = (float) m_scaler.ToPx (kPadLeftDip) + MeasurePrompt (text, fontPx);
    float        padR      = GetRightPadPx();
    // Floored at zero: a control laid out against a window with no client
    // area yet is zero DIPs wide, and the padding inset would otherwise take
    // that below zero -- a width no clip rect or text box can mean.
    float        innerW    = std::max (w - padL - padR, 0.0f);
    uint32_t     bgArgb    = s_kFallbackBg;
    uint32_t     fgArgb    = s_kFallbackFg;
    uint32_t     selArgb   = s_kFallbackSel;
    uint32_t     selFgArgb = s_kFallbackFg;
    float        bandX     = 0.0f;
    float        bandY     = 0.0f;
    float        bandW     = 0.0f;
    float        bandH     = 0.0f;
    uint32_t     edgeArgb  = s_kFallbackEdge;
    uint32_t     focusArgb = s_kFallbackFocus;
    float        textMeasW = 0.0f;
    float        textMeasH = 0.0f;
    float        caretX    = 0.0f;
    float        fullTextW = 0.0f;
    size_t       selStart  = std::min (m_caret, m_anchor);
    size_t       selEnd    = std::max (m_caret, m_anchor);
    std::wstring shown     = GetDisplayText();
    std::wstring before;
    std::wstring sel;
    std::wstring caretPrefix;



    if (m_theme != nullptr)
    {
        bgArgb    = m_theme->BackgroundElevated();
        fgArgb    = m_theme->Foreground();
        //  Selected text as Windows' edit boxes draw it: the accent, with
        //  the text in the color that reads on it. The row selection color
        //  is a faint tint in some themes, which hid a text selection.
        selArgb   = m_theme->Accent();
        selFgArgb = DxuiTheme::GetContrastingText (selArgb);
        edgeArgb  = (fgArgb & 0x00FFFFFFu) | 0x30000000u;
        focusArgb = m_theme->FocusRing();

        //  A disabled field reads as out of use: its text and edge are the
        //  disabled color and its fill drops back toward the surface behind it.
        if (!m_enabled)
        {
            fgArgb   = m_theme->ForegroundDisabled();
            edgeArgb = (fgArgb & 0x00FFFFFFu) | 0x20000000u;
            bgArgb   = m_theme->Background();
        }
    }

    if (m_hasError && m_theme != nullptr)
    {
        edgeArgb  = m_theme->ErrorForeground();
        focusArgb = edgeArgb;
    }

    //  Over another control's text, the fill goes through the text renderer,
    //  which draws after every painter fill and would otherwise show that
    //  text through the field. It is two bands that stop short of the
    //  corners, since a square fill drawn after the edge covers its arcs.
    if (m_overText)
    {
        float  radius = std::min (m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), std::min (w, h) / 2.0f);

        text.FillRect (x + 1.0f,   y + radius, w - 2.0f,          h - 2.0f * radius, bgArgb);
        text.FillRect (x + radius, y + 1.0f,   w - 2.0f * radius, h - 2.0f,          bgArgb);
    }

    //  Explorer's address row: the control fill and no edge at rest; focused,
    //  the darker fill, a hairline edge and the accent along the bottom.
    if (!m_chromeless && m_explorerChrome && m_theme != nullptr)
    {
        float  radius = m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip);
        float  accent = (float) m_scaler.ToPx (2);

        painter.FillRoundedRect (x, y, w, h, radius, m_focused ? m_theme->ContentBackground() : (m_restFill != 0) ? m_restFill : m_theme->ControlBackground());

        if (!m_focused && m_restEdge != 0)
        {
            painter.OutlineRoundedRect (x, y, w, h, radius, 1.0f, m_restEdge);
        }

        if (m_focused)
        {
            painter.OutlineRoundedRect (x, y, w, h, radius, 1.0f, (fgArgb & 0x00FFFFFFu) | 0x40000000u);
            painter.FillRect (x + radius, y + h - accent, w - radius * 2.0f, accent, m_theme->Accent());
        }
    }
    else if (!m_chromeless)
    {
        painter.FillRoundedRect    (x, y, w, h, m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), bgArgb);
        painter.OutlineRoundedRect (x, y, w, h, m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), 1.0f, m_focused ? focusArgb : edgeArgb);
    }

    //  A glyph at the field's right end, as Explorer's search box has its
    //  magnifier there.
    if (m_trailGlyph != nullptr && m_trailFace != nullptr)
    {
        float  boxW = m_scaler.ToPxf (s_kTrailBoxDip);

        hr = text.DrawString (m_trailGlyph, x + w - m_scaler.ToPxf (s_kTrailCenterDip) - boxW * 0.5f, y, boxW, h,
                              (fgArgb & 0x00FFFFFFu) | 0xC8000000u, m_scaler.ToPxf (s_kTrailGlyphDip), m_trailFace,
                              DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    //  The spin arrows, one above the other.
    if (m_spin)
    {
        RECT      spin  = GetSpinRect();
        float     halfH = h * 0.5f;
        float     spinW = (float) (spin.right - spin.left);
        int       held  = IsSpinHeld() ? m_spinPressed : 0;
        int       lit   = (held != 0) ? held : m_spinHover;
        uint32_t  wash  = (fgArgb & 0x00FFFFFFu) | ((held != 0) ? 0x30000000u : 0x18000000u);

        //  A wash under the arrow the pointer is on, darker while it is held
        //  down by the mouse or its key.
        if (lit != 0 && m_enabled)
        {
            painter.FillRoundedRect ((float) spin.left + 1.0f, (lit > 0) ? y + 1.0f : y + halfH, spinW - 2.0f, halfH - 1.0f,
                                     m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), wash);
        }

        hr = text.DrawString (s_kpszMdl2ChevronUp, (float) spin.left, y, (float) (spin.right - spin.left), halfH,
                              (fgArgb & 0x00FFFFFFu) | 0xC8000000u, m_scaler.ToPxf (s_kSpinGlyphDip), L"Segoe MDL2 Assets",
                              DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (s_kpszMdl2ChevronDown, (float) spin.left, y + halfH, (float) (spin.right - spin.left), halfH,
                              (fgArgb & 0x00FFFFFFu) | 0xC8000000u, m_scaler.ToPxf (s_kSpinGlyphDip), L"Segoe MDL2 Assets",
                              DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (IsClearShown())
    {
        RECT   clear = GetClearRect();
        float  inset = m_scaler.ToPxf (s_kClearHoverInsetDip);

        //  A faint wash under the X while the pointer is on it, as Explorer's.
        if (m_clearHover)
        {
            painter.FillRoundedRect ((float) clear.left, (float) clear.top + inset, (float) (clear.right - clear.left), (float) (clear.bottom - clear.top) - inset * 2.0f,
                                     m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), (fgArgb & 0x00FFFFFFu) | 0x18000000u);
        }

        hr = text.DrawString (m_clearGlyph, (float) clear.left, (float) clear.top, (float) (clear.right - clear.left), (float) (clear.bottom - clear.top),
                              (fgArgb & 0x00FFFFFFu) | 0xC8000000u, m_scaler.ToPxf (s_kClearGlyphDip), m_trailFace,
                              DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    caretPrefix.assign (shown, 0, GetDisplayIndex (m_caret));
    hr = text.MeasureString (caretPrefix.c_str(), fontPx, GetFace(), caretX,    textMeasH);
    IGNORE_RETURN_VALUE (hr, S_OK);
    hr = text.MeasureString (shown.c_str(),       fontPx, GetFace(), fullTextW, textMeasH);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (innerW <= 0.0f)
    {
        m_scrollPx = 0.0f;
    }
    else
    {
        if (caretX - m_scrollPx < 0.0f)            { m_scrollPx = caretX; }
        if (caretX - m_scrollPx > innerW)          { m_scrollPx = caretX - innerW; }
        if (fullTextW - m_scrollPx < innerW)       { m_scrollPx = fullTextW - innerW; }
        if (m_scrollPx < 0.0f)                     { m_scrollPx = 0.0f; }
    }

    if (!m_prompt.empty())
    {
        hr = text.DrawString (m_prompt.c_str(), x + (float) m_scaler.ToPx (kPadLeftDip), y, m_promptPx + 1.0f, h, fgArgb, fontPx, GetFace(),
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    hr = text.PushClipRect (x + padL, y, innerW, h);
    IGNORE_RETURN_VALUE (hr, S_OK);

    //  As in a Windows edit control, the selection is drawn only with the
    //  focus.
    if (selStart != selEnd && m_focused)
    {
        float  bx   = 0.0f;
        float  sx   = 0.0f;
        float  selH = 0.0f;

        before.assign (shown, 0, GetDisplayIndex (selStart));
        sel.assign    (shown, before.size(), GetDisplayIndex (selEnd) - before.size());

        hr = text.MeasureString (before.c_str(), fontPx, GetFace(), bx, textMeasH);
        IGNORE_RETURN_VALUE (hr, S_OK);
        hr = text.MeasureString (sel.c_str(),    fontPx, GetFace(), sx, textMeasH);
        IGNORE_RETURN_VALUE (hr, S_OK);

        //  A line of the text tall, centered as the text is, and inside the
        //  edge and a pixel of the fill, so a field as short as its text
        //  draws the band within its box.
        selH  = (std::min) ((textMeasH > 1.0f) ? textMeasH : fontPx * 1.3f, std::max (h - 4.0f, 1.0f));
        bandX = x + padL + bx - m_scrollPx;
        bandY = y + (h - selH) * 0.5f;
        bandW = sx;
        bandH = selH;
    }

    hr = text.DrawString (shown.c_str(),
                          x + padL - m_scrollPx,
                          y,
                          std::max (innerW + m_scrollPx, fullTextW + 1.0f),
                          h,
                          fgArgb,
                          fontPx,
                          GetFace(),
                          DxuiTextHAlign::Left,
                          DxuiTextVAlign::Center,
                          DxuiFontWeight::Normal,
                          false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    //  The selection's band over the text, and the selected text again on it
    //  in the selection's text color, clipped to the band.
    if (bandW > 0.0f)
    {
        hr = text.PushClipRect (bandX, bandY, bandW, bandH);
        IGNORE_RETURN_VALUE (hr, S_OK);

        text.FillRect (bandX, bandY, bandW, bandH, selArgb);

        hr = text.DrawString (shown.c_str(), x + padL - m_scrollPx, y, std::max (innerW + m_scrollPx, fullTextW + 1.0f), h,
                              selFgArgb, fontPx, GetFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.PopClipRect();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    //  Text the field offers after its own, such as a completion, in the
    //  muted color, drawn only while the caret is at the end it would extend.
    if (!m_ghost.empty() && m_caret == m_text.size() && selStart == selEnd)
    {
        uint32_t  ghostArgb = (m_theme == nullptr) ? s_kFallbackPlaceholder : m_theme->ForegroundMuted();

        hr = text.DrawString (m_ghost.c_str(),
                              x + padL + fullTextW - m_scrollPx,
                              y,
                              std::max (innerW - fullTextW + m_scrollPx, 1.0f),
                              h,
                              ghostArgb,
                              fontPx,
                              GetFace(),
                              DxuiTextHAlign::Left,
                              DxuiTextVAlign::Center,
                              DxuiFontWeight::Normal,
                              false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (m_text.empty() && m_ghost.empty() && !m_placeholder.empty())
    {
        uint32_t  phArgb = (m_theme == nullptr) ? s_kFallbackPlaceholder
                         : m_placeholderItalic  ? m_theme->ForegroundDisabled()
                                                : m_theme->ForegroundMuted();

        hr = text.DrawString (m_placeholder.c_str(),
                              x + padL,
                              y,
                              innerW,
                              h,
                              phArgb,
                              fontPx,
                              GetFace(),
                              DxuiTextHAlign::Left,
                              DxuiTextVAlign::Center,
                              m_placeholderItalic ? DxuiFontWeight::Italic : DxuiFontWeight::Normal,
                              false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_caretLeftPx = padL + caretX - m_scrollPx;

    if (m_focused && m_windowActive)
    {
        constexpr float    s_kEmptyCaretFactor = 1.3f;

        if (m_blinkAnchorMs == 0)
        {
            m_blinkAnchorMs = (int64_t) GetTickCount64();
        }

        //  The caret turns on or off at the next multiple of the blink time
        //  from the anchor, when a window that draws on change draws again.
        if (GetCaretBlinkTime() != INFINITE && GetCaretBlinkTime() != 0)
        {
            int64_t  nowMs  = (int64_t) GetTickCount64();
            int64_t  halfMs = (int64_t) GetCaretBlinkTime();

            DxuiFrameRequest::NoteAt (nowMs + halfMs - ((nowMs - m_blinkAnchorMs) % halfMs));
        }

        if (IsCaretOn())
        {
            float  caretH   = (textMeasH > 1.0f) ? textMeasH : fontPx * s_kEmptyCaretFactor;
            float  caretTop = y + (h - caretH) * 0.5f;
            float  caretW   = s_kCaretWidthPx;

            if (IsOverstrike() && caretPrefix.size() < shown.size())
            {
                hr = text.MeasureString (shown.substr (caretPrefix.size(), 1).c_str(), fontPx, GetFace(), caretW, textMeasH);
                IGNORE_RETURN_VALUE (hr, S_OK);

                fgArgb = (fgArgb & 0x00FFFFFFu) | 0x60000000u;
            }

            text.FillRect (x + padL + caretX - m_scrollPx, caretTop, caretW, caretH, fgArgb);
        }
    }

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClampCaret
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::ClampCaret()
{
    if (m_caret > m_text.size())
    {
        m_caret = m_text.size();
    }

    if (m_anchor > m_text.size())
    {
        m_anchor = m_text.size();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWordBoundary
//
//  Ctrl+arrow target: the start of the previous / next word, where a word
//  is a run of alphanumerics or underscores.
//
////////////////////////////////////////////////////////////////////////////////

size_t DxuiTextInput::GetWordBoundary (size_t from, bool forward) const
{
    size_t  i = from;



    if (forward)
    {
        // To the start of the next word: leave this word, cross the gap.
        while (i < m_text.size() && IsWordChar (m_text[i]))  { i++; }
        while (i < m_text.size() && !IsWordChar (m_text[i])) { i++; }
    }
    else
    {
        // To the start of this (or the previous) word.
        while (i > 0 && !IsWordChar (m_text[i - 1])) { i--; }
        while (i > 0 && IsWordChar (m_text[i - 1]))  { i--; }
    }

    return i;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCharClass
//
////////////////////////////////////////////////////////////////////////////////

DxuiTextInput::CharClass DxuiTextInput::GetCharClass (wchar_t c)
{
    CharClass  cls = CharClass::Punctuation;



    if (IsWordChar (c))
    {
        cls = CharClass::Word;
    }
    else if (iswspace (c) != 0)
    {
        cls = CharClass::Space;
    }

    return cls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWordSpan
//
//  Double-click target: the run of characters sharing the class of the one at
//  `index`, as a Windows edit control selects it. A click past the end lands
//  on the last character.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::GetWordSpan (
    const std::wstring  & text,
    size_t                index,
    size_t              & outStart,
    size_t              & outEnd)
{
    size_t     size = text.size();
    size_t     at   = 0;
    CharClass  cls  = CharClass::Word;



    outStart = 0;
    outEnd   = 0;

    if (size == 0)
    {
        return;
    }

    at       = std::min (index, size - 1);
    cls      = GetCharClass (text[at]);
    outStart = at;
    outEnd   = at + 1;

    while (outStart > 0 && GetCharClass (text[outStart - 1]) == cls) { outStart--; }
    while (outEnd < size && GetCharClass (text[outEnd]) == cls)      { outEnd++; }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCharIndexFromX
//
//  The character UNDER a point, as opposed to CaretFromX's nearest boundary:
//  a double-click on the right half of a word's last letter must select that
//  word, not the gap after it. Past the end yields the text length, which
//  GetWordSpan clamps to the last character.
//
////////////////////////////////////////////////////////////////////////////////

size_t DxuiTextInput::GetCharIndexFromX (IDxuiTextRenderer & text, int xPx) const
{
    HRESULT       hr     = S_OK;
    float         padL   = (float) m_scaler.ToPx (kPadLeftDip) + m_promptPx;
    float         fontPx = m_scaler.ToPxf (m_fontDip);
    float         target = (float) xPx - (float) m_boundsDip.left - padL + m_scrollPx;
    float         w      = 0.0f;
    float         h      = 0.0f;
    std::wstring  shown  = GetDisplayText();
    std::wstring  prefix;
    size_t        index  = 0;



    for (size_t i = 1; i <= m_text.size(); i++)
    {
        prefix.assign (shown, 0, GetDisplayIndex (i));
        hr = text.MeasureString (prefix.c_str(), fontPx, DxuiTheme::GetUiFace(), w, h);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (w > target)
        {
            break;
        }

        index = i;
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasurePrompt
//
//  The prompt's width and a space after it, kept for the click tests, which
//  run between paints.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTextInput::MeasurePrompt (IDxuiTextRenderer & text, float fontPx) const
{
    HRESULT  hr = S_OK;
    float    w  = 0.0f;
    float    h  = 0.0f;



    m_promptPx = 0.0f;

    if (!m_prompt.empty())
    {
        hr = text.MeasureString ((m_prompt + L" ").c_str(), fontPx, GetFace(), w, h);
        IGNORE_RETURN_VALUE (hr, S_OK);
        m_promptPx = w;
    }

    return m_promptPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaretFromX
//
//  Maps a click position to the caret index it should land on.
//
//  Every prefix is measured and the NEAREST boundary wins, rather than the
//  last one the click passed. That is what makes clicking on the right half of
//  a character place the caret after it -- the behavior every text field has,
//  and the one users rely on when clicking at the end of a word.
//
//  Prefix measurement is used because the renderer exposes no per-character
//  positions; this is the same technique Paint uses to place the caret and the
//  selection band, so click position and painted position agree by
//  construction rather than by two implementations happening to match.
//
//  The click is converted into TEXT space first -- minus the bounds, minus the
//  padding, plus the current scroll -- so it is correct in a scrolled field.
//
//  Left of the first glyph short-circuits to caret 0 with nothing measured,
//  which is both the common case for a click in an empty field and a guard
//  against a negative target.
//
////////////////////////////////////////////////////////////////////////////////

size_t DxuiTextInput::CaretFromX (IDxuiTextRenderer & text, int xPx) const
{
    HRESULT       hr       = S_OK;
    float         padL     = (float) m_scaler.ToPx (kPadLeftDip) + m_promptPx;
    float         fontPx   = m_scaler.ToPxf (m_fontDip);
    float         target   = (float) xPx - (float) m_boundsDip.left - padL + m_scrollPx;
    float         w        = 0.0f;
    float         h        = 0.0f;
    std::wstring  shown    = GetDisplayText();
    std::wstring  prefix;
    size_t        best     = 0;
    float         bestDist = 1e9f;



    // Left of the first glyph is caret 0 without measuring anything.
    if (target > 0.0f)
    {
        for (size_t i = 0; i <= m_text.size(); i++)
        {
            float  dist = 0.0f;

            prefix.assign (shown, 0, GetDisplayIndex (i));
            hr = text.MeasureString (prefix.c_str(), fontPx, GetFace(), w, h);
            IGNORE_RETURN_VALUE (hr, S_OK);

            dist = std::abs (w - target);

            if (dist < bestDist)
            {
                bestDist = dist;
                best     = i;
            }
        }
    }

    return best;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeleteSelection
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::DeleteSelection()
{
    size_t  selStart = std::min (m_caret, m_anchor);
    size_t  selEnd   = std::max (m_caret, m_anchor);



    if (selStart == selEnd)
    {
        return;
    }

    m_text.erase (selStart, selEnd - selStart);
    m_caret  = selStart;
    m_anchor = selStart;
    FireChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InsertText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::InsertText (const std::wstring & ins)
{
    std::wstring  added = RemoveSeparators (ins);
    size_t        used  = 0;
    size_t        room  = 0;
    size_t        take  = 0;



    if (m_caret != m_anchor)
    {
        DeleteSelection();
    }

    used = RemoveSeparators (m_text).size();
    room = (m_maxLen > used) ? (m_maxLen - used) : 0;
    take = std::min (added.size(), room);


    if (take == 0)
    {
        return;
    }

    m_text.insert (m_caret, added, 0, take);
    m_caret += take;
    m_anchor = m_caret;
    FireChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::QueryCommand  (IDxuiControl override)
//
//  Copy, Cut and Delete require a selection; Select all requires text.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::QueryCommand (DxuiStandardCommand command, bool & outEnabled) const
{
    bool  hasSelection = (m_caret != m_anchor);



    switch (command)
    {
    case DxuiStandardCommand::Copy:
        outEnabled = hasSelection;
        return true;

    case DxuiStandardCommand::Cut:
    case DxuiStandardCommand::Delete:
        outEnabled = hasSelection;
        return true;

    case DxuiStandardCommand::Paste:
        outEnabled = true;
        return true;

    case DxuiStandardCommand::SelectAll:
        outEnabled = !m_text.empty();
        return true;

    case DxuiStandardCommand::Undo:
        outEnabled = !m_undo.empty();
        return true;

    case DxuiStandardCommand::Redo:
        outEnabled = !m_redo.empty();
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::InvokeCommand  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::InvokeCommand (DxuiStandardCommand command)
{
    bool  enabled = false;



    if (!QueryCommand (command, enabled) || !enabled)
    {
        //  A command this control handles but cannot run now still returns
        //  true, so the keystroke is not passed to the containing control.
        return QueryCommand (command, enabled);
    }

    switch (command)
    {
    case DxuiStandardCommand::Copy:
        CopyToClipboard();
        break;

    case DxuiStandardCommand::Cut:
        CopyToClipboard();
        RecordEdit (EditKind::Other);
        DeleteSelection();
        break;

    case DxuiStandardCommand::Paste:
        PasteFromClipboard();
        break;

    case DxuiStandardCommand::Delete:
        RecordEdit (EditKind::Other);
        DeleteSelection();
        break;

    case DxuiStandardCommand::SelectAll:
        m_anchor = 0;
        m_caret  = m_text.size();
        break;

    case DxuiStandardCommand::Undo:
        Restore (m_undo, m_redo);
        break;

    case DxuiStandardCommand::Redo:
        Restore (m_redo, m_undo);
        break;

    default:
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CopyToClipboard
//
//  Copies the selection. An empty selection copies nothing and leaves the
//  clipboard alone, so Ctrl+C with nothing selected does not wipe whatever
//  the user copied earlier.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::CopyToClipboard() const
{
    size_t        selStart = std::min (m_caret, m_anchor);
    size_t        selEnd   = std::max (m_caret, m_anchor);
    std::wstring  sel;



    if (selStart == selEnd)
    {
        return;
    }

    sel.assign (m_text, selStart, selEnd - selStart);

    DxuiClipboard::SetText (m_hwnd, sel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PasteFromClipboard
//
//  Pastes at the caret, replacing any selection. Length limiting is left to
//  InsertText, so a paste that overflows is truncated by the same rule that
//  governs typing rather than by a second one that could disagree.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::PasteFromClipboard()
{
    std::wstring  ins;



    if (!DxuiClipboard::GetText (m_hwnd, ins))
    {
        return;
    }

    PasteText (ins);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::PasteText
//
//  Text pasted as one edit.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::PasteText (std::wstring ins)
{
    size_t  maxLen = m_maxLen;



    for (auto & c : ins)
    {
        if (!m_pasteKeepsBreaks && (c == L'\r' || c == L'\n' || c == L'\t'))
        {
            c = L' ';
        }
    }

    RecordEdit (EditKind::Other);

    //  Pasted lines are the owner's to take one at a time, so the limit on
    //  one line's length is not a limit on the whole paste.
    if (m_pasteKeepsBreaks && ins.find_first_of (L"\r\n") != std::wstring::npos)
    {
        m_maxLen = std::max (maxLen, m_text.size() + ins.size());
    }

    InsertText (ins);
    m_maxLen = maxLen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecordEdit
//
//  Called before the text changes. A key that carries on a run -- typing
//  after typing, or deleting after deleting, with the caret where the run
//  left it and nothing selected -- adds nothing; anything else saves the
//  text as it is. A new edit leaves nothing to redo.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::RecordEdit (EditKind kind)
{
    bool  continues = kind != EditKind::Other && kind == m_lastEdit && m_caret == m_anchor && m_caret == m_runCaret;



    if (!continues)
    {
        m_undo.push_back (EditState { m_text, m_anchor, m_caret });

        if (m_undo.size() > kMaxUndo)
        {
            m_undo.erase (m_undo.begin());
        }
    }

    m_redo.clear();
    m_lastEdit = kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Restore
//
//  Takes the last state off one stack, putting the present one on the other,
//  so undo and redo mirror each other. The next edit starts a run of its own.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::Restore (std::vector<EditState> & from, std::vector<EditState> & to)
{
    if (from.empty())
    {
        return;
    }

    to.push_back (EditState { m_text, m_anchor, m_caret });

    m_text     = from.back().text;
    m_anchor   = from.back().anchor;
    m_caret    = from.back().caret;
    m_lastEdit = EditKind::None;
    from.pop_back();

    ClampCaret();
    FireChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetClearRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiTextInput::GetClearRect() const
{
    int  center = m_boundsDip.right - (int) std::lround (m_scaler.ToPxf (s_kClearCenterDip));
    int  half   = (int) std::lround (m_scaler.ToPxf (s_kTrailBoxDip) * 0.5f);



    return RECT { center - half, m_boundsDip.top, center + half, m_boundsDip.bottom };
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRightPadPx
//
//  Room at the right end for the trailing glyph and the clear X, so the text
//  never runs under them.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTextInput::GetRightPadPx() const
{
    float  pad = m_scaler.ToPxf (s_kPadRightDip);



    if (m_trailGlyph != nullptr && m_trailFace != nullptr)
    {
        pad = (std::max) (pad, m_scaler.ToPxf (s_kTrailCenterDip + s_kTrailBoxDip * 0.5f));
    }

    if (IsClearShown())
    {
        pad = (std::max) (pad, m_scaler.ToPxf (s_kClearCenterDip + s_kTrailBoxDip * 0.5f));
    }

    if (m_spin)
    {
        pad = (std::max) (pad, m_scaler.ToPxf (s_kSpinDip));
    }

    return pad + m_rightInsetPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSpinRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiTextInput::GetSpinRect() const
{
    int  width = (int) std::lround (m_scaler.ToPxf (s_kSpinDip));



    return RECT { m_boundsDip.right - width, m_boundsDip.top, m_boundsDip.right, m_boundsDip.bottom };
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSpinPart
//
//  +1 over the up arrow, -1 over the down arrow, 0 elsewhere.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTextInput::GetSpinPart (POINT pointDip) const
{
    int  part = 0;



    if (IsOverSpin (pointDip))
    {
        part = (pointDip.y < (m_boundsDip.top + m_boundsDip.bottom) / 2) ? 1 : -1;
    }

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Step
//
//  Adds delta to the field's number, kept within the spin range. Text that
//  isn't a number steps from the range's low end.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::Step (int delta)
{
    std::wstring   digits = RemoveSeparators (m_text);
    long long      value  = m_spinMin;
    wchar_t      * end    = nullptr;



    if (!digits.empty())
    {
        long long  parsed = wcstoll (digits.c_str(), &end, 10);

        if (end != nullptr && *end == L'\0')
        {
            value = parsed + delta;
        }
    }

    value = (std::clamp) (value, (long long) m_spinMin, (long long) m_spinMax);

    RecordEdit (EditKind::Other);
    m_text   = std::to_wstring (value);
    m_anchor = 0;
    m_caret  = m_text.size();
    ResetBlink();
    FireChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FireChange
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::FireChange()
{
    ApplyGroupedFormat();
    ApplyNumberFormat();

    if (m_validator && !m_validator (m_text))
    {
        m_text   = m_acceptedText;
        m_caret  = (std::min) (m_acceptedCaret, m_text.size());
        m_anchor = m_caret;
        return;
    }

    m_acceptedText  = m_text;
    m_acceptedCaret = m_caret;

    //  Where a run of typing or deleting has left the caret, so the next key
    //  there joins the run.
    m_runCaret = m_caret;

    if (m_change)
    {
        m_change (m_text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::ApplyGroupedFormat
//
//  Rebuilds grouped text from its allowed characters, and puts the caret
//  after the same number of them as before.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::ApplyGroupedFormat()
{
    std::wstring  chars;
    std::wstring  formatted;
    size_t        before = 0;
    size_t        limit  = m_groupSize * m_groupMax;
    size_t        i      = 0;



    if (m_groupSize == 0 || !m_groupAllowed)
    {
        return;
    }

    for (i = 0; i < m_text.size(); i++)
    {
        if (m_groupAllowed (m_text[i]) && chars.size() < limit)
        {
            chars.push_back ((wchar_t) towupper (m_text[i]));
            before += (i < m_caret) ? 1 : 0;
        }
    }

    for (i = 0; i < chars.size(); i++)
    {
        if (i > 0 && i % m_groupSize == 0)
        {
            formatted.push_back (m_groupSeparator);
        }

        formatted.push_back (chars[i]);
    }

    m_text   = formatted;
    m_caret  = (before == 0) ? 0 : before + (before - 1) / m_groupSize;
    m_anchor = m_caret;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::RemoveSeparators
//
//  The text with a number's separators removed, or all of the text in a field
//  with no number format.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextInput::RemoveSeparators (const std::wstring & text) const
{
    std::wstring  result = text;



    std::erase_if (result, [this] (wchar_t ch) { return IsNumberSeparator (ch); });

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::ApplyNumberFormat
//
//  Groups the digits of a number, and puts the caret and the selection's
//  other end before the same digits as they were.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::ApplyNumberFormat()
{
    size_t        caretAfter  = 0;
    size_t        anchorAfter = 0;
    std::wstring  formatted   = m_numberFormat ? m_numberFormat (m_text) : m_text;
    auto          place       = [this, &formatted] (size_t digits)
    {
        size_t  at = formatted.size();

        while (at > 0 && digits > 0)
        {
            digits -= IsNumberSeparator (formatted[--at]) ? 0 : 1;
        }

        return at;
    };



    if (formatted == m_text)
    {
        return;
    }

    caretAfter  = RemoveSeparators (m_text.substr (m_caret)).size();
    anchorAfter = RemoveSeparators (m_text.substr (m_anchor)).size();
    m_text      = formatted;
    m_caret     = place (caretAfter);
    m_anchor    = place (anchorAfter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::Layout  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::IsCaretOn
//
//  Whether the blinking caret shows now, so a host that repaints on a timer
//  can repaint only when it turns on or off. The caret is off while its
//  window is inactive, as an edit control's is; the window sets that as it
//  is activated and deactivated.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::IsCaretOn() const
{
    constexpr int64_t  s_kFallbackBlinkMs = 530;   // only if the OS reports an invalid (zero) blink time
    UINT               blinkMs            = GetCaretBlinkTime();
    int64_t            halfMs             = (blinkMs == 0) ? s_kFallbackBlinkMs : (int64_t) blinkMs;



    if (!m_windowActive)
    {
        return false;
    }

    // INFINITE means the user disabled caret blinking -- keep it solid.
    if (blinkMs == INFINITE || m_blinkAnchorMs == 0)
    {
        return true;
    }

    return ((((int64_t) GetTickCount64() - m_blinkAnchorMs) / halfMs) % 2) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::IsInFront
//
//  Whether the field's window, or a window it owns such as its edit menu, is
//  the foreground window. Without a window handle, any window of this
//  process counts.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::IsInFront() const
{
    HWND   front   = GetForegroundWindow();
    HWND   root    = (m_hwnd != nullptr) ? GetAncestor (m_hwnd, GA_ROOT) : nullptr;
    DWORD  process = 0;
    bool   inFront = false;



    if (root == nullptr)
    {
        GetWindowThreadProcessId (front, &process);
        inFront = (process == GetCurrentProcessId());
    }

    for (HWND window = front; root != nullptr && window != nullptr && !inFront; window = GetWindow (window, GW_OWNER))
    {
        inFront = (window == root);
    }

    return inFront;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::Paint  (IDxuiControl override)
//
//  The legacy Paint takes (painter, text); the theme parameter mirrors
//  whatever was installed earlier via SetTheme.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    // Adopt the theme handed down by the paint pump every frame so a
    // theme change / preview takes effect on the next repaint without a
    // separate push. m_theme is read only within the synchronous const
    // Paint below, so pointing it at the passed theme is safe.
    m_theme = &theme;

    static_cast<const DxuiTextInput *> (this)->Paint (painter, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::BuildContextMenu
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::BuildContextMenu (std::vector<DxuiPopupMenuItem> & items)
{
    struct Entry
    {
        const wchar_t        * label;
        const wchar_t        * keys;
        DxuiStandardCommand    command;   // None: a separator
    };

    static constexpr Entry  s_kEntries[] =
    {
        { L"&Undo",       L"Ctrl+Z", DxuiStandardCommand::Undo      },
        { nullptr,        nullptr,   DxuiStandardCommand::None      },
        { L"Cu&t",        L"Ctrl+X", DxuiStandardCommand::Cut       },
        { L"&Copy",       L"Ctrl+C", DxuiStandardCommand::Copy      },
        { L"&Paste",      L"Ctrl+V", DxuiStandardCommand::Paste     },
        { L"&Delete",     L"Del",    DxuiStandardCommand::Delete    },
        { nullptr,        nullptr,   DxuiStandardCommand::None      },
        { L"Select &all", L"Ctrl+A", DxuiStandardCommand::SelectAll },
    };



    for (const Entry & entry : s_kEntries)
    {
        std::shared_ptr<DxuiCommand>  command;
        DxuiStandardCommand           which = entry.command;

        if (which == DxuiStandardCommand::None)
        {
            items.push_back (DxuiPopupMenuItem::ForSeparator());
            continue;
        }

        command              = std::make_shared<DxuiCommand>();
        command->label       = entry.label;
        command->accelerator = entry.keys;
        command->isEnabled   = [this, which]() { bool  enabled = false; return QueryCommand (which, enabled) && enabled; };
        command->dispatch    = [this, which]() { InvokeCommand (which); };

        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::TryGetContextMenu  (IDxuiControl override)
//
//  The edit menu, at the pointer or under the caret.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    if (!m_enabled || (!request.isKeyboard && !HitTest (request.pointPx.x, request.pointPx.y)))
    {
        return false;
    }

    outAt = request.isKeyboard ? POINT { m_boundsDip.left + (int) m_caretLeftPx, m_boundsDip.bottom } : request.pointPx;

    BuildContextMenu (outItems);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::FindFocusedIn
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiTextInput::FindFocusedIn (const IDxuiControl & control)
{
    IDxuiControl  * found = nullptr;
    size_t          count = control.GetChildCount();



    for (size_t i = 0; found == nullptr && i < count; i++)
    {
        IDxuiControl   * child = control.GetChild (i);
        DxuiTextInput  * input = dynamic_cast<DxuiTextInput *> (child);

        if (child != nullptr && child->IsVisible())
        {
            found = (input != nullptr && input->IsFocused()) ? child : FindFocusedIn (*child);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::OnMouse
//
//  The IDxuiControl entry point: unpacks the event and forwards to the
//  per-gesture handlers, which take plain coordinates and are therefore
//  testable without constructing framework events.
//
//  A move is routed by DRAG STATE, not by position. While a selection drag is
//  in progress it extends the selection and is claimed; otherwise it is only
//  a hover update and is reported unhandled, so a pointer passing over the
//  field does not swallow moves other widgets want.
//
//  Only the left button acts. A right-press is used, so that nothing behind
//  the field acts on it, and the window opens the edit menu on the release.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnMouse (const DxuiMouseEvent & ev)
{
    bool  handled = false;



    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        if (m_dragging)
        {
            OnMouseMove (ev.positionDip.x, ev.positionDip.y);
            handled = true;
        }
        else
        {
            SetMouseHover (ev.positionDip.x, ev.positionDip.y);
            m_clearHover = IsOverClear (ev.positionDip);
            m_spinHover  = GetSpinPart (ev.positionDip);
        }

        break;
    case DxuiMouseEventKind::Down:
        if (ev.button == DxuiMouseButton::Left && m_enabled && IsOverSpin (ev.positionDip))
        {
            m_spinPressed = GetSpinPart (ev.positionDip);
            Step (m_spinPressed);
            handled = true;
        }
        else if (ev.button == DxuiMouseButton::Left && IsOverClear (ev.positionDip))
        {
            //  The X empties the field and tells the host, as typing would.
            m_text.clear();
            m_caret  = 0;
            m_anchor = 0;
            FireChange();
            handled = true;
        }
        else if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonDown (ev.positionDip.x, ev.positionDip.y);
        }
        else if (ev.button == DxuiMouseButton::Right && m_enabled && HitTest (ev.positionDip.x, ev.positionDip.y))
        {
            handled = true;
        }

        break;
    case DxuiMouseEventKind::Up:
        if (ev.button == DxuiMouseButton::Left && m_spinPressed != 0)
        {
            m_spinPressed = 0;
            handled       = true;
        }
        else if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonUp (ev.positionDip.x, ev.positionDip.y);
        }

        break;
    default:
        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::GetCursorForPoint  (IDxuiControl override)
//
//  The I-beam over an enabled field, as an edit control shows, so the pointer
//  says the text can be clicked into and selected.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiTextInput::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = nullptr;



    if (IsOverSpin (clientPx))
    {
        cursor = IDC_ARROW;
    }
    else if (HitTest (clientPx.x, clientPx.y))
    {
        cursor = IDC_IBEAM;
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::OnKey  (IDxuiControl override)
//
//  Down events dispatch to OnKey(vk); Char events dispatch to OnChar.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextInput::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = false;



    if (ev.kind == DxuiKeyEventKind::Char)
    {
        handled = OnChar ((wchar_t) ev.vk);
    }
    else if (ev.kind == DxuiKeyEventKind::Up && m_spinPressed != 0 && (ev.vk == VK_UP || ev.vk == VK_DOWN))
    {
        m_spinPressed = 0;
        handled       = true;
    }
    else if (ev.kind == DxuiKeyEventKind::Down)
    {
        handled = OnKeyWithModifiers (ev.vk, ev.shift, ev.ctrl, ev.alt);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTextInput::OnFocusChanged (bool focused)
{
    SetFocused (focused);

    if (m_onFocusChanged)
    {
        m_onFocusChanged (focused);
    }

    if (!focused && m_focusLost)
    {
        m_focusLost();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput::GetFace
//
//  The face set for the field, or the theme's body face.
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DxuiTextInput::GetFace() const
{
    return (m_face != nullptr) ? m_face : DxuiTheme::GetUiFace();
}
