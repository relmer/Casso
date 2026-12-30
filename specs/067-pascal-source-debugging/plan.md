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
for Apple Pascal 1.0 to 1.3 and Apple /// Pascal 1.0 to 1.2.

## Technical Context

**Language/Version**: C++ stdcpplatest, MSVC v145+

**Primary Dependencies**: none new. Builds on 035's debugger and on
`PCodeDisassembler`, `PascalCodefile`, and `PascalVolume`. The Apple /// part
builds on 050's machine.

**Storage**: the debug project (user labels, listing path, Pascal
breakpoints). No addition to a saved machine state.

**Testing**: CppUnitTestFramework. Unit tests build code files, listings, and
memory images in memory with a test builder. Tests that read checked-in
fixture files or run Apple's system are in `ScenarioTests`. They use the
checked-in sources, listings, code files, and expected decompiled text, and
never run a compiler. A test that runs a program takes the interpreter from a
disk `scripts/FetchStockDisks.ps1` downloaded, and fails when the disk is
absent (R-012). Only `scripts/BuildPascalFixtures.ps1` compiles.

**Target Platform**: Windows 10/11, x64 and ARM64.

**Project Type**: desktop application (emulator debugger), core libraries
`CassoCore` and `CassoEmuCore`.

**Performance Goals**: no measurable emulation cost while no Pascal
breakpoint or step is armed (SC-005); a step over a short procedure in under
a tenth of a second (SC-006); a large code file decompiles in under two
seconds (SC-011); a stop updates every Pascal pane within 50 ms.

**Constraints**: works at past points in history; no file I/O in unit tests;
Apple's interpreters and system disks are not in the repository; clean-room
rule for the interpreter facts (addresses and layouts only, no code copied).

**Scale/Scope**: code files up to 16 segments and a few hundred procedures;
four Apple II versions, two of them in 64K and 128K builds, three Apple ///
versions, plus Apple's
run-time builds and the Wizardry interpreters (R-001).

## Constitution Check

| Principle | Status |
|-----------|--------|
| I. Code quality, EHM | Readers and the decompiler return HRESULT with EHM; passes are small classes with short functions. |
| II. Testing, isolation | Every reader and pass takes bytes or a mock `IDebugTarget`. Fixture files and Apple's disks are read only in `ScenarioTests`, and a test with a disk missing fails. |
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
    ├── PascalCodeImage.h/.cpp          # segments and procedures of a code file, segment hashes, PascalCodeFileId
    ├── PascalListingReader.h/.cpp
    ├── PascalDeclarationParser.h/.cpp
    ├── PascalType.h/.cpp               # types, sizes, value text
    ├── PascalListingCheck.h/.cpp       # listing against code file: lengths, offsets, dates, and each line's uses (FR-023a)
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
├── PascalInterpreterSearch.h/.cpp  # finds an interpreter the table lacks (FR-001d)
├── PascalMachine.h/.cpp            # registers, current position
├── PascalSegmentTable.h/.cpp       # loaded segments, each matched to a code file (R-015)
├── PascalFrameWalker.h/.cpp
├── PascalStopMonitor.h/.cpp        # breakpoints, steps, execution errors
├── PascalWatchContext.h/.cpp
├── PascalListingFinder.h/.cpp      # listing on the mounted disk or a host file
└── PascalProfileObserver.h/.cpp

CassoEmuCore/Debugger/
├── BreakpointTable.h/.cpp          # Pascal kinds
├── RunStopHook.cpp                 # third step unit
├── DebugProgramFiles.h/.cpp        # the `stepBySource` flag becomes a step unit with three values
├── DebugSessionView.h
├── CallStack.cpp, WatchTable.cpp, ProfileNames.cpp
├── Handlers/PascalHandlers.h/.cpp  # the `pascal` commands
└── Project/                        # labels, listing path

CassoEmuCore/Ui/Debugger/Panes/
├── PCodePane.h/.cpp
├── PascalRegistersPane.h/.cpp
└── PascalStackPane.h/.cpp

CassoEmuCore/FileTypes/PascalCodefile.cpp   # Pascal view in the preview

CassoEmuCore/Ui/Debugger/
├── DebuggerWalkthroughTopics.cpp   # the Pascal tour
└── WalkthroughSamples.cpp          # its sample: the code file, the listing, and a built p-machine state

UnitTest/DebuggerTests/Pascal/      # PascalImageBuilder, then one test file per class
UnitTest/Fixtures/Debugger/Pascal/  # per fixture: source; per version: listing, code file, expected decompiled text
ScenarioTests/PascalFixtureTests.cpp, PascalDebuggingTests.cpp, PascalDecompileTests.cpp
scripts/BuildPascalFixtures.ps1     # compiles the fixtures and makes the round trip check
scripts/FetchStockDisks.ps1         # the system disks of every version
```

**Structure Decision**: file-format and language logic in
`CassoCore/Debugger/Pascal`, as 059's C readers are in
`CassoCore/Debugger/CDebug`. Run-time pieces are in
`CassoEmuCore/Debugger/Pascal`, as the Applesoft BASIC ones are in
`CassoEmuCore/Debugger/Basic`. Panes are in `CassoEmuCore/Ui/Debugger/Panes`.
Exact file splits follow `docs/class-design.md` during tasks.

## Phases

All phases ship together.

1. **Facts and fixtures**: add each Apple II version's system disks to
   `FetchStockDisks.ps1`. Write `BuildPascalFixtures.ps1` and the fixture
   programs (a loop and arithmetic program, one with nested procedures and
   every type, one with segments and a unit, one with an assembly procedure,
   one with execution errors, the walkthrough sample). Compile each with
   every Apple II version and check in the listings and code files. Read each
   interpreter, including the run-time builds and the ones on the Wizardry
   disks, and fill `PascalInterpreterTable`. Resolve every **Confirm** item
   in research.md that has no later phase listed, and record the answer
   there. The Apple /// disks, fixtures, and facts are phase 11's.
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
   inference, writer, the fallback reasons, the round trip check in
   `BuildPascalFixtures.ps1`, the checked-in expected text, Casso Explorer's
   Pascal view. Decompile Wizardry I, II, and III for SC-010.
7. **Labels**: `PascalUserLabels`, the label commands and UI, the debug
   project.
8. **Expressions and breakpoints** (US4, US5): parser, evaluator, conditions,
   variable-change breakpoints, execution error stops.
9. **Segments, units, assembly** (US6): steps across segment loads, unit
   listings, 6502 procedures.
10. **Profiler** (US8): `PascalProfileObserver`, procedure identifiers in the
    list, call tree, and flame graph.
11. **Apple ///** (US9): merge `050-Apple-III`, add the disks of
    Apple /// Pascal 1.0, 1.1, and 1.2 to `FetchStockDisks.ps1`, compile the
    fixtures with each, add each interpreter's row and the dialect, run every scenario test on it.
12. **Walkthrough, reference, and text** (US10): the Pascal tour, a Pascal
    chapter in `docs/Debugger-Reference.md`, the owner's approval of every
    string.

## Risks

- **Apple's disks**: phase 1 needs a download address for each version. The
  1.3 boot disk is in `FetchStockDisks.ps1` today; the others are to be
  found. A version with no address goes to the owner (R-012).
- **Interpreters on commercial disks**: a publisher's changed copy may not
  fit a table row (R-001). Phase 1 reads the Wizardry interpreters before
  any later phase depends on SC-010.
- **Exact round trip**: FR-096 needs the same bytes, which depends on the
  **Confirm** items of R-006.
- **Stale listings**: the per-line check (FR-023a) uses the expression
  builder, so phase 4's listing check is finished in phase 6.
- **Interpreter search**: the pattern has to match every changed copy the
  tests use and nothing else in memory (R-001).
- **Facts from manuals only**: every **Confirm** item in research.md. Phase 1
  settles each before a later phase depends on it.
- **Copy-protected programs**: altered or encrypted p-code shows as p-code
  with a reason (FR-095a). The commercial test programs establish how common
  that is.
- **050 timing**: phase 11 waits for the Apple /// branch.

## Complexity Tracking

No constitution violations to justify.
