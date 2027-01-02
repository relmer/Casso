#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextInput
//
//  Single-line themed text input widget. Owns its own selection state,
//  caret position, and clipboard plumbing.
//
//  Mouse contract:
//      LButtonDown over hit rect -> place caret, begin drag selection.
//      LButtonUp                 -> end drag selection.
//      MouseMove while dragging  -> extend selection to current x.
//
//  Keyboard contract (must be focused):
//      Left  / Right                 -> move caret 1 char (Shift extends sel).
//      Ctrl+Left / Ctrl+Right        -> move caret 1 word (Shift extends sel).
//      Home  / End                   -> move caret to start/end.
//      Backspace                     -> delete selection or char before caret.
//      Delete                        -> delete selection or char at caret.
//      Ctrl+A                        -> select all.
//      Ctrl+C                        -> copy selection.
//      Ctrl+X                        -> cut selection.
//      Ctrl+V                        -> paste clipboard at caret / replace.
//      Ctrl+Z / Ctrl+Y               -> undo / redo an edit; typing is one.
//      Printable chars (via OnChar)  -> insert at caret / replace.
//
//  Click-to-place-caret and drag selection need glyph measurement, so they
//  work when the host supplies a text renderer (SetTextRenderer); without
//  one, a click falls back to caret-at-end.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiTextInput : public IDxuiControl
{
public:
    using ChangeFn = std::function<void (const std::wstring &)>;
    using FocusFn  = std::function<void (bool focused)>;

    //  From the field's left to its text (or its prompt), in whole pixels
    //  once scaled, so a host can line the text up with other text.
    static constexpr int  kPadLeftDip = 6;

    DxuiTextInput() { m_focusable = true; }
    ~DxuiTextInput() override = default;

    void  SetRect       (const RECT & rect)           { SetBounds (rect); }
    //  New text is a new start: what came before it cannot be undone into.
    virtual void  SetText      (const std::wstring & text) { m_text = text; ClampCaret(); ApplyNumberFormat(); m_undo.clear(); m_redo.clear(); m_lastEdit = EditKind::None; m_acceptedText = m_text; m_acceptedCaret = m_caret; }
    void          SetMaxLength (size_t maxLen)               { m_maxLen = maxLen; }

    //  The clipboard's text is pasted through this. Line breaks and tabs
    //  become spaces, unless SetPasteKeepsBreaks (true) was called; then they
    //  are inserted as pasted, for the owner to report, and a paste with a
    //  line break is inserted whole, whatever the maximum length.
    virtual void  PasteText           (std::wstring ins);
    void          SetPasteKeepsBreaks (bool keeps)            { m_pasteKeepsBreaks = keeps; }

    //  Selects every character, so a default value is replaced by the first
    //  keystroke.
    void  SelectAll     ()                            { m_anchor = 0; m_caret = m_text.size(); }

    //  Selects [start, end), with the caret at the end, as a rename selects a
    //  file's name without its extension.
    void  SetSelection  (size_t start, size_t end)    { m_anchor = (std::min) (start, m_text.size()); m_caret = (std::min) (end, m_text.size()); }
    void  SetFocused    (bool focused)                { m_focused = focused; if (!focused) { m_dragging = false; m_spinPressed = 0; } ResetBlink(); }

    //  Whether the window holding the field is the active one. The caret
    //  shows only while it is, so nothing blinks behind another window.
    void  SetWindowActive       (bool active)               { m_windowActive = active; ResetBlink(); }
    void  OnWindowActiveChanged (bool active) override { SetWindowActive (active); }
    void  SetEnabled            (bool enabled)                { IDxuiControl::SetEnabled (enabled); m_enabled = enabled; if (!enabled) { m_focused = false; m_hover = false; m_dragging = false; m_anchor = m_caret; } }
    void  SetTheme              (const IDxuiTheme * theme)    { m_theme = theme; }
    void  SetOnChange           (ChangeFn fn)                 { m_change = std::move (fn); }
    void  SetHwnd               (HWND hwnd)                   { m_hwnd = hwnd; }

    //  Draws the field's edge in the theme's error color, for text the
    //  host can't use.
    void  SetError (bool error)                        { m_hasError = error; }
    bool  HasError () const                            { return m_hasError; }

    //  Called when the focus moves off the field.
    void  SetOnFocusLost (std::function<void()> fn)   { m_focusLost = std::move (fn); }

    //  Called after the focus manager moves focus to or from the field.
    void  SetOnFocusChanged (FocusFn fn) { m_onFocusChanged = std::move (fn); }

    // Non-owning measurement hook (DxuiWindow::GetTextRenderer()). With it,
    // clicks place the caret under the cursor and dragging selects;
    // without it, clicking parks the caret at the end.
    void  SetTextRenderer (IDxuiTextRenderer * renderer) { m_renderer = renderer; }

    // Chromeless mode: skip the self-drawn background fill and border so a
    // host widget (e.g. DxuiSearchBox) can own the frame and draw the
    // input inside it. The text, selection, caret, and placeholder still
    // paint normally.
    void  SetChromeless (bool chromeless)             { m_chromeless = chromeless; }

    //  Draws the field as Explorer's address row draws its boxes.
    void  SetExplorerChrome (bool on)                 { m_explorerChrome = on; }

    //  The Explorer field's fill and edge at rest, in place of the theme's
    //  control fill and no edge; 0 restores each.
    void  SetRestColors     (uint32_t fill, uint32_t edge) { m_restFill = fill; m_restEdge = edge; }

    //  A glyph drawn at the field's right end, in an icon face.
    void  SetTrailingGlyph (const wchar_t * glyph, const wchar_t * face) { m_trailGlyph = glyph; m_trailFace = face; }

    //  Room at the field's right end for controls laid over it, in pixels.
    //  The text and the placeholder end short of it.
    void  SetRightInsetPx  (float px)                    { m_rightInsetPx = px; }

    //  An X left of the trailing glyph while the field holds text, which
    //  empties it, as Explorer's search box has. In the trailing glyph's face.
    void  SetClearGlyph    (const wchar_t * glyph)       { m_clearGlyph = glyph; }
    bool  IsClearHovered   () const                      { return m_clearHover; }

    //  The field lies over another control's text, as a rename in place lies
    //  over a list row, and must hide it.
    void  SetOverText   (bool overText)               { m_overText = overText; }

    // Muted prompt text drawn in place of the value while the field is
    // empty (e.g. "Search"). Empty by default.
    void                  SetPlaceholder (const std::wstring & text) { m_placeholder = text; }
    const std::wstring &  GetPlaceholder () const                     { return m_placeholder; }

    //  Fixed text ahead of what is typed, as a command prompt shows: drawn in
    //  the field, never part of the text, and out of the caret's reach.
    void  SetPrompt      (const std::wstring & text)  { m_prompt = text; }

    //  From the field's left to where the typed text starts, past the prompt,
    //  as last painted, in pixels.
    int   GetTypedTextLeftPx () const { return m_scaler.ToPx (kPadLeftDip) + (int) std::lround (m_promptPx); }
    void  SetGhostText       (const std::wstring & text)  { m_ghost = text; }

    //  Whether the placeholder is drawn in italics and the disabled color, as
    //  File Explorer's search box draws its hint. On by default.
    void  SetPlaceholderItalic (bool italic)          { m_placeholderItalic = italic; }
    void  SetFont              (const wchar_t * face, float sizeDip) { m_face = face; m_fontDip = sizeDip; }

    //  Text in groups of `groupSize` characters that `isAllowed` accepts, with
    //  `separator` between groups and at most `maxGroups` groups, such as a
    //  MAC address. Every edit drops other characters, makes letters upper
    //  case and puts the separators back, and Backspace or Delete next to a
    //  separator removes the character beyond it.
    void  SetGroupedFormat (wchar_t separator, size_t groupSize, size_t maxGroups, std::function<bool (wchar_t)> isAllowed)
    {
        m_groupSeparator = separator;
        m_groupSize      = groupSize;
        m_groupMax       = maxGroups;
        m_groupAllowed   = std::move (isAllowed);
    }

    //  A number with thousands separators. `format` returns the text with its
    //  digits grouped by `separators`, or the same text if it isn't a number.
    //  It is applied to every edit and by SetText. SetMaxLength then counts
    //  the digits alone, and Backspace or Delete next to a separator removes
    //  the digit beyond it.
    void  SetNumberFormat (std::wstring separators, std::function<std::wstring (const std::wstring &)> format)
    {
        m_numberSeparators = std::move (separators);
        m_numberFormat     = std::move (format);
    }

    //  An edit whose text `isValid` rejects is undone, so the field never
    //  shows text it rejects, such as a port number past 65535.
    void  SetValidator (std::function<bool (const std::wstring &)> isValid) { m_validator = std::move (isValid); }

    //  Up and down arrows at the field's right end, which step a whole number
    //  in [minValue, maxValue] by one, as do the Up and Down keys.
    void  SetSpinRange (int minValue, int maxValue)   { m_spin = true; m_spinMin = minValue; m_spinMax = maxValue; }

    // Double-click seam. The clock supplies milliseconds for click timing
    // (GetTickCount64 when unset); the metrics override the system
    // double-click time and SM_CXDOUBLECLK / SM_CYDOUBLECLK rectangle (a
    // zero reads the system value).
    using ClockFn = std::function<int64_t()>;

    void  SetClock              (ClockFn fn)                          { m_clock = std::move (fn); }
    void  SetDoubleClickMetrics (UINT timeMs, int widthPx, int heightPx) { m_doubleClickMs = timeMs; m_doubleClickCx = widthPx; m_doubleClickCy = heightPx; }

    const std::wstring & GetText           () const { return m_text;    }
    const std::wstring & GetGhostText      () const { return m_ghost;   }
    const RECT         & GetRect           () const { return m_boundsDip;    }
    float                GetFontDip        () const { return m_fontDip; }
    const wchar_t      * GetFace           () const;
    bool                 IsFocused         () const { return m_focused; }
    bool                 IsEnabled         () const { return m_enabled; }
    void                 ClearSelection    () { m_anchor = m_caret; ResetBlink(); }
    size_t               GetCaret          () const { return m_caret; }
    size_t               GetSelectionStart () const { return std::min (m_caret, m_anchor); }
    size_t               GetSelectionEnd   () const { return std::max (m_caret, m_anchor); }

    // The run of same-class characters containing `index` (clamped to the
    // last character): word characters, whitespace, or other punctuation.
    // Empty text yields an empty span at 0.
    static void  GetWordSpan (const std::wstring & text, size_t index, size_t & outStart, size_t & outEnd);

    bool          HitTest       (int x, int y) const;
    void          SetMouseHover (int x, int y);
    bool          OnLButtonDown (int x, int y);
    bool          OnLButtonUp   (int x, int y);

    void          OnMouseMove   (int x, int y);
    bool          OnKey         (WPARAM vk);
    virtual bool  OnChar        (wchar_t ch);

    //  The edit menu every text box has, as Windows' do: Undo, Cut, Copy,
    //  Paste, Delete and Select all, each enabled when it would do something.
    void  BuildContextMenu (std::vector<DxuiPopupMenuItem> & items);

    //  The visible text box with the caret, among a control's descendants, or
    //  null.
    static IDxuiControl *  FindFocusedIn (const IDxuiControl & control);

    void  Paint         (IDxuiPainter & painter, IDxuiTextRenderer & text) const;
    bool  IsCaretOn     () const;

    //
    //  IDxuiControl overrides — additive shims for DxuiPanel trees.
    //
    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent   & ev) override;
    bool                TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override;
    bool                QueryCommand      (DxuiStandardCommand command, bool & outEnabled) const override;
    bool                InvokeCommand     (DxuiStandardCommand command) override;
    void                OnFocusChanged    (bool focused) override;
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    std::wstring        GetAccessibleName () const override { return m_text; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::TextInput; }


protected:
    //  Undo and redo, as an edit box has them: each step the text and the
    //  selection before it. A run of typing is one step, and so is a run of
    //  Backspace or Delete, as long as the caret has not moved away from where
    //  the run left it; anything else is a step of its own.
    enum class EditKind { None, Typing, Deleting, Other };

    struct EditState
    {
        std::wstring  text;
        size_t        anchor = 0;
        size_t        caret  = 0;
    };

    void          RecordEdit      (EditKind kind);
    void          FireChange      ();
    void          ResetBlink      () const { m_blinkAnchorMs = 0; }
    virtual void  DeleteSelection ();

    //  Every key press, whichever OnKey it came through.
    virtual bool  OnKeyWithModifiers (WPARAM vk, bool shift, bool ctrl, bool alt);

    //  The text as drawn, which a masked field pads with placeholders, and
    //  the index in it of a character of the text.
    virtual std::wstring  GetDisplayText  () const             { return m_text; }
    virtual size_t        GetDisplayIndex (size_t index) const { return index; }

    //  Whether typing replaces the character at the caret. The caret is then
    //  drawn as a block over that character.
    virtual bool  IsOverstrike () const { return false; }

    static bool IsShiftKeyDown   () { return DxuiInputState::IsKeyDown (VK_SHIFT); }
    static bool IsControlKeyDown () { return DxuiInputState::IsKeyDown (VK_CONTROL); }
    static bool IsAltKeyDown     () { return DxuiInputState::IsKeyDown (VK_MENU); }

    std::wstring  m_text;
    size_t        m_caret    = 0;
    size_t        m_anchor   = 0;
    size_t        m_runCaret = 0;

private:
    void             ClampCaret      ();
    size_t           CaretFromX      (IDxuiTextRenderer & text, int xPx) const;
    float            MeasurePrompt   (IDxuiTextRenderer & text, float fontPx) const;
    size_t           GetWordBoundary (size_t from, bool forward) const;
    bool             IsInFront       () const;

    enum class CharClass
    {
        Word,
        Space,
        Punctuation,
    };

    static constexpr int  kDoubleClickCount = 2;
    static constexpr int  kTripleClickCount = 3;

    size_t GetCharIndexFromX   (IDxuiTextRenderer & text, int xPx) const;
    int    CountClick          (int x, int y);
    void   SelectWordAt        (size_t charIndex);
    void   ExtendWordSelection (size_t charIndex);

    static bool       IsWordChar         (wchar_t c) { return iswalnum (c) != 0 || c == L'_'; }
    static CharClass  GetCharClass       (wchar_t c);
    void              InsertText         (const std::wstring & ins);
    void              CopyToClipboard    () const;
    void              PasteFromClipboard ();
    void              ApplyGroupedFormat ();
    void              ApplyNumberFormat  ();
    std::wstring      RemoveSeparators   (const std::wstring & text) const;
    bool              IsNumberSeparator  (wchar_t ch)   const { return m_numberFormat && m_numberSeparators.find (ch) != std::wstring::npos; }
    bool              IsGroupSeparator   (size_t index) const { return index < m_text.size() && ((m_groupSize > 0 && m_text[index] == m_groupSeparator) || IsNumberSeparator (m_text[index])); }

    std::wstring         m_placeholder;
    std::wstring         m_prompt;
    std::wstring         m_ghost;
    mutable float        m_promptPx          = 0.0f;
    bool                 m_pasteKeepsBreaks  = false;
    size_t               m_maxLen            = 64;

    void  Restore    (std::vector<EditState> & from, std::vector<EditState> & to);

    static constexpr size_t  kMaxUndo = 100;

    std::vector<EditState>    m_undo;
    std::vector<EditState>    m_redo;
    EditKind                  m_lastEdit          = EditKind::None;
    bool                      m_focused           = false;
    bool                      m_enabled           = true;
    bool                      m_hasError          = false;
    bool                      m_hover             = false;
    bool                      m_dragging          = false;
    bool                      m_chromeless        = false;
    bool                      m_explorerChrome    = false;
    uint32_t                  m_restFill          = 0;
    uint32_t                  m_restEdge          = 0;
    const wchar_t           * m_trailGlyph        = nullptr;
    const wchar_t           * m_trailFace         = nullptr;
    const wchar_t           * m_clearGlyph        = nullptr;
    bool                      m_clearHover        = false;
    float                     m_rightInsetPx      = 0.0f;

    //  Explorer's clear X, measured at 150%: its middle 36.67 dip left of
    //  the magnifier's.
    static constexpr float  s_kClearGlyphDip      = 10.0f;
    static constexpr float  s_kClearCenterDip     = 55.0f;
    static constexpr float  s_kClearHoverInsetDip = 4.0f;

    bool   IsClearShown   () const { return m_clearGlyph != nullptr && m_trailFace != nullptr && !m_text.empty(); }
    RECT   GetClearRect   () const;
    bool   IsOverClear    (POINT pointDip) const { RECT clear = GetClearRect(); return IsClearShown() && PtInRect (&clear, pointDip) != FALSE; }
    float  GetRightPadPx  () const;

    //  Explorer's search magnifier, measured at 150%: 16 pixels of ink, its
    //  middle 18.33 dip from the box's right edge.
    static constexpr float    s_kTrailGlyphDip    = 11.0f;
    static constexpr float    s_kTrailCenterDip   = 18.33f;
    static constexpr float    s_kTrailBoxDip      = 20.0f;
    bool                      m_overText          = false;
    bool                      m_placeholderItalic = true;
    const wchar_t           * m_face              = nullptr;   // null: the theme's body face
    float                     m_fontDip           = 13.0f;
    const IDxuiTheme        * m_theme             = nullptr;
    HWND                      m_hwnd              = nullptr;
    IDxuiTextRenderer       * m_renderer          = nullptr;   // non-owning
    ChangeFn                  m_change;
    FocusFn                   m_onFocusChanged;
    std::function<void()>     m_focusLost;
    wchar_t                   m_groupSeparator    = 0;
    size_t                    m_groupSize         = 0;
    size_t                    m_groupMax          = 0;
    std::function<bool (wchar_t)> m_groupAllowed;
    std::wstring              m_numberSeparators;
    std::function<std::wstring (const std::wstring &)> m_numberFormat;
    std::function<bool (const std::wstring &)> m_validator;
    bool                      m_spin              = false;
    int                       m_spinMin           = 0;
    int                       m_spinMax           = 0;
    int                       m_spinHover         = 0;    // +1 over the up arrow, -1 over the down arrow
    int                       m_spinPressed       = 0;    // the arrow held down by the mouse or its key

    static constexpr float  s_kSpinDip      = 16.0f;
    static constexpr float  s_kSpinGlyphDip = 8.0f;

    RECT  GetSpinRect () const;
    bool  IsOverSpin  (POINT pointDip) const { RECT spin = GetSpinRect(); return m_spin && PtInRect (&spin, pointDip) != FALSE; }
    void  Step        (int delta);
    int   GetSpinPart (POINT pointDip) const;

    //  The release of the mouse button or the arrow key isn't always delivered
    //  to the field, so the pressed look follows the button's or key's state.
    bool  IsSpinHeld  () const { return m_spinPressed != 0 && (DxuiInputState::IsKeyDown (VK_LBUTTON) || DxuiInputState::IsKeyDown (m_spinPressed > 0 ? VK_UP : VK_DOWN)); }
    std::wstring              m_acceptedText;
    size_t                    m_acceptedCaret     = 0;
    DxuiDpiScaler             m_scaler;

    // Click counting and word-drag state. The word anchor is the span of the
    // double-clicked word, which a word drag always keeps selected.
    ClockFn             m_clock;
    UINT                m_doubleClickMs   = 0;
    int                 m_doubleClickCx   = 0;
    int                 m_doubleClickCy   = 0;
    int64_t             m_lastClickMs     = 0;
    POINT               m_lastClickPt     = {};
    int                 m_clickCount      = 0;
    bool                m_wordDragging    = false;
    size_t              m_wordAnchorStart = 0;
    size_t              m_wordAnchorEnd   = 0;

    // Horizontal scroll offset (pixels) for the rendered text. Paint
    // adjusts this so the caret remains inside the visible inner
    // rect; mouse hit-testing translates xPx by m_scrollPx so clicks
    // land on the character under the cursor regardless of scroll.
    // Mutable because Paint() is const but owns the auto-scroll math.
    mutable float         m_scrollPx   = 0.0f;

    // The caret's distance in pixels from the field's left edge at the
    // last paint, where the Menu key opens the edit menu.
    mutable float         m_caretLeftPx = 0.0f;

    // Caret-blink phase anchor (ms, GetTickCount64 base). Seeded on the
    // first paint after focus and reset to 0 on every edit / caret move
    // so the caret shows solid immediately after interaction. Mutable
    // because the seed-on-paint happens inside the const Paint().
    mutable int64_t       m_blinkAnchorMs = 0;
    bool                  m_windowActive  = true;
};
