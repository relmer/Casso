# Research: Settings Follow the Picked Machine

## R-001: One state object with a stage that moves in and out

**Decision**: Add a plain-data `SettingsPanelState::Stage` (machine name, machine info, default document, merged document, original snapshot, current snapshot). `ExportStage` returns a copy of it and `ImportStage` replaces the state's contents with one. The sheet has one `SettingsPanelState`, as today.

**Rationale**: Every page, `SettingsApplyController`, `SettingsMachineCatalog`, `SettingsDisplayCrtBridge`, and `SettingsDriveAudition` has a pointer or reference to the sheet's `m_state`. `SettingsPanelState` also has a `SettingsConnectors` member constructed with a reference to the state, so the state itself can't be copied or moved safely.

**Alternatives considered**: One `SettingsPanelState` per machine, with every page re-pointed on a pick. Rejected: more call sites change, a missed one edits the wrong machine, and the reference member makes a container of states awkward.

## R-002: `SettingsMachineStages` and a fakeable settings source

**Decision**: A new class `SettingsMachineStages` has the stage of every visited machine that is not picked, the picked machine id, and the running machine id. `Pick (machineId)` exports the current stage, then imports the stored stage for `machineId` or loads a new one through `IMachineSettingsSource::LoadMachineSettings (machineId, outDefaultJson, outMergedJson)`. `SettingsMachineCatalog` implements the interface with the code now in `LoadCurrentMachineIntoState`, taking the machine id as a parameter.

**Rationale**: The catalog reads files through `PathResolver` and `MachineConfigSource`, which a unit test may not do. With the interface, `SettingsMachineStages` is built alone with a fake source and an in-memory document, per the one-component rule.

**Alternatives considered**: Put the map in `SettingsApplyController`. Rejected: the controller is bound to `EmulatorShell` and has no tests, and the pick logic is the part most worth testing.

## R-003: A failed load changes nothing

**Decision**: `Pick` loads into a local stage first. Only after the load succeeds is the current stage exported and the new one imported. A failure returns the `HRESULT` and the picked machine, the state, and the stored stages are as they were. The sheet then selects the previous dropdown item and shows a message box parented to the Settings window.

**Rationale**: FR-006. `LoadCurrentMachineIntoState` fails silently today because the running machine's config always loads. A machine picked from the list can fail, and a silent failure would show one machine's tabs under another machine's name.

## R-004: Dirty is saved when a stage is stored

**Decision**: `Pick` stores `state.IsDirty()` beside each stage it stores. `GetEditedMachines` returns the stored machines whose flag is set, plus the picked machine when `state.IsDirty()` is true now.

**Rationale**: A stored stage can't change until it is picked again, so the flag is exact. `IsDirty` compares the current snapshot with the original, which is FR-009's comparison, and no second comparison function is needed.

## R-005: OK saves every edited stage, then switches

**Decision**: `SettingsMachineStages::BuildSaves` returns, for every edited machine other than the picked one, the machine id, the document to save, and its default document. `CommitApply` writes each with `UserConfigStore::SaveDelta`. Before building each document, the machine's saved settings are read again and passed to `RefreshMergedJson`, as `CommitApply` does for the one machine today. The picked machine is saved through the existing path: `Apply` with the live sink when it is the running machine, and `BuildCurrentJson` with `SaveDelta` and no sink when it is not. A failed save sets the existing `savesRefused` flag and the loop continues. The switch is posted after every save.

**Rationale**: FR-010, FR-014, FR-015, FR-017. The live sink changes the running emulator, so it must only see the running machine's edits. `BuildSaves` is data-in, data-out, so a test covers which machines are written.

**The running machine left behind**: When OK switches away from the running machine, its edits are saved without the sink. The machine is torn down by the switch, so applying them live first would do work that is thrown away.

## R-006: The picked machine replaces the pending machine

**Decision**: Remove `m_pendingMachine` and `StagePendingMachine`. `WillMachineChange` compares `SettingsMachineStages::GetPickedMachine` with the running machine id. `IsResetRequired` and `ShouldWarnBeforeOk` read `m_state`, which is the running machine's whenever no switch is pending.

**Rationale**: Two copies of the same choice could disagree. The OK label and pending notice rules (FR-016) fall out of the existing functions.

## R-007: Tab visibility on a pick

**Decision**: Factor the per-machine `Rebuild` calls at the end of `SettingsSheet::Show` into `RebuildMachinePages`, called from `Show` and from the pick handler. On a pick, the four `Update*TabVisibility` functions run with a flag that suppresses the tab sparkle and the Super Serial Card firmware prompt, and `m_serialCardOn` is set from the picked machine's stage.

**Rationale**: FR-003. `UpdateSerialTabVisibility` treats a card that is newly on as an edit and offers the firmware download. A pick of a machine whose card is already on is not an edit, and FR-005 bars a download on a pick. The sparkle draws attention to a tab that appears because of a setting on another tab; after a pick the whole tab strip is expected to change.

**Also**: `GetSerialFirmwareStatus` and `IsSerialFirmwareMissing` read the running machine's slots from `m_emuShell->GetMachine().GetConfig()`. They must read the staged hardware so they are right for a machine that is not running.

## R-008: Previews

**Decision**: On a successful pick, the sheet calls `SetColorModeLive` with the picked machine's staged monitor type and `SettingsDisplayCrtBridge::ReseedFromActiveMode`. `SettingsDriveAudition` gets a method that pushes the running machine's staged levels and mechanism to the engine; the sheet calls it when the running machine is picked again, and `CommitApply` calls it, with the running machine's monitor type, before a switch is posted. Cancel is the existing baseline restore. `SnapshotBaselines` runs once in `Show`, while the running machine is picked, and `CommitApply` advances `m_baselineColorMode` only from the running machine's stage.

**Rationale**: FR-019 through FR-022 and the owner's answer that the running machine previews the picked machine. `DoMachineSelect` can end without a switch when the user declines a ROM download; without the push ahead of it, the running machine would be left showing another machine's monitor type with the window already closed.

## R-009: Status read from live devices

**Decision**: The serial page's listen-problem callback and `HardwarePage::SetRunningCardChanges` apply only while the running machine is picked. `SetRunningCardChanges` already takes a machine id and hides its rows for any other machine. The listen-problem callback returns an empty problem when another machine is picked.

**Rationale**: FR-024.

## R-010: The mark in the machine dropdown

**Decision**: `HardwarePage::SetEditedMachines (ids)` rebuilds the dropdown's item text through a static `MakeMachineListLabel (displayName, isEdited)`, which appends a space and `(unsaved)`. The page has the unmarked display names in a member, and `GetSelectedMachineDisplayName` returns from that, so the confirmation and the pending notice never include the mark. The sheet's dialog tick calls `SetEditedMachines` when the set changes.

**Rationale**: FR-025, FR-026, SC-008. The tick already refreshes the pending notice and tab visibility, so no page needs a new edit callback.

**Alternatives considered**: A colored dot drawn by the combo box. Rejected: it needs a Dxui change and is not text.

## R-011: The Controllers tab

**Decision**: No change. `m_controllersState.SetMachineName` stays set from the running machine.

**Rationale**: The owner's answer, in the spec's Clarifications.
