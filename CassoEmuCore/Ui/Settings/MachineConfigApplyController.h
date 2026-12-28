#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Controllers/ControllerProfileStore.h"
#include "PendingPrefsEdits.h"



class UserConfigStore;
class IFileSystem;
class IMachineConfigApplyHost;
class IMachineSwitcher;
class SettingsMachineStages;
class SettingsPreviewController;
class ControllersPageState;
struct SettingsUiPrefs;
class ControllerInputService;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineConfigApplyController
//
//  OK and Cancel for the machine tabs: the staged settings of every machine
//  visited, the preference edits that take effect ahead of OK (the CRT
//  overrides, the Color monitor's text color and the printing fields), the
//  Controllers page, the monitor type preview, and the machine switch or
//  power cycle that follows the saves. It has no theme code.
//
//  Construct empty, then Bind once the window's dependencies exist.
//
////////////////////////////////////////////////////////////////////////////////

class MachineConfigApplyController
{
public:
    void  Bind (SettingsPanelState      * state,
                UserConfigStore         * ucs,
                GlobalUserPrefs         * prefs,
                IFileSystem             * fs,
                IMachineConfigApplyHost * host,
                IMachineSwitcher        * switcher,
                SettingsMachineStages   * stages);

    //  onRestoreRunningSounds puts the drive sounds back to the running
    //  machine's prefs ahead of a machine switch on OK.
    void  SetOnRestoreRunningSounds (std::function<void (const SettingsUiPrefs &)> fn) { m_onRestoreRunningSounds = std::move (fn); }

    void  SnapshotBaselines   ();

    //  Follows a switch of the running machine made outside the window while
    //  it is open: the stages have the new machine as the running one, and
    //  Cancel restores its monitor type.
    void  FollowRunningMachine (const std::string & machineId);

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

    // The window's title: the picked machine's display name, and whether it
    // is the running machine or becomes it at OK.
    static std::wstring  GetSheetTitle    (const std::wstring & machine, bool isRunning);

    // Saves every edit, then posts the machine switch or power cycle. After
    // a failed save, the "Settings not saved" notification is posted and the
    // machine is neither switched nor power cycled.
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
    IMachineConfigApplyHost                        * m_host     = nullptr;
    IMachineSwitcher                               * m_switcher = nullptr;
    SettingsMachineStages                          * m_stages   = nullptr;
    std::function<void (const SettingsUiPrefs &)>    m_onRestoreRunningSounds;

    // The preference edits that take effect ahead of OK: the CRT overrides,
    // the Color monitor's text color and the printing fields. Cancel reverts
    // them, and CommitApply saves the prefs file when any of them changed.
    PendingPrefsEdits  m_edits;

    // The monitor type that was active when the window opened.
    int                m_baselineColorMode = -1;

    ControllersPageState    * m_controllersState  = nullptr;
    ControllerInputService  * m_controllerService = nullptr;
};
