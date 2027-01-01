# User-Facing Contract: Pascal Source-Level Debugging

The owner approved all text here on 2026-12-31, and "P-code pane" on 2027-01-01.

## Panes

| Pane | Shows |
|------|-------|
| Source (035's) | the listing, or decompiled Pascal, with the marker and breakpoints |
| P-code | the running procedure's p-code, marker on the next instruction |
| Pascal registers | IPC, SP, MP, BASE, SEG, JTAB, NP, KP, and the current segment, procedure, and offset |
| Pascal stack | the intermediate values p-code instructions work on, newest first |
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
| `pascal registers`, `pascal stack` | print the interpreter's registers and its stack |
| `pascal variables [frame]` | lists the variables of a frame's procedure, 0 for the innermost |
| `pascal set <variable> <value>` | changes a variable, in the format its type is listed in; `:=` before the value is optional |
| `pascal set <register> <value>`, `pascal stack <index> <value>` | change a register or a stack word |
| `pascal step <6502 \| pcode \| line>` | sets the step unit |
| `pascal profile <procedures \| 6502>` | sets what the Profiler counts by |
| `pascal pcode [segment procedure]` | lists p-code |
| `pascal decompile [segment procedure]`, `pascal decompile <file>` | prints decompiled Pascal, of a procedure or of a code file |
| `pascal label <target> <identifier> [: type]`, `pascal label <target> : <type>` | adds or changes a label |
| `pascal label` | lists the labels |
| `pascal unlabel <target>` | removes a label |
| `bp pascal <file>:<line>`, `bp pascal <segment>.<procedure>[+offset]` | line and p-code instruction breakpoints |
| `bp pascal change <expression> [at <segment>.<procedure>] [in <hash>]` | stops at the line after one that changes a variable, a field, or an array element; `at` and `in` are the procedure that declares the variable, which a breakpoint gets when it is set |
| `bp pascal error [number]` | stops on an execution error |

`help pascal` lists each form. Replies follow 035's reply lines and JSON. A label's
`<target>` is a procedure, a variable word, or a record field, by the
decompiler's identifier or the label it has: `PROC2`, `<segment>.<procedure>`,
`PROC2.L3`, or `PROC2.L3.F1`. `VOLUME:FILE/` before it is a program that isn't
running.

## Expressions

A watch (`wa expr <expression>`) and the condition of a breakpoint can be a
Pascal expression, by the rules of the program's types: variables and their
parts, constants (`$1F` is hexadecimal), sets, the arithmetic, Boolean, and
relational operators, `IN`, and the functions `ABS`, `CHR`, `EOF`, `EOLN`,
`LENGTH`, `ODD`, `ORD`, `PRED`, `ROUND`, `SQR`, `SUCC`, and `TRUNC`. The right
side of `AND` and `OR` isn't evaluated when the left side has the result.

A condition of a Pascal breakpoint is a Pascal expression when it has a
variable of the program. In the condition of any other breakpoint, a register or
a symbol comes before a Pascal variable with the same identifier. A condition
with no value stops the machine once, with the reason.

## Apple ///

`pascal` prints "Apple /// Pascal 1.0", "1.1", or "1.2" as the interpreter. An
address in banked memory is `BANK<n>:$<address>` in `pascal segments` and in the
panes, as elsewhere in the debugger. In JSON a segment's `first` and `last` are
the 6502's addresses, and `firstBank` and `lastBank` are the banks. A file on a
SOS disk in a folder is `<VOLUME>:<FOLDER>/<FILE>`.

## Labels

"Label <identifier>..." on the menus of the source view, the P-code pane,
Locals, and the Call stack pane opens the "Pascal label" dialog, as Ctrl+K, L
does. The dialog has "Item" (what on the line to label), "Name", and
"Type", which a procedure doesn't have. Its buttons are "OK", "Remove label",
and "Cancel". A program with a listing has nothing to label.

## Menus

| Where | Items |
|-------|-------|
| A line of a listing or of decompiled Pascal | "Go to p-code", "Show decompiled Pascal" (a listing), "Add bookmark" or "Remove bookmark", "Label <identifier>..." (decompiled), and the breakpoint items |
| A p-code instruction | "Copy", "Go to Pascal source", "Add bookmark" or "Remove bookmark", "Label <identifier>...", and the breakpoint items |
| Debug > Step by | "6502 instruction", "P-code instruction", "Source line" |
| Breakpoints > New > Pascal | "Procedure or line...", "Variable change...", "Execution errors..." |

A bookmark in Pascal is at a p-code instruction, so it goes to its line in the
listing or in the decompiled text, whichever the program has.

## Breakpoint dialog

The title is "New Pascal breakpoint: <kind>". The first field and its hint are
"Procedure or line" with `DEMO.3, DEMO.3+14, or DEMO.TEXT:12`, "Variable" with
`COUNT, REC.NAME, or A[3]`, or "Error number" with `Any error`.

## MCP

The `pascal` tool has `show`: `where` (the default), `segments`, `registers`,
`stack`, `variables`, `pcode`, `decompile`, or `labels`. `frame` is for
`variables`; `segment` and `procedure` are for `pcode` and `decompile`. The
`step` tool's `unit` is `6502`, `pcode`, or `line`. `set_breakpoint` takes
`PASCAL <file>:<line>` and `PASCAL <segment>.<procedure>+<offset>`.

## Messages

| When | Proposed text |
|------|---------------|
| Stop at a line | `Stopped at <FILE> line <n>, <PROCEDURE>` |
| Stop with no listing | `Stopped in segment <S>, procedure <n>, offset <o>` |
| Listing does not match | infobar: `This listing is from a different version of <FILE>. Casso is showing decompiled Pascal.` |
| Interpreter not recognized | console: `Casso doesn't recognize this Pascal interpreter, so the Pascal panes are empty.` |
| Listing on disk does not match | infobar: `The listing <NAME> is from a different version of <FILE>. Casso is showing decompiled Pascal.` |
| Listing on disk is older | infobar: `The listing <NAME> is older than <FILE>. Casso is showing decompiled Pascal.` |
| Listing found on disk | infobar: `Using the listing <NAME> from the disk.` |
| Procedure not decompiled | first line of the procedure's view: `Casso can't show this procedure as Pascal: <reason>.` |
| Pointer that can't be followed | `The pointer is NIL.` or `$<address> is outside the heap.` |
| Variable that isn't there | `There is no variable <NAME> that <PROCEDURE> can use.` or `No listing has the variables of this procedure.` |
| Index out of range | `The index <n> is outside <low>..<high>.` |
| Condition that isn't BOOLEAN | `The condition is <type>, not BOOLEAN.` |
| Operator and types that don't fit | `Can't use <operator> with <type> and <type>.` |
| `AND` or `OR` of numbers | `AND needs BOOLEAN values. Put each comparison in parentheses.` |
| Expression with a syntax error | `A value is missing at column <n>.`, `] is missing at column <n>.`, and the like |
| Variable that changed | `<expression> changed from <old> to <new>, stopped at <FILE> line <n>, <PROCEDURE>` |
| Step into a 6502 procedure | `Stopped at the start of <PROCEDURE>, a 6502 procedure called at <position>` |
| Unit's variable with no known place | `Can't find the address of <variable>, a variable in a unit.` |
| Execution error | `Execution error <n>: <Apple's message> at <position>` |

Reasons for a procedure not decompiled: `its p-code was changed after it was
compiled`, `its p-code is damaged or encrypted`, `it was built with another compiler`,
`it has an instruction pattern Casso doesn't recognize`.

## Autos pane

With the P-code pane on screen, the Name cell of a word with no declared
variable is `word <n>` in a procedure, `global <n>` in the program,
`stack <n>` on the Pascal stack (0 is the top), or `$hhhh`. Its value is
`<decimal> ($hhhh)`. Its Type cell is "Parameter", "Local", "Global", "Stack",
or "Memory".

## P-code pane

The columns are "Heat", "Offset", "Bytes", "P-code", "Operand",
"Comment", and "Inputs and result". The toolbar is "P-code options", with "Show
heat", "Show comments", and "Show source code".

- View > "P-code" has "P-code 1" to "P-code 4".
- The walkthrough has a new sentence: "The Comment column shows what each
  instruction does, so you don't need to know p-code."
- The menu of an instruction has "Set next statement" and "Show next statement".
- Tip of the Heat heading: "How often the instruction ran, or its bytes were
  written. An instruction that hasn't run has no color."
- Color key: "Where the next instruction jumps to", "Jump that will be taken",
  "Jump that won't be taken".
- Tips of the arrows: "This jump will be taken", "This jump won't be taken",
  "This jump was taken".
- Tip of a jump: "Offset <n>", and "Line <n>: <text>" under it.
- Inputs: `<variable>=<value>`, `stack <n>=<value>`, `word <n>=<value>`,
  `global <n>=<value>`. Result: the same, "jump to <n>", or "no jump".

The comments. B is the value on top of the stack, and A is the one under it.

- `<v>` is one of these:
  - `<variable>`
  - `word <n>`
  - `word <n> of the enclosing procedure`
  - `word <n> of the procedure <n> levels out`
  - `global <n>`
  - `global <n> of segment <n>`
- `<type>` is "integers", "reals", "strings", "Booleans", "sets", or "values".
- `<array type>` is "byte arrays" or "word arrays".
- `<order>` is `<`, `<=`, `>`, or `>=`.
- "1 words" is "1 word".

- `Add <n> words to the address on top`
- `ATAN: pop a real, push its arctangent`
- `Breakpoint`
- `Call <procedure>`
- `Call procedure <n>`
- `Call procedure <n> of segment <n>`
- `Call standard procedure <n>`
- `Case <n>: go to <n>`
- `CASE: pop a value, jump to its case (<n> to <n>), or continue if there isn't one`
- `Convert the integer under the top real to a real`
- `COS: pop a real, push its cosine`
- `Do nothing`
- `Exit to the operating system`
- `EXIT: return from a procedure`
- `EXP: pop a real, push e to that power`
- `FILLCHAR: fill memory with a character`
- `HALT: stop the program`
- `IDSEARCH: look up a reserved word`
- `IORESULT: push the result of the last I/O`
- `Jump to <n>`
- `LN: pop a real, push its natural logarithm`
- `Load a segment from the disk`
- `LOG: pop a real, push its base 10 logarithm`
- `MARK: save where the heap ends`
- `MEMAVAIL: push the count of free words`
- `MOVELEFT: copy bytes, starting with the first`
- `MOVERIGHT: copy bytes, starting with the last`
- `NEW: allocate a variable on the heap`
- `Pop a Boolean, jump to <n> if it is FALSE`
- `Pop a Boolean, push its opposite`
- `Pop a packed array's address and an index, push the element's location (<n> to a word)`
- `Pop a packed field's location and a value, store the value there`
- `Pop a packed field's location, push its value`
- `Pop a real, push its absolute value`
- `Pop a real, push its negative`
- `Pop a real, push its square`
- `Pop a string and an address, store the string there (up to <n> characters)`
- `Pop a value and a set, push TRUE if the value is in the set`
- `Pop a value, push the set with only that member`
- `Pop an address and <n> words, store them there`
- `Pop an address and a value, store the value there`
- `Pop an address and an index, push the byte there`
- `Pop an address, an index, and a byte, store the byte there`
- `Pop an address, push the <n> words there`
- `Pop an address, push the word <n> words past it`
- `Pop an address, push the word there`
- `Pop an array's address and an index, push the element's address (<n> words each)`
- `Pop an integer, push it as a real`
- `Pop an integer, push its absolute value`
- `Pop an integer, push its negative`
- `Pop an integer, push its square`
- `Pop B, then A, push A - B`
- `Pop B, then A, push A / B`
- `Pop B, then A, push A AND B`
- `Pop B, then A, push A DIV B`
- `Pop B, then A, push A MOD B`
- `Pop B, then A, push A OR B`
- `Pop B, then A, push the set [A..B]`
- `Pop B, then A, push TRUE if A <order> B`
- `Pop into <v>`
- `Pop sets B, then A, push the members of A that aren't in B`
- `Pop sets B, then A, push TRUE if A has every member of B`
- `Pop sets B, then A, push TRUE if B has every member of A`
- `Pop the addresses of <array type> B, then A, push TRUE if A <order> B`
- `Pop the addresses of two <array type>, push TRUE if the arrays are equal`
- `Pop the addresses of two <array type>, push TRUE if the arrays are not equal`
- `Pop the source and destination addresses, copy <n> words`
- `Pop two <type>, push TRUE if they are equal`
- `Pop two <type>, push TRUE if they are not equal`
- `Pop two integers, jump to <n> if they are equal`
- `Pop two integers, jump to <n> if they are not equal`
- `Pop two integers, push their product`
- `Pop two integers, push their sum`
- `Pop two reals, push their product`
- `Pop two reals, push their sum`
- `Pop two sets, push the members in both`
- `Pop two sets, push the members in either`
- `Push <number>`
- `Push <v>`
- `Push a constant of <n> words`
- `Push NIL`
- `Push the address of <v>`
- `Push the address of the characters`
- `Push the address of the string`
- `PWROFTEN: pop an integer, push 10 to that power`
- `Release a segment's memory`
- `RELEASE: free the heap back to a mark`
- `Resize the set on top to <n> words`
- `Return`
- `Return a result (<n> words)`
- `ROUND: pop a real, push the nearest integer`
- `SCAN: look for a character`
- `SIN: pop a real, push its sine`
- `SQRT: pop a real, push its square root`
- `Stop with an error if the index is outside the string`
- `Stop with an error if the last I/O failed`
- `Stop with an error if the value is outside its limits`
- `TIME: read the clock`
- `TREESEARCH: look up an identifier in a tree`
- `TRUNC: pop a real, push its whole part`
- `UNITBUSY: push TRUE if a device is busy`
- `UNITCLEAR: reset a device`
- `UNITREAD: read from a device`
- `UNITSTATUS: get the status of a device`
- `UNITWAIT: wait for a device`
- `UNITWRITE: write to a device`

## Casso Explorer

A code file's preview gets a choice between "P-code" and "Pascal" on its
toolbar. Copy and export write the view that is selected. "Copy to folder with
options" has the same choice in a "Pascal code files:" row.

## Profiler

With the profile of a Pascal program, the Profiler's bar has a choice between
"Pascal procedures" and "6502 routines". A procedure is listed by its identifier,
or as `<segment> procedure <n>`. Its double-click opens its source. The tip of
"Top level" is `Top level: the cycles in code outside any Pascal procedure, such
as the boot ROM or a non-Pascal program.` In JSON, `by` is `procedures`
or `6502`, and a procedure's `address` is null and it has `segment`, `procedure`,
and `segmentHash`.

## Walkthrough

"Debugging Pascal" in Help > Walkthroughs. It opens by itself the first time the
machine stops in a Pascal program, and its cards are about that program. Opened
from the menu with no Pascal program stopped, its cards are about a sample that
Casso includes as a listing and compiled p-code. The sample is put in the
panes and does not run, so no Apple Pascal disk is needed. The cards are
"Debugging Apple Pascal", "Stepping in Pascal", "Procedures and functions",
"Locals", "P-code", "Pascal registers", and "Pascal stack". Their text is in
`DebuggerWalkthroughTopics.cpp`.
