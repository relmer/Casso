# Research: ca65 Assembler Dialect

Reference tools: `ca65` and `ld65` V2.19 from the owner's cc65 clone, run as
black boxes, with the cc65 sources (zlib license) read to explain results. No
cc65 code is copied.

## R1. The engine

**Decision**: a separate engine, called through an optional `DialectProfile`
hook that `Assembler::Assemble` checks first.

**Rationale**: `AssemblySession` reads a line, splits it into label, operation
and operand strings, and assembles it twice at one program counter. ca65 needs:

- token replacement before parsing (`.define`, macro parameters, `.repeat`
  counters, `.ident`, `.concat`, `.left`);
- one pass, where a symbol's address size is fixed at its first use;
- a program counter for each segment;
- expressions that stay symbolic until the segments are placed.

**Alternative**: add all of that to `AssemblySession`. It would change the code
AS65 and Merlin run on, and the unmerged debugger branch edits the same file.

## R2. Layout

**Decision**: the layout of cc65's `apple2-asm.cfg`. `CODE`, `RODATA` and `DATA`
are contiguous from the start address, `BSS` follows and does not emit bytes, and
`ZEROPAGE` starts at `$0000` and does not emit bytes.

**Rationale**: it is the configuration cc65 supplies for Apple II programs
written only in assembly. It also gives every test a reference command:
`ld65 -C apple2-asm.cfg -S <address>`.

## R3. `.org`

Measured: `.org` changes the program counter for every segment (or for one, with
`.feature org_per_seg`), emits nothing, and makes later labels plain constants.
A label below `$100` is therefore a zero page address. `.reloc` returns to
segment addresses. `.align` counts from the start of the segment and ignores
`.org`.

## R4. Address size

Measured: an operand's size is fixed where the instruction is written.

- `lda foo` before `foo = $12` assembles as absolute, with a warning.
- `lda foo` after `foo = $12` assembles as zero page.
- `lda bar` in a `.proc`, with `bar` defined later in the same `.proc` and
  earlier outside it, takes the size of the outer `bar`.
- `.globalzp foo` and `.importzp foo` set the size in advance.
- `z:` and `a:` override it.

## R5. Range checks

Measured: `.byte -1`, `.byte 256` and `lda #-1` are errors, and so is
`lda #label`, because a label is wider than a byte. `<label` and `>label` are
accepted. A branch outside -128 to 127 is an error. `jmp ($12FF)` is an error on
the 6502.

## R6. Processors

`.setcpu "6502"`, `"65SC02"`, `"65C02"` and `.p02`, `.psc02`, `.pc02`, `.pushcpu`
and `.popcpu` map onto the instruction tables Casso has. The 65SC02 is the 65C02
without `RMB`, `SMB`, `BBR` and `BBS`. `WAI` and `STP` need a W65C02, which Casso
does not emulate.

## R7. Files

`.include` and `.incbin` look beside the file that contains them, then in the
source's folder. `DefaultFileReader::ReadFile` opens files as text, so `.incbin`
needs a binary read.
