#include "Pch.h"
#include "Core/TextEncoding.h"
#include "Shell/DiskDriveCommands.h"
#include "Shell/Components/ShellStateSave.h"
#include "Shell/SavedImageLoader.h"
#include "Shell/Components/ShellInput.h"

#include "Core/ThreadName.h"

#include "Shell/EmulatorShell.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Devices/Disk/DriveStatus.h"
#include "Shell/ShellDebugger.h"
#include "Shell/WindowCommandManager.h"
#include "Shell/Components/ShellWindow.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/WindowManager.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellDrivePickers.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Shell/DiskPortChainRule.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/DiskManager.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellPrinter.h"
#include "Shell/Components/ShellUpdater.h"
#include "Update/UpdateResult.h"
#include "Shell/EmulatorShellInternal.h"
#include "AssetBootstrap.h"
#include "Config/MonitorCatalog.h"
#include "Config/MachineInputPrefs.h"
#include "Config/CrtPresets.h"
#include "Config/UserConfigStore.h"
#include "Config/CrtResolver.h"
#include "Print/PrintJobStore.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Ui/DiskInspector/DiskInspectorWindow.h"
#include "Ui/PrinterPanel.h"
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
#include "Config/FileAssociations.h"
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
#include "Devices/Disk/WriteProtectChange.h"
#include "Core/AppTimerIds.h"
#include "Shell/DiskManager.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CreateEmulatorWindow
//
//  Creates the main window: work out where and how big BEFORE creating it,
//  then stand up the host, the panel tree, and the adopted chrome.
//
//  DPI is resolved for the DESTINATION monitor up front and the size is
//  pre-scaled. Under per-monitor DPI v2, CreateWindowEx treats the requested
//  size as PHYSICAL pixels on the target display -- there is no logical-to-
//  physical mapping -- so asking for 560 on a 150%-scaled monitor produces a
//  560-physical-pixel window that opens looking half-size next to everything
//  else on that display. The scaler is seeded with that DPI too, so the
//  chrome-band dock returns coherent thicknesses during the pre-Create math;
//  WM_NCCREATE overwrites it with GetDpiForWindow once the HWND exists, and
//  that value wins if the two disagree.
//
//  The window style is the custom-chrome recipe modeled on microsoft/terminal's
//  NonClientIslandWindow: keep the full WS_OVERLAPPEDWINDOW so DefWindowProc
//  retains the caption infrastructure -- drag-to-move, edge resize, snap
//  layouts, single-click min/max/close -- and hide the VISUAL caption by
//  collapsing the NC area in WM_NCCALCSIZE. WM_NCHITTEST then reports the
//  button and drag regions so the OS still dispatches real system actions.
//
//  WS_CAPTION is stripped for the rect-adjust math only, and that subtraction
//  is load-bearing. The WM_NCCALCSIZE handler PRESERVES the top edge rather
//  than carving a caption out of the client area, so adjusting with the full
//  style would add the caption height to the window height and then have
//  NCCALCSIZE hand that same height back as client space. The client ends up
//  taller than requested by exactly the caption height, and the aspect-fit
//  content area pillarboxes.
//
//  Placement is computed, then clamped, in that order. A restored placement is
//  clamped to the work area as well, because prefs written by older builds can
//  hold a full-monitor rect (a fullscreen transition once saved its rect as
//  the windowed placement) that would restore a taskbar-covering "windowed"
//  window.
//
//  Icons are preloaded and handed to Create so they can be attached by
//  WM_SETICON before the window is shown: the taskbar and Win32 MessageBox
//  read the icon from WM_GETICON, not from WNDCLASS::hIcon.
//
//  The client is installed BEFORE Create, so the WM_NCCREATE / WM_CREATE /
//  WM_SIZE / WM_MOVE burst that fires synchronously inside CreateWindowExW
//  dispatches through the OnXxx handlers instead of being lost.
//
//  createSwapChain is true: the HOST owns the D3D11 device, the flip-discard
//  swap chain, and the panel-tree paint pump. The framebuffer renderer
//  composites into that same back buffer through the before-present hook
//  (wired in InitializeRenderer) and the chrome paints on top. There is no
//  child render-surface HWND any more -- a single window proc owns all mouse,
//  NC, and cursor handling.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT EmulatorShell::CreateEmulatorWindow (HINSTANCE hInstance)
{
    HRESULT                       hr                = S_OK;
    UINT                          dpi               = 0;
    int                           clientW           = 0;
    int                           clientH           = 0;
    RECT                          rc                = {};
    DWORD                         style             = 0;
    DWORD                         adjustStyle       = 0;
    BOOL                          fSuccess          = FALSE;
    RECT                          work              = {};
    HMONITOR                      activeMon         = nullptr;
    LONG                          windowX           = CW_USEDEFAULT;
    LONG                          windowY           = CW_USEDEFAULT;
    int                           windowW           = 0;
    int                           windowH           = 0;
    bool                          hadSavedPlacement = false;
    bool                          haveWork          = false;
    int                           iconBigSize       = 0;
    int                           iconSmallSize     = 0;
    HICON                         hIconBig          = nullptr;
    HICON                         hIconSm           = nullptr;
    DxuiHwndSource::CreateParams  params;
    ShortcutSet                   shortcuts;



    m_hInstance = hInstance;

    // Calculate window size for desired client area, scaled for the
    // monitor we will actually open on. With per-monitor DPI v2,
    // CreateWindowEx uses the requested size *as physical pixels* on
    // the destination monitor -- there's no automatic logical->physical
    // mapping. So if the cursor monitor is at 150% scale, requesting
    // 560-px logical means we get a 560-physical-pixel window that
    // looks half-size next to anything else on that display. Resolve
    // the destination monitor's DPI up front and pre-scale.
    if (m_window->TryGetCursorMonitorWorkArea (work, activeMon))
    {
        UINT     dpiX  = 0;
        UINT     dpiY  = 0;
        HRESULT  hrDpi = S_OK;


        hrDpi = GetDpiForMonitor (activeMon, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);

        if (SUCCEEDED (hrDpi) && dpiX > 0)
        {
            dpi = dpiX;
        }
    }

    if (dpi == 0)
    {
        dpi = DxuiDisplay::Get().GetDpiForSystem();
    }

    // Seed our authoritative DPI so the chrome-band dock (which scales
    // band thicknesses through it) returns coherent sizes during the
    // pre-Create math.
    // WM_NCCREATE will overwrite this with GetDpiForWindow once the
    // HWND exists; that value wins if it disagrees.
    m_scaler.SetDpi (dpi);

    {
        SIZE  client = m_window->GetClientSizeForFramebufferPx (kFramebufferWidth, kFramebufferHeight);

        clientW = (int) client.cx;
        clientH = (int) client.cy;
    }

    rc    = { 0, 0, clientW, clientH };
    // Custom-chrome recipe modeled on microsoft/terminal's
    // NonClientIslandWindow: keep WS_OVERLAPPEDWINDOW (which includes
    // WS_CAPTION + WS_SYSMENU + WS_THICKFRAME + WS_MINIMIZEBOX +
    // WS_MAXIMIZEBOX) so DefWindowProc has the full caption
    // infrastructure for drag-to-move, edge resize, snap layouts, and
    // single-click min/max/close semantics. The visual caption is
    // hidden by collapsing the NC area in WM_NCCALCSIZE; our
    // WM_NCHITTEST returns HTMINBUTTON/HTMAXBUTTON/HTCLOSE for the
    // button rects and HTCAPTION for the drag region, so the OS
    // dispatches the right system action and our OnNcLButtonUp
    // dispatches the action for the captioned buttons. The style
    // mirrors what DxuiHwndSource::Create uses internally for
    // borderless + resizable windows so the AdjustWindowRectExForDpi
    // math below produces the right window-pixel rect for the same
    // NC layout the host will create.
    style    = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    // Strip WS_CAPTION for the rect-adjust math because the
    // WM_NCCALCSIZE handler restores the original top edge -- it does
    // *not* carve a caption out of the client area. If we passed the
    // full WS_OVERLAPPEDWINDOW style here, AdjustWindowRectExForDpi
    // would add the caption height to windowH but NCCALCSIZE would
    // hand that height back as client space, leaving the actual
    // client taller than requested by the caption height. That extra
    // vertical slack makes the aspect-fit content area shorter-than-
    // framebuffer ratio, producing the pillarbox the user reported.
    // Sizing math has to mirror what NCCALCSIZE actually carves out:
    // left + right borders, bottom border. Top edge is preserved.
    // No menu bar -> bMenu = FALSE in window-rect math.
    adjustStyle = style & ~WS_CAPTION;
    fSuccess = AdjustWindowRectExForDpi (&rc, adjustStyle, FALSE, 0, dpi);
    CWRA (fSuccess);

    windowW = rc.right - rc.left;
    windowH = rc.bottom - rc.top;

    haveWork = m_window->TryGetCursorMonitorWorkArea (work, activeMon);

    if (haveWork)
    {
        // The 100%-emulator + full monitor framing can want a window taller
        // than the display; never open larger than the work area. The monitor
        // frame then lays out its housing into whatever center it gets, so the
        // emulator lands at 100% when it fits and the largest size that fits
        // otherwise.
        windowW = std::min (windowW, (int) (work.right  - work.left));
        windowH = std::min (windowH, (int) (work.bottom - work.top));
        m_window->CenterInWorkArea (work, windowW, windowH, windowX, windowY);
    }

    hadSavedPlacement = m_window->TryLoadSavedPlacement (windowX, windowY, windowW, windowH);

    // Clamp a restored placement to the work area as well: prefs written by
    // older builds could hold a full-monitor rect (a fullscreen transition
    // once saved its rect as the windowed placement), which would restore a
    // taskbar-covering "windowed" window. Pull it back onto the desktop.
    //
    // THE CLAMP USES THE SAVED RECT'S OWN MONITOR, not the cursor's. Clamping
    // a placement on one screen against the work area of another drags the
    // window onto the cursor's monitor: a window left on a second screen
    // reopened in the primary's top-left corner, every launch.
    if (hadSavedPlacement)
    {
        RECT         saved     = { windowX, windowY, windowX + windowW, windowY + windowH };
        HMONITOR     savedMon  = DxuiDisplay::Get().MonitorFromRect (&saved, MONITOR_DEFAULTTONEAREST);
        MONITORINFO  savedInfo = { sizeof (savedInfo) };



        if (savedMon != nullptr && DxuiDisplay::Get().GetMonitorInfoW (savedMon, &savedInfo))
        {
            work     = savedInfo.rcWork;
            haveWork = true;
        }
    }

    //  The saved rect is the VISIBLE one, so the work area is the right
    //  yardstick for it with no allowance either way: a rect that covers the
    //  taskbar is still caught, and a snapped one is left alone. The window
    //  rect that puts this visible rect on screen is worked out after the
    //  window exists and its border can be measured.
    if (hadSavedPlacement && haveWork)
    {
        windowW = std::min (windowW, (int) (work.right  - work.left));
        windowH = std::min (windowH, (int) (work.bottom - work.top));
        windowX = std::clamp (windowX, work.left, std::max (work.left, work.right  - windowW));
        windowY = std::clamp (windowY, work.top,  std::max (work.top,  work.bottom - windowH));
    }

    WindowTrace::LogRect ("create.request", "main", windowX, windowY, windowW, windowH,
                          hadSavedPlacement ? "from saved placement" : "default placement");

    // Preload the app icons so DxuiHwndSource::Create can attach them
    // via WM_SETICON before the window is shown. The taskbar and
    // Win32 MessageBox dialogs pick the icon up from WM_GETICON, not
    // WNDCLASS::hIcon, so the explicit handoff is required.
    iconBigSize   = GetSystemMetrics (SM_CXICON);
    iconSmallSize = GetSystemMetrics (SM_CXSMICON);
    hIconBig      = (HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO),
                                        IMAGE_ICON, iconBigSize, iconBigSize,
                                        LR_DEFAULTCOLOR | LR_SHARED);
    hIconSm       = (HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO),
                                        IMAGE_ICON, iconSmallSize, iconSmallSize,
                                        LR_DEFAULTCOLOR | LR_SHARED);

    // Hand the pre-computed window-pixel placement and chrome flags
    // to DxuiHwndSource. createSwapChain = true so the host owns the
    // D3D11 device + DXGI flip-discard swap chain and runs the panel-
    // tree paint pump; the Apple ][ framebuffer renderer composites
    // into that same back buffer via the before-present hook (wired in
    // Initialize), and chrome paints on top via the adopted controls.
    // The legacy CassoRenderSurface child HWND is gone -- a single
    // window proc now owns all mouse / NC / cursor handling.
    params.title                  = L"Casso";
    params.hInstance              = hInstance;
    params.ownerHwnd              = nullptr;
    params.borderless             = true;
    params.resizable              = true;
    params.roundedCorners         = true;
    params.darkMode               = true;
    params.backdrop               = DxuiHwndSourceBackdrop::None;
    params.resizeBorderDip        = 6.0f;
    params.classNameOverride      = kWindowClass;
    params.useInitialWindowRectPx = true;
    params.initialWindowRectPx    = { windowX, windowY, windowX + windowW, windowY + windowH };
    params.appIconBig             = hIconBig;
    params.appIconSmall           = hIconSm;
    params.createSwapChain        = true;
    params.captionStyle           = DxuiCaptionStyle::Standard;

    m_host = std::make_unique<DxuiHwndSource>();

    // Install ourselves as the IDxuiHostClient BEFORE Create so the
    // WM_NCCREATE / WM_CREATE / WM_SIZE / WM_MOVE sequence that fires
    // synchronously inside CreateWindowExW dispatches through our
    // OnXxx handlers (matches the legacy Window::Create behavior).
    m_host->SetClient (this);

    hr = m_host->Create (params);

    //  Create the window at the saved visible rect, which Create fits to the
    //  work area, then add the invisible border around it. The window is
    //  hidden here, so the border comes from its DPI. Fitting it again now
    //  would count that border as visible and shrink a snapped window.
    if (hadSavedPlacement)
    {
        RECT  visible = m_host->GetWindowRectPx();
        RECT  placed  = DxuiWindowFrame::AddBorder (visible, DxuiWindowFrame::GetRestoredBorder (m_host->GetHwnd()));



        SetWindowPos (m_host->GetHwnd(), nullptr, placed.left, placed.top,
                      placed.right - placed.left, placed.bottom - placed.top,
                      SWP_NOZORDER | SWP_NOACTIVATE);
    }

    WindowTrace::LogWindow ("create.actual", "main", m_host->GetHwnd(), "after Create");
    CHR (hr);

    m_hwnd = m_host->GetHwnd();
    m_scaler.SetDpi (DxuiDisplay::Get().GetDpiForWindow (m_hwnd));

    // There is a window to parent a dialog to now, so anything reported
    // during startup can finally be shown.
    FlushPendingNotifications();

    // The caption (title + icon + min/max/close) is owned and rendered
    // by the host (CreateParams::captionStyle == Standard), which also
    // classifies the caption / system-button / resize-edge NC hits --
    // so no SetHitTestDelegate is installed. The host's DxuiSystemButton
    // children dispatch min/max/close themselves.

    // Stand up the host root panel as a DxuiAbsoluteLayout container
    // and add a single DxuiViewport child representing the Apple ][
    // framebuffer region. EmulatorShell hand-computes the viewport
    // rectangle (client minus chrome bands) every time chrome layout
    // changes; the viewport's OnBoundsChanged callback forwards the
    // new rect to D3DRenderer::SetTargetBounds. Full DxuiDockLayout
    // wiring lands in Phase 12.
    m_host->GetRoot().SetLayout (std::make_unique<DxuiAbsoluteLayout>());
    m_viewport = &m_host->GetRoot().Add<DxuiViewport>();
    m_viewport->SetOnBoundsChanged ([this] (const RECT & boundsPx)
    {
        this->OnViewportBoundsChanged (boundsPx);
    });

    // Route the guest's raw keyboard through the viewport's input sink
    // (FR-034). SetWantsAllKeys makes it a greedy surface so even the
    // Dxui-reserved navigation keystrokes (Esc / Tab / arrows) reach the
    // //e -- the chrome's own keyboard escape routes are enforced by the
    // pre-checks in OnKeyDown / OnChar, upstream of this forward.
    m_viewport->SetInputSink (this);
    m_viewport->SetConsumesInput (true);
    m_viewport->SetWantsAllKeys (true);

    // Adopt the chrome controls (menu bar / drive widgets / joystick
    // toggle) into the host's root panel so they participate in the
    // host-owned paint, input, focus, theme, tick, and DPI walks.
    // Lifetime stays with EmulatorShell (chrome controls are members);
    // the panel just registers raw pointers. The host's WM_PAINT pump
    // (createSwapChain = true) now paints these adopted controls on top
    // of the Apple ][ framebuffer each frame. The title bar is NOT here:
    // the host owns the caption strip itself.
    m_chrome->AdoptMenuBar (m_host->GetRoot());

    m_chrome->GetFrameRateReadout().AdoptFrameRateReadout (m_host->GetRoot());
    m_scene->AdoptOverlays (m_host->GetRoot());
    m_chrome->AdoptToolbar (m_host->GetRoot());

    // The drive bar is behind the Disk II widgets, which are placed on its
    // fan's panel. Both go after the //c's switch strip, so an open stack
    // of drives is drawn over the strip. The bar's zoom readout is drawn
    // over the bar.
    m_chrome->AdoptDriveBar (m_chrome->GetDriveWidgetPanel());
    m_chrome->GetDriveWidgetPanel().Adopt (m_tapeDeck->GetWidget());   // after the bar, so it is drawn inside its box
    m_chrome->HideDriveBar();

    // Hidden until the first frame's SyncTapeChrome places it. The window is
    // painted under a startup error box before that frame, and the recorder
    // appeared in the title bar at the position of its measuring layout.
    m_tapeDeck->GetWidget().SetVisible (false);

    for (DriveWidget & drive : m_disks->GetDriveChrome())
    {
        m_chrome->GetDriveWidgetPanel().Adopt (drive);
    }

    m_host->GetRoot().Adopt (m_chrome->GetDriveWidgetPanel());
    m_chrome->AdoptDriveBarZoomReadout (m_host->GetRoot());
    m_host->GetRoot().Adopt (m_disks->GetChangeBanner());
    m_host->GetRoot().Adopt (m_serialCard->GetBanner());
    m_host->GetRoot().Adopt (m_networkCard->GetBanner());
    m_chrome->AdoptBanners (m_host->GetRoot());

    // Last, so the volume flyout, which opens above the status bar, is drawn
    // over the drive bar and anything else docked above it.
    m_host->GetRoot().Adopt (m_chrome->GetStatus().GetBar());

    // Give the host the chrome theme so its paint pump renders the
    // adopted chrome -- PaintPump no-ops when no theme is set.
    // m_chromeTheme is reassigned in place on theme switches, so this
    // pointer stays valid and the host reads the updated palette on the
    // next paint.
    m_host->SetTheme (&m_chrome->GetTheme());

    m_chrome->AttachPopupHost (*m_host);

    // Defer the size reconcile until after ShowWindow. The NC frame
    // (border carve-out from DefWindowProc + DWM rounded corners +
    // thick frame) doesn't materialize until the window is shown,
    // so measuring NC overhead now returns 0 and the reconcile would
    // shrink the window to match the (wrong) measurement. The flag
    // tells ReconcileInitialClientSize whether to run; saved
    // placement deliberately bypasses the reset-to-default sizing.
    m_window->SetInitialSizeReconciled (hadSavedPlacement);

    // Legacy Win32 menu bar is retired (FR-026). All menu
    // commands now route through `MainMenu` + the native nav strip;
    // keyboard accelerators (loaded below) keep working independently
    // of the menu bar. `m_menuSystem` is intentionally left in place
    // to cache `SpeedMode` / `ColorMode` for any downstream reader,
    // but no `HMENU` is ever created or attached to the window.

    // Prime the title-bar layout cache so the WM_NCHITTEST helper has
    // valid button rects even before the first WM_SIZE arrives. Read
    // the actual client size from the HWND rather than the requested
    // clientW, since TryLoadSavedWindowPlacement above may have
    // restored a different size for this monitor topology -- using
    // the stale request would leave the chrome painted only to the
    // default width until the user resized the window.
    {
        RECT  rcActual  = {};
        UINT  windowDpi = 0;


        if (GetClientRect (m_hwnd, &rcActual))
        {
            clientW = rcActual.right  - rcActual.left;
            clientH = rcActual.bottom - rcActual.top;
        }

        // Re-resolve DPI against the live HWND. The 'dpi' we used to
        // size the window was the *cursor* monitor's at request time;
        // Windows may have placed the window on a different monitor
        // (per-monitor v2) or honored saved placement that lives on
        // another monitor. The actual chrome metrics need to match
        // the monitor the window is actually on so the framebuffer
        // aspect-fit produces no pillarbox at default size.
        windowDpi = DxuiDisplay::Get().GetDpiForWindow (m_hwnd);
        if (windowDpi != 0)
        {
            dpi = windowDpi;
            m_scaler.SetDpi (dpi);
        }
    }

    {
        RECT  menuBarBounds = { 0, m_host->GetCaptionHeightPx(), clientW, m_host->GetCaptionHeightPx() };

        m_chrome->GetMainMenu().Layout (menuBarBounds, m_scaler);
    }

    m_chrome->GetMainMenu().SetDispatch ([this] (WORD commandId) { HandleCommand (commandId); });

    // The Storage menu has a submenu for each drive, so its rows are built
    // when it opens.
    m_chrome->GetMainMenu().SetRowBuilder ((int) MainMenuId::Disk, [this] () { return BuildStorageMenuRows(); });

    // Command toolbar: its entries are the same command table the menu
    // reads, so a click dispatches through HandleCommand like a menu row;
    // the volume group drives the master output gain and persists in
    // GlobalUserPrefs through the coalescing save below.
    m_chrome->GetToolbarEntries().BuildToolbar (m_printer->GetLed());

    // Casso Explorer's button sparkles until Casso Explorer is first opened.
    m_chrome->GetToolbar().SetSparkles (IDM_DISK_OPEN_CASSO_EXPLORER, !m_settings->GetPrefs().explorerButtonTried);
    m_chrome->GetStatus().Initialize (m_chrome->GetMainMenu().GetCommands(), m_chrome->GetToolbarEntries().GetVolumeFlyout());

    // Mouse mode routes through the same toggle the band selector used, so
    // the leave-time release of a held guest button runs identically. It is
    // offered only where there is a mouse to drive: the //c.
    m_chrome->GetMainMenu().GetCommands().SetMouseModeFns (
        [this] () { return m_input->GetPointerMode() == InputMappingMode::Mouse; },
        [this] () { return m_machine.GetMouse() != nullptr && m_input->IsMouseConnected(); },
        [this] () { m_input->ToggleInputMappingMode (InputMappingMode::Mouse); });

    // The theme + monitor-color pickers, and the catalog behind the first of
    // them. Both option lists render through the host popup pool for the same
    // reason the menu bar's does: they hang off the strip over the viewport.
    m_chrome->GetToolbarEntries().WireToolbarPickers();
    m_chrome->GetToolbarEntries().RefreshToolbarThemeList();
    m_chrome->GetToolbarEntries().SyncToolbarState();
    m_chrome->GetMainMenu().SetCheckQuery ([this] (WORD commandId) -> bool
    {
        switch (commandId)
        {
            case IDM_MACHINE_ARROWS_JOYSTICK: return m_input->IsArrowsJoystick();
            case IDM_MACHINE_ARROWS_PADDLE:   return m_input->GetPointerMode() == InputMappingMode::Paddle;
            case IDM_VIEW_FRAME_RATE:         return m_settings->GetPrefs().showFrameRate;
            case IDM_VIEW_SCENE_VIEW:         return m_settings->GetPrefs().showSceneView;
            case IDM_VIEW_AUTOHIDE_DRIVES:    return m_settings->GetPrefs().autoHideDrives;
            case IDM_VIEW_STATUS_BAR:         return m_settings->GetPrefs().showStatusBar;
            case IDM_MACHINE_SPEED_1X:        return m_cpuManager.GetSpeedMode() == SpeedMode::Authentic;
            case IDM_MACHINE_SPEED_2X:        return m_cpuManager.GetSpeedMode() == SpeedMode::Double;
            case IDM_MACHINE_SPEED_MAX:       return m_cpuManager.GetSpeedMode() == SpeedMode::Maximum;

            default:                          return false;
        }
    });

    m_chrome->GetMainMenu().GetCommands().SetPlayerPickedFn (
        [this] (size_t player, const PlayerEntry & entry)
        {
            m_input->GetControllers().PickPlayer (player, entry);
        });

    m_chrome->GetMainMenu().GetCommands().SetPlayerModeFn (
        [this] (size_t player, PlayerMode mode)
        {
            m_input->GetControllers().SetPlayerMode (player, mode);
        });

    m_chrome->GetMainMenu().GetCommands().SetProfilePickedFn (
        [this] (const ControllerUnitKey & unit, const std::string & profileName)
        {
            m_input->GetControllers().PickControllerProfile (unit, profileName);
        });

    m_chrome->GetMainMenu().GetCommands().SetNewProfileFn ([this] (const ControllerUnitKey & unit)
    {
        m_input->GetControllers().StartNewControllerProfile (unit);
    });

    // A drive command is offered for the Disk II drive it acts on, and the
    // //c Plus's built-in drive has only insert and eject.
    m_chrome->GetMainMenu().SetEnableQuery ([this] (WORD commandId) -> bool
    {
        int   drive1  = m_disks->GetMenuDrive (0).diskIiDrive;
        int   drive2  = m_disks->GetMenuDrive (1).diskIiDrive;
        int   drive3  = m_disks->GetMenuDrive (2).diskIiDrive;
        int   drive4  = m_disks->GetMenuDrive (3).diskIiDrive;
        auto  isShown = [this] (int drive) { return drive == 0 || (drive == 1 && m_disks->ShouldShowExternalDrive()) || drive >= 2; };

        switch (commandId)
        {
            case IDM_DISK_WP1:      return drive1 >= 0 && m_disks->IsWriteProtectToggleOffered (6, drive1);
            case IDM_DISK_WP2:      return drive2 >= 0 && m_disks->IsWriteProtectToggleOffered (6, drive2);
            case IDM_DISK_WP3:      return drive3 >= 0 && m_disks->IsWriteProtectToggleOffered (6, drive3);
            case IDM_DISK_WP4:      return drive4 >= 0 && m_disks->IsWriteProtectToggleOffered (6, drive4);
            case IDM_DISK_SALVAGE1: return drive1 >= 0 && m_disks->IsSalvageOffered (6, drive1);
            case IDM_DISK_SALVAGE2: return drive2 >= 0 && m_disks->IsSalvageOffered (6, drive2);
            case IDM_DISK_SALVAGE3: return drive3 >= 0 && m_disks->IsSalvageOffered (6, drive3);
            case IDM_DISK_SALVAGE4: return drive4 >= 0 && m_disks->IsSalvageOffered (6, drive4);
            case IDM_DISK_INSPECT1: return isShown (drive1) && m_disks->GetManager()->HasSlot6Controller();
            case IDM_DISK_INSPECT2: return isShown (drive2) && m_disks->GetManager()->HasSlot6Controller();
            case IDM_DISK_INSPECT3: return isShown (drive3) && drive3 < m_inspectorHost.GetDriveCount() && m_disks->GetManager()->HasSlot6Controller();
            case IDM_DISK_INSPECT4: return isShown (drive4) && drive4 < m_inspectorHost.GetDriveCount() && m_disks->GetManager()->HasSlot6Controller();
            case IDM_DISK_THUMBNAIL1: return isShown (drive1) && !m_disks->GetMountedImagePath (drive1).empty();
            case IDM_DISK_THUMBNAIL2: return isShown (drive2) && !m_disks->GetMountedImagePath (drive2).empty();
            case IDM_DISK_THUMBNAIL3: return isShown (drive3) && !m_disks->GetMountedImagePath (drive3).empty();
            case IDM_DISK_THUMBNAIL4: return isShown (drive4) && !m_disks->GetMountedImagePath (drive4).empty();
            case IDM_STORAGE_DRIVE2:   return m_disks->IsSecondDriveOffered();
            case IDM_STORAGE_RECORDER: return m_tapeDeck->MachineHasCassettePort();
            case IDM_DISK_INSERT2:     return isShown (drive2);
            case IDM_DISK_EJECT2:      return isShown (drive2);
            case IDM_DISK_INSERT3:     return isShown (drive3);
            case IDM_DISK_EJECT3:      return isShown (drive3);
            case IDM_DISK_INSERT4:     return isShown (drive4);
            case IDM_DISK_EJECT4:      return isShown (drive4);
            case IDM_TAPE_INSERT:      return m_tapeDeck->IsTapeRecorderShown();
            case IDM_TAPE_NEW:         return m_tapeDeck->IsTapeRecorderShown();
            case IDM_TAPE_PLAY:        return m_tapeDeck->IsTapeRecorderShown() && TapeDeckWidget::IsRegionEnabled (TapeDeckRegion::Play,        m_tapeDeck->GetTapeView());
            case IDM_TAPE_STOP:        return m_tapeDeck->IsTapeRecorderShown() && TapeDeckWidget::IsRegionEnabled (TapeDeckRegion::Stop,        m_tapeDeck->GetTapeView());
            case IDM_TAPE_REWIND:      return m_tapeDeck->IsTapeRecorderShown() && TapeDeckWidget::IsRegionEnabled (TapeDeckRegion::Rewind,      m_tapeDeck->GetTapeView());
            case IDM_TAPE_FASTFORWARD: return m_tapeDeck->IsTapeRecorderShown() && TapeDeckWidget::IsRegionEnabled (TapeDeckRegion::FastForward, m_tapeDeck->GetTapeView());
            case IDM_TAPE_EJECT:       return m_tapeDeck->IsTapeRecorderShown() && TapeDeckWidget::IsRegionEnabled (TapeDeckRegion::Eject,       m_tapeDeck->GetTapeView());
            case IDM_VIEW_DRIVE_STRIP: return AreDrivesAutoHidden();
            default:           return true;
        }
    });

    m_chrome->GetMainMenu().SetVisibleQuery ([this] (WORD commandId) -> bool
    {
        const MachineConfig  & config    = m_machine.GetConfig();
        bool                   visible   = true;
        bool                   portChain = DiskPortChainRule::IsOffered (config);



        switch (commandId)
        {
            case IDM_VIEW_FLOPPY_PAIR_BESIDE: visible = DeskSceneActive() && m_scene->IsFloppyPairBesideOffered() &&
                                                        m_scene->IsClassOnDesk (DeskDriveClass::Floppy);                       break;

            // A place row is for a class the machine has drives of, and only
            // where there is a desk to place them on.
            case IDM_VIEW_FLOPPIES_ON_DESK:   visible = m_scene->HasDriveClass (DeskDriveClass::Floppy) && DeskSceneActive();       break;
            case IDM_VIEW_HARD_DISKS_ON_DESK: visible = m_scene->HasDriveClass (DeskDriveClass::HardDisk) && DeskSceneActive();     break;
            case IDM_VIEW_RECORDER_ON_DESK:   visible = m_tapeDeck->IsTapeRecorderShown() && DeskSceneActive();                     break;
            case IDM_VIEW_MONITOR_FRAME:      visible = DeskSceneActive();                                                          break;
            case IDM_VIEW_APPLE3_CASE:        visible = DeskSceneActive() && m_machine.GetApple3() != nullptr;                      break;
            case IDM_VIEW_SWITCH_BAR:         visible = MachineHasCaseSwitches();                                                   break;

            // The //c Plus's port drives are plugged in from the plug-in rows.
            // Each row is visible only while the port has room for its kind.
            // An Apple ///'s external drives are set on the Machine page.
            case IDM_STORAGE_DRIVE2:          visible = !portChain && m_machine.GetApple3() == nullptr;                             break;
            case IDM_STORAGE_ATTACH_APPLE35:  visible = portChain && DiskPortChainRule::CanPlugIn (config, kpszApple35DriveDevice); break;
            case IDM_STORAGE_ATTACH_FLOPPY:   visible = portChain && DiskPortChainRule::CanPlugIn (config, kpszDiskIicDevice);      break;

            // The drive 3 commands are for a //c Plus with two 5.25-inch
            // drives on its port, and the drive 3 and drive 4 commands for an
            // Apple /// with that many drives. The //c Plus's built-in drive 1
            // has only insert and eject.
            case IDM_DISK_INSERT3:
            case IDM_DISK_EJECT3:
            case IDM_DISK_WP3:
            case IDM_DISK_SALVAGE3:
            case IDM_DISK_INSPECT3:
            case IDM_DISK_THUMBNAIL3:         visible = m_disks->GetMenuDrive (2).IsDiskIi();                                       break;
            case IDM_DISK_INSERT4:
            case IDM_DISK_EJECT4:
            case IDM_DISK_WP4:
            case IDM_DISK_SALVAGE4:
            case IDM_DISK_INSPECT4:
            case IDM_DISK_THUMBNAIL4:         visible = m_disks->GetMenuDrive (3).IsDiskIi();                                       break;
            case IDM_DISK_WP1:
            case IDM_DISK_SALVAGE1:
            case IDM_DISK_INSPECT1:
            case IDM_DISK_THUMBNAIL1:         visible = !m_disks->GetMenuDrive (0).isBuiltIn35;                                     break;

            // A machine without a cassette port has no recorder rows.
            case IDM_STORAGE_RECORDER:
            case IDM_TAPE_INSERT:
            case IDM_TAPE_PLAY:
            case IDM_TAPE_STOP:
            case IDM_TAPE_REWIND:
            case IDM_TAPE_FASTFORWARD:
            case IDM_TAPE_EJECT:              visible = m_tapeDeck->MachineHasCassettePort();                                       break;
            default:                                                                                                                break;
        }

        return visible;
    });

    m_chrome->GetMainMenu().SetLabelQuery ([this] (WORD commandId) -> std::wstring
    {
        switch (commandId)
        {
            // The action the click takes: attach what is not there, detach
            // what is. The //c's second drive is an external unit on its
            // disk port, and its menu item shows that.
            case IDM_STORAGE_DRIVE2:
            {
                bool  isC = m_machine.GetConfig().systemRom.romBankSize != 0;

                return EmulatorCommands::GetDrive2Label (isC, m_disks->ShouldShowExternalDrive());
            }

            case IDM_STORAGE_RECORDER:
            {
                return m_tapeDeck->IsTapeRecorderShown() ? std::wstring (L"Detach ca&ssette recorder")
                                                         : std::wstring (L"Attach ca&ssette recorder");
            }

            case IDM_VIEW_FLOPPIES_ON_DESK:
            {
                return EmulatorCommands::GetDrivePlaceLabel (false, m_scene->IsClassOnDesk (DeskDriveClass::Floppy));
            }

            case IDM_VIEW_HARD_DISKS_ON_DESK:
            {
                return EmulatorCommands::GetDrivePlaceLabel (true, m_scene->IsClassOnDesk (DeskDriveClass::HardDisk));
            }

            case IDM_VIEW_FLOPPY_PAIR_BESIDE:
            {
                return EmulatorCommands::GetFloppyPairPlaceLabel (m_settings->GetPrefs().deskFloppyPairBeside);
            }

            case IDM_VIEW_RECORDER_ON_DESK:
            {
                return EmulatorCommands::GetRecorderPlaceLabel (!m_tapeDeck->IsRecorderDocked());
            }

            case IDM_VIEW_MONITOR_FRAME:
            {
                return m_settings->GetPrefs().crtMonitor ? std::wstring (L"Hide mo&nitor frame")
                                                         : std::wstring (L"Show mo&nitor frame");
            }

            case IDM_VIEW_APPLE3_CASE:
            {
                return m_settings->GetPrefs().IsApple3CaseOnDesk() ? std::wstring (L"Hide Apple /// &case")
                                                                   : std::wstring (L"Show Apple /// &case");
            }

            case IDM_VIEW_SWITCH_BAR:
            {
                return m_settings->GetPrefs().showSwitchBar ? std::wstring (L"Hide //c s&witch bar")
                                                            : std::wstring (L"Show //c s&witch bar");
            }

            case IDM_DISK_WP1:
            case IDM_DISK_WP2:
            case IDM_DISK_WP3:
            case IDM_DISK_WP4:
            {
                // Give the mounted image and the ACTION the click will take:
                // write-enable when the WOZ flag or the read-only attribute
                // protects it, write-protect otherwise. The per-drive user
                // preference is a different toggle and does not flip it. An
                // empty return keeps the static "Write-protect disk N" label
                // for an empty (disabled) drive.
                int           drive = m_disks->GetMenuDrive (DiskDriveCommands::GetMenuDrive (commandId)).diskIiDrive;
                BayStatus     bay   = (drive >= 0) ? GetShownDriveStatus().GetBay (6, drive) : BayStatus {};
                std::wstring  name;

                if (!bay.isMounted)
                {
                    return std::wstring();
                }

                name = std::filesystem::path (bay.path).filename().wstring();

                if (name.empty())
                {
                    return std::wstring();
                }

                return WriteProtectChange::GetMenuLabel (
                           WriteProtectChange::IsImageProtected (bay.writeProtect), name);
            }

            default:
                return std::wstring();
        }
    });

    // Load the app icon (IDI_CASSO) into a premultiplied BGRA8 pixel
    // buffer and hand it to the host caption (like WM_SETICON for the
    // window glyph). Loaded at 32x32 (high enough to look crisp at
    // typical caption sizes when D2D linearly downscales it); failure
    // is non-fatal -- the caption simply omits the icon if it misses.
    {
        std::vector<uint32_t>  iconPixels;
        int                    iconW      = 0;
        int                    iconH      = 0;
        HRESULT                hrIcon     = S_OK;

        hrIcon = m_window->LoadIconAsPremulBgra (hInstance, IDI_CASSO, 32, iconPixels, iconW, iconH);

        if (SUCCEEDED (hrIcon))
        {
            m_host->SetCaptionIcon (std::move (iconPixels), iconW, iconH);
        }
    }

    for (int drive = 0; drive < (int) m_disks->GetDriveChrome().size(); drive++)
    {
        m_disks->GetDriveChrome()[(size_t) drive].Initialize (6, drive, m_disks.get());
    }

    // Settle the desk-scene scale (monitor fit + band heights) BEFORE laying
    // the drive widgets, so they are born at the settled scale rather than
    // the 1.0 default.
    m_chrome->UpdateViewportLayout (clientW, clientH);

    {
        RECT  vr            = m_chrome->ComputeViewportRect (clientW, clientH);
        RECT  driveRect     = m_chrome->GetDriveBandBounds();
        int   driveBottomPx = driveRect.bottom;          // above the status bar
        int   bottomInsetPx = driveBottomPx - driveRect.top;   // drive band height only

        (void) vr;                                        // dock side-effect: bands arranged

        // The drive bar is in the desk theme's band, and in a compact theme's
        // when the machine has drives other than its Disk II drives.
        if (m_scene->AreDrivesOnBar())
        {
            m_chrome->LayoutDriveBar (bottomInsetPx, clientW, driveBottomPx, dpi);
            m_scene->SyncSceneDriveChrome();
        }
        else if (DeskSceneActive())
        {
            m_chrome->HideDriveBar();
            m_scene->SyncSceneDriveChrome();
        }
        else if (!AreDrivesOnStrip())
        {
            m_chrome->HideDriveBar();
            m_chrome->LayoutDriveWidgetsInCommandBar (m_disks->GetDriveChrome(), bottomInsetPx, clientW, driveBottomPx, m_chrome->GetSceneScale(),
                                                      m_disks->GetShownDriveCount());
        }

        if (!AreDrivesOnStrip())
        {
            m_chrome->LayoutDriveBandSurface (!DeskSceneActive() || m_scene->AreDrivesOnBar(), RECT{ 0, driveRect.top, clientW, driveBottomPx });
        }

        m_chrome->LayoutSwitchBar (dpi);
    }

    m_input->SetMachineKeys (m_settings->GetPrefs().machineKeys);
    shortcuts.ApplyOverrides (m_settings->GetPrefs().shortcuts);
    hr = m_window->SetShortcuts (shortcuts);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnViewportBoundsChanged
//
//  Bounds-changed callback for the DxuiViewport child of the host's
//  root panel. Stores the new pixel rectangle and forwards it to
//  D3DRenderer::SetTargetBounds. Today the rect is parked on the
//  renderer (no behavior change); the renderer consumes it once the
//  swap-chain restructure completes later in Phase 11d.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnViewportBoundsChanged (const RECT & boundsPx)
{
    m_viewportBoundsPx = boundsPx;
    m_renderer->GetD3D().SetTargetBounds (boundsPx);
    m_renderer->GetD3D().MarkRedrawNeeded();

}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMove
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnMove (int x, int y)
{
    UNREFERENCED_PARAMETER (x);
    UNREFERENCED_PARAMETER (y);

    m_window->OnMoved();

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnEnterSizeMove
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnEnterSizeMove()
{
    m_window->OnEnterSizeMove();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnExitSizeMove
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnExitSizeMove()
{
    m_window->OnExitSizeMove();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnUserWindowStateCommand
//
//  Notes that the maximize or restore about to happen is the USER'S. The
//  resize has not run yet, so the placement is not readable here; OnSize
//  spends the flag once the window has actually changed.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnUserWindowStateCommand()
{
    m_window->MarkUserStateChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNotify
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnNotify (WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER (wParam);
    UNREFERENCED_PARAMETER (lParam);

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunMessageLoop
//
//  The UI thread's whole life: drain messages, render one frame, park. The
//  CPU runs on its own thread, so this loop is not clocked by the emulator --
//  it is clocked by vsync and by the frame-ready event the CPU thread raises.
//
//  The event is created BEFORE the CPU thread starts, because the thread
//  begins publishing frames the instant it starts and signaling a null handle
//  would drop the very first one -- which is the one that gets the window
//  painted.
//
//  Loop ordering is deliberate. The settings sheet is destroyed at the TOP of
//  an iteration, not from its own EndDialog callback: that callback runs deep
//  inside DispatchMessage, so resetting the pointer there tears a window down
//  from inside its own message handler.
//
//  Messages are drained to empty before rendering, so a burst of input is
//  absorbed by one frame instead of one frame per message. WM_QUIT breaks out
//  carrying its exit code rather than cleaning up in place -- Stop plus
//  DestroyFrameReadyEvent is the single cleanup path, and duplicating it is
//  how one of the two gets missed.
//
//  The drain is TIME-BOUNDED. "Drain to empty" is unbounded under a sustained
//  input + repaint flood: a Display-slider drag invalidates the settings sheet
//  on every mouse move, the sheet's WM_PAINT is a generated message delivered
//  INSIDE this drain the moment the queue goes quiet, and each such paint runs
//  long enough for the next mouse move to arrive -- so the drain never exits
//  and the emulator present below never runs until the drag pauses. The
//  deadline forces a present at least every s_kMaxDrainMs; leftover messages
//  are simply picked up by the next iteration's drain.
//
//  When TryPresentUiFrame reports nothing was presented, the thread blocks in
//  WaitForFrameOrMessage instead of spinning: an idle BASIC prompt produces
//  no framebuffer changes, and polling it would burn a core for nothing.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorShell::RunMessageLoop()
{
    // Longest one drain pass may run before the loop breaks out to present.
    // See the banner: without this, an input + repaint flood starves the
    // present for as long as the input keeps arriving. 8ms leaves room for a
    // vsynced present in the same ~16ms frame; an uncontended drain still
    // exits on empty-queue long before the deadline.
    constexpr int64_t  s_kMaxDrainMs = 8;



    MSG      msg             = {};
    HRESULT  hr              = S_OK;
    int      exitCode        = 0;
    int64_t  drainDeadlineMs = 0;
    bool     quitting        = false;
    bool     isPresented     = false;

    auto  nowMs = []() -> int64_t {
        return (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
            std::chrono::steady_clock::now().time_since_epoch()).count();
    };



    ThreadName::Set (L"Casso UI");

    // Auto-reset wake signal the CPU thread raises after each published
    // frame, so the idle UI loop can block on it instead of spin-polling.
    // Must exist before the CPU thread starts publishing.
    hr = m_renderer->CreateFrameReadyEvent();
    CHR (hr);

    // The debug channel has to answer clients while the machine is paused,
    // when no frame runs, so it is pumped from the CPU manager's service tick.
    m_cpuManager.SetServiceFunction ([this] { ServiceCpuThread(); });
    m_cpuManager.SetCommandGate     ([this] (WORD id, const std::string & payload) { return m_debugger->GetDivergence().AllowCommand (id, payload); });
    m_cpuManager.SetStopFilter      (CpuCommandDispatcher::IsRunAtStop);

    // The disk store's token moves off the CPU thread while an update
    // installer's hold lasts, so the window thread can save the disks, and
    // moves back after. A write the guest is partway through ends first.
    m_cpuManager.SetDeployHoldHooks ([this] { (void) m_machine.FinishDiskWrites(); m_machine.ReleaseDiskOwnership(); },
                                     [this] { m_machine.ClaimDiskOwnership(); });

    // Cold-boot mount window is closed once the UI message loop is
    // ready to deliver user input -- any mount issued from here on
    // is treated as a real, user-initiated swap and fires the
    // drive-audio door-close (FR-013). Before the start, because the disk
    // store's token moves to the CPU thread with it.
    m_disks->GetManager()->SetColdBootMountWindow (false);
    m_machine.ReleaseDiskOwnership();

    hr = m_cpuManager.Start (
        [this] { OnCpuThreadStart(); },
        [this] (const EmulatorCommand & cmd) { RunQueuedCommand (cmd); },
        [this] { RunCpuThreadFrame(); },
        [this] { OnCpuThreadStop(); });
    CHRA (hr);

    // --debugger: the window opens beside the machine, which opens the channel.
    // The machine's window keeps the foreground Windows gave the launch.
    if (m_openDebuggerAtStart)
    {
        m_debugger->OpenDebuggerWindow (false);
    }

    // The shell's roots are read now, so the first drive picker opens
    // without waiting on the shell for them.
    m_drivePickers->ReadShellRootsAhead();

    // UI thread loop: process messages, present latest framebuffer with vsync
    while (m_cpuManager.IsRunning())
    {
        // Destroy a closed modeless settings sheet at a safe point: its
        // EndDialog callback ran deep inside DispatchMessage, so deferring the
        // reset here avoids tearing the window down from its own message handler.
        if (m_settings->TryDestroyClosedSheet())
        {
            // Machine configuration may have created, renamed or deleted profiles, and
            // the command bar's profile list is built from them.
            m_input->GetControllers().SyncPaddleSourceList();
        }

        // A drive picker closes inside a message of its window, so it is
        // released here, between messages.
        m_drivePickers->ReleaseClosed();

        // Process pending messages, bounded by the drain deadline (see banner):
        // the deadline check gates the NEXT retrieval, so a message already
        // removed from the queue is always dispatched, never dropped.
        drainDeadlineMs = nowMs() + s_kMaxDrainMs;

        while (nowMs() < drainDeadlineMs &&
               PeekMessage (&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                // Carry the exit code out rather than tearing down here: the
                // Stop / DestroyFrameReadyEvent pair below is the only cleanup
                // path, and duplicating it is how one of them gets missed.
                exitCode = static_cast<int> (msg.wParam);
                quitting = true;
                break;
            }

            // Title refresh marshaled from a non-UI thread (SwitchMachine
            // runs on the CPU thread; DxuiHwndSource::SetTitle is UI-only).
            // This message is posted only by a completed machine switch, so
            // it doubles as the signal to reflow the chrome for a possible
            // Disk ][ controller add/remove (the window size is unchanged, so
            // no WM_SIZE / OnSize would otherwise re-evaluate it).
            // A notification raised off the UI thread. lParam owns a
            // heap-allocated copy of the text, handed over by ShowNotification.
            // Modeless Settings and Machine configuration: each sheet's
            // dialog-navigation keys (Tab / Enter / Escape) come first (Dxui's
            // IsDialogMessage equivalent).
            if (m_settings->TryProcessDialogMessage (msg))
            {
                continue;
            }

            if (m_stateSave->TryProcessDialogMessage (msg))
            {
                continue;
            }

            // Suppress the emulator's accelerators while either settings sheet is
            // the active window, so keystrokes meant for it (the color-picker
            // hex field, Ctrl chords) never leak into emulator menu commands.
            // The debugger window and its floating panes have keys of their
            // own, so they are left alone too.
            bool  settingsActive = m_settings->IsSheetActive();

            // Keystrokes sent to the disk inspector, or a popup owned by it,
            // skip the main window's accelerators: Ctrl+0 there resets the
            // inspector's zoom, not the main window's size.
            bool  inspectorTarget = msg.hwnd != nullptr && IsDiskInspectorWindow (GetAncestor (msg.hwnd, GA_ROOTOWNER));

            // Keystrokes in a drive picker are the picker's, as the
            // inspector's are.
            bool  pickerTarget = msg.hwnd != nullptr && m_drivePickers->IsPickerWindow (msg.hwnd);

            if (settingsActive || m_stateSave->IsDialogActive() || inspectorTarget || pickerTarget ||
                m_debugger->IsDebuggerMessage (msg) ||
                !m_window->TranslateAcceleratorMessage (msg))
            {
                TranslateMessage (&msg);
                DispatchMessage (&msg);
            }
        }

        if (quitting)
        {
            break;
        }

        // One UI render cycle (framebuffer latch + chrome + printer preview /
        // audio + present). TryPresentUiFrame is ALSO driven off a WM_TIMER during an
        // OS modal move / size loop (OnModalLoopTick) so the preview + printer
        // sound keep running while the user holds the title bar. When nothing
        // needs presenting, WaitForFrameOrMessage parks the thread until a frame
        // event or a message arrives instead of spin-sleeping.
        isPresented = m_renderer->TryPresentUiFrame();

        if (!isPresented)
        {
            WaitForFrameOrMessage();
        }

        if ((isPresented || IsIconic (m_hwnd)) && !m_updater->HasCheckStarted())
        {
            // After the first frame is on screen, so the update check never
            // stands between a launch and a picture. A minimized window has
            // no first frame to wait for.
            m_updater->StartAutomaticUpdateCheck();
            FileAssociations::StartInstallRegistration();
        }
    }

    m_cpuManager.Stop();

Error:
    m_renderer->DestroyFrameReadyEvent();
    return exitCode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnModalLoopTick
//
//  Called by the host on its keep-alive timer WHILE a modal loop owns the UI
//  thread: the OS move / size loop (a title-bar hold or resize-edge drag), or
//  a modal dialog armed through BeginModalKeepAlive (the disk picker in
//  BrowseForDisk). RunMessageLoop is not iterating during those loops, so
//  without this the drive-door animation, the live printer preview, and its
//  paced audio all freeze until the loop ends -- then jump. The host owns the
//  timer; we just render one frame.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnModalLoopTick()
{
    if (m_canDrawFrames)
    {
        m_renderer->TryPresentUiFrame();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WaitForFrameOrMessage
//
//  Idle UI-loop block. Sleeps until the CPU thread signals a new frame OR a
//  Windows message arrives, replacing the old Sleep(1) spin. Caps the wait at
//  a bounded upkeep interval so drive-activity sampling stays live behind a
//  static screen, and drops to a faster tick while a tooltip dwell is pending.
//  Every other animated surface (persistence trail, drive doors, open menus,
//  live Settings edits, sliding notices) forces a present through
//  NeedsPresent and so never reaches this path.
//
//  A notice's expiry is a change due at a known time, so the wait ends no
//  later than that, and the notice leaves when its time is up rather than on
//  the next upkeep tick after it.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::WaitForFrameOrMessage()
{
    DWORD                   timeout      = s_kIdleUpkeepMs;
    DWORD                   waited       = 0;
    HANDLE                  frameReady   = nullptr;
    std::optional<int64_t>  nextChangeMs = m_chrome->GetNextNoticeChangeMs();
    std::optional<int64_t>  shimmerMs    = m_updater->GetMsUntilShimmer ((int64_t) GetTickCount64());
    std::optional<int64_t>  sparkleMs    = m_chrome->GetToolbar().GetMsUntilSparkle ((int64_t) GetTickCount64());
    int64_t                 untilMs      = 0;
    int64_t                 nowMs        = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                               std::chrono::steady_clock::now().time_since_epoch()).count();



    if (m_chrome->WantsAnimationTick() || m_scene->WantsAnimationTick())
    {
        timeout = s_kIdleAnimationTickMs;
    }

    if (nextChangeMs.has_value())
    {
        untilMs = std::clamp (*nextChangeMs - nowMs, (int64_t) 0, (int64_t) timeout);
        timeout = (DWORD) untilMs;
    }

    // Wake for the update indicator's next shimmer sweep, no sooner.
    if (shimmerMs.has_value())
    {
        timeout = (DWORD) std::clamp (*shimmerMs, (int64_t) 0, (int64_t) timeout);
    }

    // And for a new toolbar button's next sparkle.
    if (sparkleMs.has_value())
    {
        timeout = (DWORD) std::clamp (*sparkleMs, (int64_t) 0, (int64_t) timeout);
    }

    frameReady = m_renderer->GetFrameReadyEvent();
    waited     = MsgWaitForMultipleObjectsEx (1, &frameReady, timeout,
                                          QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    IGNORE_RETURN_VALUE (waited, 0u);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleCommand
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::HandleCommand (WORD commandId)
{
    m_windowCommandManager->HandleCommand (commandId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCommand  (IDxuiHostClient)
//
//  Forwards the command id to the existing WindowCommandManager.
//  WindowCommandManager::OnCommand returns the legacy Window-base
//  polarity (`true` = call DefWindowProc, `false` = consumed); we
//  translate to the typed DxuiMessageResult at the return site.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnCommand (WORD commandId)
{
    bool  callDefWndProc = m_windowCommandManager->OnCommand (m_hwnd, (int) commandId);



    return callDefWndProc ? DxuiMessageResult::NotHandled : DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnClose
//
//  Every way out of Casso comes through here: the close box, Alt+F4, File >
//  Exit and the updater's restart. With unsaved changes in a disk inspector
//  window, a confirmation comes first, and Casso stays open when the user
//  cancels (FR-108). For a command-line launch's machine, a prompt runs
//  before the automatic state it did not resume is replaced; the window
//  closes whatever the choice. A debugger EXIT's saved-state choice applies
//  to this close alone, and to the close that follows a Save in the
//  confirmation.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnClose()
{
    ExitRequest  request   = m_exitChoice.Take();
    bool         isClient  = request.unsavedDisks.has_value();
    bool         isGoingOn = true;



    //  With no confirmation for a debugger client, Casso stays open when an
    //  inspector has unsaved edits.
    if (isClient)
    {
        isGoingOn = !HasInspectorEdits();
    }
    else
    {
        isGoingOn = ConfirmInspectorDiscard ([this, request] ()
        {
            m_exitChoice.Set (request);
            PostMessageW (m_hwnd, WM_CLOSE, 0, 0);
        });
    }

    if (!isGoingOn)
    {
        return DxuiMessageResult::Handled;
    }

    m_clientClose = request.unsavedDisks;

    if (request.savedState.has_value())
    {
        SetSavedStateChoice (*request.savedState);
    }

    SaveInspectorPrefs (nullptr);
    m_printer->SavePanelPlacement();
    PromptToReplaceAutoState();

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDestroy
//
//  Shutdown, in the one order that works. Each step here is placed against a
//  lifetime it would otherwise outlive:
//
//    window placement   saved first, while the HWND still has a valid rect
//    drag / drop        RevokeDragDrop needs a live window handle, so the
//                       target is revoked before the HWND goes away (P6)
//    printer worker     joined before teardown frees the card out from under
//                       the drain thread
//    pending strip      persisted while the job object is still alive
//    CPU thread         stopped last, after everything it can touch is quiet
//
//  An empty or content-free job CLEARS the sidecar rather than leaving it, so
//  a print that was discarded does not reappear on next launch. Losing the
//  strip on an abnormal termination is accepted by the spec (FR-026); this
//  path only owes correctness on a clean exit.
//
//  PostQuitMessage is called here because IDxuiHostClient::OnDestroy is
//  notification-only -- the host deliberately does not post it, since not
//  every host window is an application's main window. This one is, so it owns
//  that call; without it the message loop never ends.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnDestroy()
{
    // NOT SAVED HERE. Exit is not a placement the user chose: whatever the
    // window happened to be doing when it closed would overwrite what they
    // last put it at deliberately. The two paths above have already stored
    // every change that was theirs.

    m_canDrawFrames = false;

    m_apple3KeyHook.Stop();

    // P6 -- revoke the IDropTarget before the HWND is destroyed.
    // RevokeDragDrop requires a valid window handle.
    m_window->ShutdownDragDrop();

    // The pickers are owned by this window and insert in this machine's
    // drives. At a sign-out the CPU thread has stopped, which ends the
    // message loop with the window open, so the destructor destroys the
    // window after the pickers.
    if (m_drivePickers != nullptr)
    {
        m_drivePickers->CloseAll();
    }

    // Join the printer drain thread before teardown frees the card, and
    // persist the pending strip on clean exit (FR-026); empty clears any stale
    // sidecar. Loss on abnormal termination is acceptable per the spec.
    if (!m_isSavedAtSessionEnd)
    {
        m_printer->StopAndSavePendingStrip();

        StopCpuThreadAndSaveState();
    }

    // IDxuiHostClient::OnDestroy is notification-only — the host
    // does NOT call PostQuitMessage. EmulatorShell is the
    // application's main window, so it owns that call.
    PostQuitMessage (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnEndSession
//
//  Windows is signing out or shutting down. It can end the process any time
//  after this returns, before the window closes, so everything an exit saves
//  is saved here.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnEndSession (bool ending)
{
    if (ending)
    {
        m_canDrawFrames = false;

        SaveInspectorPrefs (nullptr);
        m_printer->SavePanelPlacement();
        SaveAtSessionEnd();
        m_settings->FlushDeferredGlobalPrefs();
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnActivateApp / OnKillFocus / OnCancelMode
//
//  Safety net that releases a live paddle-mode mouse capture whenever the
//  app loses the foreground (Alt-Tab, taskbar, minimize), focus, or the OS
//  cancels capture (Ctrl-Alt-Del / UAC secure desktop, workstation lock,
//  modal takeover). The OS force-releases capture and the cursor clip in
//  the secure-desktop cases too; this keeps our hidden-cursor / captured
//  state in sync so the pointer reappears. Re-grab is an explicit click on
//  the emulator screen.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnActivateApp (bool active)
{
    if (!active)
    {
        m_input->GetMouseInput().StopPaddleCapture();
    }

    // Controller input follows the application, not one window: the Settings
    // sheet is Casso too, and XInput was measured still delivering while
    // another application was in front, so the gate has to be ours.
    m_input->GetControllers().SetControllersActive (active);

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSetFocus
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnSetFocus()
{
    UpdateApple3KeyHook();

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnInputLanguageChange
//
//  The menus show a shortcut in the characters of the current layout.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnInputLanguageChange()
{
    m_window->RefreshShortcutText();

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKillFocus
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnKillFocus()
{
    m_input->GetMouseInput().StopPaddleCapture();

    // Losing keyboard focus means the matching WM_KEYUPs will never arrive
    // here -- whatever window took focus gets them. Release the guest keyboard
    // latch, its armed auto-repeat, and the modifier states, so a key held
    // across a focus change (Enter while a window pops up, Alt-Tab mid-key)
    // can never leave the emulated key repeating forever.
    m_input->ReleaseGuestKeys();
    m_apple3KeyHook.Stop();
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCancelMode
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnCancelMode()
{

    //  THE ECHO OF OUR OWN LAYOUT IS NOT A TAKEOVER. Docking the capture bar
    //  resizes the picture, and Windows answers a resize by cancelling the
    //  mode of whoever holds the pointer -- so the pass that makes room for
    //  the notice saying the mouse is held would be the thing that lets it go.
    //
    //  Exactly ONE cancel is swallowed, only just after that dock, and only
    //  while this window is still the foreground one with no menu open. Every
    //  other cancel -- a modal, a secure desktop, a real takeover -- releases
    //  the pointer as it always did, which is what keeps a hidden cursor from
    //  being stranded behind someone else's window.
    if (m_input->GetMouseInput().IsPaddleCaptured()
        && GetForegroundWindow() == m_hwnd
        && !m_chrome->IsMenuOpen()
        && m_chrome->GetStandInBar().TakeCaptureReflowEcho (ChangeBannerNowMs()))
    {
        SetCapture (m_hwnd);
        m_input->GetMouseInput().ClipPaddleCursorToClient();

        return DxuiMessageResult::Handled;
    }

    m_input->GetMouseInput().StopPaddleCapture();
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnGetMinMax
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnGetMinMax (MINMAXINFO * info)
{
    return m_window->ClampMinMax (info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSize
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnSize (UINT widthPx, UINT heightPx)
{
    m_window->LayOutForSize (widthPx, heightPx);

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDrawItem
//
//  Owner-draw dispatch for status-bar drive indicators. The status bar
//  forwards WM_DRAWITEM to its parent (this window) for any part marked
//  SBT_OWNERDRAW. itemID is the part index, itemData is the lParam we
//  passed to SB_SETTEXT (the drive index).
//
////////////////////////////////////////////////////////////////////////////////

LRESULT EmulatorShell::OnDrawItem (HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    // Legacy stub: no owner-drawn items active in the current chrome.
    // Defer to DefWindowProc for any unexpected WM_DRAWITEM so behavior
    // matches the legacy Window-base path (which returned `true` =
    // call DefWndProc).
    return DefWindowProc (hwnd, msg, wParam, lParam);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnTimer
//
//  The coalescing global-prefs write. It is a one-shot: the timer is armed by
//  SaveGlobalPrefsDeferred, re-armed by each further change, and killed here
//  once the changes have stopped long enough for it to fire. Also the end of
//  a guest mouse click held behind live, and the poll for another instance's
//  update check record.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnTimer (UINT_PTR timerId)
{
    HRESULT  hr = S_OK;



    if (timerId == (UINT_PTR) AppTimerId::ShellClickRelease)
    {
        m_debugger->GetDivergence().ReleaseMouseAfterClick();
        return DxuiMessageResult::Handled;
    }

    if (timerId == (UINT_PTR) AppTimerId::ShellStateSave)
    {
        m_stateSave->OnTimer();
        return DxuiMessageResult::Handled;
    }

    if (timerId == (UINT_PTR) AppTimerId::ShellSharedCheck)
    {
        m_updater->PollSharedCheckRecord();
        return DxuiMessageResult::Handled;
    }

    if (timerId != (UINT_PTR) AppTimerId::ShellPrefsSave)
    {
        return DxuiMessageResult::NotHandled;
    }

    if (m_hwnd != nullptr && m_host != nullptr)
    {
        hr = m_host->KillTimer ((UINT_PTR) AppTimerId::ShellPrefsSave);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_settings->FlushDeferredGlobalPrefs();

    return DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnInitMenuPopup
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnInitMenuPopup (HMENU hMenu, UINT itemIndex, bool isWindowMenu)
{
    bool  callDefWndProc = m_windowCommandManager->OnInitMenuPopup (m_hwnd, hMenu, itemIndex, isWindowMenu);



    return callDefWndProc ? DxuiMessageResult::NotHandled : DxuiMessageResult::Handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDpiChanged
//
//  Mirror the host's new DPI into our local DxuiDpiScaler so the
//  chrome-band dock (which scales band thicknesses through m_scaler)
//  returns coherent sizes for any post-DPI-change relayout. The host has
//  already applied the OS-suggested rect via SetWindowPos before
//  this fires; subsequent WM_SIZE will drive the visible relayout.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::OnDpiChanged (UINT newDpi)
{
    m_scaler.SetDpi (newDpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNcMouseMove
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnNcMouseMove (LRESULT hitTest, int xScreen, int yScreen)
{
    int64_t          nowMs  = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                  std::chrono::steady_clock::now().time_since_epoch()).count();
    const wchar_t  * tip    = nullptr;
    RECT             anchor = {};
    DxuiTip          captionTip;



    // The caption buttons' tooltip. The host suppresses the stock system
    // tooltip for these, so a hover over one raises ours; anything else in
    // the non-client area takes it down.
    switch (hitTest)
    {
        case HTMINBUTTON: tip = L"Minimize";                                     break;
        case HTMAXBUTTON: tip = (IsZoomed (m_hwnd) != FALSE) ? L"Restore" : L"Maximize"; break;
        case HTCLOSE:     tip = L"Close";                                        break;
        default:          break;
    }

    if (tip != nullptr && m_host != nullptr &&
        m_host->GetNcSystemButtonRectPx (POINT { xScreen, yScreen }, anchor))
    {
        captionTip.text   = tip;
        captionTip.anchor = anchor;

        m_chrome->GetCaptionTips().Show (captionTip, POINT { xScreen, yScreen }, nowMs);
    }
    else
    {
        m_chrome->GetCaptionTips().Hide (nowMs);
    }

    // The host owns caption / system-button hover now. Our only stake in
    // a non-client move is dropping a latched menu hover: when the
    // pointer leaves the menu upward into the caption the client
    // mouse-move stream stops, so this is the one signal that clears it.
    m_chrome->GetMainMenu().ClearHover();
    InvalidateRect (m_hwnd, nullptr, FALSE);
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNcMouseLeave
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnNcMouseLeave()
{
    int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                         std::chrono::steady_clock::now().time_since_epoch()).count();



    // Caption-button hover teardown is the host's job. The tooltip is ours.
    m_chrome->GetCaptionTips().OnLeave (nowMs);

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNcLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnNcLButtonDown (LRESULT hitTest, int xScreen, int yScreen)
{
    (void) hitTest;
    (void) xScreen;
    (void) yScreen;

    // Any non-client press (caption drag, system button, system menu,
    // snap) dismisses an open menu -- its popup is anchored to the window
    // and a move / system action would strand it. The host then routes
    // the press to its own DxuiSystemButton (press state) or to
    // DefWindowProc (caption drag), so we never claim the message.
    if (m_chrome->GetMainMenu().IsOpen())
    {
        m_chrome->GetMainMenu().Hide();
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnNcLButtonUp
//
//  System-button clicks (min / max / close) dispatch through the host's
//  DxuiSystemButton children; caption double-clicks, the system menu,
//  and snap layouts fall through to DefWindowProc. Nothing to claim here.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnNcLButtonUp (LRESULT hitTest, int xScreen, int yScreen)
{
    (void) hitTest;
    (void) xScreen;
    (void) yScreen;
    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnAppMessage
//
//  The messages this shell posts to its own window.
//
//  HERE RATHER THAN IN RunMessageLoop, WHICH IS THE WHOLE POINT. That loop
//  picked every one of these off before DispatchMessage, so they existed only
//  while it was the pump that was running -- and any modal dialog runs a pump
//  of its own. A question about a changed disk arriving while a picker or the
//  About box was open reached DefWindowProc, its heap payload leaked, and the
//  store had already recorded that a question was outstanding, so it never
//  asked again: that bay stayed stuck with a pending change until it was
//  ejected. A mount completing under the same dialog went the same way, and
//  the user was never told it had failed. Reached from the window procedure,
//  every pump delivers them.
//
//  A QUESTION ARRIVING UNDER A MODAL THEREFORE OPENS AS A NESTED MODAL, which
//  is ordinary Win32 -- a disabled owner still receives posted messages -- and
//  better than the alternative of not being told at all.
//
//  EACH lParam OWNS A HEAP PAYLOAD handed over by whoever posted it, and this
//  is where it is freed.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnAppMessage (UINT msg, WPARAM wParam, LPARAM lParam)
{
    DxuiMessageResult  result = OnDiskAppMessage (msg, lParam);



    UNREFERENCED_PARAMETER (wParam);

    if (result == DxuiMessageResult::NotHandled)
    {
        result = OnInputAppMessage (msg);
    }

    if (result == DxuiMessageResult::Handled)
    {
        return result;
    }

    if (msg == (UINT) AppMessage::ShellNotifyUser)
    {
        wstring *  carried = reinterpret_cast<wstring *> (lParam);

        if (carried != nullptr)
        {
            ShowNotification (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellShowNotice)
    {
        wstring *  carried = reinterpret_cast<wstring *> (lParam);

        if (carried != nullptr)
        {
            m_chrome->ShowNotice (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    // A piece of update work finished on the update service's thread.
    if (msg == (UINT) AppMessage::ShellUpdateResult)
    {
        UpdateResult *  carried = reinterpret_cast<UpdateResult *> (lParam);

        if (carried != nullptr)
        {
            m_updater->HandleUpdateResult (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    // The CPU thread switched machines and can't read the preferences.
    if (msg == (UINT) AppMessage::ShellTemporaryPrefs)
    {
        m_settings->GetConfigStore()->SyncTemporaryPrefs();

        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellUpdateTitle)
    {
        ReflectMachineChange();

        return DxuiMessageResult::Handled;
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnDiskAppMessage
//
//  The disk messages: a change made outside Casso, its question, a mount's
//  outcome, salvage's two results, a hard disk's new or lost image, a change
//  to the real speed disks and an answer for a tool that sent a request. Each
//  builds UI or saves the prefs, so it runs on this thread.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnDiskAppMessage (UINT msg, LPARAM lParam)
{
    // A disk changed outside Casso. The store decided on the thread that owns
    // disk writes; both of these build UI, so they land here.
    if (msg == (UINT) AppMessage::ShellChangeReport)
    {
        ShellDisks::ChangeNotice *  carried = reinterpret_cast<ShellDisks::ChangeNotice *> (lParam);

        if (carried != nullptr)
        {
            m_disks->ShowChangeBanner (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellChangeAsk)
    {
        ShellDisks::ChangeNotice *  carried = reinterpret_cast<ShellDisks::ChangeNotice *> (lParam);

        if (carried != nullptr)
        {
            m_disks->AskAboutChange (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    // One mount's outcome, from whichever thread ran it. Startup mounts land
    // here too, which is what keeps a bad --disk1 from raising a dialog before
    // there was a pump to run it.
    if (msg == (UINT) AppMessage::ShellMountCompleted)
    {
        ShellDisks::MountCompletion *  carried = reinterpret_cast<ShellDisks::MountCompletion *> (lParam);

        if (carried != nullptr)
        {
            m_disks->HandleMountCompletion (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    // Salvage: the CPU thread assessed the disk, or wrote the copy, and the
    // dialogs for each open here.
    if (msg == (UINT) AppMessage::ShellSalvageOffer)
    {
        ShellDisks::SalvageOffer *  carried = reinterpret_cast<ShellDisks::SalvageOffer *> (lParam);

        if (carried != nullptr)
        {
            m_disks->ShowSalvageOffer (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellSalvageDone)
    {
        ShellDisks::SalvageOutcome *  carried = reinterpret_cast<ShellDisks::SalvageOutcome *> (lParam);

        if (carried != nullptr)
        {
            m_disks->ShowSalvageOutcome (*carried);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    // A hard disk's new image attached on the CPU thread, saved with the
    // machine here.
    if (msg == (UINT) AppMessage::ShellHardDiskImage)
    {
        ShellDisks::HardDiskImageChange *  change = reinterpret_cast<ShellDisks::HardDiskImageChange *> (lParam);

        if (change != nullptr)
        {
            m_disks->RemoveLostImage (true, change->slot, change->drive);
            SaveHardDiskImage (change->slot, change->drive, change->path);
            delete change;
        }

        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellHasInspectorEdits)
    {
        ReplyMessage (HasInspectorEdits());
        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellStateSaveStarted)
    {
        m_stateSave->OnStarted();
        return DxuiMessageResult::Handled;
    }

    if (msg == (UINT) AppMessage::ShellDamagedStateAsk)
    {
        std::unique_ptr<std::filesystem::path>  path (reinterpret_cast<std::filesystem::path *> (lParam));

        if (path != nullptr)
        {
            AskAboutDamagedState (*path);
        }

        return DxuiMessageResult::Handled;
    }

    // A hard disk or 3.5-inch disk whose file another program changed.
    if (msg == (UINT) AppMessage::ShellSavedDiskAsk)
    {
        RestoredImage *  image = reinterpret_cast<RestoredImage *> (lParam);

        if (image != nullptr)
        {
            m_disks->AskAboutSavedChange (*image);
            delete image;
        }

        return DxuiMessageResult::Handled;
    }

    // A hard disk or 3.5-inch disk whose file didn't open or is gone, or one
    // of those once it is saved.
    if (msg == (UINT) AppMessage::ShellHardDiskLost)
    {
        ShellDisks::HardDiskImageChange *  lost = reinterpret_cast<ShellDisks::HardDiskImageChange *> (lParam);

        if (lost != nullptr)
        {
            m_disks->OnLostImage (*lost);
            delete lost;
        }

        return DxuiMessageResult::Handled;
    }

    // The CPU thread changed the real speed disk list, saved here.
    if (msg == (UINT) AppMessage::ShellRealSpeedChanged)
    {
        m_disks->SaveRealSpeedDisks();

        return DxuiMessageResult::Handled;
    }

    // An answer for a tool that asked, known on another thread or inside the
    // tool's own send.
    if (msg == (UINT) AppMessage::ShellIntentReply)
    {
        ShellDisks::IntentReplyPost *  carried = reinterpret_cast<ShellDisks::IntentReplyPost *> (lParam);

        if (carried != nullptr)
        {
            m_disks->SendIntentReply (carried->target, carried->reply);
            delete carried;
        }

        return DxuiMessageResult::Handled;
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnInputAppMessage
//
//  The input messages: game-port input written on this thread, the questions
//  about diverging from history, and a change to the players' controllers.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnInputAppMessage (UINT msg)
{
    // Game-port input submitted off the UI thread (the controller thread, or a
    // machine rebuild) waits here to be written: the device setters report
    // host input to their input event sink, which is UI-thread only. Going
    // live in reverse execution posts it too, so the keys and mouse button let
    // go of behind live are released here first.
    if (msg == (UINT) AppMessage::ShellGameportFlush)
    {
        ApplyPostedGamePortInput();

        return DxuiMessageResult::Handled;
    }

    // The //c's 80/40 switch behind live waits on this question.
    if (msg == (UINT) AppMessage::ShellConfirmInput)
    {
        m_debugger->GetDivergence().OnConfirmInputDiverge();

        return DxuiMessageResult::Handled;
    }

    // The replay stopped where the guest reads input held behind live.
    if (msg == (UINT) AppMessage::ShellHeldInputRead)
    {
        m_debugger->GetDivergence().OnHeldInputRead();

        return DxuiMessageResult::Handled;
    }

    // The cut after a yes for that input failed.
    if (msg == (UINT) AppMessage::ShellInputNotCut)
    {
        m_debugger->GetDivergence().OnInputNotCut();

        return DxuiMessageResult::Handled;
    }

    // A debugger edit behind live waits on this question.
    if (msg == (UINT) AppMessage::ShellConfirmDiverge)
    {
        m_debugger->GetDivergence().OnConfirmDiverge();

        return DxuiMessageResult::Handled;
    }

    // PASTE's text, queued on the CPU thread, typed as Edit > Paste types.
    if (msg == (UINT) AppMessage::ShellPasteText)
    {
        m_input->DeliverQueuedPaste();

        return DxuiMessageResult::Handled;
    }

    // The players' slots changed, or a controller came or went. Saying so and
    // writing it to the prefs both belong here, not on the controller thread.
    if (msg == (UINT) AppMessage::ShellControllerPick)
    {
        m_input->GetControllers().ApplyPendingControllerPick();
        return DxuiMessageResult::Handled;
    }

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::ApplyPostedGamePortInput
//
//  Writes game-port input posted from off the UI thread, then, once the
//  machine is live, applies the input set aside behind live.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ApplyPostedGamePortInput()
{
    HRESULT                    hr           = S_OK;
    bool                       isBehindLive = false;
    std::vector<DxuiKeyEvent>  held;
    std::vector<HeldInput>     heldInputs;
    std::optional<uint32_t>    mouseTarget;



    m_input->ReleaseInputsLetGoBehindLive();
    m_input->FlushGamePort();

    // A controller's flush can arrive behind live, before the cut a yes
    // queued; the input set aside waits for the one going live posts.
    isBehindLive = m_debugger->GetDivergence().IsBehindLiveForUi();
    BAIL_OUT_IF (isBehindLive, S_OK);

    m_debugger->GetDivergence().GetGate().OnLive();

    if (m_debugger->GetDivergence().TakeJoyportSyncOwed())
    {
        m_input->GetControllers().SyncJoyport();
    }

    // Input set aside behind live lands now: confirmed at a read, or never
    // read before the replay reached live.
    mouseTarget = m_debugger->GetDivergence().GetGate().GetMouseTarget();
    m_debugger->GetDivergence().GetGate().TakeHeld (held, heldInputs);
    m_debugger->GetDivergence().PublishHeldInput();

    for (const DxuiKeyEvent & ev : held)
    {
        (void) OnViewportKey (ev);
    }

    m_debugger->GetDivergence().ApplyHeldInputs (heldInputs);

    if (mouseTarget.has_value())
    {
        m_debugger->GetDivergence().ApplyHeldMouseTarget (*mouseTarget);
    }

    m_debugger->GetDivergence().ResumeAfterHeldInput();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::ReflectMachineChange
//
//  The UI-thread side of a machine switch: the open drive pickers, the title,
//  the chrome, the CRT override keys, the paddle source list and the machine
//  the next launch boots.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorShell::ReflectMachineChange()
{
    // The switched machine's drives are not the ones the open pickers were
    // opened for.
    m_drivePickers->CloseAll();

    // GlobalUserPrefs is the UI thread's, so the switch's choice of machine
    // is saved here rather than in SwitchMachine. The call writes nothing
    // when the machine is the same.
    m_settings->RecordActiveMachineSelection();

    RefreshMachineChromeFacts();

    m_window->UpdateWindowTitle();
    m_window->RebuildAcceleratorTable();
    m_chrome->ReflowChromeForMachineChange();

    // The machine may now sit in front of a different monitor, which
    // changes every override key. This is the UI-thread side of the
    // switch; SwitchMachine runs on the CPU thread and must not do file
    // work or race the render path.
    m_renderer->RefreshCrtOverrideKeys();

    // A switch adopts the machine's own input mapping and may change the
    // default pointer mode, both on the CPU thread, which defers their UI
    // reflection here. Sync the selector state on the UI thread; it is
    // idempotent when nothing changed.
    m_input->GetControllers().SyncPaddleSourceList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShell::OnCopyData
//
//  A writing tool saying what its change to a mounted image meant.
//
//  THE SHELL DOES NO MATCHING. Which bay the path belongs to, whether the file
//  actually changed, and what to do about it are all decided in core; this
//  reads the bytes, hands them over, and returns.
//
//  IT RETURNS IMMEDIATELY, and it must: this runs inside the SENDER's blocking
//  SendMessage, so anything done here is time a build spends waiting. Recording
//  a pending change is all that happens; acting on it belongs to the thread that
//  owns disk writes, at a moment with nothing in flight.
//
//  A MESSAGE FROM ANYTHING ELSE IS NOT OURS. Any process on the desktop can
//  address a WM_COPYDATA at this window, so the registered id is checked before
//  a single byte is read.
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult EmulatorShell::OnCopyData (WPARAM sender, LPARAM data)
{
    const COPYDATASTRUCT *       carried    = reinterpret_cast<const COPYDATASTRUCT *> (data);
    HWND                         replyTo    = reinterpret_cast<HWND> (sender);
    bool                         wellFormed = false;
    Win32IntentChannel::Payload  payload;
    Win32IntentChannel::Reply    reply;
    std::wstring                 widePath;
    HRESULT                      hr         = S_OK;



    if (carried == nullptr || carried->dwData != Win32IntentChannel::GetMessageId())
    {
        return DxuiMessageResult::NotHandled;
    }

    wellFormed = Win32IntentChannel::Decode (reinterpret_cast<const Byte *> (carried->lpData),
                                             (size_t) carried->cbData, payload);

    //  A malformed payload is claimed rather than passed on: it carried our own
    //  id, so it was meant for us and simply was not readable.
    if (!wellFormed)
    {
        return DxuiMessageResult::Handled;
    }

    switch (payload.intent)
    {
        case ExternalChangeIntent::InsertDisk:
            //  Through the drive widget's mount, so the new disk is loaded
            //  first and the disk in an occupied drive is saved before it is
            //  replaced. A disk whose save fails stays in the drive, and the
            //  mount is declined. The answer waits for the mount to finish
            //  on the CPU thread.
            widePath = fs::path (std::u8string (payload.imagePath.begin(), payload.imagePath.end())).wstring();

            m_disks->GetIntentReplies().NoteInsert (payload.drive - 1, fs::path (widePath).string(), replyTo);
            hr = m_disks->Mount (6, payload.drive - 1, widePath);
            IGNORE_RETURN_VALUE (hr, S_OK);
            break;

        case ExternalChangeIntent::DescribeMachine:
            reply.kind       = Win32IntentChannel::ReplyKind::MachineDescription;
            reply.driveCount = m_chromeFacts.attachedDiskIiDrives;
            reply.text       = TextEncoding::WideToNarrow (m_chromeFacts.displayName);

            //  Answered after this handler returns: the sender is still inside
            //  its own send, and a send back to it now would wait on itself.
            m_disks->PostIntentReply (replyTo, reply);
            break;

        default:
            //  A tool that passed its window wants to hear what came of the
            //  change; one that did not is the command line, and hears nothing.
            if (replyTo != nullptr)
            {
                m_disks->GetIntentReplies().NoteReload (payload.imagePath, replyTo);
            }

            m_machine.GetDiskStore().GetChangeMonitor().NoteExternalChange (payload.imagePath, payload.intent, replyTo != nullptr);
            break;
    }

    return DxuiMessageResult::Handled;
}
