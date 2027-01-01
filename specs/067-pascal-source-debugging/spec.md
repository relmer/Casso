# Feature Specification: Pascal Source-Level Debugging

**Feature Branch**: `067-pascal-source-debugging`

**Created**: 2026-12-29

**Status**: Ready for implementation

**Input**: User description: "We don't have source mode debugging for Pascal. Do it as a separate spec that can ship later."

This feature builds on spec 035 (the debugger) and ships after the `Debugger`
branch is on master. Its branch was cut from `Debugger`. The Apple /// part
also builds on spec 050 (the Apple ///), on the `050-Apple-III` branch.

## Clarifications

### Session 2026-12-29

- Q: Which Apple Pascal versions are in scope? → A: Apple Pascal 1.0, 1.1, 1.2, and 1.3 on the Apple II, and Apple /// Pascal under SOS.
- Q: Where does the debugger show p-code? → A: In a separate P-code pane. The Disassembly pane stays 6502, and the step unit gets a third choice: 6502 instruction, p-code instruction, or source line.
- Q: For a program with no listing, can the user add names? → A: Yes. The user can label a procedure, and give a variable word a name and a Pascal type. The labels are saved in the debug project.
- Q: Is profiling by Pascal procedure part of this spec? → A: Yes.
- Q: When may a procedure show as p-code in place of decompiled Pascal? → A: Only when its p-code was altered, encrypted, or damaged, came from another compiler, or has a pattern Casso does not recognize. Every unaltered procedure that Apple's Pascal compiler wrote must decompile.
- Q: Is p-code the source level for a program with no listing? → A: No. Casso decompiles the p-code into Pascal, and that text is the program's source view. The P-code pane is a view between the 6502 disassembly and the Pascal.

### Session 2026-12-30

- Q: Where do Apple's Pascal disks come from? → A: `scripts/FetchStockDisks.ps1` downloads every version in scope. The owner supplies none.
- Q: What do the scenario tests need? → A: The checked-in fixtures: each fixture program's source, and the listing and code file each version's compiler wrote for it. No scenario test runs a Pascal compiler. Only the fixture script does.
- Q: Where does a scenario test that runs a fixture program get Apple's interpreter and operating system? → A: From the system disk that `scripts/FetchStockDisks.ps1` downloaded. The test adds the checked-in code file to a disk built in memory, and fails when the system disk is absent.
- Q: What does the debugger do for an interpreter that is not in its table? → A: It searches memory for the fetch loop's instruction pattern and reads the register locations from the code it finds. If the search fails, the Pascal panes are empty and the console has one line with the reason.
- Q: How far does the check of a listing against its code go? → A: After the length, offset, and date checks, Casso compares each listing line with the p-code it maps to: its constants, the variables it reads and writes, and the procedures it calls. A line that disagrees fails the listing.
- Q: Which fixture programs are compiled with which versions? → A: Every fixture program with every version in scope, and every scenario test runs on each.
- Q: What does the Pascal tour need when the machine has no Apple Pascal system disk? → A: Nothing. The tour opens the first time the user stops in a Pascal program, so that program's interpreter is running. From Help > Walkthroughs with no Pascal program stopped, the sample is put in the panes as 053's other samples are, and nothing runs.
- Q: Which Apple /// Pascal versions are in scope? → A: All three: 1.0, 1.1, and 1.2, each with fixtures from its compiler.

## Background

Casso debugs assembly, C, and Applesoft BASIC at the source level, but not
Apple Pascal. Apple Pascal compiles to p-code, and a 6502 program, the
interpreter, runs the p-code. In the debugger today, a Pascal program looks
like the interpreter: every step is a 6502 instruction of Apple's code, the
call stack is the interpreter's, and no pane has anything of the Pascal program
in it.

Two things in Casso already apply. Casso reads Apple Pascal disks, and Casso
Explorer disassembles p-code.

Apple Pascal has no debug file. The compiler's listing takes its place: with
the listing option on, the compiler writes every source line beside its
segment number, procedure number, and offset. That is enough for lines,
procedures, and variables.

A program with no listing, such as a commercial game, has no source to show.
For it, Casso decompiles the p-code into Pascal. Apple's compiler does not
optimize, so p-code follows the source's structure closely, and the statements
and expressions can be rebuilt from it. The identifiers and most of the types
are gone, so the decompiled text has generated names until the user labels
them.

The debugger then has three levels for any Pascal program: 6502 instructions
of the interpreter, p-code, and Pascal source, which is the compiler's listing
or the decompiled text.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Step and stop by Pascal line (Priority: P1)

A developer compiles a Pascal program with the listing option on, runs it in
Casso, and opens the debugger. The source view shows the program's Pascal text
with a marker on the line that runs next. The developer sets a breakpoint on a
line, runs to it, and steps into, over, and out of procedures a line at a time.

**Why this priority**: Stopping on a line and stepping by line is the core of
source debugging. Every other story depends on knowing which line is running.

**Independent Test**: Run the fixture program with its listing loaded, set a
breakpoint on a line inside a procedure, and compare the lines that each kind
of step stops on with the expected list.

**Acceptance Scenarios**:

1. **Given** a running Pascal program with a listing, **When** the user pauses,
   **Then** the source view shows the Pascal text with the marker on the line
   that runs next, and the status bar shows the procedure and line.
2. **Given** a breakpoint on a line, **When** the program gets to that line,
   **Then** the machine stops before the line's first p-code instruction runs,
   and the stop message has the procedure's name and the line number.
3. **Given** a stop on a line that calls a procedure, **When** the user steps
   over, **Then** the next stop is the following line of the same procedure;
   **and when** the user steps into, **Then** the next stop is the first line
   of the called procedure.
4. **Given** a stop inside a procedure, **When** the user steps out, **Then**
   the next stop is in the caller, after the call.
5. **Given** a stop, **When** the user steps back by line with 035's history,
   **Then** the marker moves to the line that ran before.
6. **Given** a line with no code, such as a comment or a declaration, **When**
   the user sets a breakpoint on it, **Then** the breakpoint moves to the next
   line that has code, as 035's source breakpoints do.

---

### User Story 2 - See the Pascal call stack and variables (Priority: P1)

At a stop, the Call stack pane lists the Pascal procedures that are active,
innermost first. Locals shows the selected procedure's parameters and
variables with Pascal types and values. Records, arrays, and pointers expand.
Globals, and the variables of enclosing procedures, are available by name in
Watches.

**Why this priority**: A user at a stop wants to know two things: where the
program is, and what its values are. Values with types need the same listing
and the same knowledge of the p-machine as Story 1, so they ship together.

**Independent Test**: Stop in the fixture's innermost procedure and compare
every parameter, local, enclosing-procedure variable, and global with memory
read directly.

**Acceptance Scenarios**:

1. **Given** a stop in a procedure that another procedure called, **Then** the
   Call stack pane lists both, and the program's main body, each with the line
   it is at.
2. **Given** a recursive procedure stopped at its third activation, **Then**
   the Call stack pane lists three frames for it, and selecting each one shows
   that activation's parameters and locals.
3. **Given** a stop, **Then** Locals lists each parameter and local variable
   with its Pascal type and value: integers in decimal, `BOOLEAN` as `TRUE` or
   `FALSE`, `CHAR` as a character, an enumeration as its identifier, `REAL` as
   Pascal writes it, and a `STRING` as its text.
4. **Given** a record, an array, a set, or a pointer in Locals, **When** the
   user expands it, **Then** the record's fields, the array's elements, the
   set's members, or the value the pointer points at appear, each with its
   type.
5. **Given** a `VAR` parameter, **Then** it shows the value of the variable it
   refers to, and editing it changes that variable.
6. **Given** a nested procedure, **Then** the variables of each enclosing
   procedure are available as watches by name, with the values of the
   activation that the nested procedure was called from.
7. **Given** a variable in Locals or Watches, **When** the user edits its
   value, **Then** the new value is written to memory and the next read shows
   it.
8. **Given** the pointer over a variable in the source view at a stop,
   **Then** a tip shows its value.

---

### User Story 3 - Debug at the p-code level (Priority: P1)

Under the Pascal source, every program has a p-code level, with or without a
listing. A P-code pane lists the current procedure's instructions with a marker
on the one that runs next, and panes show the p-machine's registers and
evaluation stack. The user steps by p-code instruction, sets a breakpoint on an
instruction, and reads the call stack by segment and procedure number.

**Why this priority**: This level underlies Stories 1, 2, and 3a, since a line
is a range of p-code. It is also the only view of a procedure Casso cannot
decompile.

**Independent Test**: Run the fixture program with no listing loaded, stop in
it, and compare the P-code pane, the registers, the stack, and the call stack
with the code file's bytes and with memory.

**Acceptance Scenarios**:

1. **Given** a running Pascal program with no listing, **When** the user
   pauses, **Then** the P-code pane lists the instructions of the procedure
   that is running, with a marker on the next one, and the heading has the
   segment's name and the procedure's number.
2. **Given** a stop, **When** the user steps by p-code instruction, **Then**
   one p-code instruction runs, however many 6502 instructions the interpreter
   needs for it.
3. **Given** a p-code instruction in the P-code pane, **When** the user sets a
   breakpoint on it, **Then** the machine stops before that instruction runs.
4. **Given** a stop, **Then** the Call stack pane lists each active procedure
   by segment name and procedure number, with the offset it is at.
5. **Given** a stop, **Then** the Pascal registers pane shows the p-machine's
   registers, and the Pascal stack pane shows the words on the evaluation
   stack, the top first.
6. **Given** a stop in a procedure with no listing, **Then** Locals lists its
   parameters and locals under generated names, each with the type Casso
   worked out, or as a word by offset where Casso worked out no type.
7. **Given** a program with a listing for some of its units only, **Then** the
   source view shows the listing for those units and decompiled Pascal for
   the others.
8. **Given** a procedure with no listing, **When** the user gives it a label,
   **Then** the P-code pane, the Call stack pane, the Breakpoints pane, the
   Profiler, and stop messages show the label in place of the procedure's
   number.
9. **Given** a parameter or local word in Locals, a global word, or a field
   of a record, **When** the user gives it a name and a Pascal type, **Then**
   it shows under that name with a value of that type, and Watches accepts
   the name.
10. **Given** labels the user added, **When** Casso closes and the same program
    runs again, **Then** the labels are there, from the debug project.

---

### User Story 3a - Debug a program with no listing as Pascal (Priority: P1)

Someone studying a commercial program has only the disk. The source view shows
Pascal that Casso decompiled from the program's p-code: procedures, `IF`,
`WHILE`, `REPEAT`, `FOR`, and `CASE` statements, assignments, expressions, and
calls. The user sets breakpoints on its lines, steps by line, and reads
variables, as with a listing. Labels the user adds replace the generated names
everywhere in the text.

**Why this priority**: P-code is not source. Most Apple Pascal programs in
existence have no listing, so for them this story is the source-level
debugger.

**Independent Test**: Decompile each fixture code file with no listing and
compare the text with the checked-in expected text. Then repeat Story 1's
stepping test on the decompiled text. The fixture script, not a test, compiles
the expected text with Apple Pascal and compares the new code file's p-code
with the original's.

**Acceptance Scenarios**:

1. **Given** a running Pascal program with no listing, **When** the user
   pauses, **Then** the source view shows decompiled Pascal for the procedure
   that is running, with the marker on the line that runs next.
2. **Given** decompiled text, **Then** breakpoints on its lines, steps by
   line, the call stack, and the stop message work as in Story 1, and every
   line maps to the p-code it was made from.
3. **Given** a procedure's decompiled text, **Then** each loop, branch, and
   `CASE` in it is the structured statement, with no `GOTO` except where the
   p-code has a jump that no structured statement produces.
4. **Given** decompiled text, **Then** a variable has a generated name from
   its place, such as a parameter, a local, or a global with its number, and a
   type worked out from how the code uses it: integer, Boolean, character,
   string, real, set, pointer, array, or record with numbered fields.
5. **Given** a label the user adds to a procedure, a variable, or a record
   field, **Then** every use in the decompiled text shows the label, and a
   type the user sets replaces the one Casso worked out.
6. **Given** a call to one of the system's standard procedures, such as
   `WRITELN`, **Then** the text shows it by that name.
7. **Given** a procedure Casso cannot decompile, **Then** the source view
   shows that procedure's p-code in place of Pascal, with the reason, and the
   rest of the program is decompiled.
8. **Given** a line of decompiled text, **When** the user chooses to see its
   p-code, **Then** the P-code pane shows the instructions the line was made
   from; **and given** an instruction in the P-code pane, **Then** the user
   can go to its line.
9. **Given** a code file on a disk, **When** the user opens it in Casso
   Explorer, **Then** the preview offers the decompiled Pascal beside the
   p-code listing, and the text can be copied out as a file.

---

### User Story 4 - Watch Pascal expressions and stop on a condition (Priority: P2)

The user types a Pascal expression into Watches, such as `SCORES[I]` or
`HEAD^.NEXT^.NAME`, and reads its value and type. A breakpoint's condition is a
Pascal expression. A data breakpoint stops the program when a Pascal variable
changes.

**Why this priority**: Expressions make variables practical in a real
program. They need Story 2's variables first.

**Independent Test**: At a stop in the fixture program, evaluate a list of
expressions and compare each with the expected value and type.

**Acceptance Scenarios**:

1. **Given** a stop, **When** the user adds a watch with an array index, a
   field, a pointer dereference, arithmetic, a comparison, or a Boolean
   operator, **Then** its value and type are as Pascal would compute them.
2. **Given** a line breakpoint with the condition `I = 10`, **Then** the
   machine stops on that line only while `I` is 10.
3. **Given** a breakpoint on the variable `TOTAL` changing, **When** a line
   assigns to it, **Then** the machine stops after that line, and the stop
   message has the old value and the new one.
4. **Given** an expression that cannot be evaluated, such as an index out of
   range or a `NIL` pointer dereferenced, **Then** the watch shows the reason
   in place of a value.
5. **Given** an identifier that a local and a global share, **Then** the watch
   reads the one in scope at the selected frame, as Pascal's scope rules do.

---

### User Story 5 - Stop on a Pascal execution error (Priority: P2)

When a Pascal program divides by zero, indexes out of range, or fails an I/O
check, the system prints an error with a segment, a procedure, and an offset,
and the program ends. With this breakpoint on, the debugger stops at the
failing line first, with the program's variables intact.

**Why this priority**: An execution error is the most common reason to open a
debugger on a Pascal program, and the system's message has three numbers
that take a listing and patience to decode.

**Independent Test**: Run the fixture program's error cases and compare each
stop's line and message with the expected ones.

**Acceptance Scenarios**:

1. **Given** the breakpoint on Pascal execution errors, **When** a line fails
   a range check, **Then** the machine stops with the marker on that line, and
   the stop message has the error's text as Apple Pascal prints it.
2. **Given** that stop, **Then** the call stack and variables are those of the
   failing procedure, not the system's error handler.
3. **Given** a program with no listing, **Then** the marker is on the failing
   line of the decompiled text, the P-code pane's marker is on the failing
   instruction, and the stop message has the segment, procedure, and offset.
4. **Given** the breakpoint is off, **Then** the program fails as it does
   with no debugger.

---

### User Story 6 - Debug programs with segments and units (Priority: P2)

Larger Pascal programs use segment procedures, which load from disk when
called, and units, which compile separately and can come from a library. The
user loads a listing for each compilation, sets breakpoints anywhere, and the
breakpoints work whether or not the segment is in memory at the time.

**Why this priority**: Any program of real size uses these. Stories 1 to 3
work on a one-segment program without them.

**Independent Test**: Run the fixture with a segment procedure and a unit, set
a breakpoint in each before it loads, and check that each stops.

**Acceptance Scenarios**:

1. **Given** a breakpoint on a line in a segment that is not in memory,
   **When** the segment loads and the line runs, **Then** the machine stops.
2. **Given** a program that uses a unit with a listing, **When** the user
   steps into one of the unit's procedures, **Then** the source view shows the
   unit's text.
3. **Given** a program that calls a library unit with no listing, **When** the
   user steps into it, **Then** the source view shows the procedure's
   decompiled Pascal; **and when** the user steps over the call by line,
   **Then** the next stop is the following line.
4. **Given** two programs on a disk that use the same segment and procedure
   numbers, **Then** a breakpoint in one does not stop the other.
5. **Given** a procedure written in assembly, **When** the user steps into the
   call, **Then** the next stop is the procedure's first 6502 instruction, and
   035's disassembly and source views apply; **and when** it returns, **Then**
   stepping by line continues in the Pascal caller.

---

### User Story 7 - Get the listing with no extra work (Priority: P2)

The developer edits, compiles, and runs inside Apple Pascal in the emulator.
The compiler writes the listing to the Pascal disk. Casso finds it there, so
the debugger has the program's source after each compile, and the user loads
no file. A listing on the host loads the way 035's debug files do.

**Why this priority**: The edit, compile, and run loop happens inside the
emulated machine, so a debug file that the user must copy out after every
compile would make the feature tedious.

**Independent Test**: Put a fixture's checked-in code file and listing on a
Pascal disk built in memory, run the program, and check that the source view
has the listing's text. Replace both with the checked-in second build of the
same program, which has one line changed, and check again.

**Acceptance Scenarios**:

1. **Given** a Pascal disk with a code file and the listing the same compile
   wrote, **When** the program runs, **Then** the debugger uses the listing
   with no action from the user.
2. **Given** a listing in a host file, **When** the user loads it wherever
   035 loads a debug file, **Then** the debugger uses it, and the debug
   project includes it at the next launch.
3. **Given** a listing that does not match the code that is running, because
   the program was compiled again without one, **Then** the debugger does not
   use it for lines or variables, an infobar shows the reason, and the source
   view shows decompiled Pascal.
4. **Given** the program is compiled again with a listing, **When** it runs,
   **Then** the debugger uses the new listing, and each line breakpoint is on
   the line number it was set on.

---

### User Story 8 - Profile by Pascal procedure (Priority: P3)

The Profiler shows where a Pascal program spends its cycles by Pascal
procedure, in place of the interpreter's 6502 routines.

**Why this priority**: Without this, the profile of every Pascal program is a
profile of Apple's interpreter, which is the same for all of them.

**Independent Test**: Profile the fixture's two loops, one several times
longer than the other, and compare the procedures' shares with the expected
ones.

**Acceptance Scenarios**:

1. **Given** a profile of a running Pascal program, **Then** the routines are
   the Pascal procedures, by name where a listing has them and by segment and
   procedure number elsewhere, and the flame graph nests them by caller.
2. **Given** that profile, **When** the user chooses 6502 routines from the
   Profiler's bar, **Then** the profile is by the interpreter's 6502 routines,
   as it is today.
3. **Given** a procedure in the profile, **When** the user double-clicks it,
   **Then** the source view shows it, in the listing or in decompiled Pascal.

---

### User Story 9 - Debug Pascal on the Apple /// (Priority: P2)

A developer runs Apple /// Pascal 1.0, 1.1, and 1.2 under SOS on Casso's Apple ///. Everything
in Stories 1 to 8 works there as on the Apple II.

**Why this priority**: Apple /// Pascal was that machine's main development
system, so a debugger for the Apple /// is incomplete without it. It depends on
050's machine, which is why it is not P1.

**Independent Test**: Run the Apple /// fixture program with its listing,
and repeat Story 1's, Story 2's, and Story 3's tests on it.

**Acceptance Scenarios**:

1. **Given** any of the three Apple /// Pascal versions running a program
   with a listing, **Then**
   breakpoints, steps by line, the call stack, and variables work as in
   Stories 1 and 2.
2. **Given** a program with no listing, **Then** the P-code pane, the Pascal
   registers pane, and the Pascal stack pane work as in Story 3, with the
   Apple /// p-machine's instructions and registers.
3. **Given** a program whose code or data is in the Apple ///'s extended
   memory, **Then** the panes read it there.

---

### User Story 10 - Learn it from a walkthrough and a sample (Priority: P3)

The first time a user stops in a Pascal program, the Pascal tour opens on
that program, as 053's other tours open the first time the user gets to their
feature. The tour is also in Help > Walkthroughs. Opened from there with no
Pascal program stopped, its cards are about a sample program that Casso puts
in the panes.

**Why this priority**: 053's walkthroughs are how the other source debuggers
are taught, so Pascal gets one too. It depends on every other story.

**Independent Test**: Run the walkthrough from start to finish and check each
card's anchor and text on screen.

**Acceptance Scenarios**:

1. **Given** walkthroughs turned on and the Pascal tour not yet seen, **When**
   the machine first stops in a Pascal program, **Then** the Pascal tour
   opens and visits the source view, the call stack, Locals, the
   P-code pane, and the Pascal registers and stack panes, each with that
   program in it.
2. **Given** no Pascal program stopped, **When** the user chooses the Pascal
   tour from Help > Walkthroughs, **Then** the same panes have the sample
   program in them, stopped at a line. The machine is not changed, nothing
   runs, and no Apple Pascal disk is needed.
3. **Given** the checked-in sample's source, **When** the fixture script runs,
   **Then** it produces the same code file and listing that are checked in.

---

### Edge Cases

- A line with several statements has one position, so a step by line runs all
  of them.
- The compiler writes some of a statement's code after later lines, such as a
  `FOR` loop's increment. A step from the loop's last line goes to the loop's
  first line.
- `EXIT` ends a procedure, or several, from anywhere inside. Step over and
  step out stop in whichever procedure runs next.
- A segment can load at a different address each time. Breakpoints and the
  marker follow it.
- On a 128K system, Apple Pascal 1.2 and 1.3 put code in auxiliary memory. The
  P-code pane and breakpoints work there as in main memory.
- The system's parts, such as the filer, the editor, and the compiler, are
  p-code programs. Each debugs as decompiled Pascal while it is running.
- A variant record shows the fields of every variant.
- A pointer that is `NIL`, or that points outside the heap, shows that in
  place of the value it points at.
- A packed record or packed array shows each field or element by the bits the
  compiler packed it into.
- A file variable shows whether the file is open, its end-of-file and
  end-of-line states, and its buffer variable.
- A state saved in the middle of a Pascal program restores with the marker,
  call stack, and breakpoints as they were.
- An include file's lines appear in the listing, so they appear in the source
  view in the order the compiler read them.
- Apple FORTRAN and Apple Pilot run on the same p-machine. Their programs
  debug at the p-code level.
- A commercial program runs on the interpreter on its disk, which is one of
  Apple's run-time builds or the publisher's changed copy of one. Casso
  recognizes each one in FR-001c.
- With an interpreter that is not in Casso's table, Casso searches for it
  (FR-001d). If the search fails, the Pascal panes are empty, and the console
  has one line with the reason.

## Requirements *(mandatory)*

### Functional Requirements

**Recognizing Pascal**

- **FR-001**: Casso MUST recognize the Apple Pascal 1.0, 1.1, 1.2, and 1.3
  interpreters on every Apple II machine it emulates, in the 64K and 128K
  versions, and find the p-machine's registers, the loaded segments, and the
  p-code instruction that runs next.
- **FR-001a**: Casso MUST do the same for the interpreters of Apple /// Pascal
  1.0, 1.1, and 1.2 under SOS on the Apple ///, including code and data in
  extended memory.
- **FR-001b**: The P-code pane MUST disassemble each version's p-code with
  that version's instructions.
- **FR-001c**: Casso MUST also recognize the run-time interpreters that Apple
  licensed for distribution with a program, and the interpreters on the
  commercial programs the tests use: Wizardry I, II, and III.
- **FR-001d**: For an interpreter that is not in its table, Casso MUST search
  memory for the fetch loop's instruction pattern and take the fetch address
  and the register locations from the code it finds. An interpreter found this
  way MUST debug as one in the table does. If the search fails, FR-002
  applies.
- **FR-002**: While no recognized interpreter is running, every pane, command,
  and menu item of this feature MUST be disabled or empty, and 035 MUST work as
  it does today.
- **FR-003**: Casso MUST identify which code file each loaded segment came
  from, so that listings and breakpoints apply to that program alone.

**P-code level**

- **FR-010**: A P-code pane MUST list the instructions of the procedure that
  is running, each with its offset, bytes, mnemonic, and operand, with a marker
  on the next one. The pane MUST follow the selected call stack frame.
- **FR-011**: The step unit MUST have three choices while Pascal is running:
  6502 instruction, p-code instruction, and source line. Step into, over, out,
  and back MUST go by the chosen unit.
- **FR-012**: A breakpoint MUST be settable on a p-code instruction by code
  file, segment, procedure, and offset. It MUST stop before the instruction
  runs.
- **FR-013**: The Call stack pane MUST list the active Pascal procedures,
  innermost first, from the p-machine's activation records.
- **FR-014**: A Pascal registers pane MUST show the p-machine's registers, and
  a Pascal stack pane MUST show the evaluation stack. Both MUST be editable, as
  035's Registers and Stack panes are.
- **FR-015**: When no listing has a procedure, Locals MUST list its
  parameters and locals under the decompiled text's names and types, and as a
  word by offset where Casso worked out no type.
- **FR-016**: A breakpoint in a segment that is not in memory MUST apply when
  the segment loads.

**Labels**

- **FR-017**: The user MUST be able to label a procedure that no listing has.
  Every place that shows the procedure MUST show the label.
- **FR-018**: The user MUST be able to give a parameter word, a local word, a
  global word, or a field of a record a name and a Pascal type. Locals and
  Watches MUST then treat it as a variable or field of that type.
- **FR-019**: The user's labels MUST be saved in the debug project, by code
  file, and MUST be editable and removable. A listing's names take their
  place when a listing loads.

**Decompiled Pascal**

- **FR-090**: Casso MUST decompile a code file's p-code into Pascal text, a
  procedure at a time, for every version in scope.
- **FR-091**: The decompiled text MUST use structured statements for the
  loops, branches, and `CASE` statements the compiler writes, and expressions
  in Pascal's syntax with only the parentheses that precedence needs.
- **FR-092**: Every line of decompiled text MUST map to the p-code it was made
  from, so that the marker, line breakpoints, and steps by line work on it as
  on a listing.
- **FR-093**: Casso MUST work out a type for each variable from how the code
  uses it. A generated name MUST indicate what the variable is and where.
- **FR-094**: The user's labels and types MUST replace the generated ones
  everywhere in the text, at once, without changing which line a breakpoint is
  on.
- **FR-095**: Every procedure that Apple's Pascal compiler wrote, and that
  nothing altered afterward, MUST decompile. A jump that fits no structured
  statement, such as a `GOTO` out of nested loops, MUST decompile as a `GOTO`.
- **FR-095a**: A procedure MUST show as p-code, with the reason, only when its
  p-code was altered after the compile, is encrypted or damaged, came from
  another compiler such as Apple FORTRAN, or has a pattern Casso does not
  recognize. It MUST NOT stop the rest of the program from being decompiled,
  and Casso MUST NOT show Pascal it is unsure of for it.
- **FR-096**: For the fixture programs, compiling the decompiled text with
  the Apple Pascal version that compiled the original MUST produce the same
  p-code. The fixture script makes this check, and the tests compare the
  decompiled text with the expected text that passed it.
- **FR-097**: With a listing loaded for a code file, the listing MUST be the
  source, and the decompiled text MUST be available as another view.
- **FR-098**: Casso Explorer's preview of a code file MUST offer the
  decompiled Pascal, and MUST be able to copy it out as text.
- **FR-099**: Assembly procedures in a code file MUST show as 6502
  disassembly in the decompiled text's place.

**Listings**

- **FR-020**: Casso MUST read the listing the Apple Pascal compiler writes and
  take from it each line's text, segment, procedure, and offset, and each
  declaration's data offset.
- **FR-021**: Casso MUST find a listing on a mounted Pascal disk and match it
  to a code file, and MUST read it again after the file changes.
- **FR-022**: A listing MUST also load from a host file wherever 035 loads a
  debug file: the menu, the console, the debug project, and MCP.
- **FR-023**: Casso MUST check a listing against the code it is matched to:
  each procedure's code length and data size, each line's offset against the
  instruction boundaries, and, for a listing on a Pascal disk, its date
  against the code file's. A listing that fails the check MUST NOT be used,
  and an infobar MUST show the reason.
- **FR-023a**: Casso MUST then compare each code line of the listing with the
  p-code the line maps to: the constants, the variables read and written, and
  the procedures called. A line that disagrees fails the listing. A procedure
  that Casso cannot decompile (FR-095a) gets FR-023's checks only.
- **FR-024**: A program MAY have a listing for each compilation: the program
  and each unit.

**Source level**

- **FR-030**: The source view MUST show a listing's Pascal text with syntax
  coloring, with a marker on the line that runs next, and MUST follow the
  selected call stack frame.
- **FR-031**: A breakpoint MUST be settable on a source line. One on a line
  with no code MUST move to the next line that has code.
- **FR-032**: Step into, over, and out by source line MUST stop only at the
  start of a line. Step over MUST run a called procedure to its return,
  whether or not that procedure has a listing.
- **FR-033**: The stop message, the status bar, the Call stack pane, and the
  Breakpoints pane MUST show a Pascal position as procedure name and line
  where a listing has it, and as segment, procedure number, and offset
  elsewhere.

**Variables**

- **FR-040**: Casso MUST work out each variable's type and place from the
  declarations in the listing: `INTEGER`, long integers, `REAL`, `BOOLEAN`,
  `CHAR`, `STRING`, enumerations, subranges, sets, arrays, records with
  variants, pointers, files, and the packed forms of arrays and records.
- **FR-041**: Locals MUST list the selected frame's parameters and locals with
  type and value. Records, arrays, sets, and pointers MUST expand.
- **FR-042**: Globals, and the variables of each enclosing procedure, MUST be
  available as watches by name.
- **FR-043**: A `VAR` parameter MUST show, and edit, the variable it refers to.
- **FR-044**: Editing a value MUST write memory in the variable's format.
  Text that is not a value of the variable's type MUST NOT be written.
- **FR-045**: Resting the pointer on a variable in the source view at a stop
  MUST show its value in a tip.
- **FR-046**: The Autos pane MUST list what the code on screen uses at the
  stop: a source line's variables with a C or Pascal source on screen, a p-code
  instruction's variable and stack values with the P-code pane, a BASIC
  statement's variables with the BASIC program, and a 6502 or Z80 instruction's
  registers, flags, and memory with a disassembly view. With several of them on
  screen it MUST list the rows of each, and a variable once. A disassembly view
  with its source code shown counts as both. The rows MUST follow a change of
  tab at the same stop. With no code on screen the last choice stays, and a
  stop in none of the code on screen MUST list the instruction's rows. This
  replaces 035's rule that a C line's rows take the place of the instruction's.
- **FR-047**: In the P-code pane, the next instruction's row MUST have the
  values it uses and its result, as the disassembly has for a 6502 instruction.
  A result that isn't worked out, such as a call's, MUST be left blank.
- **FR-048**: Each row of the P-code pane MUST have a comment with what the
  instruction does in plain words, with the variable's or procedure's
  identifier when there is one. A toolbar button MUST turn the comments off,
  and the pane's tips have them then.
- **FR-049**: The P-code pane MUST have what the disassembly has: a row with
  each Pascal line above its instructions, syntax colors, the heat column, an
  arrow to where the next instruction jumps and a dotted one from the jump the
  last step took, tips for operands, and a color key. Dragging the next
  instruction's arrow to another instruction, or "Set next statement", MUST set
  IPC. Up to four views can be open, and each after the first has its procedure
  until another is selected in it. The toolbar MUST turn the source lines and the heat
  column on and off.

**Expressions and conditions**

- **FR-050**: Watches and breakpoint conditions MUST accept Pascal
  expressions: identifiers by Pascal's scope rules, array indexes, fields,
  pointer dereferences, the arithmetic, comparison, set, and Boolean
  operators, and constants as Pascal writes them.
- **FR-051**: A data breakpoint MUST be settable on a Pascal variable, a
  field, or an array element, and stop after the line that changes it, with
  the old and new values in the stop message.
- **FR-052**: An expression that cannot be evaluated MUST show the reason in
  place of a value, and a condition that cannot be evaluated MUST stop the
  machine once with that reason.

**Execution errors**

- **FR-060**: A breakpoint on Pascal execution errors MUST stop the machine at
  the failing instruction, before the system's handler runs, with the error's
  text in the stop message.

**Profiler**

- **FR-070**: The Profiler MUST be able to count by Pascal procedure while a
  Pascal program runs, with the call tree and flame graph by Pascal caller,
  and MUST offer the 6502 routines as the other choice.

**The rest of the debugger**

- **FR-080**: Every action of this feature MUST have a console command and be
  available over MCP, as 035's actions are.
- **FR-081**: History, reverse stepping, bookmarks, saved states, and the debug
  project from 035 MUST work with every view this feature adds.
- **FR-082**: Every pane and dialog of this feature MUST be usable with the
  keyboard alone.
- **FR-083**: The debugger's walkthroughs MUST include a Pascal tour, and the
  debugger reference MUST have a section on the feature. The tour MUST open
  the first time the machine stops in a Pascal program, and from Help >
  Walkthroughs.
- **FR-083a**: With no Pascal program stopped, the tour MUST put a sample
  program in the panes: its listing, its p-code, and a stopped p-machine with
  a call stack and variables. The sample MUST NOT need an Apple Pascal disk or
  contain Apple's code, and MUST NOT change the machine.
- **FR-084**: With the debugger closed, or with no Pascal breakpoint set, a
  Pascal program MUST run at the speed it does today.
- **FR-085**: A fixture script MUST rebuild every checked-in code file and
  listing from its source with each version's compiler, and MUST make FR-096's
  check. It is the only thing that runs a Pascal compiler.
- **FR-086**: `scripts/FetchStockDisks.ps1` MUST download the system disks of
  every version in scope and the commercial programs the tests use.
- **FR-087**: The scenario tests MUST use the checked-in sources, listings,
  code files, and expected decompiled text. A test that runs a program takes
  the interpreter and operating system from a downloaded system disk, and
  fails when the disk is absent.
- **FR-088**: Every fixture program MUST be compiled with every version in
  scope, and every scenario test of this feature MUST run on each version.

### Key Entities

- **Code file**: an Apple Pascal `.CODE` file: its segments, and each
  segment's procedures with their sizes.
- **Listing**: the compiler's listing of one compilation: lines of source
  text, each with a segment, a procedure, and an offset.
- **Pascal position**: a code file, a segment, a procedure, and an offset;
  with a listing, also a line.
- **Frame**: one activation of a procedure, with its parameters and locals,
  the frame that called it, and the frame of the enclosing procedure.
- **Pascal variable**: an identifier with a type, a scope, and a place in a
  frame, in the globals, or on the heap.
- **User label**: a name the user gave a procedure, or a name and type the
  user gave a variable word or a record field, in a code file with no listing.
- **Decompiled text**: Pascal that Casso made from a code file's p-code, with
  the p-code range of each line.
- **Pascal breakpoint**: one of four triggers: a line, a p-code instruction, a
  variable change, or an execution error.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: For the fixture programs, a step by line from the first line to
  the last visits the expected lines in the expected order, with no line
  missed and none added.
- **SC-002**: For the fixture programs, the value of every variable of every
  supported type equals the value read directly from memory, at every stop
  the tests make.
- **SC-003**: A user who compiles a program with a listing inside the emulator
  gets Pascal source in the debugger with no step outside the emulator.
- **SC-004**: No listing that fails the checks of FR-023 and FR-023a is used,
  across the mismatch cases the tests make, and every matching listing is
  used. The cases include an edit that changes a procedure's code length, one
  that changes its data size, a listing dated before its code file, and edits
  of the same length: a constant, a variable, and a called procedure changed
  for another.
- **SC-005**: A Pascal program with no breakpoint set runs within 1% of the
  speed it has with this feature absent.
- **SC-006**: A step over a line that calls a short procedure finishes in
  under a tenth of a second.
- **SC-007**: The system's filer, with no listing, can be paused, stepped by
  p-code instruction, and resumed, and it then works normally.
- **SC-008**: Every pane and command of this feature can be used with no
  mouse.
- **SC-009**: Every procedure of the fixture programs decompiles, and the
  text compiles to the original p-code.
- **SC-010**: Every unaltered, compiler-written procedure in the fixture
  programs and in Wizardry I, II, and III decompiles. Each
  procedure that shows as p-code has one of FR-095a's reasons, and none stops
  the rest from decompiling.
- **SC-011**: The largest code file on the Wizardry I, II, and III disks
  decompiles in under two seconds.
- **SC-012**: The scenario tests pass on a machine that has the downloaded
  disks and has never run a Pascal compiler.

## Assumptions

- **Apple Pascal 1.0, 1.1, 1.2, and 1.3 on the Apple II, and Apple /// Pascal
  1.0, 1.1, and 1.2 under SOS, are in scope.** Other p-System versions are
  not. The interpreters on the SOS System Utilities disks are not Pascal
  development systems and are not in scope.
- **The Apple /// part needs spec 050's machine.** If 050 is not on master
  when the rest is ready, the branch merges `050-Apple-III` first, or the
  feature waits for it. Everything ships together.
- **Casso's p-code disassembler is for Apple Pascal 1.1 to 1.3 today.** The
  instructions of 1.0 and of Apple /// Pascal are to be confirmed from Apple's
  manuals during planning.
- **Source debugging is for Pascal.** Apple FORTRAN and Apple Pilot get the
  p-code level only.
- **Compilers that write 6502 code are not in scope.** Kyan Pascal, ORCA/Pascal,
  and modern cross-compilers would each need a separate reader, and none of
  them is known to write debug info.
- **A listing has the original text, identifiers, and types. Decompiled text
  does not.** Its identifiers are generated, its types are worked out from
  use, and its layout is Casso's, so it reads differently from what the author
  wrote. Constants' identifiers, comments, and type identifiers are not
  recoverable.
- **Casso does not compile Pascal.** The fixture script makes the check that
  decompiled text compiles to the same p-code, by running Apple's compiler in
  the emulator. It checks in the text that passed, and the tests compare
  against that text.
- **The listing check cannot detect every stale listing.** A listing has no
  checksum. FR-023a compares what the code uses, not the text, so an edit
  that changes a comment or the layout passes, which is harmless. An edit in a
  procedure that Casso cannot decompile passes when it doesn't change a length.
- **Decompiled text of a commercial program is the user's to read.** Casso
  does not distribute any.
- **The listing's format is the one UCSD Pascal documents**: line, segment,
  procedure, a `D` or a nesting level, and an offset. The listings of Apple
  Pascal 1.0 to 1.3 have this format. The Apple /// versions are to be checked
  when their fixtures are built.
- **Positions are by line.** The listing has one offset per line, so there is
  no step by statement within a line.
- **Apple's system disks are not distributed with Casso.**
  `scripts/FetchStockDisks.ps1` downloads them for the fixture script and the
  scenario tests, as it does the DOS 3.3 System Master. A user debugs with
  the Pascal disks they have. Casso offers no Pascal download.
- **The checked-in sample has no Apple code in it.** It uses only what the
  system provides at run time, so its code file is Casso's to distribute. The
  tour's sample is that code file and listing with a p-machine state that
  Casso builds. It has no interpreter in it, since nothing runs.
- **Facts about the interpreter come from Apple's manuals and from reading the
  interpreter.** No code is copied from Apple or from another emulator.
- **The pane titles and the other text in this spec are proposals.** The owner
  approves all user-facing text before it ships.
