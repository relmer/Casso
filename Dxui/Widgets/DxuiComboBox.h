#pragma once

#include "Pch.h"
#include "Core/DxuiEvents.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiTextElide.h"


class DxuiHwndSource;
class DxuiPopupHost;
class IDxuiTheme;






class DxuiComboBox : public IDxuiControl
{
public:
    using SelectFn = std::function<void (int index)>;

    DxuiComboBox() { m_focusable = true; }

    //  Where the closed box's text starts, past its left edge.
    static constexpr int  kTextInsetDip = 8;
    ~DxuiComboBox() override = default;

    void  SetRect     (const RECT & rect) { SetBounds (rect); }
    void  SetItems    (const std::vector<std::wstring> & items);

    // An optional Segoe MDL2 Assets glyph drawn before each item, index for
    // index with the items; an empty string, or an item past the end, has
    // none. SetItems clears them, so set them after the items.
    void  SetItemGlyphs (const std::vector<std::wstring> & glyphs);

    // Whether each item can be chosen, index for index with the items; an
    // item past the end can. A disabled item is listed in the disabled text
    // color, the keyboard passes over it and a click on it chooses nothing.
    // SetItems clears the flags, so set them after the items.
    void  SetItemsEnabled (const std::vector<bool> & enabled);
    bool  IsItemEnabled   (int index) const;

    // Optional commentary drawn under each item in the open list, smaller and
    // muted, wrapped at the list's width, index for index with the items; an
    // empty string, or an item past the end, is drawn without it. A row is as
    // tall as its commentary wraps. SetItems clears them, so set them after
    // the items.
    void  SetItemDescriptions (const std::vector<std::wstring> & descriptions);

    // Whether each item is a heading that divides the list, index for index
    // with the items: drawn as a section label under a separator rule, never
    // highlighted or chosen, and passed over by the keyboard. SetItems clears
    // them, so set them after the items.
    void  SetItemHeadings (const std::vector<bool> & headings);
    bool  IsItemHeading   (int index) const;

    // How the closed box fits a selected item too long for it: None, the
    // default, draws it whole and lets it run under the arrow; Middle keeps
    // both ends, so the end of a long label stays visible.
    void       SetElide  (DxuiElide mode) { m_elide = mode; }
    DxuiElide  GetElide  () const         { return m_elide; }

    // A quiet box reads as plain text: its frame, fill and arrow are drawn
    // only while it has the focus or is open. The pointer over it doesn't
    // draw them. The text is in the same place either way.
    void  SetQuiet (bool isQuiet) { m_isQuiet = isQuiet; }
    bool  IsQuiet  () const       { return m_isQuiet; }

    // Whether Down opens a closed box, as it does by default. With it off, a
    // closed box leaves Up and Down for its host, and Enter, Space, F4 and
    // Alt+Down open it.
    void  SetArrowsOpen (bool arrowsOpen) { m_arrowsOpen = arrowsOpen; }

    // Room kept free after the closed box's text, before the arrow, for a
    // control the host places there. A long item is cut short before it.
    void  SetTrailingReserveDip (int dip) { m_trailingReserveDip = dip; }

    // Where the closed box's text ends, in pixels, as drawn: cut short when
    // it doesn't fit. Measured with `text`.
    float GetTextRightPx (IDxuiTextRenderer & text) const;

    // The closed box's width, in pixels, at which a text `textPx` wide is
    // drawn whole: the insets, the arrow when it is drawn, and the trailing
    // reserve. The same arithmetic cuts the text short in Paint.
    int   GetWidthForTextPx (float textPx, bool withArrow) const;

    // The closed box's width, in pixels, at which its longest item is drawn
    // whole beside the arrow, measured without a renderer for a layout pass.
    int   GetWidthForItemsPx () const;

    // The width of one text in the box's face and size, in pixels, measured
    // without a renderer.
    float MeasureTextPx      (const std::wstring & text) const;

    // The width in pixels the closed box needs to show its longest item
    // whole beside the arrow, measured with `text`.
    float  GetFitWidthPx        (IDxuiTextRenderer & text) const;

    // The open list's width in pixels: the box's, or wider to show its
    // longest item whole when the rows are plain text.
    int    GetPopupWidthPx      () const;
    void   SetSelected          (int index);

    // Italic hint text in the closed box while nothing is chosen. It is not
    // an item, so it can't be chosen, and SetSelected (-1) clears the choice.
    void   SetPlaceholder       (std::wstring placeholder) { m_placeholder = std::move (placeholder); }
    void   SetEnabled           (bool enabled) { IDxuiControl::SetEnabled (enabled); m_enabled = enabled; if (!enabled) { m_hover = false; m_armed = false; if (m_open) { Close(); } } }
    void   SetFocused           (bool focused) { m_focused = focused; if (!focused && m_open) { Close(); } }
    bool   IsFocused            () const { return m_focused; }
    void   SetSelect            (SelectFn select) { m_select = std::move (select); }
    void   SetOnHighlightChange (SelectFn fn) { m_highlightChange = std::move (fn); }

    // Called as the list opens, before it is drawn, so a list of things that
    // come and go, as the PC's COM ports do, can be read again.
    void   SetOnOpen            (std::function<void()> fn) { m_onOpen = std::move (fn); }

    // Called when the box takes or loses the focus, by Tab or a click.
    void          SetOnFocusChanged (std::function<void (bool focused)> fn) { m_onFocusChanged = std::move (fn); }
    void          Open              ();
    void          Close             ();
    bool          IsOpen            () const { return m_open; }
    int           GetHighlightIndex () const { return m_highlight; }
    int           GetSelectedIndex  () const { return m_selected; }
    const RECT  & GetRect           () const { return m_boundsDip; }

    // What the open menu covers of THIS window, in GetRect()'s space. Empty
    // when closed, and empty when the menu is a real popup window too -- that
    // covers the desktop, not the frame underneath it. Callers that paint
    // over the window (a 3D pass after the panel tree) use this to stay out
    // from under the menu.
    RECT                               GetInWindowMenuRect () const;
    const std::vector<std::wstring>  & GetItems            () const { return m_items; }

    // Most rows the open list shows at once. A longer list scrolls, by the
    // wheel or by moving the highlight past an edge, so a device reporting
    // 128 buttons does not throw a list off the bottom of the screen.
    static constexpr int  kMaxVisibleRows = 12;

    // The most rows the open list shows; 0 shows every row. Either way, a
    // popup list is no taller than its monitor's work area allows.
    void  SetMaxVisibleRows (int rows) { m_maxVisibleRows = rows; }

    int   GetVisibleRowCount () const;
    int   GetMonitorFitRows  () const;
    int   GetScrollTop       () const { return m_scrollTop; }
    void  ScrollBy           (int rows);
    bool  HitTest            (int x, int y) const;
    int   HitTestItem        (int x, int y) const;
    bool  IsEnabled          () const { return m_enabled; }
    void  SetMouseHover      (int x, int y);
    bool  OnLButtonDown      (int x, int y);
    bool  OnLButtonUp        (int x, int y);
    bool  HandleKey          (WPARAM vk);
    void  Paint              (IDxuiPainter & painter, IDxuiTextRenderer & text) const;
    void  PaintBase          (IDxuiPainter & painter, IDxuiTextRenderer & text) const;
    void  PaintMenu          (IDxuiPainter & painter, IDxuiTextRenderer & text) const;

    //
    //  IDxuiControl overrides ? additive shims for DxuiPanel trees.
    //  IDxuiControl::Paint invokes the existing Paint(painter, text)
    //  which renders PaintBase plus PaintMenu in z-slot. Legacy
    //  consumers that need the menu painted last across siblings
    //  keep calling PaintBase / PaintMenu directly.
    //
    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent   & ev) override;
    void                OnFocusChanged    (bool focused) override { SetFocused (focused); if (m_onFocusChanged) { m_onFocusChanged (focused); } }
    std::wstring        GetAccessibleName () const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Dropdown; }

    //
    //  Opt-in popup hosting. When a host is supplied the dropdown
    //  acquires a DxuiPopupHost from the host's pool on Open() and
    //  releases it on Close(), so the menu portion renders into a
    //  top-level WS_POPUP HWND that is not clipped by the owner
    //  client area (FR-054 / FR-061; satisfies SC-008). Existing
    //  callers that leave the host unset retain the legacy in-
    //  panel rendering path (PaintMenu).
    //
    //  Switching the host (or clearing it via nullptr) while the
    //  dropdown is open closes the menu first so the active pooled
    //  popup is released back to the OLD host. Without this, an
    //  open dropdown whose host is about to be destroyed would leak
    //  the popup AND keep a dangling m_activePopup pointer that
    //  blocks the next Open() from acquiring a fresh popup.
    //
    void  SetPopupHost   (DxuiHwndSource * host)
    {
        if (host != m_popupHost && m_open)
        {
            Close();
        }

        m_popupHost = host;
    }

    DxuiHwndSource  * GetPopupHost   () const { return m_popupHost; }
    DxuiPopupHost   * GetActivePopup () const { return m_activePopup; }

    //
    //  Supplies the active theme so every paint path derives its colors
    //  from IDxuiTheme tokens: the themed IDxuiControl override sets it
    //  automatically, but pages that paint the box and menu separately via
    //  PaintBase / PaintMenu (for cross-widget z-order) must call this
    //  first. The pointer is also read by the popup's RenderPopupMenu hook.
    //
    void  SetTheme       (const IDxuiTheme * theme) const;

private:
    static bool  IsPointInRect (const RECT & rect, int x, int y);

    struct ResolvedColors
    {
        uint32_t  boxIdle;
        uint32_t  boxHover;
        uint32_t  boxPressed;
        uint32_t  boxDisabled;
        uint32_t  menu;
        uint32_t  menuHover;
        uint32_t  text;
        uint32_t  textDisabled;
        uint32_t  edge;
        uint32_t  edgeDisabled;
        uint32_t  focus;
        uint32_t  textMuted;        // an item's commentary
        uint32_t  heading;          // a heading row's label
        uint32_t  separator;        // the rule above a heading row
    };

    //  A row of the open list, in pixels from the top of the first visible row.
    struct RowSpan
    {
        int  top    = 0;
        int  height = 0;
    };

    void            Commit          (int index);

    bool            IsItemChoosable (int index) const { return IsItemEnabled (index) && !IsItemHeading (index); }
    bool            HasRichRows     () const          { return !m_descriptions.empty() || !m_headings.empty(); }
    void            MeasureRows     ();
    int             GetRowHeightDip (int index) const;
    RowSpan         GetRowSpan      (int index) const;
    int             GetRowAtPx      (int yPx) const;
    int             GetMenuHeightPx () const;
    void            PaintRow        (IDxuiTextRenderer & text, int index, const RECT & row, float fontPx, const ResolvedColors & c) const;

    int    StepHighlight          (int from, int step) const;
    void   EnsureHighlightVisible ();
    void   RenderPopupMenu        (IDxuiPainter & painter, IDxuiTextRenderer & text) const;
    float  GetGlyphIndent         (float fontPx) const;
    void   PaintItemGlyph         (IDxuiTextRenderer & text, int index, float x, float top, float height, uint32_t color, float fontPx) const;

    //  An item's text, its tab-separated parts each starting where that part
    //  starts in every item, so the parts line up as columns.
    void            DrawItemText    (IDxuiTextRenderer & text, const std::wstring & item, float x, float top, float width, float height, uint32_t color, float fontPx) const;
    float           GetColumnStarts (IDxuiTextRenderer & text, float fontPx, std::vector<float> & outStarts) const;
    std::wstring    GetClosedLabel  (IDxuiTextRenderer & text, float fontPx, float & outWidth) const;
    void            OnPopupMove     (POINT localPx);
    void            OnPopupClick    (POINT localPx);
    ResolvedColors  ResolveColors   () const;

    std::vector<std::wstring>   m_items;
    std::vector<std::wstring>   m_glyphs;
    std::vector<bool>           m_itemsEnabled;
    std::vector<std::wstring>   m_descriptions;
    std::vector<bool>           m_headings;
    std::vector<int>            m_rowHeightsDip;   // each row's, as measured when the list opened
    DxuiElide                   m_elide              = DxuiElide::None;
    mutable float               m_fitWidthPx         = -1.0f;    // GetFitWidthPx as of the last paint, or -1 to measure again
    bool                        m_isQuiet            = false;
    bool                        m_arrowsOpen         = true;
    int                         m_trailingReserveDip = 0;
    SelectFn                    m_select;
    SelectFn                    m_highlightChange;
    std::function<void (bool)>  m_onFocusChanged;
    std::function<void()>       m_onOpen;
    bool                         m_open            = false;
    bool                         m_armed           = false;
    bool                         m_hover           = false;
    int                          m_highlight       = -1;
    int                          m_selected        = -1;
    std::wstring                 m_placeholder;
    int                          m_scrollTop       = 0;
    int                          m_maxVisibleRows  = kMaxVisibleRows;
    int                          m_fitRows         = 0;    // the rows the monitor has room for; 0 before the list opens
    DxuiDpiScaler                m_scaler;
    bool                         m_enabled         = true;
    bool                         m_focused         = false;
    DxuiHwndSource             * m_popupHost       = nullptr;
    DxuiPopupHost              * m_activePopup     = nullptr;
    DxuiWheelNotches             m_wheel;
    mutable bool                 m_hasThemeColors  = false;
    mutable ResolvedColors       m_themeColors     = {};
};
