#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Controllers/ControllerProfileStore.h"
#include "PendingPrefsEdits.h"



class UserConfigStore;
class IFileSystem;
class ISettingsApplyHost;
class SettingsMachineCatalog;
class SettingsMachineStages;
class SettingsPreviewController;
class ControllersPageState;
struct SettingsUiPrefs;
class ControllerInputService;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyController
//
//  Owns the Apply / Cancel pipeline for the Settings panel: dirty-
//  state tracking, the preference edits that take effect ahead of OK
//  (so Cancel can revert them and no other save writes them), staged
//  Machine / Theme picks, the SaveDelta write, the GlobalUserPrefs save,
//  and the post-commit theme apply + machine switch.
//
//  Construct empty, then Bind() once the panel's dependency pointers
//  are wired during Initialize. The panel forwards Apply / Cancel
//  button clicks and stages user picks via the Stage*() setters;
//  the controller does the rest.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsApplyController
{
public:
    //  onChromeThemeChanged fires after a live / persisted theme apply so the
    //  host window can re-skin its own chrome. Decoupled from the concrete
    //  window type (SettingsWindow vs DxuiPropertySheet) so both hosts share
    //  this controller.
    void  Bind (SettingsPanelState     * state,
                UserConfigStore        * ucs,
                GlobalUserPrefs        * prefs,
                IFileSystem            * fs,
                ISettingsApplyHost     * host,
                std::function<void()>    onChromeThemeChanged,
                SettingsMachineCatalog * catalog,
                SettingsMachineStages  * stages);

    //  onRestoreRunningSounds puts the drive sounds back to the running
    //  machine's prefs ahead of a machine switch on OK.
    void  SetOnRestoreRunningSounds (std::function<void (const SettingsUiPrefs &)> fn) { m_onRestoreRunningSounds = std::move (fn); }

    void  SnapshotBaselines   ();

    //  Sets the monitor type Cancel restores, after a switch of the running
    //  machine while the window is open.
    void  SetBaselineColorMode (int colorMode) { m_baselineColorMode = colorMode; }
    void  ClearPending         ();
    void  StagePendingTheme    (const std::string & name);
    void  StageCrtMonitor      (bool enabled) { m_pendingCrtMonitor     = enabled; }
    void  StageAutoHideDrives  (bool enabled) { m_pendingAutoHideDrives = enabled; }
    void  StageSwitchBar       (bool shown)   { m_pendingSwitchBar      = shown; }

    // FR-132: apply the given theme LIVE to the real chrome now, without
    // closing the panel and without persisting. Keeps the pick staged so
    // OK still persists it; a follow-up Cancel re-activates the baseline
    // theme captured at panel open.
    void  ApplyThemeLive      (const std::string & name);

    // True when the picked machine is not the running machine, so OK
    // switches machines.
    bool  WillMachineChange   () const;

    bool  IsResetRequired     () const;

    // True when OK rebuilds the running machine, which discards its memory
    // and its automatic state.
    bool  WillPowerCycle      () const;

    // The OK button's text and the pending notice for a staged machine
    // switch or a reset-requiring hardware edit; a switch takes precedence
    // over a power cycle. newMachine is the display name of the machine switched to.
    static std::wstring  GetOkLabel       (bool isSwitch, bool isCycle);
    static std::wstring  GetPendingNotice (bool isSwitch, bool isCycle, const std::wstring & newMachine);

    // The Settings window's title: the picked machine's display name, and
    // whether it is the running machine or becomes it at OK.
    static std::wstring  GetSheetTitle    (const std::wstring & machine, bool isRunning);

    void  CommitApply         ();
    void  Cancel              (SettingsPreviewController & preview);

    // For a window that closes after CommitApply: the preferences stay as
    // they are, and later saves write them.
    void  EndUnsavedEdits     ();

    // For a window destroyed without OK or Cancel: its unsaved preference
    // edits are undone, as Cancel undoes them.
    void  DiscardUnsavedEdits ();

    // The Controllers page's state, committed on OK -- into the global prefs
    // and into the running controller service -- and reverted on Cancel.
    void  BindControllers     (ControllersPageState * state, ControllerInputService * service);

    // One controller model's settings saved ahead of OK, from the Controllers
    // page's profile-switch prompt: into the running service and the prefs
    // file. The store writes the file without every other page's pending
    // edits, so they are unsaved after a later Cancel too.
    HRESULT  CommitControllerSettings (const std::map<std::string, ControllerModelSettings> & models,
                                       const std::map<std::string, ControllerCalibration>   & calibrations);


private:
    void     RestoreRunningPreviews ();
    HRESULT  SavePrefs              () const;

    SettingsPanelState                             * m_state    = nullptr;
    UserConfigStore                                * m_ucs      = nullptr;
    GlobalUserPrefs                                * m_prefs    = nullptr;
    IFileSystem                                    * m_fs       = nullptr;
    ISettingsApplyHost                             * m_host     = nullptr;
    std::function<void()>                            m_onChromeThemeChanged;
    std::function<void (const SettingsUiPrefs &)>    m_onRestoreRunningSounds;
    SettingsMachineCatalog                         * m_catalog  = nullptr;
    SettingsMachineStages                          * m_stages   = nullptr;

    // Staged user picks. Live writes occur on commit; cancel just
    // clears these without touching the running machine / theme.
    std::string           m_pendingTheme;
    std::optional<bool>   m_pendingCrtMonitor;
    std::optional<bool>   m_pendingAutoHideDrives;
    std::optional<bool>   m_pendingSwitchBar;

    // FR-132: theme baseline captured at Show (the persisted active
    // theme id) plus a flag tracking whether "Apply now" live-applied a
    // theme, so Cancel knows to re-activate the baseline.
    std::string  m_baselineTheme;
    bool         m_themeAppliedLive = false;

    // The preference edits that take effect ahead of OK: the CRT overrides,
    // the Color monitor's text color and the printing fields, and the
    // screenshot fields. Cancel reverts them, and CommitApply saves the prefs
    // file when any of them changed.
    PendingPrefsEdits  m_machineEdits;
    PendingPrefsEdits  m_settingsEdits;

    // The monitor type that was active when the window opened.
    int                m_baselineColorMode = -1;

    ControllersPageState    * m_controllersState  = nullptr;
    ControllerInputService  * m_controllerService = nullptr;
};
