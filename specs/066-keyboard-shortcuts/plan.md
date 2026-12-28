# Implementation Plan: Keyboard Page

**Branch**: `065-settings-split` | **Date**: 2026-12-27 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/066-keyboard-shortcuts/spec.md`

## Summary

Settings gains a Keyboard tab. Its first part lists every menu command with its shortcuts, which the user can change, remove, add, and reset. Its second part shows the running machine's keys and lets the user choose the PC keys for the Apple keys and the joystick buttons. The tab replaces the Keyboard map dialog.

The work has six parts:

1. Move the default shortcuts from `Casso.rc` to a table in `CassoEmuCore`, with a command name for each command. Build the accelerator table and the menu text from it. Add the defaults that the menus show and nothing runs.
2. A model of the shortcuts in effect, the rules for what can be assigned, and text for a shortcut, each a class of plain functions.
3. Saved shortcuts and machine keys in `UserPrefs.json`, as differences from the defaults.
4. One class for the machine keys, called from the three places that read the Alt keys and the two joystick button keys today.
5. The page, its state, and the control that reads a shortcut.
6. Remove the Keyboard map dialog and send F1 to the page.

The Apple /// layouts and the Windows keys are a last phase, done where this feature and `050-Apple-III` are combined.

## Technical Context

**Language/Version**: C++ with the MSVC v145 toolset

**Primary Dependencies**: Dxui (in-house UI framework, including `DxuiKeyStroke` and `DxuiKeyChord`), EHM macros; no new dependency

**Storage**: `UserPrefs.json` through `UserConfigStore`. Two new objects, `shortcuts` and `machineKeys`

**Testing**: CppUnitTest in `UnitTest`, run by `scripts/RunTests.ps1`; mocks only, no file I/O. The page is checked on screen with [quickstart.md](quickstart.md)

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application, logic in `CassoEmuCore`

**Performance Goals**: Nothing is added to the path of a key that is not a shortcut. The Apple key and joystick button reads call one function in place of a constant

**Constraints**: The same keys never run two commands. A saved shortcut refers to a command by its command name, not by its id. Built after spec 065 on the same branch

**Scale/Scope**: New classes `EmulatorShortcuts` (the table), `ShortcutSet`, `ShortcutRules`, `ShortcutText`, `MachineKeys`, and `MachineKeyRows` in `CassoEmuCore/Shell/Input`, and `KeyboardPage`, `KeyboardPageState`, and `ShortcutCaptureField` in `CassoEmuCore/Ui/Settings`. Changes to `GlobalUserPrefs`, `ShellWindow`, `ShellInput`, `EmulatorShell`, `EmulatorCommands`, `WindowCommandManager`, `ShellSettings`, `SettingsSheet`, `SettingsApplyController`, and `Casso.rc`. `KeyboardMapText` is removed

## Constitution Check

*GATE: Passed before Phase 0 and again after Phase 1.*

| Principle | Result | Evidence |
|---|---|---|
| I. Code Quality | Pass | EHM throughout, no anonymous namespaces, aligned declarations, verb-first function names. `scripts/CheckStyle.ps1 -Mode Tree` runs before the merge |
| II. Testing Discipline | Pass | The table, the model, the rules, the text, the machine keys, the rows, and the page state are data-in, data-out. The layout's key text, the key state, and the AltGr check are behind functions or interfaces that tests fake. `AcceleratorTableTests` stops reading `Casso.rc` from disk |
| III. UX Consistency | Pass | All text is in [contracts/ui-contract.md](contracts/ui-contract.md) for the owner's approval. Conflicts and warnings are infobars on the page. The whole page is used from the keyboard before handoff |
| IV. Performance | Pass | See Performance Goals |
| V. Simplicity | Pass | One table replaces two lists that were typed separately. `TranslateAccelerator` stays as the matcher |
| VI. Thin Executable | Pass | `Casso.rc` loses its accelerator block. All code is in `CassoEmuCore` |

No violations, so there is no Complexity Tracking section.

## Project Structure

### Documentation (this feature)

```text
specs/066-keyboard-shortcuts/
├── spec.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   └── ui-contract.md
├── checklists/
│   └── requirements.md
└── tasks.md                 # from /speckit-tasks
```

### Source Code (repository root)

```text
CassoEmuCore/Shell/Input/
├── EmulatorShortcuts.h/.cpp         # new: commands, command names, default strokes
├── ShortcutSet.h/.cpp               # new: strokes in effect, overrides, assign, reset
├── ShortcutRules.h/.cpp             # new: Classify
├── ShortcutText.h/.cpp              # new: text for menus, text for saving
├── MachineKeys.h/.cpp               # new: Apple key and joystick button choices
├── MachineKeyRows.h/.cpp            # new: rows for a machine, from KeyboardMapText
└── IKeyboardLayoutInfo.h            # new: key text and AltGr for the current layout

CassoEmuCore/Seams/
└── Win32KeyboardLayoutInfo.h/.cpp   # new: IKeyboardLayoutInfo over MapVirtualKeyW

CassoEmuCore/Config/
└── GlobalUserPrefs.h/.cpp           # shortcuts, machineKeys

CassoEmuCore/Ui/Settings/
├── KeyboardPage.h/.cpp              # new
├── KeyboardPageState.h/.cpp         # new
├── ShortcutCaptureField.h/.cpp      # new
├── SettingsSheet.h/.cpp             # fourth page, SelectTab
└── SettingsApplyController.h/.cpp   # commit and discard the staged keys

CassoEmuCore/Shell/
├── Components/ShellWindow.h/.cpp    # accelerator table from the shortcuts in effect
├── Components/ShellInput.cpp        # Apple keys and joystick buttons through MachineKeys
├── Components/ShellSettings.h/.cpp  # OpenSettings (SettingsTab)
├── EmulatorShellCpuThread.cpp       # RequestReset through MachineKeys
├── Window/EmulatorWindowInput.cpp   # Paste removed from HandleHostMetaShortcut; Menu key
└── WindowCommandManager.cpp         # IDM_HELP_KEYMAP opens the page

CassoEmuCore/Ui/Chrome/
└── EmulatorCommands.h/.cpp          # accelerator text from the shortcuts in effect

CassoEmuCore/Ui/Dialogs/
└── KeyboardMapText.h/.cpp           # removed

Casso/Casso.rc                       # ACCELERATORS block removed
README.md, docs/                     # shortcut list, Keyboard page

UnitTest/
├── EmuTests/AcceleratorTableTests.cpp    # reads the table in code
├── ShortcutTableTests.cpp, ShortcutSetTests.cpp, ShortcutRulesTests.cpp, ShortcutTextTests.cpp   # new
├── MachineKeysTests.cpp, MachineKeyRowsTests.cpp                          # new
├── UiTests/KeyboardPageStateTests.cpp, UiTests/KeyboardPageTests.cpp      # new
├── UiTests/ShortcutCaptureFieldTests.cpp                                  # new
├── GlobalUserPrefs tests                 # the two objects
├── UiTests/ChromeCommandRoutingTests.cpp # IDM_HELP_KEYMAP
└── KeyboardMapTextTests.cpp              # removed after its cases move
```

**Structure Decision**: The model is in `CassoEmuCore/Shell/Input`, beside `AppleKeyMapping` and `ShellKeyRouting`. The page is in `CassoEmuCore/Ui/Settings` with the other pages.

## Design

The decisions and their reasons are in [research.md](research.md). The types are in [data-model.md](data-model.md). In brief:

- **One table (R2, R4).** `EmulatorShortcuts` has a row for each command: id, command name, menu, label, and default strokes. `ShellWindow` builds the accelerator table from the `ShortcutSet` in effect with `CreateAcceleratorTable`. `EmulatorCommands` sets each command's text from it.
- **The model (R5).** `ShortcutSet` starts from the defaults and applies the saved overrides. After every change, a stroke is on at most one command.
- **Rules and text (R6, R7).** `ShortcutRules::Classify` returns allowed, a warning, or a rejection. `ShortcutText` formats a stroke for the current layout and for saving.
- **Paste (R3).** Ctrl+V becomes a default in the table.
- **Resets with an Apple key held (R18).** The accelerator table gets a row with Alt added for each stroke of Reset, the Reset key, and Reboot while an Alt key is an Apple key. The defaults lose the Ctrl+Alt+F12 row.
- **Machine keys (R11, R12).** `MachineKeys` returns whether each Apple key is down and which key is each joystick button. Left Alt, Right Alt, and Menu are available here. The Windows keys become available with 050's keyboard hook.
- **The page (R10, R14).** `KeyboardPageState` has the staged copies and the pending question. `ShortcutCaptureField` reports the keys pressed while it has the keyboard. OK commits through `SettingsApplyController`.
- **F1 (R13).** `IDM_HELP_KEYMAP` opens Settings with `SettingsTab::KeyboardMachineKeys`. `KeyboardMapText` is replaced by `MachineKeyRows`.

## Order of work

Each step builds and passes its tests before the next starts. Spec 065 is finished first.

1. Check in a running Casso that Ctrl+Shift+C and Ctrl+Shift+1 do nothing (quickstart section 0). List the main window's text fields for R3. Confirm which keys a control in a sheet page receives for R10.
2. `EmulatorShortcuts`, `ShortcutSet`, and `ShortcutText`, with tests. `ShellWindow` builds the accelerator table from the defaults, `EmulatorCommands` takes its text from them, and the `ACCELERATORS` block and the menu rows' strings are removed. Copy text, the Eject commands, and Paste get their rows. No shortcut can be changed yet.
3. The two preference objects, and loading the overrides at startup.
4. `ShortcutRules` and `KeyboardPageState`, with tests.
5. `ShortcutCaptureField`, `KeyboardPage`, the Shortcuts part, and the commit at OK.
6. `MachineKeys` and `MachineKeyRows`, the three read sites, the Menu key, and the Machine keys part of the page.
7. F1 to the page. Remove the dialog.
8. `README.md` and `docs/`, the quickstart on screen, the keyboard-only pass, the tree style check, and the changelog entry.
9. On the branch combined with `050-Apple-III`: the Windows keys through 050's hook, the two Apple /// layouts, and the saved check box (User Story 5).

## Risks

- **A text field in the main window and Ctrl+V** (R3). Step 1 settles it before Paste moves.
- **Keys a page control never receives** (R10). If the sheet takes more than Tab, Enter, and Esc, those keys join the reserved list, and the contract's text for reserved keys covers them.
- **Step 9 depends on another branch.** Until then the page has no Apple /// layouts and no Windows keys in its lists. The page, the data, and the saved format already have room for them, so step 9 needs no migration.
- **Menu text width.** A long shortcut such as Ctrl+Alt+Shift+F12 widens a menu. `DxuiPopupMenu` sizes the shortcut column to the widest, so the rows stay aligned. This is checked on screen.
- **`AcceleratorTableTests` names.** Its tests are written against the `.rc` text. They are rewritten against the table, with the same cases.

## Open items for the owner

- All text in [contracts/ui-contract.md](contracts/ui-contract.md), the icon of the "Search by shortcut" button, and the command names, which can't change once released.
- A menu row shows only its command's first shortcut (research R7), as Zoom in does today.
- Paste becomes a shortcut the user can change (research R3). Today it is fixed at Ctrl+V.
- A joystick button can be any single key that is not a modifier, an arrow, Tab, Enter, Esc, Menu, or a Windows key (research R11).
- The Reset key, F12, also works with an Alt key held, which it does not today (research R18).
- The list has a Name column with the command names.
- User Story 5 and the Windows keys wait for the branch that has 050 (research R12).
