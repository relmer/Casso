# Implementation Plan: Pascal Source-Level Debugging

**Branch**: `067-pascal-source-debugging` | **Date**: 2026-12-29 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/067-pascal-source-debugging/spec.md`

## Summary

Add Pascal as a debug language beside 6502, Applesoft BASIC, and C. A table of
Apple's interpreter builds locates the p-machine's registers in memory. On top
of it: a stop monitor at the interpreter's fetch address for line and p-code
steps and Pascal breakpoints, a frame walker for the call stack and variables,
a reader for compiler listings with a declaration parser for types, and a
decompiler that turns p-code into Pascal for programs with no listing. Both
sources feed one map from a Pascal position to a line, which 035's source view
uses while the stop is in Pascal. New panes show p-code, the p-machine's
registers, and the evaluation stack. User labels are saved in the debug
project. The Profiler attributes cycles to Pascal procedures. Everything works
for Apple Pascal 1.0 to 1.3 and Apple /// Pascal.

## Technical Context

**Language/Version**: C++ stdcpplatest, MSVC v145+

**Primary Dependencies**: none new. Builds on 035's debugger and on
`PCodeDisassembler`, `PascalCodefile`, and `PascalVolume`. The Apple /// part
builds on 050's machine.

**Storage**: the debug project (user labels, listing path, Pascal
breakpoints). No addition to a saved machine state.

**Testing**: CppUnitTestFramework. Unit tests build code files, listings, and
memory images in memory with a test builder. Tests that read checked-in
fixture files or run Apple's system are in `ScenarioTests`; the ones that
need Apple's disks skip when `CASSO_PASCAL_DISKS` is not set.

**Target Platform**: Windows 10/11, x64 and ARM64.

**Project Type**: desktop application (emulator debugger), core libraries
`CassoCore` and `CassoEmuCore`.

**Performance Goals**: no measurable emulation cost while no Pascal
breakpoint or step is armed (SC-006); a large code file decompiles in under
two seconds (SC-011); a stop updates every Pascal pane within 50 ms.

**Constraints**: works at past points in history; no file I/O in unit tests;
Apple's interpreters and system disks are not in the repository; clean-room
rule for the interpreter facts (addresses and layouts only, no code copied).

**Scale/Scope**: code files up to 16 segments and a few hundred procedures;
five interpreter versions, two of them in two builds.

## Constitution Check

| Principle | Status |
|-----------|--------|
| I. Code quality, EHM | Readers and the decompiler return HRESULT with EHM; passes are small classes with short functions. |
| II. Testing, isolation | Every reader and pass takes bytes or a mock `IDebugTarget`. Fixture files and Apple's disks are read only in `ScenarioTests`. |
| III. UX consistency | All new text is listed in contracts/user-facing.md for the owner's approval. Commands follow 035's console, MCP, and channel replies. Every pane is keyboard accessible. |
| IV. Performance | The fetch-address hook is armed only when needed (R-002); decompiled text is cached per code file. |
| V. Simplicity | The decompiler matches the compiler's known forms and does no general structuring (R-006). No new dependency. |
| VI. Testable core | All logic in `CassoCore` and `CassoEmuCore`; no code in an executable project. |

No violations. Re-checked after Phase 1: passes.

## Project Structure

### Documentation (this feature)

```text
specs/067-pascal-source-debugging/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/user-facing.md
└── tasks.md
```

### Source Code

```text
CassoCore/
├── PCodeDisassembler.h/.cpp        # dialect parameter
└── Debugger/Pascal/
    ├── PCodeDialect.h/.cpp             # opcode and standard procedure tables per version
    ├── PascalCodeImage.h/.cpp          # segments and procedures of a code file, PascalCodeFileId
    ├── PascalListingReader.h/.cpp
    ├── PascalDeclarationParser.h/.cpp
    ├── PascalType.h/.cpp               # types, sizes, value text
    ├── PascalListingCheck.h/.cpp       # listing against code file
    ├── PCodeFlowGraph.h/.cpp
    ├── PCodeExpressionBuilder.h/.cpp
    ├── PascalStructurer.h/.cpp
    ├── PascalTypeInference.h/.cpp
    ├── PascalWriter.h/.cpp
    ├── PascalDecompiler.h/.cpp         # runs the passes, FR-095a reasons
    ├── PascalSourceMap.h/.cpp          # position to line and back
    ├── PascalUserLabels.h/.cpp
    ├── PascalExpressionParser.h/.cpp
    └── PascalExpressionEvaluator.h/.cpp

CassoEmuCore/Debugger/Pascal/
├── PascalInterpreterTable.h/.cpp   # one row per interpreter build
├── PascalMachine.h/.cpp            # registers, current position
├── PascalSegmentTable.h/.cpp       # loaded segments
├── PascalFrameWalker.h/.cpp
├── PascalStopMonitor.h/.cpp        # breakpoints, steps, execution errors
├── PascalWatchContext.h/.cpp
├── PascalListingFinder.h/.cpp      # listing on the mounted disk or a host file
└── PascalProfileObserver.h/.cpp

CassoEmuCore/Debugger/
├── BreakpointTable.h/.cpp          # Pascal kinds
├── RunStopHook.cpp                 # third step unit
├── CallStack.cpp, WatchTable.cpp, ProfileNames.cpp
├── Handlers/PascalHandler.h/.cpp   # the `pascal` commands
└── Project/                        # labels, listing path

CassoEmuCore/Ui/Debugger/Panes/
├── PCodePane.h/.cpp
├── PascalRegistersPane.h/.cpp
└── PascalStackPane.h/.cpp

CassoEmuCore/FileTypes/PascalCodefile.cpp   # Pascal view in the preview

UnitTest/DebuggerTests/Pascal/      # PascalImageBuilder, then one test file per class
UnitTest/Fixtures/Debugger/Pascal/  # sample sources, listings, code files per version
ScenarioTests/PascalFixtureTests.cpp, PascalDebuggingTests.cpp, PascalRoundTripTests.cpp
scripts/BuildPascalFixtures.ps1
```

**Structure Decision**: file-format and language logic in
`CassoCore/Debugger/Pascal`, run-time pieces in `CassoEmuCore/Debugger/Pascal`,
panes in `CassoEmuCore/Ui/Debugger/Panes`. This is the layout 059 used for C.
Exact file splits follow `docs/class-design.md` during tasks.

## Phases

All phases ship together.

1. **Facts and fixtures**: get Apple's disks from the owner. Write
   `BuildPascalFixtures.ps1` and the fixture programs (a loop and arithmetic
   program, one with nested procedures and every type, one with segments and
   a unit, one with an assembly procedure, the walkthrough sample). Compile
   each with every version and check in the results. Read each interpreter
   and fill `PascalInterpreterTable`. Resolve every **Confirm** item in
   research.md and record the answer there.
2. **Code image and dialects** (FR-001 to FR-001b): `PascalCodeImage`,
   `PCodeDialect`, `PascalMachine`, `PascalSegmentTable`.
3. **P-code debugging** (US3): `PascalStopMonitor` at the fetch address, the
   third step unit, the three panes, `pascal` commands. Measure the armed and
   unarmed cost.
4. **Listings** (US1, US7): reader, declaration parser, types, the match
   check, the finder, `PascalSourceMap`, line breakpoints and line steps,
   pending breakpoints for segments not loaded, the infobars.
5. **Frames and variables** (US2): `PascalFrameWalker`, Call stack, Locals,
   Watches, value text and edits for every type.
6. **Decompiler** (US3a): flow graph, expression builder, structurer, type
   inference, writer, the fallback reasons, the round trip test, Casso
   Explorer's Pascal view.
7. **Labels**: `PascalUserLabels`, the label commands and UI, the debug
   project.
8. **Expressions and breakpoints** (US4, US5): parser, evaluator, conditions,
   variable-change breakpoints, execution error stops.
9. **Segments, units, assembly** (US6): steps across segment loads, unit
   listings, 6502 procedures.
10. **Profiler** (US8): `PascalProfileObserver`, procedure identifiers in the
    list, call tree, and flame graph.
11. **Apple ///** (US9): merge `050-Apple-III`, add its interpreter row and
    dialect, run every scenario test on it.
12. **Walkthrough, reference, and text** (US10): the Pascal tour, a Pascal
    chapter in `docs/Debugger-Reference.md`, the owner's approval of every
    string.

## Risks

- **Apple's disks**: phase 1 cannot start without them, and the round trip
  test depends on them. The owner is to supply them.
- **Facts from manuals only**: every **Confirm** item in research.md. Phase 1
  settles each before a later phase depends on it.
- **Copy-protected programs**: altered or encrypted p-code shows as p-code
  with a reason (FR-095a). The commercial test programs establish how common
  that is.
- **050 timing**: phase 11 waits for the Apple /// branch.

## Complexity Tracking

No constitution violations to justify.
