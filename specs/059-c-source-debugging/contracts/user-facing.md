# Contracts: C Source-Level Debugging

## cc65 notice (approved wording)

With `<file>` the file's name without folders:

```text
<file> is a cc65 debug file. cc65 debug files have no types and no reliable locations for local variables, so C values aren't shown. You can step and set breakpoints by source line, and use functions and globals by name. For full C debugging, build with llvm-mos.
```

- Infobar: this text, a "Don't show again" button, and a close button. Shown
  the first time a path loads, unless hidden.
- Console reply and MCP reply to the load: this text as one line, after 035's
  load lines, every time.

## Loading

| Input | Result |
|-------|--------|
| ELF loaded as a program (menu, console load command, MCP) | Segments in memory, PC at `e_entry`, debug info loaded. The reply has the entry point and the count of functions and source files. |
| ELF loaded as a debug file | Debug info only. |
| ELF without DWARF 5 | Symbols only. Reply line: `<file> has no DWARF 5 debug info, so only its symbols are loaded. Build with -g for C debugging.` |
| Program loaded beside `<program>.elf` | The ELF loads as a debug file. |
| Code in memory differs from the ELF's code segments at the first stop in them | The file's C info is turned off. Console line (approved wording): `The program in memory doesn't match <file>, so its C debug info is off. Load the ELF that was built with this program.` |

## C expressions (watches and conditions)

Grammar, C precedence:

```text
primary   := identifier | integer-literal | char-literal | '$' hex | '@' register | '(' expr ')'
postfix   := primary { '[' expr ']' | '.' identifier | '->' identifier }
unary     := postfix | ('-' | '+' | '!' | '~' | '*' | '&') unary | '(' type-name ')' unary
binary    := * / %  + -  << >>  < <= > >=  == !=  &  ^  |  &&  ||
type-name := a typedef, struct, or base type from the program, with '*'s
```

Text is a C expression when a name in it is a C variable of the loaded
program; any other text goes to 035's evaluator. In a C expression numbers
are C's: `nnn` decimal, `0nnn` octal, `0xnnn` hex. `$nnnn` is also hex unless
the program has a variable with that exact name. Names resolve in this order
while the PC is in C code: local and parameter in the selected frame's scope,
file static, global, then 035's symbols. `RC0`-`RC31` and `RS0`-`RS15` are
registers. `@A`, `@X`, `@Y`, `@P`, `@S`, and `@PC` mean what they mean in 035. Calls and assignments are errors: "Function calls aren't
supported in watches." / "Assignments aren't supported in watches; edit the
value instead."

Error text in the value cell: `optimized out`, `not available`, `'<name>' isn't
in scope here`, `'<name>' has no member '<member>'`, `can't read memory at
$hhhh`.

Editing a value with no location (approved wording): "This value is a constant in the optimized
code, so it can't be edited." 

## Imaginary registers pane

Titled "Imaginary registers", which appears while llvm-mos info is loaded and
goes away otherwise (a pane the user closes stays closed until the next ELF load). Cells RC0-RC31
(byte) and RS0-RS15 (word, the pair RC2n:RC2n+1), as "RC5  $1F" and
"RS0  $BF00", in as many columns as fit the width, filled down a column then
across. The tip over RS0 is "RS0 (soft stack pointer)". A segmented control at
the top has the segments "RC (8-bit)", "RS (16-bit)" and "Both", Both by
default, and the choice is saved. Enter, F2 or a double-click edits a cell,
Escape cancels, and editing writes zero page. A changed value has the color of
a changed value in the Registers pane. The Registers pane has no RC or RS rows.

## Soft stack pane

Titled "Soft stack", which appears and goes away as the Imaginary registers pane does: one
heading per frame (function name, `inlined` marked), rows
`address  bytes  variable`, from RS0 to the top. The Stack pane has no soft
stack rows or Variable column.

## MCP

`registers` includes `rc` and `rs` maps while llvm-mos info is loaded. A new
read-only field `frames` in the stop reply lists C frames (function, file,
line, inlined).
