# Research: Pascal Source-Level Debugging

Each item is a decision, the reason, and what was set aside. Items marked
**Confirm** have a fact that is taken from manuals only and is measured against
real disks in phase 1 before code depends on it.

## R-001 Finding the interpreter and its registers

**Decision**: A table with one row per interpreter build. A row has a
signature (a run of bytes at a fixed address in the interpreter's fetch loop),
the address where a p-code instruction is fetched, the addresses of the
execution error routine and the segment loader's exit, and the zero-page
locations of IPC, SP, MP, BASE, SEG, JTAB, NP, and KP. `PascalMachine` reads the
p-machine through `IDebugTarget` with the row that matches.

**Rationale**: `BasicStopMonitor` finds Applesoft BASIC the same way, by a
signature and fixed addresses, and costs nothing while the signature is absent.
The interpreters are few: 1.0, 1.1, 1.2 and 1.3 in 64K and 128K builds, and
Apple /// Pascal.

**Alternatives**: Finding the registers by watching memory at run time: slow
and unreliable. A row the user edits: nobody needs it for Apple's builds.

**Confirm**: every address in the table. The UCSD manual lists six of the
registers (SP, MP, SEG, IPC, JTAB, NP) but not where an Apple interpreter stores
them. Phase 1 reads each interpreter's code in Casso's disassembler and writes
the row, with the disk it was read from. Casso does not include the
interpreters.

## R-002 Stopping at p-code and line boundaries

**Decision**: `PascalStopMonitor` tests breakpoints and steps at the fetch
address only. The hook filter marks that page while a Pascal breakpoint or
step is armed. A line breakpoint is a segment number, a procedure number, and
an offset; at the fetch address the monitor compares them with SEG, JTAB, and
IPC.

**Rationale**: A segment loads at a different address each time, and on the
128K builds in auxiliary memory, so a 6502 address cannot identify a line.
Every instruction passes through the fetch address.

**Alternatives**: A 6502 memory breakpoint on the line's bytes: breaks when
the segment moves or is swapped out.

**Cost**: one compare per p-code instruction while armed, none otherwise
(SC-006). Measured in phase 3 with the per-instruction timing harness.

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

## R-004 Variables from a listing

**Decision**: `PascalDeclarationParser` parses the declaration lines of the
listing (`CONST`, `TYPE`, `VAR`, procedure headings) into types and variables.
A variable's place is its procedure and the data offset on its line; several
variables on one line are placed in declaration order with each type's size.

**Rationale**: The listing has no symbol table, but it has the declaration
text and the offset where each line's data begins. The sizes of Pascal types
are fixed by the p-machine.

**Alternatives**: Labels from the user for every variable: that is the
no-listing case, not this one.

**Confirm**: the order of parameters and of several identifiers in one
declaration, packed record layout, and variant records. Phase 2 checks each
against values in a running fixture.

## R-005 Checking that a listing matches the code

**Decision**: A listing is used for a code file when, for every procedure in
both, the offset after the listing's last code line of the procedure equals
the procedure's code length in the code file, and the data sizes are equal.

**Rationale**: The listing has no checksum or date. Lengths differ after
almost any edit, and the check needs nothing but the two files.

**Alternatives**: File dates: a copy changes them. Comparing a recompile:
Casso has no compiler.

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

**Check**: the round trip of FR-096. A scenario test types the decompiled
text into Apple Pascal in the emulator, compiles it, and compares p-code. It
needs Apple's disks, so it runs on demand (R-012).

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

## R-009 Versions

**Decision**: `PCodeDisassembler` takes a dialect: Apple II (1.0 to 1.3) or
Apple ///. The dialect selects the opcode table, the standard procedure
table, and the word order. The code file's version field and the interpreter
that is running select the dialect.

**Confirm**: what differs. Casso's table is for 1.1 to 1.3. The opcodes of
1.0 and of Apple /// Pascal are read from Apple's manuals in phase 1. If 1.0
equals 1.1 at the p-code level, both use one table.

## R-010 Segments in memory

**Decision**: `PascalSegmentTable` lists the loaded segments from the
interpreter's segment table and identifies each by its segment number and the
procedure dictionary at its end. The 128K builds are read in auxiliary memory
and the Apple /// in extended memory, through the target's bank access.

**Confirm**: where each interpreter records a loaded segment's address.

## R-011 User labels

**Decision**: Labels are saved in the debug project at the disk level
(spec 035's project levels), keyed by the code file's volume, file, and a hash
of its segment dictionary and procedure dictionaries. A label is a procedure
label, a variable label with a type, or a record field label.

**Rationale**: The hash survives a copy of the file to another disk and
changes when the program is compiled again.

## R-012 Fixtures and Apple's disks

**Decision**: The fixture programs' source, listings, and code files are
checked in. `scripts/BuildPascalFixtures.ps1` builds them by running Apple's
compiler in headless Casso from disk images whose folder is given by an
environment variable. Unit tests use byte arrays built in memory. Scenario
tests read the checked-in fixture files; the ones that need Apple's system
disks (running a program, the round trip) skip with a message when the folder
is not set.

**Rationale**: Apple's disks are not distributable. The compiled fixtures are
Casso's programs. The run-time library code linked into a code file, if any,
is checked for before a fixture is checked in.

**Needs from the owner**: disk images of Apple Pascal 1.0, 1.1, 1.2, 1.3, and
Apple /// Pascal.

## R-013 Profiler

**Decision**: `PascalProfileObserver` attributes cycles to the Pascal
procedure that is running. It updates the current procedure at the fetch
address when the instruction is a call or a return, and is installed only
while the Profiler records and the interpreter is present.

**Alternatives**: Deriving the procedure from IPC at every 6502 instruction:
far more work per instruction for the same answer.

## R-014 Apple ///

**Decision**: The Apple /// rows of R-001 and the dialect of R-009 are built
on 050's machine. The 067 branch merges `050-Apple-III` before that phase
starts. If 050 is not ready, the phase waits and nothing ships.
