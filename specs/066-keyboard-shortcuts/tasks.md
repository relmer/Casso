# Tasks: Keyboard Page

**Input**: Design documents from `specs/066-keyboard-shortcuts/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/ui-contract.md, quickstart.md

**Base**: `065-settings-split` with every task of spec 065 done. Set `$env:SPECIFY_FEATURE_DIRECTORY = 'specs/066-keyboard-shortcuts'` before running a speckit script.

**Owner decisions**: Changeable Paste is needed before T014. The rest of plan.md's open items, and the text in contracts/ui-contract.md, are needed before Phase 4.

**Tests**: Included. The constitution requires a unit test for each component.

**Format**: `[ID] [P?] [Story?] Description`. `[P]` marks tasks in different files with no dependency on an unfinished task. Every phase ends in a commit that builds and passes its touched tests. Paths are relative to `CassoEmuCore/Shell/Input/` unless they start with another folder. Code comments don't cite this spec, its requirement ids, or these task ids. Each new function is spliced ahead of a `////` banner. Each new `.h` and `.cpp` is added to `CassoEmuCore/CassoEmuCore.vcxproj`, and each new test file to `UnitTest/UnitTest.vcxproj`.

## Phase 1: Setup and checks

- [x] T001 Build Debug x64 with `scripts/Build.ps1` and run the baseline classes with `scripts/RunTests.ps1`, one filter per run: `AcceleratorTable`, `KeyboardMapText`, `GlobalUserPrefs`, `ChromeCommandRouting`, `SettingsApply`
- [x] T002 Launch the Debug build with `CASSO_PROFILE_DIR` set and do quickstart section 0: press Ctrl+Shift+C with text on the screen and Ctrl+Shift+1 with a disk in drive 1. Write the result in research R2
- [x] T003 List every text field in the main window's toolbar, status bar, and infobars by searching `CassoEmuCore/Ui/Chrome` and `CassoEmuCore/Shell` for `DxuiTextInput`, `DxuiSearchBox`, and `DxuiToolbarEditBox`. Write the list in research R3, and whether Ctrl+V must go to one of them
- [x] T004 Read `Dxui/Window/DxuiKeyRouter.cpp` and `DxuiPropertySheet` for the keys the sheet takes before a page's control: Tab, Enter, Esc, Ctrl+Tab, and Alt combinations. Write the result in research R10. Each key the sheet takes joins the reserved keys in R6 and in T018

## Phase 2: Foundational - one table of shortcuts

**Purpose**: The defaults are in one table in code. The accelerator table and the menu text come from it. No shortcut can be changed yet (research R2 through R5, R7, R8, FR-008, FR-009).

- [x] T005 Create `EmulatorShortcuts.{h,cpp}` with the `ShortcutCommand` table in data-model.md: a row for every row of `s_kMenuEntries` that is not a separator, and one for `IDM_MACHINE_RESET_KEY` with no menu. The default strokes are the rows of `IDR_ACCELERATOR` in `Casso/Casso.rc` without the Ctrl+Alt+F12 row for Reset, plus Ctrl+Shift+C for Copy text, Ctrl+Shift+1, 2, and 3 for the Eject commands, and Ctrl+V for Paste. Command names are the lower-case menu, a period, and the command in camel case, such as `machine.reset` and `storage.insert1`. Show the owner the list of names before T012's commit
- [x] T006 [P] Create `UnitTest/ShortcutTableTests.cpp`: every row of `EmulatorCommands::GetMenuEntries` that is not a separator has a table row; no command name is used twice; no default stroke is on two commands; every name matches the pattern in T005
- [x] T007 Create `ShortcutSet.{h,cpp}` with the operations in data-model.md
- [x] T008 [P] Create `UnitTest/ShortcutSetTests.cpp`, one test for each row of data-model.md's `ShortcutSet` table and each row of its "Saved shortcuts" table, and these cases: an override whose stroke is another command's default takes it from that command; with an override for both commands, each has its list; `GetOverrides` after `ResetAll` is empty; an empty override list is a removed shortcut and is in `GetOverrides`; after any sequence of `Assign`, `Remove`, `ResetCommand`, and `ApplyOverrides` in the tests, no stroke is on two commands
- [x] T009 Create `IKeyboardLayoutInfo.h` with `GetKeyText (vk)` and `HasAltGr ()`, and `ShortcutText.{h,cpp}` with `Format`, `ToSaved`, and `TryParseSaved` (research R7). Add the implementation of `IKeyboardLayoutInfo` that calls `MapVirtualKeyW` to `CassoEmuCore/Seams/`
- [x] T010 [P] Create `UnitTest/ShortcutTextTests.cpp` with a fake `IKeyboardLayoutInfo`: `Format` for each modifier combination, a letter, a function key, and a punctuation key whose text comes from the fake; `ToSaved` then `TryParseSaved` returns the same stroke for every default in the table; `TryParseSaved` fails for empty text, an unknown token, a modifier alone, and a repeated modifier
- [x] T011 Change `ShellWindow.{h,cpp}` (in `CassoEmuCore/Shell/Components/`) to build its accelerator table from a `ShortcutSet` with `CreateAcceleratorTable`, in a function that can be called again, and to destroy the old table. Factor the conversion from a `ShortcutSet` to `ACCEL` rows into a static function that also takes whether an Alt key is an Apple key and adds the Alt rows in data-model.md's "Added Alt rows" for Reset, the Reset key, and Reboot. Build the table again after a machine switch. Remove the `ACCELERATORS` block from `Casso/Casso.rc` and `IDR_ACCELERATOR` from `CassoEmuCore/resource.h`
- [x] T012 Remove the `accelerator` strings from `s_kMenuEntries` in `CassoEmuCore/Ui/Chrome/EmulatorCommands.{h,cpp}`. Add `EmulatorCommands::SetShortcutText (const ShortcutSet &, const IKeyboardLayoutInfo &)`, which sets each `DxuiCommand::accelerator` to its first stroke's text or to empty. Call it at startup. `EmitParityMarkdown` writes each command's first default. Build spec 065's status bar tooltip from the command's shortcut, with no parentheses when the command has no shortcut
- [x] T013 Search for UI text with a shortcut in it: `rg -n "L\"[^\"]*(Ctrl\+|Alt\+|Shift\+|\bF[0-9]{1,2}\b|\bPause\b)" -g "*.cpp" -g "*.h" CassoEmuCore`, leaving out the debugger, Disk Inspector, and Casso Explorer. Build each hit that refers to a main window command from that command's shortcut with `ShortcutText`, and write the hits in research R8 (FR-008)
- [x] T014 Remove the Ctrl+V branch and its character discard from `EmulatorShell::HandleHostMetaShortcut` in `CassoEmuCore/Shell/Window/EmulatorWindowInput.cpp`. If T003 found a text field that needs Ctrl+V, skip the accelerator table in the message loop in `CassoEmuCore/Shell/Window/EmulatorWindow.cpp` while that field has the keyboard
- [x] T015 Rewrite `UnitTest/EmuTests/AcceleratorTableTests.cpp` against the defaults table and the `ACCEL` conversion from T011, with the cases it has today and no file read. Add cases for Copy text, the three Eject commands, and Paste, and for the added Alt rows: Ctrl+Alt+F12 and Alt+F12 are in the table when an Alt key is an Apple key and not otherwise; a changed Reset stroke gets its Alt row; a stroke that already has Alt has no added row; the Alt row is left out when another command has those keys; `ShortcutSet` and the menu text never have an added row. Add a test of `SetShortcutText` to the test class for `EmulatorCommands`: the first stroke's text for a command with several, and empty for a command with none
- [x] T016 Remove the Ctrl+V row from the defaults table, confirm T015's Paste case fails, and restore it
- [x] T017 Build, run `ShortcutTable`, `ShortcutSet`, `ShortcutText`, `AcceleratorTable`, and the `EmulatorCommands` class, launch the Debug build, and check that every shortcut in quickstart section 1 step 9 and every shortcut shown in a menu works. Commit `fix(input): Make the Copy text and Eject shortcuts work`

**Checkpoint**: Copy text and the three Eject shortcuts work. Every other shortcut and its menu text are the same as in the starting build.

## Phase 3: Foundational - rules, saved shortcuts, and the page state

**Purpose**: The logic behind the page, tested without a window (research R5, R6, R9, R14).

- [x] T018 Create `ShortcutRules.{h,cpp}` with `Classify (stroke, context)` returning a `ShortcutVerdict` per research R6, including the keys T004 found. `ShortcutContext` has whether an Alt key is an Apple key and the two joystick button keys, X and Z until Phase 5
- [x] T019 [P] Create `UnitTest/ShortcutRulesTests.cpp`: every key in each row of research R6's table and of the table in quickstart section 3; every default in the table is not rejected; Alt with a letter is `WarnAppleKey` when Alt is an Apple key and `WarnMachineKey` otherwise; a function key that is a joystick button in the context is `WarnJoystickButton`
- [x] T020 Add `GlobalUserPrefs::shortcuts` to `CassoEmuCore/Config/GlobalUserPrefs.{h,cpp}`: a map from command name to a list of saved stroke text, read and written as the `shortcuts` object, and written only when it is not empty. Load it into the shell's `ShortcutSet` at startup with `ApplyOverrides`, ahead of T011's and T012's calls
- [x] T021 [P] Add tests to the `GlobalUserPrefs` test class: the object is written and read back; it is not written when empty; a value that is not a list of text is ignored and the rest of the file is read
- [x] T022 Create `KeyboardPageState.{h,cpp}` in `CassoEmuCore/Ui/Settings/` with the fields in data-model.md and: `GetRows ()` returning the title and command rows that match the filter; `SetFilterText`; `SetFilterStroke`; `SelectCommand`; `OnStrokeCaptured` per data-model.md's state table; `AnswerPending (bool)`; `RemoveStroke`; `RequestResetCommand` and `ResetAll`; `IsChanged (command)`; `HasChanges ()`. Text matches a command when it is a substring of its label or its command name, compared without case
- [x] T023 Create `UnitTest/UiTests/KeyboardPageStateTests.cpp`: `GetRows` with no filter has every command under its menu's title in menu order, and the Reset key under Other; `reset`, `RESET`, `machine.`, `MACHINE.RES`, and `ne.re` each match `machine.reset`; a menu with no matching command has no title row; a stroke filter returns the one command that has it, or no rows; every row of data-model.md's state table for `OnStrokeCaptured`; Move takes the stroke from the other command and its other strokes stay; `RequestResetCommand` returns the conflicts from `GetResetConflicts` and changes nothing until it is answered; `ResetAll` then a new state from the same starting set differ only in the staged set
- [x] T024 Build, run `ShortcutRules`, `GlobalUserPrefs`, and `KeyboardPageState`, and commit `feat(input): Add the rules and saved format for shortcuts`

## Phase 4: User Stories 1 through 3 - change, reset, and conflicts (P1)

**Goal**: The Shortcuts part of the page works end to end. The three stories are one phase because the page is not usable with a part of them.

**Independent Test**: Quickstart sections 1, 2, and 3.

- [x] T025 [US1] Create `ShortcutCaptureField.{h,cpp}` in `CassoEmuCore/Ui/Settings/`: a focusable control with a placeholder, a callback with the stroke of each key-down that is not a modifier alone, and a mode that reports one key with no modifiers. While it has the keyboard it shows the modifiers that are down
- [x] T026 [P] [US1] Create `UnitTest/UiTests/ShortcutCaptureFieldTests.cpp`: a key-down with Ctrl and Alt raises the callback with that stroke; a modifier alone does not; the one-key mode reports the key without modifiers; a key-down while the control does not have the keyboard does nothing
- [x] T027 [US1] Create `KeyboardPage.{h,cpp}` in `CassoEmuCore/Ui/Settings/` with the Shortcuts part of contracts/ui-contract.md, inside a `DxuiScrollPanel`: the search box and its button, the list with the Command, Name, and Shortcut columns and the changed mark, the selected command's shortcuts with a Remove button each, the capture field, and the two reset buttons. Every control reads from and writes to a `KeyboardPageState`
- [x] T028 [US3] Add the infobar under the capture field to `KeyboardPage` with each message and button in contracts/ui-contract.md's Messages table, driven by `KeyboardPageState::pendingAssign` and the reset conflicts
- [x] T029 [P] [US1] Create `UnitTest/UiTests/KeyboardPageTests.cpp`, in the manner of `PortsPageTests.cpp`: the page built on a state has the controls of the Shortcuts part; its focusable controls are in the order in contracts/ui-contract.md's Keyboard section; selecting a command with two shortcuts results in two Remove buttons; the infobar and its buttons are in the focus order only while a question is pending; the list's rows are the state's `GetRows ()`
- [x] T030 [US1] Add the page to `SettingsSheet.{h,cpp}` after Screenshots, with its place in the page list test from spec 065
- [x] T031 [US1] Add the staged shortcuts to `SettingsApplyController.{h,cpp}`: OK writes `GetOverrides ()` to `GlobalUserPrefs::shortcuts`, saves, and calls a shell callback that sets the shell's `ShortcutSet`, rebuilds the accelerator table, and calls `SetShortcutText`. Cancel discards the staged set. After a failed save, the shortcuts in effect are the ones from before OK
- [x] T032 [P] [US1] Add tests to `UnitTest/UiTests/SettingsApplyControllerTests.cpp`: OK with a changed shortcut saves the override and raises the callback with the new set; Cancel raises nothing and saves nothing; OK with no change does not write the `shortcuts` object; a failed save does not raise the callback
- [x] T033 [P] [US1] Add a test to `UnitTest/UiTests/ChromeCommandRoutingTests.cpp`: a shortcut's command for a drive the machine doesn't have, such as Insert drive 3 on a machine with two drives, is routed and changes nothing
- [x] T034 [P] [US2] Add tests to `KeyboardPageStateTests.cpp` for User Story 2's scenarios through OK and Cancel with the fakes from T032: reset one of several changed commands; reset all then Cancel; reset all then OK results in no saved overrides
- [x] T035 [US1] Build, run the classes from T026, T032, and T034 and Phase 3's, and commit `feat(settings): Add the Keyboard tab with changeable shortcuts`
- [x] T036 [US1] Launch the Debug build with `CASSO_PROFILE_DIR` set and walk quickstart sections 1, 2, and 3, including the restart in section 1 and a search by command name in upper and lower case. Time one change of a shortcut from opening Settings to OK and write it in research.md (SC-001). Capture the page and show the owner the page, the "Search by shortcut" icon, and the list of command names

**Checkpoint**: Every menu command can be given a shortcut, reset, and found by text, by name, or by keys.

## Phase 5: User Story 4 - machine keys and F1 (P2)

**Goal**: The page shows the running machine's keys, the Apple keys and joystick buttons can be changed, and the Keyboard map dialog is gone.

**Independent Test**: Quickstart section 4.

- [x] T037 [US4] Create `MachineKeys.{h,cpp}` with the fields and rules in data-model.md: `AppleKeyChoice`, the two pairs, the two joystick buttons, `SetAppleKey` with the swap, `SetJoystickButton` with the swap and the rule for which keys are allowed, `IsAltAnAppleKey (isApple3)`, `ShouldDiscardContextMenuKey (vk, isApple3)`, `IsChoiceAvailable` (false for the two Windows keys), `GetAppleKeys (isApple3)`, `IsOpenAppleDown (keyStateFn, isApple3)`, `IsClosedAppleDown`, `GetJoystickButtonVk`, `IsAppleKeyVk`, `IsDefault`, and `Reset`
- [x] T038 [P] [US4] Create `UnitTest/MachineKeysTests.cpp`: the defaults; each swap; a choice that is not available is not set and is read as the default; each key that is not allowed for a joystick button, including Menu and both Windows keys; `IsAltAnAppleKey` and `ShouldDiscardContextMenuKey` for each choice; `IsOpenAppleDown` and `IsClosedAppleDown` with a fake key state for each `AppleKeyChoice`; the pair in effect for an Apple /// and for the others
- [x] T039 [US4] Add `GlobalUserPrefs::machineKeys` to `CassoEmuCore/Config/GlobalUserPrefs.{h,cpp}`, read and written as the `machineKeys` object in research R9 and written only when it is not the defaults. Add tests to the `GlobalUserPrefs` test class: written and read back; not written at the defaults; an unknown choice text is read as the default
- [x] T040 [US4] Call `MachineKeys` from the three read sites in place of `VK_LMENU`, `VK_RMENU`, `s_kJoystickButton0Vk`, and `s_kJoystickButton1Vk`: `ShellInput::ApplyAppleModifierKeys` and the fire key read in `CassoEmuCore/Shell/Components/ShellInput.cpp`, and `EmulatorShell::RequestReset` in `CassoEmuCore/Shell/EmulatorShellCpuThread.cpp`. Remove the two constants from `EmulatorShellInternal.h`. `RequestReset` runs on the UI thread, so it reads `ShellInput`'s keys with no lock
- [x] T041 [US4] While `MachineKeys::ShouldDiscardContextMenuKey` returns true, discard the Menu key's context menu message and its key-down in the main window in `CassoEmuCore/Shell/Window/EmulatorWindowInput.cpp`, and pass the key to `ApplyAppleModifierKeys`. Result: no discard is needed, since the main window handles the key-down and key-up, and Windows sends no context menu message for a handled key
- [x] T042 [US4] Add tests with a fake key state for each read site, in the test classes that cover `ShellInput` and `EmulatorShell::RequestReset` today: with Closed Apple set to Menu, Menu down results in the Closed Apple button and in the closed-apple reset, and Right Alt down does not; a changed joystick button key fires its button in joystick mode and X does not. If a site can't be reached from `UnitTest`, factor the read into a function that can
- [x] T043 [US4] Create `MachineKeyRows.{h,cpp}` with `Build (machine, machineKeys)` per data-model.md, with the fixed rows of `KeyboardMapText::BuildBody`. Create `UnitTest/MachineKeyRowsTests.cpp` with every case of `UnitTest/KeyboardMapTextTests.cpp` moved to it, and cases for a changed Apple key and a changed joystick button
- [x] T044 [US4] Add the staged `MachineKeys` to `KeyboardPageState` and the Machine keys part of contracts/ui-contract.md to `KeyboardPage`: the heading with the running machine, the two drop-downs with only the available choices, the two capture fields in one-key mode, the fixed keys list, the three machine key messages, and Reset machine keys. Pass the staged joystick button keys and `IsAltAnAppleKey` to `ShortcutRules::Classify` in place of Phase 3's fixed context, and show the joystick button message of the Messages table. Add to `KeyboardPageTests.cpp`: the machine key controls for an Apple //e, an Apple //c, and an Apple ][+, and their place in the focus order. Add to `KeyboardPageStateTests.cpp`: a joystick button set to a key that is a shortcut raises its warning, and a shortcut set to a joystick button's key raises `WarnJoystickButton`. The Apple /// layout choice is not built in this phase
- [x] T045 [US4] Commit the staged machine keys in `SettingsApplyController` at OK: write `GlobalUserPrefs::machineKeys`, save, and call a shell callback that sets the keys `ShellInput` and `RequestReset` read and has `ShellWindow` build the accelerator table again, for the added Alt rows. Cancel discards them. Add tests to `SettingsApplyControllerTests.cpp` for OK, Cancel, and a failed save
- [x] T046 [US4] Have `SettingsSheet`'s call after a machine switch (spec 065) rebuild the page's machine key rows and heading. Add a test to `KeyboardPageStateTests.cpp`: the rows after a switch from an Apple //e to an Apple ][+ have no Apple keys, and a staged joystick button stays
- [x] T047 [US4] Add `enum class SettingsTab { None, Keyboard, KeyboardMachineKeys }` and a `SettingsTab` argument to `ShellSettings::OpenSettings` in `CassoEmuCore/Shell/Components/ShellSettings.{h,cpp}`, with `SettingsSheet::SelectTab`, which for `KeyboardMachineKeys` scrolls the machine keys heading to the top of the page and focuses its first control, with a test of both in `KeyboardPageTests.cpp`. Route `IDM_HELP_KEYMAP` to it in `CassoEmuCore/Shell/WindowCommandManager.cpp`
- [x] T048 [US4] Remove `CassoEmuCore/Ui/Dialogs/KeyboardMapText.{h,cpp}` and `UnitTest/KeyboardMapTextTests.cpp` from the tree and from both project files
- [x] T049 [P] [US4] Add tests to `UnitTest/UiTests/SettingsWindowOpenerTests.cpp`: `IDM_HELP_KEYMAP` opens Settings with `KeyboardMachineKeys`, with the window closed and with it open on another tab; the Settings command with the window open on Keyboard does not change the tab
- [x] T050 [US4] Add tests to `KeyboardPageStateTests.cpp` for the AltGr warning with a fake `IKeyboardLayoutInfo`: shown for Right Alt on either Apple key when `HasAltGr` is true, and not otherwise
- [x] T051 [US4] Build, run `MachineKeys`, `MachineKeyRows`, `KeyboardPageState`, `SettingsApply`, `ChromeCommandRouting`, and `GlobalUserPrefs`, and commit `feat(settings): Move the keyboard map to the Keyboard tab`
- [x] T052 [US4] Walk quickstart section 4 in the Debug build on an Apple //e, an Apple //c, and an Apple ][+

**Checkpoint**: F1 opens the page, and every key of the old dialog is on it for each machine (SC-005).

## Phase 6: Polish

- [x] T053 Walk quickstart section 6: do sections 1 through 4 with the keyboard alone, and Tab forward and back through the whole page (FR-027, SC-007)
- [x] T054 Check quickstart section 7. Done from the tables of the layouts that come with Windows and with unit tests, not with a second layout installed (research R19)
- [x] T055 Search documents and comments for the Keyboard map dialog or a fixed shortcut: `rg -n -i "keyboard map|Left Alt|Right Alt|Ctrl\+F12" -g "*.md" -g "*.cpp" -g "*.h"`. Update `README.md` and `docs/` for the page and for shortcuts that can be changed. Fix comments that refer to the `.rc` table. UI text was done in Phase 2
- [x] T056 Run `scripts/CheckStyle.ps1 -Mode Tree` and fix every finding
- [x] T057 Run the full unit test suite with `scripts/RunTests.ps1`, sharded
- [x] T058 Build Release x64 with `scripts/Build.ps1` and run Code Analysis. Fix every warning
- [x] T059 Add the `CHANGELOG.md` entries and update `README.md`'s feature text. Run `Check-Prose.ps1` on both and on each commit message
- [x] T060 Mark the checked items in this file, record anything found during the walks in research.md, and commit `docs(settings): Update the changelog for the Keyboard tab`

## Phase 7: User Story 5 - Apple /// layouts and the Windows keys (P2)

**Where**: On `050-Apple-III`, after its merge of `Debugger` on 2026-12-29.

**Also needed there**: `ShellInput::GetAppleKeyFamily` returns the Apple II line for every machine on this branch. When it can return the Apple ///, build the accelerator table again after a switch between an Apple /// and another machine, since the Apple keys in use can differ.

**Independent Test**: Quickstart section 5.

- [x] T061 [US5] Change `Apple3KeyFilter` to take the set of Windows keys in use as Apple keys in place of its one flag, with a test for each of Left Windows, Right Windows, both, and neither, and for a press while another program is in front
- [x] T062 [US5] Have the shell start, stop, and update `Win32Apple3KeyHook` from `MachineKeys` for the running machine, on every machine and not only the Apple ///. Make the two Windows keys available. `MachineKeys::IsChoiceAvailable` is removed, since every choice is available. Update `MachineKeysTests.cpp`
- [x] T063 [US5] Add the Apple /// layout choice to `KeyboardPage` and `KeyboardPageState` per data-model.md's layout table: each choice sets the pair, and the selected choice is derived from the pair. Add tests: each layout sets both keys; a pair that matches neither selects neither; the choice is on the page only for an Apple ///
- [x] T064 [US5] Read `apple3KeysAtLeft` in `GlobalUserPrefs`: when it is true and `machineKeys.apple3` is not saved, the pair is the Apple /// positions. Never write it. Remove the check box, its callback, and its fields from `WindowCommandManager.cpp` and from 050's `KeyboardMapText`. Add tests for the flag with and without a saved pair
- [x] T065 [US5] Add the Apple /// rows that 050's `KeyboardMapText` has to `MachineKeyRows`, with its tests moved
- [x] T066 [US5] Build, run `MachineKeys`, `MachineKeyRows`, `KeyboardPageState`, `GlobalUserPrefs`, and the `Apple3KeyFilter` class, and commit `feat(settings): Add Apple /// key layouts to the Keyboard tab`
- [x] T067 [US5] Walk quickstart section 5 in the Debug build, and repeat T053 for the new controls. Walked 2026-12-29 with real key presses. The walk found that Shift+Tab out of a joystick button field put up the message for a key that can't be used, which is fixed. Switching between an Apple /// and a //e in a running Casso was tested the same day, also with real key presses: the Apple keys, the Start menu, the page, and Ctrl+F12 with an Alt key down are right on each machine. Right Alt+Escape went to the machine with "Apple /// positions" selected. It now goes to Windows, since right Alt is not an Apple key there

## Dependencies

- Phase 1 before Phase 2: T002 confirms the defect T005 fixes, T014 depends on T003's result, and T018 on T004's.
- Phase 2 before Phase 3, and Phase 3 before Phase 4.
- Phase 5 needs Phase 4's page. T037 through T043 touch no file of Phase 4 and can be done ahead of it.
- Phase 6 comes after Phase 5 and is the handoff for the first four user stories.
- Phase 7 needs `050-Apple-III` in the tree.

## Coverage

| Requirement | Tasks |
|---|---|
| FR-001, FR-002 | T005, T006, T022, T023, T027 |
| FR-003 | T022, T023, T027, T036 |
| FR-004 | T007, T008, T027 |
| FR-005 | T020 |
| FR-006 | T031, T032 |
| FR-007 | T008, T020, T021 |
| FR-008 | T012, T013, T015, T031 |
| FR-009 | T002, T005, T015, T017 |
| FR-010, FR-011 | T022, T023, T027, T034 |
| FR-012 | T007, T008, T023, T028 |
| FR-013 through FR-015 | T018, T019, T028 |
| FR-016 | T025, T026, T036 |
| Edge case: a command the machine can't use | T033 |
| FR-017 | T043, T044, T046 |
| FR-018, FR-019 | T037, T038, T044 |
| FR-020 | T037, T038, T039 |
| FR-021, FR-023 | T061 through T063, T067 |
| FR-022 | T040 through T042 |
| FR-028 | T005, T011, T015, T045 |
| FR-024 | T037, T044 |
| FR-025 | T047, T049 |
| FR-026 | T048, T064 |
| FR-027 | T025, T029, T053 |

## Handoff

The feature goes to the owner after Phase 6, with a Debug build to try. Phase 7 is a second handoff on the combined branch.
