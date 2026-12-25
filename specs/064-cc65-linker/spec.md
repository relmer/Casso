# Feature Specification: cc65 Assembler, Linker, and One-Step Build

**Feature Branch**: `claude/ca65-linker-035` (merges into `035-debugger`)

**Created**: 2026-12-21

**Status**: Implemented

**Input**: User description: "Expand the ca65 branch to add ld65 support, so `ca65` works the way people expect. Object files in cc65's format, cc65 libraries, a `cl65` one-step build, and cc65 tools only. Build on 035-debugger."

## Overview

`023-ca65-dialect` added a `ca65` subcommand that assembles one source file
straight to a finished program. The real `ca65` never does that. It writes an
object file, and `ld65` places the segments and writes the program. A developer
who uses the cc65 tools is used to three commands:

- `ca65` writes an object file.
- `ld65` links object files and libraries with a configuration.
- `cl65` assembles and links in one step.

This feature makes `CassoCli` follow that split, with cc65's file formats, so
Casso's tools and the real ones can be mixed in one build. It covers the cc65
part of GitHub issue #112. Merlin's relocating linker stays in #112.

## Clarifications

### Session 2026-12-21

- Q: Which object file format? A: cc65's format, so Casso's `.o` files link with
  real `ld65` and Casso's `ld65` links `.o` files from real `ca65`. **(owner)**
- Q: Are cc65 library files in scope? A: Yes. `ld65` reads `.lib` files that the
  user supplies from a cc65 installation. Casso does not ship any. **(owner)**
- Q: What is the one-step build? A: A new `cl65` subcommand for assembly
  sources. `run --ca65` uses the same assemble-and-link path. **(owner)**
- Q: Is Merlin's linker (`REL`, `ENT`, `EXT`) part of this? A: No. **(owner
  selected this on the question card; a later question about its cost was
  asked and no change was requested)**
- Q: Which branch is the base? A: `035-debugger`, which has the writer for
  cc65's debug-info format. The work merges into 035. **(owner)**
- Q: With no `-t` and no `-C`, which target does `cl65` or `run --ca65` build
  for? A: `apple2`, with the `apple2-asm` layout: load at `$0803`, no library.
  Real `cl65` defaults to `c64`. `ld65` needs `-t` or `-C`, as the real linker
  does. **(owner)**
- Q: Where do the built-in Apple II linker configurations come from? A: They
  are written for Casso, with the layout of cc65's files and the same file
  titles. cc65's files are not shipped. The owner first chose to ship them,
  then chose this after reading the license and constitution cost.
  **(owner)**
- Q: How are a cc65 installation's include files and libraries found? A: By
  cc65's environment variables (`CC65_HOME`, `CA65_INC`, `LD65_LIB`,
  `LD65_CFG`, `LD65_OBJ`), after the folders from `-I` and `-L`. Casso does
  not ship cc65's include files. **(owner)**
- Q: What about `disasm --ca65`? A: It is required before this work merges
  to master. The `disasm` command is on `claude/disasm-command-121-055d04`.
  **(owner, relayed by the #121 session)**

### Session 2026-12-23

- Q: Are the tools that create libraries and dump object files in scope? A:
  Yes. **(owner)**

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Assemble to an object file (Priority: P1)

A developer runs `CassoCli ca65 game.s` and gets `game.o`, as with the real
tool. The source can import and export symbols and place code in any segment.

**Why this priority**: Everything else reads these files. It also removes most
of the "needs a linker" refusals from 023.

**Independent Test**: Assemble a source with Casso's `ca65`, link the object
with the real `ld65`, and compare the program with one built entirely by the
real tools.

**Acceptance Scenarios**:

1. **Given** a source with `.import`, `.export` and `.segment`, **When** it is
   assembled, **Then** an object file is written and no linker refusal appears.
2. **Given** that object file, **When** the real `ld65` links it, **Then** the
   program has the same bytes as one built from the real `ca65`'s object.
3. **Given** `-g`, **When** the source is assembled, **Then** the object has
   the debug info that `ld65 --dbgfile` needs.
4. **Given** `-o out.o`, **When** the source is assembled, **Then** the object
   is written to `out.o`.

---

### User Story 2 - Link objects into a program (Priority: P1)

A developer runs `CassoCli ld65 -C apple2-asm.cfg -o game.bin main.o util.o`
and gets the program the real `ld65` writes.

**Why this priority**: Without the linker, the object files have no use inside
Casso.

**Independent Test**: Link objects written by the real `ca65` with Casso's
`ld65`, and compare the program, the map file and the label file with the real
linker's.

**Acceptance Scenarios**:

1. **Given** object files and a configuration file, **When** they are linked,
   **Then** the output bytes match the real `ld65`.
2. **Given** `-t apple2` with no `-C`, **When** objects are linked, **Then**
   the target's built-in configuration applies.
3. **Given** an import with no matching export, **When** linking, **Then** an
   error lists the symbol and each module that refers to it.
4. **Given** two modules that export one symbol, **When** linking, **Then** an
   error lists both modules.
5. **Given** a memory area too small for its segments, **When** linking,
   **Then** an error states the area and the overflow in bytes.
6. **Given** `--dbgfile game.dbg` and objects assembled with `-g`, **When**
   linking, **Then** the debug file loads in Casso's debugger with source
   lines and symbols.
7. **Given** `-m game.map` or `-Ln game.lbl`, **When** linking, **Then** the
   map file or VICE label file is written.

---

### User Story 3 - Link against a cc65 library (Priority: P2)

A developer links against `apple2.lib` from a cc65 installation. Only the
library modules that the program needs are included.

**Why this priority**: Most published multi-file cc65 projects use a library.

**Independent Test**: Link a program that calls library routines with Casso's
`ld65` and with the real one, against the same `.lib`, and compare the bytes.

**Acceptance Scenarios**:

1. **Given** a `.lib` on the command line, **When** linking, **Then** modules
   are included only when a symbol they export is needed.
2. **Given** `-L <folder>` or `--lib-path`, **When** a library is given by file
   title, **Then** it is found in that folder.
3. **Given** a file that is not a cc65 library or object, or one with an
   unsupported format version, **When** linking, **Then** a clear error is
   reported and no output is written.

---

### User Story 4 - Build in one step (Priority: P2)

A developer runs `CassoCli cl65 -t apple2 -C apple2-asm.cfg game.s` and gets
the finished program, as with the real `cl65`. `CassoCli run game.s --ca65`
assembles, links and runs it.

**Why this priority**: It is the short path for small programs, and it is what
023's `ca65` subcommand did before this feature.

**Independent Test**: Build the 023 fixtures with `cl65` and compare with the
bytes of the real tools, which 023's fixtures have.

**Acceptance Scenarios**:

1. **Given** one or more assembly sources, **When** `cl65` runs, **Then** each
   is assembled, the objects are linked, and the program is written.
2. **Given** `-c`, **When** `cl65` runs, **Then** objects are written and no
   link happens.
3. **Given** `-Wa` or `-Wl` options, **When** `cl65` runs, **Then** they apply
   to the assembler or the linker.
4. **Given** a C source file, **When** `cl65` runs, **Then** an error states
   that Casso has no C compiler.
5. **Given** `--disk`, `--dos-bin` or `--flat`, **When** `cl65` or `ld65`
   runs, **Then** the program is written as for the other assemblers.

---

### User Story 5 - Options that do what ca65's do (Priority: P2)

A build script written for the real `ca65` works with Casso, and an option
never silently does nothing when the real tool would change the result.

**Why this priority**: 023's options commit accepted several options with no
effect. Some of them change whether a build succeeds.

**Independent Test**: For each option, compare Casso's result with the real
tool's on a source where the option matters.

**Acceptance Scenarios**:

1. **Given** `-W <level>`, **When** assembling, **Then** the same warnings
   appear as with the real tool at that level.
2. **Given** `--relax-checks`, **When** assembling, **Then** the checks that
   ca65 relaxes are relaxed.
3. **Given** `-x` or `--list-bytes`, **When** a listing is written, **Then**
   macro expansions or the byte count follow the option.
4. **Given** an option Casso cannot honor, **When** it is used, **Then** an
   error states that it is not supported.

---

### User Story 6 - Undocumented opcodes and ca65 disassembly (Priority: P3)

A developer selects `.setcpu "6502X"` and uses the undocumented NMOS opcodes
that ca65 has. `CassoCli disasm --ca65` writes ca65 source that assembles back
to the same bytes.

**Why this priority**: The owner requires `disasm --ca65` before this work
merges to master. It depends on the `disasm` branch.

**Independent Test**: Disassemble a binary with `--ca65`, build the result
with Casso's tools, and compare with the original bytes.

**Acceptance Scenarios**:

1. **Given** `6502X`, **When** an undocumented mnemonic that ca65 has is used,
   **Then** it assembles to the byte the real tool writes.
2. **Given** a binary, **When** `disasm --ca65` runs, **Then** the source
   round-trips, and nothing is written when the bytes differ.
3. **Given** an absolute operand in zero page, **When** disassembled, **Then**
   the line is an instruction with `a:`.

---

### User Story 7 - Create and edit libraries (Priority: P2)

A developer runs `CassoCli ar65 a game.lib print.o sound.o` and gets the
library that the real `ar65` writes.

**Why this priority**: Without it, a program with a library needs an installed
cc65.

**Independent Test**: Run the same command lines with both tools, on copies of
the same files, and compare the libraries.

**Acceptance Scenarios**:

1. **Given** object files, **When** `ar65 a` or `ar65 r` adds them, **Then**
   the library has the bytes of the real tool's, and a new library is created
   when it does not exist.
2. **Given** a library, **When** `ar65 d` deletes modules, **Then** the library
   has the bytes of the real tool's.
3. **Given** a library, **When** `ar65 t` or `ar65 tv` lists it, **Then** the
   text is the real tool's.
4. **Given** a library, **When** `ar65 x` extracts a module, **Then** the
   object file has the bytes and the time it had when it was added.

---

### User Story 8 - Print the contents of object files (Priority: P3)

A developer runs `CassoCli od65 --dump-exports print.o` and gets the text that
the real `od65` prints.

**Why this priority**: It is a way to find a problem in an object file, and no
build needs it.

**Independent Test**: Run the same command lines with both tools and compare the
output.

**Acceptance Scenarios**:

1. **Given** an object file from ca65 or Casso, **When** `od65` prints a table,
   **Then** the text is the real tool's.
2. **Given** a damaged object file, **When** `od65` reads it, **Then** the
   result is an error message.

---

### Edge Cases

- An object file from a newer or older cc65 with another format version.
- A configuration with a segment that no object has, or an object segment that
  the configuration lacks.
- Segments with `load` and `run` in different memory areas, `define = yes`,
  `align`, `start`, `offset`, `fill` and `optional`.
- Linker-defined symbols (`__CODE_LOAD__`, `__BSS_SIZE__` and the others), and
  symbols from the configuration's `SYMBOLS` section, including weak ones.
- `.condes` tables, and `FEATURES { CONDES ... }` in the configuration.
- Range errors that appear only at link time, such as a branch or a zero page
  reference to an imported symbol that is out of range.
- Circular references between exports of several modules.
- A library module that defines a symbol the program also defines.
- Several output files from one configuration (`FILES`).
- An output path that matches an input path.
- Very large inputs and malformed files: no crash and no hang.

## Requirements *(mandatory)*

### Functional Requirements

#### ca65

- **FR-001**: `CassoCli ca65` MUST write an object file in cc65's object
  format. The default is the source's title with `.o`.
- **FR-002**: The object MUST link with the real `ld65` to the bytes that the
  real `ca65`'s object links to.
- **FR-003**: The constructs that get a "needs a linker" error under 023 MUST be accepted:
  imports, exports, `.global`, any segment, linker-defined symbols and
  `.condes`. A construct that remains unsupported gets the 023 error.
- **FR-004**: `-g` MUST put debug info in the object.
- **FR-005**: `-W <level>`, `--relax-checks`, `-x`/`--expand-macros` and
  `--list-bytes` MUST work as in ca65.
- **FR-006**: `-S`/`--segment-list`, `--pagelength` and `--warn-align-waste`
  MUST either work as in ca65 or get a "not supported" error.
- **FR-007**: `.setcpu "6502X"` and its command-line form MUST select the
  undocumented NMOS opcodes that ca65 has.
- **FR-008**: Relocatable addresses in the listing MUST be printed as in ca65.
- **FR-008a**: `.macpack` MUST work for the macro packages built into ca65
  that apply to the supported processors and targets. Each of the others is
  an error that states the package.

#### ld65

- **FR-009**: `CassoCli ld65` MUST link objects written by Casso or by the
  real `ca65`, and modules from cc65 library files.
- **FR-010**: It MUST read cc65 linker configuration files: `MEMORY`,
  `SEGMENTS`, `FILES`, `FORMATS`, `FEATURES` and `SYMBOLS`.
- **FR-011**: It MUST have built-in configurations for `none`, `apple2` and
  `apple2enh`, written for Casso, with the layouts and the file titles of
  cc65's (`apple2.cfg`, `apple2-asm.cfg`, `apple2-system.cfg`,
  `apple2-hgr.cfg`, `apple2-overlay.cfg` and the `apple2enh` ones). They are
  found by `-t` and by file title with `-C`. Other targets are errors.
- **FR-011a**: For the same objects, a link with a built-in configuration
  MUST give the bytes that the real `ld65` gives with cc65's file of the same
  title. A file of that title in the search folders is used before the
  built-in one.
- **FR-012**: For the same inputs, the output bytes MUST match the real
  `ld65`.
- **FR-013**: It MUST have ld65's options: `-o`, `-C`/`--config`,
  `-t`/`--target`, `-S`/`--start-addr`, `-m`/`--mapfile`, `-Ln`, `--dbgfile`,
  `-L`/`--lib-path`, `--cfg-path`, `--obj-path`, `--obj`, `--lib`,
  `-D`/`--define`, `-u`/`--force-import`, `--start-group`/`--end-group`,
  `-v`, `-h`/`--help`, `-V`/`--version`, `--allow-multiple-definition`,
  `--large-alignment`, `--warn-align-waste` and `--warnings-as-errors`.
- **FR-014**: Unresolved imports, duplicate exports, memory overflow and
  link-time range errors MUST be reported with the modules and symbols
  involved. All errors of one kind are reported, not only the first.
- **FR-015**: `--dbgfile` MUST write cc65's debug-info format through the
  writer that `035-debugger` has, and the file MUST load in Casso's debugger.
- **FR-016**: The map file and the VICE label file MUST have the content the
  real `ld65` writes. Differences in incidental text, such as the version
  line, are allowed.

#### Search paths

- **FR-016a**: Include files, libraries, configurations and objects MUST be
  searched for as the real tools do: the folders from the command line
  first, then the folders from `CA65_INC`, `LD65_LIB`, `LD65_CFG` and
  `LD65_OBJ`, then the matching folders under `CC65_HOME`.
- **FR-016b**: When a file such as `apple2.inc` or `apple2.lib` is not found,
  the error MUST state the folders searched and mention `CC65_HOME`.

#### cl65 and run

- **FR-017**: `CassoCli cl65` MUST assemble each assembly source and link the
  results, with cl65's options for the assembler and the linker, including
  `-c`, `-Wa`, `-Wl`, `--asm-args` and `--ld-args`. `--dbgfile <file>` is
  accepted as a short form of `-Wl --dbgfile,<file>`.
- **FR-018**: `cl65` MUST accept `.o` and `.lib` inputs and pass them to the
  link.
- **FR-019**: A C source, or an option that only the C compiler has, MUST get
  a "not supported" error.
- **FR-020**: `run --ca65` MUST assemble and link through the same path as
  `cl65`, and accept `-t`, `-C` and `-D`.
- **FR-020a**: With no `-t` and no `-C`, `cl65` and `run --ca65` MUST build
  for `apple2` with the `apple2-asm` layout. `ld65` with neither is an error.
- **FR-021**: `--dos-bin`, `--flat`, `--disk`, `--as`, `--type`, `--startup`
  and `--on-change` MUST work on `cl65` and `ld65` as on the other assemblers.

#### disasm

- **FR-022**: `CassoCli disasm --ca65` MUST write ca65 source that Casso
  builds to the same bytes, and write nothing when the bytes differ.
- **FR-023**: Undocumented opcodes that `6502X` assembles to the same byte
  MUST be instructions. The others are `.byte` lines with the instruction in
  a comment.

#### ar65

- **FR-027**: `CassoCli ar65` MUST have the operations of the real `ar65`: `a`,
  `r`, `d`, `x`, `t`, `l`, `v`, and `V`, with the same operands.
- **FR-028**: For the same command line and the same files, with the same file
  times, the library MUST have the bytes that the real `ar65` writes.
- **FR-029**: The lists of `t`, `l`, and `v` MUST have the text of the real
  `ar65`.

#### od65

- **FR-030**: `CassoCli od65` MUST have the options of the real `od65`. As with
  the real tool, an option is for the files after it.
- **FR-031**: The text on standard output MUST be equal to the real `od65`'s,
  byte for byte, for every object file that is not damaged.

#### ca65

- **FR-032**: A warning in a macro MUST be reported for each use of the macro,
  at the line of the use, as in the real `ca65`. The line of each macro in the
  expansion MUST be in a note.
- **FR-033**: The object file MUST have an entry in its file table for each
  time a file is included, with the path that ca65 has: the folder of the
  source or of `-I` as it was given, and the text of the directive.
- **FR-034**: A zero page symbol that is defined after its use MUST have one
  warning, at the first use, and only when the definition is in the scope of
  the use, as in ca65.
- **FR-035**: The text of `.sprintf` MUST be equal to ca65's for every flag,
  width, precision and conversion.
- **FR-036**: A source that ca65 assembles MUST NOT get an error about the size
  of the expanded source.
- **FR-037**: `--create-dep` and `--create-full-dep` MUST write the text that
  ca65 writes, without the macro packages that are inside Casso.

#### Options of every command

- **FR-038**: Every option of the real tools MUST be accepted, except those of
  the C compiler, `--module`, and `@file`. An option for o65 files, and
  `--no-utf8`, have no effect.
- **FR-039**: `--color` MUST color the messages of `ca65`, `ld65` and `cl65`
  with the colors of the real tools: always for `on` and `true`, never for
  `off` and `false`, and for `auto`, the default, only when the error stream is
  a terminal. Another value is an error. The messages of `ar65`, `od65` and the
  other commands have no color. A file that a command writes has no escape
  sequences.

#### General

- **FR-024**: A malformed object, library or configuration MUST produce an
  error and MUST NOT crash, hang or write partial output.
- **FR-025**: Help pages, `docs/Assembler.md`, the README and the changelog
  MUST cover the three commands.
- **FR-026**: AS65 and Merlin output MUST be unaffected.

### Key Entities

- **Object file**: one assembled module in cc65's format. It has segments with
  their fragments, imports, exports, expressions that the linker finishes,
  line and scope information, and options.
- **Library**: a cc65 archive of object modules with an index of the symbols
  each module exports.
- **Linker configuration**: memory areas, the segments placed in them, output
  files, features and symbols.
- **Link result**: the placed segments, the resolved symbols, the output
  files, and the map, label and debug files.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every source in the comparison corpus that the real tools build
  is built by Casso's tools to the same bytes, in all three combinations:
  Casso's `ca65` with the real `ld65`, the real `ca65` with Casso's `ld65`,
  and Casso's tools alone.
- **SC-002**: cc65's library sources for the Apple II targets, assembled by
  Casso and linked against a user-supplied `apple2.lib`, match the real tools.
- **SC-003**: A build script that calls `ca65`, `ld65` or `cl65` for assembly
  sources works when the commands are replaced with `CassoCli ca65`,
  `CassoCli ld65` and `CassoCli cl65`.
- **SC-004**: No option is accepted and ignored when the real tool would
  change the output, the diagnostics or the exit status. The options of FR-038
  that have no effect are listed in the help.
- **SC-005**: A debug file from Casso's `ld65` loads in Casso's debugger with
  source lines and symbols for every module.
- **SC-006**: Malformed inputs never crash or hang the tools.
- **SC-007**: AS65 and Merlin corpora assemble to the bytes they did before.
- **SC-008**: Every library that Casso writes in the comparison corpus is equal
  to the real `ar65`'s.
- **SC-009**: The output of `od65 --dump-all` in the comparison corpus is equal
  to the real `od65`'s.

## Assumptions

- The real cc65 tools on the development machine are the reference. Where the
  documentation and the tools disagree, the tools are right.
- Casso does not ship cc65 libraries, include files or configuration files.
  The built-in target configurations are written for Casso and must place
  segments where cc65's do. cc65's code is read for the formats and not
  copied.
- The object and library format versions are those of the cc65 release on the
  development machine. Other versions get a clear error.
- The C compiler, `sim65`, o65 output (issue #58), the 65816
  and the other processors, and Merlin's relocating linker are out of scope.
- `claude/disasm-command-121-055d04` is merged into this branch before
  `disasm --ca65` is built.
- `035-debugger` merges to master before this work does.
- No new third-party dependency is introduced.
