# Implementation Plan: C Source-Level Debugging

**Branch**: `059-c-source-debugging` | **Date**: 2026-12-12 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/059-c-source-debugging/spec.md`

## Summary

Add an ELF and DWARF 5 reader for llvm-mos programs. It builds two things: a
`DebugFile` for 035's existing source views, breakpoints, and line table, and a
`CDebugInfo` with types, functions, inlined calls, and variable locations. On
top of these: C values in Watches, statement stepping with inline frames, a
typed C expression evaluator for watches and conditions, RC and RS register
registers pane, and a Soft stack pane. A second fixture program,
`calls`, tests real call frames, since the demo inlines every function. The cc65 reader counts `csym`
records, and a debug file with C symbols adds the approved notice to the load
reply and shows it once per path as an infobar. The llvm-mos fixtures are
built by a script from a pinned SDK; the cc65 fixtures come from `handoff/`.

## Technical Context

**Language/Version**: C++ stdcpplatest, MSVC v145+

**Primary Dependencies**: none new. ELF and DWARF are parsed in-tree; no
libdwarf or LLVM libraries (constitution, minimal dependencies).

**Storage**: user prefs for the cc65 notice (two keys, data-model.md).

**Testing**: CppUnitTestFramework. Unit tests in `UnitTest` build ELF and
DWARF bytes in memory with a test builder. Tests that read the checked-in ELF
files, and tests that run the programs, are in `ScenarioTests`.

**Target Platform**: Windows 10/11, x64 and ARM64.

**Project Type**: desktop application (emulator debugger), core libraries
`CassoCore` and `CassoEmuCore`.

**Performance Goals**: the demo's ELF loads in under 1 second, and a stop with
20 C watches updates within 50 ms (SC-003). Variable lookup by PC
uses ranges sorted once at load.

**Constraints**: works at past points in history (R-002); no change to the
meaning of 035 expressions (FR-031); no file I/O in unit tests.

**Scale/Scope**: programs up to 48 KB of code; tens of compilation units.

## Constitution Check

| Principle | Status |
|-----------|--------|
| I. Code quality, EHM | All new readers return HRESULT with EHM; parsing helpers are small static members. |
| II. Testing, isolation | Every reader takes bytes. Unit tests build them in memory (`DwarfImageBuilder`); fixture files are read only in `ScenarioTests`. |
| III. UX consistency | Notice text approved by the owner; console and MCP replies follow 035's reply lines. |
| IV. Performance | Indexes built once at load; no per-instruction allocation in stepping. |
| V. Simplicity | Typed C evaluator is separate from 035's evaluator rather than merged (R-005). No new dependency. |
| VI. Testable core | All logic in `CassoCore` and `CassoEmuCore`; UI changes are pane rows and an infobar in `CassoEmuCore/Ui`. |

No violations. Re-checked after Phase 1: passes.

## Project Structure

### Documentation (this feature)

```text
specs/059-c-source-debugging/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/user-facing.md
└── tasks.md
```

### Source Code

```text
CassoCore/Debugger/
├── DebugFile.h               # isStatement, hasCSymbols, cDebugInfo
├── DebugFileReader.cpp       # count csym records
├── LineTable.h/.cpp          # isStatement, inlineDepth
└── CDebug/
    ├── ElfImage.h/.cpp           # ELF32 headers, segments, sections, symtab
    ├── DwarfSections.h/.cpp      # section spans, str/addr/offset lookups
    ├── DwarfAbbrev.h/.cpp
    ├── DwarfInfoReader.h/.cpp    # DIE tree to CDebugInfo
    ├── DwarfLineProgram.h/.cpp   # line table to DebugLine with is_stmt
    ├── DwarfLocation.h/.cpp      # location expressions and lists
    ├── CDebugInfo.h/.cpp         # types, functions, blocks, variables, lookup by PC
    ├── CRegisterMap.h/.cpp       # DWARF register numbers, __rc0 base
    ├── CTypeFormatter.h/.cpp     # value text per type
    ├── CExpressionParser.h/.cpp
    ├── CExpressionEvaluator.h/.cpp
    ├── ElfDebugFileBuilder.h/.cpp  # CDebugInfo plus ElfImage to DebugFile
    └── Cc65Notice.h/.cpp         # the approved text

CassoEmuCore/Debugger/
├── BinaryImageReader.cpp     # ELF as a program
├── DebugProgramFiles.cpp     # ELF beside a program, notice line in replies
├── CallStack.h/.cpp          # CallStackFrame::softStackPointer
├── CFrameUnwinder.h/.cpp     # C and inline frames
├── RunStopHook.cpp           # is_stmt and inline depth in source steps
├── WatchTable.h/.cpp         # Kind::C
└── CWatchContext.h/.cpp      # frame, memory, and registers for the C evaluator

CassoEmuCore/Ui/Debugger/
├── AutoWatchBuilder.cpp      # locals and parameters of the selected frame
├── RegisterHistory.cpp       # undo of register edits
├── SoftRegisterLayout.cpp    # columns and cells of the Imaginary registers pane
├── Panes/SoftRegistersPane.cpp, Panes/SoftStackPane.cpp
└── Cc65NoticeInfobar.h/.cpp  # once per path, Don't show again

UnitTest/
├── DebuggerTests/CDebug/     # DwarfImageBuilder, then ElfImage, Dwarf*, CDebugInfo, CExpression*, CFrameUnwinder, Cc65Notice
└── Fixtures/Debugger/
    ├── LlvmMos/              # bounce.c, calls.c, area.c, their .sys and .sys.elf, LICENSE
    └── Cc65C/                # bounce.c, bounce.bin, bounce.dbg

ScenarioTests/CDebugFixtureTests.cpp      # readers against the checked-in ELF files
ScenarioTests/CSourceDebuggingTests.cpp   # the programs running

scripts/BuildCFixtures.ps1
```

**Structure Decision**: readers in `CassoCore/Debugger/CDebug` next to 035's
cc65 reader, run-time pieces in `CassoEmuCore/Debugger`, and pane changes in
`CassoEmuCore/Ui/Debugger`. Exact file splits follow `docs/class-design.md`
during tasks.

## Phases

1. **Script and fixtures** (US6): write `BuildCFixtures.ps1`, write `calls`,
   build both programs with the script, check in the cc65 files from
   `handoff/`, delete `handoff/`.
2. **Readers** (FR-001 to FR-005): ElfImage, DWARF sections, line program,
   DIE tree, locations, `CDebugInfo`, `ElfDebugFileBuilder`; ELF as a program.
3. **Variables** (US1): register map, value formatting, `CWatchContext`, auto
   watches, edits, hover tips.
4. **Stepping and frames** (US2): `isStatement` and `inlineDepth`, RS0 at JSR,
   `CFrameUnwinder`, step into, over, and out across inline frames.
5. **Expressions** (US3): parser, evaluator, name order, conditions.
6. **Registers and soft stack** (US4).
7. **cc65 notice** (US5).
8. **MCP fields, docs, changelog.**

## Complexity Tracking

None.
