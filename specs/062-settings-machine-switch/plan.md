# Implementation Plan: Settings Follow the Picked Machine

**Branch**: `062-settings-machine-switch` | **Date**: 2026-12-21 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/062-settings-machine-switch/spec.md`

## Summary

Picking a machine on the Settings window's Machine tab loads that machine's settings into the staged state and rebuilds every per-machine tab. Each visited machine has a staged copy until OK or Cancel. OK saves every visited machine with unsaved edits and switches to the picked machine. Cancel discards them all. The running machine previews the picked machine's monitor type and drive sounds, and the machine list marks machines with unsaved edits.

The work has five parts:

1. Add a plain-data stage to `SettingsPanelState` that can be taken out of the state and put back, so the pages' pointer to the one state object is valid across picks.
2. Add `SettingsMachineStages`, which has the stage of every visited machine, the picked machine, and the running machine, and loads a machine's settings through an interface a test can fake.
3. Rework `SettingsApplyController` so the picked machine replaces the pending machine, OK saves every edited stage ahead of the switch, and the previews are undone on every exit.
4. Rework `SettingsSheet` so a pick swaps the stage, updates tab visibility without the firmware prompt or the sparkle, rebuilds the per-machine pages, and refreshes the focus order.
5. Mark edited machines in `HardwarePage`'s machine dropdown.

## Technical Context

**Language/Version**: C++ with the MSVC v145 toolset

**Primary Dependencies**: Dxui (in-house UI framework), EHM macros; no new dependency

**Storage**: Each machine's saved settings through `UserConfigStore::Load` and `SaveDelta`; no new file or field

**Testing**: CppUnitTest in `UnitTest`, run by `scripts/RunTests.ps1`; mocks only, no file I/O

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application, logic in `CassoEmuCore`

**Performance Goals**: A pick finishes in under 250 ms (SC-005). The load is one embedded config parse and one saved-settings read.

**Constraints**: A pick writes nothing and downloads nothing. Every save at OK finishes before the machine switch is posted. The pages' `SettingsPanelState *` stays valid across picks.

**Scale/Scope**: One new class and one new interface in `CassoEmuCore/Ui/Settings`, changes to `SettingsPanelState`, `SettingsMachineCatalog`, `SettingsApplyController`, `SettingsSheet`, `SettingsDriveAudition`, and `HardwarePage`

## Constitution Check

*GATE: Passed before Phase 0 and again after Phase 1.*

| Principle | Result | Evidence |
|---|---|---|
| I. Code Quality | Pass | EHM throughout, short functions, no anonymous namespaces, aligned declarations, verb-first function names |
| II. Testing Discipline | Pass | `SettingsMachineStages` is built alone with a fake settings source. The stage round trip, the save list, and the dropdown label are data-in, data-out. No file I/O |
| III. UX Consistency | Pass | OK, Cancel, the confirmation, and the pending notice follow today's rules. Every rebuilt control is a Tab stop. New user-facing text is listed in [contracts/ui-contract.md](contracts/ui-contract.md) for the owner's approval |
| IV. Performance | Pass | See Performance Goals. Nothing is added to the emulation path |
| V. Simplicity | Pass | One state object and one stage per machine. The pending-machine string is removed in favor of the picked machine |
| VI. Thin Executable | Pass | All new code is in `CassoEmuCore` |

No violations, so there is no Complexity Tracking section.

## Project Structure

### Documentation (this feature)

```text
specs/062-settings-machine-switch/
├── spec.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   └── ui-contract.md
├── checklists/
│   └── requirements.md
└── tasks.md
```

### Source Code (repository root)

```text
CassoEmuCore/Ui/Settings/
├── SettingsPanelState.h/.cpp        # Stage struct, ExportStage, ImportStage
├── IMachineSettingsSource.h         # new: load one machine's default and merged documents
├── SettingsMachineStages.h/.cpp     # new: visited stages, picked machine, save list
├── SettingsMachineCatalog.h/.cpp    # implements IMachineSettingsSource; load by machine id
├── SettingsApplyController.h/.cpp   # picked machine replaces pending machine; save every edited stage
├── SettingsDriveAudition.h/.cpp     # put the running machine's levels back on a pick and at OK
├── SettingsSheet.h/.cpp             # pick handler, RebuildMachinePages, tab visibility on a pick
└── HardwarePage.h/.cpp              # edited-machine mark in the dropdown

UnitTest/UiTests/
├── SettingsMachineStagesTests.cpp   # new
├── SettingsPanelStateTests.cpp      # stage round trip
└── HardwarePageTests.cpp            # dropdown labels
```

**Structure Decision**: Everything is in `CassoEmuCore/Ui/Settings`, beside the classes it changes, with tests in `UnitTest/UiTests`. The `Casso` executable is not touched.

## Design

The decisions and their reasons are in [research.md](research.md). The types are in [data-model.md](data-model.md). In brief:

- **One state object.** Every page has a `SettingsPanelState *` to the sheet's `m_state`. A pick exports the picked machine's stage from `m_state`, stores it in `SettingsMachineStages`, and imports the newly picked machine's stage. No page is re-pointed.
- **A pick.** `SettingsSheet::OnMachinePicked` calls `SettingsMachineStages::Pick`. On success it updates tab visibility, rebuilds the per-machine pages, previews the monitor type, refreshes the focus order, and refreshes the OK label. On failure it selects the previous machine in the dropdown again and shows a message box.
- **OK.** `SettingsApplyController::CommitApply` saves every edited stage. The running machine's edits go through `SettingsPanelState::Apply` and the live sink only when the running machine is picked. Every other stage is saved with `BuildCurrentJson` and `SaveDelta`, without the sink. The switch is posted last.
- **Cancel.** The stages are dropped, and the monitor type and drive sound previews are undone from the baselines taken when the window opened.
- **Previews.** The monitor type goes live on a pick and on an edit. The drive sound audition already reads `m_state`, which is the picked machine's. The running machine's values are pushed back when it is picked again and when OK starts a switch, so no preview remains after a switch abandoned at the ROM download.
- **The mark.** The sheet's dialog tick passes the set of edited machine ids to `HardwarePage`, which appends the mark to those dropdown items.
