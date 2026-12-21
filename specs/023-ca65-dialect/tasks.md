# Tasks: ca65 Assembler Dialect

**Input**: Design documents from `specs/023-ca65-dialect/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/cli.md](contracts/cli.md)

**Tests**: Required by Constitution Principle II.

New `.cpp` and `.h` files need entries in the `.vcxproj` of their project.

## Phase 1: Setup

- [x] T001 Build Debug x64 and run the Merlin and dialect test classes for a baseline

## Phase 2: Foundational

- [ ] T002 Add `DialectProfile::TryAssemble` and call it from `Assembler::Assemble`
- [ ] T003 Add the start address option and `FileReader::ReadBinaryFile` in `CassoCore/AssemblerTypes.h`
- [ ] T004 Add `DialectId::Ca65`, `Ca65Dialect`, and its registry row
- [ ] T005 [P] Add `Ca65SourceLines`, `Ca65Diagnostics`, and `Ca65SubsetBoundary`
- [ ] T006 [P] Add `Ca65Token`, `Ca65Features`, `Ca65Lexer`, and `Ca65TokenStream`
- [ ] T007 [P] Add `Ca65Expr`, `Ca65Symbol`, `Ca65Scope`, `Ca65SymbolTable`, `Ca65UnnamedLabels`, and `Ca65Segments`
- [ ] T008 Add `Ca65Context`, `Ca65ExprAnalyzer`, and `Ca65ExprParser`

## Phase 3: User Story 1, assemble real ca65 source (P1)

- [ ] T009 [US1] Add `Ca65Processor` and `Ca65Instructions`
- [ ] T010 [US1] Add `Ca65Conditionals`, `Ca65Macros`, and `Ca65TokenFunctions`
- [ ] T011 [US1] Add `Ca65Directives`, `Ca65DataDirectives`, `Ca65Structs`, and `Ca65MacroPackages`
- [ ] T012 [US1] Add `Ca65Layout` and `Ca65Session`
- [ ] T013 [US1] Add tests for each area in `UnitTest/Ca65*Tests.cpp`, with bytes from real `ca65`

## Phase 4: User Story 2, a clear error outside the subset (P1)

- [ ] T014 [US2] Report imported symbols, other segments, and linker tables as unsupported, through `Ca65SubsetBoundary`
- [ ] T015 [US2] Test that every boundary row has a diagnostic, and that `docs/Assembler.md` has every row

## Phase 5: User Story 3, the command line and its help (P2)

- [ ] T016 [US3] Add the subcommand, its flags, and `run --ca65` in `CassoCore/CommandLineParser.cpp`
- [ ] T017 [US3] Add `Ca65Mode` in `CassoEmuCore/Cli/`
- [ ] T018 [US3] Add ca65 to the usage text and `CassoCore/CommandLineHelp.cpp`
- [ ] T019 [US3] Test the flags, the default output, and the refusal of `--cpu`

## Phase 6: Polish

- [ ] T020 Add `scripts/RunCa65Oracles.ps1` and run it against real `ca65` and `ld65`
- [ ] T021 Update `docs/Assembler.md`, `README.md`, and `CHANGELOG.md`
- [ ] T022 Build with code analysis, run the touched test classes, and run `CheckStyle.ps1`
