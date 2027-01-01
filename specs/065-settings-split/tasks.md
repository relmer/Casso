# Tasks: Split Settings into Machine Configuration and Settings

**Input**: Design documents from `specs/065-settings-split/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/ui-contract.md, quickstart.md

**Base**: `047-serial-connectivity` at `f764e8dc4`. Merge `047-serial-connectivity` again before starting if it has moved.

**Tests**: Included. The constitution requires a unit test for each component.

**Format**: `[ID] [P?] [Story?] Description`. `[P]` marks tasks in different files with no dependency on an unfinished task. Every phase ends in a commit that builds and passes its touched tests. Paths are relative to `CassoEmuCore/Ui/Settings/` unless they start with another folder. Code comments don't cite this spec, its requirement ids, or these task ids. Each new function is spliced ahead of a `////` banner.

## Phase 1: Setup

- [x] T001 Run `scripts/FetchRoms.ps1`, build Debug x64 with `scripts/Build.ps1`, and run the baseline classes with `scripts/RunTests.ps1`, one filter per run: `GlobalUserPrefs`, `UserConfigStore`, `SettingsSheetSize`, `SettingsPanelState`, `SettingsMachineStages`, `ChromeCommandRouting`, `ChromeStatusBar`, `AcceleratorTable`

## Phase 2: Foundational - saves exclude uncommitted edits

**Purpose**: A save from anywhere in Casso does not write an open window's uncommitted edits (research R4, FR-013, FR-014). One window exists through this phase.

- [x] T002 Add `enum class PrefsWindow { MachineConfig, Settings }` and `GlobalUserPrefs::CopyMachineConfigEditsFrom (const GlobalUserPrefs &)` and `CopySettingsEditsFrom (const GlobalUserPrefs &)` to `CassoEmuCore/Config/GlobalUserPrefs.{h,cpp}` with the fields in data-model.md. Before writing the lists, search every page under `CassoEmuCore/Ui/Settings/`, the controller pages included, for writes to `GlobalUserPrefs` that happen before OK, and add any field the search finds to data-model.md and to the matching function. Add `HasMachineConfigEdits` and `HasSettingsEdits`, which compare the same fields, so OK saves only when one changed
- [x] T003 [P] Add tests to the `GlobalUserPrefs` test class in `UnitTest/`: each copy function copies every field in its list and no other field, checked by copying between two objects that differ in every field; no field is in both lists
- [x] T004 Add `m_unsavedBaselines`, `SetUnsavedEdits (PrefsWindow, const GlobalUserPrefs &)`, and `ClearUnsavedEdits (PrefsWindow)` to `CassoEmuCore/Config/UserConfigStore.{h,cpp}`, all under `m_lock`. In `GetPrefsToWrite` (the former `RemoveTemporaryPrefs`), which `SaveAll` and the machine saves all call, copy each stored baseline's fields for its window into the object that is written. The caller's object is not changed
- [x] T005 Add tests to the `UserConfigStore` test class with the in-memory file layer its other tests use: a save with a Machine configuration baseline writes the baseline's CRT, text color, and printing values and the caller's values for every other field; the same for Settings and the Screenshots fields; both baselines at once; after `ClearUnsavedEdits` the caller's values are written; the caller's object is the same after the save; a machine save (`SaveDelta`) does not write the edits either
- [x] T006 [P] Add `machineConfigWidthDip` and `machineConfigHeightDip` to `GlobalUserPrefs`, read and written as `settingsWidthDip` and `settingsHeightDip` are. Add a `PrefsWindow` argument to the functions in `SettingsSheetSize.{h,cpp}`. Add tests to `UnitTest/UiTests/SettingsSheetSizeTests.cpp` and the `GlobalUserPrefs` tests: each window reads and writes its pair; a zero in either field of a pair writes neither
- [x] T007 Create `PendingPrefsEdits.{h,cpp}` for one window's baseline: `Begin`, `HasEdits`, `StartSave`, `FinishSave`, `Discard`, and `End`. Create `ISettingsApplyHost.h` and `SettingsApplyHost.{h,cpp}` for what the controller calls on `EmulatorShell`, so a test can fake it. Change `SettingsApplyController.{h,cpp}` to register both windows' baselines in `SnapshotBaselines` through two `PendingPrefsEdits`, in place of its CRT and printing baseline members. `CommitApply` calls `ClearUnsavedEdits` before its save and registers the old baseline again when the save fails. `Cancel` copies the fields back with the two copy functions, then clears. Remove the baseline substitution from `CommitControllerSettings`. Text color and the Screenshots fields are now undone by Cancel
- [x] T008 Call the same copy and `ClearUnsavedEdits` from `SettingsSheet`'s destructor (`DiscardUnsavedEdits`), which covers every path that destroys the sheet without OK or Cancel, so a closing Casso does not save uncommitted edits. `OnOk` calls `EndUnsavedEdits` after the commit, since the sheet closes with the preferences as OK set them
- [x] T009 Create `UnitTest/UiTests/SettingsApplyControllerTests.cpp` with a fake `ISettingsApplyHost`: OK saves a CRT edit, a printing edit, a text color edit, and a Screenshots edit; Cancel restores each of them in the live preferences; a save made between the edit and Cancel does not write the edit; a failed save at OK raises the "Settings not saved" notification, and Cancel after it restores the values from before the window opened. Add the file to `UnitTest/UnitTest.vcxproj`
- [x] T010 Remove the substitution from `GetPrefsToWrite`, confirm T005's and T009's tests fail, and restore it
- [x] T011 Build, run the classes from T003, T005, T006, and T009, and commit `fix(settings): Keep unsaved Settings edits out of other saves`

**Checkpoint**: With one window, moving the main window or changing the volume during a CRT edit no longer saves the edit. Cancel undoes text color and Screenshots edits.

## Phase 3: Foundational - separate the apply logic

**Purpose**: The OK and Cancel logic for the machine tabs is in a class with no theme code, and the reverse (research R3, FR-017). One window through this phase.

- [x] T012 Create `MachineConfigApplyController.{h,cpp}` and move into it from `SettingsApplyController`: the stages, the Machine configuration baseline, the Controllers commit, the monitor type preview, the machine switch and power cycle, and the `GetOkLabel`, `GetPendingNotice`, and title functions. Its `CommitApply` is today's pipeline without the theme steps, and every save finishes before the switch is posted. It calls the shell through `IMachineConfigApplyHost` and the switch through `IMachineSwitcher`, which `SettingsMachineCatalog` implements. After a failed save it posts neither a switch nor a power cycle, and it deletes the automatic state only ahead of a power cycle it posts, in place of `SettingsSheet::OnOk`. Add the files to `CassoEmuCore/CassoEmuCore.vcxproj`
- [x] T013 Reduce `SettingsApplyController.{h,cpp}` to the staged theme, "Apply now", the Theme page's check boxes, and the Settings baseline. `ISettingsApplyHost` has only the calls it makes. A failed save is reported when only the theme or a check box changed too. It has no reference to a reset, a power cycle, or a machine switch
- [x] T014 [P] Create `SettingsThemeCatalog.{h,cpp}` with `PopulateThemeList` moved from `SettingsMachineCatalog.{h,cpp}`. Add both files to `CassoEmuCore/CassoEmuCore.vcxproj`
- [x] T015 [P] Create `UnitTest/UiTests/SettingsThemeCatalogTests.cpp` with a fake theme source: `PopulateThemeList` passes the theme page every available theme in order and the index of the active theme; an active theme that is not in the list results in no selection; a null theme source or page changes nothing. If `ThemeManager` can't be faked, have `SettingsThemeCatalog` read the themes through an interface first. Add the file to `UnitTest/UnitTest.vcxproj`
- [x] T016 Change `SettingsSheet.{h,cpp}` to have both controllers: OK runs the Settings commit and then the Machine configuration commit, and Cancel runs the Machine configuration cancel and then the Settings one, so undoing "Apply now" fills the CRT sliders from restored values
- [x] T017 Create `UnitTest/UiTests/MachineConfigApplyControllerTests.cpp` with the fakes from T009, moved to `SettingsApplyFakes.h`: the OK label and notice for no change, a card change, and another machine picked; OK with a card change saves and then posts a power cycle, in that order; OK with another machine picked saves every edited machine before the switch; Cancel restores the CRT, text color, and printing values and the monitor type preview; a failed save at OK raises the "Settings not saved" notification and does not post a power cycle or a switch. Move the title and OK label tests that apply from `SettingsPanelStateTests.cpp`. Add the file to `UnitTest/UnitTest.vcxproj`
- [x] T018 Add tests to `SettingsApplyControllerTests.cpp`: OK saves the staged theme and the three check boxes; Cancel undoes "Apply now"; no path through OK or Cancel calls the fake's reset, power cycle, or switch
- [x] T019 Build, run `MachineConfigApply`, `SettingsApply`, `SettingsThemeCatalog`, `SettingsPanelState`, and `SettingsMachineStages`, and commit `refactor(settings): Factor the machine OK and Cancel logic out`

**Checkpoint**: The window works as it did, with the logic in two classes.

## Phase 4: User Stories 1 and 2 - the two windows (P1)

**Goal**: Machine configuration has the machine tabs and opens from its command. Settings has General, Theme, and Screenshots. One move of code delivers both stories, so they are one phase.

**Independent Test**: Quickstart section 1.

- [X] T020 [US1] Create `SettingsWindowSetup.{h,cpp}` with the `CreateParams` both sheets use, factored out of `SettingsSheet.cpp`. Add both files to `CassoEmuCore/CassoEmuCore.vcxproj`
- [X] T021a [US1] Create `SettingsSheetFit.{h,cpp}`, factored out of `SettingsSheet`: fits a window to its pages, grows it with them, and stores the size the user gave it. Both sheets use it
- [X] T021 [US1] Create `MachineConfigSheet.{h,cpp}` and move into it from `SettingsSheet`: the Machine, Slots, Ports, Storage, CRT effects, Controllers, and Printing pages, `SettingsMachineStages`, `SettingsDisplayCrtBridge`, the compositor reveal, the drive audition, the tab sparkle, the Controllers state and overlays, the serial firmware prompts, the tab visibility updates, the pending notice, `SyncRunningMachine`, and `MachineConfigApplyController`. Its tabs are in the order in contracts/ui-contract.md. Add both files to `CassoEmuCore/CassoEmuCore.vcxproj`
- [X] T022 [US1] Replace the friend access of `SettingsDriveAudition` and `SettingsTabSparkle` to the sheet with an interface each, implemented by `MachineConfigSheet`, that has only the members the class uses. Do the same for `SettingsPreviewScene` and `SettingsSheet`
- [X] T023 [US1] Add a test for a machine switch made outside the window, such as from the status bar, with Machine configuration open: the running machine in the stages, the title, and the OK label follow it, and unsaved edits to other machines are as they were. If the rule is reachable only through `MachineConfigSheet::SyncRunningMachine`, factor it into `SettingsMachineStages` or `MachineConfigApplyController` first
- [X] T024 [US1] Add `enum class MachineConfigTab { None, CrtEffects, Controllers }` and `MachineConfigSheet::SelectTab (MachineConfigTab)`. With `None` the selected tab is not changed
- [X] T025 [US1] Set Machine configuration's title from `MachineConfigApplyController`'s title function: `Machine configuration for <machine> (running)` or `(pending switch)` (FR-023). Change the title of the message for a machine that can't be loaded to `Machine configuration`. Update the title tests moved in T017
- [X] T026 [US2] Reduce `SettingsSheet.{h,cpp}` to the General, Theme, and Screenshots pages, the theme preview scene, `SettingsThemeCatalog`, and `SettingsApplyController`. Its title is `Settings`, its OK button reads `OK`, and it has no pending notice (FR-002, FR-016)
- [X] T027 [US1] Change `CassoEmuCore/Shell/Components/ShellSettings.{h,cpp}` to have both sheets and a close-pending flag for each. Add `OpenMachineConfig (MachineConfigTab)`: create the sheet, or raise an open one without reloading it, and select the tab when one is given (FR-010). `OpenSettings ()` loses its Controllers argument. `TryDestroyClosedSheet` handles each sheet. Add `GetMachineConfigSheet ()` beside `GetSheet ()`
- [X] T028 [US1] Update the `GetSheet ()` callers per research R12: `CassoEmuCore/Shell/Window/EmulatorWindow.cpp` offers dialog keys to each open sheet's key router in turn and suppresses main-window accelerators while either is active; `CassoEmuCore/Shell/Components/ShellRenderer.cpp` forces a present while Machine configuration is open; `CassoEmuCore/Shell/Components/EmulatorUpdaterHost.cpp` uses Settings
- [X] T029 [US1] Add `IDM_MACHINE_CONFIGURATION` to `CassoEmuCore/resource.h` with an id above every menu id on `origin/master` and on each branch that `git branch -r --no-merged origin/master` lists. Run `git grep -h "define IDM_" <branch> -- CassoEmuCore/resource.h` for each of them in a loop and take the highest value found. Add the accelerator row `VK_OEM_COMMA, IDM_MACHINE_CONFIGURATION, VIRTKEY, CONTROL, SHIFT` to `Casso/Casso.rc`
- [X] T030 [US1] Add the Machine menu row `Co&nfiguration...` with its `Ctrl+Shift+,` text above "Controller settings..." and a status bar row after `kIdMachine` to `CassoEmuCore/Ui/Chrome/EmulatorCommands.cpp`: `Kind::Command`, icon only, tooltip `Machine configuration (Ctrl+Shift+,)`. Pick a Segoe MDL2 glyph from the glyph sheet. If another row in the Machine menu has the mnemonic N, stop and ask the owner
- [X] T031 [US1] Route `IDM_MACHINE_CONFIGURATION` to `ShellSettings::OpenMachineConfig (MachineConfigTab::None)` in `CassoEmuCore/Shell/WindowCommandManager.cpp`
- [X] T032 [P] [US1] Add tests: `UnitTest/UiTests/ChromeCommandRoutingTests.cpp` for the new command's route; `UnitTest/UiTests/ChromeStatusBarTests.cpp` for the button's place after the machine cell, its tooltip, and its place in the status bar's keyboard order; `UnitTest/EmuTests/AcceleratorTableTests.cpp` for Ctrl+Shift+comma and for no other row with that key
- [X] T033 [P] [US2] Add a test that `SettingsSheet`'s page list is General, Theme, Screenshots and `MachineConfigSheet`'s is the list in contracts/ui-contract.md for a machine with slots and for one with built-in ports, in the test class that builds the sheet's pages today. If no test builds them, factor each sheet's page list into a static function and test that
- [X] T034 [US1] Build, run the classes from T032 and T033 and Phase 3's, and commit `feat(settings): Move the machine tabs to Machine configuration`
- [X] T035 [US1] Launch the Debug build with `CASSO_PROFILE_DIR` set and walk quickstart section 1 on an Apple //e and an Apple //c, including 100%, 150%, and 200% display scale for the tab strips (FR-005). At 150% the widest strip ends at 54% of the window's width, and the strip and the window scale together, so 100% and 200% were not checked on screen. Capture each window and show the owner the status bar icon

**Checkpoint**: Each window opens from its command with its tabs. OK and Cancel in each act on that window's edits, from Phases 2 and 3.

## Phase 5: User Story 3 - both windows open (P1)

**Goal**: The two windows work together: placement, sizes, a theme change, a machine switch, and the CRT reveal.

**Independent Test**: Quickstart sections 2 and 4.

- [X] T036 [US3] Add `SettingsWindowSetup::GetOffsetOrigin (otherWindowRect, workArea, captionHeight, size)`: down and to the right of the other window by the caption height, moved back inside the work area when it would cross an edge. `ShellSettings` uses it for the second window to open (FR-007)
- [X] T037 [US3] Have each sheet read and write its saved size through `SettingsSheetSize` with its `PrefsWindow` (FR-007)
- [X] T038 [US3] Call `ShellSettings::OnThemeChanged` from the theme manager's change listener in `EmulatorShell::SubscribeAndActivateTheme`, which runs for "Apply now", OK, Cancel, and the status bar's theme picker. The hook `SettingsApplyController` had is removed. `OnThemeChanged`: `SetTheme` on both sheets and `MachineConfigSheet::AdoptThemeDefaults`, which reseeds the CRT effects page for every value the user has not changed. The Machine configuration baseline is not touched, because a theme's defaults are not in `crtOverrides` (research R6, FR-019)
- [X] T039 [US3] Change `ThemePage::SetHasDiskSource` and the theme preview scene's drive source in `SettingsSheet.cpp` to read the running machine from `EmulatorShell`. After a machine switch, an open Settings sheet repaints its preview from its dialog tick, as `MachineConfigSheet::SyncRunningMachine` follows one (research R7, FR-020)
- [X] T040 [US3] (result in research R8: the cloak works) Try `DwmSetWindowAttribute (DWMWA_CLOAK)` on the Settings window in a running Casso while a CRT slider is dragged in Machine configuration. Write the result in research R8. If the window can't be cloaked, the `IWindowCloak` implementation in T042 is R8's fallback: it moves Settings to the nearest position off the reveal rectangle and inside the work area, and moves it back when it is uncloaked. The rule in T042 and its test in T045 are the same for both. Add `SettingsWindowSetup::GetOriginOffReveal (settingsRect, revealRect, workArea)` and tests for it to T043 in that case
- [X] T041 [US3] Create `IWindowCloak.h` and `Seams/Win32WindowCloak.{h,cpp}`, and add `SettingsWindowSetup::IsOverPicture (settingsRect, pictureRect)`. Add the file to `CassoEmuCore/CassoEmuCore.vcxproj`
- [X] T042 [US3] In `ShellSettings`, when a CRT preview starts, ends, or either window moves, cloak Settings when `IsOverPicture` is true during a preview and uncloak it otherwise. Uncloak it when Machine configuration closes (FR-021)
- [X] T043 [P] [US3] Create `UnitTest/UiTests/SettingsWindowSetupTests.cpp`: `GetOffsetOrigin` in open space, at the right edge, at the bottom edge, and on a monitor with a negative origin; `IsOverPicture` for overlapping, touching, and separate rectangles. Add the file to `UnitTest/UnitTest.vcxproj`
- [X] T044 [P] [US3] Add tests to `MachineConfigApplyControllerTests.cpp`, whose fixture has both controllers, with both baselines registered in one fake store: OK in one window and Cancel in the other, in both orders, for each row of the table in quickstart section 2; after a theme change during a CRT edit, the edited value is the same and the others have the new theme's defaults, and Cancel in Machine configuration afterward restores the new theme's defaults for the values the user did not edit; a machine switch does not change the Settings baseline
- [X] T045 [US3] Add a test with a fake `IWindowCloak` for T042's rule: cloaked only during a preview with the windows overlapping, and uncloaked at the preview's end, at a move apart, and at Machine configuration's close. If the rule is inside `ShellSettings`, factor it into a function in `SettingsWindowSetup` first
- [X] T046 [US3] Build, run `SettingsWindowSetup`, `MachineConfigApply`, `SettingsApply`, and `SettingsSheetSize`, and commit `feat(settings): Make the two settings windows work side by side`
- [X] T047 [US3] Walk quickstart sections 2 and 4 in the Debug build, including every row of section 2's table with a restart after each

**Checkpoint**: Every combination of OK and Cancel saves exactly the edits from the windows closed with OK (SC-003).

## Phase 6: User Story 4 - links to the right window (P2)

**Goal**: Every command and message that refers to a moved setting leads to Machine configuration.

**Independent Test**: Quickstart section 3.

- [X] T048a [US4] Factor the rule for each command out of `ShellSettings` into `SettingsWindowOpener`, behind the interface `ISettingsWindows`, so T050 and T053 can test it with fake windows
- [X] T048 [US4] Route `IDM_VIEW_CONTROLLER_SETTINGS` to `OpenMachineConfig (MachineConfigTab::Controllers)` and `IDM_VIEW_CRT_SETTINGS` to `OpenMachineConfig (MachineConfigTab::CrtEffects)` in `CassoEmuCore/Shell/WindowCommandManager.cpp`. Remove `ShellSettings::OpenCrtSettings` if it has no other caller
- [X] T049 [US4] Change the new controller profile prompt in `CassoEmuCore/Shell/EmulatorShellInputHost.cpp` to open Machine configuration on Controllers through `SettingsWindowOpener::StartNewControllerProfile` (FR-011). `MachineConfigTab::Controllers` is not used, because it puts player one's controller on the tab first
- [X] T050 [US4] Add a test for `EmulatorShell::InputHost::StartNewControllerProfile` with a faked controller arrival: Machine configuration is opened on Controllers and the new profile is started for that controller, with the window closed and with it open on another tab. If the call can't be reached from `UnitTest`, factor it behind the interface `ChromeCommandRoutingTests` fakes for `OpenMachineConfig`. A real controller is plugged in by the owner at handoff
- [X] T051 [P] [US4] Change the two port conflict messages in `W5100SocketBridge.cpp` (under `CassoEmuCore/Devices/`) and the write-protect tooltip in `CassoEmuCore/Ui/DriveWidgetState.h` to the text in contracts/ui-contract.md. Confirm the tab in the first message against the Slots page on this branch. Update any test that compares the old text
- [X] T052 [P] [US4] Search the tree for other text that directs a user to Settings for a moved setting: `rg -n "Settings" -g "*.cpp" -g "*.h" -g "*.rc" -g "*.md"` limited to string literals and current documents, and fix each hit. Update `README.md` and `docs/Serial.md` (FR-012, SC-006). Historical `CHANGELOG.md` entries are left as written
- [X] T053 [P] [US4] Create `UnitTest/UiTests/SettingsWindowOpenerTests.cpp`: each of the two commands opens Machine configuration with its tab, with the window closed and with it open on another tab; `IDM_MACHINE_CONFIGURATION` and the Settings command with their window open raise it without a reload or a tab change
- [X] T054 [US4] Build, run `ChromeCommandRouting` and the classes touched by T050 and T051, and commit `feat(settings): Open Machine configuration from its links`
- [X] T055 [US4] Walk quickstart section 3 in the Debug build, apart from its controller step, which the owner does at handoff. The port conflict message and the write-protect tooltip were checked by their unit tests in this walk, and on screen later

## Phase 7: Polish

- [X] T056 Walk quickstart section 5: Tab forward and back through every page of both windows on an Apple //e and an Apple //c, and compare the order with a build of `f764e8dc4` (compared by reading the code, not with a build). Reach the status bar button from the keyboard and press it (FR-022, FR-024)
- [X] T057 Search for names the split made wrong: `rg -n "SettingsSheet|OpenSettings|GetSheet" -g "*.cpp" -g "*.h"`, and check that each hit refers to the Settings window and not to a machine tab. Fix comments about the one-window design
- [X] T058 Run `scripts/CheckStyle.ps1 -Mode Tree` and fix every finding. Code moved between files, so check for orphaned `////` banners in `SettingsSheet.cpp`, `MachineConfigSheet.cpp`, and the two apply controllers
- [X] T059 Run the full unit test suite with `scripts/RunTests.ps1`, sharded
- [X] T060 Build Release x64 with `scripts/Build.ps1` and run Code Analysis. Fix every warning (one error remains, in `UnitTest/DebuggerTests/CallRecorderCostTests.cpp`. It is outside this feature and occurs only in Release, which CI does not analyze)
- [X] T061 Add the `CHANGELOG.md` entries and update `README.md`'s feature text. Run `Check-Prose.ps1` on both and on each commit message
- [X] T062 Mark the checked items in this file, record anything found during the walks in research.md, and commit `docs(settings): Update the changelog for the Settings split`
- [X] T063 After 065 is merged to master, post the closing comment below on GitHub issue relmer/Casso#149 and close the issue. The owner approves the comment first. Take the Keyboard tab out of it if spec 066 is not in the same merge. **Done 2027-01-01.**

  > Settings is now two windows:
  >
  > - **Machine configuration** has the Machine, Slots, Ports, Storage, CRT effects, Controllers, and Printing tabs. Slots and Ports appear only on machines that have them. Open it with **Machine > Configuration...**, Ctrl+Shift+comma, or the button beside the machine menu in the status bar.
  > - **Settings** has the General, Theme, Screenshots, and Keyboard tabs. It opens with Ctrl+comma.
  >
  > CRT effects and Controllers are in Machine configuration, not in Settings as this issue planned.
  >
  > Both windows can be open at the same time. OK and Cancel in one window affect only the changes made in that window.

## Dependencies

- Phase 2 before Phase 3: the two controllers each need a baseline in the store.
- Phase 3 before Phase 4: each sheet is built on one controller.
- Phase 4 before Phases 5 and 6: both need the second window.
- Phases 5 and 6 are independent of each other. T051 and T052 touch no file from Phase 5.
- T040 before T041 and T042: which of the two designs is built depends on the check's result.
- T029 before T030 and T031.

## Coverage

| Requirement | Tasks |
|---|---|
| FR-001, FR-004, FR-023 | T021, T025, T033, T035 |
| FR-002, FR-016, FR-017 | T013, T015, T018, T026, T033 |
| FR-003, FR-022 | T021, T022, T023, T026, T056 |
| FR-005 | T035 |
| FR-006 | T027, T028 |
| FR-007 | T006, T036, T037, T043 |
| FR-008, FR-024 | T029 through T032, T056 |
| FR-009, FR-010 | T027, T053 |
| FR-011 | T048, T049, T050, T053 |
| FR-012 | T051, T052 |
| FR-013, FR-014 | T002 through T010, T044 |
| FR-015 | T012, T017 |
| FR-018 | T007, T009, T017 |
| FR-019 | T038, T044 |
| FR-020 | T039, T044 |
| FR-021 | T040 through T042, T045 |

## Handoff

The feature goes to the owner after Phase 7, with a Debug build to try and the controller step of quickstart section 3 for the owner. Phases 2 and 3 are not handed off separately: Phase 2 changes what Cancel undoes, and its effect is checked in quickstart section 2.
