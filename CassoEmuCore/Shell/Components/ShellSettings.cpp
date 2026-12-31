#include "Pch.h"

#include "Shell/Components/ShellSettings.h"
#include "Config/DiskSettings.h"
#include "Config/UserConfigStore.h"
#include "Core/JsonParser.h"
#include "Core/PathResolver.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellUpdater.h"
#include "Shell/EmulatorShell.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsJson.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Settings/MachineConfigSheet.h"
#include "Ui/Settings/SettingsSheet.h"
#include "Ui/Settings/SettingsWindowSetup.h"
#include "Seams/Win32WindowCloak.h"
#include "Ui/ThemeManager.h"
#include "resource.h"
#include "Core/AppTimerIds.h"
#include "Core/TextEncoding.h"
#include "AssetBootstrap.h"
#include "Shell/Components/ShellAudio.h"
#include "Ui/Dialogs/DialogDefinition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings
//
////////////////////////////////////////////////////////////////////////////////

ShellSettings::ShellSettings (EmulatorShell & shell)
    : m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~ShellSettings
//
//  Out of line so the store, the theme catalog and the sheet are complete
//  where their unique_ptrs destroy them.
//
////////////////////////////////////////////////////////////////////////////////

ShellSettings::~ShellSettings() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::DestroyWindows
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::DestroyWindows()
{
    m_settingsCloak.reset();
    m_settingsSheet.reset();
    m_machineConfigSheet.reset();

    m_machineConfigSheetClosePending = false;
    m_settingsSheetClosePending      = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::CreateConfigStore
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::CreateConfigStore (const std::wstring & assetBaseDir)
{
    m_userConfigStore = std::make_unique<UserConfigStore> (assetBaseDir);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::CreateThemeManager
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::CreateThemeManager (const std::wstring & themesDir)
{
    m_themeManager = std::make_unique<ThemeManager> (m_uiFs, themesDir);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::TryDestroyClosedSheet
//
////////////////////////////////////////////////////////////////////////////////

bool ShellSettings::TryDestroyClosedSheet()
{
    bool  isClosed = m_settingsSheetClosePending || m_machineConfigSheetClosePending;



    if (m_settingsSheetClosePending)
    {
        m_settingsCloak.reset();
        m_settingsSheet.reset();
        m_settingsSheetClosePending = false;
    }

    if (m_machineConfigSheetClosePending)
    {
        m_machineConfigSheet.reset();
        m_machineConfigSheetClosePending = false;
    }

    return isClosed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::TryProcessDialogMessage
//
////////////////////////////////////////////////////////////////////////////////

bool ShellSettings::TryProcessDialogMessage (const MSG & msg)
{
    bool  isHandled = false;



    if (m_settingsSheet != nullptr)
    {
        isHandled = m_settingsSheet->GetKeyRouter().ProcessDialogMessage (msg);
    }

    if (!isHandled && m_machineConfigSheet != nullptr)
    {
        isHandled = m_machineConfigSheet->GetKeyRouter().ProcessDialogMessage (msg);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::IsSheetActive
//
////////////////////////////////////////////////////////////////////////////////

bool ShellSettings::IsSheetActive() const
{
    HWND  active = GetActiveWindow();



    return active != nullptr &&
           ((m_settingsSheet      != nullptr && m_settingsSheet->GetHwnd()      == active) ||
            (m_machineConfigSheet != nullptr && m_machineConfigSheet->GetHwnd() == active));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadMachineUiPrefs
//
//  Reads the active machine's JSON config and merges the user overrides via
//  UserConfigStore, handing back the "$cassoUiPrefs" object in outUiPrefs.
//  Any problem collapses to outUiPrefs == nullptr so the caller keeps the
//  built-in defaults, and these cosmetic per-machine prefs never block
//  startup -- though corrupt content (as opposed to a simply-absent file or
//  key) asserts first so a debug build catches it. The returned pointer
//  aliases into outDoc, so outDoc must outlive every use of it.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::LoadMachineUiPrefs (
    JsonValue         & outDoc,
    const JsonValue * & outUiPrefs)
{
    HRESULT            hr                = S_OK;
    std::string        machineNameNarrow = m_shell.GetCurrentMachineNameNarrow();
    JsonValue          defaultJson;
    JsonParseError     parseErr;
    std::ifstream      configFile;
    std::stringstream  ss;
    std::string        jsonText;
    std::wstring       configRelPath     = std::wstring (L"Machines\\") + m_shell.m_machine.GetCurrentMachineName() +
                                           L"\\" + m_shell.m_machine.GetCurrentMachineName() + L".json";
    fs::path           configPath        = PathResolver::FindFile (PathResolver::BuildSearchPaths (
                                               PathResolver::GetExecutableDirectory(),
                                               PathResolver::GetWorkingDirectory()),
                                               configRelPath);



    outUiPrefs = nullptr;

    // A missing file, or a missing "$cassoUiPrefs" key, is normal (first run
    // for this machine): recover to null so the caller keeps defaults, no
    // assert. A machine's own config failing to parse IS a coding error -- it
    // is a shipped asset, not something a user edits -- so that one asserts.
    //
    // The store's Load is a different matter and must NOT assert. It reads the
    // user's prefs file, and PrimeChromeThemeEarly's banner already settles
    // what that means: a malformed prefs file is bad DATA, there is no bug for
    // a developer to break into, and it would stop the debugger every time
    // someone hand-edits their JSON. An unreadable file that could not be set
    // aside reaches here on the very next machine load.
    BAIL_OUT_IF (configPath.empty(), S_OK);
    configFile.open (configPath);
    BAIL_OUT_IF (!configFile.good(), S_OK);

    ss << configFile.rdbuf();
    jsonText = ss.str();

    hr = JsonParser::Parse (jsonText, defaultJson, parseErr);
    CHRA (hr);

    hr = m_userConfigStore->Load (machineNameNarrow, defaultJson, m_uiFs, outDoc);
    CHR (hr);

    BAIL_OUT_IF (outDoc.GetType() != JsonType::Object, S_OK);

    hr = outDoc.GetObject ("$cassoUiPrefs", outUiPrefs);
    if (FAILED (hr))
    {
        outUiPrefs = nullptr;
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RecordActiveMachineSelection
//
//  Records the currently-active machine so the next launch boots it by
//  default (Main resolves the value via this same GlobalUserPrefs field).
//  A temporary machine's name was never written to the file, so the machine
//  after it is always saved.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::RecordActiveMachineSelection()
{
    std::string  narrow           = m_shell.GetCurrentMachineNameNarrow();
    bool         isAfterTemporary = m_userConfigStore != nullptr && m_userConfigStore->TakeTemporaryEnd();



    if (isAfterTemporary || m_globalPrefs.lastSelectedMachine != narrow)
    {
        m_globalPrefs.lastSelectedMachine = narrow;
        SaveGlobalPrefs();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PersistColorModeForMachine
//
//  Writes the picked color mode into the machine's UI prefs, the same key
//  Machine configuration saves on OK. The View menu's color commands
//  deliberately do not persist -- they are a momentary look -- but a picker
//  that shows the current value has to remember the one it was given.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::PersistColorModeForMachine (int settingsColorModeIndex)
{
    HRESULT                                         hr      = S_OK;
    std::vector<std::pair<std::string, JsonValue>>  entries;
    const char *                                    text    = nullptr;
    bool                                            inRange = settingsColorModeIndex >= 0 &&
                                                              settingsColorModeIndex <= (int) SettingsColorMode::White;



    if (m_userConfigStore == nullptr || m_shell.m_machine.GetCurrentMachineName().empty() || !inRange)
    {
        return;
    }

    text = SettingsJson::ColorToString ((SettingsColorMode) settingsColorModeIndex);
    entries.emplace_back ("colorMode", JsonValue (std::string (text)));

    hr = DiskSettings::WriteSavedUiPrefs (*m_userConfigStore, m_uiFs,
                                          m_shell.m_machine.GetCurrentMachineName(), entries);

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::ApplyAndPersistTheme
//
//  Activates the named theme via ThemeManager (which fires our chrome
//  cache listener) and writes the new choice into GlobalUserPrefs so
//  the next launch starts in the same theme. Activation failure on an
//  unknown name falls back to Skeuomorphic rather than leaving the
//  chrome in a stale state.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellSettings::ApplyAndPersistTheme (const std::string & themeName)
{
    HRESULT      hr         = S_OK;
    HRESULT      hrActivate = S_OK;
    HRESULT      hrSave     = S_OK;
    std::string  resolved   = themeName;



    CBRA (m_themeManager);                       // null member = Casso bug
    BAIL_OUT_IF (themeName.empty(), S_OK);        // no theme requested -> no-op

    hrActivate = m_themeManager->Activate (themeName);
    if (FAILED (hrActivate))
    {
        resolved   = "Skeuomorphic";
        hrActivate = m_themeManager->Activate (resolved);
    }

    // Live guard now. Previously Activate reported "no such theme" as
    // S_FALSE, so CHR treated it as success and this function went on to
    // persist a theme name that never activated.
    CHR (hrActivate);

    // A change between a 2D and a 3D theme resets the view, as Ctrl+0 does:
    // a window sized for one rarely suits the other. Compared with the saved
    // theme, not the live one, which a hover in the theme list previews.
    if (CassoTheme::MakeByName (m_globalPrefs.activeTheme).compactDrives != CassoTheme::MakeByName (resolved).compactDrives &&
        m_shell.m_hwnd != nullptr)
    {
        PostMessage (m_shell.m_hwnd, WM_COMMAND, IDM_VIEW_RESET_SIZE, 0);
    }

    m_globalPrefs.activeTheme = resolved;
    if (m_userConfigStore != nullptr)
    {
        hrSave = m_userConfigStore->SaveAll (m_globalPrefs, m_uiFs);
    }
    else
    {
        hrSave = m_globalPrefs.Save (m_shell.m_machine.GetAssetBaseDir(), m_uiFs);
    }

    IGNORE_RETURN_VALUE (hrSave, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::ApplyThemeLive
//
//  Activates the named theme via ThemeManager (which fires our chrome
//  cache listener and reskins the live chrome) but does NOT write the
//  choice into GlobalUserPrefs -- so a Settings Cancel can revert to the
//  baseline theme without a persisted trace. Mirrors ApplyAndPersistTheme
//  minus the save. Unknown names fall back to Skeuomorphic.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ShellSettings::ApplyThemeLive (const std::string & themeName)
{
    HRESULT  hr         = S_OK;
    HRESULT  hrActivate = S_OK;



    CBRA (m_themeManager);                       // null member = Casso bug
    BAIL_OUT_IF (themeName.empty(), S_OK);        // no theme requested -> no-op

    hrActivate = m_themeManager->Activate (themeName);
    if (FAILED (hrActivate))
    {
        hrActivate = m_themeManager->Activate ("Skeuomorphic");
    }

    CHR (hrActivate);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SaveGlobalPrefs
//
//  Flushes the in-memory GlobalUserPrefs to UserPrefs.json. Used as the
//  WindowManager save callback so per-monitor window placement edits
//  land on disk immediately after the user moves/resizes the window.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SaveGlobalPrefs()
{
    HRESULT  hr          = S_OK;
    bool     offUiThread = (m_shell.m_hwnd != nullptr) &&
                           (GetWindowThreadProcessId (m_shell.m_hwnd, nullptr) != GetCurrentThreadId());



    if (m_userConfigStore == nullptr)
    {
        return;
    }

    hr = m_userConfigStore->SaveAll (m_globalPrefs, m_uiFs);

    // A deferred request is consumed only by a write that LANDED and that ran
    // on the thread the request was made from. Clearing it up front dropped the
    // change outright: a save that failed, or one skipped for want of a store,
    // still ate the request, and the shutdown flush writes nothing when the flag
    // is clear. Clearing it from the CPU thread -- SwitchMachine reaches here --
    // ate a request for a value that thread has no happens-before edge to, so
    // the file could be written with the old volume while the pending write that
    // would have corrected it was cancelled.
    //
    // The timer is deliberately NOT killed here: the Dxui timer calls assert the
    // UI thread. It fires once more and either finds nothing dirty and stops
    // itself in OnTimer, or writes the value a failed or off-thread save missed.
    if (SUCCEEDED (hr) && !offUiThread)
    {
        m_globalPrefsDirty = false;
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SaveGlobalPrefsDeferred
//
//  Records that GlobalUserPrefs needs writing and (re)arms the timer that
//  writes it, so a burst of changes costs one file write instead of one per
//  change.
//
//  RE-ARMING ON EACH CALL is what makes it a debounce rather than a period:
//  the write happens once the changes stop, not on a fixed cadence through
//  the middle of a drag.
//
//  Before there is a window there is no timer to arm, so the request stands
//  as a dirty flag until something flushes it -- an ordinary SaveGlobalPrefs
//  from another setting, or shutdown.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SaveGlobalPrefsDeferred()
{
    HRESULT  hr = S_OK;



    m_globalPrefsDirty = true;

    // No window to hang a timer on -- before Initialize built one, or after
    // teardown destroyed it. The flag stands, and the shutdown flush writes
    // it. Tested against the HWND rather than the host because the Dxui timer
    // calls assert on a host without one.
    if (m_shell.m_hwnd == nullptr || m_shell.m_host == nullptr)
    {
        return;
    }

    hr = m_shell.m_host->SetTimer ((UINT_PTR) AppTimerId::ShellPrefsSave, kPrefsSaveDelayMs);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::FlushDeferredGlobalPrefs
//
//  Writes a pending deferred save now, if there is one. Called from the timer
//  and again at shutdown, so a quit taken inside the debounce window still
//  lands the user's last change.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::FlushDeferredGlobalPrefs()
{
    if (m_globalPrefsDirty)
    {
        SaveGlobalPrefs();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SetAudioDownloadConsent
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SetAudioDownloadConsent (const std::string & consent)
{
    m_globalPrefs.audioDownloadConsent = consent;
    SaveGlobalPrefs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SetAutoSaveMachineState
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SetAutoSaveMachineState (bool isEnabled)
{
    m_globalPrefs.autoSaveMachineState = isEnabled;
    SaveGlobalPrefs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SetRomRefreshConsent
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SetRomRefreshConsent (const std::string & consent)
{
    m_globalPrefs.romRefreshConsent = consent;
    SaveGlobalPrefs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::CheckForDownloads
//
//  Settings > General's Check for downloads...: the startup download offer
//  for the running machine, made even when an earlier one was declined. The
//  choice in the dialog is stored as the offer's new setting. Downloaded
//  drive sounds are loaded at once.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::CheckForDownloads()
{
    HRESULT                hr          = S_OK;
    HRESULT                hrHasDisk   = S_OK;
    HINSTANCE              hInstance   = (HINSTANCE) GetModuleHandleW (nullptr);
    std::wstring           machineName = TextEncoding::NarrowToWide (m_globalPrefs.lastSelectedMachine);
    std::vector<fs::path>  searchPaths = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(),
                                                                         PathResolver::GetWorkingDirectory());
    bool                   hasDisk     = false;
    bool                   userExited  = false;
    bool                   offered     = false;
    std::string            error;
    DialogDefinition       def;



    hrHasDisk = AssetBootstrap::HasDiskController (hInstance, machineName, hasDisk, error);
    IGNORE_RETURN_VALUE (hrHasDisk, S_OK);
    error.clear();

    m_globalPrefs.audioDownloadConsent = "ask";
    m_globalPrefs.romRefreshConsent    = "ask";

    hr = AssetBootstrap::RunStartupDownloader (hInstance, machineName, m_shell.m_hwnd, searchPaths,
                                               AssetBootstrap::GetAssetBaseDirectory(), hasDisk,
                                               m_globalPrefs, userExited, error, &offered);
    SaveGlobalPrefs();

    if (m_settingsSheet != nullptr)
    {
        m_settingsSheet->RefreshDownloadOffers();
    }

    if (SUCCEEDED (hr) && offered)
    {
        HRESULT  hrMech = m_shell.m_audio->GetDriveMixer().SetMechanism (m_shell.m_audio->GetDriveMixer().GetMechanism());
        IGNORE_RETURN_VALUE (hrMech, S_OK);
        return;
    }

    def.title = L"Casso";
    def.icon  = FAILED (hr) ? DialogIcon::Error : DialogIcon::Info;
    def.body.push_back ({ FAILED (hr) ? std::format (L"Download failed:\n{}", TextEncoding::NarrowToWide (error))
                                      : std::wstring (L"Everything is already downloaded."),
                          false, L"" });
    def.buttons.push_back ({ L"OK", 0, true, true });
    (void) m_shell.ShowModalDialog (def);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::GetSettingsFolder
//
//  The data folder, where the preferences files live. Empty when the
//  folder cannot be resolved.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShellSettings::GetSettingsFolder()
{
    return PathResolver::GetDataFolder().wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::OpenSettingsFolder
//
//  Opens the settings folder in Explorer.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::OpenSettingsFolder()
{
    std::wstring  folder = GetSettingsFolder();



    if (!folder.empty())
    {
        ShellUpdater::OpenUrl (folder);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::OpenSettings
//
//  Opens the Settings window (View > Settings / Ctrl+,) MODELESS (FR-041), so
//  the emulator runs behind it. The sheet is heap-owned; its close callback
//  flags a deferred destroy handled by RunMessageLoop.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::OpenSettings()
{
    HRESULT    hr    = S_OK;
    HINSTANCE  hInst = (HINSTANCE) GetWindowLongPtrW (m_shell.m_hwnd, GWLP_HINSTANCE);



    m_settingsSheet = std::make_unique<SettingsSheet>();
    // A size the user dragged it to is kept for the next time it opens.
    m_settingsSheet->SetOnDialogEnd ([this] (int)
    {
        if (m_settingsSheet->TryStoreResizedSize())
        {
            SaveGlobalPrefs();
        }

        m_settingsSheetClosePending = true;
    });

    hr = m_settingsSheet->OpenModeless (hInst, m_shell.m_hwnd,
                                        (m_machineConfigSheet != nullptr) ? m_machineConfigSheet->GetHwnd() : nullptr,
                                        *m_userConfigStore, m_globalPrefs, *m_themeManager,
                                        m_shell, m_uiFs);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_settingsCloak = std::make_unique<Win32WindowCloak> (m_settingsSheet->GetHwnd());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::OpenMachineConfig
//
//  Opens the Machine configuration window (Machine > Configuration... /
//  Ctrl+Shift+,) the same way.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::OpenMachineConfig()
{
    HRESULT    hr    = S_OK;
    HINSTANCE  hInst = (HINSTANCE) GetWindowLongPtrW (m_shell.m_hwnd, GWLP_HINSTANCE);



    m_machineConfigSheet = std::make_unique<MachineConfigSheet>();
    m_machineConfigSheet->SetOnDialogEnd ([this] (int)
    {
        if (m_machineConfigSheet->TryStoreResizedSize())
        {
            SaveGlobalPrefs();
        }

        // A preview that was active as the window closed is not
        // reported as ended.
        UpdateSettingsCloak (false, RECT {});

        m_machineConfigSheetClosePending = true;
    });
    m_machineConfigSheet->SetOnPreviewChanged ([this] (bool isActive, const RECT & pictureRect)
    {
        UpdateSettingsCloak (isActive, pictureRect);
    });

    hr = m_machineConfigSheet->OpenModeless (hInst, m_shell.m_hwnd,
                                             (m_settingsSheet != nullptr) ? m_settingsSheet->GetHwnd() : nullptr,
                                             *m_userConfigStore, m_globalPrefs, *m_themeManager,
                                             m_shell, m_uiFs);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::IsWindowOpen
//
////////////////////////////////////////////////////////////////////////////////

bool ShellSettings::IsWindowOpen (PrefsWindow window) const
{
    return (window == PrefsWindow::Settings) ? m_settingsSheet != nullptr : m_machineConfigSheet != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::OpenNewWindow
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::OpenNewWindow (PrefsWindow window)
{
    if (window == PrefsWindow::Settings)
    {
        OpenSettings();
    }
    else
    {
        OpenMachineConfig();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::BringToFront
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::BringToFront (PrefsWindow window)
{
    SetForegroundWindow ((window == PrefsWindow::Settings) ? m_settingsSheet->GetHwnd() : m_machineConfigSheet->GetHwnd());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SelectSettingsTab
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SelectSettingsTab (SettingsTab tab)
{
    m_settingsSheet->SelectTab (tab);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::SelectMachineConfigTab
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::SelectMachineConfigTab (MachineConfigTab tab)
{
    m_machineConfigSheet->SelectTab (tab);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::StartNewProfile
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::StartNewProfile (const ControllerUnitKey & unit)
{
    m_machineConfigSheet->StartNewControllerProfile (unit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::UpdateSettingsCloak
//
//  Both sheets are owned by the emulator window, so Settings is above it
//  and can cover the picture a CRT preview changes, wherever Machine
//  configuration is.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::UpdateSettingsCloak (bool isPreviewActive, const RECT & pictureRect)
{
    RECT  settingsRect = {};
    BOOL  isOk         = FALSE;



    if (m_settingsSheet == nullptr || m_settingsCloak == nullptr)
    {
        return;
    }

    isOk = GetWindowRect (m_settingsSheet->GetHwnd(), &settingsRect);

    SettingsWindowSetup::UpdateCloak (*m_settingsCloak, isPreviewActive && isOk, settingsRect, pictureRect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::OnThemeChanged
//
//  Called from the theme manager's change listener, which runs for every
//  change of the active theme: Apply now, OK, and Cancel in Settings, and the
//  status bar's theme picker.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::OnThemeChanged()
{
    const IDxuiTheme *  theme = &m_shell.GetChrome().GetTheme();



    if (m_settingsSheet != nullptr)
    {
        m_settingsSheet->SetTheme (theme);
    }

    if (m_machineConfigSheet != nullptr)
    {
        m_machineConfigSheet->SetTheme (theme);
        m_machineConfigSheet->AdoptThemeDefaults();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSettings::PersistSwitchState
//
//  Writes one //c case-switch latch into the current machine's per-machine
//  $cassoUiPrefs block so the position survives across runs. Best-effort: a
//  missing store / machine name, or a write failure, just leaves the on-disk
//  state as it was.
//
////////////////////////////////////////////////////////////////////////////////

void ShellSettings::PersistSwitchState (const char * key, bool value)
{
    HRESULT  hr = S_OK;



    if (m_userConfigStore == nullptr || m_shell.m_machine.GetCurrentMachineName().empty())
    {
        return;
    }

    hr = DiskSettings::WriteSavedUiPrefBool (*m_userConfigStore, m_uiFs, key,
                                             m_shell.m_machine.GetCurrentMachineName(), value);
    IGNORE_RETURN_VALUE (hr, S_OK);
}
