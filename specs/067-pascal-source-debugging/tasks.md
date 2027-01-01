# Tasks: Pascal Source-Level Debugging

**Input**: Design documents from `specs/067-pascal-source-debugging/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/user-facing.md, quickstart.md

**Tests**: required by the constitution (Principle II). Unit tests build their
input in memory with `PascalImageBuilder` and read no files. They are under
`UnitTest/DebuggerTests/Pascal/` and compile into
`DebuggerUnitTest/DebuggerUnitTest.vcxproj`. Tests that read the checked-in
fixtures or run a program are in `ScenarioTests`. No test runs a Pascal
compiler (FR-087). A scenario test that runs a program gets the interpreter
from a downloaded system disk through `GuestSession::FindTestDisk`, and fails
when the disk is absent.

**Format**: `[ID] [P?] [Story] Description`. `[P]` means a different file with no
dependency on an unfinished task.

**Fixture layout**: `UnitTest/Fixtures/Debugger/Pascal/` has each program's
source. Each version folder (`1.0`, `1.1`, `1.2`, `1.3`, `Apple3-1.0`, `Apple3-1.1`, `Apple3-1.2`) has, per
program, `<program>.code`, `<program>.listing.txt`, and
`<program>.expected.pas`.

**Text**: every string in contracts/user-facing.md is unapproved. Use it as
written and mark it unapproved where it is added. T126 gets the approval.

## Phase 1: Setup (disks, fixtures, and facts)

- [x] T001 Find a download address for the system disks of Apple Pascal 1.0, 1.1, 1.2, and 1.3 (every disk of each set: boot, compiler, assembler, linker, library) and add each to `scripts/FetchStockDisks.ps1` with `Outside = $true`, its size, and its SHA-1, beside the `apple-pascal-1.3.dsk` entry. Write each address in research.md R-012. Start from the sources in research.md R-016. For a version with no address, write that in R-012 and stop for the owner (FR-086)
- [x] T002 Create `CassoCore/Debugger/Pascal/`, `CassoEmuCore/Debugger/Pascal/`, `UnitTest/DebuggerTests/Pascal/`, and `UnitTest/Fixtures/Debugger/Pascal/`, and add the first three to `CassoCore.vcxproj`, `CassoEmuCore.vcxproj`, `DebuggerUnitTest/DebuggerUnitTest.vcxproj`, and their `.filters`
- [x] T003 [P] Write the fixture sources in `UnitTest/Fixtures/Debugger/Pascal/`: `loops.pas` (two loops, one several times longer than the other, arithmetic, `FOR`, `WHILE`, `REPEAT`, `CASE`, `IF`, a line with several statements, an `EXIT`, a `GOTO` out of nested loops); `types.pas` (nested and recursive procedures, `VAR` parameters, and a variable of every type in FR-040, including a variant record, packed forms, a set, a pointer list, a file, and a long integer); `segments.pas` with the unit `figures.pas` (a segment procedure, a unit with an interface section, an include file); `asmcall.pas` with `peek.asm` (an assembly procedure); `errors.pas` (divide by zero, a range check, an I/O check, each chosen by a key); `tour.pas` (the walkthrough sample); and `loops2.pas`, which is `loops.pas` with one line changed
- [x] T004 Write `scripts/BuildPascalFixtures.ps1` per research.md R-012: for each Apple II version, run `CassoCli debug` in batch mode (`DebugBatchRunner`) with that version's downloaded disks, typing each command only after the prompt it answers is on the text screen, put each source on a work disk with `PascalVolume::Write` through `CassoCli`'s disk commands, compile with the listing option on, assemble and link `asmcall`, and copy each `.code` and listing into the version's folder. It exits nonzero when a disk is absent or a compile reports an error, and doesn't change a checked-in file in that case (FR-085)
- [x] T005 Run T004's script and check in the listings and code files of every fixture for 1.0, 1.1, 1.2, and 1.3. Confirm with `PascalCodefile::Decode` that no code file has a segment from Apple's library linked in; where one does, change the source to avoid it. Add a `LICENSE` file to the folder stating that the programs are Casso's. Confirm R-016's lead that a 1.0 compile with a listing does not write a code file; if so, write it in R-012 and stop for the owner before 1.0's fixtures are checked in (FR-088, R-012)
- [x] T006 Scenario test in `ScenarioTests/PascalFixtureTests.cpp`: assert a nonzero fixture count, then open each checked-in code file with `PascalCodefile::Decode` and each listing as text, and check that every program has both for each Apple II version. No test in the three Pascal scenario files runs a compiler (SC-012)
- [x] T007 Read the listings from T005 and settle R-003's **Confirm** item in research.md: the column positions, the page headings, and how an include file and a unit's interface section appear, for each version. Confirm R-016's lead that a statement's tail can be counted in the next line. Write the answers there and correct the listing-format assumption in spec.md if it differs
- [x] T008 Read each Apple II interpreter in Casso's disassembler: the development builds of 1.0 and 1.1, the 64K and 128K builds of 1.2 and 1.3, Apple's run-time builds found on the downloaded disks, and the interpreters on the Wizardry I, II, and III disks. For each distinct one, write in research.md R-001 the disk it is from, a signature and its address, the fetch address, the error routine's entry, the segment loader's exit, the segment table's location (R-010), and the zero-page locations of IPC, SP, MP, BASE, SEG, JTAB, NP, and KP. Addresses and layouts only; copy no code. Check each row against Retrocore's labeled disassemblies (R-016), and check R-001's list of 64K and 128K builds against the disks
- [x] T009 Settle the remaining phase 1 **Confirm** items in research.md and write each answer there: the mark stack's field order per interpreter (R-008), what differs between the versions' p-code and whether 1.0 equals 1.1 (R-009), and whether a p-code segment's bytes in memory equal the file's and which bytes the loader changes for an assembly procedure (R-015)

## Phase 2: Foundational (the p-machine, read from memory)

- [x] T010 Write the test-only `PascalImageBuilder` in `UnitTest/DebuggerTests/Pascal/PascalImageBuilder.h/.cpp`: builds a code file (segment dictionary, segments, procedure dictionaries, p-code from mnemonics), a listing's text, and a memory image with an interpreter signature, registers, a segment table, loaded segments, and mark stack frames, for a given `PascalInterpreterInfo`. Unit test that its output has the bytes passed to each call
- [x] T011 [P] Unit tests in `UnitTest/DebuggerTests/Pascal/PCodeDialectTests.cpp`: sweep every opcode of each dialect for a mnemonic and operand kind, each standard procedure number for an identifier, and the differences T009 found
- [x] T012 Implement `PCodeDialect` in `CassoCore/Debugger/Pascal/PCodeDialect.h/.cpp` (the opcode table, the standard procedure table, and the word order per dialect, R-009) and give `PCodeDisassembler::Disassemble` in `CassoCore/PCodeDisassembler.h/.cpp` a dialect parameter. Update its callers and `UnitTest/CassoExplorer/PCodeDisassemblerTests.cpp` (FR-001b)
- [x] T013 [P] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalCodeImageTests.cpp` with built code files: segments and procedures with sizes, lex levels, and data sizes; an assembly procedure; a segment hash computed without assembly procedures; a file hash that changes when one constant changes and is equal for the same bytes under another file name; a truncated file
- [x] T014 Implement `PascalCodeImage`, `PascalPosition`, and `PascalCodeFileId` in `CassoCore/Debugger/Pascal/PascalCodeImage.h/.cpp` per data-model.md and R-015, on top of `PascalCodefile::Decode`
- [x] T015 [P] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalInterpreterTableTests.cpp`: each row matches a built image with its signature and no other row's; a 128K image matches its 128K row and not the 64K one; no row matches a machine with no interpreter; sweep every version and build of the enum for a row
- [x] T016 Implement `PascalInterpreterTable` in `CassoEmuCore/Debugger/Pascal/PascalInterpreterTable.h/.cpp` with `PascalInterpreterInfo` per data-model.md and the Apple II rows from T008
- [x] T017 [P] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalInterpreterSearchTests.cpp`: a built interpreter at another address with other zero-page locations is found with the right fetch address and registers; a machine with similar code and no interpreter is not; a row found this way has no signature (FR-001d)
- [x] T018 Implement `PascalInterpreterSearch` in `CassoEmuCore/Debugger/Pascal/PascalInterpreterSearch.h/.cpp` per R-001: the fetch loop's instruction pattern, the register locations from its operands, and the loader's exit and error routine from the opcode table's entries. It runs when no row matches, once per boot and on request
- [x] T019 [P] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalMachineTests.cpp` with a mock `IDebugTarget`: each register read and written, the current segment, procedure, and offset from SEG, JTAB, and IPC, the evaluation stack's words top first, a read at a past point in history, and every query empty with no interpreter (FR-002)
- [x] T020 Implement `PascalMachine` in `CassoEmuCore/Debugger/Pascal/PascalMachine.h/.cpp`: finds the interpreter through the table, then the search, and reads and writes the p-machine through `IDebugTarget` (FR-001)
- [x] T021 [P] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalSegmentTableTests.cpp`: loaded segments listed from a built segment table; a segment matched to its code file by hash among two files with the same segment and procedure numbers; a segment in auxiliary memory on a 128K image; a segment with no file on a mounted volume identified by hash alone (FR-003, R-015)
- [x] T022 Implement `PascalSegmentTable` in `CassoEmuCore/Debugger/Pascal/PascalSegmentTable.h/.cpp` per R-010 and R-015: the loaded segments, each matched to a `PascalCodeImage` of a code file on a mounted Pascal volume read through `PascalVolume`
- [x] T023 Scenario test in `ScenarioTests/PascalDebuggingTests.cpp`, for each Apple II version: build a disk in memory from the version's system disk plus `loops.code`, run it to a known screen, and check that `PascalMachine` finds the interpreter, that the current position is in `loops`, and that `PascalSegmentTable` matches the segment to `loops.code`

**Checkpoint**: Casso finds each Apple II interpreter, and the running code file and procedure are known.

## Phase 3: User Story 3 - Debug at the p-code level (P1)

**Goal**: a P-code pane, Pascal registers and stack panes, p-code steps, and instruction breakpoints.

**Independent test**: stop in `loops` with no listing and compare the P-code pane, registers, stack, and call stack with the code file's bytes and with memory.

- [x] T024 [P] [US3] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalStopMonitorTests.cpp` with a built image and a mock target: an instruction breakpoint stops before the instruction runs; a step by p-code instruction runs one instruction; step over a call stops after it; step out stops in the caller; a breakpoint in another code file with the same segment and procedure numbers does not stop; no hook page is marked while nothing is armed (FR-011, FR-012, FR-084)
- [x] T025 [US3] Implement `PascalStopMonitor` in `CassoEmuCore/Debugger/Pascal/PascalStopMonitor.h/.cpp` per R-002: tests at the fetch address only, compares a `PascalPosition` with SEG, JTAB, IPC, and the segment's code file, and marks the fetch page in the hook filter only while a Pascal breakpoint or step is armed
- [x] T026 [US3] Add the p-code instruction kind with a `PascalPosition` to `CassoEmuCore/Debugger/BreakpointTable.h/.cpp` and `CassoCore/Debugger/BreakpointDefinition.h` per data-model.md's PascalBreakpoint, saved in the debug project; unit tests in `UnitTest/DebuggerTests/Pascal/PascalBreakpointTests.cpp`
- [x] T027 [US3] Replace the `stepBySource` flag with a step unit of three values (6502 instruction, p-code instruction, source line) in `CassoEmuCore/Debugger/DebugProgramFiles.h/.cpp` and `DebugSessionView.h`, and route into, over, out, and back by the unit in `CassoEmuCore/Debugger/RunStopHook.cpp`. The p-code and line values are offered only while a recognized interpreter is running. Update `UnitTest/DebuggerTests/RunStopHookSourceStepTests.cpp` (FR-011)
- [x] T028 [P] [US3] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalFrameWalkerTests.cpp` with built mark stacks: frames innermost first with segment, procedure, and offset; three activations of a recursive procedure; the static link of a nested procedure; a frame whose segment is in auxiliary memory; a damaged link ends the walk with what was read (FR-013)
- [x] T029 [US3] Implement `PascalFrameWalker` and `PascalFrame` in `CassoEmuCore/Debugger/Pascal/PascalFrameWalker.h/.cpp` per R-008 and data-model.md, and list its frames in `CassoEmuCore/Debugger/CallStack.cpp` by segment name, procedure number, and offset while the stop is in Pascal (US3 scenario 4)
- [x] T030 [US3] Implement `PCodePane` in `CassoEmuCore/Ui/Debugger/Panes/PCodePane.h/.cpp` with a `DxuiListView`: offset, bytes, mnemonic, and operand of the selected frame's procedure, a marker on the next instruction, a breakpoint gutter, and the heading with the segment's name and the procedure's number. Empty with no interpreter. Keyboard: arrows move the row, F9 toggles a breakpoint (FR-010, FR-082)
- [x] T031 [P] [US3] Implement `PascalRegistersPane` in `CassoEmuCore/Ui/Debugger/Panes/PascalRegistersPane.h/.cpp`: IPC, SP, MP, BASE, SEG, JTAB, NP, KP, and the current segment, procedure, and offset, each register editable as 035's Registers pane is (FR-014)
- [x] T032 [P] [US3] Implement `PascalStackPane` in `CassoEmuCore/Ui/Debugger/Panes/PascalStackPane.h/.cpp`: the evaluation stack's words, top first, each editable (FR-014)
- [x] T033 [US3] Add the three panes to the debugger window's pane set, View menu, and saved layout beside the existing panes in `CassoEmuCore/Ui/Debugger/`, disabled while no interpreter is running (FR-002), and add the third choice to the step unit control with the labels from contracts/user-facing.md
- [x] T034 [US3] Implement `PascalHandlers` in `CassoEmuCore/Debugger/Handlers/PascalHandlers.h/.cpp` and register it in `DebugHandlerSet.cpp`: `pascal`, `pascal segments`, `pascal pcode`, `pascal registers`, `pascal stack`, `pascal set`, `pascal step`, and `bp pascal <segment>.<procedure>[+offset]`, with reply lines and JSON per contracts/user-facing.md, `help` entries in `CassoCore/Debugger/CassoCommandReference.cpp`, and unit tests in `UnitTest/DebuggerTests/Pascal/PascalHandlersTests.cpp` (FR-080)
- [x] T035 [US3] Add the stop message and status bar text for a Pascal position with no listing (`Stopped in segment <S>, procedure <n>, offset <o>`) in `CassoEmuCore/Debugger/DebugStopConsole.cpp`, and the console line for an interpreter Casso does not recognize, once per boot (FR-033, edge cases)
- [x] T036 [US3] Locals for a procedure with no listing and no decompiled text yet: list parameter and local words by offset from `PascalFrameWalker` in `CassoEmuCore/Debugger/Pascal/PascalWatchContext.h/.cpp`, with unit tests in `UnitTest/DebuggerTests/Pascal/PascalWatchContextTests.cpp` (FR-015's word form)
- [x] T037 [US3] Scenario tests in `ScenarioTests/PascalDebuggingTests.cpp`, on each Apple II version with `loops.code` and no listing: stop, compare the P-code pane's rows with `PCodeDisassembler` on the code file; step by p-code instruction and check the offset after each; set an instruction breakpoint and stop on it; compare the call stack and registers with memory
- [x] T038 [US3] Scenario test in `ScenarioTests/PascalDebuggingTests.cpp` for SC-007: boot Apple Pascal 1.3, enter the filer, pause, step by p-code instruction, resume, and check that the filer's prompt accepts a command
- [x] T039 [US3] Measure with the per-instruction timing harness, per R-002: the cost with nothing armed against master (SC-005, within 1%), and the cost with a Pascal breakpoint armed. Write both in research.md R-002

**Checkpoint**: any Pascal program debugs at the p-code level on the Apple II.

## Phase 4: User Story 1 - Step and stop by Pascal line (P1)

**Goal**: the listing in the source view, line breakpoints, and steps by line.

**Independent test**: with `loops` and its listing, set a breakpoint in a procedure and compare the lines each kind of step stops on with the expected list.

- [x] T040 [P] [US1] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalListingReaderTests.cpp` with built listings in each version's format from T007: code lines and declaration lines with segment, procedure, nesting level, and offset; page headings skipped; an include file's lines in the order read; a unit's interface section; a line with no code; a truncated listing reported as an error
- [x] T041 [US1] Implement `PascalListingReader` and `PascalListing` in `CassoCore/Debugger/Pascal/PascalListingReader.h/.cpp` per R-003 and data-model.md (FR-020)
- [x] T042 [P] [US1] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalListingCheckTests.cpp`: a matching listing passes; a procedure's code length differs; a data size differs; a line's offset is on an operand byte; a listing dated before its code file; each failure has its reason (FR-023)
- [x] T043 [US1] Implement `PascalListingCheck` in `CassoCore/Debugger/Pascal/PascalListingCheck.h/.cpp` with R-005's checks 1 to 3. Check 4 is T079
- [x] T044 [P] [US1] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalSourceMapTests.cpp`: position to line and line to position; a line with no code maps to the next line that has code; a `FOR` loop's increment, written after later lines, maps to the loop's first line; a call at the end of a line whose last instructions are in the next line's range (R-016) stops once, on its line; two units' listings for one code file; a position with no listing (FR-031, edge cases)
- [x] T045 [US1] Implement `PascalSourceMap` in `CassoCore/Debugger/Pascal/PascalSourceMap.h/.cpp` per R-007, taking a listing or decompiled text as its source of lines
- [x] T046 [US1] Make 035's source view take its text and current line from `PascalSourceMap` while the stop is in Pascal, in `CassoEmuCore/Debugger/Source/` and `CassoEmuCore/Debugger/DebugProgramFiles.cpp`, in place of `LineTable`'s lookup by 6502 address, following the selected call stack frame; add Pascal syntax coloring to the source view's colorizer (FR-030)
- [x] T047 [US1] Add the line kind to the Pascal breakpoints in `CassoEmuCore/Debugger/BreakpointTable.h/.cpp`: a `PascalPosition` of the line's first instruction, moved to the next line with code, pending while its segment is not loaded and applied at the segment loader's exit (FR-016, FR-031); unit tests in `UnitTest/DebuggerTests/Pascal/PascalBreakpointTests.cpp`
- [x] T048 [US1] Steps by source line in `CassoEmuCore/Debugger/Pascal/PascalStopMonitor.cpp`: into, over, and out stop only at the start of a line; over runs a called procedure to its return whether or not it has a listing; out after an `EXIT` of several procedures stops in whichever runs next; unit tests for each in `PascalStopMonitorTests.cpp` (FR-032)
- [x] T049 [US1] Step back by line and by p-code instruction through 035's history in `CassoEmuCore/Debugger/Reverse/`, reading positions through `PascalMachine` at the past point; unit test with a recorded history (US1 scenario 5, FR-081)
- [x] T050 [US1] Show a Pascal position as procedure name and line in the stop message, the status bar, the Call stack pane, and the Breakpoints pane, in `DebugStopConsole.cpp`, `CallStack.cpp`, and `CassoEmuCore/Ui/Debugger/Panes/BreakpointsPane.cpp`; add `bp pascal <file>:<line>` and `pascal listing <path>` to `PascalHandlers.cpp` (FR-033, FR-022)
- [x] T051 [US1] Load a listing from a host file through the menu, the console, the debug project, and MCP, wherever 035 loads a debug file, in `CassoEmuCore/Debugger/DebugProgramFiles.cpp` and `CassoEmuCore/Debugger/Project/DebugProject.cpp`; a listing that fails the check gets the infobar from contracts/user-facing.md and is not used (FR-022, FR-023, FR-024)
- [x] T052 [US1] Scenario tests in `ScenarioTests/PascalLineDebuggingTests.cpp`, on each Apple II version with `loops.code` and its listing: step by line from the first line to the last and compare with the expected list (SC-001); a breakpoint on a line in a procedure; step into, over, and out; a breakpoint on a comment line; a step over a short procedure in under a tenth of a second of host time at full speed (SC-006)

**Checkpoint**: a program with a listing debugs by line.

## Phase 5: User Story 2 - See the Pascal call stack and variables (P1)

**Goal**: Pascal frames, and typed variables in Locals, Watches, and tips.

**Independent test**: stop in `types`' innermost procedure and compare every parameter, local, enclosing-procedure variable, and global with memory.

- [x] T053 [P] [US2] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalTypeTests.cpp`: the size in words of every kind in data-model.md's PascalType; a packed field's bit offset and width; value text for integers in decimal, `BOOLEAN` as `TRUE` or `FALSE`, `CHAR`, an enumeration's identifier, `REAL` as Pascal writes it, a `STRING`, a long integer, a set's members; text parsed to a value of each type, and text that is not a value of the type rejected (FR-044)
- [x] T054 [US2] Implement `PascalType` and its value text in `CassoCore/Debugger/Pascal/PascalType.h/.cpp`
- [x] T055 [P] [US2] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalDeclarationParserTests.cpp`: `CONST`, `TYPE`, and `VAR` sections; procedure and function headings with value and `VAR` parameters; several identifiers in one declaration placed in order; a record with variants; packed arrays and records; pointers to a type declared later; subranges, enumerations, sets, files; a declaration Casso cannot parse becomes an unknown word, with its size from the next line's offset
- [x] T056 [US2] Implement `PascalDeclarationParser` and `PascalVariable` in `CassoCore/Debugger/Pascal/PascalDeclarationParser.h/.cpp` per R-004, filling `PascalListing::procedures` and `types` (FR-040)
- [x] T057 [US2] Extend `PascalWatchContext` in `CassoEmuCore/Debugger/Pascal/PascalWatchContext.h/.cpp`: read and write a variable by place (a local or parameter at an offset from its frame, a global from BASE, an enclosing procedure's variable through the static links, a heap value through a pointer), a `VAR` parameter through its address, packed fields by bits, and a pointer that is `NIL` or outside the heap as a message; unit tests for each in `PascalWatchContextTests.cpp` (FR-041 to FR-043, edge cases)
- [x] T058 [US2] Add Pascal rows to Locals and Watches in `CassoEmuCore/Debugger/WatchTable.h/.cpp`: the selected frame's parameters and locals with type and value, child rows for record fields (every variant's), array elements, set members, and a pointer's target, a file variable's state and buffer variable, and edits written in the variable's format. Watches accepts a global and an enclosing procedure's variable by identifier (FR-041, FR-042, FR-044)
- [x] T059 [US2] List Pascal frames by procedure name and line in the Call stack pane, with the program's main body last, and make Locals and the source view follow the selected frame, in `CallStack.cpp` and `CassoEmuCore/Ui/Debugger/Panes/CallStackController.cpp` (US2 scenarios 1 and 2)
- [x] T060 [US2] Tip for a variable under the pointer in the source view at a stop, in the source view's tip code under `CassoEmuCore/Ui/Debugger/Panes/` (FR-045)
- [x] T061 [US2] Settle R-004's **Confirm** item against a running fixture and write the answer in research.md: the order of parameters and of several identifiers in one declaration, packed record layout, and variant records, for each Apple II version
- [x] T062 [US2] Scenario tests in `ScenarioTests/PascalDebuggingTests.cpp`, on each Apple II version with `types.code` and its listing: at each stop the tests make, every variable of every type equals the value read from memory (SC-002); three frames of the recursive procedure, each with that activation's values; a `VAR` parameter edited changes the caller's variable; an enclosing procedure's variable read from a nested one

**Checkpoint**: a program with a listing has a call stack and typed variables.

## Phase 6: User Story 3a - Debug a program with no listing as Pascal (P1)

**Goal**: decompiled Pascal in the source view, with lines, breakpoints, variables, and labels.

**Independent test**: decompile each fixture code file with no listing and compare with the checked-in expected text, then repeat US1's stepping test on it.

- [x] T063 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PCodeFlowGraphTests.cpp` with built procedures: blocks and edges for a forward jump, a backward jump, a jump through the procedure's jump table, an `XJP` case table, and returns; a jump into the middle of an instruction reported as damage
- [x] T064 [US3a] Implement `PCodeFlowGraph` in `CassoCore/Debugger/Pascal/PCodeFlowGraph.h/.cpp` per R-006 pass 1
- [x] T065 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PCodeExpressionBuilderTests.cpp`: an assignment, arithmetic with precedence, a comparison, Boolean operators, an indexed load and store, a field, a pointer dereference, a string and a set operation, a procedure call with value and `VAR` arguments, a function call inside an expression, a standard procedure such as `WRITELN` by its identifier, and a stack that is not empty at a block's end reported as an unrecognized pattern
- [x] T066 [US3a] Implement `PCodeExpressionBuilder` in `CassoCore/Debugger/Pascal/PCodeExpressionBuilder.h/.cpp` per R-006 pass 2, with each statement's offset range and its lists of constants, variables read and written, and procedures called
- [x] T067 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalStructurerTests.cpp`: `IF` with and without `ELSE`, `WHILE`, `REPEAT`, `FOR` with `TO` and `DOWNTO`, `CASE` with and without an out-of-range path, short-circuit-free `AND` and `OR`, nested forms, `WITH` from its temporary word, `EXIT`, and a jump that doesn't fit one of these as a `GOTO` with a label (FR-091, FR-095)
- [x] T068 [US3a] Implement `PascalStructurer` in `CassoCore/Debugger/Pascal/PascalStructurer.h/.cpp` per R-006 pass 3, matching the forms the compiler writes
- [x] T069 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalTypeInferenceTests.cpp`: integer, Boolean, character, string, real, set, pointer, array, and record with numbered fields from the instructions that use a word; a type that flows through an assignment and a parameter; a word with no evidence stays an unknown word; two uses that disagree (FR-093)
- [x] T070 [US3a] Implement `PascalTypeInference` in `CassoCore/Debugger/Pascal/PascalTypeInference.h/.cpp`, giving each variable a generated identifier from its place (parameter, local, or global, with its number) and a `PascalType`
- [x] T071 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalWriterTests.cpp`: only the parentheses precedence needs; declarations in data offset order; procedures in number order with `FORWARD` where a call comes first; the option comment where the code lacks a range or I/O check; each line's offset range; the same line numbers after a label changes an identifier (FR-091, FR-092, FR-094)
- [x] T072 [US3a] Implement `PascalWriter` in `CassoCore/Debugger/Pascal/PascalWriter.h/.cpp`
- [x] T073 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalDecompilerTests.cpp`: a whole built program decompiles; a procedure with an undefined opcode, with a jump outside itself, from the FORTRAN dialect, and with an unrecognized pattern each shows as p-code with its FR-095a reason while the others decompile; an assembly procedure shows as 6502 disassembly (FR-099); a built code file with as many procedures as a segment allows decompiles in under two seconds
- [x] T074 [US3a] Implement `PascalDecompiler` and `DecompiledProcedure` in `CassoCore/Debugger/Pascal/PascalDecompiler.h/.cpp`: runs the passes per procedure, sets `failure` to one of FR-095a's reasons with the p-code listing as its lines, and caches the text per `PascalCodeFileId` (FR-090, FR-095a)
- [x] T075 [US3a] Use decompiled text as the source for a code file with no listing: `PascalSourceMap` over `DecompiledProcedure::lines`, so the marker, line breakpoints, and line steps of Phase 4 work on it; Locals and Watches from its variables (FR-015); the listing stays the source when one is loaded, with the decompiled text as another view chosen from the source view's menu (FR-092, FR-097)
- [x] T076 [US3a] Go from a line to its p-code and from an instruction to its line: a command on the source view's menu and the P-code pane's menu, each with a key, in `CassoEmuCore/Ui/Debugger/Panes/` (US3a scenario 8)
- [x] T077 [US3a] Add the round trip check to `scripts/BuildPascalFixtures.ps1` per R-006: decompile each fixture code file with `pascal decompile` in headless Casso, write the text to the work disk, compile it with the version that compiled the original, and compare p-code per procedure, without the alignment bytes of R-016. Write the text that passes to `<program>.expected.pas`; exit nonzero with the first differing procedure otherwise. Settle each of R-006's **Confirm** items and write the answers in research.md (FR-096)
- [x] T078 [US3a] Run T077 and check in `<program>.expected.pas` for every fixture and Apple II version. Scenario test in `ScenarioTests/PascalDecompileTests.cpp`: assert a nonzero fixture count, decompile each checked-in code file, and compare with its expected text; every procedure decompiles (SC-009)
- [x] T079 [US3a] Add R-005's check 4 to `PascalListingCheck`: for each code line, compare the constants, variables, and procedures of its p-code with those of a token scan of the line's text, resolved through `PascalDeclarationParser`. Unit tests in `PascalListingCheckTests.cpp` for a constant, a variable, and a called procedure changed for another of the same length, for a line whose range starts with the previous statement's tail (R-016), and for a procedure that shows as p-code getting checks 1 to 3 only. Scenario test that every fixture listing passes against its code file and fails against `loops2.code` (FR-023a, SC-004)
- [x] T080 [US3a] Scenario test in `ScenarioTests/PascalDecompileTests.cpp` for SC-010: decompile every code file on the Wizardry I, II, and III disks from `GuestSession::FindTestDisk`, check that each procedure that shows as p-code has one of FR-095a's reasons, and compare the list of those procedures with a checked-in list, so a new one fails the test, and the largest code file decompiles in under two seconds (SC-011). Do the same for the system programs on each version's disks (the filer, the editor, the compiler, LIBRARY, the Linker, and LIBMAP), which have R-016's hardest cases. Boot each disk and check that `PascalMachine` finds its interpreter (FR-001c)
- [x] T081 [US3a] Add the "P-code" and "Pascal" choice to a code file's preview in `CassoEmuCore/FileTypes/PascalCodefile.h/.cpp`, with copy and export writing the selected view, and a unit test in `UnitTest/FileTypes/PascalCodefileTests.cpp` (FR-098)
- [x] T082 [US3a] Add `pascal decompile [segment procedure]` to `PascalHandlers.cpp`, and repeat T052's stepping scenario on `loops.code` with no listing against the expected lines of its decompiled text
- [x] T083 [P] [US3a] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalUserLabelsTests.cpp`: a procedure, variable, and field label added, changed, and removed; an identifier that is not a valid Pascal identifier, is a reserved or predeclared word, or equals another in its scope in its first eight characters is not accepted (R-016); labels keyed by `PascalCodeFileId` hash, absent for another hash; a listing's identifiers used in their place when a listing loads; saved and loaded through a debug project in memory
- [x] T084 [US3a] Implement `PascalUserLabels` and `UserLabel` in `CassoCore/Debugger/Pascal/PascalUserLabels.h/.cpp` per R-011 and data-model.md, saved at the disk level in `CassoEmuCore/Debugger/Project/DebugProject.cpp` (FR-017 to FR-019)
- [x] T085 [US3a] Apply labels everywhere: the decompiled text through `PascalWriter` without changing a line's number, the P-code pane's heading, the Call stack pane, the Breakpoints pane, the Profiler, stop messages, Locals, and Watches; a type the user sets replaces the inferred one (FR-017, FR-018, FR-094)
- [x] T086 [US3a] Label UI and commands: `pascal label` and `pascal unlabel` in `PascalHandlers.cpp`, and a label dialog with identifier and type fields opened from the source view, the P-code pane, Locals, and the Call stack pane, with a key for each. Tab through the dialog with and without the type field (FR-082)

**Checkpoint**: a program with no listing debugs as Pascal, and all four P1 stories work on the Apple II.

## Phase 7: User Story 4 - Watch Pascal expressions and stop on a condition (P2)

**Goal**: Pascal expressions in Watches and conditions, and variable-change breakpoints.

**Independent test**: at a stop in `types`, evaluate a list of expressions and compare each value and type.

- [X] T087 [P] [US4] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalExpressionParserTests.cpp`: identifiers, array indexes, fields, `^`, arithmetic, comparison, set, and Boolean operators with Pascal's precedence, constants as Pascal writes them (integers, reals, characters, strings, set constructors, `NIL`, `TRUE`), and a syntax error with its column
- [X] T088 [US4] Implement `PascalExpressionParser` in `CassoCore/Debugger/Pascal/PascalExpressionParser.h/.cpp` (FR-050)
- [X] T089 [P] [US4] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalExpressionEvaluatorTests.cpp` with a mock context: each operator's value and type; an identifier a local and a global share reads the one in scope at the selected frame; an index out of range, a `NIL` dereference, and an unknown identifier each have a reason in place of a value (FR-052, US4 scenario 5)
- [X] T090 [US4] Implement `PascalExpressionEvaluator` in `CassoCore/Debugger/Pascal/PascalExpressionEvaluator.h/.cpp` over `PascalWatchContext`, and use it for watches and breakpoint conditions while the stop is in Pascal, in `WatchTable.cpp` and `CassoCore/Debugger/ConditionContext.cpp`. A condition that cannot be evaluated stops the machine once with the reason (FR-050, FR-052)
- [X] T091 [US4] Add the variable change kind to the Pascal breakpoints (`PascalVariable` and a frame rule) in `BreakpointTable.cpp` and `PascalStopMonitor.cpp`: stop after the line that changes a variable, field, or array element, with the old and new values in the stop message; `bp pascal change <expression>` in `PascalHandlers.cpp`; unit tests in `PascalBreakpointTests.cpp` (FR-051)
- [X] T092 [US4] Scenario tests in `ScenarioTests/PascalDebuggingTests.cpp` on each Apple II version with `types`: the expression list with expected values and types; a line breakpoint with a condition; a change breakpoint on a global with the old and new values

## Phase 8: User Story 5 - Stop on a Pascal execution error (P2)

**Goal**: a stop at the failing line before the system's handler runs.

**Independent test**: run `errors`' cases and compare each stop's line and message.

- [X] T093 [P] [US5] Unit tests in `PascalStopMonitorTests.cpp`: with the error kind armed, a stop at the error routine's entry reports the failing instruction's position and the frame of the failing procedure; an error number filter; with it off, no stop
- [X] T094 [US5] Add the execution error kind (optional error number) to `BreakpointTable.cpp` and `PascalStopMonitor.cpp`: stop at `errorAddress`, with the position, call stack, and variables of the failing procedure, and the message `Execution error <n>: <Apple's message> at <position>` with the error texts in a table in `CassoCore/Debugger/Pascal/PCodeDialect.cpp`; `bp pascal error [number]` in `PascalHandlers.cpp` (FR-060)
- [X] T095 [US5] Scenario tests in `ScenarioTests/PascalDebuggingTests.cpp` on each Apple II version with `errors`: each case stops on its line with its text, with a listing and with decompiled text; with the breakpoint off the system's message appears

## Phase 9: User Story 6 - Debug programs with segments and units (P2)

**Goal**: breakpoints and steps across segment loads, units, and assembly procedures.

**Independent test**: with `segments`, set a breakpoint in the segment procedure and in the unit before each loads, and check that each stops.

- [X] T096 [US6] Follow a segment that loads at another address or into auxiliary memory: refresh `PascalSegmentTable` at the segment loader's exit, keep the marker and breakpoints by `PascalPosition`, and apply pending breakpoints; unit tests in `PascalSegmentTableTests.cpp` and `PascalBreakpointTests.cpp` for a segment that loads twice at different addresses (FR-016, edge cases)
- [X] T097 [US6] A listing per compilation: several listings for one code file in `PascalSourceMap` and `DebugProgramFiles.cpp`, the unit's text in the source view after a step into it, and decompiled text for a unit with none (FR-024, US6 scenarios 2 and 3)
- [X] T098 [US6] Steps across an assembly procedure in `PascalStopMonitor.cpp` and `RunStopHook.cpp`: step into stops at its first 6502 instruction with 035's views, and a step by line after its return goes on in the Pascal caller; unit tests in `PascalStopMonitorTests.cpp` (US6 scenario 5)
- [X] T099 [US6] Scenario tests in `ScenarioTests/PascalDebuggingTests.cpp` on each Apple II version: with `segments`, a breakpoint in the segment procedure and one in the unit, each set before it loads; two programs on one disk with the same segment and procedure numbers, where a breakpoint in one does not stop the other; with `asmcall`, step into and out of the assembly procedure; on a 128K system with 1.2 and 1.3, the P-code pane and a breakpoint for code in auxiliary memory

## Phase 10: User Story 7 - Get the listing with no extra work (P2)

**Goal**: Casso finds the listing on the Pascal disk after each compile.

**Independent test**: with a fixture's code file and listing on a disk built in memory, run it and check the source view; replace both with the second build and check again.

- [X] T100 [P] [US7] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalListingFinderTests.cpp` with volumes built in memory: a listing found beside its code file and matched by `PascalListingCheck` among several text files; read again after the file changes; a listing that fails the check not used, with its reason; a host file loaded for the same code file takes its place
- [X] T101 [US7] Implement `PascalListingFinder` in `CassoEmuCore/Debugger/Pascal/PascalListingFinder.h/.cpp`: looks at the text files of each mounted Pascal volume through `PascalVolume` when a segment is matched to a code file and when the disk's directory changes, and loads the one that passes the check (FR-021)
- [X] T102 [US7] Infobars from contracts/user-facing.md, marked unapproved: the listing found on the disk, and the listing that does not match, after which the source view shows decompiled Pascal. Keep each line breakpoint on its line number when a new listing loads (US7 scenarios 3 and 4)
- [X] T103 [US7] Scenario test in `ScenarioTests/PascalDebuggingTests.cpp` on each Apple II version: a disk built in memory with `loops.code` and its listing runs with the listing's text in the source view and no load command; after both are replaced with `loops2`'s, the source view has the changed line; with `loops2.code` and `loops`' listing, the infobar's reason and decompiled text

## Phase 11: User Story 9 - Debug Pascal on the Apple /// (P2)

**Goal**: everything in the other stories on Apple /// Pascal 1.0, 1.1, and 1.2 under SOS.

**Independent test**: repeat US1's, US2's, and US3's tests with the Apple /// fixtures.

- [x] T104 [US9] Merge `050-Apple-III` into this branch, or master once 050 is on it, and fix the call sites the merge breaks (see CLAUDE.md's merge hazard). If 050 is not ready, stop here: nothing ships without this phase (R-014)
- [x] T105 [US9] Add the disks of Apple /// Pascal 1.0, 1.1, and 1.2 to `scripts/FetchStockDisks.ps1` with sizes and SHA-1s, starting from R-016's sources; 1.2 may need building from 1.1's disks and the update's, and 1.0 needs an image with an undamaged Filer. Add the three versions to `scripts/BuildPascalFixtures.ps1`, and check in the `Apple3-1.0`, `Apple3-1.1`, and `Apple3-1.2` folders' listings, code files, and expected decompiled text for every fixture (FR-086, FR-088)
- [x] T106 [US9] Read the interpreter (`SOS.INTERP`) of each of the three Apple /// Pascal versions as in T008, settle their **Confirm** items (R-001, R-003, R-008, R-009, R-010, R-015) in research.md with what differs between the three, and add a row for each to `PascalInterpreterTable.cpp` and the Apple /// dialect to `PCodeDialect.cpp` (FR-001a, FR-001b)
- [x] T107 [US9] Read code and data in the Apple ///'s extended memory through the target's bank access in `PascalMachine.cpp`, `PascalSegmentTable.cpp`, and `PascalWatchContext.cpp`, with unit tests on a built Apple /// image in each class's test file (US9 scenario 3)
- [x] T108 [US9] Run every scenario test of Phases 2 to 10 on Apple /// Pascal 1.0, 1.1, and 1.2 by adding the three to each test's version list in `ScenarioTests/PascalDebuggingTests.cpp`, `PascalDecompileTests.cpp`, and `PascalFixtureTests.cpp`

## Phase 12: User Story 8 - Profile by Pascal procedure (P3)

**Goal**: the Profiler counts by Pascal procedure.

**Independent test**: profile `loops` and compare the two loops' procedures' shares with the expected ones.

- [x] T109 [P] [US8] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalProfileObserverTests.cpp` with a built image: cycles attributed to the running procedure; the current procedure updated at a call and a return; a call tree by Pascal caller; not installed while the Profiler is off or no interpreter is present
- [x] T110 [US8] Implement `PascalProfileObserver` in `CassoEmuCore/Debugger/Pascal/PascalProfileObserver.h/.cpp` per R-013, and give procedures their identifiers (listing, label, or segment and number) in `CassoEmuCore/Debugger/ProfileNames.cpp` (FR-070)
- [x] T111 [US8] Add the choice between Pascal procedures and 6502 routines to the Profiler's bar, with `pascal profile` in `PascalHandlers.cpp`, and make a double-click on a procedure show it in the source view (US8 scenarios 2 and 3)
- [x] T112 [US8] Scenario test in `ScenarioTests/PascalDebuggingTests.cpp` on each version: profile `loops` and check the two procedures' shares against the expected ratio within a tolerance, and the flame graph's nesting by caller

## Phase 13: User Story 10 - Learn it from a walkthrough and a sample (P3)

**Goal**: a Pascal tour that opens at the first stop in a Pascal program, with a sample for when none is stopped.

**Independent test**: run the tour from start to finish, on a stopped program and from Help > Walkthroughs with none, and check each card's anchor and text.

- [x] T113 [US10] Add a Pascal topic and its areas (source view, call stack, Locals, P-code pane, Pascal registers pane, Pascal stack pane) with card text, marked unapproved, to `CassoEmuCore/Ui/Debugger/DebuggerWalkthroughTopics.h/.cpp`, opened the first time the machine stops in a Pascal program and from Help > Walkthroughs (FR-083)
- [x] T114 [US10] Add a Pascal sample to `DebuggerSample` and `CassoEmuCore/Ui/Debugger/WalkthroughSamples.h/.cpp`: `tour.code` and its listing embedded as data, laid over a copy of the snapshot with a p-machine state Casso builds (registers, a loaded segment, a call stack, and variables), stopped at a line. It has no interpreter code and changes nothing in the machine (FR-083a)
- [x] T115 [US10] Unit tests in `UnitTest/DebuggerTests/Pascal/PascalWalkthroughTests.cpp`: the topic's steps and areas; `WalkthroughSamples::IsNeeded` true with no Pascal program stopped and false with one; with the sample's snapshot, the source view, call stack, Locals, and P-code pane have their rows through `PascalMachine` with a built row

## Phase 14: Polish and cross-cutting

- [x] T116 [P] MCP: add the Pascal commands and a `pascal` section to the stop reply in `CassoEmuCore/Cli/McpTools.cpp` beside 035's, with a unit test per tool (FR-080)
- [x] T117 [P] Saved states: unit test that a state saved at a stop in a Pascal program restores with the marker, call stack, and breakpoints as they were, with nothing added to the state file (FR-081, edge cases)
- [x] T118 [P] Bookmarks and history: unit tests that a bookmark at a Pascal position goes to its line, and that every Pascal pane reads a past point in history (FR-081)
- [x] T119 Unit test that with no recognized interpreter every pane, command, and menu item of this feature is disabled or empty, and 035's existing tests pass (FR-002)
- [x] T120 Apple FORTRAN and Apple Pilot: unit test that a code file in another compiler's dialect debugs at the p-code level, with `another compiler wrote it` as each procedure's reason (edge cases)
- [x] T121 Tab through every new pane and dialog with each combination of options that changes which controls are visible, and fix what the keyboard cannot get to (FR-082, SC-008)
- [x] T122 [P] Add a Pascal chapter to `docs/Debugger-Reference.md`: the three levels, listings, decompiled text and its limits, labels, the commands, and the versions (FR-083)
- [x] T123 [P] Add `scripts/BuildPascalFixtures.ps1` and the Pascal disks to `docs/testing.md` and to the fetch rules in `.github/copilot-instructions.md`
- [x] T124 Run quickstart.md from start to finish, on the Apple II and the Apple ///, and correct it where it differs from what was built. On screen, also compile a program with a listing inside the emulator and check that its source appears with no step outside the emulator (SC-003), and run the Pascal tour both ways, checking each card's anchor and text (US10)
- [x] T125 Run `/speckit-converge`, then update `CHANGELOG.md` and `README.md` last
- [X] T126 Get the owner's approval of every string in contracts/user-facing.md and every walkthrough card, and remove the unapproved marks
- [x] T127 Run `scripts/CheckStyle.ps1 -Mode Tree`, then `scripts\RunJob.ps1 gate`, before the merge. Before it, build this branch's base in Release and compare `MachineRunCostTests` with it (SC-005, within 1%; R-002 has why phase 3 could not). Result on 2026-12-30: every step passed, but not in one run. Two gate runs stopped at the Debug tests: no test failed, but more tests than the script re-times were over the time limit under load. Each of those tests was within its limit without that load. The later steps then ran as separate jobs, and the scenario tests that failed there passed after their fixes. The merge with `Debugger` needs a new gate run
- [x] T128 List the Autos rows of the code on screen: `PascalLineReferences`, `PCodeTouches`, and `PascalAutoWatches` build the Pascal and p-code rows, and `DebuggerWindow::SyncCodeOnScreen` finds the visible code (FR-046)
- [x] T129 Get the owner's approval of the Autos pane's new row text (contracts/user-facing.md), and remove the unapproved mark
- [x] T130 Add the next instruction's inputs and result to the P-code pane: `PCodeEffect`, `PCodeEffectText` (FR-047)
- [x] T131 Add the comment column and its toolbar button: `PCodeComments`, `PCodeIdentifiers`, `PCodeOptions` (FR-048)
- [x] T132 Add the source lines, syntax colors, tips, and color key to the P-code pane (FR-049)
- [x] T133 Add the jump arrows to the P-code pane: `PCodeArrows` (FR-049)
- [x] T134 Add the heat column of Pascal code in any bank: `HeatMapReader::ReadPascalColumns` (FR-049)
- [x] T135 Add dragging the next instruction's arrow, "Set next statement", and the other P-code views: `PCodeGroup` (FR-049)
- [x] T136 Use the monospace face in every list with symbols (035's FR-236)
- [x] T137 Get the owner's approval of the P-code pane's new text (contracts/user-facing.md), and remove the unapproved mark

## Dependencies

- Phase 1 before everything. T008 and T009 before Phase 2's table rows.
- Phase 2 before every story.
- US3 (Phase 3) before US1, US2, and US3a: a line is a range of p-code.
- US1 (Phase 4) before US2, US7, and US3a's T075.
- US2 (Phase 5) before US4. Its `PascalType` (T054) is used by US3a's type inference (T070).
- US3a's `PCodeFlowGraph` (T064) before T079, which finishes the listing check that T043 began.
- US5, US6, and US7 each need US1, and are independent of each other.
- US9 (Phase 11) needs 050 and every earlier phase. US8 and US10 need US3a and labels.
- Everything ships together: no phase is released by itself.

## Parallel examples

- Phase 1: T003 (sources) beside T001 (disks).
- Phase 2: T011, T013, T015, T017, T019, and T021 are test files for separate classes.
- Phase 6: T063, T065, T067, T069, and T071 are the tests of the decompiler's passes, each for a separate class with built input.

## Strategy

The stories are built in dependency order and not released one at a time.
Each phase ends when its scenario tests are green on every Apple II version,
with one commit per phase. Phase 11 repeats them on the Apple ///. The first point
where the feature is usable from end to end is the checkpoint after Phase 6.
