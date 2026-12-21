#include "Pch.h"
#include "Shell/Components/ShellInput.h"

#include "Controllers/ControllerInputService.h"
#include "Controllers/ControllerProfileStore.h"
#include "Ui/Settings/ControllersPageState.h"

#include "SettingsApplyController.h"

#include "SettingsApplyAdapter.h"

#include "SettingsMachineCatalog.h"
#include "SettingsMachineStages.h"
#include "SettingsPreviewController.h"

#include "Shell/EmulatorShell.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellRenderer.h"
#include "Config/UserConfigStore.h"
#include "Shell/Components/ShellSettings.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::Bind (
    SettingsPanelState     * state,
    UserConfigStore        * ucs,
    GlobalUserPrefs        * prefs,
    IFileSystem            * fs,
    EmulatorShell          * emuShell,
    std::function<void()>    onChromeThemeChanged,
    SettingsMachineCatalog * catalog,
    SettingsMachineStages  * stages)
{
    m_state                = state;
    m_ucs                  = ucs;
    m_prefs                = prefs;
    m_fs                   = fs;
    m_emuShell             = emuShell;
    m_onChromeThemeChanged = std::move (onChromeThemeChanged);
    m_catalog              = catalog;
    m_stages               = stages;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BindControllers
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::BindControllers (ControllersPageState * state, ControllerInputService * service)
{
    m_controllersState  = state;
    m_controllerService = service;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitControllerSettings
//
//  CRT and printing edits are applied to the prefs as they are made, so the
//  file is written from a copy holding their baselines instead. The live
//  prefs take the controller settings too, so OK's save keeps them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsApplyController::CommitControllerSettings (const std::map<std::string, ControllerModelSettings> & models,
                                                           const std::map<std::string, ControllerCalibration>   & calibrations)
{
    HRESULT                   hr = S_OK;
    ControllerProfileStore    store;
    ControllerProfileStore    existing;
    std::vector<std::string>  unreadable;
    GlobalUserPrefs           saved;



    CBRA (m_prefs != nullptr);
    CBRA (m_fs != nullptr);

    // This commits a profile's edits, not a change of which profile is
    // active, so the active profiles already saved are written back as they
    // were rather than dropped by a store that never held them.
    existing.FromJson (m_prefs->controllers, unreadable);

    store.models                = models;
    store.calibrations          = calibrations;
    store.activeProfiles        = existing.activeProfiles;
    store.paddleActiveProfiles  = existing.paddleActiveProfiles;
    store.joyportActiveProfiles = existing.joyportActiveProfiles;
    m_prefs->controllers        = store.ToJson (m_prefs->controllers);

    if (m_controllerService != nullptr)
    {
        m_controllerService->SetModelSettings (store.models);
    }

    saved                         = *m_prefs;
    saved.crtOverrides            = m_baselineCrt;
    saved.printOutputDpi          = m_baselinePrintOutputDpi;
    saved.printDotStyle           = m_baselinePrintDotStyle;
    saved.printerAudioEnabled     = m_baselinePrinterAudioEnabled;
    saved.printerAudioVolume      = m_baselinePrinterAudioVolume;
    saved.printerAudioPanOverride = m_baselinePrinterAudioPanOverride;
    saved.printerAudioPan         = m_baselinePrinterAudioPan;

    hr = (m_ucs != nullptr) ? m_ucs->SaveAll (saved, *m_fs)
                            : saved.Save (m_emuShell->GetAssetBaseDir(), *m_fs);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SnapshotBaselines
//
//  Captures the current CRT block for every monitor type plus the
//  active monitor index, so Cancel can revert any live-preview edits
//  the user made -- including edits to monitors other than the one
//  active at panel open (they may have switched mid-edit).
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::SnapshotBaselines()
{
    if (m_prefs != nullptr)
    {
        m_baselineCrt = m_prefs->crtOverrides;
    }

    if (m_state != nullptr)
    {
        m_baselineColorMode = (int) m_state->GetPrefs().colorMode;
    }
    else
    {
        m_baselineColorMode = -1;
    }

    // FR-132: remember the persisted active theme so a Cancel after an
    // "Apply now" live-apply can restore it. No theme has been live-
    // applied yet at Show time.
    m_baselineTheme    = (m_prefs != nullptr) ? m_prefs->activeTheme : std::string();
    m_themeAppliedLive = false;

    // Printing prefs baseline (global host-service prefs) for Cancel / save.
    if (m_prefs != nullptr)
    {
        m_baselinePrintOutputDpi   = m_prefs->printOutputDpi;
        m_baselinePrintDotStyle    = m_prefs->printDotStyle;
        m_baselinePrinterAudioEnabled     = m_prefs->printerAudioEnabled;
        m_baselinePrinterAudioVolume      = m_prefs->printerAudioVolume;
        m_baselinePrinterAudioPanOverride = m_prefs->printerAudioPanOverride;
        m_baselinePrinterAudioPan         = m_prefs->printerAudioPan;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearPending
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::ClearPending()
{
    m_pendingTheme.clear();
    m_pendingCrtMonitor.reset();
    m_pendingAutoHideDrives.reset();
    m_pendingSwitchBar.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StagePendingTheme
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::StagePendingTheme (const std::string & name)
{
    m_pendingTheme = name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyThemeLive  (FR-132 -- "Apply now")
//
//  Reskins the real chrome to the given theme immediately without
//  persisting, and keeps the pick staged so a subsequent OK persists it.
//  Records that a live apply happened so Cancel restores the baseline
//  theme captured at Show.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::ApplyThemeLive (const std::string & name)
{
    HRESULT  hr = S_OK;



    if (m_emuShell == nullptr || name.empty())
    {
        return;
    }

    hr = m_emuShell->GetSettings().ApplyThemeLive (name);

    IGNORE_RETURN_VALUE (hr, S_OK);
    if (m_onChromeThemeChanged)
    {
        m_onChromeThemeChanged();
    }

    m_pendingTheme     = name;   // OK still persists the chosen theme
    m_themeAppliedLive = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WillMachineChange
//
//  True when the picked machine is not the running machine, so OK
//  (CommitApply -> DoMachineSelect) switches to it.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsApplyController::WillMachineChange() const
{
    return m_stages != nullptr && !m_stages->IsRunningPicked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsResetRequired
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsApplyController::IsResetRequired() const
{
    return (m_state != nullptr) && m_state->RequiresReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShouldWarnBeforeOk
//
//  A switch to another machine saves the running machine's automatic state,
//  so it has no warning.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsApplyController::ShouldWarnBeforeOk() const
{
    return !WillMachineChange() && IsResetRequired();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOkLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SettingsApplyController::GetOkLabel (bool isSwitch, bool isCycle)
{
    if (isSwitch)
    {
        return L"OK (switch machine)";
    }

    return isCycle ? L"OK (power cycle)" : L"OK";
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSheetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SettingsApplyController::GetSheetTitle (const std::wstring & machine, bool isRunning)
{
    if (machine.empty())
    {
        return L"Settings";
    }

    return std::format (L"Settings for {} ({})", machine, isRunning ? L"running" : L"pending power cycle");
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPendingNotice
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SettingsApplyController::GetPendingNotice (bool isSwitch, bool isCycle, const std::wstring & newMachine)
{
    if (isSwitch)
    {
        return newMachine.empty() ? std::wstring (L"Pending. Press OK to switch machines.")
                                  : std::format (L"Pending. Press OK to switch to the {}.", newMachine);
    }

    return isCycle ? L"Pending. Press OK to power cycle the machine." : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitApply
//
//  Runs the full apply pipeline:
//    * push state changes through the live-effect adapter
//    * save the per-machine delta JSON
//    * diff + save the per-monitor CRT blocks
//    * re-snapshot baselines so a follow-up Cancel reverts to here
//    * activate any staged theme
//    * trigger a machine switch when one is pending OR when the apply
//      adapter queued a hardware reset
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::CommitApply()
{
    JsonValue                                       currentJson;
    JsonValue                                       freshJson;
    HRESULT                                         hr              = S_OK;
    bool                                            savesRefused    = false;
    bool                                            isRunningPicked = m_stages == nullptr || m_stages->IsRunningPicked();
    std::string                                     pickedMachine   = (m_stages != nullptr) ? m_stages->GetPickedMachine() : std::string();
    std::wstring                                    currentMachine;
    std::string                                     currentMachineNarrow;
    std::vector<SettingsMachineStages::MachineSave> storedSaves;



    SettingsApplyAdapter  adapter (*m_emuShell);



    if (m_state == nullptr || m_emuShell == nullptr)
    {
        return;
    }

    // Every other visited machine with unsaved edits, each built over its
    // saved settings as they are on disk now. A failed save is reported and
    // the rest are saved.
    if (m_stages != nullptr && m_ucs != nullptr && m_fs != nullptr)
    {
        m_stages->BuildSaves ([this] (const std::string & machineId, const JsonValue & defaultJson, JsonValue & outMergedJson)
                              {
                                  return m_ucs->Load (machineId, defaultJson, *m_fs, outMergedJson);
                              },
                              storedSaves);

        for (const SettingsMachineStages::MachineSave & save : storedSaves)
        {
            hr = m_ucs->SaveDelta (save.machineId, save.savedJson, save.defaultJson, *m_fs);

            if (FAILED (hr))
            {
                savesRefused = true;
            }

            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }

    // Re-read before building the save. The sheet is modeless, so the machine's
    // prefs can have moved on disk since it opened: the input mapping and the
    // //c case switches are written the moment the user touches them, and a disk
    // mounted behind the sheet writes its path. BuildJson carries forward every
    // $cassoUiPrefs key its pages do not write, so carrying them from the
    // snapshot taken at open reverted those changes on OK. A read that fails
    // leaves the snapshot in place, which is where this started.
    if (m_ucs != nullptr && m_fs != nullptr && !m_state->GetMachineName().empty())
    {
        hr = m_ucs->Load (m_state->GetMachineName(), m_state->GetDefaultJson(), *m_fs, freshJson);

        if (SUCCEEDED (hr))
        {
            m_state->RefreshMergedJson (freshJson);
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    // The live sink changes the running emulator, so it gets only the running
    // machine's edits. A machine that is not running is only saved.
    if (isRunningPicked)
    {
        hr = m_state->Apply (adapter, currentJson);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else
    {
        currentJson = m_state->BuildCurrentJson();
    }

    if (m_ucs != nullptr && m_fs != nullptr && !m_state->GetMachineName().empty())
    {
        // BuildJson rooted at the merged JSON includes the canonical
        // version stamp; SaveDelta diffs against the embedded default
        // so only user-changed keys persist.
        hr = m_ucs->SaveDelta (m_state->GetMachineName(),
                                currentJson,
                                m_state->GetDefaultJson(),
                                *m_fs);

        if (FAILED (hr))
        {
            savesRefused = true;
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    // CRT sliders were already mutating the active monitor block live;
    // CommitApply diffs ALL monitor blocks (the user may have edited
    // multiple before clicking OK) and saves on any change. Single
    // Save call covers every block since GlobalUserPrefs writes the
    // whole file atomically.
    if (m_prefs != nullptr)
    {
        bool  anyCrtChanged   = false;
        bool  anyPrintChanged = false;

        anyPrintChanged =
            m_prefs->printOutputDpi          != m_baselinePrintOutputDpi          ||
            m_prefs->printDotStyle           != m_baselinePrintDotStyle           ||
            m_prefs->printerAudioEnabled     != m_baselinePrinterAudioEnabled     ||
            m_prefs->printerAudioVolume      != m_baselinePrinterAudioVolume      ||
            m_prefs->printerAudioPanOverride != m_baselinePrinterAudioPanOverride ||
            m_prefs->printerAudioPan         != m_baselinePrinterAudioPan;

        // Presence counts as a change, not just a differing value: clearing
        // a pair's last override is an edit worth saving, and the map compare
        // sees the entry disappear where a field-by-field walk would not.
        anyCrtChanged = (m_prefs->crtOverrides != m_baselineCrt);

        if (anyCrtChanged || anyPrintChanged)
        {
            HRESULT  hrSave = S_OK;

            if (m_ucs != nullptr)
            {
                hrSave = m_ucs->SaveAll (*m_prefs, *m_fs);
            }
            else
            {
                hrSave = m_prefs->Save (m_emuShell->GetAssetBaseDir(), *m_fs);
            }

            if (FAILED (hrSave))
            {
                savesRefused = true;
            }

            IGNORE_RETURN_VALUE (hrSave, S_OK);
        }

        // Re-snapshot baselines so subsequent Cancel after another
        // round of edits reverts to THIS committed state, not the
        // pre-commit one.
        //
        // NOT when a save was refused, though. The baselines are what Cancel
        // reverts to, so advancing them to values that never reached disk
        // leaves the sheet with nothing to go back to and the next launch
        // showing settings the user watched take effect and then lose.
        if (!savesRefused)
        {
            m_baselineCrt = m_prefs->crtOverrides;

            m_baselinePrintOutputDpi   = m_prefs->printOutputDpi;
            m_baselinePrintDotStyle    = m_prefs->printDotStyle;
            m_baselinePrinterAudioEnabled     = m_prefs->printerAudioEnabled;
            m_baselinePrinterAudioVolume      = m_prefs->printerAudioVolume;
            m_baselinePrinterAudioPanOverride = m_prefs->printerAudioPanOverride;
            m_baselinePrinterAudioPan         = m_prefs->printerAudioPan;
        }
    }

    // Controller settings from the Controllers page: into the prefs file, then
    // into the running service so the controller in use plays with them now.
    // The page's baseline advances only once the save lands, as the other
    // baselines do.
    //
    // Each controller's active profile, as chosen on the page, goes to the
    // service after the settings that hold it, so a new profile resolves at
    // once. It is global, saved with the settings rather than per machine.
    if (m_controllersState != nullptr && m_controllersState->IsDirty() && m_prefs != nullptr)
    {
        ControllerProfileStore    store;
        ControllerProfileStore    existing;
        std::vector<std::string>  unreadable;
        HRESULT                   hrSave        = S_OK;
        bool                      profileChange = m_controllersState->HasActiveProfileChanged();
        ProfileMode               pageMode      = m_controllersState->GetProfileMode();
        const ProfileMode         kModes[]      = { ProfileMode::Joystick, ProfileMode::Paddle, ProfileMode::Joyport };

        // The page edits the active profiles of the kind it is in, and holds
        // the other kinds' too, since its kind can change while it is open.
        // The other kinds' are written back as saved unless the page changed
        // them.
        existing.FromJson (m_prefs->controllers, unreadable);

        store.models                = m_controllersState->GetModels();
        store.calibrations          = m_controllersState->GetCalibrations();
        store.activeProfiles        = existing.activeProfiles;
        store.paddleActiveProfiles  = existing.paddleActiveProfiles;
        store.joyportActiveProfiles = existing.joyportActiveProfiles;

        for (ProfileMode mode : kModes)
        {
            if (mode == pageMode || m_controllersState->HasActiveProfileChanged (mode))
            {
                store.GetActiveProfiles (mode) = m_controllersState->GetActiveProfiles (mode);
            }
        }

        m_prefs->controllers = store.ToJson (m_prefs->controllers);

        if (m_controllerService != nullptr)
        {
            m_controllerService->SetModelSettings (store.models);
            m_controllerService->SetCalibrations  (store.calibrations);

            if (profileChange)
            {
                for (ProfileMode mode : kModes)
                {
                    if (mode == pageMode || m_controllersState->HasActiveProfileChanged (mode))
                    {
                        m_controllerService->SetActiveProfiles (mode, store.GetActiveProfiles (mode));
                    }
                }

                m_emuShell->GetInput().GetControllers().SyncPaddleSourceList();
            }
        }

        hrSave = (m_ucs != nullptr) ? m_ucs->SaveAll (*m_prefs, *m_fs)
                                    : m_prefs->Save (m_emuShell->GetAssetBaseDir(), *m_fs);

        if (FAILED (hrSave))
        {
            savesRefused = true;
        }
        else
        {
            m_controllersState->MarkCommitted();
        }

        IGNORE_RETURN_VALUE (hrSave, S_OK);
    }

    // Every save on this path is fire-and-forget by design, so a refusal would
    // otherwise close the sheet looking like it worked. The file is intact and
    // the startup message already explained why, but that was minutes ago and
    // said nothing about the change the user just made.
    //
    // POSTED, not shown. This runs inside SettingsSheet::OnOk, which has not
    // returned and so has not closed the sheet; a modal opened here would run
    // a nested message loop against a sheet still mid-commit.
    if (savesRefused)
    {
        m_emuShell->PostNotification (
            L"Settings not saved\n\n"
            L"Casso could not read your settings file, so these changes were "
            L"applied to this session but not written to disk. Repair or move "
            L"the file, then restart Casso.");
    }

    // The baseline is the running machine's monitor type, whichever machine
    // is picked.
    m_baselineColorMode = (m_stages != nullptr) ? (int) m_stages->GetRunningPrefs().colorMode
                                                : (int) m_state->GetPrefs().colorMode;

    // Apply the staged theme BEFORE any machine switch so the chrome
    // is already in its final geometry when SwitchMachine triggers a
    // resize / repaint cascade. Theme apply is idempotent when the
    // staged value matches the active theme, so the typical no-change
    // path costs nothing.
    if (!m_pendingTheme.empty())
    {
        HRESULT  hrTheme = m_emuShell->GetSettings().ApplyAndPersistTheme (m_pendingTheme);

        IGNORE_RETURN_VALUE (hrTheme, S_OK);
        if (m_onChromeThemeChanged)
        {
            m_onChromeThemeChanged();
        }

        m_pendingTheme.clear();
    }

    // The theme page's checkboxes are staged like the theme pick. Each setter
    // persists the pref and relays out only when the value differs.
    if (m_pendingCrtMonitor.has_value())
    {
        m_emuShell->GetChrome().SetCrtMonitorEnabled (*m_pendingCrtMonitor);
        m_pendingCrtMonitor.reset();
    }

    if (m_pendingAutoHideDrives.has_value())
    {
        m_emuShell->GetChrome().SetAutoHideDrives (*m_pendingAutoHideDrives);
        m_pendingAutoHideDrives.reset();
    }

    if (m_pendingSwitchBar.has_value())
    {
        m_emuShell->GetChrome().SetSwitchBarShown (*m_pendingSwitchBar);
        m_pendingSwitchBar.reset();
    }

    // FR-132: the committed theme becomes the new baseline so a later
    // Cancel (after another "Apply now") reverts to THIS state, and the
    // live-apply flag is cleared now that the pick is persisted.
    m_baselineTheme    = (m_prefs != nullptr) ? m_prefs->activeTheme : m_baselineTheme;
    m_themeAppliedLive = false;

    currentMachine = m_emuShell->GetCurrentMachineName();
    currentMachineNarrow.reserve (currentMachine.size());
    for (wchar_t c : currentMachine)
    {
        currentMachineNarrow.push_back ((char) (unsigned char) c);
    }

    // m_catalog->DoMachineSelect handles the ROM bootstrap modal +
    // posts the SwitchMachine command to the CPU thread, after every save
    // above. Either a pick of another machine OR a hardware-reset-requiring
    // edit drives a full switch; the pick goes first because it's the user's
    // explicit choice.
    if (m_catalog != nullptr)
    {
        if (!isRunningPicked && !pickedMachine.empty())
        {
            // The previews go back to the running machine first, so after a
            // switch abandoned at a download, its saved values are in effect.
            RestoreRunningPreviews();
            m_catalog->DoMachineSelect (pickedMachine);
        }
        else if (adapter.IsResetQueued() && !currentMachineNarrow.empty())
        {
            m_catalog->DoMachineSelect (currentMachineNarrow);
        }
    }

    if (m_stages != nullptr)
    {
        m_stages->Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreRunningPreviews
//
//  Sets the picture's monitor type and the drive sounds back to the running
//  machine's prefs.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::RestoreRunningPreviews()
{
    SettingsUiPrefs  runningPrefs;



    if (m_stages == nullptr || m_emuShell == nullptr)
    {
        return;
    }

    runningPrefs = m_stages->GetRunningPrefs();

    m_emuShell->GetRenderer().SetColorModeLive ((int) runningPrefs.colorMode);

    if (m_onRestoreRunningSounds)
    {
        m_onRestoreRunningSounds (runningPrefs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cancel
//
//  Drops staged picks, rolls back live-preview CRT edits across every
//  monitor block, restores the prior color mode in the shell, and
//  resets the preview state machine. Callers handle panel-visibility
//  themselves.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::Cancel (SettingsPreviewController & preview)
{
    if (m_stages != nullptr)
    {
        m_stages->Clear();
    }

    m_pendingTheme.clear();
    m_pendingCrtMonitor.reset();
    m_pendingAutoHideDrives.reset();
    m_pendingSwitchBar.reset();

    // Controller edits never reached the service, so undoing them is only
    // putting the page's copies back.
    if (m_controllersState != nullptr)
    {
        m_controllersState->Revert();
    }

    // Roll back live-preview edits across every monitor block. The
    // shader picks the restored values up on the next frame via the
    // per-frame MakeCrtParams path.
    if (m_prefs != nullptr)
    {
        m_prefs->crtOverrides = m_baselineCrt;

        // Revert Printing edits (no live effect; they only bind at the next
        // delivery / printer sound, so this simply un-does the staged writes).
        m_prefs->printOutputDpi   = m_baselinePrintOutputDpi;
        m_prefs->printDotStyle    = m_baselinePrintDotStyle;
        m_prefs->printerAudioEnabled     = m_baselinePrinterAudioEnabled;
        m_prefs->printerAudioVolume      = m_baselinePrinterAudioVolume;
        m_prefs->printerAudioPanOverride = m_baselinePrinterAudioPanOverride;
        m_prefs->printerAudioPan         = m_baselinePrinterAudioPan;
    }

    if (m_emuShell != nullptr && m_baselineColorMode >= 0)
    {
        m_emuShell->GetRenderer().SetColorModeLive (m_baselineColorMode);
    }

    // FR-132: undo an "Apply now" live theme apply by re-activating the
    // theme that was active at panel open. No persist happened, so this
    // just reskins the chrome back.
    if (m_themeAppliedLive && m_emuShell != nullptr)
    {
        HRESULT  hrTheme = m_emuShell->GetSettings().ApplyThemeLive (m_baselineTheme);

        IGNORE_RETURN_VALUE (hrTheme, S_OK);
        if (m_onChromeThemeChanged)
        {
            m_onChromeThemeChanged();
        }
    }

    m_themeAppliedLive = false;

    preview.Reset();

    if (m_state != nullptr)
    {
        m_state->Cancel();
    }
}
