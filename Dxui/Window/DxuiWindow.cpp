#include "Pch.h"

#include "DxuiWindow.h"

#include "Core/DxuiClipboard.h"
#include "Core/DxuiEvents.h"
#include "Core/DxuiIconImage.h"
#include "Core/DxuiInputState.h"
#include "Core/DxuiWindowFrame.h"
#include "Widgets/DxuiInfoTip.h"
#include "Widgets/DxuiContextMenu.h"
#include "Widgets/DxuiMenuBar.h"
#include "Widgets/DxuiPopupMenu.h"
#include "Widgets/DxuiTextInput.h"
#include "Widgets/DxuiWalkthrough.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  Conjures the OS window (hidden) via the internal DxuiHwndSource
//  backend, installs this panel as the backend's non-owning content
//  root, then invokes OnCreate() so the subclass can populate its
//  children before the first layout / paint pass. The consumer calls
//  Show() afterward to display the window.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiWindow::Create (const CreateParams & params)
{
    HRESULT                       hr         = S_OK;
    DxuiHwndSource::CreateParams  hostParams;



    BAIL_OUT_IF (m_source != nullptr, S_OK);
    CBRAEx (params.hInstance, E_INVALIDARG);

    m_sizer.SetMinSizeDip (params.minSizeDip);
    m_ownerHwnd  = params.ownerHwnd;

    hostParams.title                  = params.title;
    hostParams.hInstance              = params.hInstance;
    hostParams.ownerHwnd              = params.ownerHwnd;
    hostParams.borderless             = true;
    hostParams.resizable              = params.resizable;
    hostParams.frameless              = params.frameless;
    hostParams.roundedCorners         = true;
    hostParams.darkMode               = true;
    hostParams.backdrop               = !params.micaBackdrop ? DxuiHwndSourceBackdrop::None
                                      : params.micaAlt       ? DxuiHwndSourceBackdrop::MicaAlt
                                                             : DxuiHwndSourceBackdrop::Mica;
    hostParams.drawOverBackdrop       = params.micaBackdrop;
    hostParams.createSwapChain        = true;
    hostParams.captionStyle           = params.captionStyle;
    hostParams.composited             = params.composited;
    hostParams.classNameOverride      = params.classNameOverride;
    hostParams.initialSizeDip         = params.initialSizeDip;
    hostParams.useInitialWindowRectPx = params.useInitialWindowRectPx;
    hostParams.initialWindowRectPx    = params.initialWindowRectPx;
    hostParams.insetRootBelowCaption  = params.insetContentBelowCaption;
    hostParams.fitToWorkArea          = params.fitToWorkArea;
    hostParams.appIconBig             = params.appIconBig;
    hostParams.appIconSmall           = params.appIconSmall;
    hostParams.presentSyncInterval    = params.presentSyncInterval;
    hostParams.paceFrames             = params.paceFrames;
    hostParams.createNoActivate       = params.createNoActivate;
    hostParams.toolWindow             = params.toolWindow;
    hostParams.placement              = params.placement;
    hostParams.placementAnchorHwnd    = params.placementAnchorHwnd;
    hostParams.placementAnchorRectPx  = params.placementAnchorRectPx;

    m_source = std::make_unique<DxuiHwndSource>();
    m_source->SetClient (this);

    hr = m_source->Create (hostParams);
    CHRF (hr, m_source.reset());

    AttachSource();

    //  A theme set before the window was created reaches the new host.
    if (m_theme != nullptr)
    {
        m_source->SetTheme (m_theme);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindow::CreateHeadless
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiWindow::CreateHeadless (const CreateParams & params)
{
    constexpr float  kResizeBorderDip = 6.0f;
    HRESULT          hr               = S_OK;
    RECT             boundsDip        = { 0, 0, params.initialSizeDip.cx, params.initialSizeDip.cy };
    RECT             rectPx           = params.useInitialWindowRectPx ? params.initialWindowRectPx : boundsDip;



    BAIL_OUT_IF (m_source != nullptr, S_OK);

    m_sizer.SetMinSizeDip (params.minSizeDip);
    m_ownerHwnd  = params.ownerHwnd;

    m_source = std::make_unique<DxuiHwndSource> (boundsDip, kResizeBorderDip, nullptr);
    m_source->SetClient       (this);
    m_source->SetWindowRectPx (rectPx);

    AttachSource();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindow::AttachSource
//
//  The host's hooks, the children OnCreate adds, and this panel as the root.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::AttachSource()
{
    // Paint a subclass modal overlay (e.g. the Settings color picker) as a top
    // layer while it is up, and an open walkthrough over that. With neither
    // up, the predicate returns false and the extra flush is skipped.
    m_source->SetOverlayHooks (
        [this] () { return HasModalOverlay() || IsWalkthroughOpen(); },
        [this] (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
        {
            if (HasModalOverlay())
            {
                PaintModalOverlay (painter, text, theme);
                painter.FlushLayer();
            }

            PaintWalkthrough (painter, text, theme);
        });

    // Children painted above the page, a slid-out pane for one, get a flush
    // of their own so they cover the page's text.
    m_source->SetTopLayerHooks (
        [this] () { return HasTopLayer(); },
        [this] (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
        {
            //  Through the panel, so a window's override of it runs.
            static_cast<DxuiPanel *> (this)->PaintTopLayer (painter, text, theme);
        });

    // What a drag shows gets a flush above both, so it covers their pictures.
    m_source->SetDragLayerHooks (
        [this] () { return HasDragLayer(); },
        [this] (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
        {
            PaintDragLayer (painter, text, theme);
        });

    // A layer that moves alone paints last, over the frame saved under it.
    m_source->SetAnimationLayerHooks (
        [this] () { return HasAnimationLayer(); },
        [this] (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
        {
            PaintAnimationLayer (painter, text, theme);
        });

    // Populate children BEFORE installing the root so the first layout
    // pass (driven by SetContentRootRef) sees the fully-built tree.
    OnCreate();

    m_source->SetContentRootRef (this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiWindow
//
////////////////////////////////////////////////////////////////////////////////

DxuiWindow::~DxuiWindow()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DestroyBackend
//
//  Detaches this panel from the backend (so a WM_DESTROY / paint during
//  teardown can never reach a partially-destroyed subclass) and releases
//  the HWND + swap chain. Idempotent.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::DestroyBackend()
{
    if (m_source != nullptr)
    {
        m_source->SetClient (nullptr);
        m_source->SetContentRootRef (nullptr);
        m_source.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Show
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::Show (bool activate)
{
    HWND  hwnd = GetHwnd();



    if (hwnd != nullptr)
    {
        // A window opens without a focus rectangle. A call for a window that
        // is already on screen doesn't change it.
        if (IsWindowVisible (hwnd) == FALSE)
        {
            SetFocusCueVisible (false);
        }

        if (activate)
        {
            ShowWindow (hwnd, IsIconic (hwnd) ? SW_RESTORE : SW_SHOW);
            SetForegroundWindow (hwnd);
        }
        else
        {
            // Bring it on-screen at the top of the z-order but leave focus where
            // it is, so an auto-opened window never eats the guest's keystrokes.
            // SW_SHOWNA, not SW_SHOWNOACTIVATE: NOACTIVATE shows the window at
            // its "most recent size and position", which RESTORES a maximized
            // window -- the printer preview's auto-open re-fires during a live
            // print and was quietly un-maximizing it. SHOWNA keeps the current
            // state (maximized stays maximized) and still never steals focus.
            ShowWindow (hwnd, SW_SHOWNA);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowMaximized
//
//  Windows has no show command that maximizes without activating: SW_MAXIMIZE
//  and SW_SHOWMAXIMIZED both take the foreground. A window that must not take
//  it is maximized by hand -- the maximized style, then the work area of its
//  monitor with its invisible border outside it -- and shown without
//  activation. The rect it had before stays its restored rect.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::ShowMaximized (bool activate)
{
    HRESULT      hr      = S_OK;
    HWND         hwnd    = GetHwnd();
    HMONITOR     monitor = nullptr;
    MONITORINFO  info    = { sizeof (info) };
    RECT         placed  = {};
    BOOL         gotInfo = FALSE;
    BOOL         moved   = FALSE;
    LONG_PTR     style   = 0;



    BAIL_OUT_IF (hwnd == nullptr, S_OK);

    if (activate)
    {
        ShowWindow (hwnd, SW_MAXIMIZE);
    }

    BAIL_OUT_IF (activate, S_OK);

    monitor = DxuiDisplay::Get().MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
    gotInfo = DxuiDisplay::Get().GetMonitorInfoW (monitor, &info);
    CWRA (gotInfo);

    style = GetWindowLongPtrW (hwnd, GWL_STYLE);
    SetWindowLongPtrW (hwnd, GWL_STYLE, style | WS_MAXIMIZE);

    placed = DxuiWindowFrame::ToWindowRect (hwnd, info.rcWork);
    moved  = SetWindowPos (hwnd, nullptr, placed.left, placed.top,
                           placed.right - placed.left, placed.bottom - placed.top,
                           SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    CWRA (moved);

    ShowWindow (hwnd, SW_SHOWNA);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Hide
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::Hide()
{
    HWND  hwnd = GetHwnd();



    if (hwnd != nullptr)
    {
        ShowWindow (hwnd, SW_HIDE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Close
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::Close()
{
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetComposedOpacity
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetComposedOpacity (float opacity)
{
    if (m_source != nullptr)
    {
        m_source->SetComposedOpacity (opacity);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Invalidate
//
//  Each paint waits for the next vertical blank to present, so a mouse event
//  whose controls invalidate three times would wait three frames. During a
//  paint batch, such as a mouse event, the window is only marked, and it is
//  painted once, when the batch ends. Windows sends WM_PAINT only once no input is queued, so a hover
//  drawn on a move would trail the pointer while it moves.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::Invalidate()
{
    HWND  hwnd = GetHwnd();



    if (hwnd != nullptr)
    {
        InvalidateRect (hwnd, nullptr, FALSE);

        if (m_batchDepth == 0)
        {
            UpdateWindow (hwnd);
        }
        else
        {
            m_paintAfterBatch = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BeginPaintBatch
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::BeginPaintBatch()
{
    m_batchDepth++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndPaintBatch
//
//  The window is painted once if it was invalidated in the batch.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::EndPaintBatch()
{
    m_batchDepth--;

    if (m_batchDepth == 0 && m_paintAfterBatch)
    {
        m_paintAfterBatch = false;

        if (GetHwnd() != nullptr)
        {
            UpdateWindow (GetHwnd());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAppIcon
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetAppIcon (HICON icon)
{
    DxuiIconImage  image;
    HRESULT        hr    = S_OK;



    if (icon == nullptr || GetHwnd() == nullptr)
    {
        return;
    }

    SendMessageW (GetHwnd(), WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM> (icon));
    SendMessageW (GetHwnd(), WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM> (icon));

    hr = DxuiIconImage::FromHicon (icon, kCaptionIconPx, image);

    if (SUCCEEDED (hr))
    {
        m_source->SetCaptionIcon (std::move (image.bgraPremul), image.width, image.height);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitleChips
//
//  Chips drawn after the title in the caption, such as "Read as CP/M".
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetTitleChips (const std::vector<DxuiTitleChip> & chips)
{
    if (m_source != nullptr)
    {
        m_source->SetTitleChips (chips);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InvalidateAnimationLayer
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::InvalidateAnimationLayer()
{
    HWND  hwnd    = GetHwnd();
    RECT  pending = {};



    if (hwnd == nullptr)
    {
        return;
    }

    //  A paint already asked for, by input or a change, is a whole frame.
    if (!GetUpdateRect (hwnd, &pending, FALSE))
    {
        m_source->RequestAnimationFrame();
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTheme
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetTheme (const IDxuiTheme * theme)
{
    m_theme = theme;

    if (m_source != nullptr)
    {
        m_source->SetTheme (theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitle
//
//  markAt is the position in the title of the unsaved-changes dot, or npos
//  for none.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetTitle (const std::wstring & title, size_t markAt)
{
    if (m_source != nullptr)
    {
        m_source->SetTitle (title, markAt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitle
//
//  An unsaved-changes dot at each position in `marks`, as for a window
//  that edits two files.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetTitle (const std::wstring & title, const std::vector<size_t> & marks)
{
    if (m_source != nullptr)
    {
        m_source->SetTitle (title, marks);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
//  Captures the mouse + takes focus so a drag begun on a scrollbar thumb
//  or column-resize handle keeps receiving moves after the cursor leaves
//  the client, then routes the press into the panel tree.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnLButtonDown (WPARAM wParam, LPARAM lParam)
{
    HWND  hwnd = GetHwnd();



    UNREFERENCED_PARAMETER (wParam);

    if (hwnd != nullptr)
    {
        SetCapture (hwnd);
        SetFocus   (hwnd);
    }

    return m_mouse.OnButton (DxuiMouseEventKind::Down, DxuiMouseButton::Left, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnLButtonUp (WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (wParam);

    ReleaseCapture();

    return m_mouse.OnButton (DxuiMouseEventKind::Up, DxuiMouseButton::Left, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRButtonDown
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnRButtonDown (WPARAM wParam, LPARAM lParam)
{
    HWND  hwnd = GetHwnd();



    UNREFERENCED_PARAMETER (wParam);

    if (hwnd != nullptr)
    {
        SetFocus (hwnd);
    }

    return m_mouse.OnButton (DxuiMouseEventKind::Down, DxuiMouseButton::Right, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRButtonUp
//
//  The release too, for a context menu that opens as the button comes up, as
//  Explorer's do.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnRButtonUp (WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (wParam);

    return m_mouse.OnButton (DxuiMouseEventKind::Up, DxuiMouseButton::Right, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMButtonDown
//
//  Only for a window that uses the middle button, with the mouse captured so
//  a drag goes on outside it. Any other window's controls get no middle
//  press, which one that tests for a press alone would take as a click.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnMButtonDown (WPARAM wParam, LPARAM lParam)
{
    HWND  hwnd = GetHwnd();



    UNREFERENCED_PARAMETER (wParam);

    if (!m_mouse.IsMiddleButtonUsed())
    {
        return DxuiMessageResult::NotHandled;
    }

    if (hwnd != nullptr)
    {
        SetCapture (hwnd);
    }

    return m_mouse.OnButton (DxuiMouseEventKind::Down, DxuiMouseButton::Middle, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMButtonUp
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnMButtonUp (WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (wParam);

    if (!m_mouse.IsMiddleButtonUsed())
    {
        return DxuiMessageResult::NotHandled;
    }

    ReleaseCapture();

    return m_mouse.OnButton (DxuiMouseEventKind::Up, DxuiMouseButton::Middle, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnXButtonUp
//
//  A five-button mouse's back and forward buttons, delivered on release,
//  which is when Explorer acts on them.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnXButtonUp (WPARAM wParam, LPARAM lParam)
{
    DxuiMouseButton  button = (GET_XBUTTON_WPARAM (wParam) == XBUTTON1) ? DxuiMouseButton::Back : DxuiMouseButton::Forward;



    return m_mouse.OnButton (DxuiMouseEventKind::Up, button, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseMove
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnMouseMove (WPARAM wParam, LPARAM lParam)
{
    return m_mouse.OnMove (wParam, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseLeave
//
//  WM_MOUSELEAVE. Without it a control's hover, a tip or a preview stayed up
//  when the pointer moved to another of the app's windows or onto a popup,
//  since this window then got no more moves.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnMouseLeave()
{
    m_mouse.SendMouseLeave (GetHwnd() != nullptr && ::GetCapture() == GetHwnd());
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMouseWheel
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnMouseWheel (WPARAM wParam, LPARAM lParam, bool horizontal)
{
    return m_mouse.OnWheel (wParam, lParam, horizontal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyDown
//
//  Alt+F4 over an open walkthrough or a modal overlay goes to no control
//  and is left to DefWindowProc, which closes the window, as it does in any
//  other.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnKeyDown (WPARAM vk, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (lParam);

    if (IsAltF4 (vk) && (IsWalkthroughOpen() || HasModalOverlay()))
    {
        return DxuiMessageResult::NotHandled;
    }

    return m_keys.OnKeyDown (vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnChar
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnChar (WPARAM ch, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (lParam);

    return m_keys.OnChar ((wchar_t) ch);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSetFocus
//
//  A text field's caret shows only while its window holds the focus, so a
//  window behind another app or another window has nothing blinking. Both
//  then run OnWindowFocusChanged, and return NotHandled so DefWindowProc
//  still runs.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnSetFocus()
{
    SetTextInputsWindowActive (this, true);
    Invalidate();
    OnWindowFocusChanged (true);
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKillFocus
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnKillFocus()
{
    SetTextInputsWindowActive (this, false);
    Invalidate();
    OnWindowFocusChanged (false);
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCancelMode
//
//  The system canceling whatever mode the window is in, as it does before a
//  dialog or a menu comes up. DefWindowProc still runs, and releases the
//  capture.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnCancelMode()
{
    m_isControlPress = false;
    m_inputFilters.RunMouseLost (WM_CANCELMODE);
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCaptureChanged
//
//  The window's own capture moving to itself is not a loss.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnCaptureChanged (HWND newCapture)
{
    if (newCapture != GetHwnd())
    {
        m_isControlPress = false;
        m_inputFilters.RunMouseLost (WM_CAPTURECHANGED);
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTextInputsWindowActive
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetTextInputsWindowActive (IDxuiControl * node, bool active)
{
    if (node == nullptr)
    {
        return;
    }

    node->OnWindowActiveChanged (active);

    for (size_t i = 0; i < node->GetChildCount(); ++i)
    {
        SetTextInputsWindowActive (node->GetChild (i), active);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSetCursor
//
//  Delegates to the panel tree's CursorForPoint so a content control
//  (e.g. a DxuiListView column-resize handle) can request a non-default
//  cursor. Returns NotHandled for the plain arrow so DefWindowProc runs.
//  Over an open walkthrough the pointer is the arrow.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnSetCursor (WORD hitTest)
{
    DxuiMessageResult  result     = DxuiMessageResult::NotHandled;
    POINT              cursor     = {};
    LPCWSTR            cursorName = nullptr;
    HWND               hwnd       = GetHwnd();



    if (hitTest == HTCLIENT && IsWalkthroughOpen())
    {
        SetCursor (LoadCursorW (nullptr, IDC_ARROW));
        result = DxuiMessageResult::Handled;
    }
    else if (hitTest == HTCLIENT && hwnd != nullptr && DxuiInputState::GetCursorPos (&cursor) != FALSE)
    {
        ScreenToClient (hwnd, &cursor);
        cursorName = GetCursorForPoint (cursor);
        if (cursorName != nullptr)
        {
            SetCursor (LoadCursorW (nullptr, cursorName));
            result = DxuiMessageResult::Handled;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnGetMinMax
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnGetMinMax (MINMAXINFO * info)
{
    return (info != nullptr && m_sizer.GetMinMax (*info)) ? DxuiMessageResult::Handled : DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnTimer
//
//  Modal caret-blink / poll tick: drives the subclass poller and repaints
//  so a focused caret blinks and any per-tick progress shows. Only active
//  during ShowModalDialog().
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnTimer (UINT_PTR timerId)
{
    DxuiMessageResult  result = DxuiMessageResult::NotHandled;



    if (m_dialogRunner.OnTimer (timerId))
    {
        result = DxuiMessageResult::Handled;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnEnterSizeMove
//
//  A window is placed by more than a drag: the snap layouts, Win+arrow, a
//  monitor going away, an arrangement restored by the shell. Those arrive as
//  WM_SIZE and WM_MOVE outside the OS drag loop, and each is a placement;
//  inside the loop only its end is.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::OnEnterSizeMove()
{
    m_sizer.BeginSizeMove();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSize
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnSize (UINT widthPx, UINT heightPx)
{
    UNREFERENCED_PARAMETER (widthPx);
    UNREFERENCED_PARAMETER (heightPx);

    m_sizer.NoteGeometry();
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMove
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnMove (int x, int y)
{
    UNREFERENCED_PARAMETER (x);
    UNREFERENCED_PARAMETER (y);

    m_sizer.NoteGeometry();
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnExitSizeMove
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::OnExitSizeMove()
{
    m_sizer.EndSizeMove();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnModalLoopTick
//
//  Fires while the OS runs its modal move / size loop for this window (the user
//  is dragging the caption or a border). The host owns the thread there, so no
//  ordinary frame runs; a panel that wires SetOnModalLoopTick keeps animating
//  by pumping a frame from here instead of freezing until the drag ends.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::OnModalLoopTick()
{
    if (m_onModalLoopTick)
    {
        m_onModalLoopTick();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAcceptsDroppedFiles
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetAcceptsDroppedFiles (bool accepts)
{
    constexpr UINT  kWmCopyGlobalData = 0x0049;
    HWND            hwnd              = GetHwnd();



    if (hwnd == nullptr)
    {
        return;
    }

    DragAcceptFiles (hwnd, accepts ? TRUE : FALSE);

    //  An elevated window would otherwise never see a drop from an ordinary
    //  Explorer: UIPI drops the messages that carry it, with no error.
    if (accepts)
    {
        (void) ChangeWindowMessageFilterEx (hwnd, WM_DROPFILES,      MSGFLT_ALLOW, nullptr);
        (void) ChangeWindowMessageFilterEx (hwnd, WM_COPYDATA,       MSGFLT_ALLOW, nullptr);
        (void) ChangeWindowMessageFilterEx (hwnd, kWmCopyGlobalData, MSGFLT_ALLOW, nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDropFiles
//
//  Every path in the drop, then the handle released, whatever the subclass
//  does with them.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnDropFiles (HDROP drop)
{
    std::vector<std::wstring>  paths;
    UINT                       count = DragQueryFileW (drop, 0xFFFFFFFF, nullptr, 0);
    bool                       taken = false;



    for (UINT i = 0; i < count; i++)
    {
        UINT          length = DragQueryFileW (drop, i, nullptr, 0);
        std::wstring  path (length, L'\0');

        DragQueryFileW (drop, i, path.data(), length + 1);
        paths.push_back (std::move (path));
    }

    DragFinish (drop);
    taken = OnFilesDropped (paths);

    return taken ? DxuiMessageResult::Handled : DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnClose
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnClose()
{
    if (m_dialog.IsActive())
    {
        if (!m_dialog.TryClickButton (IDCANCEL))
        {
            EndDialog (IDCANCEL);
        }
    }
    else
    {
        OnWindowClose();
    }

    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDestroy
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::OnDestroy()
{
    OnWindowDestroy();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshFocusOrder
//
//  Re-walks the visible tree for Tab traversal, and rescues focus if it was
//  left on something that has just become invisible.
//
//  DxuiDialogMode::Begin builds the order once, which is right for a dialog whose
//  contents never change shape. It is wrong the moment part of the tree is
//  shown or hidden afterwards: the hidden controls stay in the order and the
//  newly shown ones are absent from it, so Tab reaches what cannot be seen
//  and misses what can.
//
//  Rebuilding on the visibility change rather than on each Tab keeps the walk
//  on the event that actually invalidates the answer -- page switches are
//  rare, keystrokes are not.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::RefreshFocusOrder (IDxuiControl * fallback)
{
    IDxuiControl *   focused = nullptr;



    m_focus.Rebuild();

    focused = m_focus.GetFocusedControl();

    if (focused != nullptr && !focused->IsVisible())
    {
        m_focus.SetFocused (fallback);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RouteOverlayMouse
//
//  An open walkthrough, or else a modal overlay, has all mouse input, so the
//  page beneath it stays inert. The walkthrough's buttons change as the
//  pointer moves over them, so every event repaints. A press the controls
//  took before a walkthrough opened goes on to them until it is released,
//  so a drag under way, such as a scrub that opens a walkthrough, ends.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::RouteOverlayMouse (const DxuiMouseEvent & ev)
{
    bool  isControlDrag = m_isControlPress;



    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_isControlPress = !IsWalkthroughOpen() && !HasModalOverlay();
        isControlDrag    = false;
    }
    else if (ev.kind == DxuiMouseEventKind::Up)
    {
        m_isControlPress = false;
    }

    if (isControlDrag)
    {
        return false;
    }

    if (IsWalkthroughOpen())
    {
        ClearStaleHover();

        if (!PreviewWalkthroughMouse (ev))
        {
            (void) m_walkthrough->OnMouse (ev);
        }

        Invalidate();
        return true;
    }

    if (!HasModalOverlay())
    {
        return false;
    }

    (void) OnOverlayMouse (ev);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FocusPressedControl
//
//  In a dialog a press focuses the control under it before the control sees
//  the press.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::FocusPressedControl (POINT clientPx)
{
    if (m_dialog.IsActive() && m_focus.FocusAtPoint (clientPx))
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangeFocusCue
//
//  The focus rectangle appears once a key moves the focus, and a press of a
//  mouse button hides it, for every control in the window.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::ChangeFocusCue (bool isVisible)
{
    if (IsFocusCueVisible() != isVisible)
    {
        SetFocusCueVisible (isVisible);
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RouteOverlayKey
//
//  An open walkthrough, or else a modal overlay, has every key. The
//  overlay's result is discarded: handled or not, the key stops at the overlay. The character
//  of a key the walkthrough took is discarded too, as the key may have
//  closed it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::RouteOverlayKey (WPARAM vk)
{
    DxuiKeyEvent  ev = {};



    m_isCharTaken = false;

    if (IsWalkthroughOpen())
    {
        m_isCharTaken = true;

        ev = DxuiInputState::MakeKeyEvent (DxuiKeyEventKind::Down, vk);

        if (!PreviewWalkthroughKey (ev))
        {
            (void) m_walkthrough->OnKey (ev);
        }

        Invalidate();
        return true;
    }

    if (!HasModalOverlay())
    {
        return false;
    }

    (void) OnOverlayKey (vk);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RouteOverlayChar
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::RouteOverlayChar (wchar_t ch)
{
    bool  isTaken = m_isCharTaken;



    m_isCharTaken = false;

    if (IsWalkthroughOpen() || isTaken)
    {
        return true;
    }

    if (!HasModalOverlay())
    {
        return false;
    }

    (void) OnOverlayChar (ch);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetWalkthrough
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::SetWalkthrough (DxuiWalkthrough * walkthrough)
{
    if (m_walkthrough != nullptr)
    {
        m_walkthrough->SetOnChange (nullptr);
    }

    m_walkthrough = walkthrough;

    m_wasWalkthroughOpen = false;

    if (m_walkthrough != nullptr)
    {
        m_walkthrough->SetOnChange ([this] () { OnWalkthroughChange(); });
    }

    OnWalkthroughChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowContextMenu
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::ShowContextMenu (std::vector<DxuiPopupMenuItem> items, POINT atPx)
{
    DxuiHwndSource  * host = GetPopupHost();



    if (host != nullptr && !items.empty())
    {
        DxuiContextMenu::Show (*host, atPx.x, atPx.y, std::move (items));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowKeyboardContextMenu
//
//  The menu of the control the keyboard acts on, under what it acts on. An
//  open menu bar has the keys instead.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::ShowKeyboardContextMenu()
{
    IDxuiControl                    * control = DxuiMenuBar::IsOpenIn (GetHwnd()) ? nullptr : GetKeyboardControl();
    DxuiContextMenuRequest            request;
    std::vector<DxuiPopupMenuItem>    items;
    POINT                             at      = {};
    bool                              isShown = false;



    request.isKeyboard = true;

    if (control != nullptr && control->IsVisible() && control->IsEnabled() && GetPopupHost() != nullptr
        && control->TryGetContextMenu (request, items, at) && !items.empty())
    {
        ShowContextMenu (std::move (items), at);
        isShown = true;
    }

    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKeyboardControl
//
//  A text box with the caret comes first, for a window that routes its keys
//  to the box itself.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiWindow::GetKeyboardControl() const
{
    IDxuiControl  * box = DxuiTextInput::FindFocusedIn (*this);



    return (box != nullptr) ? box : m_focus.GetFocusedControl();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnWalkthroughChange
//
//  Repaints. A walkthrough that has just opened ends the hover of the
//  controls under the pointer, which would otherwise stay lit behind the
//  dimming, once no press of theirs is under way.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::OnWalkthroughChange()
{
    bool  isOpen = IsWalkthroughOpen();



    if (isOpen && !m_wasWalkthroughOpen)
    {
        m_isHoverStale = true;
    }

    m_wasWalkthroughOpen = isOpen;
    m_isHoverStale       = m_isHoverStale && isOpen;

    ClearStaleHover();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearStaleHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::ClearStaleHover()
{
    if (m_isHoverStale && !m_isControlPress)
    {
        m_isHoverStale = false;
        m_mouse.ClearPointerPath();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RouteFilteredKey
//
//  The input filters, unless a walkthrough is open, which has every key.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::RouteFilteredKey (WPARAM vk)
{
    m_isCharTaken = false;

    return !IsWalkthroughOpen() && m_inputFilters.RunKey (vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAltF4
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::IsAltF4 (WPARAM vk) const
{
    return vk == VK_F4 && DxuiInputState::IsKeyDown (VK_MENU) && !DxuiInputState::IsKeyDown (VK_CONTROL) && !DxuiInputState::IsKeyDown (VK_SHIFT);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsWalkthroughOpen
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWindow::IsWalkthroughOpen() const
{
    return m_walkthrough != nullptr && m_walkthrough->IsOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWalkthroughBoundsPx
//
//  The client area, or the panel's bounds for a window with no HWND.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWindow::GetWalkthroughBoundsPx() const
{
    RECT  bounds = GetBounds();



    if (GetHwnd() != nullptr)
    {
        GetClientRect (GetHwnd(), &bounds);
    }

    return bounds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintWalkthrough
//
//  The card in the window's top layer, then, in a separate flush so it
//  covers the card, what the window paints over it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::PaintWalkthrough (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    const DxuiDpiScaler  * scaler   = GetScaler();
    DxuiDpiScaler          fallback;



    if (!IsWalkthroughOpen())
    {
        return;
    }

    m_walkthrough->Paint (painter, text, theme, (scaler != nullptr) ? *scaler : fallback, GetWalkthroughBoundsPx());

    painter.FlushLayer();

    PaintOverWalkthrough (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyUp
//
//  A release while a walkthrough is open stops here, so a tap of Alt doesn't
//  focus a menu bar behind it or open the window menu.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult DxuiWindow::OnKeyUp (WPARAM vk, LPARAM lParam)
{
    return IsWalkthroughOpen() ? DxuiMessageResult::Handled : OnWindowKeyUp (vk, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDialogTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiWindow::GetDialogTitle() const
{
    HWND          hwnd   = GetHwnd();
    int           length = (hwnd != nullptr) ? GetWindowTextLengthW (hwnd) : 0;
    std::wstring  title (length, L'\0');



    if (length > 0)
    {
        length = GetWindowTextW (hwnd, title.data(), length + 1);
        title.resize (length);
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CopyDialogText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWindow::CopyDialogText (const std::wstring & text)
{
    HWND         hwnd  = GetHwnd();
    FLASHWINFO   flash = { sizeof (flash), hwnd, FLASHW_CAPTION, 1, 0 };



    DxuiClipboard::SetText (hwnd, text);

    if (hwnd != nullptr)
    {
        FlashWindowEx (&flash);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOpenContextMenu
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupMenu * DxuiWindow::GetOpenContextMenu()
{
    if (m_source == nullptr || !m_source->GetContextMenu().IsVisible())
    {
        return nullptr;
    }

    return &m_source->GetContextMenu();
}
