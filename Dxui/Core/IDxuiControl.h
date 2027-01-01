#pragma once

#include "Pch.h"
#include "Core/DxuiDpiScaler.h"
#include "Core/DxuiStandardCommand.h"

struct DxuiMouseEvent;
struct DxuiKeyEvent;
struct DxuiTip;





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiControl
//
//  Unified control interface. Every Dxui widget, panel, and chrome
//  primitive ultimately derives from this. The base supplies storage
//  and concrete accessors for the universal bits (bounds, visibility,
//  enabled, focusable, parent, tab index); subclasses override the
//  pure-virtual layout / paint / input hooks.
//
//  Visibility uses Collapsed-only semantics (FR-011): a hidden control
//  takes zero layout space and the parent relayouts.
//
//  All public sizes / positions are DIPs; identifiers use the `Dip`
//  suffix. All public string accessors return `std::wstring`. Every
//  public method is called on the UI thread (FR-083).
//
////////////////////////////////////////////////////////////////////////////////



class IDxuiPainter;
class IDxuiTextRenderer;
class IDxuiTheme;
class IDxuiControl;
class IDxuiLayout;
struct DxuiPopupMenuItem;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFrameRequest
//
//  Requests for a frame, for a window that draws only when something
//  changes. A Tick that moved an animation calls NoteNow. A Paint whose
//  content changes at a known time, such as a blinking caret, calls NoteAt
//  with that time on the GetTickCount64 clock. The window calls Take around
//  its Tick and around its Paint for the earliest time noted. UI thread
//  only.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiFrameRequest
{
public:
    static constexpr int64_t  kNever = INT64_MAX;

    static void     NoteNow ()              { s_dueMs = 0; }
    static void     NoteAt  (int64_t atMs)  { s_dueMs = (std::min) (s_dueMs, atMs); }
    static int64_t  Take    ()              { int64_t  dueMs = s_dueMs; s_dueMs = kNever; return dueMs; }

private:
    static inline int64_t  s_dueMs = kNever;
};



enum class DxuiHitTestKind
{
    None,
    Client,
    Caption,
    SystemMenu,         // the window's icon: a click opens the system menu, a double-click closes the window
    MinButton,
    MaxButton,
    CloseButton,
    ResizeEdgeLeft,
    ResizeEdgeRight,
    ResizeEdgeTop,
    ResizeEdgeBottom,
    ResizeCornerTL,
    ResizeCornerTR,
    ResizeCornerBL,
    ResizeCornerBR,
};



enum class DxuiAccessibleRole
{
    Generic,
    Button,
    Checkbox,
    Radio,
    Slider,
    Dropdown,
    TextInput,
    TabStrip,
    Label,
    ListView,
    TreeView,
    Panel,
    Dialog,
    CaptionBar,
    Viewport,
    Custom,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiContextMenuRequest
//
//  A right-click at a point, or the Menu key or Shift+F10 on the control
//  with the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiContextMenuRequest
{
    POINT  pointPx    = {};      // the right-click, in client pixels
    bool   isKeyboard = false;   // the Menu key or Shift+F10
};





class IDxuiControl
{
public:
    virtual ~IDxuiControl() = default;

    static constexpr int  kTabIndexGeometry = -1;
    static constexpr int  kTabIndexExcluded = -2;

    virtual void  Layout          (const RECT          & boundsDip,
                                   const DxuiDpiScaler & scaler)                = 0;
    virtual void  Paint           (IDxuiPainter        & painter,
                                   IDxuiTextRenderer   & text,
                                   const IDxuiTheme    & theme)                 = 0;

    // The panel holding the control calls this after every child has painted,
    // outside the control's child clip, for chrome that must lie over its
    // neighbors, such as a dock site's pane frames and drop targets. A
    // container that paints its own children does not run it.
    virtual void  PaintAfterSiblings (IDxuiPainter        & painter,
                                      IDxuiTextRenderer   & text,
                                      const IDxuiTheme    & theme)              { (void) painter; (void) text; (void) theme; }

    virtual bool  OnMouse         (const DxuiMouseEvent & ev)                   { (void) ev; return false; }
    virtual bool  OnKey           (const DxuiKeyEvent   & ev)                   { (void) ev; return false; }
    virtual bool  OnChar          (wchar_t ch)                                 { (void) ch; return false; }

    // Win32 system-cursor id (IDC_*, e.g. IDC_SIZEWE over a column-resize
    // divider) for a client-space point, or nullptr for "no preference"
    // (host uses the default arrow). Panels fan this to children like
    // OnMouse; the host queries the tree on WM_SETCURSOR.
    virtual LPCWSTR  GetCursorForPoint  (POINT clientPx) const                       { (void) clientPx; return nullptr; }

    virtual void  OnFocusChanged  (bool focused)                                { (void) focused; }

    // A key that the focused control under this one didn't use. Returns true
    // when it is used here. The dialog key routing offers the key to each
    // ancestor of the focused control in turn, nearest first.
    virtual bool  OnDescendantKey (const DxuiKeyEvent & ev)                     { (void) ev; return false; }

    // Focus arrived by a Tab walk, forward or backward. A control with stops
    // INSIDE it (a hex view's two columns, say) starts at the first when Tab
    // brought focus in and at the last when Shift+Tab did, so walking the
    // window in reverse runs its insides in reverse too. Controls with no
    // internal stops ignore it; OnFocusChanged still fires either way.
    virtual void  OnFocusEntered  (bool forward)                                { (void) forward; }

    // The window holding the control gained or lost the focus. A text field
    // shows its caret only while its window has it.
    virtual void  OnWindowActiveChanged (bool active)                           { (void) active; }

    // The standard commands (Copy, Select all and the rest), whose behavior
    // depends on the focused control. A control that handles one implements
    // both: QueryCommand returns whether the control handles the command and,
    // if so, whether it is available now; InvokeCommand runs it and returns
    // true. Both return false by default, and DxuiCommandRouter then tries the
    // containing control. A menu row and its accelerator both go through these
    // methods, so their behavior is always the same.
    virtual bool  QueryCommand  (DxuiStandardCommand command, bool & outEnabled) const
    {
        (void) command;
        (void) outEnabled;
        return false;
    }

    virtual bool  InvokeCommand (DxuiStandardCommand command)
    {
        (void) command;
        return false;
    }

    virtual void  OnThemeChanged  ()                                            {}
    virtual void  Tick            (int64_t nowMs)                               { (void) nowMs; }

    virtual DxuiHitTestKind  ClassifyHit  (POINT clientDip) const               { (void) clientDip; return DxuiHitTestKind::Client; }

    //  Whether a point is on one of the control's scrollbars. The window lets
    //  a scrollbar at its edge keep the pointer instead of its resize edge.
    //  The point is in client pixels, as the control's mouse events are.
    virtual bool  IsOverScrollbar (POINT clientDip) const                       { (void) clientDip; return false; }

    //  A value that differs whenever the control draws its hover differently,
    //  so a host can skip the repaint for a move that changed nothing. False
    //  for a control without one; every move over it is repainted.
    virtual bool  TryGetHoverState (uint64_t & outState) const                 { (void) outState; return false; }

    //  Opens Windows' scrollbar menu over the window when the point, in
    //  client pixels, is on one of the control's scrollbars. Returns whether
    //  it was.
    virtual bool  ShowScrollbarMenu (HWND hwnd, POINT clientPx)                { (void) hwnd; (void) clientPx; return false; }

    //  The rows of the control's context menu, and where it opens in client
    //  pixels. A right-click asks the control under it; the Menu key and
    //  Shift+F10 ask the control with the keyboard, which opens the menu
    //  under what it acts on. Returns false for no menu.
    virtual bool  TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
    {
        (void) request;
        (void) outItems;
        (void) outAt;
        return false;
    }

    // True when this container hides its children at a client point, as a
    // scrolled page does past its viewport. A press there must not reach or
    // focus a child that is laid out under it but not drawn.
    virtual bool  IsPointClipped  (POINT clientPx) const                        { (void) clientPx; return false; }

    // True for a container whose focusable descendants Tab visits together,
    // in their own order, at the container's place in the tab order. A
    // scrolled list lays rows out past its viewport, where their bounds would
    // otherwise sort them among the controls below it.
    virtual bool  IsTabGroup      () const                                      { return false; }

    // Where a tab group sorts in the tab order: what it shows of its
    // descendants, which for a container laid out past its viewport is the
    // viewport rather than its bounds.
    virtual RECT  GetTabGroupPlace () const                                     { return GetBounds(); }

    // A control that sorts in the tab order where another does, just ahead of
    // it: a pane's bar control, which lies above the pane's list and would
    // otherwise sort by its bounds among the controls of the panes beside.
    virtual const IDxuiControl *  GetTabAnchor () const                         { return nullptr; }

    // Scrolls a scrolling container just far enough to show a descendant the
    // keyboard just focused. Nothing for a container that does not scroll.
    virtual void  RevealDescendant (const IDxuiControl & descendant)            { (void) descendant; }

    //  Whether the control is under a point, in the pixels of its mouse
    //  events. Only the front control under the pointer has its tip
    //  displayed, so a control it covers doesn't, as in Windows, where the
    //  window under the pointer is found first and only its tools count. By
    //  default a visible control is under every point of its bounds. A
    //  container is under the points of its children, and under the rest of
    //  its bounds only while it has tip text or a tip function.
    virtual bool  IsHitAt         (POINT pointPx) const;

    //  The tip under a point, in the pixels of the control's mouse events,
    //  with its anchor in the same pixels, for the control the hit test
    //  found. By default it is the tip function's (SetTipFn), or else the
    //  control's tip text (SetTip) over its bounds. A control whose parts have
    //  tips, such as a toolbar's buttons or a list's cells, overrides it. A
    //  container's tip is the tip of its front child under the point, or else
    //  the container's tip text or function.
    virtual bool  TryGetTip       (POINT pointPx, DxuiTip & tip) const;

    //  The part of the control the keyboard is on, in the pixels of its
    //  mouse events, whose tip is the one hovering there opens; empty for
    //  none. By default it is the bounds of a control with tip text, and
    //  empty for a tip function, whose tip depends on the point. A control
    //  with parts, such as a toolbar's buttons, returns the focused part.
    virtual RECT  GetKeyboardPartRect () const                                  { return m_tip.empty() ? RECT {} : GetBounds(); }

    //  True for a control whose mouse events, cursor and tip points are
    //  relative to the control's top-left rather than to the client area,
    //  as a list view's are. A container translates the point for it.
    virtual bool  UsesLocalPoints () const                                      { return false; }

    const std::wstring &  GetTip () const                                       { return m_tip; }
    void                  SetTip (const std::wstring & tip)                     { m_tip = tip; }

    //  A tip that depends on what the control draws at the point, as a map's
    //  cell or a list row's symbol does, the way a Win32 tool's text comes
    //  from TTN_GETDISPINFO. The point and the anchor are in client pixels,
    //  whatever pixels the control's events are in. Called only once the hit
    //  test has found this control, never to look for a tip.
    using TipFn = std::function<bool (POINT clientPx, DxuiTip & tip)>;
    void                  SetTipFn (TipFn fn)                                   { m_tipFn = std::move (fn); }

    virtual std::wstring        GetAccessibleName () const                        { return L""; }
    virtual DxuiAccessibleRole  GetAccessibleRole () const                        { return DxuiAccessibleRole::Generic; }

    RECT  GetBounds    () const                                                  { return m_boundsDip; }
    void  SetBounds    (RECT boundsDip);

    bool  IsVisible    () const                                                  { return m_visible; }
    void  SetVisible   (bool visible);

    bool  IsEnabled    () const                                                  { return m_enabled; }
    void  SetEnabled   (bool enabled);

    bool  IsFocusable  () const                                                  { return m_focusable; }
    void  SetFocusable (bool focusable);

    int   GetTabIndex  () const                                                  { return m_tabIndex; }
    void  SetTabIndex  (int tabIndex);

    // A control that Tab reaches only while `anchor`, or this control, has
    // the focus, such as a button inside a field: Tab reaches it from the
    // field and passes over it from anywhere else. Null is an ordinary stop.
    const IDxuiControl *  GetTabStopAnchor () const                              { return m_tabStopAnchor; }
    void                  SetTabStopAnchor (const IDxuiControl * anchor)         { m_tabStopAnchor = anchor; }

    // Whether a focused control draws its focus rectangle. Focus given by a
    // click has it off, as in Windows: the control takes keys, and Tab moves
    // on from it, but the rectangle waits until the keyboard is used. Off for
    // a parent is off for every control in it, so a window turns the
    // rectangle on and off for all of its controls.
    bool  IsFocusCueVisible  () const                                            { return m_focusCueVisible && (m_parent == nullptr || m_parent->IsFocusCueVisible()); }
    void  SetFocusCueVisible (bool visible)                                      { m_focusCueVisible = visible; }

    IDxuiControl *  GetParent () const                                         { return m_parent; }
    void            SetParent (IDxuiControl * parent)                          { m_parent = parent; }

    virtual size_t          GetChildCount () const                                { return 0; }
    virtual IDxuiControl *  GetChild      (size_t index) const                    { (void) index; return nullptr; }

protected:
    virtual void  OnVisibilityChanged()                                        {}

    //  Whether the control has tip text or a tip function.
    bool          HasTip           () const                                    { return !m_tip.empty() || m_tipFn != nullptr; }

    //  The tip function's tip, in the pixels of the control's events.
    bool          TryGetTipFromFn  (POINT pointPx, DxuiTip & tip) const;

    IDxuiControl        * m_parent          = nullptr;
    RECT                  m_boundsDip       = {};
    bool                  m_visible         = true;
    bool                  m_enabled         = true;
    bool                  m_focusable       = false;
    int                   m_tabIndex        = kTabIndexGeometry;
    const IDxuiControl  * m_tabStopAnchor   = nullptr;
    bool                  m_focusCueVisible = true;
    std::wstring          m_tip;
    TipFn                 m_tipFn;
};
