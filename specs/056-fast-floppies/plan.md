# Implementation Plan: Fast Floppies

**Branch**: `056-fast-floppies` | **Date**: 2026-12-09 | **Spec**: [spec.md](spec.md)
**Input**: Feature specification from `specs/056-fast-floppies/spec.md`

## Summary

Run the whole machine at Maximum while the guest reads or writes a floppy,
and return to the user's speed a tenth of a second of emulated time after the
last access. The mechanism already exists for tape:
`CpuManager::SetMaximumOverride` plus `TapeTurboGovernor`, applied once per
frame in `EmulatorShell::ApplyTapeTurbo`. This feature adds a floppy governor
beside it, merges the two into one override with a reason, adds a global
preference, a per-machine flag, a per-disk mark keyed by
`DiskIdentity` SHA-256, and a status bar readout of Max with a floppy or
cassette icon.

## Technical Context

**Language/Version**: C++ (MSVC, `/std:c++latest`), per `.github/copilot-instructions.md`
**Primary Dependencies**: CassoEmuCore (Disk2Controller, Iwm, Sony35Drive, CpuManager, ShellStatusBar, DiskPage), Dxui
**Storage**: `UserPrefs.json` (global switch, per-disk marks); machine config JSON (per-machine flag)
**Testing**: UnitTest project with mocks only; one scenario test for boot timing
**Target Platform**: Windows 10/11 x64 and ARM64
**Project Type**: Desktop emulator, core library plus thin executable
**Performance Goals**: SC-001, a DOS 3.3 boot at Authentic in at most a quarter of the wall-clock time with the switch off
**Constraints**: drive and CPU stay in step in emulated cycles (FR-008); the per-access cost on the drive's soft-switch path is one store of the bus cycle
**Scale/Scope**: Disk II, 3.5-inch drives on the IWM card, //c Plus port, UniDisk 3.5

## Constitution Check

| Principle | Status |
| --- | --- |
| I. Code Quality (EHM, style) | Pass: no new patterns |
| II. Testing Discipline | Pass: governor and identity lookup are pure and unit-tested with mocks |
| III. UX Consistency | Pass: toggle sits beside fast tape on the Disk page; context menu entry matches existing drive menu items |
| IV. Performance | Pass: one store per drive access; governor runs once per frame |
| V. Simplicity | Pass: reuses the tape override; no speaker or video detection (FR-013) |
| VI. Thin Executable, Testable Core | Pass: all code in CassoEmuCore |

Post-design re-check: unchanged result.

## Project Structure

### Documentation (this feature)

```text
specs/056-fast-floppies/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/ui.md
└── tasks.md          (from /speckit-tasks)
```

### Source Code (repository root)

```text
CassoEmuCore/
├── Machines/Apple2/Common/Disk2Controller.{h,cpp}   last data-latch access cycle
├── Devices/Floppy35/Iwm.{h,cpp}                     last data-register access cycle
├── Shell/FloppyTurboGovernor.{h,cpp}                new, beside TapeTurboGovernor
├── Shell/CpuManager.{h,cpp}                         override reason (none, tape, floppy)
├── Shell/EmulatorShellCpuThread.cpp                 ApplyTapeTurbo becomes ApplyLoadTurbo
├── Shell/Components/ShellStatusBar.{h,cpp}          Max plus icon readout
├── Ui/Settings/DiskPage.{h,cpp}                     Fast floppy loading toggle
├── Core/MachineConfig.{h,cpp}                       fastFloppies flag
├── Config/UserConfigStore.cpp                       fastFloppyLoading default, realSpeedDisks list
└── Ui/Chrome/DriveWidget.cpp                        "Load at real speed" context menu item
UnitTest/
├── FloppyTurboGovernorTests.cpp
└── RealSpeedDiskListTests.cpp
```

**Structure Decision**: all logic lives in CassoEmuCore. The executable does
not change.

## Complexity Tracking

None.
