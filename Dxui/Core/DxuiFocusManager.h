#pragma once

#include "Pch.h"

class IDxuiControl;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiFocusManager
//
//  Owns the focus walk for a panel tree. Build order:
//      1. Attach a root panel.
//      2. Call Rebuild() after the tree shape or visibility changes
//         (DxuiPanel marks itself dirty; the host calls Rebuild() on
//         the next message-pump tick when m_dirty is set).
//      3. Dispatch input keys via HandleKey().
//
//  Tab order is geometry-based (reading order across the bounding-
//  rect row buckets, ties broken by left edge) unless a control sets
//  an explicit non-negative GetTabIndex(). Sentinels:
//      kTabIndexGeometry (-1): use geometry order.
//      kTabIndexExcluded (-2): skip Tab traversal entirely; the
//          control remains mouse-focusable but never receives Tab.
//  A control inside a tab group (IDxuiControl::IsTabGroup) sorts at the
//  group's place, and among the group's controls by its own bounds; a group
//  inside another sorts among the outer group's controls the same way.
//
//  SetRankFn sorts the order by a rank ahead of all of that.
//
//  Focus scopes: PushScope(root) saves the current focus and restricts
//  subsequent tab walks to root's subtree. PopScope() restores the
//  prior focus and scope.
//
//  GetRowEpsilonDip() defaults to IDxuiTheme::BodyLineHeightDip() and
//  collapses rows whose `top` values differ by less than the epsilon
//  into a single reading-order band. SetRowEpsilonDip() is a test seam.
//
////////////////////////////////////////////////////////////////////////////////



class IDxuiTheme;
class DxuiPanel;



enum class DxuiFocusKey
{
    Tab,
    ShiftTab,
    Escape,
    Enter,
    Space,
    ArrowUp,
    ArrowDown,
    ArrowLeft,
    ArrowRight,
};



class DxuiFocusManager
{
public:
    DxuiFocusManager  ();
    ~DxuiFocusManager();

    void   Attach           (DxuiPanel * root);
    void   SetTheme         (const IDxuiTheme * theme);
    void   Rebuild          ();
    bool   HandleKey        (DxuiFocusKey key);

    void   PushScope        (IDxuiControl * scopeRoot);
    void   PopScope         ();

    IDxuiControl *  GetFocusedControl() const                  { return m_focused; }
    void            SetFocused (IDxuiControl * ctl);
    bool            FocusAtPoint (POINT pointDip);

    //  A dialog's first focus: preferred when it's in the tab order, the
    //  first control in the tab order otherwise, so a disabled control is
    //  never focused. Without preferred, nothing is focused. The focus
    //  rectangle is hidden until a key moves focus, as Windows hides it.
    void            FocusInitial (IDxuiControl * preferred);

    //  Called after focus moves to another control, with the control that
    //  took it. One observer is shared by every focus manager.
    using FocusObserver = void (*) (IDxuiControl * focused);

    static void  SetFocusObserver (FocusObserver observer)  { s_focusObserver = observer; }

    float  GetRowEpsilonDip () const;
    void   SetRowEpsilonDip (float epsilonDip)        { m_rowEpsilonOverrideDip = epsilonDip; m_rowEpsilonOverridden = true; }

    //  A rank for each control, lowest first, that the tab order is sorted by
    //  ahead of the controls' places; controls of one rank keep their order.
    //  A window of docked panes ranks each control by its pane, so Tab runs
    //  through a pane before going to the next.
    using RankFn = std::function<int (const IDxuiControl * ctl)>;

    void   SetRankFn (RankFn fn)                      { m_rankFn = std::move (fn); }

    //  Focusable controls outside the control tree to add to the tab order,
    //  such as a dock site's tab groups, which the site paints and routes
    //  input to without making them its children. Not called while a modal
    //  scope is pushed.
    using ExtraStopsFn = std::function<void (std::vector<IDxuiControl *> & stops)>;

    void   SetExtraStopsFn (ExtraStopsFn fn)          { m_extraStopsFn = std::move (fn); }

    size_t GetTabOrderCount () const                  { return m_tabOrder.size(); }
    IDxuiControl *  GetTabOrderAt (size_t index) const   { return (index < m_tabOrder.size()) ? m_tabOrder[index] : nullptr; }

private:
    struct Scope
    {
        IDxuiControl *  root          = nullptr;
        IDxuiControl *  priorFocus    = nullptr;
    };


    void   CollectFocusables (IDxuiControl * root, std::vector<IDxuiControl *> & out) const;
    bool   MoveFocus         (int direction);   // +1 forward, -1 backward
    bool   IsTabReachable    (const IDxuiControl * ctl) const;
    bool   MoveFocusSpatial  (DxuiFocusKey arrow);
    void   ChangeFocus       (IDxuiControl * ctl, bool showCue);
    void   RecoverFocus      (const std::vector<IDxuiControl *> & priorOrder);
    bool   IsInTabOrder      (const IDxuiControl * ctl) const;

    static bool  IsClippedByAncestor (const IDxuiControl * ctl, POINT pointPx);
    static void  GetTabPlaces        (const IDxuiControl * ctl, std::vector<RECT> & places);
    static bool  IsBeforeInTabOrder  (const IDxuiControl * a, const IDxuiControl * b, float eps);
    static void  RevealInAncestors   (const IDxuiControl * ctl);

    static inline FocusObserver    s_focusObserver         = nullptr;

    DxuiPanel                    * m_root                  = nullptr;
    const IDxuiTheme             * m_theme                 = nullptr;
    std::vector<IDxuiControl *>    m_tabOrder;
    IDxuiControl                 * m_focused               = nullptr;
    bool                           m_isCueShown            = false;
    std::vector<Scope>             m_scopes;
    float                          m_rowEpsilonOverrideDip = 0.0f;
    bool                           m_rowEpsilonOverridden  = false;
    RankFn                         m_rankFn;
    ExtraStopsFn                   m_extraStopsFn;
};
