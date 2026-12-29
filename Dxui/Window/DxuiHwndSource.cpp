#include "Pch.h"

#include "DxuiHwndSource.h"
#include "DxuiCaptionBar.h"
#include "Widgets/DxuiInfoTip.h"
#include "Widgets/DxuiTooltip.h"
#include "DxuiPopupHost.h"
#include "Widgets/DxuiPopupMenu.h"
#include "Core/DxuiSystemSettings.h"
#include "DxuiSystemButton.h"
#include "IDxuiHostClient.h"
#include "Theme/DxuiDwm.h"
#include "Theme/IDxuiTheme.h"
#include "Core/DxuiThread.h"
#include "Core/DxuiWindowFrame.h"
#include "Core/DxuiEvents.h"
#include "Core/WindowTrace.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#if defined(_DEBUG)
// DXGI_DEBUG_ALL is an extern GUID exported by dxguid.lib; only the
// _DEBUG InfoQueue break-on-severity wiring in CreateDeviceAndSwapChain
// references it.
#pragma comment(lib, "dxguid.lib")
#endif


// Host-owned WM_TIMER id armed for the duration of an OS modal move / size loop
// (WM_ENTERSIZEMOVE..WM_EXITSIZEMOVE) to drive IDxuiHostClient::OnModalLoopTick.
// Distinct from any client SetTimer id, which route to OnTimer instead.
static constexpr UINT_PTR  s_kModalLoopTimerId = 0xDCE1;

// Host-owned WM_TIMER id that runs the caption title's tooltip while it opens
// or fades. Armed only while the tooltip has something to animate.
static constexpr UINT_PTR  s_kCaptionTipTimerId = 0xDCE2;
static constexpr UINT      s_kCaptionTipTickMs  = 16;

// The mark in the window text for unsaved changes: U+25CF BLACK CIRCLE.
static constexpr LPCWSTR   s_kpszUnsavedMark    = L"\x25CF";





////////////////////////////////////////////////////////////////////////////////
//
//  FitWindowToWorkArea
//
//  Brings a window inside its monitor's work area: no larger than it, then
//  moved the minimum needed to sit within it. Both halves are needed, and in
//  that order -- ClampToWorkArea can only keep a window inside the work area
//  once it is no larger than it, and pins an oversized one to the work origin
//  with the remainder hanging off the bottom right.
//
//  The work area, not the full monitor rect, is the target, so a window is
//  never left under the taskbar, and a restored placement pointing at a
//  monitor since unplugged comes back onto the desktop.
//
//  Fallbacks degrade in order: the window's nearest monitor, then the primary
//  work area, then a 1920x1080 guess. The last is arbitrary but bounded, and
//  it only matters if both system queries fail -- at which point ANY on-screen
//  guess beats leaving the window where nobody can reach it.
//
//  One SetWindowPos, skipped entirely when neither half changes anything, so a
//  window that already fits is never gratuitously resized or repositioned.
//  NOACTIVATE keeps it from stealing focus, since this runs during window
//  setup and again on a DPI change.
//
////////////////////////////////////////////////////////////////////////////////

void  DxuiHwndSource::FitWindowToWorkArea (HWND hwnd, DxuiWorkAreaFit fit)
{
    HRESULT      hr      = S_OK;
    RECT         rect    = {};
    RECT         visible = {};
    HMONITOR     monitor = nullptr;
    MONITORINFO  info    = { sizeof (info) };
    RECT         work    = { 0, 0, 1920, 1080 };
    RECT         target  = {};
    BOOL         fOk     = FALSE;



    BAIL_OUT_IF (hwnd == nullptr || IsZoomed (hwnd) || IsIconic (hwnd), S_OK);

    fOk = GetWindowRect (hwnd, &rect);
    CWR (fOk);

    monitor = DxuiDisplay::Get().MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);
    if (monitor != nullptr && DxuiDisplay::Get().GetMonitorInfoW (monitor, &info) != FALSE)
    {
        //  Fullscreen: exactly the monitor, taskbar included, on purpose.
        BAIL_OUT_IF (EqualRect (&rect, &info.rcMonitor), S_OK);

        work = info.rcWork;
    }
    else if (SystemParametersInfoW (SPI_GETWORKAREA, 0, &work, 0) == FALSE)
    {
        work = { 0, 0, 1920, 1080 };
    }

    //  THE VISIBLE FRAME, NOT THE WINDOW RECT. A window carries an invisible
    //  resize border outside what the user sees, so one snapped to fill the
    //  work area has a window rect wider and taller than it. Fitting the
    //  window rect would shrink every such window by its own border.
    visible = DxuiWindowFrame::GetVisibleRect (hwnd);
    target  = DxuiWindowFrame::ToWindowRect (hwnd, FitVisibleRectToWorkArea (visible, work, fit));

    BAIL_OUT_IF (EqualRect (&target, &rect), S_OK);

    fOk = SetWindowPos (hwnd, nullptr, target.left, target.top,
                        target.right - target.left, target.bottom - target.top,
                        SWP_NOZORDER | SWP_NOACTIVATE);
    CWR (fOk);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::GetWindowRectPx
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiHwndSource::GetWindowRectPx() const
{
    RECT  rect = m_syntheticRectPx;



    if (m_hwnd != nullptr)
    {
        rect = {};
        (void) GetWindowRect (m_hwnd, &rect);
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::SetWindowRectPx
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetWindowRectPx (const RECT & rectPx)
{
    bool  isResized = rectPx.right - rectPx.left != m_syntheticRectPx.right - m_syntheticRectPx.left ||
                      rectPx.bottom - rectPx.top != m_syntheticRectPx.bottom - m_syntheticRectPx.top;



    if (m_hwnd == nullptr)
    {
        m_syntheticRectPx = rectPx;

        if (isResized)
        {
            LayoutSyntheticRoot();
        }

        return;
    }

    (void) SetWindowPos (m_hwnd, nullptr, rectPx.left, rectPx.top, rectPx.right - rectPx.left, rectPx.bottom - rectPx.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::FitToWorkArea
//
//  A host with no window has no invisible border, so its rect is the visible
//  frame.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::FitToWorkArea (DxuiWorkAreaFit fit)
{
    RECT  work = { 0, 0, 1920, 1080 };



    if (m_hwnd != nullptr)
    {
        FitWindowToWorkArea (m_hwnd, fit);
        return;
    }

    if (m_readWorkArea)
    {
        work = m_readWorkArea (m_syntheticRectPx);
    }

    SetWindowRectPx (FitVisibleRectToWorkArea (m_syntheticRectPx, work, fit));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::LayoutSyntheticRoot
//
//  The content root of a host with no window, at the size of its rect.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::LayoutSyntheticRoot()
{
    RECT  boundsPx = { 0, 0, m_syntheticRectPx.right - m_syntheticRectPx.left, m_syntheticRectPx.bottom - m_syntheticRectPx.top };



    if (m_rootRef != nullptr && m_synthetic && m_hwnd == nullptr)
    {
        m_rootRef->Layout (boundsPx, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::CaptureMouse
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::CaptureMouse()
{
    m_hasSyntheticCapture = m_hwnd == nullptr;

    if (m_hwnd != nullptr)
    {
        (void) SetCapture (m_hwnd);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ReleaseMouse
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ReleaseMouse()
{
    m_hasSyntheticCapture = false;

    if (m_hwnd != nullptr && GetCapture() == m_hwnd)
    {
        (void) ReleaseCapture();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::HasMouseCapture
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::HasMouseCapture() const
{
    return (m_hwnd != nullptr) ? GetCapture() == m_hwnd : m_hasSyntheticCapture;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::GetDpiChangeRect
//
//  Windows suggests the old rect scaled by the ratio of the two DPIs, rounded,
//  so a window that covered its monitor rarely arrives covering the new one.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiHwndSource::GetDpiChangeRect (const RECT & window, const RECT & oldMonitor, const RECT & suggested, const RECT & newMonitor)
{
    return EqualRect (&window, &oldMonitor) != FALSE ? newMonitor : suggested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::NotifySystemButtonsMaximizedInTree
//
//  Recursively walks the control subtree and pushes the maximized
//  state onto every DxuiSystemButton of kind Max.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::NotifySystemButtonsMaximizedInTree (IDxuiControl * control, bool maximized)
{
    HRESULT             hr     = S_OK;
    size_t              n      = 0;
    size_t              i      = 0;
    IDxuiControl      * child  = nullptr;
    DxuiSystemButton  * button = nullptr;



    BAIL_OUT_IF (control == nullptr, S_OK);

    button = dynamic_cast<DxuiSystemButton *> (control);
    if (button != nullptr && button->GetKind() == DxuiSystemButtonKind::Max)
    {
        button->SetMaximized (maximized);
    }

    n = control->GetChildCount();
    for (i = 0; i < n; ++i)
    {
        child = control->GetChild (i);
        NotifySystemButtonsMaximizedInTree (child, maximized);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::FindNcSystemControlInTree
//
//  Depth-first, top-most-child-first search for the deepest NC system
//  button (min / max / close) whose bounds contain the point. Returns
//  nullptr when the point hits no system button.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiHwndSource::FindNcSystemControlInTree (IDxuiControl * control, POINT clientDip)
{
    HRESULT          hr    = S_OK;
    size_t           n     = 0;
    size_t           i     = 0;
    IDxuiControl   * child = nullptr;
    IDxuiControl   * found = nullptr;
    RECT             rc    = {};
    DxuiHitTestKind  kind  = DxuiHitTestKind::None;



    BAIL_OUT_IF (control == nullptr, S_OK);

    n = control->GetChildCount();
    for (i = n; i > 0 && found == nullptr; --i)
    {
        child = control->GetChild (i - 1);
        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        rc = child->GetBounds();
        if (clientDip.x < rc.left || clientDip.x >= rc.right ||
            clientDip.y < rc.top  || clientDip.y >= rc.bottom)
        {
            continue;
        }

        found = FindNcSystemControlInTree (child, clientDip);
        if (found != nullptr)
        {
            break;
        }

        kind = child->ClassifyHit (clientDip);
        if (kind == DxuiHitTestKind::MinButton ||
            kind == DxuiHitTestKind::MaxButton ||
            kind == DxuiHitTestKind::CloseButton)
        {
            found = child;
            break;
        }
    }

Error:
    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource
//
//  Default constructor — full-ownership mode. Caller must drive
//  Create() before the host is usable.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHwndSource::DxuiHwndSource()
{
    m_root = std::make_unique<DxuiPanel>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource (synthetic-root ctor)
//
//  Test-only mode. No HWND, no device, no swap chain. The caller
//  supplies a pre-built root panel; tests then drive
//  ClassifyHitForTest() directly.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHwndSource::DxuiHwndSource (RECT                       clientBoundsDip,
                                float                      resizeBorderDip,
                                std::unique_ptr<DxuiPanel> root)
{
    m_root                       = std::move (root);
    m_params.resizeBorderDip     = resizeBorderDip;
    m_params.initialSizeDip.cx   = clientBoundsDip.right  - clientBoundsDip.left;
    m_params.initialSizeDip.cy   = clientBoundsDip.bottom - clientBoundsDip.top;
    m_synthetic                  = true;

    if (m_root != nullptr)
    {
        m_root->SetBounds (clientBoundsDip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~DxuiHwndSource
//
//  Idempotent teardown. Safe to call when the host was never Created.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHwndSource::~DxuiHwndSource()
{
    Destroy();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::GetContextMenu
//
//  Created on first use rather than with the window, since most windows
//  never raise one and the widget header need not reach every consumer of
//  this one.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupMenu & DxuiHwndSource::GetContextMenu()
{
    if (m_contextMenu == nullptr)
    {
        m_contextMenu = std::make_unique<DxuiPopupMenu>();
    }

    return *m_contextMenu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDefaultAppIcon
//
//  The host executable's first icon group -- the same icon Explorer shows
//  for the exe -- loaded once per size and cached for the process lifetime.
//  Windows secondary to the main frame default to it so pickers, panels,
//  and dialogs carry the app's identity instead of the generic Windows
//  icon. Returns nullptr when the exe has no icon resources; callers then
//  leave the system default in place.
//
////////////////////////////////////////////////////////////////////////////////


BOOL CALLBACK DxuiHwndSource::FirstIconGroupProc (HMODULE, LPCWSTR, LPWSTR name, LONG_PTR param)
{
    FirstIconGroup * out = (FirstIconGroup *) param;



    if (IS_INTRESOURCE (name))
    {
        out->id = name;
    }
    else
    {
        (void) wcsncpy_s (out->nameBuf, name, _TRUNCATE);
        out->id = out->nameBuf;
    }

    out->found = true;

    return FALSE;   // first group only
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDefaultAppIcon
//
//  Finds the executable's own icon so a host that supplies none still shows
//  something recognizable in its caption and on the taskbar.
//
//  The icon is DISCOVERED by enumerating RT_GROUP_ICON and taking the first
//  group, rather than looking up a fixed resource id. Dxui is a library used
//  by applications it knows nothing about, so it cannot name their resource
//  ids -- and enumerating gets the same icon the shell picks for the exe,
//  which is by convention the lowest-numbered group.
//
//  Both sizes are loaded and cached on FIRST use only, with the attempt marked
//  before it runs. That makes a failed lookup cost one enumeration for the
//  process rather than one per window created.
//
//  Sizes come from the system metrics rather than being hard-coded, so the
//  loaded images match what the shell will ask for.
//
//  Returning null is fine: callers treat it as "no icon", which is the same
//  outcome as an application that ships none.
//
////////////////////////////////////////////////////////////////////////////////

HICON DxuiHwndSource::GetDefaultAppIcon (bool big)
{
    static HICON   s_big    = nullptr;
    static HICON   s_small  = nullptr;
    static bool    s_loaded = false;



    if (!s_loaded)
    {
        FirstIconGroup   group;

        s_loaded = true;
        (void) EnumResourceNamesW (nullptr, RT_GROUP_ICON, FirstIconGroupProc, (LONG_PTR) &group);

        if (group.found)
        {
            HMODULE   exe = GetModuleHandleW (nullptr);

            s_big   = (HICON) LoadImageW (exe, group.id, IMAGE_ICON,
                                          GetSystemMetrics (SM_CXICON),
                                          GetSystemMetrics (SM_CYICON), LR_DEFAULTCOLOR);
            s_small = (HICON) LoadImageW (exe, group.id, IMAGE_ICON,
                                          GetSystemMetrics (SM_CXSMICON),
                                          GetSystemMetrics (SM_CYSMICON), LR_DEFAULTCOLOR);
        }
    }

    return big ? s_big : s_small;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetExtendedStyle
//
//  An app window unless it is a tool window, which has no taskbar button
//  and is left out of Alt+Tab. A composited-transparent window blends
//  per-pixel over whatever is behind it via the desktop compositor, so it
//  opts out of the redirection bitmap (there is no opaque surface to
//  redirect) and drives its swap chain through DirectComposition.
//
////////////////////////////////////////////////////////////////////////////////

DWORD DxuiHwndSource::GetExtendedStyle (const CreateParams & params)
{
    DWORD  exStyle = params.toolWindow ? WS_EX_TOOLWINDOW : WS_EX_APPWINDOW;



    if (params.createNoActivate)
    {
        exStyle |= WS_EX_NOACTIVATE;   // stripped right after creation (see CreateParams)
    }

    if (params.composited || params.drawOverBackdrop)
    {
        exStyle |= WS_EX_NOREDIRECTIONBITMAP;
    }

    return exStyle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  Registers a per-instance window class, calls CreateWindowEx with
//  WS_OVERLAPPEDWINDOW (so the OS still gives us proper resize-frame
//  math + Aero Snap + caption-double-click-to-maximize) even though
//  we collapse the NC area into the client rect in WM_NCCALCSIZE.
//  Then builds the D3D11 device + DXGI swap chain, initializes the
//  painter / text renderer, and applies the requested DwM bits.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::Create (const CreateParams & params)
{
    HRESULT      hr               = S_OK;
    WNDCLASSEXW  wc               = { sizeof (wc) };
    WNDCLASSEXW  existing         = { sizeof (existing) };
    bool         classExists      = false;
    DWORD        style            = 0;
    DWORD        exStyle          = 0;
    HINSTANCE    hInstance        = nullptr;
    wchar_t      classNameBuf[64] = {};
    uint32_t     serial           = 0;
    UINT         dpiAtCreate      = 0;
    int          windowX          = 0;
    int          windowY          = 0;
    int          widthPx          = 0;
    int          heightPx         = 0;
    ATOM         classAtom        = 0;
    UINT         ownerDpi         = 0;
    HWND         anchorHwnd       = nullptr;
    SIZE         frameSizePx      = {};
    POINT        ownerPlacementPx = {};
    bool         placedByOwner    = false;
    RECT         workArea         = {};
    SIZE         fittedSizePx     = {};



    DXUI_ASSERT_UI_THREAD();

    // Reject double-create.
    CBRA (m_hwnd == nullptr);
    CBRA (!m_synthetic);

    m_params           = params;
    m_clearTransparent = params.drawOverBackdrop;
    hInstance          = (params.hInstance != nullptr) ? params.hInstance
                                                       : GetModuleHandleW (nullptr);
    m_hInstance        = hInstance;

    if (params.classNameOverride != nullptr)
    {
        // Caller-supplied stable class name. Skip the per-instance
        // serial so consumers like Casso can keep their well-known
        // window-class identifier (e.g. for tooling / Spy++).
        m_className = params.classNameOverride;
    }
    else
    {
        serial = s_classSerial.fetch_add (1);
        (void) swprintf_s (classNameBuf, L"DxuiHwndSource_%u_%p", serial, (void *) this);
        m_className = classNameBuf;
    }

    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = &DxuiHwndSource::s_WndProcThunk;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursor (nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = m_className.c_str();

    //  A stable class name is shared by every window of the app that passes
    //  it, so the second window finds the class the first registered. The
    //  window that registered it unregisters it, which fails harmlessly while
    //  another window of the class is open.
    classExists = params.classNameOverride != nullptr && GetClassInfoExW (hInstance, m_className.c_str(), &existing) != FALSE;

    if (!classExists)
    {
        classAtom = RegisterClassExW (&wc);
        CWRA (classAtom);

        m_classRegistered = true;
    }

    style   = params.borderless ? (WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN)
                                : WS_OVERLAPPEDWINDOW;
    if (!params.resizable)
    {
        style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }

    // Composited (per-pixel alpha) windows must be pure WS_POPUP. DWM draws an
    // opaque frame-background fill BEHIND the DirectComposition visual tree of
    // any framed window -- dark gray in dark mode, and WS_THICKFRAME alone is
    // enough to bring it back (verified empirically) -- so every alpha-0 pixel
    // the swap chain presents shows that fill instead of the windows behind.
    // That turned the Settings live-preview reveal into an opaque gray block
    // (#96-adjacent; see SettingsCompositor). Caption dragging and border-drag
    // resizing still work: the host answers WM_NCHITTEST itself, and the HT
    // codes are what start the OS move / size loops, not the frame styles.
    if (params.composited)
    {
        style = WS_POPUP | WS_CLIPCHILDREN;
    }

    exStyle = GetExtendedStyle (params);

    // Initial DPI seed. WM_DPICHANGED will rescale later if the
    // window straddles or moves between monitors.
    dpiAtCreate = DxuiDisplay::Get().GetDpiForSystem();
    if (dpiAtCreate == 0)
    {
        dpiAtCreate = s_kDefaultDpi;
    }

    // The window a non-Default placement measures against -- the owner
    // unless the caller named another, which is what a peer window that
    // still wants to open beside the main one does.
    anchorHwnd = (params.placementAnchorHwnd != nullptr) ? params.placementAnchorHwnd
                                                        : params.ownerHwnd;

    // A window placed relative to another lands on THAT window's monitor,
    // so size it in that monitor's DPI rather than the system's: the
    // placement below then measures the frame in the pixels the window
    // will really have, which is what keeps it inside one monitor when
    // the two run at different scales.
    if (params.placement != DxuiWindowPlacement::Default && anchorHwnd != nullptr)
    {
        ownerDpi = DxuiDisplay::Get().GetDpiForWindow (anchorHwnd);
        if (ownerDpi != 0)
        {
            dpiAtCreate = ownerDpi;
        }
    }

    m_scaler.SetDpi (dpiAtCreate);

    if (params.useInitialWindowRectPx)
    {
        // Caller pre-computed a window-pixel placement (e.g. restored
        // from a saved RECT). Pass it through verbatim and skip the
        // DIP → pixel conversion path.
        windowX  = params.initialWindowRectPx.left;
        windowY  = params.initialWindowRectPx.top;
        widthPx  = params.initialWindowRectPx.right  - params.initialWindowRectPx.left;
        heightPx = params.initialWindowRectPx.bottom - params.initialWindowRectPx.top;
    }
    else
    {
        // Let the OS pick a cascade position (the window keeps its natural
        // placement, not re-centered over the owner); FitWindowToWorkArea
        // below only corrects it if it lands partly off-screen.
        windowX  = CW_USEDEFAULT;
        windowY  = CW_USEDEFAULT;
        widthPx  = MulDiv (params.initialSizeDip.cx, (int) dpiAtCreate, (int) s_kDefaultDpi);
        heightPx = MulDiv (params.initialSizeDip.cy, (int) dpiAtCreate, (int) s_kDefaultDpi);

        // Fit BEFORE placing, so the placement measures the size the window
        // will really have. A dialog that fits at 100% scale can outgrow a
        // 1080-line screen at 125%, before the taskbar is even counted.
        // FitWindowToWorkArea below is the backstop that holds the rule for
        // every window; this is what keeps a placement from measuring a
        // frame that is about to be reduced under it.
        if (TryGetAnchorWorkArea (anchorHwnd, workArea))
        {
            fittedSizePx = FitSizeToWorkArea (SIZE { widthPx, heightPx }, workArea);
            widthPx      = fittedSizePx.cx;
            heightPx     = fittedSizePx.cy;
        }

        // A caller-chosen placement instead of the cascade. For a
        // composited window this is not just a nicety: CW_USEDEFAULT is
        // honored only for WS_OVERLAPPED*, and a WS_POPUP window takes it
        // literally, which opened the Settings sheet in the primary
        // monitor's top-left corner however the emulator window was
        // placed. A framed dialog does cascade, but the cascade ignores
        // the owner entirely -- the Help modals opened over whatever the
        // cascade had reached rather than over the emulator that raised
        // them.
        if (params.placement != DxuiWindowPlacement::Default)
        {
            frameSizePx   = { widthPx, heightPx };
            placedByOwner = TryGetWindowPlacement (anchorHwnd, frameSizePx,
                                                   params.placement, params.placementAnchorRectPx,
                                                   ownerPlacementPx);

            if (placedByOwner)
            {
                windowX = ownerPlacementPx.x;
                windowY = ownerPlacementPx.y;
            }
        }
    }

    m_hwnd = CreateWindowExW (exStyle,
                              m_className.c_str(),
                              params.title.c_str(),
                              style,
                              windowX,
                              windowY,
                              widthPx,
                              heightPx,
                              params.ownerHwnd,
                              nullptr,
                              hInstance,
                              this);
    CWRA (m_hwnd);
    m_ownsHwnd = true;

    //  Over a backdrop the caption is see-through, and Windows draws its
    //  caption buttons under it for a window with the system menu style. The
    //  host draws the buttons, so the style is dropped before the window
    //  appears. GetSystemMenu returns null for a window created without the
    //  style, so the window is created with it, the menu is taken first, and
    //  the host opens it.
    if (IsSystemMenuDropped())
    {
        m_systemMenu = DropSystemMenuStyle (m_hwnd);
        CWRA (m_systemMenu);
    }

    // The NOACTIVATE bit exists only to keep CreateWindowEx from activating
    // the newborn window (stealing focus mid-keystroke); strip it now so the
    // window activates normally from here on (clicks, an activating Show()).
    if (params.createNoActivate)
    {
        SetWindowLongPtrW (m_hwnd, GWL_EXSTYLE,
                           GetWindowLongPtrW (m_hwnd, GWL_EXSTYLE) & ~(LONG_PTR) WS_EX_NOACTIVATE);
    }

    // Re-seed scaler from the per-window DPI now that the HWND knows
    // which monitor it landed on.
    m_scaler.SetDpi (DxuiDisplay::Get().GetDpiForWindow (m_hwnd));

    // A CW_USEDEFAULT dialog can cascade with its lower edge -- and button
    // row -- beneath the taskbar, and a saved RECT can be larger than the
    // monitor it is restored to. Both come inside the work area here, the
    // saved-RECT path included.
    FitWindowToWorkArea (m_hwnd);

    // Apply app icons. Win32 MessageBox dialogs + the taskbar pick the icon
    // up via WM_GETICON, NOT WNDCLASS::hIcon, so the explicit WM_SETICON
    // pair is required even when the class was registered with icons. When
    // the caller supplies none, default to the host executable's first icon
    // group so secondary windows (pickers, panels, dialogs) carry the app's
    // identity instead of the generic Windows icon.
    {
        HICON   iconBig   = params.appIconBig;
        HICON   iconSmall = params.appIconSmall;

        if (iconBig == nullptr && iconSmall == nullptr)
        {
            iconBig   = GetDefaultAppIcon (true);
            iconSmall = GetDefaultAppIcon (false);
        }

        if (iconBig != nullptr)
        {
            SendMessageW (m_hwnd, WM_SETICON, ICON_BIG, (LPARAM) iconBig);
        }

        if (iconSmall != nullptr)
        {
            SendMessageW (m_hwnd, WM_SETICON, ICON_SMALL, (LPARAM) iconSmall);
        }
    }

    if (params.createSwapChain)
    {
        hr = CreateDevice (m_device, m_context);
        CHRA (hr);

        hr = CreateSwapChain ({});
        CHRA (hr);

        hr = CreateRenderResources();
        CHRA (hr);

        WatchDevice();

        m_ownsPaintPump = true;
    }

    ApplyDwmConfiguration();

    m_focusManager.Attach (GetRootPanel());
    NotifySystemButtonsMaximized (IsZoomed (m_hwnd) != FALSE);

    // Host-owned caption (SetWindowText model). Built last so the HWND,
    // DPI scaler, and (optional) app icon are all live.
    if (m_params.captionStyle != DxuiCaptionStyle::None)
    {
        BuildCaption();
    }

Error:

    if (FAILED (hr))
    {
        Destroy();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ClampToWorkArea
//
//  Pure placement geometry (declared in the header). Shifts `windowRect`
//  the minimum needed so the whole frame lies within `work`, returning the
//  new top-left. The bottom / right are corrected first, so a window larger
//  than the work area on an axis then pins to work's top / left there —
//  keeping the caption on-screen rather than the bottom button row off it.
//  A window that already fits is returned at its current position.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiHwndSource::ClampToWorkArea (const RECT & windowRect, const RECT & work)
{
    LONG   width  = windowRect.right  - windowRect.left;
    LONG   height = windowRect.bottom - windowRect.top;
    POINT  result = { windowRect.left, windowRect.top };



    if (result.x + width  > work.right)  { result.x = work.right  - width;  }
    if (result.y + height > work.bottom) { result.y = work.bottom - height; }
    if (result.x < work.left)            { result.x = work.left;            }
    if (result.y < work.top)             { result.y = work.top;             }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::FitSizeToWorkArea
//
//  Pure placement geometry (declared in the header). Reduces each axis of
//  `windowSizePx` to the work area's extent on that axis. Position is left to
//  the placement and ClampToWorkArea, which can only keep a window inside the
//  work area once it is no larger than it.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiHwndSource::FitSizeToWorkArea (const SIZE & windowSizePx, const RECT & work)
{
    SIZE  result = windowSizePx;
    LONG  workW  = work.right  - work.left;
    LONG  workH  = work.bottom - work.top;



    if (workW > 0 && result.cx > workW) { result.cx = workW; }
    if (workH > 0 && result.cy > workH) { result.cy = workH; }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::FitVisibleRectToWorkArea
//
//  Pure placement geometry (declared in the header). The clamp measures the
//  frame at the size it is about to have, not the size it has now, or a frame
//  reduced on one axis would be positioned as though it were still oversized
//  on that axis.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiHwndSource::FitVisibleRectToWorkArea (const RECT & visible, const RECT & work, DxuiWorkAreaFit fit)
{
    SIZE   size   = { visible.right - visible.left, visible.bottom - visible.top };
    SIZE   fitted = FitSizeToWorkArea (size, work);
    RECT   result = { visible.left, visible.top, visible.left + fitted.cx, visible.top + fitted.cy };
    POINT  placed = {};



    if (fit == DxuiWorkAreaFit::SizeAndPosition)
    {
        placed = ClampToWorkArea (result, work);
        result = RECT { placed.x, placed.y, placed.x + fitted.cx, placed.y + fitted.cy };
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ClampMinTrackToWorkArea
//
//  Pure placement geometry (declared in the header). The minimum is a window
//  rect, so the work area it is held to is widened by the invisible border
//  the window carries outside its visible frame.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ClampMinTrackToWorkArea (MINMAXINFO & info, const RECT & work, const RECT & border)
{
    LONG  maxW = (work.right  - work.left) + border.left + border.right;
    LONG  maxH = (work.bottom - work.top)  + border.top  + border.bottom;



    if (maxW > 0) { info.ptMinTrackSize.x = (std::min) (info.ptMinTrackSize.x, maxW); }
    if (maxH > 0) { info.ptMinTrackSize.y = (std::min) (info.ptMinTrackSize.y, maxH); }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ClampMinTrackToMonitor
//
//  The work area of the monitor the window is on now.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ClampMinTrackToMonitor (MINMAXINFO & info) const
{
    HRESULT      hr      = S_OK;
    HMONITOR     monitor = nullptr;
    MONITORINFO  mi      = { sizeof (mi) };
    BOOL         fOk     = FALSE;



    monitor = DxuiDisplay::Get().MonitorFromWindow (m_hwnd, MONITOR_DEFAULTTONEAREST);
    CWRA (monitor);

    fOk = DxuiDisplay::Get().GetMonitorInfoW (monitor, &mi);
    CWR (fOk);

    ClampMinTrackToWorkArea (info, mi.rcWork, DxuiWindowFrame::GetBorder (m_hwnd));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::TryGetAnchorWorkArea
//
//  The monitor is found from the anchor's RECT rather than its window for the
//  same reason as in TryGetWindowPlacement: a minimized anchor is parked
//  off-screen, and its restored rect is where the new window will open.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::TryGetAnchorWorkArea (HWND anchorHwnd, RECT & outWork)
{
    HRESULT          hr         = S_OK;
    RECT             anchorRect = {};
    HMONITOR         monitor    = nullptr;
    MONITORINFO      info       = { sizeof (info) };
    WINDOWPLACEMENT  placement  = {};
    BOOL             gotAnchor  = FALSE;
    BOOL             gotInfo    = FALSE;



    if (anchorHwnd != nullptr)
    {
        if (IsIconic (anchorHwnd))
        {
            placement.length = sizeof (placement);
            gotAnchor        = GetWindowPlacement (anchorHwnd, &placement);
            anchorRect       = placement.rcNormalPosition;
        }
        else
        {
            gotAnchor = GetWindowRect (anchorHwnd, &anchorRect);
        }

        CWR (gotAnchor);

        monitor = DxuiDisplay::Get().MonitorFromRect (&anchorRect, MONITOR_DEFAULTTONEAREST);
    }
    else
    {
        monitor = DxuiDisplay::Get().MonitorFromPoint (POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    }

    CWRA (monitor);

    gotInfo = DxuiDisplay::Get().GetMonitorInfoW (monitor, &info);
    CWR (gotInfo);

    outWork = info.rcWork;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::PlaceBesideOwner
//
//  Pure placement geometry (declared in the header). Puts a window of
//  `windowSizePx` alongside `ownerRect` rather than on top of it: flush
//  against the `preferred` side of the owner when the whole frame then
//  fits inside `work`, else flush against the other side.
//
//  Which side is preferred is the caller's call because it is about what
//  the window is for, not about geometry: the printer panel opens to the
//  right, leaving the left edge for a window that wants the other side.
//
//  `work` is the OWNER's monitor work area, so neither side placement can
//  put the window on a neighboring monitor or split it across two -- the
//  fit test is what rules a side out, and a window wider than the gap
//  beside the owner has no fitting side at all.
//
//  When neither side fits, the window overlaps the owner rather than
//  moving off its monitor, pinned to the work-area edge on whichever side
//  has more room. That is the smallest overlap the monitor allows, and it
//  keeps the owner's opposite edge visible.
//
//  Tops align with the owner (a shorter dialog reads as attached to it),
//  then the clamp corrects a window whose bottom would fall below the
//  work area -- so a dialog beside a tall or low-sitting owner still
//  keeps its button row above the taskbar.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiHwndSource::PlaceBesideOwner (const RECT & ownerRect, const SIZE & windowSizePx, const RECT & work,
                                       OwnerSide preferred)
{
    LONG  rightSideX = ownerRect.right;
    LONG  leftSideX  = ownerRect.left - windowSizePx.cx;
    LONG  roomRight  = work.right - ownerRect.right;
    LONG  roomLeft   = ownerRect.left - work.left;
    bool  leftFits   = (leftSideX >= work.left);
    bool  rightFits  = (rightSideX + windowSizePx.cx <= work.right);
    bool  takeLeft   = leftFits && (preferred == OwnerSide::Left || !rightFits);
    RECT  placed     = {};



    if (takeLeft)
    {
        placed.left = leftSideX;
    }
    else if (rightFits)
    {
        placed.left = rightSideX;
    }
    else if (roomRight >= roomLeft)
    {
        placed.left = work.right - windowSizePx.cx;
    }
    else
    {
        placed.left = work.left;
    }

    placed.top    = ownerRect.top;
    placed.right  = placed.left + windowSizePx.cx;
    placed.bottom = placed.top  + windowSizePx.cy;

    return DxuiHwndSource::ClampToWorkArea (placed, work);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::CenterOnOwner
//
//  Pure placement geometry (declared in the header). Centers a window of
//  `windowSizePx` on `ownerRect` -- where a modal belongs, since the user
//  is already looking at the window that raised it.
//
//  `work` is the OWNER's monitor work area, and the clamp against it is
//  what makes the result safe for the cases centering alone gets wrong:
//  an owner hanging off a screen edge, an owner larger than the work area,
//  and a dialog whose centered bottom would sit under the taskbar. The
//  window stays whole and on the owner's monitor in all three.
//
//  Integer division truncates, so an odd leftover pixel goes to the right
//  and bottom. Nobody can see one pixel, and rounding instead would only
//  move which side carries it.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiHwndSource::CenterOnOwner (const RECT & ownerRect, const SIZE & windowSizePx, const RECT & work)
{
    LONG  ownerWidth  = ownerRect.right  - ownerRect.left;
    LONG  ownerHeight = ownerRect.bottom - ownerRect.top;
    RECT  placed      = {};



    placed.left   = ownerRect.left + (ownerWidth  - windowSizePx.cx) / 2;
    placed.top    = ownerRect.top  + (ownerHeight - windowSizePx.cy) / 2;
    placed.right  = placed.left + windowSizePx.cx;
    placed.bottom = placed.top  + windowSizePx.cy;

    return DxuiHwndSource::ClampToWorkArea (placed, work);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::PlaceBelowRect
//
//  Pure placement geometry (declared in the header). Hangs a window of
//  `windowSizePx` from the bottom of `anchorRect`, centered on it
//  left/right -- the disk picker opening under the drive that was clicked.
//
//  The clamp does the rest, and it is the minimum-move rule the placement
//  wants: a window past the bottom of `work` rises only until its bottom
//  meets the work area's, keeping it centered on the anchor, and a window
//  past either side slides only until that edge meets the work area's.
//
//  `work` is the ANCHOR's monitor work area.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiHwndSource::PlaceBelowRect (const RECT & anchorRect, const SIZE & windowSizePx, const RECT & work)
{
    LONG  anchorWidth = anchorRect.right - anchorRect.left;
    RECT  placed      = {};



    placed.left   = anchorRect.left + (anchorWidth - windowSizePx.cx) / 2;
    placed.top    = anchorRect.bottom;
    placed.right  = placed.left + windowSizePx.cx;
    placed.bottom = placed.top  + windowSizePx.cy;

    return DxuiHwndSource::ClampToWorkArea (placed, work);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::TryGetWindowPlacement
//
//  The Win32 half of every non-Default placement: reads the owner's frame
//  -- its RESTORED frame while it is minimized, which is where the user
//  will see it -- and the work area of the monitor the owner is on, then
//  hands both to the geometry helper the mode asks for. Returns false (leaving
//  `outTopLeft` untouched) only when the system will not say where the
//  owner or its monitor is, which leaves the caller on its default
//  placement path.
//
//  With no owner at all, every mode degrades to CenteredOnScreen on the
//  primary monitor rather than failing: the startup download dialog asks
//  for that outright, and the boot disk picker asks to sit beside an
//  emulator window that does not exist yet.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::TryGetWindowPlacement (HWND ownerHwnd, const SIZE & windowSizePx,
                                            DxuiWindowPlacement mode, const RECT & anchorRectPx,
                                            POINT & outTopLeft)
{
    HRESULT         hr        = S_OK;
    RECT            ownerRect = {};
    HMONITOR        monitor   = nullptr;
    MONITORINFO     info      = { sizeof (info) };
    WINDOWPLACEMENT placement = {};
    BOOL            gotOwner  = FALSE;
    BOOL            gotInfo   = FALSE;
    bool            placed    = false;



    if (ownerHwnd != nullptr)
    {
        // A MINIMIZED window's GetWindowRect is the off-screen parking spot
        // Windows gives iconic windows (around -32000,-32000), not where the
        // user will see it -- placing against that lands every mode in the
        // work area's top-left corner once the clamp is done with it. The
        // restored rect is where the window is about to be, and windows do
        // get created against a minimized Casso with nobody watching: the
        // printer preview auto-opens when the guest resumes printing, and
        // the disk watcher raises its prompt on an external change.
        if (IsIconic (ownerHwnd))
        {
            placement.length = sizeof (placement);
            gotOwner         = GetWindowPlacement (ownerHwnd, &placement);
            ownerRect        = placement.rcNormalPosition;
        }
        else
        {
            gotOwner = GetWindowRect (ownerHwnd, &ownerRect);
        }

        CWR (gotOwner);

        // From the rect, not the window: while the owner is minimized the
        // window itself is parked off-screen, so MonitorFromWindow would
        // answer for that parking spot rather than for the monitor the
        // restored window sits on. The two agree for a normal window.
        monitor = DxuiDisplay::Get().MonitorFromRect (&ownerRect, MONITOR_DEFAULTTONEAREST);
    }
    else
    {
        // A window asking to open near its owner before that owner exists
        // is an ordinary startup situation, not a caller bug -- the boot
        // disk picker runs before there is an emulator window to sit
        // beside. Center it on the screen instead: with nothing to sit
        // near, the middle of the monitor beats the cascade's corner, and
        // at that point the dialog is the only thing on screen anyway.
        mode    = DxuiWindowPlacement::CenteredOnScreen;
        monitor = DxuiDisplay::Get().MonitorFromPoint (POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    }

    // An anchor rect is a control inside the owner, and it is the anchor's
    // monitor that has to hold the window -- an owner straddling two
    // monitors can have the control on either.
    if (mode == DxuiWindowPlacement::BelowAnchorRect)
    {
        monitor = DxuiDisplay::Get().MonitorFromRect (&anchorRectPx, MONITOR_DEFAULTTONEAREST);
    }

    CWRA (monitor);

    gotInfo = DxuiDisplay::Get().GetMonitorInfoW (monitor, &info);
    CWR (gotInfo);

    switch (mode)
    {
        case DxuiWindowPlacement::BesideOwnerLeft:
            outTopLeft = DxuiHwndSource::PlaceBesideOwner (ownerRect, windowSizePx, info.rcWork,
                                                           OwnerSide::Left);
            break;

        case DxuiWindowPlacement::BesideOwnerRight:
            outTopLeft = DxuiHwndSource::PlaceBesideOwner (ownerRect, windowSizePx, info.rcWork,
                                                           OwnerSide::Right);
            break;

        case DxuiWindowPlacement::CenteredOnScreen:
            // Centering on the work area IS centering the work area on
            // itself, so the owner-centering helper covers this too.
            outTopLeft = DxuiHwndSource::CenterOnOwner (info.rcWork, windowSizePx, info.rcWork);
            break;

        case DxuiWindowPlacement::BelowAnchorRect:
            outTopLeft = DxuiHwndSource::PlaceBelowRect (anchorRectPx, windowSizePx, info.rcWork);
            break;

        default:
            outTopLeft = DxuiHwndSource::CenterOnOwner (ownerRect, windowSizePx, info.rcWork);
            break;
    }

    placed = true;

Error:

    return placed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::TryGetPlacementForSize
//
//  The creation-time placement, asked again for a different frame size. A
//  window that measures its content only after it exists -- and so resizes
//  before it is shown -- uses this to land where its placement would have
//  put a window of the size it really opens at.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::TryGetPlacementForSize (const SIZE & windowSizePx, POINT & outTopLeft) const
{
    HWND  anchorHwnd = (m_params.placementAnchorHwnd != nullptr) ? m_params.placementAnchorHwnd
                                                                 : m_params.ownerHwnd;
    bool  placed     = false;



    if (m_params.placement != DxuiWindowPlacement::Default)
    {
        placed = TryGetWindowPlacement (anchorHwnd, windowSizePx, m_params.placement,
                                        m_params.placementAnchorRectPx, outTopLeft);
    }

    return placed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::RestoreInitialPlacement
//
//  The size the window was created at, at the DPI of the monitor it is on
//  and fitted to that monitor's work area, about the window's center and
//  inside the work area, on the same monitor.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::RestoreInitialPlacement()
{
    HRESULT  hr       = S_OK;
    UINT     dpi      = 0;
    SIZE     sizePx   = {};
    RECT     workArea = {};
    RECT     windowPx = {};
    POINT    topLeft  = {};
    BOOL     isRead   = FALSE;
    BOOL     isPlaced = FALSE;
    bool     isWork   = false;



    DXUI_ASSERT_UI_THREAD();

    BAIL_OUT_IF (m_hwnd == nullptr, S_OK);

    if (IsZoomed (m_hwnd))
    {
        ShowWindow (m_hwnd, SW_RESTORE);
    }

    dpi    = GetDpiForWindow (m_hwnd);
    dpi    = (dpi != 0) ? dpi : s_kDefaultDpi;
    sizePx = { MulDiv (m_params.initialSizeDip.cx, (int) dpi, (int) s_kDefaultDpi), MulDiv (m_params.initialSizeDip.cy, (int) dpi, (int) s_kDefaultDpi) };
    isWork = TryGetAnchorWorkArea (m_hwnd, workArea);

    if (m_params.fitToWorkArea && isWork)
    {
        sizePx = FitSizeToWorkArea (sizePx, workArea);
    }

    isRead = GetWindowRect (m_hwnd, &windowPx);
    CWRA (isRead);

    topLeft = { (windowPx.left + windowPx.right - sizePx.cx) / 2, (windowPx.top + windowPx.bottom - sizePx.cy) / 2 };

    if (isWork)
    {
        topLeft.x = std::clamp (topLeft.x, workArea.left, std::max (workArea.left, workArea.right  - sizePx.cx));
        topLeft.y = std::clamp (topLeft.y, workArea.top,  std::max (workArea.top,  workArea.bottom - sizePx.cy));
    }

    isPlaced = SetWindowPos (m_hwnd, nullptr, topLeft.x, topLeft.y, sizePx.cx, sizePx.cy, SWP_NOZORDER | SWP_NOACTIVATE);
    CWRA (isPlaced);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Destroy
//
//  Idempotent. Releases render resources first (they reference the
//  swap chain), then drops the device / swap chain, destroys the
//  HWND if owned, and unregisters the per-instance class.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::Destroy()
{
    DXUI_ASSERT_UI_THREAD();

    m_deviceWatch.Stop();
    ReleaseRenderResources();

    if (m_frameWait != nullptr)
    {
        CloseHandle (m_frameWait);
        m_frameWait = nullptr;
    }

    m_rtv.Reset();
    m_swapChain.Reset();
    m_compVisual.Reset();
    m_compTarget.Reset();
    m_compDevice.Reset();
    m_context.Reset();
    m_device.Reset();

    // Tear down the popup pool BEFORE destroying the HWND (popup
    // hosts hold non-owning device pointers and may have HWNDs
    // parented to ours).
    m_popupActive.clear();
    m_popupPool.clear();

    //  The typography lives here, so it is detached from a window this host
    //  adopted and does not destroy.
    DxuiTextRenderer::AttachTypography (m_hwnd, nullptr);

    if (m_hwnd != nullptr && m_ownsHwnd)
    {
        DestroyWindow (m_hwnd);
    }

    m_hwnd       = nullptr;
    m_ownsHwnd   = false;
    m_adoptMode  = false;

    if (m_classRegistered && m_hInstance != nullptr)
    {
        //  Fails while another window of a shared class is open; the class then
        //  stays registered for that window.
        UnregisterClassW (m_className.c_str(), m_hInstance);
        m_classRegistered = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateInAdoptMode
//
//  Wraps an existing HWND whose lifecycle, swap chain, and D3D
//  device the caller continues to own. No CreateWindow, no
//  DestroyWindow, no class registration, no render resources. The
//  caller's WndProc forwards messages via HandleMessage(); the host
//  classifies NC hits and tracks DPI / theme for its internal
//  panel tree. Tests may pass nullptr for existingHwnd.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::CreateInAdoptMode (
    HWND                              existingHwnd,
    const CreateParams              & params,
    std::unique_ptr<DxuiHwndSource> & outHost)
{
    HRESULT                          hr       = S_OK;
    std::unique_ptr<DxuiHwndSource>  host;
    UINT                             dpi      = 0;
    DxuiHwndSource *                 rawHost  = nullptr;



    DXUI_ASSERT_UI_THREAD();

    host    = std::unique_ptr<DxuiHwndSource> (new DxuiHwndSource());
    rawHost = host.get();
    CPRA (rawHost);

    host->m_params      = params;
    host->m_hwnd        = existingHwnd;
    host->m_hInstance   = params.hInstance;
    host->m_ownsHwnd    = false;
    host->m_synthetic   = false;
    host->m_adoptMode   = true;

    // Seed the DPI scaler from the adopted HWND so the NC hit-test
    // pixel-to-DIP math is coherent before the first WM_DPICHANGED.
    if (existingHwnd != nullptr)
    {
        dpi = DxuiDisplay::Get().GetDpiForWindow (existingHwnd);
    }

    if (dpi == 0)
    {
        dpi = s_kDefaultDpi;
    }

    host->m_scaler.SetDpi (dpi);

    // Host-owned caption in adopt mode: build it now (HWND + DPI are
    // live). The consumer drives RenderCaption / LayoutCaptionForClient
    // from its own pump; NC-mouse routing runs inside HandleMessage.
    if (params.captionStyle != DxuiCaptionStyle::None)
    {
        host->BuildCaption();
    }

    outHost = std::move (host);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetHitTestDelegate
//
//  Plugs in an adopt-mode classifier that wins over the framework
//  resize-edge / panel-tree walk when it returns anything other
//  than HTNOWHERE. Lets a consumer keep its bespoke caption and
//  system-button hit-testing without first reshaping its chrome
//  onto DxuiCaptionBar.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetHitTestDelegate (std::function<LRESULT (POINT)> delegate)
{
    DXUI_ASSERT_UI_THREAD();

    m_hitTestDelegate = std::move (delegate);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetBeforePresentHook
//
//  Stores a callback that the host's WM_PAINT pump invokes once per
//  frame after the panel-tree Paint walk and before swap-chain
//  Present. Lets an external renderer (e.g. the Apple ][ framebuffer
//  D3D pass) composite into the host's back buffer without owning
//  the swap chain itself. Passing a null function clears any
//  previously-installed hook.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetBeforePresentHook (std::function<void()> hook)
{
    DXUI_ASSERT_UI_THREAD();

    m_beforePresentHook = std::move (hook);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAfterPaintHook
//
//  Stores a callback that the host's WM_PAINT pump invokes once per
//  frame after the panel-tree Paint walk and before swap-chain
//  Present, passing the back-buffer RTV and its pixel dimensions. Lets
//  a consumer run full-screen shader passes on the painted back buffer
//  (e.g. a settings live-preview blur / compose). Passing a null
//  function clears any previously-installed hook.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetAfterPaintHook (std::function<void(ID3D11RenderTargetView *, int, int)> hook)
{
    DXUI_ASSERT_UI_THREAD();

    m_afterPaintHook = std::move (hook);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOverlayHooks
//
//  Stores the predicate + paint callback the pump uses to composite a client
//  modal overlay as its own top layer after the page has flushed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetOverlayHooks (std::function<bool()> isActive,
                                      std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint)
{
    DXUI_ASSERT_UI_THREAD();

    m_overlayActiveHook = std::move (isActive);
    m_overlayPaintHook  = std::move (paint);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintOverlayForTest
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::PaintOverlayForTest (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    bool  isActive = m_overlayActiveHook && m_overlayActiveHook() && m_overlayPaintHook;



    if (isActive)
    {
        m_overlayPaintHook (painter, text, theme);
    }

    return isActive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAnimationLayerHooks
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetAnimationLayerHooks (std::function<bool()> isActive,
                                             std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint)
{
    m_animationLayerActiveHook = std::move (isActive);
    m_animationLayerPaintHook  = std::move (paint);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasAnimationLayer
//
//  A drag layer or a modal overlay paints after the layer would, so with
//  either up the layer is part of an ordinary frame.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::HasAnimationLayer() const
{
    bool  isCovered = (m_dragLayerActiveHook && m_dragLayerActiveHook()) || (m_overlayActiveHook && m_overlayActiveHook());



    return !isCovered && m_animationLayerActiveHook && m_animationLayerActiveHook() && m_animationLayerPaintHook;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintAnimationLayer
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::PaintAnimationLayer (ID3D11RenderTargetView * target, int widthPx, int heightPx, const IDxuiTheme & theme)
{
    HRESULT  hr = PaintLayer (target, widthPx, heightPx, theme, m_animationLayerPaintHook);



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTopLayerHooks
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetTopLayerHooks (std::function<bool()> isActive,
                                       std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint)
{
    DXUI_ASSERT_UI_THREAD();

    m_topLayerActiveHook = std::move (isActive);
    m_topLayerPaintHook  = std::move (paint);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDragLayerHooks
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetDragLayerHooks (
    std::function<bool()>                                                         isActive,
    std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)>  paint)
{
    DXUI_ASSERT_UI_THREAD();

    m_dragLayerActiveHook = std::move (isActive);
    m_dragLayerPaintHook  = std::move (paint);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetComposedOpacity
//
//  Fades the whole composited visual via IDCompositionVisual3::SetOpacity so
//  what is behind the window on the desktop (e.g. the live emulator) shows
//  through. No-op for a non-composited window. Committed immediately so the
//  change lands even between paint-pump frames.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetComposedOpacity (float opacity)
{
    ComPtr<IDCompositionVisual3>  visual3;
    HRESULT                       hrAs = S_OK;



    DXUI_ASSERT_UI_THREAD();

    if (!m_compVisual || !m_compDevice)
    {
        return;
    }

    // The visual is created from a v2 (desktop) device, so it exposes
    // IDCompositionVisual3::SetOpacity -- the canonical per-visual opacity that
    // blends the whole composited window over whatever is behind it.
    hrAs = m_compVisual.As (&visual3);

    if (SUCCEEDED (hrAs))
    {
        (void) visual3->SetOpacity (opacity);
    }

    (void) m_compDevice->Commit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleMessage
//
//  Public WndProc forwarder. Returns true when Dxui owns the
//  message end-to-end (caller returns outResult immediately);
//  returns false to let the caller's WndProc keep handling it.
//  In adopt mode Dxui owns only the STRUCTURAL non-client messages
//  (WM_NCCALCSIZE / WM_NCHITTEST) so the borderless frame + button
//  hit-testing are consistent; NC *mouse* messages (button hover /
//  press) are left to the consumer's WndProc, which owns the legacy
//  caption chrome and its SC_* dispatch. DPI and theme messages do
//  their tree-side propagation without claiming the message so the
//  caller can keep doing its own work (e.g. SetWindowPos in
//  Window::HandleDpiChanged).
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::HandleMessage (UINT msg, WPARAM wp, LPARAM lp, LRESULT & outResult)
{
    bool  isOwned = false;



    DXUI_ASSERT_UI_THREAD();

    outResult = 0;

    switch (msg)
    {
        case WM_NCCALCSIZE:
            outResult = HandleNcCalcSize (wp, lp);
            isOwned   = true;
            break;

        case WM_NCHITTEST:
            outResult = HandleNcHitTest (lp);
            isOwned   = true;
            break;

        case WM_NCMOUSEMOVE:
        case WM_NCMOUSELEAVE:
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONUP:
            // Route caption system-button hover / press / dispatch to the
            // host-owned caption. Owned only when the event lands on a caption
            // button; otherwise the consumer's WndProc keeps the message
            // (caption drag, menu dismiss, ...).
            isOwned = m_caption && m_captionVisible && RouteCaptionNcMouse (msg, wp, lp);
            break;

        // The rest do their tree-side propagation WITHOUT claiming the
        // message, so the caller can still do its own work (e.g. the
        // SetWindowPos in Window::HandleDpiChanged).
        case WM_DPICHANGED:
            HandleDpiChanged (wp, lp);
            break;

        case WM_SIZE:
            HandleSize (wp, lp);
            break;

        case WM_SETTINGCHANGE:
            HandleSettingChange();
            break;

        case WM_THEMECHANGED:
        case WM_DWMCOLORIZATIONCOLORCHANGED:
            HandleThemeChange();
            break;

        default:
            break;
    }

    return isOwned;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTheme
//
//  The theme's typography is attached to the window before the root panel
//  hears of the change, so a layout pass that follows measures in the new
//  face. Without a theme, the window draws in the process default.
//  The process default is set to the theme's typography too.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetTheme (const IDxuiTheme * theme)
{
    DXUI_ASSERT_UI_THREAD();

    m_theme = theme;

    if (theme != nullptr)
    {
        ApplyTypographySpec (theme->GetTypography(), m_typography);
        DxuiTextRenderer::AttachTypography (m_hwnd, &m_typography);

        //  The static measures have no window to find a typography by, and
        //  use the process default: the theme set last, which is the one
        //  theme every window of the app has.
        ApplyTypographySpec (theme->GetTypography(), DxuiTextRenderer::GetDefaultTypography());
    }
    else
    {
        DxuiTextRenderer::AttachTypography (m_hwnd, nullptr);
    }

    m_focusManager.SetTheme (theme);
    if (GetRootPanel() != nullptr)
    {
        GetRootPanel()->OnThemeChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyTypographySpec
//
//  Best-effort: when the face cannot be loaded, the system face is used.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ApplyTypographySpec (const DxuiTypographySpec & spec, DxuiTextRenderer::Typography & typography)
{
    HRESULT  hr      = S_OK;
    bool     hasFace = (spec.bodyFaceBytes != nullptr) && (spec.bodyFaceByteCount > 0);



    DxuiTextRenderer::SetTextGlow               (typography, spec.glowAlpha, spec.glowRadiusEm);
    DxuiTextRenderer::SetMonochromeGlyphsForced (typography, spec.monochromeGlyphs);

    BAIL_OUT_IF (!hasFace, S_OK);

    hr = DxuiTextRenderer::SetBodyFace (typography, spec.bodyFaceBytes, spec.bodyFaceByteCount, spec.bodyFaceScale);
    CHR (hr);

Error:
    if (FAILED (hr) || !hasFace)
    {
        DxuiTextRenderer::ClearBodyFace (typography);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetClient
//
//  Install (or clear) the optional IDxuiHostClient hook so a
//  consumer can receive the Win32 messages the host does not own
//  end-to-end (WM_COMMAND, WM_KEYDOWN, WM_TIMER, ...). The host
//  stores a non-owning pointer; the client must outlive the host
//  or call SetClient(nullptr) before destruction.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetClient (IDxuiHostClient * client)
{
    DXUI_ASSERT_UI_THREAD();

    m_client = client;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDefaultProcForTest
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetDefaultProcForTest (std::function<LRESULT (HWND, UINT, WPARAM, LPARAM)> defaultProc)
{
    DXUI_ASSERT_UI_THREAD();

    m_defaultProcForTest = std::move (defaultProc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTrackMouseEventForTest
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetTrackMouseEventForTest (std::function<BOOL (TRACKMOUSEEVENT *)> trackMouseEvent)
{
    DXUI_ASSERT_UI_THREAD();

    m_trackMouseEventForTest = std::move (trackMouseEvent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetContentPanel
//
//  Replace the root panel with a caller-supplied tree. Lets a
//  consumer install a fully-assembled content panel (a SettingsWindow
//  content tree, ...) as the host's paint / hit-test /
//  focus / accessibility root in one shot. The previous root is
//  destroyed. When the host already owns a real HWND, the new
//  panel's bounds are set from the current client rect so it lays
//  out immediately; in synthetic mode the panel inherits the
//  previous root's bounds.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetContentPanel (std::unique_ptr<DxuiPanel> panel)
{
    HRESULT  hr         = S_OK;
    RECT     bounds     = {};
    bool     liveLayout = false;



    DXUI_ASSERT_UI_THREAD();
    CBRAEx (panel != nullptr, E_INVALIDARG);

    //
    //  Capture the prior root's bounds (synthetic mode) or compute
    //  them from the live client rect (full-ownership mode) before
    //  swapping. Adopt mode without an HWND leaves bounds at zero;
    //  WM_SIZE on the caller's HWND will drive layout later.
    //
    if (m_hwnd != nullptr)
    {
        RECT  clientRectPx = {};

        if (GetClientRect (m_hwnd, &clientRectPx))
        {
            // Lay the root out in PHYSICAL PIXELS (matches widget paint).
            bounds     = clientRectPx;
            liveLayout = true;
        }
    }
    else if (m_root != nullptr)
    {
        bounds = m_root->GetBounds();
    }

    m_root = std::move (panel);

    if (m_root != nullptr)
    {
        if (liveLayout)
        {
            RECT  rootBounds = bounds;

            if (m_params.insetRootBelowCaption && m_caption && m_captionVisible)
            {
                rootBounds.top += m_caption->GetPreferredHeightPx (m_scaler);
            }

            m_root->Layout (rootBounds, m_scaler);
        }
        else
        {
            m_root->SetBounds (bounds);
        }

        if (m_hwnd != nullptr)
        {
            NotifySystemButtonsMaximized (IsZoomed (m_hwnd) != FALSE);
        }
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetContentRootRef
//
//  Point the host's paint / layout / focus / hit-test pump at an
//  externally-owned root panel (DxuiWindow, which IS its own content
//  root). The owned m_root is left intact but shadowed. When an HWND
//  exists the ref is laid out from the current client rect and the
//  focus manager is re-attached to it so keyboard focus + rendering
//  target the live content immediately.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetContentRootRef (DxuiPanel * root)
{
    RECT  clientRectPx = {};



    DXUI_ASSERT_UI_THREAD();

    m_rootRef = root;
    m_focusManager.Attach (GetRootPanel());

    //  The root of a host with no window is laid out at the host's rect, as a
    //  window's root is at its client area.
    if (m_rootRef != nullptr && m_hwnd == nullptr && m_synthetic)
    {
        LayoutSyntheticRoot();
        return;
    }

    if (m_rootRef != nullptr && m_hwnd != nullptr && GetClientRect (m_hwnd, &clientRectPx))
    {
        RECT  rootBounds = clientRectPx;

        if (m_params.insetRootBelowCaption && m_caption && m_captionVisible)
        {
            rootBounds.top += m_caption->GetPreferredHeightPx (m_scaler);
        }

        m_rootRef->Layout (rootBounds, m_scaler);
        NotifySystemButtonsMaximized (IsZoomed (m_hwnd) != FALSE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTimer
//
//  Thin convenience wrapper around `::SetTimer` so consumers don't
//  have to reach for the global symbol. WM_TIMER dispatches to
//  `IDxuiHostClient::OnTimer` (DxuiHwndSource's WndProc already
//  forwards the message). Succeeds iff the timer was scheduled;
//  fails (asserting) when the host has no HWND.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::SetTimer (UINT_PTR timerId, UINT intervalMs)
{
    HRESULT   hr     = S_OK;
    UINT_PTR  result = 0;



    DXUI_ASSERT_UI_THREAD();
    CBRA (m_hwnd != nullptr);

    result = ::SetTimer (m_hwnd, timerId, intervalMs, nullptr);
    CWR (result != 0);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KillTimer
//
//  Thin convenience wrapper around `::KillTimer`. Succeeds iff the
//  timer was found and canceled; fails (asserting) when the host
//  has no HWND.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::KillTimer (UINT_PTR timerId)
{
    HRESULT  hr     = S_OK;
    BOOL     result = FALSE;



    DXUI_ASSERT_UI_THREAD();
    CBRA (m_hwnd != nullptr);

    result = ::KillTimer (m_hwnd, timerId);
    CWR (result);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BeginModalKeepAlive
//
//  Public arming of the same keep-alive tick WM_ENTERSIZEMOVE uses. A
//  client about to run a MODAL dialog loop on this thread (the disk MRU
//  picker, a file-open dialog) arms it so OnModalLoopTick keeps chrome
//  animation, the printer preview, and its paced audio running while the
//  dialog's own GetMessage loop owns the thread -- that loop's nullptr
//  filter dispatches this window's WM_TIMER even while the owner is
//  disabled for input (EnableWindow blocks input, not timers or paints).
//
//  Also ticks once immediately, so the first animation frame lands
//  before the dialog's first paint rather than one timer period later.
//  No-ops without an HWND (synthetic / adopt-without-HWND test modes).
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::BeginModalKeepAlive()
{
    DXUI_ASSERT_UI_THREAD();

    m_modalKeepAliveDepth++;
    UpdateKeepAliveTimer();

    if (m_client != nullptr)
    {
        m_client->OnModalLoopTick();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ArmMoveKeepAlive
//
//  Arms the timer alone, its first tick a timer period away.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ArmMoveKeepAlive()
{
    DXUI_ASSERT_UI_THREAD();

    m_isMoveKeepAliveArmed = true;
    UpdateKeepAliveTimer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisarmMoveKeepAlive
//
//  A modal dialog's keep-alive isn't disarmed by the end of a move.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::DisarmMoveKeepAlive()
{
    DXUI_ASSERT_UI_THREAD();

    m_isMoveKeepAliveArmed = false;
    UpdateKeepAliveTimer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndModalKeepAlive
//
//  Disarms the keep-alive tick armed by BeginModalKeepAlive once the
//  modal dialog loop has returned; RunMessageLoop resumes driving frames.
//  Inside another Begin and End, the tick goes on.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::EndModalKeepAlive()
{
    DXUI_ASSERT_UI_THREAD();

    m_modalKeepAliveDepth = std::max (m_modalKeepAliveDepth - 1, 0);
    UpdateKeepAliveTimer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateKeepAliveTimer
//
//  The timer runs while a modal dialog or a move needs it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::UpdateKeepAliveTimer()
{
    if (m_hwnd == nullptr)
    {
        return;
    }

    if (IsModalKeepAliveArmed())
    {
        ::SetTimer (m_hwnd, s_kModalLoopTimerId, USER_TIMER_MINIMUM, nullptr);
    }
    else
    {
        ::KillTimer (m_hwnd, s_kModalLoopTimerId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateDevice
//
//  D3D11 device with BGRA support (R2, a Direct2D interop requirement).
//  Doesn't assert, since creating a device can fail while a driver is being
//  replaced. EnsureDevice calls RecoverDevice again later.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::CreateDevice (ComPtr<ID3D11Device> & outDevice, ComPtr<ID3D11DeviceContext> & outContext)
{
    HRESULT            hr              = S_OK;
    UINT               createFlags     = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL  featureLevels[] =
    {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
    };
    D3D_FEATURE_LEVEL  obtainedLevel   = D3D_FEATURE_LEVEL_11_0;



#if defined(_DEBUG)
    createFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    hr = D3D11CreateDevice (nullptr,
                            D3D_DRIVER_TYPE_HARDWARE,
                            nullptr,
                            createFlags,
                            featureLevels,
                            (UINT) _countof (featureLevels),
                            D3D11_SDK_VERSION,
                            outDevice.GetAddressOf(),
                            &obtainedLevel,
                            outContext.GetAddressOf());

#if defined(_DEBUG)
    // If the debug runtime is missing (clean Windows install without the
    // Graphics Tools optional feature), retry without the debug flag.
    if (FAILED (hr))
    {
        createFlags &= ~D3D11_CREATE_DEVICE_DEBUG;
        hr = D3D11CreateDevice (nullptr,
                                D3D_DRIVER_TYPE_HARDWARE,
                                nullptr,
                                createFlags,
                                featureLevels,
                                (UINT) _countof (featureLevels),
                                D3D11_SDK_VERSION,
                                outDevice.GetAddressOf(),
                                &obtainedLevel,
                                outContext.GetAddressOf());
    }
#endif

    CHR (hr);

#if defined(_DEBUG)
    // Wire the D3D11 + DXGI InfoQueues so the debug layer DebugBreak()s
    // on the exact call that violates a rule rather than letting the
    // violation propagate into a later AV / DEVICE_REMOVED. We break on
    // WARNING too: the DEVICE_REMOVAL_PROCESS_POSSIBLY_AT_FAULT
    // diagnostic (and the upstream violation that triggers it) is often
    // emitted at WARNING severity.
    {
        ComPtr<ID3D11InfoQueue>  d3dInfoQueue;
        HRESULT                  hrD3dInfo = outDevice.As (&d3dInfoQueue);


        if (SUCCEEDED (hrD3dInfo) && d3dInfoQueue)
        {
            d3dInfoQueue->SetBreakOnSeverity (D3D11_MESSAGE_SEVERITY_CORRUPTION, TRUE);
            d3dInfoQueue->SetBreakOnSeverity (D3D11_MESSAGE_SEVERITY_ERROR,      TRUE);
            d3dInfoQueue->SetBreakOnSeverity (D3D11_MESSAGE_SEVERITY_WARNING,    TRUE);
        }
    }

    // DXGI keeps its own InfoQueue covering swap-chain / Present /
    // ResizeBuffers diagnostics that don't surface through D3D11's
    // queue. Resolve via the optional dxgidebug.dll entry point so we
    // degrade gracefully on SKUs without the Graphics Tools feature.
    {
        HMODULE  dxgiDebug = LoadLibraryW (L"dxgidebug.dll");


        if (dxgiDebug != nullptr)
        {
            using PFN_DXGIGetDebugInterface = HRESULT (WINAPI *) (REFIID, void **);
            auto  pfnGet = reinterpret_cast<PFN_DXGIGetDebugInterface> (GetProcAddress (dxgiDebug, "DXGIGetDebugInterface"));

            if (pfnGet != nullptr)
            {
                ComPtr<IDXGIInfoQueue>  dxgiInfoQueue;
                HRESULT                 hrDxgiInfo = pfnGet (IID_PPV_ARGS (dxgiInfoQueue.GetAddressOf()));

                if (SUCCEEDED (hrDxgiInfo) && dxgiInfoQueue)
                {
                    dxgiInfoQueue->SetBreakOnSeverity (DXGI_DEBUG_ALL, DXGI_INFO_QUEUE_MESSAGE_SEVERITY_CORRUPTION, TRUE);
                    dxgiInfoQueue->SetBreakOnSeverity (DXGI_DEBUG_ALL, DXGI_INFO_QUEUE_MESSAGE_SEVERITY_ERROR,      TRUE);
                    dxgiInfoQueue->SetBreakOnSeverity (DXGI_DEBUG_ALL, DXGI_INFO_QUEUE_MESSAGE_SEVERITY_WARNING,    TRUE);
                }
            }
        }
    }
#endif

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateSwapChain
//
//  DXGI 1.2 flip-discard swap chain bound to the host HWND. A size of zero
//  is the window's client size.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::CreateSwapChain (SIZE sizePx)
{
    HRESULT                hr          = S_OK;
    ComPtr<IDXGIDevice>    dxgiDevice;
    ComPtr<IDXGIAdapter>   dxgiAdapter;
    ComPtr<IDXGIFactory2>  dxgiFactory;
    DXGI_SWAP_CHAIN_DESC1  scd         = {};
    RECT                   clientRect  = {};



    hr = m_device.As (&dxgiDevice);
    CHRA (hr);

    hr = dxgiDevice->GetAdapter (dxgiAdapter.GetAddressOf());
    CHRA (hr);

    hr = dxgiAdapter->GetParent (IID_PPV_ARGS (dxgiFactory.GetAddressOf()));
    CHRA (hr);

    scd.Width            = (UINT) sizePx.cx;
    scd.Height           = (UINT) sizePx.cy;
    scd.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount      = 2;
    scd.Scaling          = DXGI_SCALING_STRETCH;
    scd.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scd.Flags            = m_params.paceFrames ? (UINT) DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0u;
    m_swapChainFlags     = scd.Flags;

    if (m_params.composited || m_params.drawOverBackdrop)
    {
        ComPtr<IDCompositionDesktopDevice>  desktopDevice;
        ComPtr<IDCompositionVisual2>        compVisual2;

        // Composition swap chains require explicit non-zero dimensions
        // (unlike CreateSwapChainForHwnd, which auto-sizes from the HWND
        // when passed 0). Seed from the current client area; HandleSize
        // resizes it thereafter. Premultiplied alpha lets the desktop
        // compositor blend the frame over the windows behind it.
        if (scd.Width == 0 || scd.Height == 0)
        {
            GetClientRect (m_hwnd, &clientRect);
            scd.Width  = (UINT) std::max<LONG> (1, clientRect.right  - clientRect.left);
            scd.Height = (UINT) std::max<LONG> (1, clientRect.bottom - clientRect.top);
        }

        scd.Scaling    = DXGI_SCALING_STRETCH;
        scd.AlphaMode  = DXGI_ALPHA_MODE_PREMULTIPLIED;

        hr = dxgiFactory->CreateSwapChainForComposition (m_device.Get(),
                                                         &scd,
                                                         nullptr,
                                                         m_swapChain.GetAddressOf());
        CHRA (hr);

        // Create a v2 (desktop) DirectComposition device rather than the v1
        // DCompositionCreateDevice: only a v2+ device produces IDCompositionVisual2
        // visuals, and SetComposedOpacity's per-visual opacity effect (an
        // IDCompositionEffectGroup fed through IDCompositionVisual2::SetEffect)
        // needs one. A v1 visual has no SetEffect, so the live-preview fade would
        // silently no-op. The concrete object still exposes the v1 IDCompositionDevice
        // interface (Commit + CreateTargetForHwnd) and QIs to IDCompositionDevice3.

        hr = DCompositionCreateDevice2 (dxgiDevice.Get(),
                                        IID_PPV_ARGS (desktopDevice.GetAddressOf()));
        CHRA (hr);

        hr = desktopDevice.As (&m_compDevice);
        CHRA (hr);

        //  Behind the window's children, so a child window a host places over
        //  the content, such as a file's preview from another program, is
        //  drawn on top of it.
        hr = desktopDevice->CreateTargetForHwnd (m_hwnd, FALSE, m_compTarget.GetAddressOf());
        CHRA (hr);

        hr = desktopDevice->CreateVisual (compVisual2.GetAddressOf());
        CHRA (hr);

        hr = compVisual2.As (&m_compVisual);
        CHRA (hr);

        hr = m_compVisual->SetContent (m_swapChain.Get());
        CHRA (hr);

        hr = m_compTarget->SetRoot (m_compVisual.Get());
        CHRA (hr);

        hr = m_compDevice->Commit();
        CHRA (hr);
    }
    else
    {
        scd.AlphaMode  = DXGI_ALPHA_MODE_IGNORE;

        // DXGI_SCALING_NONE (top-left anchored, no stretch) rather than the
        // STRETCH default: with the flip model, STRETCH makes DXGI scale the
        // one-frame-stale back buffer to the new window size on every WM_SIZE
        // step of a live edge-drag, which reads as the client area jittering.
        // NONE keeps the content pinned to the origin; paired with the
        // synchronous redraw in HandleSize the freshly exposed edge is filled
        // the same frame, so the resize stays steady. (Composition swap chains
        // only accept STRETCH, so this is the HWND path only.)
        scd.Scaling    = DXGI_SCALING_NONE;

        hr = dxgiFactory->CreateSwapChainForHwnd (m_device.Get(),
                                                  m_hwnd,
                                                  &scd,
                                                  nullptr,
                                                  nullptr,
                                                  m_swapChain.GetAddressOf());
        CHRA (hr);

        // DXGI installs its own Alt+Enter handler on an HWND swap chain's
        // window: a physical Alt+Enter gets double-handled -- DXGI restyles
        // and resizes the window to frameless full-monitor on its own, racing
        // the app's borderless-fullscreen toggle, which then finds a window
        // state it never created. The app owns its fullscreen transition;
        // tell DXGI to keep its hands off the keyboard.
        hr = dxgiFactory->MakeWindowAssociation (m_hwnd, DXGI_MWA_NO_ALT_ENTER);
        CHRA (hr);
    }

    hr = CreateFrameWait();
    CHRA (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateFrameWait
//
//  With CreateParams::paceFrames, one frame queued at most, and the handle
//  WaitForFrameSlot waits on for it to leave the queue.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::CreateFrameWait()
{
    HRESULT                  hr         = S_OK;
    ComPtr<IDXGISwapChain2>  swapChain2;



    BAIL_OUT_IF (!m_params.paceFrames || m_swapChain == nullptr, S_OK);

    hr = m_swapChain.As (&swapChain2);
    CHRA (hr);

    hr = swapChain2->SetMaximumFrameLatency (1);
    CHRA (hr);

    m_frameWait = swapChain2->GetFrameLatencyWaitableObject();
    CBRA (m_frameWait != nullptr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WaitForFrameSlot
//
//  Holds a paint until the frame before it has left the queue, so it draws
//  just after a vsync, as every frame then does, and is seen two vsyncs
//  later. Bounded, so a frame the compositor does not take, as for a window
//  on no display, costs a paint no more than a few frames.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::WaitForFrameSlot()
{
    DWORD  waited = WAIT_OBJECT_0;



    if (m_frameWait == nullptr)
    {
        return;
    }

    waited = WaitForSingleObjectEx (m_frameWait, s_kFrameWaitMs, FALSE);
    IGNORE_RETURN_VALUE (waited, WAIT_OBJECT_0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateRenderResources
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::CreateRenderResources()
{
    HRESULT  hr  = S_OK;



    m_painter      = std::make_unique<DxuiPainter>();
    m_textRenderer = std::make_unique<DxuiTextRenderer>();

    // The window's text is drawn in its theme's typography, or the nearest
    // owner's.
    m_textRenderer->SetTypographyWindow (m_hwnd);

    hr = m_painter->Initialize (m_device.Get(), m_context.Get());
    CHRA (hr);

    hr = m_textRenderer->Initialize (m_device.Get());
    CHRA (hr);

    hr = CreateBackBufferRtv();
    CHRA (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseRenderResources
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ReleaseRenderResources()
{
    ReleaseBackBufferRtv();

    if (m_textRenderer != nullptr)
    {
        m_textRenderer->Shutdown();
        m_textRenderer.reset();
    }

    if (m_painter != nullptr)
    {
        m_painter->Shutdown();
        m_painter.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateBackBufferRtv
//
//  Acquires buffer 0 from the swap chain, creates a render-target
//  view on it, and sets a viewport covering the full back buffer.
//  Called from CreateRenderResources after the swap chain is built
//  and from HandleSize after every ResizeBuffers.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::CreateBackBufferRtv()
{
    HRESULT                   hr           = S_OK;
    DXGI_SWAP_CHAIN_DESC1     scd          = {};
    D3D11_VIEWPORT            vp           = {};
    ComPtr<ID3D11Texture2D>   backBuffer;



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

    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width    = (float) scd.Width;
    vp.Height   = (float) scd.Height;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports (1, &vp);

    // Rebind the Direct2D target bitmap (used by DxuiTextRenderer) to whichever
    // surface is live: the offscreen content texture when this window is on the
    // compose path, or the new back-buffer surface otherwise. Routed through the
    // base's BindTextTarget so the text-target binding state stays tracked
    // across resizes. No-op if the text renderer hasn't been Initialized yet
    // (e.g. mid-tear-down).
    hr = BindTextTarget (HasComposeHook() || HasTopLayerHook());
    CHRA (hr);

Error:

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBackBufferSurface
//
//  DxuiRenderTarget surface contract: the swap-chain back buffer as an
//  IDXGISurface, so the base can bind the Direct2D text target to it. Returns
//  null before the swap chain exists.
//
////////////////////////////////////////////////////////////////////////////////

ComPtr<IDXGISurface> DxuiHwndSource::GetBackBufferSurface() const
{
    ComPtr<ID3D11Texture2D>  backBuffer;
    ComPtr<IDXGISurface>     surface;
    HRESULT                  hrBuffer = S_OK;
    HRESULT                  hrAs     = S_OK;



    // Seeded as failures so "no swap chain" needs no separate branch: nothing
    // runs, nothing succeeds, and the null surface below is the documented
    // "not ready yet" answer.
    hrBuffer = E_FAIL;
    hrAs     = E_FAIL;

    if (m_swapChain != nullptr)
    {
        hrBuffer = m_swapChain->GetBuffer (0, IID_PPV_ARGS (backBuffer.GetAddressOf()));
    }

    if (SUCCEEDED (hrBuffer))
    {
        hrAs = backBuffer.As (&surface);
    }

    if (FAILED (hrAs))
    {
        surface.Reset();
    }

    return surface;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseBackBufferRtv
//
//  Drops the back-buffer RTV. Must be called before ResizeBuffers so
//  the back-buffer reference count drops to zero and the resize can
//  succeed. Idempotent.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ReleaseBackBufferRtv()
{
    if (m_textRenderer != nullptr)
    {
        m_textRenderer->UnbindBackBuffer();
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
//  GetBackBufferSizePx
//
//  DxuiRenderTarget surface contract: the back buffer's pixel size, read
//  from the swap-chain description. Returns {0,0} before the swap chain
//  exists so RenderFrame no-ops.
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiHwndSource::GetBackBufferSizePx() const
{
    DXGI_SWAP_CHAIN_DESC1  scd    = {};
    HRESULT                hrDesc = E_FAIL;



    if (m_swapChain != nullptr)
    {
        hrDesc = m_swapChain->GetDesc1 (&scd);
    }

    return FAILED (hrDesc) ? SIZE{ 0, 0 }
                           : SIZE{ (LONG) scd.Width, (LONG) scd.Height };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintContent
//
//  DxuiRenderTarget surface contract: walk the root panel tree, the
//  host-owned caption, and any client modal overlay onto `target`. The base
//  RenderFrame has already cleared the target and run the before-present hook
//  (e.g. the Apple ][ framebuffer via D3DRenderer::UploadAndComposite); it
//  runs the after-paint hook and Presents afterwards. Split out of the old
//  PaintPump so the clear/present orchestration lives in DxuiRenderTarget.
//
//  Bails cleanly if the painter / text renderer / root are missing, and never
//  leaves the painter / text renderer mid-frame after an early CHRA bail.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::PaintContent (ID3D11RenderTargetView * target, int widthPx, int heightPx, const IDxuiTheme & theme)
{
    HRESULT  hr           = S_OK;
    bool     painterBegun = false;
    bool     textBegun    = false;
    bool     canPaint     = false;



    DXUI_ASSERT_UI_THREAD();

    canPaint = GetRootPanel() != nullptr && m_painter != nullptr && m_textRenderer != nullptr;

    BAIL_OUT_IF (!canPaint, S_OK);

    // Walk the panel tree. Painter buffers geometry between Begin / End; the
    // text renderer RECORDS its Direct2D between BeginDrawDeferred and
    // EndDrawDeferred, which replays it. The D2D bitmap is bound once per
    // back-buffer lifetime by CreateBackBufferRtv.
    //
    // THE TEXT PASS IS RECORDED BECAUSE THE TWO PASSES INTERLEAVE. One tree
    // walk emits both, so D2D text is recorded while the painter is still
    // buffering the fills that belong UNDERNEATH it, and the order only comes
    // out right because the painter flushes first. Drawing straight at the
    // back buffer made that a bet on Direct2D holding its whole batch until
    // EndDraw, which it never promised: past a few hundred draws it flushes on
    // its own, and everything recorded before the flush landed on the back
    // buffer early -- where the painter's fills, arriving after, covered it.
    // The menu bar, first to paint and sitting on a filled strip, disappeared;
    // the toolbar a few rows below it survived, which is what made this look
    // like a text problem rather than an ordering one.
    //
    // A command list holds no pixels, so an early flush has nothing to land
    // on; the recording replays once, after the fills. A private BITMAP fixes
    // the ordering too and pays a full-screen clear and a full-screen blit
    // every frame for it, which is the window-area cost GH #131 is about.
    // Recording pays neither.
    //
    // A control that has to cover text drawn earlier in the pass calls
    // IDxuiPainter::FlushLayer, which draws the queued fills and then calls
    // this flush to replay the text drawn so far.
    m_painter->SetTextFlush ([this]() { return m_textRenderer->FlushDeferred(); });

    hr = m_painter->Begin (widthPx, heightPx, target);
    CHRA (hr);
    painterBegun = true;

    hr = m_textRenderer->BeginDrawDeferred();
    CHRA (hr);
    textBegun = true;

    GetRootPanel()->Paint (*m_painter, *m_textRenderer, theme);

    // Host-owned caption paints last so it overlays the top strip (the
    // before-present hook fills the whole back buffer, the chrome bands paint
    // over it, and the caption sits on top).
    if (m_caption && m_captionVisible)
    {
        m_caption->Paint (*m_painter, *m_textRenderer, theme);
    }

    // Flush the page: painter (D3D control fills) FIRST, then the text (D2D
    // glyphs / labels) so the foreground composites on top of the fills --
    // matching the proven UiShell::Render order.
    hr = m_painter->End (target);
    painterBegun = false;
    CHRA (hr);

    hr = m_textRenderer->EndDrawDeferred();
    textBegun = false;
    CHRA (hr);

    // A non-modal top layer (a docked pane slid out over the others) gets a
    // flush of its own for the same reason the modal overlay below does: its
    // fills must cover the page's text.
    if (m_topLayerActiveHook && m_topLayerActiveHook() && m_topLayerPaintHook)
    {
        hr = PaintLayer (target, widthPx, heightPx, theme, m_topLayerPaintHook);
        CHRA (hr);
    }

    // What a drag shows -- a dock site's drop preview and guides -- lies over
    // everything beneath it, a pane's pictures included, which the page's
    // text pass draws after every one of its fills.
    if (m_dragLayerActiveHook && m_dragLayerActiveHook() && m_dragLayerPaintHook)
    {
        hr = PaintLayer (target, widthPx, heightPx, theme, m_dragLayerPaintHook);
        CHRA (hr);
    }

    // A client modal overlay (e.g. the Settings color picker) paints as a
    // SEPARATE top layer with its OWN fill+text flush, so its dialog fill
    // covers the page's already-committed text and its own labels sit on top
    // of that. (Painting it into the page's batch would leave page text --
    // flushed last of all -- bleeding through the dialog.)
    if (m_overlayActiveHook && m_overlayActiveHook() && m_overlayPaintHook)
    {
        hr = PaintLayer (target, widthPx, heightPx, theme, m_overlayPaintHook);
        CHRA (hr);
    }

Error:
    // Make sure the painter / text renderer don't stay mid-frame after an
    // early CHRA bail-out; the next paint pass would otherwise see them in an
    // inconsistent state.
    if (textBegun)
    {
        // Replayed rather than simply ended, so the bail-out still leaves the
        // D2D target pointed back at the back buffer instead of at a list.
        (void) m_textRenderer->EndDrawDeferred();
    }

    if (painterBegun)
    {
        (void) m_painter->End (target);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintLayer
//
//  One layer over what is already on `target`, flushed on its own: the
//  painter's fills first, then the recorded text and pictures. Its fills
//  therefore cover the text and pictures of every flush before it, which no
//  fill in those flushes could. Like PaintContent, it never leaves the
//  painter or the text renderer mid-frame after a failure.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::PaintLayer (
    ID3D11RenderTargetView  * target,
    int                       widthPx,
    int                       heightPx,
    const IDxuiTheme        & theme,
    const LayerPaintFn      & paint)
{
    HRESULT  hr           = S_OK;
    bool     painterBegun = false;
    bool     textBegun    = false;



    hr = m_painter->Begin (widthPx, heightPx, target);
    CHRA (hr);
    painterBegun = true;

    hr = m_textRenderer->BeginDrawDeferred();
    CHRA (hr);
    textBegun = true;

    paint (*m_painter, *m_textRenderer, theme);

    hr = m_painter->End (target);
    painterBegun = false;
    CHRA (hr);

    hr = m_textRenderer->EndDrawDeferred();
    textBegun = false;
    CHRA (hr);

Error:
    if (textBegun)
    {
        (void) m_textRenderer->EndDrawDeferred();
    }

    if (painterBegun)
    {
        (void) m_painter->End (target);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteFrameStats
//
//  With the window trace on, every two seconds a line with the frames
//  presented, the time between them, and the time from an input to the
//  present after it, each as an average and the most.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::NoteFrameStats (long long nowQpc, long long frequency)
{
    constexpr double  kReportSeconds = 2.0;
    double            toMs           = (frequency > 0) ? 1000.0 / (double) frequency : 0.0;
    double            frameMs        = (m_lastPresentQpc != 0) ? (double) (nowQpc - m_lastPresentQpc) * toMs : 0.0;
    double            inputMs        = (m_inputQpc != 0) ? (double) (nowQpc - m_inputQpc) * toMs : 0.0;
    wchar_t           title[64]      = {};
    char              name[192]      = {};



    if (!WindowTrace::IsOn() || frequency <= 0)
    {
        return;
    }

    m_statsFromQpc = (m_statsFromQpc == 0) ? nowQpc : m_statsFromQpc;

    if (frameMs > 0.0)
    {
        m_statsFrames++;
        m_statsFrameSumMs += frameMs;
        m_statsFrameMaxMs  = std::max (m_statsFrameMaxMs, frameMs);
    }

    if (m_inputQpc != 0)
    {
        m_statsInputs++;
        m_statsInputSumMs += inputMs;
        m_statsInputMaxMs  = std::max (m_statsInputMaxMs, inputMs);
        m_inputQpc         = 0;
    }

    if ((double) (nowQpc - m_statsFromQpc) * toMs / 1000.0 < kReportSeconds || m_statsFrames == 0)
    {
        return;
    }

    if (m_hwnd != nullptr)
    {
        GetWindowTextW (m_hwnd, title, (int) std::size (title));
        (void) WideCharToMultiByte (CP_UTF8, 0, title, -1, name, (int) std::size (name), nullptr, nullptr);
    }

    WindowTrace::Log ("frame.stats", "window",
                      std::format ("{} frames, between {:.1f} ms avg {:.1f} max, input to present {:.1f} ms avg {:.1f} max over {}, {}",
                                   m_statsFrames, m_statsFrameSumMs / (double) m_statsFrames, m_statsFrameMaxMs,
                                   (m_statsInputs > 0) ? m_statsInputSumMs / (double) m_statsInputs : 0.0, m_statsInputMaxMs, m_statsInputs,
                                   name));

    m_statsFromQpc    = nowQpc;
    m_statsFrames     = 0;
    m_statsFrameSumMs = 0.0;
    m_statsFrameMaxMs = 0.0;
    m_statsInputs     = 0;
    m_statsInputSumMs = 0.0;
    m_statsInputMaxMs = 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PresentFrame
//
//  DxuiRenderTarget surface contract: present the swap chain, then commit the
//  DirectComposition device (composited-transparent mode drives the swap chain
//  through a DComp visual, so the desktop compositor only picks up the new
//  frame after a Commit).
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::PresentFrame()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (m_swapChain == nullptr, S_OK);

    hr = m_swapChain->Present (m_params.presentSyncInterval, 0);
    NoteDeviceResult (hr);
    CHRA (hr);

    // The frame reached the screen, so it counts. Measured here rather
    // than around the paint because a paint the shell skipped is not a
    // dropped frame, and a present that blocked on vsync is the interval
    // the user actually saw.
    {
        LARGE_INTEGER   now  = {};
        LARGE_INTEGER   freq = {};

        QueryPerformanceCounter   (&now);
        QueryPerformanceFrequency (&freq);

        if (m_lastPresentQpc != 0 && freq.QuadPart > 0)
        {
            m_frameRate.Tick ((float) ((double) (now.QuadPart - m_lastPresentQpc)
                                       / (double) freq.QuadPart));
        }

        NoteFrameStats (now.QuadPart, freq.QuadPart);
        m_lastPresentQpc = now.QuadPart;
    }

    if (m_compDevice)
    {
        hr = m_compDevice->Commit();
        CHRA (hr);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintPump
//
//  WM_PAINT body for full-ownership mode. Delegates the frame orchestration to
//  DxuiRenderTarget::RenderFrame (clear -> before-present hook -> PaintContent
//  -> after-paint / compose -> PresentFrame), which bails cleanly if the
//  painter / text renderer / RTV / swap chain are missing. A window that paces
//  its frames first waits for the last one to leave the queue.
//  A minimized window isn't painted: its root is laid out at no width.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::PaintPump()
{
    DXUI_ASSERT_UI_THREAD();

    if (m_hwnd != nullptr && IsIconic (m_hwnd))
    {
        return;
    }

    if (EnsureDevice())
    {
        WaitForFrameSlot();
        RenderFrame (m_theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintTopLayer
//
//  Nothing is drawn for a minimized window, or one with a paint pending,
//  whose content is about to change.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::PaintTopLayer()
{
    bool  isDrawn = false;



    DXUI_ASSERT_UI_THREAD();

    if (m_hwnd != nullptr && !IsIconic (m_hwnd) && GetUpdateRect (m_hwnd, nullptr, FALSE) == FALSE && EnsureDevice())
    {
        WaitForFrameSlot();
        isDrawn = RenderTopLayer();
    }

    return isDrawn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyDwmConfiguration
//
//  Drives the four DxuiDwm helpers off the CreateParams. Called once
//  by Create(), and again by HandleThemeChange() when Windows fires
//  WM_SETTINGCHANGE / WM_THEMECHANGED / WM_DWMCOLORIZATIONCOLORCHANGED.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ApplyDwmConfiguration()
{
    bool  wantMica = false;



    if (m_hwnd == nullptr)
    {
        return;
    }

    wantMica = (m_params.backdrop == DxuiHwndSourceBackdrop::Mica || m_params.backdrop == DxuiHwndSourceBackdrop::MicaAlt);

    // Extend the frame first — Mica is invisible without it, and the
    // OS drop-shadow also depends on this even when backdrop is None.
    DxuiDwm::ExtendFrameIntoClientArea (m_hwnd, m_params.drawOverBackdrop ? -1 : s_kExtendFrameInsetPx);
    DxuiDwm::ApplyRoundedCorners       (m_hwnd, m_params.roundedCorners);
    DxuiDwm::ApplyMicaBackdrop         (m_hwnd, wantMica, m_params.backdrop == DxuiHwndSourceBackdrop::MicaAlt);
    DxuiDwm::ApplyImmersiveDarkMode    (m_hwnd, m_params.darkMode);

#ifdef _DEBUG
    m_dwmSeam.extendFrameApplied    = true;
    m_dwmSeam.roundedCornersApplied = m_params.roundedCorners;
    m_dwmSeam.micaBackdropApplied   = wantMica;
    m_dwmSeam.darkModeApplied       = m_params.darkMode;
    m_dwmSeam.backdropRequested     = m_params.backdrop;
    m_dwmSeam.roundedRequested      = m_params.roundedCorners;
    m_dwmSeam.darkRequested         = m_params.darkMode;
#endif
}





////////////////////////////////////////////////////////////////////////////////
//
//  FromHwnd
//
//  Trusted only for a window whose procedure is this class's, since another
//  class may keep something else in its user data.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHwndSource * DxuiHwndSource::FromHwnd (HWND hwnd)
{
    if (hwnd == nullptr || (WNDPROC) GetWindowLongPtr (hwnd, GWLP_WNDPROC) != &DxuiHwndSource::s_WndProcThunk)
    {
        return nullptr;
    }

    return reinterpret_cast<DxuiHwndSource *> (GetWindowLongPtr (hwnd, GWLP_USERDATA));
}





////////////////////////////////////////////////////////////////////////////////
//
//  s_WndProcThunk
//
//  Forwards Win32 messages to the per-instance WndProc. Stashes
//  `this` in GWLP_USERDATA on WM_NCCREATE — same pattern as Casso's
//  legacy Window class.
//
////////////////////////////////////////////////////////////////////////////////

LRESULT CALLBACK DxuiHwndSource::s_WndProcThunk (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    DxuiHwndSource *  pThis = nullptr;
    CREATESTRUCTW  *  pcs   = nullptr;



    if (msg == WM_NCCREATE)
    {
        pcs   = reinterpret_cast<CREATESTRUCTW *> (lp);
        pThis = static_cast<DxuiHwndSource *> (pcs->lpCreateParams);
        SetWindowLongPtr (hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (pThis));
        if (pThis != nullptr)
        {
            pThis->m_hwnd = hwnd;

            //  A theme set before the window existed has its typography
            //  attached now, before anything is measured.
            if (pThis->m_theme != nullptr)
            {
                DxuiTextRenderer::AttachTypography (hwnd, &pThis->m_typography);
            }
        }
    }
    else
    {
        pThis = reinterpret_cast<DxuiHwndSource *> (GetWindowLongPtr (hwnd, GWLP_USERDATA));
    }

    return (pThis == nullptr) ? DefWindowProc (hwnd, msg, wp, lp)
                              : pThis->WndProc (msg, wp, lp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WndProc
//
//  Per-instance message router. Handles the NC family in full and
//  forwards everything else to DefWindowProc. Painting and input
//  routing wire up in later phases once the consumer ships its
//  paint pump on top of this primitive.
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiHwndSource::WndProc (UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT  result    = 0;
    bool     isHandled = false;



    DXUI_ASSERT_UI_THREAD();

    //  The first input since the last present starts a latency measure.
    if (m_inputQpc == 0 && (msg == WM_KEYDOWN || msg == WM_CHAR || msg == WM_LBUTTONDOWN || msg == WM_MOUSEMOVE || msg == WM_MOUSEWHEEL) && WindowTrace::IsOn())
    {
        LARGE_INTEGER  now = {};

        QueryPerformanceCounter (&now);
        m_inputQpc = now.QuadPart;
    }

    isHandled = DispatchHostMessage (msg, wp, lp, result);

    if (!isHandled && m_client != nullptr)
    {
        isHandled = DispatchClientMessage (msg, wp, lp, result);
    }

    if (!isHandled)
    {
        result = DefaultProc (msg, wp, lp);
    }


    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::IsClaimed
//
//  The "did the client take it, and does the frame need repainting" half of
//  every forwarded message. Returning false means the caller should keep
//  looking (host handler, then DefaultProc).
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::IsClaimed (DxuiMessageResult clientResult, RepaintOnClaim repaint)
{
    bool  isHandled = (clientResult == DxuiMessageResult::Handled);
    bool  wantPaint = false;



    wantPaint = isHandled &&
                (repaint == RepaintOnClaim::Yes ||
                 (repaint == RepaintOnClaim::IfNotSuppressed && !m_suppressInputInvalidate));

    if (wantPaint)
    {
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::IsSessionBlocked
//
//  The reason is replaced at each query, so one from an earlier sign-out the
//  user canceled is never displayed again.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::IsSessionBlocked()
{
    std::wstring  reason = m_client->GetSessionBlockReason();



    SetSessionBlock (nullptr);

    if (!reason.empty())
    {
        SetSessionBlock (reason.c_str());
    }

    return !reason.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::SetSessionBlock
//
//  Null removes the reason. With no reason created, Windows lists the app
//  with no text, so a failure isn't reported.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetSessionBlock (LPCWSTR reason)
{
    BOOL  isSet = FALSE;



    if (reason == nullptr && !m_isSessionBlocked)
    {
        return;
    }

    m_isSessionBlocked = reason != nullptr;

    if (m_setSessionBlockForTest)
    {
        m_setSessionBlockForTest (reason);
        return;
    }

    isSet = (reason != nullptr) ? ShutdownBlockReasonCreate (m_hwnd, reason) : ShutdownBlockReasonDestroy (m_hwnd);
    IGNORE_RETURN_VALUE (isSet, TRUE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::DispatchHostMessage
//
//  Messages the host owns outright, or must act on before the client sees
//  them. Everything here either answers the message itself or does its own
//  bookkeeping and reports "not handled" so the client and DefaultProc still
//  get a turn.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::DispatchHostMessage (UINT msg, WPARAM wp, LPARAM lp, LRESULT & result)
{
    bool               isHandled  = true;
    LRESULT            hostHt     = 0;
    DxuiMessageResult  sizeResult = DxuiMessageResult::NotHandled;
    // Only meaningful for the NC mouse arms; the other messages do not carry a
    // screen point in lp and simply never read it.
    POINT              ptScreen   = { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) };



    switch (msg)
    {
        case WM_NCCALCSIZE:
            result = HandleNcCalcSize (wp, lp);
            break;

        case WM_NCHITTEST:
            // Framework classification (resize edges + delegate + panel-tree
            // walk) wins for chrome hits; HTCLIENT / HTNOWHERE outcomes fall
            // through to the client hook so a consumer can reclassify what the
            // framework treats as plain client area.
            hostHt = HandleNcHitTest (lp);

            if (hostHt != HTCLIENT && hostHt != HTNOWHERE)
            {
                result = hostHt;
            }
            else if (m_client != nullptr)
            {
                result = m_client->OnNcHitTest (m_hwnd, msg, wp, lp);
            }
            else
            {
                result = hostHt;
            }

            break;

        // The four NC mouse messages offer the client first refusal and
        // otherwise run the host's own caption / system-button routing.
        case WM_NCMOUSEMOVE:
            result = IsClaimed (m_client != nullptr
                                  ? m_client->OnNcMouseMove ((LRESULT) wp, ptScreen.x, ptScreen.y)
                                  : DxuiMessageResult::NotHandled,
                                RepaintOnClaim::No)
                         ? 0
                         : HandleNcMouse (msg, wp, lp);
            break;

        case WM_NCMOUSELEAVE:
            result = IsClaimed (m_client != nullptr ? m_client->OnNcMouseLeave()
                                                  : DxuiMessageResult::NotHandled,
                                RepaintOnClaim::No)
                         ? 0
                         : HandleNcMouse (msg, wp, lp);
            break;

        case WM_NCLBUTTONDOWN:
            if (wp == HTSYSMENU)
            {
                ClickWindowIcon (ptScreen);
                result = 0;
                break;
            }

            WindowTrace::Log ("caption.press", "window", std::format ("hit {}", (int) wp));

            if (IsClaimed (m_client != nullptr
                             ? m_client->OnNcLButtonDown ((LRESULT) wp, ptScreen.x, ptScreen.y)
                             : DxuiMessageResult::NotHandled,
                           RepaintOnClaim::No))
            {
                result = 0;
                break;
            }

            //  A press on the caption runs the system's wait for a drag, then
            //  its move loop, inside DefWindowProc, before WM_ENTERSIZEMOVE
            //  arms the modal loop's tick. The tick is armed at the press, so
            //  the window's frames go on through the wait, and disarmed when
            //  the press returns.
            if (wp == HTCAPTION)
            {
                ArmMoveKeepAlive();
            }

            result = HandleNcMouse (msg, wp, lp);

            if (wp == HTCAPTION)
            {
                DisarmMoveKeepAlive();
            }

            break;

        case WM_NCLBUTTONUP:
            if (IsClaimed (m_client != nullptr
                             ? m_client->OnNcLButtonUp ((LRESULT) wp, ptScreen.x, ptScreen.y)
                             : DxuiMessageResult::NotHandled,
                           RepaintOnClaim::No))
            {
                DispatchNcUpToTrackedButton (lp);
                result = 0;
            }
            else
            {
                result = HandleNcMouse (msg, wp, lp);
            }

            break;

        //  Windows opens no system menu for a right-click on a caption the
        //  window draws itself, so the host opens it.
        case WM_NCRBUTTONUP:
            isHandled = wp == HTCAPTION && ((GetWindowLongPtrW (m_hwnd, GWL_STYLE) & WS_SYSMENU) != 0 || IsSystemMenuDropped());

            if (isHandled)
            {
                HRESULT  hrMenu = ShowSystemMenu (ptScreen);

                IGNORE_RETURN_VALUE (hrMenu, S_OK);
            }

            result = 0;
            break;

        case WM_DPICHANGED:
            HandleDpiChanged (wp, lp);

            if (m_client != nullptr)
            {
                m_client->OnDpiChanged (m_scaler.GetDpi());
            }

            result = 0;
            break;

        case WM_DPICHANGED_BEFOREPARENT:
            // Forward to every active pooled DxuiPopupHost so popups straddling
            // a monitor boundary re-DPI before the owner repaints.
            for (DxuiPopupHost * popup : m_popupActive)
            {
                if (popup != nullptr)
                {
                    popup->HandleDpiChanged ((UINT) HIWORD (wp));
                }
            }

            result = 0;
            break;

        case WM_SYSCOMMAND:
            // The user working the caption. SC_MINIMIZE is deliberately not
            // here: a minimized window has no placement worth storing, and
            // the shell already refuses to store one.
            if ((wp & 0xFFF0) == SC_MAXIMIZE || (wp & 0xFFF0) == SC_RESTORE)
            {
                if (m_client != nullptr) { m_client->OnUserWindowStateCommand(); }
            }

            //  A move started by command, as a torn-off pane's is, waits for
            //  the drag the same way a caption press does, so the modal loop's
            //  tick is armed for the whole command.
            if ((wp & 0xFFF0) == SC_MOVE)
            {
                WindowTrace::Log ("move.command", "window", "");
                ArmMoveKeepAlive();
                result = DefWindowProcW (m_hwnd, msg, wp, lp);
                DisarmMoveKeepAlive();
                break;
            }

            // A command the client added to the system menu.
            isHandled = m_client != nullptr && (wp & 0xFFF0) < SC_SIZE &&
                        m_client->OnSysCommand ((UINT) (wp & 0xFFF0)) == DxuiMessageResult::Handled;

            // Alt+Space. Windows opens the system menu for it only on a window
            // with the system menu style.
            if (!isHandled && (wp & 0xFFF0) == SC_KEYMENU && lp == VK_SPACE && IsSystemMenuDropped())
            {
                HRESULT  hrMenu = ShowSystemMenu (GetSystemMenuPoint());

                IGNORE_RETURN_VALUE (hrMenu, S_OK);
                isHandled = true;
            }

            result    = 0;
            break;

        case WM_ENTERSIZEMOVE:
            // The OS is about to run its own modal move / size loop, during
            // which our outer pump stops. Arm the keep-alive tick so the
            // client can keep painting; report not-handled so the OS loop
            // still starts normally.
            //  Only the timer: a tick run here, before the loop, delayed the
            //  start of a drag by a whole frame, 430 ms in Debug.
            WindowTrace::Log ("move.enter", "window", "");
            ArmMoveKeepAlive();

            if (m_client != nullptr) { m_client->OnEnterSizeMove(); }

            isHandled = false;
            break;

        case WM_EXITSIZEMOVE:
            DisarmMoveKeepAlive();

            if (m_client != nullptr) { m_client->OnExitSizeMove(); }

            isHandled = false;
            break;

        case WM_TIMER:
            // The host-owned keep-alive tick (armed by WM_ENTERSIZEMOVE) is not
            // a client SetTimer id; route it to OnModalLoopTick, not OnTimer.
            if (wp == s_kModalLoopTimerId)
            {
                if (m_client != nullptr) { m_client->OnModalLoopTick(); }

                result = 0;
            }
            else if (wp == s_kCaptionTipTimerId)
            {
                TickCaptionTip();
                result = 0;
            }
            else if (wp == s_kDeviceRetryTimerId)
            {
                InvalidateRect (m_hwnd, nullptr, FALSE);
                result = 0;
            }
            else
            {
                isHandled = false;
            }

            break;

        case WM_SETTINGCHANGE:
            HandleSettingChange();
            isHandled = false;
            break;

        case WM_THEMECHANGED:
        case WM_DWMCOLORIZATIONCOLORCHANGED:
            HandleThemeChange();
            isHandled = false;
            break;

        case WM_SIZE:
            HandleSize (wp, lp);

            if (m_client != nullptr)
            {
                // The client is told, but WM_SIZE always reaches DefaultProc.
                sizeResult = m_client->OnSize (LOWORD (lp), HIWORD (lp));
                IGNORE_RETURN_VALUE (sizeResult, DxuiMessageResult::NotHandled);
            }

            isHandled = false;
            break;

        case WM_MOUSEMOVE:
            // Host-side leave tracking arms regardless of the client.
            TrackClientMouseLeave();
            isHandled = false;
            break;

        case WM_MOUSELEAVE:
            // The cursor left the client area -- into an NC region of this
            // window (caption / system button / resize edge) or off-window
            // entirely. Clear client hover and stop tracking; the next
            // WM_MOUSEMOVE re-arms. NC hover is handled independently via
            // WM_NCMOUSEMOVE / WM_NCMOUSELEAVE.
            //
            // (Historically this re-armed tracking and ignored the leave
            // whenever WindowFromPoint still resolved to this window, to absorb
            // the continuous TME_LEAVE storm caused by a child render surface
            // that covered the client area. That child is gone -- a single
            // top-level window owns everything now -- so WindowFromPoint
            // resolves to this HWND even for its own NC edges, which made that
            // guard re-arm in a tight loop and wedge the cursor / hover. A
            // leave is now always real.)
            m_clientMouseLeaveTracking = false;
            isHandled                  = false;
            break;

        case WM_PAINT:
            // Full-ownership mode runs the host's panel-tree paint pump (clear
            // + walk children + before-present hook + Present). Adopt /
            // synthetic / opt-out-swap-chain modes have no host swap chain to
            // drive, so they fall through to the client's OnPaint() for legacy
            // chrome painters.
            if ((m_swapChain && m_rtv) || m_isDeviceLost)
            {
                PAINTSTRUCT  ps = {};

                BeginPaint (m_hwnd, &ps);
                PaintPump();
                EndPaint   (m_hwnd, &ps);

                result = 0;
            }
            else
            {
                isHandled = false;
            }

            break;

        default:
            isHandled = m_deviceWatch.IsRemovedMessage (msg, wp);

            if (isHandled)
            {
                MarkDeviceLost();
                result = 0;
            }

            break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::DispatchClientMessage
//
//  Pure forwarding: every arm asks the client and stops if it claims the
//  message. `m_client` is known non-null -- WndProc checks once so 25 arms do
//  not have to. The three arms that do not fit the claim/repaint shape return
//  a value of their own and are marked as such.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::DispatchClientMessage (UINT msg, WPARAM wp, LPARAM lp, LRESULT & result)
{
    bool     isHandled = true;
    LRESULT  brush     = 0;



    //  THE WHOLE WM_APP RANGE GOES TO ONE ARM, ahead of the switch. These are
    //  the client's own messages to itself; the host knows none of them by
    //  name and needs to know none.
    if (msg >= WM_APP && msg <= 0xBFFF)
    {
        return IsClaimed (m_client->OnAppMessage (msg, wp, lp), RepaintOnClaim::No);
    }

    //  A pinned info tip closes when focus moves from its window to another
    //  window of this program or another program, as it does on a click
    //  elsewhere. Here rather than in DxuiWindow, so a window that overrides
    //  OnKillFocus closes it too.
    if (msg == WM_KILLFOCUS)
    {
        DxuiInfoTip::CloseOpen();
    }

    switch (msg)
    {
        // -- claim-or-fall-through, no repaint --
        case WM_CLOSE:         isHandled = IsClaimed (m_client->OnClose(),        RepaintOnClaim::No); break;
        case WM_KEYUP:
        case WM_SYSKEYUP:      isHandled = IsClaimed (m_client->OnKeyUp (wp, lp), RepaintOnClaim::No); break;
        case WM_LBUTTONDOWN:   isHandled = IsClaimed (m_client->OnLButtonDown (wp, lp), RepaintOnClaim::No); break;
        case WM_LBUTTONUP:     isHandled = IsClaimed (m_client->OnLButtonUp   (wp, lp), RepaintOnClaim::No); break;
        case WM_RBUTTONDOWN:   isHandled = IsClaimed (m_client->OnRButtonDown (wp, lp), RepaintOnClaim::No); break;
        case WM_RBUTTONUP:     isHandled = IsClaimed (m_client->OnRButtonUp   (wp, lp), RepaintOnClaim::No); break;
        case WM_MBUTTONDOWN:   isHandled = IsClaimed (m_client->OnMButtonDown (wp, lp), RepaintOnClaim::No); break;
        case WM_MBUTTONUP:     isHandled = IsClaimed (m_client->OnMButtonUp   (wp, lp), RepaintOnClaim::No); break;
        case WM_XBUTTONUP:     isHandled = IsClaimed (m_client->OnXButtonUp   (wp, lp), RepaintOnClaim::No); break;
        case WM_MOUSEMOVE:     isHandled = IsClaimed (m_client->OnMouseMove   (wp, lp), RepaintOnClaim::No); break;
        case WM_MOUSELEAVE:    isHandled = IsClaimed (m_client->OnMouseLeave(),   RepaintOnClaim::No); break;
        case WM_ACTIVATEAPP:   isHandled = IsClaimed (m_client->OnActivateApp (wp != 0), RepaintOnClaim::No); break;
        case WM_SETFOCUS:      isHandled = IsClaimed (m_client->OnSetFocus(),     RepaintOnClaim::No); break;
        case WM_INPUTLANGCHANGE: isHandled = IsClaimed (m_client->OnInputLanguageChange(), RepaintOnClaim::No); break;
        case WM_KILLFOCUS:     isHandled = IsClaimed (m_client->OnKillFocus(),    RepaintOnClaim::No); break;
        case WM_CANCELMODE:    isHandled = IsClaimed (m_client->OnCancelMode(),   RepaintOnClaim::No); break;
        case WM_ENABLE:        isHandled = IsClaimed (m_client->OnEnable (wp != 0), RepaintOnClaim::No); break;
        case WM_CAPTURECHANGED:
            isHandled = IsClaimed (m_client->OnCaptureChanged (reinterpret_cast<HWND> (lp)), RepaintOnClaim::No);
            break;

        //  FALSE blocks the sign-out. Unblocked, DefWindowProc returns TRUE.
        case WM_QUERYENDSESSION:
            isHandled = IsSessionBlocked();
            result    = FALSE;
            break;

        case WM_ENDSESSION:
            SetSessionBlock (nullptr);
            isHandled = IsClaimed (m_client->OnEndSession (wp != 0), RepaintOnClaim::No);
            break;

        case WM_COPYDATA:      isHandled = IsClaimed (m_client->OnCopyData (wp, lp), RepaintOnClaim::No); break;
        case WM_DROPFILES:     isHandled = IsClaimed (m_client->OnDropFiles (reinterpret_cast<HDROP> (wp)), RepaintOnClaim::Yes); break;
        case WM_NOTIFY:        isHandled = IsClaimed (m_client->OnNotify (wp, lp), RepaintOnClaim::No); break;
        case WM_PAINT:         isHandled = IsClaimed (m_client->OnPaint(),        RepaintOnClaim::No); break;
        case WM_GETMINMAXINFO:
            //  THE DEFAULT RUNS FIRST. The OS fills MINMAXINFO for the PRIMARY
            //  monitor with no frame adjustment, and DefWindowProc is what
            //  corrects the maximized position and size for the monitor this
            //  window is on and for its frame. A client that only clamps the
            //  minimum track size still needs those corrected: the snap layout
            //  picker sizes a window the way a maximize does, so an
            //  uncorrected ptMaxSize left the window short of the region it
            //  was dropped in by the width of its own invisible border.
            DefWindowProcW (m_hwnd, msg, wp, lp);

            (void) IsClaimed (m_client->OnGetMinMax (reinterpret_cast<MINMAXINFO *> (lp)), RepaintOnClaim::No);

            //  Then no minimum larger than the work area, whoever set it.
            //  WM_GETMINMAXINFO outranks SetWindowPos, so a minimum taller
            //  than the screen kept a window taller than the screen however
            //  it was fitted. Handled from here on: the default has run, and
            //  a second pass could undo the clamp.
            ClampMinTrackToMonitor (*reinterpret_cast<MINMAXINFO *> (lp));
            isHandled = true;
            break;
        case WM_COMMAND:       isHandled = IsClaimed (m_client->OnCommandEx (LOWORD (wp),
                                                                          HIWORD (wp),
                                                                          reinterpret_cast<HWND> (lp)),
                                                      RepaintOnClaim::No); break;
        case WM_MOVE:          isHandled = IsClaimed (m_client->OnMove ((int) (short) LOWORD (lp),
                                                                     (int) (short) HIWORD (lp)),
                                                      RepaintOnClaim::No); break;
        case WM_INITMENUPOPUP: isHandled = IsClaimed (m_client->OnInitMenuPopup (reinterpret_cast<HMENU> (wp),
                                                                              LOWORD (lp),
                                                                              HIWORD (lp) != 0),
                                                      RepaintOnClaim::No); break;

        // -- claim and repaint --
        case WM_CHAR:          isHandled = IsClaimed (m_client->OnChar (wp, lp),    RepaintOnClaim::Yes); break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            isHandled         = IsClaimed (m_client->OnKeyDown (wp, lp), RepaintOnClaim::Yes);
            m_sysKeyClaimed   = msg == WM_SYSKEYDOWN && isHandled;
            break;

        //  An Alt shortcut the client took on its key-down is not a menu
        //  mnemonic as well: DefWindowProc would look for one, find none, and
        //  beep.
        case WM_SYSCHAR:
            isHandled         = IsClaimed (m_client->OnSysChar (wp, lp), RepaintOnClaim::Yes) || m_sysKeyClaimed;
            m_sysKeyClaimed   = false;
            break;
        case WM_TIMER:         isHandled = IsClaimed (m_client->OnTimer (static_cast<UINT_PTR> (wp)),
                                                      RepaintOnClaim::Yes); break;

        // Touch gestures. The HGESTUREINFO is closed HERE, once, whatever the
        // client answered: the client's answer means "did I act on it", not
        // "do I own the handle", and leaking one leaks for the life of the
        // window. An unclaimed gesture still reaches DefWindowProc, so the
        // ones nobody handles keep behaving normally.
        case WM_GESTURE:
        {
            isHandled = IsClaimed (m_client->OnGesture (wp, lp), RepaintOnClaim::Yes);
            CloseGestureInfoHandle (reinterpret_cast<HGESTUREINFO> (lp));
            break;
        }

        // Windows asks, once per gesture sequence, which gestures this window
        // wants. Answering is what turns pan and zoom on at all -- the default
        // set is aimed at scrolling documents, and a window that never
        // responds simply never sees a pinch.
        case WM_GESTURENOTIFY:
        {
            GESTURECONFIG  config[2] = {};

            config[0].dwID    = GID_ZOOM;
            config[0].dwWant  = GC_ZOOM;
            config[1].dwID    = GID_PAN;
            config[1].dwWant  = GC_PAN | GC_PAN_WITH_SINGLE_FINGER_VERTICALLY
                                       | GC_PAN_WITH_SINGLE_FINGER_HORIZONTALLY;

            // Inertia is deliberately NOT wanted: it keeps sending pan
            // deltas after the finger lifts, which reads as the scene
            // drifting on its own rather than staying where it was put.
            config[1].dwBlock = GC_PAN_WITH_INERTIA | GC_PAN_WITH_GUTTER;

            SetGestureConfig (m_hwnd, 0, 2, config, sizeof (GESTURECONFIG));

            isHandled = false;   // DefWindowProc still finishes the notify
            break;
        }

        // -- claim and repaint unless a wheel flood is being absorbed --
        case WM_MOUSEWHEEL:    isHandled = IsClaimed (m_client->OnMouseWheel (wp, lp, false),
                                                      RepaintOnClaim::IfNotSuppressed); break;
        case WM_MOUSEHWHEEL:   isHandled = IsClaimed (m_client->OnMouseWheel (wp, lp, true),
                                                      RepaintOnClaim::IfNotSuppressed); break;

        // -- these answer with a value of their own rather than a claim --
        case WM_SETCURSOR:
            isHandled = IsClaimed (m_client->OnSetCursor (LOWORD (lp)), RepaintOnClaim::No);
            result    = TRUE;
            break;

        case WM_CREATE:
            result = m_client->OnCreate (m_hwnd, msg, wp, lp);
            break;

        case WM_DRAWITEM:
            result = m_client->OnDrawItem (m_hwnd, msg, wp, lp);
            break;

        case WM_CTLCOLORSTATIC:
            // A zero brush means "no opinion", not "handled with a null brush".
            brush     = m_client->OnCtlColorStatic (reinterpret_cast<HDC> (wp),
                                                    reinterpret_cast<HWND> (lp));
            result    = brush;
            isHandled = (brush != 0);
            break;

        // -- notified, never claimed: teardown bookkeeping only. The real
        // -- teardown happens in Destroy() / ~DxuiHwndSource(); this lets the
        // -- client persist state (window placement, etc.) before the HWND goes.
        case WM_DESTROY:
            DxuiTextRenderer::AttachTypography (m_hwnd, nullptr);
            m_client->OnDestroy();
            isHandled = false;
            break;

        default:
            isHandled = false;
            break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DefaultProc
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiHwndSource::DefaultProc (UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT  result = 0;



    if (m_defaultProcForTest)
    {
        result = m_defaultProcForTest (m_hwnd, msg, wp, lp);
    }
    else
    {
        result = DefWindowProc (m_hwnd, msg, wp, lp);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackMouseEventHost
//
////////////////////////////////////////////////////////////////////////////////

BOOL DxuiHwndSource::TrackMouseEventHost (TRACKMOUSEEVENT * pEvent)
{
    BOOL  result = FALSE;



    if (m_trackMouseEventForTest)
    {
        result = m_trackMouseEventForTest (pEvent);
    }
    else
    {
        result = TrackMouseEvent (pEvent);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackClientMouseLeave
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::TrackClientMouseLeave()
{
    TRACKMOUSEEVENT  tme = { sizeof (tme) };



    if (m_clientMouseLeaveTracking)
    {
        return;
    }

    tme.dwFlags   = TME_LEAVE;
    tme.hwndTrack = m_hwnd;
    if (TrackMouseEventHost (&tme))
    {
        m_clientMouseLeaveTracking = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleNcCalcSize
//
//  Mirrors the microsoft/terminal NonClientIslandWindow trick: let
//  DefWindowProc compute the default frame (so Windows still does the
//  resize-border math + Aero Snap awareness), then re-apply the
//  original top so the title-bar area collapses into our client rect
//  for custom-painted chrome.
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiHwndSource::HandleNcCalcSize (WPARAM wp, LPARAM lp)
{
    NCCALCSIZE_PARAMS *  pParams      = nullptr;
    LRESULT              defResult    = 0;
    LONG                 originalTop  = 0;
    LRESULT              result       = 0;



    if (m_params.frameless)
    {
        // The proposed window rect, left as it is, is the client rect.
        result = 0;
    }
    else if (!m_params.borderless)
    {
        // A framed window wants nothing but the default frame math.
        result = DefaultProc (WM_NCCALCSIZE, wp, lp);
    }
    else if (wp != FALSE)
    {
        pParams = reinterpret_cast<NCCALCSIZE_PARAMS *> (lp);
    }

    if (pParams != nullptr)
    {
        originalTop = pParams->rgrc[0].top;
        defResult   = DefaultProc (WM_NCCALCSIZE, wp, lp);
        result      = defResult;

        // A non-zero result means DefWindowProc asked for special client
        // handling; leave its rects alone in that case.
        //
        // A maximized window extends past the monitor by its frame on every
        // side. DefWindowProc insets the other three edges by it, and the top
        // is inset by the same frame here. Without it the caption's top was
        // off the screen, and its buttons were drawn above the ones Windows
        // draws.
        if (defResult == 0)
        {
            pParams->rgrc[0].top = originalTop + GetMaximizedFramePx();
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMaximizedFramePx
//
//  How far a maximized window extends past each edge of its monitor, at the
//  window's DPI; 0 for a window that isn't maximized.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiHwndSource::GetMaximizedFramePx() const
{
    UINT  dpi = 0;



    if (m_hwnd == nullptr || ::IsZoomed (m_hwnd) == FALSE)
    {
        return 0;
    }

    dpi = GetDpiForWindow (m_hwnd);
    dpi = (dpi != 0) ? dpi : s_kDefaultDpi;

    return GetSystemMetricsForDpi (SM_CYFRAME, dpi) + GetSystemMetricsForDpi (SM_CXPADDEDBORDER, dpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleNcHitTest
//
//  Resolves a screen-space mouse position to a Win32 HT* code by
//  delegating to the framework classifier (resize edges + tree walk
//  + DxuiHitTestKind → HT* mapping).
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiHwndSource::HandleNcHitTest (LPARAM lp)
{
    HRESULT          hr           = S_OK;
    POINT            ptScreen     = {};
    POINT            ptClient     = {};
    RECT             rcClient     = {};
    DxuiHitTestKind  kind         = DxuiHitTestKind::Client;
    LRESULT          delegateHt   = HTNOWHERE;
    LRESULT          result       = HTNOWHERE;
    bool             haveClient   = false;



    ptScreen.x = GET_X_LPARAM (lp);
    ptScreen.y = GET_Y_LPARAM (lp);

    // Adopt-mode plug-in: the consumer's existing caption / system-
    // button classifier wins when it produces anything other than
    // HTNOWHERE. Falls through to the framework classifier when the
    // delegate abstains or is not set.
    if (m_hitTestDelegate)
    {
        delegateHt = m_hitTestDelegate (ptScreen);
        result     = delegateHt;
    }

    BAIL_OUT_IF (delegateHt != HTNOWHERE, S_OK);

    // Every remaining miss answers HTNOWHERE, which `result` already holds.
    ptClient   = ptScreen;
    haveClient = m_hwnd != nullptr
                 && ScreenToClient (m_hwnd, &ptClient)
                 && GetClientRect (m_hwnd, &rcClient);

    BAIL_OUT_IF (!haveClient, S_OK);

    //  OUTSIDE THE CLIENT RECT IS THE OS's FRAME, AND ITS CLASSIFICATION.
    //
    //  A window that keeps the OS frame has a client rect inset from its
    //  window rect by the resize border -- 11px a side at 150%. The
    //  classifier below measures its bands from the CLIENT edge, so every
    //  point in that border answered HTCLIENT and the band began 11px into
    //  the window. Two of those pixels are the frame the user can see and
    //  aim at, so grabbing the edge of a window against the side of a screen
    //  did nothing until the pointer came inside it.
    //
    //  DefWindowProc answers for that border, which is what it is for. A
    //  borderless window has no border to ask about: its client rect is its
    //  window rect, so this never fires and the bands below are the whole
    //  story, as before.
    if (!PtInRect (&rcClient, ptClient))
    {
        result = DefaultProc (WM_NCHITTEST, 0, lp);
        BAIL_OUT_IF (true, S_OK);
    }

    // Convert client-pixel point to client-DIP before running the
    // classifier — controls store bounds in DIPs.
    //
    // The point rounds down, not to the nearest DIP. Rounded, the last pixel
    // at 125% landed on the client's right edge, past the resize band.
    ptClient.x = ptClient.x * (int) s_kDefaultDpi / (int) m_scaler.GetDpi();
    ptClient.y = ptClient.y * (int) s_kDefaultDpi / (int) m_scaler.GetDpi();
    rcClient.right  = MulDiv (rcClient.right,  (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    rcClient.bottom = MulDiv (rcClient.bottom, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());

    kind   = ClassifyHitInternal (ptClient, rcClient);
    result = KindToHt (kind);

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleNcMouse
//
//  Routes NC mouse state to custom system-button controls and lets
//  DefWindowProc keep the standard caption / resize behaviors for
//  everything else.
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiHwndSource::HandleNcMouse (UINT msg, WPARAM wp, LPARAM lp)
{
    HRESULT              hr          = S_OK;
    POINT                ptScreen    = {};
    POINT                ptClient    = {};
    IDxuiControl       * control     = nullptr;
    DxuiMouseEvent       ev          = {};
    TRACKMOUSEEVENT      tme         = { sizeof (tme) };
    bool                 haveClient  = false;
    bool                 isKnownMsg  = false;
    // Every path that is not a fully-owned button press ends up at
    // DefWindowProc, so that is the default and only the press path clears it.
    bool                 toDefault   = true;



    UpdateCaptionTip (msg, wp, lp);

    if (msg == WM_NCMOUSELEAVE && m_lastHoveredNcControl != nullptr)
    {
        ev.kind = DxuiMouseEventKind::Leave;
        m_lastHoveredNcControl->OnMouse (ev);
        m_lastHoveredNcControl = nullptr;

        if (m_hwnd != nullptr)
        {
            InvalidateRect (m_hwnd, nullptr, FALSE);
        }
    }

    // Mirror the move path: forward the leave to DefWindowProc so the DWM's
    // caption-button hover bookkeeping tears down cleanly.
    BAIL_OUT_IF (msg == WM_NCMOUSELEAVE, S_OK);
    BAIL_OUT_IF (m_hwnd == nullptr, S_OK);

    // A resize press outranks the button it lands on. The corner grab zones
    // are deliberately larger than the edge border so the diagonal stays
    // reachable UNDER a caption button -- but the button is still what
    // FindNcSystemControlAt returns there, and routing the press to it left
    // the user with a resize cursor that would not drag: the close button ate
    // WM_NCLBUTTONDOWN, so DefWindowProc never entered the resize loop. The
    // latched hover is released on the way out, or the button stays lit while
    // the pointer sits in the corner over it.
    if (!NcMouseMayHitSystemButton (m_params.resizable, wp))
    {
        if (m_lastHoveredNcControl != nullptr)
        {
            ev.kind = DxuiMouseEventKind::Leave;
            m_lastHoveredNcControl->OnMouse (ev);
            m_lastHoveredNcControl = nullptr;
            InvalidateRect (m_hwnd, nullptr, FALSE);
        }

        BAIL_OUT_IF (true, S_OK);
    }

    ptScreen.x = GET_X_LPARAM (lp);
    ptScreen.y = GET_Y_LPARAM (lp);
    ptClient   = ptScreen;
    haveClient = ScreenToClient (m_hwnd, &ptClient) != FALSE;

    BAIL_OUT_IF (!haveClient, S_OK);

    ptClient.x = MulDiv (ptClient.x, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    ptClient.y = MulDiv (ptClient.y, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    control    = FindNcSystemControlAt (ptClient);

    // Off every system button: release the previously-hovered one, then defer.
    if (control == nullptr && m_lastHoveredNcControl != nullptr)
    {
        ev.kind        = (msg == WM_NCLBUTTONUP) ? DxuiMouseEventKind::Up : DxuiMouseEventKind::Leave;
        ev.button      = (msg == WM_NCLBUTTONUP) ? DxuiMouseButton::Left  : DxuiMouseButton::None;
        ev.positionDip = ptClient;
        m_lastHoveredNcControl->OnMouse (ev);
        m_lastHoveredNcControl = nullptr;
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }

    BAIL_OUT_IF (control == nullptr, S_OK);

    isKnownMsg = msg == WM_NCMOUSEMOVE || msg == WM_NCLBUTTONDOWN || msg == WM_NCLBUTTONUP;

    if (msg == WM_NCMOUSEMOVE)
    {
        if (m_lastHoveredNcControl != nullptr && m_lastHoveredNcControl != control)
        {
            ev.kind = DxuiMouseEventKind::Leave;
            m_lastHoveredNcControl->OnMouse (ev);
        }

        tme.dwFlags = TME_NONCLIENT | TME_LEAVE;
        tme.hwndTrack = m_hwnd;
        TrackMouseEventHost (&tme);

        ev.kind = DxuiMouseEventKind::Move;
        m_lastHoveredNcControl = control;
    }
    else if (msg == WM_NCLBUTTONDOWN)
    {
        ev.kind   = DxuiMouseEventKind::Down;
        ev.button = DxuiMouseButton::Left;
    }
    else if (msg == WM_NCLBUTTONUP)
    {
        ev.kind   = DxuiMouseEventKind::Up;
        ev.button = DxuiMouseButton::Left;
    }

    BAIL_OUT_IF (!isKnownMsg, S_OK);

    ev.positionDip = ptClient;
    control->OnMouse (ev);
    InvalidateRect (m_hwnd, nullptr, FALSE);

    // Forward NC mouse-move to DefWindowProc after painting our own button
    // hover. Eating it (returning 0) is non-conformant for a custom frame;
    // DefWindowProc draws nothing of its own here (WM_NCCALCSIZE removed the
    // standard non-client area) but keeps the DWM's caption-button hover
    // bookkeeping alive. Button presses (WM_NCLBUTTONDOWN / UP) stay fully
    // owned so we drive min / max / close ourselves.
    //
    // NOTE: this is a prerequisite for the Win11 snap-layouts flyout but is
    // not sufficient on its own here -- the host's flip swap chain covers
    // the entire window (caption included), so the DWM has no non-client
    // redirection surface in the maximize-button region to host the flyout.
    //
    // Except over minimize and close. DefWindowProc answers a move over
    // HTMINBUTTON or HTCLOSE with the stock system tooltip -- square, in the
    // old style, and unlike every other tooltip in the window. Nothing else
    // depends on that forward: the hover is painted above and the press is
    // owned, so for those two the move stops here.
    toDefault = (msg == WM_NCMOUSEMOVE) && wp != (WPARAM) HTMINBUTTON && wp != (WPARAM) HTCLOSE;

Error:
    return toDefault ? DefaultProc (msg, wp, lp) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::UpdateCaptionTip
//
//  Windows' own title bar shows the full title in a tooltip when it is cut
//  short. The pointer over the title, and the title cut, opens it; anywhere
//  else, or leaving the caption, closes it, and a press closes it at once.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::UpdateCaptionTip (UINT msg, WPARAM wp, LPARAM lp)
{
    POINT            pointPx  = { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) };
    RECT             anchorPx = {};
    RECT             clientPx = {};
    const wchar_t *  tip      = nullptr;
    int64_t          nowMs    = (int64_t) GetTickCount64();
    TRACKMOUSEEVENT  tme      = { sizeof (tme) };



    if (m_caption == nullptr || !m_captionVisible || m_hwnd == nullptr)
    {
        return;
    }

    if (m_captionTip == nullptr)
    {
        m_captionTip = std::make_unique<DxuiTooltip>();
        m_captionTip->SetPopupHost (this);
    }

    if (msg == WM_NCMOUSEMOVE && wp == (WPARAM) HTCAPTION && ScreenToClient (m_hwnd, &pointPx))
    {
        tip = m_caption->GetTooltipAt (pointPx, anchorPx);
    }

    if (tip != nullptr)
    {
        GetClientRect (m_hwnd, &clientPx);
        m_captionTip->SetViewportSize (clientPx.right - clientPx.left, clientPx.bottom - clientPx.top);

        if (m_theme != nullptr)
        {
            m_captionTip->SetTheme (*m_theme);
        }

        m_captionTip->RequestShow (anchorPx, tip, nowMs);

        //  The leave that closes it only arrives when asked for.
        tme.dwFlags   = TME_NONCLIENT | TME_LEAVE;
        tme.hwndTrack = m_hwnd;
        TrackMouseEventHost (&tme);
    }
    else if (msg == WM_NCLBUTTONDOWN)
    {
        m_captionTip->HideImmediate();
    }
    else
    {
        m_captionTip->RequestHide (nowMs);
    }

    if (m_captionTip->WantsTick())
    {
        ::SetTimer (m_hwnd, s_kCaptionTipTimerId, s_kCaptionTipTickMs, nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::TickCaptionTip
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::TickCaptionTip()
{
    if (m_captionTip != nullptr)
    {
        m_captionTip->Tick ((int64_t) GetTickCount64());
    }

    if (m_captionTip == nullptr || !m_captionTip->WantsTick())
    {
        ::KillTimer (m_hwnd, s_kCaptionTipTimerId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DispatchNcUpToTrackedButton
//
//  Delivers a non-client button release to whichever caption control was being
//  tracked, then drops the tracking.
//
//  This exists because NC messages and the panel tree speak different
//  coordinate systems and the OS does not pair NC presses with NC releases the
//  way a client-area control expects. The pressed control is remembered on the
//  way down so its release can be routed back to it here, which is what lets a
//  min / max / close button clear its pressed visual even when the pointer
//  drifted off it before the release.
//
//  The position is converted twice, and both steps are needed: NC coordinates
//  are SCREEN pixels, so ScreenToClient first, then physical-to-DIP so the
//  control receives the same units it laid out in.
//
//  The tracked pointer is cleared unconditionally after dispatch, so a release
//  can never be delivered twice, and a repaint is requested so the cleared
//  pressed state actually shows.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::DispatchNcUpToTrackedButton (LPARAM lp)
{
    POINT           ptScreen = {};
    POINT           ptClient = {};
    DxuiMouseEvent  ev       = {};



    if (m_lastHoveredNcControl == nullptr)
    {
        return;
    }

    ptScreen.x = GET_X_LPARAM (lp);
    ptScreen.y = GET_Y_LPARAM (lp);
    ptClient   = ptScreen;
    if (m_hwnd != nullptr && ScreenToClient (m_hwnd, &ptClient))
    {
        ptClient.x = MulDiv (ptClient.x, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        ptClient.y = MulDiv (ptClient.y, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    }

    ev.kind        = DxuiMouseEventKind::Up;
    ev.button      = DxuiMouseButton::Left;
    ev.positionDip = ptClient;
    m_lastHoveredNcControl->OnMouse (ev);
    m_lastHoveredNcControl = nullptr;

    if (m_hwnd != nullptr)
    {
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleDpiChanged
//
//  Updates the scaler, re-positions / -sizes the window per the
//  suggested rect, or the rect the client puts in its place, and triggers
//  a relayout pass on the root panel. The window is sized once, here, so
//  the frame WM_SIZE renders is the frame the window keeps.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::HandleDpiChanged (WPARAM wp, LPARAM lp)
{
    UINT          newDpi      = HIWORD (wp);
    const RECT *  suggested   = reinterpret_cast<const RECT *> (lp);
    RECT          rcClient    = {};
    RECT          rect        = {};
    RECT          window      = {};
    MONITORINFO   oldInfo     = { sizeof (oldInfo) };
    MONITORINFO   newInfo     = { sizeof (newInfo) };



    if (newDpi == 0)
    {
        newDpi = s_kDefaultDpi;
    }

    m_scaler.SetDpi (newDpi);

    if (suggested != nullptr && m_hwnd != nullptr)
    {
        rect = *suggested;

        //  A fullscreen window covers the monitor it arrives on, which the
        //  scaled suggested rect does not.
        if (GetWindowRect (m_hwnd, &window) != FALSE &&
            DxuiDisplay::Get().GetMonitorInfoW (DxuiDisplay::Get().MonitorFromWindow (m_hwnd, MONITOR_DEFAULTTONEAREST), &oldInfo) != FALSE &&
            DxuiDisplay::Get().GetMonitorInfoW (DxuiDisplay::Get().MonitorFromRect (suggested, MONITOR_DEFAULTTONEAREST), &newInfo) != FALSE)
        {
            rect = GetDpiChangeRect (window, oldInfo.rcMonitor, *suggested, newInfo.rcMonitor);
        }

        if (m_client != nullptr)
        {
            m_client->OnDpiChanging (newDpi, rect);
        }

        SetWindowPos (m_hwnd,
                      nullptr,
                      rect.left,
                      rect.top,
                      rect.right  - rect.left,
                      rect.bottom - rect.top,
                      SWP_NOZORDER | SWP_NOACTIVATE);

        //  The suggested rect is the old one scaled by the ratio of the two
        //  DPIs, so a window that filled a 100% screen arrives on a 200% one
        //  twice the size of it. Size only: this can arrive mid-drag, and the
        //  user is the one deciding where the window goes.
        FitWindowToWorkArea (m_hwnd, DxuiWorkAreaFit::SizeOnly);
    }

    if (m_hwnd != nullptr && m_root != nullptr && GetClientRect (m_hwnd, &rcClient))
    {
        MaybeRelayoutRoot (rcClient);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBufferExtent
//
////////////////////////////////////////////////////////////////////////////////

UINT DxuiHwndSource::GetBufferExtent (UINT clientPx)
{
    UINT  spare = (std::max) (clientPx / 4, kBufferSparePx);



    return (clientPx + spare + 63u) & ~63u;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResizeSwapChain
//
//  Resizes the swap chain's buffers for a widthPx x heightPx client and
//  recreates the back-buffer RTV. The explicit size is passed rather than
//  (0, 0), because a composition swap chain has no window to take its size
//  from. A zero extent is skipped, so the buffers of a minimized window are
//  not discarded, and so is one past the largest texture D3D11 creates.
//
//  THE BUFFERS GROW WITH ROOM TO SPARE, and shrink only once the window is
//  well inside them. The compositor composes a window at its new size before
//  the frame drawn for that size arrives, and the edge a drag exposes was
//  black, or the desktop, until the frame arrived. In a buffer larger than
//  the window, that edge has the last frame's background, which the clear
//  filled to the buffer's edges, and most steps of a drag skip ResizeBuffers
//  and its stall.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ResizeSwapChain (UINT widthPx, UINT heightPx)
{
    HRESULT  hr      = S_OK;
    UINT     bufferW = GetBufferExtent (widthPx);
    UINT     bufferH = GetBufferExtent (heightPx);



    if (m_swapChain && widthPx  > 0 && bufferW <= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
                    && heightPx > 0 && bufferH <= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION
                    && IsBufferResizeDue (GetBackBufferSizePx(), widthPx, heightPx))
    {
        ReleaseBackBufferRtv();
        hr = m_swapChain->ResizeBuffers (0, bufferW, bufferH, DXGI_FORMAT_UNKNOWN, m_swapChainFlags);
        NoteDeviceResult (hr);

        if (!m_isDeviceLost)
        {
            hr = CreateBackBufferRtv();
            NoteDeviceResult (hr);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsBufferResizeDue
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::IsBufferResizeDue (SIZE buffersPx, UINT widthPx, UINT heightPx)
{
    bool  isOutgrown = (LONG) widthPx > buffersPx.cx || (LONG) heightPx > buffersPx.cy;
    bool  isTooLarge = buffersPx.cx > (LONG) GetBufferExtent (widthPx) * 2 || buffersPx.cy > (LONG) GetBufferExtent (heightPx) * 2;



    return isOutgrown || isTooLarge;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareClientSize
//
//  Resizes the swap chain and lays out the root for a client size the window
//  is about to grow to, so the caller can paint and present a frame at that
//  size before calling SetWindowPos.
//
//  With DXGI_SCALING_NONE, DWM composes the window at its new bounds a frame or
//  two before the first frame at the new size arrives, and fills the uncovered
//  right and bottom edges with black. Each step of an edge-drag is a few
//  pixels, so the black is too thin to see; a programmatic jump is not. A back
//  buffer larger than the window is cropped to it, so presenting the larger
//  frame first covers the whole window when it grows. HandleSize then skips the resize for the
//  WM_SIZE at this size, so the frame in the back buffer is not discarded.
//
//  Growing only. When the window shrinks, its larger frame is cropped, with no
//  black edges.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::PrepareClientSize (UINT widthPx, UINT heightPx)
{
    RECT  clientPx = { 0, 0, (LONG) widthPx, (LONG) heightPx };



    if (m_swapChain == nullptr || widthPx == 0 || heightPx == 0)
    {
        return;
    }

    ResizeSwapChain (widthPx, heightPx);
    MaybeRelayoutRoot (clientPx);

    m_preparedClientPx = { (LONG) widthPx, (LONG) heightPx };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WaitForFrameShown
//
//  A presented frame is displayed a composition or two after Present returns.
//  If the window grows before then, the old, smaller frame is displayed in it
//  with black edges. Wait one composition at a time until the frame
//  statistics report the last present as displayed. The wait is bounded
//  because a window on no display, or a failed statistics query, never
//  reports it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::WaitForFrameShown()
{
    HRESULT                hr           = S_OK;
    HRESULT                hrStats      = S_OK;
    UINT                   presentCount = 0;
    DXGI_FRAME_STATISTICS  stats        = {};
    bool                   isShown      = false;



    BAIL_OUT_IF (m_swapChain == nullptr, S_OK);

    hr = m_swapChain->GetLastPresentCount (&presentCount);
    CHR (hr);

    for (int i = 0; i < s_kMaxShownWaits && !isShown; i++)
    {
        hr = DwmFlush();
        CHR (hr);

        hrStats = m_swapChain->GetFrameStatistics (&stats);
        isShown = SUCCEEDED (hrStats) && stats.PresentCount >= presentCount;
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleSize
//
//  Resizes the swap chain, relayouts the panel tree, and re-renders -- the
//  host-side counterpart to a client's own OnSize.
//
//  Explicit widths and heights are passed to ResizeBuffers rather than the
//  usual (0, 0) "inherit from the window". A COMPOSITION swap
//  chain has no window to inherit from and fails outright with "a non-zero
//  Width and Height must be specified for Composition SwapChains" -- and since
//  passing the real size also works for an HWND swap chain, one call serves
//  both modes.
//
//  A zero extent is skipped entirely. Minimizing produces one, and resizing to
//  it would discard the buffers for a window that is about to be restored at
//  its previous size.
//
//  The synchronous re-render at the end is not an optimization. ResizeBuffers
//  discards the back buffer, so without an immediate frame the DWM composites
//  a blank or stale swap chain during a live edge-drag, which reads as the
//  content subtly shifting while the window resizes. It applies only in
//  full-ownership mode; in adopt mode the client repaints through its own
//  OnSize.
//
//  The maximized notification is pushed to the system buttons here because the
//  restore glyph has to change with the state, and WM_SIZE is where that state
//  is reported.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::HandleSize (WPARAM wp, LPARAM lp)
{
    HRESULT  hr         = S_OK;
    RECT     rcClient   = {};
    UINT     widthPx    = LOWORD (lp);
    UINT     heightPx   = HIWORD (lp);
    bool     isPrepared = false;



    if (wp == SIZE_MAXIMIZED)
    {
        NotifySystemButtonsMaximized (true);
    }
    else if (wp == SIZE_RESTORED)
    {
        NotifySystemButtonsMaximized (false);
    }

    // WM_SIZE reports a client height of -1, as 65535, while the window is
    // shorter than its frame, so the client rect is the size used.
    if (m_hwnd != nullptr && GetClientRect (m_hwnd, &rcClient))
    {
        widthPx  = (UINT) std::max<LONG> (rcClient.right  - rcClient.left, 0);
        heightPx = (UINT) std::max<LONG> (rcClient.bottom - rcClient.top,  0);
    }

    // Resize the swap chain to the new client extent (see ResizeSwapChain),
    // unless PrepareClientSize already did: its back buffer has the frame
    // presented ahead of the move.
    isPrepared         = m_preparedClientPx.cx == (LONG) widthPx && m_preparedClientPx.cy == (LONG) heightPx;
    m_preparedClientPx = {};

    if (!isPrepared)
    {
        ResizeSwapChain (widthPx, heightPx);
    }

    if (m_root != nullptr && m_hwnd != nullptr && GetClientRect (m_hwnd, &rcClient))
    {
        MaybeRelayoutRoot (rcClient);
    }

    // Re-render synchronously at the new size. ResizeBuffers discarded the back
    // buffer, so without an immediate frame DWM composites the blank / stale
    // swap chain during a live edge-drag -- which reads as the content subtly
    // shifting as the window resizes. Full-ownership mode only; adopt mode's
    // client repaints through its own OnSize.
    // A minimized window has no extent to paint at, and its controls measure
    // text at a zero width.
    if (m_ownsPaintPump && widthPx > 0 && heightPx > 0 && EnsureDevice())
    {
        WaitForFrameSlot();
        RenderFrame (m_theme);
    }

    //  A composited window's frame is on screen once the compositor completes
    //  the commit after the present. With the move loop resumed before that,
    //  the window grew ahead of its content, and the desktop behind it was
    //  visible in the gap along the dragged edge.
    if (m_compDevice != nullptr)
    {
        hr = m_compDevice->WaitForCommitCompletion();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleThemeChange
//
//  Re-broadcast theme-changed through the tree and re-apply the
//  DwM bits (rounded corners / Mica / immersive-dark-mode may need
//  re-asserting after a system theme switch).
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::HandleThemeChange()
{
    ApplyDwmConfiguration();

    if (GetRootPanel() != nullptr)
    {
        GetRootPanel()->OnThemeChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleSettingChange
//
//  WM_SETTINGCHANGE covers the interaction settings DxuiSystemSettings caches
//  (animations, keyboard cues, menu delay, wheel scroll, message duration) as
//  well as the theme, so both are refreshed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::HandleSettingChange()
{
    DxuiSystemSettings::Instance().Refresh();
    HandleThemeChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MaybeRelayoutRoot
//
//  Drives a root-panel layout pass for a new client-pixel rect, but
//  ONLY when the host owns its paint pump (full-ownership mode with a
//  live swap chain). In adopt mode -- or full-ownership mode created
//  with createSwapChain = false, where the consumer paints + lays out
//  the chrome itself -- the host must not run a second, competing
//  layout pass. Doing so previously double-laid-out adopted chrome
//  (e.g. the menu bar) against a different DxuiDpiScaler than the
//  consumer's, collapsing measured item spacing on resize.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::MaybeRelayoutRoot (const RECT & clientPx)
{
    RECT  boundsDip = clientPx;



    if (!m_ownsPaintPump || GetRootPanel() == nullptr)
    {
        return;
    }

    //
    //  The root lays out in PHYSICAL PIXELS -- matching how Dxui leaf
    //  widgets paint their bounds and the adopt-mode convention. (The
    //  caption is the exception: it self-scales from DIP bounds, so it is
    //  laid out separately, below, from a DIP rect.)
    //
    {
        RECT  rootPx = clientPx;

        if (m_params.insetRootBelowCaption && m_caption && m_captionVisible)
        {
            rootPx.top += m_caption->GetPreferredHeightPx (m_scaler);
        }

        GetRootPanel()->Layout (rootPx, m_scaler);
    }

    boundsDip.right  = MulDiv (clientPx.right,  (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    boundsDip.bottom = MulDiv (clientPx.bottom, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());

    LayoutCaption (boundsDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildCaption
//
//  Constructs the host-owned DxuiCaptionBar for the configured caption
//  style, hands it the window HWND so its system buttons can dispatch,
//  seeds the title from the window text, and lays it out against the
//  current client rect.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::BuildCaption()
{
    RECT  clientPx  = {};
    RECT  clientDip = {};



    DXUI_ASSERT_UI_THREAD();

    m_caption = std::make_unique<DxuiCaptionBar>();
    m_caption->ConfigureButtons (m_params.captionStyle == DxuiCaptionStyle::Standard ? DxuiCaptionBar::Buttons::MinMaxClose
                               : m_params.captionStyle == DxuiCaptionStyle::MaxClose ? DxuiCaptionBar::Buttons::MaxClose
                                                                                     : DxuiCaptionBar::Buttons::CloseOnly);
    m_caption->SetSystemHwnd (m_hwnd);
    m_caption->SetTitle      (m_params.title);
    m_caption->SetMaximized  (IsZoomed (m_hwnd) != FALSE);

    if (m_hwnd != nullptr && GetClientRect (m_hwnd, &clientPx))
    {
        clientDip        = clientPx;
        clientDip.right  = MulDiv (clientPx.right,  (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        clientDip.bottom = MulDiv (clientPx.bottom, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        LayoutCaption (clientDip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutCaption
//
//  Positions the host-owned caption as a full-width strip at the top of
//  the client area, one PreferredHeightDip tall, and refreshes its
//  maximize-button glyph from the live zoom state.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::LayoutCaption (const RECT & clientDip)
{
    RECT  rc = {};



    DXUI_ASSERT_UI_THREAD();

    if (!m_caption)
    {
        return;
    }

    rc.left   = 0;
    rc.top    = 0;
    rc.right  = clientDip.right;
    rc.bottom = m_caption->GetPreferredHeightDip();

    m_caption->SetMaximized (IsZoomed (m_hwnd) != FALSE);
    m_caption->Layout (rc, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitle
//
//  SetWindowText-style title update: drives the Win32 window text (so
//  Alt-Tab / taskbar stay correct) and the host-owned caption glyph. At
//  markAt, the window text has a black circle and the caption a dot in the
//  error color, which indicate unsaved changes.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetTitle (const std::wstring & title, size_t markAt)
{
    SetTitle (title, markAt <= title.size() ? std::vector<size_t> { markAt } : std::vector<size_t>());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTitle
//
//  A dot at each position in `marks`, as for a window that edits two
//  files. The window text has a black circle at each.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetTitle (const std::wstring & title, const std::vector<size_t> & marks)
{
    std::vector<size_t>  sorted = marks;
    std::wstring         text   = title;



    DXUI_ASSERT_UI_THREAD();

    std::sort (sorted.begin(), sorted.end());

    for (auto it = sorted.rbegin(); it != sorted.rend(); ++it)
    {
        if (*it <= text.size())
        {
            text.insert (*it, std::wstring (L" ") + s_kpszUnsavedMark);
        }
    }

    m_params.title = text;

    if (m_hwnd != nullptr)
    {
        SetWindowTextW (m_hwnd, text.c_str());
    }

    if (m_caption)
    {
        m_caption->SetTitle (title, sorted);
        if (m_hwnd != nullptr)
        {
            InvalidateRect (m_hwnd, nullptr, FALSE);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::SetTitleChips
//
//  Chips drawn after the title in the host-owned caption. The window text
//  has the title alone.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetTitleChips (const std::vector<DxuiTitleChip> & chips)
{
    DXUI_ASSERT_UI_THREAD();

    if (m_caption)
    {
        m_caption->SetTitleChips (chips);

        if (m_hwnd != nullptr)
        {
            InvalidateRect (m_hwnd, nullptr, FALSE);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCaptionIcon
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetCaptionIcon (std::vector<uint32_t> bgraPremul, int widthPx, int heightPx)
{
    DXUI_ASSERT_UI_THREAD();

    if (m_caption)
    {
        m_caption->SetAppIcon (std::move (bgraPremul), widthPx, heightPx);
        if (m_hwnd != nullptr)
        {
            InvalidateRect (m_hwnd, nullptr, FALSE);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCaptionAccessory
//
//  Hands the control to the caption and lays the caption out again at once,
//  so the control has its column before the next paint rather than after
//  the next resize.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetCaptionAccessory (IDxuiControl * accessory)
{
    DXUI_ASSERT_UI_THREAD();

    if (!m_caption)
    {
        return;
    }

    m_caption->SetAccessory (accessory);

    RelayoutCaptionNow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCaptionAccessoryWidth
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetCaptionAccessoryWidth (int widthDip)
{
    DXUI_ASSERT_UI_THREAD();

    if (m_caption)
    {
        m_caption->SetAccessoryWidthDip (widthDip);
        RelayoutCaptionNow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCaptionReservedWidthDip
//
////////////////////////////////////////////////////////////////////////////////

int DxuiHwndSource::GetCaptionReservedWidthDip() const
{
    return m_caption ? m_caption->GetReservedWidthDip() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RelayoutCaptionNow
//
//  Lays the caption out against the current client size at once, so a
//  change to what it holds shows on the next paint.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::RelayoutCaptionNow()
{
    RECT  clientPx  = {};
    RECT  clientDip = {};



    if (m_hwnd != nullptr && GetClientRect (m_hwnd, &clientPx))
    {
        clientDip        = clientPx;
        clientDip.right  = MulDiv (clientPx.right,  (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        clientDip.bottom = MulDiv (clientPx.bottom, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        LayoutCaption (clientDip);
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCaptionHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiHwndSource::GetCaptionHeightPx() const
{
    return (m_caption && m_captionVisible) ? m_caption->GetPreferredHeightPx (m_scaler) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetResizeBorderPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiHwndSource::GetResizeBorderPx() const
{
    return HasResizeBand() ? MulDiv (GetResizeBorderDip(), (int) m_scaler.GetDpi(), (int) s_kDefaultDpi) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasResizeBand
//
//  A maximized window can't be resized, so its edges are content.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::HasResizeBand() const
{
    return m_params.resizable && (m_hwnd == nullptr || ::IsZoomed (m_hwnd) == FALSE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetResizeBorderDip
//
////////////////////////////////////////////////////////////////////////////////

int DxuiHwndSource::GetResizeBorderDip() const
{
    return (std::max) ((int) m_params.resizeBorderDip, s_kMinResizeBorderPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderCaption
//
//  Adopt-mode paint hook: the consumer calls this from its own paint
//  pump (the host owns no swap chain in adopt mode) so the caption
//  composites on top of the consumer's content.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::RenderCaption (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DXUI_ASSERT_UI_THREAD();

    if (m_caption)
    {
        m_caption->Paint (painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutCaptionForClient
//
//  Adopt-mode layout hook: the consumer calls this on WM_SIZE with the
//  client rect in physical pixels.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::LayoutCaptionForClient (const RECT & clientPx)
{
    RECT  clientDip = clientPx;



    DXUI_ASSERT_UI_THREAD();

    if (!m_caption)
    {
        return;
    }

    clientDip.right  = MulDiv (clientPx.right,  (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    clientDip.bottom = MulDiv (clientPx.bottom, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    LayoutCaption (clientDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RouteCaptionNcMouse
//
//  Drives caption system-button hover / press / release from the raw NC
//  mouse messages (adopt mode). Returns true only when the event lands
//  on a caption button -- the consumer keeps everything else. Mirrors
//  the full-ownership HandleNcMouse button path without touching
//  DefWindowProc (the consumer owns the default handling).
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::RouteCaptionNcMouse (UINT msg, WPARAM wp, LPARAM lp)
{
    HRESULT         hr         = S_OK;
    POINT           ptScreen   = {};
    POINT           ptClient   = {};
    IDxuiControl  * control    = nullptr;
    DxuiMouseEvent  ev         = {};
    // Only a real hit on a caption button consumes the message; the consumer
    // keeps everything else (caption drag, menu dismiss, ...).
    bool            consumed   = false;
    bool            haveClient = false;



    BAIL_OUT_IF (m_caption == nullptr || m_hwnd == nullptr, S_OK);

    // See HandleNcMouse: a press on a resize edge or corner is the OS acting
    // on the answer we already gave WM_NCHITTEST, and must not be claimed by
    // the caption button the corner grab zone reaches under.
    BAIL_OUT_IF (!NcMouseMayHitSystemButton (m_params.resizable, wp), S_OK);

    if (msg == WM_NCMOUSELEAVE && m_lastHoveredNcControl != nullptr)
    {
        ev.kind = DxuiMouseEventKind::Leave;
        m_lastHoveredNcControl->OnMouse (ev);
        m_lastHoveredNcControl = nullptr;
        InvalidateRect (m_hwnd, nullptr, FALSE);
        consumed = true;
    }

    BAIL_OUT_IF (msg == WM_NCMOUSELEAVE, S_OK);

    ptScreen.x = GET_X_LPARAM (lp);
    ptScreen.y = GET_Y_LPARAM (lp);
    ptClient   = ptScreen;
    haveClient = ScreenToClient (m_hwnd, &ptClient) != FALSE;

    BAIL_OUT_IF (!haveClient, S_OK);

    ptClient.x = MulDiv (ptClient.x, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    ptClient.y = MulDiv (ptClient.y, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    control    = FindNcSystemControlAt (ptClient);

    // Left the buttons: drop any latched hover, but don't consume -- the
    // consumer still needs caption drag / menu dismiss.
    if (control == nullptr && m_lastHoveredNcControl != nullptr && msg == WM_NCMOUSEMOVE)
    {
        ev.kind = DxuiMouseEventKind::Leave;
        m_lastHoveredNcControl->OnMouse (ev);
        m_lastHoveredNcControl = nullptr;
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }

    BAIL_OUT_IF (control == nullptr, S_OK);

    switch (msg)
    {
        case WM_NCMOUSEMOVE:
            if (m_lastHoveredNcControl != nullptr && m_lastHoveredNcControl != control)
            {
                ev.kind = DxuiMouseEventKind::Leave;
                m_lastHoveredNcControl->OnMouse (ev);
            }

            ev.kind                = DxuiMouseEventKind::Move;
            m_lastHoveredNcControl = control;
            consumed               = true;
            break;

        case WM_NCLBUTTONDOWN:
            ev.kind   = DxuiMouseEventKind::Down;
            ev.button = DxuiMouseButton::Left;
            consumed  = true;
            break;

        case WM_NCLBUTTONUP:
            ev.kind   = DxuiMouseEventKind::Up;
            ev.button = DxuiMouseButton::Left;
            consumed  = true;
            break;

        default:
            break;
    }

    BAIL_OUT_IF (!consumed, S_OK);

    ev.positionDip = ptClient;
    control->OnMouse (ev);
    InvalidateRect (m_hwnd, nullptr, FALSE);

Error:
    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClassifyHitForTest
//
//  Public test seam — runs the same classifier the WM_NCHITTEST
//  path uses, against the cached client bounds (test mode) or the
//  live client rect (full mode).
//
////////////////////////////////////////////////////////////////////////////////

DxuiHitTestKind DxuiHwndSource::ClassifyHitForTest (POINT clientDip) const
{
    RECT             rcClient = {};
    DxuiHitTestKind  kind     = DxuiHitTestKind::None;
    bool             haveRect = false;



    DXUI_ASSERT_UI_THREAD();

    if (m_synthetic)
    {
        // Test mode: the cached bounds are already in DIPs.
        rcClient.right  = m_params.initialSizeDip.cx;
        rcClient.bottom = m_params.initialSizeDip.cy;
        haveRect        = true;
    }
    else if (m_hwnd != nullptr && GetClientRect (m_hwnd, &rcClient))
    {
        rcClient.right  = MulDiv (rcClient.right,  (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        rcClient.bottom = MulDiv (rcClient.bottom, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
        haveRect        = true;
    }

    if (haveRect)
    {
        kind = ClassifyHitInternal (clientDip, rcClient);
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNcSystemButtonRectPx
//
//  Resolves a screen point to the system button under it and reports that
//  button's rect in client pixels. The point goes to client DIPs the same
//  way HandleNcMouse takes it there, so the button found is the one the
//  host is painting as hovered.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::GetNcSystemButtonRectPx (POINT screenPx, RECT & outClientPx) const
{
    POINT                client  = screenPx;
    IDxuiControl       * control = nullptr;
    RECT                 dip     = {};



    outClientPx = {};

    if (m_hwnd == nullptr || ScreenToClient (m_hwnd, &client) == FALSE)
    {
        return false;
    }

    client.x = MulDiv (client.x, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    client.y = MulDiv (client.y, (int) s_kDefaultDpi, (int) m_scaler.GetDpi());
    control  = FindNcSystemControlAt (client);

    if (control == nullptr)
    {
        return false;
    }

    dip                = control->GetBounds();
    outClientPx.left   = m_scaler.ToPx (dip.left);
    outClientPx.top    = m_scaler.ToPx (dip.top);
    outClientPx.right  = m_scaler.ToPx (dip.right);
    outClientPx.bottom = m_scaler.ToPx (dip.bottom);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindNcSystemControlAt
//
//  Finds the min / max / close control under a point, so NC mouse messages can
//  be routed to a real widget.
//
//  Two separate trees have to be searched, and their order is the z-order. The
//  HOST-OWNED caption is checked first because its system buttons sit above
//  everything and are deliberately NOT part of the consumer's root tree -- the
//  host owns the caption so applications need not build one.
//
//  The consumer's children are then walked in REVERSE, since the panel tree
//  paints front-to-back; walking forward would return the control underneath
//  whichever one the user can actually see and click.
//
//  Each child gets two chances. A nested search finds a system button
//  somewhere in its subtree; failing that, ClassifyHit lets the child itself
//  claim the point as a system button, which is how a control that paints its
//  own caption buttons participates without exposing them as children.
//
//  The walk stops at the first hit -- `found` is part of the loop condition --
//  so no later sibling can override a topmost match.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DxuiHwndSource::FindNcSystemControlAt (POINT clientDip) const
{
    size_t           n       = 0;
    size_t           i       = 0;
    IDxuiControl   * child   = nullptr;
    IDxuiControl   * found   = nullptr;
    RECT             rc      = {};
    DxuiHitTestKind  kind    = DxuiHitTestKind::None;



    // Host-owned caption first — its system buttons are the topmost NC
    // controls and are not part of the consumer's root tree.
    if (m_caption != nullptr)
    {
        rc = m_caption->GetBounds();

        if (clientDip.x >= rc.left && clientDip.x < rc.right &&
            clientDip.y >= rc.top  && clientDip.y < rc.bottom)
        {
            found = FindNcSystemControlInTree (m_caption.get(), clientDip);
        }
    }

    n = (GetRootPanel() != nullptr) ? GetRootPanel()->GetChildCount() : 0;

    // Reverse z-order so the visually-topmost child wins; `found` in the
    // condition stops the walk at the first hit.
    for (i = n; found == nullptr && i > 0; --i)
    {
        child = GetRootPanel()->GetChild (i - 1);

        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        rc = child->GetBounds();

        if (clientDip.x < rc.left || clientDip.x >= rc.right ||
            clientDip.y < rc.top  || clientDip.y >= rc.bottom)
        {
            continue;
        }

        found = FindNcSystemControlInTree (child, clientDip);

        if (found == nullptr)
        {
            kind = child->ClassifyHit (clientDip);

            if (kind == DxuiHitTestKind::MinButton ||
                kind == DxuiHitTestKind::MaxButton ||
                kind == DxuiHitTestKind::CloseButton)
            {
                found = child;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NotifySystemButtonsMaximized
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::NotifySystemButtonsMaximized (bool maximized)
{
    NotifySystemButtonsMaximizedInTree (GetRootPanel(), maximized);
    if (m_caption)
    {
        m_caption->SetMaximized (maximized);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClassifyHitInternal
//
//  Shared classification path. Resize edges win first, then the tree
//  walk hands off to whichever control owns the point.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHitTestKind DxuiHwndSource::ClassifyHitInternal (POINT clientDip, RECT clientBoundsDip) const
{
    // Plain client area is what nothing-claimed-it means.
    DxuiHitTestKind  result   = DxuiHitTestKind::Client;
    DxuiHitTestKind  kind     = DxuiHitTestKind::None;
    int              borderPx = 0;
    size_t           n        = 0;
    size_t           i        = 0;
    IDxuiControl *   child    = nullptr;
    RECT             rc       = {};
    bool             claimed  = false;
    POINT            clientPx ={ MulDiv (clientDip.x, (int) m_scaler.GetDpi(), (int) s_kDefaultDpi),
                                  MulDiv (clientDip.y, (int) m_scaler.GetDpi(), (int) s_kDefaultDpi) };



    //  clientPx: a control's bounds, and the mouse events it receives, are in
    //  client pixels; only the resize bands and the caption here are measured
    //  in DIPs. Content controls are asked in pixels, which match DIPs only at
    //  96 DPI.
    borderPx = GetResizeBorderDip();

    // Resize edges win outright.
    if (HasResizeBand())
    {
        kind    = ClassifyResizeEdge (clientDip, clientBoundsDip, borderPx);
        claimed = kind != DxuiHitTestKind::None;
        result  = claimed ? kind : result;
    }

    //  Over a scrollbar at the window's edge, the inner half of a straight
    //  resize edge's band is the scrollbar's, since the band would otherwise
    //  cover most of it. The outer half and the corners resize: with the whole
    //  band given to the scrollbar, a floating console's right edge could be
    //  grabbed at its last pixel only.
    if (claimed && GetDistanceToEdge (kind, clientDip, clientBoundsDip) >= borderPx / 2)
    {
        n =(GetRootPanel() != nullptr) ? GetRootPanel()->GetChildCount() : 0;

        for (i = 0; claimed && i < n; i++)
        {
            child = GetRootPanel()->GetChild (i);

            if (child != nullptr && child->IsVisible() && child->IsOverScrollbar (clientPx))
            {
                claimed = false;
                result  = DxuiHitTestKind::Client;
            }
        }
    }

    // Host-owned caption wins over the consumer's root content (it is
    // drawn on top of the top strip). Buttons / caption / nothing.
    //
    // A HIDDEN caption claims nothing. It keeps its bounds while parked --
    // SetCaptionVisible stops it painting and reserving height, not
    // existing -- so classifying against it left a fullscreen window with an
    // invisible drag strip across its top, and the picture could be hauled
    // around by a piece of chrome that was not there.
    if (!claimed && m_caption != nullptr && m_captionVisible)
    {
        rc = m_caption->GetBounds();

        if (clientDip.x >= rc.left && clientDip.x < rc.right &&
            clientDip.y >= rc.top  && clientDip.y < rc.bottom)
        {
            kind    = m_caption->ClassifyHit (clientDip);
            claimed = kind != DxuiHitTestKind::None && kind != DxuiHitTestKind::Client;
            result  = claimed ? kind : result;
        }
    }

    // Reverse z-order so visually-topmost children win. A null root simply
    // leaves the count at zero, so the walk is skipped without its own guard.
    n = (!claimed && GetRootPanel() != nullptr) ? GetRootPanel()->GetChildCount() : 0;

    for (i = n; !claimed && i > 0; --i)
    {
        child = GetRootPanel()->GetChild (i - 1);

        if (child == nullptr || !child->IsVisible())
        {
            continue;
        }

        rc = child->GetBounds();

        if (clientPx.x < rc.left || clientPx.x >= rc.right ||
            clientPx.y < rc.top  || clientPx.y >= rc.bottom)
        {
            continue;
        }

        kind    = child->ClassifyHit (clientPx);
        claimed = kind != DxuiHitTestKind::None && kind != DxuiHitTestKind::Client;
        result  = claimed ? kind : result;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDistanceToEdge
//
//  How far a point is inside the window's edge that a straight resize edge
//  `kind` is on, in DIPs; -1 for any other kind, which no scrollbar takes.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiHwndSource::GetDistanceToEdge (DxuiHitTestKind kind, POINT clientDip, const RECT & clientBoundsDip)
{
    switch (kind)
    {
    case DxuiHitTestKind::ResizeEdgeLeft:   return clientDip.x - clientBoundsDip.left;
    case DxuiHitTestKind::ResizeEdgeRight:  return clientBoundsDip.right - 1 - clientDip.x;
    case DxuiHitTestKind::ResizeEdgeTop:    return clientDip.y - clientBoundsDip.top;
    case DxuiHitTestKind::ResizeEdgeBottom: return clientBoundsDip.bottom - 1 - clientDip.y;
    default:                                return -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NcMouseMayHitSystemButton
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::NcMouseMayHitSystemButton (bool resizable, WPARAM hitTest)
{
    bool  isResize = hitTest == HTTOPLEFT    || hitTest == HTTOP    || hitTest == HTTOPRIGHT ||
                     hitTest == HTLEFT       || hitTest == HTRIGHT  ||
                     hitTest == HTBOTTOMLEFT || hitTest == HTBOTTOM || hitTest == HTBOTTOMRIGHT;



    return !(resizable && isResize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClassifyResizeEdge
//
//  Eight-edge resize hit test inside the client rect. Corners use a
//  larger grab square (resizeBorderPx * s_kResizeCornerMult) than the
//  straight edges and are checked first, so the diagonal resize stays
//  reachable even where a caption button (e.g. close) overlaps the
//  top-right corner.
//
////////////////////////////////////////////////////////////////////////////////

DxuiHitTestKind DxuiHwndSource::ClassifyResizeEdge (POINT clientDip,
                                                    RECT  clientBoundsDip,
                                                    int   resizeBorderPx)
{
    int   cornerPx = resizeBorderPx * s_kResizeCornerMult;



    bool  left    = (clientDip.x >= clientBoundsDip.left   && clientDip.x <  clientBoundsDip.left   + resizeBorderPx);
    bool  right   = (clientDip.x <  clientBoundsDip.right  && clientDip.x >= clientBoundsDip.right  - resizeBorderPx);
    bool  top     = (clientDip.y >= clientBoundsDip.top    && clientDip.y <  clientBoundsDip.top    + resizeBorderPx);
    bool  bottom  = (clientDip.y <  clientBoundsDip.bottom && clientDip.y >= clientBoundsDip.bottom - resizeBorderPx);

    // Corner zones extend cornerPx along each axis (larger than the thin edge
    // border) so the diagonal grab reaches past a caption button sitting on it.
    bool  cLeft   = (clientDip.x >= clientBoundsDip.left   && clientDip.x <  clientBoundsDip.left   + cornerPx);
    bool  cRight  = (clientDip.x <  clientBoundsDip.right  && clientDip.x >= clientBoundsDip.right  - cornerPx);
    bool  cTop    = (clientDip.y >= clientBoundsDip.top    && clientDip.y <  clientBoundsDip.top    + cornerPx);
    bool  cBottom = (clientDip.y <  clientBoundsDip.bottom && clientDip.y >= clientBoundsDip.bottom - cornerPx);



    DxuiHitTestKind  kind = DxuiHitTestKind::None;

    // Corners first, so a diagonal grab wins over the straight edge it
    // overlaps -- see the banner.
    if      (cTop    && cLeft)  { kind = DxuiHitTestKind::ResizeCornerTL;  }
    else if (cTop    && cRight) { kind = DxuiHitTestKind::ResizeCornerTR;  }
    else if (cBottom && cLeft)  { kind = DxuiHitTestKind::ResizeCornerBL;  }
    else if (cBottom && cRight) { kind = DxuiHitTestKind::ResizeCornerBR;  }
    else if (top)               { kind = DxuiHitTestKind::ResizeEdgeTop;    }
    else if (bottom)            { kind = DxuiHitTestKind::ResizeEdgeBottom; }
    else if (left)              { kind = DxuiHitTestKind::ResizeEdgeLeft;   }
    else if (right)             { kind = DxuiHitTestKind::ResizeEdgeRight;  }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ShowSystemMenu
//
//  The window's system menu at a point on the screen, its items enabled as
//  Windows enables them for the window's state, and the chosen command
//  posted as WM_SYSCOMMAND.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::ShowSystemMenu (POINT ptScreen)
{
    HRESULT  hr        = S_OK;
    HMENU    menu      = GetWindowSystemMenu();
    bool     isMax     = ::IsZoomed (m_hwnd) != FALSE;
    bool     isSizable = (GetWindowLongPtrW (m_hwnd, GWL_STYLE) & WS_THICKFRAME) != 0;
    UINT     command   = 0;
    BOOL     isPosted  = FALSE;



    CWRA (menu);

    EnableMenuItem (menu, SC_RESTORE,  MF_BYCOMMAND | (isMax ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem (menu, SC_MOVE,     MF_BYCOMMAND | (isMax ? MF_GRAYED  : MF_ENABLED));
    EnableMenuItem (menu, SC_SIZE,     MF_BYCOMMAND | (isMax || !isSizable ? MF_GRAYED : MF_ENABLED));
    EnableMenuItem (menu, SC_MAXIMIZE, MF_BYCOMMAND | (isMax || !isSizable ? MF_GRAYED : MF_ENABLED));
    EnableMenuItem (menu, SC_MINIMIZE, MF_BYCOMMAND | MF_ENABLED);
    SetMenuDefaultItem (menu, SC_CLOSE, FALSE);

    command = static_cast<UINT> (TrackPopupMenu (menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, ptScreen.x, ptScreen.y, 0, m_hwnd, nullptr));
    BAIL_OUT_IF (command == 0, S_OK);

    isPosted = PostMessageW (m_hwnd, WM_SYSCOMMAND, command, 0);
    CWRA (isPosted);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ClickWindowIcon
//
//  As on a caption Windows draws: a click on the icon opens the system menu,
//  and a second click on the icon within the double-click time closes the
//  window. The second click dismisses the menu, so it is detected after the
//  menu returns: the button down, over the icon, in time.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ClickWindowIcon (POINT ptScreen)
{
    HRESULT    hr      = S_OK;
    ULONGLONG  opened  = GetTickCount64();
    POINT      now     = {};
    bool       inTime  = false;
    bool       isDown  = false;
    bool       onIcon  = false;



    hr = ShowSystemMenu (ptScreen);
    IGNORE_RETURN_VALUE (hr, S_OK);

    inTime = GetTickCount64() - opened <= GetDoubleClickTime();
    isDown = (GetAsyncKeyState (VK_LBUTTON) & 0x8000) != 0;

    if (inTime && isDown && GetCursorPos (&now))
    {
        onIcon = SendMessageW (m_hwnd, WM_NCHITTEST, 0, MAKELPARAM (now.x, now.y)) == HTSYSMENU;
    }

    if (onIcon)
    {
        PostMessageW (m_hwnd, WM_SYSCOMMAND, SC_CLOSE, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::IsSystemMenuDropped
//
//  Whether the window is created without the system menu style. Without it,
//  Windows doesn't draw its caption buttons under a see-through caption.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::IsSystemMenuDropped() const
{
    return m_params.borderless && m_params.drawOverBackdrop && !m_params.composited;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::GetWindowSystemMenu
//
//  The window's system menu: the one taken when the style was dropped, or
//  the one GetSystemMenu returns for the window.
//
////////////////////////////////////////////////////////////////////////////////

HMENU DxuiHwndSource::GetWindowSystemMenu() const
{
    return m_systemMenu != nullptr ? m_systemMenu : GetSystemMenu (m_hwnd, FALSE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::DropSystemMenuStyle
//
//  Removes the system menu style from a window and returns its system menu,
//  taken while the window has the style; null when the window has no menu.
//
////////////////////////////////////////////////////////////////////////////////

HMENU DxuiHwndSource::DropSystemMenuStyle (HWND hwnd)
{
    HMENU  menu = GetSystemMenu (hwnd, FALSE);



    SetWindowLongPtrW (hwnd, GWL_STYLE, GetWindowLongPtrW (hwnd, GWL_STYLE) & ~(LONG_PTR) WS_SYSMENU);
    (void) SetWindowPos (hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    return menu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::GetSystemMenuPoint
//
//  Where Alt+Space opens the system menu: the client area's left edge, under
//  the caption, as Windows opens it under a window's icon.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiHwndSource::GetSystemMenuPoint() const
{
    POINT  point = { 0, GetCaptionHeightPx() };



    (void) ClientToScreen (m_hwnd, &point);

    return point;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KindToHt
//
//  Maps the abstract DxuiHitTestKind to the matching Win32 HT* code.
//  MaxButton → HTMAXBUTTON is what unlocks the Win11 snap-layouts
//  hover popover.
//
////////////////////////////////////////////////////////////////////////////////

LRESULT DxuiHwndSource::KindToHt (DxuiHitTestKind kind)
{
    // Also the answer for a value outside the enum: treating an unknown hit as
    // plain client area is the harmless default.
    LRESULT  ht = HTCLIENT;



    switch (kind)
    {
        case DxuiHitTestKind::None:             ht = HTNOWHERE;       break;
        case DxuiHitTestKind::Client:           ht = HTCLIENT;        break;
        case DxuiHitTestKind::Caption:          ht = HTCAPTION;       break;
        case DxuiHitTestKind::SystemMenu:       ht = HTSYSMENU;       break;
        case DxuiHitTestKind::MinButton:        ht = HTMINBUTTON;     break;
        case DxuiHitTestKind::MaxButton:        ht = HTMAXBUTTON;     break;
        case DxuiHitTestKind::CloseButton:      ht = HTCLOSE;         break;
        case DxuiHitTestKind::ResizeEdgeLeft:   ht = HTLEFT;          break;
        case DxuiHitTestKind::ResizeEdgeRight:  ht = HTRIGHT;         break;
        case DxuiHitTestKind::ResizeEdgeTop:    ht = HTTOP;           break;
        case DxuiHitTestKind::ResizeEdgeBottom: ht = HTBOTTOM;        break;
        case DxuiHitTestKind::ResizeCornerTL:   ht = HTTOPLEFT;       break;
        case DxuiHitTestKind::ResizeCornerTR:   ht = HTTOPRIGHT;      break;
        case DxuiHitTestKind::ResizeCornerBL:   ht = HTBOTTOMLEFT;    break;
        case DxuiHitTestKind::ResizeCornerBR:   ht = HTBOTTOMRIGHT;   break;
    }

    return ht;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AcquirePopup
//
//  LIFO pool reuse. The first AcquirePopup() call seeds the pool to
//  its initial size (3). When every popup is currently checked out
//  a new DxuiPopupHost is created on demand; otherwise the last
//  idle instance is returned. Production-mode pool entries share
//  the host's D3D device; if the host has no device (synthetic /
//  test mode) the popup is wired up via InitializeForTest() so the
//  dismiss / chain / placement state machinery still works
//  headlessly.
//
//  Ownership model: m_popupPool owns every DxuiPopupHost the host
//  has ever created (idle + active). m_popupActive is a parallel
//  vector of raw pointers naming the currently checked-out ones.
//  Pool seeding sweeps debug counters (hits / misses) per FR-055.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPopupHost * DxuiHwndSource::AcquirePopup()
{
    DxuiPopupHost  *  popup  = nullptr;



    DXUI_ASSERT_UI_THREAD();

    // Seed the pool on the very first acquire.
    if (m_popupPool.empty())
    {
        for (size_t i = 0; i < s_kPopupPoolInitialSize; ++i)
        {
            std::unique_ptr<DxuiPopupHost>  fresh = std::make_unique<DxuiPopupHost>();

            InitializePooledPopup (fresh.get());
            m_popupPool.push_back (std::move (fresh));
        }
    }

    // Walk the pool in LIFO order looking for an idle instance. `popup` in the
    // condition stops at the FIRST idle one -- without it every idle entry
    // would be checked out and pushed onto m_popupActive.
    for (size_t i = m_popupPool.size(); popup == nullptr && i-- > 0; )
    {
        bool  active = false;

        for (DxuiPopupHost * a : m_popupActive)
        {
            if (a == m_popupPool[i].get()) { active = true; break; }
        }

        if (!active)
        {
            popup = m_popupPool[i].get();
            m_popupActive.push_back (popup);
#ifdef _DEBUG
            m_popupHits++;
#endif
        }
    }

    // Every pool entry is in use — grow on demand.
    if (popup == nullptr)
    {
        std::unique_ptr<DxuiPopupHost>  fresh = std::make_unique<DxuiPopupHost>();

        InitializePooledPopup (fresh.get());
        popup = fresh.get();
        m_popupPool.push_back (std::move (fresh));
        m_popupActive.push_back (popup);
#ifdef _DEBUG
        m_popupMisses++;
#endif
    }

    // A size measured before the popup opens is in this window's typography,
    // or in the one pinned for popups.
    popup->SetTypographyWindow (m_hwnd);
    popup->SetPinnedTypography (m_pinnedPopupTypography);

    return popup;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PinPopupTypography
//
//  The open popups, and each popup acquired until the pin is removed, are
//  measured and drawn in the typography; with none, they go back to this
//  window's.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::PinPopupTypography (const DxuiTextRenderer::Typography * typography)
{
    m_pinnedPopupTypography = typography;

    for (DxuiPopupHost * popup : m_popupActive)
    {
        if (popup != nullptr)
        {
            popup->SetPinnedTypography (typography);
            popup->MarkDirty();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkPopupsDirty
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::MarkPopupsDirty()
{
    for (DxuiPopupHost * popup : m_popupActive)
    {
        if (popup != nullptr)
        {
            popup->MarkDirty();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleasePopup
//
//  Returns a previously-acquired popup to the idle set. The popup
//  remains owned by m_popupPool and is reused on the next Acquire.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ReleasePopup (DxuiPopupHost * popup)
{
    DXUI_ASSERT_UI_THREAD();

    if (popup != nullptr)
    {
        if (popup->IsOpen())
        {
            popup->Close (0);
        }

        for (size_t i = 0; i < m_popupActive.size(); ++i)
        {
            if (m_popupActive[i] == popup)
            {
                m_popupActive.erase (m_popupActive.begin() + (ptrdiff_t) i);
                break;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPopupRenderDevice
//
//  Supplies the device/context an adopt-mode host's popup pool should
//  use (the consumer's renderer owns them). Stored non-owning.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetPopupRenderDevice (ID3D11Device         * device,
                                           ID3D11DeviceContext  * context)
{
    DXUI_ASSERT_UI_THREAD();

    m_popupDevice  = device;
    m_popupContext = context;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializePooledPopup
//
//  Initializes one pooled popup for production rendering when a real
//  device/context/HINSTANCE are available, else falls back to headless
//  test mode. Full-ownership hosts use m_device/m_context; adopt-mode
//  hosts use the device set via SetPopupRenderDevice.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::InitializePooledPopup (DxuiPopupHost * popup)
{
    ID3D11Device         *  device   = m_device  ? m_device.Get()  : m_popupDevice.Get();
    ID3D11DeviceContext  *  context  = m_context ? m_context.Get() : m_popupContext.Get();
    HRESULT                 hr       = S_OK;



    DXUI_ASSERT_UI_THREAD();

    if (device != nullptr && context != nullptr && m_hInstance != nullptr)
    {
        hr = popup->Initialize (m_hInstance, device, context);
        if (FAILED (hr))
        {
            popup->InitializeForTest();
        }
    }
    else
    {
        popup->InitializeForTest();
    }
}
