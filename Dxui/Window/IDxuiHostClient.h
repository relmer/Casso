#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiMessageResult
//
//  Self-documenting return value for IDxuiHostClient methods that
//  carry no payload in their reply — the consumer either fully
//  handled the message or punts to the host's DefWindowProc.
//
//  Polarity follows the universal Win32 / WPF / MFC convention:
//  "Handled" means the consumer took care of it (host returns 0
//  from WndProc without calling DefWindowProc); "NotHandled" means
//  the host falls through to DefWindowProc and returns its result.
//
//  This intentionally INVERTS the polarity of a literal Casso
//  ``Window``-style bool override, where ``true`` historically
//  meant "let DefWindowProc run". Using a typed enum eliminates
//  the polarity ambiguity at the call site: ``Handled`` is what
//  it says on the tin, not what some local convention infers.
//
////////////////////////////////////////////////////////////////////////////////


enum class DxuiMessageResult
{
    NotHandled,   // host calls DefWindowProc, returns its result
    Handled,      // host returns 0 from WndProc, does NOT call DefWindowProc
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiHostClient
//
//  Optional client interface installed on a full-ownership
//  DxuiHwndSource via DxuiHwndSource::SetClient. Lets a consumer
//  receive the Win32 messages that the host does not own end-to-end
//  (commands, keyboard input, painting, timers, ...) without
//  inheriting from the host or from the legacy ``Window`` base
//  class.
//
//  Return semantics:
//      ``DxuiMessageResult``-returning methods: return ``Handled``
//          to claim the message; ``NotHandled`` to let the host
//          call DefWindowProc. Defaults return ``NotHandled``.
//      ``LRESULT``-returning methods: return whatever a real
//          WndProc would return for that message (HT* code,
//          HBRUSH, 0 / -1, ...). Defaults call DefWindowProc so
//          the host's WndProc can simply ``return`` the value.
//      ``void``-returning methods: pure notifications. The host
//          continues processing after the call.
//
//  Threading: invoked on the UI thread from within the host's
//  WndProc dispatch.
//
////////////////////////////////////////////////////////////////////////////////


class IDxuiHostClient
{
public:
    virtual ~IDxuiHostClient() = default;

    // WM_CREATE. lParam carries the CREATESTRUCT * the host passed
    // to CreateWindowEx. Return 0 to continue window creation;
    // (LRESULT)-1 to abort (CreateWindowEx returns NULL and the
    // HWND is never produced). Default calls DefWindowProc, which
    // returns 0. Override to perform post-creation initialization
    // that must run before any other message is dispatched.
    virtual LRESULT  OnCreate         (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        return DefWindowProc (hwnd, msg, wParam, lParam);
    }

    // WM_NCHITTEST. Return an HT* code (HTCLIENT, HTCAPTION,
    // HTMAXBUTTON, HTLEFT, HTTOPLEFT, ...) to claim the hit-test
    // result. DxuiHwndSource handles NC hit-testing for borderless
    // windows internally (resize edges + panel-tree walk + the
    // optional hit-test delegate set via SetHitTestDelegate);
    // this hook only fires as a fallback when the host's own
    // classification yields HTCLIENT or HTNOWHERE, so consumers
    // should only override when they need to reclassify what the
    // framework treats as plain client area. Default preserves
    // HTCLIENT so ordinary client mouse messages still fire.
    virtual LRESULT  OnNcHitTest      (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (hwnd);
        UNREFERENCED_PARAMETER (msg);
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return HTCLIENT;
    }

    // WM_CTLCOLORSTATIC. wParam = HDC of the static control;
    // lParam = HWND of the static control. Override to set the
    // HDC text/background colors via SetTextColor / SetBkColor
    // and return an HBRUSH cast to LRESULT to paint the
    // background. Return 0 to let the host fall through to
    // DefWindowProc (which returns the system default brush).
    virtual LRESULT  OnCtlColorStatic (HDC hdc, HWND hCtl)
    {
        UNREFERENCED_PARAMETER (hdc);
        UNREFERENCED_PARAMETER (hCtl);
        return 0;
    }

    // WM_DROPFILES, for a window that accepts files dragged from the shell.
    // The client reads the paths and releases the handle.
    virtual DxuiMessageResult  OnDropFiles      (HDROP drop)
    {
        UNREFERENCED_PARAMETER (drop);
        return DxuiMessageResult::NotHandled;
    }

    // WM_COPYDATA. wParam = the sending HWND; lParam = COPYDATASTRUCT *.
    //
    // The payload belongs to the SENDER and is valid only for the duration of
    // this call, so an override must copy anything it wants to keep. Return
    // ``Handled`` when the message was one this client understands; a client
    // that does not recognize it should return ``NotHandled`` so the host falls
    // through to DefWindowProc.
    virtual DxuiMessageResult  OnCopyData       (WPARAM sender, LPARAM data)
    {
        UNREFERENCED_PARAMETER (sender);
        UNREFERENCED_PARAMETER (data);
        return DxuiMessageResult::NotHandled;
    }

    // Anything in the WM_APP range, which is the range an application posts to
    // its own window and no one else uses.
    //
    // A CLIENT THAT POSTS TO ITSELF MUST BE REACHABLE FROM EVERY PUMP, not
    // only its own. A modal dialog runs a GetMessage/DispatchMessage loop of
    // its own, so a message the client's outer loop picks off before dispatch
    // is a message that vanishes for as long as any dialog is open -- and one
    // carrying a heap payload leaks with it. Handling it here means
    // DispatchMessage delivers it from whichever pump is running.
    //
    // Return ``Handled`` for a message this client knows; ``NotHandled``
    // otherwise, so the host falls through to DefWindowProc.
    virtual DxuiMessageResult  OnAppMessage     (UINT msg, WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (msg);
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_DRAWITEM. wParam = control id; lParam = DRAWITEMSTRUCT *.
    // The client is responsible for drawing the owner-drawn item
    // and should return TRUE (as LRESULT) to indicate the item
    // was painted. Default calls DefWindowProc.
    virtual LRESULT  OnDrawItem       (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        return DefWindowProc (hwnd, msg, wParam, lParam);
    }

    // WM_CHAR. wParam carries the translated character (typically
    // from TranslateMessage in the consumer's message pump);
    // lParam carries the key-repeat / scan-code bits. Return
    // ``Handled`` if your override fully processed the character;
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnChar           (WPARAM ch, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (ch);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_SYSCHAR, the character of a key pressed with Alt down. Default
    // returns NotHandled: the character then goes to DefWindowProc,
    // unless the client returned Handled for its key-down.
    virtual DxuiMessageResult  OnSysChar        (WPARAM ch, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (ch);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_COMMAND, simple form. commandId is LOWORD(wParam) — the
    // accelerator / menu / control id. Use this override for
    // menu and accelerator commands where the notification code
    // and source HWND do not matter. Return ``Handled`` if your
    // override fully processed the command; ``NotHandled`` to
    // let DxuiHwndSource call DefWindowProc. Default returns
    // NotHandled.
    virtual DxuiMessageResult  OnCommand        (WORD commandId)
    {
        UNREFERENCED_PARAMETER (commandId);
        return DxuiMessageResult::NotHandled;
    }

    // WM_COMMAND, full form. commandId = LOWORD(wParam),
    // notifyCode = HIWORD(wParam), hCtl = (HWND)lParam (NULL for
    // menu / accelerator commands). Default forwards to
    // OnCommand so most clients only have to override the simple
    // form. Override OnCommandEx when the notify code or control
    // HWND matters (e.g. button click vs. dropdown change).
    // Return ``Handled`` if your override fully processed the
    // command; ``NotHandled`` to let DxuiHwndSource call
    // DefWindowProc.
    virtual DxuiMessageResult  OnCommandEx      (WORD commandId, WORD notifyCode, HWND hCtl)
    {
        UNREFERENCED_PARAMETER (notifyCode);
        UNREFERENCED_PARAMETER (hCtl);
        return OnCommand (commandId);
    }

    // WM_KEYDOWN / WM_SYSKEYDOWN. wParam = virtual key code (VK_*);
    // lParam carries repeat count / scan code / context bits per
    // the Win32 keystroke message contract. Return ``Handled`` if
    // your override fully processed the key; ``NotHandled`` to
    // let DxuiHwndSource call DefWindowProc (which, for SYSKEY*,
    // does the menu-mnemonic / Alt-key bookkeeping). Default
    // returns NotHandled.
    virtual DxuiMessageResult  OnKeyDown        (WPARAM vk, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (vk);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_KEYUP / WM_SYSKEYUP. wParam = virtual key code (VK_*);
    // lParam carries scan code / context bits. Return ``Handled``
    // if your override fully processed the key release;
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnKeyUp          (WPARAM vk, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (vk);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_SETCURSOR. hitTest = LOWORD(lParam) (the HT* code under the
    // cursor). For HTCLIENT a client may set a content-specific cursor
    // (e.g. a column-resize double-arrow) via SetCursor and return
    // ``Handled`` to suppress DefWindowProc's default arrow. Return
    // ``NotHandled`` to let the host fall through to DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnSetCursor      (WORD hitTest)
    {
        UNREFERENCED_PARAMETER (hitTest);
        return DxuiMessageResult::NotHandled;
    }

    // WM_MOUSEMOVE. wParam = mouse-button / modifier flags
    // (MK_LBUTTON, MK_SHIFT, ...); lParam packs the (x, y)
    // client-coordinate point (use GET_X_LPARAM / GET_Y_LPARAM
    // to extract). Return ``Handled`` if your override fully
    // processed the move; ``NotHandled`` to let DxuiHwndSource
    // call DefWindowProc. Default returns NotHandled.
    virtual DxuiMessageResult  OnMouseMove      (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_MOUSELEAVE. Fires once after TrackMouseEvent (TME_LEAVE)
    // when the cursor exits the client area. Return ``Handled``
    // if your override fully processed the leave; ``NotHandled``
    // to let DxuiHwndSource call DefWindowProc. Default returns
    // NotHandled.
    virtual DxuiMessageResult  OnMouseLeave     ()
    {
        return DxuiMessageResult::NotHandled;
    }

    // WM_MOUSEWHEEL (horizontal == false) / WM_MOUSEHWHEEL
    // (horizontal == true). wParam packs the signed wheel delta in its
    // high word plus modifier flags; lParam packs the (x, y) point in
    // SCREEN coordinates. Return ``Handled`` if your override consumed
    // the notch; ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    virtual DxuiMessageResult  OnMouseWheel     (WPARAM wParam, LPARAM lParam, bool horizontal)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        UNREFERENCED_PARAMETER (horizontal);
        return DxuiMessageResult::NotHandled;
    }

    // WM_LBUTTONDOWN. wParam = mouse-button / modifier flags;
    // lParam packs the (x, y) client-coordinate point. Return
    // ``Handled`` if your override fully processed the press;
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    // Default returns NotHandled.
    // WM_GESTURE: a TOUCH gesture Windows has already recognized -- pinch,
    // pan, rotate -- rather than raw contacts. wParam is the gesture id and
    // lParam the HGESTUREINFO to read with GetGestureInfo.
    //
    // The handle is the host's to close, not the client's: returning Handled
    // means "I acted on it", and the source calls CloseGestureInfoHandle
    // either way. A client that closed it itself would double-close whenever
    // it also let the gesture fall through.
    //
    // Returning NotHandled sends the gesture to DefWindowProc, which is what
    // keeps the ones nobody handles working normally.
    virtual DxuiMessageResult  OnGesture        (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    virtual DxuiMessageResult  OnLButtonDown    (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_LBUTTONUP. wParam = mouse-button / modifier flags;
    // lParam packs the (x, y) client-coordinate point. Return
    // ``Handled`` if your override fully processed the release;
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnLButtonUp      (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_RBUTTONDOWN / WM_RBUTTONUP. wParam = mouse-button / modifier
    // flags; lParam packs the (x, y) client-coordinate point. Used by
    // paddle-input mode for the secondary fire button. Default returns
    virtual DxuiMessageResult  OnRButtonDown    (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    virtual DxuiMessageResult  OnRButtonUp      (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_MBUTTONDOWN / WM_MBUTTONUP, with the point in lParam.
    virtual DxuiMessageResult  OnMButtonDown    (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    virtual DxuiMessageResult  OnMButtonUp      (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_XBUTTONUP. HIWORD (wParam) is XBUTTON1 for a mouse's back button
    // or XBUTTON2 for its forward button; lParam packs the (x, y)
    // client-coordinate point. NotHandled lets DefWindowProc turn the
    // release into WM_APPCOMMAND.
    virtual DxuiMessageResult  OnXButtonUp      (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_ACTIVATEAPP (active = wParam != 0), WM_SETFOCUS, WM_KILLFOCUS,
    // and WM_CANCELMODE. Surfaced so a consumer can release a live mouse
    // capture (e.g. paddle-input mode) when the app loses the
    // foreground / focus, or the OS cancels capture (secure desktop,
    // lock), and can apply per-window keyboard state (a Caps Lock latch)
    // while it holds focus. Default returns NotHandled (DxuiHwndSource
    // calls DefWindowProc).
    virtual DxuiMessageResult  OnActivateApp    (bool active)
    {
        UNREFERENCED_PARAMETER (active);
        return DxuiMessageResult::NotHandled;
    }

    // WM_INPUTLANGCHANGE: the keyboard layout changed, so text for a key can
    // be different.
    virtual DxuiMessageResult  OnInputLanguageChange ()
    {
        return DxuiMessageResult::NotHandled;
    }

    virtual DxuiMessageResult  OnSetFocus       ()
    {
        return DxuiMessageResult::NotHandled;
    }

    virtual DxuiMessageResult  OnKillFocus      ()
    {
        return DxuiMessageResult::NotHandled;
    }

    virtual DxuiMessageResult  OnCancelMode     ()
    {
        return DxuiMessageResult::NotHandled;
    }

    // WM_ENABLE: the window disabled, as a modal dialog it owns does while it
    // runs, or enabled again. Default returns NotHandled.
    virtual DxuiMessageResult  OnEnable         (bool enabled)
    {
        UNREFERENCED_PARAMETER (enabled);
        return DxuiMessageResult::NotHandled;
    }

    // WM_CAPTURECHANGED: the window lost the mouse capture to `newCapture`,
    // which is null when it was released. Default returns NotHandled.
    virtual DxuiMessageResult  OnCaptureChanged (HWND newCapture)
    {
        UNREFERENCED_PARAMETER (newCapture);
        return DxuiMessageResult::NotHandled;
    }

    // WM_QUERYENDSESSION. A reason blocks the sign-out or shutdown, and
    // Windows displays it on the screen that lists the apps it is waiting
    // for. Empty, the default, lets it go on. The user can end the session
    // anyway, and then OnEndSession follows with `ending` true. No dialog
    // can open here, since Windows waits only a few seconds for the reply.
    virtual std::wstring  GetSessionBlockReason () const
    {
        return {};
    }

    // WM_ENDSESSION. `ending` is true when Windows is signing out or shutting
    // down; the process can end any time after this returns, so anything to
    // save is written here.
    virtual DxuiMessageResult  OnEndSession     (bool ending)
    {
        UNREFERENCED_PARAMETER (ending);
        return DxuiMessageResult::NotHandled;
    }

    // WM_GETMINMAXINFO. info is the MINMAXINFO * the OS pre-populated
    // with default min/max track sizes. Override to clamp the minimum
    // window size -- e.g. so a borderless window's custom chrome and
    // bottom strip can never be shrunk up into the title / menu area.
    // Set info->ptMinTrackSize and return ``Handled``. DxuiHwndSource has
    // ALREADY run DefWindowProc on the message, so the maximized position
    // and size in `info` are the ones corrected for this window's monitor
    // and frame: clamp the minimum, and leave the rest alone unless the
    // window really does want a different maximized size.
    virtual DxuiMessageResult  OnGetMinMax      (MINMAXINFO * info)
    {
        UNREFERENCED_PARAMETER (info);
        return DxuiMessageResult::NotHandled;
    }

    // WM_MOVE. (x, y) are the new client-area top-left in screen
    // coordinates per the WM_MOVE LPARAM packing. Return
    // ``Handled`` if your override fully processed the move;
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnMove           (int x, int y)
    {
        UNREFERENCED_PARAMETER (x);
        UNREFERENCED_PARAMETER (y);
        return DxuiMessageResult::NotHandled;
    }

    // WM_SIZE. The host owns its own internal panel-tree layout
    // response; OnSize fires AFTER that work so the client sees
    // the final widthPx / heightPx (LOWORD/HIWORD of lParam
    // unpacked). Return ``Handled`` if your override fully
    // processed the resize; ``NotHandled`` to let DxuiHwndSource
    // call DefWindowProc. Default returns NotHandled.
    virtual DxuiMessageResult  OnSize           (UINT widthPx, UINT heightPx)
    {
        UNREFERENCED_PARAMETER (widthPx);
        UNREFERENCED_PARAMETER (heightPx);
        return DxuiMessageResult::NotHandled;
    }

    // Fired repeatedly by the host WHILE the OS runs its own modal move /
    // size loop (the user grabbed the caption or a resize edge). Between
    // WM_ENTERSIZEMOVE and WM_EXITSIZEMOVE the OS owns the thread and the
    // client's outer message pump does NOT iterate, so a client whose
    // rendering / animation is driven by that pump would freeze until the
    // drag ends. The host runs a short internal timer for the duration of
    // the loop and calls this each tick; the client does one frame's worth
    // of upkeep (present the latest content, advance any paced audio) so it
    // keeps moving. A held-still drag produces no WM_MOVING / WM_SIZING at
    // all, so this timer tick is the only signal during it. The host owns
    // the timer entirely -- the client just supplies the per-frame work.
    // The OS move / size loop, which runs only for a USER-DRIVEN drag of
    // the caption or a border. Programmatic SetWindowPos and ShowWindow
    // produce WM_MOVE and WM_SIZE without ever entering it, so this pair
    // is how a client tells "the user moved the window" from "something
    // moved the window".
    // A window-state command the USER issued: the caption buttons, the
    // system menu, a caption double-click, Win+Up / Win+Down. Maximizing
    // and restoring never enter the OS drag loop, so this is the only way
    // to tell them from a programmatic ShowWindow doing the same thing.
    //
    // Fires BEFORE the resize, so a client that wants the resulting
    // placement has to wait for the OnSize that follows.
    virtual void  OnUserWindowStateCommand () {}

    // WM_SYSCOMMAND for a command the client added to the system menu, with
    // its low four bits cleared. The system's own commands, SC_SIZE and up,
    // are passed to DefWindowProc instead.
    virtual DxuiMessageResult  OnSysCommand     (UINT command)
    {
        UNREFERENCED_PARAMETER (command);
        return DxuiMessageResult::NotHandled;
    }

    virtual void  OnEnterSizeMove    () {}
    virtual void  OnExitSizeMove     () {}

    virtual void  OnModalLoopTick    ()
    {
    }

    // WM_TIMER. timerId is the UINT_PTR identifier the client
    // passed to SetTimer. Return ``Handled`` if your override
    // fully processed the tick; ``NotHandled`` to let
    // DxuiHwndSource call DefWindowProc. Default returns
    // NotHandled.
    virtual DxuiMessageResult  OnTimer          (UINT_PTR timerId)
    {
        UNREFERENCED_PARAMETER (timerId);
        return DxuiMessageResult::NotHandled;
    }

    // WM_NOTIFY. wParam = control id; lParam = NMHDR *. Return
    // ``Handled`` if your override fully processed the
    // notification; ``NotHandled`` to let DxuiHwndSource call
    // DefWindowProc. Default returns NotHandled.
    virtual DxuiMessageResult  OnNotify         (WPARAM wParam, LPARAM lParam)
    {
        UNREFERENCED_PARAMETER (wParam);
        UNREFERENCED_PARAMETER (lParam);
        return DxuiMessageResult::NotHandled;
    }

    // WM_INITMENUPOPUP. hMenu is the menu about to be shown;
    // itemIndex = LOWORD(lParam) is the submenu position;
    // isWindowMenu = HIWORD(lParam) != 0 indicates whether the
    // popup is the window (system) menu. Return ``Handled`` if
    // your override fully populated / updated the popup;
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnInitMenuPopup  (HMENU hMenu, UINT itemIndex, bool isWindowMenu)
    {
        UNREFERENCED_PARAMETER (hMenu);
        UNREFERENCED_PARAMETER (itemIndex);
        UNREFERENCED_PARAMETER (isWindowMenu);
        return DxuiMessageResult::NotHandled;
    }

    // WM_PAINT. Override to drive a custom paint cycle (the
    // override is responsible for the BeginPaint / EndPaint pair
    // when claiming the message). Return ``Handled`` if your
    // override fully painted; ``NotHandled`` to let
    // DxuiHwndSource call DefWindowProc (which validates the
    // update region with an empty BeginPaint / EndPaint).
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnPaint          ()
    {
        return DxuiMessageResult::NotHandled;
    }

    // WM_CLOSE. Return ``Handled`` to consume the close and
    // prevent DefWindowProc from calling DestroyWindow (e.g. for
    // "really close?" prompts that may cancel). Return
    // ``NotHandled`` to let DxuiHwndSource call DefWindowProc,
    // which destroys the window. Default returns NotHandled.
    virtual DxuiMessageResult  OnClose          ()
    {
        return DxuiMessageResult::NotHandled;
    }

    // WM_NCMOUSEMOVE. hitTest carries the HT* code under the
    // cursor; (xScreen, yScreen) are screen coordinates. Return
    // ``Handled`` to consume the move; ``NotHandled`` to let the
    // host's NC bookkeeping and DefWindowProc run. Default returns
    // NotHandled.
    virtual DxuiMessageResult  OnNcMouseMove    (LRESULT hitTest, int xScreen, int yScreen)
    {
        UNREFERENCED_PARAMETER (hitTest);
        UNREFERENCED_PARAMETER (xScreen);
        UNREFERENCED_PARAMETER (yScreen);
        return DxuiMessageResult::NotHandled;
    }

    // WM_NCMOUSELEAVE. Return ``Handled`` to consume the leave;
    // ``NotHandled`` to let the host's NC bookkeeping run. Default
    // returns NotHandled.
    virtual DxuiMessageResult  OnNcMouseLeave()
    {
        return DxuiMessageResult::NotHandled;
    }

    // WM_NCLBUTTONDOWN. hitTest carries the HT* code under the
    // cursor; (xScreen, yScreen) are screen coordinates. Return
    // ``Handled`` to consume the press; ``NotHandled`` to let the
    // host's NC bookkeeping and DefWindowProc run. Default returns
    // NotHandled.
    virtual DxuiMessageResult  OnNcLButtonDown  (LRESULT hitTest, int xScreen, int yScreen)
    {
        UNREFERENCED_PARAMETER (hitTest);
        UNREFERENCED_PARAMETER (xScreen);
        UNREFERENCED_PARAMETER (yScreen);
        return DxuiMessageResult::NotHandled;
    }

    // WM_NCLBUTTONUP. hitTest carries the original WM_NCHITTEST
    // result (HTMINBUTTON / HTMAXBUTTON / HTCLOSE / HTCAPTION /
    // ...); (xScreen, yScreen) are the click in screen coordinates.
    // Return ``Handled`` to consume the click (suppresses the OS
    // default action for system buttons); ``NotHandled`` to let the
    // host's own NC bookkeeping run through to DefWindowProc.
    // Default returns NotHandled.
    virtual DxuiMessageResult  OnNcLButtonUp    (LRESULT hitTest, int xScreen, int yScreen)
    {
        UNREFERENCED_PARAMETER (hitTest);
        UNREFERENCED_PARAMETER (xScreen);
        UNREFERENCED_PARAMETER (yScreen);
        return DxuiMessageResult::NotHandled;
    }

    // WM_DESTROY notification. The window is being destroyed;
    // do any cleanup (persist window placement, drop references,
    // ...) here. The host does NOT call PostQuitMessage — call
    // it yourself in your OnDestroy override if this is your
    // application's main window. Child / secondary windows
    // should NOT call PostQuitMessage.
    virtual void  OnDestroy        ()
    {
    }

    // WM_DPICHANGED post-resize hook. Fires AFTER the host has
    // updated its DPI scaler and applied the OS-suggested rect
    // via SetWindowPos. The client uses this to re-rasterize its
    // own DPI-dependent resources (icons, font caches, ...).
    // Notification only — no return value, host continues with
    // its own bookkeeping.
    virtual void  OnDpiChanged     (UINT newDpi)
    {
        UNREFERENCED_PARAMETER (newDpi);
    }

    // WM_DPICHANGED pre-resize hook. Fires after the host has updated its
    // DPI scaler and BEFORE it applies the rect, with the OS-suggested
    // rect in `inOutRectPx`. A client that knows the size its content
    // takes at the new DPI, or where it must sit, replaces the rect here,
    // so the window is sized once rather than twice.
    virtual void  OnDpiChanging    (UINT newDpi, RECT & inOutRectPx)
    {
        UNREFERENCED_PARAMETER (newDpi);
        UNREFERENCED_PARAMETER (inOutRectPx);
    }
};
