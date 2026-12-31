#include "Pch.h"

#include "Window/DxuiMouseRouter.h"
#include "Core/DxuiInputState.h"
#include "Core/IDxuiControl.h"
#include "Widgets/DxuiInfoTip.h"
#include "Widgets/DxuiMenuBar.h"
#include "Widgets/DxuiTextInput.h"
#include "Widgets/DxuiPopupMenu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::OnButton
//
//  A press or release at the message's client point.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiMouseRouter::OnButton (DxuiMouseEventKind kind, DxuiMouseButton button, LPARAM lParam)
{
    return Dispatch (kind, button, (int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam), 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::OnMove
//
//  WM_MOUSEMOVE has the held-button state in wParam (MK_LBUTTON). A move
//  with the button held is reported with Left, so a scrollbar thumb or
//  selection drag doesn't read its first move as a release. So is one with
//  the middle button down, in a window that uses it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiMouseRouter::OnMove (WPARAM wParam, LPARAM lParam)
{
    bool             isMiddle = m_isMiddleUsed && (wParam & MK_MBUTTON) != 0;
    DxuiMouseButton  button   = (wParam & MK_LBUTTON) ? DxuiMouseButton::Left : isMiddle ? DxuiMouseButton::Middle : DxuiMouseButton::None;



    return OnButton (DxuiMouseEventKind::Move, button, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::OnWheel
//
//  WM_MOUSEWHEEL has the point in screen coordinates; it is converted to the
//  client space the controls hit-test in.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiMouseRouter::OnWheel (WPARAM wParam, LPARAM lParam, bool horizontal)
{
    HWND               hwnd   = m_host.GetMouseHwnd();
    POINT              point  = { (int) (short) LOWORD (lParam), (int) (short) HIWORD (lParam) };
    float              notch  = (float) GET_WHEEL_DELTA_WPARAM (wParam) / (float) WHEEL_DELTA;
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    if (hwnd != nullptr)
    {
        ScreenToClient (hwnd, &point);
    }

    //  The message's flags are the keys as they were when the wheel turned.
    m_wheelCtrl = (GET_KEYSTATE_WPARAM (wParam) & MK_CONTROL) != 0;

    result = Dispatch (DxuiMouseEventKind::Wheel, DxuiMouseButton::None, point.x, point.y, notch, horizontal);

    m_wheelCtrl = false;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::SendMouseLeave
//
//  A drag that began in the window and has its capture goes on getting
//  moves, so WM_MOUSELEAVE is passed over then. A drag out to another
//  program, as a file dragged from a list is, takes the capture away, and
//  the hover, tip or preview under the pointer ends here.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiMouseRouter::SendMouseLeave (bool hasCapture)
{
    if (hasCapture && DxuiInputState::IsKeyDown (VK_LBUTTON))
    {
        return;
    }

    (void) Dispatch (DxuiMouseEventKind::Leave, DxuiMouseButton::None, kNowherePx, kNowherePx, 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::Dispatch
//
//  A client-pixel DxuiMouseEvent with the live modifier state, routed to the
//  modal overlay when one is up, and otherwise to the control tree.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiMouseRouter::Dispatch (DxuiMouseEventKind kind, DxuiMouseButton button, int x, int y, float wheelDelta, bool wheelHorizontal)
{
    DxuiMouseEvent                  ev;
    DxuiMessageResult               result    = DxuiMessageResult::NotHandled;
    bool                            isRight   = false;
    bool                            isRightUp = false;
    DxuiContextMenuRequest          request;
    std::vector<DxuiPopupMenuItem>  items;
    POINT                           at        = {};



    ev.kind            = kind;
    ev.button          = button;
    ev.positionDip     = { x, y };
    ev.wheelDelta      = wheelDelta;
    ev.wheelHorizontal = wheelHorizontal;
    ev.shift           = DxuiInputState::IsKeyDown (VK_SHIFT);
    ev.ctrl            = m_wheelCtrl || DxuiInputState::IsKeyDown (VK_CONTROL);
    ev.alt             = DxuiInputState::IsKeyDown (VK_MENU);
    isRight            = kind == DxuiMouseEventKind::Down && button == DxuiMouseButton::Right;
    isRightUp          = kind == DxuiMouseEventKind::Up && button == DxuiMouseButton::Right;
    request.pointPx    = { x, y };

    m_host.BeginMouseBatch();

    if (kind == DxuiMouseEventKind::Down)
    {
        m_host.HideFocusCue();
    }

    // A modal overlay captures all mouse input so the page beneath it stays
    // inert (clicks outside the overlay dialog are simply ignored).
    if (m_host.RouteOverlayMouse (ev))
    {
        result = DxuiMessageResult::Handled;
    }
    else
    {
        //  A press anywhere but on a pinned info tip's "i" closes the tip,
        //  and one outside an open menu bar's titles and menu closes the
        //  menu, whichever control is in front of the bar. In
        //  a dialog a press focuses the control under it before the control
        //  sees the press, so a drop-down or slider already has focus when it
        //  handles the click, and Tab continues from it.
        if (kind == DxuiMouseEventKind::Down)
        {
            DxuiInfoTip::CloseOpenOutside (ev.positionDip);
            DxuiMenuBar::CloseOpenOutside (m_host.GetMouseHwnd(), ev.positionDip);
            m_host.FocusPressedControl (POINT { x, y });
        }

        //  A move with no button down changes the controls under the pointer,
        //  and the pointer's exit from the window empties them. During a drag
        //  they aren't updated, so the control dragged from stays on the path.
        if (kind == DxuiMouseEventKind::Move && button == DxuiMouseButton::None)
        {
            UpdatePointerPath (POINT { x, y }, false);
        }
        else if (kind == DxuiMouseEventKind::Leave)
        {
            UpdatePointerPath (POINT { x, y }, true);
        }

        //  A right-press on a scrollbar opens the bar's own menu, as Windows'
        //  bars do, before the control or the window has the press.
        if (isRight && ShowScrollbarMenuIn (m_host.GetMouseRoot(), m_host.GetMouseHwnd(), POINT { x, y }))
        {
            result = DxuiMessageResult::Handled;
        }
        else if (m_host.RouteFilteredMouse (ev) || m_host.GetMouseRoot().OnMouse (ev))
        {
            // A consumed event repaints at once, so drags and hover states
            // track the cursor every frame instead of only on the dialog
            // tick. Invalidation coalesces, so at most one paint lands per
            // frame whatever the mouse-move rate.
            result = DxuiMessageResult::Handled;
            m_host.InvalidateForMouse();
        }
        else if (isRightUp && TryGetContextMenuIn (m_host.GetMouseRoot(), request, items, at))
        {
            //  A right-click opens the menu of the control under it on the
            //  release, as Windows' menus open, when no control took the
            //  release itself.
            m_host.ShowContextMenu (std::move (items), at);
            result = DxuiMessageResult::Handled;
        }
    }

    m_host.EndMouseBatch();

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::UpdatePointerPath
//
////////////////////////////////////////////////////////////////////////////////

void DxuiMouseRouter::UpdatePointerPath (POINT clientPx, bool leftWindow)
{
    if (m_pointerPath.Update (m_host.GetMouseRoot(), clientPx, leftWindow))
    {
        m_host.InvalidateForMouse();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::FindTextBoxAt
//
////////////////////////////////////////////////////////////////////////////////

DxuiTextInput * DxuiMouseRouter::FindTextBoxAt (const IDxuiControl & node, POINT clientPx)
{
    DxuiTextInput  * found = nullptr;



    for (size_t i = node.GetChildCount(); i > 0 && found == nullptr; i--)
    {
        IDxuiControl  * child = node.GetChild (i - 1);

        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        found = dynamic_cast<DxuiTextInput *> (child);
        found = (found != nullptr && found->HitTest (clientPx.x, clientPx.y)) ? found : FindTextBoxAt (*child, clientPx);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::ShowScrollbarMenuIn
//
//  The control itself first, then the visible child under the point, down
//  to the control whose bar it is on. A container that clips its children
//  there, as a scrolled page does, is not searched below.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiMouseRouter::ShowScrollbarMenuIn (IDxuiControl & control, HWND hwnd, POINT clientPx)
{
    bool    shown = control.ShowScrollbarMenu (hwnd, clientPx);
    size_t  count = control.GetChildCount();



    for (size_t i = 0; !shown && !control.IsPointClipped (clientPx) && i < count; i++)
    {
        IDxuiControl  * child = control.GetChild (i);
        RECT            rc    = (child != nullptr) ? child->GetBounds() : RECT {};

        if (child != nullptr && child->IsVisible() && PtInRect (&rc, clientPx))
        {
            shown = ShowScrollbarMenuIn (*child, hwnd, clientPx);
        }
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMouseRouter::TryGetContextMenuIn
//
//  The children under the point first, front to back, down to the deepest
//  control, then the control itself. A hidden or disabled child is skipped,
//  as it is for the mouse, so its container's menu opens over it. A
//  container that clips its children there is not searched below.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiMouseRouter::TryGetContextMenuIn (
    IDxuiControl                   & control,
    const DxuiContextMenuRequest   & request,
    std::vector<DxuiPopupMenuItem> & outItems,
    POINT                          & outAt)
{
    bool    found = false;
    size_t  count = control.GetChildCount();



    for (size_t i = count; !found && !control.IsPointClipped (request.pointPx) && i > 0; i--)
    {
        IDxuiControl  * child = control.GetChild (i - 1);
        RECT            rc    = (child != nullptr) ? child->GetBounds() : RECT {};

        if (child != nullptr && child->IsVisible() && child->IsEnabled() && PtInRect (&rc, request.pointPx))
        {
            found = TryGetContextMenuIn (*child, request, outItems, outAt);
        }
    }

    if (!found)
    {
        outItems.clear();
        found = control.TryGetContextMenu (request, outItems, outAt) && !outItems.empty();
    }

    return found;
}
