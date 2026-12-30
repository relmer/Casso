# Data Model: Pascal Source-Level Debugging

## PascalInterpreterInfo

One row per interpreter build (R-001). A row for an interpreter that the
search found (FR-001d) is built in memory and has no signature.

| Field | Meaning |
|-------|---------|
| version | Apple II 1.0, 1.1, 1.2, or 1.3, or Apple /// 1.0, 1.1, or 1.2 |
| build | development, or the run-time system |
| is128K | the 128K build |
| signature | bytes that identify the build |
| fetch, secondFetch | where a p-code instruction is fetched; 1.3 has two places |
| errorAddress | entry of the execution error routine |
| loader | entry of the segment loader, where the signature is |
| opcodeTable | the table of the opcodes' routines |
| segmentCounts | location of each segment's count of active calls |
| segmentTable | location of each loaded segment's address in the interpreter (R-010) |
| ipc, sp, mp, base, seg, jtab, np, kp | zero-page locations |
| dialect | p-code dialect (R-009) |

## PascalPosition

`segmentHash`, `segment`, `procedure`, `offset`. The identity of an instruction
and of a line. `offset` is from the procedure's first code byte.

## PascalCodeFileId

`hash`, with `volume` and `file` for display only. The hash is of each
segment's hash, and a segment's hash is of its p-code procedures (R-015). It can be computed from the file and from a segment in
memory.

## PascalListing

- `lines`: text, line number, `PascalPosition`, and kind (declaration or
  code).
- `procedures`: segment, number, identifier, parent, lex level, parameter and
  data sizes, variables.
- `types`: identifier and `PascalType`.
- Valid only for the code file it was checked against (R-005).

## PascalType

Kind: integer, long integer, real, Boolean, character, string with a maximum
length, subrange, enumeration with identifiers, set, array with index and
element types, record with fields, pointer, file, or unknown word. Size in
words, and for a packed field the bit offset and width.

## PascalVariable

Identifier, `PascalType`, place (global, local, or parameter of a procedure,
with a word offset), and whether it is passed by reference.

## DecompiledProcedure

- `lines`: text and the offset range of each line.
- `variables`: `PascalVariable` with generated identifiers.
- `failure`: empty, or one of FR-095a's reasons, in which case `lines` is the
  p-code listing.

The fixtures' expected decompiled text is this text, checked in after the
fixture script's round trip (R-006).

## UserLabel

`PascalCodeFileId`, kind (procedure, variable, or field), target (segment and
procedure; plus the variable's first word; plus the path from the variable to
the record, and the field's index in it), identifier, and an optional type, as
the user wrote it. Saved in the debug project. Identifiers are unique in
their scope in their first eight characters, which are all the compiler reads,
are valid Pascal identifiers, and are not reserved or predeclared words
(R-016).

## PascalFrame

Segment, procedure, offset of the next instruction, MP of the frame, and the
static link. Built on demand from memory.

## PascalBreakpoint

Added to `BreakpointTable` as new kinds: line (`PascalPosition` of the
line's first instruction), p-code instruction (`PascalPosition`), variable
change (`PascalVariable` and a frame rule), and execution error (optional
error number). A breakpoint on a procedure's entry is an instruction
breakpoint at offset 0. Conditions use the Pascal expression
evaluator. A breakpoint whose segment is not loaded is pending.

## State and saved files

Nothing is added to a saved machine state: every pane is derived from memory.
The debug project gains user labels, the path of a loaded listing, and Pascal
breakpoints.
