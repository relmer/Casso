#pragma once

#include "Pch.h"
#include "DxuiRenderTarget.h"
#include "Window/DxuiDeviceWatch.h"
#include "Core/DxuiPanel.h"
#include "Core/DxuiFocusManager.h"
#include "Core/DxuiDpiScaler.h"
#include "Core/DxuiFrameRate.h"
#include "Render/DxuiPainter.h"
#include "Render/DxuiTextRenderer.h"


class DxuiPopupHost;
class DxuiPopupMenu;
class IDxuiHostClient;
class DxuiCaptionBar;
struct DxuiTitleChip;
class DxuiTooltip;
struct DxuiTypographySpec;

// Opaque declaration rather than including IDxuiHostClient.h: this header keeps
// the client interface to a forward declaration (it only ever holds a pointer),
// and the dispatch helpers below need the enum in their signatures. `enum class`
// without an explicit base is `: int`, which is what the definition uses too.
enum class DxuiMessageResult;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWindowPlacement
//
//  Where a window opens, for the callers that will not take the OS cascade.
//  The cascade ignores the owner entirely, and a WS_POPUP window does not
//  even get one -- CW_USEDEFAULT means 0,0 for a popup -- so anything that
//  belongs near the window that raised it has to say so.
//
//  Each owner-relative mode is clamped to the OWNER's monitor work area, so
//  none of them can put a window on a neighboring monitor, split it across
//  two, or slide it under the taskbar.
//
////////////////////////////////////////////////////////////////////////////////

enum class DxuiWindowPlacement
{
    Default,           // the OS cascade (0,0 for a WS_POPUP window)
    BesideOwnerLeft,   // flush against the owner's left edge, its right when the left will not fit
    BesideOwnerRight,  // flush against the owner's right edge, its left when the right will not fit
    CenteredOnOwner,   // centered on the owner's frame -- where a modal belongs
    CenteredOnScreen,  // centered on the work area, for a window with no owner to sit near
    BelowAnchorRect,   // centered below placementAnchorRectPx, lifted and shifted only enough to fit
};


//  What FitWindowToWorkArea may change. A DPI change can arrive in the middle
//  of a drag across monitors, where moving the window would fight the user.
enum class DxuiWorkAreaFit
{
    SizeAndPosition,   // no larger than the work area, and inside it
    SizeOnly,          // no larger than the work area, top-left kept
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource
//
//  Top-level Win32 host window that owns the HWND, the D3D11 device,
//  the DXGI swap chain, the painter / text renderer pair, and the
//  root DxuiPanel for one custom-chromed application window.
//
//  Construction modes:
//      Full ownership (default ctor + Create) — registers a window
//          class, calls CreateWindowEx, owns + tears down everything.
//          This is the Phase 7 surface.
//      Test mode (synthetic-root ctor) — no HWND, no device, no swap
//          chain. Lets unit tests drive ClassifyHitForTest() against
//          a hand-built root panel. See the synthetic-root ctor
//          overload below.
//
//      Adopt mode (CreateInAdoptMode) — wraps an existing HWND
//          whose lifecycle, swap chain, and D3D device the caller
//          continues to own. The host classifies NC hits (with an
//          optional caller-supplied hit-test delegate) and tracks
//          DPI / theme for its internal panel tree. The caller's
//          WndProc forwards each message through HandleMessage and
//          uses the bool return value to decide whether to return
//          immediately or fall through to the legacy logic.
//
//  WM_NCHITTEST classification order:
//      1. The eight resize edges, sized off CreateParams::
//         resizeBorderDip and the current DPI.
//      2. Front-to-back walk of the root panel tree; the first
//         visible IDxuiControl whose bounds contain the point gets
//         to ClassifyHit(). DxuiHitTestKind::MaxButton translates to
//         HTMAXBUTTON so Win11 fires the snap-layouts popover.
//
//  All public methods are called on the UI thread (FR-083); every
//  public entry asserts this in debug builds.
//
////////////////////////////////////////////////////////////////////////////////



enum class DxuiHwndSourceBackdrop
{
    None,
    Mica,
    MicaAlt,   // the tabbed-window backdrop, more strongly tinted; File Explorer's
};



//
//  Host-owned caption style. When not None, DxuiHwndSource builds and
//  owns an internal DxuiCaptionBar (gradient + app icon + title text +
//  system buttons) at the top of the client area, classifies / paints /
//  routes it itself, and exposes it to the consumer only through a
//  SetWindowText-like API (SetTitle / SetCaptionIcon). The consumer
//  never adopts or positions a caption object. Standard = min/max/close;
//  CloseOnly = a single close button (fixed-size dialogs / tool windows).
//
enum class DxuiCaptionStyle
{
    None,
    Standard,
    CloseOnly,
    MaxClose,       // maximize + close: a resizable dialog that is never minimized alone
};



class DxuiHwndSource : public DxuiRenderTarget
{
public:
    struct CreateParams
    {
        std::wstring             title;
        HINSTANCE                hInstance        = nullptr;
        HWND                     ownerHwnd        = nullptr;
        bool                     borderless       = true;
        bool                     resizable        = true;
        bool                     frameless        = false;   // no frame at all: the client area is the whole window
        bool                     roundedCorners   = true;
        bool                     darkMode         = true;
        DxuiHwndSourceBackdrop   backdrop         = DxuiHwndSourceBackdrop::Mica;
        float                    resizeBorderDip  = 6.0f;
        SIZE                     initialSizeDip   = { 1024, 768 };

        // Optional class-name override. When non-null, the host
        // registers its WNDCLASS under this name instead of the
        // auto-generated per-instance "DxuiHwndSource_<serial>_<ptr>"
        // string. Lets a consumer keep a stable, identifiable class
        // name (e.g. "CassoWindow") for tooling / Spy++ / window
        // enumeration / regression-tracking purposes.
        LPCWSTR                  classNameOverride        = nullptr;

        // Optional pre-computed window-pixel placement. When
        // useInitialWindowRectPx is true, Create() passes the rect's
        // (left, top, right-left, bottom-top) directly to
        // CreateWindowExW and SKIPS the initialSizeDip → pixel
        // conversion. Lets the caller restore a saved placement
        // verbatim, or pre-compute frame-inclusive dimensions via
        // AdjustWindowRectExForDpi against a bespoke style mask.
        bool                     useInitialWindowRectPx   = false;
        RECT                     initialWindowRectPx      = {};

        // Optional app icons. When non-null, applied to the HWND
        // after CreateWindowEx via WM_SETICON. ICON_BIG drives the
        // Alt-Tab and taskbar icon plus Win32 MessageBox dialog
        // titles; ICON_SMALL drives the caption icon. Caller retains
        // ownership and lifetime — typically these are LR_SHARED
        // HICONs from LoadImageW so no cleanup is needed.
        HICON                    appIconBig               = nullptr;
        HICON                    appIconSmall             = nullptr;

        // DXGI present sync interval (default 1 = wait for vblank).
        // An animating window sharing the UI thread with another
        // vsynced present should use 0 so the thread doesn't stack
        // two vblank waits per frame; windowed flip-model presents
        // are composed by DWM at vsync either way, so 0 doesn't tear.
        UINT                     presentSyncInterval      = 1;

        // When true, the swap chain holds one frame at most, and each paint
        // waits for the frame before it to leave the queue before it draws.
        // A frame is then drawn a steady two vsyncs before it is seen, so an
        // animation that reads the clock as it draws moves evenly on screen.
        // Left to queue three, frames drawn back to back, as several paints
        // for one input are, read times milliseconds apart and are shown a
        // vsync apart, and the animation crawls before it catches up.
        bool                     paceFrames               = false;

        // When true (the default), Create() stands up a D3D11 device
        // + DXGI flip-discard swap chain on the host HWND so the
        // internal panel tree paints through GetSwapChain() /
        // GetBackBufferRtv(). Set false when the consumer renders
        // through its own swap chain (e.g. a child render-surface
        // HWND) and does not want Dxui creating an unused swap chain
        // on the parent. With this flag false, GetDevice() /
        // GetContext() / GetSwapChain() / GetBackBufferRtv() all
        // return nullptr and the consumer is responsible for its own
        // rendering pipeline.
        bool                     createSwapChain          = true;

        // Host-owned caption (the SetWindowText model). When not None,
        // Create() builds an internal DxuiCaptionBar at the top of the
        // client area; the consumer drives it only via SetTitle /
        // SetCaptionIcon and lays its own content out below
        // GetCaptionHeightPx(). Default None preserves the legacy path
        // where the consumer adopts its own title-bar control.
        DxuiCaptionStyle         captionStyle             = DxuiCaptionStyle::None;

        // When true (and a host caption exists), the host lays its
        // content root out in the client region BELOW the caption strip
        // instead of the full client rect. Use for content-hosting
        // windows (dialogs, tool windows) whose root should not slide
        // under the caption. Default false preserves the full-bleed
        // behavior the main window relies on (it composites the emulator
        // viewport under an overlay caption).
        bool                     insetRootBelowCaption    = false;

        // When true, the host creates a composited-transparent window
        // instead of an opaque one: WS_EX_NOREDIRECTIONBITMAP on the
        // HWND, a composition swap chain (CreateSwapChainForComposition)
        // with DXGI_ALPHA_MODE_PREMULTIPLIED, and an IDCompositionDevice
        // /Target/Visual tree bound to the HWND. This lets the window
        // blend per-pixel over whatever is behind it (e.g. a see-through
        // settings overlay floating over the emulator). Requires
        // createSwapChain == true. Default false = the opaque
        // flip-discard CreateSwapChainForHwnd path.
        bool                     composited               = false;

        // When true, the window keeps its frame and draws through a
        // composition swap chain over its system backdrop: the frame is
        // extended across the whole client area and each frame clears to
        // transparent, so the backdrop (Mica) shows wherever the content
        // paints nothing. Unlike composited, the window stays framed,
        // because the frame is what DWM draws the backdrop into.
        bool                     drawOverBackdrop         = false;

        // When true, the window is created WITHOUT stealing activation:
        // CreateWindowEx activates a new top-level captioned window even
        // when it is created hidden, which yanks keyboard focus off the
        // creator mid-keystroke (the auto-opened print preview ate the
        // guest's Enter key-UP, leaving the emulated key latched and
        // auto-repeating forever). The window is created with
        // WS_EX_NOACTIVATE and the bit is stripped right after creation,
        // so it behaves like any normal window from then on; a caller
        // that wants it focused shows it with an activating Show().
        bool                     createNoActivate         = false;

        // When true, the window is a tool window (WS_EX_TOOLWINDOW): it has
        // no taskbar button and is left out of Alt+Tab, as a floating pane
        // owned by its main window is. Default false = an app window.
        bool                     toolWindow               = false;

        // Where the window opens. The owner-relative modes need a window
        // to measure against and degrade to CenteredOnScreen without one.
        // Ignored when useInitialWindowRectPx supplies a placement
        // outright.
        DxuiWindowPlacement      placement                = DxuiWindowPlacement::Default;

        // The window `placement` measures against, when that is not the
        // owner. Ownership and placement are separate questions: the
        // printer preview is a PEER of the emulator window (owning it
        // would z-lock it above Casso forever) yet still wants to open
        // beside it. Defaults to ownerHwnd when null.
        HWND                     placementAnchorHwnd      = nullptr;

        // The screen rect BelowAnchorRect opens under -- a control inside
        // the owner rather than the owner's whole frame. Ignored by every
        // other mode.
        RECT                     placementAnchorRectPx    = {};

        // Shrink the initial size to the work area of the monitor the window
        // opens on, so a tall dialog on a small or scaled display keeps its
        // bottom edge above the taskbar. Only for content that can scroll or
        // reflow into less room. Ignored when useInitialWindowRectPx is set.
        bool                     fitToWorkArea            = false;
    };


    DxuiHwndSource  ();
    ~DxuiHwndSource ();

    HRESULT  Create            (const CreateParams & params);
    void     Destroy           ();

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). Given a window's current screen rect and its monitor's
    //  work area, returns the top-left after shifting the window the
    //  minimum needed to sit fully inside `work` — pinning to work's top /
    //  left when the window is larger than the work area on an axis. A
    //  window that already fits keeps its position (no re-centering).
    //  Create() applies this to CW_USEDEFAULT dialogs so a cascade never
    //  leaves the bottom button row under the taskbar.
    //
    static POINT  ClampToWorkArea  (const RECT & windowRect, const RECT & work);

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). Returns `windowSizePx` reduced on each axis to the size of
    //  `work`. A size that already fits comes back unchanged.
    //
    static SIZE   FitSizeToWorkArea (const SIZE & windowSizePx, const RECT & work);

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). The visible frame FitWindowToWorkArea moves a window to:
    //  `visible` reduced to the work area on each axis, and then, for
    //  SizeAndPosition, moved the minimum needed to sit inside it.
    //
    static RECT   FitVisibleRectToWorkArea (const RECT & visible, const RECT & work, DxuiWorkAreaFit fit);

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). Reduces `info`'s minimum track size to the work area plus
    //  the window's invisible `border`, so no minimum, the application's or
    //  the system's, keeps a window larger than the screen it is on. The
    //  maximum is left alone: maximizing is clamped to it, and a maximized
    //  window overhangs the work area by its frame.
    //
    static void   ClampMinTrackToWorkArea (MINMAXINFO & info, const RECT & work, const RECT & border);

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). The rect a window takes on a DPI change: `newMonitor` for a
    //  window that covered `oldMonitor` exactly, so fullscreen stays
    //  fullscreen, and `suggested` for any other.
    //
    static RECT   GetDpiChangeRect (const RECT & window, const RECT & oldMonitor, const RECT & suggested, const RECT & newMonitor);

    //
    //  NO WINDOW IS EVER LARGER THAN ITS MONITOR'S WORK AREA. Reduces the
    //  window to the work area on each axis, then shifts it inside, in one
    //  SetWindowPos; a window that already fits is left alone. Content that
    //  does not fit the result scrolls, which is the only remedy that keeps
    //  the whole frame reachable.
    //
    //  Every path that sizes a window ends here: creation, a restored
    //  placement, and the rect Windows suggests on a DPI change, which
    //  scales a window by the ratio of the two monitors and so can hand
    //  back one larger than the screen it just arrived on.
    //
    //  A minimum track size never holds a window larger than this: every
    //  window's minimum yields to its monitor's work area (see
    //  ClampMinTrackToWorkArea), since WM_GETMINMAXINFO outranks
    //  SetWindowPos.
    //
    //  Maximized, minimized and fullscreen windows are left alone: the first
    //  two are sized by Windows, and fullscreen covers the taskbar by design.
    //
    static void   FitWindowToWorkArea (HWND hwnd, DxuiWorkAreaFit fit = DxuiWorkAreaFit::SizeAndPosition);

    //
    //  The window's rect in screen pixels, its fit to the work area, and the
    //  mouse capture. A host with no window has a rect and a capture flag
    //  instead, and fits the rect to the work area the reader returns for it,
    //  or to a 1920x1080 area at the origin without a reader. A test moves
    //  and captures such a window with no call to the system.
    //
    using WorkAreaReader = std::function<RECT (const RECT & windowRectPx)>;

    RECT  GetWindowRectPx   () const;
    void  SetWindowRectPx   (const RECT & rectPx);
    void  FitToWorkArea     (DxuiWorkAreaFit fit);
    void  SetWorkAreaReader (WorkAreaReader reader) { m_readWorkArea = std::move (reader); }
    void  CaptureMouse      ();
    void  ReleaseMouse      ();
    bool  HasMouseCapture   () const;

    //
    //  Which side of the owner PlaceBesideOwner tries first. The other
    //  side is the fallback, so this is a preference, not a demand.
    //
    enum class OwnerSide
    {
        Left,
        Right,
    };

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). Returns the top-left for a window of `windowSizePx`
    //  placed beside `ownerRect`: flush against the `preferred` side of
    //  the owner when the whole frame then fits in `work`, else flush
    //  against the other side, else overlapping the owner on whichever
    //  side has more room, pinned to that edge of `work` so the overlap
    //  is as small as the monitor allows. `work` is the OWNER's monitor
    //  work area, so the result never lands on a second monitor or under
    //  the taskbar. Tops align with the owner, then clamp.
    //
    static POINT  PlaceBesideOwner (const RECT & ownerRect, const SIZE & windowSizePx, const RECT & work,
                                    OwnerSide preferred);

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). Returns the top-left for a window of `windowSizePx`
    //  centered on `ownerRect`, then clamped into `work` -- the OWNER's
    //  monitor work area, so an owner hanging off a screen edge, or one
    //  larger than the window's monitor, still yields a whole dialog
    //  above the taskbar rather than a half-visible one.
    //
    static POINT  CenterOnOwner    (const RECT & ownerRect, const SIZE & windowSizePx, const RECT & work);

    //
    //  Pure placement geometry (no Win32 calls, so it is unit-tested
    //  directly). Returns the top-left for a window of `windowSizePx`
    //  horizontally centered on `anchorRect` with its top at the anchor's
    //  bottom. A window that would run past the bottom of `work` is lifted
    //  only as far as it takes to fit, and one that would run past either
    //  side is shifted only as far as it takes to fit.
    //
    static POINT  PlaceBelowRect   (const RECT & anchorRect, const SIZE & windowSizePx, const RECT & work);

    //
    //  Adopt mode — wrap an existing HWND that the caller continues
    //  to own. The host does NOT call CreateWindow / DestroyWindow
    //  and does NOT create a swap chain or D3D device; the caller's
    //  existing rendering pipeline runs unmodified. The caller's
    //  WndProc forwards messages through HandleMessage(); the host
    //  classifies NC hits (via the optional SetHitTestDelegate
    //  plug-in) and propagates DPI / theme to its internal panel
    //  tree. Tests may pass nullptr for existingHwnd to drive the
    //  classifier without standing up a real top-level window.
    //
    //  The source a window belongs to, for a widget that holds only its
    //  window's handle; null for a window this class does not run.
    static DxuiHwndSource *  FromHwnd (HWND hwnd);

    static HRESULT  CreateInAdoptMode  (HWND                              existingHwnd,
                                        const CreateParams              & params,
                                        std::unique_ptr<DxuiHwndSource> & outHost);

    //
    //  Adopt-mode hit-test plug-in. The delegate is invoked from
    //  WM_NCHITTEST with the original screen-space mouse position
    //  before the framework's resize-edge / panel-tree classifier
    //  runs. Returning anything other than HTNOWHERE wins. Lets a
    //  consumer plug in its bespoke caption / system-button hit-
    //  testing without first reshaping its chrome onto DxuiCaptionBar.
    //
    void  SetHitTestDelegate  (std::function<LRESULT (POINT ptScreen)> delegate);

    //
    //  Public WndProc forwarder for adopt-mode consumers. Returns
    //  true when Dxui owns the message end-to-end (caller returns
    //  outResult immediately); returns false to let the caller's
    //  WndProc keep handling it (and ultimately fall through to
    //  DefWindowProc). Routes WM_NCCALCSIZE / WM_NCHITTEST through
    //  Dxui; observes WM_DPICHANGED / WM_SETTINGCHANGE /
    //  WM_THEMECHANGED / WM_DWMCOLORIZATIONCOLORCHANGED for tree-
    //  side DPI + theme propagation without claiming the message.
    //
    bool  HandleMessage  (UINT msg, WPARAM wp, LPARAM lp, LRESULT & outResult);

    HWND                   GetHwnd   () const { return m_hwnd; }
    DxuiPanel            & GetRoot   ()       { return *GetRootPanel(); }
    const DxuiDpiScaler  & GetScaler () const { return m_scaler; }

    //  Where the placement this window was created with puts a frame of
    //  `windowSizePx`. False for a Default placement, or when the system
    //  will not say where the anchor or its monitor is.
    bool  TryGetPlacementForSize (const SIZE & windowSizePx, POINT & outTopLeft) const;

    //  The window returned to the size it was created at, about its center on
    //  the monitor it is on, for a "Default size" command.
    HRESULT  RestoreInitialPlacement();

    //  The rect of the system button (minimize, maximize, close) under a
    //  screen point, in client pixels -- the space a tooltip anchor takes.
    //  False when the point is over no system button.
    bool                GetNcSystemButtonRectPx (POINT screenPx, RECT & outClientPx) const;
    void                SetTheme                (const IDxuiTheme * theme);
    const IDxuiTheme  * GetTheme                () const { return m_theme; }

    //  The theme's typography, attached to the window so the window, its
    //  popups and the windows it owns draw in it.
    const DxuiTextRenderer::Typography &  GetTypography () const { return m_typography; }

    //  Sets a typography's body face, glow and glyph color from a theme's
    //  spec. A spec without font bytes is the system face.
    static void  ApplyTypographySpec (const DxuiTypographySpec & spec, DxuiTextRenderer::Typography & typography);

    //  The one menu this window raises for a right-click, created on first
    //  use. Owned here so every context menu in the window shares one popup
    //  and one set of callbacks; see DxuiContextMenu::Show.
    DxuiPopupMenu &  GetContextMenu ();

    //
    //  Host-owned caption (SetWindowText model). Active only when the
    //  window was created with CreateParams::captionStyle != None.
    //  SetTitle drives both the Win32 window text (so Alt-Tab / taskbar
    //  stay correct) and the internal DxuiCaptionBar; SetCaptionIcon
    //  feeds the caption's app-icon glyph (premultiplied BGRA, as from
    //  LoadImage + a DIB blit). CaptionHeightPx returns the reserved
    //  top-strip height in physical pixels (0 when no host caption) so
    //  the consumer can lay its own content out beneath it.
    //
    void  SetTitle           (const std::wstring & title, size_t markAt = std::wstring::npos);
    void  SetTitle           (const std::wstring & title, const std::vector<size_t> & marks);
    void  SetTitleChips      (const std::vector<DxuiTitleChip> & chips);
    void  SetCaptionIcon     (std::vector<uint32_t> bgraPremul, int widthPx, int heightPx);
    int   GetCaptionHeightPx () const;

    //  The width in pixels of the resize band along each edge of the client
    //  area. Lay a scrollbar out past it. 0 for a window that isn't resizable
    //  or is maximized.
    int   GetResizeBorderPx  () const;

    //  Resizes the swap chain and lays out the root for a client size the
    //  window is about to take, so a frame at that size can be presented before
    //  the window grows. The next WM_SIZE at that size skips the resize.
    void  PrepareClientSize  (UINT widthPx, UINT heightPx);

    //  Waits until the last presented frame is displayed, bounded to a few
    //  compositions. Call after presenting a prepared frame and before the
    //  window grows.
    void  WaitForFrameShown  ();

    // Hides the host-owned caption strip outright (fullscreen
    // presentations): it stops painting, reserves no height, and routes no
    // NC mouse. No-op on a window without a host caption; the consumer's
    // next layout pass picks up the height change.
    void          SetCaptionVisible (bool visible) { m_captionVisible = visible; }

    // A consumer control shown in the host caption, left of the system
    // buttons (see DxuiCaptionBar::SetAccessory). Non-owning; pass null to
    // remove it before the control is destroyed. No-op without a host caption.
    void  SetCaptionAccessory        (IDxuiControl * accessory);
    void  SetCaptionAccessoryWidth   (int widthDip);
    int   GetCaptionReservedWidthDip () const;

    // Turns the resize borders off and on at runtime. A window that has gone
    // borderless-fullscreen fills the monitor and has nothing to resize TO:
    // its edges are screen edges, and the classifier would still hand back
    // HTBOTTOMRIGHT there, letting a drag at the corner pull the window down
    // to a fraction of the screen with no caption left to fix it with.
    void          SetResizable (bool resizable) { m_params.resizable = resizable; }

    //
    //  Adopt-mode caption hooks. A full-ownership host paints + lays out
    //  + routes the caption itself; an adopt-mode host owns no paint pump
    //  and no NC-mouse stream, so the consumer drives these from its own
    //  render loop / WndProc: RenderCaption inside its paint pass,
    //  LayoutCaptionForClient on WM_SIZE. Both no-op when there is no
    //  host caption. (Caption NC-mouse routing is handled inside
    //  HandleMessage when a caption exists.)
    //
    void          RenderCaption          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void          LayoutCaptionForClient (const RECT & clientPx);

    //
    //  Replace the host's root panel with a caller-supplied panel.
    //  Lets a consumer install a fully-assembled content tree (e.g.
    //  a SettingsWindow content panel) as the host's
    //  paint / hit-test / focus / accessibility root without going
    //  through `GetRoot().Add<...>()` piece-by-piece. The previous root
    //  (and everything under it) is destroyed.
    //
    //  When `m_hwnd` already exists the new panel's bounds are
    //  recomputed from the current client rect so it lays out
    //  immediately; otherwise the next WM_SIZE / Create() drives
    //  layout. In synthetic mode the panel inherits the previous
    //  root's bounds.
    //
    //  Passing nullptr asserts in debug; release builds silently
    //  drop the call. (The host always has a root panel.)
    //
    void          SetContentPanel (std::unique_ptr<DxuiPanel> panel);

    //
    //  Install a NON-owning content root. Unlike SetContentPanel (which
    //  takes ownership), this points the host's paint / layout / focus /
    //  hit-test / accessibility pump at an externally-owned DxuiPanel --
    //  used by DxuiWindow, which IS its own content root (it derives from
    //  DxuiPanel) while owning this host as its backend. When set, the ref
    //  shadows the owned root everywhere the pump consumes the root; the
    //  owned root is left intact but unused. Passing nullptr reverts to the
    //  owned root. When `m_hwnd` exists the ref is laid out + focus-attached
    //  immediately from the current client rect.
    //
    void          SetContentRootRef (DxuiPanel * root);

    //
    //  Convenience wrappers around `::SetTimer` / `::KillTimer` for
    //  consumers that want WM_TIMER ticks dispatched through
    //  `IDxuiHostClient::OnTimer`. Both methods assert the host
    //  owns a real HWND (full-ownership mode after Create()); in
    //  synthetic / adopt-without-HWND modes they no-op in release.
    //  Tests should drive `OnTimer` directly rather than relying
    //  on the OS timer queue.
    //
    HRESULT       SetTimer       (UINT_PTR timerId, UINT intervalMs);
    HRESULT       KillTimer      (UINT_PTR timerId);

    //
    //  Arm / disarm the modal keep-alive tick (the WM_ENTERSIZEMOVE
    //  mechanism, made public) around a modal dialog loop run on this
    //  thread, so `IDxuiHostClient::OnModalLoopTick` keeps chrome
    //  animation and the printer preview running while the dialog's
    //  GetMessage loop owns the thread. Begin ticks once immediately.
    //  The pairs can nest: the tick runs until the outermost End.
    //
    void          BeginModalKeepAlive   ();
    void          EndModalKeepAlive     ();
    bool          IsModalKeepAliveArmed () const { return m_modalKeepAliveDepth > 0 || m_isMoveKeepAliveArmed; }

    //  The tick alone, for the system's move and size loop.
    void          ArmMoveKeepAlive      ();
    void          DisarmMoveKeepAlive   ();

    //
    //  Install an optional client object that receives the Win32
    //  messages the host does not own end-to-end (commands,
    //  keyboard input, painting, timers, ...). The host stores a
    //  non-owning pointer; the client must outlive the host or
    //  call SetClient(nullptr) before destruction. Passing
    //  nullptr clears any previously-installed client.
    //
    void          SetClient     (IDxuiHostClient * client);

    //
    //  Externally-driven windows (repainted every frame by an owning
    //  render loop, e.g. the printer preview) can suppress the
    //  auto-InvalidateRect the wheel handlers issue on a handled scroll.
    //  A precision-touchpad scroll floods the queue with wheel messages;
    //  invalidating per message spawns a WM_PAINT per message and lets the
    //  paint work starve the loop's own frame pump. With this set the owner
    //  is responsible for repainting (it already does, every frame).
    //
    void          SetSuppressInputInvalidate (bool suppress) { m_suppressInputInvalidate = suppress; }

    void          SetDefaultProcForTest      (std::function<LRESULT (HWND, UINT, WPARAM, LPARAM)> defaultProc);

    //
    //  Called in place of ShutdownBlockReasonCreate, and of
    //  ShutdownBlockReasonDestroy with a null reason.
    //
    void          SetSessionBlockForTest     (std::function<void (LPCWSTR reason)> setSessionBlock) { m_setSessionBlockForTest = std::move (setSessionBlock); }
    void          SetTrackMouseEventForTest  (std::function<BOOL (TRACKMOUSEEVENT *)> trackMouseEvent);

    //
    //  Test seams for the paint-pump-ownership gate. The host drives
    //  the root panel's layout on resize / DPI change ONLY when it
    //  owns its paint pump (full-ownership mode with a live swap
    //  chain). In adopt mode -- or full-ownership mode created with
    //  createSwapChain = false -- the consumer owns chrome layout and
    //  the host must not run a second, competing layout pass.
    //
    void          SetOwnsPaintPumpForTest    (bool ownsPaintPump) { m_ownsPaintPump = ownsPaintPump; }
    void          SetDpiForTest              (UINT dpi) { m_scaler.SetDpi (dpi); }
    void          RelayoutRootForTest        (const RECT & clientPx) { MaybeRelayoutRoot (clientPx); }

    //  The overlay pass, with a painter and text renderer of the test's:
    //  false when no overlay is up, otherwise true once its paint has run.
    bool          PaintOverlayForTest        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);

    //  A message to the client as the window procedure passes it: whether
    //  the client took it.
    bool          SendClientMessageForTest   (UINT msg, WPARAM wp, LPARAM lp) { LRESULT  result = 0; return DispatchClientMessage (msg, wp, lp, result); }

    //
    //  Shared-device accessors. Full-ownership mode creates the D3D11
    //  device, immediate context, and DXGI flip-discard swap chain on
    //  Create(); these accessors return non-owning pointers so a
    //  consumer (e.g., the Apple ][ framebuffer renderer) can draw
    //  into the same swap chain rather than standing up its own.
    //  Lifetime is bounded by the matching Destroy() call.
    //
    //  In adopt mode and synthetic mode these all return nullptr —
    //  the caller continues to own its own device + swap chain.
    //  Tests must not call these in test mode.
    //
    //  GetBackBufferRtv() returns the host's back-buffer render-target
    //  view, recreated automatically on every WM_SIZE. Consumers that
    //  composite via the BeforePresentHook should bind this RTV (or
    //  one derived from it) themselves; the host's paint pump rebinds
    //  it before walking the panel tree but does NOT guarantee any
    //  particular OM state on hook entry.
    //
    ID3D11Device            * GetDevice        () const { return m_device.Get();    }
    ID3D11DeviceContext     * GetContext       () const { return m_context.Get();   }
    IDXGISwapChain1         * GetSwapChain     () const { return m_swapChain.Get(); }
    ID3D11RenderTargetView  * GetBackBufferRtv () const override { return m_rtv.Get(); }
    // Host-owned text renderer; null in adopt / synthetic mode (host owns no paint pump).
    IDxuiTextRenderer    *  GetTextRenderer    () const { return m_textRenderer.get(); }

    // Frames per second over the last completed second, counted at the
    // PRESENT rather than at the paint: what reached the screen, not what
    // the shell considered drawing. Zero until the first window closes.
    float                   GetFramesPerSecond () const { return m_frameRate.GetFramesPerSecond(); }

    //
    //  Optional before-present hook. Installed by a consumer (e.g.
    //  the Apple ][ framebuffer renderer) that wants to composite
    //  into the host's swap-chain back buffer BEFORE the standard
    //  panel-tree Paint pump runs -- so the chrome paints on top of
    //  the composited content -- and before the host calls Present.
    //  The hook owns a full-buffer write; the panel-tree painter /
    //  text passes are additive and do not clear the RTV. The host
    //  stores the callback; it is invoked once per frame from the
    //  host's WM_PAINT pump. Passing a null function clears any
    //  previously-installed hook.
    //
    void  SetBeforePresentHook  (std::function<void()> hook);
    const std::function<void()> &  BeforePresentHook  () const override { return m_beforePresentHook; }

    //
    //  Optional after-paint hook. Installed by a consumer that wants to
    //  run full-screen shader passes on the back buffer AFTER the root
    //  panel tree has painted but BEFORE Present -- e.g. a settings
    //  live-preview compositor that reads the painted panel, blurs it,
    //  and composes it over a see-through region. The hook receives the
    //  back-buffer RTV and its pixel dimensions. The host stores the
    //  callback; it is invoked once per frame from the WM_PAINT pump.
    //  Passing a null function clears any previously-installed hook.
    //
    void  SetAfterPaintHook  (std::function<void(ID3D11RenderTargetView *, int, int)> hook);

    //
    //  For a consumer that creates resources on GetDevice(). When the system
    //  removes the device, as a driver update does, the host replaces it at
    //  the next frame. `onLost` must release everything made from the old
    //  device and swap chain: Windows doesn't create a second swap chain for
    //  a window while anything refers to the first. `onRestored` makes it all
    //  again from GetDevice(), GetContext() and GetSwapChain(). onLost can be
    //  called more than once before onRestored, when a new device is lost too.
    //  What draws only through the painter and text renderer needs neither.
    //
    void  SetDeviceHooks     (std::function<void()> onLost, std::function<void()> onRestored);

    const std::function<void(ID3D11RenderTargetView *, int, int)> &  AfterPaintHook  () const override { return m_afterPaintHook; }

    //  Set the composited-visual opacity (0..1). No-op unless the window was
    //  created composited (CreateParams::composited). Drives a window-level
    //  translucency effect -- e.g. the Settings sheet fading so the live
    //  emulator shows through while a Display control is being dragged.
    void  SetComposedOpacity (float opacity);

    //  Install a modal-overlay layer -- e.g. the Settings color picker -- that
    //  reads as a dialog above the page. When isActive() returns true the pump
    //  gives paint() its OWN fill+text flush after the page's, so the overlay
    //  composites entirely on top (a plain last-in-batch paint would let page
    //  text bleed through). paint() is handed the same painter / text renderer
    //  / theme the panel tree uses. Null predicates leave the window overlay-free.
    void  SetOverlayHooks  (std::function<bool()> isActive,
                            std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint);

    //  A layer above the page that is not modal -- e.g. a docked pane slid
    //  out over the others. It gets its own fill+text flush after the page's
    //  and before any modal overlay's; input is the window's to route as ever.
    void  SetTopLayerHooks (std::function<bool()> isActive,
                            std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint);

    //  What a drag shows over the window -- a dock site's drop preview and
    //  guides. Its own fill+text flush comes after the top layer's and before
    //  any modal overlay's, so its fills cover the text and pictures of the
    //  page and of the top layer, a pane's images included.
    void  SetDragLayerHooks (std::function<bool()> isActive,
                             std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint);

    //  A layer that moves while the rest of the window stands still, painted
    //  last; while a drag layer or a modal overlay is up, it is not.
    void  SetAnimationLayerHooks (std::function<bool()> isActive,
                                  std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> paint);

    LRESULT  WndProc           (UINT msg, WPARAM wp, LPARAM lp);

    //
    //  Popup pool. Acquire returns an initialized DxuiPopupHost
    //  ready for Show(); Release returns it to the LIFO pool for
    //  reuse. The pool grows on demand (initial size 3). Debug
    //  builds expose hit / miss counters for reuse verification.
    //
    DxuiPopupHost  *  AcquirePopup ();
    void              ReleasePopup (DxuiPopupHost * popup);

    //  The popups open now, and those acquired after, are measured and drawn
    //  in this typography, not this window's, until it is called again with
    //  none, so the menus' face is fixed while the window's face changes.
    void              PinPopupTypography      (const DxuiTextRenderer::Typography * typography);
    bool              IsPopupTypographyPinned () const { return m_pinnedPopupTypography != nullptr; }

    //  Each open popup is drawn again, as after a theme change.
    void              MarkPopupsDirty         ();

    //
    //  Adopt-mode popup device. A full-ownership host seeds its popup
    //  pool from its own m_device/m_context, but an adopt-mode host
    //  (it wraps a foreign HWND and owns no device) has none — its
    //  consumer's renderer does. The consumer calls this after
    //  CreateInAdoptMode so pooled popups can create real swap chains
    //  instead of falling back to headless test mode. Must be called
    //  before the first AcquirePopup(); the device/context must outlive
    //  every popup (close all popups before the renderer is torn down).
    //
    void              SetPopupRenderDevice (ID3D11Device         * device,
                                            ID3D11DeviceContext  * context);

#ifdef _DEBUG
    size_t  GetPopupHits        () const { return m_popupHits;   }
    size_t  GetPopupMisses      () const { return m_popupMisses; }
    size_t  GetPopupPoolSize    () const { return m_popupPool.size(); }
    size_t  GetPopupActiveCount () const { return m_popupActive.size(); }
#endif

#ifdef _DEBUG
    //
    //  Debug-build instrumentation seam — records which DwM knobs were
    //  applied during the last Create(). Lets unit tests / integration
    //  smoke checks verify all four CreateParams DwM bits round-trip
    //  without poking at the live HWND.
    //
    struct DwmAppliedSeam
    {
        bool                    roundedCornersApplied = false;
        bool                    micaBackdropApplied   = false;
        bool                    darkModeApplied       = false;
        bool                    extendFrameApplied    = false;
        DxuiHwndSourceBackdrop  backdropRequested     = DxuiHwndSourceBackdrop::None;
        bool                    roundedRequested      = false;
        bool                    darkRequested         = false;
    };

    const DwmAppliedSeam &  GetDwmSeam  () const { return m_dwmSeam; }
#endif

    //
    //  Synthetic-root constructor for unit tests. No HWND, no device,
    //  no swap chain. Caller hands over an in-memory root panel
    //  (typically containing DxuiCaptionBar + DxuiSystemButton
    //  children with hand-set bounds) and tests drive ClassifyHitForTest
    //  to assert the NC classification falls out correctly.
    //
    DxuiHwndSource (RECT                         clientBoundsDip,
                    float                        resizeBorderDip,
                    std::unique_ptr<DxuiPanel>   root);

    //
    //  Test seam — runs the NC hit-test classifier against a synthetic
    //  client-coordinate point and returns the raw DxuiHitTestKind
    //  (before mapping to HT*). Available in both ownership modes.
    //
    DxuiHitTestKind  ClassifyHitForTest  (POINT clientDip) const;

    //
    //  Static helper — maps a DxuiHitTestKind to the matching Win32
    //  HT* code (HTCLIENT, HTCAPTION, HTMINBUTTON, HTMAXBUTTON,
    //  HTCLOSE, HTLEFT, HTRIGHT, HTTOP, HTBOTTOM, HTTOPLEFT,
    //  HTTOPRIGHT, HTBOTTOMLEFT, HTBOTTOMRIGHT). Exposed publicly so
    //  unit tests can assert the final NC return without instantiating
    //  the full WndProc dispatch.
    //
    static LRESULT  KindToHt            (DxuiHitTestKind kind);
    HRESULT         ShowSystemMenu      (POINT ptScreen);
    void            ClickWindowIcon     (POINT ptScreen);
    bool            IsSystemMenuDropped () const;

    //  A frame of the content last painted under the top layer hook's
    //  drawing. False, with nothing drawn, when the window has to be painted.
    bool            PaintTopLayer       ();
    POINT           GetSystemMenuPoint  () const;
    HMENU           GetWindowSystemMenu () const;
    static HMENU    DropSystemMenuStyle (HWND hwnd);

    //
    //  The extended window style Create gives a window of these params.
    //
    static DWORD  GetExtendedStyle (const CreateParams & params);

    //
    //  Whether an NC mouse message may be claimed by a caption system
    //  button, or has to be left to the window manager. The message's
    //  wParam is the hit code the OS derived from our own WM_NCHITTEST
    //  answer, so a resize code means "the user is starting a resize"
    //  EVEN THOUGH the point may sit on a button -- the corner grab zones
    //  deliberately reach under them.
    //
    //  Public because this predicate IS the top-right-corner contract, and
    //  it is the only part of the NC-mouse path reachable without a real
    //  window: everything around it in HandleNcMouse is HWND bookkeeping
    //  that bails out before the decision in a synthetic host.
    //
    static bool  NcMouseMayHitSystemButton (bool resizable, WPARAM hitTest);

    //  The back buffers' extent for a client extent: a quarter more, and at
    //  least kBufferSparePx more, in steps of 64. They are resized when the
    //  client outgrows them or they are over twice its extent.
    static UINT  GetBufferExtent    (UINT clientPx);
    static bool  IsBufferResizeDue  (SIZE buffersPx, UINT widthPx, UINT heightPx);
    static constexpr UINT  kBufferSparePx = 256;

private:
    void  LayoutSyntheticRoot ();

    static LRESULT CALLBACK  s_WndProcThunk   (HWND, UINT, WPARAM, LPARAM);

    // What EnumResourceNamesW hands back for the exe's first RT_GROUP_ICON.
    // Nested rather than file-scope so the type itself has internal linkage
    // -- a bare struct in a .cpp does not.
    struct FirstIconGroup
    {
        bool      found        = false;
        wchar_t   nameBuf[256] = {};
        LPCWSTR   id           = nullptr;
    };

    static BOOL CALLBACK  FirstIconGroupProc (HMODULE, LPCWSTR, LPWSTR name, LONG_PTR param);
    static HICON          GetDefaultAppIcon  (bool big);

    // Win32 half of every non-Default placement: owner frame + owner
    // monitor work area in, the chosen geometry helper's answer out.
    // With no owner every mode degrades to CenteredOnScreen on the
    // primary monitor. False only when the system will not say where the
    // owner or its monitor is, which leaves the caller on its default
    // placement path.
    static bool           TryGetWindowPlacement (HWND ownerHwnd, const SIZE & windowSizePx,
                                                 DxuiWindowPlacement mode, const RECT & anchorRectPx,
                                                 POINT & outTopLeft);

    // Work area of the monitor a window placed against `anchorHwnd` opens
    // on: the anchor's monitor (its restored rect's, when minimized), or the
    // primary monitor with no anchor. False when the system will not say.
    static bool           TryGetAnchorWorkArea (HWND anchorHwnd, RECT & outWork);

    HRESULT  CreateDevice              (ComPtr<ID3D11Device> & outDevice, ComPtr<ID3D11DeviceContext> & outContext);
    HRESULT  CreateSwapChain           (SIZE sizePx);
    HRESULT  CreateFrameWait           ();
    void     WaitForFrameSlot          ();
    HRESULT  CreateRenderResources     ();
    void     ReleaseRenderResources    ();
    HRESULT  CreateBackBufferRtv       ();

    //  Replacing a device the system removed; see DxuiHwndSourceDevice.cpp.
    void     WatchDevice               ();
    void     NoteDeviceResult          (HRESULT hrResult);
    void     MarkDeviceLost            ();
    bool     EnsureDevice              ();
    HRESULT  RecoverDevice             ();
    void     ReleaseLostDevice         ();
    void     ReleaseBackBufferRtv      ();
    void     ResizeSwapChain           (UINT widthPx, UINT heightPx);
    void     PaintPump                 ();
    void     ApplyDwmConfiguration     ();

    //  DxuiRenderTarget surface contract. The base's RenderFrame (driven from
    //  PaintPump) clears + presents through these; PaintContent walks the panel
    //  tree + caption + modal overlay onto `target`.
    SIZE                  GetBackBufferSizePx  () const override;
    ComPtr<IDXGISurface>  GetBackBufferSurface () const override;
    UINT                  GetTargetDpi         () const override { return m_scaler.GetDpi(); }
    void                  PaintContent         (ID3D11RenderTargetView * target, int widthPx, int heightPx, const IDxuiTheme & theme) override;
    void                  PresentFrame         () override;

    //  One layer above the page, in a fill+text flush of its own.
    using LayerPaintFn = std::function<void (IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)>;

    HRESULT  PaintLayer (ID3D11RenderTargetView * target, int widthPx, int heightPx, const IDxuiTheme & theme, const LayerPaintFn & paint);

    bool  HasAnimationLayer   () const override;
    void  PaintAnimationLayer (ID3D11RenderTargetView * target, int widthPx, int heightPx, const IDxuiTheme & theme) override;

    // What to do with the frame after the client claims a message. Most
    // handlers want nothing; input handlers repaint. `IfNotSuppressed` is the
    // wheel's variant -- a precision touchpad's message flood would otherwise
    // spawn a synchronous repaint per message (see SetSuppressInputInvalidate).
    enum class RepaintOnClaim { No, Yes, IfNotSuppressed };

    // The message pump, split by who owns the message rather than by message
    // number. WndProc itself is then three lines: ask the host, ask the client,
    // else DefaultProc.
    bool  DispatchHostMessage   (UINT msg, WPARAM wp, LPARAM lp, LRESULT & result);
    bool  DispatchClientMessage (UINT msg, WPARAM wp, LPARAM lp, LRESULT & result);
    bool  IsClaimed             (DxuiMessageResult clientResult, RepaintOnClaim repaint);
    bool  IsSessionBlocked      ();
    void  SetSessionBlock       (LPCWSTR reason);

    LRESULT      HandleNcCalcSize            (WPARAM wp, LPARAM lp);
    int          GetMaximizedFramePx         () const;
    LRESULT      HandleNcHitTest             (LPARAM lp);
    LRESULT      HandleNcMouse               (UINT msg, WPARAM wp, LPARAM lp);
    void         UpdateCaptionTip            (UINT msg, WPARAM wp, LPARAM lp);
    void         TickCaptionTip              ();
    LRESULT      DefaultProc                 (UINT msg, WPARAM wp, LPARAM lp);
    BOOL         TrackMouseEventHost         (TRACKMOUSEEVENT * pEvent);
    void         TrackClientMouseLeave       ();
    void         DispatchNcUpToTrackedButton (LPARAM lp);
    void         HandleDpiChanged            (WPARAM wp, LPARAM lp);
    void         ClampMinTrackToMonitor      (MINMAXINFO & info) const;
    void         HandleSize                  (WPARAM wp, LPARAM lp);
    void         HandleSettingChange         ();
    void         HandleThemeChange           ();
    void         MaybeRelayoutRoot           (const RECT & clientPx);
    DxuiPanel  * GetRootPanel                () const { return m_rootRef != nullptr ? m_rootRef : m_root.get(); }
    void         LayoutCaption               (const RECT & clientDip);
    void         RelayoutCaptionNow          ();
    void         BuildCaption                ();
    bool         RouteCaptionNcMouse         (UINT msg, WPARAM wp, LPARAM lp);

    DxuiHitTestKind    ClassifyHitInternal          (POINT clientDip, RECT clientBoundsDip) const;
    bool               HasResizeBand                () const;
    int                GetResizeBorderDip           () const;
    IDxuiControl     * FindNcSystemControlAt        (POINT clientDip) const;
    void               NotifySystemButtonsMaximized (bool maximized);
    void               InitializePooledPopup        (DxuiPopupHost * popup);

    static DxuiHitTestKind  ClassifyResizeEdge (POINT clientDip,
                                                RECT  clientBoundsDip,
                                                int   resizeBorderPx);
    static int              GetDistanceToEdge  (DxuiHitTestKind kind, POINT clientDip, const RECT & clientBoundsDip);

    static void            NotifySystemButtonsMaximizedInTree (IDxuiControl * control, bool maximized);
    static IDxuiControl *  FindNcSystemControlInTree          (IDxuiControl * control, POINT clientDip);


    static constexpr int     s_kMinResizeBorderPx    = 4;
    // Corners get a bigger grab square than the straight edges so the diagonal
    // resize is reliably hittable -- notably the top-right corner, whose thin
    // edge sliver is otherwise swallowed by the close button sitting on it.
    static constexpr int     s_kResizeCornerMult     = 2;
    static constexpr UINT    s_kDefaultDpi           = 96;
    static constexpr LONG    s_kExtendFrameInsetPx   = 1;
    static constexpr size_t  s_kPopupPoolInitialSize = 3;

    // Host-owned WM_TIMER id that runs while the Direct3D device is gone and a
    // new one could not be created yet.
    static constexpr UINT_PTR  s_kDeviceRetryTimerId = 0xDCE3;

    static constexpr DWORD   s_kFrameWaitMs          = 50;   // three frames at 60 Hz; see WaitForFrameSlot
    static constexpr int     s_kMaxShownWaits        = 4;    // compositions; see WaitForFrameShown

    // Distinct per-instance window class names — every Create()
    // generates a fresh class so multiple host windows in one
    // process don't share registration state.
    static inline std::atomic<uint32_t>  s_classSerial { 0 };


    HWND                              m_hwnd               = nullptr;
    HINSTANCE                         m_hInstance          = nullptr;
    std::wstring                      m_className;
    CreateParams                      m_params;
    DxuiDpiScaler                     m_scaler;

    // Ticked from PresentFrame off a QPC delta. m_lastPresentQpc is zero
    // until the first frame, which has no predecessor to be a delta from.
    DxuiFrameRate                     m_frameRate;
    long long                         m_lastPresentQpc = 0;

    //  The window trace's frame statistics since the last line it wrote.
    void                              NoteFrameStats (long long nowQpc, long long frequency);
    long long                         m_inputQpc        = 0;
    long long                         m_statsFromQpc    = 0;
    int                               m_statsFrames     = 0;
    double                            m_statsFrameSumMs = 0.0;
    double                            m_statsFrameMaxMs = 0.0;
    int                               m_statsInputs     = 0;
    double                            m_statsInputSumMs = 0.0;
    double                            m_statsInputMaxMs = 0.0;

    //  The keep-alive tick: Begin calls with no End yet, and a move.
    void                              UpdateKeepAliveTimer ();
    int                               m_modalKeepAliveDepth  = 0;
    bool                              m_isMoveKeepAliveArmed = false;

    // m_device / m_context now live in the DxuiRenderTarget base (protected);
    // this subclass still creates + tears them down in CreateDeviceAndSwapChain
    // / Destroy, and owns the HWND-bound swap chain + back-buffer RTV below.
    ComPtr<IDXGISwapChain1>           m_swapChain;
    ComPtr<ID3D11RenderTargetView>    m_rtv;
    UINT                              m_swapChainFlags     = 0;         // what ResizeBuffers must pass back
    HANDLE                            m_frameWait          = nullptr;   // CreateParams::paceFrames' frame latency waitable
    DxuiDeviceWatch                   m_deviceWatch;
    bool                              m_isDeviceLost       = false;     // until RecoverDevice succeeds
    bool                              m_isRecoveringDevice = false;
    ULONGLONG                         m_nextDeviceTryMs    = 0;         // GetTickCount64
    SIZE                              m_lostBufferPx       = {};        // the lost swap chain's

    // Composited-transparent mode (CreateParams::composited): the HWND
    // carries WS_EX_NOREDIRECTIONBITMAP and the swap chain is bound to
    // the desktop compositor through this DComp visual tree. Null in the
    // default opaque (CreateSwapChainForHwnd) mode.
    ComPtr<IDCompositionDevice>       m_compDevice;
    ComPtr<IDCompositionTarget>       m_compTarget;
    ComPtr<IDCompositionVisual>       m_compVisual;

    // m_painter / m_textRenderer now live in the DxuiRenderTarget base
    // (protected); CreateRenderResources still builds them.
    std::unique_ptr<DxuiPanel>        m_root;
    DxuiPanel *                       m_rootRef            = nullptr;
    std::unique_ptr<DxuiCaptionBar>   m_caption;
    bool                              m_captionVisible     = true;

    //  The client size PrepareClientSize resized the swap chain for, until
    //  the WM_SIZE that matches it, or zero.
    SIZE                              m_preparedClientPx   = {};

    //  The last Alt key-down was a shortcut the client took, so the character
    //  that follows it is not a mnemonic.
    bool                              m_sysKeyClaimed      = false;
    std::unique_ptr<DxuiTooltip>      m_captionTip;
    DxuiFocusManager                  m_focusManager;
    const IDxuiTheme *                m_theme              = nullptr;
    DxuiTextRenderer::Typography      m_typography;
    std::unique_ptr<DxuiPopupMenu>    m_contextMenu;
    HMENU                             m_systemMenu         = nullptr;   // taken before the system menu style is dropped

    bool  m_ownsHwnd                = false;
    bool  m_ownsPaintPump           = false;
    bool  m_suppressInputInvalidate = false;
    bool  m_synthetic               = false;
    bool  m_hasSyntheticCapture     = false;
    bool  m_adoptMode               = false;
    bool  m_classRegistered         = false;

    RECT                              m_syntheticRectPx    = {};
    WorkAreaReader                    m_readWorkArea;

    IDxuiHostClient *                 m_client             = nullptr;

    std::function<LRESULT (POINT)>                         m_hitTestDelegate;
    std::function<void()>                                  m_beforePresentHook;
    std::function<void(ID3D11RenderTargetView *, int, int)> m_afterPaintHook;
    std::function<void()>                                  m_deviceLostHook;
    std::function<void()>                                  m_deviceRestoredHook;
    std::function<bool()>                                                       m_overlayActiveHook;
    std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> m_overlayPaintHook;
    std::function<bool()>                                                       m_topLayerActiveHook;
    std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> m_topLayerPaintHook;
    std::function<bool()>                                                       m_dragLayerActiveHook;
    std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> m_dragLayerPaintHook;
    std::function<bool()>                                                       m_animationLayerActiveHook;
    std::function<void(IDxuiPainter &, IDxuiTextRenderer &, const IDxuiTheme &)> m_animationLayerPaintHook;
    std::function<LRESULT (HWND, UINT, WPARAM, LPARAM)>    m_defaultProcForTest;
    std::function<BOOL (TRACKMOUSEEVENT *)>                m_trackMouseEventForTest;
    std::function<void (LPCWSTR)>                          m_setSessionBlockForTest;
    bool            m_isSessionBlocked         = false;   // Windows has this window's reason for blocking a sign-out
    IDxuiControl  * m_lastHoveredNcControl     = nullptr;
    bool            m_clientMouseLeaveTracking = false;

    // Popup pool (FR-055). Initial size 3; grows on demand. m_popupPool
    // holds LIFO-available instances; m_popupActive holds currently
    // checked-out instances so the host can forward broadcast events
    // (WM_DPICHANGED_BEFOREPARENT) to live popups.
    std::vector<std::unique_ptr<DxuiPopupHost>>  m_popupPool;
    std::vector<DxuiPopupHost *>                 m_popupActive;
    const DxuiTextRenderer::Typography         * m_pinnedPopupTypography = nullptr;

    // Adopt-mode popup device/context (non-owning). Null in
    // full-ownership mode (m_device/m_context are used instead).
    ComPtr<ID3D11Device>                         m_popupDevice;
    ComPtr<ID3D11DeviceContext>                  m_popupContext;
#ifdef _DEBUG
    size_t                                       m_popupHits   = 0;
    size_t                                       m_popupMisses = 0;
#endif

#ifdef _DEBUG
    DwmAppliedSeam                    m_dwmSeam;
#endif
};
