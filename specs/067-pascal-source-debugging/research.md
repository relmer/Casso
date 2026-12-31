# Research: Pascal Source-Level Debugging

Each item is a decision, the reason, and what was set aside. Items marked
**Confirm** have a fact that is taken from manuals only and is measured against
real disks before code depends on it: in phase 1 unless another phase is
listed in the item.

## R-001 Finding the interpreter and its registers

**Decision**: A table with one row per interpreter build. A row has a
signature (a run of bytes at a fixed address in the interpreter's fetch loop),
the address where a p-code instruction is fetched, the addresses of the
execution error routine and the segment loader's exit, and the zero-page
locations of IPC, SP, MP, BASE, SEG, JTAB, NP, and KP. `PascalMachine` reads the
p-machine through `IDebugTarget` with the row that matches.

**Rationale**: `BasicStopMonitor` finds Applesoft BASIC the same way, by a
signature and fixed addresses, and costs nothing while the signature is absent.
The interpreters are few: the development builds of 1.0 and 1.1, of 1.2 and
1.3 in 64K and 128K, and of Apple /// Pascal 1.0, 1.1, and 1.2; the run-time builds Apple
licensed for distribution with a program; and the interpreters on the
Wizardry I, II, and III disks (FR-001c).

**Search (FR-001d)**: when no row's signature matches, `PascalInterpreterSearch`
looks in memory for the fetch loop's instruction pattern: the load through
IPC, the increment, and the jump through the opcode table. The zero-page
operands of the instructions it finds are the register locations, and the
loader's exit and the error routine are found from the opcode table's entries
for the call and error instructions. The search runs once per boot, when a
disk's boot code has finished, and again on request. An interpreter found
this way gets a row built in memory.

**Alternatives**: Finding the registers by watching memory at run time: slow
and unreliable. A row the user edits: set aside in the 2026-12-30
clarification in favor of the search.

**Confirm**: which run-time builds exist, and whether each Wizardry disk's
interpreter is one of them or a changed copy. Phase 1 reads the interpreter on
each disk and adds a row for each distinct one. A changed copy whose fetch
loop or registers cannot be found is written here with the reason, and
SC-010's list is corrected to match.

**Confirm**: every address in the table. The UCSD manual lists six of the
registers (SP, MP, SEG, IPC, JTAB, NP) but not where an Apple interpreter stores
them. Phase 1 reads each interpreter's code in Casso's disassembler and writes
the row, with the disk it was read from. Casso does not include the
interpreters.

**Settled** (2026-12-30), from the files on the disks of R-012, read with a
disassembler, and from fixtures run on 1.0, 1.1, and 1.3. The registers are at
the same zero-page locations in every Apple II build: BASE $50, MP $52, JTAB
$54, SEG $56, IPC $58, NP $5A, KP $5C. SP is the 6502's stack pointer, and the
evaluation stack is page 1.

| Build | File | Fetch | Error, code in A | Segment loader | Segment table | Code |
|-------|------|-------|------------------|----------------|---------------|------|
| 1.0 | SYSTEM.APPLE | $D245 | $D1BB | $E426 | $BD9E | main |
| 1.1 | SYSTEM.APPLE | $D255 | $D1FB | $E4A5 | $BD9E | main |
| 1.2 | SYSTEM.APPLE | $D266 | $D1FB | $E4BA | $BD9E | main |
| 1.2, 128K | 128K.APPLE on APPLE3 | $D284 | $D210 | $E77B | $BC9E | auxiliary |
| 1.3 | SYSTEM.APPLE | $D28F, $D27C | $D213 | $E500 | $BD9E | main |
| 1.3, 128K | 128K.APPLE on APPLE3 | $D2B9, $D2A0 | $D231 | $E7CD | $BC9E | auxiliary |
| run-time | RTSTRP.APPLE on Wizardry I, II, III | $9895 | $97FB | $A6F6 | $948A | main |

- The fetch is `LDA ($58),Y` with Y zero. A byte under $80 is a short constant
  and stays in the loop. 1.3 has a second fetch for the byte after a short
  constant, so a row has one or two fetch addresses.
- The opcode table is one page of words at $D000, or at $9600 in the run-time
  build. The search (FR-001d) finds the table by its two runs of 16 equal
  entries, SLDL and SLDO, and reads the rest from the handlers: MP from SLDL,
  BASE from SLDO, the segment table from LDE, the loader from CXP, and the
  error routine from the short branches before it.
- The Wizardry disks have Apple's run-time interpreter and not a changed copy.
  II and III have the same file. I's differs from it only in filler past the
  code. One row matches all three.
- The table on the 1.0 boot disk's interpreter is the same as APPLE3's.

**Settled for the Apple ///** (2026-12-30), from `SOS.INTERP` on the three
versions' disks and from fixtures run on each. The registers are at the same
offsets as on the Apple II, in SOS's zero page for programs at $1A00. The
evaluation stack is the 6502 stack, which SOS has at $1B00. The interpreter is
in the highest bank of memory.

| Version | Loads at | Opcode table | Fetch | Error, code in A | Segment loader |
|---------|----------|--------------|-------|------------------|----------------|
| 1.0 | $760E | $8200 | $8A11 | $B296 | $ACF8 |
| 1.1 | $730E | $7F00 | $870E | $AFE5 | $AA29 |
| 1.2 | $720E | $7E00 | $85F4, $8610, $862C, $863D | $AFD6 | $AA44 |

- 1.2 has a copy of the fetch in each of three handlers, so a row has up to
  four fetch addresses.
- BASE, MP, JTAB, SEG, IPC, NP, and KP are extended addresses: each has a third
  byte, the bank byte, at $1600 plus the pointer's zero-page address plus 1.

## R-002 Stopping at p-code and line boundaries

**Decision**: `PascalStopMonitor` tests breakpoints and steps at the fetch
address only. The hook filter marks that page while a Pascal breakpoint or
step is armed. A breakpoint is a `PascalPosition`: a code file, a segment
number, a procedure number, and an offset. At the fetch address the monitor
compares the last three with SEG, JTAB, and IPC, and the code file with the one
R-015 found for the loaded segment.

**Rationale**: A segment loads at a different address each time, and on the
128K builds in auxiliary memory, so a 6502 address cannot identify a line.
Every instruction passes through the fetch address.

**Alternatives**: A 6502 memory breakpoint on the line's bytes: breaks when
the segment moves or is swapped out.

**Cost**: one compare per p-code instruction while armed, none otherwise
(SC-005).

**Measured** (2026-12-30, Release, one pinned core) in a running `loops` on
1.3, the fastest of five runs, in nanoseconds of host time per emulated cycle:

| Run | ns per cycle |
|---|---|
| No debug hook | 7.62 |
| A session's hook with no breakpoint | 19.47 |
| A Pascal breakpoint whose condition is never true | 25.90 |

- The first two rows differ by the cost of a run in 035's debug session, which
  has nothing of Pascal in it: with no Pascal breakpoint or step the monitor
  doesn't mark a page.
- Reading the panes' whole view at a stop takes 109 microseconds, so
  `GetPascalView` has no cache.
- The code that runs with the debugger closed has no phase 3 change in it.
  `MachineRunCostTests` measured 17.94, 16.03, and 20.00 here against 17.68,
  15.87, and 20.14 in the `Debugger` worktree's build (medians of five runs,
  Apple //e, //c, and a //e with every storage card). That is +1.5%, +1.0%,
  and -0.7%. The two builds differ in much more than this feature, so this is
  not a check of SC-005's 1%. That needs a build of this branch's base, in
  phase 14.

**SC-005, measured** (2026-12-30, Release, one pinned core): `MachineRunCostTests`
of this branch and of `d594fddd0`, the last commit before the feature was merged with
the Apple ///, run in turn. The numbers are the fastest of the runs, in nanoseconds
of host time per emulated cycle.

| Machine | Base | This branch | Difference |
|---|---|---|---|
| //e | 15.07 | 15.18 | +0.73% |
| //c | 17.00 | 16.21 | -4.65% |
| Enhanced //e with every storage card | 16.83 | 16.74 | -0.53% |

## R-003 Reading a listing

**Decision**: `PascalListingReader` reads the text of a listing into source
lines. Each line has the line number, segment number, procedure number, `D` or
a nesting level, and an offset. On a code line the offset is the count of code
bytes in the procedure before the line. On a declaration line it is the count
of data words before the line.

**Rationale**: This is the format in the UCSD compiler's manual for the `L`
option. An execution error reports the same segment, procedure, and offset.

**Confirm**: column positions, the page headings the `P` option inserts, and
how an include file and a unit's interface section appear, for each compiler
in scope. Phase 1 compiles the fixtures with each and checks in the listings.

**Settled** (2026-12-30) from the listings of every fixture and version, which
are the same in 1.0 to 1.3 except where the code differs. A line is: the line
number in columns 1 to 6, the segment in 7 to 10, the procedure in 11 to 15, a
colon, `D` or the nesting level, the offset right-aligned in 18 to 23, a space,
and the text.

- A listing starts at the line where `L+` takes effect, so its first line
  number can be more than 1.
- A unit's interface section is repeated in the listing of a program that uses
  it, with the unit's segment number, before the line with the `USES`.
- An included file's lines are numbered with the program's. The line with the
  `I` option comes before them and again after them, and the first copy has the
  line number of the line before it.
- A compile without `P` options has no page headings.
- The lead in R-016 is confirmed: `TOTAL := TOTAL + SUM MOD 1000` is at 32 and
  the `END` after it at 34, but the statement's code goes on to 43.
- A declaration's offset is the first word of its variables. A program's first
  variable is at word 3, and a function's first parameter is at word 3, after
  its result.
- With `L+`, the listing is SYSTEM.LST.TEXT on the boot volume.

## R-004 Variables from a listing

**Decision**: `PascalDeclarationParser` parses the declaration lines of the
listing (`CONST`, `TYPE`, `VAR`, procedure headings) into types and variables.
A variable's place is its procedure and the data offset on its line. The
identifiers of one declaration are placed last to first from that offset.

**Rationale**: The listing has no symbol table, but it has the declaration
text and the offset where each line's data begins. The sizes of Pascal types
are fixed by the p-machine.

**Alternatives**: Labels from the user for every variable: that is the
no-listing case, not this one.

**Measured** with the `layouts` and `types` fixtures on versions 1.0 to 1.3,
64K and 128K, with the same results on each.

- Order: `ONE, TWO, THREE` at word 3 puts `THREE` at 3, `TWO` at 4, and `ONE`
  at 5. A record's fields go the same way. A parameter list is placed last to
  first as a whole, from word 1, or from word 3 in a function, whose first two
  words are the result.
- Parameters: a `VAR` parameter is one word, an address. So is a string, an
  array, or a record passed by value; the procedure's first instructions copy
  it to words after the parameters, the last parameter's copy first. A real, a
  set, or a long integer passed by value has its words among the parameters.
- Sizes in words: `REAL` 2, `INTEGER[n]` one more than n/4 rounded up,
  `STRING[n]` n/2 + 1, a set the last member's ordinal / 16 + 1, an untyped file
  40, a `TEXT` or `INTERACTIVE` file 301, and a file of T 300 more than T.
- Packed widths in bits: Boolean 1, character 8, a subrange or an enumeration
  what its last ordinal needs, a set one per ordinal from 0. A subrange that
  starts under 0, a pointer, and every structured type take whole words.
- Packed records: fields fill a word from bit 0. A field that doesn't fit
  starts the next word, and then the last field of the word before it is
  widened: to the whole word when it starts at bit 0, or to the high byte when
  it starts at bit 8 or lower and has 8 bits or fewer. The last field of a
  record or of a variant isn't widened.
- Variants: the tag is packed after the fixed fields, and every variant starts
  right after the tag. The record is as long as its longest variant.
- Packed arrays: 16 divided by the element's width is the number of elements in
  a word, from the low bits up. With fewer than two, each element has a word.
  Only the last dimension is packed.
- Values: a real is an IEEE single, low byte first. A long integer is a sign
  byte ($FF for negative), a $00 byte, and decimal digits, two in a byte, high
  digits first. `NIL` is 0.
- Files: word 0 has the address of the buffer variable, word 1 `EOLN`, word 2
  `EOF`, and word 5 whether the file is open. The buffer variable is at word 300.

A unit's variables have offsets that the Linker changes, so Phase 9 finds them.

## R-005 Checking that a listing matches the code

**Decision**: A listing is used for a code file when all of these are true:

1. For every procedure in both, the offset after the listing's last code line
   of the procedure equals the procedure's code length in the code file, and
   the data sizes are equal.
2. Every code line's offset is the offset of an instruction in the procedure,
   not of an operand byte.
3. For a listing found on a Pascal disk, the listing file's date in the
   directory is not before the code file's.

**Rationale**: The listing has no checksum. Lengths differ after most edits,
and the first two checks need nothing but the two files. The date check
covers the common stale case, a compile with no new listing on a later day.

4. For every statement, what its p-code uses equals what its text uses
   (FR-023a): the constants, the variables read and written, the procedures
   called, and the labels of a `CASE`. The instructions in the lines' ranges
   give the first list, without the limits of a `CHK` and the arguments of an
   `EXIT`. A scan of the tokens, with identifiers resolved through
   `PascalDeclarationParser`'s constants and variables, gives the second. Each
   use is counted, so the text can't have a constant more times than the code.

**Rationale**: The fourth check covers an edit that doesn't change a length,
such as one constant for another. It compares uses and not text, so it works
without a full parse of Pascal statements and without structuring.

**Limit**: a procedure that shows as p-code (FR-095a) gets checks 1 to 3
only. An edit to a comment or to layout passes, and is harmless.

**Confirmed** in phase 6: the token scan and the instructions are equal on every
statement of every fixture listing (11 programs, 4 versions), including `WITH`
fields, constant identifiers, and code the compiler writes after later lines.
With one digit of a statement changed at a time, 511 of 564 changes are found.
What is not found: a constant of a set, a long integer, or a `GOTO`'s label, and
a number the compiler has in the statement's code too, as the 1 a `FOR` adds.

**Alternatives**: Comparing a recompile: Casso has no compiler. Comparing the
listing's statements with full decompiled text: it depends on the structurer
and the writer for no better result.

## R-006 Decompiling

**Decision**: Three passes per procedure, in `CassoCore`.

1. `PCodeFlowGraph`: basic blocks and edges from the jumps, `XJP` case tables,
   and returns.
2. `PCodeExpressionBuilder`: runs each block on a symbolic stack. A store, a
   call, or a jump ends a statement; the stack's contents become its
   expression tree.
3. `PascalStructurer`: matches the graph against the forms the compiler
   writes for `IF`, `WHILE`, `REPEAT`, `FOR`, `CASE`, and Boolean operators.
   A jump left over is a `GOTO` with a label.

`PascalTypeInference` runs over the trees: an instruction's kind (integer,
real, set, string, byte array, packed field, pointer) sets the type of its
operands, and a type flows through assignments and parameters. `PascalWriter`
prints the result and records the offset range of each line.

**Rationale**: The compiler is a one-pass compiler that does not optimize, so
each statement form has one code pattern. Pattern matching on known forms is
simpler and more exact than general structuring, and a mismatch is a clear
signal for the p-code fallback.

**Alternatives**: General structural analysis (interval or dominator based):
handles code no Pascal compiler wrote, which is the case FR-095a excludes.

**Confirm**, each against the fixtures in phase 6, since FR-096 needs the
same bytes:

- Compiler options that change the code, such as range checks (`$R`) and I/O
  checks (`$I`). The writer puts the option comment in the text where the
  code lacks the check.
- `WITH`. The compiler stores the record's address in a temporary word, so
  the structurer recognizes that store and the writer prints a `WITH`.
- The order and size of locals. Declarations are written in data offset
  order, and a word with no inferred type is written at its size.
- Procedure numbers. Procedures are written in number order, with `FORWARD`
  declarations where a call comes before the body.
- String and set constants, and long integers.

**Settled** (2026-12-30): the text of every fixture (11 programs) compiles to
the same p-code on 1.0, 1.1, 1.2, and 1.3, apart from alignment bytes.

- `(*$R-*)` and `(*$I-*)` are written around the statements whose code lacks
  the check, and `(*$G+*)` at the start of a program with a `GOTO`.
- `WITH` is written where the code has the temporary word.
- Declarations are in the order of their words. The compiler gives the last
  parameter of a list the lowest word and the last identifier of
  `A, B : INTEGER` the lower word, so each variable is on a line by itself.
- Procedures are in number order, with `FORWARD` where a call needs it.
- A constant of a set, a string, a long integer, or a real is written so the
  compiler makes the same bytes. A line whose code no Pascal makes is marked
  as not exact, and no fixture has one.

**Check**: the round trip of FR-096, made by `BuildPascalFixtures.ps1` and not
by a test (R-012). The script decompiles each fixture code file, writes the
text to a Pascal disk with `PascalVolume::Write`, compiles it with the version
that compiled the original, and compares p-code. The text that passes is
checked in as the fixture's expected decompiled text. The tests compare the
decompiler's output with it.

## R-007 Source view for a program with no fixed address

**Decision**: `PascalSourceMap` maps a position (code file, segment,
procedure, offset) to a line and back, for a listing and for decompiled text.
035's source view gets its text and its current line from this map while the
stop is in Pascal, in place of the address-based line table.

**Rationale**: 035's `LineTable` is by 6502 address. Pascal code moves in memory, so no
address identifies a line for long.

## R-008 Call stack and variables at run time

**Decision**: `PascalFrameWalker` follows the dynamic links from MP. Each mark
stack has the caller's IPC, SEG, and JTAB, from which the caller's segment,
procedure, and offset are found. Locals and parameters are read at offsets from the
frame, globals from BASE, and an enclosing procedure's variables through the
static links. Everything is read through `IDebugTarget`, so it works at a past
point in history.

**Confirm**: the mark stack's field order in each interpreter. The UCSD
manual's figure lists MSSTAT, MSDYN, MSJTAB, MSSEG, MSIPC, and MSSP.

**Settled** (2026-12-30): the same in every Apple II build. From MP, in bytes:
static link 0, dynamic link 2, caller's JTAB 4, caller's SEG 6, caller's IPC 8,
caller's SP 10. The word at offset n is at MP + 10 + 2n, for a local and for a
global from BASE.

**Settled for the Apple ///** (2026-12-30): the same fields at the same places.
The caller's SP is one byte at 10, and the byte at 11 is the bank byte of the
caller's IPC, which is for its SEG and JTAB too. Every frame is in one bank pair,
whose bank byte is MP's. A file variable's state differs: word 0 is the buffer variable's
address as on the Apple II, bits 0 and 1 of word 1 are `EOLN` and `EOF`, and word 3
is whether the file is open (words 1, 2, and 5 on the Apple II). These are from the
operating system's procedures that start a file and return `EOF` and `EOLN`.

## R-009 Versions

**Decision**: `PCodeDisassembler` takes a dialect: Apple II (1.0 to 1.3) or
Apple ///. The dialect selects the opcode table, the standard procedure
table, and the word order. The code file's version field and the interpreter
that is running select the dialect.

**Confirm**: what differs. Casso's table is for 1.1 to 1.3. The opcodes of
1.0 and of Apple /// Pascal are read from Apple's manuals in phase 1. If 1.0
equals 1.1 at the p-code level, both use one table.

**Settled** (2026-12-30): the code of 1.1, 1.2, and 1.3 is the same for every
fixture, byte for byte. 1.0 has the same opcodes. Its code differs where the
standard procedures or the call that starts a unit do, and in the bytes past
the end of a procedure. One table serves all four. From 1.1 on, a segment's
place in the dictionary is not its number, which is in the low byte of the
segment information word.

**Settled for the Apple ///** (2026-12-30): the three compilers write the same
p-code as the Apple II's, and the opcodes and standard procedures are the
same, so there is one table and no dialect. Two things differ:

- A file variable is larger: an untyped file is 550 words, and a `FILE OF T` is 550
  words and the size of T. On the Apple II they are 40 words, and 300 and the
  size of T. The declaration parser runs with the Apple II's sizes, and
  again with the Apple ///'s when those don't match the listing's columns.
- The compiler number in the segment information word is 3 for 1.0, 4 for 1.1,
  and 6 for 1.2. 6 is Apple II 1.3's too, so the size of a file variable is the
  only difference between the two.

## R-010 Segments in memory

**Decision**: `PascalSegmentTable` lists the loaded segments from the
interpreter's segment table and identifies each by its segment number and the
procedure dictionary at its end. The 128K builds are read in auxiliary memory
and the Apple /// in extended memory, through the target's bank access.

**Confirm**: where each interpreter records a loaded segment's address.

**Settled** (2026-12-30): the table has one word per segment number at the
address in R-001's table. The word is the address of the segment's last word,
which has the segment number and the procedure count. A released segment's
address stays in the table, so the segment's count of active calls has to be
nonzero for the segment to be loaded. The counts are one word per segment
number, at $BD1E in the 64K builds, $BB9E in the 128K builds, and $940A in the
run-time system. The operating system's segment 0 is in two parts, in the
language card and below the I/O page, so a segment is read one procedure at a
time. SYSCOM's table of units, blocks, and
lengths is at $BE40 on 1.1.

**Settled for the Apple ///** (2026-12-30): there are 64 segments. The counts of
active calls are words at $1E00, the addresses are words at $1F00, and the bank
bytes are at $1F80. A segment is in one bank pair. Bank byte X and address a are
the byte at (X AND $0F) * $8000 + a of the banked memory, so the bank is that
number divided by $8000, and the 6502's address is the remainder plus $2000. On a
256K machine the frames, the program, and the system's segments have different
bank bytes, and on a 128K machine they are all $80.

## R-011 User labels

**Decision**: Labels are saved in the debug project at the disk level
(spec 035's project levels), keyed by the code file's hash from R-015. A label
is a procedure label, a variable label with a type, or a record field label.

**Rationale**: The hash is the same after the file is renamed or moved on the
disk, and changes when the program is compiled again, so labels are not
applied to code they were not made for.

## R-012 Fixtures and Apple's disks

**Decision**:

- `scripts/FetchStockDisks.ps1` downloads the system disks of Apple Pascal
  1.0, 1.1, 1.2, 1.3, and Apple /// Pascal 1.0, 1.1, and 1.2, each with a
  pinned size and SHA-1,
  into the test disks folder. It has the 1.3 boot disk and the three Wizardry
  disks today.
- Checked in under `UnitTest/Fixtures/Debugger/Pascal/`, for each fixture
  program: the source, the listing and code file from each version's compiler,
  and the expected decompiled text. One fixture has a second build with one
  line changed, for US7.
- `scripts/BuildPascalFixtures.ps1` is the only thing that runs a compiler. It
  runs each version's compiler in headless Casso from the downloaded disks,
  rebuilds the listings and code files, and makes R-006's round trip check.
  It runs on demand, when a fixture's source or the decompiler's output
  changes.
- Unit tests use byte arrays built in memory.
- Scenario tests read the checked-in files and never compile. A test that
  runs a program builds a Pascal disk in memory with the fixture's code file
  on it, for each version in scope (FR-088), and takes the interpreter and
  operating system from a downloaded
  system disk through `GuestSession::FindTestDisk`. It fails with the fetch
  script's name in the message when the disk is absent, as the other
  scenario tests do. It does not skip.

**Rationale**: Apple's disks are not distributable, and the tree's rule is
that a test with its data missing fails. The compiled fixtures are
Casso's programs. The run-time library code linked into a code file, if any,
is checked for before a fixture is checked in. With the compiled files checked
in, a test run doesn't compile inside the emulator, so it is shorter and
can't fail for lack of a compiler.

**Confirm**: a download address for each version's disks. If no mirror has a
version, that is written here and the owner chooses whether the version
stays in scope.

**Settled** (2026-12-30): every version has an address.

| Version | Source |
|---------|--------|
| 1.0, 1.1, 1.2 | `images/programming/pascal/ucsd/` on the Asimov archive's mirror, `UCSD Pascal 1.x_n` |
| 1.3 | `Apple II Diskware/Pascal/` on mirrors.apple2.org.za |
| Wizardry I, II, III | `images/games/rpg/wizardry/` on the same mirror |
| Apple /// 1.0, 1.1, 1.2 | `images/apple3/programming/pascal/` on the same mirror (for T105) |

- 1.1 on both archives is the same, bytes for bytes.
- Every image of Apple /// Pascal 1.0's first disk in the archives has the damaged
  Filer. No fixture or test runs the Filer, so the image is used.
- Apple /// Pascal 1.2 is an update: two disks whose files replace 1.1's. A test's
  boot disk is 1.1's with `SOS.INTERP` and `SYSTEM.PASCAL` from the update.
- The Apple /// compilers run headless too, from a SOS boot disk and a work disk that
  `scripts/BuildPascalFixtures.ps1` makes. A compile is about 10 seconds.
- 1.2's APPLE1 has a damaged editor. The repaired copy beside it is used.
- 1.3's APPLE0 has seven damaged bytes in SYSTEM.COMPILER, at $8135, and
  reports errors in correct programs. APPLE2's copy is not damaged.
- 1.3's 64K system compiles the fixtures with the `S+` option. Without it the
  compiler's stack overflows.
- 1.0's compile with a listing does write the code file, so R-016's lead is not
  confirmed, and FR-088 has no exception.
- No code file has a segment from Apple's library in it.
- `CassoCli debug` types with `KEY` and waits for a prompt with a conditional
  `BPMW` on the screen's cells, on an Apple2Plus with 40 columns. A compile is
  about 5 seconds in a Release build.

## R-013 Profiler

**Decision**: `PascalProfileObserver` attributes cycles to the Pascal
procedure that is running. It updates the current procedure at the fetch
address when the instruction is a call or a return, and is installed only
while the Profiler records and the interpreter is present.

**As built**: the frames are a stack of nodes of a second
`RoutineProfile`, beside the 6502's. At each fetch it pops the frames below MP
and pushes the new one. A frame whose caller isn't the procedure that was running
means that history moved the machine, and the frames are read again. The cycles
of the interpreter itself, with the ROM and drivers it calls, count for the
procedure whose p-code it is running. An assembly procedure has the cycles from
its first instruction to the next fetch. The live Profiler and the one made from
history (`ProfileEventProbe`) use the same class, and `ProfileData` has both lists
of routines, so the choice in the pane changes nothing in the counts.

**Alternatives**: Deriving the procedure from IPC at every 6502 instruction:
far more work per instruction for the same answer.

## R-014 Apple ///

**Decision**: The Apple /// rows of R-001 and the dialect of R-009 are built
on 050's machine. The 067 branch merges `050-Apple-III` before that phase
starts. If 050 is not ready, the phase waits and nothing ships. The fixtures for
Apple /// Pascal 1.0, 1.1, and 1.2 are compiled, and the Apple /// **Confirm** items settled, in that
phase and not in phase 1, since both need the machine.

**Settled** (2026-12-30): 050 is merged. The memory differences are in
`PascalTargetMemory` and `PascalAddress`, whose code addresses have the bank byte, and
the other classes are the same for both machines. An assembly procedure runs with its
bank mapped at $2000, so the stop monitor compares places in memory and not 6502
addresses. The interpreter's fetch address is a fetch only while its bank is
mapped, since SOS and assembly procedures have code at the same address in other
banks.

## R-015 Which code file a loaded segment came from

**Decision**: `PascalSegmentTable` matches a loaded segment to a code file by
content. It hashes the segment's p-code procedures in memory, each from its
first instruction to its attribute table. Assembly procedures are left out,
since the loader relocates them. `PascalCodeImage` computes the same hash for
each segment of each code file on the mounted Pascal volumes. A code file's
identity is the hash of its segments' hashes, in `PascalCodeFileId`. A
`PascalPosition` has the segment's hash and not the file's, so a breakpoint
needs no disk, and a unit linked into two programs has one position.

The stop monitor computes a segment's hash when SEG changes, and uses it until
a call loads a segment that was released.

**Rationale**: FR-003 and US6 scenario 4. Two programs on one disk can use the
same segment and procedure numbers, and nothing in memory has the file's name.
A segment already in memory when the debugger opens is matched the same way.

**Alternatives**: Trapping the loader's disk read to get the block and from it
the file: it misses a segment loaded before the debugger opened.

**Confirm**: that a p-code segment's bytes in memory equal the file's, and
which bytes the loader changes in a segment with an assembly procedure.

**Settled** (2026-12-30): the bytes in memory equal the file's for every loaded
segment of `loops`, `asmcall`, and `segments` on 1.0, 1.1, and 1.3. An assembly
procedure with no relocation entries is equal too. A segment has to be
hashed while it is loaded: `SETUP`'s memory has `REPORT`'s code after it ends.

**Settled for the Apple ///** (2026-12-30): the bytes are equal there too. Its disks
are SOS disks, which have the ProDOS volume format, with code files of type $02 and
text files of type $03. `SYSTEM.PASCAL`, and some disks' `SYSTEM.LIBRARY`, are code
files of type $05. The files in every folder are read.

A segment that doesn't match a file on a mounted volume, such as one whose disk was
removed, is identified by its hash alone and debugs as decompiled Pascal from
memory.

## R-017 Units and assembly procedures in a linked program

Read from `figures`, `segments`, and `asmcall` on every Apple II version.

- **A unit's variables**: the compiler writes 0 for the word of each variable of
  a unit, plus the distance for a field, with a list of the places after the
  segment. The Linker moves the interface's variables together, after those of
  the units before it, and puts each variable declared after `IMPLEMENTATION`
  after the program's. So `PascalUnitPlacer` reads the words from the linked code
  at those places. With no code file of the unit, the program's listing
  has the interface's variables, and the others have no place.
- **A call of an assembly procedure** moves IPC past the call before the 6502
  code runs. The procedure has no mark stack frame, and MP is its caller's.
- **On a 128K system** the segment is in auxiliary memory, and the loader moves
  its assembly procedures and their attribute tables to main memory, below the
  program's variables. The distance in the table then wraps past $0000. In 1.2
  the code is in the segment too, and in 1.3 it isn't.

## R-016 Prior work: Retrocore

**Source**: https://github.com/JeremyKuhne/Retrocore (MIT), `docs/Pascal.md`,
read 2026-12-30. Retrocore debugs Apple Pascal by line from a compiler
listing, and decompiles a code file to Pascal that Apple's compiler compiles
to the same p-code. It does this for the sample programs on the 1.1 disks and
for Apple's compilers of 1.0 to 1.3 and of Apple /// Pascal, so FR-096's exact
round trip is known to be possible.

**Rule**: read it for facts. No code is copied from it, and Casso's comments
do not describe Casso's code as a port of it.

Each item below is a lead to confirm with Casso's fixtures in the task given,
not a settled fact.

**Disks and versions**

- Its tests get the disks from the Asimov mirror, the Internet Archive
  (`211` to `214_Apple_II_Pascal_1.3_*`, `wozaday_Apple_Pascal_v13`), and
  apple3.org. Its `docs/Pascal.md` has a SHA-256 for each image (T001, T105).
- Apple /// Pascal has three versions, 1.0, 1.1, and 1.2. The owner put all
  three in scope on 2026-12-30, each with fixtures (T105, T106). Retrocore
  builds 1.2's disks from 1.1's and an update's, and its 1.0 disk has a
  damaged Filer, so a clean 1.0 image is to be found. The SOS System
  Utilities disks have builds of the interpreter too, which are not in scope.
- It runs 1.3's APPLE1 only on a 128K //e, which prints `128K MEMORY
  REQUIRED` on a II Plus. R-001's list of 64K and 128K builds is to be
  checked against the disks (T008).
- 1.3 puts code in the auxiliary 64K and the stack and variables in main
  memory.

**Compiling the fixtures (T004, T005)**

- On 1.0, a compile with a listing does not close the code file, so there is
  no code file from that compile. **Not confirmed**: with the code file typed
  at the prompt and `L+` in the source, 1.0 writes both, and the programs run.
- A Pascal file name is at most 15 characters with its suffix, so a listing
  is `LOOPS.LST.TEXT`, not a longer name. 1.3's compiler asks for a listing
  file even with `$L` in the source.

**Listings (T007, T044, T079)**

- A listing places a line's code where the compiler was when it read the
  line. Code that needs the next line's first word to finish, such as a call
  at the end of a line, is counted in the next line. `PascalSourceMap` and
  R-005's check 4 have to allow for a statement's tail in the next line's
  range: check 4 compares per statement where a line's range starts with
  another statement's tail.

**Segments (R-015, T021)**

- It identifies a segment in memory by the bytes at its end, which equal the
  end of the code file's segment. This supports matching by content.

**Decompiler (R-006, T067 to T078)**

- The byte the compiler skips to put the words of an `LDC` or an `XJP` on a
  word boundary has whatever was in the compiler's buffer, and so does the
  byte after a procedure's last p-code on 1.0. The round trip compare has to
  leave those bytes out. They are the same in the file and in memory, so
  R-015's hash is not affected.
- Options seen in code: `$I-`, `$R-`, `$G+`, and `$V-`, and `(*$R ...*)` for a
  procedure that loads and releases segments.
- A negative constant that was a `CONST` compiles to other p-code than one
  written in place, so the text needs a `CONST` for it.
- Declarations are one variable to a line in offset order, with padding for a
  word the code never uses, and files grouped so they open in the same order.
- `ORD`, `CHR`, `ODD`, `SUCC`, and `PRED` compile to no code, so they can
  settle a use that disagrees with a variable's type. A word used both as an
  integer and as a pointer is a variant record.
- An assembly procedure is declared `EXTERNAL`, with its parameters taken
  from its first call.
- The compiler reads the first eight characters of an identifier. Generated
  identifiers and user labels have to differ in those eight, and a label may
  not be a reserved or predeclared word or a unit's identifier. This is added
  to `UserLabel`'s rules in data-model.md (T083).
- A program compiled as part of the system (`$U-`), such as the filer, the
  editor, and the compiler, is the system's outer block with other numbering
  rules. The edge case that the system's parts debug as decompiled Pascal
  depends on handling this.
- What it does not decompile yet, in Apple's unaltered code: a unit's
  variables (`LDE`, `LAE`, `STE`), a jump to a place that is not the start of
  a statement (in LIBRARY and the Linker), and a condition's jump that leaves
  its statement (in LIBMAP). FR-095 requires each of these to decompile, the
  jumps as `GOTO` at the least. They are the hardest known cases (T067, T080).

**Interpreters (T008, T106)**

- It has labeled disassemblies of 1.1's `SYSTEM.APPLE` and of six builds of
  `SOS.INTERP`, each of which assembles to the disk's bytes. They are a
  reference for the register locations, the fetch loop, and the mark stack.
  Casso's table is filled from its own reading and checked against them.

