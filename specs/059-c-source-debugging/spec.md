# Feature Specification: C Source-Level Debugging

**Feature Branch**: `059-c-source-debugging`

**Created**: 2026-12-12

**Status**: Draft

**Input**: User description: "Read ELF and DWARF as llvm-mos writes them for full C debugging: types, structs, globals, locals and parameters at every instruction, inlined functions on the call stack, stepping by C statement, and C expressions in watches and conditions. Show llvm-mos's zero-page registers (RC0-RC31) and its soft stack. Add a notice for cc65 debug files with C symbols. Check in the demo's C source and ELF as test fixtures, plus a script that downloads a pinned llvm-mos SDK to rebuild them."

This feature ships as part of spec 035 (the debugger). Its branch was cut from
`035-debugger` and merges into 035 before 035 ships, not into master.

## Clarifications

### Session 2026-12-12

- Q: Does loading an llvm-mos ELF load the program's bytes, or only its debug info? → A: Both ways. Loading it as a program puts its segments in memory and sets the PC to its entry point; loading it as a debug file reads only the debug info.
- Q: Which reading applies to a bare watch name that a C variable and a symbol share? → A: The C variable, while the PC is in C code with DWARF info; elsewhere 035's order (symbol, register, hex).
- Q: Where does the soft stack appear? → A: In a separate pane, "Soft stack", which appears while llvm-mos debug info is loaded and goes away otherwise. It is not a section of 035's Stack pane.
- Q: What identifies "the same file" for the cc65 notice? → A: Its full path, saved in user prefs across restarts.
- Q: The demo inlines every function into `main`. What tests real call frames? → A: A second fixture program, `calls`, with functions that are not inlined, recursion, and two source files.
- Q: May unit tests read the fixture files? → A: No. Unit tests build their input in memory; tests that read the checked-in ELF files are scenario tests.
- Q: Is a bare number decimal or hex? → A: Decimal in a C expression, as in C. Text with no C variable in it is read by 035's evaluator, where a bare number is hex.
- Q: How do the fixtures rebuild byte for byte when the ELF has the build machine's paths in it? → A: The script builds with `-ffile-prefix-map`, so the ELF has relative paths, and the checked-in fixtures are the script's output.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - See C variables at a stop (Priority: P1)

A developer builds a C program with llvm-mos (`-g`), runs it in Casso with its
ELF file loaded, and stops at a breakpoint inside a function. The Watches pane
lists the function's parameters and the locals in scope at the PC, each with its
C type and current value. Structs expand to their members, arrays to their
elements, and pointers to what they point at. Globals are available by name.

**Why this priority**: Values with types are what a C debugger is for. cc65's
debug files cannot provide them, so this is the reason the feature exists.

**Independent Test**: Load the checked-in `bounce.sys` and `bounce.sys.elf`,
break in `step`, and compare every parameter, local, and global value against
memory and registers read directly.

**Acceptance Scenarios**:

1. **Given** the demo stopped in `step`, **When** the user expands `b` in
   Watches, **Then** `b` reads as `struct ball *` and its members `x`, `y`, `dx`,
   and `dy` appear with their types and values, `dx` and `dy` signed.
2. **Given** the demo stopped anywhere, **When** the user adds the watch
   `bounces`, **Then** it reads as `unsigned int` with the value in memory.
3. **Given** the demo stopped at an instruction where a local is in register A,
   X, an RC register, or a soft stack slot, **Then** the watch shows the value
   from that location; **and given** an instruction where the local has no
   location, **Then** the value cell reads "optimized out" instead of a stale or
   wrong value.
4. **Given** the demo stopped in `showCount`, **Then** the block-scoped `i` of
   the second loop appears only while the PC is inside that block.
5. **Given** a stop with a local in scope, **When** the user edits its value in
   Watches, **Then** the new value is written to the variable's current location
   (register, zero page, or stack) and the next read shows it.
6. **Given** the demo stopped in `main` at a point where the members of `b` are
   in different places (a soft stack slot, RC registers, constants), **Then**
   each member reads from its place, and a member with no location reads
   "optimized out" while the others show their values.

---

### User Story 2 - Step by C statement through inlined code (Priority: P1)

The developer steps into, over, and out of C statements. Each step stops at the
next statement boundary the compiler marked, not at every instruction of a line.
Functions the compiler inlined appear on the call stack as separate frames.
Step into enters them and step out exits them, even though no JSR or RTS
happens.

**Why this priority**: With `-Os`, llvm-mos inlines small functions such as
`draw` and `put`. Without inline frames the source view jumps between files and
functions with nothing on the call stack to account for it.

**Independent Test**: Step through one iteration of the demo's main loop from a
breakpoint on its first statement and compare the sequence of stop lines and
call stacks against a reference list built from the DWARF line table and inline
entries.

**Acceptance Scenarios**:

1. **Given** a stop at a call to `draw` that the compiler inlined, **When** the
   user steps in, **Then** the stop is at the first statement of `draw` and the
   call stack lists `draw` above `main`, marked as inlined.
2. **Given** a stop inside the inlined `put` inside the inlined `draw`, **When**
   the user steps out, **Then** the stop is at the statement in `draw` after the
   `put` call.
3. **Given** a stop at a statement, **When** the user steps over, **Then** the
   stop is at the next statement in the same function or a caller, with calls
   and inlined calls run through.
4. **Given** a line the compiler split into several ranges, **Then** stepping
   stops on that line once per statement boundary the line table marks, not
   once per range.
5. **Given** a selected frame in the call stack, **Then** Watches shows that
   frame's parameters and locals, inlined frames included.
6. **Given** the `calls` program stopped inside its recursive function,
   **Then** the call stack lists one frame per call, each frame's locals read
   that frame's values, and step out stops in the caller after the call.

---

### User Story 3 - C expressions in watches and conditions (Priority: P2)

The developer types C expressions as watches and as breakpoint conditions:
`b->dx`, `rowBase[y]`, `*row`, `bounces > 10 && b->y == 23`. They evaluate with
C's types and rules against the frame at the stop.

**Why this priority**: Watching a member or stopping when a struct field equals
a value is the everyday use after seeing variables at all.

**Independent Test**: Evaluate a fixed list of expressions at fixed stops in the
demo and compare against values computed from memory directly.

**Acceptance Scenarios**:

1. **Given** a stop in `step`, **When** the user watches `b->x + b->dx`,
   **Then** the value is the sum with C's integer promotions.
2. **Given** a breakpoint on a line in `step` with the condition
   `b->y == 23 && b->dy > 0`, **When** the program runs, **Then** it stops only
   when the condition is true.
3. **Given** an expression with a variable not in scope at the PC,
   **Then** the reason appears in the watch's value cell, and a condition that
   cannot evaluate stops the program with the reason in the console.
4. **Given** an expression valid in 035's grammar, such as `$C000.b` or `@A`,
   **Then** it evaluates as it does today.
5. **Given** the watch `bounces > 10`, **Then** 10 is decimal; **and given**
   the watch `10 + 5`, with no C variable in it, **Then** it reads as 035
   reads it, in hex.

---

### User Story 4 - See llvm-mos's registers and soft stack (Priority: P2)

The developer sees RC0-RC31 (the zero-page bytes $00-$1F) and the 16-bit pairs
RS0-RS15 they form in the Imaginary registers pane, which appears while
llvm-mos debug info is loaded. RS0 is the soft stack pointer. A segmented
control chooses the bytes, the words, or both. The Soft stack pane lists the
stack from RS0 up to its top, each frame's slots grouped under its function.
Neither pane is a part of 035's Registers or Stack pane.

**Why this priority**: When a value is in an RC register or on the soft stack,
the developer needs to see it in the form the compiler uses.

**Independent Test**: Stop the demo at fixed points and compare the shown RC and
RS values and soft stack contents to zero page and memory read directly.

**Acceptance Scenarios**:

1. **Given** a stop in an llvm-mos program, **Then** the Imaginary registers
   pane has RC0-RC31 and RS0-RS15, and editing one writes zero page.
2. **Given** a stop inside a function with soft stack locals, **Then** the Soft
   stack pane labels each slot of its locals with the local's name.
3. **Given** a program without llvm-mos debug info loaded, **Then** neither
   pane is shown, and the Registers and Stack panes have only their usual rows.
4. **Given** either pane closed by the user while llvm-mos debug info is
   loaded, **Then** it stays closed until the next ELF file loads.

---

### User Story 5 - Know what a cc65 debug file cannot give (Priority: P3)

A developer loads a cc65 debug file that has C symbols. An infobar appears with
this text, the file name substituted:

> bounce.dbg is a cc65 debug file. cc65 debug files have no types and no
> reliable locations for local variables, so C values aren't shown. You can step
> and set breakpoints by source line, and use functions and globals by name. For
> full C debugging, build with llvm-mos.

It has a "Don't show again" button. The same text is one extra line in the
console's reply and in the MCP reply to the load.

**Why this priority**: cc65 files support source debugging. The
notice heads off reports of wrong or missing C values in Casso.

**Independent Test**: Load the checked-in cc65 debug file and check the
infobar, console line, and MCP line; load it again and check that the infobar
does not appear a second time; load an assembly-only cc65 debug file and check
that nothing appears.

**Acceptance Scenarios**:

1. **Given** a cc65 debug file with C symbols, **When** it loads for the first
   time, **Then** the infobar appears with the text above, and the console and
   MCP replies include the text as one line.
2. **Given** that file loaded before, **When** it loads again, **Then** the
   infobar does not appear; the console and MCP line appears every time.
3. **Given** the user clicked "Don't show again", **When** any cc65 debug file
   with C symbols loads, **Then** no infobar appears; the console and MCP line
   appears.
4. **Given** a cc65 debug file with no C symbols, **Then** no notice appears.

---

### User Story 6 - Rebuild the fixtures (Priority: P3)

A developer changes a fixture program's C source and runs one script. It
downloads the pinned llvm-mos SDK, verifies it, builds both fixture programs,
and replaces the checked-in binaries and ELF files. Tests read the checked-in
files, so no test run needs the SDK.

**Why this priority**: The fixtures have to be reproducible, but rebuilding them
is rare.

**Independent Test**: Run the script from two checkouts in different folders
and confirm each rebuilt binary and ELF matches the checked-in one byte for
byte.

**Acceptance Scenarios**:

1. **Given** no SDK on the machine, **When** the script runs, **Then** it
   downloads llvm-mos SDK v23.4.0 outside the tree, checks its hash, and builds
   with `mos-apple2-clang -Os -g -o bounce.sys bounce.c` plus
   `-ffile-prefix-map` options that replace the build folder and the SDK
   folder with relative paths.
2. **Given** a download whose hash differs, **Then** the script stops with an
   error and changes nothing.
3. **Given** the SDK already downloaded, **Then** the script reuses it.

### Edge Cases

- An ELF without DWARF, or with DWARF older than version 5: symbols from the
  ELF symbol table load, and the console states that C debugging needs DWARF 5
  (`-g` with the SDK's default).
- DWARF constructs the reader does not support (for example floating point
  types): the variable shows its type name and raw bytes, never a wrong
  decoded value, and loading continues.
- A location with a register number the reader has no mapping for: that piece
  reads "not available", never a guess.
- A location list entry that refers to the RS0-relative soft stack while RS0 is
  not yet set up (before `main`'s prologue): the value reads "not available".
- The program is loaded at an address other than the ELF's, or a different
  build is in memory: at the first stop with the PC in the ELF's code, the
  bytes of its code segments are compared with memory. On a mismatch the
  console reports it and the file's C info is turned off, instead of showing
  wrong lines. Data segments are not compared, since the program changes them.
- A variable of an outer frame that is in A, X, Y, or an RC register: the
  value comes from 035's history at that frame's call when history has that
  point, and otherwise reads "not available".
- The call stack comes from 035's stack walk, with no recorded frames: outer C
  frames list their function and line, and their soft stack locals read "not
  available".
- A call the compiler made with JMP (a tail call): the function that jumped has
  no frame, as in any debugger without unwind info.
- A source path in the ELF is relative: it resolves against the ELF's folder,
  then 035's source folders.
- The PC is in code with no line table entry (the SDK's runtime, or an
  interrupt handler): stepping by statement runs to the next address with a
  line, and step out returns to the caller with a line.
- Recursion: each frame's locals come from that frame's soft stack slots.
- History and reverse stepping from 035: variables, call stack, and stepping by
  statement work the same at a past point as at the live one.
- Both an ELF and a cc65 debug file are loaded for overlapping addresses: the
  later load replaces the earlier one for those addresses, as 035 handles any
  two debug files.

## Requirements *(mandatory)*

### Functional Requirements

**Reading ELF and DWARF**

- **FR-001**: Casso MUST load an llvm-mos ELF file as a debug file wherever 035
  loads a debug file (menu, console, debug project, MCP), and find
  `<program>.elf` beside a program that loads.
- **FR-001a**: Loading an llvm-mos ELF as a program MUST put its loadable
  segments in memory at their addresses, set the PC to its entry point, and
  read its debug info, in one step. Loading it as a debug file MUST read only
  the debug info.
- **FR-002**: The reader MUST read DWARF 5 as llvm-mos writes it: compilation
  units, the line table with `is_stmt`, subprograms, inlined subroutines,
  lexical blocks, formal parameters, variables, location expressions, location
  lists, base types, typedefs, `const`, `volatile`, pointers, function
  pointers, arrays of one or more dimensions, enums, unions, and structs with
  members, offsets, and bit fields.
- **FR-003**: The reader MUST evaluate locations made of A, X, Y, RC0-RC31,
  RS0-RS15, llvm-mos's 1-bit registers, a zero-page or absolute address, an
  RS-relative soft stack offset, a constant, a value computed from these with
  DWARF's typed conversions, and pieces of these, including empty pieces for
  the parts of a value that have no location.
- **FR-004**: A malformed or unsupported construct MUST NOT stop the load; the
  affected item shows its raw bytes and a reason, and the console lists what
  was skipped once per load.
- **FR-005**: ELF symbols MUST appear in the disassembly and the symbol tables
  as 035's symbols do.
- **FR-006**: A relative source path in the ELF MUST resolve against the ELF's
  folder, then 035's source folders.

**Variables**

- **FR-010**: At a stop, Watches MUST list the selected frame's parameters and
  the locals in scope at its PC, each with its C type and value, formatted per
  type (signed and unsigned integers, `char` as a character, pointers as
  addresses with the symbol they point at).
- **FR-011**: Structs, arrays, and pointers MUST expand in Watches.
- **FR-012**: A variable whose location list has no entry for the PC MUST read
  "optimized out". A struct or array with a location for only some of its
  parts MUST show those parts and read "optimized out" for the others.
- **FR-013**: Globals and file-scope statics MUST be available as watches by
  name, qualified by file when two files use the same name.
- **FR-014**: Editing a C variable's value MUST write its current location. A
  value that is a constant in the optimized code, or computed, has no location
  and MUST NOT be editable.
- **FR-015**: Hovering a variable in the source view at a stop MUST show its
  value as a tip.

**Stepping and call stack**

- **FR-020**: Step into, over, and out MUST stop only at addresses the line
  table marks `is_stmt`, when steps go by source line as 035 defines.
- **FR-021**: Each inlined subroutine whose range contains the PC MUST appear as
  a call stack frame, marked inlined, with its call site as the caller's line.
- **FR-022**: Step into MUST enter an inlined call, and step out MUST exit the
  innermost inlined frame, even at the same address.
- **FR-023**: The call stack MUST unwind llvm-mos frames through the hardware
  stack and the soft stack, with separate locals per frame. An outer frame's
  scope and line come from its call site. Its register variables come from
  history at the call, or read "not available".
- **FR-024**: Selecting a frame MUST show its locals in Watches and its line in
  the source view.

**Expressions**

- **FR-030**: Watches and breakpoint conditions MUST accept C expressions over
  the variables in scope and globals: member access (`.` and `->`), indexing,
  `*` and `&`, casts to types the program defines, arithmetic, bitwise,
  comparison, and logical operators, with C's promotions and conversions.
- **FR-031**: While the PC is in C code with DWARF info, a bare name MUST read
  as the C variable in scope (local, parameter, then global) before 035's order
  of symbol, register, and hex number (FR-241). Elsewhere, 035's order applies,
  and a name that only a C variable defines reads as the variable. Registers written as `@A` and `$` hex numbers mean what they mean in 035.
- **FR-032**: When an expression cannot evaluate, the reason MUST appear in the
  watch's value cell. When a condition cannot evaluate, the program MUST stop
  with the reason in the console.
- **FR-033**: Function calls and assignments in expressions are not supported.
- **FR-034**: Text is read as a C expression when a name in it is a C variable
  of the loaded program. Any other text is read by 035's evaluator. A name
  that is a C variable out of scope at the PC is an error, not a fallback.
- **FR-035**: In a C expression numbers are written as in C: `nnn` decimal,
  `0nnn` octal, and `0xnnn` hex. `$nnnn` is also hex, unless the program has a
  variable with exactly that name, since C compilers accept `$` in a name.
  `@A`, `@X`, `@Y`, `@P`, `@S`, and `@PC` are the registers. `int` is
  16 bits, as the program's debug info defines it.

**llvm-mos registers and soft stack**

- **FR-040**: While llvm-mos debug info is loaded, an "Imaginary registers"
  pane MUST list RC0-RC31 and RS0-RS15 as editable cells in as many columns as
  fit its width, RS0 identified as the soft stack pointer. A segmented
  control in the pane chooses RC (8-bit), RS (16-bit), or both, and the choice
  is saved. The 035 Registers pane MUST NOT list them.
- **FR-041**: While llvm-mos debug info is loaded, a "Soft stack" pane MUST
  list memory from RS0 to the top of the soft stack, grouped by frame, with
  slots labeled by the variables that use them at the PC. The 035 Stack pane
  MUST NOT list it.
- **FR-043**: Each of the two panes MUST appear when llvm-mos debug info loads
  and go away when no C debug info is loaded, as with no debug file or a cc65 one. A pane
  the user closes MUST stay closed until the next ELF file loads. Both are
  reachable by keyboard: Tab, the arrow keys, Enter or F2 to edit, and Escape
  to cancel.
- **FR-042**: RC and RS MUST be usable in expressions (`RC4`, `RS0`) and in
  conditions.

**cc65 notice**

- **FR-050**: When a cc65 debug file with C symbols loads, an infobar with
  the text in User Story 5 MUST appear with the file name, once per file, with a "Don't
  show again" button that turns off the infobar for every file. A file is identified
  by its full path; the paths already shown and the "Don't show again" choice
  are saved in user prefs.
- **FR-051**: The console and MCP replies to that load MUST include the same
  text as one line every time.
- **FR-052**: cc65 source debugging MUST work as 035 specifies.

**Fixtures and rebuild script**

- **FR-060**: The demo's C source, binary, and ELF from llvm-mos, and its C
  source, headerless binary (load address $0803), and debug file from cc65 2.19,
  MUST be checked in as test fixtures.
- **FR-060a**: A second llvm-mos program, `calls`, MUST be checked in the same
  way. It has functions that are not inlined, a recursive function with soft
  stack locals, two source files with a file-scope static of the same name, an
  enum, a union, bit fields, and a function pointer.
- **FR-061**: A script MUST download llvm-mos SDK v23.4.0 from its GitHub
  release to a location outside the tree, check its SHA-256, and rebuild the
  llvm-mos fixtures with relative paths in the ELF. The checked-in llvm-mos
  binaries and ELF files MUST be the script's output. The SDK MUST NOT be
  checked in.
- **FR-062**: Tests that read the checked-in fixtures MUST be scenario tests.
  Unit tests MUST build their input in memory. No test needs the SDK.

### Key Entities

- **Compilation unit**: one C source file's debug info: its file, line table,
  functions, types, and globals.
- **Function and inlined call**: a range of addresses with parameters, locals,
  nested blocks, and inlined calls with their call sites.
- **Variable**: name, type, scope range, and a location per address range.
- **Type**: base type, typedef, qualifier, pointer, array, or struct with
  members.
- **Frame**: a function or inlined call on the call stack, with the PC, the
  soft stack pointer, and the line for that frame.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: At every stop on a statement in the demo, each parameter and local
  in scope reads the same value as memory and registers read directly, or reads
  "optimized out"; no stop shows a wrong value.
- **SC-002**: Stepping through one full iteration of the demo's main loop stops
  at the same sequence of lines and call stacks as the reference list, inlined
  frames included.
- **SC-003**: The demo's ELF loads in under 1 second, and a stop with Watches
  open updates within 50 ms with 20 C watches on a typical desktop.
- **SC-004**: The cc65 notice appears exactly once per file across restarts, and
  never after "Don't show again".
- **SC-005**: The rebuild script reproduces the checked-in llvm-mos fixtures
  byte for byte from any folder, on a machine with no SDK.

## Assumptions

- llvm-mos SDK v23.4.0's DWARF output is the target; later SDK versions are
  supported as far as they write the same constructs.
- The demo's binary is loaded raw at $2000 and run from the monitor, without
  ProDOS, per the 035 brief; loading ProDOS SYS files from a disk is
  already covered by 035.
- The soft stack starts below $BF00, as the SDK's apple2 target sets it up;
  the top is read from the ELF when the SDK writes it there.
- Only C is in scope. C++ from llvm-mos, and other languages it compiles, are
  not.
- cc65's debug file format is out of scope. Its limits (type 0 for every C symbol,
  no globals, no per-instruction stack offsets) are facts of cc65 2.19.
- History, reverse stepping, the debug project, and MCP from 035 apply to every
  view this feature adds.
