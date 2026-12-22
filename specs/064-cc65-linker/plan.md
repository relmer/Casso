# Implementation Plan: cc65 Assembler, Linker, and One-Step Build

**Branch**: `claude/ca65-linker-035` | **Date**: 2026-12-21 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/064-cc65-linker/spec.md`

## Summary

`CassoCli ca65` writes cc65 object files, a new `CassoCli ld65` links them
with cc65 configurations and libraries, and a new `CassoCli cl65` does both in
one step. The ca65 engine from 023 already has segments made of fragments with
expression trees and a late layout step. The layout step is split in two: the
assembler writes what it has to an object file, and a new link library places
segments and finishes the expressions. The one-step paths (`cl65`,
`run --ca65`) pass the object in memory, with no file.

## Technical Context

**Language/Version**: C++ (stdcpplatest, MSVC v145+)

**Primary Dependencies**: Windows SDK and the C++ STL. cc65's Apple II linker
configuration files ship as data (see Constitution Check).

**Storage**: Files. Objects (`.o`), libraries (`.lib`), configurations
(`.cfg`), programs, map, label and debug files.

**Testing**: Microsoft C++ Unit Test Framework, with mock file readers and
writers and byte arrays in the tests. Comparison scripts against the real
cc65 tools, outside the unit tests, as `scripts/RunCa65Oracles.ps1` does.

**Target Platform**: Windows 10/11, x64 and ARM64.

**Project Type**: CLI subcommands over a core library.

**Performance Goals**: Linking cc65's whole Apple II library source set takes
seconds, not minutes.

**Constraints**: Bytes identical to the real `ld65`. No crash or hang on
malformed input. No cc65 code copied. AS65 and Merlin paths untouched.

**Scale/Scope**: Three subcommands, an object writer and reader, a library
reader, a configuration parser, a linker, and three output writers.

## Constitution Check

- **I. Code Quality**: EHM, formatting rules, no free helper functions. PASS.
- **II. Testing Discipline**: unit tests use mocks and in-memory files. Real
  files are compared by scripts and scenario tests. PASS.
- **III. User Experience Consistency**: three new help pages and a changed
  `ca65` page. The owner approves the text before merge. PASS with review.
- **IV. Performance**: no hot path changes. PASS.
- **V. Simplicity**: the link library is separate from the assembler. PASS.
- **VI. Thin Executable, Testable Core**: parsing is in `CassoCore`, the
  modes are in `CassoEmuCore/Cli`, and no logic is added to `CassoCli.exe`. PASS.
- **Dependencies: NEEDS AN AMENDMENT.** The owner chose to ship cc65's Apple II
  `.cfg` files. The allowlist requires an entry for anything distributed with
  a release, vendored under `External/` with a license file and a
  `README.casso.md`. It also lists MIT, BSD, Apache and public domain, and
  cc65 is zlib, which is permissive and not on that list. The amendment adds
  zlib to the accepted licenses and a row for the cc65 configuration files.
  The owner approves the amendment text. Until then the files are not added.

## Project Structure

### Documentation (this feature)

```text
specs/064-cc65-linker/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   ├── cli.md
│   └── formats.md
└── tasks.md
```

### Source Code (repository root)

```text
CassoCore/
├── Ca65*.cpp/.h               existing engine; layout split, object writer added
├── Ca65ObjectWriter.*         segments, imports, exports, debug data to a cc65 object
├── Cc65/                      new: shared by the linker and the writer
│   ├── Cc65Object.*           the in-memory object module
│   ├── Cc65ObjectReader.*     bytes to a module, with every bound checked
│   ├── Cc65LibraryReader.*    library index and module extraction
│   ├── Cc65ExprCodec.*        expression trees to and from the file encoding
│   ├── Ld65Config*.*          scanner, parser and the configuration model
│   ├── Ld65Linker.*           module selection, symbols, placement, fix-ups
│   ├── Ld65Outputs.*          binary files, map file, label file
│   ├── Ld65DebugFile.*        link result to DebugFile for DebugFileWriter
│   └── Cc65SearchPaths.*      -I/-L folders and cc65's environment variables
├── CommandLineParserCa65.cpp  existing; object output and option fixes
├── CommandLineParserLd65.cpp  new
└── CommandLineParserCl65.cpp  new
External/cc65-cfg/             cc65's Apple II .cfg files, LICENSE, README.casso.md
CassoEmuCore/Cli/
├── Ca65Mode.*                 writes the object
├── Ld65Mode.*                 new
└── Cl65Mode.*                 new; run --ca65 uses the same builder
UnitTest/
├── Ca65ObjectTests.cpp, Cc65ObjectReaderTests.cpp, Cc65LibraryTests.cpp
├── Ld65ConfigTests.cpp, Ld65LinkTests.cpp, Ld65OutputTests.cpp
└── Cl65Tests.cpp, and rows in the command-line sweep tests
scripts/
└── RunCc65Oracles.ps1         the three-way byte comparison
```

**Structure Decision**: The link code is in `CassoCore/Cc65/` so the unit
tests can call it, and so `Ca65*` is only the assembler. The command-line parsers
follow `CommandLineParserCa65.cpp`: one file for each grammar.

## Phases

1. **Object model and codec.** `Cc65Object`, the reader, and the expression
   codec, tested on objects from the real `ca65` saved as byte arrays.
2. **ca65 writes objects.** Split `Ca65Layout`; add imports, exports,
   `.global`, free segments, `.condes`, assertions for link time, line
   info, scopes and spans. Remove the subset-boundary rows that the linker
   makes unnecessary. Gate: real `ld65` links Casso's objects to the real
   bytes.
3. **Configuration.** Scanner and parser for `.cfg`, the built-in files, and
   search paths.
4. **Linker.** Module selection, symbol resolution, segment placement,
   linker-defined symbols, condes tables, expression evaluation with range
   checks, binary output. Gate: Casso's `ld65` links real objects to the real
   bytes.
5. **Libraries.** Index, on-demand modules, groups. Gate: library sources
   linked against a real `apple2.lib`.
6. **Map, label and debug files.**
7. **`cl65` and `run --ca65`.** The 023 fixtures move to `cl65`.
8. **Option fixes and `6502X`.**
9. **`disasm --ca65`,** once the `disasm` branch is in 035.
10. **Help, docs, changelog, and the full comparison run.**

One commit for each phase, pushed.

## Complexity Tracking

| Violation | Why Needed | Why Not the Simpler Alternative |
|-----------|------------|-------------------------------------|
| Shipping third-party data files (cc65 `.cfg`) | Segment placement must match cc65's exactly, and the owner chose cc65's files | New files with the same layout are more work and can drift from cc65's |
