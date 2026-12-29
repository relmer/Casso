#include "Pch.h"

#include "Ui/Debugger/FloatingPanes.h"

#include "Ui/Debugger/DebuggerLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::IsRoutable
//
//  An event from the debugger window is routed to the controls in that
//  window, one from a floating window only to the controls of its pane.
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::IsRoutable (const std::wstring & pane) const
{
    if (m_routingPane.empty())
    {
        return pane.empty() || !Contains (pane);
    }

    return pane == m_routingPane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetBarRoutingPane
//
//  The pane's own while it floats, and none while it is in the debugger
//  window.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FloatingPanes::GetBarRoutingPane (const std::wstring & pane) const
{
    return (!pane.empty() && Contains (pane)) ? pane : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetRoutedPopupHost
//
////////////////////////////////////////////////////////////////////////////////

DxuiHwndSource * FloatingPanes::GetRoutedPopupHost() const
{
    DxuiDockedWindow  * window = Find (m_routingPane);



    return (window != nullptr) ? window->GetPopupHost() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetRoutedTips
//
//  A tooltip is drawn only over its own window.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTipService * FloatingPanes::GetRoutedTips() const
{
    return m_routingPane.empty() ? nullptr : FindTips (m_routingPane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetRoutedHwnd
//
////////////////////////////////////////////////////////////////////////////////

HWND FloatingPanes::GetRoutedHwnd() const
{
    DxuiDockedWindow  * window = GetRoutedWindow();



    return (window != nullptr) ? window->GetHwnd() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetRoutedFocus
//
//  The focused control of the floating pane the event came from: the
//  control last pressed in that pane. m_focus is keyed by pane, so each tab
//  of a window of several has a focused control.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * FloatingPanes::GetRoutedFocus() const
{
    auto  found = m_focus.find (m_routingPane);



    return (found != m_focus.end()) ? found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::SetRoutedFocus
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::SetRoutedFocus (IDxuiControl * control)
{
    IDxuiControl  * old = GetRoutedFocus();



    if (old == control)
    {
        return;
    }

    if (old != nullptr)
    {
        old->OnFocusChanged (false);
    }

    m_focus[m_routingPane] = control;

    if (control != nullptr)
    {
        control->OnFocusChanged (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::ForgetFocus
//
//  Clear the focus of each floating window whose focused control is among
//  `controls`.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::ForgetFocus (const std::vector<IDxuiControl *> & controls)
{
    for (auto it = m_focus.begin(); it != m_focus.end(); )
    {
        if (std::ranges::count (controls, it->second) > 0)
        {
            it->second->OnFocusChanged (false);
            it = m_focus.erase (it);
            continue;
        }

        ++it;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::Find
//
////////////////////////////////////////////////////////////////////////////////

DxuiDockedWindow * FloatingPanes::Find (const std::wstring & pane) const
{
    auto  found = m_windows.find (GetKeyOf (pane));



    return (found != m_windows.end()) ? found->second.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetWindowOf
//
//  The key of the window a pane floats in, empty while it is in the
//  debugger window.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FloatingPanes::GetWindowOf (const std::wstring & pane) const
{
    for (const auto & [window, panes] : m_windowPanes)
    {
        if (std::ranges::find (panes, pane) != panes.end())
        {
            return window;
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetKeyOf
//
//  The key a window's tip is stored under: the window's key for a floating
//  pane, and anything else as given, a window's own key, a pane slid out
//  from an edge and the floating command bar's among them.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FloatingPanes::GetKeyOf (const std::wstring & pane) const
{
    std::wstring  window = GetWindowOf (pane);



    return window.empty() ? pane : window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetActivePane
//
//  The tab a window shows, as its site has it now.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FloatingPanes::GetActivePane (const std::wstring & window) const
{
    DxuiDockedWindow          * found = nullptr;
    const DxuiPaneLayoutNode  * root  = nullptr;
    auto                        panes = m_windowPanes.find (window);



    if (panes == m_windowPanes.end() || panes->second.empty())
    {
        return std::wstring();
    }

    found = m_windows.contains (window) ? m_windows.at (window).get() : nullptr;
    root  = (found != nullptr) ? found->GetSite().GetPaneLayout().GetRoot() : nullptr;

    if (root != nullptr && root->kind == DxuiPaneLayoutNode::Kind::Tabs &&
        root->active >= 0 && root->active < (int) root->panes.size())
    {
        return root->panes[(size_t) root->active];
    }

    return panes->second.front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::FindSite
//
////////////////////////////////////////////////////////////////////////////////

DxuiDockSite * FloatingPanes::FindSite (const std::wstring & pane) const
{
    DxuiDockedWindow  * window = Find (pane);



    return (window != nullptr) ? &window->GetSite() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::Sync
//
//  Makes the floating windows match the layout: a window for each floating
//  window the layout has, holding the panes it lists, and none for the rest,
//  each visible while the debugger window and any of its panes are. A window
//  whose panes changed, one torn out of it or a group dropped together, is
//  made again. Run from the frame, never from inside a floating window's own
//  message, which may be for the window about to be destroyed.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::Sync()
{
    const DxuiPaneLayout &                             layout  = m_host.GetFloatDockSite()->GetPaneLayout();
    bool                                               visible = IsWindowVisible (m_host.GetFloatOwner()) != FALSE;
    std::map<std::wstring, std::vector<std::wstring>>  wanted;
    std::vector<std::wstring>                          stale;



    if (m_isSyncNeeded)
    {
        m_isSyncNeeded = false;

        for (const DxuiPaneLayout::Floating & floating : layout.GetFloating())
        {
            wanted[floating.window].push_back (floating.pane);
        }

        for (const auto & [window, panes] : m_windowPanes)
        {
            auto  found = wanted.find (window);

            if (found == wanted.end() || !std::ranges::is_permutation (found->second, panes))
            {
                stale.push_back (window);
            }
        }

        for (const std::wstring & window : stale)
        {
            Dock (window);
        }

        for (const auto & [window, panes] : wanted)
        {
            if (!m_windows.contains (window))
            {
                Float (window);
            }
        }

        m_host.OnFloatsSynced();
    }

    //  Windows hides a minimized debugger's floating windows and restores them
    //  with it, so none is made visible or hidden here meanwhile.
    if (IsIconic (m_host.GetFloatOwner()) != FALSE)
    {
        return;
    }

    for (const auto & entry : m_windows)
    {
        const std::vector<std::wstring> &  panes = m_windowPanes[entry.first];
        bool                               shown = visible && std::ranges::any_of (panes, [this] (const std::wstring & pane)
        {
            return m_host.IsPaneShown (pane) && (!m_onlyShown.has_value() || std::ranges::find (*m_onlyShown, pane) != m_onlyShown->end());
        });

        if ((IsWindowVisible (entry.second->GetHwnd()) != FALSE) != shown)
        {
            if (shown)
            {
                entry.second->Show (false);
            }
            else
            {
                entry.second->Hide();
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RequestFloat
//
//  A pane dropped outside the dock site, or floated from its menu, floats in
//  a window of the size it had, under the cursor. A floating pane dragged
//  somewhere with no zone stays where it was put.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::RequestFloat (const std::wstring & pane, POINT clientPx)
{
    DxuiDockSite         & site    = *m_host.GetFloatDockSite();
    DxuiDockedWindow     * window  = Find (pane);
    RECT                   rect    = {};



    //  A pane alone in its window stays where the window is; a docked one
    //  goes back where it last rested floating; one of several moves out of
    //  their window to a new one, the size theirs is, under the cursor.
    if (window != nullptr && site.GetPaneLayout().GetFloatingPanes (GetWindowOf (pane)).size() == 1)
    {
        rect = window->GetScreenRect();
    }
    else if (window == nullptr && m_lastFloat.contains (pane))
    {
        rect = m_lastFloat.at (pane);
    }
    else
    {
        rect = GetTearOffRect (pane, clientPx);
    }

    if (site.EditPaneLayout().Float (pane, m_host.GetMonitorKey (rect), rect))
    {
        site.Relayout();
        MarkSyncNeeded();
        m_host.SaveLayout();
        m_movedPane = pane;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RequestFloatGroup
//
//  All to new window: every pane of a docked group floats in one window at
//  the size the group had docked, and `active` is the selected tab. The
//  window is activated once it is up, as Move to new window's is.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::RequestFloatGroup (const std::vector<std::wstring> & panes, const std::wstring & active, POINT clientPx)
{
    DxuiDockSite  & site = *m_host.GetFloatDockSite();
    RECT            rect = GetTearOffRect (active, clientPx);



    if (!site.EditPaneLayout().FloatGroup (panes, active, m_host.GetMonitorKey (rect), rect))
    {
        return;
    }

    site.Relayout();
    MarkSyncNeeded();
    m_host.SaveLayout();
    m_movedPane = active;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::ActivateMoved
//
//  The window a pane was moved to by Move to new window is activated once
//  it is up, so it has the keyboard focus and the accent, as the tab had.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::ActivateMoved()
{
    DxuiDockedWindow  * window = m_movedPane.empty() ? nullptr : Find (m_movedPane);



    if (window == nullptr || window->GetHwnd() == nullptr || !IsWindowVisible (window->GetHwnd()))
    {
        return;
    }

    (void) SetActiveWindow (window->GetHwnd());
    m_host.OnFloatFocusChanged (m_movedPane, true);
    m_movedPane.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::TearOff
//
//  A pane's tab dragged off its strip, or a lone pane's title bar dragged,
//  floats the pane at once under the cursor. The mouse capture is released,
//  so that the rest of the drag moves the floating window once the frame
//  creates it.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::TearOff (const std::wstring & pane, POINT clientPx)
{
    m_tearGrab    = m_host.GetFloatDockSite()->GetTearOffGrab();
    m_tearFromTab = m_host.GetFloatDockSite()->WasTearOffFromTab();

    RequestFloat (pane, clientPx);

    if (m_host.GetFloatDockSite()->GetPaneLayout().IsFloating (pane))
    {
        m_tornOffPane = pane;
        ReleaseCapture();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::TearOffGroup
//
//  A group's title bar dragged (FR-205): every pane of the group floats in
//  one window, at the size the group had docked, carried by the pointer as
//  a lone pane torn off is.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::TearOffGroup (const std::vector<std::wstring> & panes, const std::wstring & active, POINT clientPx)
{
    DxuiDockSite  & site = *m_host.GetFloatDockSite();
    RECT            rect = GetTearOffRect (active, clientPx);



    m_tearGrab    = site.GetTearOffGrab();
    m_tearFromTab = false;

    if (!site.EditPaneLayout().FloatGroup (panes, active, m_host.GetMonitorKey (rect), rect))
    {
        return;
    }

    site.Relayout();
    MarkSyncNeeded();
    m_host.SaveLayout();

    m_tornOffPane = active;
    ReleaseCapture();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::TearOut
//
//  A tab dragged off the strip of a floating window of several: that pane
//  floats alone, the size of the window it left, carried by the pointer.
//  The window it left is made again without it at the next Sync, from the
//  frame, since this runs inside that window's own mouse message.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::TearOut (const std::wstring & window, const std::wstring & pane, POINT windowPx)
{
    DxuiDockedWindow  * from   = m_windows.contains (window) ? m_windows.at (window).get() : nullptr;
    POINT               client = windowPx;



    if (from == nullptr || from->GetHwnd() == nullptr)
    {
        return;
    }

    m_tearGrab    = from->GetSite().GetTearOffGrab();
    m_tearFromTab = from->GetSite().WasTearOffFromTab();

    ClientToScreen (from->GetHwnd(), &client);
    ScreenToClient (m_host.GetFloatOwner(), &client);

    RequestFloat (pane, client);

    if (m_host.GetFloatDockSite()->GetPaneLayout().GetFloatingPanes (m_host.GetFloatDockSite()->GetPaneLayout().GetFloatingWindow (pane)).size() == 1)
    {
        m_tornOffPane = pane;
        ReleaseCapture();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetTearOffRect
//
//  A pane floats at the size it last had floating; one never floated at the
//  size its group had docked, title bar and tabs included, since its window
//  draws the same group (FR-205); a pane that is not docked, or a group too
//  small to work in, at least 320 by 220.
//  It is placed under the cursor here, and exactly under the spot pressed
//  once the window exists (PlaceUnderGrab).
//
////////////////////////////////////////////////////////////////////////////////

RECT FloatingPanes::GetTearOffRect (const std::wstring & pane, POINT clientPx) const
{
    const DxuiDpiScaler  & scaler  = m_host.GetFloatScaler();
    DxuiDockSite         & site    = *m_host.GetFloatDockSite();
    DxuiDockedWindow     * window  = Find (pane);
    IDxuiControl         * content = m_host.GetPaneContent (pane);
    RECT                   bounds  = {};
    POINT                  screen  = clientPx;
    int                    width   = 0;
    int                    height  = 0;



    if (window != nullptr)
    {
        bounds = window->GetScreenRect();
    }
    else if (m_lastFloat.contains (pane))
    {
        //  The size it last had floating.
        bounds = m_lastFloat.at (pane);
    }
    else if (site.TryGetPaneGroupRect (pane, bounds))
    {
        //  As the group is drawn in the site.
    }
    else if (content != nullptr)
    {
        bounds = content->GetBounds();
        bounds.bottom += scaler.ToPx (60);
    }

    width  = std::max ((int) (bounds.right  - bounds.left), scaler.ToPx (320));
    height = std::max ((int) (bounds.bottom - bounds.top),  scaler.ToPx (220));

    ClientToScreen (m_host.GetFloatOwner(), &screen);

    return RECT { screen.x - width / 2, screen.y - scaler.ToPx (16), screen.x + width / 2, screen.y - scaler.ToPx (16) + height };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::CarryTornOff
//
//  Start a title-bar drag of the floating window a pane was just torn off
//  into, while the mouse button that started the tear-off is down. The
//  window's move then draws the debugger window's drop zones, and the pane
//  is docked where the button is released, as for a drag of any floating
//  window.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::CarryTornOff()
{
    std::wstring  pane       = std::move (m_tornOffPane);
    bool          buttonDown = DxuiInputState::IsKeyDown (VK_LBUTTON);
    HWND          hwnd       = nullptr;



    m_tornOffPane.clear();

    if (pane.empty() || !buttonDown || Find (pane) == nullptr)
    {
        return;
    }

    hwnd = Find (pane)->GetHwnd();

    if (hwnd != nullptr && IsWindowVisible (hwnd))
    {
        //  The tab torn off was the active one, so its window is drawn with
        //  the accent from the start of the drag.
        m_host.OnFloatFocusChanged (pane, true);

        PlaceUnderGrab (pane);
        Find (pane)->BeginMove();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::DockBack
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::DockBack (const std::wstring & pane)
{
    if (m_host.GetFloatDockSite()->EditPaneLayout().DockBack (pane))
    {
        MarkSyncNeeded();
        m_host.SaveLayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::DockBackWindow
//
//  A window's pin docks every pane in it back, together: the first where its
//  group came from, the rest tabbed with it in the window's order, the one
//  it showed shown.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::DockBackWindow (const std::wstring & window)
{
    DxuiPaneLayout             & layout = m_host.GetFloatDockSite()->EditPaneLayout();
    std::vector<std::wstring>    panes  = layout.GetFloatingPanes (window);
    std::wstring                 active = GetActivePane (window);
    bool                         moved  = false;



    if (panes.empty())
    {
        return;
    }

    moved = layout.DockBack (panes.front());

    for (size_t i = 1; moved && i < panes.size(); i++)
    {
        (void) layout.TabWith (panes[i], panes.front());
    }

    if (moved)
    {
        (void) layout.Activate (active);
        MarkSyncNeeded();
        m_host.SaveLayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::TryGetScreenRect
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::TryGetScreenRect (const std::wstring & pane, RECT & rect) const
{
    DxuiDockedWindow  * window = Find (pane);



    return window != nullptr && window->GetHwnd() != nullptr && IsWindowVisible (window->GetHwnd()) != FALSE &&
           GetWindowRect (window->GetHwnd(), &rect) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::Show
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::Show (const std::wstring & pane)
{
    DxuiDockedWindow  * window = Find (pane);



    if (window != nullptr && window->GetHwnd() != nullptr)
    {
        //  Its tab in front, in a window of several.
        window->GetSite().ActivatePane (pane);
        window->Show (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::SaveRects
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::SaveRects (DxuiPaneLayout & layout) const
{
    for (const auto & [window, floating] : m_windows)
    {
        RECT                        rect  = floating->GetScreenRect();
        const DxuiPaneLayoutNode  * root  = floating->GetSite().GetPaneLayout().GetRoot();

        //  Setting a window's place adds nothing, so a window whose panes
        //  just docked, here until the next frame, cannot undo the dock.
        (void) layout.SetFloatingRect (window, m_host.GetMonitorKey (rect), rect);

        //  The tabs as the window has them: reordered along its strip, or
        //  another shown.
        if (root != nullptr && root->kind == DxuiPaneLayoutNode::Kind::Tabs && !root->panes.empty())
        {
            (void) layout.SetFloatingTabs (window, root->panes, GetActivePane (window));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::SetTip
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::SetTip (const std::wstring & key, std::unique_ptr<DxuiTooltip> tip)
{
    m_tipServices[key] = std::make_unique<DxuiTipService> (*tip);
    m_tips[key]        = std::move (tip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::EraseTip
//
//  A floating window's tooltip goes with the window.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::EraseTip (const std::wstring & key)
{
    auto  found = m_tips.find (key);



    if (found != m_tips.end())
    {
        m_host.OnFloatTipErased (found->second.get());
    }

    m_tipServices.erase (key);
    m_tips.erase (key);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::FindTips
//
////////////////////////////////////////////////////////////////////////////////

DxuiTipService * FloatingPanes::FindTips (const std::wstring & key) const
{
    auto  found = m_tipServices.find (GetKeyOf (key));



    return (found != m_tipServices.end()) ? found->second.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::FindTip
//
////////////////////////////////////////////////////////////////////////////////

DxuiTooltip * FloatingPanes::FindTip (const std::wstring & key) const
{
    auto  found = m_tips.find (GetKeyOf (key));



    return (found != m_tips.end()) ? found->second.get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::ApplyTheme
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::ApplyTheme (const DxuiTheme * theme)
{
    if (theme != nullptr)
    {
        for (const auto & entry : m_tips)
        {
            entry.second->SetTheme (*theme);
        }
    }

    for (const auto & entry : m_windows)
    {
        entry.second->SetTheme (theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::ApplyKeyMap
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::ApplyKeyMap (const DxuiKeyMap * map)
{
    for (const auto & entry : m_windows)
    {
        entry.second->GetKeyRouter().SetKeyMap (map);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::HideAll
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::HideAll()
{
    for (const auto & entry : m_windows)
    {
        entry.second->Hide();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RelayoutWindows
//
//  Lays out each floating window's panes again, after a pane's parts change size.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::RelayoutWindows()
{
    for (const auto & entry : m_windows)
    {
        entry.second->GetSite().Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::PollCaptionDrags
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::PollCaptionDrags()
{
    for (const auto & entry : m_windows)
    {
        entry.second->PollCaptionDrag();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::InvalidateAll
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::InvalidateAll()
{
    for (const auto & entry : m_windows)
    {
        entry.second->Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::Tick
//
//  Each floating window's context menu and tooltip run on the ticks the
//  debugger window supplies, as its own do; without them a menu stays at
//  the first frame of its reveal, one line high.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::Tick (int64_t now)
{
    RECT  client     = {};
    bool  isMenuOpen = IsAnyMenuOpen();



    for (const auto & [key, window] : m_windows)
    {
        DxuiHwndSource  * host = window->GetPopupHost();
        DxuiTooltip     * tip  = FindTip (key);

        if (host != nullptr && host->GetContextMenu().WantsTick())
        {
            host->GetContextMenu().Tick (now);
        }

        if (tip == nullptr)
        {
            continue;
        }

        if (window->GetHwnd() != nullptr && GetClientRect (window->GetHwnd(), &client))
        {
            tip->SetDpi          (window->GetDpi());
            tip->SetViewportSize (client.right - client.left, client.bottom - client.top);
        }

        if (isMenuOpen)
        {
            tip->HideImmediate();
        }
        else if (tip->WantsTick())
        {
            tip->Tick (now);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::SetFocusedLooks
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::SetFocusedLooks (const std::wstring & focusedPane, const DxuiTheme & theme)
{
    for (const auto & entry : m_windows)
    {
        entry.second->SetFocusedLook (std::ranges::find (m_windowPanes.at (entry.first), focusedPane) != m_windowPanes.at (entry.first).end(), theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::IsAnyMenuOpen
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::IsAnyMenuOpen() const
{
    bool  open = false;



    for (const auto & [key, window] : m_windows)
    {
        DxuiHwndSource  * popups = (window != nullptr) ? window->GetPopupHost() : nullptr;

        open = open || (popups != nullptr && popups->GetContextMenu().IsVisible());
    }

    return open;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IFloatingPanesHost::CreateFloatWindow
//
////////////////////////////////////////////////////////////////////////////////

HRESULT IFloatingPanesHost::CreateFloatWindow (DxuiDockedWindow & window, const DxuiWindow::CreateParams & params)
{
    return window.Create (params);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IFloatingPanesHost::GetMonitorKey
//
////////////////////////////////////////////////////////////////////////////////

std::wstring IFloatingPanesHost::GetMonitorKey (const RECT & rectPx) const
{
    HMONITOR        monitor = DxuiDisplay::Get().MonitorFromRect (&rectPx, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW  info    = {};



    info.cbSize = sizeof (info);

    if (monitor == nullptr || !DxuiDisplay::Get().GetMonitorInfoW (monitor, &info))
    {
        return L"";
    }

    return info.szDevice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::GetDefaultRect
//
//  A floating window with no saved place opens over the middle of the
//  debugger window, in proportion to it: the owner's arrangement of
//  2026-12-18 for the profiler.
//
////////////////////////////////////////////////////////////////////////////////

RECT FloatingPanes::GetDefaultRect() const
{
    constexpr double  kLeft   = 0.148;
    constexpr double  kTop    = 0.236;
    constexpr double  kWidth  = 0.693;
    constexpr double  kHeight = 0.529;
    RECT              owner   = {};
    RECT              rect    = {};
    LONG              width   = 0;
    LONG              height  = 0;



    if (m_host.GetFloatOwner() == nullptr || !GetWindowRect (m_host.GetFloatOwner(), &owner))
    {
        return rect;
    }

    width       = owner.right  - owner.left;
    height      = owner.bottom - owner.top;
    rect.left   = owner.left + (LONG) (width  * kLeft);
    rect.top    = owner.top  + (LONG) (height * kTop);
    rect.right  = rect.left  + (LONG) (width  * kWidth);
    rect.bottom = rect.top   + (LONG) (height * kHeight);

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::Float
//
//  A window for a floating window the layout has, at the place it has for
//  it, with the controls of every pane in it moved there and the panes as
//  tabs, the one it shows in front.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::Float (const std::wstring & key)
{
    std::unique_ptr<DxuiDockedWindow>  window = std::make_unique<DxuiDockedWindow>();
    DxuiWindow::CreateParams           params;
    RECT                               rect   = {};
    HRESULT                            hr     = S_OK;
    DxuiDockSite                     & site   = *m_host.GetFloatDockSite();
    const DxuiTheme                  * theme  = m_host.GetTheme();
    std::vector<std::wstring>          panes  = site.GetPaneLayout().GetFloatingPanes (key);
    std::wstring                       pane   = site.GetPaneLayout().GetFloatingActive (key);
    DxuiPaneLayout                     tabs;



    if (panes.empty())
    {
        return;
    }

    for (const DxuiPaneLayout::Floating & floating : site.GetPaneLayout().GetFloating())
    {
        rect = (floating.window == key) ? floating.rectDip : rect;
    }

    //  A window the default layout floats has no saved place yet.
    if (rect.right <= rect.left || rect.bottom <= rect.top)
    {
        rect = GetDefaultRect();
    }

    params.title            = m_host.GetPaneTitle (pane);
    params.hInstance        = m_host.GetFloatInstance();
    params.ownerHwnd        = m_host.GetFloatOwner();
    params.initialSizeDip   = { std::max (160L, rect.right - rect.left), std::max (120L, rect.bottom - rect.top) };
    params.minSizeDip       = { 160, 120 };
    params.resizable        = true;
    params.captionStyle     = DxuiCaptionStyle::None;
    params.createNoActivate = true;
    params.toolWindow       = true;

    //  Composited, so the row of a dragged tab can fade over a tab strip.
    params.composited       = true;

    //  Made at its place, so it has that monitor's DPI from the start. Made
    //  elsewhere and moved to a monitor at another scale, the system would
    //  scale its size by the ratio of the two.
    if (rect.right > rect.left && rect.bottom > rect.top)
    {
        params.useInitialWindowRectPx = true;
        params.initialWindowRectPx    = rect;
    }

    hr = m_host.CreateFloatWindow (*window, params);

    if (FAILED (hr))
    {
        //  With no window to float in, the panes go back where they were.
        for (const std::wstring & each : panes)
        {
            (void) site.EditPaneLayout().DockBack (each);
        }

        return;
    }

    window->SetTheme  (theme);
    window->GetKeyRouter().SetKeyMap (m_host.GetFloatKeyMap());

    tabs = DxuiPaneLayout::MakeSingle (panes.front());

    for (const std::wstring & each : panes)
    {
        for (IDxuiControl * control : m_host.GetPaneControls (each))
        {
            std::unique_ptr<IDxuiControl>  owned = m_host.DetachFloatControl (control);

            if (owned != nullptr)
            {
                (void) window->AttachChild (std::move (owned));
            }
        }

        window->GetSite().AddPane (each, m_host.GetPaneTitle (each), m_host.GetPaneContent (each));

        //  Add tabs a pane the layout does not have yet; TabWithAt moves only
        //  one it has.
        if (each != panes.front())
        {
            (void) tabs.Add (each, panes.front());
        }
    }

    (void) tabs.Activate (pane);
    window->GetSite().SetPaneLayout (tabs);

    //  The group's title bar is the window's only one: its menu is the shown
    //  pane's Dock To menu, opened in this window; its pin docks every pane
    //  back; and its close button closes the shown pane with its floating
    //  place saved, so the View menu opens it there again. A tab dragged off
    //  the strip of a window of several floats that pane on its own.
    window->GetSite().SetFloating    ([this, key] (const std::wstring &) { DockBackWindow (key); });
    window->GetSite().SetPaneGap     (DxuiDockSite::kPaneGapDip, 0);
    window->GetSite().SetOnPaneMenu  ([this] (const std::wstring & p, POINT clientPx)
    {
        RouteScope  scope (*this, p);

        m_host.ShowDockToMenu (p, clientPx);
    });
    window->GetSite().SetOnTitleExtra ([this] (const std::wstring & p) { m_host.PressTitleKey (p); },
                                       [this] (const std::wstring & p, bool focused) { m_host.FocusTitleKey (p, focused); });
    window->GetSite().SetOnClosePane ([this] (const std::wstring & p) { m_host.ClosePane (p); },
                                      [this] (const std::wstring & p) { return m_host.CanClosePane (p); });
    window->GetSite().SetOnTearOff   ([this, key] (const std::wstring & p, POINT windowPx) { TearOut (key, p, windowPx); });

    window->SetMiddleButtonUsed    (true);
    window->SetOnContentMouse      ([this, key] (const DxuiMouseEvent & ev) { return RouteMouse (GetActivePane (key), ev); });
    window->SetOnContentKey        ([this, key] (const DxuiKeyEvent & ev)   { return RouteKey   (GetActivePane (key), ev); });
    window->SetOnMappedCommand     ([this, key] (int commandId)             { return RouteCommand (GetActivePane (key), commandId); });
    window->SetOnCaptionDrag       ([this, key] (POINT screen)              { OnDrag (key, screen, false); });
    window->SetOnCaptionDragEnd    ([this, key] (POINT screen)              { OnDrag (key, screen, true);  });
    window->SetOnCaptionDragCancel ([this, key]
    {
        DropCarriedTab (key);
        SetFade (key, false);
        m_host.GetFloatDockSite()->CancelDrag();
        EndDropWindow();
        HideDragMarks();
        m_host.Repaint();

        //  A resize of the window cancels the drag here, at its first new
        //  size; the save at the resize's end has the final one.
        m_host.SaveLayout();
    });
    window->SetOnResized           ([this, key] { RememberPlace (key); m_host.SaveLayout(); });
    window->SetOnMoveLoopFrame     ([this] { m_host.PumpFloatFrame(); });
    window->SetOnClosed            ([this, key]
    {
        for (const std::wstring & each : m_windowPanes[key])
        {
            m_host.ClosePane (each);
        }
    });
    window->SetOnFilesDropped      ([this] (const std::vector<std::wstring> & paths) { return m_host.DropFloatedFiles (paths); });
    window->SetAcceptsDroppedFiles (true);
    window->SetOnFocusChanged      ([this, key] (bool focused)              { m_host.OnFloatFocusChanged (GetActivePane (key), focused); });

    //  A press on the pane's title bar activates the window, as a press in
    //  the pane does, and the pane takes the focus with it.
    window->GetSite().SetOnFocusRequested ([this, key] (const std::wstring & pane)
    {
        DxuiDockedWindow  * floater = Find (pane);



        if (floater != nullptr && floater->GetHwnd() != nullptr)
        {
            (void) SetActiveWindow (floater->GetHwnd());
        }

        m_host.OnFloatFocusChanged (GetActivePane (key), true);
    });

    //  A place saved on a larger screen, or one no longer there, is moved
    //  inside the work area as well as sized to it. A pane torn off is put
    //  under the pointer after this (PlaceUnderGrab).
    if (rect.right > rect.left && rect.bottom > rect.top)
    {
        window->SetScreenRect (rect);
        window->FitToWorkArea (DxuiWorkAreaFit::SizeAndPosition);
    }

    //  A tooltip is drawn only over its own window, so the pane's toolbar
    //  tips use a tooltip of this window's.
    {
        std::unique_ptr<DxuiTooltip>  tip = std::make_unique<DxuiTooltip>();

        tip->SetPopupHost (window->GetPopupHost());
        tip->SetTheme     (*theme);
        tip->SetDpi       (window->GetDpi());
        tip->ApplyVisualStudioLook();
        SetTip (key, std::move (tip));
    }

    m_windows[key]     = std::move (window);
    m_windowPanes[key] = std::move (panes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::Dock
//
//  The controls of every pane in a floating window come back to the
//  debugger window and the window goes. A pane that is still floating, in
//  another window now, floats again at the next Sync.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::Dock (const std::wstring & key)
{
    std::unique_ptr<DxuiDockedWindow>  window = std::move (m_windows[key]);
    std::vector<std::wstring>          panes  = std::move (m_windowPanes[key]);



    m_windows.erase     (key);
    m_windowPanes.erase (key);

    //  A docked pane's focused control gets OnFocusChanged (false), as in
    //  ForgetFocus; otherwise it draws itself focused.
    for (const std::wstring & pane : panes)
    {
        auto  focused = m_focus.find (pane);

        if (focused != m_focus.end() && focused->second != nullptr)
        {
            focused->second->OnFocusChanged (false);
        }

        m_focus.erase (pane);
    }

    if (m_tips.contains (key))
    {
        m_tips[key]->HideImmediate();
        EraseTip (key);
    }

    for (const std::wstring & pane : panes)
    {
        for (IDxuiControl * control : m_host.GetPaneControls (pane))
        {
            std::unique_ptr<IDxuiControl>  owned = window->DetachChild (control);

            if (owned != nullptr)
            {
                m_host.AttachFloatControl (std::move (owned));
            }
        }

        m_host.OnFloatDocked (pane, window.get());
    }

    m_docked.push_back (std::move (window));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::PlaceUnderGrab
//
//  A pane torn off by its tab floats with that tab in a strip along the
//  window's bottom, and a pane torn off by its title bar with that title
//  bar; either way the window goes where the cursor is over the spot it
//  pressed, rather than centered on the cursor.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::PlaceUnderGrab (const std::wstring & pane)
{
    DxuiDockedWindow  & window   = *Find (pane);
    DxuiDockSite      & site     = window.GetSite();
    POINT               grab     = m_tearGrab;
    RECT                grabbed  = {};
    RECT                rect     = window.GetScreenRect();
    POINT               anchor   = {};
    POINT               cursor   = {};



    if (m_tearFromTab)
    {
        site.SetCarriedPane (pane);
        grabbed = site.GetCarriedTabRect();
    }
    else if (site.GetGroupCount() > 0)
    {
        grabbed = site.GetGroup (0)->GetTitleRect();
    }

    if (grabbed.right <= grabbed.left || !DxuiInputState::GetCursorPos (&cursor))
    {
        return;
    }

    anchor = POINT { grabbed.left + grab.x, grabbed.top + grab.y };
    ClientToScreen (window.GetHwnd(), &anchor);
    OffsetRect (&rect, cursor.x - anchor.x, cursor.y - anchor.y);
    window.SetScreenRect (rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RouteMouse
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::RouteMouse (const std::wstring & pane, const DxuiMouseEvent & ev)
{
    RouteScope  scope (*this, pane);



    return m_host.RouteFloatedMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RouteKey
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::RouteKey (const std::wstring & pane, const DxuiKeyEvent & ev)
{
    RouteScope  scope (*this, pane);



    return m_host.RouteFloatedKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RouteCommand
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::RouteCommand (const std::wstring & pane, int commandId)
{
    RouteScope  scope (*this, pane);



    return m_host.RunFloatedCommand (commandId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::OnDrag
//
//  While a floating window is moved by its title bar, draw the debugger
//  window's drop zones under the cursor, and dock the pane on the zone where
//  it is released. Over another floating window the drag targets that
//  window's tabs instead: its guide's center and its tab strip, and a drop
//  there makes the dragged panes tabs in it.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::OnDrag (const std::wstring & window, POINT screenPx, bool ended)
{
    const std::wstring  & pane   = window;
    DxuiDockSite        & site   = *m_host.GetFloatDockSite();
    POINT                 client = screenPx;
    RECT                  area   = site.GetBounds();
    bool                  inside = false;
    DxuiMouseEvent        ev;
    std::wstring          target = FindWindowUnder (window, screenPx);



    ScreenToClient (m_host.GetFloatOwner(), &client);

    if (!target.empty())
    {
        client = s_kOffSite;
    }

    if (ended)
    {
        DropCarriedTab (pane);
        SetFade        (pane, false);
    }

    TrackDropWindow (window, target, screenPx);

    inside = client.x >= area.left && client.x < area.right && client.y >= area.top && client.y < area.bottom;

    if (!ended)
    {
        //  Every pane in the window goes where it is dropped, together.
        if (!site.IsDragging())
        {
            site.BeginGroupDrag (m_windowPanes[window], GetActivePane (window));
        }

        ev.kind        = DxuiMouseEventKind::Move;
        ev.positionDip = client;
        (void) site.OnMouse (ev);
        SetFade (pane, site.GetStripTargetGroup() >= 0 || (!m_dropWindow.empty() && FindSite (m_dropWindow)->GetStripTargetGroup() >= 0));
        ShowDragMarks();
        m_host.Repaint();
        return;
    }

    if (!m_dropWindow.empty() && DropIntoWindow (window))
    {
        site.CancelDrag();
        EndDropWindow();
        HideDragMarks();
        MarkSyncNeeded();
        m_host.SaveLayout();
        m_host.Repaint();
        return;
    }

    EndDropWindow();

    if (!site.IsDragging())
    {
        HideDragMarks();
        ActivateIfFloating (window);
        return;
    }

    //  Released over a zone, the window's panes dock there, which the site
    //  reports. Released outside the site, the window is already where it
    //  was put: the drag is canceled rather than ended, since ending it would
    //  float the active tab on its own and split a window of tabs.
    if (inside)
    {
        (void) site.EndDrag (client);
    }
    else
    {
        site.CancelDrag();
    }

    HideDragMarks();
    m_host.Repaint();

    //  The window's place is saved whether or not the drop docked it: a
    //  drop over the debugger away from any zone moves the window too.
    m_host.SaveLayout();

    RememberPlace (window);
    ActivateIfFloating (window);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::RememberPlace
//
//  Where a floating window came to rest, for each of its panes that is
//  floating after the move; a drag that docks them doesn't change the
//  place they had before it.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::RememberPlace (const std::wstring & window)
{
    DxuiDockSite  & site = *m_host.GetFloatDockSite();



    if (!m_windows.contains (window) || m_windows.at (window)->GetHwnd() == nullptr)
    {
        return;
    }

    for (const std::wstring & pane : m_windowPanes[window])
    {
        if (site.GetPaneLayout().IsFloating (pane))
        {
            m_lastFloat[pane] = m_windows.at (window)->GetScreenRect();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::ActivateIfFloating
//
//  A window dropped where it stays floating is activated, so it has the
//  keyboard focus and the accent, as a window moved by its title bar is.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::ActivateIfFloating (const std::wstring & window)
{
    DxuiDockSite  & site = *m_host.GetFloatDockSite();
    std::wstring    pane = GetActivePane (window);



    if (!m_windows.contains (window) || m_windows.at (window)->GetHwnd() == nullptr || !site.GetPaneLayout().IsFloating (pane))
    {
        return;
    }

    (void) SetActiveWindow (m_windows.at (window)->GetHwnd());
    m_host.OnFloatFocusChanged (pane, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::FindWindowUnder
//
//  The topmost floating window other than the one dragged under a screen
//  point, or empty. Floating windows are owned by the debugger window, so
//  each is above it. A window whose panes are docked is hidden and kept for
//  reuse, and isn't counted. A window made without an HWND, as a test makes
//  one, is under the point when its rect holds it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FloatingPanes::FindWindowUnder (const std::wstring & window, POINT screenPx) const
{
    RECT  rect = {};



    for (HWND hwnd = GetTopWindow (nullptr); hwnd != nullptr; hwnd = GetWindow (hwnd, GW_HWNDNEXT))
    {
        for (const auto & [key, each] : m_windows)
        {
            if (key == window || each == nullptr || each->GetHwnd() != hwnd || !IsWindowVisible (hwnd))
            {
                continue;
            }

            rect = each->GetScreenRect();

            if (PtInRect (&rect, screenPx))
            {
                return key;
            }
        }
    }

    for (const auto & [key, each] : m_windows)
    {
        if (key == window || each == nullptr || each->GetHwnd() != nullptr)
        {
            continue;
        }

        rect = each->GetScreenRect();

        if (PtInRect (&rect, screenPx))
        {
            return key;
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::TrackDropWindow
//
//  The drag over floating window `target`, or over none when it is empty:
//  that window's site runs a drag of tab drops alone, for its guide and its
//  tab strip, and the window left behind ends its own.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::TrackDropWindow (const std::wstring & window, const std::wstring & target, POINT screenPx)
{
    DxuiDockSite    * site   = nullptr;
    POINT             client = screenPx;
    DxuiMouseEvent    ev;



    if (target != m_dropWindow)
    {
        EndDropWindow();
    }

    if (target.empty() || !m_windows.contains (target))
    {
        return;
    }

    site = &m_windows.at (target)->GetSite();

    if (!site->IsDragging())
    {
        site->SetDragMarksDrawnElsewhere (true);
        site->SetDragTabsOnly            (true);
        site->BeginGroupDrag             (m_windowPanes[window], GetActivePane (window));
    }

    m_dropWindow = target;

    if (m_windows.at (target)->GetHwnd() != nullptr)
    {
        ScreenToClient (m_windows.at (target)->GetHwnd(), &client);
    }
    else
    {
        client.x -= m_windows.at (target)->GetScreenRect().left;
        client.y -= m_windows.at (target)->GetScreenRect().top;
    }

    ev.kind        = DxuiMouseEventKind::Move;
    ev.positionDip = client;
    (void) site->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::EndDropWindow
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::EndDropWindow()
{
    DxuiDockSite  * site = m_windows.contains (m_dropWindow) ? &m_windows.at (m_dropWindow)->GetSite() : nullptr;



    if (site != nullptr)
    {
        site->CancelDrag();
        site->SetDragTabsOnly            (false);
        site->SetDragMarksDrawnElsewhere (false);
        m_windows.at (m_dropWindow)->Invalidate();
    }

    m_dropWindow.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::DropIntoWindow
//
//  The dragged window's panes become tabs of the window under the drop: at
//  the strip's gap over its tabs, or last on its guide's center. False when
//  the drop is on neither.
//
////////////////////////////////////////////////////////////////////////////////

bool FloatingPanes::DropIntoWindow (const std::wstring & window)
{
    DxuiDockSite              & site   = m_windows.at (m_dropWindow)->GetSite();
    const DxuiDockDropZone    * zone   = site.GetHoveredZone();
    DxuiPaneLayout            & layout = m_host.GetFloatDockSite()->EditPaneLayout();
    std::wstring                into   = layout.GetFloatingWindow (GetActivePane (m_dropWindow));
    size_t                      index  = SIZE_MAX;



    if (site.GetStripTargetGroup() >= 0)
    {
        index = (size_t) std::max (site.GetStripTargetIndex(), 0);
    }
    else if (zone == nullptr || zone->kind != DxuiDockDropZone::Kind::Tab)
    {
        return false;
    }

    return layout.FloatInto (m_windowPanes[window], into, index, GetActivePane (window));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::ShowDragMarks
//
//  The drop targets of a floating window's drag, drawn in an overlay above
//  the floating windows, which would cover them in the debugger window's
//  own paint.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::ShowDragMarks()
{
    HRESULT          hr     = S_OK;
    RECT             client = {};
    POINT            origin = {};
    HWND             owner  = m_host.GetFloatOwner();
    DxuiDockSite   & site   = *m_host.GetFloatDockSite();



    BAIL_OUT_IF (m_host.GetTheme() == nullptr, S_OK);

    site.SetDragMarksDrawnElsewhere (true);

    if (!m_dropWindow.empty() && m_windows.contains (m_dropWindow))
    {
        DxuiDockedWindow  & target = *m_windows.at (m_dropWindow);

        GetClientRect  (target.GetHwnd(), &client);
        ClientToScreen (target.GetHwnd(), &origin);
        OffsetRect     (&client, origin.x, origin.y);

        hr = m_dragOverlay.Show (owner, client, target.GetSite().GetDragMarks (*m_host.GetTheme()));
        CHRA (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    GetClientRect  (owner, &client);
    ClientToScreen (owner, &origin);
    OffsetRect     (&client, origin.x, origin.y);

    hr = m_dragOverlay.Show (owner, client, site.GetDragMarks (*m_host.GetTheme()));
    CHRA (hr);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::HideDragMarks
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::HideDragMarks()
{
    m_dragOverlay.Hide();
    m_host.GetFloatDockSite()->SetDragMarksDrawnElsewhere (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::DropCarriedTab
//
//  Remove the tab strip from a torn-off pane that is floating once its drag
//  ends.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::DropCarriedTab (const std::wstring & pane)
{
    DxuiDockSite  * site = FindSite (pane);



    if (site != nullptr)
    {
        site->SetCarriedPane (L"");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloatingPanes::SetFade
//
//  Fade the row of a floating pane's tab or title while it is dragged over a
//  tab strip, so that the strip under it is visible.
//
////////////////////////////////////////////////////////////////////////////////

void FloatingPanes::SetFade (const std::wstring & pane, bool on)
{
    DxuiDockedWindow  * window = Find (pane);



    if (window != nullptr)
    {
        window->SetHeaderFade (on);
    }
}
