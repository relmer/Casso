#include "Pch.h"

#include "SettingsSheet.h"
#include "SettingsWindowSetup.h"

#include "Shell/EmulatorShell.h"
#include "Shell/ScreenshotCapture.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellInput.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/Components/ShellUpdater.h"
#include "Shell/Components/ShellWindow.h"
#include "Config/GlobalUserPrefs.h"
#include "GeneralPage.h"
#include "GeneralPageModel.h"
#include "KeyboardPage.h"
#include "ScreenshotsPage.h"
#include "ThemePage.h"
#include "Ui/Chrome/ChromeMetrics.h"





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
    // A sheet destroyed without OK or Cancel, as when Casso closes, undoes
    // its unsaved preference edits so no later save writes them.
    m_settingsApply.DiscardUnsavedEdits();

    if (GetPopupHost() != nullptr)
    {
        GetPopupHost()->SetComposeHook (nullptr);
        GetPopupHost()->SetDeviceHooks (nullptr, nullptr);
    }

    m_compositor.Shutdown();

    // The pages are in the window's tree, so the window goes before they do.
    DestroyBackend();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnBuildPages
//
//  DxuiPropertySheet hook (fires inside DxuiWindow::Create). Creates the
//  pages; the base then builds the tab strip from their titles and the OK /
//  Cancel row.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnBuildPages()
{
    m_generalPage = CreatePage<GeneralPage>     (L"General");
    m_themePage   = CreatePage<ThemePage>       (L"Theme");
    m_shotsPage   = CreatePage<ScreenshotsPage> (L"Screenshots");
    m_keyboardPage = CreatePage<KeyboardPage> (L"Keyboard");
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenModeless
//
//  Creates and shows the Settings window MODELESS, so a theme applied with
//  "Apply now" and the edge smoothing slider are visible in the emulator as
//  they change.
//
//  There is no Apply button, and its visibility is set BEFORE Create so
//  OnCreate lays out without it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsSheet::OpenModeless (
    HINSTANCE         hInstance,
    HWND              ownerHwnd,
    HWND              besideHwnd,
    UserConfigStore & ucs,
    GlobalUserPrefs & prefs,
    ThemeManager    & themes,
    EmulatorShell   & emuShell,
    IFileSystem     & fs)
{
    HRESULT                   hr     = S_OK;
    DxuiWindow::CreateParams  params;



    m_prefs    = &prefs;
    m_emuShell = &emuShell;

    SetApplyVisible   (false);
    SetDesignWidthDip (SettingsWindowSetup::kWidthDip);

    params = SettingsWindowSetup::MakeCreateParams (L"Settings", hInstance, ownerHwnd, prefs, PrefsWindow::Settings);

    hr = DxuiWindow::Create (params);   // fires OnBuildPages + base OnCreate
    CHRA (hr);

    m_fit.FitToContent();

    SetTheme (&emuShell.GetChrome().GetTheme());

    // The base renders the pages to an offscreen texture and passes it here.
    // The device is borrowed from the window's DxuiHwndSource (non-owning);
    // m_compositor releases its D3D resources in the sheet dtor while it is
    // still alive.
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

        GetPopupHost()->SetDeviceHooks (
            [this] ()
            {
                m_compositor.Shutdown();
                m_themeScene.ReleaseDevice();
            },
            [this] ()
            {
                HRESULT  hrCompositor = m_compositor.Initialize (GetPopupHost()->GetDevice(), GetPopupHost()->GetContext());

                IGNORE_RETURN_VALUE (hrCompositor, S_OK);
            });
    }

    m_themeCatalog.Bind (&themes, m_themePage);
    m_applyHost = std::make_unique<SettingsApplyHost> (emuShell);

    // A theme applied here, with Apply now, OK, or the Cancel that puts the
    // baseline theme back, gets to this window and to Machine configuration
    // through ShellSettings::OnThemeChanged.
    m_settingsApply.Bind (&ucs, &prefs, &fs, m_applyHost.get());

    WireGeneralPage     (prefs);
    WireThemePage       (prefs);
    WireThemePreview();
    WireScreenshotsPage (prefs);
    WireKeyboardPage();

    // The dropdown menus go through the host popup pool so they escape the
    // client clip (FR-054 / FR-061).
    m_themePage->SetPopupHost (GetPopupHost());
    m_shotsPage->SetPopupHost (GetPopupHost());
    m_keyboardPage->SetPopupHost (GetPopupHost());

    m_themeCatalog.PopulateThemeList();

    // Show the window BEFORE the baselines: the first valid layout only
    // happens once the window is shown (WM_SIZE against the real client
    // size). ShowModelessDialog re-shows harmlessly below.
    m_fit.FitToContent();
    SettingsWindowSetup::PlaceBeside (GetHwnd(), besideHwnd, GetCaptionHeightPx());
    Show();

    SyncRunningMachine();
    m_settingsApply.SnapshotBaselines();

    // Modeless: show + return immediately. The emulator keeps running behind
    // the sheet; the host loop pumps ProcessDialogMessage and destroys us via
    // the SetOnDialogEnd callback the caller installed.
    ShowModelessDialog (IDOK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireGeneralPage
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::WireGeneralPage (GlobalUserPrefs & prefs)
{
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
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireThemePage
//
//  The theme pick and the check boxes are staged: OK applies them, so Cancel
//  leaves the running chrome as found. "Apply now" and the edge smoothing
//  slider take effect at once.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::WireThemePage (GlobalUserPrefs & prefs)
{
    m_themePage->SetOnThemeSelected ([this] (const std::string & name)
    {
        if (!name.empty()) { m_settingsApply.StagePendingTheme (name); }
    });
    // FR-132: "Apply now" reskins the real chrome immediately (still staged
    // for OK; a later Cancel reverts to the theme active at open).
    m_themePage->SetOnApplyThemeNow ([this] ()
    {
        m_settingsApply.ApplyThemeLive (m_themePage->GetSelectedThemeId());
    });

    // The CRT monitor and auto-hide checkboxes are staged like the theme pick:
    // OK applies and persists them, and Cancel discards them. The page's mock
    // window previews the CRT checkbox in the meantime.
    m_themePage->SetCrtMonitorChecked (prefs.crtMonitor);
    m_themePage->SetOnCrtMonitorToggled ([this] (bool enabled)
    {
        m_settingsApply.StageCrtMonitor (enabled);
    });

    m_themePage->SetAutoHideDrivesChecked (prefs.autoHideDrives);
    m_themePage->SetOnAutoHideDrivesToggled ([this] (bool enabled)
    {
        m_settingsApply.StageAutoHideDrives (enabled);
    });

    m_themePage->SetSwitchBarChecked (prefs.showSwitchBar);
    m_themePage->SetOnSwitchBarToggled ([this] (bool shown)
    {
        m_settingsApply.StageSwitchBar (shown);
    });

    // Scene antialiasing rides the same live-and-persist channel: the cost is
    // what the user is judging, so they need to see it change while they drag.
    m_themePage->SetAntiAliasingSamples (prefs.sceneAntiAliasing);
    m_themePage->SetOnAntiAliasingChanged ([this] (int samples)
    {
        m_emuShell->m_scene->SetSceneAntiAliasing (samples);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireThemePreview
//
//  What the preview's mock window draws from the running machine.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::WireThemePreview()
{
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

    // The preview has the drive bar when the running machine has a drive.
    m_themePage->SetHasDiskSource ([this] () -> bool
    {
        // An Apple /// has its drives without a Disk ][ controller.
        return m_emuShell->GetChromeFacts().hasDiskController || m_emuShell->GetDisks().GetFloppyModel() == DeskDriveModel::Disk3;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireScreenshotsPage
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::WireScreenshotsPage (GlobalUserPrefs & prefs)
{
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
}





////////////////////////////////////////////////////////////////////////////////
//
//  WireKeyboardPage
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::WireKeyboardPage()
{
    m_keyboardPage->SetOnLayoutChanged ([this] ()                       { RefreshFocusOrder (m_keyboardPage); });
    m_keyboardPage->SetOnFocusRequest  ([this] (IDxuiControl * control) { FocusControl (control); });

    m_keyboardState.Start    (m_emuShell->GetWindow().GetShortcuts(), m_emuShell->GetInput().GetMachineKeys());
    m_keyboardPage->SetState (&m_keyboardState);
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
//  OnOk
//
//  Commit hook from DxuiPropertySheet's button row. The sheet closes, since it
//  returns S_OK.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsSheet::OnOk()
{
    if (m_keyboardState.GetShortcuts() != m_emuShell->GetWindow().GetShortcuts())
    {
        m_settingsApply.StageShortcuts (m_keyboardState.GetShortcuts());
    }

    if (m_keyboardState.GetMachineKeys() != m_emuShell->GetInput().GetMachineKeys())
    {
        m_settingsApply.StageMachineKeys (m_keyboardState.GetMachineKeys());
    }

    m_settingsApply.CommitApply();

    // The sheet closes now, so the preferences stay as OK set them.
    m_settingsApply.EndUnsavedEdits();

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnCancel
//
//  Undoes the Screenshots edits and an "Apply now" theme, then the base closes
//  with IDCANCEL.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnCancel()
{
    m_settingsApply.Cancel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDialogTick
//
//  The pages' controls get the tick too. Nothing else ticks them, and a timed
//  control, such as an info tip's tooltip, which opens only once its dwell has
//  passed, would otherwise never advance.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::OnDialogTick()
{
    SyncRunningMachine();
    m_fit.GrowToContent();
    DxuiPanel::Tick ((int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnInputLanguageChange
//
////////////////////////////////////////////////////////////////////////////////

DxuiMessageResult SettingsSheet::OnInputLanguageChange()
{
    if (m_keyboardPage != nullptr)
    {
        m_keyboardPage->Rebuild();
    }

    Invalidate();

    return DxuiMessageResult::NotHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectTab
//
//  With None, the selected tab doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::SelectTab (SettingsTab tab)
{
    int  index = IndexOfPage (m_keyboardPage);



    if (tab != SettingsTab::None && index >= 0)
    {
        SetActivePage (index);
    }

    if (tab == SettingsTab::KeyboardMachineKeys)
    {
        m_keyboardPage->ShowMachineKeys();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncRunningMachine
//
//  The Theme preview draws the running machine's picture and drives, and is
//  painted only when something in the window changes. The Keyboard page has the
//  running machine's keys. A machine can be switched in Machine configuration
//  or from the status bar while this window is open.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsSheet::SyncRunningMachine()
{
    std::shared_lock<std::shared_mutex>  lifetime (m_emuShell->GetMachine().GetLifetimeLock(), std::try_to_lock);



    if (lifetime.owns_lock() && m_runningMachine != m_emuShell->GetCurrentMachineName())
    {
        m_runningMachine = m_emuShell->GetCurrentMachineName();
        m_keyboardState.SetMachine (m_emuShell->GetInput().GetMachineKeyFacts());
        m_keyboardPage->Rebuild();
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryStoreResizedSize
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::TryStoreResizedSize()
{
    return m_prefs != nullptr && m_fit.TryStoreResizedSize (*m_prefs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetMaxClientSizePx
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsSheet::TryGetMaxClientSizePx (SIZE & outSizePx) const
{
    bool  hasMax = DxuiPropertySheet::TryGetMaxClientSizePx (outSizePx);



    if (hasMax)
    {
        outSizePx.cy = std::max (outSizePx.cy, (LONG) MulDiv (SettingsWindowSetup::kHeightDip, (int) GetDpi(), USER_DEFAULT_SCREEN_DPI));
    }

    return hasMax;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPreviewViewportPx
//
////////////////////////////////////////////////////////////////////////////////

std::optional<RECT> SettingsSheet::GetPreviewViewportPx() const
{
    std::optional<RECT>  viewport;



    if (IsPageScrollable())
    {
        viewport = GetPageViewportPx();
    }

    return viewport;
}
