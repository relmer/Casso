# Tasks: C Source-Level Debugging

**Input**: Design documents from `specs/059-c-source-debugging/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/user-facing.md, quickstart.md

**Tests**: required by the constitution (Principle II). Unit tests build their
input in memory with `DwarfImageBuilder` and read no files (FR-062). Tests that
read the checked-in ELF files are in `ScenarioTests/CDebugFixtureTests.cpp`.

**Format**: `[ID] [P?] [Story] Description`. `[P]` means a different file with no
dependency on an unfinished task.

## Phase 1: Setup (script and fixtures)

- [x] T001 Create `CassoCore/Debugger/CDebug/` and `UnitTest/DebuggerTests/CDebug/` and add them to `CassoCore.vcxproj`, `UnitTest.vcxproj`, and their `.filters`
- [x] T002 Write `scripts/BuildCFixtures.ps1` per research.md R-009: download `llvm-mos-windows.7z` from the v23.4.0 GitHub release to `%LOCALAPPDATA%\Programs\llvm-mos-sdk-23.4.0`, check SHA-256 `1ccfee003fd0cbbe9311b285ebb8c46548f036d3a32ac9cf2881fe46e9cb0a52`, extract with Windows `tar` (if `tar` cannot read the archive, require 7-Zip and report where to get it), reuse an existing copy, build each program in a temporary folder with `mos-apple2-clang -Os -g -ffile-prefix-map=<build folder>=. -ffile-prefix-map=<SDK folder>=llvm-mos-sdk`, and copy each `.sys` and `.sys.elf` into `UnitTest/Fixtures/Debugger/LlvmMos/`; on a hash mismatch, stop without changing files (FR-061)
- [x] T003 [P] Add an exception for `scripts/BuildCFixtures.ps1` to the rule in `.github/copilot-instructions.md` that only `FetchRoms.ps1` may fetch a binary
- [x] T004 Copy `handoff/llvm-mos/bounce.c` to `UnitTest/Fixtures/Debugger/LlvmMos/`, build `bounce.sys` and `bounce.sys.elf` with the script, and add a `LICENSE` file stating that the runtime linked into the binaries is from llvm-mos-sdk v23.4.0, Apache 2.0 with the LLVM exception (FR-060)
- [x] T005 Write `calls.c` and `area.c` in `UnitTest/Fixtures/Debugger/LlvmMos/` per research.md R-011, add `calls` to the script (`-o calls.sys calls.c area.c`), and build it; confirm in the ELF's symbol table that the `noinline` functions are separate functions (FR-060a)
- [x] T006 [P] Copy `handoff/cc65/bounce.c`, `bounce.bin` (headerless, load address $0803), and `bounce.dbg` to `UnitTest/Fixtures/Debugger/Cc65C/`, with a `README.md` containing the build command `cl65 -t apple2 -g -O` and cc65 2.19
- [x] T007 Scenario test in `ScenarioTests/CDebugFixtureTests.cpp` that opens each new fixture and checks that no llvm-mos ELF contains an absolute path
- [x] T008 Delete `handoff/` once T004 to T007 are committed

## Phase 2: Foundational (readers all stories depend on)

- [x] T009 Write the test-only `DwarfImageBuilder` in `UnitTest/DebuggerTests/CDebug/DwarfImageBuilder.h/.cpp`: builds an ELF32 image in memory with program headers, `.symtab`, and DWARF 5 sections from calls that add abbreviations, DIEs, strings, line program rows, range lists, and location lists; unit test that its output has the bytes passed to each call
- [x] T010 [P] Unit tests for `ElfImage` in `UnitTest/DebuggerTests/CDebug/ElfImageTests.cpp` with built images: entry, `PT_LOAD` segments with and without file bytes, sections by name, symbols; bad magic, class 2, wrong machine, truncated section
- [x] T011 Implement `ElfImage::Parse (std::span<const Byte>, ElfImage &, std::string & error)` in `CassoCore/Debugger/CDebug/ElfImage.h/.cpp`: headers, `PT_LOAD` segments with their flags, sections by name, `.symtab` with `.strtab`
- [x] T012 [P] Unit tests for DWARF primitives in `UnitTest/DebuggerTests/CDebug/DwarfSectionsTests.cpp`: ULEB128 (padded forms included), SLEB128, `strx`, `addrx`, `str_offsets` base, abbreviation table decode
- [x] T013 Implement `DwarfSections` and `DwarfAbbrev` in `CassoCore/Debugger/CDebug/DwarfSections.h/.cpp` and `DwarfAbbrev.h/.cpp`: DWARF 5, 32-bit format, the address size from each header, every form llvm-mos writes in the fixtures
- [x] T014 [P] Unit tests for the line program in `UnitTest/DebuggerTests/CDebug/DwarfLineProgramTests.cpp`: file table from `.debug_line_str`, relative and absolute paths, rows with `is_stmt` set and clear, end of sequence
- [x] T015 Implement `DwarfLineProgram` in `CassoCore/Debugger/CDebug/DwarfLineProgram.h/.cpp`: DWARF 5 header, standard and extended opcodes, rows with address, file, line, column, `is_stmt`
- [x] T016 Map DWARF register numbers to A, X, Y, RC0-RC31, RS0-RS15, and the 1-bit registers in `CassoCore/Debugger/CDebug/CRegisterMap.h/.cpp` from llvm-mos's `MOSRegisterInfo.td`, with RC0's address from `__rc0` (R-003); unit tests for each group and for an unmapped number
- [x] T017 [P] Unit tests for locations in `UnitTest/DebuggerTests/CDebug/DwarfLocationTests.cpp`: `DW_OP_reg0`, `DW_OP_regx`, `DW_OP_bregx` on RS0, `DW_OP_fbreg`, `DW_OP_addr` and `addrx`, `DW_OP_lit` and constants with `DW_OP_stack_value`, `DW_OP_convert` from a 1-bit register to 16 bits, `DW_OP_piece` with an empty piece, a struct split over a stack slot, two registers, and an empty piece, a location list with `DW_LLE_offset_pair` and `base_addressx`, a PC with no entry, and an unmapped register
- [x] T018 Implement `DwarfLocation` in `CassoCore/Debugger/CDebug/DwarfLocation.h/.cpp`: reduce an expression to the pieces in data-model.md, evaluate computed pieces at a stop, and look up a location list by PC (FR-003)
- [x] T019 [P] Unit tests for the DIE tree in `UnitTest/DebuggerTests/CDebug/CDebugInfoTests.cpp` with built images: a struct with members and bit fields, a union, an enum, a function pointer, a `const` array of two dimensions, a typedef chain, a global, a file static in each of two units, parameters, a local in a nested block, an inlined call inside an inlined call with call lines, and range lists
- [x] T020 Define `CDebugInfo`, `CType`, `CFunction`, `CBlock`, `CInlinedCall`, `CVariable`, `CLocationList` per data-model.md in `CassoCore/Debugger/CDebug/CDebugInfo.h/.cpp`, with lookups: function and inline chain at a PC, variables in scope at a PC, global by name and by file and name, type by name
- [x] T021 Implement `DwarfInfoReader` in `CassoCore/Debugger/CDebug/DwarfInfoReader.h/.cpp`: compile units, base types, typedefs, `const`, `volatile`, pointers, subroutine types, arrays with one or more subranges, enums, unions, structs with members and bit fields, subprograms with frame base, lexical blocks, inlined subroutines with abstract origins, formal parameters, variables; any other tag becomes `CType::Kind::Unsupported` and a skipped-item count (FR-002, FR-004)
- [x] T022 Add `isStatement` to `DebugLine`, and `hasCSymbols` and `cDebugInfo` to `DebugFile`, in `CassoCore/Debugger/DebugFile.h`; add `isStatement` and `inlineDepth` to `SourcePosition` and fill them in `CassoCore/Debugger/LineTable.cpp`, with unit tests in `UnitTest/DebuggerTests/LineTableTests.cpp`
- [x] T023 [P] Unit tests for `ElfDebugFileBuilder` in `UnitTest/DebuggerTests/CDebug/ElfDebugFileBuilderTests.cpp`: files, segments, lines with `isStatement`, symbols from `.symtab`; a relative source path against the ELF's folder (FR-006); an image without DWARF loads symbols only, with the reply line from contracts/user-facing.md
- [x] T024 Implement `ElfDebugFileBuilder` in `CassoCore/Debugger/CDebug/ElfDebugFileBuilder.h/.cpp`: ElfImage plus CDebugInfo to `DebugFile`; one console line listing skipped items (FR-004); ELF symbols go into the disassembly labels and the symbol tables (FR-005)
- [x] T025 Load an ELF as a debug file and find `<program>.elf` beside a program in `CassoEmuCore/Debugger/DebugProgramFiles.cpp` (FR-001). At the first stop with the PC in the ELF's code, compare its executable `PT_LOAD` bytes with memory; on a mismatch add the console line from contracts/user-facing.md and turn the file's C info off. Unit tests in a new `UnitTest/DebuggerTests/DebugProgramFilesTests.cpp`, with a mock target, for a match, a mismatch, a debug file loaded before its program, and an ELF and a cc65 file loaded over the same addresses
- [x] T026 Load an ELF as a program in `CassoEmuCore/Debugger/BinaryImageReader.cpp`: `PT_LOAD` segments with file bytes to their physical addresses, PC to `e_entry`, debug info loaded; reply from contracts/user-facing.md (FR-001a); unit test with a built image in `UnitTest/DebuggerTests/BinaryImageReaderTests.cpp`
- [x] T027 Scenario tests in `ScenarioTests/CDebugFixtureTests.cpp` that read `bounce.sys.elf` and `calls.sys.elf` through the readers: entry $2003 and `__rc0`; `struct ball` members at offsets 0 to 3; `rowBase` as `const uint16_t[24]`; `bounces`; `i` in its block in `showCount`; every function of `bounce.c` inlined into `main`; every register operand in both files maps (R-003); the `calls` functions, both `count` statics, and its enum, union, bit fields, and function pointer; no skipped items in either file
- [x] T028 Scenario test in `ScenarioTests/CSourceDebuggingTests.cpp`: load `bounce.sys.elf` as a program on an Apple //e Enhanced, run 2 seconds, check that `bounces` in memory is above zero and the ball character is on the text screen

**Checkpoint**: both programs load from their ELF files, and their source lines and breakpoints work as 035's do.

## Phase 3: User Story 1 - See C variables at a stop (P1)

**Goal**: parameters, locals, and globals with types and values in Watches.

**Independent test**: break in `step`, compare every value to memory and registers.

- [x] T029 [P] [US1] Unit tests for `CTypeFormatter` in `UnitTest/DebuggerTests/CDebug/CTypeFormatterTests.cpp`: signed and unsigned 8 and 16 bit, `char` as character and code, pointer as `$hhhh` with symbol, function pointer with the function's name, enum by enumerator and by number when none matches, bit fields, struct, union, and array summaries, Unsupported as raw bytes
- [x] T030 [US1] Implement `CTypeFormatter` in `CassoCore/Debugger/CDebug/CTypeFormatter.h/.cpp`
- [x] T031 [P] [US1] Unit tests for `CWatchContext` in `UnitTest/DebuggerTests/CWatchContextTests.cpp` with a mock memory and registers: read and write a value in A, X, RCn, zero page, and an RS0-relative slot; a struct with one member "optimized out" and the others read; a constant piece read and not writable; "optimized out" with no location; "not available" for an unmapped register and when RS0 is zero before `main`'s prologue
- [x] T032 [US1] Implement `CWatchContext` in `CassoEmuCore/Debugger/CWatchContext.h/.cpp`: frame (PC, RS0), registers, side-effect-free peek, and writes to a location's register and memory pieces
- [x] T033 [US1] Add `WatchItem::Kind::C` and its evaluation and edit path in `CassoEmuCore/Debugger/WatchTable.h/.cpp`, with child rows for struct and union members, array elements, and pointer targets, and the contract's message for a value with no location (FR-011, FR-012, FR-014)
- [x] T034 [US1] List the selected frame's parameters and in-scope locals as automatic watches in `CassoEmuCore/Ui/Debugger/AutoWatchBuilder.cpp` while the PC is in C code with DWARF info (FR-010)
- [x] T035 [US1] Add globals and file statics as watches by name, file-qualified as `file.c::name` when two files use the same name, in `CassoEmuCore/Debugger/WatchTable.cpp` (FR-013); unit test with two statics of one name
- [x] T036 [US1] Show a C variable's value as a tip on hover in the source view in `CassoEmuCore/Ui/Debugger/` source document code (FR-015). Factor the tip text into a core builder and unit test it
- [x] T037 [US1] Scenario test in `ScenarioTests/CSourceDebuggingTests.cpp`: stop at every statement of `step` for one call and check each parameter and local against memory and registers, or "optimized out"; check the members of `b` in `main` one by one (SC-001)

## Phase 4: User Story 2 - Step by C statement through inlined code (P1)

**Goal**: statement steps, inline frames, and real frames.

**Independent test**: one iteration of the demo's main loop matches the reference list.

- [x] T038 [US2] Add `CallStackFrame::softStackPointer` (`std::optional<Word>`), set to RS0 at each JSR while llvm-mos info is loaded, in `CassoEmuCore/Debugger/CallStack.h/.cpp` and `CallRecordKeeper.cpp`, with history rebuilds filling it (R-002); unit tests in `UnitTest/DebuggerTests/CallStackTests.cpp`
- [x] T039 [P] [US2] Unit tests for `CFrameUnwinder` in `UnitTest/DebuggerTests/CFrameUnwinderTests.cpp`: inline chain at one PC, caller RS0 from the frame, scope and line of an outer frame from its call site, recursion with separate slots, an outer frame's register variable from a mock history and "not available" without one, a walked frame with no RS0, a frame in code with no line
- [x] T040 [US2] Implement `CFrameUnwinder` in `CassoEmuCore/Debugger/CFrameUnwinder.h/.cpp`: `CFrame` list per data-model.md (FR-021, FR-023)
- [x] T041 [US2] Show C frames, inlined frames marked, in the Call stack pane, and switch Watches and the source view on frame selection (FR-024). Unit test the core frame row builder and frame selection
- [x] T042 [US2] End source steps only at `isStatement` positions, and handle into, over, and out across inline depth at one address, in `CassoEmuCore/Debugger/RunStopHook.cpp` (FR-020, FR-022); unit tests in a new `UnitTest/DebuggerTests/RunStopHookSourceStepTests.cpp`, with a step from code that has no line
- [x] T043 [US2] Build the reference stop list for one iteration of `main`'s loop from the demo's line table and inline entries, in `UnitTest/Fixtures/Debugger/LlvmMos/main-loop-steps.txt`, and a scenario test that steps it (SC-002)
- [x] T044 [US2] Scenario test with `calls.sys.elf`: stop in the recursive function at its third call, check one frame per call with that frame's locals, a caller's register variable, step over a call, and step out to the caller
- [x] T045 [US2] Check variables, call stack, and statement steps at a past point in history in `ScenarioTests/CSourceDebuggingTests.cpp`

## Phase 5: User Story 3 - C expressions in watches and conditions (P2)

**Goal**: typed C expressions.

**Independent test**: a fixed list of expressions at fixed stops matches values from memory.

- [x] T046 [P] [US3] Unit tests for `CExpressionParser` in `UnitTest/DebuggerTests/CDebug/CExpressionParserTests.cpp`: grammar and precedence from contracts/user-facing.md, decimal, octal (`0nnn`), `0x`, and `$` numbers, a variable called `$1` read before the hex number, `@` registers, casts to program types, errors for calls and assignments with the contract's text
- [x] T047 [US3] Implement `CExpressionParser` in `CassoCore/Debugger/CDebug/CExpressionParser.h/.cpp`
- [x] T048 [P] [US3] Unit tests for `CExpressionEvaluator` in `UnitTest/DebuggerTests/CDebug/CExpressionEvaluatorTests.cpp`: integer promotions to a 16-bit `int`, signed compare, pointer arithmetic by element size, `->`, indexing in two dimensions, enum and bit field operands, `&` of a register variable as an error, each error text from the contract
- [x] T049 [US3] Implement `CExpressionEvaluator` returning `CValue` in `CassoCore/Debugger/CDebug/CExpressionEvaluator.h/.cpp`
- [x] T050 [US3] Choose the evaluator per FR-034 and apply the name order from FR-031 in `CassoEmuCore/Debugger/WatchTable.cpp` and the condition path in `CassoCore/Debugger/ConditionContext.cpp`; unit tests that 035's expression tests pass, that `bounces > 10` is decimal and `10 + 5` is 035's hex, that `b->x + $C000` mixes both, and that a C variable out of scope is an error (FR-035)
- [x] T051 [US3] Stop with the reason in the console when a condition cannot evaluate (FR-032), in `CassoEmuCore/Debugger/BreakpointTable.cpp`; unit test in `UnitTest/DebuggerTests/BreakpointTableTests.cpp`
- [x] T052 [US3] Scenario test: condition `b->y == 23 && b->dy > 0` on a line in `step` stops only when true

## Phase 6: User Story 4 - llvm-mos registers and soft stack (P2)

**Goal**: RC, RS, and the soft stack in the panes.

**Independent test**: shown values match zero page and memory.

- [x] T053 [P] [US4] Add RC0-RC31 and RS0-RS15 rows, RS0 labeled "RS0 (soft stack pointer)", editable, only while llvm-mos info is loaded, in `CassoEmuCore/Ui/Debugger/RegisterHistory.cpp` and the Registers pane (FR-040). Unit test the rows in `UnitTest/DebuggerTests/RegisterHistoryTests.cpp`
- [x] T054 [P] [US4] Accept `RC0`-`RC31` and `RS0`-`RS15` as registers in expressions and conditions through `CWatchContext` and `ConditionContext` (FR-042), with unit tests
- [x] T055 [US4] Add the "Soft stack" section under the hardware stack in `CassoEmuCore/Ui/Debugger/StackHistory.cpp` and the Stack pane: one heading per frame, rows of address, bytes, and variable, to the top at `__stack` (FR-041); unit test of the row builder
- [x] T056 [US4] Add `rc` and `rs` to the MCP `registers` reply, and `frames` to the stop reply, in `CassoEmuCore/Debugger/ReplyJson.cpp` and `CassoEmuCore/Cli/McpTools.cpp`, with unit tests of the reply text
- [x] T057 [US4] Scenario test with `calls.sys.elf` stopped in the recursive function: the Soft stack rows and the RC and RS values match memory
- [x] T074 [US4] Move the RC and RS rows out of the Registers pane into an "Imaginary registers" pane, and the soft stack out of the Stack pane into a "Soft stack" pane (FR-040, FR-041, FR-043). The first has a column grid and a segmented control for RC, RS, or both, with the choice saved; both appear while llvm-mos info is loaded, go away without it, and stay closed after a close until the next ELF load; Registers and Stack have only 035's rows. Unit tests in `UnitTest/DebuggerTests/SoftRegisterLayoutTests.cpp` and `SoftRegistersPaneTests.cpp`

## Phase 7: User Story 5 - cc65 notice (P3)

**Goal**: the approved notice for cc65 debug files with C symbols.

**Independent test**: infobar once per path, console and MCP line every time.

- [x] T058 [P] [US5] Count `csym` records and set `DebugFile::hasCSymbols` in `CassoCore/Debugger/DebugFileReader.cpp`; unit test with debug file text built in the test, with and without `csym` lines
- [x] T059 [P] [US5] Implement `Cc65Notice::GetText (std::string_view fileName)` with the exact wording in contracts/user-facing.md in `CassoCore/Debugger/CDebug/Cc65Notice.h/.cpp`; unit test that compares the full string
- [x] T060 [US5] Add the notice line to the console and MCP replies to a load in `CassoEmuCore/Debugger/DebugProgramFiles.cpp` (FR-051)
- [x] T061 [US5] Add the user prefs `Debugger.Cc65NoticeShownPaths` and `Debugger.Cc65NoticeHidden`, and the infobar with "Don't show again", in `CassoEmuCore/Ui/Debugger/Cc65NoticeInfobar.h/.cpp` (FR-050); unit tests for the once-per-path decision with a mock prefs store
- [x] T062 [US5] Scenario test that loads `Cc65C/bounce.dbg` and checks the reply line; check keyboard access to the infobar's buttons with Tab; run 035's cc65 source debugging tests to confirm FR-052

## Phase 8: User Story 6 - Rebuild the fixtures (P3)

**Goal**: one script rebuilds the llvm-mos fixtures.

**Independent test**: the rebuild matches the checked-in files byte for byte.

- [x] T063 [US6] Run `scripts/BuildCFixtures.ps1` from a second checkout in another folder, with the SDK folder removed first, and confirm in `git status` that every llvm-mos fixture matches (SC-005); record the result in this file

  Result: with `llvm-mos-sdk-23.4.0` moved aside, the script downloaded the SDK again and built from a second checkout in another folder. `bounce.sys` (SHA-256 `40AF50CD...8B52`) and `calls.sys` (`5178A496...0335`) matched byte for byte. The first run differed in both ELF files: they contain an MD5 of each source, and the second checkout had CRLF line endings in the `.c` files where the first had LF. The script now converts the copied sources to LF. After that, the rebuilt `bounce.sys.elf` (`E46E53D7...2522`) and `calls.sys.elf` (`36EB2287...59D7`) matched the checked-in files, and `git status` was clean for `UnitTest/Fixtures/Debugger/LlvmMos`.


## Phase 9: Polish

- [x] T064 [P] Document C debugging in `docs/Debugger-Reference.md` and add a C section to `docs/Debugger-Tutorial.md`: llvm-mos build command, loading an ELF, C watches, decimal numbers in C expressions, RC and RS, the soft stack, tail calls, cc65 limits
- [x] T065 [P] Add the console help for loading an ELF in `CassoCore/Debugger/CassoCommandReference.cpp`
- [x] T066 Measure the ELF load time and a stop with C watches open against SC-003 (load under 1 second; a stop with 20 C watches under 50 ms) in a scenario test

  Measured in a Debug build: the ELF reads in 1.6 ms. The watch list of 20 C watches and the frame rows after a stop take about 1.5 ms (median of five stops).

- [x] T067 Run quickstart.md end to end on a Debug build
- [x] T069 Unit tests for `WatchEdits::GetCEditActions`, the `Kind::C` path in `CassoEmuCore/Debugger/Handlers/WatchHandlers.cpp`, and the Watches pane's C row and Locals building
- [x] T070 Expand and collapse C watch rows with the Right and Left arrow keys as well as Enter, and Tab through the Watches pane's C rows, Locals, and edits on screen
- [x] T071 Accept a C condition in the breakpoint definition dialog while C debug info is loaded: check it with the C parser and the program's globals instead of 035's evaluator
- [x] T072 Scenario test with `calls.sys.elf`: a condition on a struct member in `move` (for example `p->x == 15`) stops only when true, with the values checked at the stop
- [x] T073 Make `CSoftStackRowsTests` and `SoftRegisterRowsTests` assert the row count before indexing, so an empty result fails the test instead of aborting the test host
- [x] T068 Add the CHANGELOG entry, then run `scripts/CheckStyle.ps1 -Mode Tree`, the full unit tests, and the debugger scenario tests before the merge into 035

## Dependencies

- Phase 1, then Phase 2, before any story. T004 and T005 need T002.
- US1 and US2 depend on Phase 2. US2's T041 uses US1's watch path for frame selection.
- US3 depends on US1 (`CWatchContext`, `Kind::C`).
- US4 depends on Phase 2; T055 uses US2's frames for headings.
- US5 depends only on T006 and can run beside Phase 2.
- US6's script is written in Phase 1; T063 can run any time after T005.

## Parallel examples

- Phase 2, after T009: T010, T012, T014, T017, T019, T023 (test files) together.
- US1: T029 and T031 together.
- US5 (T058, T059) beside Phase 2.

## Implementation strategy

There is no MVP release: the feature ships whole with 035. Order of work is
Phase 1, Phase 2, US1, US2, US3, US4, US5, US6, Polish, with a commit at least
once per phase.
