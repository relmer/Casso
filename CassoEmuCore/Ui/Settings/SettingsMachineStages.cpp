#include "Pch.h"

#include "SettingsMachineStages.h"
#include "IMachineSettingsSource.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineStages::Bind (SettingsPanelState * state, IMachineSettingsSource * source)
{
    m_state  = state;
    m_source = source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Open
//
//  Load the running machine into the state when the window opens. Both ids
//  are set first, so the window opens on the running machine even when its
//  settings can't be read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsMachineStages::Open (const std::string & runningMachineId)
{
    HRESULT                    hr = S_OK;
    SettingsPanelState::Stage  stage;



    CBRA (m_state);

    m_runningMachine = runningMachineId;
    m_pickedMachine  = runningMachineId;
    m_stored.clear();

    hr = LoadStage (runningMachineId, stage);
    CHR (hr);

    m_state->ImportStage (stage);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Pick
//
//  Store the picked machine's stage and put the stage for `machineId` in the
//  state: the stored one when the machine was visited, or a new one loaded
//  from the source. The load comes first, so a failure changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsMachineStages::Pick (const std::string & machineId)
{
    HRESULT                    hr        = S_OK;
    SettingsPanelState::Stage  nextStage;
    StoredStage                leaving;
    auto                       found     = m_stored.end();



    CBRA (m_state);
    BAIL_OUT_IF (machineId == m_pickedMachine, S_OK);

    found = m_stored.find (machineId);

    if (found != m_stored.end())
    {
        nextStage = found->second.stage;
    }
    else
    {
        hr = LoadStage (machineId, nextStage);
        CHR (hr);
    }

    leaving.stage    = m_state->ExportStage();
    leaving.isEdited = m_state->IsDirty();

    m_stored.erase (machineId);
    m_stored[m_pickedMachine] = std::move (leaving);

    m_state->ImportStage (nextStage);
    m_pickedMachine = machineId;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRunningMachine
//
//  The new machine is loaded if it has not been visited, so its preferences
//  are available to a cancel. The id is set first, so it is correct even when
//  the settings can't be read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsMachineStages::SetRunningMachine (const std::string & machineId)
{
    HRESULT      hr        = S_OK;
    StoredStage  loaded;
    bool         isVisited = machineId == m_pickedMachine || m_stored.contains (machineId);



    m_runningMachine = machineId;

    BAIL_OUT_IF (isVisited, S_OK);

    hr = LoadStage (machineId, loaded.stage);
    CHR (hr);

    m_stored[machineId] = std::move (loaded);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadStage
//
//  Read a machine from the source and build its stage on a scratch state, so
//  the sheet's state is untouched until the load has succeeded.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsMachineStages::LoadStage (const std::string & machineId, SettingsPanelState::Stage & outStage)
{
    HRESULT                              hr          = S_OK;
    JsonValue                            defaultJson;
    JsonValue                            mergedJson;
    std::unique_ptr<SettingsPanelState>  scratch     = std::make_unique<SettingsPanelState>();



    CBRA (m_source);

    hr = m_source->LoadMachineSettings (machineId, defaultJson, mergedJson);
    CHR (hr);

    hr = scratch->LoadFromMachine (machineId, defaultJson, mergedJson);
    CHR (hr);

    outStage = scratch->ExportStage();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetEditedMachines
//
//  Every visited machine with unsaved edits: the stored machines flagged
//  when they were stored, and the picked machine when the state is dirty now.
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> SettingsMachineStages::GetEditedMachines() const
{
    std::set<std::string>  edited;
    bool                   isPickedDirty = false;



    for (const auto & [id, stored] : m_stored)
    {
        if (stored.isEdited)
        {
            edited.insert (id);
        }
    }

    isPickedDirty = m_state != nullptr && m_state->IsDirty();

    if (isPickedDirty)
    {
        edited.insert (m_pickedMachine);
    }

    return edited;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRunningPrefs
//
//  The running machine's staged preferences, from the state when it is
//  picked and from its stored stage otherwise.
//
////////////////////////////////////////////////////////////////////////////////

SettingsUiPrefs SettingsMachineStages::GetRunningPrefs() const
{
    SettingsUiPrefs  prefs;
    auto             found = m_stored.find (m_runningMachine);



    if (IsRunningPicked() && m_state != nullptr)
    {
        prefs = m_state->GetPrefs();
    }
    else if (found != m_stored.end())
    {
        prefs = found->second.stage.current.prefs;
    }

    return prefs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRunningSavedPrefs
//
////////////////////////////////////////////////////////////////////////////////

SettingsUiPrefs SettingsMachineStages::GetRunningSavedPrefs() const
{
    SettingsUiPrefs  prefs;
    auto             found = m_stored.find (m_runningMachine);



    if (IsRunningPicked() && m_state != nullptr)
    {
        prefs = m_state->ExportStage().original.prefs;
    }
    else if (found != m_stored.end())
    {
        prefs = found->second.stage.original.prefs;
    }

    return prefs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildSaves
//
//  Each edited stored stage is imported into a scratch state, which is
//  pointed at the machine's saved settings as they are now, so keys another
//  part of Casso wrote while the window was open are saved as they are on
//  disk.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineStages::BuildSaves (const RefreshFn & refresh, std::vector<MachineSave> & outSaves) const
{
    std::unique_ptr<SettingsPanelState>  scratch = std::make_unique<SettingsPanelState>();
    JsonValue                            freshJson;
    HRESULT                              hr      = S_OK;



    for (const auto & [id, stored] : m_stored)
    {
        MachineSave  save;



        if (!stored.isEdited)
        {
            continue;
        }

        scratch->ImportStage (stored.stage);

        freshJson = JsonValue();
        hr        = refresh ? refresh (id, stored.stage.defaultJson, freshJson) : E_NOTIMPL;

        if (SUCCEEDED (hr))
        {
            scratch->RefreshMergedJson (freshJson);
        }

        save.machineId   = id;
        save.savedJson   = scratch->BuildCurrentJson();
        save.defaultJson = stored.stage.defaultJson;

        outSaves.push_back (std::move (save));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Clear
//
//  Drop every stored stage, at Cancel and after OK.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineStages::Clear()
{
    m_stored.clear();
}
