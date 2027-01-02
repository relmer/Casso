#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Core/DxuiSystemSettings.h"
#include "Widgets/DxuiScrollbar.h"

struct DxuiIconImage;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView
//
//  Two-level expandable list of nodes. Each `Node` carries a label,
//  an optional `capabilityFlag` (drives the checkbox interaction
//  model), a checked state, an explicit enabled flag, and an
//  optional `lockReason` string that the surrounding tooltip surface
//  renders on hover for platform-locked rows.
//
//  CapabilityFlag rendering rules (FR-004 .. FR-008):
//
//      capabilityFlag      checkbox visible?  interactive?     visual
// -----------------  --------------
//      Optional            yes                yes              normal
//      Required            yes                no  (checked)    gray checkbox
//      PlatformLocked      yes                no  (checked)    gray + tooltip on
//                                                              hover with
//                                                              lockReason text
//
//  Keyboard contract on the focused tree:
//      Up   / Down  -> move highlight to prev / next visible row
//      Right        -> expand current row (if collapsible)
//      Left         -> collapse current row, or move to its parent when it
//                      is already collapsed or has no children
//      Space / Enter -> toggle current row's checkbox (if interactive)
//
//  A NAVIGATION TREE is the same control with the checkboxes hidden: rows are
//  addressed by a stable id rather than a label, children can be supplied on
//  first expand by a provider, and moving the highlight reports a selection.
//  Every one of those is off by default, so a checklist tree built before them
//  behaves exactly as it did.
//
////////////////////////////////////////////////////////////////////////////////

enum class DxuiTreeCapabilityFlag
{
    Optional,        // user-toggleable
    Required,        // always on, checkbox shown disabled-checked
    PlatformLocked,  // always on + locked, hovering surfaces lockReason
};


struct DxuiTreeNode
{
    std::wstring               id;                              // stable identity; unique per tree
    std::wstring               label;
    std::wstring               lockReason;
    DxuiTreeCapabilityFlag     capabilityFlag = DxuiTreeCapabilityFlag::Optional;
    bool                       checked        = false;
    bool                       expanded       = true;
    bool                       childrenLoaded = true;           // false: ask the provider on first expand
    bool                       dimmed         = false;          // drawn in the muted color
    bool                       dividerAbove   = false;          // a divider row separates it from the row before
    bool                       pinned         = false;          // a pin at the row's right, as on Explorer's Quick access
    std::vector<DxuiTreeNode>  children;

    //  Drawn before the label, as Explorer draws a folder's; none draws none.
    std::shared_ptr<const DxuiIconImage>  icon;

    //  The icon drawn at half opacity, as Explorer draws a hidden item's.
    bool                       iconGhosted    = false;

    //  A red badge on the icon, for an item that cannot be opened.
    bool                       iconBroken     = false;

    //  The theme's amber warning mark on the icon, for an item that opens
    //  but has a problem, with the cause in the item's tip.
    bool                       iconWarning    = false;

    //  A pulsing dot on the icon, for an item with a transfer running.
    bool                       iconActivity   = false;

    //  A count at the row's right, for new items in it. Zero for none.
    int                        countBadge     = 0;

    //  A glyph of an icon font drawn in the icon's place, in the row's text
    //  color; empty for none.
    std::wstring               iconGlyph;

    //  Drawn in the muted text color, as a group heading is.
    bool                       secondary      = false;

    //  A status dot at the row's right edge. The number is the tree's dot
    //  color function's input; zero for no dot.
    int                        statusDot      = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView
//
//  Items in several levels, one label each, with an optional icon and check
//  box, such as Casso Explorer's folders.
//
//  Use it for a hierarchy with no columns. For rows with columns use
//  DxuiListView: groups for one level of headings, tree rows for more, or for
//  a parent row with values in the columns. docs/dxui-controls.md lists the
//  other controls.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiTreeView : public IDxuiControl
{
public:
    using ToggleFn        = std::function<void (const std::wstring & label, bool checked)>;
    using ChildProviderFn = std::function<std::vector<DxuiTreeNode> (const std::wstring & id)>;
    using SelectFn        = std::function<void (const std::wstring & id)>;
    using ExpandFn        = std::function<void (const std::wstring & id, bool expanded)>;
    using DotColorFn      = std::function<uint32_t (int statusDot, const IDxuiTheme & theme)>;
    using ContextMenuFn   = std::function<std::vector<DxuiPopupMenuItem> (const std::wstring & id)>;
    using CanDragFn       = std::function<bool (const std::wstring & id)>;
    using DropOnFn        = std::function<std::wstring (const std::wstring & draggedId, const std::wstring & overId)>;
    using DropFn          = std::function<void (const std::wstring & draggedId, const std::wstring & targetId)>;
    using ClockFn         = std::function<int64_t ()>;

    void  SetShowCheckboxes (bool show)          { m_showCheckboxes = show; }
    void  SetChildProvider  (ChildProviderFn fn) { m_childProvider  = std::move (fn); }
    void  SetOnSelect       (SelectFn fn)        { m_onSelect       = std::move (fn); }
    void  SetOnExpand       (ExpandFn fn)        { m_onExpand       = std::move (fn); }

    //  The color of a row's status dot, from the node's statusDot and the
    //  theme at paint time.
    void  SetDotColorFn     (DotColorFn fn)      { m_dotColorFn     = std::move (fn); }

    //  The rows of a node's context menu. With it set, a right-press selects
    //  the row under it, and the window opens the node's menu on the release,
    //  and for the Menu key and Shift+F10 at the selected row's label.
    void  SetOnContextMenu  (ContextMenuFn fn)   { m_contextMenu    = std::move (fn); }

    //  Where the Menu key or Shift+F10 opens a menu: the bottom left of the
    //  selected node's label, scrolled into view. False with nothing
    //  selected.
    bool  GetKeyboardMenuPoint (POINT & outAt);

    //  Rows can be dragged onto other rows. `canDrag` returns whether a row
    //  can be picked up; `dropOn` returns the id of the row a drop over a
    //  row lands on, which can be that row or another, such as its parent,
    //  or empty for none; `drop` moves it. During a drag a copy of the row
    //  follows the pointer, the row and its children are dimmed, and the row
    //  it would land on is drawn as a drop row. After a drop the rows slide
    //  to their new places; Escape, or a drop on nothing, slides the copy
    //  back to its row.
    void  SetDragHandlers (CanDragFn canDrag, DropOnFn dropOn, DropFn drop);
    bool  IsDragging      () const { return m_drag.isDragging; }
    void  CancelDrag      ();

    //  Several rows can be selected at a time, of the ones `canMark` returns
    //  true for. Ctrl+click adds or removes a row without moving the
    //  highlight, and Shift+click, Shift+Up, and Shift+Down select from the
    //  last row clicked to the new one. A click on a row selects only that
    //  one. A drag of one of the rows is a drag of all of them.
    void  SetCanMark (CanDragFn canMark) { m_canMark = std::move (canMark); }

    //  The rows an action on the node applies to: every selected row, top to
    //  bottom, when the node is one of several, and otherwise the node.
    std::vector<std::wstring>  GetMarkedWith (const std::wstring & id) const;

    //  The rows slide from where they are drawn now to the places the next
    //  change of the nodes puts them, as they do after a drop. Call it just
    //  before a change that moves rows. Slides run only while animations are
    //  enabled, which follows the Windows setting. With SetHwnd, the window
    //  is repainted each frame until they end. SetAnimationsEnabled and
    //  SetClock are for tests.
    void  BeginRowSlides       ();
    bool  IsSliding            () const;
    void  SetHwnd              (HWND hwnd);
    void  SetClock             (ClockFn fn) { m_clock = std::move (fn); }
    void  SetAnimationsEnabled (bool on)    { m_animationsEnabled = on; }

    //  How far a row has slid from its place at this moment, in pixels; zero
    //  for a row that isn't sliding. For tests.
    POINT  GetSlideOffset (int flatRow) const;

    //  A Ctrl+click on a row's label calls this instead of selecting the row.
    void  SetOnCtrlClick    (SelectFn fn)        { m_onCtrlClick    = std::move (fn); }

    //  A row wider than the tree scrolls it sideways; without the bar, the
    //  row is cut off at the tree's edge instead.
    void  SetHorizontalScrollEnabled (bool enabled) { m_hScrollEnabled = enabled; }

    //  The rows' font size; zero restores the default.
    void  SetFontDip (float dip) { m_fontDip = (dip > 0.0f) ? dip : s_kDefaultFontDip; }

    bool  IsShowingCheckboxes () const { return m_showCheckboxes; }

    //  Whether a row can open: it has children, or has not been asked yet.
    static bool  CanExpand (const DxuiTreeNode & node) { return !node.children.empty() || !node.childrenLoaded; }

    //  Draws the expand chevron centered on (cx, cy): right when collapsed,
    //  down when expanded. A list that draws tree rows uses it too.
    static void  PaintChevron (IDxuiPainter & painter, float cx, float cy, float boxPx, float thick, bool isExpanded, uint32_t argb);

    //  Opens or closes the row, fetching its children first when they have
    //  not been. Returns whether anything changed.
    bool  SetRowExpanded (int flatRow, bool expanded);

    //  Moves the highlight and reports the selection.
    void  SelectRow (int flatRow);

    //  Moves the highlight and scrolls to it without reporting a selection.
    void  HighlightRow (int flatRow) { ClearMarks (flatRow); m_highlight = flatRow; EnsureRowVisible (flatRow); }

    //  Merge fresh nodes into those already there, keeping what is open, the
    //  highlight and what is on screen. ReplaceChildren returns false when no
    //  row shows the node.
    bool  ReplaceChildren (const std::wstring & id, std::vector<DxuiTreeNode> children);
    void  ReplaceRoots    (std::vector<DxuiTreeNode> roots);

    //  Changes the ids of nodes, such as when the folder a node is for was
    //  renamed. What is open, the highlight and the rows on screen are the
    //  same after it. `map` returns each node's new id, or an empty one to
    //  remove the node.
    using MapIdFn = std::function<std::wstring (const std::wstring & id)>;
    void  MapIds          (const MapIdFn & map);

    int                   FindRowById      (const std::wstring & id) const;
    std::wstring          GetHighlightedId () const;
    const DxuiTreeNode *  FindNodeById     (const std::wstring & id) const;
    int                   GetParentRow     (int flatRow) const;

    // One nesting step, unless SetIndentDip changes it. The settings pages
    // indent a child setting's label by the same amount, so it reads as nested
    // the way a child row here does.
    static constexpr int  kIndentDip = 18;

    DxuiTreeView() { m_focusable = true; }
    ~DxuiTreeView() override;

    void  SetRect          (const RECT & rect) { SetBounds (rect); }
    void  SetRowHeight     (int px) { m_rowHeightPx = px; }
    void  SetActivityPulse (float pulse) { m_activityPulse = pulse; }   // 0 to 1, the brightness of iconActivity's dot

    //  True while a scrollbar thumb drag is in progress, even with the pointer
    //  outside the tree. The host routes mouse input to the widget that started
    //  the drag until the button is released, as Win32 capture does, so
    //  dragging into the adjacent pane keeps scrolling this tree.
    bool  IsInteracting () const { return m_vertScroll.IsDragging() || m_horzScroll.IsDragging(); }

    //  Whether a point is on a scrollbar, and the hover that widens it.
    bool  IsOverScrollbar   (POINT pt) const override { return IsOverVertBar (pt) || IsOverHorzBar (pt); }
    bool  SetScrollbarHover (POINT pt)                { return ((int) m_vertScroll.SetHover (IsOverVertBar (pt), pt) | (int) m_horzScroll.SetHover (IsOverHorzBar (pt), pt)) != 0; }
    bool  TickScrollbars    (int64_t nowMs)           { return ((int) m_vertScroll.Tick (nowMs) | (int) m_horzScroll.Tick (nowMs)) != 0; }

    //  Explorer's navigation pane, measured at 120 dpi: forty pixels a row.
    static constexpr int    s_kRowHeightDip     = 32;
    static constexpr float  s_kDefaultFontDip   = 13.0f;
    static constexpr int    s_kIconDip          = 16;
    static constexpr int    s_kIconGapDip       = 6;
    static constexpr int    s_kLabelTipPadDip   = 4;    // a clipped name's tip starts this far before the icon

    //  How opaque a ghosted icon is: Explorer's hidden items, measured.
    static constexpr float  s_kGhostedIconAlpha = 0.5f;

    //  Explorer's Quick access pin, measured at 150%: about 10.5 DIPs, its
    //  right edge 7 DIPs in from the pane's, and dimmer than the muted ink.
    static constexpr float  s_kPinDip           = 10.5f;
    static constexpr float  s_kPinAlpha         = 0.72f;
    static constexpr float  s_kPinRightDip      = 7.0f;

    //  A status dot's right edge, in from the row's, and a glyph's size as a
    //  fraction of its box.
    static constexpr float  s_kDotRightDip      = 14.0f;
    static constexpr float  s_kGlyphEm          = 0.95f;
    void  SetNodes     (std::vector<DxuiTreeNode> nodes) { m_nodes = std::move (nodes); RebuildFlatRows(); }
    void  SetEnabled   (bool enabled) { IDxuiControl::SetEnabled (enabled); m_enabled = enabled; }
    void  SetFocused   (bool focused) { m_focused = focused; }
    void  SetOnToggle  (ToggleFn fn) { m_toggle = std::move (fn); }

    //  How far each level sits in from its parent.
    void  SetIndentDip (int dip) { m_indentDip = dip; m_indentPx = m_scaler.ToPx (dip); }

    //  How far the icon sits past the twisty, and the label past the icon.
    void  SetIconLeadDip (float dip) { m_iconLeadDip = dip; }
    void  SetIconGapDip  (float dip) { m_iconGapDip  = dip; }

    //  Room between the tree's left edge and its top level.
    void  SetLeftPadDip  (float dip) { m_leftPadDip  = dip; }
    int   GetLeftPadPx   () const    { return (int) std::lround (m_scaler.ToPxf (m_leftPadDip)); }

    const std::vector<DxuiTreeNode>  & GetNodes        () const { return m_nodes; }
    int                                GetHighlight    () const { return m_highlight; }
    int                                GetRowHeight    () const { return m_rowHeightPx; }
    int                                GetVisibleCount () const { return (int) m_flatRows.size(); }
    int                                GetHoverRow     () const { return m_hoverRow; }

    //  The row a drag would drop onto, drawn as a selected row other than the
    //  keyboard's; -1 for none.
    void                          SetDropRow      (int row) { m_dropRow = row; }
    int                           GetDropRow      () const  { return m_dropRow; }
    void                          SetHoverRow     (int row)  { m_hoverRow = row; }
    bool                          IsEnabled       () const { return m_enabled; }
    bool                          IsFocused       () const { return m_focused; }

    // Returns the path-stack indices used to address the highlight
    // node within the nested tree. Empty if highlight is invalid.
    std::vector<int>      GetPath          (int flatIndex) const;
    bool                  IsInteractive    (int flatIndex) const;
    const DxuiTreeNode  * GetNodeAt        (int flatIndex) const;
    DxuiTreeNode        * GetNodeAtMutable (int flatIndex);

    // HitTestRow maps (x, y) to a row, or -1 past the last one. Within a
    // row, HitTestTwisty finds the twisty, and HitTestToggle the checkbox
    // or the label after it, as far as the label last painted.
    int   HitTestRow      (int x, int y) const;
    bool  HitTestTwisty   (int x, int y, int flatRow) const;
    bool  HitTestToggle   (int x, int y, int flatRow) const;

    void  SetMouseHover   (int x, int y);

    //  A row whose label runs past the pane's edge: the box from just before
    //  its icon to the label's end, in client pixels. False when the whole
    //  label shows, or before the tree has painted.
    bool  GetClippedLabelRect (int flatRow, RECT & outRect) const;

    //  Where the row's label text is drawn, past its icon, in client pixels.
    //  False for a row scrolled out of view, or before the tree has painted.
    bool  GetLabelTextRect    (int flatRow, RECT & outRect) const;

    //  The row's icon and label as the row draws them, the box's top-left at
    //  the origin; and the fill behind them, opaque.
    void      PaintLabel   (int flatRow, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;
    uint32_t  GetLabelFill (int flatRow, const IDxuiTheme & theme) const;    bool  OnLButtonDown   (int x, int y);
    bool      OnLButtonUp  (int x, int y, bool ctrl = false, bool shift = false);
    bool      OnKey        (WPARAM vk, bool shift = false);

    //  Scrolling. The tree scrolls by whole rows, so the first row drawn is
    //  the unit the scrollbar and the wheel both move.
    int   GetTopRow          () const  { return m_topRow; }
    void  SetTopRow          (int row);
    void  ScrollRows         (int delta)  { SetTopRow (m_topRow + delta); }
    void  EnsureRowVisible   (int flatRow);
    int   GetRowCap          () const;
    int   GetMaxTopRow       () const;
    bool  IsScrollbarVisible () const;

    //  Horizontal scrolling, as in Explorer's navigation pane when nesting is
    //  wider than the pane: in pixels, over the widest row. Paint measures
    //  that width; a test with no renderer sets it.
    int   GetLeftPx              () const { return m_leftPx; }
    void  SetLeftPx              (int px);
    int   GetMaxLeftPx           () const;
    bool  IsHorzScrollbarVisible () const;
    void  SetRowsExtentPx        (int px) { m_rowsExtentPx = px; SetLeftPx (m_leftPx); }

    //
    //  IDxuiControl overrides — additive shims for DxuiPanel trees.
    //
    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                TryGetHoverState  (uint64_t & outState) const override { outState = (uint64_t) (int64_t) m_hoverRow; return true; }

    //  Windows' scrollbar menu when the point is on one of the bars, in the
    //  coordinates OnMouse takes; empty elsewhere. Its rows scroll the view.
    std::vector<DxuiPopupMenuItem>  GetScrollbarMenu  (POINT pt);
    bool                            ShowScrollbarMenu (HWND hwnd, POINT pt) override { return DxuiScrollbar::ShowMenu (hwnd, pt, GetScrollbarMenu (pt)); }
    bool                            OnKey             (const DxuiKeyEvent   & ev) override;
    bool                            TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override;
    LPCWSTR                         GetCursorForPoint (POINT clientPx) const override;
    void                            OnFocusChanged    (bool focused) override { SetFocused (focused); }
    DxuiAccessibleRole              GetAccessibleRole () const override { return DxuiAccessibleRole::TreeView; }

    // Force the flat-rows cache to repopulate. Public so tests can
    // mutate node state via NodeAtMutable then re-flatten.
    void  RebuildFlatRows ();

private:
    void  ApplyScaler (const DxuiDpiScaler & scaler)
    {
        m_scaler      = scaler;
        m_rowHeightPx = m_scaler.ToPx (s_kRowHeightDip);
        m_indentPx    = m_scaler.ToPx (m_indentDip);
        m_checkboxPx  = m_scaler.ToPx (16);
        m_twistyPx    = m_scaler.ToPx (16);
    }

    //  A drag: the row pressed and where, then, once the pointer moves far
    //  enough, the row picked up, where in it the pointer took it, and where
    //  the pointer is.
    struct DragState
    {
        std::wstring  armedId;
        POINT         pressPx    = {};
        std::wstring  id;
        POINT         grabPx     = {};
        POINT         pointPx    = {};
        bool          isDragging = false;
    };


    static constexpr int    s_kSlideMs          = 160;     // a row's slide to its new place, as a tab's
    static constexpr int    s_kSlideFrameMs     = 16;
    static constexpr float  s_kLiftedAlpha      = 0.45f;   // the dragged row and its children, left behind
    static constexpr float  s_kDragCopyAlpha    = 0.8f;    // the copy under the pointer

    static void CALLBACK  OnSlideTimer (HWND hwnd, UINT msg, UINT_PTR id, DWORD timeMs);

    bool     HandleDragMouse (const DxuiMouseEvent & ev);
    void     EndDrag         (bool isDropped);
    POINT    GetRowOrigin    (int flatRow) const;
    bool     IsLifted        (int flatRow) const;
    bool     IsUnder         (int flatRow, const std::wstring & id) const;
    int64_t  GetNowMs        () const;
    void     StartSlideTimer ();

    //  The selection of several rows. The anchor is the row a range starts at.
    bool  CanMark    (int flatRow) const;
    bool  IsMarked   (int flatRow) const;
    void  ToggleMark (int flatRow);
    void  MarkTo     (int flatRow);
    void  ClearMarks (int anchorRow);

    struct FlatRow
    {
        std::vector<int>  pathStack;   // indices into m_nodes children
        int               depth   = 0;
        bool              divider = false;   // a line between sections, with no node
    };


    //  A row's label as it was last measured, and its width, so a paint
    //  measures only the labels that changed.
    struct LabelWidth
    {
        std::wstring  label;
        float         width    = 0.0f;
        bool          measured = false;
    };


    //  The rows the view tracks, by the ids of the nodes on them.
    struct RowIds
    {
        std::vector<std::wstring>  highlight;   // the node, then its ancestors
        std::wstring               top;
        std::wstring               hover;
        std::wstring               pressed;
        std::wstring               lastClick;
    };


    void          FlattenRecursive (const DxuiTreeNode & node, std::vector<int> & path, int depth);
    RowIds        GetRowIds        () const;
    void          RestoreRowIds    (const RowIds & ids);
    std::wstring  GetRowId         (int flatRow) const;

    static void  MapNodeIds   (std::vector<DxuiTreeNode> & nodes, const MapIdFn & map);
    static void  MergeNodes   (std::vector<DxuiTreeNode> & current, std::vector<DxuiTreeNode> fresh);
    void         ToggleRow    (int flatRow);
    int          SkipDividers (int flatRow, int step) const;

    //  Whether a row draws an icon: a bitmap or a glyph.
    static bool  HasIcon (const DxuiTreeNode & node) { return node.icon || !node.iconGlyph.empty(); }

    static const DxuiTreeNode *  FindNodeRecursive (const std::vector<DxuiTreeNode> & nodes, const std::wstring & id);

    //  Where the label starts, which moves left when checkboxes are hidden.
    int   GetCheckboxWidthPx () const { return m_showCheckboxes ? m_checkboxPx : 0; }

    //  The rows' own width: the widget's, less the scrollbar when it shows.
    int   GetContentWidthPx   () const;
    int   GetScrollbarWidthPx () const { return m_scaler.ToPx (s_kScrollbarWidthDip); }

    //  The rows' own height: the widget's, less the bottom scrollbar when it
    //  shows.
    int   GetContentHeightPx () const;

    //  Sets the scrollbars' range, page and position.
    void  SyncVertScroll () const;
    void  SyncHorzScroll () const;

    bool  IsOverVertBar (POINT pt) const { return IsScrollbarVisible()     && m_vertScroll.HitTest (pt.x, pt.y); }
    bool  IsOverHorzBar (POINT pt) const { return IsHorzScrollbarVisible() && m_horzScroll.HitTest (pt.x, pt.y); }

    static constexpr int  s_kScrollbarWidthDip = 10;
    static constexpr int  s_kWheelRows         = 3;
    static constexpr int  s_kHorzStepDip       = 24;

    bool                       m_showCheckboxes = true;
    bool                       m_hScrollEnabled = true;
    float                      m_activityPulse  = 1.0f;
    float                      m_fontDip        = s_kDefaultFontDip;
    ChildProviderFn            m_childProvider;
    SelectFn                   m_onSelect;
    ExpandFn                   m_onExpand;
    DotColorFn                 m_dotColorFn;
    SelectFn                   m_onCtrlClick;
    ContextMenuFn              m_contextMenu;
    std::wstring               m_openWhenFilled;   // asked open before its children were read
    int                        m_rowHeightPx    = 22;
    int                        m_indentDip      = kIndentDip;
    int                        m_indentPx       = kIndentDip;
    int                        m_checkboxPx     = 16;
    int                        m_twistyPx       = 16;
    float                      m_iconLeadDip    = 4.0f;
    float                      m_iconGapDip     = (float) s_kIconGapDip;
    float                      m_leftPadDip     = 0.0f;
    int                        m_highlight      = -1;
    int                        m_hoverRow       = -1;
    int                        m_dropRow        = -1;
    int                        m_pressedRow     = -1;
    int                        m_preClickRow    = -1;
    int                        m_lastClickRow   = -1;
    ULONGLONG                  m_lastClickMs    = 0;
    bool                       m_enabled        = true;
    bool                       m_focused        = false;
    std::vector<DxuiTreeNode>  m_nodes;
    std::vector<FlatRow>       m_flatRows;

    //  Each row's node id, by id, set when the rows are flattened. A row found
    //  here is checked against its node before it is returned.
    std::unordered_map<std::wstring, int>  m_rowById;

    ToggleFn                   m_toggle;
    DxuiDpiScaler              m_scaler;
    int                        m_topRow         = 0;
    int                        m_leftPx         = 0;
    int                        m_rowsExtentPx   = 0;
    float                      m_wheelRows      = 0.0f;   // a touchpad's part notches, until they make a row
    float                      m_wheelPx        = 0.0f;   // the same, sideways
    std::vector<POINT>         m_labelSpans;              // per flat row: icon start, label end, unscrolled
    std::vector<LabelWidth>    m_labelWidths;             // per flat row
    float                      m_labelFontDip   = 0.0f;   // the font size m_labelWidths was measured at
    mutable DxuiScrollbar      m_vertScroll;
    mutable DxuiScrollbar      m_horzScroll;

    CanDragFn                         m_canMark;
    std::unordered_set<std::wstring>  m_marked;   // the ids of the selected rows, when several are
    std::wstring                      m_markAnchor;

    CanDragFn                  m_canDrag;
    DropOnFn                   m_dropOn;
    DropFn                     m_drop;
    DragState                  m_drag;

    //  Where each row was drawn when the slides began, by node id, and when
    //  they began.
    std::unordered_map<std::wstring, POINT>  m_slideFrom;
    int64_t                                  m_slideStartMs = 0;

    bool                       m_animationsEnabled = DxuiSystemSettings::Instance().AreAnimationsEnabled();
    HWND                       m_hwnd              = nullptr;
    ClockFn                    m_clock;
};
