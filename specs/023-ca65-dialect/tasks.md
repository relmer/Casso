# Tasks: ca65 Assembler Dialect

**Input**: Design documents from `specs/023-ca65-dialect/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/cli.md](contracts/cli.md)

**Tests**: Required by Constitution Principle II.

New `.cpp` and `.h` files need entries in the `.vcxproj` of their project.

## Phase 1: Setup

- [x] T001 Build Debug x64 and run the Merlin and dialect test classes for a baseline

## Phase 2: Foundational

- [x] T002 Add `DialectProfile::TryAssemble` and call it from `Assembler::Assemble`
- [x] T003 Add the start address option and `FileReader::ReadBinaryFile` in `CassoCore/AssemblerTypes.h`
- [x] T004 Add `DialectId::Ca65`, `Ca65Dialect`, and its registry row
- [x] T005 [P] Add `Ca65SourceLines`, `Ca65Diagnostics`, and `Ca65SubsetBoundary`
- [x] T006 [P] Add `Ca65Token`, `Ca65Features`, `Ca65Lexer`, and `Ca65TokenStream`
- [x] T007 [P] Add `Ca65Expr`, `Ca65Symbol`, `Ca65Scope`, `Ca65SymbolTable`, `Ca65UnnamedLabels`, and `Ca65Segments`
- [x] T008 Add `Ca65Context`, `Ca65ExprAnalyzer`, and `Ca65ExprParser`

## Phase 3: User Story 1, assemble real ca65 source (P1)

- [x] T009 [US1] Add `Ca65Processor` and `Ca65Instructions`
- [x] T010 [US1] Add `Ca65Conditionals`, `Ca65Macros`, and `Ca65TokenFunctions`
- [x] T011 [US1] Add `Ca65Directives`, `Ca65DataDirectives`, `Ca65Structs`, and `Ca65MacroPackages`
- [x] T012 [US1] Add `Ca65Layout` and `Ca65Session`
- [x] T013 [US1] Add tests for each area in `UnitTest/Ca65*Tests.cpp`, with bytes from real `ca65`

## Phase 4: User Story 2, a clear error outside the subset (P1)

- [x] T014 [US2] Report imported symbols, other segments, and linker tables as unsupported, through `Ca65SubsetBoundary`
- [x] T015 [US2] Test that every boundary row has a diagnostic, and check `docs/Assembler.md` against the table

## Phase 5: User Story 3, the command line and its help (P2)

- [x] T016 [US3] Add the subcommand, its flags, and `run --ca65` in `CassoCore/CommandLineParser.cpp`
- [x] T017 [US3] Add `Ca65Mode` in `CassoEmuCore/Cli/`
- [x] T018 [US3] Add ca65 to the usage text and `CassoCore/CommandLineHelp.cpp`
- [x] T019 [US3] Test the flags, the default output, and the refusal of `--cpu`

## Phase 6: Polish

- [x] T020 Add `scripts/RunCa65Oracles.ps1` and run it against real `ca65` and `ld65`
- [x] T021 Update `docs/Assembler.md`, `README.md`, and `CHANGELOG.md`
- [x] T022 Build with code analysis, run the touched test classes, and run `CheckStyle.ps1`
