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

- **Decision**: `-g` writes debug info. `-W` filters warnings by ca65's
  levels. `--relax-checks` turns off the checks ca65 turns off. `-x` and
  `--list-bytes` change the listing. `-S`, `--pagelength` and
  `--warn-align-waste` are implemented with the listing work if each is a
  small change, and are errors otherwise.
- **Rationale**: Spec FR-005 and FR-006.

## R-014 `6502X`

- **Decision**: Add ca65's `6502X` instruction table to `Ca65Processor`.
  The table is checked against the real tool, one opcode at a time.
- **Rationale**: Spec FR-007 and the `disasm --ca65` requirement.

## R-016 Known differences from ca65's object and listing

Found by comparing against the real assembler over the fixtures, cc65's
`test/asm` and `libsrc`. The linked bytes are equal in every case.

- **Literal fragments**: Casso merges the literal bytes of one source line
  into one fragment. ca65 splits some of them.
- **`.repeat` under `-g`**: the line of a statement in a `.repeat` body is
  the `.repeat` line. ca65 uses the `.endrepeat` line, and it has fewer
  expansion lines.
- **`.define` under `-g`**: a reference through a `.define` has one more
  expansion line than ca65's.
- **Macro body lines that start with a parameter**: no macro line entry.
- **The built-in macro packages**: the text is Casso's, so line numbers and
  nesting depth of its lines differ under `-g`, and so do the rows of a
  listing.
- **`.local` symbols under `-g`**: the label is `Start.0`. ca65 has
  `LOCAL-MACRO_SYMBOL-0000`, so the labels in `ld65 -Ln` output differ at the
  same addresses.
- **File scope under `-g`**: when nothing is in `CODE`, the size of the file
  scope is the size of `DATA`. ca65 has the size of `BSS`.
- **Address size under `-g`**: a symbol equal to one that is defined later is
  absolute. ca65 has the size of the later symbol.
- **Assertions**: the expression is written folded. ca65 writes it as it is
  in the source.
- **Listing**: the row after the last line of a file has the program
  counter of the last statement. ca65 has the program counter at the time
  it reads the end of the file, which can be before the last value of the
  last line. A file included inside `.repeat` or a macro is listed at a
  deeper level than ca65's.
- **Listing header**: the first line is `CassoCli ca65`, not ca65's version.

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
- An option ld65 has and Casso does not is an error.
- When no memory area has a file, an undefined symbol is not an error. An
  export calculated from one has 0 for it in the map, label and debug files.
  ld65 ends with an internal error when it writes one of those files.
- In the map, a line of a built-in configuration has the configuration's
  title in place of a path, and the line numbers are those of Casso's text.
- In an object file from Casso, an included file has the size and time 0, so
  its `file` line in the debug file has them too.
- With an overflow, ld65 writes the map before the error only when there is
  no failed assertion with an `error` action. Casso writes it in both cases.
- ld65 ends with an internal error when a library in a group is not used and
  another one is after it. Casso links the program.
- Casso reads every module of a library, and one damaged module is an error.
  ld65 does not read all of a module that is not linked.

## R-015 Malformed input

- **Decision**: Every offset, size, index and count from a file is checked
  against the buffer before use, expression depth is limited as in 023, and
  the hostile-input script gains object, library and configuration cases.
- **Rationale**: Spec FR-024.
