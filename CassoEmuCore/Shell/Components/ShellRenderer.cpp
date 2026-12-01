#include "Pch.h"

#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineBuilder.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Ui/ThemeManager.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/DiskManager.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellPrinter.h"
#include "Shell/Components/ShellUpdater.h"
#include "Shell/EmulatorShellInternal.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
#include "Config/CrtPresets.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Ui/PrinterPanel.h"
#include "Ui/DiskInspector/DiskInspectorWindow.h"
#include "Core/PathResolver.h"
#include "Version.h"
#include "BuildInfo.h"
#include "resource.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2c/Apple2cRomBank.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/FramePacing.h"
#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Layout/DriveRowLayout.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Core/Prng.h"
#include "Config/DiskSettings.h"
#include "Core/UnicodeSymbols.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Video/PixelFormat.h"
#include "Video/MonochromeTint.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Ui/DriveWidgetController.h"
#include "Shell/DiskMru.h"
#include "Ui/Dialogs/DialogBodyContent.h"
#include "Ui/Dialogs/MessageDialog.h"
#include "Ui/Dialogs/SalvageDialogContent.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsSheet.h"   // TEMP (T162 3a dev trigger)
#include "Seams/Win32IntentChannel.h"
#include "Devices/Disk/PreservedCopy.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer
//
////////////////////////////////////////////////////////////////////////////////

ShellRenderer::ShellRenderer (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~ShellRenderer
//
////////////////////////////////////////////////////////////////////////////////

ShellRenderer::~ShellRenderer() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeRenderer
//
//  Points the framebuffer renderer at the host's D3D resources and hooks it
//  into the host's paint pump.
//
//  The renderer owns NO device, swap chain, or Present call -- the host owns
//  all three. This is what lets Dxui chrome paint on top of the emulator
//  image in one pass: the renderer composites the Apple ][ framebuffer into
//  the host's back buffer from the before-present hook, then the host paints
//  its chrome over it and presents once (DxuiHwndSource::PaintPump).
//
//  The hook reads m_pendingFramebuffer, which RunMessageLoop stages each UI
//  frame. A null value means "no new emulator frame", and the last upload is
//  re-composited -- that is the case that makes the render-skip gate cheap:
//  chrome can repaint over a static emulator image without re-uploading it.
//
//  The composite result is dropped deliberately. A per-frame present hook has
//  no return channel; a transient failure corrects itself on the next frame,
//  and a persistent one (device lost) is both visible on screen and handled by
//  the renderer's own device-reset path, not from inside the hook.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellRenderer::InitializeRenderer()
{
    HRESULT  hr = S_OK;



    // Initialize the Apple ][ framebuffer renderer against the host's
    // D3D11 device + DXGI swap chain (full host ownership). The host
    // owns Present; the renderer composites the framebuffer into the
    // host back buffer from the before-present hook wired below. The
    // initial target rect is the DxuiViewport bounds computed during
    // CreateEmulatorWindow.
    hr = m_d3dRenderer.Initialize (m_shell.m_host->GetDevice(),
                                   m_shell.m_host->GetContext(),
                                   m_shell.m_host->GetSwapChain(),
                                   kFramebufferWidth,
                                   kFramebufferHeight,
                                   m_shell.m_viewportBoundsPx);
    CHR (hr);

    // Desk scene (spec 018): shares the host device with the framebuffer
    // renderer. Failure (broken embedded asset) asserts in debug and falls
    // back to a compact theme, since skeuomorphic drives exist only in the
    // scene.
    {
        HRESULT  hrScene = m_shell.m_scene->InitializeDeskScene();

        if (FAILED (hrScene))
        {
            m_shell.m_scene->FallBackFromDeskScene();
        }
    }

    // Composite the Apple ][ framebuffer before the host paints chrome on
    // top (DxuiHwndSource::PaintPump). m_pendingFramebuffer is staged each
    // UI frame by RunMessageLoop; nullptr means "no new emulator frame"
    // (re-composite last upload). With the desk scene active, the CRT chain
    // renders to the offscreen scene target and the 3D scene samples it on
    // the monitor glass -- the theme backdrop the host cleared stays visible
    // around the devices. Otherwise the classic direct composite runs.
    m_shell.m_host->SetBeforePresentHook ([this] ()
    {
        HRESULT  hrComposite = S_OK;



        if (m_shell.CrtMonitorActive())
        {
            // The CRT chain renders the picture into an exact-aspect rect
            // anchored at the texture origin -- sized to the picture's
            // MEASURED on-screen height so the glass samples ~1:1 texels
            // (over-rendering minifies, and the linear filter then averages
            // away the outermost pixel columns where the sag compresses the
            // edges) -- and NOT positioned by the projected bounding box,
            // whose keystone slop would shear the texel alignment.
            RECT  glassPx     = m_d3dRenderer.GetTargetBounds();
            int   measuredH   = (int) lroundf (DeskSceneLayout::MeasurePictureHeightPx (
                                    m_shell.m_scene->m_deskScene.Composition(), m_shell.m_scene->m_deskScene.MonitorModel().Surface(),
                                    kFramebufferWidth, kFramebufferHeight));
            int   pictureH    = (measuredH > 0) ? measuredH : (int) (glassPx.bottom - glassPx.top);
            int   pictureW    = 0;
            RECT  pictureRect = {};

            pictureH = std::min (pictureH, m_d3dRenderer.GetBackBufferHeight());
            pictureW = MulDiv (pictureH, kFramebufferWidth, kFramebufferHeight);

            if (pictureW > m_d3dRenderer.GetBackBufferWidth())
            {
                pictureW = m_d3dRenderer.GetBackBufferWidth();
                pictureH = MulDiv (pictureW, kFramebufferHeight, kFramebufferWidth);
            }

            // Anchored at the texture origin: the picture's edges coincide
            // with the texture's, so the CRT chain's neighbor-sampling
            // passes clamp onto the picture itself at the borders -- the
            // same behavior as the classic direct path. (The picture mesh's
            // boundary is the band boundary, so nothing ever samples across
            // the picture's texture edge.)
            pictureRect = RECT{ 0, 0, pictureW, pictureH };

            hrComposite = m_d3dRenderer.UploadAndCompositeOffscreen (m_pendingFramebuffer, pictureRect);

            if (SUCCEEDED (hrComposite))
            {
                // The chain aspect-fits within pictureRect; recompute the same
                // fit so the sampled subrect matches it exactly. The texture
                // IS pictureRect now, so this is very nearly the whole of it
                // -- only a rounding row or column of letterbox survives.
                RECT                       fitted     = ComputeAspectFitRectInRect (pictureRect,
                                                            kFramebufferWidth, kFramebufferHeight);
                CrtUvRect                  uv         = ComputeUvRectForFit (fitted,
                                                            pictureW, pictureH);
                ID3D11ShaderResourceView * displaySrv = m_d3dRenderer.GetSceneContentSrv();

                // Calibration mode: swap in the stripe pattern so the glass
                // texel mapping can be verified end to end.
                if (m_shell.m_scene->m_deskSceneDebug >= 2)
                {
                    m_shell.m_scene->EnsureSceneCalibration (fitted);

                    if (m_shell.m_scene->m_sceneCalibSrv != nullptr)
                    {
                        displaySrv = m_shell.m_scene->m_sceneCalibSrv.Get();
                    }
                }

                hrComposite = m_shell.m_scene->m_deskScene.Render (m_shell.m_host->GetBackBufferRtv(),
                                                                   displaySrv, uv,
                                                                   kFramebufferWidth, kFramebufferHeight);

                // Drive overlay strip, in fullscreen or with auto-hide on: the
                // slid band composed by TryPresentUiFrame's FSM tick, plus the
                // hidden-state activity glimmer in the corner (FR-015).
                if (m_shell.AreDrivesOnStrip() &&
                    m_shell.m_scene->m_stripRectPx.bottom > m_shell.m_scene->m_stripRectPx.top)
                {
                    HRESULT  hrStrip = RenderClippedStrip (m_shell.m_host->GetBackBufferRtv());

                    IGNORE_RETURN_VALUE (hrStrip, S_OK);
                }

                // Fullscreen only, whether the drives are on the strip or
                // slide up on the desk.
                if (m_shell.m_scene->m_stripState.ActivityIndicator() && m_d3dRenderer.IsFullscreen())
                {
                    m_shell.m_scene->m_deskScene.DrawDebugRect (GetStripGlimmerRect(), m_d3dRenderer.GetBackBufferWidth(),
                                                                m_d3dRenderer.GetBackBufferHeight(), 0xFFB01818);
                }

                // Layout diagnosis overlay: scene viewport red, projected
                // glass green, drive band yellow, switch band magenta.
                if (m_shell.m_scene->m_deskSceneDebug)
                {
                    int   bbW = m_d3dRenderer.GetBackBufferWidth();
                    int   bbH = m_d3dRenderer.GetBackBufferHeight();

                    m_shell.m_scene->m_deskScene.DrawDebugRect (m_shell.m_scene->m_deskScene.Composition().viewportPx, bbW, bbH, 0xFFFF3030);
                    m_shell.m_scene->m_deskScene.DrawDebugRect (m_shell.m_scene->m_deskScene.Composition().glassRectPx, bbW, bbH, 0xFF30FF30);

                    // The projected drive bounds ARE the drop-target rects the
                    // hit registry carries, so drawing them shows whether a
                    // refused drag is a bad rect or something upstream.
                    for (int i = 0; i < m_shell.m_scene->m_deskScene.Composition().driveCount; i++)
                    {
                        m_shell.m_scene->m_deskScene.DrawDebugRect (m_shell.m_scene->m_deskScene.Composition().driveRectPx[i], bbW, bbH, 0xFFFFA030);
                    }

                    m_shell.m_scene->m_deskScene.DrawDebugRect (m_shell.m_chrome->m_driveBand.GetBounds(), bbW, bbH, 0xFFFFFF30);
                    m_shell.m_scene->m_deskScene.DrawDebugRect (m_shell.m_chrome->m_switchBand.GetBounds(), bbW, bbH, 0xFFFF30FF);
                    m_shell.m_scene->m_deskScene.DrawDebugRect (m_shell.m_scene->m_stripRectPx, bbW, bbH, 0xFF30FFFF);
                }
            }
        }
        else
        {
            // Monitor off: the picture composites straight to the back buffer
            // as it always did. The 3D drives still render -- from the
            // after-paint hook below, since this composite writes the whole
            // back buffer and the opaque drive-band surface paints after it.
            hrComposite = m_d3dRenderer.UploadAndComposite (m_shell.m_host->GetBackBufferRtv(),
                                                            m_pendingFramebuffer);
        }

        // Per-frame present hook with no return channel to propagate to.
        // A transient composite failure self-corrects next frame; a
        // persistent one (device lost) shows on screen and is handled by
        // the renderer's own device-reset path, not from here.
        IGNORE_RETURN_VALUE (hrComposite, S_OK);

        //  A Crt capture belongs HERE, at the end of the composite and
        //  before the chrome walk: the picture is finished and nothing has
        //  painted over it yet. Waiting until after the panel tree would
        //  collect the readouts and any chrome overlapping the viewport.
        ServiceCaptureRequest (CapturePoint::AfterPicture);
    });

    // With the monitor opted out the drives are the only scene objects, and
    // they render HERE -- after the chrome painted -- because the classic
    // composite blacks out the whole back buffer and the drive band's opaque
    // surface would otherwise paint straight over them. The drive row keeps
    // its own depth pass, so it composes onto the finished frame.
    m_shell.m_host->SetAfterPaintHook ([this] (ID3D11RenderTargetView * rtv, int bbW, int bbH)
    {
        HRESULT  hrDrives = S_OK;


        //  A Scene capture is taken at the TOP of this hook, ahead of the
        //  early returns below -- it has to run whatever the monitor and
        //  theme state, and by here the panel tree has painted and the scene
        //  is whole. The drives rendered further down belong to the
        //  monitor-off path, which is the one case this ordering gets wrong;
        //  see the note in TakeScreenshot.
        ServiceCaptureRequest (CapturePoint::AfterChrome);

        if (m_shell.CrtMonitorActive() || !m_shell.DeskSceneActive())
        {
            return;
        }

        if (m_shell.AreDrivesOnStrip())
        {
            // Fullscreen without the monitor, or auto-hide on: the drives
            // live in the slide-up overlay strip, same as they do with the
            // monitor on.
            if (m_shell.m_scene->m_stripRectPx.bottom > m_shell.m_scene->m_stripRectPx.top)
            {
                hrDrives = RenderClippedStrip (rtv);
            }

            if (m_shell.m_scene->m_stripState.ActivityIndicator() && m_d3dRenderer.IsFullscreen())
            {
                m_shell.m_scene->m_deskScene.DrawDebugRect (GetStripGlimmerRect(), bbW, bbH, 0xFFB01818);
            }
        }
        else
        {
            hrDrives = m_shell.m_scene->m_deskScene.RenderStrip (rtv, m_shell.m_scene->m_deskScene.Composition());
        }

        IGNORE_RETURN_VALUE (hrDrives, S_OK);
    });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::RefreshCrtOverrideKeys
//
//  Rebuilds the four override keys for the monitor now on the desk.
//
//  Resolving the monitor costs a path lookup, a file read and a JSON parse,
//  so it cannot happen on the render path. Caching all four modes rather
//  than the active one means a color-mode change needs no invalidation at
//  all, and the per-frame lookup does not build a string.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::RefreshCrtOverrideKeys()
{
    const MonitorSpec &  monitor = ResolveMonitorForCurrentMachine();
    size_t               mode    = 0;



    for (mode = 0; mode < kCrtModeCount; mode++)
    {
        m_crtOverrideKeys[mode] = CrtResolver::MakeKey (monitor.configName, mode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::ResolveCrtForCurrentMode
//
//  The picture for the monitor and mode showing right now.
//
//  The color mode is loaded ONCE. Reading it twice would let a preemption
//  between the reads pair one mode preset with another mode overrides, which
//  is a race the previous two-load call sites carried.
//
////////////////////////////////////////////////////////////////////////////////

CrtResolved ShellRenderer::ResolveCrtForCurrentMode() const
{
    const ThemeCrtDefaults *  themeDefaults = nullptr;
    size_t                    mode          = (size_t) m_colorMode.load (std::memory_order_acquire);
    CrtOverrides              overrides;
    auto                      found         = m_shell.m_settings->GetPrefs().crtOverrides.end();



    if (mode >= kCrtModeCount)
    {
        mode = 0;
    }

    found = m_shell.m_settings->GetPrefs().crtOverrides.find (m_crtOverrideKeys[mode]);
    if (found != m_shell.m_settings->GetPrefs().crtOverrides.end())
    {
        overrides = found->second;
    }

    // Resolved defaults, never the base theme: the base drops the machine
    // variant overrides, which is what made the picture change brightness
    // depending on which caller set the parameters last.
    if (m_shell.m_settings->GetThemeManager() != nullptr && m_shell.m_settings->GetThemeManager()->GetActiveTheme() != nullptr)
    {
        themeDefaults = &m_shell.m_settings->GetThemeManager()->ActiveCrtDefaults();
    }

    return CrtResolver::Resolve (CrtPresets::GetPreset (mode), themeDefaults, overrides);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::ResolveMonitorForCurrentMachine
//
////////////////////////////////////////////////////////////////////////////////

const MonitorSpec & ShellRenderer::ResolveMonitorForCurrentMachine()
{
    JsonValue          doc;
    const JsonValue *  uiPrefs = nullptr;



    // The merged document, not the shipped one: a machine's monitor is
    // configuration like everything else in there, so a user copy that names a
    // different monitor is answered the same way the machine's own does.
    m_shell.m_settings->LoadMachineUiPrefs (doc, uiPrefs);

    return MonitorCatalog::ForMachineJson (doc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::SetColorModeLive
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::SetColorModeLive (int settingsColorModeIndex)
{
    ColorMode  mode = ColorMode::Color;



    switch (settingsColorModeIndex)
    {
        case 0:  mode = ColorMode::Color;     break;
        case 1:  mode = ColorMode::GreenMono; break;
        case 2:  mode = ColorMode::AmberMono; break;
        case 3:  mode = ColorMode::WhiteMono; break;
        default: return;
    }

    m_colorMode.store (mode, std::memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::SetColorMonitorTextArgbLive
//
//  Updates the Color-monitor text color read by RenderFramebuffer on the
//  next frame. Forces opaque alpha so a stray transparent value can't blank
//  the text.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::SetColorMonitorTextArgbLive (uint32_t argb)
{
    m_colorMonitorTextArgb.store (0xFF000000u | (argb & 0x00FFFFFFu), std::memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPresentUiFrame
//
//  One UI render cycle, and the answer to "was anything actually presented?"
//  -- which is what lets the caller park the thread instead of spinning.
//
//  Presenting is NOT unconditional. The 9-pass CRT post-process is expensive
//  enough (~20%% of GPU at a static BASIC prompt) that the frame is skipped
//  when neither the emulator framebuffer nor any CRT parameter changed and
//  the persistence trail has finished decaying. Everything in the middle of
//  this function exists to answer that question honestly: each subsystem that
//  is mid-animation calls MarkRedrawNeeded so its frames are not dropped.
//
//  The ones that must vote:
//
//    drive widgets   a door mid-open / mid-close, plus one frame after the
//                    last drive goes idle so the activity LED actually clears
//    open menus      a paused machine produces no framebuffer changes, so
//                    without this a menu opens in state only and looks dead
//    settings sheet  live Display edits must land on the very next present;
//                    otherwise a brightness drag waits for a cursor blink
//
//  CRT parameters are pushed every frame rather than on change, so a slider
//  edit is visible on the next present with no change-tracking to get wrong.
//
//  This also runs off a WM_TIMER during an OS modal move / size loop, which
//  is why the preview and printer audio keep running while the user holds the
//  title bar -- see OnModalLoopTick.
//
//  Presenting goes through InvalidateRect / UpdateWindow rather than a direct
//  Present: the host owns the paint pump, so the framebuffer is staged and a
//  synchronous WM_PAINT drives clear -> composite -> chrome -> present in the
//  one order that puts the chrome on top.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellRenderer::TryPresentUiFrame()
{
    HRESULT  hr                        = S_OK;
    bool     didPresent                = false;
    bool     anyDriveLive              = false;
    bool     framebufferDirtyThisFrame = false;
    bool     badgeMoved                = false;
    uint32_t driveSig                  = 0;
    std::shared_lock<std::shared_mutex>  lifetime (m_shell.m_machine.GetLifetimeLock(), std::try_to_lock);



    // The frame reads the machine's devices throughout -- the drive
    // controller for the widgets, the keyboard for the //c strip -- and a
    // machine switch on the CPU thread destroys and rebuilds them. The switch
    // holds the lifetime lock exclusively for the rebuild; the frame holds it
    // shared, and a frame that finds it taken simply does not present. Tried
    // rather than waited for, so a frame re-entered from a modal loop's timer
    // while the outer frame already holds it cannot wedge against a waiting
    // switch.
    if (!lifetime.owns_lock())
    {
        return false;
    }




    m_shell.m_disks->ExpireChangeBannerIfDue();
    m_shell.m_serialCard->Tick();
    m_shell.m_networkCard->Tick();

    //  The capture band a lost grab left standing, given back -- here, at the
    //  top of the frame, because re-docking repaints and nothing has been
    //  composed yet. See SyncStandInBanner for what sets this.
    if (m_shell.m_chrome->m_standInBandStale)
    {
        m_shell.m_chrome->m_standInBandStale = false;
        m_shell.m_chrome->ReflowChromeForChangeBand();
    }

    // Copy latest framebuffer under lock, then present with vsync
    {
        lock_guard<mutex> lock (m_framebufferMutex);

        if (m_framebufferReady)
        {
            m_framebufferReady                 = false;
            framebufferDirtyThisFrame = true;
        }
    }

    // / FR-038. Push the latest CRT params (brightness slider,
    // scanlines/bloom/color-bleed toggles + magnitudes) to the
    // renderer every UI frame so user edits land on the very next
    // present. The active theme's `crtDefaults` only apply when the
    // user hasn't customized anything yet (see MakeCrtParams), and they
    // come RESOLVED -- reading the base theme here dropped the machine
    // overrides, so the picture changed brightness whenever a resize let
    // the other caller set the parameters instead.
    {
        CrtParams  params = MakeCrtParams (ResolveCrtForCurrentMode(),
                                           (float) m_d3dRenderer.GetBackBufferWidth(),
                                           (float) m_d3dRenderer.GetBackBufferHeight());
        m_d3dRenderer.SetCrtParams (params);
    }

    // Skip the entire upload + 9-pass post-process when neither the
    // emulator framebuffer nor any CRT param changed (and the
    // persistence trail isn't still decaying). Saves ~20%% GPU at a
    // BASIC prompt. PeekMessage above still drains messages; the
    // brief sleep keeps this thread from spinning.
    //
    // FORCE PRESENT when the nav layer has an open menu so menu
    // hover / open / close transitions paint. Without this, a
    // paused machine produces no fb changes -> no Present -> menus
    // open in state-only and never repaint, looking dead.
    // Per-UI-frame chrome upkeep that used to live in the after-blit
    // hook: advance drive-door animations and force a present while a
    // door is mid-transition so the chrome keeps repainting even when
    // the emulator framebuffer is static.
    if (m_shell.m_disks->GetManager() != nullptr)
    {
        m_shell.m_disks->GetManager()->UpdateDriveWidgets();
    }

    m_shell.m_tapeDeck->SyncTapeChrome();

    // The capture bar and the fullscreen top chrome's reveal, both per-frame
    // because both answer where the pointer is right now.
    //
    // THE TOP CHROME FIRST: in fullscreen the capture bar hangs under the
    // toolbar, and bounds the tick has not written yet put the bar where the
    // strip was last frame -- visibly trailing it through the reveal.
    m_shell.m_chrome->TickFullscreenTopChrome();
    m_shell.m_chrome->SyncStandInBanner();
    m_shell.TraceControllerState();
    m_shell.m_chrome->SyncNotice();
    m_shell.m_chrome->SyncFrameRateReadout();
    m_shell.m_scene->SyncSceneViewReadout();


    for (const DriveWidgetState & st : m_shell.m_disks->GetDriveWidgetState())
    {
        bool  doorMoving = (st.doorState == DriveWidgetState::Door::Opening ||
                            st.doorState == DriveWidgetState::Door::Closing);
        bool  motorOn          = st.motorOn.load    (memory_order_relaxed);
        bool  diskActive       = st.diskActive.load (memory_order_relaxed);
        int   headQuarterTrack = st.headQuarterTrack.load  (memory_order_relaxed);

        anyDriveLive = anyDriveLive || motorOn || diskActive;

        // Everything about a drive that is VISIBLE, folded into one word so
        // the present vote below can ask whether it moved rather than whether
        // it is busy.
        //
        // The head position is in here because a 2D theme draws it: a seek
        // with the motor already running changes no flag, so without this the
        // readout would sit still until something else asked for a frame.
        //
        // EIGHT bits, because the value is in quarter-tracks and runs to 139.
        // Six bits was the first cut and it aliased: quarter-track 64 folded
        // onto 0, so a seek across the outer half of the disk moved the
        // signature not at all. The unknown -1 folds to 0xFF, which is past
        // the largest real position. Eleven bits per drive over two drives
        // stays well inside the word.
        driveSig = (driveSig << 11) | (motorOn ? 1u : 0u)
                                    | (diskActive ? 2u : 0u)
                                    | (doorMoving ? 4u : 0u)
                                    | ((uint32_t) (headQuarterTrack & 0xFF) << 3);

        if (doorMoving)
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }

        // A drive that has just gone quiet is FADING, and a fade nobody
        // redraws is a step with a delay in front of it. Nothing else asks
        // for these frames: the activity flags have already settled, the head
        // is not moving, and a static emulator picture skips the present
        // entirely. Ask for them until the fade is over.
        {
            int64_t  sinceMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                   std::chrono::steady_clock::now().time_since_epoch()).count()
                               - st.lastActiveMs;

            if (st.lastActiveMs != 0 && sinceMs >= 0 && sinceMs < DriveWidgetState::kActivityFadeMs)
            {
                m_d3dRenderer.MarkRedrawNeeded();
            }
        }
    }

    // A 2D drive's name roll wants frames for the same reason. Asked of the
    // WIDGETS rather than the states, since the roll's clock lives with the
    // label it is moving.
    {
        int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();

        for (const DriveWidget & drive : m_shell.m_disks->GetDriveChrome())
        {
            if (drive.IsNameRolling (nowMs))
            {
                m_d3dRenderer.MarkRedrawNeeded();
            }
        }
    }

    // The padlock coming or going wants a frame, and it is the one drive cue
    // that nothing else asks for one about: a mount rolls the label, activity
    // fades, a door swings, but write-protecting a disk moves no pixel the
    // machine owns. Left to the next unrelated redraw, the padlock appeared
    // whenever something else happened to repaint -- a theme hover, a
    // resize -- which read as the click not having worked.
    //
    // BOTH PRESENTATIONS, so it sits above the scene branch: the 2D widget
    // paints its own badge, and in the scene the padlock is a glyph on the
    // front of the disk's NAME, which is re-hung below.
    for (int i = 0; i < (int) m_driveWpShown.size(); i++)
    {
        bool  wp = m_shell.m_disks->GetDriveWidgetState()[i].writeProtect.Any();

        if (wp != m_driveWpShown[i])
        {
            m_driveWpShown[i] = wp;
            m_d3dRenderer.MarkRedrawNeeded();
            badgeMoved = true;
        }
    }

    // The info icon after the name is the same kind of cue: a mount, an eject
    // or a machine switch can bring it or take it away, and on a static
    // screen nothing else would ask for the frame that shows the change.
    for (int i = 0; i < (int) m_driveInfoShown.size(); i++)
    {
        bool  info = m_shell.m_disks->GetDriveWidgetState()[i].wozConflict;

        if (info != m_driveInfoShown[i])
        {
            m_driveInfoShown[i] = info;
            m_d3dRenderer.MarkRedrawNeeded();
            badgeMoved = true;
        }
    }

    // Refresh the drive bar's labels and lamps, in the desk theme and in a
    // compact one.
    if (m_shell.m_chrome->m_driveBarFan.IsVisible())
    {
        bool  sliding = m_shell.m_chrome->AnimateDriveBarFan();
        bool  changed = m_shell.m_chrome->SyncDriveBarViews();

        if (sliding || changed)
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }
    }

    // 3D scene drive visuals: activity lamp, door swing, and the padlock,
    // pushed from the same per-drive state the 2D widgets mirror. The scene
    // only rebuilds geometry when a value actually moved.
    if (m_shell.DeskSceneActive())
    {
        int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();

        for (int i = 0; i < 2; i++)
        {
            const DriveWidgetState &  st       = m_shell.m_disks->GetDriveWidgetState()[i];
            float                     t        = std::clamp ((float) (nowMs - st.animationStartTimeMs) /
                                                             (float) DriveWidgetState::kDoorAnimationMs, 0.0f, 1.0f);
            float                     progress = 0.0f;
            bool                      lampOn   = st.motorOn.load    (memory_order_relaxed) ||
                                                 st.diskActive.load (memory_order_relaxed);

            switch (st.doorState)
            {
                case DriveWidgetState::Door::Open:     progress = 1.0f;     break;
                case DriveWidgetState::Door::Opening:  progress = t;        break;
                case DriveWidgetState::Door::Closing:  progress = 1.0f - t; break;
                case DriveWidgetState::Door::Closed:   progress = 0.0f;     break;
            }

            m_shell.m_scene->m_deskScene.SetDriveVisuals (i, lampOn, progress, st.writeProtect.Any());
        }

        // Each desk drive's lamp is lit for a tenth of a second after a hard
        // disk command, so a run of reads reads as steady activity, and while
        // a 3.5-inch drive's motor runs. A 3.5-inch drive with a disk in is
        // drawn with the disk in its slot. An HD20SC's front has its card's
        // model label ("20SC").
        {
            const auto  & cards  = m_shell.m_machine.GetRefs().scsiCards;
            uint64_t      now    = m_shell.m_machine.GetCpu() != nullptr ? *m_shell.m_machine.GetCpu()->GetBusCyclePtr() : 0;
            uint64_t      window = m_shell.m_machine.GetConfig().clockSpeed / 10;
            DeskScene   & scene  = m_shell.m_scene->m_deskScene;



            for (int i = 0; i < scene.GetExtraCount(); i++)
            {
                const DeskDrive  & drive = scene.GetExtraDrive (i);
                std::wstring       label = (drive.model == DeskDriveModel::HardDisk20SC && !cards.empty()) ? cards[0]->GetModelLabel() : std::wstring();



                scene.SetExtraVisuals (i, m_shell.m_scene->IsDriveBusy (drive, now, window), m_shell.m_scene->HasDiskIn (drive), label);
            }
        }

        // The volume wheel stands where the tape volume is, however it was
        // last set -- dragged, or from the Settings slider.
        m_shell.m_scene->m_deskScene.SetRecorderVolumeTurn (m_shell.m_audio->GetTapeSource().GetVolume() * ShellDeskScene::s_kVolumeWheelTurnRad);

        // A mount or eject changes the basename strip under the drive, and so
        // does write-protecting the disk, since the padlock is a glyph at the
        // head of that name, and so does the info icon after it. None of them
        // runs a layout pass, so watch them here and re-hang the labels (with
        // their text measurement) on a change.
        {
            bool  labelsMoved = badgeMoved;

            for (int i = 0; i < (int) m_shell.m_scene->m_sceneLabelPath.size(); i++)
            {
                std::string  source = m_shell.m_machine.GetDiskStore().GetSourcePath (6, i);

                if (source != m_shell.m_scene->m_sceneLabelPath[i])
                {
                    m_shell.m_scene->m_sceneLabelPath[i] = source;
                    labelsMoved         = true;
                }
            }

            // The recorder's keys follow the transport, and a clicked key's
            // dip needs frames until it is back up.
            if (m_shell.m_scene->SyncRecorderKeys ((int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                                       std::chrono::steady_clock::now().time_since_epoch()).count()))
            {
                m_d3dRenderer.MarkRedrawNeeded();
            }

            // A name scrolling under the pointer moves every frame.
            if (m_shell.m_scene->m_sceneLabelHover >= 0 && m_shell.m_scene->m_sceneDiskLabelPeriod[(size_t) m_shell.m_scene->m_sceneLabelHover] > 0.0f)
            {
                labelsMoved = true;
            }

            if ((m_shell.m_scene->m_hoverExtra >= 0 || m_shell.m_scene->m_hoverDiskIi >= 0) &&
                m_shell.m_scene->m_sceneDiskLabelPeriod[(size_t) ShellDeskScene::s_kSceneHoverCell] > 0.0f)
            {
                labelsMoved = true;
            }

            if (labelsMoved)
            {
                m_shell.m_scene->SyncSceneDriveLabels();
                m_d3dRenderer.MarkRedrawNeeded();
            }
        }
    }

    // Fullscreen drive overlay strip (FR-015): tick the FSM from this
    // frame's observations, apply its capture effects, and compose the slid
    // band the hook will render. The flat themes ride the same FSM with the
    // 2D widgets laid into the band, so fullscreen hides the drives the same
    // way everywhere and brings them back the same way too.
    // The desk slide also raises the 3.5-inch drives, so a desk with only
    // those has drives to reveal too.
    bool  stripHasDrives = m_shell.DeskSceneActive()
                         ? m_shell.m_scene->DeskSceneDriveCount() > 0 || m_shell.m_scene->AreDrivesOnBar() ||
                           (m_shell.IsDeskSlideActive() && m_shell.m_scene->HasDockedExtra())
                         : ((m_shell.m_disks->GetManager() != nullptr) && m_shell.m_disks->GetManager()->HasSlot6Controller()) ||
                           m_shell.m_scene->AreDrivesOnBar();

    // On the windowed desk with the monitor, the same FSM moves the desk's
    // drives instead: its progress raises them onto the desk.
    if ((m_shell.AreDrivesOnStrip() || m_shell.IsDeskSlideActive()) && stripHasDrives)
    {
        StripInputs   inputs;
        StripEffects  effects;
        POINT         cursor     = {};
        RECT          client     = {};
        RECT          area       = m_shell.m_chrome->m_driveStripAreaPx;
        bool          deskSlide  = m_shell.IsDeskSlideActive();
        RECT          engageRect = deskSlide ? m_shell.m_chrome->m_deskSlideCoverPx : m_shell.m_scene->m_stripRectPx;
        int64_t       stripNowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                       std::chrono::steady_clock::now().time_since_epoch()).count();

        GetClientRect (m_shell.m_hwnd, &client);
        SetFlatStripTextClip (&area);

        inputs.nowMs = stripNowMs;

        // The reveal zone is one inch tall at the bottom of the strip's area
        // (the screen's bottom in fullscreen, the bottom of the center band
        // in a window), or the bottom half of the free space under the
        // monitor when that is more than two inches.
        if (GetCursorPos (&cursor) && ScreenToClient (m_shell.m_hwnd, &cursor) && PtInRect (&client, cursor))
        {
            LONG  edgeTop = m_shell.m_chrome->m_deskSlideRevealTopPx;



            inputs.pointerAtBottomEdge = PtInRect (&area, cursor) && cursor.y >= edgeTop;
            // Mid-slide the strip extends below its area, over the //c switch
            // strip. The strip stays raised only for a pointer on the part in
            // the area; otherwise a pointer on the switch strip raised it
            // again each time it went down.
            IntersectRect (&engageRect, &engageRect, &area);

            inputs.pointerOverStrip    = m_shell.m_scene->m_stripState.Mode() != StripMode::Hidden &&
                                         (PtInRect (&engageRect, cursor) || m_shell.m_chrome->IsPointOnDriveBar (cursor));
        }

        inputs.hotkey        = m_shell.m_scene->m_stripHotkeyPending;
        m_shell.m_scene->m_stripHotkeyPending = false;

        // A drive's menu pins the strip too, or the drive it was opened on
        // would slide away while the pointer is on the menu. So does a drag
        // of the window's frame, which takes the pointer off the strip.
        inputs.pinned        = m_shell.m_inSizeMove || m_shell.m_chrome->m_status.IsHolding (cursor) ||
                               m_shell.m_scene->m_stripBrowseOpen || m_shell.m_chrome->m_driveTooltip.IsVisible() ||
                               (m_shell.m_host != nullptr && m_shell.m_host->GetContextMenu().IsVisible());

        // LIVE, not Active: Mouse mode being CONFIGURED is not the guest
        // owning the pointer. At a BASIC prompt in Mouse mode the host
        // cursor is the only pointer there is, and the bottom edge must
        // summon the strip -- Active gated the reveal off for the whole
        // session on a machine whose mouse is built in.
        inputs.guestPointer  = m_shell.m_paddleCaptured    ? GuestPointerMode::Paddle
                             : m_shell.IsGuestMouseLive()    ? GuestPointerMode::Mouse
                             :                       GuestPointerMode::None;
        inputs.anyDriveActive = anyDriveLive;

        effects = m_shell.m_scene->m_stripState.Tick (inputs);

        if (effects.releaseCapture)
        {
            if (m_shell.m_paddleCaptured)
            {
                m_shell.StopPaddleCapture();
            }
            else
            {
                m_shell.m_scene->m_stripSuppressGuestMouse = true;
            }
        }

        if (effects.restoreCapture == GuestPointerMode::Paddle)
        {
            m_shell.StartPaddleCapture();
        }
        else if (effects.restoreCapture == GuestPointerMode::Mouse)
        {
            m_shell.m_scene->m_stripSuppressGuestMouse = false;
        }

        // The desk's slide re-solves the scene only when the progress moves,
        // and the frame at progress 0 is presented too, so nothing is left
        // part-way up.
        if (deskSlide)
        {
            float  progress = m_shell.m_scene->m_stripState.SlideProgress (stripNowMs);

            if (progress != m_shell.m_chrome->m_deskSlideProgress)
            {
                m_shell.m_chrome->ComposeDeskSlide (progress);
                m_shell.m_chrome->SlideDriveBar (progress);
                m_d3dRenderer.MarkRedrawNeeded();
            }

            // The dock magnifies under the pointer once it is up.
            if (m_shell.m_chrome->UpdateDockHover (cursor, PtInRect (&client, cursor) && PtInRect (&engageRect, cursor), stripNowMs))
            {
                m_d3dRenderer.MarkRedrawNeeded();
            }
        }

        // The band slides up from the bottom edge: only the top
        // `progress * height` sliver is on-screen mid-animation. The flat
        // widgets' band is the windowed drive bar's height; the scene's is
        // the row its drives compose into.
        else
        {
            PlaceStripSlide (stripNowMs);
        }

        // The strip's names ride its slide: re-hung every pass so they track
        // the band on its way in and out, and retire with it. The flat
        // widgets carry their own names.
        // The desk's slide re-hangs them in ComposeDeskSlide.
        if (m_shell.DeskSceneActive() && !deskSlide)
        {
            m_shell.m_scene->SyncSceneDriveLabels();
        }

        // The hidden-state glimmer is fullscreen only, so frames are requested
        // for it only there.
        if (m_shell.m_scene->m_stripState.Mode() != StripMode::Hidden ||
            (m_shell.m_scene->m_stripState.ActivityIndicator() && m_d3dRenderer.IsFullscreen()))
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }
    }
    else
    {
        // Not presenting the strip (windowed without auto-hide, or fullscreen
        // left): never strand a suppressed guest mouse.
        m_shell.m_scene->m_stripSuppressGuestMouse = false;
        m_shell.m_scene->m_stripRectPx             = {};

        SetFlatStripTextClip (nullptr);
    }

    PlaceFullscreenStatusBar ((m_shell.AreDrivesOnStrip() || m_shell.IsDeskSlideActive()) && stripHasDrives);

    // Keep presenting while the drives' visible state is CHANGING, plus the
    // one frame after it settles so the last change actually reaches the
    // screen. Doors mid-swing vote separately above; this covers the activity
    // lamps.
    //
    // CHANGING, not merely LIVE. The vote used to fire for as long as a motor
    // was energized, and a Disk II motor stays energized until the guest
    // writes $C0E8 -- which plenty of software simply never does once it has
    // loaded. A demo that leaves the drive spinning is faithful hardware
    // behavior, and it pinned Casso at a full 60 fps of nine-pass CRT
    // post-processing forever, over a picture that had not changed in
    // minutes. An LED that is steadily lit is not an animation.
    if (driveSig != m_lastDriveSig || m_driveSigSettling)
    {
        m_d3dRenderer.MarkRedrawNeeded();
    }

    m_driveSigSettling = (driveSig != m_lastDriveSig);
    m_lastDriveSig     = driveSig;

    // //c switch strip: refresh the disk-use LED (drive activity) and the
    // Ctrl-armed reset cue every UI frame so they track live state.
    if (m_shell.MachineHasCaseSwitches())
    {
        m_shell.m_chrome->SyncSwitchBarState();
    }

    hr = m_shell.m_printer->RenderPanelFrame();
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_shell.RenderDiskInspectors();

    if (m_shell.m_chrome->m_mainMenu.IsOpen())
    {
        m_d3dRenderer.MarkRedrawNeeded();
    }

    // While the modeless Settings sheet is open, force a present every UI
    // frame so live Display edits (brightness / contrast / scanlines / text
    // color) reflect in the emulator instantly. The retired SettingsWindow
    // was rendered inline in this loop each frame, which coupled the
    // emulator's present cadence to the settings edits; the standalone
    // sheet decoupled it, so between framebuffer changes (e.g. a cursor
    // blink) a CRT-param edit would otherwise wait for the next
    // NeedsPresent trigger and appear laggy.
    if (m_shell.m_settings->GetSheet() != nullptr)
    {
        m_d3dRenderer.MarkRedrawNeeded();
    }

    // An open toolbar picker previews live, so it needs the same treatment:
    // a highlight change alters the chrome or the picture, and without a
    // forced present the preview would wait for the next unrelated redraw.
    m_shell.m_chrome->SyncToolbarState();

    if (m_shell.m_chrome->m_toolbar.IsMenuOpen() || m_shell.m_chrome->m_status.GetBar().IsMenuOpen())
    {
        m_d3dRenderer.MarkRedrawNeeded();
    }

    // Drive the chrome tooltip dwell timers (joystick button, toolbar,
    // //c switch strip, drive widgets); each shows / hides its popup once
    // the open / close delay elapses after a hover.
    {
        int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();

        m_shell.m_chrome->m_toolbarTooltip.Tick   (nowMs);
        m_shell.m_chrome->m_statusTooltip.Tick    (nowMs);
        m_shell.m_chrome->m_switchBarTooltip.Tick (nowMs);
        m_shell.m_chrome->m_driveTooltip.Tick     (nowMs);
        m_shell.m_chrome->m_captionTooltip.Tick   (nowMs);

        if (m_shell.m_chrome->TickDriveBarZoomReadout (nowMs))
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }

        // The update indicator's shimmer asks for frames only while it sweeps;
        // between sweeps the idle loop sleeps until the next one is due.
        if (m_shell.m_updater->TickUpdateIndicator ((int64_t) GetTickCount64()))
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }

        // A new toolbar button's sparkle, the same way.
        if (m_shell.m_chrome->m_toolbar.TickSparkle ((int64_t) GetTickCount64(), DxuiSystemSettings::Instance().AreAnimationsEnabled()))
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }

        // An open menu's submenu waits out the system's show delay before it
        // opens, and the pointer resting on the row produces no messages, so
        // a present is requested every frame one is armed, as for the compass.
        if (m_shell.m_chrome->m_mainMenu.WantsTick() || m_shell.m_chrome->m_toolbar.WantsTick() || m_shell.m_chrome->m_status.GetBar().WantsTick())
        {
            m_shell.m_chrome->m_mainMenu.TickMenus         (nowMs);
            m_shell.m_chrome->m_toolbar.TickMenus          (nowMs);
            m_shell.m_chrome->m_status.GetBar().TickMenus (nowMs);

            m_d3dRenderer.MarkRedrawNeeded();
        }

        // The devices' right-click menu unfolds as it opens, and nothing but
        // a tick moves that along: unticked, it stays on its first frame, a
        // sliver a pixel or two tall.
        if (m_shell.m_host != nullptr && m_shell.m_host->GetContextMenu().WantsTick())
        {
            m_shell.m_host->GetContextMenu().Tick (nowMs);

            m_d3dRenderer.MarkRedrawNeeded();
        }

        // A HELD COMPASS ARROW REPEATS, and a held arrow produces no messages
        // to wake this loop -- the pointer is not moving, which is the very
        // condition the repeat exists for. So it votes for a present the
        // whole time it is held, not only on the frames it fires: without
        // that the loop parks and the repeat stops between steps.
        if (m_shell.m_scene->m_sceneCompass.WantsTick())
        {
            m_shell.m_scene->m_sceneCompass.Tick (nowMs);

            m_d3dRenderer.MarkRedrawNeeded();
        }

        if (m_shell.m_scene->StepCompassHint (nowMs))
        {
            m_d3dRenderer.MarkRedrawNeeded();
        }
    }

    // Refresh the printer status LED; marks a redraw itself on a change so
    // a static screen (e.g. a pending page at the BASIC prompt) repaints.
    m_shell.m_printer->UpdatePrinterStatus();

    // Auto-open the print preview when a print begins and stream the strip
    // into it live as the guest prints (non-destructive snapshot).
    m_shell.m_printer->UpdatePrinterPreview();

    didPresent = m_d3dRenderer.NeedsPresent (framebufferDirtyThisFrame);


    if (didPresent)
    {
        // Drive the host paint pump for this frame. Stage the emulator
        // framebuffer for the before-present hook, then request a
        // synchronous WM_PAINT: the host clears, the hook composites the
        // framebuffer, the chrome paints on top, and the host presents.
        m_pendingFramebuffer = framebufferDirtyThisFrame ? m_uiFramebuffer.data() : nullptr;
        InvalidateRect (m_shell.m_hwnd, nullptr, FALSE);
        UpdateWindow   (m_shell.m_hwnd);
    }

    return didPresent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PublishFramebuffer
//
//  Copies the freshly-rendered CPU framebuffer into the UI-visible
//  framebuffer under m_framebufferMutex and wakes the UI thread. Skips the whole
//  handoff when the frame is byte-identical to the one last published, so a
//  static screen stops driving the CRT post-process + Present at 60 Hz.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::PublishFramebuffer()
{
    HRESULT  hr = S_OK;
    BOOL     ok = FALSE;



    // THE UPSTREAM GATE ANSWERS A DIFFERENT QUESTION. RunCpuThreadFrame asks
    // whether the picture COULD have changed -- a write landed in a display
    // page, the mode moved, the flash phase flipped -- and it is deliberately
    // conservative, because guessing wrong the other way drops a frame the
    // user was waiting on.
    //
    // The flash phase is the one that matters here. It flips about four times
    // a second whatever is on screen, so a full-screen hi-res picture with no
    // text on it at all re-rasterized and republished at 3.7 Hz forever --
    // byte for byte the same image every time. Downstream that was enough to
    // keep resetting the persistence settle counter, and Casso ran the
    // nine-pass CRT chain at a full 60 fps over a still image indefinitely.
    //
    // So the handoff is gated on the RESULT rather than the prediction: a
    // frame identical to the one already published is not published again.
    // The compare is one pass over ~840 KB, and it only runs when the cheap
    // gate upstream already thought something moved.
    {
        lock_guard<mutex>  lock (m_framebufferMutex);

        bool  same = m_uiFramebuffer.size() == m_cpuFramebuffer.size()
                     && memcmp (m_uiFramebuffer.data(), m_cpuFramebuffer.data(),
                                m_cpuFramebuffer.size() * sizeof (uint32_t)) == 0;

        BAIL_OUT_IF (same, S_OK);

        m_uiFramebuffer    = m_cpuFramebuffer;
        m_framebufferReady = true;
    }

    if (m_frameReadyEvent != nullptr)
    {
        ok = SetEvent (m_frameReadyEvent);
        CWRA (ok);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShouldPublishFrame
//
//  Presentation-side pacing. Below Maximum speed the CPU thread is already
//  paced to one frame per vsync by its waitable timer, so every frame is
//  published. At Maximum speed emulation is unthrottled, so gate the
//  rasterize/publish to a ~60 Hz wall-clock cadence.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellRenderer::ShouldPublishFrame()
{
    SpeedMode  speed = m_shell.m_cpuManager.GetEffectiveSpeedMode();



    //  The clock lives in FrameClock, which is what makes the decision
    //  testable without a test having to wait for real time to pass.
    return m_frameClock.ShouldPublish (speed == SpeedMode::Maximum, s_kMaxSpeedPublishIntervalUs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeVideoModeSig
//
//  Packs every soft-switch that changes what the renderer produces into a
//  small integer: the base graphics/mixed/page2/hi-res selects plus the //e
//  80STORE / 80COL / ALTCHARSET / double-hi-res bits. Any change re-renders.
//  Mirrors exactly the inputs MachineManager::SelectVideoMode reads.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ShellRenderer::ComputeVideoModeSig()
{
    uint32_t                  sig = 0;
    Apple2eSoftSwitchBank *   iie = m_shell.m_machine.GetRefs().iieSoftSwitches;



    if (m_shell.m_machine.GetRefs().softSwitches != nullptr)
    {
        sig |= m_shell.m_machine.GetRefs().softSwitches->IsGraphicsMode() ? 0x01u : 0u;
        sig |= m_shell.m_machine.GetRefs().softSwitches->IsMixedMode()    ? 0x02u : 0u;
        sig |= m_shell.m_machine.GetRefs().softSwitches->IsPage2()        ? 0x04u : 0u;
        sig |= m_shell.m_machine.GetRefs().softSwitches->IsHiresMode()    ? 0x08u : 0u;

        if (iie != nullptr)
        {
            sig |= iie->Is80Store()     ? 0x10u : 0u;
            sig |= iie->Is80ColMode()   ? 0x20u : 0u;
            sig |= iie->IsAltCharSet()  ? 0x40u : 0u;
            sig |= iie->IsDoubleHiRes() ? 0x80u : 0u;
        }
    }

    return sig;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeFlashOn
//
//  Derives the text flash/cursor-blink phase from emulated time (total CPU
//  cycles), toggling every 16 emulated frames as the real VBL-driven blink
//  does. Computed independently of rendering so the gate can re-render on a
//  toggle without the flash freezing when frames are skipped.
//
////////////////////////////////////////////////////////////////////////////////

bool ShellRenderer::ComputeFlashOn()
{
    uint64_t  cyclesPerToggle = 16ull * m_shell.m_cyclesPerFrame;
    bool      flashOn         = true;   // no clock yet: show the glyph



    if (m_shell.m_machine.GetCpu() != nullptr && cyclesPerToggle != 0)
    {
        flashOn = ((m_shell.m_machine.GetCpu()->GetTotalCycles() / cyclesPerToggle) & 1ull) == 0;
    }

    return flashOn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeColorSig
//
//  Folds the monitor color mode and the color-monitor text color into one
//  value so a live change (View menu / Settings) re-renders the frame.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ShellRenderer::ComputeColorSig()
{
    uint64_t  mode = (uint64_t) m_colorMode.load (memory_order_acquire);
    uint64_t  argb = (uint64_t) m_colorMonitorTextArgb.load (memory_order_acquire);



    return (mode << 32) | argb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ServiceCaptureRequest
//
//  Called from both paint hooks. Fills the pending capture if this is the
//  point in the frame the plan asked for, and does nothing otherwise.
//
//  Read failures are swallowed here on purpose: `captured` stays false and
//  TakeScreenshot reports it once the frame is over. A paint hook is not a
//  place to raise anything -- it runs inside the host's pump, with a frame
//  half-built.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::ServiceCaptureRequest (CapturePoint atPoint)
{
    HRESULT   hr = S_OK;



    if (!m_pendingCapture.armed || m_pendingCapture.captured)
    {
        return;
    }

    if (m_pendingCapture.at != atPoint)
    {
        return;
    }

    if (m_pendingCapture.from == CaptureSource::PictureTarget)
    {
        hr = m_d3dRenderer.CaptureSceneTargetRegion (m_pendingCapture.regionPx, m_pendingCapture.image);
    }
    else
    {
        hr = m_d3dRenderer.CaptureBackBufferRegion (m_pendingCapture.regionPx, m_pendingCapture.image);
    }

    m_pendingCapture.captured = SUCCEEDED (hr);

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStripGlimmerRect
//
//  Fullscreen only: in a window the bar looks like a stray red box on the
//  desk, and the drives are close by at the bottom edge.
//
////////////////////////////////////////////////////////////////////////////////

RECT ShellRenderer::GetStripGlimmerRect() const
{
    constexpr int  kRightInsetPx  = 12;
    constexpr int  kBottomInsetPx = 8;
    constexpr int  kWidthPx       = 22;
    constexpr int  kHeightPx      = 6;
    RECT           area           = m_shell.m_chrome->m_driveStripAreaPx;



    return RECT { area.right  - kRightInsetPx  - kWidthPx,
                  area.bottom - kBottomInsetPx - kHeightPx,
                  area.right  - kRightInsetPx,
                  area.bottom - kBottomInsetPx };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFlatStripTextClip
//
//  The flat counterpart of RenderClippedStrip. The widgets' fills are drawn
//  before the //c switch strip and stay under it; their text is drawn in a
//  later pass, so only the text is cropped.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::SetFlatStripTextClip (const RECT * clipPx)
{
    m_shell.m_disks->GetDriveChrome()[0].SetTextClip (clipPx);
    m_shell.m_disks->GetDriveChrome()[1].SetTextClip (clipPx);
    m_shell.m_tapeDeck->GetWidget().SetTextClip (clipPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderClippedStrip
//
//  Crops the 3D strip to the picture area. Mid-slide the strip extends below
//  that area, and in a window the //c switch strip is down there: cropped,
//  the drives slide in and out from behind it instead of over it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellRenderer::RenderClippedStrip (ID3D11RenderTargetView * rtv)
{
    HRESULT  hr   = S_OK;
    RECT     area = m_shell.m_chrome->m_driveStripAreaPx;



    m_shell.m_scene->m_deskScene.SetClipRect (&area);

    hr = m_shell.m_scene->m_deskScene.RenderStrip (rtv, m_shell.m_scene->m_stripComp);

    m_shell.m_scene->m_deskScene.SetClipRect (nullptr);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildScreenshotFacts
//
//  Gathers what a screenshot can say about itself. Collecting only -- WHICH of
//  these a given mode actually emits is the composer's decision, and it is
//  made in core where a test can reach it.
//
//  Every value here already has an owner elsewhere and is reused rather than
//  re-derived: the version string is the one the WOZ creator stamp uses, the
//  monitor key is the one the user's CRT overrides are filed under, and the
//  pose comes from the same formatter as the on-screen readout. That is what
//  keeps a screenshot's account of itself from drifting away from the rest of
//  the application.
//
////////////////////////////////////////////////////////////////////////////////

ScreenshotFacts ShellRenderer::BuildScreenshotFacts (ScreenshotMode mode, const SYSTEMTIME & when) const
{
    ScreenshotFacts          facts;
    TIME_ZONE_INFORMATION    tz     = {};
    DWORD                    tzKind = 0;
    size_t                   mIndex = 0;
    const CrtParams &        crt    = m_d3dRenderer.GetCrtParams();



    facts.mode               = mode;
    facts.versionString      = string ("Casso ") + VERSION_STRING;
    facts.when               = when;
    facts.machineDisplayName = m_shell.m_machine.GetConfig().name;

    //  The offset the timestamp is expressed in. GetTimeZoneInformation
    //  reports Bias as minutes to ADD to local time to reach UTC, which is the
    //  opposite sign from the one RFC 1123 prints, and daylight time carries
    //  its own extra bias on top.
    tzKind = GetTimeZoneInformation (&tz);

    if (tzKind != TIME_ZONE_ID_INVALID)
    {
        LONG   bias = tz.Bias + ((tzKind == TIME_ZONE_ID_DAYLIGHT) ? tz.DaylightBias : tz.StandardBias);

        facts.utcOffsetMinutes = (int) -bias;
    }

    //  The key the user's CRT overrides are filed under, taken from the cache
    //  the render path already keeps rather than re-resolved: resolving the
    //  monitor costs a path lookup, a file read and a JSON parse.
    mIndex = (size_t) m_colorMode.load (std::memory_order_acquire);

    if (mIndex < kCrtModeCount)
    {
        facts.monitorKey = m_crtOverrideKeys[mIndex];
    }

    if (m_shell.DeskSceneActive())
    {
        facts.hasScenePose  = true;
        facts.orbitYawRad   = m_shell.m_scene->m_sceneView.orbitYawRad;
        facts.orbitPitchRad = m_shell.m_scene->m_sceneView.orbitPitchRad;
        facts.zoom          = m_shell.m_scene->m_sceneView.zoom;
        facts.panX          = m_shell.m_scene->m_sceneView.panX;
        facts.panY          = m_shell.m_scene->m_sceneView.panY;
    }

    facts.crt.brightness        = crt.brightness;
    facts.crt.contrast          = crt.contrast;
    facts.crt.gamma             = crt.gamma;
    facts.crt.scanlineIntensity = crt.scanlineIntensity;
    facts.crt.bloomStrength     = crt.bloomStrength;
    facts.crt.bloomRadius       = crt.bloomRadius;
    facts.crt.colorBleedWidth   = crt.colorBleedWidth;
    facts.crt.persistence       = crt.persistence;

    return facts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeScreenshot
//
//  Resolve what the user asked for, get the pixels, deliver them, say what
//  happened.
//
//  THE PIXELS COME FROM ONE OF TWO PLACES, and which one decides the shape of
//  this function. A Raw capture is a memcpy out of the framebuffer and needs
//  no frame at all. The other two live on the GPU in a back buffer that
//  FLIP_DISCARD throws away at Present, so they can only be read from inside a
//  paint -- which is why this arms a request, drives one synchronous paint
//  through the ordinary WM_PAINT path, and collects the result afterwards.
//
//  Driving the paint rather than waiting for the next natural one keeps the
//  whole thing synchronous from the caller's point of view: the notice appears
//  in the same turn the user pressed the button.
//
//  The overlays are hidden across that paint and restored immediately, which
//  the user sees as a shutter.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::TakeScreenshot()
{
    HRESULT                     hr          = S_OK;
    ScreenshotPlanInputs        inputs;
    ScreenshotPlan              plan;
    ScreenshotCapture::Sources  sources;
    CaptureOutcome              outcome;
    CapturedImage               image;
    vector<MetadataEntry>       textChunks;
    PWSTR                       picturesRaw = nullptr;
    HRESULT                     hrPictures  = S_OK;
    SYSTEMTIME                  now         = {};



    GetLocalTime (&now);

    hrPictures = SHGetKnownFolderPath (FOLDERID_Pictures, 0, nullptr, &picturesRaw);

    if (SUCCEEDED (hrPictures))
    {
        inputs.defaultPicturesFolder = fs::path (picturesRaw);
    }

    inputs.mode            = ScreenshotModeToken::Parse (m_shell.m_settings->GetPrefs().screenshotMode);
    inputs.saveFile        = m_shell.m_settings->GetPrefs().screenshotSaveFile;
    inputs.folder          = fs::path (m_shell.m_settings->GetPrefs().screenshotFolder);
    //  THE TWO RECTS ARE NOT THE SAME THING, and m_viewportBoundsPx is not
    //  either of them under a desk scene. That member is the DxuiViewport
    //  panel's bounds, which the scene layout puts on the GLASS -- measured,
    //  594x378 inside a 1582x1116 client. Feeding it to both inputs made Scene
    //  and Crt capture one identical crop of the monitor's face.
    //
    //  Scene   the whole area the scene is drawn into, which the composition
    //          owns; the same rect the compass is inset from.
    //  Crt     where the picture actually landed. With a desk scene that is a
    //          sub-rect of the offscreen target, recorded by the renderer as
    //          it drew; without one the chain composited straight into the
    //          back buffer at its target bounds.
    if (m_shell.DeskSceneActive())
    {
        inputs.viewportPx = m_shell.m_scene->m_deskScene.Composition().viewportPx;
        inputs.picturePx  = m_d3dRenderer.GetScenePictureRect();
    }
    else
    {
        inputs.viewportPx = m_shell.m_viewportBoundsPx;
        inputs.picturePx  = m_d3dRenderer.GetTargetBounds();

        //  AND THE DRIVES, which in a flat theme are not in the viewport at
        //  all -- they are widgets in a band docked under it, where the desk
        //  scene models them inside the picture area. Full scene left them
        //  out, which made it identical to Screen only in every flat theme.
        //  The band's surface runs from its top to the bottom of the client,
        //  so the union takes the switch bar between them as well: those
        //  switches are the machine's too.
        if (m_shell.m_chrome->m_driveBandSurface.IsVisible())
        {
            inputs.machineChromePx = m_shell.m_chrome->m_driveBandSurface.GetBounds();
        }
    }

    inputs.framebufferSize = { kFramebufferWidth, kFramebufferHeight };
    inputs.deskSceneActive = m_shell.DeskSceneActive();
    inputs.windowMinimized = (IsIconic (m_shell.m_hwnd) != FALSE);
    inputs.when            = now;

    plan = ScreenshotPlan::Resolve (inputs,
               [] (const fs::path & p) { std::error_code e; return fs::exists (p, e); });

    textChunks = ScreenshotMetadata::Compose (BuildScreenshotFacts (inputs.mode, now));


    sources.hwnd             = m_shell.m_hwnd;
    sources.renderer         = &m_d3dRenderer;
    sources.clipboard        = m_shell.m_clipboardManager.get();
    sources.framebuffer      = m_uiFramebuffer.empty() ? nullptr : m_uiFramebuffer.data();
    sources.framebufferMutex = &m_framebufferMutex;
    sources.framebufferSize  = { kFramebufferWidth, kFramebufferHeight };

    if (plan.refusal == CaptureRefusal::None)
    {
        if (plan.source == CaptureSource::Framebuffer)
        {
            hr = ScreenshotCapture::AcquirePixels (plan, sources, image);

            IGNORE_RETURN_VALUE (hr, S_OK);
        }
        else
        {
            m_pendingCapture          = PendingCapture();
            m_pendingCapture.armed    = true;
            m_pendingCapture.from     = plan.source;
            m_pendingCapture.regionPx = plan.sourceRectPx;
            m_pendingCapture.at       = (inputs.mode == ScreenshotMode::Scene)
                                        ? CapturePoint::AfterChrome
                                        : CapturePoint::AfterPicture;

            m_shell.m_chrome->SetStandInOverlaysHidden (true);

            m_d3dRenderer.MarkRedrawNeeded();
            InvalidateRect (m_shell.m_hwnd, nullptr, FALSE);
            UpdateWindow   (m_shell.m_hwnd);

            m_shell.m_chrome->SetStandInOverlaysHidden (false);

            if (m_pendingCapture.captured)
            {
                image = std::move (m_pendingCapture.image);
            }

            m_pendingCapture = PendingCapture();
        }
    }

    hr = ScreenshotCapture::Deliver (plan, sources, textChunks, image, outcome);

    IGNORE_RETURN_VALUE (hr, S_OK);

    m_shell.m_chrome->ShowNotice (CaptureOutcome::DescribeResult (outcome));

    if (picturesRaw != nullptr)
    {
        CoTaskMemFree (picturesRaw);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderFramebuffer
//
//  Rasterize one emulated video frame into the CPU-side framebuffer: pick the
//  active mode, render it, overlay mixed-mode text, then tint.
//
//  Text color is pushed in rather than baked into the renderer because the
//  same glyph raster serves every monitor type. Color monitors get white text
//  directly; the monochrome modes leave the renderer's green in place and let
//  the tint pass below recolor the entire frame to the chosen phosphor, so
//  green / amber / white monitors need no separate glyph path.
//
//  Flash state is likewise pushed in from emulated time instead of being
//  self-advanced by Render, so a blinking cursor keeps its phase across the
//  frames the render-skip gate drops.
//
//  The dirty-row text cache is force-invalidated in exactly two cases, and
//  both are correctness, not tuning:
//
//    monochrome mode  the tint below is not idempotent, so a row that was
//                     skipped keeps its previous tinted value and darkens a
//                     little more every frame
//    mode change      the buffer last held graphics or another text width, so
//                     no cached row describes what is on screen
//
//  Steady color text hits neither, which is the case that matters -- it lets
//  AppleTextMode redraw only the rows that changed.
//
//  Render is handed a null videoRam. On a machine with an MMU every renderer
//  reads main RAM directly, and 80-column text and double hi-res also read
//  aux directly, because the display scans fixed banks while the bus follows
//  the CPU's banking (RAMRD, and 80STORE with PAGE2 / HIRES). On a ][ or ][+
//  there is no banking, and the renderers read through the bus.
//
//  Mixed mode overlays rows 20-23 through the same RenderRowRange entry point
//  on both the 40- and 80-column renderers, so the split screen is one code
//  path with a width choice rather than two duplicated ones (FR-017a/FR-020).
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::RenderFramebuffer()
{
    ColorMode  color   = m_colorMode.load (memory_order_acquire);
    bool       flashOn = ComputeFlashOn();



    // Nothing to render before a machine is built, or after one is torn
    // down. The modes are created and cleared together, so text40 answers
    // for all of them and every use below can go straight to the refs.
    if (m_shell.m_machine.GetRefs().text40 == nullptr)
    {
        return;
    }

    // A color monitor renders text white; the monochrome monitors keep the
    // text renderer's green here and the post-render tint below recolors the
    // whole frame to the selected phosphor. Flash state is pushed in from
    // emulated time (Render no longer self-advances it) so the blink
    // survives the render-skip gate.
    {
        uint32_t textOnColor = (color == ColorMode::Color)
                                   ? m_colorMonitorTextArgb.load (memory_order_acquire)
                                   : s_kMonoSourceTextBgra;

        m_shell.m_machine.GetRefs().text40->SetOnColor    (textOnColor);
        m_shell.m_machine.GetRefs().text40->SetFlashState (flashOn);

        m_shell.m_machine.GetRefs().text80->SetOnColor    (textOnColor);
        m_shell.m_machine.GetRefs().text80->SetFlashState (flashOn);

        // Both graphics modes decode from the dots differently per monitor,
        // so they need the monitor type rather than a tint of one decode.
        // In both cases the color decode has already discarded what a
        // monochrome monitor would show -- DHR collapses each 4-dot cell to
        // one palette entry, and hi-res folds the half-dot shift into a
        // color pair -- so no amount of post-tinting brings it back.
        bool monoMonitor = (color != ColorMode::Color);

        m_shell.m_machine.GetRefs().hiRes->SetMonochrome       (monoMonitor);
        m_shell.m_machine.GetRefs().doubleHiRes->SetMonochrome (monoMonitor);
    }

    m_shell.m_machineBuilder->SelectVideoMode();

    // Dirty-row text cache: force a full re-raster when reusing last frame's
    // rows would be unsafe. (1) A monochrome color mode applies a
    // non-idempotent tint over the whole framebuffer below, so a row we skipped
    // would darken every frame. (2) A change of active mode means the buffer
    // last held graphics / another mode, so no text row can be trusted. Steady
    // color text hits neither and lets AppleTextMode redraw only changed rows.
    {
        bool forceFullText = (color != ColorMode::Color)
                          || (m_shell.m_machine.GetRefs().activeVideoMode != m_prevActiveVideoMode);

        if (forceFullText)
        {
            m_shell.m_machine.GetRefs().text40->InvalidateCache();
            m_shell.m_machine.GetRefs().text80->InvalidateCache();
        }
    }

    m_prevActiveVideoMode = m_shell.m_machine.GetRefs().activeVideoMode;

    if (m_shell.m_machine.GetRefs().activeVideoMode != nullptr)
    {
        // No videoRam: the renderer reads its own RAM buffers, or the bus on
        // a machine with no MMU (see the comment above this function).
        m_shell.m_machine.GetRefs().activeVideoMode->Render (nullptr,
                                           m_cpuFramebuffer.data(),
                                           kFramebufferWidth,
                                           kFramebufferHeight);
    }

    // Mixed mode: overlay text on the bottom 4 rows (rows 20-23) via the
    // composed renderer (FR-017a / FR-020). When 80COL is active on the //e
    // we route through Apple80ColTextMode::RenderRowRange; otherwise through
    // AppleTextMode::RenderRowRange. Both share a single composed code path
    // (no branched duplicated render logic).
    if (m_shell.m_machine.GetSoftSwitchMirror().mixedMode && m_shell.m_machine.GetSoftSwitchMirror().graphicsMode)
    {
        static constexpr int kMixedFirstRow = 20;
        static constexpr int kMixedLastRow  = 24;

        bool  use80Col = m_shell.m_machine.GetRefs().iieSoftSwitches != nullptr
                      && m_shell.m_machine.GetRefs().iieSoftSwitches->Is80ColMode();

        if (use80Col)
        {
            m_shell.m_machine.GetRefs().text80->SetPage2 (false);
            m_shell.m_machine.GetRefs().text80->RenderRowRange (kMixedFirstRow, kMixedLastRow,
                                                   nullptr,
                                                   m_cpuFramebuffer.data(),
                                                   kFramebufferWidth,
                                                   kFramebufferHeight);
        }
        else
        {
            m_shell.m_machine.GetRefs().text40->SetPage2 (m_shell.m_machine.GetSoftSwitchMirror().page2);
            m_shell.m_machine.GetRefs().text40->RenderRowRange (kMixedFirstRow, kMixedLastRow,
                                                   nullptr,
                                                   m_cpuFramebuffer.data(),
                                                   kFramebufferWidth,
                                                   kFramebufferHeight);
        }
    }

    // Apply monochrome tint via Video/MonochromeTint.h helpers (kept
    // out-of-line in CassoEmuCore so the BGRA arithmetic is unit-
    // testable independent of the Win32 shell).
    if (color != ColorMode::Color)
    {
        uint32_t  greenMonitor = m_greenMonitor.load (memory_order_acquire);

        for (auto & pixel : m_cpuFramebuffer)
        {
            switch (color)
            {
                case ColorMode::GreenMono:
                    pixel = (greenMonitor != 0) ? Casso::Video::TintMonoToColor (pixel, greenMonitor) : Casso::Video::TintGreenMono (pixel);
                    break;

                case ColorMode::AmberMono:
                    pixel = Casso::Video::TintAmberMono (pixel);
                    break;

                case ColorMode::WhiteMono:
                    pixel = Casso::Video::TintWhiteMono (pixel);
                    break;

                default:
                    break;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AllocateFramebuffers
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::AllocateFramebuffers()
{
    size_t  framebufferSize = static_cast<size_t> (kFramebufferWidth) * kFramebufferHeight;



    // Create framebuffers (CPU renders to one, UI reads the other)
    m_cpuFramebuffer.resize (framebufferSize, 0);
    m_textOverlay.resize (framebufferSize, 0);
    m_uiFramebuffer.resize (framebufferSize, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::PlaceFullscreenStatusBar
//
//  In fullscreen the status bar rides the drive strip's slide, on top of the
//  strip. With no strip, it is up while the pointer is at the bottom edge or
//  on the bar, and while one of its menus is open.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::PlaceFullscreenStatusBar (bool isStripRunning)
{
    ShellStatusBar  & status   = m_shell.m_chrome->m_status;
    RECT              client   = {};
    POINT             cursor   = {};
    RECT              strip    = m_shell.m_scene->m_stripRectPx;
    float             progress = 0.0f;
    int               stripTop = 0;
    int               edgePx   = m_shell.m_scaler.ToPx (status.GetBar().GetBandDp());
    int64_t           nowMs    = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                     std::chrono::steady_clock::now().time_since_epoch()).count();



    if (!m_d3dRenderer.IsFullscreen() || m_shell.m_hwnd == nullptr || !GetClientRect (m_shell.m_hwnd, &client))
    {
        return;
    }

    stripTop = (strip.bottom > strip.top) ? (int) strip.top : (int) client.bottom;

    if (isStripRunning)
    {
        progress = m_shell.m_scene->m_stripState.SlideProgress (nowMs);
    }
    else if (GetCursorPos (&cursor) && ScreenToClient (m_shell.m_hwnd, &cursor))
    {
        progress = (cursor.y >= client.bottom - edgePx || status.IsHolding (cursor)) ? 1.0f : 0.0f;
    }

    status.PlaceFullscreen (client, progress, stripTop);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellRenderer::PlaceStripSlide
//
//  Places the auto-hide strip where its slide is at nowMs: its band, and the
//  drives on it. Called each UI frame, and by a resize, so the strip follows
//  the window's new size in the frame the resize draws.
//
////////////////////////////////////////////////////////////////////////////////

void ShellRenderer::PlaceStripSlide (int64_t nowMs)
{
    RECT   area       = m_shell.m_chrome->m_driveStripAreaPx;
    float  progress   = m_shell.m_scene->m_stripState.SlideProgress (nowMs);
    float  stripZoom  = m_shell.m_chrome->GetStripZoom();
    int    bandH      = m_shell.DeskSceneActive() ? m_shell.m_scaler.ToPx (s_kStripBandDp)
                                                  : m_shell.m_scaler.Zoomed (stripZoom).ToPx (m_shell.m_chrome->m_driveBarThicknessDp);
    bool   wasShowing = m_shell.m_scene->m_stripRectPx.bottom > m_shell.m_scene->m_stripRectPx.top;



    // The widgets' text is cropped to the area this layout has, which a
    // resize moves.
    SetFlatStripTextClip (&area);

    // The drive bar rides the strip's slide too.
    if ((m_shell.DeskSceneActive() || m_shell.m_scene->AreDrivesOnBar()) && progress != m_shell.m_chrome->m_driveBarSlideProgress)
    {
        m_shell.m_chrome->SlideDriveBar (progress);
        m_d3dRenderer.MarkRedrawNeeded();
    }

    // On the frame where the strip finishes hiding, the mode is
    // already Hidden, so nothing else requests a present. Without
    // this, the last partly-slid frame stays on screen.
    if (progress <= 0.0f && wasShowing)
    {
        m_d3dRenderer.MarkRedrawNeeded();
    }

    if (progress > 0.0f)
    {
        m_shell.m_scene->m_stripRectPx = { area.left, area.bottom - (int) (progress * (float) bandH),
                                           area.right, area.bottom - (int) (progress * (float) bandH) + bandH };

        if (m_shell.DeskSceneActive())
        {
            HRESULT  hrStrip  = S_OK;
            RECT     driveRow = {};

            // The drives get the band LESS the name strip, the way the
            // windowed drive band reserves it: the disk's name and its
            // padlock belong under the drive here too, and a row composed
            // into the whole band would put them off the screen's edge.
            // The recorder has a second row, its counter, under its
            // tape name, so it needs one more strip.
            driveRow         = m_shell.m_scene->m_stripRectPx;
            driveRow.bottom -= m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp + s_kSceneDriveLabelGapDp);

            if (m_shell.m_scene->m_deskScene.HasRecorder() && m_shell.m_tapeDeck->IsRecorderOnDesk())
            {
                driveRow.bottom -= m_shell.m_scaler.ToPx (s_kSceneDriveLabelStripDp);
            }

            // The drive band's calibrated look-down, not the desk's
            // near-level default: the band angle is what shows the
            // drives' tops, and the fullscreen strip is the same
            // drives-only row the windowed band composes.
            hrStrip = DeskSceneLayout::ComputeStrip (driveRow, m_shell.m_scaler.GetDpi(),
                                                     m_shell.m_scene->DeskSceneDriveCount(),
                                                     m_shell.m_scene->m_deskScene.Metrics(), m_shell.m_scene->m_stripComp,
                                                     DeskSceneLayout::kDriveBandGazeDownRad);
            IGNORE_RETURN_VALUE (hrStrip, S_OK);
        }
        else if (!m_shell.m_scene->AreDrivesOnBar())
        {
            // The flat widgets sit in the band wherever the slide has
            // put it this frame, bottom-anchored the way the windowed
            // bar anchors them, over the band's own surface. They paint
            // after the picture, so they ride over it.
            m_shell.m_chrome->m_driveBandSurface.SetBounds (m_shell.m_scene->m_stripRectPx);
            m_shell.m_chrome->m_driveBandSurface.SetVisible (true);
            m_shell.m_chrome->LayoutDriveWidgetsInCommandBar (m_shell.m_disks->GetDriveChrome(), bandH, area.right,
                                                              m_shell.m_scene->m_stripRectPx.bottom, stripZoom,
                                                              m_shell.m_disks->ShouldShowExternalDrive() ? 2 : 1);
        }
    }
    else
    {
        m_shell.m_scene->m_stripRectPx = {};
        m_shell.m_scene->m_stripComp   = {};

        if (!m_shell.DeskSceneActive() && !m_shell.m_scene->AreDrivesOnBar())
        {
            m_shell.m_chrome->m_driveBandSurface.SetVisible (false);
            m_shell.m_disks->GetDriveChrome()[0].SetVisible (false);
            m_shell.m_disks->GetDriveChrome()[1].SetVisible (false);
            m_shell.m_disks->GetDriveChrome()[0].Hide();
            m_shell.m_disks->GetDriveChrome()[1].Hide();
        }
    }
}
