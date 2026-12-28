#include "Pch.h"

#include "Controllers/ControllerInputService.h"
#include "Controllers/ControllerProfileStore.h"
#include "Ui/Settings/ControllersPageState.h"

#include "MachineConfigApplyController.h"

#include "IMachineConfigApplyHost.h"
#include "IMachineSwitcher.h"

#include "SettingsMachineStages.h"
#include "SettingsPanelState.h"
#include "SettingsPreviewController.h"
#include "SettingsSaveNotice.h"

#include "Config/UserConfigStore.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::Bind (
    SettingsPanelState      * state,
    UserConfigStore         * ucs,
    GlobalUserPrefs         * prefs,
    IFileSystem             * fs,
    IMachineConfigApplyHost * host,
    IMachineSwitcher        * switcher,
    SettingsMachineStages   * stages)
{
    m_state    = state;
    m_ucs      = ucs;
    m_prefs    = prefs;
    m_fs       = fs;
    m_host     = host;
    m_switcher = switcher;
    m_stages   = stages;

    m_edits.Bind (PrefsWindow::MachineConfig, prefs, ucs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BindControllers
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::BindControllers (ControllersPageState * state, ControllerInputService * service)
{
    m_controllersState  = state;
    m_controllerService = service;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitControllerSettings
//
//  The preference edits that take effect ahead of OK are in the live prefs
//  here. The store writes their baselines in their place, so this save
//  writes the controller settings alone. The live prefs take the controller
//  settings too, so OK's save writes them again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigApplyController::CommitControllerSettings (const std::map<std::string, ControllerModelSettings> & models,
                                                           const std::map<std::string, ControllerCalibration>   & calibrations)
{
    HRESULT                   hr = S_OK;
    ControllerProfileStore    store;
    ControllerProfileStore    existing;
    std::vector<std::string>  unreadable;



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

    hr = SavePrefs();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavePrefs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineConfigApplyController::SavePrefs() const
{
    HRESULT  hr = S_OK;



    CBRA (m_fs != nullptr);
    CBRA (m_host != nullptr);

    hr = m_edits.SavePrefs (*m_fs, m_host->GetAssetBaseDir());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SnapshotBaselines
//
//  Copies the preferences as they are when the window opens, plus the
//  active monitor index, so Cancel can revert any live-preview edits the
//  user made -- including edits to monitors other than the one active at
//  panel open (they may have switched mid-edit). From here until OK, no
//  save writes those edits.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::SnapshotBaselines()
{
    m_edits.Begin();

    if (m_state != nullptr)
    {
        m_baselineColorMode = (int) m_state->GetPrefs().colorMode;
    }
    else
    {
        m_baselineColorMode = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WillMachineChange
//
//  True when the picked machine is not the running machine, so OK
//  (CommitApply -> IMachineSwitcher::DoMachineSelect) switches to it.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfigApplyController::WillMachineChange() const
{
    return m_stages != nullptr && !m_stages->IsRunningPicked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsResetRequired
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfigApplyController::IsResetRequired() const
{
    return (m_state != nullptr) && m_state->RequiresReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WillPowerCycle
//
//  A switch to another machine saves the running machine's automatic state,
//  so it is not a power cycle.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineConfigApplyController::WillPowerCycle() const
{
    return !WillMachineChange() && IsResetRequired();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FollowRunningMachine
//
//  A machine whose settings can't be read is the running machine all the same,
//  so the title and the OK button are for it.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::FollowRunningMachine (const std::string & machineId)
{
    HRESULT  hr = m_stages->SetRunningMachine (machineId);



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_baselineColorMode = (int) m_stages->GetRunningSavedPrefs().colorMode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOkLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MachineConfigApplyController::GetOkLabel (bool isSwitch, bool isCycle)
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

std::wstring MachineConfigApplyController::GetSheetTitle (const std::wstring & machine, bool isRunning)
{
    if (machine.empty())
    {
        return L"Machine configuration";
    }

    return std::format (L"Machine configuration for {} ({})", machine, isRunning ? L"running" : L"pending switch");
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPendingNotice
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MachineConfigApplyController::GetPendingNotice (bool isSwitch, bool isCycle, const std::wstring & newMachine)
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
//    * save the preference edits that took effect ahead of OK
//    * begin again from the saved values, so a follow-up Cancel reverts to here
//    * after saves that all worked, trigger a machine switch when one is
//      pending OR a power cycle when the apply adapter queued a hardware
//      reset
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::CommitApply()
{
    JsonValue                                       currentJson;
    JsonValue                                       freshJson;
    HRESULT                                         hr              = S_OK;
    bool                                            savesRefused    = false;
    bool                                            isResetQueued   = false;
    bool                                            canRebuild      = false;
    bool                                            isRunningPicked = m_stages == nullptr || m_stages->IsRunningPicked();
    std::string                                     pickedMachine   = (m_stages != nullptr) ? m_stages->GetPickedMachine() : std::string();
    std::string                                     currentMachine;
    std::vector<SettingsMachineStages::MachineSave> storedSaves;



    if (m_state == nullptr || m_host == nullptr)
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
        hr = m_host->ApplyMachineState (*m_state, currentJson, isResetQueued);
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

    // The CRT sliders, the text color and the printing page were already
    // changing the live prefs, and the store was writing their baselines in
    // every save. From StartSave the saves write the edits. One save covers
    // them all, since the whole file is written at once.
    if (m_prefs != nullptr && m_fs != nullptr)
    {
        HRESULT  hrSave   = S_OK;
        bool     hasEdits = m_edits.HasEdits();

        m_edits.StartSave();

        if (hasEdits)
        {
            hrSave = SavePrefs();
        }

        if (FAILED (hrSave))
        {
            savesRefused = true;
        }

        // After a save that worked, a Cancel that follows another round of
        // edits reverts to THIS committed state, not the pre-commit one.
        //
        // NOT after one that failed, though. The baselines are what Cancel
        // reverts to, so advancing them to values that never reached disk
        // leaves the sheet with nothing to go back to and the next launch
        // showing settings the user watched take effect and then lose.
        m_edits.FinishSave (hrSave);

        IGNORE_RETURN_VALUE (hrSave, S_OK);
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

                m_host->SyncPaddleSourceList();
            }
        }

        hrSave = SavePrefs();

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
    // POSTED, not shown. This runs inside MachineConfigSheet::OnOk, which has not
    // returned and so has not closed the sheet; a modal opened here would run
    // a nested message loop against a sheet still mid-commit.
    if (savesRefused)
    {
        m_host->PostNotification (SettingsSaveNotice::kpszNotSaved);
    }

    // The baseline is the running machine's monitor type, whichever machine
    // is picked.
    m_baselineColorMode = (m_stages != nullptr) ? (int) m_stages->GetRunningPrefs().colorMode
                                                : (int) m_state->GetPrefs().colorMode;

    currentMachine = TextEncoding::WideToNarrow (m_host->GetCurrentMachineName());

    // The switcher handles the ROM bootstrap modal and posts the
    // SwitchMachine command to the CPU thread, after every save above. A
    // pick of another machine switches to it, and a hardware-reset-requiring
    // edit power cycles the running one; the pick goes first because it's
    // the user's explicit choice.
    //
    // Neither is posted after a failed save. The machine is rebuilt from its
    // saved settings, so it would come up without the edits, and a power
    // cycle would discard the machine's memory for nothing.
    canRebuild = m_switcher != nullptr && !savesRefused;

    if (!isRunningPicked && !pickedMachine.empty())
    {
        // The previews go back to the running machine first, so after a
        // switch that is not posted, or one abandoned at a download, its
        // saved values are in effect.
        RestoreRunningPreviews();

        if (canRebuild)
        {
            m_switcher->DoMachineSelect (pickedMachine);
        }
    }
    else if (canRebuild && isResetQueued && !currentMachine.empty())
    {
        // The automatic state is of the machine as it was before the edit.
        m_host->DeleteAutoState();
        m_switcher->DoMachineSelect (currentMachine);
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

void MachineConfigApplyController::RestoreRunningPreviews()
{
    SettingsUiPrefs  runningPrefs;



    if (m_stages == nullptr || m_host == nullptr)
    {
        return;
    }

    runningPrefs = m_stages->GetRunningPrefs();

    m_host->SetColorModeLive ((int) runningPrefs.colorMode);

    if (m_onRestoreRunningSounds)
    {
        m_onRestoreRunningSounds (runningPrefs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cancel
//
//  Drops the staged machine settings, rolls back the preference edits that
//  took effect ahead of OK, restores the prior color mode in the shell, and
//  resets the preview state machine. Callers handle panel-visibility
//  themselves.
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::Cancel (SettingsPreviewController & preview)
{
    if (m_stages != nullptr)
    {
        m_stages->Clear();
    }

    // Controller edits never reached the service, so undoing them is only
    // putting the page's copies back.
    if (m_controllersState != nullptr)
    {
        m_controllersState->Revert();
    }

    // Roll back the live-preview edits across every monitor block, the text
    // color and the printing fields. The shader picks the restored CRT values
    // up on the next frame via the per-frame MakeCrtParams path.
    DiscardUnsavedEdits();

    if (m_host != nullptr && m_baselineColorMode >= 0)
    {
        m_host->SetColorModeLive (m_baselineColorMode);
    }

    preview.Reset();

    if (m_state != nullptr)
    {
        m_state->Cancel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::EndUnsavedEdits()
{
    m_edits.End();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiscardUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

void MachineConfigApplyController::DiscardUnsavedEdits()
{
    m_edits.Discard();
}
