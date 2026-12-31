#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"
#include "Ui/Settings/SettingsPanelState.h"

class IMachineSettingsSource;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsMachineStages
//
//  The staged settings of every machine visited while Machine configuration is
//  open. The sheet's SettingsPanelState has the picked machine's stage; every
//  other visited machine's stage is stored here, with whether it had unsaved
//  edits when it was stored. A stored stage can't change until it is picked
//  again, so that flag stays exact.
//
//  Pick loads a new machine before it changes anything. When the machine
//  can't be loaded, the picked machine, the state, and the stored stages are
//  as they were.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsMachineStages
{
public:
    // A stored machine's settings to save on OK.
    struct MachineSave
    {
        std::string  machineId;
        JsonValue    savedJson;
        JsonValue    defaultJson;
    };

    // Reads a machine's saved settings as they are on disk now, merged over
    // its default document.
    using RefreshFn = std::function<HRESULT (const std::string & machineId, const JsonValue & defaultJson, JsonValue & outMergedJson)>;

    void     Bind              (SettingsPanelState * state, IMachineSettingsSource * source);

    HRESULT  Open              (const std::string & runningMachineId);
    HRESULT  Pick              (const std::string & machineId);

    // The machine now running, after another part of Casso switched machines
    // while the window was open. The picked machine doesn't change.
    HRESULT  SetRunningMachine (const std::string & machineId);

    const std::string &    GetPickedMachine  () const { return m_pickedMachine; }
    const std::string &    GetRunningMachine () const { return m_runningMachine; }
    bool                   IsRunningPicked   () const { return m_pickedMachine == m_runningMachine; }
    std::set<std::string>  GetEditedMachines () const;
    SettingsUiPrefs        GetRunningPrefs   () const;

    // The running machine's preferences as loaded, without staged edits.
    SettingsUiPrefs        GetRunningSavedPrefs () const;

    // The document to save for every stored machine with unsaved edits,
    // built over its saved settings as `refresh` reads them now. A machine
    // whose refresh fails is built over the settings read when it was
    // loaded. The picked machine is not listed.
    void     BuildSaves        (const RefreshFn & refresh, std::vector<MachineSave> & outSaves) const;

    void     Clear             ();


private:
    struct StoredStage
    {
        SettingsPanelState::Stage  stage;
        bool                       isEdited = false;
    };

    HRESULT  LoadStage         (const std::string & machineId, SettingsPanelState::Stage & outStage);

    SettingsPanelState                  * m_state  = nullptr;
    IMachineSettingsSource              * m_source = nullptr;
    std::string                           m_runningMachine;
    std::string                           m_pickedMachine;
    std::map<std::string, StoredStage>    m_stored;
};
