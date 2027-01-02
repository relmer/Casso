#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Managers/ExplorerPickerMode.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerBar.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerSearch.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "CassoExplorer/Model/FocusRing.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerScreenPopup.h"
#include "CassoExplorer/CassoExplorerCommands.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Panes/ExplorerToolbars.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "CassoExplorer/Window/Managers/ExplorerTabManager.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Panes/ExplorerListBars.h"
#include "CassoExplorer/Window/Managers/ExplorerUndo.h"
#include "CassoExplorer/Window/Managers/ExplorerRename.h"
#include "CassoExplorer/Window/Panes/ExplorerStatusBar.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerMenus.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::ExplorerInput
//
////////////////////////////////////////////////////////////////////////////////

ExplorerInput::ExplorerInput (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::SetFocusPane
//
//  Keyboard focus. The toolbar is one pane, with its focused button in
//  m_toolbarFocus. A hidden preview's focus goes to the tree, and a hidden
//  tree's to the list.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerInput::SetFocusPane (ExplorerPane pane)
{
    if ((pane == ExplorerPane::Preview && !m_context.preview.IsShown())
        || (pane == ExplorerPane::PreviewToolbar && !m_context.preview.GetToolbar().IsVisible())
        || (pane == ExplorerPane::GoTo && m_context.preview.GetBarMode() != CassoExplorerCommands::kPreviewBarHex)
        || (pane == ExplorerPane::Search && m_context.preview.GetBarMode() != CassoExplorerCommands::kPreviewBarHex
                                         && m_context.preview.GetBarMode() != CassoExplorerCommands::kPreviewBarVariables))
    {
        pane = ExplorerPane::Tree;
    }

    if (pane == ExplorerPane::Tree && !m_context.prefs.navigationPane)
    {
        pane = ExplorerPane::List;
    }

    if (IsToolbarPane (pane) && !IsToolbarPane (m_focus))
    {
        m_focusBeforeBar = m_focus;
    }

    m_focus = pane;

    m_context.treePane.HandleFocusChanged     (pane == ExplorerPane::Tree);
    m_context.listPane.HandleFocusChanged     (pane == ExplorerPane::List);
    m_context.tabManager.HandleFocusChanged     (pane == ExplorerPane::Tabs);
    m_context.addressBar.HandleFocusChanged   (pane);
    m_context.pickerBar.HandleFocusChanged    (pane == ExplorerPane::PickerName);
    m_context.pickerSearch.HandleFocusChanged (pane == ExplorerPane::PickerSearch);
    m_context.pickerBar.SetButtonFocus        (pane == ExplorerPane::PickerButton ? m_pickerButton : -1);
    m_context.listPane.GetBars().SetBarFocus  (pane == ExplorerPane::ListBar ? m_listBar : -1);
    m_context.toolbars.GetNavToolbar().SetFocusIndex      (pane == ExplorerPane::Toolbar ? m_toolbarFocus : -1);
    m_context.toolbars.GetCommandBar().SetFocusIndex   (pane == ExplorerPane::CommandBar ? m_commandBarFocus : -1);
    m_context.preview.HandleFocusChanged  (pane);

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::IsToolbarPane
//
//  The navigation toolbar and the command bar.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::IsToolbarPane (ExplorerPane pane)
{
    return pane == ExplorerPane::Toolbar || pane == ExplorerPane::CommandBar;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::GetFocusStop
//
////////////////////////////////////////////////////////////////////////////////

FocusStop ExplorerInput::GetFocusStop() const
{
    switch (m_focus)
    {
        case ExplorerPane::Toolbar: return FocusStop { FocusStop::Kind::ToolbarEntry, m_toolbarFocus };
        case ExplorerPane::CommandBar: return FocusStop { FocusStop::Kind::CommandBarEntry, m_commandBarFocus };
        case ExplorerPane::PreviewToolbar: return FocusStop { FocusStop::Kind::PreviewToolbarEntry, m_context.preview.GetBarFocus() };
        case ExplorerPane::Search:         return FocusStop { FocusStop::Kind::PreviewToolbarEntry, m_context.preview.GetPreviewStopIndex (CassoExplorerCommands::kFind) };
        case ExplorerPane::GoTo:           return FocusStop { FocusStop::Kind::PreviewToolbarEntry, m_context.preview.GetPreviewStopIndex (CassoExplorerCommands::kGoToOffset) };
        case ExplorerPane::Address: return FocusStop { FocusStop::Kind::Address };
        case ExplorerPane::Tabs:    return FocusStop { FocusStop::Kind::Tabs };
        case ExplorerPane::List:    return FocusStop { FocusStop::Kind::List };
        case ExplorerPane::Preview: return FocusStop { FocusStop::Kind::Preview };
        case ExplorerPane::PickerSearch: return FocusStop { FocusStop::Kind::PickerSearch };
        case ExplorerPane::PickerName:   return FocusStop { FocusStop::Kind::PickerName };
        case ExplorerPane::PickerButton: return FocusStop { FocusStop::Kind::PickerButton, m_pickerButton };
        case ExplorerPane::ListBar:      return FocusStop { FocusStop::Kind::ListBar, m_listBar };
        default:            return FocusStop { FocusStop::Kind::Tree };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::SetFocusStop
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerInput::SetFocusStop (const FocusStop & stop)
{
    switch (stop.kind)
    {
        case FocusStop::Kind::ToolbarEntry:
            m_toolbarFocus = stop.entry;
            SetFocusPane (ExplorerPane::Toolbar);
            break;

        case FocusStop::Kind::CommandBarEntry:
            m_commandBarFocus = stop.entry;
            SetFocusPane (ExplorerPane::CommandBar);
            break;

        case FocusStop::Kind::PreviewToolbarEntry:
            m_context.preview.SetBarFocus (stop.entry);
            SetFocusPane ((stop.entry == m_context.preview.GetPreviewStopIndex (CassoExplorerCommands::kFind))       ? ExplorerPane::Search
                        : (stop.entry == m_context.preview.GetPreviewStopIndex (CassoExplorerCommands::kGoToOffset)) ? ExplorerPane::GoTo
                                                                                             : ExplorerPane::PreviewToolbar);
            break;

        case FocusStop::Kind::Address: SetFocusPane (ExplorerPane::Address); break;
        case FocusStop::Kind::Tabs:    SetFocusPane (ExplorerPane::Tabs);    break;
        case FocusStop::Kind::List:    SetFocusPane (ExplorerPane::List);    break;
        case FocusStop::Kind::Preview: SetFocusPane (ExplorerPane::Preview); break;
        case FocusStop::Kind::PickerSearch: m_context.pickerSearch.Focus(); break;
        case FocusStop::Kind::PickerName:   SetFocusPane (ExplorerPane::PickerName); break;

        case FocusStop::Kind::PickerButton:
            m_pickerButton = stop.entry;
            SetFocusPane (ExplorerPane::PickerButton);
            break;

        case FocusStop::Kind::ListBar:
            m_listBar = stop.entry;
            SetFocusPane (ExplorerPane::ListBar);
            break;

        default:                      SetFocusPane (ExplorerPane::Tree);    break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::RouteCommandBarKey
//
//  As on the navigation toolbar: an open drop-down takes every key, Enter,
//  Space and Down press the button, and Left and Right step along the bar to
//  the next button that can be used, wrapping at the ends as a toolbar does.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::RouteCommandBarKey (const DxuiKeyEvent & ev)
{
    int  count = m_context.toolbars.GetCommandBar().GetEntryCount();
    int  step  = (ev.vk == VK_RIGHT) ? 1 : -1;
    int  at    = m_commandBarFocus;
    int  tries = 0;



    if (m_context.toolbars.GetCommandBar().OwnsKeyboard())
    {
        return m_context.toolbars.GetCommandBar().HandleKey (ev.vk);
    }

    switch (ev.vk)
    {
        case VK_RETURN:
        case VK_SPACE:
        case VK_DOWN:
            m_context.toolbars.GetCommandBar().ActivateFocused();
            return true;

        case VK_LEFT:
        case VK_RIGHT:
            for (tries = 0; tries < count; tries++)
            {
                at = (at + step + count) % count;

                if (m_context.commandManager.IsCommandBarEntryAvailable (at))
                {
                    SetFocusStop (FocusStop { FocusStop::Kind::CommandBarEntry, at });
                    break;
                }
            }

            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::BuildFocusStops
//
//  A disabled toolbar button, such as Back with no history, is not a stop,
//  as disabled controls are not tab stops in Windows.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FocusStop> ExplorerInput::BuildFocusStops() const
{
    std::vector<bool>       enabled;
    std::vector<bool>       previewEnabled;
    std::vector<bool>       commandEnabled;
    std::vector<FocusStop>  stops;



    for (int i = 0; i < m_context.toolbars.GetNavToolbar().GetEntryCount(); i++)
    {
        enabled.push_back (m_context.commandManager.IsToolbarEntryAvailable (i));
    }

    for (int id : m_context.preview.GetBarCommandIds())
    {
        previewEnabled.push_back (m_context.commandManager.IsEnabled (id));
    }

    if (m_context.preview.IsExpanded())
    {
        return FocusRing::BuildExpandedStops (previewEnabled);
    }

    for (int i = 0; i < m_context.toolbars.GetCommandBar().GetEntryCount(); i++)
    {
        commandEnabled.push_back (m_context.commandManager.IsCommandBarEntryAvailable (i));
    }

    stops = FocusRing::BuildStops (enabled, m_context.preview.IsShown(), previewEnabled, commandEnabled, m_context.prefs.navigationPane);

    //  A picker's search box sits above the list, and its bar along the
    //  bottom of the window comes last.
    if (m_context.pickerSearch.HasBox())
    {
        stops.insert (std::find (stops.begin(), stops.end(), FocusStop { FocusStop::Kind::List }), FocusStop { FocusStop::Kind::PickerSearch });
    }

    //  An infobar above the list, while it has a button.
    for (int i = 0; i < ExplorerListBars::kBarCount; i++)
    {
        const DxuiInfoBar  & bar = m_context.listPane.GetBars().GetBar (i);

        if (bar.IsVisible() && bar.IsFocusable())
        {
            stops.insert (std::find (stops.begin(), stops.end(), FocusStop { FocusStop::Kind::List }), FocusStop { FocusStop::Kind::ListBar, i });
        }
    }

    if (m_context.pickerBar.HasNameBox())
    {
        stops.push_back (FocusStop { FocusStop::Kind::PickerName });
    }

    for (int i = 0; i < m_context.pickerBar.GetButtonCount(); i++)
    {
        if (m_context.pickerBar.IsButtonEnabled (i))
        {
            stops.push_back (FocusStop { FocusStop::Kind::PickerButton, i });
        }
    }

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::RouteToolbarKey
//
//  Enter, Space or Down presses the focused button; Left and Right walk the
//  strip's usable buttons and stop at its ends. A picker or a flyout opened
//  from the keyboard owns every key until it closes.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::RouteToolbarKey (bool preview, const DxuiKeyEvent & ev)
{
    DxuiToolbar &  toolbar = preview ? m_context.preview.GetToolbar() : m_context.toolbars.GetNavToolbar();



    if (toolbar.OwnsKeyboard())
    {
        return toolbar.HandleKey (ev.vk);
    }

    switch (ev.vk)
    {
        case VK_RETURN:
        case VK_SPACE:
        case VK_DOWN:
            toolbar.ActivateFocused();
            return true;

        case VK_LEFT:
        case VK_RIGHT:
            StepToolbarFocus (preview, ev.vk == VK_RIGHT);
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::StepToolbarFocus
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerInput::StepToolbarFocus (bool preview, bool forward)
{
    std::vector<int>  ids;
    int               step = forward ? 1 : -1;
    int               at   = (preview ? m_context.preview.GetBarFocus() : m_toolbarFocus) + step;



    if (preview)
    {
        ids = m_context.preview.GetBarCommandIds();
    }
    else
    {
        for (int i = 0; i < m_context.toolbars.GetNavToolbar().GetEntryCount(); i++)
        {
            ids.push_back (m_context.toolbars.GetNavToolbar().GetEntryCommandId (i));
        }
    }

    while (at >= 0 && at < (int) ids.size())
    {
        if (preview ? m_context.commandManager.IsEnabled (ids[(size_t) at]) : m_context.commandManager.IsToolbarEntryAvailable (at))
        {
            SetFocusStop (FocusStop { preview ? FocusStop::Kind::PreviewToolbarEntry : FocusStop::Kind::ToolbarEntry, at });
            return;
        }

        at += step;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::RouteToControls
//
//  A move or the pointer's exit is offered to every such control, so the
//  hover on a control the pointer left is cleared, and isn't consumed. A
//  press, a release or the wheel is offered to the controls under the
//  pointer until one takes it.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::RouteToControls (const DxuiMouseEvent & ev)
{
    DxuiPanel      & panel   = m_context.window.GetChildPanel();
    bool             hover   = ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave;
    bool             handled = false;
    bool             over    = false;
    bool             changed = false;
    uint64_t         before  = 0;
    uint64_t         after   = 0;
    IDxuiControl   * under   = nullptr;



    for (size_t index = panel.GetChildCount(); index > 0 && !handled; index--)
    {
        IDxuiControl  * child  = panel.GetChild (index - 1);
        bool            routed = child->IsVisible() && child->IsEnabled();
        bool            inside = routed && ev.kind != DxuiMouseEventKind::Leave && ExplorerLayout::Contains (child->GetBounds(), ev.positionDip);

        over  = over || inside;
        under = (inside && under == nullptr) ? child : under;

        if (routed && hover)
        {
            //  A control that reports its hover is repainted only when the
            //  hover changed; any other, while the pointer is or was over it.
            bool  known = child->TryGetHoverState (before);

            m_context.window.OfferMouse (*child, ev);

            known   = known && child->TryGetHoverState (after);
            changed = changed || (known ? before != after : (inside || child == m_overChild));
        }
        else if (inside)
        {
            //  The press is the control's before it is offered, so a handler
            //  that opens a menu can end it with ReleasePressed.
            m_pressed = (ev.kind == DxuiMouseEventKind::Down) ? child : m_pressed;
            handled   = m_context.window.OfferMouse (*child, ev);
            m_pressed = (!handled && m_pressed == child) ? nullptr : m_pressed;
        }
    }

    //  A repaint for a hover that began, moved or ended.
    if (handled || (hover ? (changed || under != m_overChild) : (over || m_overControl)))
    {
        m_context.window.Invalidate();
    }

    m_overControl = over;
    m_overChild   = hover ? under : m_overChild;

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::RouteToPressed
//
//  The release or the pointer leaving the window ends the press. The
//  pointer leaving is offered to every control after, so it isn't taken.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::RouteToPressed (const DxuiMouseEvent & ev)
{
    IDxuiControl  * pressed = m_pressed;



    if (pressed == nullptr || ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel)
    {
        return false;
    }

    if (ev.kind != DxuiMouseEventKind::Move)
    {
        m_pressed = nullptr;
    }

    m_context.window.OfferMouse (*pressed, ev);
    m_context.window.Invalidate();

    return ev.kind != DxuiMouseEventKind::Leave;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::RouteToCapture
//
//  A press the control takes is its press, as one under the pointer is.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::RouteToCapture (const DxuiMouseEvent & ev)
{
    IDxuiControl  * holder  = m_context.window.GetCaptureHolder();
    bool            handled = false;



    if (holder == nullptr)
    {
        return false;
    }

    m_pressed = (ev.kind == DxuiMouseEventKind::Down) ? holder : m_pressed;
    handled   = m_context.window.OfferMouse (*holder, ev);
    m_pressed = (!handled && m_pressed == holder) ? nullptr : m_pressed;

    m_context.window.Invalidate();

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::HandleMouse
//
//  A control that took a press has each event until the button comes up,
//  and a control with the mouse captured, as for an open menu or a rename,
//  is offered each event next. The rest go to the control under the pointer.
//  The tips, the scrollbars' hover and the gestures of the whole window are
//  here as well.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::HandleMouse (const DxuiMouseEvent & ev)
{
    POINT  point = ev.positionDip;
    bool   press = ev.kind == DxuiMouseEventKind::Down;



    m_context.window.ArmTick();

    if (press)
    {
        NoteInput();
    }

    m_context.treePane.UpdateLabelTip (ev);
    m_context.preview.GetListing().UpdateValueTipAt (ev);
    m_context.preview.GetText().UpdateTipAt (ev);

    //  A five-button mouse's back and forward buttons move through the tab's
    //  history wherever the pointer is, as in Explorer.
    if (ev.kind == DxuiMouseEventKind::Up && (ev.button == DxuiMouseButton::Back || ev.button == DxuiMouseButton::Forward))
    {
        m_context.commandManager.Dispatch (ev.button == DxuiMouseButton::Back ? CassoExplorerCommands::kBack : CassoExplorerCommands::kForward);
        return true;
    }

    //  A scrollbar widens while the pointer is over it, as Explorer's do, and
    //  narrows again when the pointer moves off it or out of the window.
    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
    {
        POINT  at      = (ev.kind == DxuiMouseEventKind::Leave) ? POINT { -1, -1 } : point;
        int    changed = (int) m_context.preview.UpdateScrollbarHover (at)
                       | (int) m_context.listPane.UpdateScrollbarHover (at)
                       | (int) m_context.treePane.UpdateScrollbarHover (at);

        if (changed != 0)
        {
            m_context.window.Invalidate();
        }
    }

    //  The release of a right-click is offered only to the control with the
    //  press. When that control has no use for it, the window opens the menu
    //  of the control under the pointer.
    if (ev.IsRightRelease() && m_pressed != nullptr)
    {
        IDxuiControl  * pressed = m_pressed;

        m_pressed = nullptr;
        m_context.window.Invalidate();

        return m_context.window.OfferMouse (*pressed, ev);
    }

    if (RouteToPressed (ev) || RouteToCapture (ev))
    {
        return true;
    }

    //  The wheel zooms the open popup wherever the pointer is.
    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal && m_context.screenPopup.IsOpen())
    {
        m_context.screenPopup.ZoomBy (ev.wheelDelta);
        return true;
    }

    //  Ctrl with the wheel over the preview zooms it, as in a browser. Over a
    //  map, the map zooms instead.
    if (ev.kind == DxuiMouseEventKind::Wheel && ev.ctrl && !ev.wheelHorizontal
        && m_context.preview.IsOverPane (point) && !m_context.preview.IsOverMap (point))
    {
        m_zoomWheelNotches += ev.wheelDelta;

        //  Notches already waiting are taken with this one, so a hard spin
        //  zooms once to where it ends rather than once for each notch.
        for (MSG waiting; PeekMessageW (&waiting, m_context.window.GetHwnd(), WM_MOUSEWHEEL, WM_MOUSEWHEEL, PM_NOREMOVE)
                          && (GET_KEYSTATE_WPARAM (waiting.wParam) & MK_CONTROL) != 0; )
        {
            PeekMessageW (&waiting, m_context.window.GetHwnd(), WM_MOUSEWHEEL, WM_MOUSEWHEEL, PM_REMOVE);
            m_zoomWheelNotches += (float) GET_WHEEL_DELTA_WPARAM (waiting.wParam) / WHEEL_DELTA;
        }

        if (std::abs (m_zoomWheelNotches) >= 1.0f)
        {
            int  notches = (int) m_zoomWheelNotches;

            m_zoomWheelNotches -= (float) notches;
            m_context.preview.SetPreviewZoom (m_context.preview.GetShownZoom() + notches * ExplorerCommandManager::kPreviewZoomStep, point);
        }

        return true;
    }

    //  Ctrl with the wheel over the list sizes its icons, as in File Explorer.
    if (ev.kind == DxuiMouseEventKind::Wheel && ev.ctrl && !ev.wheelHorizontal
        && ExplorerLayout::Contains (m_context.listPane.GetListView()->GetBounds(), point))
    {
        auto  IsIconView = [] (DxuiListView::View view)
        {
            return view == DxuiListView::View::ExtraLargeIcons || view == DxuiListView::View::LargeIcons
                || view == DxuiListView::View::MediumIcons     || view == DxuiListView::View::SmallIcons;
        };

        m_iconWheelNotches += ev.wheelDelta;

        //  Notches already waiting are taken with this one, so a hard spin goes
        //  straight to where it ends, as File Explorer's does.
        for (MSG waiting; PeekMessageW (&waiting, m_context.window.GetHwnd(), WM_MOUSEWHEEL, WM_MOUSEWHEEL, PM_NOREMOVE)
                          && (GET_KEYSTATE_WPARAM (waiting.wParam) & MK_CONTROL) != 0; )
        {
            PeekMessageW (&waiting, m_context.window.GetHwnd(), WM_MOUSEWHEEL, WM_MOUSEWHEEL, PM_REMOVE);
            m_iconWheelNotches += (float) GET_WHEEL_DELTA_WPARAM (waiting.wParam) / WHEEL_DELTA;
        }

        if (std::abs (m_iconWheelNotches) >= 1.0f)
        {
            int                 notches = (int) m_iconWheelNotches;
            DxuiListView::View  view    = m_context.listPane.GetColumns().GetView();

            m_iconWheelNotches -= (float) notches;

            if (m_context.listPane.GetColumns().StepIconSize (notches))
            {
                m_context.toolbars.ShowViewOnButton();
                m_context.listPane.SizeListIcons();

                //  Among the icon views only the icons change; any other view is
                //  laid out from its rows.
                if (IsIconView (view) && IsIconView (m_context.listPane.GetColumns().GetView()))
                {
                    m_context.listPane.RefreshListIcons();
                }
                else
                {
                    m_context.listPane.FillList();
                }

                m_context.window.Invalidate();
            }
        }

        return true;
    }

    //  The wheel over a disk image's preview scrolls its thumbnail away
    //  before the catalog under it.
    if (m_context.preview.HandleWheel (ev))
    {
        m_context.window.Invalidate();
        return true;
    }

    //  A right-click on a scrollbar opens the bar's menu, as Windows' bars
    //  do.
    if (press && ev.button == DxuiMouseButton::Right && m_context.menus.ShowScrollbarMenu (ev))
    {
        return true;
    }

    m_context.treePane.UpdateTip   (ev, point);
    m_context.statusBar.UpdateTip  (ev, point);
    m_context.listPane.UpdateTip   (ev, point);

    if (RouteToControls (ev))
    {
        return true;
    }

    return m_context.listPane.HandleMessageMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR ExplorerInput::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = m_context.layout.GetTreeSplitter()->GetCursorForPoint (clientPx);



    //  An open menu has the mouse while it is open, and the pointer over it is
    //  the arrow, whatever the window has under the menu.
    if (m_context.window.GetPopupHost() != nullptr && m_context.window.GetPopupHost()->GetContextMenu().IsVisible())
    {
        return IDC_ARROW;
    }

    //  The zoom's button and panel are drawn over the preview.
    if (m_context.statusBar.IsOverZoom (clientPx))
    {
        return IDC_ARROW;
    }

    if (cursor == nullptr)
    {
        cursor = m_context.preview.GetCursorForPoint (clientPx);
    }

    if (cursor == nullptr)
    {
        cursor = m_context.addressBar.GetCursorForPoint (clientPx);
    }

    if (cursor == nullptr && m_context.layout.GetPreviewSplitter()->IsVisible())
    {
        cursor = m_context.layout.GetPreviewSplitter()->GetCursorForPoint (clientPx);
    }

    if (cursor == nullptr)
    {
        cursor = m_context.preview.GetPicture().GetCursorForPoint (clientPx);
    }

    if (cursor == nullptr)
    {
        cursor = m_context.listPane.GetCursorForPoint (clientPx);
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::TryToolbarMenuKey
//
//  Keys go to an open drop-down on any of the toolbars before the focused
//  pane, since a click on a toolbar button doesn't move the focus. The
//  window's shortcuts, Tab and the Alt keys are passed over.
//
//  Characters are dropped while a menu is open. So is the one a Space sends
//  after it closes the menu.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::TryToolbarMenuKey (const DxuiKeyEvent & ev)
{
    DxuiToolbar  * open    = nullptr;
    bool           isTaken = false;



    for (DxuiToolbar * bar : { &m_context.toolbars.GetCommandBar(), &m_context.toolbars.GetNavToolbar(), &m_context.preview.GetToolbar() })
    {
        open = (open == nullptr && bar->OwnsKeyboard()) ? bar : open;
    }

    if (ev.kind == DxuiKeyEventKind::Char)
    {
        isTaken          = open != nullptr || (m_dropsMenuSpace && ev.vk == L' ');
        m_dropsMenuSpace = false;

        return isTaken;
    }

    if (ev.kind != DxuiKeyEventKind::Down)
    {
        return false;
    }

    m_dropsMenuSpace = false;

    if (open == nullptr || ev.alt || ev.vk == VK_TAB || CassoExplorerCommands::TranslateKey (ev.vk, ev.ctrl, ev.alt, ev.shift) != 0)
    {
        return false;
    }

    m_dropsMenuSpace = ev.vk == VK_SPACE;
    isTaken          = open->HandleKey (ev.vk);

    m_context.window.Invalidate();

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::HandleKey
//
//  Command keys first, then the menu bar's mnemonics and its open dropdown,
//  then Tab between panes, and the rest to the focused pane.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::HandleKey (const DxuiKeyEvent & ev)
{
    int   command = 0;
    bool  handled = false;



    m_context.window.ArmTick();

    if (ev.kind == DxuiKeyEventKind::Down)
    {
        NoteInput();
    }

    //  Alt+Enter opens a Properties dialog from inside this key-down, and the
    //  dialog's message loop would take the WM_SYSCHAR TranslateMessage has
    //  already queued for it as a menu mnemonic with no match, and beep. Casso
    //  Explorer has no Enter mnemonic, so the character is dropped.
    if (ev.kind == DxuiKeyEventKind::Down && ev.alt && ev.vk == VK_RETURN)
    {
        MSG  pending = {};

        PeekMessageW (&pending, m_context.window.GetHwnd(), WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE);
    }

    if (m_context.tabManager.HandleEscapeKey (ev))
    {
        return true;
    }

    //  Esc on a toolbar button with no menu open returns the keyboard to
    //  where it was before the toolbar.
    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && IsToolbarPane (m_focus)
        && !m_context.toolbars.GetCommandBar().OwnsKeyboard() && !m_context.toolbars.GetNavToolbar().OwnsKeyboard())
    {
        SetFocusPane (m_focusBeforeBar);
        return true;
    }

    //  A rename in place has every key.
    if (m_context.rename.IsRenaming())
    {
        m_context.rename.HandleRenameKey (ev);
        return true;
    }

    if (TryToolbarMenuKey (ev))
    {
        return true;
    }

    if (TryListBarKey (ev))
    {
        return true;
    }

    //  Space on a disk image opens its screen at 100%, and the open popup has
    //  the keys that close it.
    if (m_context.screenPopup.HandleKey (ev))
    {
        return true;
    }

    //  The search box takes keys and characters first while it has focus;
    //  Tab and the keys it has no use for continue as usual.
    if (m_focus == ExplorerPane::LocationSearch)
    {
        handled = m_context.addressBar.HandleFindBoxKey (ev);

        if (handled || ev.kind != DxuiKeyEventKind::Down)
        {
            m_context.window.Invalidate();
            return handled;
        }
    }

    //  A save form's file name box, as the search box above.
    if (m_focus == ExplorerPane::PickerName)
    {
        handled = m_context.pickerBar.HandleNameKey (ev);

        if (handled || ev.kind != DxuiKeyEventKind::Down)
        {
            m_context.window.Invalidate();
            return handled;
        }
    }

    //  A picker's search box above the list, as the search box above.
    if (m_focus == ExplorerPane::PickerSearch)
    {
        handled = m_context.pickerSearch.HandleKey (ev);

        if (handled || ev.kind != DxuiKeyEventKind::Down)
        {
            m_context.window.Invalidate();
            return handled;
        }
    }

    if (m_focus == ExplorerPane::Search || m_focus == ExplorerPane::GoTo)
    {
        handled = m_context.preview.GetFind().HandleBoxKey (m_focus, ev);

        if (handled || ev.kind != DxuiKeyEventKind::Down)
        {
            m_context.window.Invalidate();
            return handled;
        }
    }

    //  While the address bar is being edited, keys and characters go to its
    //  text field first; the keys it leaves, Tab and Ctrl+T among them, carry
    //  on as usual.
    if (m_focus == ExplorerPane::Address && m_context.addressBar.IsEditing())
    {
        handled = m_context.addressBar.HandleKey (ev);

        if (handled || ev.kind != DxuiKeyEventKind::Down)
        {
            m_context.window.Invalidate();
            return handled;
        }
    }

    //  Enter on a file expands its preview, when Options sets it to.
    if (m_focus == ExplorerPane::List && !m_context.IsPicker() && m_context.preview.HandleEnterKey (ev))
    {
        m_context.window.Invalidate();
        return true;
    }

    //  An expanded preview's Esc, Left and Right.
    if (m_context.preview.HandleExpandedKey (ev, m_focus))
    {
        m_context.window.Invalidate();
        return true;
    }

    //  The preview's shortcuts, for an archive's files and a message.
    if (m_focus == ExplorerPane::Preview && m_context.preview.HandleShortcutKey (ev))
    {
        return true;
    }

    //  A character typed at the file list jumps to a row. It has to reach the
    //  list before characters are turned away below.
    if (ev.kind == DxuiKeyEventKind::Char && m_focus == ExplorerPane::List)
    {
        return m_context.listPane.HandleCharKey (ev);
    }

    if (ev.kind != DxuiKeyEventKind::Down)
    {
        return false;
    }

    //  Ctrl+Z on the files undoes the last file operation; in a text box it is
    //  the box's own, which has the keys before this.
    if (ev.ctrl && !ev.alt && !ev.shift && ev.vk == 'Z' && (m_focus == ExplorerPane::List || m_focus == ExplorerPane::Tree) && !m_context.rename.IsRenaming())
    {
        m_context.undo.UndoLast();
        return true;
    }

    command = CassoExplorerCommands::TranslateKey (ev.vk, ev.ctrl, ev.alt, ev.shift);

    if (command != 0)
    {
        m_context.commandManager.Dispatch (command);
        return true;
    }

    //  Esc closes a picker, once nothing above had a use for it.
    if (m_context.pickerMode.HandleKey (ev))
    {
        return true;
    }

    if (m_context.toolbars.TryMenuBarKey (ev, handled))
    {
        return handled;
    }

    //  F10 moves the keyboard to the command bar's first button, +New, as
    //  File Explorer does.
    if (ev.vk == VK_F10 && !ev.shift && !ev.ctrl && !ev.alt)
    {
        for (int entry = 0; entry < m_context.toolbars.GetCommandBar().GetEntryCount(); entry++)
        {
            if (m_context.commandManager.IsCommandBarEntryAvailable (entry))
            {
                SetFocusStop (FocusStop { FocusStop::Kind::CommandBarEntry, entry });
                break;
            }
        }

        return true;
    }

    //  The Menu key and Shift+F10 open the tab strip's, the address bar's and
    //  the preview's menus. The list's and the tree's are below. A text box, a
    //  hex preview and a text preview have theirs from Dxui, before this.
    if (ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_APPS || (ev.vk == VK_F10 && ev.shift && !ev.ctrl && !ev.alt))
        && ((m_focus == ExplorerPane::Tabs    && m_context.tabManager.ShowKeyboardMenu())
         || (m_focus == ExplorerPane::Address && m_context.addressBar.ShowKeyboardMenu())
         || (m_focus == ExplorerPane::Preview && m_context.preview.ShowKeyboardMenu())))
    {
        return true;
    }

    if (m_focus == ExplorerPane::List && m_context.listPane.HandleShortcutKey (ev))
    {
        return true;
    }

    //  The same keys on the tree act on its selected node.
    if (m_focus == ExplorerPane::Tree && m_context.treePane.TryShortcutKey (ev, handled))
    {
        return handled;
    }

    //  The preview's stops inside it come before the walk moves on.
    if (ev.vk == VK_TAB && !ev.ctrl && m_focus == ExplorerPane::Preview && m_context.preview.HandleTabKey (ev))
    {
        m_context.window.Invalidate();
        return true;
    }

    //  The buttons of the CassoLink empty state and of the Drive Test page are
    //  stops inside the list pane.
    if (ev.vk == VK_TAB && !ev.ctrl && m_focus == ExplorerPane::List
        && (m_context.listPane.GetLinkEmptyState().HandleTabKey (ev) || m_context.listPane.GetDriveTestPage().HandleTabKey (ev)))
    {
        return true;
    }

    //  Tab moves through the enabled toolbar buttons, the address bar, the tab
    //  strip, the tree, the list and the preview, in the order FocusRing
    //  defines.
    if (ev.vk == VK_TAB && !ev.ctrl)
    {
        FocusStop  next = FocusRing::GetNext (BuildFocusStops(), GetFocusStop(), !ev.shift);

        SetFocusStop (next);

        //  A pane with stops inside it starts at the one the walk's direction
        //  calls for.
        if (next.kind == FocusStop::Kind::Preview)
        {
            m_context.preview.HandleFocusEntered (!ev.shift);
        }
        else if (next.kind == FocusStop::Kind::ListBar)
        {
            m_context.listPane.GetBars().GetBar (next.entry).OnFocusEntered (!ev.shift);
        }
        else if (next.kind == FocusStop::Kind::List)
        {
            m_context.listPane.GetLinkEmptyState().HandleFocusEntered (!ev.shift);
            m_context.listPane.GetDriveTestPage().HandleFocusEntered  (!ev.shift);
        }

        return true;
    }

    switch (m_focus)
    {
        case ExplorerPane::Toolbar: handled = RouteToolbarKey (false, ev); break;
        case ExplorerPane::CommandBar: handled = RouteCommandBarKey (ev);  break;
        case ExplorerPane::PreviewToolbar: handled = RouteToolbarKey (true, ev); break;
        case ExplorerPane::Search:                                               break;
        case ExplorerPane::GoTo:                                                 break;
        case ExplorerPane::Address: handled = m_context.addressBar.HandleKey (ev); break;
        case ExplorerPane::LocationSearch: handled = m_context.addressBar.HandleFindBoxKey (ev);  break;
        case ExplorerPane::PickerName:                                           break;
        case ExplorerPane::PickerSearch:                                         break;
        case ExplorerPane::PickerButton: handled = m_context.pickerBar.HandleButtonKey (m_pickerButton, ev); break;
        case ExplorerPane::ListBar:                                              break;
        case ExplorerPane::Tabs:    handled = m_context.tabManager.HandleKey (ev); break;
        case ExplorerPane::Tree:    handled = m_context.treePane.HandleKey (ev); break;
        case ExplorerPane::List:    handled = m_context.listPane.HandleKey (ev); break;
        case ExplorerPane::Preview: handled = m_context.preview.HandleKey (ev); break;
    }

    if (ev.vk == VK_BACK && !handled)
    {
        m_context.commandManager.Dispatch (CassoExplorerCommands::kUp);
        handled = true;
    }

    m_context.window.Invalidate();

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::TryListBarKey
//
//  The keys of the focused infobar above the list. The keyboard moves to the
//  list when the infobar is hidden, by the key or since the last one.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerInput::TryListBarKey (const DxuiKeyEvent & ev)
{
    DxuiInfoBar  & bar       = m_context.listPane.GetBars().GetBar (m_listBar);
    bool           isHandled = false;



    if (m_focus != ExplorerPane::ListBar)
    {
        return false;
    }

    isHandled = bar.OnKey (ev);

    if (bar.GetFocusStop() < 0 && m_focus == ExplorerPane::ListBar)
    {
        SetFocusPane (ExplorerPane::List);
    }

    m_context.window.Invalidate();

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::NoteInput
//
//  After a click or key press with the Casso node in the active tab, the
//  known folders' thumbnails start at once.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerInput::NoteInput()
{
    m_hasInput = true;

    m_context.folderSync.UpdateThumbnailFolders (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::GetFocusedControl
//
//  The focused pane's control, where routing of a standard command such as
//  Copy or Select all starts.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * ExplorerInput::GetFocusedControl() const
{
    switch (m_focus)
    {
        case ExplorerPane::Tabs:    return m_context.tabManager.GetControl();
        case ExplorerPane::Tree:    return m_context.treePane.GetControl();
        case ExplorerPane::List:    return m_context.listPane.GetControl();
        case ExplorerPane::Preview: return m_context.preview.GetFocusedControl();
        default:            return nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInput::GetKeyboardControl
//
//  The control whose menu the Menu key and Shift+F10 open: the focused
//  pane's, or the address bar while its path is being edited.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * ExplorerInput::GetKeyboardControl() const
{
    return (m_focus == ExplorerPane::Address) ? m_context.addressBar.GetControl() : GetFocusedControl();
}
