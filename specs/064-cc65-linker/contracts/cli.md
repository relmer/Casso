# Command-line contract

Each grammar follows the real tool: one option in each argument, and a value
attached to a short flag or in the next argument. `/` is accepted as a
prefix, as elsewhere in CassoCli. Every option of the real tools is accepted,
except those of the C compiler, `--module`, and `@file`.

## `CassoCli ca65 <source> [options]`

As in 023's options commit, with these changes:

| Option | Change |
|---|---|
| `-o <file>` | The object file. Default `<source>.o` |
| `-g`, `--debug-info` | Put debug info in the object |
| `-W <level>` | Warning level |
| `--relax-checks` | Relax ca65's checks |
| `-x`, `--expand-macros`, `--list-bytes <n>` | Change the listing |
| `-S`, `--pagelength`, `--warn-align-waste` | As in ca65 |
| `--cpu 6502X` | Undocumented NMOS opcodes |
| `--create-dep <file>`, `--create-full-dep <file>` | A file for `make` |
| `--color <mode>` | Color the messages: `on`, `off`, or `auto` |
| `-d`, `--debug` | Accepted, with no effect |
| `--start-addr`, `--dos-bin`, `--flat`, `--disk` and the disk options | Removed. They are on `ld65` and `cl65` |

## `CassoCli ld65 [options] <objects and libraries>`

| Option | Meaning |
|---|---|
| `-o <file>` | Output file |
| `-C <file>`, `--config` | Configuration file |
| `-t <target>`, `--target` | `none`, `apple2`, `apple2enh` |
| `-S <addr>`, `--start-addr` | Default start address |
| `-m <file>`, `--mapfile` | Map file |
| `-vm` | Empty segments and unused symbols in the map file |
| `-Ln <file>` | VICE label file |
| `--dbgfile <file>` | Debug file |
| `-L <folder>`, `--lib-path` | Library folder |
| `--cfg-path`, `--obj-path` | Configuration and object folders |
| `--lib <file>`, `--obj <file>` | An input by kind |
| `-D <sym>=<value>`, `--define` | Define a symbol |
| `-u <sym>`, `--force-import` | Force an import |
| `--start-group`, `--end-group` | Library group |
| `--allow-multiple-definition` | Use the first definition of a symbol |
| `--large-alignment`, `--warn-align-waste`, `--warnings-as-errors` | Warnings, as in ld65 |
| `--color <mode>` | Color the messages: `on`, `off`, or `auto` |
| `--module-id <number>`, `--no-utf8` | Accepted, with no effect |
| `-v`, `-vm`, `-h`, `--help`, `-V`, `--version` | As in ld65 |
| `--dos-bin`, `--flat`, `--disk`, `--as`, `--type`, `--startup`, `--on-change` | Casso's output options |

With no `-C` and no `-t`: an error.

## `CassoCli cl65 [options] <sources, objects, libraries>`

| Option | Meaning |
|---|---|
| `-o <file>` | The program |
| `-c` | Assemble only; write objects |
| `-t`, `-C`, `--start-addr`, `-m`, `-Ln`, `-L`, `-g`, `-l`, `-D`, `-I`, `--cpu`, `-U`, `-v` | Passed to the assembler or the linker, as in cl65 |
| `-Wa <opts>`, `--asm-args` | Options for the assembler |
| `-Wl <opts>`, `--ld-args` | Options for the linker, such as `--dbgfile,prog.dbg` |
| `--dbgfile <file>` | Casso's short form of `-Wl --dbgfile,<file>` |
| `--create-dep`, `--create-full-dep` | Passed to the assembler |
| `--warn-align-waste`, `--warnings-as-errors` | Passed to the assembler and the linker |
| `--list-targets`, `--print-target-path` | Print the targets, or the target folder |
| `--color <mode>` | Color the messages of both steps: `on`, `off`, or `auto` |
| `--no-utf8`, `-d`, `--module-id`, `--o65-model`, `--bss-label`, `--code-label`, `--data-label`, `--zeropage-label` | Accepted, with no effect |
| Casso's output options | As on `ld65` |

With no `-t` and no `-C`: `-t apple2 -C apple2-asm.cfg`. A `.c` source or an
option of the C compiler: an error stating that Casso has no C compiler.

## `CassoCli ar65 <operation> <library> [...]`

| Operation | Meaning |
|---|---|
| `a <library> <files>`, `r` | Add or replace modules; create a missing library |
| `d <library> <modules>` | Delete modules |
| `x <library> <modules>` | Extract modules to object files |
| `t <library>`, `l` | List the modules; `tv` adds sizes |
| `v` | Verbose; before the other operation |
| `V`, `--version`, `--help` | The version, and the help page |

## `CassoCli od65 <options> <files>`

| Option | Meaning |
|---|---|
| `-H`, `--dump-header` | Print the header |
| `-S`, `--dump-segsize` | Print the size of each segment |
| `--dump-all` | Print everything |
| `--dump-dbgsyms`, `--dump-exports`, `--dump-files`, `--dump-imports`, `--dump-lineinfo`, `--dump-options`, `--dump-scopes`, `--dump-segments` | Print one table |
| `-V`, `--version`, `-h`, `--help` | The version, and the help page |

An option is for the files after it.

## `CassoCli run <source> --ca65`

Assembles and links as `cl65` does, then runs. `--load` is the start
address. `-D`, `-t` and `-C` are accepted.

## Exit codes

As the other assemblers: 0 success, 1 bad command line, 2 a file could not
be opened or written, 3 assembly or link errors, 5 success with warnings.
