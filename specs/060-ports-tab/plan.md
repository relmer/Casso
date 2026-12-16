# Implementation Plan: Ports Tab and Printer Attachment on Its Connector

**Branch**: `060-ports-tab` | **Date**: 2026-12-16 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/060-ports-tab/spec.md`

## Summary

Add a Ports tab to the //c and //c Plus settings with a row each for Port 1, Port 2, and the disk port. Move the ImageWriter II's attachment from the Printing tab to each connector. Remove the one-printer limit from Settings and from the running machine.

The work has four parts:

1. Factor the row list, the Tab group, and the detail panel out of `SlotsPage` into a component both tabs use.
2. Make each connector independent in the staged settings and in `MachineHost`, with every attached printer writing to the one printer ring.
3. Build the Ports tab from the shared component, a shared serial attachment view, and the existing disk chain editor.
4. Replace the Printing tab's dropdown with a line per attached connector that opens the connector's row.

## Technical Context

**Language/Version**: C++ with the MSVC v145 toolset

**Primary Dependencies**: Dxui (in-house UI framework), EHM macros; no new dependency

**Storage**: `UserPrefs.json` and the machine JSON files under `Resources/Machines`; no new field

**Testing**: CppUnitTest in `UnitTest`, run by `scripts/RunTests.ps1`; mocks only, no file I/O

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application, logic in `CassoEmuCore`

**Performance Goals**: No measurable change to emulation speed. A machine with no printer does no added work per instruction beyond an empty-list check.

**Constraints**: Connector changes apply on the CPU thread without a restart. The printer ring has one producer thread (the CPU thread) and one consumer (the drain), and that stays true with several connectors.

**Scale/Scope**: Three rows on one new tab, changes to three existing tabs, and one change to the machine host

## Constitution Check

*GATE: Passed before Phase 0 and again after Phase 1.*

| Principle | Result | Evidence |
|---|---|---|
| I. Code Quality | Pass | EHM throughout, short functions, no anonymous namespaces, aligned declarations |
| II. Testing Discipline | Pass | Each component has unit tests that build it alone. Settings tests use the recording sink. No file I/O |
| III. UX Consistency | Pass | The Ports tab uses the Slots tab's component, and every control is a Tab stop |
| IV. Performance | Pass | See Performance Goals |
| V. Simplicity | Pass | Independent connectors remove the code that moves the printer and restores the displaced device |
| VI. Thin Executable | Pass | All new code is in `CassoEmuCore` |

No violations, so there is no Complexity Tracking section.

## Project Structure

### Documentation (this feature)

```text
specs/060-ports-tab/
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

### Source Code

```text
CassoEmuCore/Ui/Settings/
├── SettingsRowPanel.{h,cpp}        NEW  row list, Tab group, outline, and panel
├── SettingsTextRow.{h,cpp}         NEW  focusable text row for the Ports tab
├── SerialAttachmentView.{h,cpp}    NEW  device dropdown, note, and TCP port number
├── PortsPage.{h,cpp}               NEW  the Ports tab
├── ParallelCardPane.{h,cpp}        NEW  "Attached" choice for the parallel card
├── SlotsPage.{h,cpp}               uses SettingsRowPanel; has ParallelCardPane
├── SerialCardPage.{h,cpp}          uses SerialAttachmentView; edits the selected slot's card
├── DiskPortPage.{h,cpp}            detail pane of the Disk port row; heading removed
├── HardwarePage.{h,cpp}            serial port rows removed
├── PrintingPage.{h,cpp}            a line per connector in place of the dropdown
├── SettingsConnectors.{h,cpp}      independent connectors, addressed by slot
├── SettingsPanelState.{h,cpp}      same, and no printer handling when a card is turned off
├── SettingsJson.cpp                displaced-device keys removed
├── SettingsApplyAdapter.{h,cpp}    switches applied by slot
└── SettingsSheet.{h,cpp}           Ports tab, navigation from the Printing tab

CassoEmuCore/Shell/
├── MachineHost.{h,cpp}             printer on any number of connectors
├── MachineBuilder.cpp              same, when the machine is built
├── CpuCommandDispatcher.cpp        switch command with a slot
├── CpuCommandTargets.h             same
└── EmulatorShellCpuThread.cpp      same

CassoEmuCore/Core/MachineConfig.{h,cpp}                  list of printer connectors
Resources/Machines/Apple2c/Apple2c.json                  serial1 is the ImageWriter II
Resources/Machines/Apple2cPlus/Apple2cPlus.json          same; both old files' hashes go in the prior-hash list
UnitTest/UiTests/, UnitTest/EmuTests/                    tests for each component
```

**Structure Decision**: New UI classes go beside the existing settings pages. Each new class is one component with one job, as `docs/class-design.md` requires.

## Design

### Shared row panel

`SettingsRowPanel` has the geometry, selection, painted outline, and Tab group that are in `SlotsPage` today. Each row is added with a label and a value control: the Slots tab's value controls are its card dropdowns, and the Ports tab's are `SettingsTextRow` controls. The page adopts its detail controls into the component's Tab group and sets the group's contents when the selection callback runs. The component has no knowledge of slots, ports, or `SettingsPanelState`.

The extraction is a commit with no behavior change, and the existing Slots tests must pass on it before any other change.

### Serial attachment view

`SerialAttachmentView` contains the device dropdown, the note, and the TCP port number for one serial connector. `SerialCardPage` and `PortsPage` both use it. The device list is built in one function, so a device added there appears on every serial connector. The card's list also has the loopback plug and the two file attachments, as it does today.

Spec 047 has a class with this name at this path, with more devices. The public methods used here are a subset of its methods, so the merge takes 047's file and the callers compile with small edits. See [research.md](research.md), R7.

### Independent connectors

`SetPrinterConnection`, `GetPrinterChoices`, and the displaced-device fields are removed from `SettingsConnectors`. `GetPrinterConnections` returns every enabled connector with the printer. Choosing a device sets that connector and nothing else.

A Super Serial Card has one rule left: choosing the ImageWriter II sets printer mode and saves the earlier mode, and choosing another device restores the saved mode unless the user changed it. Changing the mode away from printer mode sets the card to "Not connected". Both results are visible in the same pane, with a note, so neither opens a message box.

`ApplyConnectors` applies each changed connector once. The release-then-attach order is no longer required.

### Printers in the running machine

`MachineHost` replaces its single printer port and slot with a printer endpoint for each port and an attached flag for each parallel card. `refs.printerRing` is set while any connector has the printer. Each endpoint has its busy line, and all of them watch the same ring. `StartPrinterDrain` starts the drain only when it isn't running, so attaching a second printer doesn't disturb a page in progress.

### Slot-addressed Super Serial Cards

The staged edits, the apply sink, the CPU command, and the shell's switch function take a slot. `MachineHost` has a list of Super Serial Cards by slot, as it has for parallel cards.

### Navigation

`SettingsSheet` has one function that selects a connector: it sets the active tab to Ports or Slots, selects the row, and moves the focus to the row's control. The Printing tab calls it through a callback with a `PrinterConnection`.

## Merge with Other Branches

| Branch | Overlap | Approach |
|---|---|---|
| `035-debugger` | `MachineHost` split into components, large edits to `SlotsPage`, `SettingsSheet`, and `HardwarePage` | The second branch to merge repeats its edits. The printer change in `MachineHost` is small and in one commit, so it can be applied to 035's `MachineConnectors` |
| `047-serial-connectivity` | `SerialAttachmentView`, its "Serial ports" tab, `SerialCardPage`, and the //c port 1 default | 047's view replaces this one. Its `SerialPortsPage` is deleted in favor of the Ports tab. The default is the same edit on both branches |

## Phases

1. Setup
2. Shared row panel, with no behavior change
3. Several printers, and cards addressed by slot, in the running machine
4. Serial ports on the Ports tab (US1)
5. Independent connectors in the staged settings, and the printer on each (US2)
6. Keyboard (US5)
7. Printing tab lines (US3)
8. Disk port row (US4)
9. Documentation and verification

US3 and US4 are P2 and do not depend on each other.
