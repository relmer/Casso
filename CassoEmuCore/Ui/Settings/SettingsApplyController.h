#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Controllers/ControllerProfileStore.h"



class UserConfigStore;
class IFileSystem;
class EmulatorShell;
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
//  state tracking, the per-monitor CRT baseline snapshot (so Cancel
//  can revert any live-preview edits), staged Machine / Theme picks,
//  the SaveDelta write, the GlobalUserPrefs save, and the post-commit
//  theme apply + machine switch.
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
                EmulatorShell          * emuShell,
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
    // and its automatic state, so the power cycle warning comes first.
    bool  ShouldWarnBeforeOk  () const;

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

    // The Controllers page's state, committed on OK -- into the global prefs
    // and into the running controller service -- and reverted on Cancel.
    void  BindControllers     (ControllersPageState * state, ControllerInputService * service);

    // One controller model's settings saved ahead of OK, from the Controllers
    // page's profile-switch prompt: into the running service and the prefs
    // file. The file is written with every other page's pending edits left
    // out, so a later Cancel still leaves them unsaved.
    HRESULT  CommitControllerSettings (const std::map<std::string, ControllerModelSettings> & models,
                                       const std::map<std::string, ControllerCalibration>   & calibrations);


private:
    void  RestoreRunningPreviews ();

    SettingsPanelState                             * m_state    = nullptr;
    UserConfigStore                                * m_ucs      = nullptr;
    GlobalUserPrefs                                * m_prefs    = nullptr;
    IFileSystem                                    * m_fs       = nullptr;
    EmulatorShell                                  * m_emuShell = nullptr;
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

    // Baseline captures the value at Show time so Cancel can revert. The
    // whole override map is copied, not a fixed set of blocks, because the
    // user can switch monitors and modes inside the panel and edit several
    // pairs before deciding whether to commit.
    //
    // Copying the container rather than its entries is what lets Cancel undo
    // a pair the sheet CREATED: an entry that did not exist at Show has
    // nothing to revert to, and assigning the whole map back removes it.
    // m_baselineColorMode tracks which monitor was active at open.
    std::map<std::string, CrtOverrides>  m_baselineCrt;
    int                                  m_baselineColorMode = -1;

    // Printing prefs baseline (Settings > Printing, global host-service prefs
    // like the CRT blocks): Cancel reverts these and CommitApply saves the
    // whole prefs file when any of them changed at OK.
    int          m_baselinePrintOutputDpi          = 0;
    std::string  m_baselinePrintDotStyle;
    bool         m_baselinePrinterAudioEnabled     = true;
    float        m_baselinePrinterAudioVolume      = 0.0f;
    bool         m_baselinePrinterAudioPanOverride = false;
    float        m_baselinePrinterAudioPan         = 0.0f;

    ControllersPageState    * m_controllersState  = nullptr;
    ControllerInputService  * m_controllerService = nullptr;
};
