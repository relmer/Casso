# User-Facing Contract: Pascal Source-Level Debugging

All text here is proposed and unapproved until the owner approves it.

## Panes

| Pane | Shows |
|------|-------|
| Source (035's) | the listing, or decompiled Pascal, with the marker and breakpoints |
| P-code | the running procedure's p-code, marker on the next instruction |
| Pascal registers | IPC, SP, MP, BASE, SEG, JTAB, NP, KP, and the current segment, procedure, and offset |
| Pascal stack | the evaluation stack's words, newest first |
| Call stack, Locals, Watches, Breakpoints, Profiler (035's) | Pascal frames, variables, breakpoints, and procedures |

Every pane is keyboard accessible and uses standard Dxui list controls.

## Step unit

The step unit control gets a third choice. Proposed labels: "6502
instruction", "P-code instruction", "Source line".

## Commands (console, MCP, debug channel)

| Command | Does |
|---------|------|
| `pascal` | reports the interpreter version, and the current segment, procedure, offset, and line |
| `pascal listing <path>` | loads a listing from a host file |
| `pascal segments` | lists loaded segments, each with its code file |
| `pascal registers`, `pascal stack` | print the p-machine's registers and the evaluation stack |
| `pascal variables [frame]` | lists the variables of a frame's procedure, 0 for the innermost |
| `pascal set <variable> <value>` | changes a variable, in the format its type is listed in; `:=` before the value is optional |
| `pascal set <register> <value>`, `pascal stack <index> <value>` | change a register or a stack word |
| `pascal step <6502 \| pcode \| line>` | sets the step unit |
| `pascal profile <procedures \| 6502>` | sets what the Profiler counts by |
| `pascal pcode [segment procedure]` | lists p-code |
| `pascal decompile [segment procedure]` | prints decompiled Pascal |
| `pascal label <target> <identifier> [: type]` | adds or changes a label |
| `pascal unlabel <target>` | removes a label |
| `bp pascal <file>:<line>`, `bp pascal <segment>.<procedure>[+offset]` | line and p-code instruction breakpoints |
| `bp pascal change <expression>` | stops when a variable, a field, or an array element changes |
| `bp pascal error [number]` | stops on an execution error |

`help` lists each. Replies follow 035's reply lines and JSON. A label's
`<target>` is a procedure, a variable word, or a record field.

## Messages

| When | Proposed text |
|------|---------------|
| Stop at a line | `Stopped at <FILE> line <n>, <PROCEDURE>` |
| Stop with no listing | `Stopped in segment <S>, procedure <n>, offset <o>` |
| Listing does not match | infobar: `This listing is from a different version of <FILE>. Casso is showing decompiled Pascal.` |
| Interpreter not recognized | console: `Casso doesn't recognize this Pascal interpreter, so the Pascal panes are empty.` |
| Listing found on disk | infobar: `Using the listing <NAME> from the disk.` |
| Procedure not decompiled | first line of the procedure's view: `Casso can't show this procedure as Pascal: <reason>.` |
| Pointer that can't be followed | `The pointer is NIL.` or `$<address> is outside the heap.` |
| Variable that isn't there | `<PROCEDURE> has no variable <NAME> in scope.` or `No listing has the variables of this procedure.` |
| Execution error | `Execution error <n>: <Apple's message> at <position>` |

Reasons for a procedure not decompiled: `its p-code was changed after it was
compiled`, `its p-code is damaged or encrypted`, `another compiler wrote it`,
`it has an instruction pattern Casso doesn't recognize`.

## Casso Explorer

A code file's preview gets a choice between "P-code" and "Pascal". Copy and
export write the view that is selected.

## Walkthrough

A "Pascal" tour in Help > Walkthroughs. It opens by itself the first time the
machine stops in a Pascal program, and its cards are about that program. Opened
from the menu with no Pascal program stopped, its cards are about a sample that
Casso includes as source, listing, and code file. The sample is put in the
panes and does not run, so no Apple Pascal disk is needed.
