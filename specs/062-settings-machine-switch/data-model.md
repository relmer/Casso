# Data Model: Settings Follow the Picked Machine

No saved format changes. Every type here lives only while the Settings window is open.

## `SettingsPanelState::Stage`

One machine's settings as loaded and as edited.

| Field | Type | Meaning |
|---|---|---|
| `machineName` | `std::string` | The machine id |
| `machineInfo` | `SettingsMachineInfo` | CPU, memory, and capability details read from the config |
| `defaultJson` | `JsonValue` | The shipped config |
| `mergedJson` | `JsonValue` | The shipped config with the user's saved changes |
| `original` | `Snapshot` | Settings as first loaded in this window |
| `current` | `Snapshot` | Settings as edited |

- `ExportStage() const` returns the state's contents as a `Stage`.
- `ImportStage (stage)` replaces the state's contents. The `SettingsConnectors` member is untouched, since it reads through the state.
- `LoadFromMachine` is how a new stage is first filled.

## `IMachineSettingsSource`

```cpp
virtual HRESULT LoadMachineSettings (const std::string & machineId,
                                     JsonValue         & outDefaultJson,
                                     JsonValue         & outMergedJson) = 0;
```

`SettingsMachineCatalog` implements it. A saved-settings read that fails returns the default document as the merged one, as today. A config that can't be found or parsed is a failure.

## `SettingsMachineStages`

| Member | Type | Meaning |
|---|---|---|
| `m_state` | `SettingsPanelState *` | The sheet's state, which has the picked machine's stage |
| `m_source` | `IMachineSettingsSource *` | Where a machine's settings are loaded from |
| `m_runningMachine` | `std::string` | Set once when the window opens |
| `m_pickedMachine` | `std::string` | Equal to `m_runningMachine` when the window opens |
| `m_stored` | `std::map<std::string, StoredStage>` | Every visited machine other than the picked one |

`StoredStage` is a `Stage` and an `isEdited` flag set when the stage was stored.

| Operation | Result |
|---|---|
| `Open (runningMachineId)` | Loads the running machine into the state and sets both ids. Clears `m_stored` |
| `Pick (machineId)` | See the state changes below |
| `GetPickedMachine()`, `GetRunningMachine()`, `IsRunningPicked()` | Queries |
| `GetEditedMachines()` | The ids of every visited machine with unsaved edits, the picked one included |
| `BuildSaves (refresh, outSaves)` | For every edited machine other than the picked one: its id, the document to save, and its default document. `refresh` returns a machine's saved settings as read now, for `RefreshMergedJson` |
| `GetRunningPrefs()` | The running machine's staged `SettingsUiPrefs`, from the state or from `m_stored`, for the previews |
| `Clear()` | Drops every stored stage, at Cancel and after OK |

### State changes on `Pick (machineId)`

| Case | State afterward |
|---|---|
| `machineId` is the picked machine | Nothing changes |
| `machineId` is in `m_stored` | The current stage is stored with `isEdited = state.IsDirty()`. The stored stage for `machineId` is imported and removed from `m_stored` |
| `machineId` is new and its load succeeds | The current stage is stored the same way. The state is loaded with `LoadFromMachine` |
| `machineId` is new and its load fails | Nothing changes, and the failure is returned |

Invariants: the picked machine is never in `m_stored`; every visited machine is the picked one or in `m_stored`; the running machine is always visited.

## `SettingsApplyController`

- `m_pendingMachine`, `StagePendingMachine`, and `GetPendingMachine` are removed.
- `Bind` takes a `SettingsMachineStages *`.
- `WillMachineChange()` is `!stages->IsRunningPicked()`.
- `CommitApply` order: save the stored edited stages; save the picked machine (live sink only when it is the running machine); global prefs, controllers, and theme as today; when switching, push the running machine's monitor type and drive sound levels, then `DoMachineSelect (picked)`; otherwise the existing reset path.
- `Cancel` also calls `stages->Clear()`.

## `HardwarePage`

| Member | Meaning |
|---|---|
| `m_machineDisplayNames` | The unmarked display names, in dropdown order |
| `m_editedMachines` | The ids last passed to `SetEditedMachines` |

`MakeMachineListLabel (displayName, isEdited)` is static and returns the dropdown text.
