# Data Model: Pascal Source-Level Debugging

## PascalInterpreterInfo

One row per interpreter build (R-001).

| Field | Meaning |
|-------|---------|
| version | 1.0, 1.1, 1.2, 1.3, or Apple /// |
| is128K | the 128K build |
| signatureAddress, signature | bytes that identify the build |
| fetchAddress | where a p-code instruction is fetched |
| errorAddress | entry of the execution error routine |
| ipc, sp, mp, base, seg, jtab, np, kp | zero-page locations |
| dialect | p-code dialect (R-009) |

## PascalPosition

`codeFileId`, `segment`, `procedure`, `offset`. The identity of an instruction
and of a line. `offset` is from the procedure's first code byte.

## PascalCodeFileId

`volume`, `file`, `hash`. The hash is of the segment dictionary and each
segment's procedure dictionary (R-011).

## PascalListing

- `lines`: text, line number, `PascalPosition`, and kind (declaration, code,
  or other).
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

## UserLabel

`PascalCodeFileId`, kind (procedure, variable, or field), target (segment and
procedure; plus place and offset; plus field offset), identifier, and an
optional `PascalType`. Saved in the debug project. Identifiers are unique in
their scope and are valid Pascal identifiers.

## PascalFrame

Segment, procedure, offset of the next instruction, MP of the frame, and the
static link. Built on demand from memory.

## PascalBreakpoint

Added to `BreakpointTable` as new kinds: line (`PascalPosition`), procedure
entry, variable change (`PascalVariable` and a frame rule), and execution
error (optional error number). Conditions use the Pascal expression
evaluator. A breakpoint whose segment is not loaded is pending.

## State and saved files

Nothing is added to a saved machine state: every pane is derived from memory.
The debug project gains user labels, the path of a loaded listing, and Pascal
breakpoints.
