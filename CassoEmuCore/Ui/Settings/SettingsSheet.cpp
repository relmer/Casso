#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "SettingsSheet.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "SettingsSheetSize.h"

#include "Shell/EmulatorShell.h"
#include "Shell/Components/ShellWindow.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellPrinter.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/TextInterlaceSwitch.h"
#include "Ui/Settings/SerialCardPage.h"
#include "Ui/Settings/PortsPage.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Core/MachineCards.h"
#include "AssetBootstrap.h"
#include "Shell/Components/ShellUpdater.h"
#include "Config/GlobalUserPrefs.h"
#include "GeneralPageModel.h"
#include "../../Shell/ScreenshotCapture.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Ui/PrinterPanel.h"
#include "resource.h"
#include "Ui/Settings/PrintingPage.h"
#include "Ui/Settings/ScreenshotsPage.h"
#include "Ui/Settings/ControllersPage.h"
#include "Ui/Settings/DiskPage.h"





// Width was sized to the Display page, the widest page: its right-hand
// "(monitor default)" annotation column ends ~568 DIP in, which 600 DIP cleared
// with the same ~32 DIP margin on the right as on the left.
//
// WIDENED FOR THE SIXTH TAB. Screenshots brought the strip to six labels, and
// its folder row carries a path beside a Browse button -- both want room the
// old width did not have. Every page is left-aligned, so the extra width falls
// on the right margin and no existing page moves.
//
// WIDENED FOR THE SUPER SERIAL CARD ON THE SLOTS PAGE, whose options sit to
// the right of the slot list and show each choice in full.
static constexpr int    s_kSheetWidthDip     = 780;
static constexpr int    s_kWideOkDip         = 160;   // "OK (switch machine)", the widest OK
// RAISED FOR THE MULTIPLAYER SECTION. The Controllers page grows by a heading
// and the two player rows while the machine is in that mode, and the sheet is
// one size for every page and every mode, so it is sized to the taller case.
// With the mode off the page ends further above OK / Cancel than it used to.
static constexpr int    s_kSheetHeightDip    = 880;   // the Controllers page in multiplayer, the tallest, ends a section gap above OK / Cancel
// THE SMALLEST THE USER CAN MAKE IT. The pages scroll vertically below their
// content height, so the height can come down to where a few rows still show
// between the tab strip and OK / Cancel. They do not scroll sideways, and
// every page is laid out for the design width, so that is the least width.
static constexpr int    s_kSheetMinHeightDip = 480;





////////////////////////////////////////////////////////////////////////////////
//
//  ~SettingsSheet
//
//  Detach the compose hook (it captures `this`) and release the compositor's
//  D3D resources while the borrowed device is still alive -- the DxuiWindow
//  base (which owns the device + swap chain) tears down after this body runs
//  and after the member subobjects, so clearing the hook here guarantees no
//  late RenderFrame calls a half-destructed compositor.
//
////////////////////////////////////////////////////////////////////////////////

SettingsSheet::~SettingsSheet()
{
    if (GetPopupHost() != nullptr)
    {
        GetPopupHost()->SetComposeHook (nullptr);
    }

    m_compositor.Shutdown();

    // The pages and the overlays are in the window's tree, so the window goes
    // before they do.
    DestroyBackend();

    // The page is gone, so the controller thread stops reading its controller.
    if (m_emuShell != nullptr && m_emuShell->GetInput().GetControllerService() != nullptr)
    {
        m_emuShell->GetInput().GetControllerService()->SetInspectedUnit (std::nullopt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnBuildPages
//
//  DxuiPropertySheet hook (fires inside DxuiWindow::Create). Creates the
//  four setting pages as tab pages; the base then builds the tab strip
//  from their titles and the OK / Cancel row.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnBuildPages()
{
    m_generalPage  = CreatePage<GeneralPage>  (L"General");
    m_hardwarePage = CreatePage<HardwarePage> (L"Machine");   // machine + CPU + hardware
    m_slotsPage    = CreatePage<SlotsPage>    (L"Slots");
    m_portsPage    = CreatePage<PortsPage>    (L"Ports");
    m_diskPage     = CreatePage<DiskPage>     (L"Storage");
    m_themePage    = CreatePage<ThemePage>    (L"Theme");
    m_displayPage  = CreatePage<DisplayPage>  (L"CRT effects");
    m_printingPage = CreatePage<PrintingPage> (L"Printing");
    m_serialPage   = &m_slotsPage->GetSerialPage();
    m_networkPage  = &m_slotsPage->GetNetworkPage();
    m_shotsPage    = CreatePage<ScreenshotsPage> (L"Screenshots");
    m_controllersPage = CreatePage<ControllersPage> (L"Controllers");

    // Amber "Press OK to power cycle" notice that fills the bottom-bar space left of
    // the OK / Cancel buttons whenever committing would power-cycle the machine
    // (FR-131). Hidden until UpdateRestartNotice (each dialog tick) turns it on.
    m_restartNotice = CreateChild<DxuiLabel> ();
    m_restartNotice->SetColor     (0xFFF0A030);   // amber caution
    m_restartNotice->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_restartNotice->SetVisible   (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenModeless
//
//  Creates and shows the Settings sheet as a MODELESS window, wiring in every
//  service its pages need.
//
//  Modeless is the whole design. Settings edits apply live -- brightness,
//  scanlines, text color all reflect in the emulator as they change -- and a
//  modal dialog would block the message loop that presents those frames, so
//  the user would be adjusting a picture they could not see.
//
//  Dependencies arrive as REFERENCES stored for the sheet's lifetime rather
//  than being reached through a global, so the pages are testable against
//  substitutes and the sheet cannot outlive what it borrows.
//
//  There is no Apply button, and its visibility is set BEFORE Create so
//  OnCreate lays out without it. Live application makes Apply meaningless:
//  changes are already in effect, and OK versus Cancel is commit versus
//  revert.
//
//  OK keeps the standard command-button width matching Cancel until a pending
//  power cycle or switch relabels it, at which point RefreshOkLabel widens it and narrows it
//  back on revert (FR-131) -- so it is never wider than Cancel while it just
//  reads "OK".
//
//  The sheet opens at its design size when the screen has room for it, and
//  otherwise at the height of the monitor's work area, with the pages
//  scrolling between the tab strip and OK / Cancel. The pages have no smaller
//  valid form, so they keep their design height and scroll rather than
//  squeezing; the buttons stay on screen either way (GH #154: 880 DIP at 125%
//  is taller than a 1080p screen).
//
//  The app icon is loaded LR_SHARED, which hands back a process-cached handle
//  needing no DestroyIcon, so the sheet is not generic in alt-tab.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsSheet::OpenModeless (
    HINSTANCE         hInstance,
    HWND              ownerHwnd,
    UserConfigStore & ucs,
    GlobalUserPrefs & prefs,
    ThemeManager    & themes,
    EmulatorShell   & emuShell,
    IFileSystem     & fs)
{
    HRESULT                         hr          = S_OK;
    DxuiWindow::CreateParams        params;
    std::string                     runningId;
    std::wstring                    runningName;
    std::vector<MachineCardChange>  changes;



    m_ucs      = &ucs;
    m_prefs    = &prefs;
    m_themes   = &themes;
    m_emuShell = &emuShell;
    m_fs       = &fs;

    // No Apply button. Set BEFORE Create so OnCreate honors the hidden Apply.
    SetApplyVisible (false);

    // Every page but Theme reports how tall its content is, and scrolls in a
    // window shorter than that; Theme fits whatever room it has. So there is
    // no design height to hold the pages to, and the tallest content sets the
    // largest the window can be made. Every page is laid out for the design
    // width, so that is the least of the largest width.
    SetDesignWidthDip (s_kSheetWidthDip);

    // OK stays the standard command-button width (matching Cancel) until a
    // pending power cycle or switch relabels it; RefreshOkLabel widens it then
    // and narrows it back on revert (FR-131), so it is never wider than Cancel
    // while it just reads "OK".

    params.title                    = L"Settings";
    params.hInstance                = hInstance;
    params.ownerHwnd                = ownerHwnd;
    // The size the user last left it at, or the design size. The work area
    // is applied as the window is created; once the pages have been laid out
    // it is refitted to their content, growing as well as shrinking.
    params.minSizeDip               = { s_kSheetWidthDip, s_kSheetMinHeightDip };
    params.initialSizeDip           = SettingsSheetSize::GetInitialSizeDip (prefs, { s_kSheetWidthDip, s_kSheetHeightDip }, params.minSizeDip);
    params.resizable                = true;
    params.insetContentBelowCaption = true;   // tab strip sits below the caption
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;

    // Present without waiting for vblank: the sheet shares the UI thread with
    // the emulator window's vsynced present, and a live-preview drag repaints
    // the sheet on every mouse move -- with the default interval of 1 each of
    // those repaints stacks a second vblank wait onto the thread and starves
    // the emulator's own present cadence. Windowed flip-model presents are
    // composed by DWM at vsync either way, so 0 does not tear.
    params.presentSyncInterval      = 0;

    // Casso app icon so the dialog isn't generic in alt-tab / the taskbar.
    // LR_SHARED hands back a process-cached handle -- no DestroyIcon needed.
    params.appIconBig   = (HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO),
                                              IMAGE_ICON, GetSystemMetrics (SM_CXICON),
                                              GetSystemMetrics (SM_CYICON),
                                              LR_DEFAULTCOLOR | LR_SHARED);
    params.appIconSmall = (HICON) LoadImageW (hInstance, MAKEINTRESOURCEW (IDI_CASSO),
                                              IMAGE_ICON, GetSystemMetrics (SM_CXSMICON),
                                              GetSystemMetrics (SM_CYSMICON),
                                              LR_DEFAULTCOLOR | LR_SHARED);

    // Composited (per-pixel alpha) so the live-preview compositor can punch a
    // see-through hole to the running emulator behind the sheet (#8). The
    // compose hook below drives it: inactive -> panel drawn sharp + opaque
    // (indistinguishable from a plain window); an active Display drag -> blur +
    // dim the panel and reveal the emulator through the overlap region.
    params.composited               = true;

    // Centered on the emulator window rather than wherever the OS would drop
    // it -- which for a WS_POPUP window is the top-left corner of the primary
    // monitor -- and clamped to the emulator's monitor, so it never splits
    // across two screens or wanders onto another one.
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = DxuiWindow::Create (params);   // fires OnBuildPages + base OnCreate
    CHRA (hr);

    // Opened as tall and wide as the content wants, up to the work area, so a
    // page scrolls only when the monitor is too small for it. A size the user
    // chose is kept for the rest of this visit only.
    GetSizer().ResizeToMaxSize (MaxSizeMode::Fit);
    m_openedSizeDip = GetSizeDip();

    SetTheme (&emuShell.GetChrome().GetTheme());

    // Stand up the live-preview post-process and install it as the window's
    // compose hook. The base renders the content tree (panel + caption +
    // color-picker overlay) to an offscreen texture and hands it here; the
    // compositor blurs / reveals / composes onto the back buffer. The device is
    // borrowed from the window's DxuiHwndSource (non-owning); m_compositor
    // releases its own D3D resources in the sheet dtor while it is still alive.
    if (GetPopupHost() != nullptr)
    {
        hr = m_compositor.Initialize (GetPopupHost()->GetDevice(), GetPopupHost()->GetContext());
        CHRA (hr);
        GetPopupHost()->SetComposeHook (
            [this] (ID3D11ShaderResourceView * contentSrv,
                    ID3D11RenderTargetView   * backBufferRtv,
                    int widthPx, int heightPx)
            {
                m_compositor.Compose (contentSrv, backBufferRtv, widthPx, heightPx);

                // After Compose, and not from an after-paint hook: a window
                // that composes never runs one. The finished 2D frame is on
                // the back buffer now, which is what the scene draws over.
                m_themeScene.Render (backBufferRtv, widthPx, heightPx);
            });
    }

    // The Storage tab is dynamic (#84): it exists only while the staged config
    // has an enabled Disk ][ controller or a cassette port. Its page
    // index is needed for the toggle.
    m_diskPageIndex   = IndexOfPage (m_diskPage);
    m_slotsPageIndex  = IndexOfPage (m_slotsPage);
    m_portsPageIndex = IndexOfPage (m_portsPage);

    // The Network tab likewise exists only while the staged config has the
    // Uthernet II turned on.

    // Wire the pages against a fresh SettingsPanelState + machine/theme
    // catalog (the same objects the legacy SettingsPanel owns).
    m_catalog.Bind (&emuShell, &ucs, &prefs, &fs, &themes, &m_state,
                    m_hardwarePage, m_themePage);
    m_stages.Bind (&m_state, &m_catalog);
    // The chrome-theme hook fires on Apply now, on OK, and on the Cancel
    // that puts the baseline theme back. The sheet repaints in the new
    // palette, and the Display page adopts the new theme's CRT defaults --
    // a theme's crtDefaults are defaults, so they arrive with the theme
    // rather than waiting for a relaunch.
    m_apply.Bind (&m_state, &ucs, &prefs, &fs, &emuShell,
                  [this] ()
                  {
                      SetTheme (&m_emuShell->GetChrome().GetTheme());
                      m_crt.AdoptThemeDefaults();
                  },
                  &m_catalog,
                  &m_stages);
    m_apply.SetOnRestoreRunningSounds ([this] (const SettingsUiPrefs & runningPrefs)
    {
        m_audition.PushPrefs (runningPrefs);
    });
    m_hardwarePage->SetState (&m_state);
    m_diskPage->SetState     (&m_state);
    m_displayPage->SetState  (&m_state);

    runningId   = TextEncoding::WideToNarrow (emuShell.GetCurrentMachineName());
    runningName = TextEncoding::NarrowToWide (emuShell.GetMachine().GetConfig().name);
    changes     = emuShell.GetRunningCardChanges();

    m_hardwarePage->SetRunningCardChanges (runningId, runningName, changes);
    m_slotsPage->SetRunningCardChanges    (runningId, runningName, changes);

    m_networkPage->SetFirewall (&emuShell.GetFirewall(), [&emuShell] () { return emuShell.GetGuestInboundPorts(); });
    m_networkPage->SetListenProblem ([this, &emuShell] ()
    {
        return m_stages.IsRunningPicked() ? emuShell.GetNetworkCard().GetListenProblem() : std::wstring();
    });
    m_networkPage->SetOnFocusRequest ([this] (IDxuiControl * control) { FocusControl (control); });
    m_networkPage->SetOnLayoutChanged ([this] () { RefreshFocusOrder (m_networkPage); });

    // Disk page play (>) buttons audition the drive sounds live.
    m_diskPage->SetOnTestSound ([this] (int drive, int kind, bool centered)
    {
        m_audition.Audition (drive, kind, centered);
    });

    // Staged picks: the machine + theme selectors defer their real apply to
    // OK (CommitApply) so Cancel leaves the running machine / chrome as found.
    m_hardwarePage->SetOnMachineSelected ([this] (const std::string & name)
    {
        if (!name.empty()) { OnMachinePicked (name); }
    });
    m_themePage->SetOnThemeSelected ([this] (const std::string & name)
    {
        if (!name.empty()) { m_apply.StagePendingTheme (name); }
    });
    // FR-132: "Apply now" reskins the real chrome immediately (still staged
    // for OK; a later Cancel reverts to the theme active at open).
    m_themePage->SetOnApplyThemeNow ([this] ()
    {
        m_apply.ApplyThemeLive (m_themePage->GetSelectedThemeId());
    });

    // The CRT monitor and auto-hide checkboxes are staged like the theme pick:
    // OK applies and persists them, and Cancel discards them. The page's mock
    // window previews the CRT checkbox in the meantime.
    m_themePage->SetCrtMonitorChecked (prefs.crtMonitor);
    m_themePage->SetOnCrtMonitorToggled ([this] (bool enabled)
    {
        m_apply.StageCrtMonitor (enabled);
    });

    m_themePage->SetAutoHideDrivesChecked (prefs.autoHideDrives);
    m_themePage->SetOnAutoHideDrivesToggled ([this] (bool enabled)
    {
        m_apply.StageAutoHideDrives (enabled);
    });

    m_themePage->SetSwitchBarChecked (prefs.showSwitchBar);
    m_themePage->SetOnSwitchBarToggled ([this] (bool shown)
    {
        m_apply.StageSwitchBar (shown);
    });

    // The General page: every control is live and persisted on the click, so
    // Cancel has nothing to revert.
    m_generalPage->SetAutoUpdateChecked (prefs.autoUpdateCheck);
    RefreshDownloadOffers();
    m_generalPage->SetAutoStateChecked  (prefs.autoSaveMachineState);
    RefreshUpdateStatus();

    m_generalPage->SetOnAutoUpdateToggled ([this] (bool enabled)
    {
        m_emuShell->GetUpdater().SetAutoUpdateCheck (enabled);
    });
    m_generalPage->SetOnAudioOfferToggled ([this] (bool checked)
    {
        m_emuShell->GetSettings().SetAudioDownloadConsent (GeneralPageModel::MakeConsentFromChecked (checked));
    });
    m_generalPage->SetOnRomOfferToggled ([this] (bool checked)
    {
        m_emuShell->GetSettings().SetRomRefreshConsent (GeneralPageModel::MakeConsentFromChecked (checked));
    });
    m_generalPage->SetOnAutoStateToggled ([this] (bool enabled)
    {
        m_emuShell->GetSettings().SetAutoSaveMachineState (enabled);
    });
    m_generalPage->SetOnCheckNow ([this] ()
    {
        m_emuShell->GetUpdater().CheckForUpdatesNow();
    });
    m_generalPage->SetOnCheckDownloads ([this] ()
    {
        m_emuShell->GetSettings().CheckForDownloads();
    });
    m_generalPage->SetOnStopSkipping ([this] ()
    {
        m_emuShell->GetUpdater().StopSkippingVersion();
    });
    m_generalPage->SetFolderPath   (ShellSettings::GetSettingsFolder());
    m_generalPage->SetOnOpenFolder ([this] ()
    {
        m_emuShell->GetSettings().OpenSettingsFolder();
    });

    // Scene antialiasing rides the same live-and-persist channel: the cost is
    // what the user is judging, so they need to see it change while they drag.
    m_themePage->SetAntiAliasingSamples (prefs.sceneAntiAliasing);
    m_themePage->SetOnAntiAliasingChanged ([this] (int samples)
    {
        m_emuShell->m_scene->SetSceneAntiAliasing (samples);
    });

    // Live preview (#8): dragging / keyboard-editing a Display control blurs +
    // dims the sheet and reveals the running emulator through the overlap
    // region so the CRT edit is visible. Mouse gives a clean start/end; a
    // keyboard edit fires start only, so the preview controller's idle timeout
    // (advanced from OnDialogTick) ends it a moment after the last keystroke.
    // controlId (a kControl* id) drives the sharp focus region over the blur.
    m_displayPage->SetOnPreview ([this] (int controlId, bool start, bool keyboardMode)
    {
        if (start)
        {
            m_previewFocusId = controlId;
            m_preview.StartPreview (SettingsPreviewController::Focus::BrightnessSlider, keyboardMode);
            m_previewActive  = true;
            RaiseOwnerBehindSheet();   // the reveal must find the emulator, not a stranger
        }
        else
        {
            m_preview.EndPreview();
            m_previewActive  = false;
            m_previewFocusId = -1;
        }

        UpdatePreviewCompose();   // reflect the new state on the next composed frame
    });

    // Per-monitor CRT plumbing for the Display page. Bind funnels the slider /
    // toggle / monitor / restore-defaults edits into the override map, one
    // field per edit, so the shader picks them up next frame;
    // ReseedFromActiveMode (after the Rebuild below) seeds the widgets from
    // the active mode so the sliders show real values instead of sitting
    // zeroed at the left.
    m_crt.Bind (&prefs, &themes, &m_state, m_displayPage, &emuShell);
    m_crt.WireDisplayPageCallbacks();

    // "Restore defaults" reverts the CRT block AND the Color-monitor text
    // color; both live in the bridge's own restore handler (installed by
    // WireDisplayPageCallbacks above) so the single handler stays authoritative
    // -- an earlier attempt to re-wire it here was silently superseded.

    // Text color (#8): a mode change (White / Green / Amber / Custom) applies
    // live and stages the pref; committing to Custom opens the HSV picker,
    // hosted as this window's modal overlay. Cancel of the whole sheet still
    // reverts the text-color choice to baseline via the apply controller.
    m_displayPage->SetOnTextColorChange ([this] (int idx)
    {
        if (m_prefs != nullptr)
        {
            m_prefs->colorMonitorTextMode = (ColorMonitorTextMode) idx;
            if (m_emuShell != nullptr)
            {
                m_emuShell->GetRenderer().SetColorMonitorTextArgbLive (
                    ColorUtil::ResolveColorMonitorTextArgb (m_prefs->colorMonitorTextMode,
                                                            m_prefs->colorMonitorTextCustomArgb));
            }
        }
    });
    m_displayPage->SetOnTextColorCommit ([this] (int idx)
    {
        if (m_prefs != nullptr && (ColorMonitorTextMode) idx == ColorMonitorTextMode::Custom)
        {
            m_colorPicker.SetHwnd (GetHwnd());
            m_colorPicker.Open (m_prefs->colorMonitorTextCustomArgb);
            Invalidate();
        }
    });
    m_colorPicker.SetOnChange ([this] (uint32_t argb)
    {
        if (m_prefs != nullptr)
        {
            m_prefs->colorMonitorTextCustomArgb = argb;
            m_prefs->colorMonitorTextMode       = ColorMonitorTextMode::Custom;
            m_displayPage->SetTextColor (ColorMonitorTextMode::Custom, argb);
            if (m_emuShell != nullptr)
            {
                m_emuShell->GetRenderer().SetColorMonitorTextArgbLive (argb);
            }
        }
    });
    m_colorPicker.SetOnClose ([this] (bool /*accepted*/, uint32_t argb)
    {
        if (m_prefs != nullptr)
        {
            m_prefs->colorMonitorTextCustomArgb = argb;
            m_displayPage->SetTextColor (ColorMonitorTextMode::Custom, argb);
            if (m_emuShell != nullptr)
            {
                m_emuShell->GetRenderer().SetColorMonitorTextArgbLive (argb);
            }
        }

        Invalidate();
    });

    // Live framebuffer + mounted-path sources for the Theme preview. The page
    // paints inside chrome composition after the current frame is uploaded, so
    // the CPU-side buffer is always one frame fresh.
    m_themePage->SetFramebufferSource ([this] (int & outW, int & outH) -> const uint32_t *
    {
        outW = ChromeMetrics::kFramebufferWidthPx;
        outH = ChromeMetrics::kFramebufferHeightPx;
        return m_emuShell->GetRenderer().GetUiFramebufferPixels();
    });
    m_themePage->SetMountedPathSource ([this] (int driveIndex) -> std::wstring
    {
        return m_emuShell->GetDisks().GetMountedImagePath (driveIndex);
    });
    m_themePage->SetWriteProtectSource ([this] (int driveIndex) -> WriteProtectInfo
    {
        return m_emuShell->GetDisks().GetDriveWriteProtect (driveIndex);
    });
    m_themePage->SetDriveActivitySource ([this] (int driveIndex, DriveWidgetState & outState)
    {
        m_emuShell->GetDisks().SampleDriveActivity (driveIndex, outState);
    });
    // Drive the preview's disk presence off the STAGED config so toggling the
    // Disk ][ controller on the Machine tab updates the preview immediately --
    // dropping the drive widgets + collapsing the drive bar (#84 Phase C/D),
    // matching what OK will realise into the live chrome.
    m_themePage->SetHasDiskSource ([this] () -> bool
    {
        bool  isDisk3 = m_emuShell != nullptr && m_emuShell->GetDisks().GetFloppyModel() == DeskDriveModel::Disk3;



        // An Apple /// has its drives without a Disk ][ controller.
        return isDisk3 || m_state.HasDiskIIController();
    });

    // Route each page's dropdown menus through the host popup pool so they
    // escape the client clip (FR-054 / FR-061).
    m_hardwarePage->SetPopupHost (GetPopupHost());
    m_slotsPage->SetPopupHost    (GetPopupHost());
    m_diskPage->SetPopupHost     (GetPopupHost());
    m_themePage->SetPopupHost    (GetPopupHost());
    m_displayPage->SetPopupHost  (GetPopupHost());
    m_printingPage->SetPopupHost (GetPopupHost());
    m_portsPage->SetPopupHost (GetPopupHost());
    m_shotsPage->SetPopupHost    (GetPopupHost());
    m_controllersPage->SetPopupHost (GetPopupHost());

    // Controllers page: a copy of what the service holds, edited on the page
    // and committed or reverted through the apply controller. The service
    // reads whichever controller the page shows, so it can be assigned and
    // calibrated without being the selected one.
    {
        ControllerInputService *  service = m_emuShell->GetInput().GetControllerService();

        if (service != nullptr)
        {
            ControllerInputService::Snapshot  snapshot = service->GetSnapshot();

            // The page opens on the machine's selected controller, with every
            // controller's own active profile.
            m_controllersState.SetJoyportAvailable (snapshot.hasJoyport, snapshot.hasPlayerPorts);
            m_controllersState.Load (snapshot.devices,
                                     service->GetModelSettings(),
                                     service->GetCalibrations(),
                                     !m_emuShell->MachineHasCaseSwitches(),
                                     snapshot.activeProfiles,
                                     snapshot.slots[0].holder);

            for (ProfileMode mode : { ProfileMode::Joystick, ProfileMode::Paddle, ProfileMode::Joyport })
            {
                m_controllersState.SetActiveProfiles (mode, service->GetActiveProfiles (mode));
            }

            m_controllersState.SetMachineName (std::wstring (m_emuShell->GetMachine().GetConfig().name.begin(),
                                                             m_emuShell->GetMachine().GetConfig().name.end()));

            // The players and the machine's axis budget. Unlike the mappings,
            // these are not copies the page edits and OK commits: a pick on
            // the page goes through the same path as a pick from the command
            // bar's picker, so it applies and is saved as it is made, and the
            // page is handed the players as the service then plays them.
            m_controllersState.SetPlayers (snapshot.entries, snapshot.slots, snapshot.axisCount);

            m_controllersState.SetOnPlayerPicked ([this, service] (size_t player, const PlayerEntry & entry)
            {
                ControllerInputService::Snapshot  current;



                m_emuShell->GetInput().GetControllers().PickPlayer (player, entry);

                current = service->GetSnapshot();
                m_controllersState.SetPlayers (current.entries, current.slots, current.axisCount);
            });

            m_controllersState.SetOnPlayerModeSet ([this, service] (size_t player, PlayerMode mode)
            {
                ControllerInputService::Snapshot  current;



                m_emuShell->GetInput().GetControllers().SetPlayerMode (player, mode);

                current = service->GetSnapshot();
                m_controllersState.SetPlayers (current.entries, current.slots, current.axisCount);
            });

            m_controllersPage->SetSampleSource ([service] (const ControllerUnitKey & unit)
            {
                return service->GetInspectedSample (unit);
            });

            m_controllersPage->SetHistorySource ([service] (const ControllerUnitKey & unit)
            {
                return service->TakeInspectedSamples (unit);
            });

            m_controllersPage->SetAnimationsEnabled (DxuiSystemSettings::Instance().AreAnimationsEnabled());

            m_controllersPage->SetOnInspect ([service] (const std::optional<ControllerUnitKey> & unit)
            {
                service->SetInspectedUnit (unit);
            });

        }

        m_controllersPage->SetState (&m_controllersState);
        m_controllersPage->GetProfileDialog().SetHwnd (GetHwnd());

        // Rows added or removed on the page change what Tab reaches.
        m_controllersPage->SetOnLayoutChanged ([this] ()
        {
            RefreshFocusOrder (m_controllersPage);
            Invalidate();
        });

        m_apply.BindControllers (&m_controllersState, service);

        // Save on the profile-switch prompt commits through the same prefs
        // and service the sheet's OK does.
        m_controllersPage->SetOnCommitProfile ([this] (const std::map<std::string, ControllerModelSettings> & models,
                                                       const std::map<std::string, ControllerCalibration>   & calibrations)
        {
            return m_apply.CommitControllerSettings (models, calibrations);
        });

        // Laid out again now that the page HAS the machine's mode, not the
        // default it was built with. The page outlives one opening of the
        // sheet, so a second opening starts from the layout the first left
        // behind: a machine already in multiplayer would open showing no
        // player slots, and the per-tick sync below never corrects it,
        // because by then the page's mode and the service's agree.
        m_controllersPage->Relayout();

        // The page opened on the single-player selection; in multiplayer the
        // controller worth editing is player one's.
        m_controllersPage->FollowPlayerOne();
    }

    // Printing page: bind global prefs (resolution + dot style). Edits persist
    // / revert through the apply controller (SnapshotBaselines captures the
    // printing prefs too). The printer's connector is staged machine state.
    m_printingPage->SetPrefs (&prefs);
    m_printingPage->SetState (&m_state);
    m_printingPage->SetOnOpen ([this] (const PrinterConnection & connection) { OpenPrinterConnector (connection); });

    m_slotsPage->SetOnAnimate    ([this] () { UpdateTickInterval(); });
    m_slotsPage->SetOnLayoutChanged ([this] () { RefreshFocusOrder (m_slotsPage); });
    m_slotsPage->SetOnFocusRequest  ([this] (IDxuiControl * control) { FocusControl (control); });
    m_slotsPage->SetOnCardChosen ([this] (const std::string & device) { m_pendingCardDevice = device; });

    // Serial card page: the staged slot entry, the firmware's status, the
    // shell's download, and the file pickers.
    m_slotsPage->SetState           (&m_state);
    m_serialPage->SetOnDownload ([this] ()
    {
        bool  downloaded = DownloadSerialFirmware (L"The Super Serial Card firmware is not installed. "
                                                   L"Click Download to fetch it, or Cancel to close this window.");

        IGNORE_RETURN_VALUE (downloaded, false);
    });
    // The listen problem is the running machine's, so it is empty while
    // another machine is picked.
    m_serialPage->SetListenProblem ([this, &emuShell] ()
    {
        return m_stages.IsRunningPicked() ? emuShell.GetNetworkCard().GetSerialListenProblem() : std::wstring();
    });
    m_serialPage->SetOnBrowse      ([this] (bool forOutput, std::string & inOutPath) { return BrowseSerialFile (forOutput, inOutPath); });
    m_serialPage->SetSerialPorts   (&m_emuShell->GetHostSerialPorts());
    m_serialPage->SetAdapters      (&Win32NetworkAdapters::List);

    // Ports page, on a //c: the same pickers and the PC's COM ports.
    m_portsPage->SetState       (&m_state);
    m_portsPage->SetOnBrowse    ([this] (bool forOutput, std::string & inOutPath) { return BrowseSerialFile (forOutput, inOutPath); });
    m_portsPage->SetSerialPorts (&m_emuShell->GetHostSerialPorts());
    m_portsPage->SetAdapters    (&Win32NetworkAdapters::List);
    m_portsPage->SetOnLayoutChanged ([this] () { RefreshFocusOrder (m_portsPage); });
    m_portsPage->SetOnFocusRequest  ([this] (IDxuiControl * control) { FocusControl (control); });

    m_hardwarePage->SetOnLayoutChanged ([this] () { RefreshFocusOrder (m_hardwarePage); });

    m_shotsPage->SetDefaultFolder (ScreenshotCapture::DefaultFolder().wstring());
    m_shotsPage->SetPrefs (&prefs);

    //  Both actions open shell UI, which a settings page cannot do for
    //  itself. The page owns the setting; the sheet owns the window that a
    //  modal has to be parented to.
    m_shotsPage->SetOnBrowseFolder ([this, &prefs] ()
    {
        fs::path   picked;

        if (ScreenshotCapture::BrowseForFolder (m_emuShell->GetHostDialogs(), GetHwnd(), picked))
        {
            prefs.screenshotFolder = picked.string();
            m_shotsPage->Rebuild();
            m_shotsPage->MarkDirty();
        }
    });

    m_shotsPage->SetOnOpenFolder ([&prefs] ()
    {
        ScreenshotCapture::RevealFolder (prefs.screenshotFolder);
    });

    // Pull the running machine + discovered themes into the pages.
    hr = m_stages.Open (runningId);
    IGNORE_RETURN_VALUE (hr, S_OK);
    m_serialPage->SetFirmwareStatus (GetSerialFirmwareStatus(), IsSerialFirmwareMissing());
    m_catalog.PopulateMachineList();
    m_catalog.PopulateThemeList();

    // Seed the Disk tab's presence from the loaded config before the first
    // Layout so the tab strip is correct on the very first paint.
    UpdateDiskTabVisibility();
    UpdateSlotsTabVisibility();
    UpdateSerialTabVisibility();
    UpdatePortsTabVisibility();

    // Show the window BEFORE the final Rebuild: the first valid layout only
    // happens once the window is shown (WM_SIZE against the real client size),
    // and HardwarePage's tree view (plus any content that flows its rows at
    // Rebuild time) needs real bounds to flow into, else it collapses to the
    // top-left. ShowModelessDialog re-shows harmlessly below.
    //
    // The Slots page is filled first and the sheet fit again while hidden,
    // since its list of cards sets the sheet's width: fit before it is
    // filled, the sheet would open narrow and widen once shown.
    m_slotsPage->Rebuild();
    GetSizer().ResizeToMaxSize (MaxSizeMode::Fit);
    m_openedSizeDip = GetSizeDip();

    Show();
    RebuildMachinePages();
    RefreshTitle();

    // Capture the CRT / color / theme baseline so OnCancel can revert any
    // live-preview edits, plus the drive-audio baseline so OnCancel can undo a
    // play-button audition that pushed dialed values live to the engine.
    m_apply.SnapshotBaselines();
    m_audition.SnapshotBaseline (m_state.GetPrefs());

    // Modeless: show + return immediately. The emulator keeps running behind
    // the sheet; the host loop pumps ProcessDialogMessage and destroys us via
    // the SetOnDialogEnd callback the caller installed.
    ShowModelessDialog (IDOK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowControllersPage
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::ShowControllersPage()
{
    bool  isSynced = TrySyncControllersPlayers();



    if (isSynced)
    {
        m_controllersPage->FollowPlayerOne();
    }

    ActivateControllersPage();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowDisplayPage
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::ShowDisplayPage()
{
    int  index = IndexOfPage (m_displayPage);



    if (index >= 0)
    {
        SetActivePage (index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshDownloadOffers
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::RefreshDownloadOffers()
{
    const GlobalUserPrefs  & prefs = m_emuShell->GetSettings().GetPrefs();



    if (m_generalPage == nullptr)
    {
        return;
    }

    m_generalPage->SetAudioOfferChecked (GeneralPageModel::IsOfferChecked (prefs.audioDownloadConsent));
    m_generalPage->SetRomOfferChecked   (GeneralPageModel::IsOfferChecked (prefs.romRefreshConsent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshUpdateStatus
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::RefreshUpdateStatus()
{
    const GlobalUserPrefs  & prefs = m_emuShell->GetSettings().GetPrefs();
    std::wstring             skipped;



    if (m_generalPage == nullptr)
    {
        return;
    }

    if (!prefs.skippedVersion.empty())
    {
        skipped = GeneralPageModel::MakeSkippedText (prefs.skippedVersion);
    }

    m_generalPage->SetLastCheckedText (GeneralPageModel::MakeLastCheckedTextNow (prefs.lastUpdateCheckUtc));
    m_generalPage->SetSkippedText     (skipped);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartNewControllerProfile
//
//  New... from a player's profile section in the picker: the Controllers
//  page, on that player's controller rather than player one's, with the New
//  profile dialog up for it.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::StartNewControllerProfile (const ControllerUnitKey & unit)
{
    bool  isSynced = TrySyncControllersPlayers();



    ActivateControllersPage();

    if (isSynced)
    {
        m_controllersPage->StartNewProfile (unit);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrySyncControllersPlayers
//
//  The picker's Controller settings... and New... land on the Controllers
//  page, so a sheet that was already open would otherwise go on showing the
//  players as they stood when it opened. False with no page or no service.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::TrySyncControllersPlayers()
{
    ControllerInputService::Snapshot  snapshot;



    if (m_emuShell == nullptr || m_emuShell->GetInput().GetControllerService() == nullptr || m_controllersPage == nullptr)
    {
        return false;
    }

    snapshot = m_emuShell->GetInput().GetControllerService()->GetSnapshot();

    // Laid out again rather than merely re-synced: the section is not a value
    // on the page, it is rows that come and go, and every row below it moves
    // with them.
    m_controllersState.SetPlayers (snapshot.entries, snapshot.slots, snapshot.axisCount);
    m_controllersPage->Relayout();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActivateControllersPage
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::ActivateControllersPage()
{
    int  index = IndexOfPage (m_controllersPage);



    if (index >= 0)
    {
        SetActivePage (index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnOk
//
//  Commit hook from DxuiPropertySheet's button row. OnOk runs the apply
//  controller's full commit pipeline then closes (return S_OK). A card or slot
//  change power-cycles the machine, so its automatic state is deleted first.
//  With an error in a serial connector's options, nothing is applied and the
//  sheet stays open at the error.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsSheet::OnOk()
{
    HRESULT  hr       = S_OK;
    bool     hasError = TryFocusSerialError();



    BAIL_OUT_IF (hasError, HRESULT_FROM_WIN32 (ERROR_CANCELLED));

    SyncRunningMachine();

    if (m_emuShell != nullptr && m_apply.WillPowerCycle())
    {
        m_emuShell->DeleteAutoState();
    }

    m_apply.CommitApply();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCancel
//
//  Rolls back live-preview CRT edits and an "Apply now" theme, then the base
//  closes with IDCANCEL.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnCancel()
{
    m_apply.Cancel (m_preview);
    m_audition.RevertIfDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryStoreResizedSize
//
//  Only a size the user changed is remembered. One the sheet merely opened
//  at -- the design size fitted to a small screen, say -- would otherwise
//  pin it there on every larger screen after.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::TryStoreResizedSize()
{
    if (m_prefs == nullptr || !IsUserResized())
    {
        return false;
    }

    return SettingsSheetSize::TryStoreSizeDip (*m_prefs, GetSizeDip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsUserResized
//
//  The sheet is not at the size it opened at or last grew to, so the user
//  dragged it there.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::IsUserResized() const
{
    SIZE  sizeDip = GetSizeDip();



    return sizeDip.cx != m_openedSizeDip.cx || sizeDip.cy != m_openedSizeDip.cy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GrowToContent
//
//  A page whose content grew after the sheet opened -- the Controllers page
//  gaining a controller's settings, say -- would otherwise scroll in a sheet
//  with room to grow. The sheet grows to fit, within the work area, unless
//  the user has resized it this visit. It does not shrink when the content
//  does, so it stays put while the content comes and goes. A page's minimum
//  width applies even after a resize, so nothing on it is cut short.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::GrowToContent()
{
    GetSizer().GrowToMinSize();

    if (IsUserResized())
    {
        return;
    }

    GetSizer().ResizeToMaxSize (MaxSizeMode::Grow);
    m_openedSizeDip = GetSizeDip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSizeDip
//
//  The window's size in DIPs at its current DPI, or zero before it exists.
//
////////////////////////////////////////////////////////////////////////////////

SIZE SettingsSheet::GetSizeDip() const
{
    HRESULT  hr     = S_OK;
    HWND     hwnd   = GetHwnd();
    RECT     rect   = {};
    SIZE     result = {};
    BOOL     gotIt  = FALSE;



    CBRA (hwnd != nullptr);

    gotIt = GetWindowRect (hwnd, &rect);
    CWRA (gotIt);

    result = SettingsSheetSize::PxToDip (SIZE { rect.right - rect.left, rect.bottom - rect.top }, GetDpi());

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDialogTick / RefreshOkLabel
//
//  The pending power cycle or switch can change from either the Machine dropdown or a Hardware
//  edit; re-evaluating each dialog tick keeps the OK label current without
//  wiring every hardware control. SetOkText is a cheap no-op repaint when the
//  label is unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnDialogTick()
{
    SyncRunningMachine();
    RefreshOkLabel();
    RefreshTitle();
    UpdateRestartNotice();
    m_hardwarePage->SetEditedMachines (m_stages.GetEditedMachines());
    UpdateDiskTabVisibility();
    UpdateSlotsTabVisibility();
    UpdateSerialTabVisibility();
    UpdatePortsTabVisibility();
    m_sparkle.Update();
    UpdateTickInterval();
    OfferCardFirmware();
    FollowInterlaceSwitch();

    // The Machine tab's tree, a machine switch and Cancel all change the
    // staged card behind the Network page, and the connectors the printer
    // can be attached to.
    if (m_networkPage != nullptr)
    {
        m_networkPage->Sync();
    m_serialPage->SyncListenProblem();
    }

    if (m_printingPage != nullptr)
    {
        m_printingPage->Sync();
    }

    // Controllers that came or went while the sheet is open, then the
    // Controllers page's reading of the one it shows.
    if (m_controllersPage != nullptr && m_emuShell != nullptr && m_emuShell->GetInput().GetControllerService() != nullptr)
    {
        ControllerInputService::Snapshot  snapshot = m_emuShell->GetInput().GetControllerService()->GetSnapshot();

        m_controllersState.UpdateDevices (snapshot.devices);

        // The players can change from the picker while the sheet is open, and
        // a player's controller coming or going moves the page between the
        // two-player and single-player settings the same way it moves the
        // picker. Without this the page would go on showing the players it
        // opened with until the sheet was closed and opened again.
        if (m_controllersState.GetPlayerEntries() != snapshot.entries ||
            m_controllersState.GetPlayerSlots()   != snapshot.slots   ||
            m_controllersState.GetAxisCount()     != snapshot.axisCount)
        {
            m_controllersState.SetPlayers (snapshot.entries, snapshot.slots, snapshot.axisCount);

            // The section comes and goes with the mode, which moves every row
            // below it, so the page is laid out again rather than merely
            // re-synced; its layout-changed hook rebuilds the tab order.
            m_controllersPage->Relayout();
        }

        m_controllersPage->Poll();
    }

    // Advance the preview state machine so a keyboard-driven preview idles out;
    // a mouse drag ends explicitly in OnPreview. Either way UpdatePreviewCompose
    // re-drives the compositor each tick so a live drag keeps recomposing (the
    // emulator behind the reveal is animating) and the panel snaps back to sharp
    // the moment the preview ends.
    m_preview.Tick ((int64_t) GetTickCount64());
    if (m_previewActive && !m_preview.IsActive())
    {
        m_previewActive  = false;
        m_previewFocusId = -1;
    }

    UpdatePreviewCompose();
    GrowToContent();

    // The pages' controls get the tick too. Nothing else ticks them, and a
    // timed control -- an info tip's tooltip, which opens only once its
    // dwell has passed -- would otherwise never advance.
    DxuiPanel::Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateTickInterval
//
//  While the Controllers page is shown the sheet ticks at its live rate, so
//  the stick and the lights follow the controller at display rate; on any
//  other page it drops back to the default, and the page stops reading.
//  The Serial card tab's sparkle ticks at frame rate during each sweep.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdateTickInterval()
{
    UINT  wanted = kDefaultDialogTickMs;



    if (m_controllersPage != nullptr && m_controllersPage->GetPollIntervalMs() > 0)
    {
        wanted = m_controllersPage->GetPollIntervalMs();
    }

    if (m_sparkle.IsAnySweeping() || (m_slotsPage != nullptr && m_slotsPage->IsAnimating()))
    {
        wanted = std::min (wanted, SettingsTabSparkle::kTickMs);
    }

    if (wanted != m_tickMs)
    {
        m_tickMs = wanted;
        SetDialogTickIntervalMs (m_tickMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdatePreviewCompose
//
//  Push this frame's transparency state into the compositor: whether a Display
//  preview is live, the emulator-overlap rect (see-through hole), and the
//  focused-control rect (kept sharp over the blur). While active, invalidate so
//  the window recomposes every tick and the revealed, running emulator animates.
//  All rects are in the sheet's client pixels, matching the compose viewport.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdatePreviewCompose()
{
    RECT  emuOverlapClient = {};
    RECT  focusClient      = {};
    HWND  hwnd             = nullptr;



    if (!m_compositor.IsInitialized())
    {
        return;
    }

    hwnd = GetHwnd();

    if (m_previewActive && hwnd != nullptr)
    {
        // Emulator content (screen) intersect this window (screen), expressed in
        // client pixels. No overlap => empty rect => blur + dim only (still
        // focuses attention on the control), no see-through zone.
        RECT  winRect   = {};
        RECT  emuScreen = (m_emuShell != nullptr) ? m_emuShell->GetWindow().GetEmulatorContentScreenRect() : RECT{};
        RECT  inter     = {};
        if (GetWindowRect (hwnd, &winRect) && IntersectRect (&inter, &winRect, &emuScreen))
        {
            POINT  origin = { 0, 0 };
            ClientToScreen (hwnd, &origin);
            emuOverlapClient = RECT{ inter.left  - origin.x, inter.top    - origin.y,
                                     inter.right - origin.x, inter.bottom - origin.y };
        }

        if (m_displayPage != nullptr)
        {
            focusClient = m_displayPage->GetFocusedControlRect (m_previewFocusId);
        }
    }

    m_compositor.SetTransparencyState (m_previewActive, emuOverlapClient, focusClient);
    if (m_previewActive)
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RaiseOwnerBehindSheet
//
//  Pin the owner (the emulator main window) DIRECTLY below this sheet in the
//  z-order when a live preview begins. The see-through reveal is an OS-level
//  transparency hole: it shows whatever window sits next below the sheet, and
//  nothing in the owned-window contract keeps that slot for the owner -- an
//  unrelated window the user activated between edits (a terminal, an editor)
//  can occupy it, and the reveal then dutifully shows THAT window, which reads
//  as an opaque gray block where the emulator should be.
//
//  NOACTIVATE so focus stays on the sheet mid-drag; the owner only changes
//  z-position.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::RaiseOwnerBehindSheet()
{
    HWND  sheet = GetHwnd();
    HWND  owner = (sheet != nullptr) ? GetWindow (sheet, GW_OWNER) : nullptr;



    if (owner != nullptr)
    {
        SetWindowPos (owner, sheet, 0, 0, 0, 0,
                      SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshOkLabel
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::RefreshOkLabel()
{
    bool          isSwitch = m_apply.WillMachineChange();
    bool          isCycle  = !isSwitch && m_apply.IsResetRequired();
    std::wstring  want     = SettingsApplyController::GetOkLabel (isSwitch, isCycle);



    if (GetOkText() != want)   // only reflow on an actual change, not every tick
    {
        SetOkText (std::move (want));
        SetOkWidthDip ((isSwitch || isCycle) ? s_kWideOkDip : 0);   // 0 => standard width, == Cancel
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RefreshTitle
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::RefreshTitle()
{
    std::wstring  title = SettingsApplyController::GetSheetTitle (m_hardwarePage->GetSelectedMachineDisplayName(), m_stages.IsRunningPicked());



    if (m_title != title)   // the title is set only on a change, not every tick
    {
        m_title = title;
        SetTitle (m_title);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout / modal-overlay overrides (custom text-color picker, list #8)
//
//  The picker is centered in the same sheet bounds the pages use, painted last
//  of all, and -- while open -- grabs every mouse / key / char event so the
//  page beneath stays inert. Each routed event invalidates so the picker's
//  sliders / hex field / copy flash animate.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiPropertySheet::Layout (boundsPx, scaler);
    m_colorPicker.Layout (boundsPx, scaler);

    // The overlays' text fields need the renderer to place a clicked caret
    // and to drag a selection; without it a click only jumps to the end.
    m_colorPicker.SetTextRenderer (GetTextRenderer());

    if (m_controllersPage != nullptr)
    {
        m_controllersPage->GetProfileDialog().Layout (boundsPx, scaler);
        m_controllersPage->GetProfileDialog().SetTextRenderer (GetTextRenderer());
    }

    if (m_networkPage != nullptr)
    {
        m_networkPage->GetMacInput().SetTextRenderer       (GetTextRenderer());
        m_networkPage->GetHostPortInput().SetTextRenderer  (GetTextRenderer());
        m_networkPage->GetGuestPortInput().SetTextRenderer (GetTextRenderer());
    }

    if (m_serialPage != nullptr)
    {
        m_serialPage->GetAttachment().SetTextRenderer (GetTextRenderer());
    }

    if (m_portsPage != nullptr)
    {
        m_portsPage->GetPort (SerialPortId::Port1).SetTextRenderer (GetTextRenderer());
        m_portsPage->GetPort (SerialPortId::Port2).SetTextRenderer (GetTextRenderer());
    }

    // Restart notice fills the bottom bar from the left edge to just short of
    // the OK / Cancel group (reserve the widest OK, "OK (switch machine)").
    if (m_restartNotice != nullptr)
    {
        int   rowH    = scaler.ToPx (DxuiButtonRow::kRowHeightDip);
        int   edge    = scaler.ToPx (DxuiButtonRow::kEdgePadDip);
        RECT  r;
        int   reserve = scaler.ToPx (DxuiButtonRow::kEdgePadDip + DxuiButtonRow::kButtonWidthDip
                                     + DxuiButtonRow::kGapDip + s_kWideOkDip);   // cancel + gap + widest OK

        r.left   = boundsPx.left   + edge;
        r.top    = boundsPx.bottom - rowH;
        r.right  = boundsPx.right  - reserve;
        r.bottom = boundsPx.bottom;
        if (r.right < r.left) { r.right = r.left; }

        m_restartNotice->SetRect (r);
        m_restartNotice->Layout (m_restartNotice->GetBounds(), scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateRestartNotice
//
//  An amber caption appears whenever committing would power-cycle the
//  machine or switch machines: a staged switch includes the target, and a
//  reset-requiring hardware edit gets a power cycle notice (FR-131). Hidden otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdateRestartNotice()
{
    bool          isSwitch = m_apply.WillMachineChange();
    std::wstring  name     = (isSwitch && m_hardwarePage != nullptr) ? m_hardwarePage->GetSelectedMachineDisplayName() : std::wstring();
    std::wstring  notice   = SettingsApplyController::GetPendingNotice (isSwitch, m_apply.IsResetRequired(), name);



    if (m_restartNotice != nullptr)
    {
        m_restartNotice->SetText    (notice);
        m_restartNotice->SetVisible (!notice.empty());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RebuildMachinePages
//
//  Every page with the picked machine's settings, and the Display
//  sliders seeded from the active mode. The General, Theme, Screenshots,
//  and Controllers pages, and the Printing tab's print settings, don't
//  depend on the machine and are left as they are.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::RebuildMachinePages()
{
    m_hardwarePage->Rebuild();
    m_slotsPage->Rebuild();
    m_diskPage->Rebuild();
    m_serialPage->Rebuild();
    m_portsPage->Rebuild();
    m_displayPage->Rebuild();
    m_networkPage->Rebuild();
    m_printingPage->Sync();
    m_crt.ReseedFromActiveMode();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnMachinePicked
//
//  A pick in the Machine tab's dropdown puts that machine's stage in the
//  state, then the tab strip and every machine page follow it. Focus stays on
//  the dropdown. A machine that can't be loaded is reported, and the
//  dropdown goes back to the machine picked before it. It also goes back
//  when a serial connector has an error, since the text to correct would be
//  lost and OK would save the port staged before it.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnMachinePicked (const std::string & machineId)
{
    HRESULT       hr       = S_OK;
    std::string   previous = m_stages.GetPickedMachine();
    std::wstring  name     = m_hardwarePage->GetSelectedMachineDisplayName();
    std::wstring  message;
    bool          hasError = machineId != previous && TryFocusSerialError();
    bool          isLoaded = false;



    if (hasError)
    {
        m_hardwarePage->SelectMachine (previous);
    }

    BAIL_OUT_IF (hasError, S_OK);

    hr       = m_stages.Pick (machineId);
    isLoaded = SUCCEEDED (hr);

    if (!isLoaded)
    {
        m_hardwarePage->SelectMachine (previous);

        message = std::format (L"The {}'s settings could not be read.", name);
        DxuiMessageBox (GetHwnd(), &m_emuShell->GetChrome().GetTheme(), message.c_str(), L"Settings", MB_OK | MB_ICONWARNING);
    }

    BAIL_OUT_IF (!isLoaded, S_OK);

    m_serialPage->SetFirmwareStatus (GetSerialFirmwareStatus(), IsSerialFirmwareMissing());

    // The picture previews the picked machine's monitor type. Picking the
    // running machine again puts back its drive sounds after an audition of
    // another machine's.
    m_emuShell->GetRenderer().SetColorModeLive ((int) m_state.GetPrefs().colorMode);

    if (m_stages.IsRunningPicked())
    {
        m_audition.PushPrefs (m_stages.GetRunningPrefs());
    }

    ShowPickedMachine();

Error:
    if (!hasError)
    {
        FocusControl (&m_hardwarePage->GetMachineDropdown());
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncRunningMachine
//
//  The id and name are read with the machine's lifetime locked, since the CPU thread
//  switches machines. While a switch is in progress the lock is not
//  available, and the next tick reads them.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::SyncRunningMachine()
{
    HRESULT                         hr        = S_OK;
    std::string                     runningId;
    std::wstring                    runningName;
    std::vector<MachineCardChange>  changes;
    bool                            isChanged = false;



    if (m_emuShell == nullptr)
    {
        return;
    }

    {
        std::shared_lock<std::shared_mutex>  lifetime (m_emuShell->GetMachine().GetLifetimeLock(), std::try_to_lock);

        if (lifetime.owns_lock())
        {
            runningId   = TextEncoding::WideToNarrow (m_emuShell->GetCurrentMachineName());
            runningName = TextEncoding::NarrowToWide (m_emuShell->GetMachine().GetConfig().name);
            isChanged   = runningId != m_stages.GetRunningMachine();
        }
    }

    if (!isChanged)
    {
        return;
    }

    hr = m_stages.SetRunningMachine (runningId);
    IGNORE_RETURN_VALUE (hr, S_OK);

    // Cancel restores the new machine's monitor type and drive sounds.
    m_apply.SetBaselineColorMode ((int) m_stages.GetRunningSavedPrefs().colorMode);
    m_audition.SnapshotBaseline  (m_stages.GetRunningSavedPrefs());

    changes = m_emuShell->GetRunningCardChanges();
    m_hardwarePage->SetRunningCardChanges (runningId, runningName, changes);
    m_slotsPage->SetRunningCardChanges    (runningId, runningName, changes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryFocusSerialError
//
//  The page is opened before the focus moves, since opening a page moves the
//  focus to its first control.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::TryFocusSerialError()
{
    bool  isPort = m_portsPageIndex >= 0 && m_state.HasBuiltInSerialPorts() && m_portsPage->HasError();
    bool  isCard = !isPort && m_slotsPageIndex >= 0 && m_slotsPage->HasSerialError();



    if (isPort)
    {
        SetActivePage (m_portsPageIndex);
        m_portsPage->FocusError();
    }
    else if (isCard)
    {
        SetActivePage (m_slotsPageIndex);
        m_slotsPage->FocusSerialError();
    }

    return isPort || isCard;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowPickedMachine
//
//  The tab strip, every machine page, the OK button, and the title, in one
//  paint. A paint for each change would flicker the tabs: the Slots tab goes
//  away in one frame and the Ports tab appears in the next.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::ShowPickedMachine()
{
    PaintBatch  batch (*this);



    UpdateDiskTabVisibility   (true);
    UpdateSlotsTabVisibility  (true);
    UpdateSerialTabVisibility (true);
    UpdatePortsTabVisibility  (true);
    RebuildMachinePages();

    RefreshFocusOrder (&m_hardwarePage->GetMachineDropdown());
    RefreshOkLabel();
    RefreshTitle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateDiskTabVisibility
//
//  The Storage tab is present only while the staged hardware config has an
//  enabled Disk ][ controller or a cassette port, and it has the settings only
//  for what the machine has. Both are checked on each dialog tick, so a card
//  change updates the open sheet.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdateDiskTabVisibility (bool isPick)
{
    bool  want    = m_state.HasStorageSettings();
    bool  hasDisk = m_state.HasDiskIIController();
    bool  hasTape = m_state.HasCassettePort();



    if (m_diskPageIndex >= 0 && (hasDisk != m_diskPage->IsDiskSectionVisible() || hasTape != m_diskPage->IsTapeSectionVisible()))
    {
        m_diskPage->SetVisibleSections (hasDisk, hasTape);
        RefreshFocusOrder (m_diskPage);
        Invalidate();
    }

    if (m_diskPageIndex < 0 || want == m_diskTabVisible)
    {
        return;
    }

    m_diskTabVisible = want;
    SetPageVisible (m_diskPageIndex, want);

    // A tab that appears for a setting on another tab sparkles, so it is seen.
    // A pick changes the whole tab strip, so no tab sparkles after one.
    if (want && !isPick)
    {
        m_sparkle.Start (m_diskPageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateSlotsTabVisibility
//
//  The Slots tab is present on a machine with slots. The //c has none, so
//  its ports are on the Machine tab.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdateSlotsTabVisibility (bool isPick)
{
    bool  want = !m_state.GetMachineInfo().supportsExternalDrive;



    if (m_slotsPageIndex < 0 || want == m_slotsTabVisible)
    {
        return;
    }

    m_slotsTabVisible = want;
    SetPageVisible (m_slotsPageIndex, want);

    if (want && !isPick)
    {
        m_sparkle.Start (m_slotsPageIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateSerialTabVisibility
//
//  Tracks the staged Super Serial Card. When the user turns the card on and
//  its firmware is missing, the download is offered at once, and the card
//  stays off unless the download succeeds.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdateSerialTabVisibility (bool isPick)
{
    HRESULT  hr       = S_OK;
    bool     want     = m_state.HasEnabledSerialCard();
    bool     turnedOn = want && !m_serialCardOn;
    bool     settled  = want == m_serialCardOn;
    bool     missing  = false;
    bool     fetched  = false;



    BAIL_OUT_IF (settled, S_OK);

    // A card that is on in the picked machine's settings was not turned on
    // here, so a pick doesn't offer a download.
    missing = turnedOn && !isPick && IsSerialFirmwareMissing();

    if (missing)
    {
        // Not without its firmware: off before the tab appears, and on again
        // only once the download has written it.
        SetSerialCardEnabled (false);

        fetched = DownloadSerialFirmware (L"The Super Serial Card runs Apple's firmware, a 2 KB ROM that is not "
                                          L"installed. Click Download to fetch it and turn the card on, or Cancel "
                                          L"to leave the card off.");

        if (fetched)
        {
            SetSerialCardEnabled (true);
        }
    }

    BAIL_OUT_IF (missing && !fetched, S_OK);

    m_serialCardOn = want;

    if (turnedOn)
    {
        m_serialPage->Rebuild();
    m_portsPage->Rebuild();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  The sheet, then each sparkling tab's sweep over its label.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiPropertySheet::Paint (painter, text, theme);

    m_sparkle.PaintAll (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSerialFirmwareMissing
//
//  Whether the picked machine's staged hardware has a Super Serial Card, on
//  or off, and its firmware is not installed. Every machine's card runs the
//  same firmware file, so a running machine whose config found the file
//  counts as installed.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::IsSerialFirmwareMissing() const
{
    bool  hasCard   = false;
    bool  installed = false;



    for (const HardwareEntry & entry : m_state.GetHardware())
    {
        if (entry.type == kpszSuperSerialCardDevice)
        {
            hasCard = true;
        }
    }

    for (const SlotConfig & slot : m_emuShell->GetMachine().GetConfig().slots)
    {
        if (slot.device == kpszSuperSerialCardDevice && slot.firmwareStatus == SlotFirmwareStatus::Present)
        {
            installed = true;
        }
    }

    // A download since the machine was built installs the file without
    // updating the running config's status.
    if (hasCard && !installed)
    {
        installed = AssetBootstrap::IsOptionalRomInstalled (kpszSerialCardFirmware);
    }

    return hasCard && !installed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSerialFirmwareStatus
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SettingsSheet::GetSerialFirmwareStatus() const
{
    std::wstring  text    = L"The Super Serial Card firmware is installed.";
    bool          missing = IsSerialFirmwareMissing();
    std::string   path    = kpszSerialCardFirmware;



    // The path the running machine's config looked in, when it has the card.
    for (const SlotConfig & slot : m_emuShell->GetMachine().GetConfig().slots)
    {
        if (slot.device == kpszSuperSerialCardDevice && !slot.firmwarePath.empty())
        {
            path = slot.firmwarePath;
        }
    }

    if (missing)
    {
        text = L"The Super Serial Card firmware is not installed. Programs that drive the card's 6551 "
               L"work without it; PR# and IN# do not. Casso looked for "
               + TextEncoding::NarrowToWide (path) + L".";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsSheet::FollowInterlaceSwitch
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::FollowInterlaceSwitch()
{
    std::shared_lock<std::shared_mutex>  lifetime;



    if (m_emuShell == nullptr || m_hardwarePage == nullptr || !m_state.IsTextInterlaceAvailable())
    {
        return;
    }

    lifetime = std::shared_lock<std::shared_mutex> (m_emuShell->GetMachine().GetLifetimeLock(), std::try_to_lock);

    if (lifetime.owns_lock() &&
        m_emuShell->GetMachine().GetConfig().machineId == m_state.GetMachineName() &&
        m_state.FollowTextInterlace (TextInterlaceSwitch::IsOn (m_emuShell->GetMachine())))
    {
        m_hardwarePage->SyncInterlace();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OfferCardFirmware
//
//  On the tick after a card is put in a slot, so the drop-down the card was
//  picked from is closed first. Without its firmware the machine runs
//  without the card, so the card stays in the slot after a canceled or
//  failed download.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OfferCardFirmware()
{
    HRESULT                hr          = S_OK;
    std::string            device      = std::move (m_pendingCardDevice);
    std::vector<fs::path>  searchPaths = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(), PathResolver::GetWorkingDirectory());
    const BlockCardSpec  * card        = nullptr;
    std::string            rom;
    std::string            error;
    std::wstring           label;
    std::wstring           intro;
    std::wstring           message;
    bool                   downloaded  = false;



    m_pendingCardDevice.clear();
    BAIL_OUT_IF (device.empty(), S_OK);

    card = BlockDeviceCatalog::FindCard (device);
    rom  = AssetBootstrap::GetMissingCardRom (device, searchPaths);
    BAIL_OUT_IF (card == nullptr || rom.empty(), S_OK);

    label = TextEncoding::NarrowToWide (card->label);
    intro = std::format (L"The {} runs firmware that is not installed. Click Download to fetch it, or Cancel to "
                         L"download it later. Until then, the machine runs without the card.", label);

    hr = AssetBootstrap::OfferOptionalRomDownload (GetHwnd(), &m_emuShell->GetChrome().GetTheme(), rom,
                                                   label + L" firmware", intro, downloaded, error);

    if (FAILED (hr) || !error.empty())
    {
        message = std::format (L"The {} firmware could not be downloaded. {}", label, TextEncoding::NarrowToWide (error));

        DxuiMessageBox (GetHwnd(), &m_emuShell->GetChrome().GetTheme(), message.c_str(), label.c_str(), MB_OK | MB_ICONWARNING);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DownloadSerialFirmware
//
//  The startup download dialog, for the card's firmware alone, with `intro`
//  above it. A failed download is reported here; Cancel is not.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::DownloadSerialFirmware (const std::wstring & intro)
{
    HRESULT       hr         = S_OK;
    bool          downloaded = false;
    std::string   error;
    std::wstring  message;



    hr = AssetBootstrap::OfferOptionalRomDownload (GetHwnd(), &m_emuShell->GetChrome().GetTheme(), "SSC.rom",
                                                   L"Super Serial Card firmware", intro, downloaded, error);

    if (FAILED (hr) || !error.empty())
    {
        message = L"The Super Serial Card firmware could not be downloaded. " + TextEncoding::NarrowToWide (error);

        DxuiMessageBox (GetHwnd(), &m_emuShell->GetChrome().GetTheme(), message.c_str(),
                        L"Super Serial Card", MB_OK | MB_ICONWARNING);
    }

    m_serialPage->SetFirmwareStatus (GetSerialFirmwareStatus(), IsSerialFirmwareMissing());

    return downloaded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialCardEnabled
//
//  Stages the card's enable and refreshes the Machine tab's tree to match.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::SetSerialCardEnabled (bool enabled)
{
    int      index = m_state.FindSerialCard();
    HRESULT  hr    = S_OK;



    if (index >= 0)
    {
        hr = m_state.SetHardwareEnabled (static_cast<size_t> (index), enabled);
        IGNORE_RETURN_VALUE (hr, S_OK);
        m_hardwarePage->Rebuild();
        m_slotsPage->Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdatePortsTabVisibility
//
//  The Ports tab is present only while the staged machine has built-in
//  serial ports.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::UpdatePortsTabVisibility (bool isPick)
{
    bool  want = m_state.HasBuiltInSerialPorts();



    if (m_portsPageIndex < 0 || want == m_portsTabVisible)
    {
        return;
    }

    m_portsTabVisible = want;
    SetPageVisible (m_portsPageIndex, want);

    // A pick rebuilds every machine page after this.
    if (want && !isPick)
    {
        m_portsPage->Rebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenPrinterConnector
//
//  A Printing tab line: opens the Ports or Slots tab and moves the focus to
//  the connector's row.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OpenPrinterConnector (const PrinterConnection & connection)
{
    PrinterLinkTarget  target = PrintingPage::GetLinkTarget (connection, m_state);
    int                index  = target.isPortsTab ? m_portsPageIndex : m_slotsPageIndex;



    if (index < 0)
    {
        return;
    }

    SetActivePage (index);

    if (target.isPortsTab)
    {
        m_portsPage->FocusRow (target.row);
    }
    else
    {
        m_slotsPage->FocusRow (target.row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowseSerialFile
//
//  The file a serial file attachment sends into or reads from, through the
//  shell's file dialogs. False when none was picked.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::BrowseSerialFile (
    bool           forOutput,
    std::string  & inOutPath)
{
    FileDialogSpec  spec;
    fs::path        picked;
    bool            isPicked = false;
    HRESULT         hr       = S_OK;



    spec.filters = { { L"All files", L"*.*" } };

    if (!inOutPath.empty())
    {
        spec.initialFolder   = fs::path (inOutPath).parent_path();
        spec.defaultFileName = fs::path (inOutPath).filename().wstring();
    }

    hr = forOutput ? m_emuShell->GetHostDialogs().PickFileToSave (GetHwnd(), spec, picked, isPicked)
                   : m_emuShell->GetHostDialogs().PickFileToOpen (GetHwnd(), spec, picked, isPicked);

    if (SUCCEEDED (hr) && isPicked)
    {
        inOutPath = picked.string();
    }

    return SUCCEEDED (hr) && isPicked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasModalOverlay
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::HasModalOverlay() const
{
    return m_colorPicker.IsOpen() || IsProfileDialogOpen() || (m_controllersPage != nullptr && m_controllersPage->IsCapturing());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsProfileDialogOpen
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::IsProfileDialogOpen() const
{
    return m_controllersPage != nullptr && m_controllersPage->IsProfileDialogOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintModalOverlay
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::PaintModalOverlay (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    if (m_colorPicker.IsOpen())
    {
        m_colorPicker.Paint (painter, text, theme);
    }
    else if (IsProfileDialogOpen())
    {
        m_controllersPage->GetProfileDialog().Paint (painter, text, theme);
    }
    else if (m_controllersPage != nullptr && m_controllersPage->IsCapturing())
    {
        PaintCapturePrompt (text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintCapturePrompt
//
//  A card over a dimmed sheet saying what the page is waiting for. Without
//  it, a click on "+" or "Press to assign..." appears to do nothing until a
//  control happens to be pressed.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::PaintCapturePrompt (IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    constexpr int  kCardWidthDp  = 440;
    constexpr int  kCardHeightDp = 110;
    constexpr int  kFontDp       = 14;
    RECT           client        = {};
    UINT           dpi           = DxuiDisplay::Get().GetDpiForWindow (GetHwnd());
    float          scale         = (float) dpi / 96.0f;
    float          cardW         = kCardWidthDp  * scale;
    float          cardH         = kCardHeightDp * scale;
    float          left          = 0.0f;
    float          top           = 0.0f;
    float          border        = std::max (1.0f, scale);
    HRESULT        hr            = S_OK;



    GetClientRect (GetHwnd(), &client);

    left = ((float) (client.right - client.left) - cardW) * 0.5f;
    top  = ((float) (client.bottom - client.top) - cardH) * 0.5f;

    hr = text.FillRect (0.0f, 0.0f, (float) (client.right - client.left), (float) (client.bottom - client.top), 0x80000000u);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.FillRect (left - border, top - border, cardW + border * 2.0f, cardH + border * 2.0f, theme.Border());
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.FillRect (left, top, cardW, cardH, theme.BackgroundElevated());
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (m_controllersPage->GetCapturePrompt().c_str(),
                          left, top + cardH * 0.2f, cardW, cardH * 0.35f,
                          theme.Foreground(), kFontDp * scale, L"Segoe UI",
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.DrawString (L"Press Esc or click to cancel.",
                          left, top + cardH * 0.55f, cardW, cardH * 0.3f,
                          theme.ForegroundMuted(), kFontDp * scale * 0.9f, L"Segoe UI",
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnOverlayMouse
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::OnOverlayMouse (const DxuiMouseEvent & ev)
{
    // An open color picker is modal over the sheet, so it takes EVERY mouse
    // event -- including the kinds it ignores, which must not reach the
    // controls behind it.
    bool  isOpen      = m_colorPicker.IsOpen();
    bool  isCapturing = m_controllersPage != nullptr && m_controllersPage->IsCapturing();
    bool  isDialog    = !isOpen && IsProfileDialogOpen();



    // A profile dialog is modal over the sheet in the same way.
    if (isDialog)
    {
        ProfileDialogOverlay &  dialog = m_controllersPage->GetProfileDialog();

        switch (ev.kind)
        {
        case DxuiMouseEventKind::Down:  dialog.OnLButtonDown (ev.positionDip.x, ev.positionDip.y); break;
        case DxuiMouseEventKind::Up:    dialog.OnLButtonUp   (ev.positionDip.x, ev.positionDip.y); break;
        case DxuiMouseEventKind::Move:  dialog.OnMouseMove   (ev.positionDip.x, ev.positionDip.y); break;
        default:                        break;
        }

        Invalidate();
        return true;
    }

    // While the Controllers page waits for a control, the prompt is modal
    // too: a click anywhere calls the wait off, and nothing reaches the page.
    if (!isOpen && isCapturing)
    {
        if (ev.kind == DxuiMouseEventKind::Down)
        {
            m_controllersPage->CancelCapture();
        }

        Invalidate();
        return true;
    }

    if (isOpen)
    {
        switch (ev.kind)
        {
        case DxuiMouseEventKind::Down:  m_colorPicker.OnLButtonDown (ev.positionDip.x, ev.positionDip.y); break;
        case DxuiMouseEventKind::Up:    m_colorPicker.OnLButtonUp   (ev.positionDip.x, ev.positionDip.y); break;
        case DxuiMouseEventKind::Move:  m_colorPicker.OnMouseHover  (ev.positionDip.x, ev.positionDip.y);
                                        m_colorPicker.OnMouseMove   (ev.positionDip.x, ev.positionDip.y); break;
        default:                        break;
        }

        Invalidate();
    }

    return isOpen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnOverlayChar
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::OnOverlayChar (wchar_t ch)
{
    bool  handled = m_colorPicker.IsOpen() && m_colorPicker.OnChar (ch);



    if (!m_colorPicker.IsOpen() && IsProfileDialogOpen())
    {
        m_controllersPage->GetProfileDialog().OnChar (ch);
        Invalidate();
        return true;
    }

    if (m_colorPicker.IsOpen())
    {
        Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnOverlayKey
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::OnOverlayKey (WPARAM vk)
{
    bool  handled = m_colorPicker.IsOpen() && m_colorPicker.OnKey (vk);



    // A profile dialog takes every key.
    if (!m_colorPicker.IsOpen() && IsProfileDialogOpen())
    {
        m_controllersPage->GetProfileDialog().OnKey (vk);
        Invalidate();
        return true;
    }

    // The capture prompt takes every key; Escape calls the wait off.
    if (!m_colorPicker.IsOpen() && m_controllersPage != nullptr && m_controllersPage->IsCapturing())
    {
        if (vk == VK_ESCAPE)
        {
            m_controllersPage->CancelCapture();
        }

        Invalidate();
        return true;
    }



    if (m_colorPicker.IsOpen())
    {
        Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR SettingsSheet::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = nullptr;



    if (m_colorPicker.IsOpen())
    {
        cursor = m_colorPicker.GetCursorForPoint (clientPx);
    }
    else if (IsProfileDialogOpen())
    {
        cursor = m_controllersPage->GetProfileDialog().GetCursorForPoint (clientPx);
    }
    else if (!HasModalOverlay())
    {
        cursor = DxuiPropertySheet::GetCursorForPoint (clientPx);
    }

    return cursor;
}
