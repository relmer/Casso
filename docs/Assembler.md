# Casso Assembler

`CassoCli` is a 6502 / 65C02 cross-assembler with an AS65-compatible command
line, plus a built-in runner that assembles and executes in one step.

It is deliberately drop-in for [AS65](http://www.kingswood-consulting.co.uk/assemblers/):
an option omitted behaves the way AS65's did, down to the `$FF` fill byte, the
`$8000` load address and the shape of the output: the assembled bytes, from the
lowest address the source used to the highest. Existing scripts keep working;
the modern conveniences are opt-in.

- [Invocation](#invocation)
- [Assembler flags](#assembler-flags)
- [Output formats](#output-formats)
- [Debug files](#debug-files)
- [Running code](#running-code)
- [Disassembling](#disassembling)
- [One source, one image](#one-source-one-image)
- [Language reference](#language-reference)
- [Examples](#examples)
- [Dialects](#dialects)
  - [Merlin](#merlin)
  - [Where Merlin support ends](#where-merlin-support-ends)
  - [ca65](#ca65)
  - [Where ca65 support ends](#where-ca65-support-ends)
- [Linking cc65 object files](#linking-cc65-object-files)
  - [ld65](#ld65)
  - [cl65](#cl65)
  - [ar65](#ar65)
  - [od65](#od65)

---

## Invocation

```
CassoCli as65 <source> [flags]         assemble as65 syntax
CassoCli merlin <source> [flags]       assemble Merlin syntax
CassoCli ca65 <source> [flags]         assemble ca65 syntax to an object file
CassoCli ld65 <files> [flags]          link cc65 object files and libraries
CassoCli cl65 <files> [flags]          assemble ca65 syntax and link it
CassoCli ar65 <operation> <library> [...]
                                       create and edit cc65 libraries
CassoCli od65 <options> <files>        print the contents of cc65 object files
CassoCli run <binary> [opts]           run a binary
CassoCli run <source> --as65|--merlin|--ca65 [opts]
                                       assemble under the named dialect, then run
CassoCli disasm <binary> [opts]        disassemble a binary to as65, Merlin or ca65 source
CassoCli --help | -?
CassoCli --version
```

**The dialect is named, not guessed.** `CassoCli as65 input.a65 -o out.bin`, the
form before dialect support, no longer works; insert `as65` after the
executable and nothing else changes. An unrecognized first argument used to be
assumed to be an AS65 source file, and a dialect the tool infers is a dialect
nobody stated.

The source file may be given without an extension, in which case `.a65`, `.asm`
and `.s` are tried in that order. Every dialect uses that same list, so a Merlin
source saved as `PROG.S` is found by `merlin PROG`.

Flags accept either prefix: `-o` and `/o` are the same flag, and `--dos-bin` and
`/dos-bin` are the same long option. The prefix you type **first** is the one
remembered, so usage text and diagnostics come back written the way you invoked
the tool even if the rest of the command line mixes the two.

**An argument the grammar does not know is refused, not skipped.** The full
usage is printed, the line naming the argument comes last, and the process
exits 2 without assembling.

Short flags concatenate AS65-style, with a value-taking flag last:

```powershell
CassoCli as65 input.a65 -tlfile        # same as -t -l file
```

---

## Assembler flags

### Output

| Flag | Meaning |
|---|---|
| `-o <file>` | Output file. Default: the input with a `.bin` extension. |
| `--flat` | Write a full 64KB image with the bytes at their origin, padded with the fill byte. |
| `--dos-bin` | Write the assembled bytes behind a 4-byte DOS 3.3 header (load address + length), ready to `BLOAD`. |
| `-s` | Motorola S-record (`.s19`). |
| `-s2` | Intel HEX (`.hex`). |
| `-z` | Fill unused space with `$00`. Default is `$FF`. |

With no format flag the output is **the assembled bytes and nothing around
them**, running from the lowest address the source used to the highest. That is
AS65's behavior, and it has no flag of its own because it is what you get by
asking for nothing.

`--flat` is the one that pads, and it is the shape a ROM burner takes or a
byte-for-byte comparison against a reference image needs.

**The four format flags are mutually exclusive, and naming two is refused.**
`-s --flat` fails, naming both flags, rather than quietly writing one of them:
each flag is valid alone, so nothing in the output would look like a
mistake. The same flag repeated is not a conflict. The output file's extension
(`.s19`, `.hex`) is consulted only when no flag was given at all, so an
explicit flag always beats it.

### CPU target

| Flag | Meaning |
|---|---|
| *(omitted)* | Strict NMOS 6502. **Default.** |
| `-x` | The 65C02: `STZ`, `BRA`, `TSB`/`TRB`, `PHX`/`PHY`/`PLX`/`PLY`, `RMBn`/`SMBn`/`BBRn`/`BBSn`, and the `(zp)` and `(abs,X)` modes. |

Without `-x` a 65C02-only opcode is rejected as invalid rather than
silently assembled, so targeting the wrong CPU is a build error and not a
runtime surprise.

**Casso accepts more than AS65 does here.** AS65 is an assembler "for the 6502
and 65SC02 microprocessors", and `-x` enables that 65SC02 set. Casso's `-x`
enables the **Rockwell R65C02**, which is a superset: everything AS65 accepts,
plus the bit operations `RMBn`, `SMBn`, `BBRn` and `BBSn`, for which a 65SC02
has no opcodes.

The practical consequence runs one way. A source written for the 65SC02
assembles identically under both. A source using the Rockwell bit operations
assembles under Casso and **would not** under AS65, and Casso will not warn
that it has left the 65SC02 behind. The wider set is deliberate: Apple's //c
ROM 4 and the Enhanced //e firmware use those instructions, and the emulator
has to run them.

WDC's `WAI`/`STP` are excluded, not part of the Rockwell devices Apple
shipped, and their opcode slots behave as NOPs.

### Listing and symbols

| Flag | Meaning |
|---|---|
| `-l [<file>]` | Generate a listing. `-l` alone goes to stdout; `-l file` writes to a file. |
| `-c` | Include cycle counts in the listing, in brackets between the bytes and the source text. |
| `-m` | Show macro expansions in the listing. |
| `-p` | Generate a pass 1 listing. |
| `-t` | Print the symbol table to stdout: each symbol with its address in hex and decimal, and a `*` on a redefinable one. |
| `-w [<width>]` | Wrap the listing at `<width>` columns. Default `79`; `-w` alone means `133`; `0` disables wrapping. AS65 documents the range as 60 to 200; Casso does not enforce it. Continuations indent to the source column, so wrapped text lines up under the text rather than under the address and bytes. |
| `-g <file>` | Write a debug file in cc65's debug-info format, version 2: the source lines that produced each byte, and the symbols. See [Debug files](#debug-files). |

#### What `-c` counts

The number is the **base** cost of the instruction: what every execution pays,
with nothing added for a condition the assembler cannot see. Three costs are
therefore excluded, because they depend on run-time state rather than on the
line:

- the extra cycle an indexed read pays when the address crosses a page — and,
  under `-x`, the same cycle for the `abs,X` shifts and rotates,
- the extra cycle a conditional branch pays when it is taken, and another when
  the branch crosses a page, and
- under `-x`, the extra cycle `ADC` and `SBC` pay while the decimal flag is set.

`BRA` is the one exception, listed at three rather than two: it has no
not-taken case, so the taken cycle is part of its base rather than a penalty.

Counts follow the CPU the source is assembled for, and they are the same numbers
the emulator bills when it executes the byte. `-x` selects the 65C02 set, where
two things cost differently from the NMOS part:

- `JMP (abs)` is six cycles rather than five. The page-wrap bug is fixed, at the
  price of a cycle.
- `ASL`, `LSR`, `ROL` and `ROR` in `abs,X` are six rather than seven. The NMOS
  part always spends the seventh; the 65C02 spends it only when the address
  crosses a page, so six is the base and the crossing is a penalty like any
  other. `INC` and `DEC` in `abs,X` are seven on both parts and are unaffected.

### Symbols and diagnostics

| Flag | Meaning |
|---|---|
| `-d <name>[=<value>]` | Define a symbol. Without a value it is defined as `1`. |
| `--warn` | Report warnings. **Default.** |
| `--no-warn` | Suppress warnings. |
| `--fatal-warnings` | Treat warnings as errors. |
| `-v` | Verbose: pass progress, assembly time, and a summary of output name, byte count, start and end address and symbol count. All on stderr, so it never mixes with a listing on stdout. |
| `-q` | Quiet, suppress progress output. |

> The three warning flags are accepted but are not yet listed in `--help`.

### Optimization

| Flag | Meaning |
|---|---|
| `-n` | Disable optimizations. Permanent: an `OPT` later in the source cannot turn them back on. |

Optimization is **on by default**, as it is in AS65, and there is one of them:
under `-x`, a `JMP` to an address the assembler has already seen is emitted as
a two-byte `BRA` when the target is within a branch's reach. The target must
already be defined — a forward reference stays a three-byte `JMP` — and the
displacement must fit in a signed byte, so `JMP` is still what you get across a
long file. Without `-x` there is no `BRA` to emit and nothing changes.

`NOOPT` turns the substitution off from that line on, `OPT` turns it back on,
and `-n` outranks both.

With `-c`, a substituted line reports the branch's timing rather than the
jump's: `BRA` is three cycles, and four when the branch crosses a page
boundary. `JMP` absolute is always three.

**`NOOPT` does not mean "assemble exactly as written."** It turns off the
jump substitution and nothing else. Zero-page selection is not affected: an
operand that resolves to `$00`–`$FF` still assembles to the two-byte zero-page
form, so `lda $0030` emits `A5 30` whether or not `NOOPT` is in force. AS65
behaves the same way — its manual lists zero-page substitution as an
optimization, but its `NOOPT` does not disable it either. Neither assembler
offers a way to force the absolute form.

**One deliberate divergence from AS65.** Under `NOOPT`, a forward reference to
a zero-page value makes AS65 emit a corrupt object: it sizes the instructions
as absolute in pass 1, emits the zero-page forms in pass 2, and writes the
original 7-byte span, leaving two stale bytes on the end. Its own listing shows
five bytes of code while it reports "Total size 7 bytes". Casso keeps the
absolute form, which is self-consistent and runs. This is the only case where
matching AS65 byte-for-byte would mean reproducing a defect.

### Accepted but not yet implemented

Both are parsed and then read by no code, so passing them changes nothing.
They exist so an AS65 invocation is not refused outright. Tracked by
[#118](https://github.com/relmer/Casso/issues/118).

| Flag | AS65 behavior | Casso today |
|---|---|---|
| `-i` | Ignore case in **opcodes**, so `adc` and `ADC` are the same instruction. Labels stay case-sensitive. | Accepted, ignored: and it has nothing left to switch on, because opcodes are matched case-insensitively either way. That is now a deliberate rule rather than a coincidence; see [Case](#case). |
| `-h <lines>` | Listing page height; `0` disables pagination. | Accepted, ignored. The listing is not paginated at all. |

---

## Output formats

| Format | Flag | What is written |
|---|---|---|
| Assembled span | *(default)* | Only the bytes the source assembled, with no address. |
| Full image | `--flat` | 64KB, the bytes at their origin, padded with the fill byte. The only format that pads. |
| DOS 3.3 binary | `--dos-bin` | Load address (2 bytes, little-endian), length (2 bytes), then the span. `BLOAD`-ready. |
| S-record | `-s` | Only the assembled span, as Motorola S1 records that each carry their address. |
| Intel HEX | `-s2` | Only the assembled span, as Intel HEX records that each carry their address. |

Put another way: `--flat` answers "what is in memory", and the other four
answer "what was assembled". Three of those four know where it goes (the DOS
header, the S-record address field, the HEX address field) and the default is
the one that does not.

---

## Debug files

`-g` writes cc65's debug-info format, version 2: the format cc65's linker
writes, so a tool that reads one reads the other. `as65` and `merlin` write it with
`-g`. For ca65 source, `-g` adds the same information to the object file, and
`ld65` and `cl65` write the debug file with `--dbgfile`. The rest of this section
is about the files `as65` and `merlin` write.

- **Files.** One `file` record per source file assembled, top-level input
  first. `name` is the path from the debug file's folder, with `/` separators.
  `size` is the byte count and `mtime` the last-write time. Casso adds `sha1`:
  the SHA-1 of the file's text with every line ending made `\n`, which is how
  the debugger tells that a file on disk is the one that was assembled. cc65's
  own reader skips the key.
- **Segments and spans.** One segment per output, placed at its lowest
  address. Each run of bytes a line produced is a span, relative to its
  segment.
- **Lines.** Every source line that produced bytes is a `line` record over
  their spans. A macro expansion's bytes belong to the invocation line and to
  each body line down to the one that assembled them. The body lines carry
  `type=2` and their nesting depth as `count`, so a debugger can show the
  invocation and still step into the body.
- **Symbols.** Labels are `lab` and carry their segment; equates are `equ`.
  Local labels and the labels a macro expansion made are in a scope of their
  own. The symbols the assembler predefines so `IFDEF` has an answer are left
  out.

The debugger's `SYM LOAD` still reads the earlier `NAME=$ADDR` symbol files.

---

## Running code

`run` takes either a binary or a source file. Given source, it assembles first
and runs the result, no intermediate file.

**`run` names its assembler, and a source must name one.** `--as65`, `--merlin`,
or `--ca65` decides which dialect reads a source. There is no default: which
assembler reads a file decides what the file means, so a source given with
none of them is refused rather than assembled under a guess, exactly as the
bare `CassoCli input.a65` form was. A binary is unaffected — it needs no
assembler, so there is nothing to name.

After the dialect, that assembler's own switches are accepted for the ones that
change what is assembled. The rest describe a file `run` never writes.

| Option | Meaning |
|---|---|
| `--as65` | Assemble the source as AS65. Takes `-x` and `-d` as well. |
| `--merlin` | Assemble the source as Merlin. Takes `-d` as well. Merlin selects its CPU in the source, with `XC`. |
| `--ca65` | Assemble the source as ca65 and link it, as [`cl65`](#cl65) does. Takes `-d`, `-t <target>`, and `-C <file>` as well, and `--load` sets the start address. ca65 selects its CPU in the source, with `.setcpu`. |
| `-x` | The 65C02, as in AS65 mode. `--as65` only. |
| `-d <name>[=<value>]` | Define a symbol, as in the assembler's own mode. |
| `--load <addr>` | Load address. Default `$8000`, or the linker configuration's address for ca65 source: `$0803` with the default one. |
| `--exec <addr>` | Where execution starts. Defaults to the load address. |
| `--reset-vector` | Take the entry point from the reset vector at `$FFFC`/`$FFFD`. |
| `--stop <addr>` | Stop when the program counter reaches this address. |
| `--max-cycles <n>` | Stop after this many cycles. |
| `-v` | Verbose: what was assembled or loaded, the entry point, the stop reason, the cycle count, and the final register file. On stderr. |

Addresses accept `$8000` or `0x8000`.

---

## Disassembling

`disasm` turns a 6502 binary into source that `as65`, `merlin` or `cl65` builds
to the same bytes:

```
CassoCli disk get mydisk.dsk PROG --out prog.bin
CassoCli disasm prog.bin --org 6000 --out prog.a65
CassoCli as65 prog.a65 -o prog2.bin
```

Code is followed from the first byte through branches, jumps and calls. Every
byte that isn't code is a `.byte`, or a `DFB` in Merlin source. Before writing
the source, `disasm` builds it and compares the result to the input, and writes nothing if they
differ.

| Option | Meaning |
|---|---|
| `--org <addr>` | The address the file loads at. Not needed for a file with a DOS 3.3 header, whose address is used and whose header is left out of the source. With `--org`, the whole file is the program. |
| `--out <file>` | Write the source to a file instead of standard output. |
| `--as65` | Write as65 source. This is the default. |
| `--merlin` | Write Merlin source. |
| `--ca65` | Write ca65 source. |
| `-x` | Disassemble 65C02 code. Assemble as65 source with `as65 -x`. Merlin source selects the 65C02 with `XC`, and ca65 source with `.setcpu`. |
| `--entry <addr>` | Another address where code starts. Can be repeated. |
| `--data <first>-<last>` | Addresses that are data, both ends included. Can be repeated. |
| `--label <name>=<addr>` | The label for an address. It is an equate for an address outside the program. Can be repeated. |
| `--trace <file>` | A CPU trace file from Casso. The instructions in it are code. |

Addresses are hexadecimal, with or without a leading `$`.

**Jumps it can't follow are listed.** The destination of `JMP ($03F2)` is in
memory, and an `RTS` after a `PHA` goes to an address the program pushed. Each
one is listed at the top of the source and on stderr, and the table it uses is
data:

```
; Jumps not followed:
;   $600A  RTS to an address the program pushed
```

Add the destinations with `--entry`, or get them from a trace: start Casso with
`--trace`, run the program, choose **Debug > Save CPU trace**, and pass the file
it writes to the desktop with `--trace`. The list then includes the addresses
each jump went to.

**In as65 and Merlin source, undocumented opcodes are data with the instruction
in a comment**, since neither assembler has mnemonics for them:

```
        .byte $A7,$12                         ; LAX $12 (undocumented)
```

So is a documented instruction that the assembler would assemble to different
bytes, such as `LDA $0012` with a two-byte address, which it shortens to `LDA $12`.

With `--merlin`, the same program is written the way Merlin source is, with each
label at the start of its instruction's line:

```
COUT     =     $FDED

         ORG   $6000

START    LDA   #$C1
         JSR   COUT
         RTS
```

With `--ca65`, the source builds with `cl65`, or with `ca65` and `ld65`, here or
in cc65. Undocumented opcodes are instructions with ca65's mnemonics, and
`.setcpu` selects the processor that has them. An opcode that ca65 has no
instruction for, such as `$EB`, is a `.byte`. An absolute operand in zero page
has the `a:` prefix, so it stays two bytes:

```
        .setcpu "6502X"

        .org  $6000

        LAX   $12
        LDA   a:$0012
        RTS
```

The second line of the source has the command that builds it. The `.org` sets
the addresses, so a start address isn't needed. A program larger than cl65's
default configuration has room for needs the longer command that is given there.

The exit code is 0 when the source was written and 2 when it wasn't.

---

## One source, one image

**An AS65 or Merlin source assembles into a single absolutely located image.
Casso has a linker for ca65 source only. See
[Linking cc65 object files](#linking-cc65-object-files).**

A source may pull in others (`include` under AS65, `PUT`/`USE` under Merlin)
but that is textual inclusion: the result is still one assembly producing one
image. What is absent is separate compilation: assembling several files
independently and resolving references between them afterward. That is why
Merlin's `REL`, `ENT` and `EXT` are refused, and why AS65's own relocatable
output has no equivalent here.

One assembly *does* produce several outputs, which is what Merlin's `SAV` and a
second `DSK` do. That is not separate compilation: the outputs come from one
source read once, and nothing resolves a reference from one of them into
another.

If your project needs either, please open an issue at
[github.com/relmer/Casso/issues](https://github.com/relmer/Casso/issues);
a linker for Merlin is tracked as [#112](https://github.com/relmer/Casso/issues/112) and
would benefit from a concrete case to be designed against.

---

## Building into a disk Casso already has open

A build loop that ends in a running emulator is one command:

```
CassoCli as65 prog.a65 --disk work.dsk --as PROG --type B --on-change reload
```

The same flag is on `disk put`, for a file the assembler did not produce:

```
CassoCli disk put work.dsk prog.bin --as PROG --type B --load $6000 --on-change reload
```

**There is no `--load` on the assembler**, and that is the point rather than an
omission: the address comes from the origin the source declared, so the two
cannot disagree.

Casso detects the change on its own, whichever tool wrote it. `--on-change`
specifies what happens next:

| | |
|---|---|
| `reload` | Insert the modified disk; leave the machine running |
| `reboot` | Insert the modified disk and reboot the machine |
| *(omitted)* | Casso prompts you |

Stating it when no emulator is running is not an error, so a build script does
not need to know whether you have Casso open.

**A pick-up is a disk swap, and swapping a disk under a running program cannot
be made safe.** The Apple keeps the disk's directory in its own memory, where
nothing on the host can see or correct it, so a program that was running before
the swap may not see the new disk correctly. Casso says so, and the reboot is on
the toolbar. `restart` is the answer that removes the question.

---

## Language reference

| Feature | Syntax |
|---|---|
| Mnemonics | All 56 standard, plus the 65C02 set under `-x` |
| Addressing modes | `#$42`, `$30`, `$30,X`, `$1234`, `$1234,X`, `($20,X)`, `($20),Y`, `A` |
| Rockwell bit ops | `RMB 0,$30` operand form, or the suffixed `RMB0 $30` / `BBR3 $30,target` form |
| Labels | `loop: DEX` … `BNE loop` |
| Constants | `value = $42`, `carry equ %00000001`, chains and forward references resolve |
| Origin and data | `.org $8000`, `.byte $FF`, `.word $1234`, `.text "hello"` |
| Sections | `code`, `data`, `bss` |
| Conditionals | `if` / `ifdef` / `ifndef` / `else` / `endif` |
| Macros | `name macro` … `endm`, with arguments and `\` line continuation |
| Includes | `include "file.a65"` |
| Comments | `; whole line`, or trailing: `LDA #$42 ; inline` |
| Numbers | `$FF` hex, `%10101010` binary, `255` decimal |
| Expressions | `+ - * / % & \| ^ ~ << >>`, `<label` low byte, `>label` high byte, `*` current PC |
| Listing control | `.page` is accepted and acts at listing time |
| Optimization control | `OPT` and `NOOPT` switch the `JMP`-to-`BRA` substitution on and off; see [Optimization](#optimization) |
| Case | Mnemonics, directives and instruction aliases are matched case-insensitively in **both** dialects; **labels are case-sensitive**. The asymmetry is deliberate: period sources write instructions in either case, but folding label case would silently merge `foo` and `FOO` into one symbol. A label written `lda` stays legal, and is warned about rather than refused. |

---

## Examples

Assemble to the default, the assembled bytes on their own:

```powershell
CassoCli as65 input.a65 -o output.bin
```

Listing to a file, with a symbol table and cycle counts:

```powershell
CassoCli as65 input.a65 -o output.bin -l listing.txt -t -c
```

A `BLOAD`-ready DOS 3.3 binary, or just the assembled bytes:

```powershell
CassoCli as65 input.a65 --dos-bin -o HELLO.BIN
CassoCli as65 input.a65           -o payload.bin
```

S-record or Intel HEX:

```powershell
CassoCli as65 input.a65 -s  -o output.s19
CassoCli as65 input.a65 -s2 -o output.hex
```

Pre-define a symbol, and make warnings fatal:

```powershell
CassoCli as65 input.a65 -d DEBUG=1 --fatal-warnings -o output.bin
```

65C02 source, CMOS opcodes are rejected without the flag:

```powershell
CassoCli as65 input.a65c -x -o output.bin
```

Assemble and run in one step, stopping at a known address:

```powershell
CassoCli run input.a65 --as65 --stop $8010
```

Run a pre-assembled binary at a chosen address, bounded by a cycle budget:

```powershell
CassoCli run output.bin --load $8000 --max-cycles 100000
```

Take the entry point from the reset vector, as a ROM image would:

```powershell
CassoCli run rom.bin --reset-vector
```

---

## Dialects

The assembler reads **three** source dialects: `as65`, `merlin`, and `ca65`. The
first word of the command selects one. Everything above is about as65, and this
section is about the other two.

### Merlin

```
CassoCli merlin <source> [flags]
```

| Flag | Meaning |
|---|---|
| `-o <file>` | Rename output file. Default: `<source>.bin`, unless the source names one itself. |
| `-l` | Generate a listing beside each object, named after it. Takes no filename. |
| `-g` | Write a debug file with the `.dbg` extension for each object, named after it. See [Debug files](#debug-files). |
| `-d <symbol>[=<value>]` | Define a symbol the source expects. Without a value it is defined as `1`. |
| `-v` | Verbose: an assembly summary on stderr. |
| `--dos-bin` | Write the bytes behind a 4-byte DOS 3.3 header (origin + length), ready to `BLOAD`. |
| `--flat` | Write a full 64KB image with the bytes at their origin, padded with `$FF`. |

**The default output is the assembled bytes and nothing around them**, which is
what `as65` writes by default too. A Merlin source names its own origin, and
Merlin's
origin directive *relocates* rather than seeks, so one contiguous object can
carry sections destined for several addresses; padding it out to an
address-indexed image would scatter them.

`--dos-bin` is the one worth reaching for. The header carries the **origin**,
and the default output throws it away, so wrapping the bytes by hand afterward
means already knowing an address that usually comes from an `ORG` line rather
than from your command line. There is no `-z`: `--flat` always pads with `$FF`,
and neither of the other two formats pads at all.

**There is no CPU switch.** Merlin selects its processor in the source, with
`XC`, so `-x` is refused by name here rather than ignored. A switch accepted
here would assemble source the real assembler rejects.

### The line model

Fields, not columns. Runs of spaces or tabs separate the label, opcode, operand
and comment fields, and the only significant column is the first: a line
beginning with whitespace has no label. Tabs are never expanded, tab stops
affect display and nothing else, and the tidy columns in a Merlin listing are
the editor's doing.

A `*` in column 1 is a whole-line comment. So is a `;` in column 1, which is not
a separate rule: with no label present, column 1 is the first field boundary.

A semicolon is **not** a comment introducer anywhere else. Inside the operand it
is data, and it is how Merlin separates macro arguments, `ADD SUMSTR;DEFLEN;PL`
passes three.

### Directives

| Directive | What it does |
|---|---|
| `ASC` `DCI` `INV` `FLS` `STR` `REV` | String data in six encodings. The delimiter is **any** character, taken from the text itself, and it selects high or low ASCII. A trailing hexadecimal run after the closing delimiter is part of the operand. |
| `DFB` `DB` | Bytes |
| `DA` `DW` | Words, low byte first |
| `DDB` | Words, **high** byte first |
| `HEX` | Raw hexadecimal digit pairs |
| `DS` | Reserve space |
| `ORG` | Origin. It **relocates**: output stays one contiguous stream and only the program counter moves. With no operand it resyncs the program counter to where output has actually reached. |
| `DSK` | Names the output. A name supplied with `-o` or `--as` beats it. **A second one closes the file the first opened and begins another**, so a source carrying two produces two files with no `SAV` anywhere. The name stays in effect until another replaces it. |
| `TYP` | Sets the filesystem type the output takes, as a ProDOS type byte. The accepted set is Merlin's own, from its manual: `$00` no type, `$06` binary, `$F0`–`$F7` command and user-defined, and `$FF` system. `$04` text and `$FC` Applesoft are accepted besides, which Merlin lists in neither direction; anything else is refused naming the byte, as Merlin's `ILLEGAL FILE TYPE` does. On DOS 3.3 only `$04`, `$06` and `$FC` have counterparts and the rest are refused by name, because DOS 3.3 has five types and none of them means a system program, a command file, or no type at all. `--type` beats it. **`TYP` is ProDOS-only in real Merlin** — Merlin Pro 2.23 under DOS 3.3 answers `Bad opcode` to it — so writing a typed output onto a DOS 3.3 volume is this tool going beyond the period assembler rather than matching it. |
| `SAV` | Writes the span accumulated since the previous save and continues, so one source produces several files. **The accumulation is emptied**, so no byte appears in two outputs, and each output records the address its own first byte assembles to. A name is required. |
| `END` | End of assembly |
| `PUT` `USE` | Include another file. The operand is a short name; Merlin prepends `T.` to reach the file on disk. |
| `DO` `ELSE` `FIN` | Conditional assembly |
| `MAC` `<<<` `EOM` | Macro definition and its terminators |
| `LUP` `--^` | Repeat block and its terminator |
| `DUM` `DEND` | Dummy section: assigns addresses, emits nothing |
| `ERR` | Assembly-time assertion. `ERR expr` fails when the expression is non-zero; `ERR \expr` fails when the assembly has grown past `expr`. |
| `VAR` | Binds the positional parameters `]1`..`]9` with no macro call, so a fragment pulled in with `PUT` can be parameterized. Values are separated by `;`, the same character macro arguments use. |
| `KBD` | Binds the symbol in the label field to an answer supplied from outside. See below. |
| `PAG` `TR` `EXP` `AST` | Listing control; no object byte changes |
| `XC` | Selects the 65C02 (first occurrence only, see above) |

#### One source, several outputs

`SAV` and a second `DSK` both cut a source into more than one file, and
everything the assembly writes follows the cut. Each object gets its own
listing, named after it: `SAV LOADER` produces `LOADER` and `LOADER.lst`.

The equates and macro definitions above the first output are repeated into every
listing rather than left in the first, because a listing a reader opens on its
own has to resolve the names its code refers to.

That is why `-l` takes no filename under Merlin. One name cannot serve several
listings, and the objects already supply the names. `as65 -l` is unchanged: it
keeps its filename and its standard-output default, and an as65 source has no
directive that could produce a second output.

`-g` follows the same rule, for a sharper reason. A debug file is indexed by
address, so one file describing two outputs that both begin at `$0300` has
entries that collide and a symbol that wins silently. `SAV LOADER` produces
`LOADER`, `LOADER.lst` and `LOADER.dbg`, each carrying the lines and symbols
of the span it belongs to.

The file is in cc65's debug-info format, version 2, described under
[Debug files](#debug-files).

The three symbols the assembler predefines so `IFDEF` has an answer --
`ERRORS`, `__65SC02__` and `__6502X__` -- are left out. All three sit at
`$0000`, and they belong to the assembler rather than to the source.

### Symbols and expressions

- **Local labels.** A leading `:` scopes a label to the global label above it, so
  the same short name may be reused throughout a file.
- **Variable symbols.** `]NAME` is a reassignable symbol; `]NAME = expr` assigns
  it, and it may also stand as a label, taking the program counter, as many
  times as the source likes. Each reference resolves against the assignment most
  recently above it.
- **Positional parameters.** `]1` through `]9` are macro arguments inside a
  macro body, and are bound by `VAR` outside one.
- **`?` is legal inside a symbol name.**
- **No operator precedence.** Expressions fold strictly left to right, and
  parentheses are the only grouping.
- **Unsigned 16-bit arithmetic**, operands and intermediates alike.
- `!` is exclusive-or and `.` is inclusive-or.
- `"A"` is a high-ASCII character constant; `'A'` is the plain character.
- The byte selector written straight after `#` picks a byte out of the **whole**
  expression: `LDA #>HERE-1` takes the high byte of `HERE-1`.

### Instructions

- `BLT` and `BGE` are Merlin's names for `BCC` and `BCS`.
- A shift or rotate is written with no operand at all for accumulator mode.
- The default origin is `$8000` when the source names none.

### Macros

Invoked by bare name, or explicitly with `>>>`. Arguments are separated by `;`.
Every label a macro body defines is made unique per expansion, with no
declaration to say so, Merlin's own sources expand one macro three times, each
redefining a bare label.

A parameter the body refers to with no argument to fill it is an **error**. It
is not substituted with nothing: the commonest cause is a call punctuated for
another assembler, which arrives as one argument however many were meant, and
silently assembling that would produce a different program.

### `KBD`, and how `-d` answers it

`KBD` stops a Merlin assembly and asks the operator for a value. A batch
assembler has nobody to ask, so in Casso the answer arrives **before** the
assembly rather than during it.

```
SAVOBJ KBD Save object code? (1=yes, 0=no)
```

The **label field** names the symbol; the rest of the line is the prompt. When
pass 2 reaches that line, Casso looks the name up among the symbols `-d`
defined:

- **Answered**: the symbol is defined there and then, as an ordinary
  immutable equate, so every `DO SAVOBJ` below it sees the value. `-d SAVOBJ=0`
  gives zero; a bare `-d SAVOBJ` gives 1.
- **Unanswered**: an error naming the symbol *and quoting the source's own
  prompt*, so the question is legible without opening the file:
  `No answer supplied for SAVOBJ (Save object code? (1=yes, 0=no)); define it
  on the command line, for example -d SAVOBJ=0`.

**An unanswered `KBD` is an error rather than a zero.** Both easier options are
wrong: blocking on a prompt hangs an unattended build, and defaulting quietly
assembles a program nobody asked for, since these symbols gate whole sections.

`CLOCK.S` is the case that proves it, one source, two objects Merlin shipped,
chosen entirely by the answers:

```powershell
CassoCli merlin CLOCK.S -d SAVOBJ=0 -d VERSION=24 --dos-bin -o CLOCK.24
CassoCli merlin CLOCK.S -d SAVOBJ=0 -d VERSION=12 --dos-bin -o CLOCK.12
```

### Where Merlin support ends

Four constructs are recognized and refused individually, so a refusal identifies
the construct and points at the issue tracking it, where an unknown-directive
error would read as "Merlin support is broken". Crossing the boundary stops the
assembly before pass 2 and exits 2. The why and the way forward are in the table
below rather than in the diagnostic.

| Construct | What it is | Why it is refused | Widens with |
|---|---|---|---|
| `REL` | Relocatable-mode assembly | Produces a relocatable module for a linker to place; Casso emits one absolutely located image | A relocating linker ([#112](https://github.com/relmer/Casso/issues/112)) |
| `ENT` | An entry symbol declaration | Publishes a symbol for a linker to resolve from another module | A relocating linker ([#112](https://github.com/relmer/Casso/issues/112)) |
| `EXT` | An external symbol declaration | The symbol is defined in another module, which would require linker support | A relocating linker ([#112](https://github.com/relmer/Casso/issues/112)) |
| `XC` (second one) | A second CPU-selection directive | One selects the 65C02; a second selects the 65802/65816, which Casso does not emulate | A 65802/65816 core |

Four things about that list are worth reading twice.

- **`XC` is cumulative, not forbidden.** The *first* occurrence is carried out
  and selects the 65C02, which Casso emulates. Only a second is refused.
- **A relocatable module that imports nothing has a way forward**, and the
  refusal states it in full: remove `REL`, drop the `ENT` declarations, and give
  the source an origin with `ORG`. A module carrying even one `EXT` does *not*,
  it references a definition living in another file, and no edit to this one
  supplies it. That advice is a property of the whole module, so one `EXT`
  anywhere removes it from every refusal in the file.
- **Every offender is reported, not the first.** Deciding whether to port a file
  needs the size of the gap, and stopping at the first refusal turns one answer
  into as many assembly runs as there are constructs.
- **It was six, and `TYP` and `SAV` left.** The file-type directive set a
  filesystem type with no filesystem to set it on; the assembler writes onto a
  volume now, so the type has somewhere to land. The save-object directive was
  waiting on a decision about multi-output assembly rather than on a capability,
  and that decision was made: it writes the span accumulated since the previous
  save and continues. Both are documented with the other supported directives
  above.

The four constructs and the issues they point at come from one table in
`CassoCore/MerlinSubsetBoundary.cpp`, which is what the refusals are composed
from. The why and widens-with columns above are maintained here, so a row added
to that table needs a row added here as well.

### Case

**Directives, mnemonics and the alternate branch names are taken in any case.**
`LDA`, `lda` and `Lda` are one instruction, and they emit the same byte.

Real Merlin ran on hardware with no lower case, so no vendor source can settle
this and the corpus never will. Casso is deliberately wider here: a dialect that
accepts more than the original cannot reject a source the original would have
assembled, and Merlin source written in a Windows editor arrives lower-case.

**Symbols are a different question and stay case-sensitive.** A label written
`lda` is legal, period sources do it, and is accepted with a warning that it
resembles an instruction, rather than being refused.

### Strictness

There is no lenient superset. A source is read under the dialect its invocation
names and no other, so an `as65` construct in a Merlin file is rejected, and
the diagnostic says which dialect defines it, rather than reporting an unknown
instruction.

The commonest first mistake has its own message: a Merlin label must begin in
column 1, and one written indented is read as the opcode field with the
instruction beside it as its operand. Casso says so instead of reporting that
the label is not an instruction.

### Deliberate divergences and unverified corners

Casso's Merlin support was built against vendor source and the object files
Merlin itself produced from it, so most of the above is settled by bytes. These
are the places where it is not, recorded so they are not mistaken for verified
behavior.

- **`INV`, `FLS` and `STR` follow documentation, not bytes.** `INV` appears once
  in the vendor corpus, in a file shipping no object; `FLS` and `STR` appear
  nowhere.
- **`DDB` appears nowhere in the corpus.** It is implemented because absence
  from one vendor's source is not absence from the language.
- **`ERR \expr`'s boundary may be exclusive or inclusive.** Merlin documents the
  check as firing when the address *exceeds* the ceiling; no vendor use lands on
  its own limit, so the corpus cannot tell `>` from `>=`.
- **The explicit `>>>` macro invocation is unverified.** The vendor library
  invokes every macro by bare name.
- **`VAR` binds values, not text.** A parameter pasted into a longer identifier
, which textual substitution inside a macro body would splice, resolves here
  as one symbol instead. No vendor line does it, so the corpus cannot say which
  reading Merlin takes outside a macro.
- **The inclusive-or character is also the local-label scope joiner.** The
  expression tokenizer reads an identifier greedily, so `LABEL.OTHER` lexes as
  one symbol where Merlin would read an operation. Every use on the vendor disk
  follows a digit, where no identifier is being scanned, so the corpus cannot
  force the other reading; a source that needs it would.

### How the subset is verified

Correctness is measured against Glen Bredon's own assembler: six objects shipped
on the Merlin Pro 2.23 disk in 1984, reproduced byte for byte from their vendor
sources. `scripts/RunMerlinOracles.ps1` runs that check through the executable.

### ca65

```
CassoCli ca65 <source> [flags]
```

ca65 is the assembler of the [cc65](https://cc65.github.io/) tools. Casso
assembles one ca65 source file, with its includes, to an object file in cc65's
format. [`ld65`](#ld65) links object files into a program, and [`cl65`](#cl65)
assembles and links in one step. Casso's commands and cc65's can be mixed in one
build, because their object files and libraries have the same format.

The options match `ca65`: the same letters and the same long options. Each
argument is one option. A value follows its flag, attached or in the next
argument: `-DDEBUG=1` and `-D DEBUG=1` are the same.

| Flag | Long option | Meaning |
|---|---|---|
| `-o <file>` | | Output file. Default: `<source>.o`. |
| `-D <name>[=<value>]` | | Define a symbol. Without a value it is `1`. |
| `-I <folder>` | `--include-dir` | Add a folder to search for included files. Repeat it for more folders. |
| | `--bin-include-dir <folder>` | Add a folder to search for `.incbin` files. |
| `-l <file>` | `--listing` | Write a listing to the file. |
| `-g` | `--debug-info` | Add debug info to the object file. |
| `-t <target>` | `--target` | Set the target system: `none`, `apple2`, or `apple2enh`. `apple2enh` selects the 65C02. |
| | `--cpu <cpu>` | Set the processor: `6502`, `6502X`, `65SC02`, or `65C02`. `6502X` adds the undocumented opcodes of the NMOS 6502. `.setcpu` in the source does the same. |
| | `--feature <name>` | Turn on a feature, as `.feature` does. |
| `-i` | `--ignore-case` | Ignore the case of symbols. |
| `-U` | `--auto-import` | Mark unresolved symbols as imports. |
| | `--merge-scopes` | Allow a `.scope` to be opened again. |
| | `--warnings-as-errors` | Treat warnings as errors. |
| | `--create-dep <file>`, `--create-full-dep <file>` | Write the object file's source files to a file, for `make`. |
| `-v` | `--verbose` | Verbose: an assembly summary on stderr. |
| `-h` | `--help` | Show the help. |
| `-V` | `--version` | Print the version. |

These options change the listing, the warnings and the checks, as in `ca65`:

| Option | Long form | Meaning |
|---|---|---|
| `-S` | `--segment-list` | Add segments and offsets to the listing. |
| `-x` | `--expand-macros` | List the macro lines that produce bytes. Use it twice to list every line. |
| | `--list-bytes <count>` | List at most this many bytes for a line: 4 to 255, or 0 for all. Default: 12. |
| | `--pagelength <lines>` | Start a new page in the listing after this many lines: 32 to 127, or -1 for one page. |
| `-W <level>` | | Set the warning level: 0 for the important ones only, 1 (the default), or 2 for all. |
| | `--warn-align-waste` | Warn about the bytes `.align` adds. |
| | `--relax-checks` | Allow an address that may not fit its operand, a branch to another file or segment, and a `JMP` pointer that crosses a page. |
| | `--color <mode>` | Color the messages: `on`, `off`, or `auto`. The default is `auto`, which is on only in a terminal. |

A warning in a macro is reported for each use of the macro, at the line of the
use. A `note:` line after it has the line in the macro.

These `ca65` options are accepted and have no effect, so a build script that
has them works: `-s` (`--smart`), `-mm near` (`--memory-model`),
`--large-alignment`, `--no-utf8`, and `-d` (`--debug`). A target other than the
three in the table is an error.

An `.include` file is searched for in the folder of the file that includes it,
then in the folders of the files that include that one, and then in the folders
of `-I`. An `.incbin` file is searched for in the current folder first.

#### What assembles

- Labels, cheap locals (`@name`), unnamed labels (`:`, `:+`, `:-`), and
  constants with `=`, `:=`, and `.set`.
- `.proc`, `.scope`, `.struct`, `.union`, `.enum`, and `::` paths.
- `.macro`, `.define`, `.repeat`, `.local`, `.exitmacro`, and the token
  functions such as `.match` and `.sprintf`.
- Every `.if` form, `.assert`, `.error`, `.warning`, and `.out`.
- `.byte`, `.word`, `.addr`, `.dbyt`, `.dword`, `.faraddr`, `.asciiz`, `.res`,
  `.align`, `.incbin`, and `.charmap`.
- `.feature`, and the `generic`, `longbranch`, `apple2`, `module`, and `cpu`
  packages of `.macpack`.
- `.import`, `.export`, `.global`, `.forceimport`, and their zeropage forms.
- `.segment`, with any segment title.
- `.constructor`, `.destructor`, `.interruptor`, and `.condes`.

#### Segments

The linker configuration sets the order and the addresses of the segments. In
the object file, every segment starts at `$0000`.

`.org` changes the addresses of the code after it. It doesn't add padding or
move the code in the program, the same as in `ca65`.

### Where ca65 support ends

Each of these gets an error, and one run reports all of them.

| Construct | What it is | What to do |
|---|---|---|
| `.setcpu "65816"` | A processor other than the 6502, 6502X, 65SC02, and 65C02 | |
| `.a8`, `.a16`, `.i8`, `.i16` | A 65816 register width | |
| `.macpack cbm` | A macro package other than `generic`, `longbranch`, `apple2`, `module`, and `cpu` | Include a file that defines the macros |

The errors come from the table in `CassoCore/Ca65SubsetBoundary.cpp`. A row
added there needs a row here.

### How the ca65 subset is verified

The unit tests compare with bytes from real `ca65` and `ld65`. Two scripts build
with both sets of tools and compare the programs. They need an installed cc65.

- `scripts/RunCa65Oracles.ps1` builds a folder of sources, each one a program.
- `scripts/RunCc65Oracles.ps1` builds programs of several files and libraries,
  with each mix of cc65's `ca65` and `ld65` and Casso's.

`scripts/BuildCa65Samples.ps1` builds larger programs from public ca65 projects and
puts them on bootable disks. See [ca65-samples.md](ca65-samples.md).

---

## Linking cc65 object files

[cc65](https://github.com/cc65/cc65) is the reference for the object file,
library, linker configuration, and debug file formats.

### ld65

```
CassoCli ld65 <files> [flags]
```

The files are object files and cc65 libraries, in the order they are linked. A
module of a library is linked only when a file before the library uses one of
its symbols, so libraries are last. Put `-(` and `-)` around libraries that use
each other's symbols.

| Flag | Long option | Meaning |
|---|---|---|
| `-o <file>` | | Output file. Default: `a.out`. |
| `-t <target>` | `--target` | Use the target's configuration: `none`, `apple2`, or `apple2enh`. |
| `-C <file>` | `--config` | Use this linker configuration. |
| `-S <address>` | `--start-addr` | Set the start address, in place of the configuration's default. |
| `-D <symbol>=<value>` | `--define` | Define a symbol. |
| `-u <symbol>` | `--force-import` | Import a symbol, so it must be defined. |
| `-m <file>` | `--mapfile` | Write a map of the modules, segments, and symbols. |
| `-vm` | | Include empty segments and unused symbols in the map. |
| `-Ln <file>` | | Write a label file for the VICE emulator. |
| | `--dbgfile <file>` | Write a debug file. Assemble with `-g` to include source lines and symbols. See [Debug files](#debug-files). |
| `-L <folder>` | `--lib-path` | Add a folder to search for libraries. |
| | `--obj-path <folder>` | Add a folder to search for object files. |
| | `--cfg-path <folder>` | Add a folder to search for linker configurations. |
| | `--lib <file>`, `--obj <file>` | Link this library or object file. |
| `-(`, `-)` | `--start-group`, `--end-group` | Start and end a group of libraries that use each other's symbols. |
| | `--allow-multiple-definition` | Use the first definition of a symbol that is defined more than once. |
| | `--large-alignment` | Do not warn about a segment with a large alignment. |
| | `--warn-align-waste` | Warn about the bytes added to align a module's part of a segment. |
| | `--warnings-as-errors` | Treat warnings as errors. No file is written when there is a warning. |
| | `--color <mode>` | Color the messages: `on`, `off`, or `auto`. The default is `auto`, which is on only in a terminal. |
| `-v` | | Verbose: a link summary on stderr. |
| `-h` | `--help` | Print the help. |
| `-V` | `--version` | Print the version. |

These `ld65` options are accepted and have no effect: `--module-id` and
`--no-utf8`.

These options are Casso's:

| Option | Meaning |
|---|---|
| `--dos-bin` | Write the bytes behind a 4-byte DOS 3.3 header (load address + length), ready to `BLOAD`. |
| `--flat` | Write a full 64KB image with the program at its load address, padded with `$FF`. |
| `--disk`, `--as`, `--type`, `--startup`, `--on-change` | Write the program into a disk image, as for the assemblers. |

#### Configurations

A linker configuration sets the memory areas and the segments in them. `-C`
takes a file, which can be one of cc65's, or one of these built-in ones:

| Configuration | For |
|---|---|
| `none.cfg` | No target machine |
| `apple2.cfg` | A program with cc65's startup code |
| `apple2-asm.cfg` | An assembly program, with no startup code |
| `apple2-hgr.cfg` | A program around the first hi-res page |
| `apple2-overlay.cfg` | A program with up to nine overlays, each in a file |
| `apple2-system.cfg` | A ProDOS system program |

Each `apple2` configuration has an `apple2enh` one too, such as
`apple2enh-asm.cfg`.

A configuration that writes the `o65` or `atari` format is an error. Casso
writes only the `bin` format.

#### Search folders

A file is searched for in the current folder, then in the folders of the
options, then in the folders of these environment variables:

| Variable | Folder |
|---|---|
| `CA65_INC` | Included files, for `ca65` and `cl65` |
| `LD65_CFG` | Linker configurations |
| `LD65_LIB` | Libraries |
| `LD65_OBJ` | Object files |
| `CC65_HOME` | A cc65 installation, with its `asminc`, `cfg`, and `lib` folders |

Casso does not include cc65's libraries. They are in the `lib` folder of a cc65
installation.

### cl65

```
CassoCli cl65 <files> [flags]
```

The files are ca65 sources (`.s`, `.asm`, or `.a65`), object files (`.o` or
`.obj`), and libraries (`.a` or `.lib`), in the order they are linked. A C
source is an error, because Casso has no C compiler.

The default is an assembly program for the Apple II at `$0803`, as with
`-t apple2 -C apple2-asm.cfg`. `-t` alone uses the target's configuration, for a
program with cc65's startup code. The target's library, such as `apple2.lib`, is
linked last. A program that doesn't use one links without it.

`cl65` takes most of the options of `ca65` and `ld65`. These are different:

| Flag | Long option | Meaning |
|---|---|---|
| `-o <file>` | | Output file. Default: the first file, with no extension. |
| `-c` | | Assemble only, to `<source>.o`. |
| | `--start-addr <address>` | Set the start address. `-S` is for the C compiler in cc65. |
| `-D <name>[=<value>]` | `--asm-define` | Define a symbol for the assembler. |
| `-I <folder>` | `--asm-include-dir`, `--include-dir` | Add a folder to search for included files. |
| | `--no-target-lib` | Do not link the target's library. |
| | `--warn-align-waste`, `--warnings-as-errors`, `--color` | These are for both steps. |
| | `--list-targets` | Print the targets. |
| | `--print-target-path` | Print the target folder of the cc65 installation in `CC65_HOME`. |
| `-Wa <options>` | `--asm-args` | Options for the assembler, with commas between them. |
| `-Wl <options>` | `--ld-args` | Options for the linker, with commas between them. |

These `cl65` options are accepted and have no effect: `--no-utf8`, `-d`
(`--debug`), and the options for o65 files: `--module-id`, `--o65-model`,
`--bss-label`, `--code-label`, `--data-label`, and `--zeropage-label`.

The options of cc65's C compiler are errors. So is `--module`, which makes an
o65 file.

### ar65

```
CassoCli ar65 <operation> <library> [...]
```

`ar65` creates, edits, and lists the libraries that `ld65` links. The operations
are the letters of cc65's `ar65`, with no dash:

| Operation | Meaning |
|---|---|
| `a <library> <files>` | Add object files. A file replaces the module with the same name. A new library is created if needed. |
| `r <library> <files>` | Same as `a`. |
| `d <library> <modules>` | Delete modules. |
| `x <library> <modules>` | Extract modules to object files. A module can have a folder before it, for the output file. |
| `t <library>` | List the modules. `tv` adds their sizes. |
| `l <library>` | Same as `t`. |
| `v` | Verbose. Put it before the other operation. Use it twice to list the exports of each module in a changed library. |
| `V` | Print the version. |

```
CassoCli ca65 print.s
CassoCli ca65 sound.s
CassoCli ar65 a game.lib print.o sound.o
CassoCli ld65 main.o game.lib -C apple2-asm.cfg -o game.bin
```

The library has the same bytes as one that cc65's `ar65` writes.

### od65

```
CassoCli od65 <options> <files>
```

`od65` prints the tables of an object file, in the format of cc65's `od65`. An
option is for the files after it.

| Option | Meaning |
|---|---|
| `-H`, `--dump-header` | Print the header |
| `-S`, `--dump-segsize` | Print the size of each segment |
| `--dump-all` | Print everything |
| `--dump-dbgsyms` | Print the debug symbols |
| `--dump-exports` | Print the exported symbols |
| `--dump-files` | Print the source files |
| `--dump-imports` | Print the imported symbols |
| `--dump-lineinfo` | Print the source lines |
| `--dump-options` | Print the object file options |
| `--dump-scopes` | Print the scopes |
| `--dump-segments` | Print the segments |

The debug symbols, source lines, and scopes are in an object file from
`ca65 -g`.
