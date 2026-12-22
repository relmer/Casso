# Tasks: Settings Follow the Picked Machine

**Input**: Design documents from `specs/062-settings-machine-switch/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/ui-contract.md, quickstart.md

**Base**: `060-ports-tab` at `3776db69a`. Merge `060-ports-tab` again before starting if it has moved.

**Tests**: Included. The constitution requires a unit test for each component.

**Format**: `[ID] [P?] [Story?] Description`. `[P]` marks tasks in different files with no dependency on an unfinished task. Every phase ends in a commit that builds and passes its touched tests. Paths are relative to `CassoEmuCore/Ui/Settings/` unless they start with another folder. Code comments don't cite this spec, its requirement ids, or these task ids.

## Phase 1: Setup

- [x] T001 Run `scripts/FetchRoms.ps1`, build Debug x64 with `scripts/Build.ps1`, and run the baseline classes with `scripts/RunTests.ps1`: `SettingsPanelStateTests`, `SettingsPanelSerialTests`, `SettingsPageEnablementTests`, `HardwarePageTests`, `PortsPageTests`, `StoragePageTests`, `PrintingPageTests`, `DisplayPageTests`

## Phase 2: Foundational - stages

**Purpose**: The staged copy of each visited machine and the pick, with no change to what the window does yet (FR-001, FR-006 through FR-009).

- [x] T002 Add `SettingsPanelState::Stage` to `SettingsPanelState.{h,cpp}` with the fields in data-model.md (`machineName`, `machineInfo`, `defaultJson`, `mergedJson`, `original`, `current`), `ExportStage() const`, and `ImportStage (const Stage &)`. Move `Snapshot` to the public section so `Stage` can contain it. `ImportStage` does not touch `m_connectors`
- [x] T003 [P] Add tests to `UnitTest/UiTests/SettingsPanelStateTests.cpp`: a stage exported from an edited //e state and imported into a second state has the same `BuildCurrentJson`, `IsDirty`, `RequiresReset`, and hardware list; importing a //c stage over a //e state changes `GetMachineName`, `HasBuiltInSerialPorts`, and `GetSerialPortDevice`; an imported unedited stage is not dirty
- [x] T004 [P] Create `IMachineSettingsSource.h` with `LoadMachineSettings (const std::string & machineId, JsonValue & outDefaultJson, JsonValue & outMergedJson)` returning `HRESULT`. Add it to `CassoEmuCore/CassoEmuCore.vcxproj`
- [x] T005 Create `SettingsMachineStages.{h,cpp}` per data-model.md: `Bind (state, source)`, `Open (runningMachineId)`, `Pick (machineId)`, `GetPickedMachine`, `GetRunningMachine`, `IsRunningPicked`, `GetEditedMachines`, `GetRunningPrefs`, and `Clear`. `Pick` loads a new machine into a local stage first and changes nothing when the load fails (research R-003). The stored flag is `state.IsDirty()` at the time the stage is stored (R-004). Add both files to `CassoEmuCore/CassoEmuCore.vcxproj`
- [x] T006 Add `UnitTest/UiTests/SettingsMachineStagesTests.cpp` with a fake `IMachineSettingsSource` that returns in-memory documents built from the embedded configs the other settings tests use, and counts its loads. Cover every row of data-model.md's `Pick` table: the picked machine again; a new machine; a stored machine, with its edit restored and no second load; a failed load, with the picked machine, the state's document, and the stored machines as they were. Cover `GetEditedMachines` for an edit on the picked machine, an edit on a stored machine, an edit changed back to its saved value, and no edits; `GetRunningPrefs` with the running machine picked and stored; `Clear`. Assert the fake's document list is not empty before using it. Add the file to `UnitTest/UnitTest.vcxproj`
- [x] T007 Stub `Pick` to return success without changing the state, confirm T006's tests fail, and restore it
- [x] T008 Build, run T003's and T006's classes, and commit `feat(settings): Add a staged copy for each machine visited`

**Checkpoint**: The stages are tested alone. The window works as it did.

## Phase 3: User Story 1 - See the picked machine's settings on every tab (P1)

**Goal**: A pick shows the picked machine on every per-machine tab.

**Independent Test**: Quickstart step 1 and step 8.

- [x] T009 [US1] Change `SettingsMachineCatalog.{h,cpp}` to implement `IMachineSettingsSource`: move the load pipeline of `LoadCurrentMachineIntoState` into `LoadMachineSettings`, taking the machine id, returning the failure of a config that can't be found, read, or parsed, and returning the default document as the merged one when the saved settings can't be read. Remove `LoadCurrentMachineIntoState`
- [x] T010 [US1] Add a `SettingsMachineStages` member to `SettingsSheet.{h,cpp}`, bind it to `m_state` and `m_catalog`, and call `Open` with the running machine id in `Show` where `LoadCurrentMachineIntoState` was called
- [x] T011 [US1] Factor the per-machine `Rebuild` calls at the end of `SettingsSheet::Show` into `SettingsSheet::RebuildMachinePages`: the Machine, Slots, Storage, serial card, Ports, CRT effects, and network pages, `m_printingPage->Sync`, and `m_crt.ReseedFromActiveMode`. Call it from `Show`. It does not rebuild the machine-independent pages: General, Theme, Screenshots, Controllers, and the Printing tab's print quality and printer sound controls are as they were after a pick (FR-004)
- [x] T012 [US1] Add a parameter to `UpdateDiskTabVisibility`, `UpdateSlotsTabVisibility`, `UpdateSerialTabVisibility`, and `UpdatePortsTabVisibility` in `SettingsSheet.cpp` for a pick: no sparkle, no Super Serial Card firmware prompt, and `m_serialCardOn` set from the picked machine's stage (research R-007)
- [x] T013 [US1] Change `GetSerialFirmwareStatus` and `IsSerialFirmwareMissing` in `SettingsSheet.cpp` to read the slots from `m_state.GetHardware()` in place of the running machine's config, so the status is right for a machine that is not running
- [x] T014 [US1] Add `SettingsSheet::OnMachinePicked (const std::string & machineId)` and call it from the `SetOnMachineSelected` callback: `m_stages.Pick`; on success, the four visibility updates with the pick parameter, `RebuildMachinePages`, `RefreshFocusOrder` for each rebuilt page, and `RefreshOkLabel`, with focus left on the machine dropdown (FR-002, FR-003, FR-027)
- [x] T015 [US1] On a failed pick in `OnMachinePicked`, select the previously picked machine in `HardwarePage`'s dropdown without raising the callback, and show the message box in contracts/ui-contract.md with `DxuiMessageBox`, parented to the sheet (FR-006). Add `HardwarePage::SelectMachine (const std::string & machineId)` to `HardwarePage.{h,cpp}` for this
- [x] T016 [US1] Return an empty problem from the serial page's `SetListenProblem` callback in `SettingsSheet.cpp` while `m_stages.IsRunningPicked()` is false, and pass `SetRunningCardChanges` the running machine id as today, so its rows are hidden for any other machine (FR-024)
- [x] T017 [P] [US1] Add tests to `UnitTest/UiTests/HardwarePageTests.cpp`: `SelectMachine` changes the dropdown's selected index and does not raise the machine-selected callback; `Rebuild` after the state imports a //c stage results in the //c's device tree
- [x] T018 [P] [US1] Add tests to `UnitTest/UiTests/PortsPageTests.cpp`, `StoragePageTests.cpp`, and `PrintingPageTests.cpp`: a page built on a //e state, then rebuilt after the state imports a //c stage, shows the //c's ports, drives, and printer connections, and its focusable controls are in reading order
- [x] T019 [US1] Build, run the touched classes and Phase 1's, and commit `feat(settings): Show the picked machine on every tab`

**Checkpoint**: Every per-machine tab follows the pick. OK and Cancel are not yet right for more than one machine; this goes to the owner with Phase 5, not sooner.

## Phase 4: User Story 2 - Edit more than one machine before OK (P1)

**Goal**: Unsaved edits come back when a machine is picked again, and edited machines are marked.

**Independent Test**: Quickstart step 2.

- [x] T020 [US2] Add to `HardwarePage.{h,cpp}`: a static `MakeMachineListLabel (const std::wstring & displayName, bool isEdited)` that appends a space and `(unsaved)` when `isEdited` is true; `m_machineDisplayNames` set in `SetMachineList`; `SetEditedMachines (const std::set<std::string> & machineIds)`, which sets the dropdown's item text and does nothing when the set equals `m_editedMachines`; and `GetSelectedMachineDisplayName` returning from `m_machineDisplayNames` (FR-025, FR-026)
- [x] T021 [P] [US2] Add tests to `UnitTest/UiTests/HardwarePageTests.cpp`: `MakeMachineListLabel` both ways; `SetEditedMachines` marks only the listed machines' items, clears a mark when a machine is no longer in the set, does not change the selected index, and does not raise the machine-selected callback; `GetSelectedMachineDisplayName` returns the unmarked name for a marked item
- [x] T022 [US2] Call `m_hardwarePage->SetEditedMachines (m_stages.GetEditedMachines())` from the dialog tick in `SettingsSheet.cpp`, beside `UpdateRestartNotice`
- [x] T023 [US2] Build, run `HardwarePageTests` and `SettingsMachineStagesTests`, and commit `feat(settings): Mark machines that have unsaved changes`

**Checkpoint**: Edits to several machines are staged and visible. Nothing saves them all yet.

## Phase 5: User Story 3 - OK saves every visited machine and switches to the picked one (P1)

**Goal**: OK saves every edited machine and switches to the picked one. Cancel discards every stage.

**Independent Test**: Quickstart steps 3, 4, and 5.

- [x] T024 [US3] Add `SettingsMachineStages::BuildSaves` to `SettingsMachineStages.{h,cpp}`: for every stored machine whose flag is set, call the `refresh` function for that machine's saved settings as read now, apply it with `RefreshMergedJson` on a scratch `SettingsPanelState` that imported the stage, and append the machine id, `BuildCurrentJson`, and the default document to `outSaves`. A `refresh` that fails uses the stage's merged document. The picked machine is not in the list (research R-005)
- [x] T025 [P] [US3] Add tests to `UnitTest/UiTests/SettingsMachineStagesTests.cpp`: `BuildSaves` lists exactly the edited stored machines; each document has that machine's edit and not another machine's; a key present only in the refreshed document is in the saved document; a failed refresh for one machine does not drop the others; with no edited stored machine the list is empty
- [x] T026 [US3] Change `SettingsApplyController.{h,cpp}`: `Bind` takes a `SettingsMachineStages *`; remove `m_pendingMachine`, `StagePendingMachine`, and `GetPendingMachine`; `WillMachineChange` returns `!m_stages->IsRunningPicked()`; update `ClearPending` and `Cancel`, and call `m_stages->Clear()` in `Cancel` (FR-018, research R-006)
- [x] T027 [US3] Change `SettingsApplyController::CommitApply`: write each `BuildSaves` entry with `UserConfigStore::SaveDelta`, setting `savesRefused` on a failure and continuing; save the picked machine through `m_state->Apply` with `SettingsApplyAdapter` only when the running machine is picked, and through `BuildCurrentJson` and `SaveDelta` otherwise; advance `m_baselineColorMode` only from the running machine's stage; post `DoMachineSelect` with the picked machine after every save; call `m_stages->Clear()` at the end (FR-010, FR-013, FR-014, FR-015, FR-017)
- [x] T028 [US3] Update `SettingsSheet.cpp` for the removed functions: the `SetOnMachineSelected` callback, `OnOk`, `UpdateRestartNotice`, and `RefreshOkLabel` read the picked machine through `m_apply.WillMachineChange()` and `m_hardwarePage->GetSelectedMachineDisplayName()`. Confirm `OnOk` returns the canceled result and saves nothing after No in the switch confirmation (FR-011, FR-012, FR-016)
- [x] T029 [US3] Build, run `SettingsMachineStagesTests` and the Phase 1 classes, and commit `feat(settings): Save every machine changed in Settings on OK`

**Checkpoint**: The three P1 stories work together. This is the first point to show the owner.

## Phase 6: User Story 4 - Preview the picked machine's monitor type and drive sounds (P2)

**Goal**: The running machine previews the picked machine's monitor type and drive sounds, and every exit undoes the preview.

**Independent Test**: Quickstart steps 6 and 7.

- [x] T030 [US4] In `SettingsSheet::OnMachinePicked`, after a successful pick, call `m_emuShell->GetRenderer().SetColorModeLive` with the picked machine's staged `colorMode` (FR-020)
- [x] T031 [US4] Add `SettingsDriveAudition::PushPrefs (const SettingsUiPrefs & prefs)` to `SettingsDriveAudition.{h,cpp}`, which pushes the given motor, head, and door levels, pans, and mechanism to the engine through the existing `Push`. Call it from `OnMachinePicked` with `m_stages.GetRunningPrefs()` when the running machine is picked again and the audition is dirty (FR-021, FR-022)
- [x] T032 [US4] In `SettingsApplyController::CommitApply`, when OK switches machines, set the live monitor type and drive sound levels from the running machine's stage before `DoMachineSelect`, so a switch abandoned at a download ends with the running machine's saved values (research R-008). Pass the audition to the controller through `Bind` or a callback, as `onChromeThemeChanged` is passed
- [x] T033 [US4] Confirm in `SettingsApplyController::Cancel` and `SettingsSheet::OnCancel` that the monitor type baseline and `m_audition.RevertIfDirty` restore the running machine whichever machine is picked, and that `SnapshotBaselines` runs only in `Show` (FR-019). Search the pages and `SettingsSheet.cpp` for any other call that changes the running emulator ahead of OK, and make each one do nothing while `m_stages.IsRunningPicked()` is false (FR-023)
- [x] T034 [P] [US4] Add a test to `UnitTest/UiTests/DisplayPageTests.cpp`: the monitor type control shows the //c's staged value after the state imports a //c stage and the page is rebuilt, and an edit then changes only that stage
- [x] T035 [US4] Build, run the touched classes, and commit `feat(settings): Preview the picked machine's monitor type`
- [x] T041 Add a static `SettingsApplyController::GetSheetTitle (const std::wstring & machine, bool isRunning)` and `SettingsSheet::RefreshTitle`, called at open, on a pick, and on the dialog tick, and a test of the title text in `UnitTest/UiTests/SettingsPanelStateTests.cpp` (FR-028)
- [x] T042 Mark the running machine in `HardwarePage::MakeMachineListLabel`, widen the dropdown for the longest label, and add tests to `UnitTest/UiTests/HardwarePageTests.cpp` (FR-029)
- [x] T043 Factor `SettingsSheet::ShowPickedMachine` out of `OnMachinePicked` and update everything in it under one `PaintBatch` (FR-030)

**Checkpoint**: All four stories work.

## Phase 7: Documentation and verification

- [x] T036 Search `docs/`, `README.md`, and the walkthroughs under `specs/053-walkthroughs` for text about picking a machine in Settings only staging a switch, and correct it
- [x] T037 With the owner's approval to open Casso, walk quickstart.md with `CASSO_PROFILE_DIR` set to an empty folder and `--title` set to the session title: every step, and the keyboard walk of every tab after a pick of every machine. Time a pick against SC-005. Capture the Machine tab with a marked machine and the load-failure message box for the owner's review of the wording. Closed by the owner on 2026-12-22 after a walk in the app
- [x] T038 Run the full unit tests with `scripts/RunTests.ps1 -Build` and `scripts/CheckStyle.ps1 -Mode Tree`, and fix what they find
- [x] T039 Add the `CHANGELOG.md` entry and update `README.md` where it covers the Settings window's machine list
- [x] T040 Commit, push `062-settings-machine-switch`, and report the branch, what was verified, and what is left. Merge only with the owner's approval, into the branch `060-ports-tab` has merged into by then

## Dependencies

```text
Phase 1 -> Phase 2 -> Phase 3 (US1) -> Phase 4 (US2) -> Phase 5 (US3) -> Phase 6 (US4) -> Phase 7
```

- US2 depends on US1 for the pick. US3 depends on US1, and on US2 only for the mark going away at OK. US4 depends on US1 for the pick and on US3 for the OK path.
- After Phase 3 alone, OK saves only the picked machine, so Phases 3 through 5 go to the owner together.

## Parallel Work

T003 with T004; T017 with T018; T021 with T020's review; T025 with T026; T034 with T030 through T033. One session does the work, so these only indicate freedom in the order.

## Implementation Strategy

Phases 1 through 5 are the P1 stories and are reviewed as one piece at the end of Phase 5. Phase 6 adds the previews. Phase 7 is the walk in the app, the full test run, and the changelog.
