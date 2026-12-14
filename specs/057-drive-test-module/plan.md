# Implementation Plan: CassoLink drive test

**Branch**: `057-drive-test-module` | **Date**: 2026-12-11 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/057-drive-test-module/spec.md`

## Summary

Add a link program module, `DriveTest.s`, that measures spindle speed in
CPU cycles, formats and verifies a disk with a pattern computed on the
Apple, and scans every quarter-track position. The module calls the
program's step, format, and read routines, which it imports as `p_*`
symbols. Results go to a results area in the module's memory. One routine
sends them, so the Apple finishes a run when the link drops, and a later
offline disk can display them instead. Raw track capture reuses the capture
module and saves a one-track WOZ. On the PC, an `IAppleDiagnostic` interface
and a `DiagnosticCatalog` list the tests, so later memory and system tests
join without changes. Casso Explorer adds a "Drive test" item under each
connected Apple, with a page that has a speed gauge and strip chart, a
sector grid, a quarter-track heat map, and a capture command. See
[research.md](research.md) for each decision.

## Technical Context

**Language/Version**: C++23, MSVC toolset v145 (VS 2026). NMOS 6502
assembly for the module, assembled at build time by Casso's assembler.

**Primary Dependencies**: CassoEmuCore (CassoLink host and session, the link
program, WOZ writer), Dxui

**Storage**: Reports saved as `.cassodiag` JSON files where the user chooses.
Captures saved as WOZ 2.

**Testing**: Microsoft Native CppUnitTest in `UnitTest` with fake results
bytes and the existing CassoLink fakes. `ScenarioTests` run the module in the
emulator over the serial link against WOZ fixtures (R9).

**Target Platform**: Windows 10 and 11, x64 and ARM64. On the Apple: any
machine the link program runs on with a Disk II controller or an IWM (//c,
IIgs), for a Disk II, an Apple 5.25 Drive, or the //c's internal drive. One
drive is tested at a time. The Apple ///, Apple 3.5 Drive, and UniDisk 3.5
are later modules.

**Project Type**: Desktop application (Win32 + Direct2D) with 6502 code
downloaded to the Apple

**Performance Goals**: A speed reading each second; format and verify under
3 minutes a pass; a scan under 5 minutes (SC-003, SC-004).

**Constraints**: The module fits `$5000-$8FFF` with its results area. Every
timing loop is cycle-counted with interrupts off. `MemoryMap.md` is updated
in the same change as the module. Clean-room: no code or data from commercial
utilities (FR-013). The program's floppy routines use buffers in the module
area, so the module reads the drive with its code and calls only the
program's motor and seek routines (research.md R2).

**Scale/Scope**: One module and its commands, four PC test classes and the
catalog, one Casso Explorer page, two Dxui controls.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Status | In this plan |
|---|---|---|
| I. Code Quality | Pass | EHM, one class per `.h`/`.cpp` pair, banners and alignment per `.github/copilot-instructions.md`. The module's header comment documents each command as the other modules do. |
| II. Testing Discipline | Pass | Unit tests for every decoder, the speed math, the findings, and the catalog, with fake bytes and no file I/O. Scenario tests for each test against WOZ fixtures, time-limited. |
| III. User Experience Consistency | Pass | The page uses Casso Explorer's theme, sentence case, and keyboard access for every control (FR-015). The destructive test's confirmation cancels by default. |
| IV. Performance Requirements | Pass | The page draws only when a result arrives. No polling beyond the link's existing tick. |
| V. Simplicity & Maintainability | Pass | The module reuses the program's disk routines through `p_*` imports. Capture reuses the existing module. |
| VI. Thin Executable, Testable Core | Pass | Everything is in CassoEmuCore and Dxui. |

No violations, so Complexity Tracking is empty.

**Post-design re-check**: passes. The results area header and Send results
are shared by any later diagnostics module, and add no code to the program.

## Project Structure

### Documentation (this feature)

```text
specs/057-drive-test-module/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/drive-test-commands.md
└── tasks.md
```

### Source Code (repository root)

```text
CassoEmuCore/CassoLink/Apple/
├── Modules/DriveTest.s             # new: speed, verify, scan, results area
├── MemoryMap.md                    # the module's results area
└── AppleSources.targets            # build the new module
CassoEmuCore/CassoLink/
├── CassoLinkCodec.h/.cpp           # the drive test commands
├── LinkProgram.h/.cpp              # kDriveTestModuleId, assemble the module
├── CassoLinkHost.h/.cpp            # requests and replies for the commands
└── Diagnostics/                    # new
    ├── IAppleDiagnostic.h
    ├── DiagnosticCatalog.h/.cpp
    ├── DiagnosticReport.h/.cpp     # .cassodiag save and load
    ├── DriveSpeedTest.h/.cpp
    ├── TrackVerifyTest.h/.cpp
    ├── QuarterTrackScan.h/.cpp
    └── TrackCaptureTest.h/.cpp     # capture module to a one-track WOZ
CassoEmuCore/CassoExplorer/
├── Browser/Preview/CassoLinkPreviewer.h/.cpp   # the Drive test item
└── Window/DriveTestPage.h/.cpp                 # new
Dxui/Widgets/
├── DxuiStripChart.h/.cpp           # new
└── DxuiHeatMap.h/.cpp              # new
UnitTest/CassoLink/Diagnostics/     # new
ScenarioTests/CassoLinkDriveTestTests.cpp       # new
UnitTest/Fixtures/CassoLink/DriveTest/          # WOZ fixtures
```

**Structure Decision**: The module joins the existing modules. The PC test
classes are in a new `Diagnostics` folder under CassoLink, so later
diagnostics have a home. The page is a Casso Explorer window class displayed
through the existing CassoLink previewer.

## Complexity Tracking

Empty.

## Redesign of 2026-12-13

The spec's 2026-12-13 session replaces the single page and the quarter-track
scan. The drive test becomes one window with a tree of computers, drives, and
saved runs. The Apple side becomes three modules (research.md R13). New PC
classes in `CassoLink/Diagnostics`: `DiagnosticStore`, `DriveAssignment`,
`DiskCheck`, `StepperTest`, `AlignmentTest`, `CrossCheck`, `DriveSuite`,
`FailureDiagnosis`, `SurfaceTest`, `SectorRecovery`, `DiskRecoveryScan`, and
`HealthReport`. New Casso Explorer pages: `ComputerPage`, `DrivePage`, and
`RunPage`. The emulator's floppy drive gets `DriveFaultModel` for tests.
Storage moves to the profile folder (R22). Decisions are in research.md R12
to R23, and the work is Phases 9 to 20 of tasks.md.

The constitution check is the same, with one addition under II: the
stepper and alignment thresholds can't be tested in the emulator, so they are
set and checked on the owner's //c (T119).
