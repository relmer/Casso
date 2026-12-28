# Implementation Plan: Split Settings into Machine Configuration and Settings

**Branch**: `065-settings-split` | **Date**: 2026-12-27 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/065-settings-split/spec.md`

## Summary

The Settings window becomes two windows. Machine configuration has the machine tabs and everything from spec 062. Settings has General, Theme, and Screenshots. Both can be open, and OK or Cancel in one acts only on that window's edits.

The work has six parts:

1. Exclude an open window's uncommitted edits from every save of the global preferences. `UserConfigStore` substitutes a baseline for the fields a window edits before OK, in `SaveAll` and in the machine saves.
2. Factor `MachineConfigApplyController` out of `SettingsApplyController`, and `MachineConfigSheet` out of `SettingsSheet`.
3. Have `ShellSettings` open, place, and destroy the two sheets, and pass a theme change to both.
4. Add the Configuration... command, its shortcut, and the status bar button, and send the Controllers and CRT commands to Machine configuration.
5. Hide Settings from the CRT reveal while a preview is active.
6. Update the messages, tooltip, and documents that refer to a moved setting.

## Technical Context

**Language/Version**: C++ with the MSVC v145 toolset

**Primary Dependencies**: Dxui (in-house UI framework), EHM macros; no new dependency

**Storage**: `UserPrefs.json` through `UserConfigStore`. Two new fields, `machineConfigWidthDip` and `machineConfigHeightDip`. Nothing is moved or renamed

**Testing**: CppUnitTest in `UnitTest`, run by `scripts/RunTests.ps1`; mocks only, no file I/O. The sheets are checked on screen with [quickstart.md](quickstart.md)

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application, logic in `CassoEmuCore`

**Performance Goals**: `SaveAll` gains a copy of a few fields per open window. Nothing is added to the emulation path

**Constraints**: A save from anywhere in Casso must not write an open window's uncommitted edits. Every save at OK in Machine configuration finishes before the machine switch is posted (spec 062). The baseline in `UserConfigStore` is read on the CPU thread, so it is stored by value under the store's lock

**Scale/Scope**: New classes `MachineConfigSheet`, `MachineConfigApplyController`, `SettingsThemeCatalog`, and `SettingsWindowSetup`, and the interface `IWindowCloak`, in `CassoEmuCore/Ui/Settings`. Changes to `SettingsSheet`, `SettingsApplyController`, `SettingsMachineCatalog`, `SettingsSheetSize`, `GlobalUserPrefs`, `UserConfigStore`, `ShellSettings`, `WindowCommandManager`, `EmulatorCommands`, `EmulatorWindow`, `ShellRenderer`, and the two hosts that call `ShellSettings::GetSheet`

## Constitution Check

*GATE: Passed before Phase 0 and again after Phase 1.*

| Principle | Result | Evidence |
|---|---|---|
| I. Code Quality | Pass | EHM throughout, no anonymous namespaces, aligned declarations, verb-first function names. Each new function is spliced ahead of a `////` banner, and `scripts/CheckStyle.ps1 -Mode Tree` runs before the merge because code moves between files |
| II. Testing Discipline | Pass | The save substitution, the field lists, the apply controllers, the size, the placement, the reveal test, and the command tables are data-in, data-out with fakes. No file I/O |
| III. UX Consistency | Pass | Each control has the tab, label, and Tab order it has today. New text is in [contracts/ui-contract.md](contracts/ui-contract.md) for the owner's approval. Every page of both windows is walked with Tab before handoff |
| IV. Performance | Pass | See Performance Goals |
| V. Simplicity | Pass | Two classes replace one that would need a mode. One field list per window serves the save and Cancel. `CommitControllerSettings` no longer needs its copy of the baselines |
| VI. Thin Executable | Pass | All code is in `CassoEmuCore`. `Casso/Casso.rc` gains one accelerator row, which is a resource |

No violations, so there is no Complexity Tracking section.

## Project Structure

### Documentation (this feature)

```text
specs/065-settings-split/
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
CassoEmuCore/Config/
├── GlobalUserPrefs.h/.cpp           # CopyMachineConfigEditsFrom, CopySettingsEditsFrom, two size fields
└── UserConfigStore.h/.cpp           # SetUnsavedEdits, ClearUnsavedEdits, substitution in SaveAll

CassoEmuCore/Ui/Settings/
├── MachineConfigSheet.h/.cpp        # new: factored out of SettingsSheet
├── MachineConfigApplyController.h/.cpp  # new: factored out of SettingsApplyController
├── SettingsSheet.h/.cpp             # General, Theme, Screenshots, theme scene
├── SettingsApplyController.h/.cpp   # theme, Theme check boxes, Screenshots
├── PendingPrefsEdits.h/.cpp         # new: one window's baseline, from open to OK or Cancel
├── ISettingsApplyHost.h             # new: what SettingsApplyController calls on the shell, faked in tests
├── IMachineConfigApplyHost.h        # new: what MachineConfigApplyController calls on the shell, faked in tests
├── IMachineSwitcher.h               # new: DoMachineSelect, implemented by SettingsMachineCatalog
├── SettingsSaveNotice.h             # new: the "Settings not saved" text both controllers post
├── SettingsApplyHost.h/.cpp         # new: both host interfaces over EmulatorShell
├── SettingsThemeCatalog.h/.cpp      # new: PopulateThemeList, factored out of SettingsMachineCatalog
├── SettingsMachineCatalog.h/.cpp    # machine list only
├── SettingsWindowSetup.h/.cpp       # new: shared CreateParams, offset origin, reveal test
├── SettingsSheetFit.h/.cpp          # new: fits, grows, and stores the size of either window
├── IWindowCloak.h                   # new: hide and show a window, faked in tests
├── SettingsSheetSize.h/.cpp         # PrefsWindow argument
├── SettingsPreviewScene.h/.cpp      # stays with SettingsSheet
├── SettingsDriveAudition.h/.cpp     # accesses MachineConfigSheet through an interface
└── SettingsTabSparkle.h/.cpp        # accesses MachineConfigSheet through an interface

CassoEmuCore/Shell/
├── Components/ShellSettings.h/.cpp  # two sheets, OpenMachineConfig, OnSettingsThemeChanged, placement, cloak
├── Components/ShellRenderer.cpp     # forced present while Machine configuration is open
├── Components/EmulatorUpdaterHost.cpp   # Settings sheet
├── EmulatorShellInputHost.cpp       # new controller profile opens Machine configuration
├── Window/EmulatorWindow.cpp        # dialog keys and accelerators for both sheets
└── WindowCommandManager.cpp         # IDM_MACHINE_CONFIGURATION, Controllers and CRT commands

CassoEmuCore/Ui/Chrome/
└── EmulatorCommands.cpp             # menu row, status bar row

CassoEmuCore/resource.h              # IDM_MACHINE_CONFIGURATION
Casso/Casso.rc                       # Ctrl+Shift+comma

CassoEmuCore/Devices/.../W5100SocketBridge.cpp, Ui/Chrome/DriveWidgetState.h   # text
README.md, docs/Serial.md            # text

UnitTest/
├── GlobalUserPrefs and UserConfigStore tests    # field lists, save substitution, size fields
├── UiTests/MachineConfigApplyControllerTests.cpp   # new
├── UiTests/SettingsApplyControllerTests.cpp        # new
├── UiTests/SettingsWindowSetupTests.cpp            # new
├── UiTests/SettingsThemeCatalogTests.cpp           # new
├── UiTests/SettingsSheetSizeTests.cpp
├── UiTests/SettingsPanelStateTests.cpp             # title text
├── UiTests/ChromeCommandRoutingTests.cpp
├── UiTests/ChromeStatusBarTests.cpp
└── AcceleratorTableTests.cpp
```

**Structure Decision**: The new classes go in `CassoEmuCore/Ui/Settings` beside the classes they are factored out of. The `Casso` executable gains only a resource row.

## Design

The decisions and their reasons are in [research.md](research.md). The types are in [data-model.md](data-model.md). In brief:

- **Uncommitted edits and saves (R4).** Each window registers a copy of the preferences with `UserConfigStore` when it opens. `SaveAll` writes that window's before-OK fields from the copy. OK clears the registration and saves. Cancel copies the fields back and clears it. This also fixes today's case where a window move or a volume change saves a CRT edit that the user then cancels.
- **Two sheets (R2).** `MachineConfigSheet` has the machine pages, `SettingsMachineStages`, `SettingsDisplayCrtBridge`, the compositor reveal, the audition, the sparkle, and the Controllers state. `SettingsSheet` has three pages and the theme scene. `SettingsWindowSetup` has the window parameters they share.
- **Two apply controllers (R3).** `MachineConfigApplyController::CommitApply` is today's pipeline without the theme steps. `SettingsApplyController` commits the theme, the Theme page's check boxes, and the Screenshots edits, and has no access to a reset or a switch.
- **ShellSettings.** It has both sheets and a close-pending flag for each. `OpenMachineConfig (MachineConfigTab)` and `OpenSettings ()` create or raise a sheet, apply the offset origin when the other is open, and never reload an open one. `OnSettingsThemeChanged` reskins both and has Machine configuration adopt the new CRT defaults (R6).
- **Theme preview (R7).** Its drive sources read the running machine, so a pending edit in Machine configuration has no effect on it.
- **CRT reveal (R8).** When a preview starts or the windows move, `ShellSettings` calls `SettingsWindowSetup::IsOverReveal` and cloaks or uncloaks Settings through `IWindowCloak`.
- **Commands (R11).** One new id above every id in use on any open branch, a Machine menu row, an accelerator row, and a status bar row after the machine drop-down.

## Order of work

Each step builds and passes its tests before the next starts.

1. The field lists, the store's baselines, and the size fields, with tests. `SettingsApplyController` uses them in place of its baseline members, with one window.
2. Factor out `MachineConfigApplyController` and `SettingsThemeCatalog`, both driven by the one sheet.
3. Factor out `MachineConfigSheet`. `ShellSettings` gets the second sheet, `OpenMachineConfig`, the message loop changes, and the callers in R12. The new command, menu row, shortcut, and status bar button go in here so the window can be opened.
4. Theme changes to both windows, the Theme preview's drive source, the offset origin, and the saved size for each window.
5. The CRT reveal: try the cloak in a running Casso first (R8's risk), then build it or the fallback behind the same interface.
6. Text in messages, the tooltip, `README.md`, and `docs/Serial.md`.
7. The quickstart on screen, the Tab walk of every page, the tree style check, and the changelog entry.

## Risks

- **Cloaking a composited window** is untried here (R8). Step 5 starts with the check, and the fallback is in research R8.
- **`050-Apple-III` edits the same Settings files.** It conflicts with `047-serial-connectivity` already. Moving most of `SettingsSheet.cpp` to a new file makes that merge harder to read, because Git may not follow the moved code. Whoever merges 050 applies its `SettingsSheet` changes to `MachineConfigSheet` by hand.
- **A page that writes a preference before OK and is not in a field list** would be saved by the other window's OK. The lists were made by reading each page for writes to `GlobalUserPrefs`. Step 1 repeats that read with a search, and the quickstart's table exercises each page.

## Open items for the owner

- The status bar icon, shown to the owner during implementation. The text in [contracts/ui-contract.md](contracts/ui-contract.md) was approved on 2026-12-27.
- Research R5: the General page's check boxes and anti-aliasing stay saved at once. Research R4: the text color and Screenshots edits become pending, so Cancel undoes them.
