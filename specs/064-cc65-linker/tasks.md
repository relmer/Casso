# Tasks: cc65 Assembler, Linker, and One-Step Build

**Input**: `specs/064-cc65-linker/` (spec.md, plan.md, research.md, data-model.md, contracts/)

**Tests**: Unit tests use mocks and byte arrays. The gates compare bytes with the real cc65 tools through scripts. One commit for each phase.

## Phase 1: Setup

- [x] T001 Add the `CassoCore/Cc65/` folder and its files to `CassoCore/CassoCore.vcxproj`, and the new test files to `UnitTest/UnitTest.vcxproj`
- [x] T002 [P] Add `scripts/BuildCc65TestLibrary.ps1`, which builds `apple2.lib` and `apple2enh.lib` from a cc65 tree's `libsrc` with that tree's tools into a folder given by a parameter (research R-012)
- [x] T003 [P] Add `scripts/RunCc65Oracles.ps1` for the four-way build comparison in quickstart.md, with the source sets from `UnitTest/Fixtures/Ca65` and a `-Source` parameter

## Phase 2: Foundational (object model, reader, codec)

- [x] T004 Define the module model in `CassoCore/Cc65/Cc65Object.h`: options, files, segments with fragments, imports, exports, debug symbols, line infos, assertions, scopes, spans, strings (data-model.md)
- [x] T005 Implement the variable-length integer and string encodings in `CassoCore/Cc65/Cc65ByteReader.cpp` and `Cc65ByteWriter.cpp`, and the expression tree encoding in `CassoCore/Cc65/Cc65ExprCodec.cpp`, with a depth limit; add `Cc65ObjectWriter.cpp`
- [x] T006 Implement `CassoCore/Cc65/Cc65ObjectReader.cpp`: header magic `0x616E7A55`, version `0x0011` only, every offset, size, index and count checked against the buffer
- [x] T007 [P] Add `UnitTest/Cc65Tests/Cc65ObjectTests.cpp` with objects from the real `ca65` as byte arrays, a wrong version, and truncated and corrupt inputs
- [x] T008 [P] Add expression cases to `UnitTest/Cc65Tests/Cc65ObjectTests.cpp`: leaf types, a null operand, the depth limit, and round trips

## Phase 3: User Story 1 - Assemble to an object file (P1)

**Goal**: `CassoCli ca65 game.s` writes `game.o` that the real `ld65` links to the real bytes.

**Independent Test**: `RunCc65Oracles.ps1` column "Casso ca65 + real ld65".

- [x] T009 [US1] Factor the checks that work without addresses out of `CassoCore/Ca65Layout.cpp` into `CassoCore/Ca65Checks.cpp`, and build a `Cc65Object` module in `CassoCore/Ca65ObjectBuilder.cpp` (research R-004)
- [x] T010 [US1] Accept `.import`, `.importzp`, `.export`, `.exportzp`, `.global`, `.globalzp`, `.forceimport`, `-U`, and any `.segment` title with its address size in `CassoCore/Ca65Directives.cpp` and `CassoCore/Ca65SymbolTable.cpp`
- [x] T011 [US1] Accept `.condes`, `.constructor`, `.destructor`, `.interruptor` and linker-defined symbols as imports
- [x] T012 [US1] Fold expressions as ca65 does and leave the rest as fragments in `CassoCore/Ca65ExprAnalyzer.cpp` (research R-003); write non-constant `.assert` conditions to the assertion table
- [x] T013 [US1] Implement `CassoCore/Ca65ObjectBuilder.cpp` and `CassoCore/Ca65ObjectDebugTables.cpp`: all twelve tables, `.fileopt`, and the debug symbols, line infos, scopes and spans under `-g`
- [x] T014 [US1] Remove the rows of `CassoCore/Ca65SubsetBoundary.cpp` that the linker makes unnecessary, and update the docs table source. Do this with T041: `run --ca65` uses those rows until it builds through the linker
- [x] T015 [US1] Make `CassoEmuCore/Cli/Ca65Mode.cpp` write the object, default `<source>.o`; remove `--start-addr` and the output-format and disk options from the `ca65` grammar in `CassoCore/CommandLineParserCa65.cpp`
- [x] T016 [US1] Print relocatable addresses in the listing as ca65 does (FR-008): `CassoCore/Ca65Listing.cpp` writes ca65's listing layout for the `ca65` command
- [x] T017 [P] [US1] Add `UnitTest/Ca65ObjectTests.cpp`: imports, exports, segments, condes, assertions, debug tables, read back through `Cc65ObjectReader`
- [x] T018 [US1] Gate: every source that the real tools build links to the real bytes from Casso's object with the real `ld65`, and `od65 --dump-all` prints matching tables except for the differences in research R-016

## Phase 4: User Story 2 - Link objects into a program (P1)

**Goal**: `CassoCli ld65 -C apple2-asm.cfg -o game.bin main.o util.o` writes the real linker's bytes.

**Independent Test**: `RunCc65Oracles.ps1` column "real ca65 + Casso ld65".

- [x] T019 [US2] Implement the configuration scanner and parser in `CassoCore/Cc65/Ld65ConfigScanner.cpp` and `Ld65ConfigParser.cpp`: `MEMORY`, `SEGMENTS`, `FILES`, `FORMATS`, `FEATURES`, `SYMBOLS`, `%O`, `%S`, expressions, comments; `o65` and `xex` formats are errors (research R-006)
- [x] T020 [P] [US2] Add `UnitTest/Ld65ConfigTests.cpp`: every attribute in data-model.md, and each error with its line
- [x] T021 [US2] Write Casso's built-in configurations in `CassoCore/Cc65/Configs/` with cc65's file titles, embed them, and select them by `-t` and by title (FR-011)
- [x] T022 [US2] Implement `CassoCore/Cc65/Cc65SearchPaths.cpp`: command-line folders, then the folder lists passed in for `CA65_INC`, `LD65_LIB`, `LD65_CFG`, `LD65_OBJ` and `CC65_HOME`; the modes read the environment (FR-016a, FR-016b)
- [x] T023 [US2] Implement symbol resolution in `CassoCore/Cc65/Ld65Linker.cpp`: imports to exports, address size checks, `SYMBOLS` entries, weak symbols, `--define`, `--force-import`; unresolved and duplicate errors list every module, and circular references between exports are errors (FR-014)
- [x] T024 [US2] Implement segment placement: load and run areas, `align`, `align_load`, `start`, `offset`, `fill`, `optional`, `define`, overflow errors with the area and the byte count
- [x] T025 [US2] Define the linker's symbols (`__NAME_LOAD__`, `__NAME_RUN__`, `__NAME_SIZE__`, memory area `START`, `SIZE`, `LAST`, `FILEOFFS`) and the condes tables
- [x] T026 [US2] Evaluate fragment expressions with range checks for each size and signedness, and link-time assertions
- [x] T027 [US2] Write `bin` output files in `CassoCore/Cc65/Ld65Outputs.cpp`, with fill between segments and several files from `FILES`
- [x] T028 [US2] Add the `ld65` grammar in `CassoCore/CommandLineParserLd65.cpp` and `CassoEmuCore/Cli/Ld65Mode.cpp`, with Casso's output options (contracts/cli.md); an ld65 option Casso does not honor is an error, and so is an output path equal to an input path
- [x] T029 [P] [US2] Add `UnitTest/Ld65LinkTests.cpp`: placement, symbols, errors, condes, assertions, with modules built in the tests
- [x] T030 [US2] Gate: real objects link to the real bytes with Casso's `ld65`, with cc65's configurations and with Casso's built-in ones (FR-011a)

## Phase 5: User Story 3 - Link against a cc65 library (P2)

**Goal**: `.lib` files link, and only the modules a program needs are included.

**Independent Test**: A program that calls library routines, linked by both linkers against one library.

- [x] T031 [US3] Implement `CassoCore/Cc65/Cc65LibraryReader.cpp`: magic `0x7A55616E`, version `0x000D`, the index, and module extraction with bounds checks
- [x] T032 [US3] Include library modules on demand, in command-line order and inside `--start-group` groups (research R-005)
- [x] T033 [P] [US3] Add `UnitTest/Cc65LibraryTests.cpp` with a small library made by the real `ar65`, as a byte array
- [x] T034 [US3] Gate: assembly programs linked against the libraries from `BuildCc65TestLibrary.ps1` match the real linker

## Phase 6: Map, label and debug files (US2 scenarios 6 and 7)

- [x] T035 [US2] Write the map file in `CassoCore/Cc65/Ld65MapFile.cpp` and the VICE label file in `CassoCore/Cc65/Ld65LabelFile.cpp` (research R-010)
- [x] T036 [US2] Build a `DebugFile` from the link result in `CassoCore/Cc65/Ld65DebugFile.cpp` and format it with `DebugFileWriter::FormatLinked` (research R-009)
- [x] T037 [P] [US2] Add `UnitTest/Ld65OutputTests.cpp`: map, label and debug file content, and a debug file read back through `DebugFileReader`
- [x] T038 [US2] Gate: a debug file from a two-module program loads in the debugger with lines and symbols for both modules

## Phase 7: User Story 4 - Build in one step (P2)

**Goal**: `CassoCli cl65 game.s` and `run game.s --ca65` assemble and link.

**Independent Test**: The 023 fixtures built with `cl65` match the bytes in the fixtures.

- [x] T039 [US4] Add the builder that assembles sources and links in memory in `CassoEmuCore/Cli/Cl65Mode.cpp`, with the default `-t apple2 -C apple2-asm.cfg` (FR-020a)
- [x] T040 [US4] Add the `cl65` grammar in `CassoCore/CommandLineParserCl65.cpp`: `-c`, `-Wa`, `-Wl`, `--asm-args`, `--ld-args`, `--dbgfile`, object and library inputs; C sources and C compiler options are errors (FR-017 to FR-019)
- [x] T041 [US4] Move `run --ca65` to the builder in `CassoEmuCore/Cli/RunMode.cpp`, with `--load` as the start address
- [x] T042 [US4] Move 023's output tests and fixtures from the direct path to `cl65` in `UnitTest/Ca65OutputTests.cpp` and `scripts/RunCa65Oracles.ps1`
- [x] T043 [P] [US4] Add `UnitTest/Cl65Tests.cpp` and the `ld65` and `cl65` rows in `UnitTest/CliSwitchCoverageTests.cpp` and `UnitTest/CommandLineTests.cpp`

## Phase 8: User Story 5 - Options that do what ca65's do (P2)

- [x] T044 [US5] Implement `-W <level>` and `--relax-checks` in the ca65 engine, each checked against the real tool
- [x] T045 [US5] Implement `-x` and `--list-bytes` in the listing; implement or make errors of `-S`, `--pagelength` and `--warn-align-waste` (FR-006)
- [x] T046 [P] [US5] Add tests for each option in `UnitTest/Ca65OutputTests.cpp` and update the option tables in `CassoCore/CommandLineParserCa65.cpp`
- [x] T047 [US5] Check `.macpack` and the macro packages built into ca65 (`generic`, `longbranch`, `cbm`, `cpu`, `apple2`) against the real tool, and write Casso's versions for the ones in scope (FR-008a)

## Phase 9: User Story 6 - Undocumented opcodes and ca65 disassembly (P3)

- [x] T048 [US6] Add the `6502X` table to `CassoCore/Ca65Processor.cpp`, checked one opcode at a time against the real tool, with tests in `UnitTest/Ca65OpcodeTests.cpp`
- [x] T049 [US6] After the `disasm` branch is in `035-debugger`: add the ca65 row in `CassoEmuCore/FileTypes/DisassemblySyntax.cpp`, the `--ca65` option, and the `a:` operands, `6502X` mnemonics and `.setcpu` line in `SourceDisassembler.cpp`, following `issue-121-disasm-ca65-output.md` in the shared notes
- [x] T050 [US6] Extend the disasm unit tests and the repository round trip to ca65

## Phase 10: Polish

- [x] T051 Redesign the general help page for the three cc65 commands and write the `ld65` and `cl65` pages in `CassoEmuCore/Cli/CommandLine.cpp`; show the text to the owner
- [x] T052 Update `docs/Assembler.md`, `README.md` and `CHANGELOG.md`; credit cc65 as the reference for the formats
- [x] T053 Add object, library and configuration cases to the hostile-input script and fix what they find (FR-024)
- [x] T054 Run the full comparison: `RunCc65Oracles.ps1` over the fixtures, cc65's `test/asm` and `libsrc`; the AS65 and Merlin corpora; the full unit test suite; `CheckStyle.ps1 -Mode Tree`; a code analysis build; time the `libsrc` link and compare it with the real linker's
- [x] T055 Update `specs/023-ca65-dialect` status notes where this feature replaces its behavior, and set this spec's status
- [x] T056 Read a file that a macro includes before the rest of the macro body, as ca65 does (`test/asm/listing/070-include-macro.s`), in `CassoCore/Ca65Files.cpp`
- [x] T057 Close the debug table differences in research R-016, or record why each one stays
- [x] T058 Report an error when directives give one symbol different address sizes, and match ca65's size after `.export name: abs` then `.export name`, in `CassoCore/Ca65Directives.cpp`

## Phase 11: User Story 7 - Create and edit libraries (P2)

- [x] T059 [US7] Add `CassoCore/Cc65/Cc65LibraryEditor.cpp`, which adds, replaces and removes modules and writes the library with ar65's layout (FR-028)
- [x] T060 [US7] Add the `ar65` grammar in `CassoCore/CommandLineParserAr65.cpp` and the command in `CassoEmuCore/Cli/Ar65Mode.cpp`, with its help page (FR-027, FR-029)
- [x] T061 [P] [US7] Add `UnitTest/Ar65Tests.cpp`, the editor tests in `UnitTest/Cc65LibraryTests.cpp`, and the `ar65` rows in `UnitTest/CliSwitchCoverageTests.cpp`
- [x] T062 [US7] Compare with the real ar65 over the fixtures, `test/asm`, `libsrc` and `apple2.lib`, and compare the libraries in `scripts/RunCc65Oracles.ps1`

## Phase 12: User Story 8 - Print the contents of object files (P3)

- [x] T063 [US8] Add `CassoCore/Cc65/Cc65ObjectDumper.cpp`, which prints the tables of an object file in od65's format (FR-031)
- [x] T064 [US8] Add the `od65` grammar in `CassoCore/CommandLineParserOd65.cpp` and the command in `CassoEmuCore/Cli/Od65Mode.cpp`, with its help page (FR-030)
- [x] T065 [P] [US8] Add `UnitTest/Od65Tests.cpp` and the `od65` rows in `UnitTest/CliSwitchCoverageTests.cpp`
- [x] T066 [US8] Compare with the real od65 over the fixtures, `test/asm`, and `libsrc`, and compare the output in `scripts/RunCc65Oracles.ps1`

## Phase 13: Warnings in macros

- [x] T067 Report a warning in a macro for each use, at the line of the use, with a note for each line of the macros in `CassoCore/Ca65Diagnostics.cpp`, and add the tests to `UnitTest/Ca65DiagnosticTests.cpp` (FR-032)

## Phase 14: Differences found with other projects

- [x] T068 Accept every option of the real tools that affects the output or the messages, in `CassoCore/CommandLineParserCa65.cpp`, `CassoCore/CommandLineParserLd65.cpp` and `CassoCore/CommandLineParserCl65.cpp`, with rows in `UnitTest/CliSwitchCoverageTests.cpp` (FR-013, FR-038)
- [x] T069 Write the files of `--create-dep` with `CassoCore/Ca65DependencyFile.cpp` (FR-037)
- [x] T070 Add ca65's limit of nested macros and `.repeat` blocks, and raise the limit on the expanded source, in `CassoCore/Ca65TokenStream.cpp` (FR-036)
- [x] T071 Report a zero page symbol defined after its use once, and not for a definition in an enclosing scope, in `CassoCore/Ca65Checks.cpp` (FR-034)
- [x] T072 Match the text of `.sprintf` in `CassoCore/Ca65TokenFunctions.cpp` (FR-035)
- [x] T073 Add an entry to the file table for each time a file is included, and match ca65's paths and search order, in `CassoCore/Ca65Files.cpp` and `CassoCore/Ca65ObjectBuilder.cpp` (FR-033)
- [x] T074 Compare with the real tools over a2d, msbasic, fs2, dos33fsprogs and ADTPro, with their options

## Phase 15: Color in the messages

- [x] T075 Color the messages of `ca65`, `ld65` and `cl65` with `CassoEmuCore/Cli/MessageColorizer.cpp` and `CassoEmuCore/Cli/MessageColorScope.cpp`, and add `UnitTest/MessageColorTests.cpp` (FR-039)

## Dependencies

- Phase 2 blocks everything.
- US1 (phase 3) and US2 (phase 4) are independent after phase 2: each is checked against the real tool on the other side. US2's built-in configurations and search paths are needed by US4.
- US3 needs US2. Phase 6 needs US2, and its debug file needs US1's `-g` tables.
- US4 needs US1 and US2. US5 needs US1. US6's `disasm` tasks wait for the `disasm` branch.

## Parallel examples

- T002, T003 with T004.
- T007, T008 once T005 and T006 exist.
- T020 with T021 and T022.

## Implementation strategy

Phases in order, with the gate of each phase passing before its commit. No
phase ships alone: the feature merges into `035-debugger` when all ten are
done and the owner has approved the user-facing text.
