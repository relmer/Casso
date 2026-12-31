#include "Pch.h"

#include "ColorPickerOverlay.h"

#include "Core/UnicodeSymbols.h"




static constexpr int      s_kDialogWidthDp        = 380;
static constexpr int      s_kDialogHeightDp       = 286;
static constexpr int      s_kPadDp                = 18;
static constexpr int      s_kRowHeightDp          = 28;
static constexpr int      s_kRowGapDp             = 12;
static constexpr int      s_kLabelWidthDp         = 64;
static constexpr int      s_kSliderWidthDp        = 200;
static constexpr int      s_kPreviewWidthDp       = 56;
static constexpr int      s_kHexWidthDp           = 110;
static constexpr int      s_kButtonWidthDp        = 96;
static constexpr int      s_kButtonGapDp          = 12;
static constexpr int      s_kCopyGapDp            = 8;
static constexpr int      s_kPreviewGapDp         = 14;
static constexpr int      s_kHexMaxLength         = 7;
static constexpr int      s_kHalfDivisor          = 2;
static constexpr int      s_kDialogPadCount       = 2;
static constexpr int      s_kSliderRowCount       = 3;
static constexpr int      s_kSliderGapCount       = 2;
static constexpr int      s_kFocusHue             = 0;
static constexpr int      s_kFocusSat             = 1;
static constexpr int      s_kFocusVal             = 2;
static constexpr int      s_kFocusHex             = 3;
static constexpr int      s_kFocusOk              = 4;
static constexpr int      s_kFocusCancel          = 5;
static constexpr int      s_kFocusCount           = 6;
static constexpr int      s_kFocusNone            = -1;
static constexpr int      s_kKeyDownMask          = 0x8000;
static constexpr wchar_t  s_kDeleteChar           = 0x7F;
static constexpr wchar_t  s_kFirstPrintableChar   = 0x20;

static constexpr float    s_kHueMax               = 360.0f;
static constexpr float    s_kPercentMax           = 100.0f;
static constexpr float    s_kTitleFontDip         = 15.0f;
static constexpr float    s_kBorderDip            = 1.0f;
static constexpr float    s_kCopyGlyphDip         = 14.0f;

static constexpr int64_t  s_kCopyFlashMs          = 1100;
static constexpr uint32_t s_kOpaqueAlphaMask      = 0xFF000000u;
static constexpr uint32_t s_kRgbMask              = 0x00FFFFFFu;
static constexpr UINT     s_kClipboardFormat      = CF_UNICODETEXT;
static constexpr UINT     s_kClipboardAllocFlags  = GMEM_MOVEABLE;
static constexpr wchar_t  s_kpszMdl2Family[]      = L"Segoe MDL2 Assets";





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT ColorPickerOverlay::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::Open
//
//  Shows the picker seeded with `initialArgb`. The original is retained so
//  Cancel can restore it.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::Open (uint32_t initialArgb)
{
    m_originalArgb     = s_kOpaqueAlphaMask | (initialArgb & s_kRgbMask);
    m_argb             = m_originalArgb;
    m_focusIndex       = s_kFocusNone;
    m_prevFocusIndex   = s_kFocusNone;
    m_open             = true;
    m_copyHover        = false;
    m_copyFlashMs      = 0;
    m_hexReplaceOnChar = false;



    ColorUtil::ArgbToHsv (m_argb, m_h, m_s, m_v);

    m_hue.SetValue (m_h);
    m_sat.SetValue (m_s * s_kPercentMax);
    m_val.SetValue (m_v * s_kPercentMax);
    m_hex.SetText  (ColorUtil::FormatHexColor (m_argb));

    ApplyFocus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::Layout
//
//  Centers the dialog in the panel and positions every control. Recomputed
//  on each frame the panel lays out, so DPI / resize changes are absorbed.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::Layout (const RECT & panelRect, const DxuiDpiScaler & scaler)
{
    int   dialogW   = scaler.ToPx (s_kDialogWidthDp);
    int   dialogH   = scaler.ToPx (s_kDialogHeightDp);
    int   pad       = scaler.ToPx (s_kPadDp);
    int   rowH      = scaler.ToPx (s_kRowHeightDp);
    int   rowGap    = scaler.ToPx (s_kRowGapDp);
    int   labelW    = scaler.ToPx (s_kLabelWidthDp);
    int   sliderW   = scaler.ToPx (s_kSliderWidthDp);
    int   hexW      = scaler.ToPx (s_kHexWidthDp);
    int   previewW  = scaler.ToPx (s_kPreviewWidthDp);
    int   btnW      = scaler.ToPx (s_kButtonWidthDp);
    int   btnGap    = scaler.ToPx (s_kButtonGapDp);
    int   copyGap   = scaler.ToPx (s_kCopyGapDp);
    int   left      = panelRect.left + (panelRect.right  - panelRect.left - dialogW) / s_kHalfDivisor;
    int   top       = panelRect.top  + (panelRect.bottom - panelRect.top  - dialogH) / s_kHalfDivisor;
    int   x         = left + pad;
    int   y         = top  + pad;
    int   controlsX = x + labelW;
    int   by        = top + dialogH - pad - rowH;
    int   bx        = left + dialogW - pad - btnW;



    m_scaler     = scaler;
    m_panelRect  = panelRect;
    m_dialogRect = MakeRect (left, top, dialogW, dialogH);

    m_title.SetRect (MakeRect (x, y, dialogW - pad * s_kDialogPadCount, rowH));
    m_title.SetText (m_titleText);
    m_title.SetFontSizeDip (s_kTitleFontDip);
    m_title.SetFontWeight (DxuiFontWeight::SemiBold);
    m_title.SetTextRole (DxuiTextRole::Heading);
    y += rowH + rowGap;

    m_previewRect = MakeRect (controlsX + sliderW + scaler.ToPx (s_kPreviewGapDp), y, previewW, rowH * s_kSliderRowCount + rowGap * s_kSliderGapCount);

    m_hueLabel.SetRect (MakeRect (x, y, labelW, rowH));
    m_hueLabel.SetText (L"Hue");
    m_hueLabel.SetTextRole (DxuiTextRole::Body);
    m_hue.SetRect      (MakeRect (controlsX, y, sliderW, rowH));
    m_hue.SetRange     (0.0f, s_kHueMax);
    m_hue.SetStep      (1.0f);
    m_hue.SetSuffix    (s_kpszDegree);
    m_hue.SetShowTicks (false);
    y += rowH + rowGap;

    m_satLabel.SetRect (MakeRect (x, y, labelW, rowH));
    m_satLabel.SetText (L"Sat");
    m_satLabel.SetTextRole (DxuiTextRole::Body);
    m_sat.SetRect      (MakeRect (controlsX, y, sliderW, rowH));
    m_sat.SetRange     (0.0f, s_kPercentMax);
    m_sat.SetStep      (1.0f);
    m_sat.SetSuffix    (L"%");
    m_sat.SetShowTicks (false);
    y += rowH + rowGap;

    m_valLabel.SetRect (MakeRect (x, y, labelW, rowH));
    m_valLabel.SetText (L"Val");
    m_valLabel.SetTextRole (DxuiTextRole::Body);
    m_val.SetRect      (MakeRect (controlsX, y, sliderW, rowH));
    m_val.SetRange     (0.0f, s_kPercentMax);
    m_val.SetStep      (1.0f);
    m_val.SetSuffix    (L"%");
    m_val.SetShowTicks (false);
    y += rowH + rowGap;

    m_hexLabel.SetRect (MakeRect (x, y, labelW, rowH));
    m_hexLabel.SetText (L"Hex");
    m_hexLabel.SetTextRole (DxuiTextRole::Body);
    m_hex.SetRect      (MakeRect (controlsX, y, hexW, rowH));
    m_hex.SetMaxLength (s_kHexMaxLength);
    m_copyRect = MakeRect (controlsX + hexW + copyGap, y, rowH, rowH);

    m_cancel.Layout   (MakeRect (bx, by, btnW, rowH));
    m_cancel.SetLabel (L"Cancel");
    m_ok.Layout       (MakeRect (bx - btnGap - btnW, by, btnW, rowH));
    m_ok.SetLabel     (L"OK");
    m_ok.SetVariant   (DxuiButton::Variant::Primary);

    m_title.Layout (m_title.GetBounds(), scaler);
    m_hueLabel.Layout (m_hueLabel.GetBounds(), scaler);
    m_satLabel.Layout (m_satLabel.GetBounds(), scaler);
    m_valLabel.Layout (m_valLabel.GetBounds(), scaler);
    m_hexLabel.Layout (m_hexLabel.GetBounds(), scaler);
    m_hue.Layout (m_hue.GetBounds(), scaler);
    m_sat.Layout (m_sat.GetBounds(), scaler);
    m_val.Layout (m_val.GetBounds(), scaler);
    m_hex.Layout (m_hex.GetBounds(), scaler);
    m_ok.Layout (m_ok.GetBounds(), scaler);
    m_cancel.Layout (m_cancel.GetBounds(), scaler);

    m_hue.SetOnChange ([this] (float v) { m_h = v;                 SyncFromHsv(); });
    m_sat.SetOnChange ([this] (float v) { m_s = v / s_kPercentMax; SyncFromHsv(); });
    m_val.SetOnChange ([this] (float v) { m_v = v / s_kPercentMax; SyncFromHsv(); });
    m_hex.SetOnChange ([this] (const std::wstring &) { SyncFromHex(); });
    m_ok.SetOnClick     ([this] { Accept(); });
    m_cancel.SetOnClick ([this] { Cancel(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::SyncFromHsv
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::SyncFromHsv()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (m_syncing, S_OK);

    m_syncing = true;
    m_argb    = ColorUtil::HsvToArgb (m_h, m_s, m_v);
    m_hex.SetText (ColorUtil::FormatHexColor (m_argb));
    m_syncing = false;

    if (m_onChange)
    {
        m_onChange (m_argb);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::SyncFromHex
//
//  Pushes an edited hex value out to the HSV sliders and the live color.
//
//  m_syncing breaks a feedback loop that would otherwise be infinite: moving a
//  slider rewrites the hex field, and rewriting the hex field fires the change
//  that lands here. The flag makes the inner updates silent so exactly one
//  direction of propagation runs per user action.
//
//  An UNPARSEABLE value is ignored rather than reset or rejected. The user is
//  typing, so the field passes through incomplete states like "#FF" on the way
//  to a valid one -- clearing or correcting it mid-keystroke would fight them.
//
//  HSV is derived from the parsed ARGB rather than being tracked separately,
//  so the sliders always describe the color that is actually selected.
//
//  The change callback fires OUTSIDE the syncing guard, so the owner does see
//  the committed value.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::SyncFromHex()
{
    HRESULT   hr     = S_OK;
    uint32_t  parsed = 0;
    bool      ok     = false;



    BAIL_OUT_IF (m_syncing, S_OK);

    ok = ColorUtil::TryParseHexColor (m_hex.GetText(), parsed);
    BAIL_OUT_IF (!ok, S_OK);

    m_syncing = true;
    m_argb    = parsed;
    ColorUtil::ArgbToHsv (m_argb, m_h, m_s, m_v);
    m_hue.SetValue (m_h);
    m_sat.SetValue (m_s * s_kPercentMax);
    m_val.SetValue (m_v * s_kPercentMax);
    m_syncing = false;

    if (m_onChange)
    {
        m_onChange (m_argb);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::Accept
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::Accept()
{
    m_open = false;

    if (m_onClose)
    {
        m_onClose (true, m_argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::Cancel
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::Cancel()
{
    m_open = false;

    if (m_onClose)
    {
        m_onClose (false, m_originalArgb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::MoveFocus
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::MoveFocus (int delta)
{
    m_focusIndex = ((m_focusIndex + delta) % s_kFocusCount + s_kFocusCount) % s_kFocusCount;
    ApplyFocus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::ApplyFocus
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::ApplyFocus()
{
    bool  hexGainingFocus = (m_focusIndex == s_kFocusHex) && (m_prevFocusIndex != s_kFocusHex);



    m_hue.SetFocused    (m_focusIndex == s_kFocusHue);
    m_sat.SetFocused    (m_focusIndex == s_kFocusSat);
    m_val.SetFocused    (m_focusIndex == s_kFocusVal);
    m_hex.SetFocused    (m_focusIndex == s_kFocusHex);
    m_ok.SetFocused     (m_focusIndex == s_kFocusOk);
    m_cancel.SetFocused (m_focusIndex == s_kFocusCancel);

    m_hexReplaceOnChar = hexGainingFocus;
    if (m_focusIndex != s_kFocusHex)
    {
        m_hexReplaceOnChar = false;
    }

    m_prevFocusIndex = m_focusIndex;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::CopyTextToClipboard
//
//  Copies the hex string to the clipboard, so a color chosen here can be
//  pasted into whatever the user is matching against.
//
//  Ownership of the global block is tracked by NULLING the handle on success.
//  The clipboard takes ownership only when SetClipboardData succeeds: freeing
//  afterwards corrupts the clipboard, and not freeing on failure leaks. Since
//  the cleanup frees whatever handle it still holds, clearing it on the one
//  successful path expresses the transfer directly.
//
//  The clipboard is closed on every exit, including the failure paths --
//  leaving it open locks it for the entire desktop.
//
//  Failures are silent. Another application holding the clipboard is routine,
//  and an error dialog over a color picker would be far more disruptive than
//  the missed copy; the caller's flash simply does not appear.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::CopyTextToClipboard (const std::wstring & text)
{
    HRESULT  hr                   = S_OK;
    HGLOBAL  hGlobal              = nullptr;
    HANDLE   hClipboardData       = nullptr;
    void   * pBuffer              = nullptr;
    size_t   byteCount            = (text.size() + 1) * sizeof (wchar_t);
    BOOL     clipboardOpened      = FALSE;
    BOOL     clipboardEmptied     = FALSE;
    BOOL     clipboardClosed      = FALSE;
    BOOL     allocationSucceeded  = FALSE;
    BOOL     bufferLocked         = FALSE;
    BOOL     clipboardTransferred = FALSE;
    BOOL     bufferUnlocked       = FALSE;



    clipboardOpened = OpenClipboard (m_hwnd);
    CWR (clipboardOpened);

    clipboardEmptied = EmptyClipboard();
    CWR (clipboardEmptied);

    hGlobal = GlobalAlloc (s_kClipboardAllocFlags, byteCount);
    allocationSucceeded = (hGlobal != nullptr);
    CWR (allocationSucceeded);

    pBuffer = GlobalLock (hGlobal);
    bufferLocked = (pBuffer != nullptr);
    CWR (bufferLocked);

    CopyMemory (pBuffer, text.c_str(), byteCount);
    bufferUnlocked = GlobalUnlock (hGlobal);
    IGNORE_RETURN_VALUE (bufferUnlocked, TRUE);

    hClipboardData = SetClipboardData (s_kClipboardFormat, hGlobal);
    clipboardTransferred = (hClipboardData != nullptr);
    CWR (clipboardTransferred);

    hGlobal = nullptr;

Error:
    if (hGlobal != nullptr)
    {
        GlobalFree (hGlobal);
    }

    if (clipboardOpened)
    {
        clipboardClosed = CloseClipboard();
        IGNORE_RETURN_VALUE (clipboardClosed, TRUE);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::OnLButtonDown
//
//  Routes a press to the first control that claims it, and moves keyboard
//  focus there.
//
//  Press is an exclusive chain -- the first claimant ends the walk -- unlike
//  the release, which is broadcast so every control can clear its own press
//  visual whether or not the pointer is still over it.
//
//  Clicking a control also FOCUSES it, so the keyboard follows the mouse and a
//  user who clicks a slider can immediately arrow it.
//
//  The hex field additionally records itself as the previous focus and clears
//  the replace-on-first-char flag. That flag makes a TAB into the field select
//  its contents so typing replaces them; a deliberate CLICK is a cursor
//  placement, and replacing the text there would destroy what the user was
//  aiming at.
//
//  The copy affordance is last and is not a focusable control -- it is a
//  one-shot action that stamps a flash timestamp for its own feedback.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::OnLButtonDown (int x, int y)
{
    if (m_hue.OnLButtonDown (x, y))
    {
        m_focusIndex = s_kFocusHue;
        ApplyFocus();
    }
    else if (m_sat.OnLButtonDown (x, y))
    {
        m_focusIndex = s_kFocusSat;
        ApplyFocus();
    }
    else if (m_val.OnLButtonDown (x, y))
    {
        m_focusIndex = s_kFocusVal;
        ApplyFocus();
    }
    else if (m_hex.OnLButtonDown (x, y))
    {
        m_focusIndex       = s_kFocusHex;
        m_prevFocusIndex   = s_kFocusHex;
        m_hexReplaceOnChar = false;
        ApplyFocus();
    }
    else if (m_ok.HitTest (x, y))
    {
        m_focusIndex = s_kFocusOk;
        ApplyFocus();
        m_ok.SetMouse (x, y, true);
    }
    else if (m_cancel.HitTest (x, y))
    {
        m_focusIndex = s_kFocusCancel;
        ApplyFocus();
        m_cancel.SetMouse (x, y, true);
    }
    else if (CopyHit (x, y))
    {
        CopyTextToClipboard (m_hex.GetText());
        m_copyFlashMs = (int64_t) GetTickCount64();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::OnLButtonUp
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::OnLButtonUp (int x, int y)
{
    (void) m_hue.OnLButtonUp (x, y);
    (void) m_sat.OnLButtonUp (x, y);
    (void) m_val.OnLButtonUp (x, y);
    (void) m_hex.OnLButtonUp (x, y);

    if (m_ok.HitTest (x, y))
    {
        m_ok.Click();
    }
    else if (m_cancel.HitTest (x, y))
    {
        m_cancel.Click();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::OnMouseMove
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::OnMouseMove (int x, int y)
{
    (void) m_hue.OnMouseMove (x, y);
    (void) m_sat.OnMouseMove (x, y);
    (void) m_val.OnMouseMove (x, y);
    m_hex.OnMouseMove (x, y);
    m_copyHover = CopyHit (x, y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::OnMouseHover
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::OnMouseHover (int x, int y)
{
    m_hue.SetMouseHover (x, y);
    m_sat.SetMouseHover (x, y);
    m_val.SetMouseHover (x, y);
    m_hex.SetMouseHover (x, y);
    m_ok.SetMouse       (x, y, false);
    m_cancel.SetMouse   (x, y, false);
    m_copyHover = CopyHit (x, y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::OnKey
//
//  Enter accepts, Esc cancels, Tab / Shift+Tab cycles focus; otherwise the
//  key routes to the focused control. The picker is modal and swallows keys.
//
////////////////////////////////////////////////////////////////////////////////

bool ColorPickerOverlay::OnKey (WPARAM vk)
{
    bool  ctrlDown = (DxuiInputState::GetKeyState (VK_CONTROL) & s_kKeyDownMask) != 0;



    if (vk == VK_ESCAPE)
    {
        Cancel();
    }
    else if (vk == VK_RETURN)
    {
        Accept();
    }
    else if (vk == VK_TAB)
    {
        MoveFocus ((DxuiInputState::GetKeyState (VK_SHIFT) & s_kKeyDownMask) ? -1 : 1);
    }
    else
    {
        if (m_focusIndex == s_kFocusHex && m_hexReplaceOnChar &&
            (vk == VK_BACK || vk == VK_DELETE || (ctrlDown && vk == L'V')))
        {
            m_hex.SetText (L"");
            m_hexReplaceOnChar = false;
        }

        switch (m_focusIndex)
        {
            case s_kFocusHue:    (void) m_hue.OnKey (vk);    break;
            case s_kFocusSat:    (void) m_sat.OnKey (vk);    break;
            case s_kFocusVal:    (void) m_val.OnKey (vk);    break;
            case s_kFocusHex:    (void) m_hex.OnKey (vk);    break;
            case s_kFocusOk:     (void) m_ok.OnKey (vk);     break;
            case s_kFocusCancel: (void) m_cancel.OnKey (vk); break;
            default:             break;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::OnChar
//
////////////////////////////////////////////////////////////////////////////////

bool ColorPickerOverlay::OnChar (wchar_t ch)
{
    if (m_focusIndex == s_kFocusHex)
    {
        if (m_hexReplaceOnChar && ch >= s_kFirstPrintableChar && ch != s_kDeleteChar)
        {
            m_hex.SetText (L"");
            m_hexReplaceOnChar = false;
        }

        (void) m_hex.OnChar (ch);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::Paint
//
//  Draws the themed dialog, then the controls and preview swatch.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT  hr       = S_OK;
    float    borderPx = m_scaler.ToPxf (s_kBorderDip);
    float    dl       = (float) m_dialogRect.left;
    float    dt       = (float) m_dialogRect.top;
    float    dw       = (float) (m_dialogRect.right  - m_dialogRect.left);
    float    dh       = (float) (m_dialogRect.bottom - m_dialogRect.top);
    float    pl       = (float) m_previewRect.left;
    float    pt       = (float) m_previewRect.top;
    float    pw       = (float) (m_previewRect.right  - m_previewRect.left);
    float    ph       = (float) (m_previewRect.bottom - m_previewRect.top);



    BAIL_OUT_IF (!m_open, S_OK);

    painter.FillRect    (dl, dt, dw, dh, theme.BackgroundElevated());
    painter.OutlineRect (dl, dt, dw, dh, borderPx, theme.ButtonBorder());

    m_title.Paint    (painter, text, theme);
    m_hueLabel.Paint (painter, text, theme);
    m_satLabel.Paint (painter, text, theme);
    m_valLabel.Paint (painter, text, theme);
    m_hexLabel.Paint (painter, text, theme);

    m_hue.Paint (painter, text, theme);
    m_sat.Paint (painter, text, theme);
    m_val.Paint (painter, text, theme);
    m_hex.SetTheme (&theme);
    m_hex.Paint (painter, text);

    PaintCopyIcon (painter, text, theme);

    painter.FillRect    (pl, pt, pw, ph, m_argb);
    painter.OutlineRect (pl, pt, pw, ph, borderPx, theme.ButtonBorder());

    m_ok.Paint     (painter, text, theme);
    m_cancel.Paint (painter, text, theme);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::PaintCopyIcon
//
//  Draws the copy-to-clipboard glyph next to the hex box. The glyph swaps
//  to a checkmark for a short window after a copy attempt.
//
////////////////////////////////////////////////////////////////////////////////

void ColorPickerOverlay::PaintCopyIcon (
    IDxuiPainter       & painter,
    IDxuiTextRenderer  & text,
    const IDxuiTheme   & theme)
{
    HRESULT          hr        = S_OK;
    float            cl        = (float) m_copyRect.left;
    float            ct        = (float) m_copyRect.top;
    float            cw        = (float) (m_copyRect.right  - m_copyRect.left);
    float            ch        = (float) (m_copyRect.bottom - m_copyRect.top);
    float            glyphDip  = m_scaler.ToPxf (s_kCopyGlyphDip);
    const wchar_t  * glyph     = nullptr;
    uint32_t         glyphArgb = 0;
    bool             flashing  = (m_copyFlashMs != 0) &&
                                 ((int64_t) GetTickCount64() - m_copyFlashMs < s_kCopyFlashMs);



    glyph = flashing ? s_kpszMdl2Accept : s_kpszMdl2Copy;
    glyphArgb = theme.Foreground();

    if (flashing || m_copyHover)
    {
        glyphArgb = theme.Accent();
    }

    if (m_copyHover)
    {
        painter.FillRect (cl, ct, cw, ch, theme.HoverBackground());
    }

    hr = text.DrawString (glyph,
                          cl,
                          ct,
                          cw,
                          ch,
                          glyphArgb,
                          glyphDip,
                          s_kpszMdl2Family,
                          DxuiTextHAlign::Center,
                          DxuiTextVAlign::Center,
                          DxuiFontWeight::Normal,
                          false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorPickerOverlay::CopyHit
//
////////////////////////////////////////////////////////////////////////////////

bool ColorPickerOverlay::CopyHit (int x, int y) const
{
    bool  hit = false;



    hit = x >= m_copyRect.left && x < m_copyRect.right &&
          y >= m_copyRect.top  && y < m_copyRect.bottom;

    return hit;
}



