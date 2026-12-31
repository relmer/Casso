#pragma once

#include "Pch.h"
#include "Core/DxuiCommand.h"
#include "Core/IDxuiControl.h"
#include "Widgets/DxuiPopupMenu.h"
#include "Widgets/DxuiShimmer.h"



class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbarIconBox
//
//  Where an entry's icon sits, in the fractional pixels the glyph is drawn
//  at: a collapsed entry centers its icon in an integer rect, so the box's
//  left edge is a half pixel as often as not, and anything drawn against it
//  has to use the same edge or land a half pixel off.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiToolbarIconBox
{
    float  x    = 0.0f;   // icon left edge
    float  top  = 0.0f;   // entry top; the icon is centered in rowH
    float  size = 0.0f;   // icon em, px
    float  rowH = 0.0f;   // entry height, px
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiToolbarCustomEntry
//
//  An entry that draws itself. The toolbar still owns its place on the
//  strip, its collapse schedule and its hover and press state; everything
//  inside its rect is the entry's. Width, layout and paint are asked for in
//  both forms, since a custom entry collapses to an icon like any other.
//
//  OnClick reports whether the click was consumed. When it returns false the
//  toolbar acts on the entry's kind, so a collapsed entry can offer a
//  drop-down of the choices its expanded form shows as segments.
//
//  The pointer hooks are optional. An entry with sub-parts that light on
//  hover overrides OnMouseMove and reports whether the pointer is over one;
//  an entry whose sub-parts take a press overrides OnLButtonDown and reports
//  that it did, which arms the entry for the OnClick that follows.
//
////////////////////////////////////////////////////////////////////////////////

class IDxuiToolbarCustomEntry
{
public:
    virtual ~IDxuiToolbarCustomEntry() = default;

    virtual int              GetWidthPx    (bool labeled, const DxuiDpiScaler & scaler, IDxuiTextRenderer * text) const = 0;

    //  The narrowest the entry can be drawn, which the strip shrinks it toward
    //  when a pinned entry would otherwise not fit. Its width by default.
    virtual int              GetMinWidthPx (bool labeled, const DxuiDpiScaler & scaler, IDxuiTextRenderer * text) const { return GetWidthPx (labeled, scaler, text); }
    virtual void             Layout        (const RECT & rc, bool labeled, const DxuiDpiScaler & scaler)                = 0;
    virtual void             Paint         (IDxuiPainter      & painter,
                                            IDxuiTextRenderer & text,
                                            const IDxuiTheme  & theme,
                                            bool                hovered,
                                            bool                pressed,
                                            bool                labeled)                                               = 0;
    virtual const wchar_t *  GetTooltipAt  (int x, int y, RECT & anchor) const                                          = 0;
    virtual bool             OnClick       (int x, int y)                                                               = 0;

    virtual bool             OnMouseMove   (int x, int y)                                                               { (void) x; (void) y; return false; }
    virtual void             OnMouseLeave  ()                                                                           {}
    virtual bool             OnLButtonDown (int x, int y)                                                               { (void) x; (void) y; return false; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar
//
//  A strip of commands: icon-plus-label buttons that are frameless until
//  hovered or pressed. When the strip runs out of room, WHOLE ENTRIES move
//  into a See more button, ONE AT A TIME FROM THE RIGHT, as File Explorer's
//  command bar does: labels never drop, the leftmost entries stay longest,
//  and no entry ever falls off the end.
//
//  Every entry shares ownership of its command and reads its label, glyph, tip,
//  checked and enabled state from it AT PAINT AND CLICK TIME. What a click
//  does is the entry's kind: a Command dispatches, a Toggle dispatches and
//  draws pressed while checked, a DropDown opens a menu of commands with
//  preview and commit sinks, a Flyout dispatches and opens a panel hosting a
//  control the application owns on dwell. A decoration paints over an
//  entry's icon without knowing what it draws; a custom entry owns
//  everything inside its rect.
//
//  Input is hand-routed by the host: it forwards mouse events to the
//  OnToolbar* handlers with client coordinates, and every keydown while a
//  menu is open, so arrowing through rows previews instead of typing into
//  whatever is behind the strip.
//
//  Colors come from IDxuiTheme. The strip fill and label ink can be
//  overridden for a host whose chrome palette the generic mapping does not
//  carry, as the menu bar's can.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiToolbar : public IDxuiControl
{
public:
    enum class Kind
    {
        Command,
        Toggle,
        DropDown,
        Flyout,
    };

    using ChoiceFn     = std::function<void (int index)>;
    using DecorationFn = std::function<void (IDxuiPainter              & painter,
                                             const IDxuiTheme          & theme,
                                             const DxuiToolbarIconBox  & icon,
                                             bool                        collapsed)>;

    struct Entry
    {
        std::shared_ptr<const DxuiCommand>   command;
        Kind                                 kind       = Kind::Command;
        int                                  group      = 0;
        DecorationFn                         decoration;
        IDxuiToolbarCustomEntry            * custom     = nullptr;

        //  Drawn in place of the command's glyph when set: an outline in the
        //  entry's ink with its accent part in the theme's accent, as File
        //  Explorer draws its command bar. Constant data; not owned.
        const DxuiVectorIcon               * vectorIcon = nullptr;

        //  Never labeled, regardless of available width, like Explorer's Back,
        //  Forward, Up and Refresh buttons. The tooltip text is unchanged.
        bool  iconOnly = false;

        //  The vector icon of an unlabeled entry is drawn over the whole
        //  button less a thin margin, for an icon of text too small to read
        //  at the glyph size.
        bool  fillsButton = false;

        //  Drawn in place of `vectorIcon` while the command is checked, for a
        //  button whose icon is different in each of two states. Constant
        //  data; not owned.
        const DxuiVectorIcon  * checkedVectorIcon = nullptr;

        //  An unlabeled entry's face drawn as lines of text, split at '\n',
        //  in `faceFont`, as large as the button allows less a thin margin.
        //  For a button whose icon is text, such as code or hex digits. The
        //  strings are constant data; not owned.
        const wchar_t  * faceText = nullptr;
        const wchar_t  * faceFont = nullptr;

        //  Sits at the strip's trailing end rather than after the entry
        //  before it, like Explorer's Details button. Trailing entries come
        //  last in the list; with no room to spare they close up normally.
        bool  trailing = false;

        //  Placed in the middle of the strip, between the leading entries and
        //  the trailing ones. In a narrow strip it is offset from the center
        //  for a group gap on each side. At most one entry.
        bool  centered = false;

        //  Lives in the See more menu whatever the room, never on the strip,
        //  as Explorer keeps its rarer commands there.
        bool  seeMoreOnly = false;

        //  Never moves into See more. Custom entries shrink toward their
        //  minimum widths to make room for it instead.
        bool  pinned = false;

        //  A new entry: a shimmer sweeps across it now and then until the
        //  host clears it with SetSparkles, and across See more while the
        //  entry is in there.
        bool  sparkles = false;

        //  With label collapse on, the order labels are dropped in as the
        //  strip narrows: lowest first. With a negative priority the label is drawn
        //  at every width.
        int   labelPriority = 0;

        //  The order entries move into See more as the strip narrows: lowest
        //  first, the rightmost first among equals.
        int   overflowPriority = 0;
    };

    DxuiToolbar  ();
    ~DxuiToolbar () override;

    void  SetEntries       (std::vector<Entry> entries);

    //  Every toolbar ends its leading entries in a See more button: entries
    //  that no longer fit move into its menu from the right as the strip
    //  narrows and come back as it widens, and entries marked seeMoreOnly
    //  are always there. The button shows only when its menu has something
    //  in it. This replaces the button's glyph, tip and icon; call it before
    //  SetEntries.
    void  EnableSeeMore    (const wchar_t * glyph, const wchar_t * tip, const DxuiVectorIcon * icon = nullptr);
    bool  IsInSeeMore      (int commandId) const;

    //  Rows the host adds to the See more menu each time it opens, between the
    //  entries that no longer fit and those marked seeMoreOnly.
    void  SetSeeMoreRows   (std::function<std::vector<DxuiPopupMenuItem>()> rows) { m_seeMoreRows = std::move (rows); }

    //  The id on the See more button's command.
    static constexpr int  kSeeMoreId = -2;
    void  SetIconFace      (const wchar_t * face)        { m_iconFace = face; }

    //  A Private Use Area character drawn in a label as this icon rather than
    //  from the icon face. The icon must outlive the toolbar.
    void  SetInlineIcon    (wchar_t ch, const DxuiVectorIcon * icon)    { m_inlineIcons[ch] = icon; }
    void  SetIconDip       (float dip)                   { m_iconDip = dip; }

    //  Whether a drop-down that shows an icon also shows the chevron that
    //  says it opens a menu. One without an icon always shows it. File
    //  Explorer draws it on both, so a toolbar following Explorer sets this;
    //  the emulator's own chrome does not.
    void  SetChevronOnIcons (bool on)                    { m_chevronOnIcons = on; }

    //  Whether drop-downs draw a chevron at all. A status bar, where every
    //  cell opens a picker, turns them off.
    void  SetChevrons       (bool on)                    { m_chevrons = on; }

    //  Whether a line divides one group of buttons from the next, as File
    //  Explorer's command bar has. Off for the emulator's own chrome.
    void  SetGroupSeparators (bool on)                   { m_groupSeparators = on; }

    //  The space inside a button around what it shows, and the size of its
    //  label as a share of the system's chrome font. The emulator's chrome
    //  keeps the defaults; a bar following File Explorer widens the one and
    //  shrinks the other to Explorer's measure.
    void  SetButtonPadDip   (float dip)                  { m_buttonPadDip = dip; }
    void  SetLabeledLeadDip (float dip)                  { m_labeledLeadDip = dip; }   // a labeled button's pad before its icon; the button pad when unset
    void  SetContentDropDip (float dip)                  { m_contentDropDip = dip; }   // moves the buttons down within the bar
    void  SetChevronGapDip  (float dip)                  { m_chevronGapDip = dip; }   // a drop-down's label to its chevron
    void  SetIconGapDip     (float dip)                  { m_iconGapDip    = dip; }   // a button's icon to its label
    void  SetLabelScale     (float scale)                { m_labelScale   = scale; }

    //  The two icon fonts for the glyphs in UnicodeSymbols.h. They use the same
    //  code points; Windows 11 uses Fluent for its own chrome, which draws some
    //  glyphs differently (Refresh most visibly) and is not in Windows 10.
    static constexpr const wchar_t *  kMdl2IconFace   = L"Segoe MDL2 Assets";
    static constexpr const wchar_t *  kFluentIconFace = L"Segoe Fluent Icons";
    void  SetTextRenderer  (IDxuiTextRenderer * text)    { m_textRenderer = text; }
    void  SetStripColors   (uint32_t stripArgb, uint32_t textArgb);
    void  ClearStripColors ()                            { m_stripColorsSet = false; }

    //  The line along the bottom edge; zero, the default, is the theme's
    //  content edge.
    void  SetEdgeColor     (uint32_t edgeArgb)           { m_edgeOverride = edgeArgb; }

    //  The line along the bottom edge is 1 dip rounded, never less than a
    //  pixel: 2 at 150%, as Explorer draws its own.
    static int  GetEdgePx (const DxuiDpiScaler & scaler) { return (std::max) (1, (int) std::lround (scaler.ToPxf (1.0f))); }

    //  The strip's padding at each end; the default is kBarPadXDp.
    void  SetBarPadDp      (int barPadDp)                { m_barPadDp = barPadDp; }

    //  The space between groups; the default is kGroupGapDp.
    void  SetGroupGapDp    (int groupGapDp)              { m_groupGapDp = groupGapDp; }

    //  The labels' font size; zero, the default, is the chrome font.
    void  SetLabelFontDip  (float fontDip)               { m_labelFontDip = fontDip; }

    //  With label collapse on, a strip too wide drops labels in priority
    //  order, then closes its group gaps to the tight gap, before any entry
    //  moves into See more. Off by default: every label is drawn and entries
    //  move into See more from the right.
    void  SetLabelCollapse   (bool on)                   { m_labelCollapse = on; }
    void  SetTightGroupGapDp (int groupGapDp)            { m_tightGroupGapDp = groupGapDp; }

    //  The strip's thickness; the default is kBandDp.
    void  SetBandDp          (int bandDp)                { m_bandDp = bandDp; }

    //  Drop-downs, See more and the flyout open above the strip, for a bar
    //  along the bottom of a window.
    void  SetOpensAbove      (bool above)                { m_opensAbove = above; }

    //  Decides which entries still fit on the strip at this width and
    //  returns the band thickness (dp) the strip needs. Call BEFORE docking
    //  the chrome bands.
    int   PlanForWidth      (int clientWidthPx, const DxuiDpiScaler & scaler);
    int   GetPlannedWidthPx () const                    { return GetTotalWidthPx(); }
    int   GetBandDp         () const;
    bool  IsLabeled         (int commandId) const;
    bool  TryGetEntryRect   (int commandId, RECT & outRect) const;

    //  Changes the icon an entry draws, as Explorer's View button shows the
    //  current view's.
    void  SetEntryVectorIcon (int commandId, const DxuiVectorIcon * icon);

    //  The span between the last leading entry and the first trailing one, a
    //  group gap from each, for a host control such as an address bar. Empty
    //  when there is no room.
    RECT  GetFreeRect      () const                      { return m_freeRect; }

    //  Marks an entry new, or clears it. Returns whether it changed.
    bool  SetSparkles (int commandId, bool sparkles);

    //  Advances the sparkle to `nowMs`. True while a sweep runs and on the
    //  frame after it ends, when the strip needs painting again. Off when
    //  `animate` is false.
    bool  TickSparkle (int64_t nowMs, bool animate);

    //  How long the idle loop may sleep before the next sweep; nothing when
    //  no entry sparkles.
    std::optional<int64_t>  GetMsUntilSparkle (int64_t nowMs) const;

    //  Explorer's command bar look: a button shows only a faint fill on hover
    //  and press, with no border, and its text dims while pressed. Its menus
    //  leave the mouse with the window, so the bar keeps its hover and tips
    //  while one is open; the host closes an open menu with CloseMenu on a
    //  press anywhere else.
    void  SetFlatStyle (bool flat) { m_flat = flat; m_dropdown.SetGrabsCapture (!flat); m_dropdown.SetCompactRows (flat); }
    void  CloseMenu    ()          { m_dropdown.Hide(); }

    void  Layout           (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint            (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse          (const DxuiMouseEvent & ev) override;

    //  Host-forwarded pointer input, client coordinates. True when consumed.
    bool             OnToolbarMouseMove   (int x, int y);
    void             OnToolbarMouseLeave  ();
    void             ClearHover           ();
    bool             OnToolbarLButtonDown (int x, int y);
    bool             OnToolbarLButtonUp   (int x, int y);
    const wchar_t *  GetTooltipAt         (int x, int y, RECT & anchor) const;
    bool             HitTest              (int x, int y) const;

    //  Call these before acting on a press, a drag or the wheel: the open
    //  flyout is drawn over the host's content. A press in progress on the
    //  hosted control counts wherever the pointer is. OnToolbarWheel forwards
    //  to the hosted control and returns true anywhere between the entry and
    //  the panel.
    bool             IsPointOnFlyout      (int x, int y) const;
    bool             OnToolbarWheel       (int x, int y, float notches);

    //  Keyboard access. The host's focus ring hands the strip a focused entry
    //  index (-1 for none) and every keydown while the strip owns the
    //  keyboard, which is while a menu is open or a flyout was opened by
    //  keyboard. ActivateFocused is Enter on the focused entry: a Command
    //  dispatches, a DropDown opens its list, a Flyout opens its panel and
    //  gives the hosted control focus, so arrows reach it; Escape closes the
    //  panel and leaves the entry focused.
    int   GetEntryCount    () const                      { return (int) m_slots.size(); }

    //  The command at a strip position, See more's included, and whether the
    //  entry there is on the strip rather than in See more's menu.
    int   GetEntryCommandId (int index) const            { return (index >= 0 && index < (int) m_slots.size() && m_slots[(size_t) index].entry.command != nullptr) ? m_slots[(size_t) index].entry.command->id : 0; }
    bool  IsEntryShown      (int index) const            { return index >= 0 && index < (int) m_slots.size() && !m_slots[(size_t) index].hidden; }
    void  SetFocusIndex     (int index);
    int   GetFocusIndex     () const                      { return m_focusIndex; }
    void  ActivateFocused   ();
    bool  IsMenuOpen        () const;
    bool  IsPopupOpen       () const                      { return IsMenuOpen() || m_flyoutOpen; }
    bool  OwnsKeyboard      () const;
    bool  HandleKey         (WPARAM vk);

    //  A drop-down's rows are commands too, typically with `isChecked`
    //  reading the application's current choice. Preview fires as the
    //  highlight moves and persists nothing; commit fires once on selection;
    //  a dismissal replays preview with the row the menu opened on, which is
    //  the snap-back.
    void  SetDropDownItems (int commandId, std::vector<DxuiPopupMenuItem> items);

    //  Changes an entry's label priority; returns whether it changed, in
    //  which case the caller lays the strip out again.
    bool  SetLabelPriority (int commandId, int priority);

    //  Changes an entry's See more priority; returns whether it changed.
    bool  SetOverflowPriority (int commandId, int priority);

    // Where a click that dismissed a drop-down landed, in screen pixels, so
    // the owner can act on it. See DxuiPopupHost::Params::onClickOutside.
    void  SetDropDownClickOutsideFn (std::function<void (POINT screenPx)> fn)
              { m_onDropDownClickOutside = std::move (fn); }
    void  SetDropDownSinks (int commandId, ChoiceFn preview, ChoiceFn commit);

    //  A flyout opens on dwell over its entry and closes when the pointer
    //  leaves the union of entry and panel, unless a press on the hosted
    //  control is in progress. The control is laid out inside the panel's
    //  padding and painted after everything on the strip.
    void  SetFlyoutControl (int commandId, IDxuiControl * control, SIZE panelDp);
    bool  IsFlyoutOpen     (int commandId) const;

    void  SetPopupHost      (DxuiHwndSource * host);
    void  SetHostClientRect (const RECT & clientRect)    { m_hostClient = clientRect; }

    //  The drop-down's reopen guard runs on this clock; a test injects one
    //  so the close window is crossed by arithmetic rather than by sleeping.
    void  SetClock          (DxuiPopupMenu::ClockFn fn)  { m_dropdown.SetClock (std::move (fn)); }

private:
    static constexpr int       kBarPadXDp        = 10;   // strip left/right padding
    static constexpr int       kBtnPadXDp        = 10;   // inside a button, around content
    static constexpr int       kBtnMarginYDp     = 5;    // button top/bottom inset in the strip
    static constexpr int       kBtnGapDp         = 4;    // between buttons in a group
    static constexpr int       kGroupGapDp       = 18;   // between button groups
    static constexpr int       kIconGapDp        = 7;    // icon-to-label gap
    static constexpr int       kBandDp           = 42;   // strip thickness
    static constexpr int       kFlyoutPadDp      = 8;
    static constexpr int       kFlyoutDropDp     = 2;    // gap under the bar
    static constexpr float     kIconDip          = 15.0f;
    static constexpr float     kFillMarginDip    = 2.0f;   // around an icon that fills its button
    static constexpr float     kFaceReferencePx  = 100.0f; // face text is measured at this size, then scaled

    //  Face text's font when the entry doesn't set one: monospaced, as code and
    //  hex are.
    static constexpr const wchar_t *  kFaceFont = L"Consolas";
    static constexpr float     kFallbackFontDip  = 13.0f;  // size the char estimate was taken at
    static constexpr float     kFallbackCharPx   = 7.5f;
    static constexpr uint32_t  kDisabledInkAlpha = 0x60000000u;

    //  The chrome font: one size for the strip's labels, the menu bar's
    //  titles and every dropdown, read from the Windows menu settings. A
    //  toolbar label in a font its OWN picker did not use is the mismatch
    //  this avoids -- the pickers are popup menus and paint in that font.
    float  GetChromeFontPx () const { return (m_labelFontDip > 0.0f) ? m_scaler.ToPxf (m_labelFontDip) : m_metrics.fontPx * m_labelScale; }
    int    GetButtonPadPx  () const { return (int) std::lround (m_scaler.ToPxf (m_buttonPadDip)); }
    int    GetLeadPadPx    (bool labeled) const { return (labeled && m_labeledLeadDip >= 0.0f) ? (int) std::lround (m_scaler.ToPxf (m_labeledLeadDip)) : GetButtonPadPx(); }
    void   RefreshMetrics  ();

    //  Runtime state the strip keeps per entry.
    struct Slot
    {
        Entry  entry;
        RECT   rc          = {};
        bool   hovered     = false;
        bool   pressed     = false;
        bool   labeled     = true;
        bool   planLabeled = true;    // the width plan keeps the label
        bool   hidden      = false;   // in the See more menu rather than on the strip
        int    shrinkPx    = 0;       // a custom entry's width less this, to fit a pinned entry
    };

    struct Picker
    {
        std::vector<DxuiPopupMenuItem>  items;
        ChoiceFn                        preview;
        ChoiceFn                        commit;
        int                             openedOn  = -1;
        bool                            previewed = false;
    };

    static bool          IsPointInRect  (const RECT & rc, int x, int y);
    static std::wstring  GetButtonText  (const DxuiCommand & cmd);

    //  A label is drawn a run at a time: text in the UI face, and Private Use
    //  Area characters in the icon face.
    static bool    IsIconGlyph  (wchar_t ch) { return ch >= 0xE000 && ch <= 0xF8FF; }
    static size_t  GetRunLength (const std::wstring & label, size_t start);

    //  An entry without a glyph is its label alone: it spends no room on an
    //  icon, never collapses to one, and as a drop-down shows a chevron. An
    //  icon its decoration draws is a glyph too.
    static bool  HasGlyph (const Slot & slot) { return slot.entry.vectorIcon != nullptr || slot.entry.faceText != nullptr || static_cast<bool> (slot.entry.decoration) ||
                                                       (slot.entry.command != nullptr && slot.entry.command->glyph != nullptr && slot.entry.command->glyph[0] != 0); }

    //  Whether the plan draws the entry's label: an entry without a glyph is
    //  always labeled, an icon-only one never.
    static bool  IsSlotLabeled (const Slot & slot) { return !slot.entry.iconOnly && (slot.planLabeled || !HasGlyph (slot)); }

    static constexpr int    kChevronDp      = 8;
    static constexpr float  kChevronFontDip = 6.67f;   // its glyph: 8 pixels of ink at 150%, as File Explorer's

    //  How much of the label's ink the chevron takes: File Explorer draws its
    //  chevron #B7B7B7 beside a #FFFFFF label, which is this share.
    static constexpr uint32_t  kChevronAlphaPercent = 72;

    static constexpr int  kFocusRingGapDp = 2;   // from an entry to its focus ring

    //  How far a group separator stops short of the bar's top and bottom.
    static constexpr float  kSeparatorTopDip    = 8.0f;
    static constexpr float  kSeparatorBottomDip = 7.0f;

    void  PaintGroupSeparators (IDxuiPainter & painter, const IDxuiTheme & theme);

    std::wstring            GetFittedButtonText  (const DxuiCommand & cmd, IDxuiTextRenderer * text, float fontPx) const;
    const Slot            * FindSlot             (int commandId) const;
    Slot                  * FindSlot             (int commandId);
    int                     MeasureLabelPx       (const wchar_t * text, float fontPx) const;
    int                     MeasureRunPx         (const std::wstring & run, bool isIcon, float fontPx) const;
    const DxuiVectorIcon  * FindInlineIcon       (const std::wstring & run) const;
    void                    PaintLabel           (IDxuiTextRenderer & text, const std::wstring & label, float left, float top, float width, float height, uint32_t ink, float fontPx) const;
    int                     GetEntryWidthPx      (const Slot & slot, bool labeled) const;
    int                     GetTotalWidthPx      () const;
    int                     GetGroupGapPx        () const;
    void                    PlanLabels           (int clientWidthPx);
    RECT                    GetFlyoutKeepAliveRc () const;
    void                    LayoutFlyout         ();
    void                    PlaceTrailingEntries (int rightPx);
    void                    PlaceCenteredEntry   ();
    void                    OpenFlyout           (bool byKeyboard);
    void                    CloseFlyout          ();
    void                    OpenDropDown         (int commandId);
    void                    OpenSeeMore          ();
    void                    PlanSeeMore          (int clientWidthPx);
    void                    ShrinkCustomEntries  (int clientWidthPx);
    int                     GetCustomRoomPx      (const Slot & slot) const;

    std::function<void (POINT)>  m_onDropDownClickOutside;
    void          WireDropDown         ();
    void          ForwardToFlyout      (DxuiMouseEventKind kind, DxuiMouseButton button, int x, int y, bool & handled);

    void  PaintSlot      (Slot & slot, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  PaintEntryIcon (const Slot & slot, IDxuiTextRenderer & text, const DxuiToolbarIconBox & icon, uint32_t ink, uint32_t accent);
    bool  IsSparkling    (const Slot & slot) const;
    bool  HasSparkle     () const;
    void  PaintFaceText  (const Slot & slot, IDxuiTextRenderer & text, float left, float top, float width, float height, uint32_t ink);
    void  PaintFlyout    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);


    std::vector<Slot>      m_slots;
    std::map<int, Picker>  m_pickers;
    std::function<std::vector<DxuiPopupMenuItem>()>  m_seeMoreRows;
    DxuiPopupMenu          m_dropdown;
    int                    m_openPicker  = -1;
    bool                   m_flat        = false;

    //  WinUI's TextFillColorSecondary alphas, on dark ink and on light.
    static constexpr uint32_t  kPressedInkAlphaDark  = 0xC5000000u;
    static constexpr uint32_t  kPressedInkAlphaLight = 0x9E000000u;

    IDxuiControl           * m_flyoutControl  = nullptr;
    SIZE                     m_flyoutPanelDp  = {};
    int                      m_flyoutId       = -1;
    bool                     m_flyoutOpen     = false;
    bool                     m_flyoutKeyboard = false;   // opened by Enter: the pointer cannot close it
    bool                     m_flyoutPressed  = false;
    RECT                     m_flyoutRc       = {};
    int                      m_focusIndex     = -1;
    mutable std::wstring     m_tipText;                  // backs the pointer GetTooltipAt returns

    IDxuiTextRenderer             * m_textRenderer    = nullptr;
    const wchar_t                 * m_iconFace        = kMdl2IconFace;

    std::map<wchar_t, const DxuiVectorIcon *>    m_inlineIcons;
    float                                        m_iconDip         = kIconDip;
    bool                                         m_chevronOnIcons  = false;
    bool                                         m_chevrons        = true;
    bool                                         m_groupSeparators = false;
    float                                        m_buttonPadDip    = (float) kBtnPadXDp;
    float                                        m_labeledLeadDip  = -1.0f;
    float                                        m_contentDropDip  = 0.0f;
    float                                        m_chevronGapDip   = (float) kIconGapDp;
    float                                        m_iconGapDip      = (float) kIconGapDp;
    float                                        m_labelScale      = 1.0f;
    RECT                                         m_barRect         = {};
    RECT                                         m_freeRect        = {};
    RECT                                         m_hostClient      = {};
    DxuiDpiScaler                                m_scaler;
    DxuiMenuMetrics                              m_metrics;
    std::shared_ptr<DxuiCommand>                 m_seeMore;
    const DxuiVectorIcon                       * m_seeMoreIcon     = nullptr;

    //  The sparkle: when it started, the running sweep's progress, and where
    //  that sweep's glints sit.
    static constexpr int64_t  kSparkleFirstMs  = 2000;   // the update indicator's schedule
    static constexpr int64_t  kSparklePeriodMs = 8000;

    int64_t                         m_sparkleStartMs  = -1;
    std::optional<float>            m_sparkleSweep;
    DxuiSweepGlints                 m_sparkleGlints   = DxuiShimmer::MakeEvenSweepGlints();
    uint32_t                        m_sparkleSeed     = 0x2545F491u;   // a linear congruential sequence for the glints

    bool      m_stripColorsSet      = false;
    uint32_t  m_stripOverride       = 0;
    uint32_t  m_textOverride        = 0;
    uint32_t  m_edgeOverride        = 0;
    int       m_groupGapDp          = kGroupGapDp;
    int       m_barPadDp            = kBarPadXDp;
    bool      m_overflowed          = false;
    float     m_labelFontDip        = 0.0f;
    bool      m_labelCollapse       = false;
    int       m_tightGroupGapDp     = -1;      // none
    bool      m_tight               = false;   // the plan closed the group gaps
    int       m_bandDp              = kBandDp;
    bool      m_opensAbove          = false;
};
