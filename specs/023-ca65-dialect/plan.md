# Implementation Plan: ca65 Assembler Dialect

**Branch**: `claude/ca65-dialect-92-8323c8` | **Date**: 2026-12-21 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/023-ca65-dialect/spec.md`

## Summary

Add a `ca65` subcommand that assembles one ca65 source file into one image, with
the same bytes that `ca65` and `ld65` produce. ca65 source is a stream of tokens,
and its macros, scopes, segments, and address sizes have rules the line-based
engine does not have. The dialect therefore has a separate engine in `CassoCore`,
called through one new virtual function on `DialectProfile`. The command line,
the artifact writers, the disk image output, and the diagnostics are shared with
the other dialects.

## Technical Context

**Language/Version**: C++ (`stdcpplatest`, MSVC v145 / VS 2026)

**Primary Dependencies**: None new.

**Testing**: Microsoft C++ Unit Test Framework in `UnitTest/`, with mock file
readers. The reference bytes come from real `ca65` 2.19 and `ld65`. A script,
`scripts/RunCa65Oracles.ps1`, repeats the comparison against an installed copy.

**Target Platform**: Windows 10/11, x64 and ARM64.

**Constraints**: The unmerged `035-debugger` branch changes
`CommandLineParser.cpp` and `AssemblySession.cpp` heavily. Edits to the shared
files are small and local. `AssemblySession` is not edited.

**Unknowns**: None. See [research.md](research.md).

## Constitution Check

| Principle | Verdict | How this plan satisfies it |
|---|---|---|
| **I. Code Quality** | PASS | One class per file pair, EHM where a call can fail, and `CheckStyle.ps1` on every new file |
| **II. Testing Discipline** | PASS | Every class is in `CassoCore` or `CassoEmuCore`, so `UnitTest` links it. Tests use mock readers and no real files |
| **III. UX Consistency** | PASS | Flags match the ones under `merlin`. Refusals use the shared wording |
| **IV. Performance** | PASS | No emulator path is touched |
| **V. Simplicity** | PASS with a note | A second engine is more code than a profile. The table below has the reason |
| **VI. Thin Exe, Testable Core** | PASS | `CassoCli` gains nothing |

## Project Structure

```text
CassoCore/
├── DialectProfile.h              # + TryAssemble, which returns nothing by default
├── Assembler.cpp                 # calls TryAssemble first
├── AssemblerTypes.h              # + the start address option, binary file reads
├── Dialect.h, DialectRegistry.cpp
├── CommandLineOptions.h, CommandLineParser.cpp, CommandLineHelp.cpp
├── Ca65Dialect                   # the profile
├── Ca65Session                   # the statement loop
├── Ca65Context                   # the state every part below reads
├── Ca65SourceLines, Ca65Diagnostics, Ca65SubsetBoundary
├── Ca65Token, Ca65Features, Ca65Lexer, Ca65TokenStream
├── Ca65Macros, Ca65TokenFunctions, Ca65Conditionals
├── Ca65Expr, Ca65ExprParser, Ca65ExprAnalyzer
├── Ca65Symbol, Ca65Scope, Ca65SymbolTable, Ca65UnnamedLabels
├── Ca65Processor, Ca65Instructions
├── Ca65Directives, Ca65DataDirectives, Ca65Structs, Ca65MacroPackages
└── Ca65Segments, Ca65Layout      # addresses, range checks, bytes, listing

CassoEmuCore/Cli/
├── Ca65Mode                      # NEW, beside MerlinMode
└── AssemblerMode.cpp, CommandLine.cpp, RunMode.cpp

UnitTest/
├── Ca65*Tests.cpp                # NEW
└── the dialect sweeps            # + a ca65 row each

scripts/RunCa65Oracles.ps1        # NEW
```

## Implementation Phases

1. **Reading source**: tokens, `.define`, macros, `.repeat`, and conditionals.
2. **Values**: expressions, symbols, scopes, and address sizes.
3. **Output**: instructions, data, segments, and layout.
4. **Refusals**: the boundary table and its documentation test.
5. **Command line**: the subcommand, `run --ca65`, and help.
6. **Comparison** with real `ca65`, then documentation.

## Complexity Tracking

| Violation | Why needed | Why the simpler alternative is worse |
|---|---|---|
| A second assembler engine | ca65 expands macros and `.define` by token, lets a directive end in the middle of a line, and chooses zero page from what is defined so far | A profile on `AssemblySession` parses whole lines and resolves forward references in a second pass. It would need a token stream, scopes, and segments, in the file the `035-debugger` branch rewrites |
