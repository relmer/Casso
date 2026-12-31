#pragma once

#include "Devices/Printer/PrinterViewport.h"
#include "Devices/Printer/RgbaImage.h"
#include "PrinterStatusBand.h"
#include "PrinterToolbar.h"


struct CassoTheme;
class  PrintRaster;
class  PrinterChromeFocus;
class  PrinterWorker;
class  Printer3DScene;
class PrinterPaperView;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel
//
//  A DxuiWindow that shows the emulated
//  printer's output and doubles as print preview (FR-020): a live ~1-page
//  viewport (FR-033) follows the print head as printing proceeds -- earlier
//  pages scroll out of view as if folded into the tray -- with a toolbar to
//  print, save, copy, feed a page or discard, and a status bar with the
//  printer's state, the page and the zoom.
//
//  The viewport is the pure PrinterViewport state machine; per frame the shell
//  calls RefreshLive, which snapshots ONLY the visible row span from the drain
//  worker (never the whole strip) and re-renders it -- so preview memory and
//  per-frame cost stay flat no matter how long the banner grows (SC-010).
//  Wheel / touch / Up-Down scroll earlier pages back into view; ~2 s idle
//  snaps back to the currently printing row. Toolbar actions fan back out
//  through the ActionFn callbacks, which the shell routes to the existing
//  delivery commands.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterPanel : public DxuiWindow
{
public:
    // Read an embedded RCDATA resource into a string; empty on failure.
    // Public because the desk scene loads its device models through the
    // same path.
    static std::string  LoadTextResource (int resourceId);

    // The same ladder for a BINARY resource, handed back as a view rather
    // than a copy. The baked meshes are tens of megabytes and the reader
    // only walks them, so copying one into a vector first would be the
    // largest allocation in startup and would buy nothing.
    static std::span<const uint8_t>  LoadBinaryResource (int resourceId);

    using ActionFn = std::function<void ()>;

    PrinterPanel  ();
    ~PrinterPanel () override;

    // `hwndPlacementAnchor` is the window the panel opens beside without
    // being owned by it -- ownership would z-lock the preview above Casso.
    HRESULT  Create (HINSTANCE              hInstance,
                     HWND                   hwndOwner,
                     HWND                   hwndPlacementAnchor,
                     ID3D11Device         * device,
                     ID3D11DeviceContext  * context,
                     const CassoTheme     * theme);

    bool     IsOpen () const { return IsCreated (); }
    HRESULT  RenderFrame ();
    void     SetTheme (const CassoTheme * theme);

    //  The toolbar's hover tip, which takes the theme's tooltip colors.
    const DxuiTooltip &  GetTooltip () const { return m_tooltip; }

    // True while the panel needs a continuous animation cadence: the carriage
    // is still sweeping toward the guest's head position, or a pan/zoom is
    // easing. The shell forces a present each frame while true so the motion
    // runs at the present rate instead of stepping on the idle loop's coarse
    // sleep tick (which a print with a static guest screen would otherwise hit).
    bool     NeedsAnimationFrame () const
    {
        return m_sweeping || m_panZoomEasing || m_printingActive || (m_compass != nullptr && m_compass->WantsTick());
    }

    // Whether the 3D printer is visible: true in the theme with the desk's 3D
    // peripherals, false elsewhere, where the window draws the paper flat.
    // Called every frame; a change swaps the view at once.
    void     SetShow3D (bool show3D);

    // Paced carriage position for the printer audio (Option A / FR-034): a
    // monotonic revealed-dot counter, the within-line sweep column (both in
    // native dots), and whether the paced head is currently laying ink.
    // `inkActive` is false while the paper merely feeds (form feed / blank line
    // feed) or the head traverses a wide blank margin, so the audio source can
    // keep the carriage BUZZ off during non-print motion. This reads the SAME
    // paced reveal the panel renders, so the mechanical sound follows what is
    // seen, not the raw guest byte stream. Valid after RefreshLive.
    void     GetPacedReveal (int64_t & progressDots, int & colDots, bool & inkActive,
                             int & sweepWidthDots) const
    {
        colDots        = m_liveRevealColDots;
        progressDots   = (int64_t) m_liveRevealRow * PrinterGrid::kDotsPerRow + colDots;
        inkActive      = m_revealInk;
        sweepWidthDots = PrinterGrid::kDotsPerRow;   // full carriage width for the audio's line-wrap detection
    }

    // Per-frame live update (FR-033): advance the viewport to the worker's
    // newest row, tick the snap-back clock, and re-render the visible span
    // when something changed (new bytes, viewport motion, or `force`). Cost
    // is bounded by the viewport, never the strip length.
    void     RefreshLive (PrinterWorker & worker, int64_t nowMs, bool force = false);

    // Direct raster push for paths with no live worker (e.g. no printer card:
    // an empty raster shows the blank sheet). Renders the given raster's
    // visible span through the same viewport.
    void     SetStrip (const PrintRaster & raster);

    void     SetOnPrint    (ActionFn fn) { m_onPrint    = std::move (fn); }
    void     SetOnSaveAs   (ActionFn fn) { m_onSaveAs   = std::move (fn); }
    void     SetOnCopy     (ActionFn fn) { m_onCopy     = std::move (fn); }
    void     SetOnDiscard  (ActionFn fn) { m_onDiscard  = std::move (fn); }
    void     SetOnFormFeed (ActionFn fn) { m_onFormFeed = std::move (fn); }

    // Called after the window hides, so the shell can save its placement.
    void     SetOnHidden   (ActionFn fn) { m_onHidden   = std::move (fn); }

    // The printer's state for the status bar and its light.
    void     SetPrinterStatus (PrinterStatus status) { m_statusBand.SetStatus (status); }

    void     Layout (const RECT          & boundsDip,
                     const DxuiDpiScaler & scaler) override;

    void     Paint  (IDxuiPainter        & painter,
                     IDxuiTextRenderer   & text,
                     const IDxuiTheme    & theme) override;

    // Wheel scrolls the viewport back through earlier pages (FR-033); a drag
    // turns the 3D camera or scrolls the flat paper; other mouse input goes
    // to the compass, the toolbar and the zoom control.
    bool     OnMouse (const DxuiMouseEvent & ev) override;

    // Tab moves focus through the toolbar, the zoom control and the compass;
    // Up/Down/PageUp/PageDown/Home/End scroll the viewport; Escape hides the
    // preview.
    bool     OnKey   (const DxuiKeyEvent   & ev) override;

protected:
    void     OnCreate      () override;
    void     OnWindowClose () override;

private:
    // Chrome band geometry, in dip. Create sizes the window from these and
    // Layout places the bands with them, so the two cannot drift apart. The
    // toolbar band is at the top and the status band at the bottom.
    static constexpr int  kPadDip      = 10;
    static constexpr int  kCaptionHDip = DxuiCaptionBar::kCaptionHeightDip;

    static constexpr int  kPreferredWidthDip = 560;
    static constexpr int  kMinWidthDip       = 460;
    static constexpr int  kMinHeightDip      = 400;

    // The 3D scene fills the paper box's WIDTH whenever that box is no wider
    // than it is tall (Printer3DScene::s_kFitAspect); past that it becomes
    // height-bound and the printer shrinks away from the sides. So the height
    // worth preferring is the one that makes the paper box exactly square at
    // the NARROWEST width the panel allows -- pull the window in to its
    // minimum and the printer is still at full width, with no height spent
    // beyond what that takes.
    //
    //   paper width  at min width = kMinWidthDip - 2 * kPadDip
    //   paper height              = H - caption - toolbar - status bar
    //
    static constexpr int  kPaperSquareDip = kMinWidthDip - 2 * kPadDip;

    static int  GetPreferredHeightDip ();

    void     ShowBlankSheet    ();
    void     HideWindow        ();
    void     DispatchCommand   (PrinterCommandId id);
    void     PushBackdropColor ();
    void     UpdateTooltip     (int x, int y);

    // Push the pan/zoom transform to the 3D scene and refresh the zoom chrome
    // (per-frame; the pan/zoom state itself lives in m_panZoom). Also refreshes
    // the zoom-dependent horizontal pan bounds and the drag scale.
    void     SyncTransform  ();

    // True while the mouse is dragging the paper (pan), so Move/Up events route
    // to m_panZoom instead of the toolbar. Seeded by a left-press on the paper.
    bool     IsPaperHit     (int x, int y) const;

    static DxuiPanZoom::Config  GetPanZoomConfig ();

    // The view: the 3D scene when it exists and is enabled, else the flat paper.
    bool     Is3DShown         () const { return m_show3D && m_scene != nullptr; }
    void     ApplyPresentation ();
    void     PushCanvas        ();
    void     RestoreScene      ();
    void     LayoutCompass     ();
    void     WireCompass       ();

    // The camera: a turn by a yaw and a pitch, and the reset of the whole
    // view, orbit, zoom, pan and scroll.
    void     OrbitBy           (float yawRad, float pitchRad);
    void     ResetView         ();
    float    GetOrbitRadPerPx  () const;

    // Pointer gestures over the paper area, and the drags they begin.
    bool     OnPaperGesture    (const DxuiMouseEvent & ev);
    bool     OnDragMouse       (const DxuiMouseEvent & ev);
    void     ScrollToEnd       (bool toStart);

    void     RenderSpan     (const PrintRaster & spanRaster, int firstAbsRow, int lastAbsRow,
                             int dirtyFromAbs, int revealBandTopAbs, int revealLoDots, int revealHiDots);
    void     ComposeCanvas  (const RgbaImage * content, int contentFirstAbsRow, int bottomAbsRow,
                             int revealBandTopAbs, int revealLoDots, int revealHiDots, int contentDirtyFromAbs);

    static int64_t  GetNowMs ();

    const CassoTheme  * m_theme   = nullptr;

    PrinterPaperView  * m_paper    = nullptr;

    // The window's chrome: the command strip along the top, the status bar
    // along the bottom, and the keyboard focus across both.
    PrinterToolbar                      m_toolbar;
    PrinterStatusBand                   m_statusBand;
    std::unique_ptr<PrinterChromeFocus> m_focus;

    // The scene compass over the 3D printer, at the paper area's bottom
    // right, and the scaler its focus ring is drawn with.
    DxuiOrbitControl                  * m_compass = nullptr;
    DxuiDpiScaler                       m_scaler;

    ActionFn            m_onPrint;
    ActionFn            m_onSaveAs;
    ActionFn            m_onCopy;
    ActionFn            m_onDiscard;
    ActionFn            m_onFormFeed;
    ActionFn            m_onHidden;

    // The reusable pan + zoom controller (FR-027 zoom is preview-only chrome).
    // Owns the eased vertical scroll position (panY, in native rows), the
    // horizontal pan (panX, in content px), the zoom factor, and all of the
    // input gestures: wheel / drag / Ctrl+wheel / Ctrl +/-/0 / touchpad pinch +
    // two-finger pan. m_viewport is the follow-mode policy layered on its panY.
    DxuiPanZoom         m_panZoom;

    // Last zoom target pushed to the status bar's zoom control, so it only
    // refreshes when the zoom actually changes (not every frame).
    float               m_zoomChromeSynced = -1.0f;

    // Hover tooltips for the toolbar (a disabled entry's tip is the reason
    // it is disabled), plus the guest-activity clock that drives the Form feed
    // entry's enabled state: feeding mid-print would interleave a page
    // break into the guest's stream, so it only arms once the print idles.
    DxuiTooltip         m_tooltip;
    DxuiTipService      m_tips                 { m_tooltip };
    int64_t             m_lastActivityChangeMs = 0;

    // Live-viewport state (FR-033). m_renderedSpan/-Activity detect "something
    // changed" so an idle panel does zero render work per frame.
    PrinterViewport         m_viewport;
    PrinterViewport::Span   m_renderedSpan     = {};
    uint64_t                m_renderedActivity = 0;
    int                     m_renderedRows     = 0;   // worker RowsUsed at the last render (print frontier)
    int64_t                 m_lastRenderMs     = 0;
    bool                    m_hasRendered      = false;

    // Adopt the worker's activity count on the first refresh so opening over a
    // restored strip doesn't read the initial sync as a fresh receive (which
    // would flash the status LEDs bright before settling to their idle glow).
    bool                    m_activityPrimed   = false;

    // Animation-cadence signals read by NeedsAnimationFrame: the carriage is
    // still chasing the head (set in RefreshLive), the pan/zoom is easing (set in
    // RenderFrame from the controller's Tick), or the printer is actively
    // receiving. The last one holds the smooth present cadence across line
    // boundaries -- where the reveal momentarily catches the head and m_sweeping
    // would otherwise flip false for a frame, dropping the loop onto the coarse
    // idle sleep tick and jerking the carriage once per line.
    bool                    m_sweeping         = false;
    bool                    m_panZoomEasing    = false;
    bool                    m_printingActive   = false;

    // panY seeding: on the first content frame (and after a tear-off) snap
    // m_panZoom's eased position onto the target instead of gliding, so
    // opening the panel over a restored strip doesn't scroll across it.
    bool                    m_panYSeeded       = false;

    // Head-timing ink reveal (FR-034): pacing chases the worker's head
    // position at ImageWriter speed; the rendered-reveal pair detects sweep
    // motion so the panel keeps animating between byte arrivals. Primed
    // caught-up on first refresh so a restored strip never replays history.
    int                     m_liveRevealRow     = 0;   // head row published to the audio (GetPacedReveal)
    int                     m_liveRevealColDots = 0;   // head column published to the audio
    int                     m_renderedRevealRow = -1;
    int                     m_renderedRevealCol = -1;
    int                     m_renderedPlaten    = -1;   // platen at the last render; dirties the gap the head painted while the UI was frozen


    // Ink-under-head flag for the printer audio (see GetPacedReveal): true when
    // the pin band at the paced reveal carries ink. Two sources, one clock:
    // while the reveal trails the guest it is the live band's worker-raster
    // extent (the very signal the pacer sweeps by -- the eased viewport span
    // lags the reveal there, so snapshot sampling would read blank); caught up
    // it is sampled from the span raster just behind the sweep column. False
    // on a blank sheet.
    bool                    m_revealInk        = false;

    // Rendered-span cache: scrolling shifts the visible window over UNCHANGED
    // strip content, so the expensive ink render is reused row-for-row and
    // only newly exposed rows are rendered. Invalidated whenever new bytes
    // land (contentDirty) or the span geometry stops lining up. The
    // generation counter bumps on full re-renders so the canvas cache below
    // knows when content pixels changed under it.
    RgbaImage               m_spanImg;
    int                     m_spanImgFirstAbsRow = 0;
    bool                    m_spanImgValid       = false;
    uint64_t                m_spanImgGen         = 0;

    // Composed-canvas cache: scroll steps memmove the finished canvas and
    // rebuild only the newly exposed rows; reveal-sweep frames rebuild only
    // the live pin band. Anything else falls back to a full compose.
    std::vector<uint32_t>  m_canvas;
    int                    m_canvasTopAbs     = 0;
    int                    m_canvasRevealTop  = -2;
    int                    m_canvasRevealLo   = -1;
    int                    m_canvasRevealHi   = -1;
    uint64_t               m_canvasSpanGen    = 0;
    bool                   m_canvasHasContent = false;
    bool                   m_canvasValid      = false;

    // 3D presentation (FR-032): the ImageWriter + curled-paper scene, drawn
    // from the window's before-present hook into m_paperRectPx (which the
    // panel's Paint therefore does NOT fill). Null = flat PrinterPaperView
    // fallback. unique_ptr so this header stays free of the scene's D3D types.
    std::unique_ptr<Printer3DScene>   m_scene;
    RECT                              m_paperRectPx = {};
    bool                              m_show3D      = true;

    // A view swap re-renders the visible span on the next refresh.
    bool                              m_forceRender = false;

    // The camera orbit, and the left drag that turns it: armed by the press,
    // an orbit once it travels past the slop, absolute from the press.
    float                             m_orbitYaw        = 0.0f;
    float                             m_orbitPitch      = 0.0f;
    bool                              m_orbitArmed      = false;
    bool                              m_orbitDragging   = false;
    POINT                             m_orbitStartPx    = {};
    float                             m_orbitStartYaw   = 0.0f;
    float                             m_orbitStartPitch = 0.0f;

    // The left drag that scrolls the flat paper.
    bool                              m_scrollDragging  = false;
    POINT                             m_scrollLastPx    = {};
};
