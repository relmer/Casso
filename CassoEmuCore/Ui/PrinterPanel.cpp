#include "Pch.h"

#include "PrinterPanel.h"

#include "CassoTheme.h"
#include "Printer3DScene.h"
#include "PrinterChromeFocus.h"
#include "PrinterFanfoldLayout.h"
#include "PrinterGestureMap.h"
#include "../resource.h"
#include "Devices/Printer/PaperRenderer.h"
#include "Devices/Printer/PrinterChromeModel.h"
#include "Devices/Printer/PrintRaster.h"
#include "Devices/Printer/PrinterPreviewModel.h"
#include "Devices/Printer/RgbaImage.h"
#include "Print/PrinterWorker.h"
#include "Ui/PrinterPaperView.h"
#include "Ui/Scene/SceneOrbit.h"




static constexpr wchar_t   s_kpszTitle     [] = L"Casso printer";
static constexpr wchar_t   s_kpszClassName [] = L"CassoPrinterPanel";

// The chrome band geometry and the sizes derived from it are private members
// of PrinterPanel.

// Viewport render: 144 dpi maps native rows 1:1 to pixels, so the visible
// ~1-page span is a fixed 1152x1584 image regardless of strip length --
// bounded memory, stable scale-to-fit, and delta-friendly row alignment.
static constexpr int       s_kPreviewDpi = PrinterGrid::kRowsPerInch;

// Minimum interval between live re-renders while bytes stream (~60 Hz).
// Viewport motion (scroll / snap) bypasses it so input feels immediate.
static constexpr int64_t   s_kMinRenderIntervalMs = 16;

// Scroll step sizes in native rows (144 rows/inch).
static constexpr int       s_kWheelRowsPerNotch = 144;   // 1" per wheel notch
static constexpr int       s_kArrowScrollRows   = 48;    // 1/3" per key press

// Guest-activity gap after which the print counts as finished: Form feed
// arms, matching the shell-side gate on the same signal.
static constexpr int64_t   s_kPrintIdleMs = 1200;

// Zoom: each button press / wheel notch scales by this factor, clamped to
// [min,max]. 1 = fit-to-window; the scene camera does the magnifying.
static constexpr float     s_kZoomStep = 1.25f;
static constexpr float     s_kZoomMin  = 1.0f;
static constexpr float     s_kZoomMax  = 4.0f;

// Fanfold paper furniture (FR-032; panel-only per FR-027), all in px at the
// fixed 144 dpi preview scale. The stock is in PrinterFanfoldLayout.
static constexpr int       s_kStockWidthPx   = PrinterFanfoldLayout::kStockWidthPx;
static constexpr int       s_kStripWidthPx   = PrinterFanfoldLayout::kStripWidthPx;
static constexpr int       s_kContentXPx     = PrinterFanfoldLayout::kContentXPx;
static constexpr int       s_kHoleRadiusPx   = PrinterFanfoldLayout::kHoleRadiusPx;
static constexpr uint32_t  s_kArgbHoleRim    = PrinterFanfoldLayout::kArgbHoleRim;

// The compass, as the desk scene places it: its side, its inset from the
// paper area's corner, and the narrowest paper area it is visible in, in
// compass sides.
static constexpr int       s_kCompassSideDip    = 72;
static constexpr int       s_kCompassMarginDip  = 10;
static constexpr int       s_kCompassMinSpanMul = 3;

// The live pin band (FR-034): a head pass strikes 8 pins spaced 1/72",
// i.e. 2 native rows each -- 16 rows below the paper row. The reveal mask
// clips this band at the live head column; rows above it are complete.
static constexpr int       s_kPinBandRows = PrinterGrid::kPinBandRows;

// Overtravel past the live band's rightmost ink (logic seeking): the real
// carriage coasts a touch beyond the last printed dot before reversing.
static constexpr int       s_kSweepOvertravelDots = PrinterGrid::kDotsPerInchH / 4;   // 0.25"

// Bidirectional reveal lag: the carriage prints alternate lines right-to-left
// (real ImageWriter), but our interpreter fills each line's dots left-to-
// right, so a right-to-left reveal is only correct on a COMPLETED line. Hold
// the reveal this many rows behind the guest's head while it prints so the
// line being swept is always fully in the raster -- comfortably more than a
// pin band, ~1/6" (one text line). Released to the live head once idle.
static constexpr int       s_kBidiLagRows = 24;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::LoadTextResource
//
//  Read an embedded RCDATA resource (the user's ImageWriter CAD model) into a
//  string. Returns empty on any failure -- the scene then keeps its procedural
//  body, so a missing model never blanks the panel.
//
////////////////////////////////////////////////////////////////////////////////

std::string PrinterPanel::LoadTextResource (int resourceId)
{
    HINSTANCE    hInstance = GetModuleHandleW (nullptr);
    HRSRC        hRes      = nullptr;
    HGLOBAL      hMem      = nullptr;
    DWORD        cbData    = 0;
    void       * pData     = nullptr;
    std::string  text;



    // Each step needs the one before it to have succeeded, so this is a
    // ladder rather than four independent guards. An empty return at any
    // rung leaves the scene on its procedural body.
    hRes = FindResourceW (hInstance, MAKEINTRESOURCEW (resourceId), RT_RCDATA);

    if (hRes != nullptr)
    {
        cbData = SizeofResource (hInstance, hRes);
        hMem   = LoadResource (hInstance, hRes);
    }

    if (cbData != 0 && hMem != nullptr)
    {
        pData = LockResource (hMem);
    }

    if (pData != nullptr)
    {
        text.assign ((const char *) pData, cbData);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::LoadBinaryResource
//
//  As above, without the copy. RCDATA is mapped into the image, so the
//  returned view stays valid for the life of the process and the caller
//  reads a baked mesh straight out of the executable.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const uint8_t> PrinterPanel::LoadBinaryResource (int resourceId)
{
    HINSTANCE    hInstance = GetModuleHandleW (nullptr);
    HRSRC        hRes      = nullptr;
    HGLOBAL      hMem      = nullptr;
    DWORD        cbData    = 0;
    void       * pData     = nullptr;



    hRes = FindResourceW (hInstance, MAKEINTRESOURCEW (resourceId), RT_RCDATA);

    if (hRes != nullptr)
    {
        cbData = SizeofResource (hInstance, hRes);
        hMem   = LoadResource (hInstance, hRes);
    }

    if (cbData != 0 && hMem != nullptr)
    {
        pData = LockResource (hMem);
    }

    if (pData == nullptr)
    {
        return {};
    }

    return std::span<const uint8_t> (static_cast<const uint8_t *> (pData), cbData);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel ctor / dtor
//
//  Defined here (not defaulted in the header) so unique_ptr<Printer3DScene>
//  destroys against the complete type.
//
////////////////////////////////////////////////////////////////////////////////

PrinterPanel::PrinterPanel()
    : m_panZoom (GetPanZoomConfig())
{
    m_tooltip.ApplyVisualStudioLook();
}

PrinterPanel::~PrinterPanel() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::GetPanZoomConfig
//
//  Tunes the reusable controller for the printer preview: zoom range + step
//  match the old toolbar, a wheel notch scrolls 2/3" (96 native rows) or pans
//  96 content px horizontally, pan glides to preserve the smooth-scroll feel,
//  and zoom stays instant (FR-027 preview chrome the user already liked).
//
////////////////////////////////////////////////////////////////////////////////

DxuiPanZoom::Config PrinterPanel::GetPanZoomConfig()
{
    DxuiPanZoom::Config   cfg;



    cfg.zoomMin        = s_kZoomMin;
    cfg.zoomMax        = s_kZoomMax;
    cfg.zoomStep       = s_kZoomStep;
    cfg.wheelPanY      = (float) s_kWheelRowsPerNotch;   // native rows / notch
    cfg.wheelPanX      = (float) s_kWheelRowsPerNotch;   // content px / notch
    cfg.easeTauSec     = 0.08;    // glide used ONLY for the follow snap-back
    cfg.zoomEaseTauSec = 0.0;     // instant zoom (fit-to-window chrome)
    cfg.userPanInstant = true;    // wheel / drag track the paper 1:1, no lag

    return cfg;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::Create
//
//  Creates the print-preview window, with three window parameters that are
//  each load-bearing.
//
//  MINIMUM SIZE. The status bar's fixed fields (light, state, page and zoom)
//  and the toolbar's entries set the floor. The toolbar drops its labels and
//  closes its group gaps before an entry is cut, and the status bar elides
//  its hint, so the minimum has room for the fixed fields and the
//  entries' icons. Everything else yields instead of dictating -- the 3D
//  scene widens its FOV to stay whole.
//
//  UNSYNCED PRESENT. The preview animates on the same UI thread that presents
//  the vsynced main window. Syncing this one too would stack two vblank waits
//  per frame and halve everyone's frame rate; DWM composes at vsync regardless,
//  so nothing tears.
//
//  NO-ACTIVATE CREATION. This window auto-opens mid-print, often mid-KEYSTROKE
//  -- typing PR#1 and pressing Enter is what opens it. Stealing activation
//  means the guest's Enter key-UP lands here instead, leaving the key latched
//  and auto-repeating forever. The menu path still focuses it, with an
//  activating Show immediately after creation.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PrinterPanel::Create (
    HINSTANCE              hInstance,
    HWND                   hwndOwner,
    HWND                   hwndPlacementAnchor,
    ID3D11Device         * device,
    ID3D11DeviceContext  * context,
    const CassoTheme     * theme)
{
    HRESULT                    hr        = S_OK;
    DxuiWindow::CreateParams   params;
    bool                       isCreated = false;



    UNREFERENCED_PARAMETER (device);
    UNREFERENCED_PARAMETER (context);

    isCreated = IsCreated();

    BAIL_OUT_IF (isCreated, S_OK);

    m_theme = theme;

    params.title             = s_kpszTitle;
    params.hInstance         = hInstance;
    params.ownerHwnd         = hwndOwner;
    params.initialSizeDip    = { kPreferredWidthDip, GetPreferredHeightDip() };

    // Height is unconstrained by content: only the caption, the toolbar and
    // the status bar are fixed, and every dip lost comes out of the printer
    // scene. Width is limited by the status bar's fixed fields and the
    // toolbar's icons; labels drop and the hint is elided before either is cut.
    params.minSizeDip        = { kMinWidthDip, kMinHeightDip };
    params.resizable         = true;
    params.captionStyle      = DxuiCaptionStyle::CloseOnly;
    params.classNameOverride = s_kpszClassName;

    // The preview animates (paper feed, head sweep, smooth scroll) on the
    // same UI thread that presents the vsynced main window; presenting this
    // window unsynced keeps the pair from stacking two vblank waits per
    // frame and halving everyone's frame rate. DWM composes at vsync.
    params.presentSyncInterval = 0;

    // This window auto-opens mid-print, often mid-KEYSTROKE (PR#1 + Enter):
    // creation must not steal activation, or the guest's Enter key-up lands
    // here and the latched key auto-repeats "]" forever. The menu-open path
    // still focuses it via an activating Show() right after creation.
    params.createNoActivate = true;

    // Beside the emulator, right side first -- the opposite side from the
    // settings sheets and the disk picker, so a user with both open reads
    // one on each flank of the machine instead of one on top of the other.
    // Measured against the anchor rather than the owner: this window is
    // deliberately UNOWNED (see the no-activate note above and the z-order
    // one in ShowPrinterPanel), so without the anchor it would have
    // nothing to sit beside and would center on the screen.
    params.placement           = DxuiWindowPlacement::BesideOwnerRight;
    params.placementAnchorHwnd = hwndPlacementAnchor;

    hr = DxuiWindow::Create (params);
    CHR (hr);

    SetTheme (m_theme);
    PushBackdropColor();

    // The shell's UI loop repaints this panel every frame (RenderFrame), so the
    // per-wheel-message auto-invalidate is redundant here -- and a precision
    // touchpad's wheel-message flood would otherwise spawn a synchronous 3D
    // repaint per message and starve the loop's own paint pump, freezing the
    // view mid-scroll. Let the loop own paint pacing.
    if (GetPopupHost() != nullptr)
    {
        GetPopupHost()->SetSuppressInputInvalidate (true);
    }

    m_tooltip.SetPopupHost (GetPopupHost());

    // 3D presentation: build the scene on THIS window's own device (its swap
    // chain does not live on the emulator renderer's device) and draw it from
    // the before-present hook, under the panel chrome, which leaves the paper
    // rect unfilled. If the scene cannot start or the printer model fails to
    // load, the failure is logged and the flat PrinterPaperView stays.
    {
        std::unique_ptr<Printer3DScene>   scene   = std::make_unique<Printer3DScene> ();
        std::span<const uint8_t>          mesh    = LoadBinaryResource (IDR_MODEL_IMAGEWRITER_MESH);
        HRESULT                           hrScene = E_FAIL;

        if (GetPopupHost() != nullptr)
        {
            hrScene = scene->Initialize (GetPopupHost()->GetDevice(), GetPopupHost()->GetContext());
        }

        if (SUCCEEDED (hrScene))
        {
            hrScene = scene->SetModel (mesh);
        }

        if (FAILED (hrScene))
        {
            DEBUGMSG (L"Printer window: 3D scene unavailable (0x%08X); showing the flat paper view\n", hrScene);
        }
        else
        {
            m_scene = std::move (scene);

            GetPopupHost()->SetBeforePresentHook ([this] ()
            {
                if (Is3DShown() && m_paperRectPx.right > m_paperRectPx.left)
                {
                    m_scene->Render (m_paperRectPx);
                }
            });

            GetPopupHost()->SetDeviceHooks ([this] () { m_scene->ReleaseDevice(); },
                                            [this] () { RestoreScene();           });

            ApplyPresentation();
            PushBackdropColor();
        }
    }

    // Deliberately NOT shown here: showing (and whether to activate) is the
    // caller's decision. This Create used to end with an activating Show(),
    // which yanked foreground+focus off the main window even on the no-steal
    // auto-open path -- a caller's later Show(false) came too late, the guest's
    // in-flight key-up was already lost to this window, and the latched key
    // auto-repeated into the guest forever (endless "]" lines after PR#1).

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OnCreate
//
//  Builds the panel's children and wires their callbacks.
//
//  The delivery actions -- Print, Save, Copy, Discard -- start DISABLED. A
//  freshly opened panel has nothing on the paper, and RefreshLive enables them
//  as soon as content appears. Starting enabled would make them appear live
//  on a machine with no printer card, where RefreshLive never runs at all.
//
//  The zoom control is created after the other children so its slider, which
//  opens over the paper, is drawn on top and has the pointer there.
//
//  A pan drops the viewport out of follow mode, so a scrollback stays where
//  the user parked it instead of being dragged back to the live row.
//
//  There is deliberately NO OnChange to Invalidate. RenderFrame already
//  repaints the panel every UI-loop frame, so repainting per input event would
//  fire a synchronous 3D redraw for every message in the flood a trackpad
//  scroll produces -- clogging the message pump and freezing the view until the
//  fingers stop. Paint pacing stays owned by the loop.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::OnCreate()
{
    m_paper = CreateChild<PrinterPaperView> ();

    m_toolbar.Create (*this, GetTextRenderer(), GetPopupHost(), [this] (PrinterCommandId id) { DispatchCommand (id); });

    // Ahead of the zoom control, so the zoom's slider is drawn over it.
    m_compass = CreateChild<DxuiOrbitControl> ();
    WireCompass();

    m_statusBand.Create (*this, (double) s_kZoomMin, (double) s_kZoomMax,
                         [this] (double zoom) { m_panZoom.SetZoomTarget ((float) zoom); },
                         [] (double zoom, int steps) { return zoom * std::pow ((double) s_kZoomStep, steps); });

    m_focus = std::make_unique<PrinterChromeFocus> (m_toolbar,
                                                    m_statusBand,
                                                    [this] (int steps) { if (steps > 0) { m_panZoom.ZoomIn(); } else { m_panZoom.ZoomOut(); } },
                                                    [this] () { m_panZoom.ResetZoom(); },
                                                    PrinterChromeFocus::CompassFns {
                                                        [this] (int dx, int dy) { OrbitBy (-(float) dx * SceneOrbit::kCompassStepYawRad,
                                                                                            (float) dy * SceneOrbit::kCompassStepPitchRad); },
                                                        [this] () { ResetView(); } });

    // A genuine user pan drops the viewport out of follow mode so the
    // scrollback holds where the user parks it (RefreshLive stops chasing the
    // live row). Deliberately NO OnChange->Invalidate: RenderFrame already
    // repaints the panel every UI-loop frame, so repainting per input event
    // would fire a synchronous 3D redraw for every one of the message flood a
    // trackpad scroll produces -- clogging the message pump and freezing the
    // view until the fingers stop (the paint pacing stays owned by the loop).
    m_panZoom.SetOnUserPanY ([this] () { m_viewport.NotifyUserScroll (GetNowMs()); });

    // Establish the zoom control's value.
    SyncTransform();
    ApplyPresentation();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::SetTheme
//
//  The tip keeps the colors it is given, so it takes the new ones here.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::SetTheme (const CassoTheme * theme)
{
    m_theme = theme;
    DxuiWindow::SetTheme (theme);   // implicit upcast CassoTheme -> DxuiTheme -> IDxuiTheme

    if (theme != nullptr)
    {
        m_tooltip.SetTheme (*theme);
    }

    PushBackdropColor();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::PushBackdropColor
//
//  The 3D scene fills its backdrop, so it takes the theme's panel color
//  to match the chrome around it.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::PushBackdropColor()
{
    if (m_scene != nullptr && m_theme != nullptr)
    {
        m_scene->SetBackdropColor (m_theme->Background());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::RenderFrame
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PrinterPanel::RenderFrame()
{
    HRESULT  hr        = S_OK;
    bool     isCreated = false;



    isCreated = IsCreated();

    BAIL_OUT_IF (!isCreated, S_OK);

    m_tips.Tick (GetNowMs());
    m_statusBand.Tick (GetHwnd(), GetNowMs());
    m_compass->Tick (GetNowMs());
    m_focus->Refresh();

    // The theme changes in place, so its backdrop is read again each frame.
    PushBackdropColor();

    // Advance the pan/zoom glide and push the transform to the scene every
    // frame (runs even with no printer card, so zooming a blank sheet still
    // animates). RefreshLive layers the follow-mode panY target on top. The
    // Tick return keeps the frame cadence hot while a glide is still in flight.
    m_panZoomEasing = m_panZoom.Tick ((double) GetNowMs() / 1000.0);
    SyncTransform();

    Invalidate();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::UpdateTooltip
//
//  Hover help for the toolbar. A disabled entry's tip is the reason it is
//  disabled instead of what it would do.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::UpdateTooltip (int x, int y)
{
    int64_t  now   = GetNowMs();
    POINT    point = { x, y };
    DxuiTip  tip;



    tip.text = m_toolbar.GetTip (point, tip.anchor);

    if (tip.text.empty())
    {
        m_tips.Hide (now);
    }
    else
    {
        m_tips.Show (tip, point, now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::SyncTransform
//
//  Per-frame bridge from the pan/zoom controller to the 3D scene and the zoom
//  control. Pushes the eased zoom + horizontal pan to the camera, refreshes the
//  zoom-dependent pan bounds and drag scale, and (only when the zoom actually
//  changed) sets the zoom control's value. Zoom is preview-only chrome
//  (FR-027): it never touches the raster or delivery.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::SyncTransform()
{
    float  zoom    = m_panZoom.Zoom();
    float  overMax = 0.0f;



    // The flat paper has no camera: its horizontal pan stops at the paper's
    // edges, growing with zoom, and the vertical is the scroll alone. panX is
    // in content px, +/- half the stock's width = a paper edge centered.
    if (!Is3DShown())
    {
        float   halfRange = (float) s_kStockWidthPx * 0.5f * PrinterGestureMap::GetPanRange (zoom);

        m_panZoom.SetPanXBounds (-halfRange, halfRange);
        m_panZoom.SetPanYCamBounds (0.0f, 0.0f);
    }

    // Drag scale: what one dragged screen pixel moves. In the 3D view the
    // printer moves by the pointer's travel, so the scale is the view's mm
    // per pixel over the mm a unit of each pan covers.
    {
        int    pw     = m_paperRectPx.right - m_paperRectPx.left;
        int    ph     = m_paperRectPx.bottom - m_paperRectPx.top;
        float  perPxX = (pw > 0) ? (float) s_kStockWidthPx / ((float) pw * zoom) : 1.0f;
        float  perPxY = 0.0f;

        if (Is3DShown() && m_scene != nullptr && pw > 0 && ph > 0)
        {
            float  mmPerPx = m_scene->GetViewHeightMm ((float) pw / (float) ph) / (float) ph;
            float  spanX   = m_scene->GetPanXSpanMm();

            float  halfH   = mmPerPx * (float) ph * 0.5f;
            float  halfW   = mmPerPx * (float) pw * 0.5f;
            float  pxPerMm = (spanX > 0.0f) ? (float) s_kStockWidthPx * 0.5f / spanX : 0.0f;
            float  xLo     = 0.0f;
            float  xHi     = 0.0f;
            float  yLo     = 0.0f;
            float  yHi     = 0.0f;
            float  yPerPan = 1.0f;
            float  camSpan = Printer3DScene::GetCamPanYSpanMm();
            float  panLo   = 0.0f;
            float  panHi   = 0.0f;

            perPxX = (pxPerMm > 0.0f) ? mmPerPx * pxPerMm : perPxX;

            // The 3D view pans at any zoom, up to where only part of the
            // printer is on screen.
            m_scene->GetPanExtentsMm (xLo, xHi, yLo, yHi, yPerPan);

            yPerPan = (std::max) (yPerPan, 0.05f);
            perPxY  = mmPerPx / (yPerPan * camSpan);

            PrinterGestureMap::GetPanLimit (xLo, xHi, halfW, panLo, panHi);
            m_panZoom.SetPanXBounds (panLo * pxPerMm, panHi * pxPerMm);

            PrinterGestureMap::GetPanLimit (yLo, yHi, halfH, panLo, panHi);
            m_panZoom.SetPanYCamBounds (panLo / (yPerPan * camSpan), panHi / (yPerPan * camSpan));
        }

        if (!Is3DShown() && m_paper != nullptr)
        {
            float  scale = m_paper->GetPlacement().scale;

            perPxX = (scale > 0.0f) ? 1.0f / scale : 1.0f;
        }

        m_panZoom.SetDragScale (perPxX, perPxY);
    }

    // Cursor-anchored zoom needs the paper rect's center in the same space as
    // event positions (IsPaperHit compares them directly, so m_paperRectPx is it).
    m_panZoom.SetViewCenter ((float) (m_paperRectPx.left + m_paperRectPx.right) * 0.5f,
                             (float) (m_paperRectPx.top  + m_paperRectPx.bottom) * 0.5f);

    // The scroll bounds are hard-locked -- the bottom pinned to the last printed
    // row, the top extended just enough to clear the curl -- so there is no
    // world overscroll: hitting a scroll limit stops rather than sliding the 3D
    // world past it. (Cursor zoom / drag pan still move the camera freely.)
    m_panZoom.SetOverscrollYMax (overMax);

    if (m_scene != nullptr)
    {
        m_scene->SetZoom (zoom);
        m_scene->SetPanX (m_panZoom.GetPanX() / ((float) s_kStockWidthPx * 0.5f));
        m_scene->SetCameraPanY (m_panZoom.GetPanYCam());
        m_scene->SetWorldPanY ((overMax > 0.0f) ? (m_panZoom.GetOverscrollY() / overMax) : 0.0f);
        m_scene->SetOrbit (m_orbitYaw, m_orbitPitch);
    }

    if (m_paper != nullptr)
    {
        m_paper->SetView (zoom, m_panZoom.GetPanX());
    }

    // Zoom chrome changes rarely; refresh it only when the target moves.
    if (m_panZoom.ZoomTarget() != m_zoomChromeSynced)
    {
        m_zoomChromeSynced = m_panZoom.ZoomTarget();
        m_statusBand.SetZoom ((double) m_zoomChromeSynced);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::IsPaperHit
//
//  True when (x,y) DIP lands on the paper area (the 3D scene / paper view),
//  where a left-press begins a pan-drag. Toolbar bands sit outside this rect,
//  so the toolbar receives its clicks.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterPanel::IsPaperHit (int x, int y) const
{
    return x >= m_paperRectPx.left && x < m_paperRectPx.right &&
           y >= m_paperRectPx.top  && y < m_paperRectPx.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::GetNowMs
//
////////////////////////////////////////////////////////////////////////////////

int64_t PrinterPanel::GetNowMs()
{
    return (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
               std::chrono::steady_clock::now().time_since_epoch()).count();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::RefreshLive
//
//  The per-frame heartbeat: sync the viewport to the worker's newest row and
//  re-render the visible span only when something changed -- new bytes landed,
//  the viewport moved (scroll or snap-back), or the caller forced it. The
//  span snapshot and render are both bounded by the viewport (~1 page), so a
//  60-page banner costs the same per frame as a receipt (SC-010).
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::RefreshLive (PrinterWorker & worker, int64_t nowMs, bool force)
{
    int                    rows         = worker.GetRowsUsed();
    uint64_t               activity     = worker.GetActivityCount();
    double                 nowSec       = (double) nowMs / 1000.0;
    int                    headRow      = 0;
    int                    headCol      = 0;
    int                    revealRow    = 0;
    int                    revealCol    = 0;
    int                    revealLo     = 0;
    int                    revealHi     = 0;
    bool                   sweepLtr     = true;
    int                    bandBottom   = 0;
    bool                   moved        = false;
    bool                   revealMoved  = false;
    bool                   revealBehind = false;
    bool                   urgent       = false;
    bool                   changed      = false;
    bool                   paced        = false;
    PrinterViewport::Span  span;
    PrintRaster            spanRaster;



    // No paper surface yet (the panel is constructed before its first layout),
    // so there is nothing to sync a viewport to.
    if (m_paper != nullptr)
    {
        int  platenRow = 0;

        worker.GetHeadPosition (headRow, headCol);

        // Adopt the worker's current activity count on the first refresh so that
        // opening the panel over a restored / pending strip does NOT read the
        // initial 0 -> N sync as a fresh "receiving" event -- which would flash the
        // status LEDs bright for a full idle window before settling back to dim.
        if (!m_activityPrimed)
        {
            m_renderedActivity = activity;
            m_activityPrimed   = true;
        }

        // Toolbar validity: the delivery actions need a printout on the paper;
        // Form feed arms only once the guest print idles (feeding mid-print
        // would interleave a page break into its stream).
        if (activity != m_renderedActivity)
        {
            m_lastActivityChangeMs = nowMs;
        }

        {
            bool   printing   = (m_lastActivityChangeMs != 0)
                                && (nowMs - m_lastActivityChangeMs < s_kPrintIdleMs);

            // Held for NeedsAnimationFrame so the present cadence stays hot across
            // the whole active print, not just the strict sweep (avoids the coarse
            // idle tick jerking the carriage at every line boundary).
            m_printingActive = printing;

            m_toolbar.SetState (rows, printing);
            m_statusBand.SetRowsUsed (rows);
        }

        // A shrunk strip means eject/discard tore the paper off: rewind the view to
        // the fresh sheet instead of staring past its end.
        if (PrinterPreviewModel::StripTornOff (rows, m_viewport.GetLiveRow()))
        {
            m_viewport.Reset();
            m_spanImgValid = false;
            m_panYSeeded   = false;   // reseed onto the fresh sheet, don't glide across the tear
        }

        // The worker replays the interpreter's real carriage timeline off the guest
        // clock (a pass per printed line, a feed per paper advance) at draft speed.
        // It publishes two rows: the PLATEN (GetHeadPosition row), where the head sits --
        // it slews down through a feed, so the viewport follows it and the paper
        // scrolls -- and the reveal FRONTIER (GetRevealBandTop), the line being laid,
        // which holds one band back through a feed so freshly fed paper reads blank
        // even though the raster already holds the next line (drained ahead to keep
        // the buffer full). Ink at or below the frontier shows only within the swept
        // column span; between passes the mask column is 0, so nothing below it shows.
        //
        // The ImageWriter II prints BIDIRECTIONALLY: one pin band left-to-right, feed,
        // the next right-to-left. The worker owns direction and publishes the physical
        // carriage column already mirrored around the LINE's printed width, so a short
        // text line sweeps back over its own ink, not off to the right margin. The ink
        // reveal itself is the wet-ink presented layer; the column here only drives the
        // audio (which ink the head just crossed) and the re-render change detection.
        platenRow = (std::max) (0, headRow);

        sweepLtr     = worker.IsHeadSweepLtr();
        revealRow    = (std::max) (0, worker.GetRevealBandTop());   // print frontier (change-detect)
        revealBehind = false;
        bandBottom   = (std::min) (platenRow + s_kPinBandRows - 1, rows - 1);   // viewport follows the platen

        revealCol = worker.GetCarriageCol();   // physical carriage column, over the actual ink

        {
            PrinterPreviewModel::RevealSpan   rs = PrinterPreviewModel::RevealColumnSpan (sweepLtr, revealCol);

            revealLo = rs.loDots;
            revealHi = rs.hiDots;
        }

        // Audio follows the PRESENTATION (what is seen): the platen row and the head's
        // column (which wraps to 0 each new line -- the line-feed clack). The buzz gate
        // is whether the band under the head carries ink, so a blank paper feed slews
        // silent under its own feed one-shot instead of buzzing.
        m_liveRevealRow     = platenRow;
        m_liveRevealColDots = headCol;
        m_revealInk = worker.GetSpanInkExtent (platenRow, platenRow + s_kPinBandRows - 1) > 0;

        // Keep requesting animation frames while the carriage sweeps or the paper
        // feeds (IsHeadMoving covers a host Form feed, which does not bump activity);
        // m_printingActive holds the cadence hot across the guest's brief byte gaps.
        m_sweeping = m_printingActive || worker.IsHeadMoving();

        if (m_scene != nullptr)
        {
            // The head glyph rides the physical carriage column, which tracks the
            // sweep during a pass and PARKS where it finished between passes -- so it
            // never snaps back to the left margin during a feed (the reveal mask does
            // close to 0 there, to blank the paper scrolling in, but the carriage must
            // not follow it).
            m_scene->SetHeadColumn01 ((float) worker.GetCarriageCol() / (float) PrinterGrid::kDotsPerRow);

            // Each front-panel lamp has its meaning on the real machine (see
            // PrinterLampRole): Power and Select are steady while the emulated
            // printer is powered and online, the print quality lamps follow
            // the quality the guest selected, and the red Error lamp is dark.
            // Receive activity shows in the carriage motion and sound, not in
            // the lamps.
            m_scene->SetLeds (/*online*/ true, /*error*/ false);
            m_scene->SetPrintQuality (worker.GetPrintQuality());
        }

        // The viewport follows the REVEALED edge, not the raster's -- so a paced
        // reveal happens on-screen instead of scrolling past unseen.
        if (rows > 0)
        {
            m_viewport.Advance ((std::max) (bandBottom, 0));
        }

        m_viewport.Tick (nowMs);

        // The scroll position lives in m_panZoom now. Follow mode drives its panY
        // target to the live row each frame; a user pan (which fired
        // NotifyUserScroll) instead leaves it parked where they put it. panZoom
        // clamps to the viewport's legal bounds and eases the position (glided in
        // RenderFrame's Tick), and the eased bottom row is what we render.
        m_panZoom.SetPanYBounds ((float) m_viewport.GetMinBottomRow(),
                                 (float) m_viewport.GetMaxBottomRow());

        if (m_viewport.IsFollowingLive())
        {
            m_panZoom.SetPanYTarget ((float) m_viewport.GetLiveRow());
        }

        // Seed the eased position onto the target on the first content frame (and
        // after a tear), so opening over a restored strip lands on the paper
        // instead of scrolling down to it from row 0.
        if (!m_panYSeeded && rows > 0)
        {
            m_panZoom.SnapPanY (m_panZoom.GetPanYTarget());
            m_panYSeeded = true;
        }

        span.lastRow  = (int) std::lround (m_panZoom.GetPanY());
        span.firstRow = (std::max) (0, span.lastRow - m_viewport.GetViewportRows() + 1);

        // The eased viewport pan lags a fast print (text catch-up), so the live band
        // can sit BELOW the snapshotted span -- there the span-sample ink gate reads
        // blank paper and drops the buzz (the missing CATALOG ink). When the head is
        // ahead of the snapshot, keep the pacing block's worker-raster gate instead.
        revealBehind = PrinterPreviewModel::IsLiveBandOutsideSpan (platenRow, span.firstRow, span.lastRow);

        moved       = PrinterPreviewModel::HasSpanMoved (span.firstRow, span.lastRow,
                                                         m_renderedSpan.firstRow, m_renderedSpan.lastRow);
        revealMoved = PrinterPreviewModel::RevealMoved (revealRow, revealCol,
                                                        m_renderedRevealRow, m_renderedRevealCol);

        // Two ways to skip a frame, sharing the force/moved override:
        //   - nothing changed at all, or
        //   - something did, but the last render was too recent to pace another
        //     (the change lands next frame).
        // As one expression: render when urgent, else only when a real change has
        // waited out the interval.
        urgent  = force || moved || m_forceRender;
        changed = revealMoved || !m_hasRendered || (activity != m_renderedActivity);
        paced   = (nowMs - m_lastRenderMs) >= s_kMinRenderIntervalMs;

        if (urgent || (changed && paced))
        {
            if (rows <= 0)
            {
                ShowBlankSheet();
                m_revealInk = false;
            }
            else if (worker.TrySnapshotPresentedSpan (span.firstRow, span.lastRow, spanRaster))
            {
                // Ink only ever accretes in the live pin band(s) at the print frontier;
                // every row above the band that was live at the last render is final.
                // So the ink image and canvas need refreshing only from here down --
                // the rest is reused via memmove -- which keeps per-frame render cost
                // flat instead of O(page). The full-page redraw every frame (activity
                // ticks each frame, forcing a whole-span re-render + recompose) was what
                // made later rows print progressively slower as the sheet grew. A fresh
                // panel (nothing rendered yet) marks everything dirty for a full render.
                // The presented layer changed everywhere the head painted since the LAST
                // render -- normally a band or two at the platen, but a whole run of rows
                // if the UI was frozen (a modal disk picker blocks compositing while the
                // background worker keeps printing). Dirty from the last-rendered platen,
                // not just a fixed window, or those frozen-through rows keep their stale
                // pixels (an overprint that finished during the freeze reads as its first
                // pass only -- green shows as yellow). The reveal is baked into the
                // presented pixels, so RenderSpan's mask stays off (-1).
                int   dirtyFromAbs = PrinterPreviewModel::GetDirtyFromRow (m_hasRendered, platenRow, m_renderedPlaten);

                RenderSpan (spanRaster, span.firstRow, span.lastRow, dirtyFromAbs, -1, revealLo, revealHi);

                // Tell the audio whether the head passed over ink (buzz) vs blank feed
                // (silent) -- CAUGHT-UP frames only. While the reveal trails the guest,
                // the pacing block above already set m_revealInk from the live band's
                // WORKER-raster extent: this span snapshot cannot serve there, because
                // at catch-up speed the reveal races ahead of the EASED viewport pan,
                // the live band falls outside the snapshot, and GetCell reads blank --
                // the missing CATALOG buzz. Caught up, the span IS the live region, so
                // sample the FULL column span the head swept SINCE THE LAST FRAME, not
                // a fixed lookback: at carriage speed the head advances more dots per
                // frame than a short window is wide, so a thin feature crossed between
                // two frames (a border edge, a lone glyph) used to fall between the
                // samples and drop the buzz. A small bridge behind the leading edge
                // keeps a word buzzing across the blank gaps between glyphs (the audio
                // hold bridges the rest). On a line wrap the column jumps margin to
                // margin -- no contiguous swept span exists, so sample the entire band:
                // any ink means the pass the head just ran is a printing pass (buzz);
                // a blank band (line / form feed) stays silent.
                if (!revealBehind)
                {
                    PrinterPreviewModel::InkSample   sample = PrinterPreviewModel::GetAudioSampleWindow (
                        sweepLtr, m_renderedRevealCol, revealCol, revealRow, m_renderedRevealRow);

                    // Sample where the HEAD physically is (platenRow), not the reveal
                    // frontier: an overprint pass (Print Shop lays a color band L>R then
                    // re-strikes the SAME row R>L in the next primary) sits at row R while
                    // the monotonic frontier already advanced a band past it, so sampling
                    // the frontier would read the blank row below and drop the buzz.
                    m_revealInk = PrinterPreviewModel::HasBandInk (spanRaster, span.firstRow, platenRow,
                                                                   sample.loCol, sample.hiCol);
                }
            }
            else
            {
                ShowBlankSheet();   // no active job: fresh paper in the platen
                m_revealInk = false;
            }

            m_renderedSpan      = span;
            m_renderedActivity  = activity;
            m_renderedRows      = rows;
            m_renderedRevealRow = revealRow;
            m_renderedRevealCol = revealCol;
            m_renderedPlaten    = platenRow;
            m_lastRenderMs      = nowMs;
            m_hasRendered       = true;
            m_forceRender       = false;
            Invalidate();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::SetStrip
//
//  Direct push for worker-less paths (no printer card / tests): same viewport
//  and span render, sourced from the supplied raster instead of the worker.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::SetStrip (const PrintRaster & raster)
{
    int                     rows = raster.GetRowsUsed();
    PrinterViewport::Span   span;
    PrintRaster             spanRaster;



    // Same no-paper guard as RefreshLive: nothing to render onto yet.
    if (m_paper != nullptr)
    {
        // A shorter raster than last time means the strip was replaced, not
        // appended to, so the viewport's live row no longer exists.
        if (rows - 1 < m_viewport.GetLiveRow())
        {
            m_viewport.Reset();
        }

        if (rows <= 0)
        {
            ShowBlankSheet();
        }
        else
        {
            m_viewport.Advance (rows - 1);

            // One-shot push: place panZoom's eased position on the follow
            // target (no glide) and render that bottom-anchored span.
            m_panZoom.SetPanYBounds ((float) m_viewport.GetMinBottomRow(), (float) m_viewport.GetMaxBottomRow());

            if (m_viewport.IsFollowingLive())
            {
                m_panZoom.SetPanYTarget ((float) m_viewport.GetLiveRow());
            }

            m_panZoom.SnapPanY (m_panZoom.GetPanYTarget());
            m_panYSeeded = true;

            span.lastRow  = (int) std::lround (m_panZoom.GetPanY());
            span.firstRow = (std::max) (0, span.lastRow - m_viewport.GetViewportRows() + 1);
            raster.CopyRowSpan (span.firstRow, span.lastRow, spanRaster);
            RenderSpan (spanRaster, span.firstRow, span.lastRow, -1, -1, 0, 0);   // dirtyFromAbs -1: full render, no live head

            m_renderedSpan = span;
            m_renderedRows = rows;
        }

        // Both paths rendered something, blank sheet included.
        m_hasRendered = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::ShowBlankSheet
//
//  A blank sheet rather than an empty window, so the preview always reads as
//  "paper loaded, nothing printed yet" -- same fanfold canvas, no content.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::ShowBlankSheet()
{
    ComposeCanvas (nullptr, 0, 0, -1, 0, 0, -1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::RenderSpan
//
//  Render the (rebased) span raster, then compose it onto the fanfold canvas.
//  `firstAbsRow`/`lastAbsRow` are the span's bounds in strip-absolute terms:
//  the canvas bottom is the span's LAST row (the live row at the platen), and
//  the sprocket-hole / perforation phase keys off the same frame so the
//  furniture scrolls WITH the paper instead of sitting still while content
//  slides past it. The reveal pair (band top + head column, FR-034) clips
//  the live line; -1 disables.
//
//  The ink render is the expensive step, so it is cached by absolute row:
//  scrolling shifts the window over UNCHANGED content and only the newly
//  exposed rows are rendered (the rest memmove within the cache), while ink
//  still accreting in the live band re-renders only from `dirtyFromAbs` down
//  -- rows above are final. A span that stops lining up, or `dirtyFromAbs` at
//  or above the span top (e.g. -1), rebuilds the whole image.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::RenderSpan (const PrintRaster & spanRaster, int firstAbsRow, int lastAbsRow,
                               int dirtyFromAbs, int revealBandTopAbs, int revealLoDots, int revealHiDots)
{
    HRESULT                  hr       = S_OK;
    int                      spanRows = lastAbsRow - firstAbsRow + 1;
    bool                     haveImg  = false;
    bool                     composes = true;
    size_t                   rowBytes = 0;
    PaperRenderer            renderer;
    PaperRenderer::Options   opt;



    if (spanRows <= 0)
    {
        // Degenerate span: blank paper, furniture still tracking the scroll.
        // This composes its own frame, so the one at the bottom is skipped.
        m_spanImgValid = false;
        ComposeCanvas (nullptr, 0, lastAbsRow, -1, 0, 0, -1);
        composes = false;
    }
    else
    {
        opt.outputDpi = s_kPreviewDpi;
        opt.style     = DotStyle::Ink;
        rowBytes      = (size_t) m_spanImg.width * 4;   // previous frame's width, deliberately

        // Incremental update, keyed by absolute row. The cache already holds the
        // ink for every row still on-screen; only two kinds of row need work: those
        // scrolled newly into view, and the live pin band at the frontier
        // (`dirtyFromAbs` down) whose ink is still accreting. Everything above is
        // final and reused via memmove, so the per-frame render stays flat instead
        // of O(page) -- the whole-span redraw every frame is what made later rows
        // print progressively slower. `dirtyFromAbs` at/above the span top (e.g. -1)
        // marks the whole span dirty, collapsing to a full re-render.
        if (m_spanImgValid && m_spanImg.height == spanRows)
        {
            int   delta = firstAbsRow - m_spanImgFirstAbsRow;   // + = scrolled toward live

            if (delta >= 0 && delta < spanRows)
            {
                int  dirtyFirst   = 0;
                int  exposedFirst = 0;
                int  renderFirst  = 0;

                if (delta > 0)
                {
                    memmove (m_spanImg.GetPixel (0, 0), m_spanImg.GetPixel (0, delta),
                             rowBytes * (spanRows - delta));   // shift retained rows up
                }

                dirtyFirst = (dirtyFromAbs > firstAbsRow) ? (dirtyFromAbs - firstAbsRow) : 0;
                exposedFirst = spanRows - delta; // rows scrolled into view (spanRows when delta==0)
                renderFirst = (std::min) (dirtyFirst, exposedFirst);

                if (renderFirst >= spanRows)
                {
                    // Reveal-only frame (no scroll, nothing accreting on-screen):
                    // the cached ink is current; ComposeCanvas sweeps the reveal.
                    m_spanImgFirstAbsRow = firstAbsRow;
                    haveImg              = true;
                }
                else
                {
                    int         tailRows = spanRows - renderFirst;
                    RgbaImage   tail;

                    hr = renderer.Render (spanRaster, renderFirst, spanRows - 1, opt, tail);

                    if (SUCCEEDED (hr) && tail.width == m_spanImg.width && tail.height == tailRows)
                    {
                        memcpy (m_spanImg.GetPixel (0, renderFirst), tail.GetPixel (0, 0), rowBytes * tailRows);
                        m_spanImgFirstAbsRow = firstAbsRow;
                        haveImg              = true;
                    }
                }
            }
            else if (delta < 0 && -delta < spanRows && dirtyFromAbs > lastAbsRow)
            {
                // Pure scroll back over finished content (user scrolled up; the
                // accreting frontier is below the view, so nothing on-screen
                // changes). Shift down and render the newly exposed top edge.
                int         newCount = -delta;
                RgbaImage   edge;

                memmove (m_spanImg.GetPixel (0, newCount), m_spanImg.GetPixel (0, 0), rowBytes * (spanRows - newCount));

                hr = renderer.Render (spanRaster, 0, newCount - 1, opt, edge);

                if (SUCCEEDED (hr) && edge.width == m_spanImg.width && edge.height == newCount)
                {
                    memcpy (m_spanImg.GetPixel (0, 0), edge.GetPixel (0, 0), rowBytes * newCount);
                    m_spanImgFirstAbsRow = firstAbsRow;
                    haveImg              = true;
                }
            }
        }

        if (!haveImg)
        {
            hr = renderer.Render (spanRaster, 0, spanRows - 1, opt, m_spanImg);

            if (FAILED (hr) || m_spanImg.width <= 0 || m_spanImg.height != spanRows)
            {
                m_spanImgValid = false;
                composes       = false;   // keep the previous frame rather than flash a bad one
            }
            else
            {
                m_spanImgFirstAbsRow = firstAbsRow;
                m_spanImgValid       = true;
                m_spanImgGen++;      // full rebuild: force the canvas cache to rebuild wholesale
            }
        }

        // Span larger than the canvas: also keep the previous frame.
        if (m_spanImg.height > m_viewport.GetViewportRows())
        {
            composes = false;
        }

        if (composes)
        {
            ComposeCanvas (&m_spanImg, firstAbsRow, lastAbsRow, revealBandTopAbs, revealLoDots, revealHiDots, dirtyFromAbs);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::ComposeCanvas
//
//  Builds the fanfold-paper view (FR-032): a fixed full-viewport canvas at
//  9.5" stock width -- tractor strips with sprocket holes down both edges,
//  light vertical perforations where the strips tear off, cross perforations
//  at every 11" page boundary. The canvas bottom is `bottomAbsRow` (the
//  span's live row, where the platen will be) and content rows land at their
//  true strip positions above it -- ink that ends before the live row keeps
//  its trailing gap instead of being dragged down to the platen. Hole and
//  perforation phase is strip-absolute, so the furniture feeds upward with
//  the paper. Constant canvas size = stable texture and scale-to-fit (no
//  zoom jumps). Holes are punched transparent so the dark mat shows through
//  them.
//
//  The FR-034 reveal mask clips the live pin band: rows at or below
//  `revealBandTopAbs` show ink only left of the paced head column, so the
//  head visibly lays ink as it sweeps. -1 disables the mask.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::ComposeCanvas (const RgbaImage * content, int contentFirstAbsRow, int bottomAbsRow,
                                  int revealBandTopAbs, int revealLoDots, int revealHiDots, int contentDirtyFromAbs)
{
    HRESULT  hr        = S_OK;
    int      canvasW   = s_kStockWidthPx;
    int      canvasH   = m_viewport.GetViewportRows();   // px == rows at 144 dpi
    int      topAbsRow = bottomAbsRow - canvasH + 1;   // canvas bottom = span's live row
    int      holeR     = s_kHoleRadiusPx;
    int      delta     = 0;



    if (m_canvas.size() != (size_t) canvasW * canvasH)
    {
        m_canvas.assign ((size_t) canvasW * canvasH, 0xFFFFFFFFu);
        m_canvasValid = false;
    }

    // Rebuild canvas rows [rowFirst..rowLast] (canvas-relative, inclusive)
    // from scratch: paper white, content blit with the FR-034 reveal clip,
    // perforations, then the sprocket holes whose circles reach the range.
    // Everything is a function of absolute row phase, so a range rebuild is
    // bit-identical to the same rows of a full rebuild.
    auto RebuildRows = [&] (int rowFirst, int rowLast)
    {
        rowFirst = (std::max) (rowFirst, 0);
        rowLast  = (std::min) (rowLast, canvasH - 1);

        if (rowLast < rowFirst)
        {
            return;
        }

        std::fill (m_canvas.begin() + (size_t) rowFirst * canvasW,
                   m_canvas.begin() + ((size_t) rowLast + 1) * canvasW, 0xFFFFFFFFu);

        // Content, bottom-anchored in the printable area, premultiplied for
        // the GPU blit (paper is opaque, but anti-aliased dot edges carry
        // alpha). Rows in the live pin band blit only up to the paced head
        // column; ink to its right stays paper white until the sweep gets
        // there (FR-034).
        if (content != nullptr)
        {
            int   yTop = (contentFirstAbsRow - topAbsRow);

            for (int y = 0; y < content->height; y++)
            {
                uint32_t    * dst    = nullptr;
                const Byte  * src    = nullptr;
                int           xStart = 0;
                int           xEnd   = 0;

                if (yTop + y < rowFirst || yTop + y > rowLast)
                {
                    continue;
                }

                dst = &m_canvas[(size_t) (yTop + y) * canvasW + s_kContentXPx];
                src = content->GetPixel (0, y);
                xEnd = content->width;

                // Rows in the live pin band reveal only the swept column span in
                // the carriage's current direction: [0, head] left-to-right, or
                // [head, width] on a right-to-left pass (FR-034, bidirectional).
                if (revealBandTopAbs >= 0 && contentFirstAbsRow + y >= revealBandTopAbs)
                {
                    xStart = std::clamp (revealLoDots * content->width / PrinterGrid::kDotsPerRow,
                                         0, content->width);
                    xEnd   = std::clamp (revealHiDots * content->width / PrinterGrid::kDotsPerRow,
                                         0, content->width);
                }

                for (int x = xStart; x < xEnd; x++)
                {
                    uint32_t  r = src[x * 4 + 0];
                    uint32_t  g = src[x * 4 + 1];
                    uint32_t  b = src[x * 4 + 2];
                    uint32_t  a = src[x * 4 + 3];

                    dst[x] = (a << 24) | ((r * a / 255) << 16) | ((g * a / 255) << 8) | (b * a / 255);
                }
            }
        }

        // Vertical tear-off perforations where the tractor strips meet the
        // sheet: dotted 1-px columns, phase locked to the paper.
        for (int y = rowFirst; y <= rowLast; y++)
        {
            if (PrinterFanfoldLayout::IsPerfDash (topAbsRow + y))
            {
                PrinterFanfoldLayout::DarkenPerf (m_canvas[(size_t) y * canvasW + s_kStripWidthPx - 1]);
                PrinterFanfoldLayout::DarkenPerf (m_canvas[(size_t) y * canvasW + canvasW - s_kStripWidthPx]);
            }
        }

        // Cross perforations at every page boundary (11" pitch).
        for (int y = rowFirst; y <= rowLast; y++)
        {
            if (PrinterFanfoldLayout::IsPageBoundaryRow (topAbsRow + y))
            {
                uint32_t *   row = &m_canvas[(size_t) y * canvasW];

                for (int x = 0; x < canvasW; x++)
                {
                    if (PrinterFanfoldLayout::IsPerfDash (x))
                    {
                        PrinterFanfoldLayout::DarkenPerf (row[x]);
                    }
                }
            }
        }

        // Sprocket holes: punched transparent (alpha 0 -- the mat shows
        // through) with a soft rim, centered in each strip on the 1/2"
        // pitch. Center rows just outside the range still reach into it, so
        // scan wider and clip the writes to the range.
        {
            int   xL = PrinterFanfoldLayout::GetHoleCenterX (canvasW, false);
            int   xR = PrinterFanfoldLayout::GetHoleCenterX (canvasW, true);

            for (int y = rowFirst - holeR - 1; y <= rowLast + holeR + 1; y++)
            {
                if (!PrinterFanfoldLayout::IsHoleCenterRow (topAbsRow + y))
                {
                    continue;   // y is not a hole-center row
                }

                for (int dy = -holeR - 1; dy <= holeR + 1; dy++)
                {
                    int   py = y + dy;

                    if (py < rowFirst || py > rowLast)
                    {
                        continue;
                    }

                    for (int dx = -holeR - 1; dx <= holeR + 1; dx++)
                    {
                        int   d2 = dx * dx + dy * dy;

                        for (int cx : { xL, xR })
                        {
                            uint32_t &   px = m_canvas[(size_t) py * canvasW + cx + dx];

                            if      (d2 <= holeR * holeR)             { px = 0x00000000u;   }
                            else if (d2 <= (holeR + 1) * (holeR + 1)) { px = s_kArgbHoleRim; }
                        }
                    }
                }
            }
        }
    };

    // Fast path: the SAME full-height content still sits aligned under the
    // canvas (no strip-start clamp, no wholesale ink re-render). Everything
    // that can change this frame lives in the BOTTOM rows -- the scroll-exposed
    // edge, the reveal band (old + new position), and the accreting ink tail
    // (`contentDirtyFromAbs` down) -- so shift the retained rows and rebuild
    // just the union of those. Rows above are reused. A whole-canvas rebuild
    // every frame is what made later rows of a tall page compose ever slower.
    bool   aligned = m_canvasValid
                     && content != nullptr && m_canvasHasContent
                     && m_canvasSpanGen == m_spanImgGen
                     && content->height == canvasH
                     && contentFirstAbsRow == topAbsRow;
    delta = topAbsRow - m_canvasTopAbs;

    if (aligned && std::abs (delta) < canvasH)
    {
        size_t  rowBytes     = (size_t) canvasW * 4;
        int     oldRevealTop = 0;
        int     newRevealTop = 0;
        int     contentTop   = 0;
        int     rebuildTop   = 0;

        if (delta > 0)
        {
            memmove (m_canvas.data(), m_canvas.data() + (size_t) delta * canvasW, rowBytes * (canvasH - delta));
        }
        else if (delta < 0)
        {
            memmove (m_canvas.data() + (size_t) (-delta) * canvasW, m_canvas.data(), rowBytes * (canvasH + delta));
        }

        // Union of the dirty regions, all anchored at the canvas bottom.
        oldRevealTop = (m_canvasRevealTop >= 0) ? m_canvasRevealTop - topAbsRow : canvasH;
        newRevealTop = (revealBandTopAbs  >= 0) ? revealBandTopAbs  - topAbsRow : canvasH;
        contentTop = (contentDirtyFromAbs > topAbsRow) ? (contentDirtyFromAbs - topAbsRow) : 0;
        rebuildTop = (std::min) (canvasH - 1, (std::min) (oldRevealTop, newRevealTop));

        rebuildTop = (std::min) (rebuildTop, contentTop);

        if (delta > 0)
        {
            rebuildTop = (std::min) (rebuildTop, canvasH - delta - holeR - 1);
        }

        RebuildRows (rebuildTop, canvasH - 1);

        if (delta < 0)
        {
            RebuildRows (0, -delta + holeR);   // scroll-up exposes the top edge too
        }
    }
    else
    {
        RebuildRows (0, canvasH - 1);
    }

    m_canvasTopAbs     = topAbsRow;
    m_canvasRevealTop  = revealBandTopAbs;
    m_canvasRevealLo   = revealLoDots;
    m_canvasRevealHi   = revealHiDots;
    m_canvasSpanGen    = m_spanImgGen;
    m_canvasHasContent = (content != nullptr);
    m_canvasValid      = true;

    PushCanvas();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::RestoreScene
//
//  Sets up the 3D scene on the window's new Direct3D device, or switches to
//  the flat paper view if that fails.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::RestoreScene()
{
    HRESULT  hr = S_OK;



    hr = m_scene->Initialize (GetPopupHost()->GetDevice(), GetPopupHost()->GetContext());
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (!m_scene->IsInitialized())
    {
        m_show3D = false;
        ApplyPresentation();
    }

    PushCanvas();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::PushCanvas
//
//  Passes the composed canvas to the current view: the 3D sheet's texture,
//  or the flat paper.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::PushCanvas()
{
    // A short leader is always on the 3D sheet: a loaded fanfold's edge sits
    // just past the head, and with nothing visible the printer reads as out
    // of paper.
    constexpr int   kLeaderRows = 48;   // ~1/3" of leading edge



    HRESULT  hr           = S_OK;
    int      canvasW      = s_kStockWidthPx;
    int      canvasH      = m_viewport.GetViewportRows();
    int      bottomAbsRow = m_canvasTopAbs + canvasH - 1;
    bool     hasCanvas    = m_canvasValid && m_canvas.size() == (size_t) canvasW * canvasH;



    BAIL_OUT_IF (!hasCanvas, S_OK);

    if (Is3DShown())
    {
        // The sheet above the head only exists as far as paper has fed past
        // it: bottomAbsRow IS that feed (rows 0..bottom have passed) -- no
        // phantom blank page on a fresh sheet.
        m_scene->SetPaperFeed01 ((float) std::clamp ((std::max) (bottomAbsRow, kLeaderRows), 0, canvasH)
                                 / (float) canvasH);
        hr = m_scene->SetContent (m_canvas.data(), canvasW, canvasH);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else if (m_paper != nullptr)
    {
        std::vector<uint32_t>   copy = m_canvas;

        m_paper->SetImage (std::move (copy), canvasW, canvasH);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OnMouse
//
//  A drag in flight takes its moves and its release first: the compass's,
//  the camera orbit's, the flat paper's scroll, or the zoomed view's framing.
//  Then a wheel or a press over the paper area is mapped to its gesture by
//  PrinterGestureMap. Whatever is left is the toolbar's, the zoom control's
//  or the window's. The zoom's slider opens over the paper, so a press on it
//  is the control's.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterPanel::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isMove  = (ev.kind == DxuiMouseEventKind::Move);
    bool  isDown  = (ev.kind == DxuiMouseEventKind::Down);
    bool  handled = false;



    if (m_focus == nullptr)
    {
        return DxuiWindow::OnMouse (ev);
    }

    handled = OnDragMouse (ev);
    handled = handled || OnPaperGesture (ev);

    if (!handled)
    {
        if (isMove)
        {
            UpdateTooltip (ev.positionDip.x, ev.positionDip.y);
        }
        else if (isDown)
        {
            m_tips.OnPress();
            m_focus->Clear();
        }

        handled = m_toolbar.OnMouse (ev);
        handled = handled || DxuiWindow::OnMouse (ev);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OnDragMouse
//
//  The moves and the release of a drag in flight. Every move goes to the
//  compass, so its parts light under the pointer. An orbit press turns the
//  camera only once it travels past the slop, and from then on the turn is
//  absolute from the press, so a long drag tracks the pointer exactly.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterPanel::OnDragMouse (const DxuiMouseEvent & ev)
{
    bool  isMove  = (ev.kind == DxuiMouseEventKind::Move);
    bool  isUp    = (ev.kind == DxuiMouseEventKind::Up);
    int   x       = ev.positionDip.x;
    int   y       = ev.positionDip.y;
    bool  handled = false;



    if (isMove && m_compass->IsVisible())
    {
        handled = m_compass->OnPointerMove (x, y);
    }
    else if (isUp && m_compass->IsVisible())
    {
        handled = m_compass->OnPointerUp (x, y);
    }

    // The compass took it, or it is not a drag's move or release.
    if (handled || (!isMove && !isUp))
    {
        return handled;
    }

    if (m_orbitArmed)
    {
        int  dx = x - m_orbitStartPx.x;
        int  dy = y - m_orbitStartPx.y;

        if (isMove && (m_orbitDragging || std::abs (dx) > SceneOrbit::kDragSlopPx || std::abs (dy) > SceneOrbit::kDragSlopPx))
        {
            float  rate = GetOrbitRadPerPx();
            float  lo   = 0.0f;
            float  hi   = 0.0f;

            Printer3DScene::GetPitchRange (lo, hi);

            m_orbitDragging = true;
            m_orbitYaw      = SceneOrbit::AddYaw   (m_orbitStartYaw,   -(float) dx * rate);
            m_orbitPitch    = SceneOrbit::AddPitch (m_orbitStartPitch,  (float) dy * rate, lo, hi);
        }
        else if (isUp)
        {
            m_orbitArmed    = false;
            m_orbitDragging = false;
        }

        handled = true;
    }
    else if (m_scrollDragging)
    {
        float  scale = (m_paper != nullptr) ? m_paper->GetPlacement().scale : 0.0f;

        // Content follows the pointer: a drag down brings earlier rows in.
        if (isMove && scale > 0.0f)
        {
            m_panZoom.PanByUser (-(float) (x - m_scrollLastPx.x) / scale,
                                 -(float) (y - m_scrollLastPx.y) / scale);
            m_scrollLastPx = ev.positionDip;
        }
        else if (isUp)
        {
            m_scrollDragging = false;
        }

        handled = true;
    }
    else
    {
        // The zoomed view's framing drag, which the controller tracks; true
        // only while one is in progress.
        handled = m_panZoom.OnMouse (ev);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OnPaperGesture
//
//  A wheel anywhere in the window, or a press over the paper area. Shift is
//  read from the keyboard as well as from the event, because a precision
//  touchpad sends Shift+slide without the Shift flag, as the desk scene
//  found.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterPanel::OnPaperGesture (const DxuiMouseEvent & ev)
{
    PrinterGestureInput  in;
    bool                 isOverZoom = m_statusBand.IsOverZoom (ev.positionDip) || m_statusBand.IsZoomDragging();
    int                  x          = ev.positionDip.x;
    int                  y          = ev.positionDip.y;
    bool                 handled    = true;



    in.isWheel   = (ev.kind == DxuiMouseEventKind::Wheel);
    in.isDown    = (ev.kind == DxuiMouseEventKind::Down);
    in.isLeft    = (ev.button == DxuiMouseButton::Left);
    in.ctrl      = ev.ctrl;
    in.shift     = ev.shift || (GetKeyState (VK_SHIFT) & 0x8000) != 0;
    in.onCompass = m_compass->HitPart (x, y) != DxuiOrbitControl::Part::None;
    in.onPaper   = !isOverZoom && IsPaperHit (x, y);
    in.is3D      = Is3DShown();

    if (in.isDown)
    {
        m_tips.OnPress();
    }

    switch (PrinterGestureMap::GetGesture (in))
    {
        case PrinterGesture::Compass:
            m_focus->Clear();
            handled = m_compass->OnPointerDown (x, y);
            break;

        case PrinterGesture::Zoom:
        case PrinterGesture::ScrollPaper:
            handled = m_panZoom.OnMouse (ev);
            break;

        case PrinterGesture::OrbitByNotch:
            OrbitBy (ev.wheelHorizontal ? ev.wheelDelta * SceneOrbit::kRadPerNotch : 0.0f,
                     ev.wheelHorizontal ? 0.0f : ev.wheelDelta * SceneOrbit::kRadPerNotch);
            break;

        case PrinterGesture::BeginOrbitDrag:
            m_focus->Clear();
            m_orbitArmed      = true;
            m_orbitDragging   = false;
            m_orbitStartPx    = ev.positionDip;
            m_orbitStartYaw   = m_orbitYaw;
            m_orbitStartPitch = m_orbitPitch;
            break;

        case PrinterGesture::BeginFramingDrag:
            m_focus->Clear();
            m_panZoom.OnMouse (ev);
            break;

        case PrinterGesture::BeginScrollDrag:
            m_focus->Clear();
            m_scrollDragging = true;
            m_scrollLastPx   = ev.positionDip;
            break;

        case PrinterGesture::None:
        default:
            handled = false;
            break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OnKey
//
//  Ctrl +/-/0 zoom via the controller (also the touchpad pinch path); Tab,
//  Shift+Tab, the arrows, Enter, Space and Home go to the chrome's focus
//  first, which also routes keys to an open popup; Up/Down, PageUp/PageDown
//  and Home/End scroll (FR-033); Escape hides the preview (its close-box does
//  the same).
//  Everything else falls through to the base, which fans the key to the
//  child controls.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterPanel::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = false;



    if (ev.kind == DxuiKeyEventKind::Down)
    {
        // Ctrl +/=, Ctrl -, Ctrl 0 -> zoom in / out / reset.
        handled = ev.ctrl && m_panZoom.OnKey (ev);
    }

    if (!handled && m_focus != nullptr)
    {
        handled = m_focus->OnKey (ev);
    }

    if (!handled && ev.kind == DxuiKeyEventKind::Down)
    {
        handled = true;   // set false again by the default case

        switch (ev.vk)
        {
            case VK_ESCAPE:
                HideWindow();
                break;

            case VK_UP:
                m_panZoom.PanByUser (0.0f, -(float) s_kArrowScrollRows);
                break;

            case VK_DOWN:
                m_panZoom.PanByUser (0.0f, +(float) s_kArrowScrollRows);
                break;

            case VK_PRIOR:
                m_panZoom.PanByUser (0.0f, -(float) PrinterGrid::kPageRows);
                break;

            case VK_NEXT:
                m_panZoom.PanByUser (0.0f, +(float) PrinterGrid::kPageRows);
                break;

            case VK_HOME:
                ScrollToEnd (true);
                break;

            case VK_END:
                ScrollToEnd (false);
                break;

            default:
                handled = false;
                break;
        }
    }

    // Keys not handled above go to the child controls.
    if (!handled)
    {
        handled = DxuiWindow::OnKey (ev);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::ScrollToEnd
//
//  Home scrolls back to the top of the paper. End scrolls to the live row and
//  follows it again.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::ScrollToEnd (bool toStart)
{
    float  target = (float) (toStart ? m_viewport.GetMinBottomRow() : m_viewport.GetMaxBottomRow());



    m_panZoom.PanByUser (0.0f, target - m_panZoom.GetPanYTarget());

    if (!toStart)
    {
        m_viewport.ResumeFollowing();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::SetShow3D
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::SetShow3D (bool show3D)
{
    if (show3D != m_show3D)
    {
        m_show3D = show3D;
        ApplyPresentation();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::ApplyPresentation
//
//  Makes the 3D printer or the flat paper visible, whichever is current, and
//  passes the canvas to it at once, so a swap never draws a blank view. A drag in
//  flight in the other view ends here.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::ApplyPresentation()
{
    if (m_paper != nullptr)
    {
        m_paper->SetVisible (!Is3DShown());
    }

    m_orbitArmed     = false;
    m_orbitDragging  = false;
    m_scrollDragging = false;
    m_forceRender    = true;

    LayoutCompass();
    PushCanvas();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::LayoutCompass
//
//  The compass sits in the paper area's bottom-right corner at the desk
//  scene's size and inset, while the 3D printer is visible and the area has
//  room for the printer beside it. It is a tab stop only while it is
//  visible.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::LayoutCompass()
{
    HRESULT  hr       = S_OK;
    LONG     sidePx   = m_scaler.ToPx (s_kCompassSideDip);
    LONG     marginPx = m_scaler.ToPx (s_kCompassMarginDip);
    RECT     paper    = m_paperRectPx;
    bool     hasRoom  = (paper.right - paper.left) > sidePx * s_kCompassMinSpanMul &&
                        (paper.bottom - paper.top) > sidePx + 2 * marginPx;
    RECT     rc       = {};



    BAIL_OUT_IF (m_compass == nullptr, S_OK);

    if (Is3DShown() && hasRoom)
    {
        rc.right  = paper.right  - marginPx;
        rc.bottom = paper.bottom - marginPx;
        rc.left   = rc.right     - sidePx;
        rc.top    = rc.bottom    - sidePx;

        m_compass->Layout     (m_compass->GetBounds(), m_scaler);
        m_compass->SetRect    (rc);
        m_compass->SetVisible (true);
    }
    else
    {
        m_compass->SetVisible (false);
    }

    if (m_focus != nullptr)
    {
        m_focus->SetCompassShown (m_compass->IsVisible());
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::WireCompass
//
//  The compass reports parts, steps and pixel travel; the panel turns them
//  into the orbit with the desk scene's signs. The content goes where the
//  arrow points, so the right arrow and a rightward drag turn the printer
//  the same way. A drag that starts on an arrow is locked to that arrow's
//  axis.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::WireCompass()
{
    m_compass->SetOnStep ([this] (DxuiOrbitControl::Part part)
    {
        switch (part)
        {
            case DxuiOrbitControl::Part::Left:   OrbitBy ( SceneOrbit::kCompassStepYawRad,   0.0f); break;
            case DxuiOrbitControl::Part::Right:  OrbitBy (-SceneOrbit::kCompassStepYawRad,   0.0f); break;
            case DxuiOrbitControl::Part::Up:     OrbitBy (0.0f, -SceneOrbit::kCompassStepPitchRad); break;
            case DxuiOrbitControl::Part::Down:   OrbitBy (0.0f,  SceneOrbit::kCompassStepPitchRad); break;
            default: break;
        }
    });

    m_compass->SetOnDrag ([this] (DxuiOrbitControl::Part part, float dxPx, float dyPx)
    {
        float  rate = GetOrbitRadPerPx();

        switch (part)
        {
            case DxuiOrbitControl::Part::Left:
            case DxuiOrbitControl::Part::Right:  OrbitBy (-dxPx * rate, 0.0f); break;
            case DxuiOrbitControl::Part::Up:
            case DxuiOrbitControl::Part::Down:   OrbitBy (0.0f,  dyPx * rate); break;
            default: break;
        }
    });

    m_compass->SetOnHome ([this] () { ResetView(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OrbitBy
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::OrbitBy (float yawRad, float pitchRad)
{
    float  lo = 0.0f;
    float  hi = 0.0f;



    Printer3DScene::GetPitchRange (lo, hi);

    m_orbitYaw   = SceneOrbit::AddYaw   (m_orbitYaw, yawRad);
    m_orbitPitch = SceneOrbit::AddPitch (m_orbitPitch, pitchRad, lo, hi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::ResetView
//
//  The compass orb: the authored camera, fit zoom with no pan, and the paper
//  back at the live row, following it.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::ResetView()
{
    m_orbitYaw   = 0.0f;
    m_orbitPitch = 0.0f;

    m_panZoom.ResetZoom();
    m_panZoom.ResetPan();
    m_viewport.ResumeFollowing();
    m_panZoom.SetPanYTarget ((float) m_viewport.GetLiveRow());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::GetOrbitRadPerPx
//
////////////////////////////////////////////////////////////////////////////////

float PrinterPanel::GetOrbitRadPerPx() const
{
    return SceneOrbit::GetRadPerPx ((float) (m_paperRectPx.right - m_paperRectPx.left));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::OnWindowClose
//
//  The close box hides the window, as Escape does.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::OnWindowClose()
{
    HideWindow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::HideWindow
//
//  Hides the window and calls the owner's callback, which saves its placement.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::HideWindow()
{
    Hide();

    if (m_focus != nullptr)
    {
        m_focus->Clear();
    }

    if (m_onHidden)
    {
        m_onHidden();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::DispatchCommand
//
//  A toolbar entry's action goes to the callback the shell set.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::DispatchCommand (PrinterCommandId id)
{
    const ActionFn *  action = nullptr;



    switch (id)
    {
        case PrinterCommandId::Print:    action = &m_onPrint;    break;
        case PrinterCommandId::SaveAs:   action = &m_onSaveAs;   break;
        case PrinterCommandId::Copy:     action = &m_onCopy;     break;
        case PrinterCommandId::FormFeed: action = &m_onFormFeed; break;
        case PrinterCommandId::Discard:  action = &m_onDiscard;  break;
    }

    if (action != nullptr && *action)
    {
        (*action)();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::GetPreferredHeightDip
//
//  The height at which the paper box is square at the minimum width: the
//  paper plus the caption, the toolbar and the status bar.
//
////////////////////////////////////////////////////////////////////////////////

int PrinterPanel::GetPreferredHeightDip()
{
    return kPaperSquareDip + kCaptionHDip + PrinterToolbar::kBandDip + DxuiStatusBar::GetBandDp();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::Layout
//
//  The command strip runs along the top, under the caption, and the status
//  bar along the bottom. The paper view fills the space between them, inset
//  from the left and right by the padding.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int   pad        = scaler.ToPx (kPadDip);
    int   captionH   = GetCaptionHeightPx();
    int   toolbarH   = m_toolbar.GetHeightPx (scaler);
    int   statusH    = m_statusBand.GetHeightPx (scaler);
    RECT  toolbarR   = { boundsDip.left, boundsDip.top + captionH,            boundsDip.right, boundsDip.top + captionH + toolbarH };
    RECT  statusR    = { boundsDip.left, boundsDip.bottom - statusH,          boundsDip.right, boundsDip.bottom };
    RECT  paperR     = { boundsDip.left + pad, toolbarR.bottom,               boundsDip.right - pad, statusR.top };



    // Our override replaces DxuiPanel::Layout, which would otherwise record the
    // panel's bounds; set them so Paint's backdrop fills the whole client.
    SetBounds (boundsDip);

    m_paperRectPx = paperR;   // the 3D scene's viewport (before-present hook)
    m_scaler      = scaler;

    if (m_paper != nullptr)
    {
        m_paper->Layout (paperR, scaler);
    }

    if (m_focus != nullptr)
    {
        m_toolbar.Layout    (toolbarR, scaler);
        m_statusBand.Layout (statusR,  scaler);
    }

    LayoutCompass();

    m_tooltip.SetViewportSize (boundsDip.right - boundsDip.left,
                               boundsDip.bottom - boundsDip.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterPanel::Paint
//
//  Fill the client with the theme's panel color, draw the toolbar's and the
//  status bar's surfaces, then let the base pump paint the paper view, the
//  toolbar's entries and the zoom control. The keyboard focus ring on the zoom
//  control goes over those.
//
//  Paint does not fill the paper rect when the 3D scene owns it: the scene
//  is drawn from the before-present hook, under this painter's flush, and a
//  fill here would cover it.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT      b     = GetBounds();
    RECT      p     = m_paperRectPx;
    uint32_t  frame = theme.Background();



    if (Is3DShown() && p.right > p.left)
    {
        painter.FillRect ((float) b.left, (float) b.top,
                          (float) (b.right - b.left), (float) (p.top - b.top), frame);
        painter.FillRect ((float) b.left, (float) p.bottom,
                          (float) (b.right - b.left), (float) (b.bottom - p.bottom), frame);
        painter.FillRect ((float) b.left, (float) p.top,
                          (float) (p.left - b.left), (float) (p.bottom - p.top), frame);
        painter.FillRect ((float) p.right, (float) p.top,
                          (float) (b.right - p.right), (float) (p.bottom - p.top), frame);
    }
    else
    {
        painter.FillRect ((float) b.left, (float) b.top,
                          (float) (b.right - b.left), (float) (b.bottom - b.top), frame);
    }

    if (m_focus != nullptr)
    {
        m_toolbar.PaintUnder (painter, text, theme);
        m_statusBand.Paint   (painter, text, theme);
    }

    DxuiPanel::Paint (painter, text, theme);

    if (m_focus != nullptr)
    {
        m_statusBand.PaintFocus (painter, theme, m_focus->IsZoomFocused() && IsFocusCueVisible());
    }

    if (m_focus != nullptr && IsFocusCueVisible() && m_focus->IsCompassFocused() && m_compass->IsVisible())
    {
        RECT  rc = m_compass->GetBounds();

        DxuiFocusRing::Around (painter,
                               (float) rc.left,
                               (float) rc.top,
                               (float) (rc.right - rc.left),
                               (float) (rc.bottom - rc.top),
                               m_scaler,
                               theme.FocusRing());
    }
}
