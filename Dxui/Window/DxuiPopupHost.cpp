#include "Pch.h"

#include "DxuiWinRt.h"
#include "DxuiPopupHost.h"
#include "Theme/DxuiDwm.h"
#include "Theme/DxuiTheme.h"
#include "Render/DxuiShadow.h"
#include "Core/WindowTrace.h"
#include "Core/DxuiThread.h"
#include "Core/DxuiPanel.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "CoreMessaging.lib")





//  Absent from older SDKs' dwmapi.h: lets a window's own composition show
//  what is behind it through a host backdrop brush.
static constexpr DWORD    s_kDwmUseHostBackdropBrush = 17;

//  The timer behind ShowParams::onTick.
static constexpr UINT_PTR s_kTickTimerId             = 3;
static constexpr UINT     s_kTickMs                  = 16;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::Composition
//
//  The window's composition tree. The slide moves slide and clips it;
//  under the content, `backdrop` shows the blurred desktop through the card
//  when the popup asks for acrylic.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiPopupHost::Composition
{
    winrt::Windows::UI::Composition::Compositor                     compositor { nullptr };
    winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget   target     { nullptr };
    winrt::Windows::UI::Composition::ContainerVisual                slide      { nullptr };
    winrt::Windows::UI::Composition::SpriteVisual                   backdrop   { nullptr };
    winrt::Windows::UI::Composition::SpriteVisual                   content    { nullptr };
};



static constexpr UINT     s_kDefaultDpi          = 96;
static constexpr UINT     s_kShowMessage         = WM_APP + 0x51;   // shows a popup drawn and committed
static constexpr UINT     s_kGrowReadyMessage    = WM_APP + 1;      // the compositor has the grow's first frame
static constexpr UINT_PTR s_kGrowReadyTimer      = 2;               // uncloaks the popup if that message doesn't come
static constexpr UINT     s_kGrowReadyTimeoutMs  = 100;

std::atomic<uint32_t>  s_classSerial { 0 };





////////////////////////////////////////////////////////////////////////////////
//
//  GetWorkAreaForRect
//
//
//   Returns the monitor work-area rect (excludes the taskbar) for
//   the monitor that contains the supplied rect. Falls back to a
//   giant synthetic work area if the multi-monitor lookup fails so
//   callers always get a usable rect.
//
//   An edge, a rect with no height such as an in-place tip's anchor
//   along the top of what it lies over, that runs from one monitor
//   onto the next gets the work area the two share, so the popup is
//   not slid onto one of them and off what it lies over.
//
//
////////////////////////////////////////////////////////////////////////////////

RECT  DxuiPopupHost::GetWorkAreaForRect (const RECT & rectScreenPx)
{
    RECT          work     = { 0, 0, 1920, 1080 };
    RECT          band     = {};
    HMONITOR      monitor  = nullptr;
    MONITORINFO   info     = {};
    bool          isEdge   = rectScreenPx.bottom == rectScreenPx.top && rectScreenPx.right > rectScreenPx.left;



    // Either lookup failing leaves the synthetic 1920x1080 fallback, so a
    // popup always gets a usable rect to clamp against.
    monitor = DxuiDisplay::Get().MonitorFromRect (&rectScreenPx, MONITOR_DEFAULTTONEAREST);

    if (monitor != nullptr)
    {
        info.cbSize = sizeof (info);

        if (DxuiDisplay::Get().GetMonitorInfoW (monitor, &info))
        {
            work = info.rcWork;
        }
    }

    if (isEdge)
    {
        band = GetEdgeWorkArea (rectScreenPx, GetMonitorWorkAreas());
        work = (band.right > band.left) ? band : work;
    }

    return work;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::GetEdgeWorkArea
//
//  The work area the edge starts in, joined by the next one's to its right
//  wherever the edge runs on into it and the two meet, as those of monitors
//  side by side with no taskbar between them do, and so on along the edge.
//  The band they make runs from the lowest top to the highest bottom among
//  them, so all of it is on every monitor it crosses.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiPopupHost::GetEdgeWorkArea (
    const RECT               & edge,
    const std::vector<RECT>  & workAreas)
{
    RECT  band     = {};
    bool  isJoined = false;



    for (const RECT & area : workAreas)
    {
        bool  isStart = edge.left >= area.left && edge.left < area.right && edge.top >= area.top && edge.top < area.bottom;

        band = isStart ? area : band;
    }

    isJoined = band.right > band.left;

    while (isJoined && edge.right > band.right)
    {
        isJoined = false;

        for (const RECT & area : workAreas)
        {
            bool  isNext = !isJoined && area.left == band.right && area.right > area.left &&
                           edge.top >= area.top && edge.top < area.bottom;

            if (isNext)
            {
                band.right  = area.right;
                band.top    = (std::max) (band.top,    area.top);
                band.bottom = (std::min) (band.bottom, area.bottom);
                isJoined    = true;
            }
        }
    }

    return band;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::GetMonitorWorkAreas
//
//  Every monitor's work area, in screen pixels. A monitor that cannot be
//  read is left out.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<RECT> DxuiPopupHost::GetMonitorWorkAreas()
{
    std::vector<RECT>  areas;
    bool               isListed = false;



    isListed = DxuiDisplay::Get().EnumDisplayMonitors (nullptr, nullptr, CollectWorkArea, (LPARAM) &areas) != FALSE;
    IGNORE_RETURN_VALUE (isListed, false);

    return areas;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::CollectWorkArea
//
//  EnumDisplayMonitors' callback for GetMonitorWorkAreas.
//
////////////////////////////////////////////////////////////////////////////////

BOOL CALLBACK DxuiPopupHost::CollectWorkArea (
    HMONITOR  monitor,
    HDC       dc,
    LPRECT    rect,
    LPARAM    param)
{
    HRESULT              hr     = S_OK;
    std::vector<RECT>  & areas  = *(std::vector<RECT> *) param;
    MONITORINFO          info   = {};
    bool                 isRead = false;



    UNREFERENCED_PARAMETER (dc);
    UNREFERENCED_PARAMETER (rect);

    info.cbSize = sizeof (info);
    isRead      = DxuiDisplay::Get().GetMonitorInfoW (monitor, &info) != FALSE;
    CBR (isRead);

    areas.push_back (info.rcWork);

Error:
    return TRUE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::PlaceOnEdge
//
//  Position a rect of the supplied size on the chosen edge of an
//  anchor without any work-area clamping. Helper for placement.
//
////////////////////////////////////////////////////////////////////////////////

RECT  DxuiPopupHost::PlaceOnEdge (const RECT          & anchor,
                   DxuiPopupPlacement    edge,
                   SIZE                  popupSizePx)
{
    RECT  out = {};



    switch (edge)
    {
        case DxuiPopupPlacement::Below:
            out.left   = anchor.left;
            out.top    = anchor.bottom;
            break;

        case DxuiPopupPlacement::Above:
            out.left   = anchor.left;
            out.top    = anchor.top - popupSizePx.cy;
            break;

        case DxuiPopupPlacement::Right:
            out.left   = anchor.right;
            out.top    = anchor.top;
            break;

        case DxuiPopupPlacement::Left:
            out.left   = anchor.left - popupSizePx.cx;
            out.top    = anchor.top;
            break;

        case DxuiPopupPlacement::AtCursor:
            // Anchor's (left, top) is treated as the cursor point.
            out.left   = anchor.left;
            out.top    = anchor.top;
            break;
    }

    out.right  = out.left + popupSizePx.cx;
    out.bottom = out.top  + popupSizePx.cy;
    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost
//
//  Default constructor — does not allocate OS resources. Caller must
//  follow with Initialize() (production) or InitializeForTest()
//  before invoking Show().
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupHost::DxuiPopupHost()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiPopupHost
//
//  Idempotent teardown via Shutdown().
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupHost::~DxuiPopupHost()
{
    Shutdown();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
//  Brings up the popup's own render facades on the OWNER's D3D device.
//
//  Sharing the device rather than creating one is the point: a popup is a
//  separate top-level HWND with its own swap chain, but a second D3D device
//  would mean a second driver context and no ability to share resources with
//  the window it belongs to.
//
//  The two facades take different inputs for a real reason -- DxuiPainter
//  needs the immediate CONTEXT, while DxuiTextRenderer derives its own D2D
//  device from the D3D DEVICE and manages its own context.
//
//  Neither is bound to a back buffer here; that happens in
//  CreateBackBufferRtv, once the popup HWND and its swap chain exist. So an
//  initialized host is ready to serve popups but owns no window yet.
//
//  InitializeForTest exists alongside this so popup PLACEMENT and dismissal
//  logic can be tested with no device, no window, and no GPU -- which is why
//  the render-ready flag is tracked separately from initialized.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::Initialize (HINSTANCE              hInstance,
                                  ID3D11Device         * device,
                                  ID3D11DeviceContext  * context)
{
    HRESULT  hr  = S_OK;



    DXUI_ASSERT_UI_THREAD();

    CBRA (!m_initialized);
    CBRAEx (hInstance != nullptr, E_INVALIDARG);
    CBRAEx (device    != nullptr, E_INVALIDARG);
    CBRAEx (context   != nullptr, E_INVALIDARG);

    m_hInstance   = hInstance;
    m_device      = device;
    m_context     = context;

    // Per-popup render facades on the shared device. DxuiPainter needs
    // the immediate context; DxuiTextRenderer derives its own D2D device
    // from the D3D device. Bound to the back buffer in CreateBackBufferRtv.
    hr = m_painter.Initialize (device, context);
    CHRA (hr);

    hr = m_textRenderer.Initialize (device);
    CHRA (hr);

    m_renderReady = true;
    m_initialized = true;
    m_testMode    = false;

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeForTest
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::InitializeForTest()
{
    DXUI_ASSERT_UI_THREAD();

    m_initialized = true;
    m_testMode    = true;
    m_renderReady = false;
    m_hInstance   = nullptr;
    m_device      = nullptr;
    m_context     = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Shutdown
//
//  Closes any open popup, destroys the window and composition, and unregisters
//  the window class.
//
//  Closing FIRST matters: Close resolves the completion promise, and skipping
//  it would leave a caller waiting on a popup whose window is already gone.
//
//  The window class is unregistered because each host registers its own
//  uniquely-named class. Leaving it behind leaks a class registration per
//  host, which matters for a type that is created and destroyed with the
//  panels that use it rather than once per process.
//
//  Every pointer is cleared -- device, context, parent, active child -- since
//  all of them are BORROWED and the lenders can outlive or predecease this
//  object in either order.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::Shutdown()
{
    DXUI_ASSERT_UI_THREAD();

    if (m_open)
    {
        Close (0);
    }

    DestroyHwndAndComposition();

    if (m_classRegistered && m_hInstance != nullptr)
    {
        UnregisterClassW (m_className.c_str(), m_hInstance);
        m_classRegistered = false;
    }

    m_className.clear();
    m_initialized = false;
    m_testMode    = false;
    m_renderReady = false;
    m_hInstance   = nullptr;
    m_device      = nullptr;
    m_context     = nullptr;
    m_parent      = nullptr;
    m_activeChild = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::IsOwnerInFront
//
//  True with no owner, or when the foreground window is the owner or a
//  window that owns it, as a submenu's owner is a menu of the active window.
//  A window that two top-level windows share as owner isn't the foreground
//  window, so the other window's popup isn't counted as in front.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::IsOwnerInFront() const
{
    HWND  foreground = GetForegroundWindow();
    HWND  window     = (m_params.ownerHwnd != nullptr) ? GetAncestor (m_params.ownerHwnd, GA_ROOT) : nullptr;



    if (m_params.ownerHwnd == nullptr)
    {
        return true;
    }

    while (window != nullptr && window != foreground)
    {
        window = GetWindow (window, GW_OWNER);
    }

    return window != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Show
//
//  Computes the final placement rect, ensures the popup HWND /
//  composition swap chain exist (production mode only), repositions
//  + shows the HWND, and arms the completion promise.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::Show (ShowParams params)
{
    HRESULT        hr               = S_OK;
    RECT           workArea         = {};
    RECT           placedRect       = {};
    RECT           windowRect       = {};
    SIZE           sizePx           = {};
    UINT           dpi              = s_kDefaultDpi;



    DXUI_ASSERT_UI_THREAD();

    CBRA (m_initialized);

    // Already open? Re-show with new params (close prior completion).
    if (m_open)
    {
        Close (0);
    }

    m_params = std::move (params);

    // A popup's text is drawn in its owner's typography.
    m_textRenderer.SetTypographyWindow (m_params.ownerHwnd);

    // Convert DIPs -> Px at the owner's DPI (fall back to 96 if no
    // owner HWND was supplied — typical in tests).
    if (m_params.ownerHwnd != nullptr)
    {
        dpi = DxuiDisplay::Get().GetDpiForWindow (m_params.ownerHwnd);
        if (dpi == 0) { dpi = s_kDefaultDpi; }
    }

    sizePx = GetCardSizePx (dpi);

    workArea   = GetWorkAreaForRect (m_params.anchorRectScreen);
    placedRect = ComputePlacementForTest (m_params.anchorRectScreen,
                                          workArea,
                                          m_params.placement,
                                          sizePx,
                                          m_params.flipIfOffscreen);
    m_placedRectScreenPx = placedRect;

    // The window is the card plus a margin that holds the drawn shadow. The
    // placed rect stays the card, so a consumer measuring itself against it
    // and every placement decision above are unchanged.
    m_dpi                = dpi;
    m_shadowMarginPx     = m_params.shadow ? MulDiv ((int) std::ceil (DxuiShadow::GetMarginDip (m_params.shadowStyle)), (int) dpi, (int) s_kDefaultDpi) : 0;
    windowRect.left      = placedRect.left   - m_shadowMarginPx;
    windowRect.top       = placedRect.top    - m_shadowMarginPx;
    windowRect.right     = placedRect.right  + m_shadowMarginPx;
    windowRect.bottom    = placedRect.bottom + m_shadowMarginPx;
    m_windowRectScreenPx = windowRect;
    m_tracedPaint        = false;

    // Reset the completion promise for this Show cycle.
    m_completionPromise  = std::promise<int>();
    m_completionPending  = true;
    m_open               = true;
    m_resultCode         = 0;
    m_swallowRelease     = false;
    m_isDragging         = false;

    // Test mode: no HWND, no swap chain. The state set above is the entire
    // deliverable; tests inspect GetParams(), GetPlacedRectScreenPx(), and
    // GetCompletion() directly.
    BAIL_OUT_IF (m_testMode, S_OK);

    hr = EnsureWindowClass();
    CHRA (hr);

    hr = CreateHwndAndComposition (windowRect);
    CHRA (hr);

    if (WindowTrace::IsOn())
    {
        RECT  actualWindow = {};
        RECT  actualClient = {};

        GetWindowRect (m_hwnd, &actualWindow);
        GetClientRect (m_hwnd, &actualClient);
        WindowTrace::Log ("popup.show", "popup",
                          "card " + std::to_string (placedRect.right - placedRect.left) + "x" +
                          std::to_string (placedRect.bottom - placedRect.top) +
                          " asked window " + std::to_string (windowRect.right - windowRect.left) + "x" +
                          std::to_string (windowRect.bottom - windowRect.top) +
                          " got window " + std::to_string (actualWindow.right - actualWindow.left) + "x" +
                          std::to_string (actualWindow.bottom - actualWindow.top) +
                          " client " + std::to_string (actualClient.right) + "x" +
                          std::to_string (actualClient.bottom) +
                          " margin " + std::to_string (m_shadowMarginPx) +
                          " dpi " + std::to_string (dpi));
    }

    // No DwmExtendFrameIntoClientArea. A glass frame on a surface composited
    // with premultiplied alpha paints DWM's frame fill into the transparent
    // margin, which is exactly where the drawn shadow has to show through.
    //
    // DWM rounds the window only when the host is NOT drawing the rounded
    // card itself. With a shadow margin the window's corners are transparent
    // surround, and DWM's corner clip would cut the shadow off there.
    DxuiDwm::ApplyRoundedCorners (m_hwnd, m_shadowMarginPx == 0 && !m_params.squareCorners);

    // DWM's fade on ShowWindow and SW_HIDE is off, since the popup animates
    // itself. DWM's fade drew the menu's last picture, fully open, over the
    // first frames of the slide.
    {
        BOOL     isDisabled = TRUE;
        HRESULT  hrDwm      = DwmSetWindowAttribute (m_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &isDisabled, sizeof (isDisabled));

        IGNORE_RETURN_VALUE (hrDwm, S_OK);
    }

    ApplyAcrylic();

    // PAINT BEFORE SHOWING. These popups come from a pool and are handed
    // back most-recently-used first, so the window about to be shown is
    // usually the one the PREVIOUS menu was drawn into, and its swap chain
    // still holds that menu's pixels. Showing first and painting after put
    // the old menu on screen for a frame, which read as the new menu
    // flickering through the old one's rows on the way from one title to the
    // next. The HWND and swap chain are live from CreateHwndAndComposition;
    // visibility was never what they needed.
    //
    // A slide down starts from its first frame in the same commit. Without
    // this, the pooled window's visual is fully open, where the last slide
    // ended, and the commit that moves it to the start can land after
    // ShowWindow.
    if (m_params.revealMs > 0 && !m_params.revealFade && m_comp && placedRect.top >= m_params.anchorRectScreen.top)
    {
        float        distance = (float) (placedRect.bottom - placedRect.top) * kSlideFraction;
        D2D1_RECT_F  clip     = { 0.0f, (float) m_shadowMarginPx + distance,
                                  (float) (windowRect.right - windowRect.left), (float) (windowRect.bottom - windowRect.top) };

        SetSlide (-distance, &clip);
    }

    RenderNow();

    if (m_params.onTick)
    {
        UINT_PTR  timer = SetTimer (m_hwnd, s_kTickTimerId, s_kTickMs, nullptr);

        CWRA (timer != 0);
    }

    // SHOWN FROM THE MESSAGE LOOP, after the composition has committed the
    // frame drawn above. The composition commits when this thread returns to
    // its loop, so a window shown here appeared with the acrylic backdrop
    // and none of the frame for a moment, worst for the first menu ever
    // opened. The serial tells a message for this show from one posted for
    // an earlier show of the same pooled window.
    m_showSerial++;
    m_isShowPending = true;
    PostMessageW (m_hwnd, s_kShowMessage, (WPARAM) m_showSerial, 0);

Error:

    if (FAILED (hr))
    {
        // Show failed — fulfil completion immediately so callers
        // awaiting the future don't deadlock.
        if (m_completionPending)
        {
            m_completionPromise.set_value (-1);
            m_completionPending = false;
        }

        m_open = false;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Close
//
//  Hides the popup, unlinks it from the popup chain, resolves the completion
//  promise, and notifies the owner.
//
//  m_open is cleared FIRST, which makes this function re-entrant by
//  construction: the onClosed callback routinely calls ReleasePopup, which can
//  reach Close again, and the early exit turns that second entry into a no-op
//  instead of a recursion.
//
//  For the same reason onClosed is captured into a local before the content is
//  dropped -- the callback lives in the params being cleared, so calling it
//  through the member would invoke a destroyed std::function.
//
//  Chain bookkeeping is undone in both directions. A nested popup must clear
//  the PARENT's pointer to itself as well as its own, or the parent keeps
//  routing to a hidden child.
//
//  Capture is released before hiding, since a hidden window holding mouse
//  capture swallows input for the entire application.
//
//  The window is HIDDEN, not destroyed. These popups are pooled, so hiding is
//  what returns one to the pool with its swap chain intact and makes the next
//  Show cheap.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::Close (int resultCode)
{
    std::function<void()>  onClosed;
    DxuiPopupHost *        parent   = m_parent;



    DXUI_ASSERT_UI_THREAD();

    if (!m_open)
    {
        return;
    }

    m_resultCode = resultCode;
    m_open       = false;
    m_isDragging = false;

    // These popups are pooled, so a reveal left running would be inherited by
    // whatever opens next in this window.
    m_revealing   = false;
    m_revealOut   = false;
    m_revealAlpha = 1.0f;

    if (m_hwnd != nullptr)
    {
        (void) KillTimer (m_hwnd, kRevealTimerId);
    }

    if (!m_isGrown)
    {
        SetSlide (0.0f, nullptr);
    }

    // Detach from chain bookkeeping.
    if (m_parent != nullptr && m_parent->m_activeChild == this)
    {
        m_parent->m_activeChild = nullptr;
    }

    m_parent      = nullptr;
    m_activeChild = nullptr;

    if (!m_testMode && m_hwnd != nullptr)
    {
        KillTimer (m_hwnd, s_kTickTimerId);

        if (GetCapture() == m_hwnd)
        {
            ReleaseCapture();
        }

        SetSlideCloaked (false);
        m_isShowPending = false;
        SetSlideOpacity (1.0f);
        ShowWindow (m_hwnd, SW_HIDE);

        //  After the window is hidden, so the content doesn't jump first.
        if (m_isGrown)
        {
            KillTimer (m_hwnd, s_kGrowReadyTimer);
            SetContentOffset (POINT {});
        }

        //  A submenu took the mouse from the menu it opened from; closing hands
        //  it back, so a click outside still dismisses the menu left open.
        if (parent != nullptr && parent->m_open && parent->m_hwnd != nullptr && parent->m_params.grabsCapture)
        {
            SetCapture (parent->m_hwnd);
        }
    }

    // Capture onClosed before dropping content so the owning widget
    // can clear its open/active state and return us to the pool. Close
    // early-exits on re-entry (m_open is already false), so a
    // ReleasePopup() from within onClosed does not recurse.
    m_isGrown = false;
    onClosed  = m_params.onClosed;
    m_params.content.reset();

    if (m_completionPending)
    {
        m_completionPromise.set_value (resultCode);
        m_completionPending = false;
    }

    if (onClosed)
    {
        onClosed();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CloseChainForOutsidePress
//
//  A press outside every popup of the chain closes this popup and each
//  popup above it that closes on an outside press. Only the innermost popup
//  has the mouse capture, so the popups above it don't receive the press.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::CloseChainForOutsidePress()
{
    std::vector<DxuiPopupHost *>  chain;



    for (DxuiPopupHost * up = m_parent; up != nullptr; up = up->m_parent)
    {
        chain.push_back (up);
    }

    Close (0);

    for (DxuiPopupHost * up : chain)
    {
        if (up->m_open && (up->m_params.dismiss == DxuiPopupDismiss::OnClickOutside || up->m_params.dismiss == DxuiPopupDismiss::OnClickAnywhere))
        {
            up->Close (0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSiblingPopup
//
//  Whether a window is another popup of this one's owner, as a submenu is.
//  Asked when the mouse moves to a window before that window's popup has been
//  linked to this one, so it goes by the window's class and owner rather than
//  by the link.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::IsSiblingPopup (HWND hwnd) const
{
    constexpr size_t  s_kPrefixLength = 14;   // "DxuiPopupHost_"



    wchar_t  className[64] = {};
    bool     sibling       = false;



    if (hwnd != nullptr && hwnd != m_hwnd && GetWindow (hwnd, GW_OWNER) == GetWindow (m_hwnd, GW_OWNER)
        && GetClassNameW (hwnd, className, (int) ARRAYSIZE (className)) > 0)
    {
        sibling = wcsncmp (className, L"DxuiPopupHost_", s_kPrefixLength) == 0;
    }

    return sibling;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCompletion
//
////////////////////////////////////////////////////////////////////////////////

std::future<int> DxuiPopupHost::GetCompletion()
{
    DXUI_ASSERT_UI_THREAD();
    return m_completionPromise.get_future();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetParentPopup
//
//  Establishes a cascading-submenu link. A click inside any popup
//  in the chain (this popup, its parent, grandparent, …) counts as
//  inside-chain rather than outside, so the chain does not dismiss
//  when the user mouses up into an ancestor.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SetParentPopup (DxuiPopupHost * parent)
{
    DXUI_ASSERT_UI_THREAD();

    // Detach from prior parent's active-child slot.
    if (m_parent != nullptr && m_parent->m_activeChild == this)
    {
        m_parent->m_activeChild = nullptr;
    }

    m_parent = parent;

    if (m_parent != nullptr)
    {
        m_parent->m_activeChild = this;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Update
//
//  The placement Show computes, against the new anchor and size, applied to
//  the window already on screen: the swap chain resized when the size
//  changed, the window moved in place, and the content drawn again at once.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::Update (const RECT & anchorRectScreen, SIZE sizeDip)
{
    HRESULT  hr         = S_OK;
    SIZE     sizePx     = {};
    RECT     workArea   = {};
    RECT     placedRect = {};
    RECT     windowRect = {};
    RECT     content    = {};
    RECT     priorRect  = m_windowRectScreenPx;
    bool     isSameSize = false;
    UINT     flags      = SWP_NOACTIVATE;



    DXUI_ASSERT_UI_THREAD();

    CBRA (m_open);

    m_params.anchorRectScreen = anchorRectScreen;
    m_params.sizeDip          = sizeDip;

    sizePx.cx  = MulDiv (sizeDip.cx, (int) m_dpi, (int) s_kDefaultDpi);
    sizePx.cy  = MulDiv (sizeDip.cy, (int) m_dpi, (int) s_kDefaultDpi);
    workArea   = GetWorkAreaForRect (anchorRectScreen);
    placedRect = ComputePlacementForTest (anchorRectScreen, workArea, m_params.placement, sizePx, m_params.flipIfOffscreen);

    windowRect.left   = placedRect.left   - m_shadowMarginPx;
    windowRect.top    = placedRect.top    - m_shadowMarginPx;
    windowRect.right  = placedRect.right  + m_shadowMarginPx;
    windowRect.bottom = placedRect.bottom + m_shadowMarginPx;

    //  A window that grew out of a rect is larger than its content. It stays
    //  that large, so its content isn't moved by the window and the
    //  compositor in different frames.
    content = windowRect;

    if (m_isGrown)
    {
        UnionRect (&windowRect, &content, &priorRect);
    }

    m_placedRectScreenPx = placedRect;
    m_windowRectScreenPx = windowRect;

    BAIL_OUT_IF (m_testMode, S_OK);

    hr = ResizeSwapChain (content.right - content.left, content.bottom - content.top);
    CHRA (hr);

    //  The composition's visuals are sized with the swap chain. Left at the
    //  old size, a tip updated in place to a longer string had its new text
    //  clipped at the old width.
    SetCompositionSize (content.right - content.left, content.bottom - content.top);

    if (m_isGrown)
    {
        SetContentOffset (POINT { content.left - windowRect.left, content.top - windowRect.top });
    }

    //  A tip that follows the pointer is moved every frame. A move without
    //  a change of size doesn't raise the window again, copy its old bits
    //  or redraw it, each of which is slow and none of which a window drawn
    //  from a swap chain needs. A window already in place isn't moved.
    isSameSize = windowRect.right - windowRect.left == priorRect.right - priorRect.left && windowRect.bottom - windowRect.top == priorRect.bottom - priorRect.top;

    if (isSameSize)
    {
        flags |= SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOCOPYBITS | SWP_NOREDRAW | SWP_NOSENDCHANGING;
    }
    else if (!IsOwnerInFront())
    {
        //  Raising the popup would raise its owner over the active window.
        flags |= SWP_NOZORDER | SWP_NOOWNERZORDER;
    }

    if (!isSameSize || windowRect.left != priorRect.left || windowRect.top != priorRect.top)
    {
        SetWindowPos (m_hwnd, HWND_TOPMOST, windowRect.left, windowRect.top, windowRect.right - windowRect.left, windowRect.bottom - windowRect.top, flags);
    }

    RenderNow();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BeginDrag
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::BeginDrag (POINT screenPx)
{
    m_isDragging  = m_open && m_params.isDraggable;
    m_dragPointPx = screenPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragTo
//
//  Moves the window without a repaint: its content is composited from the swap
//  chain, so it moves with it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::DragTo (POINT screenPx)
{
    int  dx = screenPx.x - m_dragPointPx.x;
    int  dy = screenPx.y - m_dragPointPx.y;



    if (!m_open || !m_isDragging || (dx == 0 && dy == 0))
    {
        return;
    }

    m_dragPointPx = screenPx;

    OffsetRect (&m_params.anchorRectScreen, dx, dy);
    OffsetRect (&m_placedRectScreenPx,      dx, dy);
    OffsetRect (&m_windowRectScreenPx,      dx, dy);

    if (m_hwnd != nullptr)
    {
        SetWindowPos (m_hwnd, nullptr, m_windowRectScreenPx.left, m_windowRectScreenPx.top, 0, 0,
                      SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOREDRAW);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleDpiChanged
//
//  Called by DxuiHwndSource's WM_DPICHANGED_BEFOREPARENT handler so
//  cross-monitor popups re-DPI before the owner repaints.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::HandleDpiChanged (UINT newDpi)
{
    DXUI_ASSERT_UI_THREAD();

    // Currently the popup host stashes only the size-in-DIPs; the
    // next Show() recomputes pixel sizes against the new DPI. If a
    // popup is mid-flight when DPI changes we'd want to re-place it
    // here — left as a follow-up since the dismiss-on-WM_MOVE
    // policy normally closes the popup before this fires.
    (void) newDpi;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClampVertically
//
//  A rect shifted up or down into the work area; one taller than the work
//  area has its top at the work area's top.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiPopupHost::ClampVertically (RECT placed, RECT monitorWorkAreaPx)
{
    LONG  shift = 0;



    if (placed.bottom > monitorWorkAreaPx.bottom)
    {
        shift = placed.bottom - monitorWorkAreaPx.bottom;
    }

    if (placed.top - shift < monitorWorkAreaPx.top)
    {
        shift = placed.top - monitorWorkAreaPx.top;
    }

    placed.top    -= shift;
    placed.bottom -= shift;

    return placed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputePlacementForTest
//
//  Pure-function placement helper. Tries the preferred edge first;
//  if flipIfOffscreen is set and the placed rect would extend past
//  the work area on that edge, flips to the opposite edge and
//  re-checks. After edge selection the rect is finally clamped to
//  the work area on the orthogonal axis so it never paints off
//  the monitor. A popup above or below its anchor that fits on
//  neither side opens on the side with more room, shifted into the
//  work area, as a tall menu does in Windows.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiPopupHost::ComputePlacementForTest (
    RECT                anchorScreenPx,
    RECT                monitorWorkAreaPx,
    DxuiPopupPlacement  preferred,
    SIZE                popupSizePx,
    bool                flipIfOffscreen)
{
    DxuiPopupPlacement  chosen     = preferred;
    RECT                placed     = {};
    bool                outBelow   = false;
    bool                outAbove   = false;
    bool                outRight   = false;
    bool                outLeft    = false;



    placed = PlaceOnEdge (anchorScreenPx, preferred, popupSizePx);

    if (flipIfOffscreen)
    {
        switch (preferred)
        {
            case DxuiPopupPlacement::Below:
                outBelow = placed.bottom > monitorWorkAreaPx.bottom;
                if (outBelow)
                {
                    chosen = DxuiPopupPlacement::Above;
                    placed = PlaceOnEdge (anchorScreenPx, chosen, popupSizePx);
                    outAbove = placed.top < monitorWorkAreaPx.top;
                }

                if (outBelow && outAbove)
                {
                    chosen = (monitorWorkAreaPx.bottom - anchorScreenPx.bottom >= anchorScreenPx.top - monitorWorkAreaPx.top) ? DxuiPopupPlacement::Below : DxuiPopupPlacement::Above;
                    placed = ClampVertically (PlaceOnEdge (anchorScreenPx, chosen, popupSizePx), monitorWorkAreaPx);
                }

                break;

            case DxuiPopupPlacement::Above:
                outAbove = placed.top < monitorWorkAreaPx.top;
                if (outAbove)
                {
                    chosen = DxuiPopupPlacement::Below;
                    placed = PlaceOnEdge (anchorScreenPx, chosen, popupSizePx);
                    outBelow = placed.bottom > monitorWorkAreaPx.bottom;
                }

                if (outAbove && outBelow)
                {
                    chosen = (anchorScreenPx.top - monitorWorkAreaPx.top >= monitorWorkAreaPx.bottom - anchorScreenPx.bottom) ? DxuiPopupPlacement::Above : DxuiPopupPlacement::Below;
                    placed = ClampVertically (PlaceOnEdge (anchorScreenPx, chosen, popupSizePx), monitorWorkAreaPx);
                }

                break;

            case DxuiPopupPlacement::Right:
                outRight = placed.right > monitorWorkAreaPx.right;
                if (outRight)
                {
                    chosen = DxuiPopupPlacement::Left;
                    placed = PlaceOnEdge (anchorScreenPx, chosen, popupSizePx);
                }

                break;

            case DxuiPopupPlacement::Left:
                outLeft = placed.left < monitorWorkAreaPx.left;
                if (outLeft)
                {
                    chosen = DxuiPopupPlacement::Right;
                    placed = PlaceOnEdge (anchorScreenPx, chosen, popupSizePx);
                }

                break;

            case DxuiPopupPlacement::AtCursor:
                // Cursor-placed popups don't flip — they slide.
                break;
        }
    }

    // Orthogonal clamp to keep the popup inside the work area on the
    // axis we did NOT just choose.
    if (chosen == DxuiPopupPlacement::Below ||
        chosen == DxuiPopupPlacement::Above ||
        chosen == DxuiPopupPlacement::AtCursor)
    {
        if (placed.right > monitorWorkAreaPx.right)
        {
            LONG  shift = placed.right - monitorWorkAreaPx.right;
            placed.left  -= shift;
            placed.right -= shift;
        }

        if (placed.left < monitorWorkAreaPx.left)
        {
            LONG  shift = monitorWorkAreaPx.left - placed.left;
            placed.left  += shift;
            placed.right += shift;
        }
    }

    if (chosen == DxuiPopupPlacement::Right ||
        chosen == DxuiPopupPlacement::Left ||
        chosen == DxuiPopupPlacement::AtCursor)
    {
        if (placed.bottom > monitorWorkAreaPx.bottom)
        {
            LONG  shift = placed.bottom - monitorWorkAreaPx.bottom;
            placed.top    -= shift;
            placed.bottom -= shift;
        }

        if (placed.top < monitorWorkAreaPx.top)
        {
            LONG  shift = monitorWorkAreaPx.top - placed.top;
            placed.top    += shift;
            placed.bottom += shift;
        }
    }

    return placed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShouldDismissForTest
//
//  Per-policy classification: should an event of type `reason`
//  dismiss a popup configured with `policy`?
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::ShouldDismissForTest (DxuiPopupDismiss        policy,
                                          DxuiPopupDismissReason  reason)
{
    // An explicit Close() dismisses under every policy, including Manual --
    // that is what makes Manual "only Close() dismisses" rather than "nothing
    // dismisses".
    bool  dismisses = (reason == DxuiPopupDismissReason::Manual);



    switch (policy)
    {
        case DxuiPopupDismiss::OnClickOutside:
            // Clicks inside the popup or anywhere in its owner chain are NOT
            // dismiss-events -- that's the entire point of the chain
            // (cascading submenus).
            dismisses = dismisses
                        || reason == DxuiPopupDismissReason::ClickOutsideChain;
            break;

        case DxuiPopupDismiss::OnClickAnywhere:
            // Any click dismisses; pointer-leave does not.
            dismisses = dismisses
                        || reason == DxuiPopupDismissReason::ClickInsidePopup
                        || reason == DxuiPopupDismissReason::ClickInsideChainAncestor
                        || reason == DxuiPopupDismissReason::ClickOutsideChain;
            break;

        case DxuiPopupDismiss::OnPointerLeave:
            dismisses = dismisses
                        || reason == DxuiPopupDismissReason::PointerLeftPopup;
            break;

        case DxuiPopupDismiss::Manual:
            // Nothing to add: the Manual reason above is the only dismissal.
            break;
    }

    return dismisses;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsHitTransparent
//
//  WS_EX_TRANSPARENT takes a window out of hit testing only together with
//  WS_EX_LAYERED, which these popups do not have, so WndProc returns
//  HTTRANSPARENT from WM_NCHITTEST for a pass-through popup. Before this, an
//  in-place tip under the pointer was hit instead of the window beneath.
//  That window received WM_MOUSELEAVE and hid the tip, the next move over it
//  brought the tip back up, and the cycle repeated without end.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::IsHitTransparent (DxuiPopupInput  input,
                                      bool            isInCard)
{
    return input == DxuiPopupInput::PassThrough || !isInCard;
}





////////////////////////////////////////////////////////////////////////////////
//
//  s_WndProcThunk
//
////////////////////////////////////////////////////////////////////////////////

LRESULT CALLBACK DxuiPopupHost::s_WndProcThunk (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DxuiPopupHost  * self   = nullptr;
    CREATESTRUCTW  * cs     = nullptr;
    LRESULT          result = 0;



    // WM_NCCREATE is where the instance pointer arrives, so it is handled
    // before (and never by) the instance WndProc. Messages that precede it,
    // or arrive after the pointer is cleared, also go straight to DefWindowProc.
    if (msg == WM_NCCREATE)
    {
        cs = reinterpret_cast<CREATESTRUCTW *> (lp);
        SetWindowLongPtrW (hwnd, GWLP_USERDATA, (LONG_PTR) cs->lpCreateParams);
    }
    else
    {
        self = reinterpret_cast<DxuiPopupHost *> (GetWindowLongPtrW (hwnd, GWLP_USERDATA));
    }

    result = (self != nullptr) ? self->WndProc (msg, wp, lp)
                               : DefWindowProcW (hwnd, msg, wp, lp);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetContentClientRect
//
//  The client rect less the shadow margin -- the card, in window-client
//  pixels. With no margin it is the whole client rect.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiPopupHost::GetContentClientRect() const
{
    RECT  rc = {};



    if (m_isGrown)
    {
        rc = m_placedRectScreenPx;
        OffsetRect (&rc, -m_windowRectScreenPx.left, -m_windowRectScreenPx.top);

        return rc;
    }

    GetClientRect (m_hwnd, &rc);
    InflateRect   (&rc, -m_shadowMarginPx, -m_shadowMarginPx);

    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindAncestorAt
//
//  Nearest ancestor first, so where two levels overlap the point goes to the
//  one drawn on top.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupHost * DxuiPopupHost::FindAncestorAt (POINT clientPx, POINT & outCardPx) const
{
    DxuiPopupHost *  ancestor = m_parent;
    POINT            screen   = clientPx;
    POINT            local    = {};
    RECT             card     = {};



    if (m_testMode || m_hwnd == nullptr)
    {
        return nullptr;
    }

    ClientToScreen (m_hwnd, &screen);

    for (; ancestor != nullptr; ancestor = ancestor->m_parent)
    {
        if (!ancestor->m_open || ancestor->m_hwnd == nullptr)
        {
            continue;
        }

        local = screen;
        ScreenToClient (ancestor->m_hwnd, &local);
        card  = ancestor->GetContentClientRect();

        if (PtInRect (&card, local))
        {
            outCardPx = POINT { local.x - card.left, local.y - card.top };
            return ancestor;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WndProc
//
//  The popup window's message handler: dismissal policy, hover routing, and
//  click classification.
//
//  Clicks are handled differently depending on whether the popup holds CAPTURE,
//  and both paths are needed. WITH capture the popup receives clicks anywhere
//  on screen, so it must classify inside versus outside and dismiss on the
//  latter. WITHOUT capture the OS only delivers clicks that land on the popup
//  itself, so they are inherently inside.
//
//  MA_NOACTIVATE is returned for WM_MOUSEACTIVATE so clicking the popup never
//  steals activation from its owner -- the window keeps its active caption and
//  its focus while the user drives the popup. The window is WS_EX_NOACTIVATE
//  as well; both are needed, since the style governs how the popup is shown
//  and this governs what a click does to it.
//
//  Dismissal is policy-driven rather than fixed, so a tooltip closing on
//  pointer-leave, a menu closing on click-outside, and a dialog that closes
//  only on command all share one implementation.
//
//  Losing capture or app activation dismisses under every non-Manual policy.
//  A popup that outlives the app losing focus reappears floating over another
//  application's window.
//
//  Hover is routed on every move without filtering. The consumer compares
//  against its own highlight and marks dirty only on a change, so the cost
//  stays low where the knowledge is.
//
//  A submenu holds the capture, so moves and presses over the menus it opened
//  from arrive here, not at them. Those go on to the ancestor under the
//  pointer, the way a Windows menu keeps tracking its parent levels: hovering
//  a peer of the submenu's row highlights it and closes the submenu, and
//  clicking one picks it. The ancestor's callback can close this popup, which
//  only hides the window, so nothing here reads a member after it.
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiPopupHost::WndProc (UINT msg, WPARAM wp, LPARAM lp)
{
    POINT            pt          = { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) };
    RECT             rc          = {};
    bool             haveCapture = false;
    bool             inside      = false;
    bool             claimed     = false;
    bool             isRevealing = false;
    LRESULT          result      = 0;
    DxuiPopupHost *  ancestor    = nullptr;
    POINT            ancestorPx  = {};



    switch (msg)
    {
        case s_kShowMessage:
            if (m_open && (uint32_t) wp == m_showSerial)
            {
                ShowDrawn();
            }

            return 0;
        case WM_LBUTTONUP:
            if (m_isDragging)
            {
                EndDrag();
                claimed = true;
                break;
            }

            //  The release of a press that picked a row and closed the menu
            //  ends here, so the window under the pointer doesn't take it as
            //  a click.
            if (m_swallowRelease)
            {
                m_swallowRelease = false;
                ReleaseCapture();
                claimed = true;
            }

            break;

        case WM_CAPTURECHANGED:
            m_swallowRelease = false;

            //  A submenu opening from this menu takes the mouse to show itself.
            //  That is not the menu losing the mouse to the rest of the screen,
            //  so the menu stays; the submenu hands the mouse back as it closes.
            if (m_open && m_params.dismiss != DxuiPopupDismiss::Manual && !IsSiblingPopup ((HWND) lp))
            {
                Close (0);
            }

            claimed = true;
            break;

        case WM_ACTIVATEAPP:
            if (m_open && m_params.dismiss != DxuiPopupDismiss::Manual)
            {
                Close (0);
            }

            claimed = true;
            break;

        case WM_MOUSEMOVE:
            if (m_isDragging && (wp & MK_LBUTTON) != 0)
            {
                POINT  screen = pt;

                ClientToScreen (m_hwnd, &screen);
                DragTo (screen);
                claimed = true;
                break;
            }

            //  A move with the button up ends a drag whose release went to
            //  another window.
            EndDrag();

            // Hover routing (popup-local pixels). The consumer compares
            // against its current highlight and MarkDirty()s on change,
            // so this stays cheap despite firing on every move.
            if (m_open && m_params.onMoveInside)
            {
                rc = GetContentClientRect();

                if (PtInRect (&rc, pt))
                {
                    m_params.onMoveInside (POINT { pt.x - rc.left, pt.y - rc.top });
                    break;
                }
            }

            ancestor = m_open ? FindAncestorAt (pt, ancestorPx) : nullptr;

            if (ancestor != nullptr && ancestor->m_params.onMoveInside)
            {
                ancestor->m_params.onMoveInside (ancestorPx);
            }

            break;

        case WM_MOUSEWHEEL:
            // The popup holds capture, so the wheel arrives here wherever
            // the pointer is while it is open.
            if (m_open && m_params.onWheel)
            {
                m_params.onWheel (GET_WHEEL_DELTA_WPARAM (wp));
                claimed = true;
            }

            break;

        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            // A click reached us. With capture we must classify inside vs
            // outside (outside dismisses per policy). Without capture the
            // OS only delivers clicks that land ON the popup, so they are
            // inherently inside -- fire onClickInside directly.
            if (m_open)
            {
                haveCapture = (GetCapture() == m_hwnd);

                rc       = GetContentClientRect();
                inside   = (PtInRect (&rc, pt) != FALSE);
                ancestor = inside ? nullptr : FindAncestorAt (pt, ancestorPx);

                if (ancestor != nullptr)
                {
                    if (msg == WM_LBUTTONDOWN && ancestor->m_params.onClickInside)
                    {
                        ancestor->m_params.onClickInside (ancestorPx);
                    }

                    SwallowReleaseIfClosed (msg);
                    claimed = true;
                }
                else if (inside && msg == WM_LBUTTONDOWN && m_params.isDraggable)
                {
                    POINT  screen = pt;

                    ClientToScreen (m_hwnd, &screen);
                    BeginDrag (screen);
                    claimed = true;
                }
                else if (inside && msg == WM_LBUTTONDOWN && m_params.onClickInside)
                {
                    m_params.onClickInside (POINT { pt.x - rc.left, pt.y - rc.top });
                    SwallowReleaseIfClosed (msg);
                    claimed = true;
                }
                else if (!inside && haveCapture &&
                         (m_params.dismiss == DxuiPopupDismiss::OnClickOutside ||
                          m_params.dismiss == DxuiPopupDismiss::OnClickAnywhere))
                {
                    //  Both read BEFORE Close, which drops the content and
                    //  may return this host to the pool.
                    std::function<void (POINT)>  onOutside = m_params.onClickOutside;
                    POINT                        screen    = pt;

                    ClientToScreen (m_hwnd, &screen);

                    CloseChainForOutsidePress();
                    claimed = true;

                    if (onOutside)
                    {
                        onOutside (screen);
                    }

                    //  A right press outside is also a press on what is under
                    //  it, as with Windows' own menus: right-clicking another
                    //  item opens that item's menu rather than only closing
                    //  this one.
                    if (msg == WM_RBUTTONDOWN)
                    {
                        RepostPressBelow (screen, msg, wp);
                    }
                }
            }

            break;

        case WM_XBUTTONDOWN:
            //  The mouse's Back and Forward buttons close the popup and act on
            //  the window under the pointer, as in File Explorer, wherever the
            //  press lands.
            if (m_open && GetCapture() == m_hwnd)
            {
                POINT  screen = pt;

                ClientToScreen (m_hwnd, &screen);

                Close (0);
                RepostPressBelow (screen, msg, wp);
                claimed = true;
                result  = TRUE;
            }

            break;

        case WM_MOUSEACTIVATE:
            // Never steal activation from the owner when clicked (we are
            // also WS_EX_NOACTIVATE); the owner keeps focus / caption
            // activation while the popup is interacted with.
            result  = MA_NOACTIVATE;
            claimed = true;
            break;

        case WM_NCHITTEST:
            //  A pass-through popup is never hit: the pointer belongs to the
            //  window beneath, which sees it move on as if the popup were not
            //  there. WS_EX_TRANSPARENT alone does not take it out of hit
            //  testing.
            if (m_params.input == DxuiPopupInput::PassThrough)
            {
                result  = HTTRANSPARENT;
                claimed = true;
                break;
            }

            // The shadow margin is drawn, not hit: a press there belongs to
            // whatever is underneath, the same as a press anywhere else
            // outside the card. A pass-through popup is not hit anywhere.
            // `pt` is in SCREEN coordinates for this message.
            ScreenToClient (m_hwnd, &pt);
            rc     = GetContentClientRect();
            inside = m_shadowMarginPx <= 0 || PtInRect (&rc, pt) != FALSE;

            if (IsHitTransparent (m_params.input, inside))
            {
                result  = HTTRANSPARENT;
                claimed = true;
            }

            break;

        case s_kGrowReadyMessage:
            if (wp == m_growSerial)
            {
                KillTimer (m_hwnd, s_kGrowReadyTimer);
                SetSlideCloaked (false);
            }

            claimed = true;
            break;

        case WM_MOUSELEAVE:
            if (m_open && m_params.dismiss == DxuiPopupDismiss::OnPointerLeave)
            {
                Close (0);
                claimed = true;
            }

            break;

        case WM_TIMER:
            if (wp == s_kTickTimerId)
            {
                //  Copied first: a tick can close this popup, and a menu opened
                //  from the closed callback can reuse this window and replace
                //  the function while it runs.
                if (m_open && m_params.onTick)
                {
                    std::function<void()>  tick = m_params.onTick;

                    tick();
                }

                claimed = true;
            }
            else if (wp == kRevealTimerId)
            {
                isRevealing = m_open && !m_revealOut && AdvanceReveal ((int64_t) GetTickCount64());

                if (!isRevealing)
                {
                    (void) KillTimer (m_hwnd, kRevealTimerId);
                }

                claimed = true;
            }
            else if (wp == s_kGrowReadyTimer)
            {
                KillTimer (m_hwnd, s_kGrowReadyTimer);
                SetSlideCloaked (false);
                claimed = true;
            }

            break;

        default:
            break;
    }

    if (!claimed)
    {
        result = DefWindowProcW (m_hwnd, msg, wp, lp);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureWindowClass
//
//  Registers this host's window class on first use.
//
//  The class name is made unique PER HOST, from an atomic serial plus the
//  object address, rather than being a single shared class. Hosts are created
//  and destroyed alongside the panels that use them, and a shared class would
//  have to be reference-counted across those lifetimes -- with a use-after-
//  unregister waiting for whoever got the counting wrong. A private class is
//  registered and unregistered by exactly one owner.
//
//  A null background brush is deliberate: the popup paints every pixel through
//  its own swap chain, and letting the class erase the background first causes
//  a visible flash on show.
//
//  CS_DBLCLKS is set so double-clicks reach the popup as double-clicks rather
//  than as two unrelated presses.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::EnsureWindowClass()
{
    HRESULT      hr               = S_OK;
    WNDCLASSEXW  wc               = {};
    wchar_t      classNameBuf[64] = {};
    uint32_t     serial           = 0;
    ATOM         classAtom        = 0;



    BAIL_OUT_IF (m_classRegistered, S_OK);

    serial = s_classSerial.fetch_add (1);
    (void) swprintf_s (classNameBuf, L"DxuiPopupHost_%u_%p", serial, (void *) this);
    m_className = classNameBuf;

    wc.cbSize        = sizeof (wc);
    // No CS_DROPSHADOW. DWM does not decorate a window whose content comes
    // from a DirectComposition target -- a plain popup with these same styles
    // gets the class shadow and this one does not -- so RenderNow draws the
    // shadow into the popup's own surface instead, the way a WinUI flyout
    // composites its ThemeShadow rather than asking the window manager.
    wc.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc   = &DxuiPopupHost::s_WndProcThunk;
    wc.hInstance     = m_hInstance;
    wc.hCursor       = LoadCursor (nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = m_className.c_str();

    classAtom = RegisterClassExW (&wc);
    CWRA (classAtom);

    m_classRegistered = true;

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowDrawn
//
//  Shows a popup whose first frame is drawn and committed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::ShowDrawn()
{
    m_isShowPending = false;

    if (m_params.growMs > 0 && !IsRectEmpty (&m_params.growFromScreenPx) && !IsRectEmpty (&m_params.growPartPx))
    {
        StartGrow();
    }

    // Arm the open animation and put the window into its FIRST frame before
    // it is ever shown. Starting the reveal after ShowWindow let the popup
    // appear full size for one frame and then jump back to the start of the
    // animation, which is exactly the blink the animation exists to avoid.
    if (m_params.revealMs > 0)
    {
        BeginReveal (m_params.revealMs, m_params.revealFade);
        ApplyReveal (0.0f);
    }

    // Raised to the top first: a popup taken again from the pool is where
    // it was last in the z-order, under any window its owner opened since,
    // such as a dialog the owner owns. Then shown without activating
    // (WS_EX_NOACTIVATE) so the owner keeps keyboard focus / caption
    // activation state. Raising an owned window moves its owner up with it,
    // so a popup of a window in the background, such as a hover tooltip,
    // isn't raised: that would put the owner in front of the active window.
    if (IsOwnerInFront())
    {
        SetWindowPos (m_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    ShowWindow (m_hwnd, SW_SHOWNOACTIVATE);

    // Click-outside dismiss: capture so off-popup clicks route to
    // our WndProc as WM_CAPTURECHANGED / WM_LBUTTONDOWN-with-NCHITTEST.
    // Skipped when grabsCapture is false (owner-driven dismiss): the
    // popup then only receives events while the cursor is over it.
    if (m_params.grabsCapture &&
        (m_params.dismiss == DxuiPopupDismiss::OnClickOutside ||
         m_params.dismiss == DxuiPopupDismiss::OnClickAnywhere))
    {
        SetCapture (m_hwnd);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateHwndAndComposition
//
//  Creates the WS_POPUP HWND (adds WS_EX_TRANSPARENT for pass-through
//  input popups) and a composition swap chain
//  bound to a DirectComposition visual rooted on the HWND. WS_POPUP
//  HWNDs need DComp for proper z-order, transparency, and shadow
//  (CreateSwapChainForHwnd would paint at the wrong z-layer and
//  block the DWM shadow).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::CreateHwndAndComposition (const RECT & placedRectScreenPx)
{
    HRESULT  hr       = S_OK;
    DWORD    style    = WS_POPUP;
    DWORD    exStyle  = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    int      widthPx  = placedRectScreenPx.right  - placedRectScreenPx.left;
    int      heightPx = placedRectScreenPx.bottom - placedRectScreenPx.top;



    // A window with WS_EX_TRANSPARENT and without WS_EX_LAYERED is hit
    // tested, so the pointer passes through because WndProc returns
    // HTTRANSPARENT from WM_NCHITTEST (IsHitTransparent). WS_EX_LAYERED used
    // to be set with it and cost the drop shadow, because a layered window
    // does not get CS_DROPSHADOW. Tooltips were the only popups that took
    // it, and the only ones without a shadow.
    if (m_params.input == DxuiPopupInput::PassThrough)
    {
        exStyle |= WS_EX_TRANSPARENT;
    }

    if (m_hwnd == nullptr)
    {
        m_hwnd = CreateWindowExW (exStyle,
                                  m_className.c_str(),
                                  L"",
                                  style,
                                  placedRectScreenPx.left,
                                  placedRectScreenPx.top,
                                  widthPx,
                                  heightPx,
                                  m_params.ownerHwnd,
                                  nullptr,
                                  m_hInstance,
                                  this);
        CWRA (m_hwnd);
    }
    else
    {
        // Reuse: re-position and (if needed) flip ex-style bits.
        SetWindowLongPtrW (m_hwnd, GWL_EXSTYLE, (LONG_PTR) exStyle);
        SetWindowPos (m_hwnd,
                      HWND_TOPMOST,
                      placedRectScreenPx.left,
                      placedRectScreenPx.top,
                      widthPx,
                      heightPx,
                      SWP_NOACTIVATE | SWP_NOZORDER);
    }

    if (m_swapChain == nullptr)
    {
        hr = CreateSwapChain (widthPx, heightPx);
        CHRA (hr);
    }
    else
    {
        SetCompositionSize (widthPx, heightPx);
    }

    // Bind (first create) or resize (pool reuse at a new size) the
    // back-buffer RTV + D2D text target to the current popup size.
    if (m_rtv == nullptr)
    {
        hr = CreateBackBufferRtv();
        CHRA (hr);
    }
    else
    {
        hr = ResizeSwapChain (widthPx, heightPx);
        CHRA (hr);
    }

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateSwapChain
//
//  The popup's swap chain and its composition visual.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::CreateSwapChain (int widthPx, int heightPx)
{
    HRESULT                hr          = S_OK;
    ComPtr<IDXGIDevice>    dxgiDevice;
    ComPtr<IDXGIAdapter>   dxgiAdapter;
    ComPtr<IDXGIFactory2>  dxgiFactory;
    DXGI_SWAP_CHAIN_DESC1  scd         = {};



    hr = m_device->QueryInterface (IID_PPV_ARGS (dxgiDevice.GetAddressOf()));
    CHRA (hr);

    hr = dxgiDevice->GetAdapter (dxgiAdapter.GetAddressOf());
    CHRA (hr);

    hr = dxgiAdapter->GetParent (IID_PPV_ARGS (dxgiFactory.GetAddressOf()));
    CHRA (hr);

    scd.Width            = (UINT) (widthPx  > 0 ? widthPx  : 1);
    scd.Height           = (UINT) (heightPx > 0 ? heightPx : 1);
    scd.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount      = 2;
    scd.Scaling          = DXGI_SCALING_STRETCH;
    scd.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scd.AlphaMode        = DXGI_ALPHA_MODE_PREMULTIPLIED;

    hr = dxgiFactory->CreateSwapChainForComposition (m_device,
                                                     &scd,
                                                     nullptr,
                                                     m_swapChain.GetAddressOf());
    CHRA (hr);

    hr = CreateComposition (widthPx, heightPx);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::OnDeviceLost
//
//  The window that owns the device is replacing it. A popup that is open stays
//  open, with nothing drawn in it until OnDeviceRestored.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::OnDeviceLost()
{
    DXUI_ASSERT_UI_THREAD();

    if (m_renderReady)
    {
        ReleaseBackBufferRtv();
        m_comp.reset();
        m_swapChain.Reset();
        m_backBufferSizePx = {};

        m_painter.Shutdown();
        m_textRenderer.Shutdown();

        m_renderReady = false;
        m_device      = nullptr;
        m_context     = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::OnDeviceRestored
//
//  A closed popup gets its swap chain the next time it opens. An open one is
//  drawn again, or closed if that fails.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::OnDeviceRestored (ID3D11Device * device, ID3D11DeviceContext * context)
{
    HRESULT  hr     = S_OK;
    SIZE     sizePx = { m_windowRectScreenPx.right  - m_windowRectScreenPx.left,
                        m_windowRectScreenPx.bottom - m_windowRectScreenPx.top };



    DXUI_ASSERT_UI_THREAD();

    BAIL_OUT_IF (!m_initialized || m_testMode, S_OK);

    m_device  = device;
    m_context = context;

    hr = m_painter.Initialize (device, context);
    CHRA (hr);

    hr = m_textRenderer.Initialize (device);
    CHRA (hr);

    m_renderReady = true;

    if (m_open && m_hwnd != nullptr)
    {
        hr = CreateSwapChain (sizePx.cx, sizePx.cy);
        CHRA (hr);

        hr = CreateBackBufferRtv();
        CHRA (hr);

        ApplyAcrylic();
        RenderNow();
    }

Error:
    if (FAILED (hr))
    {
        Close (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DestroyHwndAndComposition
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::DestroyHwndAndComposition()
{
    ReleaseBackBufferRtv();
    m_comp.reset();
    m_swapChain.Reset();
    m_backBufferSizePx = {};

    if (m_hwnd != nullptr)
    {
        DestroyWindow (m_hwnd);
        m_hwnd = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateBackBufferRtv
//
//  Binds the popup swap chain's back buffer as both the D3D render
//  target (for DxuiPainter) and the D2D text target (for
//  DxuiTextRenderer). D2D is bound at the default DPI so D2D logical
//  units equal physical pixels — the popup renders and hit-tests in
//  physical pixels throughout (the consumer scales DIPs -> px itself).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::CreateBackBufferRtv()
{
    HRESULT                   hr          = S_OK;
    DXGI_SWAP_CHAIN_DESC1     scd         = {};
    D3D11_VIEWPORT            vp          = {};
    ComPtr<ID3D11Texture2D>   backBuffer;
    ComPtr<IDXGISurface>      backSurface;



    CBRA (m_swapChain);
    CBRA (m_device);
    CBRA (m_context);
    CBRA (m_rtv == nullptr);

    hr = m_swapChain->GetBuffer (0, IID_PPV_ARGS (backBuffer.GetAddressOf()));
    CHRA (hr);

    hr = m_device->CreateRenderTargetView (backBuffer.Get(), nullptr, m_rtv.GetAddressOf());
    CHRA (hr);

    hr = m_swapChain->GetDesc1 (&scd);
    CHRA (hr);

    m_backBufferSizePx.cx = (LONG) scd.Width;
    m_backBufferSizePx.cy = (LONG) scd.Height;

    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width    = (float) scd.Width;
    vp.Height   = (float) scd.Height;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports (1, &vp);

    hr = backBuffer.As (&backSurface);
    CHRA (hr);

    hr = m_textRenderer.BindBackBuffer (backSurface.Get(), s_kDefaultDpi, s_kDefaultDpi);
    CHRA (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseBackBufferRtv
//
//  Drops the back-buffer RTV + D2D target. Must run before
//  ResizeBuffers so the back-buffer reference count reaches zero.
//  Idempotent.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::ReleaseBackBufferRtv()
{
    if (m_renderReady)
    {
        m_textRenderer.UnbindBackBuffer();
    }

    if (m_context && m_rtv)
    {
        ID3D11RenderTargetView *  nullRtv[1] = { nullptr };

        m_context->OMSetRenderTargets (1, nullRtv, nullptr);
    }

    m_rtv.Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResizeSwapChain
//
//  Resizes the popup swap chain to a new pixel size on pool reuse.
//  Releases the RTV + D2D target first (strict order so ResizeBuffers
//  has no outstanding back-buffer references), then re-binds.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::ResizeSwapChain (int widthPx, int heightPx)
{
    HRESULT  hr  = S_OK;



    CBRA (m_swapChain);

    if (widthPx  < 1) { widthPx  = 1; }
    if (heightPx < 1) { heightPx = 1; }

    BAIL_OUT_IF (m_backBufferSizePx.cx == (LONG) widthPx &&
                 m_backBufferSizePx.cy == (LONG) heightPx &&
                 m_rtv != nullptr, S_OK);

    ReleaseBackBufferRtv();

    hr = m_swapChain->ResizeBuffers (0, (UINT) widthPx, (UINT) heightPx, DXGI_FORMAT_UNKNOWN, 0);
    CHRA (hr);

    hr = CreateBackBufferRtv();
    CHRA (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsReleaseToSwallow
//
//  A left press that closed the popup, with the button down.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::IsReleaseToSwallow (UINT msg, bool isOpen, bool isButtonDown)
{
    return msg == WM_LBUTTONDOWN && !isOpen && isButtonDown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SwallowReleaseIfClosed
//
//  A left press that picked a row closes the menu while the button is down.
//  The release would then go to whatever window is under the pointer, which
//  takes it as the end of a click there; the popup takes the mouse until the
//  release arrives and drops it instead. A row whose command opens a dialog
//  returns after the dialog has had the release, so with the button up the
//  popup doesn't take the mouse: it would wait for a release that never
//  comes, and every click until the next left click would go to it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SwallowReleaseIfClosed (UINT msg)
{
    if (IsReleaseToSwallow (msg, m_open, GetKeyState (VK_LBUTTON) < 0) && m_hwnd != nullptr)
    {
        SetCapture (m_hwnd);
        m_swallowRelease = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RepostPressBelow
//
//  Posts a press that closed the popup to the window now under it, in that
//  window's client coordinates, when the window is on this thread. The release
//  follows by itself, since the popup no longer has the capture.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::RepostPressBelow (POINT screen, UINT msg, WPARAM keys)
{
    HWND   below  = WindowFromPoint (screen);
    POINT  client = screen;
    BOOL   posted = FALSE;



    if (below == nullptr || below == m_hwnd || GetWindowThreadProcessId (below, nullptr) != GetCurrentThreadId())
    {
        return;
    }

    ScreenToClient (below, &client);

    posted = PostMessageW (below, msg, keys, MAKELPARAM (client.x, client.y));
    IGNORE_RETURN_VALUE (posted, TRUE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintShadowAndCard
//
//  The shadow, then the rounded card over it, drawn into the popup's own
//  surface. The shadow itself is DxuiShadow's; the flyouts that draw inside
//  the window share it, so every floating surface falls off the same way.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::PaintShadowAndCard()
{
    float  scale  = (float) m_dpi / (float) s_kDefaultDpi;
    float  margin = (float) m_shadowMarginPx;
    float  cardW  = (float) m_backBufferSizePx.cx - margin * 2.0f;
    float  cardH  = (float) m_backBufferSizePx.cy - margin * 2.0f;
    float  radius = (m_params.cornerRadiusPx >= 0.0f) ? m_params.cornerRadiusPx : DxuiTheme::kOverlayCornerRadiusDip * scale;



    DxuiShadow::Paint (m_painter, margin, margin, cardW, cardH, radius, scale, 0, m_params.shadowStyle);
    m_painter.FillRoundedRect (margin, margin, cardW, cardH, radius, m_params.backgroundArgb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCardSizePx
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiPopupHost::GetCardSizePx (UINT dpi) const
{
    SIZE  sizePx = m_params.sizePx;



    if (sizePx.cx <= 0 || sizePx.cy <= 0)
    {
        sizePx.cx = MulDiv (m_params.sizeDip.cx, (int) dpi, (int) s_kDefaultDpi);
        sizePx.cy = MulDiv (m_params.sizeDip.cy, (int) dpi, (int) s_kDefaultDpi);
    }

    return sizePx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintAcrylicShadow
//
//  The shadow alone, then the card's rounded area cleared out of it, so
//  the backdrop under an acrylic card is seen undimmed. The card itself is
//  the content's to tint.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::PaintAcrylicShadow()
{
    HRESULT  hr           = S_OK;
    float    scale        = (float) m_dpi / (float) s_kDefaultDpi;
    float    margin       = (float) m_shadowMarginPx;
    float    cardW        = (float) m_backBufferSizePx.cx - margin * 2.0f;
    float    cardH        = (float) m_backBufferSizePx.cy - margin * 2.0f;
    float    radius       = (m_params.cornerRadiusPx >= 0.0f) ? m_params.cornerRadiusPx : DxuiTheme::kOverlayCornerRadiusDip * scale;
    bool     painterBegun = false;
    bool     textBegun    = false;



    hr = m_painter.Begin ((int) m_backBufferSizePx.cx, (int) m_backBufferSizePx.cy);
    CHRA (hr);
    painterBegun = true;
    m_painter.SetGlobalAlpha (m_revealAlpha);

    DxuiShadow::Paint (m_painter, margin, margin, cardW, cardH, radius, scale, 0, m_params.shadowStyle);

    hr = m_painter.End (m_rtv.Get());
    painterBegun = false;
    CHRA (hr);

    hr = m_textRenderer.BeginDraw();
    CHRA (hr);
    textBegun = true;

    hr = m_textRenderer.EraseRoundedRect (margin, margin, cardW, cardH, radius);
    CHRA (hr);

    hr = m_textRenderer.EndDraw();
    textBegun = false;
    CHRA (hr);

Error:
    if (textBegun)
    {
        (void) m_textRenderer.EndDraw();
    }

    if (painterBegun)
    {
        (void) m_painter.End (m_rtv.Get());
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderNow
//
//  Clears the back buffer to the opaque background, invokes the
//  content render hook (popup-local pixels), and presents. The
//  premultiplied-alpha composition surface MUST be cleared fully
//  opaque or owner content shows through. Painter (D3D fills) flushes
//  before the text renderer (D2D glyphs) so foreground composites on
//  top. No-op outside production / closed / not ready.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::RenderNow()
{
    HRESULT   hr           = S_OK;
    uint32_t  argb         = 0u;
    float     clear[4]     = {};
    bool      painterBegun = false;
    bool      textBegun    = false;



    DXUI_ASSERT_UI_THREAD();

    // Nothing to draw into, or nothing that wants drawing. Both flags below
    // are still false here, so the Error: cleanup is a no-op.
    BAIL_OUT_IF (m_testMode || !m_open || !m_renderReady || !m_swapChain || m_rtv == nullptr, S_OK);

    argb     = (m_shadowMarginPx > 0) ? 0u : m_params.backgroundArgb;
    clear[0] = (float) ((argb >> 16) & 0xFFu) / 255.0f;
    clear[1] = (float) ((argb >>  8) & 0xFFu) / 255.0f;
    clear[2] = (float) ((argb      ) & 0xFFu) / 255.0f;
    clear[3] = (float) ((argb >> 24) & 0xFFu) / 255.0f;

    m_context->OMSetRenderTargets    (1, m_rtv.GetAddressOf(), nullptr);
    m_context->ClearRenderTargetView (m_rtv.Get(), clear);

    //  Over acrylic the card is translucent, and a shadow under it would
    //  darken the backdrop seen through it. The shadow goes down on its own,
    //  and the card's area is cleared out of it before anything else draws.
    if (m_params.acrylic && m_shadowMarginPx > 0 && m_params.renderContent)
    {
        hr = PaintAcrylicShadow();
        CHRA (hr);
    }

    if (m_params.renderContent)
    {
        hr = m_painter.Begin ((int) m_backBufferSizePx.cx, (int) m_backBufferSizePx.cy);
        CHRA (hr);
        painterBegun = true;
        m_painter.SetGlobalAlpha (m_revealAlpha);

        // Text goes into a Direct2D command list that is replayed after the
        // painter's fills, as in DxuiHwndSource::PaintContent. The painter
        // buffers the card and row fills while text is drawn, and past a few
        // hundred draws Direct2D flushes early. Text drawn straight at the
        // back buffer before that flush ended up under the fills submitted
        // afterward, which blanked the top rows of a long menu.
        hr = m_textRenderer.BeginDrawDeferred();
        CHRA (hr);
        textBegun = true;
        m_textRenderer.SetGlobalAlpha (m_revealAlpha);

        // Shadow and card first, at the window origin, then the content hook
        // shifted onto the card. Both go through the same global alpha, so a
        // fade takes the card and its shadow with it rather than leaving an
        // opaque rectangle behind the fading text.
        if (m_shadowMarginPx > 0)
        {
            if (!m_params.acrylic)
            {
                PaintShadowAndCard();
            }

            m_painter.SetOrigin      ((float) m_shadowMarginPx, (float) m_shadowMarginPx);
            m_textRenderer.SetOrigin ((float) m_shadowMarginPx, (float) m_shadowMarginPx);

            if (WindowTrace::IsOn() && !m_tracedPaint)
            {
                m_tracedPaint = true;
                WindowTrace::Log ("popup.paint", "popup",
                                  "back buffer " + std::to_string (m_backBufferSizePx.cx) + "x" +
                                  std::to_string (m_backBufferSizePx.cy) +
                                  " content origin " + std::to_string (m_shadowMarginPx) +
                                  " reveal alpha " + std::to_string (m_revealAlpha));
            }
        }

        m_params.renderContent (m_painter, m_textRenderer);

        m_painter.SetOrigin      (0.0f, 0.0f);
        m_textRenderer.SetOrigin (0.0f, 0.0f);

        hr = m_painter.End (m_rtv.Get());
        painterBegun = false;
        CHRA (hr);

        hr = m_textRenderer.EndDrawDeferred();
        textBegun = false;
        CHRA (hr);
    }

    hr = m_swapChain->Present (0, 0);
    CHRA (hr);

Error:

    if (textBegun)
    {
        (void) m_textRenderer.EndDrawDeferred();
    }

    if (painterBegun)
    {
        (void) m_painter.End (m_rtv.Get());
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BeginReveal
//
//  Starts the open animation. A slide leaves the content alone and shrinks
//  the WINDOW to nothing, so the first advance uncovers the first sliver; a
//  fade leaves the window alone and takes the content to transparent.
//
//  Whether the reveal grows down or up is decided here, once, by comparing
//  the placed rect against the anchor it was placed from: a popup that had to
//  flip above its anchor pins its BOTTOM edge, because one unfolding downward
//  from a flipped position would crawl away from the title that opened it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::BeginReveal (int durationMs, bool fade)
{
    UINT_PTR  timerId = 0;



    DXUI_ASSERT_UI_THREAD();

    if (m_testMode || m_hwnd == nullptr || durationMs <= 0)
    {
        return;
    }

    m_revealing        = true;
    m_revealFade       = fade;
    m_revealDurationMs = durationMs;
    m_revealStartMs    = GetRevealNowMs();
    m_revealUpward     = m_placedRectScreenPx.top < m_params.anchorRectScreen.top;
    m_revealOut        = false;
    m_revealAlpha      = fade ? 0.0f : 1.0f;

    //  A fade left at its first frame is an empty card over the blurred
    //  backdrop, so the reveal doesn't wait on the owner to drive it.
    timerId = SetTimer (m_hwnd, kRevealTimerId, kRevealTickMs, nullptr);
    IGNORE_RETURN_VALUE (timerId, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BeginFadeOut
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::BeginFadeOut (int durationMs)
{
    DXUI_ASSERT_UI_THREAD();

    if (m_testMode || m_hwnd == nullptr || durationMs <= 0)
    {
        return;
    }

    m_revealing        = true;
    m_revealFade       = true;
    m_revealOut        = true;
    m_revealDurationMs = durationMs;
    m_revealStartMs    = GetRevealNowMs();
    m_revealAlpha      = 1.0f;

    //  A fade out can start before the compositor's fade in finishes.
    SetSlideCloaked (false);
    SetSlideOpacity (1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyReveal
//
//  One frame of the reveal at progress `t`, 0 to 1.
//
//  The slide is the WinUI one: the LAST row is on screen from the first
//  frame and the list slides DOWN out of the anchor, uncovering earlier rows
//  above it until the whole menu stands. Growing the window downward over
//  top-anchored content does the opposite -- first row first -- which is what
//  this replaces.
//
//  Two things move together to get it. The window grows downward from the
//  anchor, and the composition visual is offset UP by exactly the part not
//  yet uncovered, so the bottom of the fully-rendered menu is what shows
//  through the short window. A popup that flipped ABOVE its anchor mirrors
//  it: bottom edge pinned, no offset, so the list slides up instead.
//
//  Eased rather than linear. 150 ms of linear travel over ~9 frames reads as
//  stepping; easing out puts most of the motion in the first frames, where
//  the eye reads it as one movement.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::ApplyReveal (float t)
{
    float       eased  = 0.0f;
    int         fullW  = 0;
    int         fullH  = 0;
    int         shownH = 0;
    int         top    = 0;
    float       offset = 0.0f;
    D2D_RECT_F  clip   = {};



    DXUI_ASSERT_UI_THREAD();

    if (m_hwnd == nullptr)
    {
        return;
    }

    t     = (t < 0.0f) ? 0.0f : (t > 1.0f) ? 1.0f : t;
    eased = 1.0f - ((1.0f - t) * (1.0f - t));

    //  A FADE IN IS THE COMPOSITOR'S. The acrylic backdrop is a sprite in the
    //  composition tree, not something the swap chain draws, so fading only
    //  the swap chain's content left the backdrop fully opaque from the first
    //  frame: until the frame loop's next tick, an empty blurred box appeared
    //  where the menu was about to open. The content is drawn once at full
    //  alpha, and the compositor fades the whole tree, backdrop included, at
    //  the display's rate.
    //
    //  THE WINDOW STAYS CLOAKED UNTIL THE COMPOSITOR COMMITS THE FADE'S START.
    //  Until then DWM draws the tree as the previous popup left it, at full
    //  opacity, and uncloaking on the next tick put the finished menu on
    //  screen for a frame before the fade began.
    if (m_revealFade && !m_revealOut && m_comp)
    {
        if (t <= 0.0f)
        {
            m_revealAlpha = 1.0f;
            RenderNow();
            StartCompositorFade();
            SetSlideCloaked (true);
        }
        else if (t >= 1.0f || (m_fadeLanded && *m_fadeLanded))
        {
            SetSlideCloaked (false);
        }

        if (t >= 1.0f)
        {
            SetSlideOpacity (1.0f);
        }

        return;
    }

    if (m_revealFade)
    {
        m_revealAlpha = m_revealOut ? (1.0f - eased) : eased;
        RenderNow();
        return;
    }

    // THE CARD IS WHAT GROWS, not the window. The window is the card plus the
    // margin that holds the drawn shadow, so animating the window put the
    // growing edge a margin away from the thing the menu hangs off: opening
    // down it started above the menu bar rather than flush under it, and
    // opening up it started below the anchor.
    fullW  = m_windowRectScreenPx.right    - m_windowRectScreenPx.left;
    fullH  = m_placedRectScreenPx.bottom   - m_placedRectScreenPx.top;
    shownH = (int) ((float) fullH * eased);

    if (shownH < 1)
    {
        shownH = 1;
    }

    // THE LAST FRAME RESTS AT THE REAL GEOMETRY. Every frame before it holds
    // the window short and slides the content through it, which only works
    // because the two cancel out on screen. Leaving that pair standing at the
    // end left the window a margin lower and a margin shorter than
    // m_windowRectScreenPx says, and the pointer arrives in the window that
    // is actually there while it is corrected by the margin the bookkeeping
    // describes -- so every hit landed one margin high, which on a menu is the
    // row above the one under the cursor.
    if (t >= 1.0f && !m_revealOut)
    {
        SetSlideCloaked (false);

        SetWindowPos (m_hwnd, nullptr,
                      m_windowRectScreenPx.left,
                      m_windowRectScreenPx.top,
                      m_windowRectScreenPx.right  - m_windowRectScreenPx.left,
                      m_windowRectScreenPx.bottom - m_windowRectScreenPx.top,
                      SWP_NOZORDER | SWP_NOACTIVATE);

        SetSlide (0.0f, nullptr);

        return;
    }

    // DOWNWARD, THE COMPOSITOR RUNS THE SLIDE, as WinUI's menus do: the window
    // stands at its full size from the first frame, and the content's offset
    // and the clip that hides it above the card are animations the compositor
    // plays at the display's own rate. Stepping the window from a timer, as
    // the upward case still does, moves in visible jumps.
    //
    //  THE FIRST FRAME IS CLOAKED. The compositor applies the slide's starting
    //  offset and clip on its own commit, after the window is shown, so for a
    //  frame DWM drew the visual as it last stood: the menu fully open. The
    //  window stays cloaked until the next tick, by when they have landed.
    if (!m_revealUpward && m_comp)
    {
        //  The window is uncloaked once the commit that starts the slide has
        //  completed. A timer tick can come first, and uncloaking on it drew
        //  the menu fully open for a frame. A commit that never reports is
        //  given up on a quarter of the way in.
        if (t <= 0.0f)
        {
            StartCompositorSlide (fullW, fullH);
            SetSlideCloaked (true);
        }
        else if (m_slideLanded == nullptr || m_slideLanded->load() || t >= kSlideUncloakLimit)
        {
            SetSlideCloaked (false);
        }

        return;
    }

    // A SLIDE, NOT A REVEAL. The content keeps its far edge against the
    // growing edge of the window and travels, so the last row appears first
    // and slides down ahead of the rows above it. Pinning the content to the
    // window instead draws the menu on one row at a time from the top, which
    // is a different animation and not the one Windows menus use.
    //
    // THE WINDOW IS THE CLIP, so its growing edge has to be the card's edge,
    // not the shadow margin outside it. Leaving the margin on that edge let
    // the sliding content paint a margin's worth ABOVE the menu title -- the
    // animation appeared to start partway up the title rather than under it.
    // The margin stays on the trailing edge, where the shadow is, and the
    // content is lifted by it as well as by the height not yet shown.
    if (m_revealUpward)
    {
        top    = m_placedRectScreenPx.bottom - shownH - m_shadowMarginPx;
        offset = 0.0f;
    }
    else
    {
        top    = m_placedRectScreenPx.top;
        offset = -(float) (m_shadowMarginPx + fullH - shownH);
    }

    SetWindowPos (m_hwnd, nullptr,
                  m_windowRectScreenPx.left, top, fullW, shownH + m_shadowMarginPx,
                  SWP_NOZORDER | SWP_NOACTIVATE);

    if (m_comp)
    {
        //  While the slide runs, nothing is drawn above the card's top edge;
        //  the finished frame clears the clip.
        //
        //  The window's top IS the card's top while sliding down, so the clip
        //  starts at the window's top: content y -offset. Adding the shadow
        //  margin on top of that, as a window that kept its margin above the
        //  card would need, hid a margin's worth of the strip -- about one row
        //  -- for the whole slide, and the first row blinked in only when the
        //  finished frame took the clip off.
        if (!m_revealUpward && t < 1.0f)
        {
            clip.left   = 0.0f;
            clip.top    = -offset;
            clip.right  = (float) fullW;
            //  The card ends a margin below fullH in the buffer -- it starts
            //  at the margin -- so a clip that stops at fullH cuts a margin
            //  off its bottom. That is most of a row: the last item stayed
            //  hidden until the slide finished and the clip came off, so the
            //  menu appeared to grow from its second-to-last row.
            clip.bottom = (float) (m_shadowMarginPx + fullH);

            SetSlide (offset, &clip);
        }
        else
        {
            SetSlide (offset, nullptr);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartCompositorSlide
//
//  WinUI's menu opening, measured off Explorer's View menu captured frame by
//  frame and fitted to within a pixel: the card slides down from half its
//  height above its rest, on the decelerate spline (0, 0, 0, 1), with no
//  fade. The clip's top travels with the card so nothing shows above the
//  anchor. The compositor plays the spline itself, as WinUI's does, and
//  moves the acrylic backdrop with the card.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::StartCompositorSlide (int fullW, int fullH)
{
    HRESULT  hr       = S_OK;
    float    distance = (float) fullH * kSlideFraction;
    float    margin   = (float) m_shadowMarginPx;



    (void) fullW;

    m_slideLanded = nullptr;

    SetWindowPos (m_hwnd, nullptr,
                  m_windowRectScreenPx.left,
                  m_windowRectScreenPx.top,
                  m_windowRectScreenPx.right  - m_windowRectScreenPx.left,
                  m_windowRectScreenPx.bottom - m_windowRectScreenPx.top,
                  SWP_NOZORDER | SWP_NOACTIVATE);

    try
    {
        winrt::Windows::UI::Composition::Compositor                    compositor = m_comp->compositor;
        winrt::Windows::UI::Composition::CubicBezierEasingFunction     decelerate = compositor.CreateCubicBezierEasingFunction ({ 0.0f, 0.0f }, { 0.0f, 1.0f });
        winrt::Windows::UI::Composition::ScalarKeyFrameAnimation       offset     = compositor.CreateScalarKeyFrameAnimation();
        winrt::Windows::UI::Composition::ScalarKeyFrameAnimation       clipTop    = compositor.CreateScalarKeyFrameAnimation();
        winrt::Windows::UI::Composition::InsetClip                     clip       = compositor.CreateInsetClip();
        winrt::Windows::Foundation::TimeSpan                           duration   = std::chrono::milliseconds (m_revealDurationMs);

        //  The offset runs from -distance to 0; the clip's top, the card's top
        //  in the content's own space, from margin + distance to margin.
        offset.InsertKeyFrame  (0.0f, -distance);
        offset.InsertKeyFrame  (1.0f, 0.0f, decelerate);
        offset.Duration        (duration);
        clipTop.InsertKeyFrame (0.0f, margin + distance);
        clipTop.InsertKeyFrame (1.0f, margin, decelerate);
        clipTop.Duration       (duration);

        m_comp->slide.Clip (clip);
        m_comp->slide.Offset ({ 0.0f, -distance, 0.0f });
        clip.TopInset (margin + distance);
        clip.StartAnimation (L"TopInset", clipTop);
        m_comp->slide.StartAnimation (L"Offset.Y", offset);

        {
            std::shared_ptr<std::atomic<bool>>                        landed = std::make_shared<std::atomic<bool>> (false);
            winrt::Windows::UI::Composition::CompositionCommitBatch   batch  = compositor.GetCommitBatch (winrt::Windows::UI::Composition::CompositionBatchTypes::Animation);

            m_slideLanded = landed;
            batch.Completed ([landed] (auto &&, auto &&) { landed->store (true); });
        }
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartCompositorFade
//
//  Fades the whole composition tree, the acrylic backdrop with the content,
//  from transparent to opaque on the ease-out curve the stepped fade used.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::StartCompositorFade()
{
    HRESULT  hr = S_OK;



    try
    {
        winrt::Windows::UI::Composition::Compositor                    compositor = m_comp->compositor;
        winrt::Windows::UI::Composition::CubicBezierEasingFunction     easeOut    = compositor.CreateCubicBezierEasingFunction ({ 0.25f, 0.46f }, { 0.45f, 0.94f });
        winrt::Windows::UI::Composition::ScalarKeyFrameAnimation       opacity    = compositor.CreateScalarKeyFrameAnimation();
        winrt::Windows::Foundation::TimeSpan                           duration   = std::chrono::milliseconds (m_revealDurationMs);

        opacity.InsertKeyFrame (0.0f, 0.0f);
        opacity.InsertKeyFrame (1.0f, 1.0f, easeOut);
        opacity.Duration       (duration);

        m_comp->slide.Opacity (0.0f);
        m_comp->slide.StartAnimation (L"Opacity", opacity);

        //  A fresh flag per fade, so a late commit from an earlier fade sets
        //  the earlier flag.
        m_fadeLanded = std::make_shared<bool> (false);

        compositor.RequestCommitAsync().Completed ([landed = m_fadeLanded] (auto &&, auto &&) { *landed = true; });
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeGrowPath
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupHost::GrowPath DxuiPopupHost::ComputeGrowPath (const RECT & contentScreenPx, const RECT & partPx, const RECT & fromScreenPx)
{
    GrowPath  path;
    float     left  = 0.0f;
    float     top   = 0.0f;
    RECT      start = {};



    path.scaleX = (float) (fromScreenPx.right  - fromScreenPx.left) / (float) (std::max) (1L, partPx.right  - partPx.left);
    path.scaleY = (float) (fromScreenPx.bottom - fromScreenPx.top)  / (float) (std::max) (1L, partPx.bottom - partPx.top);

    left = (float) fromScreenPx.left - (float) partPx.left * path.scaleX;
    top  = (float) fromScreenPx.top  - (float) partPx.top  * path.scaleY;

    start.left   = (LONG) std::floor (left);
    start.top    = (LONG) std::floor (top);
    start.right  = (LONG) std::ceil  (left + (float) (contentScreenPx.right  - contentScreenPx.left) * path.scaleX);
    start.bottom = (LONG) std::ceil  (top  + (float) (contentScreenPx.bottom - contentScreenPx.top)  * path.scaleY);

    UnionRect (&path.window, &contentScreenPx, &start);

    path.rest   = { contentScreenPx.left - path.window.left, contentScreenPx.top - path.window.top };
    path.startX = left - (float) path.window.left;
    path.startY = top  - (float) path.window.top;

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartGrow
//
//  Opens the popup at the rect it grows out of, and has the compositor move and
//  scale it to its place. The window is as large as both for as long as it is
//  open: the window and the compositor's visuals change in different frames, so
//  fitting the window to the content afterward would make it jump.
//
//  The window is cloaked until the compositor has the first frame, as for a
//  fade. Until then DWM draws the content where it last was.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::StartGrow()
{
    HRESULT   hr   = S_OK;
    RECT      part = m_params.growPartPx;
    GrowPath  path;



    if (!m_comp)
    {
        return;
    }

    OffsetRect (&part, m_shadowMarginPx, m_shadowMarginPx);

    path                 = ComputeGrowPath (m_windowRectScreenPx, part, m_params.growFromScreenPx);
    m_isGrown            = true;
    m_windowRectScreenPx = path.window;
    m_contentOffsetPx    = path.rest;
    m_growSerial++;

    SetWindowPos (m_hwnd, nullptr, path.window.left, path.window.top, path.window.right - path.window.left, path.window.bottom - path.window.top,
                  SWP_NOZORDER | SWP_NOACTIVATE);

    SetSlideCloaked (true);
    SetTimer (m_hwnd, s_kGrowReadyTimer, s_kGrowReadyTimeoutMs, nullptr);

    try
    {
        winrt::Windows::UI::Composition::Compositor                 compositor = m_comp->compositor;
        winrt::Windows::UI::Composition::CubicBezierEasingFunction  decelerate = compositor.CreateCubicBezierEasingFunction ({ 0.1f, 0.9f }, { 0.2f, 1.0f });
        winrt::Windows::UI::Composition::Vector3KeyFrameAnimation   offset     = compositor.CreateVector3KeyFrameAnimation();
        winrt::Windows::UI::Composition::Vector3KeyFrameAnimation   scale      = compositor.CreateVector3KeyFrameAnimation();
        winrt::Windows::Foundation::TimeSpan                        duration   = std::chrono::milliseconds (m_params.growMs);

        offset.InsertKeyFrame (0.0f, { path.startX, path.startY, 0.0f });
        offset.InsertKeyFrame (1.0f, { (float) path.rest.x, (float) path.rest.y, 0.0f }, decelerate);
        offset.Duration       (duration);
        scale.InsertKeyFrame  (0.0f, { path.scaleX, path.scaleY, 1.0f });
        scale.InsertKeyFrame  (1.0f, { 1.0f, 1.0f, 1.0f }, decelerate);
        scale.Duration        (duration);

        m_comp->slide.Clip   (nullptr);
        m_comp->slide.Offset ({ path.startX, path.startY, 0.0f });
        m_comp->slide.Scale  ({ path.scaleX, path.scaleY, 1.0f });
        m_comp->slide.StartAnimation (L"Offset", offset);
        m_comp->slide.StartAnimation (L"Scale",  scale);

        //  The callback can be on another thread, so it only posts.
        compositor.RequestCommitAsync().Completed ([hwnd = m_hwnd, serial = m_growSerial] (auto &&, auto &&) { PostMessageW (hwnd, s_kGrowReadyMessage, serial, 0); });
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    if (FAILED (hr))
    {
        SetContentOffset (path.rest);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetContentOffset
//
//  Places the content in the window at full size, ending a grow in progress.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SetContentOffset (POINT offsetPx)
{
    HRESULT  hr = S_OK;



    m_contentOffsetPx = offsetPx;

    if (!m_comp)
    {
        return;
    }

    try
    {
        m_comp->slide.StopAnimation (L"Offset");
        m_comp->slide.StopAnimation (L"Scale");
        m_comp->slide.Offset ({ (float) offsetPx.x, (float) offsetPx.y, 0.0f });
        m_comp->slide.Scale  ({ 1.0f, 1.0f, 1.0f });
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSlideCloaked
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SetSlideCloaked (bool cloaked)
{
    BOOL     value = cloaked ? TRUE : FALSE;
    HRESULT  hr    = S_OK;



    if (m_slideCloaked == cloaked || m_hwnd == nullptr)
    {
        return;
    }

    hr = DwmSetWindowAttribute (m_hwnd, DWMWA_CLOAK, &value, sizeof (value));
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_slideCloaked = cloaked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSlide
//
//  Places the slid content directly, stopping any slide the compositor is
//  playing: lifted by `offsetY` and, given a clip, cut to it in the
//  content's own space.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SetSlide (float offsetY, const D2D1_RECT_F * clip)
{
    HRESULT  hr = S_OK;



    if (!m_comp)
    {
        return;
    }

    try
    {
        winrt::Windows::Foundation::Numerics::float2  size  = m_comp->slide.Size();
        winrt::Windows::UI::Composition::InsetClip    inset { nullptr };

        m_comp->slide.StopAnimation (L"Offset.Y");
        m_comp->slide.Offset ({ 0.0f, offsetY, 0.0f });

        if (clip != nullptr)
        {
            inset = m_comp->compositor.CreateInsetClip();
            inset.LeftInset   (clip->left);
            inset.TopInset    (clip->top);
            inset.RightInset  ((std::max) (0.0f, size.x - clip->right));
            inset.BottomInset ((std::max) (0.0f, size.y - clip->bottom));
        }

        m_comp->slide.Clip (inset);
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSlideOpacity
//
//  Sets the composition tree's opacity directly, stopping any fade the
//  compositor is playing.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SetSlideOpacity (float opacity)
{
    HRESULT  hr = S_OK;



    if (!m_comp)
    {
        return;
    }

    try
    {
        m_comp->slide.StopAnimation (L"Opacity");
        m_comp->slide.Opacity (opacity);
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureDispatcherQueue
//
//  Windows.UI.Composition needs a dispatcher queue on the thread that makes
//  its compositor. The popups' thread runs a Win32 message loop, which the
//  queue rides on; one made here lives as long as the thread.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::EnsureDispatcherQueue()
{
    thread_local winrt::Windows::System::DispatcherQueueController  controller { nullptr };
    DispatcherQueueOptions                                          options    = {};
    HRESULT                                                         hr         = S_OK;
    bool                                                            hasQueue   = winrt::Windows::System::DispatcherQueue::GetForCurrentThread() != nullptr;



    BAIL_OUT_IF (hasQueue || controller != nullptr, S_OK);

    options.dwSize        = sizeof (options);
    options.threadType    = DQTYPE_THREAD_CURRENT;
    options.apartmentType = DQTAT_COM_NONE;

    hr = CreateDispatcherQueueController (options, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController **> (winrt::put_abi (controller)));
    CHRA (hr);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateComposition
//
//  The window's composition target and its tree: the swap chain shown by a
//  sprite inside the visual the slide moves.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::CreateComposition (int widthPx, int heightPx)
{
    HRESULT  hr = S_OK;



    EnsureDispatcherQueue();

    try
    {
        winrt::com_ptr<ABI::Windows::UI::Composition::ICompositionSurface>  surfaceAbi;
        winrt::Windows::UI::Composition::CompositionSurfaceBrush            brush { nullptr };

        m_comp             = std::make_unique<Composition>();
        m_comp->compositor = winrt::Windows::UI::Composition::Compositor();

        winrt::check_hresult (m_comp->compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget (
            m_hwnd, TRUE, reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget **> (winrt::put_abi (m_comp->target))));

        winrt::check_hresult (m_comp->compositor.as<ABI::Windows::UI::Composition::ICompositorInterop>()->CreateCompositionSurfaceForSwapChain (
            m_swapChain.Get(), surfaceAbi.put()));

        brush = m_comp->compositor.CreateSurfaceBrush (surfaceAbi.as<winrt::Windows::UI::Composition::ICompositionSurface>());
        brush.Stretch (winrt::Windows::UI::Composition::CompositionStretch::None);
        brush.HorizontalAlignmentRatio (0.0f);
        brush.VerticalAlignmentRatio   (0.0f);

        m_comp->slide   = m_comp->compositor.CreateContainerVisual();
        m_comp->content = m_comp->compositor.CreateSpriteVisual();
        m_comp->content.Brush (brush);
        m_comp->slide.Children().InsertAtTop (m_comp->content);
        m_comp->target.Root (m_comp->slide);
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    CHRA (hr);

    SetCompositionSize (widthPx, heightPx);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCompositionSize
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::SetCompositionSize (int widthPx, int heightPx)
{
    if (m_comp)
    {
        m_comp->slide.Size   ({ (float) widthPx, (float) heightPx });
        m_comp->content.Size ({ (float) widthPx, (float) heightPx });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAcrylicAvailable
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::IsAcrylicAvailable()
{
    bool  available = false;



    try
    {
        available = winrt::Windows::UI::ViewManagement::UISettings().AdvancedEffectsEnabled();
    }
    catch (...)
    {
        available = false;
    }

    return available;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyAcrylic
//
//  Under the card, a sprite showing the blurred desktop behind the window,
//  rounded as the card is; the card, drawn translucent over it, tints it.
//  A popup that does not ask for it, or cannot have it, hides the sprite.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::ApplyAcrylic()
{
    HRESULT  hr      = S_OK;
    BOOL     enable  = TRUE;
    float    margin  = (float) m_shadowMarginPx;
    float    cardW   = (float) (m_placedRectScreenPx.right  - m_placedRectScreenPx.left);
    float    cardH   = (float) (m_placedRectScreenPx.bottom - m_placedRectScreenPx.top);
    float    radius  = DxuiTheme::kOverlayCornerRadiusDip * (float) m_dpi / (float) s_kDefaultDpi;
    bool     wanted  = m_params.acrylic && m_shadowMarginPx > 0 && IsAcrylicAvailable();



    BAIL_OUT_IF (!m_comp, S_OK);

    if (wanted)
    {
        hr = DwmSetWindowAttribute (m_hwnd, s_kDwmUseHostBackdropBrush, &enable, sizeof (enable));
        wanted = SUCCEEDED (hr);
    }

    try
    {
        winrt::Windows::UI::Composition::Compositor                           compositor = m_comp->compositor;
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry  shape      { nullptr };

        if (wanted && m_comp->backdrop == nullptr)
        {
            shape            = compositor.CreateRoundedRectangleGeometry();
            m_comp->backdrop = compositor.CreateSpriteVisual();
            m_comp->backdrop.Brush (compositor.CreateHostBackdropBrush());
            m_comp->backdrop.Clip  (compositor.CreateGeometricClip (shape));
            m_comp->slide.Children().InsertAtBottom (m_comp->backdrop);
        }

        if (m_comp->backdrop != nullptr)
        {
            m_comp->backdrop.IsVisible (wanted);
            m_comp->backdrop.Offset    ({ margin, margin, 0.0f });
            m_comp->backdrop.Size      ({ cardW, cardH });

            shape = m_comp->backdrop.Clip().as<winrt::Windows::UI::Composition::CompositionGeometricClip>().Geometry().as<winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry>();

            shape.Size         ({ cardW, cardH });
            shape.CornerRadius ({ radius, radius });
        }

        hr = S_OK;
    }
    catch (...)
    {
        hr = winrt::to_hresult();
    }

    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdvanceReveal
//
//  One frame of the open animation, returning true while more are wanted.
//  The caller drives this from its frame loop: the pointer is not moving
//  during an open, so nothing else would wake that loop.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::AdvanceReveal (int64_t nowMs)
{
    float  t = 0.0f;



    DXUI_ASSERT_UI_THREAD();

    if (!m_revealing)
    {
        return false;
    }

    //  The reveal's clock, not the caller's: a caller's clock can count
    //  from another start, and against it every reveal read as finished on
    //  its first frame.
    (void) nowMs;

    t = (float) (GetRevealNowMs() - m_revealStartMs) / (float) m_revealDurationMs;

    if (t >= 1.0f || m_hwnd == nullptr)
    {
        t           = 1.0f;
        m_revealing = false;
    }

    ApplyReveal (t);

    return m_revealing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkDirty
//
//  Public re-render trigger. Synchronous + UI-thread-only.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPopupHost::MarkDirty()
{
    DXUI_ASSERT_UI_THREAD();
    RenderNow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MoveTo
//
//  Places an open popup against a new anchor at a new size, as Show would,
//  but moves the window it already has instead of hiding it and showing it
//  again. The new content is rendered before the window moves, so the old
//  picture stays up until the new one replaces it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::MoveTo (RECT anchorRectScreen, SIZE sizeDip)
{
    HRESULT  hr = S_OK;



    m_params.sizeDip = sizeDip;
    m_params.sizePx  = {};

    hr = PlaceAndRender (anchorRectScreen);
    CHR (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MoveToPx
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::MoveToPx (
    RECT  anchorRectScreen,
    SIZE  sizePx)
{
    HRESULT  hr = S_OK;



    m_params.sizePx = sizePx;

    hr = PlaceAndRender (anchorRectScreen);
    CHR (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlaceAndRender
//
//  The new content is rendered before the window moves, so the old picture
//  stays up until the new one replaces it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::PlaceAndRender (RECT anchorRectScreen)
{
    HRESULT  hr         = S_OK;
    RECT     placedRect = {};
    RECT     windowRect = {};
    SIZE     sizePx     = {};
    UINT     dpi        = (m_dpi != 0) ? m_dpi : s_kDefaultDpi;



    DXUI_ASSERT_UI_THREAD();

    CBRA (m_open);

    m_params.anchorRectScreen = anchorRectScreen;

    sizePx     = GetCardSizePx (dpi);
    placedRect = ComputePlacementForTest (anchorRectScreen,
                                          GetWorkAreaForRect (anchorRectScreen),
                                          m_params.placement,
                                          sizePx,
                                          m_params.flipIfOffscreen);

    windowRect.left      = placedRect.left   - m_shadowMarginPx;
    windowRect.top       = placedRect.top    - m_shadowMarginPx;
    windowRect.right     = placedRect.right  + m_shadowMarginPx;
    windowRect.bottom    = placedRect.bottom + m_shadowMarginPx;
    m_placedRectScreenPx = placedRect;
    m_windowRectScreenPx = windowRect;

    BAIL_OUT_IF (m_testMode || m_hwnd == nullptr, S_OK);

    hr = ResizeSwapChain (windowRect.right - windowRect.left, windowRect.bottom - windowRect.top);
    CHRA (hr);

    //  The visual that composites the swap chain, and the acrylic behind the
    //  card, take the new size too. Left at the size the popup opened at, they
    //  cut off whatever a larger card drew past it: a tip whose text grew, or
    //  one that reused a smaller tip's window, lost its right edge.
    SetCompositionSize (windowRect.right - windowRect.left, windowRect.bottom - windowRect.top);
    ApplyAcrylic();

    RenderNow();

    SetWindowPos (m_hwnd,
                  nullptr,
                  windowRect.left,
                  windowRect.top,
                  windowRect.right - windowRect.left,
                  windowRect.bottom - windowRect.top,
                  SWP_NOACTIVATE | SWP_NOZORDER);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reposition
//
//  Places an open popup against a new anchor at its current size and moves
//  the window there, without resizing or rendering it: the content already
//  presented moves with the window. A placement that comes out where the
//  popup already is moves nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::Reposition (RECT anchorRectScreen)
{
    HRESULT  hr         = S_OK;
    RECT     placedRect = {};
    SIZE     sizePx     = {};
    UINT     dpi        = (m_dpi != 0) ? m_dpi : s_kDefaultDpi;
    bool     isSame     = false;



    DXUI_ASSERT_UI_THREAD();

    CBRA (m_open);

    m_params.anchorRectScreen = anchorRectScreen;

    sizePx     = GetCardSizePx (dpi);
    placedRect = ComputePlacementForTest (anchorRectScreen,
                                          GetWorkAreaForRect (anchorRectScreen),
                                          m_params.placement,
                                          sizePx,
                                          m_params.flipIfOffscreen);

    isSame = EqualRect (&placedRect, &m_placedRectScreenPx) != FALSE;
    BAIL_OUT_IF (isSame, S_OK);

    m_placedRectScreenPx        = placedRect;
    m_windowRectScreenPx.left   = placedRect.left   - m_shadowMarginPx;
    m_windowRectScreenPx.top    = placedRect.top    - m_shadowMarginPx;
    m_windowRectScreenPx.right  = placedRect.right  + m_shadowMarginPx;
    m_windowRectScreenPx.bottom = placedRect.bottom + m_shadowMarginPx;

    BAIL_OUT_IF (m_testMode || m_hwnd == nullptr, S_OK);

    SetWindowPos (m_hwnd,
                  nullptr,
                  m_windowRectScreenPx.left,
                  m_windowRectScreenPx.top,
                  0,
                  0,
                  SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureText
//
//  Forwards to the popup's own text renderer. Only the DWrite factory
//  is required (created in Initialize), so this is valid for a pooled
//  popup before Show() has built the swap chain. Fails gracefully in
//  test mode where no factory exists.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::MeasureText (const wchar_t  * text,
                                    float            fontSizeDip,
                                    const wchar_t  * fontFamily,
                                    float          & outWidthDip,
                                    float          & outHeightDip)
{
    HRESULT  hr = S_OK;



    DXUI_ASSERT_UI_THREAD();

    hr = m_textRenderer.MeasureString (text, fontSizeDip, fontFamily, outWidthDip, outHeightDip);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTextWrapped
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::MeasureTextWrapped (const wchar_t  * text,
                                           float            fontSizeDip,
                                           const wchar_t  * fontFamily,
                                           float            maxWidthDip,
                                           float          & outWidthDip,
                                           float          & outHeightDip)
{
    HRESULT  hr = S_OK;



    DXUI_ASSERT_UI_THREAD();

    hr = m_textRenderer.MeasureStringWrapped (text, fontSizeDip, fontFamily, maxWidthDip,
                                              outWidthDip, outHeightDip);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::RepostPress
//
//  The popup has closed, so the window under the press is the one beneath
//  it. A window of another thread or process is left alone.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::RepostPress (
    HWND    target,
    POINT   screenPx,
    UINT    msg,
    WPARAM  wp)
{
    HRESULT  hr       = S_OK;
    POINT    client   = screenPx;
    bool     isOurs   = target != nullptr && GetWindowThreadProcessId (target, nullptr) == GetCurrentThreadId();
    MSG      post     = {};
    BOOL     isPosted = FALSE;



    if (isOurs)
    {
        ScreenToClient (target, &client);
    }

    BAIL_OUT_IF (!TryMakeRepost (target, isOurs, client, msg, wp, post), S_OK);

    isPosted = PostMessageW (post.hwnd, post.message, post.wParam, post.lParam);
    CWR (isPosted);

Error:
    return isPosted != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::TryMakeRepost
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPopupHost::TryMakeRepost (
    HWND     target,
    bool     isThisThread,
    POINT    clientPx,
    UINT     msg,
    WPARAM   wp,
    MSG    & outPost)
{
    outPost = {};

    if (target == nullptr || !isThisThread)
    {
        return false;
    }

    outPost.hwnd    = target;
    outPost.message = msg;
    outPost.wParam  = wp;
    outPost.lParam  = MAKELPARAM (clientPx.x, clientPx.y);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPopupHost::MeasureTextWeighted
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiPopupHost::MeasureTextWeighted (const wchar_t  * text,
                                            float            fontSizeDip,
                                            const wchar_t  * fontFamily,
                                            DxuiFontWeight   weight,
                                            float          & outWidthDip,
                                            float          & outHeightDip)
{
    HRESULT  hr = S_OK;



    DXUI_ASSERT_UI_THREAD();

    hr = m_textRenderer.MeasureStringWeighted (text, fontSizeDip, fontFamily, weight, outWidthDip, outHeightDip);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRevealNowMs
//
////////////////////////////////////////////////////////////////////////////////

int64_t DxuiPopupHost::GetRevealNowMs()
{
    return (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}
