# Research: cc65 Assembler, Linker, and One-Step Build

The reference is the cc65 tree on the development machine, V2.19, read for
its formats. Its `od65` prints every table of an object file, which makes it
the checker for what Casso writes.

## R-001 Object format

- **Decision**: Write and read cc65 object format version `0x0011` only.
  Magic `0x616E7A55`. A 96-byte header with offset and size pairs for twelve
  tables: options, files, segments, imports, exports, debug symbols, line
  infos, string pool, assertions, scopes, spans. Flags bit 0 is "has debug
  info".
- **Rationale**: It is the version of the reference tools. A version check
  with a clear error covers the others.
- **Alternatives considered**: Reading several versions. No test inputs
  exist for them on this machine.

## R-002 Encodings inside the object

- **Decision**: Follow the file encodings exactly: variable-length integers,
  strings as indices into the string pool, fragments of the types literal,
  expression (1 to 4 bytes, signed or unsigned) and fill, and expressions as
  prefix trees of leaf, unary and binary nodes. Symbol flags have the
  condes count, size, constant-or-expression, label-or-equate, export and
  import bits.
- **Rationale**: The real linker must read Casso's objects.
- **Alternatives considered**: None; the format is fixed.

## R-003 What the assembler leaves for the linker

- **Decision**: An expression is written to the object when it has an
  import, a segment-relative address in a relocatable segment, or a
  linker-defined symbol. Everything else is folded to a literal, as ca65
  does. `.assert` conditions that are not constant are written to the
  assertion table.
- **Rationale**: ca65 simplifies before writing, and the fragment sequence
  has to match for the bytes of mixed builds to match.
- **Alternatives considered**: Writing every expression unfolded. The real
  linker would accept it, and the listing and debug data would differ.

## R-004 Engine split

- **Decision**: The checks that work without addresses stay in
  `Ca65Layout`, and its result is a module for `Ca65ObjectWriter`. Address assignment, range checks on
  finished values and the output image move to `Ld65Linker`. `cl65` and
  `run --ca65` pass the module in memory.
- **Rationale**: One path for placement means `cl65` cannot differ from
  `ca65` followed by `ld65`.
- **Alternatives considered**: Keeping 023's direct path for single files.
  Two placement implementations would have to match forever.

## R-005 Library format

- **Decision**: Read library version `0x000D`, magic `0x7A55616E`: a 12-byte
  header, object modules, and an index with each module's title, flags,
  time, offset and size. The exports are only in the modules. A module is
  included when it exports a symbol that is unresolved. A library outside a
  group is searched at its place on the command line, repeated until nothing
  changes, and not again. The libraries of a `--start-group` group are
  searched together at `--end-group`, repeated in the same way.
- **Rationale**: That is ld65's rule, and the order of inclusion sets the
  byte layout.
- **Order of the sections**: the order of the libraries, then of the modules
  in each library. The order the modules were included in has no effect.
- **Alternatives considered**: None.

## R-006 Linker configuration

- **Decision**: A scanner and a recursive-descent parser for `MEMORY`,
  `SEGMENTS`, `FILES`, `FORMATS`, `FEATURES` (`CONDES`, `STARTADDRESS`) and
  `SYMBOLS` (export, import and weak), with `%O` and `%S`, expressions over
  symbols, and comments. The `o65` and Atari `xex` formats are errors.
- **Rationale**: The Apple II configurations use all of the supported
  sections.
- **Alternatives considered**: Only the attributes the built-in files use.
  A file written by the user would then fail without a reason.

## R-007 Built-in configurations

- **Decision**: Configurations written for Casso, with the titles of cc65's
  (`none.cfg`, `apple2.cfg`, `apple2-asm.cfg`, `apple2-system.cfg`,
  `apple2-hgr.cfg`, `apple2-overlay.cfg` and the `apple2enh` ones), compiled
  in as text in `CassoCore/Cc65/Configs/Ld65BuiltInConfigs.cpp`, because
  several programs link `CassoCore` and a resource would have to be added to
  each one.
  `-t` selects the target's default file. `-C <title>` finds
  them after the search folders. Each is written from the layout: memory
  areas, segment placement, symbols and features. A comparison test links
  the same objects with Casso's file and with cc65's file through the real
  `ld65` and requires equal bytes, for a set of objects that fills every
  segment.
- **Rationale**: The owner's choice. Nothing from cc65 ships, so the
  constitution needs no change.
- **Alternatives considered**: Shipping cc65's files under the zlib license,
  which needs a constitution amendment; no built-in files, which makes
  single-file builds depend on a cc65 installation.

## R-008 Search paths

- **Decision**: Command-line folders, then `CA65_INC`, `LD65_LIB`,
  `LD65_CFG` and `LD65_OBJ`, then `asminc`, `lib`, `cfg` and `lib` under
  `CC65_HOME`. The environment is read in the mode, outside the core, and
  passed in as folder lists.
- **Rationale**: The owner's choice, and the core stays testable.

## R-009 Debug file

- **Decision**: Build a `DebugFile` from the link result (files, modules,
  libraries, segments with their final addresses, spans, lines, scopes,
  symbols, C symbols and C types) and format it with
  `DebugFileWriter::FormatLinked`. It has ld65's order of records and forms
  of numbers. `Format` is for the files of `as65` and `merlin`, which have a
  SHA-1 for each source.
- **Rationale**: 035 has the writer and the debugger's reader. One format
  implementation.
- **Alternatives considered**: A second writer in the linker.
- **Ids**: the records of a module are after those of the modules before it.
  The files are in the order in which their names first appear in the string
  tables of all the modules read, with the modules of a library that are not
  linked. The spans of a line or scope are in reverse order.
- **Paths**: ld65 does not escape a backslash in a path. The debugger's
  reader takes `\\` and `\"` as escapes, and any other backslash as text.

## R-010 Map and label files

- **Decision**: The same sections and values as ld65: modules with segment
  sizes, the segment list, exports by title and by value, imports. Label
  files in VICE format. `-vm` adds empty segments and symbols without a
  reference to the map.
- **Rationale**: Scripts read these files by content.
- **Order**: exports with equal values are in the order that results from the C
  library's `qsort`. The imports of a symbol have the last module first.
- **A program that is too large for a memory area**: ld65 writes the modules
  and segments to the map, and no other file. So does Casso.
- **Labels**: the exports, then the labels of modules with debug data. A
  label that several scopes have with one expression is written once.
  Characters other than letters, digits and underscores become underscores,
  except a first `@` or `?`.

## R-011 `cl65`

- **Decision**: A driver over the same assembler and linker calls. Assembly
  sources, objects and libraries are accepted. `-Wa`, `-Wl`, `--asm-args`
  and `--ld-args` are split on commas and parsed by the `ca65` and `ld65`
  grammars. The default target is `apple2` with `apple2-asm.cfg`. Object
  files are written only with `-c`.
- **Rationale**: The owner's choices. Real `cl65` deletes the objects it
  made; passing them in memory has the same result.

Matched to cl65:

- The default output is the first file without its extension, or `a.out`
  for a file with no extension. With `-c`, `-o` applies to each source, and `-l` applies
  to each source with or without `-c`.
- Object files from `--obj` and `-Wl` are linked before the other files. The
  other files are in the order of the command line. The target's library is
  last, unless `--no-target-lib` is present.
- `-t` with `-C` uses the configuration file, and the target sets only the
  assembler's symbols and the library.

Different:

- The default target is `apple2`. The one of cl65 is `c64`.
- The order of options and files does not matter. cl65 applies an option for
  the assembler only to the files after it.
- `-D` and `-I` are for the assembler. In cl65 they are only for the C
  compiler, and `--asm-define` and `--asm-include-dir` are for the assembler.
  `-U`, and `-Wa` and `-Wl` with the options attached, are not in cl65.
- A program links without the target's library when the library is not found
  and the program does not use it. cl65 ends with an error.
- Every source is assembled before the command ends with an error. cl65 ends
  at the first error.
- A module in the map and the debug file is `game.o`. In cl65 it has the
  title of a temporary file, such as `game.s.7768.0.o`.
- The load address in a DOS header, and on a disk, is the address that `.org`
  sets for the first byte. An object file has no field for it, so `ld65` uses
  the start of the memory area. The bytes of the program are the same.
- `run --ca65` starts at the first byte, or at the start address of the
  configuration when a header is before it.

## R-012 Verification library

- **Decision**: The cc65 tree on the development machine has no `lib`
  folder. A script builds `apple2.lib` and `apple2enh.lib` from `libsrc`
  with the real `cc65`, `ca65` and `ar65` in that tree, into the scratch
  area, for the comparison runs. The libraries are not committed.
- **Rationale**: Library linking needs a real library to compare against.
- **Alternatives considered**: A small library made with `ar65` from a few
  assembly modules. That one is the unit-test fixture, since it is small.

## R-013 Options

- **Decision**: `-g` writes debug info. `-W`, `--relax-checks`, `-x`,
  `--list-bytes`, `-S`, `--pagelength` and `--warn-align-waste` do what
  ca65's do. So do `.list`, `.listbytes`, `.pagelength` and `.debuginfo`.
- **Rationale**: Spec FR-005 and FR-006.
- **Warning levels**, compared with the real tool at each level:
  - Level 0: `.warning`, a failed `.assert` with a warning action, a zero
    page symbol defined after its use, and `--warn-align-waste`.
  - Level 1: an export smaller than its symbol, a `#` operand that looks like
    an address, a `.proc` without a name, the `addrsize` feature, a stack
    left with entries, an unnamed label nothing refers to, and `.addrsize` of
    a symbol whose size is not known.
  - Level 2: a symbol that is defined or imported and not used.
- **`--relax-checks`** turns off the check that an address fits its operand,
  the same check for a branch to an import or another segment, and the check
  of a `JMP` pointer at the end of a page. The range of a constant is
  checked in both cases.
- **A level that is not a number** is an error. ca65 reads it as 0.
- **Accepted with no effect**: `-s` (65816 only), `--large-alignment` (the
  condition for ca65's warning is never true), `--no-utf8`
  (Casso's messages are ASCII), and `-d` (it prints ca65's internal tables).
- **`--color`**: ca65 and ld65 print the severity in bright red for an error,
  yellow (`ESC[93m`) for a warning and cyan (`ESC[36m`) for a note, a name in
  quotes in bright green, and the rest of the line in bright white, with a reset
  at the end. cl65 passes the option to both. Errors in the command line, and
  all messages of cl65, ar65 and od65, have no color. ar65 and od65 have no
  `--color`. No environment variable, such as `NO_COLOR`, has an effect.
- **cl65**: `--warn-align-waste` and `--warnings-as-errors` are for both steps.
- **`--warnings-as-errors`**: each tool prints its warnings, and then an error.
  It doesn't write a file. The exit code is 3, as for other errors.
- **`--create-dep`**: the object file, a tab, the main source and every file it
  includes, and then the same files as targets with no dependencies. A file is
  listed for each time it is included. `--create-full-dep` adds the files of
  `.dbg file`, which Casso does not read, so its text is the same. A macro
  package is not listed, because Casso has no file for it.
- **`.dbg`** is accepted with no effect. It is for the C compiler's output.

## R-014 `6502X`

- **Decision**: Add ca65's `6502X` instruction table to `Ca65Processor`.
  The table is checked against the real tool, one opcode at a time: each
  mnemonic with each operand form, for each of the four processors.
- **Mnemonics**: `ALR`, `ANC`, `ANE`, `ARR`, `AXS`, `DCP`, `ISC`, `JAM`,
  `LAS`, `LAX`, `RLA`, `RRA`, `SAX`, `SHA`, `SHX`, `SHY`, `SLO`, `SRE`, `TAS`,
  and `NOP` with an operand. ca65 has no mnemonic for the other opcodes that
  do the same as one of these.
- **Also matched**: `BRK a:$12`, `INA A` and `DEA A` are errors.
- **Rationale**: Spec FR-007 and the `disasm --ca65` requirement.

## R-016 Known differences from ca65's object and listing

Found by comparing against the real assembler over the fixtures, cc65's
`test/asm` and `libsrc`. The linked bytes are equal in every case.

- **Literal fragments**: Casso merges the literal bytes of one source line
  into one fragment. ca65 splits some of them.
- **The built-in macro packages**: the text is Casso's, so the rows of a
  listing differ. The macros of `generic` and `longbranch` are at the lines
  and columns of ca65's, so their debug info is the same. `apple2` has a
  shorter macro, so the line numbers under `-g` differ.
- **`.local` symbols under `-g`**: the label is `Start.0`. ca65 has
  `LOCAL-MACRO_SYMBOL-0000`, so the labels in `ld65 -Ln` output differ at the
  same addresses. Casso's name has the label in it, which is better in a
  debugger.
- **Assertions**: the expression is written folded. ca65 writes it as it is
  in the source. The linker calculates the same value.
- **A line after a macro that includes a file**: ca65 has read the line after
  the macro call by then, and its listing has a blank row in place of that
  line. Casso lists the line.
- **Order of the spans under `-g`**: ca65 numbers a span when its line ends.
  Casso numbers the spans of one line after another, so the ids in a debug
  file can differ. The lines, segments and offsets are the same.
- **Listing header**: the first line is `CassoCli ca65`, not ca65's version.
- **`-W 2`**: ca65 also reports each of its CPU constants that the source
  does not use. Casso does not report those.
- **Errors in a macro**: the line is the one in the macro, and an error is
  printed once. ca65 prints it for each use, with the line of the use.
- **Warnings in a `.repeat`**: a warning is printed once for each `.repeat`.
  ca65 prints it for each repetition, with the same lines each time.
- **A reference that uses absolute addressing for a zero page symbol**: the
  warning has the line of the macro, as in ca65.
- **Width and precision in `.sprintf`**: the limit is 65535. ca65 does not
  have a limit.
- **Size of an expansion**: a source whose macros and `.repeat` blocks expand
  to more than 300 million tokens is an error, and so are arguments that need
  more than 256 MB. ca65 has no limit, and it ends when the memory is full. The
  largest unit of the a2d desktop needs 15 million tokens.
- **An absolute path in `.include`** is opened as it is. ca65 puts the folder
  of the source before it.
- **`--color auto`** depends on the error stream, where the messages are. ca65
  and ld65 have no color when standard output is a file or a pipe, too.
- **A name in a message**: only a name in quotes is green. Some of Casso's
  messages have a name with no quotes, after a colon, and it is white.

These were different and are now the same: a warning in a macro for each use,
at the line of the use and with a note for each line of the macros, the lines
of `.repeat` and
`.define` expansions, the limit of nested macros and `.repeat` blocks, the
entries and the paths of the file table, macro lines that start with a parameter, the size of
the file scope, the size of a symbol equal to one defined later, the program
counter of the last row of a file, and the depth of a file included in a
macro or `.repeat`.

## R-017 Linker behavior matched to ld65, and differences

Found by linking the same objects with both linkers. The output files are
equal in every case that both link.

Matched:

- An undefined symbol is an error only when some output file has a path. A
  configuration whose areas all have `file=""` links with undefined symbols.
- A segment that the configuration does not place is an error only when it
  has bytes.
- A segment in the configuration that no module has is a warning, unless it
  has `optional=yes`.
- A condes table with no entries defines its label and count when a module
  imports them.
- `bss` and `zp` segments take addresses and write no bytes. When a segment
  with bytes follows one in the same area, the file has no gap for it.
- An `overwrite` segment writes into the bytes before it and does not move
  the address of the next segment. A segment of another type after it is an
  error.
- With `--allow-multiple-definition`, the first definition is used, in the
  order the modules are linked.
- `--warn-align-waste` is a warning for each section that has bytes added
  before it, and `--large-alignment` turns off the warning about the alignment
  of a segment.
- A shift count is masked to five bits, as on the x86 builds of ld65.
- An expression in a `SYMBOLS` entry can use symbols from anywhere. An
  attribute of a memory area or segment that needs a constant can use only
  the symbols whose value is already known.
- An input file is searched for in the library folders for `.lib` and `.a`,
  and in the object folders for `.o` and `.obj`. Any other extension is not
  searched for. `--lib` and `--obj` set the folders for any extension. The
  first bytes of the file select an object or a library.
- A link needs an object file. `-u` with only a library is an error.
- A symbol of the command line, or an `export` of the configuration, is
  defined before the libraries are searched, so no module is included for
  it. A `weak` symbol, and the symbols of a memory area, a segment or a
  condes table, are defined after them.

Different:

- Casso reports every overflow, undefined symbol and duplicate symbol, and
  each range error. ld65 stops at the first duplicate or range error.
- `format=o65` and `format=atari` are errors.
- A `%` in quotes other than `%O` and `%%` is text, without ld65's warning.
- A number on the command line with other characters after it is an error.
  ld65 reads the start of it.
- `-t` for a target without a built-in configuration is an error.
- When no memory area has a file, an undefined symbol is not an error. An
  export calculated from one has 0 for it in the map, label and debug files.
  ld65 ends with an internal error when it writes one of those files.
- In the map, a line of a built-in configuration has the configuration's
  title in place of a path, and the line numbers are those of Casso's text.
- In an object file from Casso, a macro package has the size of Casso's text
  and the time 0.
- With an overflow, ld65 writes the map before the error only when there is
  no failed assertion with an `error` action. Casso writes it in both cases.
- ld65 ends with an internal error when a library in a group is not used and
  another one is after it. Casso links the program.
- Casso reads every module of a library, and one damaged module is an error.
  ld65 does not read all of a module that is not linked.

## R-018 `ar65` behavior matched, and differences

Found by running the same command lines with both tools.

Matched:

- `a` and `r` are the same operation. Both create a missing library.
- The first letter of the word selects the operation, so `rv` is `r`. `tv` and
  `lv` are lists with sizes.
- A module's title is the file name without its folders. An added file with the
  title of a module replaces it, and the module has its old place in the index.
- In the file, the added modules are first, in the order they were added, and
  then the modules that were in the library before. A file that is added twice
  is in the library twice, and the index has only the last one.
- The time in the index is the time of the object file, in seconds since 1970.
- A module to delete that is not in the library is a warning. A module to
  extract that is not in it is an error.
- An object file with an older time than the module it replaces, and a symbol
  that two modules export, are warnings.

Different:

- The file that `x` writes has the time in the index. With the Windows build of
  ar65 V2.19, its time is in the year 6110.
- `t` with a module after the library is an error. ar65 lists every module and
  does not use the argument.
- `v` with no other operation is an error. ar65 does nothing.
- With several problem files, Casso reports each one. ar65 stops at the first.
- A symbol of three modules has two warnings. ar65 has three.
- Casso checks every table of each module, and one damaged module is an error.
  ar65 reads the string pool and the exports.
- A warning has exit code 5, as in the other commands. ar65 has 0.
- `@file`, which reads arguments from a file, is an error.

## R-019 `od65` behavior matched, and differences

Matched:

- The tables are printed in a fixed order, whatever the order of the options.
- An option is for the files after it. A file with no option before it has the
  text `(no information requested)`.
- `--dump-all` has the segment sizes too, although `-S` is a separate option.
- The debug symbols, lines, and scopes of a file without `-g` have a count of 0.
- A name longer than its column has padding before it.
- od65 does not read libraries. A library or any other file has the text
  `(no xo65 object file)`, and the exit code is 0.

Different:

- Casso checks the whole object file first. A damaged one is an error, with
  nothing printed for it. od65 prints the tables up to the damage.
- An object file of another format version is an error. od65 does not check the
  version.
- Casso reports a file it can't read and prints the files after it. od65 stops.
- A command line without a file has exit code 1. od65 has 0.
- An empty file has the text `(no xo65 object file)`. In od65 it is an error.
- `@file`, which reads arguments from a file, is an error.

## R-015 Malformed input

- **Decision**: Every offset, size, index and count from a file is checked
  against the buffer before use, expression depth is limited as in 023, and
  the hostile-input script gains object, library and configuration cases.
- **Rationale**: Spec FR-024.
