# Feature Specification: Debugger

**Feature Branch**: `035-debugger`

**Created**: 2026-09-13

**Updated**: 2026-10-08

**Status**: Draft

**Input**: User description: "Casso debugger (GH #51): an engine that breaks into the running emulator, AppleWin and Apple II Monitor command modes, batch scripting, named-pipe protocol, and GUI debugger window." Expanded 2026-09-18: when released, the debugger is at least at parity with AppleWin's and GSSquared's, and ahead of both where Casso can be: a window worth releasing, in-place memory editing, Visual Studio-style docking, an instruction trace ring, device diagnostic panels, source-level debugging on a cc65-compatible debug file, expression and value breakpoints, a GSSquared command mode, and cycle profiling. Expanded again 2026-09-18 (design review): a call-stack pane with selectable backtrace mechanisms that report their own breaks, a WinDbg-flavored command mode, a step filter, and one rule for how each mode reaches the engine commands. Expanded 2026-10-08: disk breakpoints (User Story 20), requested from the disk inspector work (spec 040, GH #159), which keeps them out of its own scope.

## Overview

A debugger that breaks into the machine Casso is already running -- a game, a
boot disk, a program at the `]` prompt -- and shows the whole machine, not only
the CPU.

This replaces the original design in GH #51, which launched a single program
under a standalone debugger. That design fits bare CPU simulators, not an
emulator: every mature emulator debugger (AppleWin, VICE, MAME, Mesen, Stella)
is built into the running emulator. GH #59 (the GUI panel) is merged into this
feature.

One engine, four command modes, three ways in:

- **Command modes**: AppleWin (default), the Apple II System Monitor,
  GSSquared, and a WinDbg-flavored mode.
- **Ways in**: a GUI debugger window with a command line, a batch mode in the
  command-line tool, and a debug channel that lets another program attach to a
  running Casso.

**Where this stands.** Stories 1 to 3 and the first version of the window are
implemented on the feature branch. A comparison against AppleWin and GSSquared
(2026-09-17) found the engine at parity or ahead: both syntaxes, batch
scripting with exit codes, an attach channel, symbol import from four formats,
watchpoints that stop before or after an access, and conditional breakpoints.
The gaps are the window itself, an instruction trace, device panels, and
source-level debugging. This feature does not release until those are closed:
there is no schedule pressure, and a first release that trails both
competitors in the parts a user sees first would waste the launch.

## Clarifications

### Session 2026-09-13

- Q: Which prefix reaches debugger commands with no Monitor equivalent from Monitor mode? → A: `/`; the rest of the line is read as an AppleWin-mode command (`/bpl`).
- Q: Which AppleWin commands does the first version accept? → A: The whole command table, phased. Phase 1 accepts every command that does not only change a display. Window, cursor, view and appearance commands arrive with the window. Commands that need absent hardware or features report that the command is not available (see Assumptions).
- Q: When does a running Casso listen on the debug channel? → A: Only while its debugger window is open, and only for the current user. Until the window ships, the command-line switch that will open the window opens the channel instead.
- Q: How does a client choose which running Casso to attach to? → A: The channel is identified by process ID; a list command enumerates live instances with PID, title label, machine and disks.
- Q: How many clients may attach to one instance at once? → A: Any number; commands run one at a time in arrival order, and every client receives every notification.
- Q: Which symbol and binary file formats must the debugger load? → A: Symbols: Casso's `-g` debug file, the symbol table in a Merlin assembly listing, AppleWin `.SYM`, and VICE label files. Binaries: raw bytes with an address, DOS 3.3 binary, Intel HEX, Motorola S-record, and AppleSingle. Casso's Merlin mode must first produce symbol output.

### Session 2026-09-18

- Q: Does the window ship as it stands, with the rest in a later feature? → A: No. Fonts, in-place memory editing, docking, the trace ring, device panels and source-level debugging are all part of this feature's release.
- Q: What does a memory edit write to? → A: RAM is written through. ROM is patched in the loaded image, and the patch is undoable. I/O addresses are not edited from a memory window; the explicit `OUT` command performs a bus write.
- Q: What is the scope of undo? → A: Per memory window. Writes made from the command line or by an attached client are not undoable.
- Q: Which debug file format do Casso's assemblers emit? → A: cc65's debug-info format, version 2 (`file`, `line`, `span`, `seg`, `sym`, `mod`, `scope` records), with an added `sha1` key on each `file` record. The current `NAME=$ADDR` file is a Casso construct that never shipped; the reader keeps accepting it.
- Q: How is a source file recognized as the one the program was built from? → A: By the SHA-1 of its text with line endings normalized to LF. Size is the filter before hashing; timestamps are a hint only, since copies, checkouts and editors change them.
- Q: How is a source file found when it is not beside the debug file? → A: By the path recorded relative to the debug file, then in a remembered list of folders where sources were found before (per program, then global), then by a file the user drags onto the debugger, matched by hash.
- Q: What does step over do on a `JSR`? → A: Runs until the stack pointer rises back above its value before the call, then stops at the next instruction. That handles inline parameters after the `JSR` (ProDOS MLI calls) and recursion, which a breakpoint on the next instruction does not.
- Q: What happens when an interrupt fires during a source-level step into? → A: The step lands in the interrupt handler. That is correct and is documented, not a defect.
- Q: How do macros appear in the source view? → A: Each expanded address range maps to both its invocation line and the macro body line, with nesting, so the view shows the invocation and can step into the body, the way C++ debuggers treat inlined functions.
- Q: Is the GSSquared syntax a third mode or aliases in AppleWin mode? → A: A third command mode, so its names (`bp`, `l`) do not collide with AppleWin's.
- Q: Does the channel change to a binary protocol? → A: No. JSON records over a named pipe stay; a binary frame may be added later for streaming the trace ring.
- Q: Does the trace ring stay on during normal use? → A: It is opt-in. When off, the emulation path is the same code as before the debugger existed.
- Q: Are expression breakpoints evaluated on every instruction? → A: No. An expression is attached to an address or an access and evaluated only when that location or access hits.

### Session 2026-09-18 (clarify)

- Q: Can a device diagnostic panel change device state, or is it read-only? -> A: Read-only. Panels show state; changes go through commands (`OUT`, `MEB`, `R`).
- Q: Must GSSquared mode print replies in GSSquared's own output format? -> A: The output format is a setting of its own, separate from the input mode: AppleWin, Monitor or GSSquared. Changing the input mode sets the output format to match it; the user can then change the output format alone. GSSquared's output format is verified against its documented examples and, where the documentation shows none, against a capture from GSSquared itself, checked in as a fixture. A Casso-native output format is not defined in this feature.
- Q: Is the saved layout one for all machines, or one per machine type? -> A: One layout. A pane for a device the current machine lacks is closed on restore and keeps its saved place, so it reopens there when that machine returns.
- Q: Which keyboard shortcuts drive stepping and running in the window? -> A: Three selectable schemes, saved in preferences and independent of the command mode: Visual Studio's by default (F5 run, F10 step over, F11 step into, Shift+F11 step out, F9 toggle breakpoint, Shift+F5 pause), AppleWin's (Space step, Ctrl+Space step over, Enter run, and its function keys), and GSSquared's (Space step, Return resume, O step over, R step out).
- Q: Which Merlin listings must import as a source view? -> A: Merlin 8/16 listings, verified against the corpus. Merlin 32 listings are a follow-up, tracked as a GitHub issue.

### Session 2026-09-18 (design review)

- Q: How does each command mode reach Casso's own engine commands (`MODE`, `PAUSE`, `BUDGET`, `SWITCHES`, `STACK`, `PATCH`, `SRC`)? -> A: Each mode uses the marker native to it. Monitor mode keeps `/` (Ctrl-Y is the machine's own user command, and `!` is its mini-assembler). AppleWin and GSSquared modes use bare names: neither has an extension marker, none of the engine names collide with their tables, and `/` cannot serve GSSquared because it is that debugger's bank separator. WinDbg mode uses `!`, WinDbg's own extension-command prefix. Every engine command is reachable in every mode.
- Q: Is a WinDbg/cdb dialect in scope after all? -> A: Yes, as a fourth command mode, described as WinDbg-flavored rather than as parity: the commands a 6502 session uses, with the process, thread, module, exception, kernel, dump, type and scripting families excluded with a defined reply. It follows GSSquared's mode and the call stack, since its `k` needs the call stack.
- Q: How is a call stack shown, given the 6502 has no frames? -> A: A call-stack pane, separate from the raw stack pane, with three selectable mechanisms: calls recorded as they execute, a walk of the stack page, and a hybrid default that uses recorded frames and extends below them with the walk. Every frame says which mechanism produced it, and each way a mechanism can be defeated is detected and shown as a break in the chain rather than hidden.
- Q: Does stepping into a call ever have to land inside the ROM? -> A: No. A step filter, reachable from every mode, lists routines a step into treats as a step over.
- Q: What did GSSquared's source settle about its mode? -> A: Its typed command table (FR-022a); that stepping in its window is by key (Space and F10 step, O over, R out, Return resumes), so typed `o` and `r` are Casso's additions for scripts; that an address may be bank-qualified with `/` and only bank `00` exists here; and that `m`, `x`, `map` and `video` are IIgs commands, refused with a message.

### Session 2026-09-21 (fit-and-finish review)

- Q: How does the code pane follow the PC without jumping on every update? -> A: It moves only when it has to. While the PC is on a line the pane already shows, the pane stays put and only the PC marker moves. When the PC leaves the shown lines, the pane re-anchors with the PC in its vertical middle, so the code that led there is on screen with it. The pane shows as many lines as fit its height.
- Q: How far can the code pane scroll, given the 6502 cannot be disassembled backward? -> A: Through the whole 64 KB. Above the first shown line it disassembles backward by assuming the preceding bytes are code and choosing the alignment that ends exactly on an instruction boundary at the line already shown. Over data this can be wrong; that is accepted, as it is in other disassemblers.
- Q: How is a breakpoint set in the code pane? -> A: By clicking the left gutter of its row. Double-clicking a row no longer toggles a breakpoint; the pane otherwise behaves as text, so a double-click selects the word under the pointer.
- Q: Does the call-stack pane still offer a choice of mechanism? -> A: No selector in the window. The pane always shows the best data available: recorded frames where the recorder has them, extended below by the stack walk. `CALLS MODE` keeps all three mechanisms as a command. Each frame says in plain words where it came from.
- Q: What does the memory pane's address box accept? -> A: It is a Go to box. It takes a hex address, a register, or a 6502 addressing expression resolved against the current registers and memory, and goes to the effective address, which is placed at the pane's top-left rather than at the start of its 16-byte row.
- Q: What are automatic watches drawn from? -> A: Every register, memory address and individual flag read or written by the instruction at the current PC or at the previous PC. They are listed above manual watches with a separator; an automatic watch's expression is fixed, its value editable.
- Q: What does Ctrl+Plus, Ctrl+Minus and Ctrl+0 affect? -> A: The text size of every debugger content pane, floating panes included, and nothing else: not other Casso windows, not the caption, not the command bar. Whether this is a font-size change or a zoom is a planning decision.
- Q: Where do the command bar's icons come from where the icon font has no matching glyph? -> A: They are drawn, to match Visual Studio's debugging toolbar icons. Run to cursor is a right arrow ending at a vertical bar.

### Session 2026-09-23 (Visual Studio tab review)

- Q: Is there one source pane, or a document per source file? -> A: A document per file, as Visual Studio opens them. Each file the user steps into or navigates to opens in a tab of its own beside the Disassembly views; a file already open is brought to the front, not opened twice. The document holding the PC carries the PC marker ahead of its title. Open documents and their lines are restored when the debugger reopens.
- Q: Which panes are documents and which are tool windows? -> A: Source and Disassembly are documents, with tabs along the top. Every other pane is a tool window: a title bar per group with the active pane's title, a menu, a pin and a close button, and tabs along the bottom when the group holds more than one pane. Memory is a tool window, as it is in Visual Studio.
- Q: How does the focused group show? -> A: A 1-pixel accent border around it and an accent outline on its selected tab; an unfocused group's selected tab is outlined in a neutral color.
- Q: Are the debugger's tabs their own implementation? -> A: No. They are the tab strip Casso Explorer uses, with the options the debugger needs; the debugger does not draw a second kind of tab.

### Session 2026-09-25 (Visual Studio Breakpoints window review)

- Q: How does an auto-hidden pane open? -> A: Its edge tab is a button: a click slides the pane out over the others, which do not move, and a second click slides it back; a hover does nothing.
- Q: What does the selected tab look like? -> A: As Visual Studio's: it opens into its pane with no line between them, flared into the pane's border and rounded at the far corners; the pane's border runs on round it, in the accent color while the group has focus.
- Q: Which commands does help list? -> A: Only what can be typed in the dialect in force, written as it is typed. Each dialect lists its own commands, then the Casso commands it has no equivalent for, all of which run from it -- DISK among them in GSSquared. A new Casso dialect holds Casso's complete native set. Every help uses one layout: by category, alphabetical within each, syntax then description.
- Q: What should the Breakpoints pane be? -> A: Visual Studio's Breakpoints window: a checkbox and mark per row, chosen columns, and a toolbar -- New (address, function, data, register condition, opcode, I/O), Delete, Delete all, Enable all, Disable all, Undo, Redo, Go to source code, Go to disassembly, Show columns, Export and Import. Visual Studio's labels, filters, search box, and process and language columns are left out. (The column drop-down moved to the column headings' context menu 2026-10-14, FR-118.)

### Session 2026-10-08 (disk breakpoints)

Settled from the request sent by the disk inspector work (spec 040) on the owner's behalf, checked against the code at `811a6f727`.

- Q: Do disk breakpoints belong to this feature or to the disk inspector? -> A: To this one. 040 keeps them out of its scope and points here. The parts both need -- the field definitions and `??` mark matching, each drive's head position, and the controller's guest-write hook -- are built once, by whichever of the two merges first, and the other uses them.
- Q: Which kinds ship? -> A: Sector read, address field, head position, write, DOS 3.3 sector and ProDOS block, RWTS and ProDOS driver call, motor, drive select, and disk inserted or ejected, plus disk values in any `IF`. A nibble sequence with `??` wildcards, a field passing under the head with no CPU read, and a latch read during the motor's spin-up are deferred to 040's preservation stories.
- Q: When does a sector read stop? -> A: After the instruction that read the data field's checksum nibble, found by counting nibbles from the data prologue, not after the epilogue, which DOS's read routine may never read. A data field the program only passed over while it searched for a different sector's address field does not count, unless the breakpoint is set to stop on every passing field.
- Q: How is it typed? -> A: One Casso command, `BPDISK`, listed in help's breakpoints section beside `BPBEAM` (Casso's stop on a beam position), reached in every mode through that mode's marker, with the same id, condition, hit count and When hit settings as every other breakpoint.
- Q: Does reverse continue stop on them? -> A: Yes, at the same instruction a forward run stops at, as it does for breakpoints and watchpoints (R-040, T466).

### Session 2026-10-08 (Breakpoints pane columns)

- Q: Which columns does the Breakpoints pane have? -> A: Name, Condition, Hit count, Kind, Symbol, When hit, Function, File, Address and Data, in that order, with Name, Condition, Hit count and Kind shown by default (owner decision 2026-10-08, confirming the layout as built), and Trigger after Kind, also shown by default (owner decision 2026-10-08, later the same day). The owner asked for a Kind column, for Visual Studio's Filter, always empty in Casso, to be dropped, and for Labels to become Symbol, since it shows the one symbol at the address. Kind gives what a row's breakpoint watches and Trigger what about it stops the machine, so neither needs long values ("Memory" and "Read or write" rather than "Data read or write"); a breakpoint on a source line is an Execution breakpoint like any other, its File column giving the line. Symbol sits after Kind rather than where Labels was, between Condition and Hit count: the build put it there, and the owner kept it. A column choice saved before the change keeps its columns, with Labels as Symbol, and shows Kind; whether such a choice shows Kind is still the owner's to confirm (T736).

### Session 2026-10-09 (owner review: projects, Applesoft, UI reach)

- Q: Is all debugger state kept between sessions? -> A: Yes, in a debug project, as a Visual Studio solution keeps it, in the first release (moved out of the follow-on list). The right project is recognized and loaded with no user action, from the most specific signal known: a loaded debug or symbol file; else a binary the debugger loaded; else the machine and its boot configuration (the disk in drive 1 at power-on), accepted although it can be broader than the program. It saves itself as the user works, as Visual Studio and Mesen2 do, and is never in an unsaved state; Save project as and Open project handle named copies. Mesen2 keeps an automatic workspace per ROM; FCEUX a file per ROM; MAME only comments; AppleWin, VICE, Stella and GSSquared were found to keep none.
- Q: How are breakpoints named? -> A: The Name column is editable (F2, a double-click, or Rename). A name set in the window, or in any mode but AppleWin, persists through the debug project. A console naming command serves AppleWin-mode users; AppleWin's own save and load commands keep AppleWin's formats, which hold no names.
- Q: Which high-level languages are debugged at source level? -> A: Applesoft BASIC in the first release; Integer BASIC with SWEET16, Apple Pascal, Forth, Logo and the Applesoft compilers later, one spec each, in order of popularity (follow-on-spec-input.md item 7). C from cc65 debug files is already stepped at source level; its source view gains syntax coloring.
- Q: Does every console command need a way in from the window? -> A: Yes, unless it is console-only by nature. The audit is ui-entry-point-audit.md; the owner kept the entries FR-180 to FR-198 list and dropped LOAD and SAVE of the debugger configuration (debug projects replace them), IN and OUT, TSAVE, BUDGET, TF, the Monitor ROM idioms (I, N, IN#, PR#, BASIC cold and warm start, Ctrl-Y), and BENCHMARK, which is removed.
- Q: What is the "(+3)" after the cycle count? -> A: The cycles since the stop before, which a step's own cost usually is. The disassembly's result annotation also gives the cycles the instruction on that row will take.
- Q: Are the trace pane's next-instruction rows meant to show while tracing is off? -> A: Yes, as User Story 19 has them; the owner may revisit.
- Q: Is there a heat map range set to start from? -> A: Yes, one called Default holding the built-in ranges, enabled.

### Session 2026-10-10 (owner review: one source of debug events, shell separation)

- Q: Where do debug views get their events? -> A: From recorded history alone, the single source; each view of past activity is computed by replaying history with that view's probe, as the heat map and call stack already are. A view may keep the newest events the running machine produces, but only as a cache: always recording, cut back on rewind, never a second record (FR-210 to FR-212).
- Q: What becomes of the emulator's Disk II and Input debug windows? -> A: They are replaced by debugger panes reimplemented from their features, not moved: a Disk II event log and an input log, live and as deep as history, stamped in cycles; the features are listed first and each kept, changed or dropped with the owner (FR-213 to FR-217).
- Q: Do the video and sound logs and the trace buffer change? -> A: Yes, they follow the same rule (FR-198 amended).
- Q: Does the debugger stay inside the emulator's shell? -> A: No; it becomes one component the shell holds through a narrow interface, as does input, with no measurable cost to emulation speed and host time (FR-218, SC-052).

### Session 2026-10-12 (owner: automatic save and resume of machine states)

- Q: Can a machine continue across a restart of Casso? -> A: Yes, with a setting on the General page, "Automatically save the machine state at exit and resume at startup", on by default. Each machine kind has its own automatic state, saved at exit and on switching away from that machine, and resumed at startup or on switching to it (FR-219 to FR-221).
- Q: What if the automatic state cannot be resumed? -> A: A notice with the reason appears, the machine starts cold, and the file is not modified; the next automatic save replaces it (FR-222).
- Q: What does a launch with disks or a tape on the command line do? -> A: It starts cold with the command line's media, so the automatic state is not resumed. At exit the existing automatic state is replaced only if the user chooses to replace it, in a prompt with that state's date and time and a thumbnail of its screen. A command line with only a machine option resumes that machine (FR-223).
- Q: Where do state files go? -> A: %LOCALAPPDATA%\Casso\SavedState\ by default, the automatic states included; the Save state and Load state dialogs open there (FR-225). Every state file includes when it was saved and a thumbnail of its screen (FR-224).
- Q: Does a newer Casso load a state an older one saved? -> A: Yes, from the first release that ships state files on, for the same machine kind and ROM images; a fixture test of saved states from each release guards it (FR-226, SC-059).

### Session 2026-10-13 (owner review: DISASM, disassembly annotations)

- Q: Does Casso support AppleWin's DISASM settings? -> A: No. The disassembly view takes its options from its own check boxes, and DISASM's settings (BRANCH, CLICK, COLON, OPCODE, POINTER, SPACES, TARGET) set the layout of AppleWin's text console, which the view does not have. DISASM is reported as not available, as other AppleWin commands with no meaning in Casso are; the view's options are set by its check boxes and the Disassembly tab of Tools > Options (FR-200, FR-228).
- Q: Which rows have a branch's direction and an instruction's cycles? -> A: The PC's row only. Its branch has a glyph for the way it goes, and its result annotation has the cycles the instruction will take with the current registers, a taken or not-taken branch and a page crossing counted (FR-201, FR-202).
- Q: What does the debugger's Tools > Options have? -> A: Tabs, as Casso's Settings sheet has: History, with recording on or off and the memory history may use as a slider from 1 MB to the lower of 90% of the memory available and the memory available less 4 MB, in 1 MB steps with about ten tick marks; and Disassembly (FR-227).
- Q: Which options does the Disassembly tab have? -> A: A check box for each: the toolbar's Addresses, Code bytes, Source, Symbols and Line numbers, the same settings as the toolbar's; and Operand values, Pointers and Branch arrow, on by default, and Address colon, off by default. AppleWin's SPACES is not offered, since packed opcode bytes misread as one little-endian number (FR-228).
- Q: Where is the keyboard focus when the machine stops? -> A: In the console only if the console received the last input: a command typed there, or a click in it. A click or key anywhere else in the debugger, or another window taking the focus, means the stop moves the focus from the console to the disassembly view with the PC (FR-229).
- Q: How large can the History slider go, and how is its estimate written? -> A: No larger than the memory a busy program fills in about 48 hours (7649 MB at the measured rate), besides the 90% and available-less-4-MB limits. The estimate is in minutes below two hours and in hours from two hours on, such as "95 minutes to 3 hours" (FR-227).
- Q: How does the Disassembly tab show what its check boxes do? -> A: A live preview under them: a short sample program drawn as a disassembly view draws it, with source lines, symbols, an indirect load with its pointer and operand value, and the PC on a taken branch with its arrow, following every check box as set in the dialog (FR-228).
- Q: What size does the Options dialog open at? -> A: Large enough for its largest tab, within the work area of the monitor it opens on, and placed with no part off that monitor or under the taskbar; a tab scrolls only when the monitor is too small for it (FR-227).
- Q: Are hidden columns padded with spaces, and is source text reformatted? -> A: Neither. A hidden column is removed, as in Visual Studio, and a source line is shown as written in its file, with only tabs expanded to every fourth column (FR-228).
- Q: Can the disassembly set source rows and instruction rows apart? -> A: Yes: an option dims Source lines, Disassembly lines, or Neither while the view has source rows, Disassembly lines by default. With no source rows nothing is dimmed, and the PC's row is never dimmed (FR-230).
- Q: How is the History estimate worked out, now that history grows at very different rates? -> A: From the recording's own rate once it covers 30 emulated seconds; before that, as a range from the busiest measured program (a loop redrawing the whole hi-res screen, 69,540 bytes a second) to the idlest (the DOS prompt, 694). The 48-hour cap uses the busiest rate. Tabs in source lines expand to every fourth column (FR-227, FR-228).

### Session 2026-10-14 (owner review: event log panes)

- Q: What is the PC line's result for an instruction that reads I/O? -> A: The value a side-effect-free device peek returns: a device whose soft switch can be read without operating it (paddle timers, buttons, keyboard data, status reads) is peeked, so the result for LDA PADDL0,X has A, its flags and its cycles. A switch whose read operates the machine (PTRIG, the Disk II, the speaker) is not peeked; whatever its value feeds is written as "?", and the rest of the result, the cycles and the PC among it, is written in full. I/O in the memory panes is unreadable, as it is today (FR-111).
- Q: Which switch's title and description go with an indexed I/O operand? -> A: Those of the switch at the address the instruction touches, after indexing: LDA PADDL0,X with X=1 gets paddle 1's (FR-112).
- Q: Should an indexed operand's annotation write out the index arithmetic, as `$65+X=$0066`? -> A: No. The annotation of INC $65,X is `X=01 $0066=0D` (FR-078).
- Q: Does the Disk II log have a Quarter-tracks option? -> A: No; it is removed. A quarter-track is typed as a decimal track, such as 17.25, read as text and never as floating point (FR-213).
- Q: What are a sector's read and write events called, and how is a sector recognized? -> A: Sector read and Sector write. A sector is recognized by the nibble patterns on the track, not by a DOS version: both 6-and-2 (16-sector) and 5-and-3 (13-sector) fields, with the size taken from the decoded field. The Detail cell has T/S/V, the size and the first bytes; its tooltip has the whole decoded sector as a hex dump; the row's context menu has Copy sector bytes. A track in a custom format yields motor and head events only (FR-231).
- Q: Which errors and warnings does the Disk II log list, and how are they set apart? -> A: Address field checksum mismatch and data field checksum mismatch (errors); a data field cut off before its epilogue, a data field with no address field before it, a write to a write-protected disk, and a read stall (warnings). A Severity column (Info, Warning, Error), warning rows on a yellowish background and error rows on a reddish one, both from the theme, and a Severity filter on the log's bar (FR-232).
- Q: Can the emulated head rest on a quarter track? -> A: Yes. The stepper is modeled by magnet pull: the head moves to the position the energized phases pull it to: two adjacent phases put it on the quarter track between them, and a set with no net pull (none, or two opposite phases) does not move it. A head step event is reported for each quarter-track move (FR-233).
- Q: Where are a list's columns chosen? -> A: From the column headings' context menu, a check for each column, in the Breakpoints pane and both event logs; the drop-down that listed the columns is removed. The logs' Copy is on their rows' context menu only, and the Disk II log's Event column fits the widest label drawn in it (FR-118, FR-234).
- Q: Which I/O reads does the PC line's result peek, and where is "?" written? -> A: Every address in `$C000-$CFFF` is read through its device's side-effect-free peek, which returns the byte the read would return. "?" is written only where no peek exists: a Disk II latch while the drive writes (FR-111).
- Q: Which columns come first in the event logs, and how is the time written? -> A: Time first, the host clock in the user's locale time format with the milliseconds after the seconds; Cycle second, hidden by default. No column is called "Wall time" (FR-215).
- Q: What does a log's selection do while rows arrive, and on a right-click? -> A: Its anchor and keyboard row are the same rows through each refresh, so Shift+arrow and a drag extend the range they began; a right-click on a selected row does not change the selection; a mouse release with no press in the list selects nothing (FR-234).
- Q: How is a head position written in the Disk II log? -> A: As a track with its quarter-track fraction, 17.25, never in quarter-track units (FR-213).
- Q: Where is a hover tip placed? -> A: Clear of the pointer where it came to rest, as the system's tips are, not against the item under it; a move within the same item does not move it. The color tip under an operand tip stacks under it (FR-235).
- Q: Which panes and tips use the proportional face? -> A: The panes of text rather than code (Breakpoints, Watches, Call stack, Heat map ranges, both event logs, the diagnostics panes) and the tips of text. Disassembly, source, trace, memory, registers, stack and console, and the tips of code or bytes (a memory address, a symbol, a sector's hex dump), are monospace. A tip with columns separated by tabs lines them up in either face, as the P register's flag table does (FR-236).
- Q: After a step that took a branch, is its arrow drawn? -> A: Yes: the arrow of the branch, jump or call a step just ran is drawn to where the PC landed, beside the PC's own arrow (FR-237).
- Q: Do the address checksum, cut-off data and read stall events while Karateka boots come from the disk or from the emulator? -> A: From the disk image: its track 0 has one D5 AA B5 and one D5 AA 96 address field, both with stored checksums that do not match their fields, and its track 1 has no standard fields. The Disk II boot ROM does not check an address field's checksum, so the disk boots.
- Q: Where is a tip placed now that 040-disk-inspector places its tips by the pointer? -> A: Every hover tip, a control's or a cell's, is placed by the pointer where it came to rest, as 040-disk-inspector places them. A timed notice and a tip stacked under another tip are placed against their anchor (FR-235).
- Q: Which panes use the proportional face, and does the console? -> A: Every list but the disassemblies: registers, stack, watches, call stack, breakpoints, trace, heat map ranges, both event logs and the diagnostics panes. A memory window's addresses are proportional and its bytes monospace. The console is monospace: its text is a grid of fixed-width cells, with dumps and tables lined up by spaces (FR-236).
- Q: Is a stepped branch's arrow drawn when the PC's own line has no arrow? -> A: Yes (FR-237).
- Q: How are a watch's symbol and address colored? -> A: As the code pane colors them: a symbol in the symbol color and an address in the operand color (FR-238).
- Q: Does a press on the heat map focus its pane? -> A: Yes, and the pane is drawn with the focus accent (FR-239).
- Q: Why did the MMU panel list each switch twice? -> A: It had a row with the switches packed into a byte as well as a row for each. The switches are not one register, so the packed row is removed and each switch is listed once (FR-240).
- Q: How is the arrow of the branch that brought the PC drawn, beside the PC's own? -> A: It is drawn in round dots as wide as the line, centered two widths apart, in the same color; the PC's own arrow is solid (FR-237).
- Q: Is that arrow drawn at a breakpoint stop or after a run, not only after a step? -> A: Yes: at any stop, from the CPU's record of the last branch, jump or call, when its target is the PC. A source line out of view has its arrow run in from the view's edge (FR-237).
- Q: Are P's flags drawn in the proportional face? -> A: No: the flags cell on the P register's row is monospace, so the letters line up; the rest of the registers pane is proportional (FR-236).
- Q: How is a flag that changed since the last stop drawn in P's tip? -> A: Its line in the changed color, as its letter is in the cell, with no line explaining the color (FR-081).
- Q: Is the repo's Karateka.woz a corrupted copy? -> A: No. It is byte for byte the archive.org Woz-A-Day preservation copy (the same SHA-1), so its address checksum errors are on the original disk.

### Session 2026-10-16 (owner review: BASIC in the standard panes, names in expressions)

- Q: Is there a separate pane for BASIC variables? -> A: No. They are in the Watches pane: one is added in the add row as Applesoft writes it (`A$`, `N%`, `X(2,3)`), the Automatic section lists the variables the current statement uses, and every variable is under a heading that expands. The BASIC variables pane is removed (FR-176, FR-095).
- Q: Which pane lists the active GOSUB returns and FOR loops? -> A: The Call stack pane, while the machine is stopped in BASIC. The BASIC stack pane is removed (FR-177).
- Q: How is a variable name longer than two characters drawn, since Applesoft reads only the first two? -> A: The characters past the second are dimmed, so in `HIGH` only `HI` is drawn at full strength (FR-176).
- Q: Do the BASIC views come forward without the user opening them? -> A: Yes: when the machine stops inside a running Applesoft program, and as soon as a BASIC line breakpoint is set, the BASIC program pane comes forward at the line, with the variables in Watches and the frames in the Call stack (FR-173).
- Q: How is a name in an expression read when it could be a symbol, a register or a hex number? -> A: In every mode whose commands take symbols, a defined symbol first, as AppleWin does, then a register, then a hex number; `@A`, `@X`, `@Y`, `@P`, `@S` and `@PC` always mean the register, in every mode including WinDbg. A BASIC variable is read by name only in the Watches pane while the machine is stopped in a running Applesoft program and no symbol has the name; a name with `$`, `%` or a subscript is always a BASIC variable (FR-241).
- Q: Where is a BASIC watch saved, and how is a name the program and a symbol share read? -> A: A BASIC watch is a watch in the session's watch list, so WL, the debug channel, the debug project and undo have it as any watch; the session reads the text, a symbol first as FR-241 has it, and `W BASIC name` always watches the variable (FR-176).
- Q: What does `#` before a value mean? -> A: What it means in AppleWin: a hex number, with no register or symbol lookup, so `#A` is $0A. AppleWin has no decimal prefix; `0n` marks decimal in every mode (FR-241).
- Q: How is the user warned that a symbol hides a register? -> A: Loading a symbol file that defines a register's name reports each such name, and that `@` and the name mean the register (FR-242).
- Q: When is the earlier project's items offered on a switch to a more specific project? -> A: Only when the user loads the symbol file, debug file or binary that brings the switch, not when restoring a project loads it, and only when the earlier project has a breakpoint, watch, bookmark or zero-page pointer (FR-169).

### Session 2026-10-17 (owner review: the Profiler pane, the heat map)

- Q: How does the Profiler pane start, stop, reset and save profiling? -> A: From a bar over its list: Profile turns profiling on and off, Reset starts the counts over, Save... writes them to a text file, and a drop-down lists them by opcode or by address. While profiling is off and nothing has been read, the pane has a note on how to start it (FR-193).
- Q: Does profiling count while the machine runs on its own, not in a run the debugger started? -> A: Yes. While profiling is on the per-instruction hook is installed and every instruction is counted, whoever started the run, as R-026 has it; the cost is paid only while profiling is on. Trace-to-file writes lines only for runs the debugger starts, since the file is written only at a stop (FR-193).
- Q: Is a store's read of its own target a data read in the heat map? -> A: No. The CPU reads a store's target before it writes it, except at an absolute address; that read is removed from the heat map's counts when the store writes the address, so it is neither a read nor a read before written.
- Q: Does the profiler count cycles by routine? -> A: Yes. While profiling is on, each instruction's cycles go to the routine running it. A JSR, a BRK or an interrupt starts a routine at the address it lands on, and the routine ends when the stack pointer rises back to where it was before the call, so RTS, RTI and stack tricks such as PLA PLA RTS end it; code outside any call is Top level. The profile has a call tree (each routine under its caller, with self cycles, total cycles and calls), the routines (self, total, calls and cycles per call, each counted once per call chain) and a timeline of the last 600 video frames with each frame's cycles by routine. `PROFILE LIST ROUTINES` and `PROFILE LIST TREE` list them, `PROFILE SAVE` writes them, and the debug channel's profile reply has them (FR-243, FR-244).
- Q: How does the Profiler pane present the routines? -> A: Its view drop-down chooses Opcodes, Addresses, Routines, Call tree or Flame graph. A timeline of frames runs across the top, each frame a bar of its cycles stacked by routine, with a tip listing the frame's routines. The flame graph draws each routine as a bar as wide as its total, under its caller, with a tip giving its self, total and calls; a click zooms into a routine and a click on Top level zooms out. Activating a routine in any view moves the disassembly to it (FR-193, FR-245).
- Q: Where do heat columns appear? -> A: In the disassembly views, as Show heat on their bar, off by default: a strip with a block per byte of the line in the heat map's color for that byte, and r or w in place of the block for a byte read or written as data more than it is run, since code loaded from a disk was written once before it ran. While Show heat is on, the source view has the strip over the bytes its line assembled to, up to four blocks, and the BASIC program pane's Heat column colors each line by how often BASIC began it, a compound line by its hottest statement, with each statement of a compound line also tinted in place (amended 2026-11-04, T1273: the interpreter's reads of the tokens counted LIST and skipped statements too). A memory window has Heat on its bar, which tints each byte by its heat. They follow the heat map's fade or cumulative mode and the CPU's address space, and the heat map counts accesses while any of them is shown (FR-246 to FR-248).
- Q: Is the refactor of the debugger window its own spec, built after 035 merges? -> A: No. It is done in 035, on this branch, before 035 merges. `DebuggerWindow.cpp` passed the compiler's section limit and builds only with `/bigobj`; the window is one class across its partial files, every pane's state in `DebuggerWindow` itself, and central dispatchers that handle every pane by its id, so adding the Profiler pane's bar took edits in seven places. Each debug pane becomes its own class behind one pane interface, the window becomes the panes' host, and `/bigobj` is removed. The debugger's behavior, look and saved settings stay as they are (FR-249 to FR-254, SC-060 to SC-062).

### Session 2026-10-18 (owner review: the refactored build)

- Q: How wide are the trace pane's columns? -> A: As wide as their content, as in the other lists (FR-255).
- Q: Can a tab that is not the active one in its group be dragged off? -> A: Yes, at once: a press and drag on it detaches it with no click to activate it first (FR-256).
- Q: Which fields does the breakpoint dialog have? -> A: Only the ones the chosen type uses; they change as the type changes (FR-257).
- Q: What does a drag of a tab along its own strip do? -> A: It moves the tab within its group, as in Visual Studio. The group stays a tab group during the drag, and the tab detaches only once the pointer leaves the strip (FR-258).
- Q: How does the watch pane's add row work? -> A: As the heat map ranges pane's: it reads "Add new watch", one click on it starts the edit in place, and both panes use the same editable list control (FR-259).
- Q: Is the beam line over the video easy to see? -> A: Not on a busy screen, such as Lode Runner's blue bricks. It is brighter, with a dark edge (FR-260).
- Q: What does a click on the status bar's history section do? -> A: It opens Options at the History page (FR-261).
- Q: How is the preview in Options > Disassembly laid out? -> A: Its source lines are aligned to the disassembly's columns, so the branch arrow is never drawn over source text; and its dimmed lines are darker, as are the views' dimmed lines, at least in the skeuomorphic theme (FR-262).
- Q: What is wrong with the heat map ranges pane? -> A: The new set's name editor is drawn over the set drop-down, reported before; the columns are not as wide as their content; the buttons read New set, Rename set and Delete set where New, Rename and Delete are enough; and a built-in range's context menu is the pane's tab menu, where it is one disabled Delete item. By default the heat map and the heat map ranges are in one tab group (FR-263, FR-264).
- Q: How does the MMU panel draw its maps? -> A: The read and write bars are vertical and wide, with the list of mapped areas to their right. An area tall enough has its source or destination's name inside the bar (Main memory, Slot ROM); its bounds are labels beside the bars where they do not overlap a neighbor's; and a tip gives any area's name and bounds (FR-265).
- Q: How are the input log's filters chosen? -> A: The paddle drop-downs have only their chosen value in them, with no label. The emulator input and host input drop-downs are removed: a context menu on each column has a Filter cascade for that column, and a column with a filter in force has a filter glyph right of its heading, before any sort glyph (FR-266).
- Q: Why is the profiler not always on? -> A: Profiling runs every instruction through the per-instruction callback that trace uses, in place of the free-run path. Its cost at 1x and at full speed is measured and recorded in research; if it is small, the profiler is always on and its Profile button is removed (FR-267).

### Session 2026-10-18 (second review)

- Q: Does the profiler have an on/off switch? -> A: No. Its bar reads "Show profile:" with a drop-down of periods (Last 10 s, Last 60 s, Last 5 min, Since history start). Choosing one builds the profile by replaying history over that period on a scratch machine, in the background, with a progress bar in the pane; neither the window nor the machine waits on it. Measured in R-048: live profiling costs 18% to 34% of full-speed throughput, depending on the code run (FR-268, replacing FR-267's always-on profiler).
- Q: Does the instruction trace have a switch? -> A: Not while history recording is on: the trace is rebuilt from history. The live trace ring, about 19% of full-speed throughput, runs only while the trace pane is visible and the machine runs at 1x (FR-269).
- Q: Why do UI actions appear in the console as commands? -> A: Since FR-135 they call the handlers directly, but each printed an equivalent command and its reply as well. They print nothing now; a console option, "Show UI actions as commands", off by default, brings the echo back. The error of a failed UI action appears where the action was taken (FR-270).
- Q: How is the watch grid laid out? -> A: Columns ID, Watch and Value. Automatic rows read "Auto" in the ID column and zero-page pointer rows ZPn; the Automatic and Watches headings are removed; the BASIC variables group has its heading (FR-271, amending FR-095's separator).
- Q: What happens to an invalid watch entry, such as asdf? -> A: It is never dropped silently: the entry stays in edit with the error shown, and an edit of an existing watch to something invalid is rejected, so the old watch remains (FR-272).
- Q: What does a name typed as a watch mean, such as X or RNDH? -> A: What it is, resolved once when typed: a register, its value; a symbol, the memory at its address, following the symbol by name if it is rebuilt; `*expr`, the byte there; any other expression, its value. Each stop rereads the value, never the meaning. The console's `W` stays AppleWin's address watch, where a register's value is used as an address (FR-273).
- Q: What does the heat map ranges bar have? -> A: A plain set name picker with no "Set:" label, whose last item is "New set..."; Rename and Delete as glyph buttons; no Edit or Delete row buttons. A range's checkbox is its own column, headed "Include" (FR-274, amending FR-263).
- Q: What happens when an edit in an editable grid ends with a required cell empty? -> A: The cell is outlined in red and the error is shown; Escape discards the row (FR-275).
- Q: Why does the breakpoints bar's New drop-down repeat the dialog's Type list? -> A: It no longer does: one "New breakpoint..." button opens the dialog, whose Type drop-down is grouped: Code (Execute, Opcode, BRK, BRK on interrupt), Memory (Read, Write, Read or write, Memory value, Reading uninitialized memory), Condition, BASIC (line, variable change, error), and Hardware (Disk event, Video line, Beam position). "Function breakpoint" set the same breakpoint as an address, "I/O range" was Read or write over $C000:$C0FF, and "Execute, with a watch" was an execution breakpoint plus a data breakpoint; all three are removed (FR-276, amending FR-119, FR-163 and FR-187).
- Q: What does the Address field take? -> A: An address, a symbol or function name, or a range, as first:last or start,length; its placeholder lists those forms (FR-277).
- Q: Why does the register breakpoint use a syntax of its own? -> A: It used AppleWin's `BPR` form; both forms go through one evaluator. The Register type is replaced by Condition: it stops whenever an expression in the condition grammar is true, with no address (FR-278).
- Q: Can conditions name flags? -> A: Yes: `P.C`, `P.Z`, `P.I`, `P.D`, `P.B`, `P.V` and `P.N`, each 0 or 1; bare letters would collide with the hex digits B, C and D. The condition field has an infotip with examples (FR-279).
- Q: How are a disk event breakpoint's arguments given? -> A: In fields for the chosen event (track, sector, include sectors passed over, motor state, head track range and bump), with prologue bytes and 13-sector reads in an Advanced area, in place of the free Arguments box (FR-280, amending FR-163).
- Q: What are the dialog's defaults and labels? -> A: "Read of memory never written" reads "Reading uninitialized memory". A new breakpoint's fields start empty, except Execute's address, which starts at PC; each placeholder is its field's format, such as 64:6B or VBL for scanlines (FR-281).
- Q: What does "watch" refer to? -> A: Only the watch window. UI text and docs use "data breakpoint" for a breakpoint on a memory access (FR-282).
- Q: Can a drop-down's tooltip stay up over its open menu? -> A: No: it hides when the menu opens and is not shown while the menu is open (FR-283).
- Q: How are small regions in the MMU panel made visible? -> A: Every run of pages is at least one text line tall, taken from the larger runs, so each region is visible and its label readable. A tip has only the source and the range, such as "Aux RAM  $0000-$01FF" (FR-284, amending FR-265).

### Session 2026-10-19 (owner review of the Phase 45 build)

- Q: Is a watch of a name no symbol has yet an error? -> A: No. It is added with an ID, and its Value cell has why it has no value, in the error color and not editable, until symbols that define it are loaded, when it reads as the symbol. Only text that does not parse stays in the edit box, with the reason in the add row's Value cell rather than a line above the list (FR-285, amending FR-272).
- Q: What do Enter and Tab do in the add row? -> A: An empty name takes neither. Enter on a name adds the watch, ends the edit, and a new add row follows; Tab adds it and moves the edit to the new watch's value, which starts as the value now (FR-286).
- Q: What case is a watch that matched a symbol written in? -> A: The symbol's own, as a register is written in capitals (FR-287).
- Q: How is the breakpoint dialog's type chosen? -> A: From the breakpoints bar's New drop-down, which is back, with the types under headings: Execution (Address, Condition, Opcode, BRK, BRK on interrupt), Memory (Address, with Read and Write checks; Value; Reading uninitialized memory), BASIC, and Hardware. The dialog makes only the type chosen and has no Type field (FR-288, replacing FR-276's New breakpoint button and grouped Type list).
- Q: Where is the condition's info tip? -> A: After the Condition label, and hovering or clicking it opens its tip (FR-289).
- Q: Can a toolbar button's tip stay up over a dialog the button opened? -> A: No: a press hides it (FR-290).
- Q: Can two identical execution breakpoints be set? -> A: No: a second at the same address with the same condition is an error whose message has the first one's number (FR-291).
- Q: Why does the debugger window not come back where it was left? -> A: Its placements were inside the prefs' "window" object, which a build without the debugger rewrites from its own fields. They are a top-level key now, which such a build passes through; the old place is read too (FR-292).

### Session 2026-10-19 (second review of the day)

- Q: How is the breakpoint dialog sized and checked? -> A: To the rows its type has, growing and shrinking as a disk event's fields change. Every check runs in the dialog before it closes, a duplicate and a condition that does not parse among them, with the reason in the dialog; none goes to the console (FR-293).
- Q: How is the New drop-down arranged? -> A: Execution's types at the top level with no heading; Memory, BASIC and Hardware as cascading submenus. BRK, BRK on interrupt and Reading uninitialized memory have no fields, so they are set at once from the menu, with a check while on, and no dialog opens (FR-294).
- Q: Where is the condition's info tip and how long does it stay? -> A: Just after the end of the label's text, its focus ring clear of the field. Opened by the pointer it stays while the pointer is over the icon or the tip; opened by the keys it stays while the icon has the focus. Its text states that the condition must be true for the breakpoint to stop, what it can use, and two or three interesting examples (FR-295).
- Q: Which breakpoints take a condition? -> A: Every type that is a row of the table (FR-296).
- Q: How do Memory > Address and Value lay out and work? -> A: Read and Write on one line; Value takes a range and stops when any byte in it becomes the value (FR-297).
- Q: How do placeholders read? -> A: In italics everywhere, without "such as": "A hex track number. Optional." The Address field's placeholder fits (FR-298).
- Q: What else changes in the disk event fields? -> A: Volume is decimal, as DOS displays it; the prologue marks are labeled fields for the address and data prologues and a 13-sector check, present only for the events that use them, in place of the Advanced box (FR-299).
- Q: Are the session's own stops listed? -> A: Yes: reading uninitialized memory, a video line and a beam position are rows of the Breakpoints pane, and each stops the machine (FR-300).
- Q: Which window is active after the breakpoint dialog closes? -> A: The debugger window, whatever was active while the dialog was open (FR-301).
- Q: What is the BASIC error breakpoint called? -> A: "BASIC errors" (FR-302).
- Q: What changes in the watch grid? -> A: Selected text in an edit stays inside the box; Up and Down move between rows, and Tab moves to the next editable cell, a register's value among them (FR-303).
- Q: What changes in the heat map ranges? -> A: The delete question reads "Delete the range set X?" with Delete and Cancel buttons that have accelerators; Reset counts is a glyph; the tips of the view and Leave out drop-downs state plainly what each does; and a new row is checked only when its edit moves off the row, with a plain message when it has no end (FR-304).
- Q: How is heat drawn in the disassembly and elsewhere? -> A: As color, not blocks (FR-305).
- Q: What changes in the Profiler pane? -> A: An opcode with no operand has a blank mode; the progress bar is drawn over the pane, centered, moving nothing; Reset and Save are glyphs; the totals are a line above the list, not a row of it, with the span the profile covers; the cycles column is as wide as its numbers; and the label reads "Show:" (FR-306).
- Q: What does Escape do while a menu is open? -> A: It closes the menu, in every pane (FR-307).
- Q: What does a click on the history timeline do? -> A: It moves the machine there, stopped (FR-308).
- Q: What changes in the MMU panel? -> A: Every run is labeled, I/O and Not written included; the strips are wider and the list sits further right; and each soft switch has a tip with what it does (FR-309).

### Session 2026-10-20 (owner review of the Phase 47 build)

- Q: What is a disabled watch for? -> A: Nothing worth a control: updating a watch costs nothing perceptible, so the watch grid has no check box (FR-310).
- Q: How is a watch's width chosen? -> A: A `.b` or `.w` suffix reads a byte or a word at the address, symbol or expression before it; `$` only marks hex and has no bearing on width, and with no suffix an address or symbol reads a word (FR-311).
- Q: When does the Profiler pane build its profile? -> A: As soon as the pane is open with the machine stopped and no profile of the chosen period, without the period being chosen again (FR-312).
- Q: How does the profile's progress read? -> A: "Loading profile... (xx%)" (FR-313).
- Q: What does the frame timeline cover? -> A: The period the profile covers, its frames grouped into as many bars as fit, not the last 600 frames whatever the period (FR-314).
- Q: How is a profile of a long period built faster? -> A: The history's stretches between keyframes are replayed in parallel and their counts added up; each stretch's counts are saved, so a period built again replays only what it has not counted (FR-315).
- Q: How are large numbers written? -> A: Every decimal number of 1,000 or more the debugger window draws has the user's locale's thousands separators (FR-316).
- Q: What does the Breakpoints pane's New button's tip read? -> A: "New breakpoint" (FR-317).
- Q: Is Delete all confirmed first? -> A: Yes, by a question with Delete and Cancel buttons that have accelerators; Cancel is the default (FR-318).
- Q: What do Undo and Redo tips read? -> A: Exactly what they would undo or redo, in every pane that has them: "Undo delete all breakpoints" (FR-319).
- Q: When does the breakpoint dialog check a field? -> A: As soon as the focus moves off it, with the reason under the fields; OK checks the whole breakpoint again (FR-320).

### Session 2026-10-23 (owner decision during the branch code review)

- Q: A power cycle sets the CPU's cycle count back to zero; what becomes of history across it? -> A: The count is reset as before, and history spans the power cycle: the user can rewind to before it, run in reverse across it, and seek by cycle on either side. History's cycles are the CPU's count plus a base that each power cycle grows by the count at that moment, so history's cycles never go back (FR-321).

### Session 2026-10-27 (owner decisions: network history, serial and network logs)

- Q: Is history off while the Uthernet II has a socket open, as T1149 built it? -> A: No. Rewinding through its traffic is what debugging a network program takes. The host sockets' replies are stored in history at the host network boundary, as host serial bytes are, and a replay reads them from history and sends nothing to the real network. This replaces T1149's rule that history stops while the card is in use (FR-322, FR-323).
- Q: What happens to a socket that is open when the user resumes from a point in the past? -> A: During a replay it is fed from history and stays valid. When the user resumes from the past, the real connection has moved on, so the socket is closed to the guest as reset by the remote end (FR-324). Superseded 2026-10-28: a connection that matches the socket stays open (FR-324 as amended).
- Q: Is the serial log drawn at bit level, when the guest reads and writes the 6551 a whole byte at a time? -> A: Yes, in the signal graph. Each byte's start, data, parity and stop bits are drawn on TxD and RxD from the byte, the framing in force (for example 8N1) and the baud rate, starting at the cycle the byte started. The emulator times each character by the same framing and baud rate, so the drawn bits match the emulated timing (FR-325, FR-326).
- Q: What words does the serial graph's tip use for the signal states? -> A: Control lines are on or off; the data lines are mark or space (FR-327).
- Q: What does the network log draw? -> A: A lane per W5100 socket colored by state, with bars for data in and out, each lane turned on and off, and a tip with each socket's state and byte counts; a data view under it (FR-328, FR-329).
- Q: Do the serial and network logs, and the recording they depend on, ship in 035 or later? -> A: In 035, both the emulator side (the recording and the 6551 and W5100 events the logs read) and the debugger side (FR-322 to FR-330).
- Q: What does the memory map call $C800-$CFFF with no card's expansion ROM selected? -> A: Unused (floating bus); $CF00-$CFFF always reads it, since any access there deselects every card. Done in e16465173 (FR-331).

### Session 2026-10-28 (owner decisions: resuming from the past during a call; breakpoint columns; the disassembly tip; the profiler)

- Q: Under FR-324 as written, a rewind and resume during a BBS call drops the call. Does the user then have to dial again? -> A: No. On a resume from the past, the real host connections stay open, and one closes only when the host side has actually dropped; FR-324 is amended to match, for Uthernet sockets here and for the serial attachments in 047 (its FR-019). Loading a state file closes them.
- Q: Why does a MACRAW socket start its virtual network over, and should the data received between the resume point and the live point be delivered again? -> A: MACRAW can be recovered: the relay's guest-facing TCP state was the only part not rewound, and the frames in history indicate where the guest's stack was at the point, so each relay returns to it and sends again what it sent since. Yes, deliver it again: what each socket, relay and serial port received after the point is in the journal, so it goes to the guest again ahead of anything new. What the guest sent after the point was delivered to the peer and can't be taken back, so the peer can get it twice.
- Q: Is Kind visible when a column choice saved before the breakpoints pane had a Kind column is loaded? -> A: Yes. Kind is a default column and that choice doesn't mention it, so it is visible, as in the build (T736).
- Q: Should an execution breakpoint set by a symbol's name be stored with that name, so its Kind reads "Function", like Visual Studio's function breakpoint? -> A: Yes, and it follows the symbol: `BPSAVE`, undo, redo and import write the name back, and a symbol load that moves the name moves the breakpoint. Kind reads "Function" for a breakpoint set by name and "Breakpoint" for any other, a symbol at its address included (FR-117, T736).
- Q: Is the disassembly's in-place tip for a cut-off operand on the cell's fill or on a dark background? -> A: The cell's fill (the selection's on a selected row), matching Visual Studio's in-place tips (T337).
- Q: What does a click on a flame graph bar do? -> A: It selects the routine: the bar is marked, its row in the list is selected and the disassembly moves to it. A double-click zooms to it, and the mouse's back and forward buttons and Alt+Left and Alt+Right move through the zooms (T1178, T1179).
- Q: Which view does the Profiler pane open on? -> A: Routines. The view drop-down lists the views most used first: Routines, Call tree, Flame graph, Addresses, Opcodes (T1180).

### Session 2026-10-31 (owner decision: the speech chip in the Mockingboard panel)

- Q: The Mockingboard panel had rows for the 6522s and AY chips only. Does it include the speech chip? -> A: Yes, now, ahead of the rest of the panel work in T627, which also gains the voice (FR-332).
- Q: Are the speech chip's writes decoded in the sound log? -> A: Yes, now (FR-333).
- Q: Does the rest of T627's Mockingboard panel wait for a later spec? -> A: No. The owner: "just do all of 627 here... make it super sexy." A graphical view replaces the list and meters on the panel's pane, and the rows remain for the PANEL text (FR-334 to FR-341).

### Session 2026-11-03 (owner decisions: Show next statement; tooltips)

- Q: With a source file and the disassembly both following the PC, which one comes forward at a stop, and which one does Show next statement bring forward? -> A: At a stop at a source line, the source file; at a stop with no source line after one at a line, the disassembly view following the PC. On Show next statement, the view of the step mode comes forward. The step mode follows the view last used: the PC's line in its file while steps go by source line, the disassembly while they go by instruction or when the PC has no source line. No "Prefer source" option: the source is used whenever the PC has a line and steps go by source line (T1320).
- Q: Does each control have a tip, displayed by a window-level service, as with Win32's tooltip control and WPF's ToolTipService? -> A: Yes. Every control has a tip (`IDxuiControl::SetTip`, `TryGetTip`) and returns a `DxuiTip` with its text, anchor, placement (by the pointer where it rests, against the anchor, or following the pointer at once), lifetime (until the pointer moves out of it, a reading time, or a set time) and look. One `DxuiTipService` per window displays it, by these rules: the pointer has to rest for the open delay; a repeat of the tip that is up changes nothing; after a press the tip is hidden until the pointer is over another tip or none; no tip opens while a menu is open (T1322).

### Session 2026-11-04 (owner decisions: symbols for a program not in memory)

- Q: What happens to a loaded debug file's source and a symbol file's labels when the program they were made for is no longer in memory, such as after a reboot with another disk? -> A: Both are hidden while the program is gone. The owner: "mostly I want to solve the problem of having symbols/src loaded for code that's not actually running." Each file is checked against memory at each stop: a debug file by its source's mnemonics, a listing by its bytes, a symbol file without lines by the bytes at its labels at the first stop in its range. A mark on instructions modified in memory was offered and declined ("Not sure we need it"), so the assembler's debug file doesn't record its bytes (FR-342, T1340).
- Q: While the disassembly has source rows, which rows have the PC, the breakpoints, the operands and results, and the branch arrows? -> A: The source rows. The owner: "it should be 'source-forward' and lean into the source being the focus of the action in that window", and "PC and breakpoints should move to source lines when we have source and when the disasm window has 'show source' enabled." A source row represents the first instruction its line produced. A line that produced several instructions has its operands on the instructions' rows, since there isn't one operand for the whole line (FR-343, T1341).
- Q: Does the MCP adapter ship in 035, and what does it require inside Casso? -> A: It ships in 035. The owner: "We might just integrate that with 035", then "MCP - let's do it." It was item 5 of `follow-on-spec-input.md`, whose note had no change inside Casso; matching GSSquared's demo requires a reset, typed text, disk insert and eject, the text screen and a screenshot, which the channel didn't have. They are added as debugger commands, so the window, scripts and `CassoCli debug` have them too, and the server connects to Casso through the channel only. The server is `CassoCli mcp`, so it is installed beside `Casso.exe` and requires no separate runtime (User Story 26, FR-344 to FR-348, SC-063).

### Session 2026-11-05 (owner review: data, scrolling, tips)

- Q: Which bytes does the disassembly read as data, besides those a data directive marks? -> A: The bytes a loaded debug file maps to a data directive, while the file matches memory, and on request the bytes the heat map has as read or written and never run. The owner: "automatically mark data bytes as data when the src/symbol files have that information and those files match what's in memory", and "right-click on the heatmap chunk and have it mark that contiguous range of read/written lines as data". Marking from the heat map without a request wasn't built: a loader writes a program's code before it runs, so code that hasn't run yet would be read as data. A range the user marked was called B_60C1 where the symbol count was already at its start; it is now called count (FR-349 to FR-352).
- Q: While the machine runs, when is a following view the user scrolled moved back to the PC? -> A: After five seconds with no more scrolling. The owner: "let's allow 3? 5? seconds of no additional manual scroll inputs before we take over scrolling PC into view" (FR-353).

- Q: When the scroll pause runs out, where is the PC put? -> A: In the view's middle. The owner: "Is it supposed to scroll the PC to the center when the delay expires... Seems like it's ending up at the top or bottom of the pane rather than in the middle", and "don't scroll the view while I've got its context menu open" (FR-353).
- Q: What is a branch arrow's tip? -> A: Only whether it will be taken, was taken or won't be taken. The owner: "Don't need to decipher the instruction's behavior in the tooltip" (FR-354).
- Q: How are the stepped arrow and the PC's arrow drawn apart? -> A: The owner: "show the dotted one (from prev step) where it is and show the current jump (solid line) with a bit more space between the line and the instruction column. If the lines won't overlap, we don't need to provide addl horz separation" (FR-358, FR-359). The arrow had to be drawn with the PC's row out of view, which an earlier fix had done and the views built from a scrolled start had lost: the PC's target is now in the snapshot.
- Q: How is the automatic recognition of data from the heat map solved, given a loader writes code before it runs? -> A: Not built. Options given to the owner: mark only bytes read as operands and never run, since a loader writes code but doesn't read it at its final address; drop the mark at the first execution; and trace code from known entry points by following branches and calls.
- Q: Is C source-level debugging finished? -> A: No. Stepping by C line, C variables, types and C identifiers are GitHub issue #182, and so is the C demo: the owner, after trying it, "Let's remove the C stuff and keep it in 182". The demo is on the branch `182-c-debugging`.
- Q: How is the debugger's documentation organized? -> A: `docs/Debugger-Tutorial.md`, guided walk-throughs on the demo disks, and `docs/Debugger-Reference.md`, renamed from `docs/Debugger.md` and reorganized into chapters. The owner: "Name the other one Debugger-Reference.md for clarity. Go ahead and do the rewrite."

- Q: Why did the debugger spin after loading `symbols-demo.dbg` over `cdemo.dbg`? -> A: Each debug file's project had saved the other's file as a symbol file: loading a debug file switches to its project, and the project switched from was saved after the load. Applying either loaded the other without end (FR-365).
- Q: Should the Label column be fitted automatically? -> A: Yes, at each symbol or debug file load. The owner: "Can we auto-size the disasm/src cols to solve the main_loop -> main_lo issue? Maybe do it by default when we open a new src file, load symbols... or maybe just always?" (FR-366).
- Q: Should the console link files rather than list their paths? -> A: Yes. The owner: "Could we hyperlink 'project' in 'Debug project for <dbg filename>...' to have it open Explorer to that directory with that cassoproj selected? ... Links should show tooltips with the file's full path name." Opening links in Casso Explorer, with a choice between it and File Explorer, is put off until 033 is on master (FR-373).
- Q: Which window stays in front after a step? -> A: The owner: "I should stay in whichever window I hit step from, unless I'm stepping from source in the source window to an instruction that doesn't have a source line mapped--then it should move me to disasm" (FR-368).

### Session 2026-11-06 (owner decision: running a script from the channel)

- Q: Is a flag required for a channel client to run a script? -> A: No. Each line of a script is checked as a channel line is, so the --allow-scripts gate was removed.

### Session 2026-11-06 (owner decisions: the in-place operand tip)

- Q: When does the in-place tip for a cut-off operand and result appear? -> A: On the first pointer move over the cell. The owner: "the in-place tip should not have a delay, it should be instant" (FR-026a).
- Q: What does the tip do when the Operand and result cell is wholly out of view, as when the columns left of it are widened past the pane's edge? -> A: It comes up with the pointer anywhere on the row, with every line below the row from the pane's left edge, in the same font, colors and fill (FR-026a).
- Q: How wide is the tip, and where does it wrap? -> A: It extends to the right to the end of its text and wraps only at the screen's edge. The owner: "There will almost always be space to the right to extend the line as far as we need." An instruction's result goes on the line below its operand, from the same left, and the tip is as wide as the wider of the two. A source or data line is drawn on one line from its start, its label rather than its directive, and only a line wider than the screen wraps: under the comment's first character in a comment, four characters right of the code otherwise. A source document's operand and result take the disassembly's colors, and its tip follows the same rules (FR-026a).
- Q: How is the in-place tip filled and laid out, and which rows have one? -> A: One model for every disassembly row and source line. Every line of the tip has the row's highlight across the whole row, from the row's start to the tip's right edge; the owner: "The highlight should start at the BEGINNING OF THE LINE. The WHOLE LINE should have the highlight color." The first line is the row's text where the view draws it, run on to include everything cut off; the operand and then the result go below it, under the code ("The operand and result should begin under 'bne'"), except that an operand in view but cut off stays on the first line with its result under it. A source row's comment takes the first line in place of its operand and result, which go below. Any cut-off text has a tip, a comment or source line among them. An operand's symbol joins the tip as another operand value, and the symbol tip does not appear on that row while the in-place tip is up. The tip starts on the monitor the row starts on and extends right as far as its text runs, into the monitor beside it, with no other repositioning: "If it doesn't fit due to monitor arrangement ... too bad, the user can move their windows around." An italic data line draws an italic tip (FR-026a).
### Session 2026-11-08 (owner review: heat map sections, range labels, tips)

- Q: How are the heat map's ranges labeled? -> A: Zoomed or not, the CPU's bank is cut into boxed sections, each starting a row under its label: the built-in RAM ranges (zero page, the stack, the text and hi-res pages, and the RAM between them), the I/O, each slot's I/O and ROM page by its card ("Slot 2: Super Serial Card", "Slot 3: empty"), the expansion ROM, and each part of the system ROM ("ROM: Applesoft BASIC", "ROM: Monitor"). The owner: "label the regions correctly regardless" of the ranges turned on. The //c's slot ranges are its built-in ports. Each part is labeled by what it is, not by its ROM file, at the owner's request (FR-400).
- Q: What is in a heat map cell and its tip? -> A: A cell with a symbol has its name above its value, and I/O is read without side effects. The tip's first line is the cell's contents ("LOOP: BIT RD80COL  (2C 1F C0)", "KBD: C1", "Value: 42"), the tip is framed and labeled with the cell's range, PC and SP are a tag at the end of the first line, and the contrast of text and lines is at least WCAG's (FR-401).
- Q: Does the memory window label its outlines the same way? -> A: Yes: by card, and the system ROM is outlined in its parts (FR-402).
- Q: When does the heat map's tip appear? -> A: As soon as the pointer is on a cell. The last writer and reader lines end in an ellipsis until the machine's lookup arrives, then are filled in, without waiting for the pointer to rest (FR-403).
- Q: How are a range set's ranges drawn? -> A: In the same boxes as the sections, the range's title and span in the top border, not under separate headings (FR-404).
- Q: What does All to new window do on a group of several tabs? -> A: Floats the whole group in one window, and the tab selected in the group is selected in the window. A floating window has tab groups, at the owner's request (FR-405).
- Q: Which font does the debugger draw in? -> A: The debugger's theme's. With Same as Casso it follows the emulator's theme; a Casso theme chosen for the debugger draws in that theme's face and glow; the system themes draw in the system face. A tab's mark is drawn in the system face, which no theme replaces (FR-406).
- Q: Which project does a launch open with a disk in drive 1? -> A: The boot disk's, as a restart does. The machine is power cycled before its disks are mounted, so the disk mounted after that power cycle is the boot disk (FR-407).

### Session 2026-11-11 (owner decision during the validation walkthrough: breakpoint groups)

- Q: Do breakpoint groups, as Visual Studio's Breakpoints window has them, ship in 035? -> A: Yes ("1 yes", answering whether to build Add to breakpoint group). A breakpoint is in at most one group, which has a name; the pane lists each group under a heading; a row's menu adds the selected breakpoints to a group; a heading's menu enables, disables, renames, ungroups or deletes the group; BPGROUP does the same from the console; each pane action is one undo step; groups are saved with the debug project (FR-409 to FR-416).

### Session 2026-11-13 (owner decisions during the retest of the walkthrough's fixes)

- Q: Should a debug project save and restore the window layout? -> A: No ("let's not save the window layout with the debug project"). Unloading a debug file and loading a saved state each switched projects, and the switch resized and moved panes, closed tabs and moved the focus. The layout, the closed panes, the focused pane, the docks and the open views are the window's alone; a switch doesn't change them, and a project saved with them loads (FR-166 amended, FR-417).
- Q: May a control in the debugger window build a command line and run it through a mode's parser, as the breakpoint dialog built a `BPEDIT` definition? -> A: No ("GUI commands should NOT construct console text commands for parsing and execution. Call the actual functions that those depend on"). The breakpoint dialog, the Breakpoints pane's switches, a BASIC line's breakpoint and a pane's memory search each pass typed fields to the session (`BreakpointDefinition`, or a command with its operand), which `AppleWinParser::TryMakeBreakpoint` evaluates field by field. An error is worded for the field, with no command's name. The echo line is display only. FR-135 as amended.
- Q: Should the disassembly start a row at a branch or jump target inside a decoded instruction before the PC gets there? -> A: Yes, for the targets of branches, jumps and calls the machine has executed, so data that decodes as a branch doesn't add a row. Neither does an indirect jump or a target in the I/O page. FR-418.
- Q: Should the "Showing the copy in ..." infobar have Browse? -> A: Yes, unless the copy's hash is the one in the debug file; then the infobar has that its contents are the ones the program was built from, without Browse. FR-419.

### Session 2026-12-06 (owner decisions: the cards in a machine state)

- Q: A state saved before 15bc0bbc7 changed the stock cards doesn't load, because the file has only a hash of the cards it was saved with. What should a state file have? -> A: The cards themselves: each slot's card and its settings, and the machine's ports. A state without them is deleted rather than loaded ("delete any existing state that doesn't have that info. It's an unreleased feature so no big deal"). FR-420, FR-226 amended.
- Q: Why not load the parts that match and start the rest as if just powered on? -> A: The owner asked whether that was safe: "It's essentially dropping a card into a powered-on, running machine." It isn't, for a card removed or changed: code in memory accesses its slot. Probing the saved $Cn00 pages can't help either, since they are card ROM and registers, not RAM.
- Q: When a state file saved with different cards is opened, do the saved cards replace the machine's cards in settings? -> A: Yes (replaced 2026-12-08, see below). The machine is rebuilt with the saved cards before the state loads, as opening a state from another machine kind already switches machines, and the cards are saved to that machine's settings. FR-421.
- Q: After an update changes a stock machine's cards, the automatic state has the old ones. Which is used at launch? -> A: (Replaced 2026-12-08, see below.) The user chooses, from the differences between the two: "We need to show the user the difference between their current cards and the new default cards. Relying on reset isn't ok." The same goes for a machine whose cards in settings differ from new stock cards. FR-422.
- Q: What happens to a user's cards when an update changes the stock cards? -> A: They are merged: "we should probably try to merge the new config's cards with the user's config. If there are no conflicts, no problem. Otherwise they need to choose." A slot or port changed only on one side takes that change; one changed differently on both sides is the user's choice. FR-423.

### Session 2026-12-08 (owner decisions: the saved state wins)

- Q: The cards in a saved state differ from the machine's cards in settings. Which are used? -> A: The saved state's: "Saved state wins--load the saved state and set up the machine to match it." No dialog appears first, and settings don't change: they apply when the machine next starts fresh. Replaces the 2026-12-06 answers to FR-421 and FR-422.
- Q: How does the user discard a saved state and start fresh with the cards in settings? -> A: Turning the machine off, after a warning: "Maybe we map 'power off' to discarding state. We'd need a warning dialog for that." Quitting Casso is not turning the machine off, and saves the state. FR-424.
- Q: How does the user restart the machine without discarding its cards? -> A: A Reboot button on the toolbar, "because it's awkward to hit ctrl-open apple-reset with the key mapping for reset." It reboots at the emulator level on every model, keeping the running cards, rather than sending Ctrl+Open Apple+Reset, which the II and II+ don't have. FR-425.
- Q: Is Reboot a power cycle? -> A: No: "power cycle literally means disconnecting from power." Reboot cold-starts the software with memory, cards and disks kept, as Ctrl+Open Apple+Reset does on a //e or //c, with the equivalent on a ][+ and a ][. FR-425.
- Q: A card edit already rebuilds and power-cycles the machine. Does it apply at once or at the next power-on? -> A: At once, after the same warning as turning the machine off, since it discards the state. FR-426.
- Q: How do settings appear while the machine runs on saved cards that differ from them? -> A: The Machine page shows the cards in settings, with a notice that the machine runs on the cards it was saved with until it next starts fresh, and each slot or port that differs shows the running card. FR-427.

### Session 2026-12-10 (owner decisions: power cycle and switch machine)

- Q: What is the warning that discards history called? -> A: Power cycle; switching machine type is "switch machine", not a power cycle. FR-424, FR-426.
- Q: Which other paths that discard history warn first? -> A: Load State, the Super Serial Card notice's Restart, and plugging in, unplugging or swapping a disk-port drive. The drive change's restart dialog is replaced by the power cycle warning. Resuming at launch and turning history off in Settings don't warn. FR-428.
- Q: What is the feature called, and what do user-visible strings call what it records? -> A: The feature is the Casso Wayback Machine, the title of every warning that discards history; strings call what it records "history", not "saved history", and each warning's one line has the action, as in "Power cycling the Apple //e discards its history." "Saved state" means a Save State file or the automatic state. FR-424, FR-428.

### Session 2026-12-16 (owner decisions: the debugger's walkthroughs)

- Q: Does the debugger get a guided tour, and which kind? -> A: Yes, built on the walkthrough cards Casso Explorer uses (spec 053): a general walkthrough of the window plus topic walkthroughs, each opening the first time its feature is used. FR-429 to FR-438.
- Q: Does the general walkthrough open by itself? -> A: Yes, the first time the machine is paused with the debugger window open in a profile, and never again by itself. Help > Walkthroughs opens any of them at any time. FR-431, FR-434.
- Q: Does it have Casso Explorer's Show later and No thanks? -> A: Yes. A welcome card with Take the tour and No thanks comes ahead of the general walkthrough when it opens by itself, and every walkthrough has Show later, as in Casso Explorer. FR-437, FR-438.
- Q: Can a walkthrough open by itself while the machine runs? -> A: No (owner, 2026-12-17: a tour atop a running debugger is very distracting). The general walkthrough and every topic open by themselves only while the machine is paused. FR-431, FR-435.
- Q: What opens a pane's topic when the pane is open from the start, as the heat map is in the default layout? -> A: Opening a pane or clicking in one already open counts as the trigger for a topic about that pane (owner, 2026-12-17). The other conditions apply: the machine paused, no other card open, and the general walkthrough first. FR-433.
- Q: Does the heat map topic open after the general walkthrough has shown its cards? -> A: No. The general walkthrough has every card of the heat map topic, so once it closes by any means but Show later, the heat map topic is marked seen too. FR-433.
- Q: What does Close do on a card beside Show later? -> A: It closes the walkthrough for good, so beside Show later it reads "Don't show again" (owner, 2026-12-17: it needs a clear label). FR-438.
- Q: What did the owner's walk of the general walkthrough change? -> A: (owner, 2026-12-17) The reverse buttons' text adds that a missed breakpoint can be set and run back to. The Wayback Machine step covers going back in time and what starts a new history, and the separate step is gone. The source and symbols steps become one source debugging step beside the open File menu. The console's text starts with choosing another debugger's dialect. The breakpoints step lists the usual kinds, then the unusual ones. The stack step is the call stack alone. The logs step opens the View menu, the profiler step comes after the heat map's and opens the profiler, and a last step opens the Help menu on the walkthroughs. The profiler topic is a tour of the pane. FR-429, FR-430, FR-433.
- Q: Are debugging assembly, C and BASIC one walkthrough or three? -> A: Three, since they differ substantially (owner, 2026-12-17). The general walkthrough's source debugging step introduces them and doesn't mark them seen. FR-433.
- Q: Does the logs step open the submenu as well as the View menu? -> A: Yes: one step opens View > Device panels and the next View > Logs, and the last step opens Help > Walkthroughs (owner, 2026-12-17). FR-430.
- Q: Do the heat map's region labels list the soft switches that select a region? -> A: Yes, where the label's edge has room, and otherwise the label alone (owner, 2026-12-17). FR-430.
- Q: Does a trigger while the machine runs open its topic at the next pause? -> A: No (owner, 2026-12-18: pausing opened the heat map walkthrough out of nowhere). A trigger counts only while the machine is paused and no walkthrough is open, and a walkthrough chosen from the Help menu pauses the machine. FR-434, FR-435.
- Q: What did the owner's third walk change? -> A: (owner, 2026-12-18) New text on most steps; a step on the branch arrows; the byte step on a data byte, so its last reader and writer are known; and the menus, the range set list, and the byte's tip open for display only, since a demonstration's menu reacted to the pointer and closed. FR-429, FR-430.
- Q: Which devices have panels? -> A: Every device a machine publishes one for has a pane in View > Device panels. The //c's serial ports, the Super Serial Card, and the Uthernet II had none. New panels: the game port (][ and ][+), the mouse, the Sirius Joyport while attached, the language card where no MMU panel covers it, the No-Slot Clock, the speaker, the hard disk cards, and the 3.5-inch drives (owner, 2026-12-18).
- Q: What did the owner's second walk change? -> A: (owner, 2026-12-18) The general walkthrough is "Intro to the debugger" in the Help menu, set off from the topics. The Wayback Machine step has the owner's text. A step after the disassembly outlines the inputs and results beside the instruction at the PC. The ranges step opens the range set list, and a new last heat map step opens a byte's tip and menu together. FR-429, FR-430, FR-434.
- Q: What do the heat map cards cover? -> A: The Apple's 64 KB memory space first, then how the sections past main RAM are drawn (a boxed, labeled region, outlined), the Bank drop-down, and the range sets with the ranges pane, a set shown on the map as a demonstration, then the zoom (owner, 2026-12-17). FR-430, FR-433.

### Session 2026-12-18 (owner decisions: saving the trace)

- Q: How does a user save less than the newest 1,000,000 instructions? -> A: By events and counts, not by position: since the last stop, between the last two hits of a breakpoint, the last N video frames, and the last N instructions, offered in the save dialog. For an exact range, the user finds rows with Find or Go to cycle and sets start and end marks on them. The owner ruled out selecting rows and dragging a range on the Wayback Machine timeline: a million instructions is about one second, too many rows to select and too narrow a slice of the timeline to drag (owner, 2026-12-18). FR-439, FR-440.
- Q: Are the save's choices console commands too? -> A: Yes, each is a `HISTORY SAVE` argument, and the dialog runs the command (owner, 2026-12-18). FR-439.
- Q: What does Casso add to match or pass other emulators' traces (AppleWin, MAME, VICE, Mesen, GSSquared)? -> A: A save that diffs cleanly between runs (no cycle counts, or counted from the first line), a condition on the lines saved, collapsed loops, and the Trace switch unavailable while history recording is on, as in the reference. Later: chosen columns, skipping subroutines, marked interrupts, trace entries over MCP, a diff of two runs inside Casso, and the writer of a byte through the trace (owner, 2026-12-18). FR-441 to FR-443.

### Session 2026-12-21 (a stop on unstable opcodes, relayed from the coordinating session)

- Q: Can the debugger stop when a program runs an undocumented opcode whose result differs between chips? -> A: Proposed as a stop option, off by default, for the NMOS 6502 only: `ANE` ($8B), `LXA` ($AB), `SHA` ($93, $9F), `SHX` ($9E), `SHY` ($9C) and `TAS` ($9B). The stable undocumented opcodes do not stop. The 65C02 has no such opcodes, so the option is unavailable there. The owner has not yet decided whether it is built before or after 035 ships, and has not approved the command or the menu text. FR-444.

### Session 2026-12-27 (owner decision: BASIC variables)

- Q: Where are all the BASIC variables listed? -> A: In a BASIC variables tab, not under a heading in Watches. This replaces the answer of 2026-10-16. Autos lists the array elements the statement uses, and a watch's subscript can be an expression (FR-176).

### Session 2026-12-28 (owner decisions on the walk of the logs, the profiler and the projects)

- Q: Is a debug project for a debug file, or is a debug file part of a project? -> A: Part of one. A project is for the machine, the disk last booted and the program started from it or loaded from the host, as three levels in effect together. A symbol, debug or source file never chooses a project. This replaces the answer of 2026-10-09 on the signal, and FR-167, FR-169, FR-365 and FR-407. FR-490 to FR-502.
- Q: Which disk is the project's? -> A: The disk last booted ("it might start from the HD, but I did PR number 6 to boot the disk"), not the disk in drive 1 at power-on. The machine is not part of the disk's key. FR-491.
- Q: Does a program on a disk get a project apart from the disk's? -> A: Yes: the ProDOS system program last started, a file started with BRUN, and a BASIC program started with RUN or loaded with LOAD. BLOAD on the machine does not. Tapes do not. FR-492.
- Q: Are the earlier project's items offered to the new one? -> A: No ("We don't need to bring items over, this is unreleased code"). `PROJECT MERGE` stays. Old project files are not converted. FR-495, FR-502.
- Q: Which control does a pane with rows that expand use? -> A: One level of groups with columns is a grouped list. Several levels with no columns is a tree. Several levels with columns is a list with tree rows. Every pane uses the standard Dxui controls, and a missing feature is added to the control. FR-503, FR-504.
- Q: Which color is sent data in the serial and network logs? -> A: The hotter one, since far more is received than sent. FR-509.
- Q: Which unit is the serial and network graphs' position and width in? -> A: Time, with the bit time for a serial port, and cycles in the tooltip. FR-512.
- Q: Which bytes does a disk log's hex view display? -> A: The bytes as they were at the row's time, for a read and for a write, correct in the Wayback Machine, with two writes of one block each displaying its data. The state file must not grow for it. FR-511.
- Q: Which additions does the video log get? -> A: The resulting mode, the instruction that changed the switch, the beam's place in words, repeating changes collapsed, a lane graph, a picture of the frame, and optional rows for the reads a program times itself by, with no added storage in the state file. FR-514.

### Session 2026-12-22 (owner decisions: whole disk images in a machine state)

- Q: Does a machine state have the whole image of a hard disk or a 3.5-inch disk? -> A: Yes, as it does for a 5.25-inch disk. A state loads with the image file missing. The rules for a changed file are in contracts/machine-state-file.md. FR-445.
- Q: What happens when the changed file of a hard disk is used? -> A: The machine restarts, since the running program has the disk's earlier contents in memory. This applies to hard disks only. FR-446.
- Q: What is the prompt's text after the user loads a state? -> A: "This disk's file changed after the state was saved." FR-446.
- Q: How long may a save take at exit? -> A: About 0.5 s for the first save that packs an image. A save that takes longer has a progress dialog. An image that hasn't changed isn't packed again. FR-447.
- Q: Is a 3.5-inch WOZ disk included? -> A: Yes. A flush no longer replaces a WOZ file that another program changed. FR-445.
- Q: What does an automatic resume do when a disk's file changed after the save? -> A: The same as a file changed while the machine runs: the machine resumes with the state's disk and the "Disk modified outside Casso" prompt appears, for every type of disk. There is no cold start. FR-446.
- Q: What happens when another program changes a hard disk's or 3.5-inch disk's file while the machine runs? -> A: The same prompt appears as for a 5.25-inch disk. Writes the guest made go to a new file, and the changed file is never overwritten. FR-448.
- Q: Which errors can a disk in a state file have? -> A: A damaged or altered image is reported as a damaged state file. An image that doesn't fit its drive is a Casso bug, with the same report and an assert. A file that doesn't open doesn't fail the load, since the state has the disk. FR-449.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Break into a running program from a script (Priority: P1, delivered)

A developer, or an automated session diagnosing a bug, runs a disk headlessly,
stops at an address, inspects registers and memory, steps a few instructions,
and resumes -- entirely from a script, with no window.

**Why this priority**: This is the engine and the command language with the
smallest possible surface around them. It is useful the day it lands (bug
diagnosis such as the //c VBL spin needed exactly this), it is fully testable
without a window, and every later story is another way into the same engine.

**Independent Test**: Run the command-line tool in debug mode against a
fixture machine with a script that sets a breakpoint, runs, prints registers,
dumps memory, steps, and exits. Compare output to expected text and to the
structured form.

**Acceptance Scenarios**:

1. **Given** a script that enters a loop at $0300 reading $C019, sets a
   memory-read breakpoint on $C019 (`bpmr C019`), runs, and prints registers,
   **When** the tool runs it, **Then** execution stops after the instruction
   that read $C019, the stop reports that instruction's address, and the
   registers are printed.
2. **Given** a stopped machine, **When** the script steps three instructions,
   **Then** the program counter advances through exactly those instructions and
   each step is reported.
3. **Given** a script whose stop condition never occurs, **When** it runs,
   **Then** the run ends at its cycle budget and reports that the budget was
   reached, rather than hanging.
4. **Given** the same script and disk, **When** it is run twice, **Then** both
   runs produce identical output.
5. **Given** structured output is requested, **When** the script runs, **Then**
   every reply is a structured record containing the same information as the
   text output.

---

### User Story 2 - Use Apple II Monitor syntax (Priority: P1, delivered)

A user fluent in the Apple II Monitor switches the debugger to Monitor mode and
works exactly as at a `*` prompt: `300.3FF`, `300L`, `300: A9 00`,
`dest<start.endM`, `^E`. Every Monitor command from every Apple II ROM works on
every machine.

**Why this priority**: Monitor syntax is the platform's own debugging
language, and supporting both it and AppleWin's syntax is a core decision of
this feature. It shares the engine with Story 1 and adds no new surface, so it
belongs in the first delivery.

**Independent Test**: In a batch script, switch to Monitor mode and run each
command in the Monitor command set against a fixture machine; compare output
with the Monitor's documented output format.

**Acceptance Scenarios**:

1. **Given** Monitor mode, **When** the user enters `300.30F`, **Then** memory
   prints in Monitor format (`0300- A9 00 8D ...`).
2. **Given** Monitor mode on a //e (whose ROM has no step command), **When** the
   user enters `300S`, **Then** the machine steps one instruction at $300.
3. **Given** Monitor mode, **When** the user enters `41<300.3FFS`, **Then** every
   address from $300 to $3FF holding $41 is printed.
4. **Given** Monitor mode, **When** the user enters `^E` or presses Ctrl+E,
   **Then** the registers are shown; **and when** the next input is
   `: 01 02 03`, **Then** A, X and Y become $01, $02 and $03.
5. **Given** Monitor mode, **When** the user enters `800.9FFW out.bin` and later
   `800.9FFR out.bin`, **Then** the range is written to and read back from that
   host file.
6. **Given** a breakpoint set in AppleWin mode, **When** the user switches to
   Monitor mode and lists breakpoints, **Then** the same breakpoint is listed.

---

### User Story 3 - Attach to a running Casso (Priority: P2, delivered)

A tool running outside Casso -- a script, or the VS Code debug adapter in a
later feature -- connects to an instance the user is already using, sends
debugger commands, receives replies, and is notified when the machine stops.

**Why this priority**: It is the only way into a session the user started
interactively, and the VS Code debug adapter depends on it. It follows Story 1
because it reuses the same commands and replies over a channel.

**Independent Test**: Start Casso, connect to its channel from a script, set a
breakpoint, resume, and confirm a stop notification arrives when the machine
reaches the address.

**Acceptance Scenarios**:

1. **Given** a running Casso, **When** a client connects and sends
   `bpmr C000`, **Then** it receives a reply with the same content batch mode's
   structured output contains for that command.
2. **Given** a connected client and a set breakpoint, **When** the machine
   reaches it, **Then** the client receives a stop notification without polling.
3. **Given** two Casso instances running at once with their debugger windows
   open, **When** a client lists instances and connects to one process ID,
   **Then** it reaches exactly that instance and the other is unaffected.
4. **Given** a Casso run by a different user account, **When** a client
   connects, **Then** the connection is not accepted.
5. **Given** a Casso whose debugger window is closed, **When** a client tries
   to connect, **Then** no channel exists and the instance is not listed.
6. **Given** two connected clients, **When** one sets a breakpoint and the
   machine reaches it, **Then** both receive the stop notification.

---

### User Story 4 - Debug in a window beside the emulator (Priority: P1)

A user opens a debugger window beside the running emulator and debugs with the
mouse and a command line: disassembly with the current line marked, each
line's own label and symbolic operands, registers, stack, watches, breakpoints
set by double-clicking in the disassembly, and buttons for step, step over,
step out, run and run to cursor. The panes are dense: a monospace font, rows
no taller than the text needs, columns sized to their contents with minor
padding, and every pane tall enough to show its list.

**Why this priority**: The window is what a user sees first, and the first
version's oversized rows, blank symbol column and one-row breakpoint pane read
as unfinished beside AppleWin. Everything else in this feature is shown
through these panes.

**Independent Test**: With the Mockingboard speech demo running and its debug
file loaded, open the window, stop at `Sing`, and confirm the disassembly
shows `Sing` on its line and `STA PTR` rather than `STA $06`; confirm the
breakpoint, watch and stack panes show every entry; measure the row height
against the font's line height.

**Acceptance Scenarios**:

1. **Given** a running machine, **When** the user opens the debugger window and
   pauses, **Then** disassembly around the program counter, registers, flags,
   stack, breakpoints, watches and memory are shown, and the current line is
   marked.
2. **Given** symbols are loaded, **When** the disassembly shows an instruction
   at a symbol's address, **Then** the symbol is shown on that line, and an
   operand equal to a symbol's address is shown as the symbol.
3. **Given** the window is open, **When** the user double-clicks a disassembly
   line, **Then** a breakpoint is set there and shown in the breakpoint list;
   a second double-click clears it.
4. **Given** three breakpoints, two watches and a stack, **When** the window
   is at its default size, **Then** all of them are visible without scrolling.
5. **Given** the window's command line, **When** the user enters any command
   valid in the selected mode, **Then** it behaves exactly as it does in batch
   mode, and the reply appears in the console pane.
6. **Given** a Monitor-mode `R` or `W` with no file name, **When** the user
   enters it in the window, **Then** a file picker opens and the command runs
   with the chosen file.

---

### User Story 5 - Edit memory in place (Priority: P1)

A user opens up to four memory windows, each at its own address, chooses bytes,
words or double words, clicks a cell and types a new value. Each value is
written the moment it is complete and focus moves to the next cell, so a run
of bytes can be typed straight through. The text column beside the hex is
editable the same way. A mistake is undone with the usual key.

**Why this priority**: Poking memory through a separate box is the first
version's most visible shortcut. Direct editing is how every desktop debugger
works, and the speech demo's parameter tables are the kind of data a user
wants to change while watching the result.

**Independent Test**: Open a memory window at $0300, type `A9 41 60` into
three consecutive byte cells, confirm the machine's memory holds those bytes
after each keystroke pair, undo twice, and confirm the first byte remains and
the other two are restored.

**Acceptance Scenarios**:

1. **Given** a memory window showing bytes, **When** the user clicks a cell and
   types two hex digits, **Then** the byte is written to the machine and focus
   moves to the next cell.
2. **Given** a memory window showing words, **When** the user types four hex
   digits, **Then** the word is written low byte first and focus moves to the
   next word.
3. **Given** a memory window's text column, **When** the user types a
   character over a cell, **Then** the corresponding byte becomes that
   character's code and focus moves to the next character.
4. **Given** edits were made in a window, **When** the user presses undo,
   **Then** the most recent edit's previous value is written back, one edit at
   a time, in reverse order.
5. **Given** a cell in ROM, **When** the user edits it, **Then** the value shows
   in the window and in disassembly and the machine reads the patched value;
   undo restores the original.
6. **Given** a cell in the I/O range, **When** the user tries to edit it,
   **Then** the cell is not editable and the window says how to write an I/O
   address.
7. **Given** four memory windows, **When** each is set to a different address
   and grouping, **Then** each shows its own view and edits in one appear in
   any other showing the same address.

---

### User Story 6 - Debug at source level (Priority: P1)

A user assembles a program with Casso's assembler, loads the debug file, and
debugs against the source: each source file opens in a document of its own,
the one holding the program counter follows it as the machine stops and
steps, breakpoints are set on source lines, and step into,
step over and step out move by source line. A program built with another
assembler that writes cc65's debug format debugs the same way. A program
whose only artifact is a listing from real Merlin debugs against the listing.

**Why this priority**: Neither AppleWin nor GSSquared has it, and Casso is the
only Apple II emulator that ships its own assembler. Live memory beside the
user's own source is the feature the others cannot copy without first writing
an assembler.

**Independent Test**: Assemble the Mockingboard speech demo with `-g`, load its
debug file, set a breakpoint on the source line of `Sing`, run, and confirm
the source document shows that line marked; step over a `JSR` with inline
parameters after it and confirm the step lands on the next source line;
change one byte of the source, drag it onto the debugger, and confirm the
mismatch warning.

**Acceptance Scenarios**:

1. **Given** a debug file whose source files are beside it, **When** the user
   loads it and the machine stops, **Then** the file holding the program
   counter opens in a source document with the line marked, and the
   disassembly pane shows the same instruction.
2. **Given** a source document, **When** the user steps into, over or out,
   **Then** the machine stops at the first instruction of a different source
   line (into), the next source line in the same routine after any calls
   return (over), or the line after the call that entered the routine (out).
3. **Given** a `JSR` followed by inline parameter bytes, **When** the user
   steps over it, **Then** the machine stops on the source line after the
   parameters, not inside them.
4. **Given** a recursive routine, **When** the user steps over its `JSR` to
   itself, **Then** the machine stops when that call returns, not when a deeper
   call reaches the same address.
5. **Given** a macro invocation, **When** the machine stops inside its
   expansion, **Then** the source document shows the invocation line, marks
   that the position is inside a macro, and can show the body line on request,
   in the document of the file that holds the body.
6. **Given** a source file is not beside the debug file, **When** the debug
   file is loaded, **Then** the folders where sources were found before are
   searched, and a file with the recorded name, size and hash is used without
   asking.
7. **Given** no matching file is found, **When** the user drags a source file
   onto the debugger, **Then** it is matched by hash to the debug file's entry
   and its folder is remembered for later.
8. **Given** a file whose text differs from the one the program was built
   from, **When** it is opened, **Then** its source document opens with a
   visible warning that lines may not match.
9. **Given** a debug file written by another assembler in cc65's format,
   **When** it is loaded, **Then** its files, lines and symbols work exactly as
   Casso's own.
10. **Given** a listing from real Merlin and no source files, **When** it is
    loaded, **Then** the listing itself is the source view, with its addresses
    mapped to its lines.
11. **Given** a program built from a main file and an included file, **When**
    the user steps from one into the other, **Then** each file has a document
    tab of its own, the one holding the program counter is in front with the
    PC marker ahead of its title, and returning to the first file brings its
    existing document forward rather than opening a second.
12. **Given** several source documents open, **When** the user closes one,
    **Then** only that file's document closes; **When** the debugger is closed
    and reopened, **Then** the documents still open come back, each at the line
    it showed.

---

### User Story 7 - Arrange the debugger like Visual Studio (Priority: P2)

A user drags the panes into the layout they want: side by side, stacked,
tabbed together, or floated onto a second monitor. A pane can be pinned to
auto-hide at an edge. The layout is saved and restored, and the whole thing
works from the keyboard for a user who does not drag.

**Why this priority**: Every pane in this feature is useful on its own, but
real work needs several visible at once in an order the user chooses. A fixed
layout makes the source documents, four memory windows, the trace and the device
panels compete for one grid.

**Independent Test**: Drag the memory pane to the right edge, tab the trace
under it, float a source document onto a second monitor, close and reopen the
debugger, and confirm the layout is restored; unplug the second monitor and
confirm the floated pane comes back onto the primary one.

**Acceptance Scenarios**:

1. **Given** the debugger window, **When** the user drags a pane's title,
   **Then** drop zones appear for each side of each group and for tabbing, and
   dropping places the pane there.
2. **Given** two panes side by side, **When** the user drags the splitter
   between them, **Then** both resize, and neither shrinks below its minimum.
3. **Given** a docked pane, **When** the user drags it outside the window or
   chooses Float, **Then** it becomes its own top-level window, and it can be
   dragged back into a drop zone.
4. **Given** a pane, **When** the user pins it to auto-hide, **Then** it
   collapses to a tab on the window edge, and a click on the tab slides it out
   over the other panes and a second click slides it back.
5. **Given** a pane, **When** the user opens its Dock To menu, **Then** it can
   be docked to any side, tabbed with any listed pane, or floated without the
   mouse; arrow keys move it within its group.
6. **Given** a floated pane on a monitor with a different scale factor,
   **When** it is dragged across the boundary, **Then** it renders at each
   monitor's scale with no blurring.
7. **Given** a saved layout, **When** the debugger is reopened, **Then** the
   layout is restored; a pane whose monitor is absent opens on the primary
   monitor.
8. **Given** a group of tool windows such as Watch and Locals, **When** the
   user looks at it, **Then** it has a title bar with the active pane's title,
   a menu, a pin and a close button, and its panes' tabs run along the bottom
   with the selected tab joined to the pane, as in Visual Studio.
9. **Given** the Source and Disassembly documents, **When** the user looks at
   their group, **Then** their tabs run along the top with the selected tab
   filled and outlined and a close button on it, and the `+` after the last
   Disassembly tab opens another view.
10. **Given** two groups, **When** the user clicks into one, **Then** that group
    shows an accent border and an accent outline on its selected tab, and the
    other shows neither.
11. **Given** more tabs than fit a group's width, **When** the user looks at the
    strip, **Then** arrows at its ends scroll the tabs into reach, and no tab's
    title is cut short.

---

### User Story 8 - Look back at what ran (Priority: P2)

A user turns on tracing, lets a program run to a crash or a breakpoint, and
scrolls back through the instructions that led there: for each, the cycle
count, program counter, opcode bytes, registers, the address read or written,
the direction, the data byte, and the symbol at that address.

**Why this priority**: Retrospective debugging answers "how did it get here",
which breakpoints cannot. GSSquared retains 100,000 instructions; AppleWin
only writes a trace to a file. Every field is already computed by the
cycle-accurate core.

**Independent Test**: Turn tracing on, run the speech demo to a watchpoint on
the speech chip's data register, and confirm the trace pane shows the write
that stopped it as its last entry, with the register values and the symbol
`SPHON`; scroll back and confirm entries are in execution order with
increasing cycle counts.

**Acceptance Scenarios**:

1. **Given** tracing is off, **When** the machine runs, **Then** emulation
   speed is the same as before the debugger existed.
2. **Given** tracing is on, **When** the machine runs 100,000 instructions or
   more, **Then** the most recent 100,000 are retained and older ones are
   dropped.
3. **Given** a retained trace, **When** the machine stops, **Then** the trace
   pane shows the entries ending at the stop, and the user can scroll to any
   earlier entry.
4. **Given** a trace entry that read or wrote memory, **When** it is shown,
   **Then** it carries the address, the direction and the data byte, and the
   symbol for that address when one is loaded.
5. **Given** a retained trace, **When** the user saves it, **Then** a file with
   every retained entry is written.

---

### User Story 9 - Inspect a device (Priority: P2)

A user opens a panel for a device and watches its state: the Disk II's phase
magnets, quarter track, motor and read state; the MMU's soft switches and
which bank each page reads and writes from; the video mode; the keyboard
latch and modifiers; the Mockingboard's timers and sound registers; the
printer's head; the cycle counters. The panels update while the machine runs
and freeze when it stops.

**Why this priority**: GSSquared ships nine such panels and AppleWin shows the
soft switches; Casso has none. The state already exists in the device models,
several of which are richer than either competitor's.

**Independent Test**: Boot a disk with the Disk II panel open and watch the
quarter track and phases change during the boot; stop, and confirm the panel
freezes on the stopped state; switch to a machine without a Mockingboard and
confirm that panel is not offered.

**Acceptance Scenarios**:

1. **Given** the debugger window, **When** the user opens the panel list,
   **Then** every device in the current machine that publishes diagnostics is
   listed, and only those.
2. **Given** an open device panel and a running machine, **When** the device's
   state changes, **Then** the panel shows the new state within one frame.
3. **Given** a register shown with a bit decode, **When** its value changes,
   **Then** each bit's label and state are shown.
4. **Given** the MMU panel, **When** the user views the memory map, **Then** a
   bar shows every page colored by what it reads from and writes to.
5. **Given** the Disk II panel, **When** the drive seeks, **Then** the head
   graphic moves across the tracks at quarter-track resolution.
6. **Given** a machine is switched, **When** the new machine has different
   devices, **Then** the panel list changes to match and panels for absent
   devices close.

---

### User Story 10 - Stop on a condition (Priority: P3)

A user sets a breakpoint that stops only when an expression is true at that
address, such as `BP Loop IF X == 3 & *PTR != 0`, and a value breakpoint
that stops when a memory location becomes a given value. `BPR A=0` works with
or without spaces.

**Why this priority**: AppleWin's register conditions set the bar and Casso
already matches them. Expressions over memory and symbols put Casso ahead of
both competitors, and the expression evaluator already exists.

**Independent Test**: In batch, set `BP 0300 IF A == 41` on a loop that
counts A up, run, and confirm the stop reports A as $41; set a value
breakpoint on $0400 becoming $C1, run a program that stores $C1 there on its
tenth pass, and confirm the stop's hit count.

**Acceptance Scenarios**:

1. **Given** a breakpoint with an expression, **When** the machine reaches the
   address and the expression is false, **Then** the machine does not stop and
   the breakpoint's hit count does not change.
2. **Given** the same breakpoint, **When** the expression is true, **Then** the
   machine stops and the stop reports the expression and its value.
3. **Given** an expression that cannot be evaluated (an unknown symbol), **When**
   the breakpoint is set, **Then** the command reports the error and no
   breakpoint is created.
4. **Given** a value breakpoint on an address, **When** a write leaves the
   address holding the given value, **Then** the machine stops; a write of any
   other value does not stop it.
5. **Given** `BPR A=0`, **When** entered without spaces, **Then** it sets the
   same breakpoint as `BPR A 0`.

---

### User Story 11 - Find the expensive code (Priority: P3)

A user profiles a run and reads which opcodes and addressing modes consumed
the cycles, which addresses ran hottest, and how many cycles were avoidable
penalties: indexed reads that crossed a page, taken branches, and branches
that crossed a page.

**Why this priority**: AppleWin's `PROFILE LIST` reports cycles by opcode;
GSSquared has nothing. Attributing avoidable penalties is a step past both,
and it matches how Casso's own performance work is done.

**Independent Test**: Profile a loop of `LDA $10FF,X` with X crossing the
page half the time, and confirm the histogram attributes the page-crossing
cycles separately from the instruction's base cycles.

**Acceptance Scenarios**:

1. **Given** profiling is on, **When** the machine runs, **Then** `PROFILE
   LIST` shows, per opcode and addressing mode, the count, the cycles and the
   share of the total.
2. **Given** profiling is on, **When** the user asks for the per-address view,
   **Then** the addresses that consumed the most cycles are listed with their
   symbols.
3. **Given** a run with page crossings and taken branches, **When** the user
   lists the profile, **Then** the penalty cycles are shown apart from base
   cycles, by kind.
4. **Given** a profile, **When** the user saves it, **Then** a file with the
   same content is written.

---

### User Story 12 - Use GSSquared's syntax (Priority: P3)

A user coming from GSSquared switches the debugger to its command mode and
uses its words: `bp C000.C0FF`, `bpd C010 rw`, `bpi C010 rw`, `nobp 3`,
`watch 40.4F`, `l C000`, `sload "labels.lbl"`, `load`, `save`, `set`, `move`,
and `o` and `r` to step over and out. In GSSquared itself stepping is done
with keys in its window (Space and F10 step, O steps over, R steps out,
Return resumes), which the GSSquared key scheme matches; `o` and `r` as typed
commands are Casso's additions so a script can step in this mode.

**Why this priority**: It is a third parser over the same engine, small and
independent, and it removes the last reason a GSSquared user would need to
learn new words.

**Independent Test**: In batch with the GSSquared mode selected, run each
command in its command list against a fixture machine and compare the effect
with the same command in AppleWin mode.

**Acceptance Scenarios**:

1. **Given** GSSquared mode, **When** the user enters `bpd C010 rw`, **Then** a
   read-and-write watchpoint is set on $C010 and is listed by `bp`, in
   GSSquared's listing format.
2. **Given** GSSquared mode, **When** the user enters `2000.201F`, **Then**
   memory prints in GSSquared's dump format, 16 bytes per line with ASCII.
3. **Given** GSSquared mode, **When** the user sets the output format to
   AppleWin and enters `2000.201F`, **Then** memory prints in AppleWin's
   format; **and when** the user switches the input mode to Monitor, **Then**
   the output format becomes Monitor's.
4. **Given** GSSquared mode, **When** the user enters `2000:AA 55`, **Then**
   $2000 and $2001 hold $AA and $55.
5. **Given** a breakpoint set in GSSquared mode, **When** the user switches to
   AppleWin mode and enters `BPL`, **Then** the same breakpoint is listed.
6. **Given** GSSquared mode, **When** the user enters `00/300`, **Then** it
   means $0300; **and when** the user enters `E1/300`, **Then** the reply says
   only bank 00 exists on this machine and nothing changes.
7. **Given** GSSquared mode, **When** the user enters `map` or `video`,
   **Then** the reply says the command needs a IIgs and nothing changes.
8. **Given** GSSquared mode, **When** the user asks for help, **Then**
   GSSquared's commands are listed by category, alphabetical within each,
   followed by the Casso commands GSSquared has no equivalent for; `DISK` is
   among them and runs when typed, and AppleWin's `R` is not listed.
9. **Given** the Dialect picker, **When** the user chooses Casso, **Then**
   every command Casso implements runs by bare name, and help lists all of
   them in the same layout.

---

### User Story 13 - See how the program got here (Priority: P2)

A user stopped deep inside a program opens the call-stack pane and sees the
chain of calls that led to the current instruction: each caller's address and
symbol, innermost first. They double-click a frame and the disassembly moves
to the call site. When the program has done something to the stack that no
mechanism can see through, the pane says where the chain breaks and why,
instead of showing frames it has lost track of.

**Why this priority**: AppleWin shows only the raw stack bytes. Mesen tracks
calls as they run; VICE has a backtrace. Casso can do both and, unlike either,
say when the answer cannot be trusted. It shares the run hook with the trace
ring, so it follows User Story 8.

**Independent Test**: On a fixture program with a recursive routine, a routine
that reads inline parameters after its `JSR`, and an interrupt handler, stop
at a known depth and compare the pane's frames with the true chain; then run
each stack manipulation in FR-069 and confirm the pane reports the break at
the instruction that caused it.

**Acceptance Scenarios**:

1. **Given** the machine stopped three calls deep with recording on, **When**
   the user opens the pane, **Then** three frames are shown innermost first,
   each labeled recorded, with the caller's address and symbol.
2. **Given** the debugger attached after the program had already made two
   calls, **When** the user opens the pane, **Then** the frames recorded since
   attaching are labeled recorded, the two below them are labeled guessed from
   the stack walk, and the boundary between them is marked.
3. **Given** a routine that pulls its return address, reads two inline
   parameter bytes and returns past them, **When** it returns, **Then** the
   pane reports that the frame returned past inline parameters and does not
   mark the chain broken.
4. **Given** a program that executes `TXS`, **When** the user opens the pane,
   **Then** a separator row names `TXS` and its address, and every frame below
   it is shown as unverified.
5. **Given** the machine stopped inside an interrupt handler, **When** the
   user opens the pane, **Then** the interrupt is a frame of its own, labeled
   as an interrupt, above the frame it interrupted.
6. **Given** the pane open, **When** the user double-clicks a frame, **Then**
   the disassembly moves to the `JSR` that made the call.
7. **Given** the mechanism set to stack walk only, **When** the user opens the
   pane, **Then** every frame is labeled guessed and no recorded frame is used.

---

### User Story 14 - Use WinDbg's syntax (Priority: P3)

A user who lives in WinDbg switches the debugger to its command mode and uses
the words they know: `bp 300`, `ba w1 c010`, `bl`, `db 2000 l20`,
`eb 300 a9 41`, `t`, `p`, `gu`, `k`, `r`, `u`, `x start*`, `? 300+10`,
`.formats 41`, and `!switches` for Casso's own commands.

**Why this priority**: It is a fourth parser over the same engine, like
GSSquared's, and no other Apple II debugger offers it. It follows User
Story 12 and User Story 13, since `k` needs the call stack.

**Independent Test**: In batch with WinDbg mode selected, run each command in
FR-022c against a fixture machine and compare the effect with the same
command in AppleWin mode.

**Acceptance Scenarios**:

1. **Given** WinDbg mode, **When** the user enters `ba w1 c010`, **Then** a
   write watchpoint is set on $C010 and `bl` lists it in WinDbg's listing
   layout.
2. **Given** WinDbg mode, **When** the user enters `db 2000 l20`, **Then** 32
   bytes print in WinDbg's dump layout, with the address, hex bytes and ASCII.
3. **Given** WinDbg mode and a stopped machine, **When** the user enters `k`,
   **Then** the call stack prints, one frame per line, with each frame's
   provenance.
4. **Given** WinDbg mode, **When** the user enters `bp main.a65:12`, with or
   without WinDbg's backquotes, **Then** a breakpoint is set on that source
   line.
5. **Given** WinDbg mode, **When** the user enters `~` or `lm`, **Then** the
   reply says the command has no meaning on this machine and nothing changes.
6. **Given** WinDbg mode, **When** the user enters `!switches`, **Then** the
   soft switches are listed, the same as `SWITCHES` in AppleWin mode.
7. **Given** WinDbg mode, **When** the user enters `0x300`, `300` or `$300` as
   an address, **Then** all three mean $0300.

---

### User Story 15 - Skip routines when stepping (Priority: P3)

A user stepping through their program adds `COUT` and `RDKEY` to the step
filter. From then on a step into `JSR COUT` behaves as a step over, so they
never land in the ROM's output routine, while a step into their own routines
still enters them.

**Why this priority**: Small, reachable from every mode and every key scheme,
and it removes the most common reason to reach for step over by hand on the
Apple II.

**Independent Test**: With `COUT` in the filter, step into a `JSR COUT` and
confirm the stop is at the instruction after the `JSR`; clear the filter and
confirm the same step stops at `COUT`'s first instruction.

**Acceptance Scenarios**:

1. **Given** `COUT` in the filter, **When** the user steps into `JSR COUT`,
   **Then** the stop is at the instruction after the `JSR`.
2. **Given** an empty filter, **When** the user steps into the same `JSR`,
   **Then** the stop is at $FDED.
3. **Given** a filter entry given as an address range, **When** the user steps
   into any routine in the range, **Then** it is stepped over.
4. **Given** source-level stepping on, **When** a source line calls a filtered
   routine, **Then** the step lands on the next source line, not inside the
   routine.
5. **Given** the filter set in one mode, **When** the user switches mode,
   **Then** the filter still applies.

---

### User Story 16 - Read the program in the code pane (Priority: P1)

A user stepping through their program watches the code pane. It stays still
while the PC moves down the lines it shows, and when the PC leaves them it
comes back with the PC in the middle. Beside each instruction the pane shows
what the instruction will touch: the byte at its effective address, the value
behind a symbol, the flags a branch tests. The user scrolls up through the
code that led here, clicks the gutter to set a breakpoint, and double-clicks a
word to select it.

**Why this priority**: The code pane is where a debugging session is spent.
A pane that jumps on every update, hides what led to the PC, or makes the user
compute effective addresses by hand fails the window's first purpose.

**Independent Test**: Pause on a loop, step through it, and confirm the pane's
first line does not change while the PC stays on shown lines; step out of the
shown lines and confirm the PC returns mid-pane; scroll to $0000 and to $FFFF;
confirm `STA $067B` shows the byte at $067B and `BEQ` shows Z.

**Acceptance Scenarios**:

1. **Given** the PC on a shown line, **When** the user steps to another shown
   line, **Then** the pane does not scroll and only the PC marker moves.
2. **Given** the PC on a shown line, **When** a step takes it off the shown
   lines, **Then** the pane re-anchors with the PC in its vertical middle.
3. **Given** a pane of any height, **When** it is displayed, **Then** it is
   filled with lines.
4. **Given** the pane at any address, **When** the user scrolls up or down,
   **Then** it scrolls through the whole address space.
5. **Given** a row, **When** the user clicks its left gutter, **Then** a
   breakpoint is set there, shown as a filled red dot; clicking again clears it.
6. **Given** a row, **When** the user double-clicks a word in it, **Then** the
   word is selected and no breakpoint changes.
7. **Given** `STA $067B`, `LDA KBD` and `BEQ $C918`, **When** they are shown,
   **Then** they carry the byte at $067B; KBD's address and the byte there; and
   the value of Z.
8. **Given** the current instruction is a branch or jump whose destination is
   on screen, **When** the pane is shown, **Then** the destination row is
   highlighted.
9. **Given** another pane moves the code pane to an address, **When** the
   pane scrolls, **Then** the target row is marked.

---

### User Story 17 - Work the data panes directly (Priority: P2)

A user inspects and changes state from the panes themselves. They type an
addressing expression into the memory pane's Go to box and land on the
effective address at the top-left. Bytes that change between updates light
up. In the watch pane, automatic watches show what the current instruction
touches; the user adds their own watches, edits an expression or a value in
place, and undoes a change. In the breakpoints pane they disable a breakpoint
by its circle, jump to one by double-clicking it, and edit its type from a
context menu.

**Why this priority**: These panes exist to be worked, not only read; each
interaction here replaces a typed command with the gesture the user already
knows from Visual Studio.

**Independent Test**: Enter `(3E),Y` in Go to and confirm the pane's first cell
is the effective address; change a byte from the console and confirm it is
highlighted in the pane; double-click a watch value, type a new byte, and
confirm memory holds it and undo restores it; click a breakpoint's circle and
confirm it disables without being removed.

**Acceptance Scenarios**:

1. **Given** the Go to box, **When** the user enters a hex address, a register
   or an addressing expression, **Then** the pane goes to the effective address
   and shows it at its top-left.
2. **Given** a memory pane, **When** a shown byte changes between updates,
   **Then** it is highlighted, and unchanged bytes are not.
3. **Given** a focused byte, **When** the pane is shown, **Then** it has a
   distinctive background and a bright foreground.
4. **Given** an instruction at the PC, **When** the watch pane updates, **Then**
   its automatic watches list what that instruction and the previous one read
   or write, above a separator and the manual watches.
5. **Given** a manual watch, **When** the user double-clicks its expression or
   its value and types, **Then** the expression is replaced or the value is
   written; undo in the watch pane reverses it without touching the memory
   pane's history.
6. **Given** a breakpoint row, **When** the user clicks its circle, **Then** it
   toggles between enabled (filled) and disabled (outline).
7. **Given** a breakpoint row, **When** the user double-clicks it, **Then** the
   code pane goes to its address and the breakpoint remains.
8. **Given** a breakpoint row, **When** the user opens its context menu,
   **Then** it can be removed, or edited including its type and the fields that
   type needs.
9. **Given** the Breakpoints window, **When** the user clears a row's
   checkbox, **Then** the breakpoint is disabled and its mark becomes a ring;
   checking it enables it again.
10. **Given** the Breakpoints window's New drop-down, **When** the user chooses
    Data breakpoint and gives a range and an access, **Then** a watchpoint is
    added and shown as a row; Undo removes it and Redo adds it back.
11. **Given** several breakpoints, **When** the user chooses Disable all,
    **Then** every row's checkbox clears in one step, and one Undo checks them
    all again.
12. **Given** the column headings' context menu, **When** the user checks Address and
    unchecks Condition, **Then** the list shows an Address column and no
    Condition column, and does so again after the debugger reopens.
13. **Given** a breakpoint set from a source line, **When** the user chooses
    Go to source code, **Then** that file's document opens at the line; Go to
    Disassembly moves the code pane to its address.
14. **Given** breakpoints, **When** the user exports them to a file, clears
    them and imports the file, **Then** the same breakpoints return, with the
    same enabled states, conditions and When hit settings.
15. **Given** a write watchpoint, a breakpoint on a line of the loaded source,
    one set as `BP FDED` and one set as `BP COUT`, **When** the pane opens,
    **Then** their Kind cells are "Memory", "Breakpoint", "Breakpoint" and
    "Function", and their Trigger cells "Write", "Execute", "Execute" and
    "Execute" (a symbol at the address does not make a function breakpoint;
    setting it by the symbol's name does); **and when** the user clicks the
    Kind heading, **Then** the rows group by kind in FR-117's order, each
    kind's rows in the order they were set. Added 2026-10-08, and amended
    the same day, again when Trigger was added, and on 2026-10-28 for
    function breakpoints.

---

### User Story 18 - Find and type commands without reading the manual (Priority: P2)

A user who knows another debugger, or who has forgotten a command, gets from
not knowing to a running command without paging through every command. Help
is sorted into sections they can ask for one at a time or search; a command
from another dialect, or a typo, is answered with the command that works here,
ready to accept with one key; the command box completes command names and
earlier lines the way PowerShell does; and every change a command makes is
confirmed in one line. Added 2026-09-29 after comparing with GSSquared's
debugger, whose console answers a wrong guess with "unknown command" and a
removal with nothing.

**Why this priority**: The console is the debugger's main way in, and with
five dialects a wrong guess is the common case, not the rare one.

**Independent Test**: In GSSquared mode, type `bpc 1`, press Tab and Return,
and the breakpoint is removed with a confirmation; type `help breakpoints`
and only breakpoint commands are listed.

**Acceptance Scenarios**:

1. **Given** any mode, **When** the user types `help`, **Then** the console
   lists the help sections and how to ask for each, not every command.
2. **Given** any mode, **When** the user types `help breakpoints`, **Then**
   only that section's commands are listed, in the one help layout; `help all`
   lists every command.
3. **Given** any mode, **When** the user types `help watch`, `help bp*` or
   `help /^bp[de]/`, **Then** every command whose syntax or description
   matches is listed, and a search with no match says so.
4. **Given** GSSquared mode and breakpoint 1 set, **When** the user types
   `bpc 1`, **Then** the reply says `bpc` is an AppleWin command and that
   GSSquared's is `nobp 1`, and `nobp 1` appears as a gray suggestion in the
   command box; Tab accepts it, Return runs it, and typing anything else
   instead discards it.
5. **Given** any mode, **When** the user types a word no mode has, such as
   `nbop 1` in GSSquared mode, **Then** the reply suggests the closest command
   of the mode, as in scenario 4.
6. **Given** any mode, **When** a command is typed with wrong arguments,
   **Then** the reply shows that command's own syntax line.
7. **Given** any mode, **When** a command removes, adds, enables or disables
   a breakpoint or watch, or writes memory or a register, **Then** one line
   says what changed, such as "Removed breakpoint 3 (exec C000)".
8. **Given** the command box, **When** the user types the start of a command
   name and presses Tab, **Then** it completes to the first matching command
   of the mode, and further presses cycle through the rest.
9. **Given** earlier lines in the history, **When** the user types the start
   of one, **Then** the rest of the newest matching line appears in gray, and
   Right arrow accepts it; F8 steps back through the lines that start with
   what is typed, and F7 opens a list of earlier lines to pick from.
10. **Given** a //e with RAMRD set and the language card reading RAM bank 2,
    **When** the user types `map` (in GSSquared mode, or its Casso form in
    another mode), **Then** each address range is listed with where reads
    and writes go: $0200-$BFFF reads from auxiliary RAM, $D000-$DFFF from
    language card bank 2, and so on.

---

### User Story 19 - Follow execution from the trace pane (Priority: P2)

A user stepping through code in the trace pane keeps their eyes and hands
there: the pane shows its keys, runs and steps from single keys, shows the
instructions about to run below the last one traced, and saves what it holds
as text. Sound goes quiet while stepping instead of stuttering.

**Why this priority**: GSSquared's users praise this workflow; without it,
stepping means moving between the trace, the code pane and the toolbar.

**Independent Test**: Stop at a breakpoint, focus the trace pane, press
Space three times and R once, and the steps and the step out appear in the
trace, with the next instructions shown below it.

**Acceptance Scenarios**:

1. **Given** the trace pane, **Then** a line above its rows lists its keys.
2. **Given** the trace pane has focus and the machine is stopped, **When** the
   user presses Space, O or R, **Then** the machine steps into, over or out;
   Enter runs it; T turns tracing off and on; B shows and hides the bytes
   column.
3. **Given** the machine is stopped, **Then** the next several instructions
   from PC are shown below the trace, following a branch whose outcome the
   current flags decide, and are replaced by traced rows as they run.
4. **Given** a trace, **When** the user saves it, from the pane or the
   console, **Then** the chosen file holds the rows as text, as the pane
   shows them.
5. Removed 2026-09-30 (FR-139).
6. **Given** sound is playing, **When** the user single-steps, **Then** no
   sound is produced until the machine runs again.

---

### User Story 20 - Stop on a disk event (Priority: P3)

A user tracing how a program loads, or why a copy-protected disk fails to
boot, stops the machine on what the drive does rather than on an address:
when DOS reads track 17 sector 0, when the head steps onto a half track, when
an address field fails its checksum, when the program turns on write mode or
writes to a protected disk, when the motor starts, or when the program calls
RWTS for a given sector. The stop reports what the drive was doing -- the
fields read, both checksums, the head's position and the instruction
responsible -- in every mode, and the Breakpoints pane sets, lists and exports
these breakpoints like any other. Added 2026-10-08 at the request of the disk
inspector work (spec 040), which keeps disk breakpoints out of its own scope.

**Why this priority**: Neither AppleWin nor GSSquared stops on a disk event.
The closest a Casso user gets today is `BPIO C0E0:C0EF`, which stops on every
access to the controller's switches without reporting what the access did. The
story builds on conditions, hit counts and the Breakpoints pane, which are in
place, so it follows them. It is P3 beside User Story 10: most programs are
debugged without it, and the ones that need it -- disk loaders, fast DOSes and
copy protection -- have no other way to get it.

**Independent Test**: Boot the DOS 3.3 System Master headless with
`BPDISK READ 11 0` set. Confirm the run stops once, right after DOS's read
routine reads the checksum nibble of the data field of track $11 sector 0, and
that the report gives the track, sector and volume, both checksums good, the
epilogue as it lies on the track, the head on track 17 and the address of the
instruction that read the checksum nibble; confirm no stop came from sectors
DOS only passed over on the way. Run on, then reverse continue, and confirm it
lands on the same instruction with the hit count unchanged.

**Acceptance Scenarios**:

1. **Given** `BPDISK READ 11 0` and DOS 3.3 booting, **When** DOS reads track
   $11 sector 0, **Then** the machine stops after the instruction that read
   the data field's checksum nibble, and the report gives track $11, sector 0
   and the volume, the address field's and the data field's stored and
   expected checksums, the three nibbles after the checksum as they lie on the
   track, the drive, the head's quarter track and that instruction's address.
2. **Given** the same breakpoint, **When** DOS passes over track $11 sector 0
   while it searches for a different sector, **Then** the machine does not
   stop and the hit count does not change; **and when** the breakpoint is set
   with `PASSED`, **Then** that sector stops it too.
3. **Given** `BPDISK ADDRESS * * * BADSUM` and a disk with one address field
   whose checksum is wrong, **When** the drive reads that field, **Then** the
   machine stops after the instruction that read its checksum nibble, with the
   stored and expected checksums; a field whose checksum is good does not stop
   it.
4. **Given** a disk with 13-sector fields (address prologue D5 AA B5), a
   program that reads its address and data fields with routines of their own,
   and `BPDISK READ 0 0`, **When** the program reads track 0 sector 0,
   **Then** the machine stops after the instruction that read the data
   field's checksum nibble, the 411th after its prologue, and the report gives
   the 13-sector format. No machine Casso ships boots a 13-sector disk: the
   13-sector boot ROM is fetched but wired to none, so the disk and the
   program are built in the test.
5. **Given** `BPDISK HEAD HALF`, **When** a program steps the head onto any
   half track, **Then** the machine stops after the instruction that accessed
   the phase switch, and the report gives the previous and the new quarter
   track and the phase magnets that are on; **and given**
   `BPDISK HEAD QT 0 BUMP`, a step against track 0 stops it, and a bump at
   the outer stop does not.
6. **Given** `BPDISK D2 WRITE BLOCKED` and a write-protected disk in drive 2,
   **When** a program writes to the data latch in write mode with the motor
   on, **Then** the machine stops and the report states that write protection
   blocked the write; the disk is unchanged.
7. **Given** `BPDISK WRITE 11 0`, **When** DOS writes track $11 sector 0,
   **Then** the machine stops after the instruction that wrote the data
   prologue's third nibble following the address field of track $11 sector 0.
8. **Given** `BPDISK BLOCK 2` and ProDOS booting, **When** the driver reads
   block 2, **Then** the machine stops after the second of the block's two
   sectors is read, and the report gives the block, its physical sectors and
   that ProDOS's sector order was assumed.
9. **Given** `BPDISK RWTS 11 0 READ` on DOS 3.3, **When** DOS's file manager
   reads track $11 sector 0, **Then** the machine stops before the first
   instruction of the routine the JMP at $03D9 leads to, although DOS's own
   calls reach that routine through its caller at $B7B5 rather than through
   $03D9, and the report gives the request from the IOB. **Given** the same
   breakpoint set before DOS has loaded, **Then** it is listed as unresolved,
   with its vector at $03D9, and stops once DOS has filled the vector.
10. **Given** `BPDISK DRIVER BLOCK 2` set before ProDOS boots, **When**
    ProDOS calls the slot 6 drive 1 driver for block 2, **Then** the machine
    stops before the driver's first instruction, found through ProDOS's device
    vector after ProDOS filled it.
11. **Given** `BPDISK MOTOR ON`, `BPDISK D2 SELECT` and `BPDISK EJECT`,
    **When** the motor starts, drive 2 is selected, or a disk is ejected,
    **Then** each stops the machine and the report gives the event and the
    drive.
12. **Given** `BP RWTS IF DISK.DRIVE == 2 && DISK.QTRACK == 44`, **When** RWTS
    is called with drive 2 selected and its head on quarter track $44,
    **Then** the machine stops, and reading those values changed nothing in
    the drive.
13. **Given** a disk breakpoint, **When** it is typed in GSSquared mode as
    `bpdisk`, in Monitor mode as `/bpdisk` or in WinDbg mode as `!bpdisk`,
    **Then** it is the same breakpoint, listed by each mode's list command in
    that mode's layout; **and when** the user chooses New > Disk event... in
    the Breakpoints pane, **Then** a dialog sets the same kinds with the same
    fields, the row's Kind is "Disk" and its Trigger gives the event
    ("Sector read" for `BPDISK READ 11 0`), Export writes it as a `BPDISK` line, and Import
    reads it back.
14. **Given** a disk breakpoint that stopped a run, **When** the user runs on
    past it and then reverse continues, **Then** the machine stops at the same
    instruction, and the replay leaves the hit count unchanged.
15. **Given** the Disk ][ debug window open, **When** a disk breakpoint is
    set, hit and cleared, **Then** the window shows the same rows it shows for
    the same run with no disk breakpoint set.
16. **Given** drive 1's head on track 17 and drive 2's on track 0, **When**
    the program selects drive 2, **Then** `DISK.QTRACK` reads drive 2's
    position, and `BPDISK D1 HEAD` does not stop when drive 2's head steps.
17. **Given** `BPDISK READ 0 0` and a power cycle with a DOS 3.3 disk in
    drive 1, **When** the Disk II boot ROM reads track 0 sector 0, **Then**
    the machine stops after the ROM's instruction that read the data field's
    checksum nibble, although the ROM reads the first nibble of the address
    prologue and of the data prologue with one instruction.

**Deferred** until the disk inspector's preservation stories (040 User Stories
11 to 14), with the reasons recorded in research R-041: a stop on a nibble
sequence read with `??` wildcards, a stop when a field passes under the head
with no CPU read, and a stop on a latch read during the motor's spin-up.

---

### User Story 21 - Pick up where I left off (Priority: P1)

A developer sets breakpoints, names them, adds watches, loads symbols, arranges
the panes and writes a few startup commands while debugging a program. The
next day they boot the same disk, or load the same binary or debug file, and
everything is back as they left it, without opening or saving anything.

**Why this priority**: setting up a debugging session again by hand every time
is the friction that makes people give up on a debugger; Visual Studio and
Mesen2 both keep this state for the user.

**Independent Test**: Load a binary and its debug file, set three breakpoints
(one renamed), two watches and a bookmark, rearrange the panes, add a startup
command, close Casso, start it again and load the same binary: every one of
them is back and the startup command has run.

**Acceptance Scenarios**:

1. **Given** a debug file is loaded, **When** the user sets breakpoints,
   watches and bookmarks, **Then** they are saved to that program's project
   without any save command, and loading the same debug file in a later
   session restores them.
2. **Given** no debug file or debugger-loaded binary, **When** the machine
   boots a disk, **Then** the project for that machine and boot disk is
   opened, and changes made while it is open are kept in it.
3. **Given** the user is working in the boot disk's project, **When** they load
   a debug file, **Then** the program's own project takes over, and Casso
   offers to bring the breakpoints and watches set so far into it.
4. **Given** a breakpoint row, **When** the user presses F2, double-clicks its
   Name, or chooses Rename, **Then** its name can be edited in place; an
   emptied name returns to the default; the name survives in the project.
5. **Given** a project with startup commands, **When** it is loaded, **Then**
   the commands run in order, in their mode, and their output appears in the
   console.
6. **Given** File > Save project as..., **When** the user names a file,
   **Then** a copy of the current project is written there; File > Open
   project... switches to a chosen one.

---

### User Story 22 - Debug an Applesoft BASIC program at source level (Priority: P2)

A user typing in or loading an Applesoft program sees its listing in the
debugger with the line being run marked, steps it a statement or a line at a
time, stops on a line or when a variable changes, and reads its variables and
its GOSUB and FOR stack, without reading 6502 code or the interpreter's tables.

**Why this priority**: Applesoft is the language most Apple II users write;
debugging it today means reading the interpreter in disassembly.

**Independent Test**: Type a ten-line program with a GOSUB, a FOR loop, a
string, an integer and an array; set a breakpoint on line 40 and RUN; the
listing shows line 40 marked, the variables show their values, the stack shows
the GOSUB and the FOR; step a statement and the mark moves to the next one.

**Acceptance Scenarios**:

1. **Given** an Applesoft program in memory, **When** the BASIC view opens,
   **Then** it shows the program's listing as LIST would print it, with the
   line being run marked while the program runs or stops.
2. **Given** the program is stopped, **When** the user steps a statement or a
   line, **Then** it runs until the interpreter begins the next statement or
   the next line, and stops there.
3. **Given** a breakpoint on a line number, **When** the program runs, **Then**
   it stops as that line begins, before its first statement runs.
4. **Given** a breakpoint on a variable changing, **When** the program assigns
   it a different value, **Then** it stops after that statement.
5. **Given** the program is stopped, **Then** the variables view lists its
   simple variables (real, integer and string) and arrays with their values,
   and the stack view lists the active GOSUB returns and FOR loops.
6. **Given** an error or an ONERR handler, **When** an error occurs, **Then**
   the debugger can stop there, showing the error and the line.

---

### User Story 23 - Reach every feature from the window (Priority: P2)

A user who never types a console command can still do everything the
debugger does: load a binary, search memory, mark data, manage symbols and
step filters, patch an instruction, bookmark code, compare memory, time code
and set every kind of breakpoint, from menus, toolbars, context menus and
panes, with the same keys Visual Studio uses.

**Why this priority**: a feature with only a console command is invisible to
most users; the audit found seventy.

**Independent Test**: Walk the entries FR-180 to FR-198 require, without the
console: each one does what its console command does, and each menu item with
a key shows that key from the active key scheme.

**Acceptance Scenarios**:

1. **Given** the debugger window, **When** the user chooses File > Load file
   into memory... or its toolbar button, **Then** a dialog takes the file, its
   format and an address, and loads it as BLOAD does.
2. **Given** a disassembly row, **When** the user chooses Edit instruction and
   types a new instruction, **Then** it is assembled over the old one; a
   shorter one is padded with NOP, a longer one first says which instructions
   it overwrites; Escape cancels; Undo restores the bytes.
3. **Given** a Memory pane selection, **When** the user chooses Compare
   with... and gives an address, **Then** differing cells are colored, a
   toggle shows the other range's values in their place, and hovering a cell
   shows the other range's value.
4. **Given** the Visual Studio key scheme, **When** the user presses
   Ctrl+Alt+D, Ctrl+Alt+B or Ctrl+`, **Then** the Disassembly, Breakpoints or
   console pane opens or takes focus, and the View menu shows those keys.

---

### User Story 24 - See every disk and input event, now or hours back (Priority: P2)

A user debugging a disk loader or an input routine opens the Disk II event log
or the input log in the debugger and sees what happened: address marks and
sectors read, head steps, keys pressed, paddles moved and what the program
read back. The events were recorded whether or not the pane was open, and the
user can scroll back through them as far as history reaches, or rewind and see
the log as it stood then.

**Why this priority**: the emulator's two standalone debug windows show these
events today, but only from the moment they are opened, outside the debugger,
on wall-clock time and with no tie to history. Debug views computed from one
source agree with each other and with every rewind.

**Independent Test**: Boot a DOS 3.3 disk with no debugger pane open, then open
the Disk II event log: the boot's address marks and sector reads are there,
stamped in machine cycles. Rewind to the middle of the boot: the log ends where
the machine now stands. Scroll back past the newest events: older ones fill in
without the scrolling stalling.

**Acceptance Scenarios**:

1. **Given** a machine that has booted a disk with no debugger pane open,
   **When** the user opens the Disk II event log, **Then** it lists the boot's
   events, newest last, each with its cycle count.
2. **Given** a running machine and the Disk II event log open, **When** the
   drive reads, **Then** new events appear as they happen.
3. **Given** a log scrolled back past its most recent events, **When** the user
   keeps scrolling, **Then** older events appear as far back as history
   reaches, with no pause long enough to interrupt the scrolling.
4. **Given** the user rewinds, **When** the log redraws, **Then** it ends at
   the machine's new position, and running forward again records the events
   the new run produces.
5. **Given** a program polling the keyboard in a loop, **When** the user
   presses a key, **Then** the input log shows the key press once and the
   program's read of it once, not one row per poll.
6. **Given** the Disk II diagnostics pane, **When** the drive reads, **Then**
   it shows the last address field read (volume, track, sector) and whether
   the drive is reading or writing.

---

### User Story 25 - Pick up the machine where I left it (Priority: P2)

A user playing a game or partway through a program closes Casso. With the
automatic save setting on, the next time Casso starts the same machine is back
at the same point, the same disks in its drives with the same contents, and the
program continues from there. Switching to another machine and back returns
each one to where it was left.

**Why this priority**: the machine state files built for T464 already save and
load a whole machine; doing it at exit and startup removes the steps between
closing Casso and continuing, and saves one machine's progress when the user
moves to another.

**Independent Test**: Turn the setting on, boot a //e from a disk and run a
program to a recognizable screen, and close Casso. Start Casso: the //e's
screen matches the one at exit and the program continues, with no file dialog. Switch to the //c,
run something, switch back to the //e: it is where it was left.

**Acceptance Scenarios**:

1. **Given** the setting on and a running machine, **When** the user closes
   Casso and starts it again, **Then** the machine resumes at the point where
   Casso closed, with the same disks and disk contents, and no file dialog
   appears.
2. **Given** the setting on and two machine kinds used in one session,
   **When** the user switches from one to the other and back, **Then** each
   resumes where it was left.
3. **Given** an automatic state saved with ROM images that have since changed,
   **When** Casso starts, **Then** a notice with the reason appears, the
   machine starts cold, and the automatic state file is not modified.
4. **Given** the setting on and an automatic state for the //e, **When** Casso
   starts with a disk on the command line, **Then** the //e starts cold with
   that disk, and at exit a prompt with the saved state's date, time and
   screen thumbnail offers to replace it or not.
5. **Given** the setting off, **When** the user closes and starts Casso,
   **Then** no state is saved or resumed, and automatic states saved earlier
   are left on disk untouched.
6. **Given** a machine state file saved before this change, **When** the user
   loads it, **Then** it loads.

---

### User Story 26 - Let an AI assistant drive Casso (Priority: P3)

A user asks an AI assistant, in a chat client that speaks the Model Context
Protocol but has no shell, to start Casso, wait for a boot to fail, press
Ctrl+Reset, type in an Applesoft program that draws lo-res color bars, run it
and look at the result. The assistant does all of it through Casso's MCP
server, `CassoCli mcp`, which the user added to the client's list of servers.

**Why this priority**: the debug channel and `CassoCli debug --attach` already
let an agent with a shell drive Casso. An MCP server is for the clients that
have no shell, and its typed tools are easier for an assistant to call
correctly than console text is to parse. GSSquared's author ships one, and its
demo is the bar this one has to clear.

**Independent Test**: With `CassoCli mcp` as the only server of an MCP client,
start Casso with no disk, wait five seconds, press Ctrl+Reset, type a program
that draws color bars with `GR`, `COLOR=` and `VLIN`, run it, and take a
screenshot: the screenshot has the bars, and every step is one tool call.

**Acceptance Scenarios**:

1. **Given** an MCP client with `CassoCli mcp` configured, **When** it lists
   the tools, **Then** each tool has a description and an input schema.
2. **Given** no Casso running, **When** the client calls `launch`, **Then**
   Casso starts with its debugger open, and the result has its process id
   once its debug channel is open.
3. **Given** a running Casso, **When** the client calls `reset`, `type_text`
   and `screenshot`, **Then** the machine resets, the text is typed as if
   pasted, and the result has a PNG image of the display.
4. **Given** a command that fails, **When** the client calls `command` with
   it, **Then** the result is a tool error with the reply's label and detail.
5. **Given** a run that doesn't stop before its timeout, **When** the timeout
   passes, **Then** the machine is paused and the result reports it.
6. **Given** a Casso the user started, **When** the client calls `close` on
   it, **Then** the call fails and Casso stays open.

---

### User Story 27 - Take a guided tour of the debugger (Priority: P2)

A user opens the debugger for the first time, new to all of it.
A walkthrough opens over the window: a card beside each area, from the run and
step buttons to the call stack, then a card for each of the bigger features.
Later, the first time the user steps backward, loads a C program or opens a
log, a short walkthrough of that feature opens.

**Why this priority**: the debugger has close to thirty panes and a console
with three command sets, and most of its features are out of sight until
someone goes looking. Casso Explorer's walkthroughs (spec 053) solve the
same problem there, and the debugger uses the same cards.

**Independent Test**: In a new profile, open the debugger: the general
walkthrough opens once the window is drawn, steps through every area in
order, and doesn't open again after it closes. Step backward for the first
time: the Going back in time walkthrough opens. Help > Walkthroughs opens
either again.

**Acceptance Scenarios**:

1. **Given** a profile where the debugger has never opened, **When** it
   opens, **Then** the general walkthrough opens after the window is drawn,
   at its first step.
2. **Given** the general walkthrough at a step whose pane is a background
   tab, **When** the step is current, **Then** that tab comes to the front, and
   when the walkthrough closes the tabs in front are the ones that were before
   it opened.
3. **Given** a step whose pane is closed or floating, **When** the step is
   current, **Then** its card is centered over the dimmed window.
4. **Given** a walkthrough that has opened and closed, **When** its trigger
   happens again, **Then** it doesn't open.
5. **Given** a topic's trigger while another walkthrough or a modal dialog
   is open, **When** the last of them closes, **Then** the topic opens.
6. **Given** any walkthrough, **When** the user chooses it from Help >
   Walkthroughs, **Then** it opens at its first step, seen or not.
7. **Given** "Show walkthroughs automatically" turned off in Options, **When**
   a topic's trigger happens, **Then** the topic doesn't open.
8. **Given** the welcome card, **When** the user clicks No thanks, **Then**
   the walkthrough closes and no walkthrough opens by itself again.
9. **Given** any walkthrough that opened by itself, **When** the user clicks
   Show later, **Then** it closes, and it opens again in the next debugger
   window but not in this one.

---

### Edge Cases

- **A copy-protected disk's fields**: A disk whose address fields have
  checksums that do not match, data fields cut short or tracks with no
  standard fields (Karateka) yields error and warning events in the Disk II
  log; the fault is in the disk image, not the emulator.
- **An event older than history**: Scrolling a log back past the oldest
  history kept ends the log there, with a row saying history begins at that
  point; nothing older is shown.
- **A gap in history**: Where recording paused, a log shows a row marking the gap, as the timeline does, and no
  events inside it.
- **A rewound log**: Events after the machine's position are not shown once
  the user rewinds, and they go when the machine runs forward on a different
  path, as history after that point does.
- **A disk changed since**: A log rebuilt from history shows the events the
  machine saw against the disk as it was then, never as it is now.
- **A keyboard polled in a loop**: A guest read is logged only when the value
  read differs from the previous read of the same source.
- **A word two modes use differently**: When a word the user types is not a
  command of the current mode but is one in more than one other mode, the
  reply lists each mode's meaning and suggests the current mode's equivalent
  of the first in the order AppleWin, Casso, Monitor, GSSquared, WinDbg.
- **No equivalent in the current mode**: When the other mode's command has no
  equivalent in the current mode, the reply says so and no suggestion is
  shown.
- **A help word that is both a section and a command**: `help` with a word
  that is a section shows the section; a command shows the command; a word
  that is both shows the command, followed by a line on how to ask for the
  section.

- **Breakpoints changed from the console**: The pane's Undo reverses only what
  the pane did. A change typed at the console is not on its undo list, and an
  undo whose breakpoint the console has since removed does nothing to the
  others.
- **Importing a file that is not a breakpoint export**: Only its breakpoint
  lines are read. Any other line -- a memory write, a register change -- is
  skipped, not run, and the console reports how many lines were skipped; a
  breakpoint line that fails is reported as a typed one would be.
- **Closing the document that holds the PC**: The document closes; the next
  stop in that file opens it again, as Visual Studio reopens a closed file
  when a step enters it.
- **A source document whose file is gone at restore**: It reopens with its
  not-found notice rather than being dropped, so the user can drop the file
  on the window (FR-058).
- **Syntax collision in Monitor mode**: AppleWin commands written entirely in
  hex characters (`DB`, `CD`, `F`) are hex addresses in Monitor mode. Monitor
  mode reads them as Monitor input; AppleWin commands are not reachable there
  except through the engine-command prefix.
- **`S` forms**: `value<start.endS` is search; `S` and `addrS` are step. No
  step command has the search form.
- **Commands outside the ROM table**: `F666G` opens the mini-assembler on every
  machine instead of jumping to $F666.
- **Filler entries**: the //c ROM's last command-table entry decodes to `Q` but
  is filler (`$EA` / `$00`); it is not a command.
- **Missing filename for `R`/`W`**: the window prompts; batch scripts and
  attached clients receive an error and nothing is read or written.
- **File length mismatch on `R`**: the smaller of the file and the range is
  read, and the mismatch is reported.
- **Unknown or malformed command**: an error is reported and machine state is
  not changed.
- **Mode switch mid-script**: subsequent lines are read in the new mode;
  breakpoints and watches persist.
- **Machine reset or machine switch while paused**: the session reports the
  event; breakpoints survive a reset and are cleared by a machine switch.
  Memory-window undo histories are cleared by a machine switch, since their
  addresses belonged to the old machine.
- **Client disconnects while the machine is paused**: the machine stays paused
  until resumed from another way in.
- **Debugger window closed while clients are attached**: the channel closes and
  every client is disconnected; breakpoints and the paused state are unchanged.
- **Lowercase input in Monitor mode**: accepted for commands and hex.
- **Interrupt during a source-level step into**: the step stops in the
  interrupt handler, which has a source line of its own or none. This is
  correct: the machine did execute the handler.
- **Step over a call that never returns**: the run continues until a
  breakpoint, a pause, or the budget in batch; the window's Pause ends it.
- **Step over a routine that discards its return address**: the stack pointer
  rises above its pre-call level when the address is popped, so the step stops
  at the instruction after the pop, wherever it is.
- **Source line with no code** (a comment, a directive, an equate): a
  breakpoint set there moves to the next line that has code, and the window
  says so.
- **One address in several source lines** (a macro body used by several
  invocations): the source view shows the invocation on the current stack,
  and the body line on request.
- **Included file used by several modules**: each inclusion has its own line
  entries; the view opens the file once.
- **Debug file from a linker with several segments**: line entries are
  segment-relative and resolve through the segment table; a segment placed
  at a different address by a later link resolves correctly.
- **Source file found by name and size but with a different hash**: it is
  opened with the mismatch warning, since a same-size edit is common.
- **Two candidate files with the same name and size**: the first whose hash
  matches wins; if none matches, the user is asked.
- **A file dragged onto the debugger that matches no entry**: it opens as a
  plain text view with no line mapping, and the window says so.
- **Editing memory while the machine runs**: the write lands between
  instructions, as a poke from the command line does.
- **ROM patch on a machine that switches ROM banks** (the //c): the patch is
  applied to the loaded image the bank comes from, so it survives a bank
  flip.
- **Undo after the machine has changed the same byte**: undo restores the
  edit's previous value regardless, since that is what undo means; the window
  shows the value it wrote.
- **Trace ring while stepping**: each step adds its instructions; the ring
  does not clear on a stop.
- **Trace ring across a machine switch**: cleared, since its addresses and
  symbols belonged to the old machine.
- **Expression breakpoint whose expression reads an I/O address**: setting it
  reports an error, since evaluating the expression would change the machine.
- **Expression breakpoint on a watchpoint access**: the expression may refer
  to the accessed address and the value read or written.
- **Device panel for a device that is removed at run time** (a card slot
  emptied in settings): the panel closes.
- **Saved layout from an older version**: unknown pane ids are dropped and the
  rest is restored; an unreadable layout falls back to the default.
- **Floating pane's monitor absent at restore**: the pane opens on the
  primary monitor at its saved size.
- **Drop zone under a pane's own group**: dropping a pane onto itself is a
  no-op.
- **Auto-hidden pane while its content changes**: the tab shows an indicator;
  the pane does not slide out on its own.
- **GSSquared mode and Monitor deposit syntax**: `2000:AA 55` and `2000.201F`
  mean the same in both modes.
- **`BPR` register condition with no value**: still an error, in either
  spacing.
- **Call stack when a routine pulls its return address and jumps away**: the
  frame ends at the jump, and the pane shows it as ended by a jump rather than
  a return.
- **Call stack after a reset**: every recorded frame is discarded and the pane
  says so; the stack walk starts again from the new stack pointer.
- **Return address that differs from the one pushed**: a difference of a few
  bytes past the pushed address is the inline-parameter case and is reported
  as such; any other difference is a break at the `RTS`.
- **Stack wrap**: a push at $0100 wrapping to $01FF is a break; recorded frames
  above it are kept and marked unverified.
- **WinDbg command with no 6502 meaning**: a defined reply saying so, never
  "unknown command".
- **Filtered routine that never returns**: the step continues until a
  breakpoint, a pause, or the budget, as a step over of any such call does.

- **Scrolling backward into data**: the backward disassembly assumes code and
  may misalign over data; the lines already shown stay as they were, and the
  misalignment is confined to what scrolled into view.
- **Go to expression that reads an I/O address**: resolving `(abs)` or
  `(zp),Y` reads memory to find the effective address; a read that would
  touch an I/O address is not made, and the box reports that the expression
  cannot be resolved without changing the machine.
- **Watch or annotation on an I/O address**: the value is shown as unavailable
  rather than read, as the memory pane does; writing a watch value to an I/O
  address is refused, as FR-037 refuses it from a memory window.
- **PC in data**: the code pane anchors on the PC itself when no alignment
  reaches it from above, as it did before this review.
- **Change highlight after a pane moves**: bytes newly scrolled into view are
  not highlighted; only a byte that changed while shown is.

- **Disk breakpoint with no disk in the drive**: the field kinds (sector
  read, address field, DOS sector, ProDOS block, the write kinds that need an
  address field) never stop, since no field passes under the head, and no
  field is made out of the noise an empty drive returns. The head, motor,
  drive-select and insert kinds stop as they do with a disk.
- **Motor off**: no nibble passes the head, so the field kinds cannot stop;
  a program reading the latch with the motor off reads the same byte again,
  which is not a new nibble. A head breakpoint stops whenever Casso's model
  moves the head, which, as a real drive's stepper, it does only while the
  drive is enabled (Assumptions, GH #176); its report includes the motor's
  state.
- **A head between two phases**: Casso's stepper moves the head in half-track
  steps, so the head reaches whole- and half-track positions only, apart from
  the outer stop at quarter track 139 and the steps back from it; there is no
  stop on any quarter track (FR-148).
- **Motor spin-up**: for the moment after the motor starts in which the
  controller returns $80 to every read, the CPU receives no nibble, so a field
  any of whose nibbles passed then is not reported as read.
- **Copy-protected nonstandard marks**: a field whose prologue is not a
  standard one (D4 AA 96, for one) is not a field to a breakpoint with the
  standard marks. `ADDR` and `DATA` give a breakpoint marks of its own, with
  `??` for any nibble. An address field whose track number differs from the
  head's track is still an address field; `WRONGTRACK` stops on exactly
  those.
- **Mixed 13- and 16-sector tracks**: each field is matched by its own
  prologue, so one track can stop breakpoints of both formats.
- **The epilogue on weak bits**: the three nibbles after a checksum are read
  from the track without moving the drive; where the track holds bits Casso's
  drive reads randomly, they can differ from what a later read returns, and
  the report states that the region is random.
- **A relocated DOS**: the JMP at $03D9 stays in page 3 and points at RWTS
  wherever DOS put it, so an RWTS breakpoint follows the JMP rather than
  stopping at $03D9, and DOS's own calls, which reach that routine through
  its caller at $B7B5 rather than through $03D9, stop it too. A DOS whose
  $03D9 holds no JMP leaves the breakpoint unresolved.
- **Vector not filled yet**: an RWTS or driver breakpoint set before the
  operating system loads is listed as unresolved; it takes effect the moment
  the vector's bytes hold a target, and is resolved again whenever they may
  have changed (FR-151).
- **Both ProDOS drives share one driver**: the slot 6 drive 1 and drive 2
  vectors usually hold the same routine, so a driver breakpoint limited to a
  drive also tests the unit number ProDOS passes the driver.
- **History**: a step back, a seek or a reverse continue replays recorded
  history; none of those replays counts a hit or stops, except that reverse
  continue lands on the latest hit before where the machine stood. Running
  forward from a point in history stops on disk breakpoints as a live run
  does, a disk inserted or ejected in the recorded history included.
- **A field that began before a snapshot**: a replay starts from a snapshot
  taken partway through reading a sector; the nibbles before it are part of
  the saved machine, so the field is matched as a forward run matches it.
- **Breakpoint set partway through a field**: it matches from the nibbles
  already read, so a sector read that began before the breakpoint was set
  stops it if its checksum nibble comes after.
- **Disk changed partway through a field**: a field is never completed with
  nibbles from two disks; it starts again after the change.
- **Paused when a disk is inserted or ejected**: the hit is counted and a line
  reports it, and the machine stays paused; no stop is held for the next run.
- **Machine with no Disk II controller**: `BPDISK` is an error, and the disk
  values are unknown symbols.
- **Several disk breakpoints hit by one instruction**: one stop, reporting the
  lowest id; every matching breakpoint counts the hit, as other breakpoints
  do.
- **A disk breakpoint and another kind at one stop**: `BPM C0EC` and
  `BPDISK READ` on the same `LDA $C08C,X` both stop after it, and a `BP` at
  the routine an RWTS breakpoint resolved to stops before the same
  instruction as it does. Every matching entry counts the hit, and the stop
  reports one reason in the order FR-153 gives, with the disk report included.
- **Machine reset or switch**: a reset or a power cycle keeps disk
  breakpoints and resolves RWTS and driver breakpoints again from their
  vectors, whose bytes a power cycle changes without a bus write; a machine
  switch clears them with every other breakpoint.
- **The Disk ][ debug window opened or closed while a disk breakpoint is
  armed**: neither affects the other; closing the window does not disarm the
  breakpoint, and the window's rows are unchanged by it.

- **A project file that cannot be read**: the debugger opens an empty project
  in its place, keeps the unreadable file under a dated name, and says so in
  the console; it never deletes it.
- **One disk booted on two machine types**: each machine and disk pair has its
  own project (FR-167).
- **A debug file loaded from a new folder**: the project is the program's,
  found by the debug file's content, not its path, and its source folders are
  updated.
- **Two Casso windows on one project**: the last save wins; neither crashes or
  damages the file (FR-168).
- **Applesoft not active**: with Integer BASIC or no BASIC running, the BASIC
  view says no Applesoft program is in memory and offers nothing to step.
- **A BASIC program changed while stopped**: the listing and the line mark
  follow the change at the next stop; a line breakpoint on a deleted line is
  kept, shown as not found.
- **RUN, CLEAR or NEW**: the variables view empties as the interpreter clears
  them; variable-change breakpoints stay set.
- **Edit instruction over ROM or a soft switch**: refused, saying why.
- **Compare with an overlapping range**: allowed; each cell compares with the
  byte at its offset in the other range as it was when compared.
- **Automatic save setting turned off**: automatic states already saved are
  not deleted, written or resumed; turning the setting on again resumes them.
- **Exit prompt closed without a choice**: the existing automatic state is
  not replaced.
- **Disk image file changed outside Casso since the save**: the machine starts
  with the disk as the state saved it, and a prompt offers the changed file or
  the disk in the drive. Unsaved guest writes go to a new file first. The
  changed file is never overwritten by the disk from the state. Using a hard
  disk's changed file restarts the machine (FR-446).
- **Machine kind no longer available** (its definition removed or renamed):
  its automatic state is not resumed; FR-222 applies when that machine was the
  one running at exit.
- **Casso closed by a crash or by ending its process**: no automatic state is
  written, and the one saved before stays.
- **Two copies of Casso running the same machine kind**: each saves at its own
  exit, and the last to exit replaces the other's automatic state.

## Requirements *(mandatory)*

### Functional Requirements

**Engine**

- **FR-001**: The debugger MUST break into the machine Casso is running,
  without restarting it or loading a program under a separate debugger.
- **FR-002**: Users MUST be able to pause, resume, step one instruction
  (entering subroutines), step over a subroutine call, step out of a
  subroutine, and run to a chosen address. Step over MUST run until the stack
  pointer rises back above its value before the call and then stop at the
  next instruction, so a call followed by inline parameters, and a recursive
  call, both step over correctly. Step out MUST end with the innermost call
  on record. With no call on record, or with the PC moved since the stop, it
  MUST end at the first RTS or RTI that raises the stack above its value
  when the step began, and a line about it MUST be added to the console and
  the status bar.
- **FR-003**: Users MUST be able to set, list, enable, disable and clear
  breakpoints by address, by opcode, and by condition on registers or memory.
- **FR-004**: Users MUST be able to set watchpoints that stop execution on a
  read of, or a write to, an address or range. A watchpoint stops in one of
  two modes, chosen per watchpoint:
  - **After the access (the default)**: the machine stops at the next
    instruction boundary, and the stop reports the address, the value read or
    written, the value a write replaced where that value is known, and the
    address of the instruction that made the access. This mode sees every
    access, including stack pushes and pulls, interrupt vector reads and DMA,
    and tells a read-modify-write's read from its write.
  - **Before the access**: the machine stops before executing an instruction
    whose operand addresses fall in the range, leaving the memory unchanged so
    the user can change registers or memory, or move the program counter, so
    the access never happens. This mode sees only what an instruction's own
    operand addresses predict: it does not see stack, interrupt or DMA
    accesses, and it stops once for a read-modify-write without telling the
    read from the write.
  An instruction that stops a before-mode watchpoint does not stop an
  after-mode watchpoint on the same range when the run resumes: one
  instruction produces one stop.
- **FR-004a**: A write reported after the access MUST carry the value it
  replaced, except where reading it would disturb the machine: the value is
  absent for any address not backed by memory the debugger can read without
  side effects, such as the soft switches at $C000-$C0FF. When one
  instruction reads and then writes the same address, the stop reports the
  write.
- **FR-005**: Users MUST be able to view and change the registers and flags.
- **FR-006**: Users MUST be able to view and change memory as the CPU currently
  sees it, including which of ROM, RAM or language-card memory is mapped at an
  address.
- **FR-007**: Users MUST be able to view soft-switch state and the stack,
  through the Casso engine commands `SWITCHES` and `STACK` (`/SWITCHES` and
  `/STACK` in Monitor mode).
- **FR-008**: Every run started by a batch script or by `CassoCli debug
  --attach` MUST have a cycle budget; reaching it MUST end the run and report
  the reason. A run started from the window or by another channel client has
  no budget unless the client sets one, per run or for the session, because a
  person may be using the machine while a tool is attached.
- **FR-009**: Given the same machine, disk and commands, a batch run MUST
  produce identical results every time.
- **FR-010**: The debugger MUST render any single instruction at any address as
  disassembly, for both 6502 and 65C02, including the undocumented opcodes Casso
  already implements.
- **FR-010a**: Disassembly MUST show, for each line, the symbol at that
  address when one is loaded, and MUST show an operand as a symbol when the
  operand's address has one, in every way in.

- **FR-070**: The debugger MUST keep a step filter: a list of routines, by
  symbol, address or address range, that a step into treats as a step over.
  It MUST apply in every mode, to every key scheme and to source-level
  stepping, and MUST be settable and listable from every mode.

**Command modes**

- **FR-011**: The debugger MUST provide five command modes, AppleWin, Apple
  II Monitor, GSSquared, WinDbg and Casso, selected by the user; AppleWin MUST
  be the default. Casso mode is Casso's complete native command set: every
  command Casso implements -- AppleWin's names and Casso's own engine
  commands (FR-014) -- by bare name. Its output format is AppleWin's, the
  form Casso's native replies take.
- **FR-012**: All modes MUST operate on the same session state: a breakpoint,
  watch or register change made in one mode MUST be visible in the others.
- **FR-013**: The debugger MUST have an output format, AppleWin, Monitor,
  GSSquared or WinDbg, separate from the input mode. Changing the input mode MUST set
  the output format to that mode's own; the user MUST then be able to change
  the output format alone, from any way in, and every reply MUST be written
  in the current output format.
- **FR-014**: Every engine command Casso adds beyond the dialects (`MODE`,
  `PAUSE`, `BUDGET`, `SWITCHES`, `STACK`, `PATCH`, `SRC`, `SKIP`, `CALLS`,
  `HISTORY`, `PANEL`, `OUTPUT`, `PROFILE`, and any added later), and every
  other Casso command (`DISK` in GSSquared mode, for one), MUST be reachable
  in every mode through that mode's own marker: `/` in Monitor mode, bare
  names in AppleWin, GSSquared and Casso modes, and `!` in WinDbg mode. A
  command whose name the mode already uses for something else (GSSquared's
  `R`, `S`, `G`, `L`, and any bare hex word, which GSSquared reads as an
  address) is not reached that way. A command the mode has a form of its own
  for still runs through the marker, so the debugger's controls and scripts
  work in every mode, but help lists the mode's form (FR-122).
  The documentation MUST describe each engine command once and list the
  marker per mode.
- **FR-122**: Help in each mode MUST list only commands that can be typed in
  it, each written exactly as it is typed there. In AppleWin, Monitor,
  GSSquared and WinDbg modes, help MUST list the mode's own commands first and
  then a "Casso commands" section holding the Casso commands reachable under
  FR-014 that the mode has no equivalent for; in Casso mode it MUST list every
  command. Every command help lists MUST run as listed.
- **FR-123**: Every mode's help, and the Casso section in each, MUST use one
  layout: commands grouped by category -- running and stepping, breakpoints,
  registers and flags, memory, disassembly and data, symbols and source,
  disks, display and panels, session and settings -- alphabetical within each
  category, one line per command with its syntax on the left and a short
  description on the right. AppleWin's commands MUST have descriptions.
- **FR-124**: Asking help for a command the mode cannot run MUST say which
  mode has it, and MUST NOT describe it as if it ran.
- **FR-125**: `help` with no argument MUST list the help sections (the
  categories of FR-123) and how to ask for each; `help all` MUST list every
  command; `help <section>` MUST list only that section, in every mode.
- **FR-126**: `help <text>` that is neither a section nor a command MUST list
  every command of the mode whose syntax or description contains the text,
  ignoring case; `*` and `?` MUST work as wildcards, and text between slashes
  MUST be read as a regular expression. A search with no match MUST say so.
- **FR-127**: A word that is not a command of the current mode but is one in
  another MUST be answered with the other mode's name and the current mode's
  equivalent command, with the same arguments; a word no mode has MUST be
  answered with the closest command of the current mode by spelling. A
  command given wrong arguments MUST be answered with its own syntax line.
- **FR-128**: A suggested command from FR-127 MUST appear in the command box
  as gray text after the caret; Tab MUST accept it, and any other typing MUST
  discard it.
- **FR-129**: Every command that changes breakpoints, watches, memory,
  registers, flags, symbols, disks or settings MUST print one line saying
  what changed.
- **FR-130**: A command reference in `docs/` MUST be generated, per mode,
  from the same command table help reads, and a test MUST fail when the two
  differ.
- **FR-131**: The command box MUST complete as PowerShell does: Tab completes
  a command name of the current mode and cycles through the matches; the
  newest earlier line starting with the typed text MUST appear in gray, and
  Right arrow at the end of the line MUST accept it; F8 MUST step back through
  earlier lines starting with the typed text; F7 MUST open a list of earlier
  lines to pick from, directly above the command line at the console's width,
  in the console's face and row height, about ten rows tall with a scroll
  bar, with the newest line nearest the command line. A line too long for
  the list MUST be cut off with an ellipsis and drawn whole over its row
  while it is highlighted.
- **FR-132**: A Monitor-mode slot command (`n` Ctrl+P, `n` Ctrl+K) whose slot
  is out of range MUST keep the ROM's behavior and print one line saying
  which slot was used, such as "Slot 10 is out of range; the ROM uses slot
  0".
- **FR-133**: `map`, in every mode (GSSquared's own word, a Casso command in
  the others), MUST show the current machine's resolved memory map: for each
  address range, where reads go and where writes go -- main or auxiliary RAM,
  ROM, language card bank 1 or 2, slot or internal ROM -- as the language
  card, auxiliary memory and ROM switches set them now.
- **FR-134**: GSSquared's `m` and `x` MUST print that they set 65816 register
  widths and do not apply to the current machine's CPU.
- **FR-135**: Each mode's commands MUST reach Casso's implementation
  directly: each mode's parser MUST call the debugger's internal functions
  itself, and MUST NOT produce command text of any mode -- AppleWin's, Casso's
  or another -- to be parsed and run again. What every
  command does, and every reply it gives, MUST stay the same, except that a
  reply MUST quote the command as the user typed it, never another mode's
  form. 035 does not ship without this.
  A control in the debugger window MUST NOT produce command text to be
  parsed either: it passes typed fields to the session, and an error from them
  MUST be worded for the field, with no command's name (amended 2026-11-13).
- **FR-136**: The trace pane MUST show a line listing its keys, and while it
  has focus MUST take Space (step into), O (step over), R (step out), Enter
  (run), T (tracing on and off) and B (bytes column on and off).
- **FR-137**: While the machine is stopped, the trace pane MUST show the next
  several instructions from PC below the last traced row, following each
  branch whose outcome the current flags decide and stopping at one they do
  not.
- **FR-138**: The trace MUST be savable as a text file of its rows as the
  pane shows them, from the pane and from the console.
- **FR-139**: Removed 2026-09-30. Step over and step out stay unavailable while the machine runs: pause first, then step.
- **FR-140**: Sound MUST be silent during a single-instruction step (step into,
  trace) and MUST play whenever the machine runs code, step over and step out
  included.
- **FR-141**: A document for AI agents MUST describe driving a running
  Casso's debugger through `CassoCli --attach`: starting, sending commands in
  a chosen mode, and reading replies.

**AppleWin mode**

- **FR-015**: AppleWin mode MUST accept every command name and alias in
  AppleWin's debugger command table, in the phases listed in Assumptions. A
  command whose phase has not shipped, or that needs hardware or a feature
  Casso lacks, MUST report that it is not available and change nothing; it
  MUST NOT be reported as an unknown command.
- **FR-015a**: `BPR` MUST accept its register, comparison and value with or
  without spaces between them (`BPR A=0`, `BPR A = 0`, `BPR A 0`).

**Apple II Monitor mode**

- **FR-016**: Monitor mode MUST accept the union of every Apple II Monitor
  ROM's commands, on every machine, regardless of which ROM that machine has.
- **FR-017**: Monitor mode MUST support: examine and range (`addr`,
  `addr.addr`, `.addr`, space, Return); deposit (`addr: bytes`, `: bytes`);
  list (`L`); move (`<...M`); verify (`<...V`); hex arithmetic (`+`, `-`); go
  (`G`); show and change registers (`^E`, then `:`); inverse and normal text
  (`I`, `N`); input and output hooks (`^K`, `^P`); BASIC cold and warm entry
  (`^B`, `^C`); user vector (`^Y`); step (`S`); trace (`T`); search
  (`value<start.endS`); mini-assembler (`!` and `F666G`); read and write (`R`,
  `W`).
- **FR-018**: Each Monitor command MUST perform its documented effect directly,
  independent of the ROM routine that implements it on real hardware.
- **FR-019**: Control-character commands MUST be accepted both as the control
  character and as `^` followed by the letter.
- **FR-020**: `R` and `W` MUST read and write the host file given by an optional
  trailing filename, as raw bytes; `R` MUST read the smaller of file and range
  and report a length mismatch.
- **FR-021**: Monitor mode MUST accept lowercase and uppercase input.

**GSSquared mode**

- **FR-022a**: GSSquared mode MUST accept GSSquared's debugger commands with
  their documented arguments: `bp` (address or range, or list), `bpd` (data
  breakpoint, `r`, `w` or `rw`), `bpi` (I/O breakpoint, same arguments),
  `nobp` (by id or address), `watch` and `nowatch`, `l` (disassemble, with
  and without an address), `sload`, `slookup`, `sclear`, `load`, `save`,
  `set`, `move`, memory read (`C000`), deposit (`2000:AA 55`), dump
  (`2000.201F`), and, as Casso's additions for scripts (GSSquared itself steps only by key), `o` (step over) and `r` (step out). Each
  MUST map onto the same engine operation the equivalent AppleWin command
  performs. GSSquared's output format MUST be verified against its documented
  examples and, where the documentation shows none, against a capture from
  GSSquared checked in as a fixture.
- **FR-022b**: GSSquared commands that need hardware Casso lacks (`m` and `x`
  register width, `map` and `video` on a machine with no IIgs MMU) MUST report
  that they are not available and change nothing. A bank-qualified address
  (`00/300`) MUST be accepted for bank `00` and refused with a message for any
  other bank.

**WinDbg mode**

- **FR-022c**: WinDbg mode MUST accept, with WinDbg's arguments and mapped onto
  the same engine operations as their AppleWin equivalents: stepping and
  running (`t`, `p`, `g`, `gu`, `pa`, `ta`); breakpoints (`bp`, `bl`, `bc`,
  `bd`, `be`, and `ba r1|w1|e1 addr` for access breakpoints); memory display
  (`db`, `dw`, `dd`, `da`, with `l<count>` lengths); memory change (`eb`,
  `ew`, `ea`, `f` fill, `s` search, `m` move); `r` registers, `u` disassemble,
  `x` symbol lookup, `k` call stack, `?` expression; source (`l+s`, `lsa`, and
  `file:line` breakpoints with or without backquotes); and `.formats`.
  Addresses MUST be accepted as `0x300`, `300` and `$300`, and a bare number
  is hex, as in WinDbg.
- **FR-022d**: WinDbg commands whose meaning depends on host processes,
  threads, modules, exceptions, kernel structures, dump files, C types, the
  `dx` data model, extension loading or scripting MUST reply that the command
  has no meaning on this machine and change nothing; they MUST NOT be
  reported as unknown. The documentation MUST describe the mode as
  WinDbg-flavored and list what is excluded.

**Ways in**

- **FR-022**: The command-line tool MUST provide a debug mode that runs a
  machine and a script of commands, printing each command's output, with an
  option for structured output.
- **FR-023**: A running Casso MUST accept connections on a debug channel
  restricted to the current user, one channel per running instance, identified
  by process ID. The channel MUST exist only while that instance's debugger
  window is open; closing the window MUST close the channel and disconnect its
  clients.
- **FR-024**: Over the channel, clients MUST be able to send any command,
  receive a structured reply with the same content as batch structured output,
  and receive notifications for breakpoint hits, stops and resets. Any number
  of clients MAY be connected at once; their commands MUST run one at a time in
  arrival order, and every connected client MUST receive every notification.
- **FR-025**: The channel's message format MUST be documented well enough for
  an independent client (the planned VS Code debug adapter) to be written from
  the documentation alone. The format is one structured text record per line
  over a named pipe; it MUST NOT change to a binary framing in this feature.
- **FR-030**: The command-line tool MUST list the running Casso instances whose
  channel is open, giving each one's process ID, title label, machine and
  disks, and MUST connect to the instance whose process ID is given.

**Symbols, debug files and binaries**

- **FR-031**: The symbol commands MUST load symbol files in these formats:
  cc65's debug-info format version 2, Casso's earlier `-g` file
  (`NAME=$ADDR`), the symbol table at the end of a Merlin assembly listing,
  AppleWin `.SYM` (`ADDR NAME`), and VICE label files (`al ADDR .NAME`). The
  format MUST be recognized from the file's contents, not its extension. The
  shipped ROM symbol tables MUST be authored from Apple's published
  entry-point names, never taken from another emulator's symbol files.
- **FR-032**: Loading a binary (`BLOAD`, and batch mode's load option) MUST
  accept raw bytes at a given address, DOS 3.3 binary (4-byte address and
  length header), Intel HEX, Motorola S-record, and AppleSingle. Intel HEX,
  S-record and AppleSingle MUST be detected from content; raw and DOS 3.3
  binary MUST be selectable explicitly, since their contents cannot be told
  apart reliably. `BSAVE` and Monitor `W` write raw bytes.
- **FR-033**: `CassoCli as65 -g` and `CassoCli merlin -g` MUST write one debug
  file per output object in cc65's debug-info format version 2, carrying
  `file`, `line`, `span`, `seg`, `sym`, `mod` and `scope` records, with an
  added `sha1` key on each `file` record holding the SHA-1 of that file's text
  with line endings normalized to LF. Addresses in `span` records MUST be
  segment-relative, so a later linker can relocate them. Every source file,
  including included files, MUST have a `file` record. Each `-l` listing MUST
  end with a symbol table in Merlin's own listing format, verified against a
  listing produced by Merlin itself, checked in as a fixture.
- **FR-033a**: A macro expansion's address ranges MUST map to both the
  invocation line and the macro body line, with the nesting depth, so a
  source view can show either.
- **FR-033b**: A listing produced by Merlin 8/16 on the Apple II MUST be
  loadable as a debug file whose source is the listing itself: each listing
  line with an address maps to that address, and the listing's symbol table
  provides the symbols. The listing layout is verified against the Merlin
  corpus. Listings from the Merlin 32 cross-assembler are a follow-up.

**Window**

- **FR-026**: Casso MUST provide a debugger window beside the emulator with a
  command line in the selected mode and a console for its replies,
  disassembly with the current line marked and breakpoints marked, registers
  and flags, memory windows, a stack pane, a watch pane, a breakpoint pane, a
  trace pane, source documents, device panels, a breakpoint gutter (FR-075),
  and controls for step, step over, step out, run, run to cursor and pause.
- **FR-026a**: Every pane MUST use a monospace font; rows MUST be no taller
  than the font's line height plus minor padding; columns MUST be sized to
  their contents with minor padding, and MUST NOT stretch to fill unused
  width, except a code view's Operand and result column, which MUST run to the
  pane's edge with its text cut off there, so the view has no horizontal scroll
  bar. A width the user drags for that column MUST last only until Casso exits
  and MUST NOT be saved in the layout or the debug project. A pane MUST be tall
  enough by default for at least eight entries. Where a code row's text is
  cut off, in a disassembly view, the BASIC program or a source document, it
  MUST be drawn whole in an in-place tip from the first pointer move over the
  row, with no delay and no outline, exactly when the view's drawing of some
  text in the row is clipped. The pointer MUST pass through the tip to the row
  beneath. One model applies to every such row:
  1. **Fill.** Every line of the tip MUST be filled with the selection color,
     the one the row the keyboard is on has, across the whole row, from the
     row's start (its address or line number, past the gutter and the heat
     column, which are drawn as usual) to the tip's right edge, which is the
     pane's right edge or past it, whichever is further. The view MUST draw
     the tip's row itself in that color from that start while the tip is
     up, so the row and each line below it look like
     one highlighted block, not a box behind the text. No cell's color,
     such as the heat strip's or the PC's row, MUST be used for the fill.
  2. **The row's line.** The tip's first line MUST be the row's text,
     each part where the view draws it, run on past the pane's edge far enough
     to include everything the view cuts off: an operand, source text, a
     data line, a label or a comment. A part drawn whole that the part ahead
     of it, run on, would run into MUST follow that part, a padding's width
     apart.
  3. **Operand and result.** The operand MUST stay on the first line: where
     the view draws it when it is in view but cut off, and two spaces after
     the row's code when it lies past the view's right edge. The result MUST
     go on the next line under the operand's start. The operand MUST go
     below only where the line's comment takes its place on the first line,
     or where it is scrolled out of sight to the left; it and the result then
     start under where the row's code starts: the mnemonic in the
     disassembly, past the label in a source document.
  4. **A source line's comment.** Where a source row's operand and result run
     on to the row's end with the line's comment after them, and the view
     cuts them off, the first line MUST be the source line itself with its
     comment in their place; the operand MUST follow on the next line and the
     result below it, both under the code's start.
  5. **Any cut-off text.** Every clipped part of a row MUST have the tip, not
     only the Operand and result column: a comment, a label, source text and
     a data line, in the disassembly and in a source document.
  6. **Symbol.** Where the row's operand is written with a symbol, the tip
     MUST include the symbol's "name = $value" among the operand's values,
     after them and separated as they are, and that symbol's tip MUST NOT come
     up on that row while the in-place tip is up; the label's and any other
     symbol's tip on the row MUST come up as usual. On a row that is not cut
     off, the symbol tip MUST come up as it does today.
  7. **Monitor.** The tip MUST be laid out on the monitor where the row
     starts (the row's left edge) and MUST extend right as far as its text
     runs, limited to that monitor's work area joined with an adjacent
     monitor directly to its right, if any, and MUST NOT be moved otherwise.
     It MUST wrap only where its text is wider than that room. Where the row
     starts on no monitor, or the tip is taller than the room below the row,
     it MUST NOT appear.
  8. **Italics.** A row drawn in italics, as a data line is, MUST draw its tip
     in italics, in the same face and size.
  Where a part wraps, it MUST break at spaces where it can. A source or data
  line's lines after the first MUST start under the first character of the
  comment's text, past the `;` and its spaces, where the break is in the
  comment, and four characters right of where the line's code starts
  otherwise; any other part MUST continue at its left. A source
  document's operand and result MUST be in the disassembly's colors: the
  operand in the operand color and the result in the result color. The tip
  MUST stay up while the pointer moves from the row down into it. After the
  wheel or a step, the tip MUST stay up, laid out for the row under the
  resting pointer: the same tip for the same row and text, the tip of the row
  now under the pointer where its text is cut off, and no tip where nothing
  under the pointer is cut off (amended 2026-11-06).
- **FR-026b**: A Monitor-mode `R` or `W` entered in the window with no file
  name MUST open a file picker and run the command with the chosen file.
- **FR-026c**: The window's step, step over, step out, run, pause and toggle-
  breakpoint actions MUST have keyboard shortcuts in one of three selectable
  schemes: Visual Studio's (the default: F5, F10, F11, Shift+F11, Shift+F5,
  F9), AppleWin's (Space, Ctrl+Space, Enter, and its function keys) and
  GSSquared's (Space and F10, Return, O, R). The scheme is saved in preferences and
  is independent of the command mode.

- **FR-071**: While the code pane follows the PC, it MUST NOT scroll as long
  as the PC is on a line it already shows; only the PC marker moves. When the
  PC leaves the shown lines, the pane MUST re-anchor with the PC in its
  vertical middle. A pane moved away from the PC stays where it was put.
- **FR-072**: The code pane MUST show as many lines as fit its height.
- **FR-073**: The code pane MUST scroll through the entire address space in
  both directions. Above the first shown line it MUST disassemble backward by
  assuming the preceding bytes are code and choosing the alignment that ends
  exactly on an instruction boundary at the line below; where no alignment
  reaches it, the line below anchors the view.
- **FR-074**: The PC's row MUST have a highlighted background and its marker a
  bright, distinctive color, both from the active theme.
- **FR-075**: Breakpoints MUST be shown in a left gutter as a filled red dot,
  or an outline circle when disabled, sized to read at a glance and colored
  from the active theme. Clicking a row's gutter MUST toggle a breakpoint on
  that row.
- **FR-076**: Apart from the gutter, the code pane MUST behave as text:
  double-clicking selects the word under the pointer, a drag selects text, and
  a selection can be copied. Double-clicking MUST NOT change a breakpoint.
- **FR-077**: When another pane moves the code pane to an address (a call-stack
  frame, a breakpoint, a register, a watch), the target row MUST be marked so
  that what was brought into view is plain, and MUST be on the pane's middle
  line, or as near it as the ends of memory allow. No navigation leaves its
  target on the top or bottom line.
- **FR-078**: Each instruction MUST carry an annotation, in a comment-like
  color to the right of it, showing what it acts on: for a memory operand, the
  effective address where it is computed from registers (indexed and indirect
  modes) and the byte found there; for an operand given as a symbol, the
  symbol's address and the byte there; and the registers and individual flags
  the instruction reads (a conditional branch shows the flag it tests). The
  annotation's format MUST follow established practice in other disassembly
  viewers, to be surveyed in planning. Hovering a label or an operand's symbol
  MUST show the symbol's address and, for a shipped ROM symbol, a line saying
  what it is (a soft switch's read and write behavior, a zero-page location,
  a routine).
- **FR-079**: When the current instruction is a branch or jump, its
  destination row MUST be highlighted if it is on screen.
- **FR-080**: Double-clicking the PC in the registers pane MUST move the code
  pane to the PC.
- **FR-081**: The registers pane MUST show the flags decoded, one letter per
  flag (N V - B D I Z C), in a third column on the P register's row, labeled
  "Flags:". Hovering them MUST raise a tip with each flag's name and value, one per line,
  the line of a flag that changed since the last stop in the changed color,
  as its letter is in the cell, with no line explaining the color (amended
  2026-10-14). Double-clicking P MUST open an editor with a checkbox per flag, and
  double-clicking S an editor for the stack pointer; each writes through `R`.
  The flags remain settable by command (`SEC`, `CLC` and the other set and
  clear forms, `R P`).
- **FR-082**: The stack pane MUST list the stack newest first: the most
  recently pushed byte at the top, the oldest at the bottom, as the call-stack
  pane lists frames.
- **FR-083**: Ctrl+Plus, Ctrl+Minus and Ctrl+0 MUST enlarge, reduce and reset
  the text size of every debugger content pane, floating panes included, and
  MUST NOT change any other Casso window, the debugger's caption, or its
  command bar. The status bar's zoom field MUST open the same zoom panel the
  heat map has (FR-383), above the field, when the pointer moves over it or
  it is clicked: the size as a label, a Reset button with the tip "Reset to
  100%", and a track that sets the overall text size from 50% to 300% in steps
  of 10%, which each pane's zoom multiplies. It MUST close as the heat map's
  does, and a click on the field MUST close it, the pointer resting on the
  field then not opening it again until it moves off. The mouse wheel over the
  zoom field MUST change the size by one step per notch, up being larger,
  without Ctrl. Ctrl+0 MUST reset only the pane it is used over.
- **FR-084**: Every pane MUST have a context menu of actions on its content,
  drawn by the debugger's own menu widget like every other menu in Casso.
  Actions on the tab or window (dock, float, auto-hide, close) MUST be in the
  tab's own context menu, and for a tool window also behind the menu button on
  its group's title bar (FR-115).
- **FR-085**: The command bar's Dialect, Panels and Keys entries MUST open
  drop-down menus in the style of the main window's Theme and Color entries.
- **FR-086**: The command bar's icons MUST match Visual Studio's debugging
  toolbar icons for the same actions (continue, break, stop, restart, show next
  statement, step into, step over, step out, run to cursor), drawn where the
  icon font has no matching glyph. Run to cursor is a right arrow ending at a
  vertical bar.

**Memory editing**

- **FR-034**: The window MUST offer up to four memory windows, each with its
  own start address and grouping (8, 16 or 32 bits per value), each showing
  hex values and their text interpretation side by side.
- **FR-035**: A user MUST be able to click a hex cell or a text cell and type
  a new value; the value MUST be written to the machine as soon as it is
  complete (two, four or eight hex digits, or one character), and focus MUST
  move to the next cell. Escape MUST abandon a partly typed value.
- **FR-036**: Each memory window MUST keep an undo history of its own edits;
  undo MUST restore an edit's previous value, most recent first. The history
  MUST be cleared by a machine switch. Writes from the command line or from
  an attached client are not part of any history.
- **FR-037**: A write to RAM MUST go through as a bus write. A write to ROM
  MUST patch the loaded ROM image so the machine reads the new value; the
  patch MUST survive a ROM bank switch on machines that have one, and undo
  MUST restore the original byte. An I/O address MUST NOT be editable from a
  memory window; the `OUT` command remains the way to write one.

- **FR-087**: A memory window MUST highlight, in a theme color, each shown byte
  whose value changed since the previous update.
- **FR-088**: The byte with keyboard focus MUST have a distinctive background
  and a bright foreground, both from the active theme.
- **FR-089**: A memory window's controls (the Go to box, the poke box, Poke,
  Bytes, and removing a memory window) MUST sit in a command bar at the top of
  the memory pane. A + after the last memory tab MUST open the next memory
  window, as a browser opens a tab, until four are open.
- **FR-090**: The address box MUST be a Go to box accepting a hex address; a
  register (PC goes to the address the PC holds, and A, X and Y go to their
  value on the zero page); or a 6502 addressing expression resolved against
  the current registers and memory -- `zp`, `abs`, `zp,X`, `zp,Y`, `abs,X`,
  `abs,Y`, `(zp,X)`, `(zp),Y` and `(abs)` -- going to the effective address.
  Resolving an expression MUST NOT read an I/O address.
- **FR-091**: Go to MUST place the target address at the pane's top-left, not
  at the start of the 16-byte row containing it.

**Breakpoints pane**

- **FR-092**: Each breakpoint row MUST begin with a circle, filled red when
  enabled and outlined when disabled; clicking it MUST toggle the breakpoint
  enabled without removing it.
- **FR-093**: Double-clicking a breakpoint row MUST move the code pane to the
  breakpoint's address and MUST NOT change the breakpoint.
- **FR-094**: A breakpoint row's context menu MUST offer removing the
  breakpoint and editing it, in a dialog of its type and the fields that type
  requires.
- **FR-117**: The breakpoints pane MUST list every breakpoint and watchpoint, one
  row each, with a checkbox that enables or disables it and, beside it, the
  mark of FR-092. Its columns MUST be, in this order: Name (what the breakpoint
  is: an address or range with the symbol there where one is known, a source
  file and line, an opcode, a register condition, an I/O range, BRK, an
  interrupt, or a disk event, FR-163), Condition, Hit count (the hits so far,
  "count only" for one that does not stop), Kind (what the breakpoint
  watches), Trigger (what about it stops the machine), Symbol (the symbol at
  the address), When hit (break, break once,
  count), Function (the symbol an execution breakpoint stops at), File (the
  source file and line, where one is known), Address (the address or range)
  and Data (what a data breakpoint watches). Kind and Trigger MUST be one of
  these pairs, in sentence case: "Breakpoint" and "Execute" for an execution
  breakpoint (amended 2026-10-14), whether or not a line of the loaded source produced the code
  at its address (File shows the line); "Function" and "Execute" for an
  execution breakpoint set by a symbol's name (amended 2026-10-28); "Memory" and "Read", "Write" or
  "Read or write" for a data breakpoint; "Memory" and "Value" for a value
  breakpoint (FR-062); "Register" and "Condition"; "Opcode" and "Execute";
  "BRK" and "Execute"; "Interrupt" and "IRQ or NMI"; or "Disk" and a disk
  event (FR-163). There is no I/O kind: the New drop-down's I/O range is a
  memory watchpoint over $C000-$C0FF, as AppleWin's `BPIO` is (amended
  2026-10-14). A symbol at an execution
  breakpoint's address MUST NOT make its Kind "Function", since the symbol
  may label a loop or data as well as a routine; only setting it by the
  symbol's name does. The name a function breakpoint was set by MUST be
  stored with it: `BPSAVE`, undo, redo and import write it back, and when loaded symbols put
  the name at another address, the breakpoint moves there (amended
  2026-10-28). Clicking a column's heading MUST sort by it; Kind
  sorts by the pairs in the order listed here, and within a pair in the
  order the breakpoints were set. Amended 2026-10-08 to the columns as built, and
  again the same day on the owner's request: Kind added, Filter (always
  empty, since Casso has no process or thread to filter on) dropped, and
  Labels became Symbol, which the build also moved from after Condition to
  after Kind. The column order is the owner's decision of 2026-10-08,
  confirming the layout as built. Amended again 2026-10-08 on the owner's
  request: Kind split into Kind and Trigger, so no value is long enough to be
  cut in a narrow pane, and "Source line" dropped as a kind.
- **FR-118**: Which columns are visible MUST be chosen from the column
  headings' context menu, a check for each column; Name is always visible.
  The choice MUST persist across sessions. The pane has no column drop-down
  (amended 2026-10-14). Condition,
  Hit count, Kind and Trigger show by default (owner decision 2026-10-08). A
  choice saved before Kind was added MUST come back with the same columns,
  Labels as Symbol, no Filter, and Kind and Trigger shown (T736); one saved
  before Trigger was added MUST come back with Trigger shown when Kind was.
  Amended 2026-10-08.
- **FR-119**: The breakpoints pane MUST carry a toolbar of icon buttons, each
  with a tip, as Visual Studio's Breakpoints window does: New breakpoint,
  which opens the breakpoint dialog (FR-276; amended 2026-10-18 from a New
  drop-down of kinds); Delete, for the selected rows; Delete
  all; Enable all;
  Disable all; Undo; Redo; Go to source code and Go to disassembly, for the
  selected row; Export; and Import. A button that cannot act --
  nothing selected, nothing to undo, no source line for the selection -- MUST
  be disabled.
- **FR-120**: Undo and Redo MUST reverse and repeat the breakpoint changes made
  from the pane -- adding, deleting, enabling, disabling and editing -- each
  toolbar action, Delete all and Disable all among them, as one step. A
  breakpoint deleted and restored MUST come back with its kind, range,
  condition, enabled state and When hit setting.
- **FR-121**: Export MUST write the breakpoints to a file the user chooses, in
  the script form `BPSAVE` writes, and Import MUST read such a file, adding its
  breakpoints to those already set.
- **FR-102**: The console MUST read as a command prompt: the dialect in force
  as a fixed prompt ahead of what is typed ("WinDbg>"), which cannot be edited,
  and a hint giving that dialect's help command. Every control that sends an
  engine command (the Dialect menu's `MODE` among them) MUST send it through
  the dialect's marker (FR-014), so no dialect can trap the session. The
  console's output MUST be text, not a list of rows.
- **FR-103**: Memory, flags and registers MUST be edited only while the machine
  is paused; while it runs, the memory panes are read-only, the register
  editors say to pause, and every command that writes registers or memory
  (`R`, the flag commands, the memory entry, fill, move and patch commands,
  loads into memory, stack pushes and pulls, the assembler) is refused with
  the same instruction, from any way in.
- **FR-104**: Right-clicking a code line MUST offer showing, in each open memory
  pane, the address clicked or, over the operand, the operand's address
  resolved through its addressing mode ("Show (BASL),Y in Memory 1").
- **FR-105**: The code pane MUST scroll by instructions with the mouse wheel
  through the whole address space, paused or running.
- **FR-106**: A + after the disassembly tabs MUST open another disassembly view
  at the PC, up to four. Exactly one view follows the PC; the rest stay where
  they are put and still show the PC's arrow and row when it is on their
  lines. The tabs are titled Disassembly 1 to 4. Once a second view is open,
  the tab of the view following the PC MUST carry the PC marker itself -- the
  same triangle, face and color as on the PC's line -- ahead of its title,
  and a tip saying it follows the PC, the first view following at first.
  Every other disassembly tab's menu MUST offer Follow PC,
  which hands the PC to it and leaves the one giving it up where it stands.
  Closing the view that follows hands the PC back to the first.
- **FR-107**: The code pane MUST annotate the line at the PC with what
  executing that instruction would leave behind -- the value it writes to a
  register or an address, the flags it sets, or where it puts the PC -- in a
  column of its own and a color distinct from the operand annotations of
  FR-078. NO OTHER LINE CARRIES ONE, since only the PC's line has register
  values that are true. An instruction whose result is not modeled, decimal
  arithmetic among them, MUST be left unannotated rather than guessed at. An
  instruction that reads a register without touching memory (a compare
  against an immediate, for one) MUST show that register's value among its
  operand annotations.
- **FR-108**: Show next statement MUST bring the disassembly view following
  the PC to the front of its tabs and put the PC on its middle line.
- **FR-109**: Each command bar entry MUST carry a tip with its title, the key that
  runs it in the keyboard scheme in force, and what it does, and the tip MUST
  follow a change of scheme.
- **FR-110**: The operand and result annotations of FR-078 and FR-107 MUST be
  built only while the machine is paused. While it runs they carry a byte read
  at an arbitrary moment mid-instruction, which is not what the line will do,
  and no one can read them at speed.
- **FR-111**: A predicted result MUST come from the emulator's own execution
  of the instruction against a copy of the registers, with its reads answered
  without touching the machine and its writes captured rather than performed.
  A SECOND DESCRIPTION OF WHAT AN INSTRUCTION DOES MUST NOT EXIST: a table
  written beside the CPU can disagree with it, and a prediction that disagrees
  with the machine is worse than none. A read anywhere in `$C000-$CFFF` MUST
  be served by its device's side-effect-free peek, the byte the read would
  return without what the read does. Only where no peek exists (a Disk II
  latch while the drive writes) MUST whatever the value feeds be written as
  `?`, with the rest of the result, the cycles and the PC among it, written
  in full. I/O in the memory panes MUST be unreadable (amended 2026-10-14).
- **FR-112**: An operand in `$C000-$C0FF` MUST be shown as the soft switch the
  instruction operates -- the switch at the address it touches after indexing,
  not the one at its symbol (amended 2026-10-14) -- with its title and
  description, chosen by whether it
  reads or writes it, since one address is two switches (`$C000` read is the
  keyboard, `$C000` written is 80STORE off). Such an operand MUST NOT be
  annotated with a byte value, which does not exist to be read, and a write
  MUST be described as the switch's action rather than as a store.

**Watch pane**

- **FR-095**: The watch pane MUST list automatic watches above manual watches;
  FR-271 replaces the separator with "Auto" in the ID column. Automatic watches MUST be every register, memory
  address and individual flag read or written by the instruction at the
  current PC and by the instruction at the previous PC. An automatic watch's
  expression MUST NOT be editable; its value MUST be. What an instruction
  touches is a property of the instruction, not of the values: `AND #$00`
  reads A though the answer is 0 whatever A held, and a flag an instruction
  writes is listed whether or not it moved. Only the highlight asks whether
  a value changed. The previous instruction is the one that just ran, known
  only when the stop is exactly where it would have left the machine -- a
  step; after a free run it is left out rather than shown for an
  instruction that did not just run. While the machine is stopped in a
  running Applesoft program, the automatic watches MUST also list the BASIC
  variables the current statement uses.
- **FR-096**: A manual watch MUST edit in place: double-clicking its expression
  replaces the expression with what is typed, and double-clicking its value
  writes what is typed to the watched address. A manual watch MUST be
  removable with Delete and from its context menu.
- **FR-097**: The watch pane MUST keep an undo history of its value and
  expression edits, of each watch added or removed, and of each zero-page
  pointer removed, separate from every memory window's. An undone removal
  MUST put the watch back under the id it had, in its place in the list.
- **FR-098**: The watch pane MUST highlight each value that changed since the
  previous update.

**Docking**

- **FR-038**: Panes MUST be arrangeable as a tree of split groups and tab
  groups, nested to any depth, with a resizable splitter between the panes of
  a split group that enforces each pane's minimum size.
- **FR-039**: A pane MUST be movable by dragging its title, with drop zones
  shown for each side of each group and for tabbing into a group; dropping a
  pane onto its own position changes nothing.
- **FR-040**: A pane MUST be floatable as its own top-level window, by
  dragging it out or by command, and dockable again by dragging it into a drop
  zone or by command.
- **FR-041**: A pane MUST be pinnable to auto-hide: collapsed to a tab on the
  nearest window edge -- a side bar's to its side, a wider group's to the top
  or bottom -- the title of a tab on a side edge reading down the edge. The
  tab MUST act as a button: a click shows the pane and a second click hides
  it; a hover MUST NOT show it. A shown pane MUST lie over the docked panes
  without moving them, under a title bar whose pin docks it back and by which
  it can be dragged to any drop zone, and MUST hide again when the user
  clicks elsewhere.
- **FR-042**: Every docking operation MUST be reachable from the keyboard: a
  Dock To menu on each pane offering each side, each pane to tab with, float
  and auto-hide, and arrow keys to move a pane within its group.
- **FR-043**: Floating panes MUST render at the scale of the monitor they are
  on and MUST rescale when dragged across a boundary between monitors of
  different scale.
- **FR-044**: The layout MUST be saved when the debugger closes and restored
  when it opens, including floating panes' monitors, positions and sizes; a
  pane whose monitor is absent MUST open on the primary monitor; a layout the
  debugger cannot read MUST fall back to the default layout. There is one
  layout for every machine: a device panel the current machine lacks MUST be
  closed on restore and MUST keep its saved place, so it reopens there when a
  machine that has the device is loaded.
- **FR-113**: The source document holding the program counter MUST carry the
  PC marker -- the same triangle, face and color as on the PC's line -- ahead
  of its title, as the following Disassembly view's tab does (FR-106).
  Closing a source document MUST close only that file's document. The source
  documents open when the debugger closes, and the line each shows, MUST be
  restored when it reopens, as the Disassembly views are.
- **FR-114**: Source and Disassembly views MUST be presented as documents: their
  tabs run along the top of their group, the selected tab filled and outlined
  with a close button on it, the others plain text showing a close button on
  hover, and a `+` after the last Disassembly tab (FR-106).
- **FR-115**: Every other pane -- registers, watches, breakpoints, stack, call
  stack, memory windows, console, trace and device panels -- MUST be presented
  as a tool window: each group has a title bar showing its active pane's
  title, a menu button offering dock, float, auto-hide and close, a pin that
  auto-hides the group, and a close button; a group holding more than one pane
  shows its tabs along the bottom, the selected tab filled with the pane's
  color and joined to it and the others plain text. The memory group keeps a
  `+` after its last tab (FR-089).
- **FR-116**: The group with focus MUST show a 1-pixel accent border and an
  accent outline on its selected tab; an unfocused group's selected tab MUST
  be outlined in a neutral color. A floating window MUST be drawn with the
  accent border while it is active. The window of a tab torn off to float MUST
  be drawn with the accent from the start of the drag, and MUST become active
  where it is dropped floating. Tabs that do not fit their group's width
  MUST scroll into reach with arrows at the strip's ends rather than having
  their titles cut short. The debugger's tabs MUST be drawn by the same tab
  strip Casso Explorer uses, with the options these requirements need, and
  not by a second implementation.

**Instruction trace**

- **FR-045**: The debugger MUST offer an instruction trace that, while on,
  retains the most recent 100,000 executed instructions, each with its cycle
  count, program counter, opcode bytes, registers before execution, and, for
  an instruction that accessed memory, the address, the direction and the
  data byte.
- **FR-046**: The trace MUST be off by default and switchable from the window,
  from a command, and over the channel. While it is off, emulation MUST run
  the same code path it ran before the debugger existed, with no per-
  instruction test for it.
- **FR-047**: The trace pane MUST show the retained entries ending at the
  most recent, MUST let the user scroll to any entry, and MUST show the
  symbol for an entry's address and accessed address when one is loaded.
- **FR-048**: The retained trace MUST be savable to a file with every entry.

**Call stack**

- **FR-067**: The window MUST provide a call-stack pane, separate from the raw
  stack pane, listing the chain of calls to the current instruction innermost
  first: each frame's call-site address and symbol, and for an interrupt frame
  the vector taken. Double-clicking a frame MUST move the disassembly to the
  call site. The same chain MUST be available as a command in every mode.
- **FR-068**: Three mechanisms MUST exist: recorded calls (a record kept as
  `JSR`, `BRK`, interrupt dispatch, `RTS` and `RTI` execute, kept only while
  the debugger is attached); stack walk (the stack page scanned for return
  addresses whose preceding opcode is `JSR` and, when a debug file is loaded,
  whose `JSR` targets a known routine entry); and hybrid, which uses recorded
  frames where they exist and extends below them with the walk. The pane MUST
  always show hybrid, with no selector; all three MUST be selectable by
  command (`CALLS MODE`). Every frame MUST say which mechanism produced it
  (FR-099).
- **FR-069**: The pane MUST detect and show, as a separator row naming the
  instruction and its address, each event that breaks a chain: `TXS`
  reloading the stack pointer; a pull that consumes a frame's return address;
  a frame ending by a jump rather than a return; a return whose address
  differs from the one its call pushed; the stack pointer wrapping past $0100;
  a reset; and, for the recorded mechanism, the point below which tracking had
  not yet begun. Frames below a break MUST be shown as unverified. A return
  whose address is a few bytes past the one pushed MUST be reported as
  returning past inline parameters and MUST NOT be treated as a break.

- **FR-099**: Each frame MUST state its source in plain words (for example,
  "found during execution" or "found by stack walk"), and the marker for the point below
  which the recorder has no history MUST say that the recorder began there,
  when the debugger attached, and that nothing below it is known -- worded so
  it cannot be read as a reference to the trace pane.
- **FR-100**: When recording begins before the machine has run an
  instruction since power-on, or a power cycle happens while it records, the
  bottom of the chain MUST be marked as power-on, with the reset address and
  cycle 0, and the stack walk MUST NOT extend below it. The Debug menu MUST
  offer Restart Under Debugger, which opens the debugger and power-cycles the
  machine so the record starts at power-on. `--debugger` MUST begin recording
  before the first instruction. Neither is the default.
- **FR-101**: A store that changes a byte of a recorded frame's return
  address MUST mark that frame when the store runs, naming the store's
  address, and the frame's return MUST NOT then be reported as a mismatch.
  Pushes, including those that replace a pulled return address, are not
  stores. The undocumented 6502 instructions that load the stack pointer
  (`TAS`, `LAS`) MUST be treated as `TXS`.

**Device panels**

- **FR-049**: Each device model that publishes diagnostics MUST do so as
  named groups of rows, each row a label and a value, with an optional bit
  decode giving each bit a label. The window MUST render any such panel
  without device-specific code, so a device on a future machine gets a panel
  by publishing rows. Panels are read-only: a panel MUST NOT change device
  state; changes go through commands.
- **FR-050**: The first release MUST publish panels for: the Disk II
  controller (phase magnets, quarter track, motor state and spin-up, the read
  state, with a D1, D2 or both choice on its bar, both by default and saved,
  the two drives side by side or stacked on a narrow pane), the //e MMU and soft switches (every switch, and for each page which
  bank it reads and writes from), the video mode, the keyboard (latch, strobe,
  modifiers), the Mockingboard (each 6522's ports, timers and interrupt
  registers; each sound chip's registers), the printer (head position and
  state), and the clock (cycle counters and speed).
- **FR-051**: A panel MUST update at least once per frame while the machine
  runs and MUST show the stopped state when the machine stops.
- **FR-052**: Three visuals MUST be available in addition to rows: a memory
  map bar showing every page colored by its read and write source, a disk
  head-position graphic at quarter-track resolution, and level meters for the
  sound chips' channels and the 6522 timers.
- **FR-053**: The panel list MUST offer only the devices present in the
  current machine and MUST change when the machine changes.

**Source-level debugging**

- **FR-054**: The window MUST show source as documents, one per file: the file
  and line for the program counter open whenever the machine stops, with that
  line marked, and each document stays synchronized with the disassembly
  pane: selecting a line in either selects the corresponding position in the
  other. A file the user steps into or navigates to opens in a document tab of
  its own, titled with the file's name, beside the Disassembly views; a file
  already open is brought to the front rather than opened a second time.
- **FR-055**: Users MUST be able to set and clear breakpoints on source lines;
  a line with no code MUST move the breakpoint to the next line with code and
  say so.
- **FR-056**: Users MUST be able to step into, over and out by source line:
  into stops at the first instruction of a different source line; over stops
  at the next source line in the same routine, running calls to completion by
  the stack-pointer rule of FR-002; out stops at the line after the call that
  entered the current routine.
- **FR-057**: When the machine stops inside a macro expansion, the source
  document MUST show the invocation line, indicate that the position is inside
  a macro, and MUST be able to show the body line on request, opening or
  bringing forward the document of the file that holds the body. Where that
  file could not be found, the body MUST NOT be offered.
- **FR-058**: The debugger MUST find a source file by, in order: the path
  recorded relative to the debug file; the folders where sources for this
  program were found before; the folders where any sources were found before;
  a file the user drags onto the debugger. A candidate MUST match the
  recorded file name and size before its hash is computed, and MUST match the
  recorded hash to be used without a warning.
- **FR-059**: A source file whose hash differs from the recorded one MUST
  open with a visible warning that lines may not match. A file that matches
  no entry MUST open as plain text with no line mapping. Each warning, and the
  notice that a file was not found, belongs to that file's document.
- **FR-060**: The folders where sources were found MUST be remembered across
  sessions, per program and globally.

**Breakpoints and profiling**

- **FR-061**: A breakpoint or watchpoint MUST accept an expression condition
  (`IF <expression>`) over registers, flags, symbols, and memory reads; the
  expression MUST be evaluated only when the breakpoint's address or access
  hits, and the machine MUST stop only when it is true. An expression that
  cannot be evaluated when set MUST be reported and MUST NOT create the
  breakpoint. An expression MUST NOT read an I/O address.
- **FR-062**: A value breakpoint MUST stop the machine when a write leaves a
  given address holding a given value.
- **FR-063**: `PROFILE LIST` MUST report, for the profiled run, the count, the
  cycles and the share of total cycles per opcode and addressing mode; a
  per-address form MUST report the hottest addresses with their symbols; and
  avoidable cycles MUST be reported apart from base cycles by kind:
  page-crossing penalties on indexed reads, taken branches, and branches
  crossing a page. `PROFILE SAVE` MUST write the same content to a file.

**Disk breakpoints**

- **FR-142**: The debugger MUST offer disk breakpoints through one Casso
  command, `BPDISK`, reachable in every mode under FR-014: `BPDISK` in
  AppleWin and Casso modes, `bpdisk` in GSSquared mode, `/bpdisk` in Monitor
  mode and `!bpdisk` in WinDbg mode, with numbers in the mode's own syntax. A
  disk breakpoint MUST be an entry of the breakpoint table: it takes an id
  from the numbering breakpoints and watchpoints share, an optional `IF`
  condition (FR-061), a hit count, and the enabled, break, break once and
  count-only settings every breakpoint has. Each mode's existing commands MUST
  list, clear, enable, disable, change (`BPCHANGE`), edit (`BPEDIT`) and save
  (`BPSAVE`) it, listing it in that mode's layout with its event where an
  address would be. A reset and a power cycle MUST keep it, as they keep every
  breakpoint. Help MUST list `BPDISK` with its syntax in the breakpoints
  section (FR-122, FR-123), beside `BPBEAM`, Casso's stop on a beam position,
  and setting one MUST print the line FR-129 requires.
- **FR-143**: A disk breakpoint MAY be limited to one drive (`D1`, `D2`);
  without one it stops for either drive. It MAY be limited to one Disk II card
  by its slot (`S1` to `S7`, before the drive); without a slot it acts on
  every card, and a drive is the main card's. A slot with no Disk II card MUST
  be an error. The report has the card's slot. On a machine with no Disk II controller, `BPDISK` MUST be
  an error.
- **FR-144**: A disk breakpoint MUST recognize fields in the nibbles the CPU
  received from the drive: a 16-sector address field after D5 AA 96 and a
  13-sector address field after D5 AA B5, each a 4-and-4 volume, track, sector
  and checksum; and a data field after D5 AA AD, whose checksum nibble is the
  343rd nibble after the prologue when the address field before it is
  16-sector (342 6-and-2 nibbles) and the 411th when it is 13-sector (410
  5-and-3 nibbles). It MUST keep each address field's stored checksum and
  compute the expected one, and MUST report a field whose checksum fails
  rather than drop it; it MUST keep a data field's stored checksum and
  compute the expected one from the field's own nibbles. A nibble the CPU
  received is one the drive assembled and the CPU then read from the latch:
  reading the same latch value again, a read during the motor's spin-up (when
  the controller returns $80), and anything from a drive with no disk are
  not. No field MAY be made of nibbles from two disks.
- **FR-145**: `BPDISK READ track sector` MUST stop after the instruction that
  read the checksum nibble of a data field following an address field with
  that track and sector number, whatever that field's checksum, and whether
  or not the data epilogue is read after it. It MUST NOT stop for a data field
  the program only passed over while it searched for a different address
  field: a data field counts as read only when the instruction that read its
  checksum nibble is not the instruction that read the first prologue nibble
  of the address field before it. A routine's search for an address field
  reads every nibble that passes with the instruction that looks for D5,
  while the body of a field it reads is read by instructions of their own;
  that holds for DOS 3.3's RWTS and for the Disk II boot ROM's sector routine,
  which reads the first nibble of both prologues with one instruction, and is
  reasoned for ProDOS's driver (research R-041). `PASSED` MUST make it stop on
  every such data field the CPU read in full.
- **FR-146**: `BPDISK ADDRESS [track [sector [volume]]]` MUST stop after the
  instruction that read the checksum nibble of an address field whose numbers
  match those given, `*` or a missing number matching any. `BADSUM` MUST limit
  it to fields whose checksum fails and `WRONGTRACK` to fields whose track
  number differs from the head's track; given both, a field that does either
  MUST stop it. The head's track is the whole track nearest the head's
  position; on a half track N.5, N and N+1 both match, as 040's FR-015 judges
  a record's track.
- **FR-147**: A breakpoint on a field MAY have marks of its own: `ADDR p1 p2
  p3` in place of the standard address prologues and `DATA p1 p2 p3` in place
  of the data prologue, each nibble two hex digits or `??` for any nibble, and
  `SECTORS 13` or `SECTORS 16` for the length of a data field after a custom
  address prologue, 16-sector by default. A breakpoint's own marks MUST
  replace the standard ones for that breakpoint, and MUST apply to it only;
  other breakpoints and the Disk ][ debug window MUST NOT be affected. The
  disk inspector's decode settings (040's FR-019) MUST NOT apply to
  breakpoints.
- **FR-148**: `BPDISK HEAD [position] [BUMP]` MUST stop after the instruction
  that accessed a phase switch and so moved a drive's head onto a matching
  position: `QT first[:last]` a range of quarter tracks, `T first[:last]` the
  whole-track positions of a range of tracks, `HALF` any half-track position,
  and no position any move. With `BUMP` it MUST also stop when the access
  energized a phase that drove the head against its stop at track 0 or at the
  last quarter track, provided the head's position after the bump matches the
  position given, so `HEAD QT 0 BUMP` stops on a bump at track 0 and not on
  one at the outer stop; with no position, on any bump. A phase switch acts on
  a read as well as a write, so the access is either. Casso's stepper moves
  the head in half-track steps, so away from the outer stop at quarter track
  139 the head rests only on whole- and half-track positions; a stop on any
  quarter-track position, which the request included, is left until a
  stepper model holds the head between two adjacent phases (research R-041).
- **FR-149**: `BPDISK WRITE` MUST stop: given a head position, written as for
  `HEAD`, or none, after the instruction that turned on write mode with the
  motor on and the head there; given `track sector`, after the instruction
  that wrote the third nibble of a data prologue following the CPU's read of
  an address field with that track and sector number; and given `BLOCKED`,
  after the instruction whose latch load, the first in a stretch of write
  mode, FR-161 reports as dropped by write protection. A dropped write MUST
  leave the disk unchanged, as it does today.
- **FR-150**: `BPDISK DOS track sector` MUST stop as `READ` does, for the
  physical sector that holds DOS 3.3 logical sector `sector` on `track`.
  `BPDISK BLOCK n` MUST stop after the second of ProDOS block n's two physical
  sectors is read, the first having been read since the head arrived on the
  block's track. Both MUST map through the standard DOS 3.3 and ProDOS sector
  orders Casso's disk images use, and the report MUST state the order assumed,
  since a disk with its own order maps differently. Both are for 16-sector
  fields, and both take `PASSED` as `READ` does.
- **FR-151**: `BPDISK RWTS [track [sector]] [READ|WRITE|SEEK|FORMAT]` MUST
  stop before the first instruction of the routine the JMP at $03D9 leads to,
  when the IOB the call passes in Y (low byte) and A (high byte) holds the
  given track, sector and command, and, with a drive given, that drive.
  `BPDISK DRIVER [BLOCK n] [READ|WRITE|STATUS|FORMAT]` MUST stop before the
  first instruction of the routine ProDOS's device vector holds for the
  controller's slot and the drive ($BF1C for slot 6 drive 1 and $BF2C for drive
  2; either without a drive given), when the command at $42, the unit at $43
  and the block at $46-$47 match. The routine MUST be taken from the vector's
  bytes as the machine holds them, so the breakpoint stops for DOS's own calls
  to RWTS, which do not go through $03D9, and for a DOS or ProDOS loaded at
  another address. Until the vector holds a target the breakpoint MUST be
  listed as unresolved. The routine MUST be taken again after every CPU write
  to the vector's bytes, every debugger write to memory (the memory editor,
  `MEB` and the other memory commands, `PATCH`, `BLOAD`), a state file load,
  every move through history, a keyframe the replayer loads while the machine
  runs forward from history, a reset and a power cycle; and reverse continue's
  stop test MUST take it at the start of each replay and after each write to
  the vector's bytes during it. The watch on the vector's bytes MUST be
  internal: it has no id, no row in any list and no hit count. The request
  MUST be matched from the breakpoint's definition, before its `IF` condition
  is evaluated, and MUST NOT be stored as that condition, so `BPL`, `BPSAVE`
  and the Condition column show the user's condition alone, and `BPEDIT` and
  Import never add the request to it a second time. Reading the vector and
  the request MUST NOT disturb the machine.
- **FR-152**: `BPDISK MOTOR [ON|OFF|STOPPED]` MUST stop after the instruction
  that started the motor (`ON`), after a motor-off access while the motor
  runs, which starts its one-second spindown (`OFF`), or after the
  instruction during which the spindown ended and the motor stopped
  (`STOPPED`); with none of the three, on any of them. `BPDISK SELECT
  [EVERY]` MUST stop after the instruction that changed the selected drive to
  the breakpoint's drive, or to either without one; with `EVERY`, after each
  drive-select access. `BPDISK INSERT` and `BPDISK EJECT` MUST stop at the
  next instruction boundary after a disk is inserted into or ejected from the
  drive, however that happened; while the machine is paused, the hit MUST be
  counted and reported in one line, and the machine stays paused.
- **FR-153**: A disk breakpoint whose event happens during an instruction
  MUST stop the machine at the next instruction boundary, as an after-mode
  watchpoint does (FR-004); an RWTS or driver breakpoint MUST stop before the
  routine's first instruction, as an address breakpoint does. Its `IF`
  condition MUST be evaluated only when the event matches, and a false one
  MUST neither stop the machine nor count a hit (FR-061). When one instruction
  matches several disk breakpoints, every one MUST count the hit, and the stop
  MUST report the lowest id. When a disk breakpoint and an entry of another
  kind match at the same stop -- a watchpoint and a disk event raised by one
  instruction, which both stop after it, or an address breakpoint and an RWTS
  or driver breakpoint at one routine, which both stop before it -- every
  matching entry MUST count the hit, and the stop MUST report one reason:
  `breakpoint` ahead of `disk` at a stop before an instruction, `watchpoint`
  ahead of `disk` at a stop after one, with the lowest matching id of the kind
  reported, and the disk report MUST be included whenever a disk entry
  matched. A breakpoint before the instruction that follows a disk stop is
  tested when the run resumes, as it is after a watchpoint stop today.
- **FR-154**: Every disk stop MUST report the breakpoint's id, its event, the
  slot and drive, the drive's head as a quarter track and as a track (17.5 for
  a half track), whether the motor runs, and the address of the instruction
  responsible: the one that read, wrote or accessed what the event is about,
  or the one during which a spindown ended or a disk changed. In addition:
  - a sector read: the address field's track, sector and volume, its format,
    its stored and expected checksums, the data field's stored and expected
    checksums and whether they agree, the three nibbles after the data
    checksum as they lie on the track, read without moving the drive or the
    latch, whether those lie in a region the drive reads at random, and the
    instructions that read the first prologue nibble of the address field and
    of the data field;
  - an address field: its numbers, format and checksums, and whether its
    track number matches the head's track;
  - a head stop: the previous quarter track, the phase magnets that are on,
    and whether it was a bump;
  - a write stop: which of the three write events it was, whether the disk is
    write-protected and, for a data prologue, the address field read before
    it;
  - a DOS sector or a block: what a sector read reports, the logical sector or
    the block and both its physical sectors, and the order assumed;
  - an RWTS call: the IOB's slot, drive, volume, track, sector, command and
    buffer address, and the vector it went through;
  - a driver call: the command, unit, buffer address and block, and the
    vector it went through;
  - a motor stop: which of the three motor events it was;
  - a drive select: the drive selected before;
  - an insert or eject: the image's file name.
- **FR-155**: A disk stop MUST be reported in every output format, with
  AppleWin's text serving Casso and GSSquared output as it does for other
  stops, and over the channel and in batch JSON as a `stopped` notification
  with reason `disk`, the breakpoint's id, and a `disk` object holding the
  report's fields (contracts/debug-channel-protocol.md). A disk breakpoint
  MUST appear in `breakpointSet` and `breakpointList` with kind `disk` and a
  `disk` object holding its event and arguments.
- **FR-156**: Every expression -- an `IF` condition on any breakpoint or
  watchpoint, `CALC`, and an address argument alike, since all of them resolve
  symbols through the session -- MUST be able to read the Disk II
  controller's state through these symbols:
  `DISK.DRIVE` (the selected drive, 1 or 2), `DISK.QTRACK` (the selected
  drive's head, in quarter tracks), `DISK.QTRACK1` and `DISK.QTRACK2` (each
  drive's head), `DISK.MOTOR` (1 while the motor runs, its spindown second
  included), `DISK.WRITING` (1 in write mode), `DISK.PROTECTED` (1 when the
  selected drive's disk is write-protected), `DISK.INSERTED` (1 when the
  selected drive holds a disk), and `DISK.ATRACK`, `DISK.ASECTOR` and
  `DISK.AVOLUME` (the selected drive's last address field with a good
  checksum among the nibbles the controller keeps under FR-158, or $FFFF when
  there is none). They MUST be read from the controller's state, never through
  the bus, so reading them changes nothing (FR-061). They MUST take precedence
  over program symbols of the same names in every expression, as `ACCESS` and
  `VALUE` do in a condition, so a program symbol with one of these names
  cannot be used in an expression. On a machine with no Disk II controller
  they MUST be unknown symbols.
- **FR-157**: The Disk ][ debug window MUST keep its event listener and MUST
  receive the events it receives today, whether or not disk breakpoints are
  armed. The debugger MUST have a listener of its own, which opening, closing
  or reattaching the window -- after a machine switch, for one -- MUST NOT
  detach. With neither listener attached, each place the controller reports
  an event MUST cost what it costs today: one test that nothing is attached.
- **FR-158**: The controller MUST keep, as part of the machine's saved state,
  the most recent nibbles the CPU received from the drives and the latch
  loads FR-161 reports -- at least the longest field and the address field
  before it -- each with its drive, whether it was read or written, whether it
  passed during spin-up or write protection dropped it, and the address of the
  instruction that read or wrote it. Disk breakpoints MUST be matched from
  these, so a breakpoint set partway through a field, a replay that starts
  from a snapshot taken partway through one, and a run after a step back, a
  seek or a keyframe loaded while running forward from history all match
  fields exactly as an uninterrupted forward run does. A machine state saved
  before this change MUST still load, with no nibbles kept.
- **FR-159**: Reverse continue MUST stop on disk breakpoints of every kind at
  the latest hit before where the machine stood -- the instruction a forward
  run from an earlier point stops at -- a disk inserted or ejected in the
  recorded history included. No replay MAY count a hit or report a stop to the
  debugger: reverse continue tests disk breakpoints through its own stop test,
  which receives the controller's events in place of the debugger's listener
  while it replays, and a step back or a seek detaches the debugger's
  listener while it replays. Running forward from a point in history MUST
  stop on disk breakpoints and count their hits as a live run does. This
  extends to disk breakpoints the decision that conditions and watchpoints
  work in reverse (research R-040, task T466). Step back, seek, reverse
  continue, running forward from history and the recorded history itself are
  as research R-040 defines them in "As built 2026-10-03" and "Running forward
  from history", which are normative for this requirement and FR-158: history
  is keyframes and an input journal; a step back and a seek load the keyframe
  at or before their target and replay forward to it; reverse continue
  replays stretches newest first through a stop test and lands on the latest
  hit; and running or stepping while behind live replays the recorded future
  in place with the debugger attached.
- **FR-160**: Each drive MUST keep its own head position (GH #135): a phase
  change MUST move only the selected drive's head, and selecting a drive MUST
  NOT move its head to the other drive's position. This changes the emulation,
  not only the debugger: a program that steps one drive and then selects the
  other MUST find the other's head where it was. The position MUST be the one
  behind 040's head-state record (its FR-062), built once (FR-162); a
  breakpoint reads it at the event, not at that record's once-a-frame update.
- **FR-161**: The controller MUST report, from one place in its write path,
  each load of the data latch in write mode while the motor runs, its
  spindown included (the `DISK.MOTOR` of FR-156), with the drive, the nibble,
  the head's position and whether write protection dropped it; a load with
  the motor stopped, which writes nothing to the disk, and the //c's load of
  its mode register are not reported. The write events of FR-149, the written
  nibbles of FR-158 and 040's count of guest writes per track record (its
  FR-068) MUST all come from that place and that rule, built once (FR-162). A
  write that write protection dropped MUST NOT count as a write to the track.
- **FR-162**: The field definitions and the matching of marks with `??`
  (040's FR-011, FR-012 and FR-019), each drive's head position behind 040's
  head-state record (its FR-062), and the guest-write hook behind 040's write
  counts (its FR-068) MUST each be one implementation. Whichever of 035 and
  040 merges first MUST build it, and the other MUST use it rather than build a
  second. The three-nibble mark pattern with `??`, its match against a run of
  nibbles and the 13- or 16-sector format kind MUST be in CassoCore, where
  `BPDISK`'s parser is; the field tables, translate tables and checksum rules
  MUST be in CassoEmuCore's `Devices/Disk/`. What is shared is the pattern and
  its match: whether custom marks replace the standard ones (this feature,
  FR-147) or are matched in addition to them (040's FR-019) is each feature's
  own decision. The disk breakpoint kinds this feature ships MUST NOT depend
  on anything else of 040's, and neither feature MAY take the Disk ][ debug
  window's listener.
- **FR-163**: The breakpoint dialog MUST have a Disk event type (amended
  2026-10-18 from the New drop-down's "Disk event...", FR-276) with an event list
  (Sector read, Address field, Head position, Write, DOS 3.3 sector, ProDOS
  block, RWTS call, ProDOS driver call, Motor, Drive select, Disk inserted,
  Disk ejected), a drive list (Either drive, Drive 1, Drive 2), the fields and
  options the chosen event takes, and the condition, giving back the `BPDISK`
  definition `BPEDIT` reads. The pane's columns (FR-117) MUST show a disk
  breakpoint with its event and arguments in Name ("Disk sector read, track
  $11 sector $00, drive 1"); "Disk" in Kind and its event in Trigger, as one
  of "Sector read", "Address field", "Head", "Write", "DOS sector", "ProDOS
  block", "RWTS call", "Driver call", "Motor", "Drive select", "Insert" and
  "Eject", which sort after "Interrupt" in that order; the routine an RWTS or driver
  breakpoint resolved to, or "unresolved", in Address; that routine's symbol
  in Function and Symbol; the controller's slot and the drive in Data; and
  the other columns as for any breakpoint. Go to disassembly MUST go to that
  routine, and MUST be disabled for the other disk kinds; the code pane's
  gutter MUST mark a resolved routine. Undo, Redo, Export and Import MUST
  treat disk breakpoints as they treat every other kind: a deleted one comes
  back with its event, arguments, marks, condition, enabled state and When
  hit setting, and Import reads `BPDISK` lines in any mode's form. Amended
  2026-10-08 for FR-117's Kind, Trigger and Symbol columns.
- **FR-164**: With no disk breakpoint armed, the Disk ][ debug window closed
  and the trace off, emulation MUST run as FR-064 requires, its one exception
  included: keeping the recent nibbles of FR-158 MUST fit within SC-008. With
  disk breakpoints armed, emulation MUST cost no more than SC-041 allows: a
  field, head, write, motor, select, insert or eject breakpoint no more than
  one armed memory watchpoint, and an RWTS or driver breakpoint, whose
  vector's watch puts page $03 or page $BF on the watched-write path, no more
  than one armed address breakpoint and one write watchpoint on the vector's
  bytes.
- **FR-165**: `docs/Debugger.md` MUST describe disk breakpoints: each kind,
  the stop report, the disk values, the read test and `PASSED`, why RWTS and
  driver breakpoints follow their vectors rather than stop at $03D9, reverse
  continue, and which kinds are deferred and why. The generated command
  reference (FR-130) and the channel's documentation MUST include `BPDISK`
  and the `disk` stop reason.

**Performance**

- **FR-064**: With no debugger window open and no trace, watch or hook
  active, emulation MUST run the same code path and at the same speed as
  before this feature, within measurement noise. The call-stack record is a
  hook in this sense: it runs while the debugger is attached or history is
  on (amended 2026-12-16), so a debugger opened mid-run gets every frame at
  once. With history on, history and this record together take under 10%
  more of the emulator's time in ordinary code, and up to half as much again
  in a program that only calls and returns (R-049); a saved copy of the call
  list adds about 16 to 24 bytes to each keyframe. One exception, added
  2026-10-08 with User Story 20: the Disk II controller's
  record of recent nibbles (FR-158) is machine state, not a hook, so it is
  kept whether or not the debugger is open; it costs a few stores per nibble
  the CPU receives or writes and nothing while the drive is idle, and is held
  within SC-008 (FR-164).

**Release material**

- **FR-065**: The README MUST show a screenshot of the debugger stopped in the
  Mockingboard speech demo with its symbols loaded, taken from a Casso whose
  window title is not a spec name.

**Verification**

- **FR-027**: A test MUST decode the Monitor command table of every Apple II ROM
  Casso ships and confirm every entry other than filler is a Monitor-mode
  command.
- **FR-028**: A test MUST confirm that disassembling the original Apple ][
  Monitor ROM matches the Monitor listing published in the 1979 *Apple II
  Reference Manual*.
- **FR-029**: Where the `!` mini-assembler lives in the Enhanced //e and //c
  ROMs, and lowercase acceptance on those machines, MUST be verified against
  the fixture ROMs before being relied on. `F666G` is Casso's alias for `!` on
  every machine; $F666 is the mini-assembler only in the original Apple ]['s
  Integer BASIC ROM.
- **FR-066**: A test MUST assemble a source with an include file and a
  two-level macro with both Casso assemblers and confirm the debug file's
  line entries resolve every emitted address to its invocation line and its
  body line, and that cc65's own reader accepts the file.

- **FR-166**: The debugger MUST keep a debug project holding: breakpoints and
  watchpoints with their names, conditions, enabled states and When hit
  settings; watches, including zero-page pointer watches; bookmarks; the
  symbol and debug files loaded and their source folders; data directives;
  step filters; heat map range sets; disassembly options; and a list of
  startup commands (FR-171). Added 2026-10-09 (owner). Amended 2026-11-13
  (owner): the pane layout is no longer part of a project (FR-417).
- **FR-167**: The project MUST be chosen with no user action, from the most
  specific signal known: a loaded debug or symbol file; else a binary the
  debugger loaded (BLOAD or FR-180); else the machine and its boot
  configuration, the machine type with the disk in drive 1 at power-on. Without
  a disk the machine alone is the signal.
- **FR-168**: The project MUST save itself as it changes, within 2 seconds of
  the last change, so it is never in an unsaved state; a save MUST replace the
  file whole, so a crash or a power loss leaves the old project or the new one,
  never a damaged one.
- **FR-169**: When a more specific signal appears while a project is open (a
  debug file loaded while working in the boot disk's project), its project
  MUST take over. When the user loaded the symbol file, debug file or binary
  that brought the switch, and the earlier project has a breakpoint, watch,
  bookmark or zero-page pointer, Casso MUST offer to bring them into it. A
  switch that restoring a project brings, as when a machine's project loads a
  debug file, MUST NOT offer it.
- **FR-170**: File > Save project as... MUST write a copy of the current
  project to a chosen file and make it the open one; File > Open project...
  MUST switch to a chosen project file. A project's paths MUST be relative to
  its file where they lie beside or below it, so a project moves with its
  program.
- **FR-171**: A project's startup commands MUST run in order, each in the mode
  it was written for, when the project loads, with their output in the
  console; File > Project settings... MUST edit the list.
- **FR-172**: A breakpoint's Name MUST be editable in place (F2, a
  double-click on Name, or Rename in the row's context menu); an emptied name
  MUST return to the default name. A name set in the window or in any mode but
  AppleWin MUST persist through the project. A console naming command MUST let
  AppleWin-mode users name a breakpoint; AppleWin's breakpoint save and load
  commands and its LOAD and SAVE MUST keep AppleWin's behavior and formats.
- **FR-173**: When an Applesoft program is in memory, a BASIC view MUST show
  its listing as LIST would print it, read from memory without side effects,
  with the line being run marked, and MUST follow edits made by the guest.
  The BASIC view MUST come forward at the line, with the BASIC variables in
  the Watches pane and the BASIC frames in the Call stack pane, when the
  machine stops inside a running Applesoft program and as soon as a BASIC
  line breakpoint is set.
- **FR-174**: Stepping in the BASIC view MUST run to the start of the next
  statement, or of the next line, as the interpreter begins it; Step out MUST
  run to the statement after the active GOSUB's return.
- **FR-175**: A breakpoint MUST be settable on a BASIC line number, stopping as
  the line begins, and on a BASIC variable changing, stopping after the
  statement that changed it; the Breakpoints pane MUST show them with Kind
  "BASIC" and Trigger "Line" or "Variable change".
- **FR-176**: The Watches pane MUST list the BASIC variables and array
  elements added in the add row as Applesoft writes them (`A$`, `N%`,
  `X(2,3)`, `S(I+1)`), with a subscript that is an expression evaluated at
  each stop. The Autos pane MUST list the variables and array elements the
  statement uses. The BASIC variables pane, a tab beside Watches, MUST list
  every simple variable (real, integer and string) and array element with its
  value, decoded from the interpreter's tables. It opens behind the tab in
  front at the first stop in a BASIC program, and stays closed after the user
  closes it. A name's characters past the second MUST be dimmed, since
  Applesoft reads only the first two.
- **FR-177**: While the machine is stopped in BASIC, the Call stack pane MUST
  list the active GOSUB returns and FOR loops (variable, limit, step and
  line); there is no separate BASIC stack pane. The debugger MUST be able to stop on
  a BASIC error, showing the error and its line, whether or not ONERR handles
  it.
- **FR-178**: The source view MUST color C sources' syntax (keywords, types,
  literals, comments, preprocessor lines) as it colors assembly, using the
  theme's source colors.
- **FR-179**: Every debugger console command MUST have a way in from the
  debugger window or the emulator window, unless it is console-only by nature
  (help, echo, print, calculate, scripts, output format) or one of these the
  owner dropped: LOAD and SAVE of the debugger configuration, IN, OUT, TSAVE,
  BUDGET, TF, and the Monitor ROM idioms I, N, IN#, PR#, BASIC cold and warm
  start and Ctrl-Y. BENCHMARK MUST be removed. ui-entry-point-audit.md lists
  each command and its entry.
- **FR-180**: File > Load file into memory... and a toolbar button MUST load a
  host file as BLOAD does, with its format and, for raw bytes, an address and
  length; File > Save memory to file... MUST save a range as BSAVE does.
- **FR-181**: Edit > Find in a Memory pane MUST search memory for hex bytes,
  text or a pattern with wildcards; F3 and Shift+F3 MUST walk the matches.
- **FR-182**: The code pane's context menu MUST mark a selection as data
  (bytes, words, addresses, text, floats) or clear its marking, and a data
  list MUST show every marked range with Go to and Delete.
- **FR-183**: A Symbols pane MUST list the symbol tables with their counts,
  enable or disable each, search them, and add, remove, clear and save
  symbols; the code pane's context menu MUST offer Add symbol here.
- **FR-184**: The code pane's and the call stack's context menus MUST offer
  Never step into this routine, and Debug > Step filters... MUST list the
  filters with Add and Delete.
- **FR-185**: Edit instruction, in a disassembly row's context menu, MUST
  assemble a typed instruction over the row's; a shorter one MUST be padded
  with NOP, a longer one MUST first say which instructions it overwrites;
  Escape MUST cancel; ROM MUST be refused; Undo MUST restore the bytes.
- **FR-186**: Replace with NOPs MUST overwrite the selected disassembly rows'
  bytes with NOP, undoably. A drag MUST select text across columns as now,
  and a Ctrl+drag MUST select only within the column the drag began in
  (address, bytes or instruction).
- **FR-187**: The breakpoint dialog MUST also set a break on reading memory
  never written, on a video line and on a beam position. Amended 2026-10-18
  by FR-276: these are types in the dialog, and the execution breakpoint with
  a data breakpoint is removed.
- **FR-188**: Each watch row MUST have a checkbox that enables or disables it;
  a watch MUST be able to be a zero-page pointer, showing the address its two
  bytes form and the bytes there; a Memory pane's context menu on zero page
  MUST offer Add as pointer watch.
- **FR-189**: Bookmarks MUST be toggled on a code row (context menu and a
  key), walked with Next and Previous bookmark, and listed in a Bookmarks pane
  with Go to and Delete.
- **FR-190**: A Memory pane's context menu on a selection MUST offer Fill
  selection... (a byte or a pattern) and Copy selection to... (an address).
- **FR-191**: Compare with... on a Memory pane selection MUST color the cells
  that differ from a range at a given address, a toggle MUST show that range's
  values in their place, and hovering a cell MUST show the other range's
  value; Clear comparison MUST end it.
- **FR-192**: The status bar MUST show the run speed and open a popup choosing
  1x, 2x or Maximum.
- **FR-193**: A Profiler pane MUST start, stop, reset and save profiling from
  a bar, and list its results as PROFILE does, by opcode, by address, by
  routine, as a call tree or as a flame graph (FR-245).
- **FR-194**: The Registers pane MUST show a Trip cycle count beside the total,
  reset from its context menu or by RCC, the total never reset.
- **FR-195**: The Registers pane MUST show the last branch taken, from and to,
  with Go to.
- **FR-196**: The Stack pane's context menu MUST offer Push byte..., Pop byte
  and Pop word.
- **FR-197**: The code pane's context menu MUST offer Start stopwatch here and
  Stop stopwatch here, timing in cycles whatever the run speed, and Call
  subroutine here, running the routine as JSR does.
- **FR-198**: The video log and the sound log MUST record all the time, and
  the Video and Mockingboard panels MUST show them with Clear and Save;
  recording MUST cost no measurable emulation speed (SC-008). *(Amended
  2026-10-10)*: they MUST follow FR-210 and FR-211, their recorded entries a
  cache over history and their depth that of history, as MUST the trace
  buffer. *(Amended 2026-10-22, owner)*: each log MUST be shown in a pane of
  its own, Video log and Sound log, as the Disk II and input logs are, opened
  from the View menu and from the Video and Mockingboard panels; Clear and
  Save MUST do what VIDEOLOG and SOUNDLOG CLEAR and SAVE do.
- **FR-199**: Copy text from the emulator window MUST render inverse and
  flashing characters as the characters they show, not as other characters.
- **FR-200**: DISASM MUST be reported as not available, as other AppleWin
  commands with no meaning in Casso are: the disassembly view's check boxes
  and the Disassembly tab of Tools > Options set its options (FR-228).
  *(Amended 2026-10-13.)*
- **FR-201**: The PC's row MUST have a glyph for the way its branch goes (up or
  down), while the Branch arrow option is on (FR-228). *(Amended 2026-10-13.)*
- **FR-202**: The PC row's result annotation MUST also have the cycles its
  instruction will take with the current registers: for a branch, taken or
  not taken, and a page crossing where one applies. Other rows have no
  cycles. The cycle count's "(+n)" in the Registers pane is the
  cycles since the stop before. *(Amended 2026-10-13.)*
- **FR-203**: Each key scheme MUST bind keys to open or focus each pane;
  the Visual Studio scheme MUST use Visual Studio's (Ctrl+Alt+D disassembly,
  Ctrl+Alt+B breakpoints, Ctrl+Alt+C call stack, Ctrl+Alt+W then 1-4 watch,
  Ctrl+Alt+M then 1-4 memory, Ctrl+Alt+G registers, and the rest Visual
  Studio has), and every scheme MUST bind Ctrl+` to the console.
- **FR-204**: Every menu item with a key in the active scheme MUST show that
  key, and a change of scheme MUST update them.
- **FR-205**: Dragging a docked pane by its title MUST tear off its whole group
  with all its tabs and move it with the pointer as it goes; any tab MUST be
  draggable, selected or not; a torn-off pane MUST float at the size it had
  docked.
- **FR-206**: Panes MUST be drawn as Visual Studio draws them, as measured from
  the owner's screenshots: the gap and margin around and between panes, the
  tab band across the whole pane, rounded corners, the focus outline round the
  pane and its selected tab, every text in a pane starting at its title's x,
  glyph gutters inset as Visual Studio's; a selected tab and a hovered one MUST
  show their pin and close buttons; a floating window MUST keep Windows'
  standard corners and take the focus outline while it has focus; drop guides
  MUST show the cross only over the pane under the pointer, with the window
  edge guides throughout; tooltips in the emulator and debugger MUST take
  Visual Studio's colors while Casso Explorer's keep File Explorer's.
- **FR-207**: A heat map range set called Default holding the built-in ranges,
  enabled, MUST exist from the first use.
- **FR-208**: The range list MUST be an editable grid, a reusable control: one
  trailing row hinting "Add new range"; a click on any cell edits it in place;
  a row with its required fields complete leaves editing and a new trailing row
  appears; Delete in a row's context menu; rows reordered by dragging a
  gripper. It replaces the + button.
- **FR-209**: These defects from the owner's review MUST be fixed: edit boxes
  draw their corners dim; the range list's columns are sized wrong; Add item to
  watch needs a double click and works only with the Watches pane focused (it
  MUST take one click, focused or not); the Skip unchanged writes tooltip
  shows at once instead of after the usual delay; a new range set's name is
  drawn over the set drop-down; with every range shown, a short range's title
  overlaps its row address labels.

**One source of debug events (User Story 24, owner decisions 2026-10-10)**

- **FR-210**: Recorded history MUST be the single source of every debug event.
  Every view of past machine activity (disk events, input, video and sound
  logs, trace, heat, calls) MUST be computed from it, by replaying the history
  it covers on a machine of its own with that view's probe attached.
- **FR-211**: A view MAY keep the newest events the running machine produces
  as it produces them, but only as a cache of what FR-210's replay would give.
  The cache MUST record from the start of the session, whether or not any pane
  is open; MUST cost no guest time and no more host time than SC-052 allows;
  and MUST be cut back to the machine's position when the user rewinds.
- **FR-212**: Events older than a view's cache MUST be rebuilt on demand as
  the user scrolls back to them, newest first, the neighboring history fetched
  ahead in the background, so that a view reaches as far back as history does.
- **FR-213**: The debugger MUST have a Disk II event log pane showing every
  kind of event the emulator's Disk II debug window shows today (among them
  address marks, sector reads and writes, and head steps), with its columns,
  filtered from their headings per FR-266; live while the machine runs and
  rebuilt from history per FR-210 to FR-212. A quarter-track is shown and
  filtered as text, never as floating point; there is no Quarter-tracks
  option (amended 2026-11-09: the track and sector boxes are retired). A head
  position MUST be written as a track with its quarter-track fraction
  (17.25), never in quarter-track units (amended 2026-10-14).
- **FR-214**: The debugger MUST have an input log pane showing the host's
  input (keys, mouse, game controllers, paddles and joysticks, with the
  per-pair paddle or joystick view) from the input journal, and the guest's
  reads of the keyboard and game port, a read shown only when its value
  differs from the previous read of the same source; live and rebuilt per
  FR-210 to FR-212.
- **FR-215**: Event logs MUST stamp each event with the host clock and the
  machine's cycle count. The first column MUST be Time, in the user's locale
  time format with the milliseconds after the seconds; the second MUST be
  Cycle, hidden by default (amended 2026-10-14).
- **FR-216**: The Disk II diagnostics pane MUST show the last address field
  read (volume, track, sector) and whether the drive is reading or writing.
- **FR-217**: Before FR-213 and FR-214 are built, every feature of the
  emulator's Disk II and Input debug windows MUST be listed from their code,
  tests and spec 006, and each kept, changed or dropped with the owner's
  approval. *(Amended 2026-10-10)*: the two windows, the emulator's code that
  opens and wires them, and their menu items are removed ahead of the panes,
  by the refactor of the emulator's shell on master, so the inventory MUST be
  read from the last commit that holds them; the device feeds they used stay.
- **FR-218**: The debugger MUST be one component the emulator's shell holds
  through a narrow interface, the shell's header including none of the
  debugger's own headers; the shell's input handling MUST be one component held the same
  way. Neither MUST add a call through an interface to any path run per
  instruction or per cycle, and SC-052 MUST hold across the change.
- **FR-219**: The Settings sheet's General page MUST have a setting labeled
  "Automatically save the machine state at exit and resume at startup", on by
  default and saved with the user's other preferences.
- **FR-220**: With the setting on, each machine kind MUST have at most one
  automatic state, a machine state file written when Casso exits and when the
  user switches from that machine to another. Writing it MUST NOT write any
  disk image file, as saving a state does today.
- **FR-221**: With the setting on, Casso MUST start the machine that was
  running at exit by resuming its automatic state when one exists, and
  switching to a machine MUST resume that machine's automatic state when one
  exists, each in place of a cold boot. Resuming MUST be the same as loading a
  machine state: the disks come from the state's own bytes, and history starts
  again at the resumed point.
- **FR-222**: An automatic state that cannot be resumed (different ROM images,
  a newer format, a damaged or cut-short file, a machine that cannot be
  opened) MUST NOT be modified or deleted; a notice with the reason MUST
  appear, and the machine MUST start cold. The next automatic save replaces the file.
- **FR-223**: A launch whose command line mounts a disk or a tape MUST start
  cold with that media and MUST NOT resume the automatic state. When that
  session ends, or the user switches away from that machine, an existing
  automatic state for it MUST be replaced only after a prompt with the
  existing state's saved date and time and its screen thumbnail offers to
  replace it and the user accepts; with no existing automatic state it is
  written with no prompt. A command line with only a machine option MUST resume
  that machine's automatic state.
- **FR-224**: Every machine state file MUST record the date and time it was
  saved and a thumbnail of the emulated screen at that moment. A file saved
  before this change MUST load; a prompt about such a file has its file time
  and no thumbnail.
- **FR-225**: Machine state files MUST default to %LOCALAPPDATA%\Casso\SavedState\.
  The automatic states MUST be saved there, one per machine kind, and the Save
  state and Load state dialogs MUST open in that folder by default. An
  automatic state MUST be replaced only by a complete new file, so after a
  save that fails partway the previous one is intact, and a failed save MUST
  NOT stop Casso from closing.
- **FR-226** (amended 2026-12-06): A machine state file saved by any released
  version of Casso MUST load in every later version, for the same machine kind
  and ROM images. A state file without the cards of FR-420, which no release
  wrote, MUST fail as a format no longer read, and an automatic state without
  them MUST be deleted at the next launch rather than left in place as FR-222 requires. A
  part of the machine whose saved state changes MUST load each earlier
  released form of it, with what the earlier form lacked set to its cold-boot
  value. A state from a newer version of Casso, or saved
  with different ROM images, MUST fail with a message that distinguishes the
  two cases from each other and from a damaged file.

**The debugger's options (owner decisions 2026-10-13)**

- **FR-227**: The debugger's Tools > Options MUST be a dialog with tabs, built
  as Casso's Settings sheet is, with a History tab and a Disassembly tab. The
  History tab has the setting that turns history recording on and off, and
  the memory history may use with the estimate of the history it has room
  for, in minutes below two hours and in hours from two hours on. Once the
  recording covers 30 emulated seconds the estimate uses its own rate;
  before that it runs from the busiest measured program, one that redraws
  the whole hi-res screen, to the idlest, one waiting for a key. The memory
  is a slider from 1 MB to the lowest of 90% of the memory available, the
  memory available less 4 MB, and the memory the busiest measured program
  fills in about 48 hours (11,460 MB), and never less than 1 MB, the
  memory available read as the dialog opens. It moves in 1 MB steps, a tenth
  of its range for Page Up and Page Down, with about ten tick marks. A saved
  value above the slider's maximum puts the slider at its maximum, and the
  saved value changes only when the slider moves. The dialog opens large
  enough for its largest tab, within the work area of the monitor it opens
  on, placed with no part off that monitor or under the taskbar; a tab
  scrolls only when the monitor is too small for it (amended 2026-10-13).
- **FR-228**: The Disassembly tab MUST have a check box for each disassembly
  view option: the disassembly toolbar's Addresses, Code bytes, Source,
  Symbols and Line numbers, each the same setting as its toolbar check box;
  Operand values, the address an operand touches and the value there, in the
  annotation; Pointers, the pointer an indirect mode reads, in the
  annotation; Branch arrow, the PC's branch arrow; and Address colon, a colon
  after each address. Operand values, Pointers and Branch arrow are on by
  default and Address colon is off (amended 2026-10-13). A hidden column is
  removed from the view, not left as blank space, as in Visual Studio. No option packs
  opcode bytes together, as AppleWin's DISASM SPACES does: the bytes would
  misread as one little-endian number. Under the check boxes, a live preview
  draws a short sample program as a disassembly view draws it, with source
  lines, symbols, an indirect load with its pointer and operand value, and
  the PC on a taken branch with its arrow, following every check box as set
  in the dialog (amended 2026-10-13).
- **FR-229**: When the machine stops (a breakpoint, the end of a step, or
  Pause), the keyboard focus MUST be in the console only if the console
  received the last input: a command typed there, or a click in it. A click
  or key anywhere else in the debugger, or another window taking the focus,
  MUST make the stop move the focus from the console to the disassembly view
  with the PC.
- **FR-230**: The Disassembly tab MUST offer a choice of the rows to dim
  while a disassembly view has source rows: Source lines, Disassembly lines,
  or Neither, Disassembly lines by default, saved with the other disassembly
  options and followed by the preview. A view with no source rows MUST dim
  nothing, and the PC's row MUST never be dimmed.
- **FR-231**: A sector MUST be recognized by the nibble patterns on its track,
  not by a DOS version: both 6-and-2 (16-sector) and 5-and-3 (13-sector)
  fields, its size taken from the decoded field. Its events MUST be called
  Sector read and Sector write. The Detail cell MUST have the track, sector,
  volume, size and first bytes; its tooltip MUST have the whole decoded sector
  as a hex dump; the row's context menu MUST have Copy sector bytes. A track
  in a custom format MUST yield motor and head events only.
- **FR-232**: The Disk II log MUST list errors and warnings among its events:
  address field checksum mismatch and data field checksum mismatch as errors;
  a data field cut off before its epilogue, a data field with no address
  field before it, a write to a write-protected disk and a read stall as
  warnings. A Severity column MUST contain Info, Warning or Error, warning rows
  MUST be on a yellowish background and error rows on a reddish one, both
  from the theme, and the log's bar MUST have a Severity filter.
- **FR-233**: The Disk II head stepper MUST be modeled by magnet pull: the head
  moves to the position the energized phases pull it to, so two adjacent
  phases put it on the quarter track between them, and a set with no net
  pull (none, or two opposite phases) does not move it. A head step event
  MUST be reported for each quarter-track move.
- **FR-234**: In both event logs the columns MUST be chosen from the column
  headings' context menu, a check for each column, and Copy MUST be on the
  rows' context menu only. The Disk II log's Event column MUST fit the widest
  label drawn in it, and the log MUST have Track, Sector and Volume columns,
  filled where the event has a value. A log's selection, its anchor and its keyboard row MUST
  be the same rows through each refresh, so Shift+arrow and a drag extend the
  range they began; a right-click on a selected row MUST NOT change the
  selection, and a mouse release with no press in the list MUST select
  nothing.
- **FR-235**: Every hover tip, a control's or a cell's, MUST be placed clear
  of the pointer where it came to rest, as the system's tips are and as
  040-disk-inspector places them, not against the item under it, and a move
  within the same item MUST NOT move it. A timed notice and a color tip
  stacked under an operand tip MUST be placed against their anchor (amended
  2026-10-14).
- **FR-236**: Every list but the device panels' (registers, stack, watches,
  autos, locals, symbols, call stack, breakpoints, trace, heat map ranges, and
  the logs) MUST be monospace, and the device panels' lists and the tips of text
  MUST use the proportional face (amended 2027-01-01 by 067; only the code panes
  were monospace before). A
  memory window's addresses MUST be proportional and its bytes monospace.
  The flags cell on the P register's row MUST be monospace, so its letters
  line up. The disassemblies, the source panes, the console and the tips of code or
  bytes MUST be monospace; the console's text is a grid of fixed-width cells
  with dumps and tables lined up by spaces. A tip with columns separated by
  tabs MUST line them up in either face (amended 2026-10-14).
- **FR-237**: At any stop (a step, a breakpoint, a pause) where the last
  branch, jump or call the CPU took went to the PC, that instruction's arrow
  MUST be drawn to the PC, beside the PC's own arrow, and drawn when the
  PC's own line has no arrow. It MUST be drawn in round dots as wide as the
  line, centered two widths apart, in the same color, unlike the PC's own
  solid arrow. A source line out of view MUST have its arrow run in from
  the view's edge (amended 2026-10-14).
- **FR-238**: A watch's symbol and address MUST be colored as the code pane
  colors them: a symbol in the symbol color, an address in the operand
  color.
- **FR-239**: A press on the heat map MUST focus its pane, so the pane is
  drawn with the focus accent.
- **FR-240**: The MMU panel MUST list each switch once; the switches are not
  one register and MUST NOT be packed into a byte.
- **FR-241**: In every command mode whose commands take symbols, a name in an
  expression MUST be read as a defined symbol first, as AppleWin reads it,
  then as a register, then as a hex number. `@A`, `@X`, `@Y`, `@P`, `@S` and
  `@PC` MUST mean the register in every mode, WinDbg's included. `#` before a
  value MUST mean a hex number with no register or symbol lookup, as in
  AppleWin, and `0n` a decimal number. A BASIC
  variable MUST be read by name only in the Watches pane while the machine is
  stopped in a running Applesoft program and no symbol has the name; a name
  with `$`, `%` or a subscript MUST always be read as a BASIC variable.
- **FR-242**: Loading a symbol file that defines a register's name MUST report
  each such name and that `@` and the name mean the register.
- **FR-243**: While profiling is on, each instruction's cycles MUST be counted
  to the routine running it. A JSR, a BRK or an interrupt starts a routine at
  the address it lands on; the routine ends when the stack pointer rises back
  to its value before the call; code outside any call is Top level. The
  profile MUST have a call tree of routines under their callers with self
  cycles, total cycles and calls; the routines with self, total, calls and
  cycles per call, a routine's total counted once per call chain; and the
  last 600 video frames' cycles by routine. `PROFILE RESET` clears them all.
- **FR-244**: `PROFILE LIST ROUTINES` MUST list the routines and `PROFILE LIST
  TREE` the call tree, indented under their callers; `PROFILE SAVE` MUST
  write both after the opcode and address tables, and the debug channel's
  profile reply MUST have the routines, the tree and the frames.
- **FR-245**: The Profiler pane's view drop-down MUST choose Opcodes,
  Addresses, Routines, Call tree or Flame graph. A timeline of frames MUST
  run across the pane's top, each frame a bar of its cycles stacked by
  routine, with a tip listing the frame's routines. The flame graph MUST draw
  each routine as a bar as wide as its total, under its caller, with a tip
  giving its self, total and calls; a click MUST zoom into a routine and a
  click on Top level zoom out. Activating a routine in any view MUST move the
  disassembly to it.
- **FR-246**: A disassembly view MUST offer Show heat on its bar, off by
  default and saved with its options: a strip with a block per byte of the
  line, filled from a separate color scale for run, read and write, each
  distinct from the others and bright across its range in every theme, by
  what touched the byte most. The tip on a heat cell in the disassembly, the
  source view and the BASIC program pane MUST list the run, read and write
  counts of the line's bytes and the color's meaning, and draw the scale as
  a gradient with an arrow at the cell's level. The column's heading tip
  MUST have the scales' definitions. A source line shown between a
  disassembly's instructions MUST have the heat of the instructions it
  assembled to.
- **FR-247**: While Show heat is on in any disassembly view, the source view
  MUST have the heat strip over the bytes its line assembled to, up to four
  blocks. The BASIC program pane's Heat column MUST color each line, in one
  fill, by how often BASIC began it, from the statements Applesoft's
  statement loop began at its first token, and a compound line by its
  hottest statement. Where a compound line's statements differ in heat,
  each MUST also be tinted in place by the statement's count, its text in an
  ink that reads on the tint in
  place of its syntax colors; the line under the pointer MUST fade to its
  syntax colors and back. Other reads of a line's tokens, such as LIST's or
  a skipped IF's, MUST NOT count. Each tip MUST have the count in plain
  words, and the listing MUST be in the monospace face, as LIST prints.
- **FR-248**: A memory window MUST offer Heat on its bar, which tints each
  byte by its heat. Every heat column MUST follow the heat map's fade or
  cumulative mode and read the CPU's address space, and the heat map MUST
  record while any heat column is shown.
- **FR-249**: Each debug pane MUST be its own controller class behind one
  pane interface that creates and configures its controls, adds itself to
  the dock, applies a snapshot, places its bar, routes a mouse event and a
  key, returns its tip at a point, adds its context menu rows, lists its
  controls, and saves and restores its state. A pane MUST call the window
  only through a pane host interface: run an action, go to an address, the
  theme and the heat palette, the popup host, the scaler and a repaint
  request.
- **FR-250**: The window MUST contain the dock, the menus, the command bar,
  the timeline, the status bar and the list of panes; its mouse, key, tip,
  snapshot and placement code MUST be loops over the panes, with no pane
  referenced by its id.
- **FR-251**: Tooltip coordination, the mouse and key routing for floating
  and slid-out panes, the View menu's rows, and the placing, routing and tips
  of a pane's bar MUST each be a class of their own; one bar helper MUST
  serve every pane's bar.
- **FR-252**: A pane class larger than about 1,500 lines MUST be split
  further, with pure logic out of its controller; the split of each pane is
  settled when its task comes up, from what is in it. The Disk II and input
  event logs MUST share one base class.
- **FR-253**: The debugger's behavior, look and saved settings MUST match the
  build before the refactor: every debugger test MUST pass after each step,
  no test is deleted to make a step pass, tests that read the window's
  internals move to the pane classes, and the moved panes are exercised on
  screen, docked, floating and slid out, after each step.
- **FR-254**: `/bigobj` MUST be removed from `DebuggerWindow.cpp` once the
  last pane has moved.
- **FR-255**: The trace pane's columns MUST be as wide as their content,
  as the other lists' are.
- **FR-256**: A press and drag on a tab that is not the active one in its
  group MUST detach it at once, with no click to activate it first.
- **FR-257**: The breakpoint dialog MUST have only the fields the chosen
  breakpoint type uses, and MUST change them as the type changes.
- **FR-258**: A tab dragged along its own strip MUST move within its group;
  the group MUST stay a tab group during the drag, and the tab MUST detach
  only once the pointer leaves the strip.
- **FR-259**: The watch pane's add row MUST read "Add new watch" and start
  the edit in place on one click, with the same editable list control the
  heat map ranges pane uses.
- **FR-260**: The beam line over the video MUST be drawn brighter, with a
  dark edge, so it is visible over a busy screen.
- **FR-261**: A click on the status bar's history section MUST open
  Options at the History page.
- **FR-262**: The preview in Options > Disassembly MUST align its source
  lines to the disassembly's columns, with the branch arrow never over
  source text; dimmed lines there and in the views MUST be darker, at least
  in the skeuomorphic theme.
- **FR-263**: In the heat map ranges pane, the new set's name editor MUST
  NOT cover the set drop-down; the columns MUST be as wide as their
  content; the buttons MUST read New, Rename and Delete; and a built-in
  range's context menu MUST be one disabled Delete item. The buttons are
  amended by FR-274.
- **FR-264**: The default layout MUST put the heat map and the heat map
  ranges in one tab group.
- **FR-265**: The MMU panel MUST draw its read and write bars vertically
  and wide, with the list of mapped areas to their right; an area tall
  enough MUST have its source or destination's name inside the bar, its
  bounds MUST be labels beside the bars where they do not overlap a
  neighbor's, and a tip MUST have any area's name and bounds. Amended by
  FR-284.
- **FR-266**: The input log's paddle drop-downs MUST have only their chosen
  value. Every event log MUST filter its rows from its columns' headings, as
  File Explorer does: a chevron at the right of a filterable heading opens a
  popup that stays open while choices are checked. A column of a few values
  (Source, Severity, Event, Drive, Volume, Track, Sector, Input, Value, Port,
  Direction) MUST have a check box for each value its events show; a column
  of numbers (Time, Cycle, Address, Since, Frame, Line, the line cycle and
  Length) MUST filter by less than, greater than, equal to or between,
  typed as the column shows them. A column with a filter in force MUST have a
  filter glyph right of its heading, before any sort glyph, and the filters
  MUST be saved with the pane's options. The bars' filters (the Disk II log's
  kinds, drive and severities, its track and sector boxes, and the Source
  cascades) MUST be removed (amended 2026-11-09, T1240 to T1244).
- **FR-267**: The cost of profiling at 1x and at full speed MUST be measured
  and recorded (R-048). Superseded 2026-10-18 by FR-268: the profiler is
  built from history, not left on.
- **FR-268**: The profiler MUST have no on/off switch. Its bar MUST have
  "Show profile:" with a drop-down of periods: Last 10 s, Last 60 s, Last
  5 min and Since history start. Choosing one MUST build the profile by
  replaying history over that period on a scratch machine, in the
  background, with a progress bar in the pane while it builds; neither the
  window nor the machine waits on it. A period longer than history covers
  what history has.
- **FR-269**: While history recording is on, the instruction trace MUST have
  no switch: it is rebuilt from history. The live trace ring MUST run only while
  the trace pane is visible and the machine runs at 1x.
- **FR-270**: A UI action MUST NOT print an equivalent command or its reply
  in the console. A console option, "Show UI actions as commands", off by
  default, on the console's own bar or context menu, MUST bring that echo
  back. The error of a failed UI action MUST appear where it was taken.
- **FR-271**: The watch grid's columns MUST be ID, Watch and Value. An
  automatic row MUST read "Auto" in the ID column and a zero-page pointer
  row ZPn; there MUST be no Automatic or Watches heading. This replaces FR-095's separator.
- **FR-272**: An invalid watch entry MUST NOT be dropped silently: it MUST
  stay in edit with the error shown, and editing an existing watch to
  something invalid MUST be rejected, and the old watch MUST remain.
- **FR-273**: A watch typed in the grid MUST be resolved once, when typed, to
  what it is: a register, its value; a symbol, the memory at its
  address, following the symbol by name if it is rebuilt; `*expr`, the byte
  there; any other expression, its value. Each stop MUST reread the value,
  never the meaning. The console's `W` MUST stay AppleWin's address watch.
- **FR-274**: The heat map ranges bar MUST have a set name picker with no
  label, whose last item is "New set...", and glyph buttons for Rename and
  Delete, with no Edit or Delete row buttons. A range's checkbox MUST be its
  own column, headed "Include".
- **FR-275**: In an editable grid, an edit that ends with a required cell
  empty MUST outline that cell in red, with the error below the grid; Escape MUST
  discard the row.
- **FR-276**: The breakpoints bar MUST have one "New breakpoint..." button in
  place of the New drop-down. The dialog's Type drop-down MUST be grouped:
  Code (Execute, Opcode, BRK, BRK on interrupt); Memory (Read, Write, Read or
  write, Memory value, Reading uninitialized memory); Condition; BASIC
  (line, variable change, error); and Hardware (Disk event, Video line, Beam
  position). There MUST be no function breakpoint, I/O range, or execution
  breakpoint with a data breakpoint as a type of its own.
- **FR-277**: The Address field MUST take an address, a symbol or function
  name, or a range, as first:last or start,length, and its placeholder MUST
  list those forms.
- **FR-278**: The Register type MUST be replaced by Condition, which stops
  whenever an expression in the condition grammar (FR-061) is true, with no
  address.
- **FR-279**: Conditions MUST accept the flags `P.C`, `P.Z`, `P.I`,
  `P.D`, `P.B`, `P.V` and `P.N`, each 0 or 1. The condition field MUST have
  an infotip with examples, flags among them.
- **FR-280**: The disk event breakpoint MUST take its arguments in fields for
  the chosen event (track, sector, include sectors passed over, motor state,
  head track range and bump), with prologue bytes and 13-sector reads in an
  Advanced area, in place of the free Arguments box.
- **FR-281**: The type that breaks on a read of memory never written MUST
  read "Reading uninitialized memory". A new breakpoint's fields MUST start
  empty, except Execute's address, which starts at PC, and each field's
  placeholder MUST be its format, such as 64:6B or VBL for scanlines.
- **FR-282**: "Watch" MUST refer only to the watch window: UI text and docs
  MUST use "data breakpoint" for a breakpoint on a memory access.
- **FR-283**: A drop-down's tooltip MUST hide when its menu opens and MUST
  NOT be shown while the menu is open.
- **FR-284**: In the MMU panel, every run of pages MUST be at least one text
  line tall, the height taken from the larger runs, so every region is
  visible and its label readable. A tip MUST have only the source and the
  range, such as "Aux RAM  $0000-$01FF".
- **FR-285**: A watch of a name no symbol has yet MUST be added, with an ID;
  its Value cell MUST have why it has no value, in the error color and not
  editable, and once symbols that define the name are loaded it MUST read
  as the symbol. Only text that does not parse MUST stay in the edit box,
  with the reason in the add row's Value cell.
- **FR-286**: In the watch grid's add row, an empty name MUST take neither
  Enter nor Tab. Enter on a name MUST add the watch, end the edit and add
  a new add row; Tab MUST add it and move the edit to the new watch's
  value, which starts as the value now.
- **FR-287**: A watch that matched a symbol MUST be in the symbol's case.
- **FR-288**: The breakpoints bar MUST have a New drop-down with the types
  under headings: Execution (Address, Condition, Opcode, BRK, BRK on
  interrupt); Memory (Address, with Read and Write checks; Value; Reading
  uninitialized memory); BASIC (Line, Variable change, Error); and Hardware
  (Disk event, Video line, Beam position). The dialog MUST make only the
  type chosen, with no Type field; an edit of a breakpoint does not change its type.
- **FR-289**: The condition's info tip MUST be after the Condition label,
  and hovering or clicking it MUST open its tip.
- **FR-290**: A press on a toolbar button MUST hide the button's tip.
- **FR-291**: An execution breakpoint at the same address with the same
  condition as one already set MUST be an error whose message has the first one's number.
- **FR-292**: The debugger window's placements MUST be stored under a
  top-level key of the preferences, and placements stored inside "window"
  by earlier builds MUST be read.
- **FR-293**: The breakpoint dialog MUST be sized to the rows its type has,
  and every check MUST run in the dialog before it closes, with the reason
  there and nothing in the console.
- **FR-294**: The New drop-down MUST list Execution's types at its top level
  and Memory, BASIC and Hardware as cascading submenus. BRK, BRK on
  interrupt and Reading uninitialized memory MUST be set from the menu at
  once, with a check while on.
- **FR-295**: The condition's info tip MUST follow the label's text, and MUST
  stay open while the pointer is over the icon or the tip, or while the icon
  has the focus when the keys opened it.
- **FR-296**: Every breakpoint type that is a row of the table MUST take a
  condition.
- **FR-297**: Memory > Address MUST have Read and Write on one line, and a
  value breakpoint MUST take a range.
- **FR-298**: Placeholders MUST be in italics and MUST fit their fields.
- **FR-299**: A disk event's volume MUST be decimal, and its prologue marks
  MUST be labeled fields present only for the events that use them.
- **FR-300**: Reading uninitialized memory, a video line and a beam position
  MUST be rows of the Breakpoints pane, and each MUST stop the machine.
- **FR-301**: Closing the breakpoint dialog MUST activate the debugger window.
- **FR-302**: The BASIC error breakpoint MUST be called "BASIC errors".
- **FR-303**: In the watch grid, selected text MUST stay inside the edit box,
  Up and Down MUST move between rows, and Tab MUST move to the next editable
  cell.
- **FR-304**: The heat map range set's delete question MUST have Delete and
  Cancel buttons with accelerators; Reset counts MUST be a glyph; and a new
  range row MUST be checked only when its edit moves off the row.
- **FR-305**: Heat MUST be drawn as color, not blocks.
- **FR-306**: In the Profiler pane, an opcode with no operand MUST have a
  blank mode; the progress bar MUST be drawn over the pane without moving
  its content; Reset and Save MUST be glyphs; the totals and the span the
  profile covers MUST be a line above the list; and the label MUST read
  "Show:".
- **FR-307**: Escape MUST close an open menu in any pane.
- **FR-308**: After a click on the history timeline, the machine MUST be
  stopped where it moved.
- **FR-309**: The MMU panel MUST label every run, and each soft switch MUST
  have a tip with what it does.
- **FR-310**: The watch grid MUST have no enable check box.
- **FR-311**: A watch MUST read a byte for a `.b` suffix and a word for a
  `.w` suffix, and `$` MUST mark only hex.
- **FR-312**: The Profiler pane MUST build the chosen period's profile when it
  is open, the machine is stopped and that profile has not been built.
- **FR-313**: The profile's progress MUST read "Loading profile... (xx%)".
- **FR-314**: The frame timeline MUST cover the profile's period.
- **FR-315**: A profile of history MUST replay its stretches in parallel and
  MUST reuse the counts of stretches already replayed.
- **FR-316**: Every decimal number of 1,000 or more in the debugger window MUST
  have the locale's thousands separators.
- **FR-317**: The New button's tip MUST read "New breakpoint".
- **FR-318**: Delete all breakpoints MUST be confirmed first, with Delete and
  Cancel.
- **FR-319**: Every Undo and Redo tip MUST state the operation it would undo
  or redo.
- **FR-320**: The breakpoint dialog MUST check a field when the focus moves off
  it.
- **FR-321**: History MUST span a power cycle: keyframes MUST be taken after it
  as before it, and rewinding, reverse execution and seeks by cycle MUST work
  across it, while the CPU's own cycle count is reset by the power cycle.
- **FR-322**: Every reply from the host's sockets to the Uthernet II MUST be
  stored in history at the cycle the emulated machine takes it in: received
  data, a connect or accept completing, an error, and a DNS reply through the
  virtual network.
- **FR-323**: A replay MUST read the stored replies from history and MUST
  send nothing to the real network. History MUST be taken while the Uthernet
  II is in use.
- **FR-324**: When the user resumes from a point in the past, a host
  connection that matches a socket the guest has open there (the same ports
  and peer) MUST stay open. A connection the peer has closed since MUST read
  to the guest as closed by the peer, and a socket whose connection is gone
  MUST read as reset by the remote end. A host connection that doesn't match
  any socket MUST be closed. A connect in progress, a listen and a UDP socket
  MUST start again on the host. What a connection that stays open received
  after the point MUST go to the guest again, ahead of anything new, and the
  same for the bytes a serial port took from its attachment after the point.
  A MACRAW socket's relayed connections MUST return to the point: the data
  sent to the guest after it is sent again from where the guest's stack
  was, and a connection opened after the point is closed. UDP the guest
  received after the point MUST be queued for it again. Loading a state file
  MUST close every host connection.
- **FR-325**: The debugger MUST have a serial log for each serial port: a
  signal graph with one colored line for each of TxD, RxD, RTS, CTS, DTR, DSR,
  DCD and IRQ, each line turned on and off by the user, and under the graph a
  data view with a row per byte: time, port, direction, hex and ASCII.
- **FR-326**: The serial graph MUST draw TxD and RxD at bit level: each byte's
  start, data, parity and stop bits from the byte, the framing in force and
  the baud rate, from the cycle the byte started.
- **FR-327**: A tip at the pointer on the serial graph MUST list the state of
  every line drawn: on or off for a control line, mark or space for a data
  line. In the tip, a line that is on or a byte in progress MUST be in its
  color in the graph, and any other line dimmed. A vertical line at the
  pointer MUST cross every lane. The network graph does the same for its
  sockets.
- **FR-328**: The debugger MUST have a network log: a lane for each W5100
  socket colored by its state (closed, listening, connecting, connected,
  closing) with bars for data in and out, each lane turned on and off by the
  user, and a tip at the pointer with each socket's state and byte counts.
- **FR-329**: Under the network graph a data view MUST list a row per send or
  receive: time, socket, direction, length, hex and ASCII.
- **FR-330**: The serial and network logs MUST be rebuilt from history, as the
  video and sound logs are, so they follow scrubbing. Reads of the 6551 status
  register MUST NOT be logged.
- **FR-331**: The memory map MUST list $C800-$CEFF as the selected card's ROM,
  and as unused (floating bus) when no card's ROM is selected; $CF00-$CFFF
  MUST read as unused (floating bus).
- **FR-332**: The Mockingboard panel MUST include the SSI-263 on a card that has
  one: power down, sounding, the A/R request, the mode, the phoneme with its
  datasheet name and example, duration, rate, inflection, articulation,
  amplitude, filter and formants, and a meter for the chip's output.

- **FR-333**: The sound log MUST have an entry for each write to the
  SSI-263, decoded by register, with a source of its own in the Source column's
  filter.

- **FR-334**: The Mockingboard panel's pane MUST consist of one graphical view
  that fills the pane, scrolls when its content is taller than the pane, and
  reflows into columns by width. Its labels MUST be in sentence case, and its
  colors MUST come from the theme in force.

- **FR-335**: The view MUST have, per AY-3-8910, the chip's 6522 and slot
  address, an IRQ lamp and the noise frequency. Per channel A, B and C it MUST
  have a mute toggle, the note name with cents, the frequency, tone and noise
  indicators, a segmented level meter with the numeric volume and an envelope
  mark, and a live triggered waveform scope. The envelope MUST be drawn as a picture of its level over time, with its R13 value, the ramp time and a marker at the current level.

- **FR-336**: The view MUST have, per 6522, the bus state, the AY write count,
  the last AY register write (for example R9=$05), ORA, ORB, DDRA, DDRB, ACR,
  PCR, IFR, IER, the T1 counter and latch, the T2 counter, the T1 rate in Hz,
  and RUN, FIRED and T1 IRQ lamps.

- **FR-337**: On a card with the speech chip, the view MUST have the phoneme
  playing by name with its example word, a strip of the recent phonemes with
  widths in proportion to their durations, the three formants as a picture on
  a logarithmic frequency axis with the pitch, a level meter, a mute toggle, a
  live waveform scope, power, sounding and request lamps, and the mode,
  duration, rate, articulation, amplitude and filter.

- **FR-338**: A mute MUST change the host's audio only. It MUST NOT be saved
  in machine state or change the machine's behavior, history or replay, and a muted channel's signal MUST remain in its scope.
  On a machine with two Mockingboards a mute MUST apply to its panel's card alone.

- **FR-339**: Capture for the scopes MUST cost one test per sample while the
  panel is closed, and MUST stop without any other action after the panel
  closes.

- **FR-340**: The AY write count, the last AY write and the recent phonemes
  MUST be saved in machine state, so a rewind restores them, and states saved without them MUST load.

- **FR-341**: A tip on each of the view's parts MUST contain the part's meaning,
  and the register and raw value behind it wherever the view doesn't draw
  that value beside the part.

- **FR-342**: At each stop, and never while the machine runs, each loaded
  debug or symbol file MUST be checked against memory: a debug file by the
  mnemonic and length of each instruction line in its source, a Merlin
  listing by the bytes on its lines, and a symbol file without lines by the
  bytes at its labels in RAM ($0200 to $BFFF), taken at the first stop with
  the PC among them. A file matches while at least a quarter of its entries
  do. While a file doesn't match, the disassembly MUST NOT have its labels or
  its source lines, its source documents MUST NOT map lines to addresses,
  steps MUST go by instruction, and each disassembly view and source document
  MUST have a banner with the file's name; all of it MUST return at the first
  stop where the file matches again. Its symbols MUST resolve by name in
  expressions throughout, and equates MUST NOT be checked.

- **FR-343**: While a disassembly view has source rows, each source row MUST
  represent the first instruction its line produced: the row MUST have that
  instruction's breakpoint, the gray breakpoint under the pointer, the PC's
  marker and the PC's, target's and navigated row colors, a press in its
  gutter MUST act on that instruction, and the PC's arrow MUST be dragged
  from and to it. The instruction's row under it MUST NOT have them. The PC's
  branch arrow MUST run from the row representing the PC's instruction to
  the row representing the target. A source line that produced one
  instruction in view and whose opcode is a mnemonic MUST have the
  instruction's operand and result in the operand column, before the line's
  comment, and the instruction's row MUST NOT have them. For a line that
  produced several instructions, such as a macro or a C line, the operands
  MUST be on the instructions' rows, and the PC past its first instruction
  MUST be marked on the instruction's row.

- **FR-344**: `CassoCli mcp` MUST run a Model Context Protocol server over
  standard input and output: JSON-RPC 2.0, one message per line, answering
  `initialize`, `ping`, `tools/list` and `tools/call`, with an input schema for
  each tool. It MUST write nothing but protocol messages to standard output,
  and it MUST connect to Casso only through the debug channel.
- **FR-345**: The server MUST have these tools: `list_instances`; `launch`,
  which starts the `Casso.exe` beside it with its debugger open and an
  optional machine, disks and title, and returns the process id once the
  channel is open; `attach`, which chooses the instance the other tools act
  on; `close`, for an instance this server launched only; `command`, any
  debugger line in a command mode; `run`, `pause`, `resume` and `step` (into, over or
  out, with a count); `registers`; `read_memory` and `write_memory`;
  `disassemble`; `set_breakpoint`, `clear_breakpoint` and `list_breakpoints`;
  `reset` (soft or power); `type_text`; `press_keys`, by key name, Ctrl+Reset
  among them; `insert_disk` and `eject_disk`; `read_screen`; `screenshot`,
  returning a PNG image; and `wait`, a number of seconds.
- **FR-346**: A tool's result MUST contain the reply's text, and its typed
  data as structured content. A command that fails MUST make the result a tool
  error with the reply's label and detail. Each run MUST have a cycle budget
  and a timeout, and a run past its timeout MUST be paused, as
  `CassoCli debug --attach` does.
- **FR-347**: The debugger MUST have these commands in every mode, each doing
  what the menu command of the same purpose does: `RESET [SOFT|POWER]`;
  `PASTE "text"`, typing the text as the clipboard's paste does; `DISK INSERT
  [D1|D2] file` and `DISK EJECT [D1|D2]`; `SCREEN`, the text screen as
  displayed, as a `textScreen` reply; `SCREENSHOT [file]`, the display saved
  as a PNG file, as a `screenshot` reply with its path, width and height; and
  `EXIT`, closing Casso as File > Exit does.
- **FR-348**: `docs/DebuggerForAgents.md` MUST have the steps to add `CassoCli mcp` to
  an MCP client and a table of its tools, and `docs/DebugChannel.md` MUST have
  the `textScreen` and `screenshot` replies.
- **FR-349**: The bytes a loaded debug file maps to a data directive MUST be
  disassembled as data while the file matches memory: text for a string,
  words for a word directive, addresses for an address directive and bytes
  for the rest, each line under its symbol's label. `X` over them, or Clear
  data marking, MUST disassemble them as code until the file loads again.
- **FR-350**: A data directive given no name MUST call its block after the
  symbol at its start where there is one, and a data line's label MUST be
  the symbol at its address before the block's name.
- **FR-351**: A data line MUST be drawn in italics, with a tip over it that has
  why its bytes are data and how to disassemble them as code, and MUST NOT
  have an operand or a result.
- **FR-352**: The data marking commands on a disassembly row's menu MUST act on
  the rows a text drag selected when the row is among them. While the heat
  columns are on, a row whose bytes were read or written and never run MUST
  offer marking the run of such bytes around it as data.
- **FR-353**: While the machine runs, a view following the PC that the user
  scrolled with the wheel, the arrow keys or the scroll bar MUST NOT be moved
  to the PC until five seconds pass with no more scrolling, nor while its row
  menu is open and for five seconds after it closes; it MUST then be moved to
  put the PC in its middle.
- **FR-354**: The tip over the PC's branch arrow MUST be "This branch will be
  taken" or "This branch won't be taken", with "jump" for JMP and "call" for
  JSR; the dotted arrow of the branch the last step took MUST have the tip
  "This branch was taken".
- **FR-355**: The tip over a symbol's name in a source line, in a source
  document or on a source row of the disassembly, MUST have its value, and
  after `<` or `>` the byte that operator takes.
- **FR-356**: A watch's `.s` suffix MUST read the text at its address, to a zero
  byte; a symbol at the start of a text data block MUST read as its text; a
  symbol's Type cell MUST have its address; `&name` MUST evaluate to the
  symbol's address; and the reason an entry can't be watched MUST run across
  the add row.
- **FR-357**: The tip over a symbol table's heading in the User symbols pane
  MUST have the full path of the file loaded into it, and a source document
  MUST have room between the line numbers and the text for the branch arrow.
- **FR-358**: A branch arrow whose PC row or target is out of view MUST be
  drawn to that edge of the view, in a disassembly view and in a source
  document, while any part of it crosses the view.
- **FR-359**: Where the dotted arrow and the PC's arrow are both drawn, each
  MUST be drawn to the PC's row a little to the side of its other end, and the PC's
  MUST be drawn a lane further left when both run the same way from the row.
- **FR-360**: A label in a disassembly view MUST be cut off short of the branch
  arrows' lanes, not drawn under them.
- **FR-361**: The tips over a symbol, a branch arrow and a heat cell in a code
  view or a source document MUST open on the first move over them, without
  the hover delay.
- **FR-362**: A data line's text MUST run on across the operand column, and
  control characters that end a string MUST follow its quotes as bytes,
  `ASC "HI",$00`.
- **FR-363**: A menu whose rows can't be checked MUST NOT have a check gutter.
- **FR-364**: The console line after a debug project loads MUST read "Loaded the
  debug project for symbols-demo.dbg", by the debug file's or binary's file
  name, with "project" a link to the project file and the file name a link to
  the debug file or binary (FR-373).
- **FR-365**: A debug file's project MUST NOT save or load another debug file as
  one of its symbol files.
- **FR-366**: A disassembly view's Label column MUST be fitted to its labels each
  time symbols or a debug file load, in place of a saved or dragged width.
- **FR-367**: The PC's arrow in a code view's glyph margin MUST lie beside a
  breakpoint's dot, not over it.
- **FR-368**: At a stop, the PC's source document MUST NOT be brought in front of
  the pane the step was taken from when the two are tabs of one group,
  unless that pane is a source document.
- **FR-369**: With source rows, a view MUST count as in view only the
  instructions whose rows are in view, both to bring the PC on screen and to
  center it.
- **FR-370**: A theme change MUST recolor the code views, the source documents,
  the heat map and the tabs' PC marks at once, with the marks at least 3:1
  against the tab band.
- **FR-371**: The tips over a disassembly view's heat cells MUST open on the first
  move over them; FR-361 covers this with the other code-view tips.
- **FR-372**: A source document's notice MUST lie inside the pane with a margin on
  every side, and MUST be no taller than its text when it has no button.
- **FR-373**: A file in a console line MUST be a link in the console pane,
  with its full path as its tip, that opens the file's folder with the file
  selected in Casso Explorer, or in File Explorer when the console menu's
  Open links in File Explorer is checked or Casso Explorer does not start; the line MUST NOT write out the full path, while the reply's text
  for the debug channel and batch mode MUST have it. This MUST apply to every
  full path in every console line, from any command or notice, quoted or not:
  each is replaced by its file's name, linked.
- **FR-374**: A tab dragged past the first or the last tab of its row, by more
  than the drag threshold, MUST be dragged off its group, as one dragged up or
  down is.
- **FR-375**: Pinning a pane and unpinning it MUST animate its rectangle between
  its edge button and its tab in the group, or the whole group's rectangle when
  the pane is alone in it, unless the system's animations are off. Unpinning a
  slid-out pane MUST start from the slid-out rectangle. Unpinning MUST put the
  tab back at the index it had in its group, as the group's active tab, with
  the focus and its border on the pane.
- **FR-376**: A line a client runs through the debug channel, such as a step,
  MUST bring the debugger window's panes up to date, as the same line typed in
  the console does.
- **FR-377**: A code view's vertical scroll bar MUST cover the whole address
  space: the top of the puck at the first address in view and its length the
  addresses in view. Its arrows MUST scroll an instruction, its track a view's
  worth, and a drag of the puck MUST center the view on the address under it.
- **FR-378**: A click on the PC's branch arrow MUST go to its target and a
  click on the dotted arrow MUST go to the branch taken by the last step, also
  where their lines overlap; the next click on either
  MUST go back to the PC. In a source document the click MUST scroll that
  document rather than bring the disassembly to the front.
- **FR-379**: A right-click on a symbol in a code view or a source document
  MUST offer Go to definition, first on the menu, which opens the source line
  that defines the symbol when a debug file maps one, and otherwise brings its
  address into view in the disassembly. It MUST NOT be offered for a constant.
- **FR-380**: The Dock to menu MUST open from a pane's tab, its title bar or
  the menu button beside its pin and close buttons, and MUST NOT open from a
  right-click over the pane's content, which opens the content's menu or none.
- **FR-381**: The Load file into memory button MUST draw a two-by-two grid of
  1s and 0s, in the toolbar's colors in every theme.
- **FR-382**: The Symbols pane MUST list AppleWin's spare tables, USER2, SRC
  and SRC2, only once a command has loaded something into one; the User table
  MUST always be listed.
- **FR-383**: At every zoom, every heat map row MUST fit the pane's width, with
  no horizontal scroll bar: the rows reflow as the pane's width changes, and
  only the vertical bar scrolls. A row scrolled partly off the top MUST have no
  label. The zoom slider MUST open when the pointer moves over the zoom
  button, or the floating window's Zoom %, as well as on a click. It MUST close when the focus moves to another pane, and
  when the pointer moves more than 16 DIPs from the zoom button and its
  slider or moves off the map, except while the slider's thumb is being dragged.
- **FR-384**: A floating pane dragged from a monitor at one scale MUST bring up the
  drop targets over a window on a monitor at another scale, in one drag.
- **FR-385**: The View menu MUST list the panes in sections divided by
  separators: the code (disassembly views, source files and the BASIC
  program, call stack, breakpoints, bookmarks, symbol tables), then the machine's state and memory
  (registers, stack, watches, memory windows, data ranges, heat map, heat map
  ranges), then the output (console, trace, profiler, logs), then the device
  panels. Of those, only the panes in several instances, the logs and the
  device panels MUST be submenus, with the BASIC program in the source files'
  submenu.
- **FR-386**: A click on a file's link in the console MUST open a new File
  Explorer window at the file's folder with the file selected, until Casso
  Explorer can bring forward a tab already open on the folder (T1388).
- **FR-387**: A debugger command from the debug channel, MCP included, that
  reads or writes a host file at a UNC or other network path MUST fail, with
  the reason in its reply.
- **FR-388**: A host file path in a command from the debug channel MUST lie,
  once relative parts, `..` and links are resolved, under an allowed folder:
  the folder of a mounted disk image, of a loaded debug or symbol file, the
  Casso work folder (`Documents\Casso`), or a folder given with
  `CassoCli mcp --allow-path <folder>`, which may be given more than once. A
  command at a path outside every allowed folder MUST fail, for reads (such as
  `BLOAD`, a symbol or debug file load, `DISK INSERT`) and writes (such as
  `W`, `BSAVE`, `SCREENSHOT`, a symbol table save) alike.
- **FR-389**: Commands from the debug channel MUST fall into these classes:
  inspecting state and controlling the machine, which are allowed; host file
  access, which FR-387 and FR-388 limit; and running a file of commands, which
  is allowed, with each line of the file limited as a channel line is. Commands
  typed in the console, and those in a script the user ran there, MUST NOT be
  limited by FR-387 to FR-389.
- **FR-390**: A write from the debug channel MUST NOT replace an existing file
  unless the request has the overwrite option set, and MUST NOT write a file with the
  extension `.exe`, `.dll`, `.bat`, `.cmd`, `.ps1`, `.vbs`, `.js`, `.lnk` or
  `.scr`, or into a Startup folder, at all.
- **FR-391**: Every host file read or write a debug channel client makes MUST
  add a console line with the client's name and the file name as a link, with the
  full path in the link's tip, and one that fails a line with the reason, in which
  the file name is the same link.
- **FR-392**: The heat map's fills for run, read, written, self-modifying, read
  before written and value changed MUST each be clearly distinct from the
  others in every theme, by a measured color distance, so that the self-modifying,
  value changed and written fills are never taken for one another.
- **FR-393**: The heat map's color key MUST list only the colors the view and
  options can draw. The All view MUST list run, operand, read, written and
  read before written, and self-modifying only with Blend on; Code MUST list
  run and operand; Data MUST list read, written and read before written;
  Changed MUST list value changed alone. Every view MUST also list the
  symbol tint and the outlines for the PC, the stack pointer, breakpoints
  and read and write data breakpoints. Each heat color's swatch MUST be
  shaded across from its faintest shade, which the least touched cell is
  drawn in, to its full color, which the busiest is drawn in, as long as the
  scales in the heat column heading's tip. Every color key with such a scale
  MUST draw it that long.
- **FR-394**: The tip over a heat map cell MUST start with a small square in
  the cell's color beside the meaning of that color, as the color key words it
  ("Value changed", "Written", "Untouched"), ahead of the cell's address and
  counts. Below them, as a code view's heat tip does (FR-246), it MUST draw
  the cell's scale from its faintest shade to its full color with a mark at
  the cell's level; an untouched cell and a Blend mix have no scale.
- **FR-395**: A pane docked back from a floating window, from its Dock menu or
  its window's pin, MUST return to the tab index it had in its group, clamped to
  the group's size when the group has shrunk, and MUST be the group's active
  tab. The index MUST be saved with the layout, and a layout saved without it
  MUST load and dock the pane last. The history timeline's large preview
  MUST be framed by a one-pixel line in the tooltip border color.
- **FR-396**: A file MUST be read as a symbol file only when one line form
  fits at least nine in ten of its lines that aren't blank or comments, with
  each name a symbol's name (letters, digits and `_ . @ ?`, or a Merlin
  local's `:` or variable's `]` first, with a letter in it). A file of
  anything else, such as a BASIC listing or prose, MUST NOT load symbols.
- **FR-397**: A file dropped on the debugger or opened from its File menu
  whose lines each start with a rising line number, with Applesoft statements
  among them, MUST load as a BASIC program whatever its extension, such as a
  listing saved as .bas.txt.
- **FR-398**: Two debug projects that each load what opens the other MUST NOT
  switch back and forth. A project switched away from MUST be saved with the symbol
  files it had before the switch. After four switches within two seconds,
  switching MUST pause on the current project, with one console line added
  for the reason, until the debug file, binary or machine changes to a project
  outside them.
- **FR-399**: BASICCLEAR MUST clear the Applesoft program in memory as NEW
  does: an empty program at TXTTAB, and the variables, arrays and strings
  empty after it, with string space from the top of memory down. The BASIC
  pane's toolbar and menu and the File menu MUST offer it as Clear BASIC
  program, confirmed first unless the program is empty. BASIC breakpoints
  MUST NOT be removed, so the same program loaded again has them.
- **FR-400**: In the CPU's bank the heat map MUST be cut into sections, each
  starting a row in a rounded box with its label on the top edge: the built-in
  RAM ranges and the RAM between them, the I/O, each slot's I/O and ROM page
  labeled by its card or as empty, the expansion ROM, and each part of the
  system ROM by its name. Banking MUST change a section's label and color, not
  the layout. On a //c the slot ranges MUST be labeled as its built-in ports.
- **FR-401**: A heat map cell with a symbol MUST have its name above its value,
  and I/O MUST be read without side effects. The tip's first line MUST be the
  cell's contents; the tip MUST be framed and labeled with the cell's range,
  with equal margins, and PC and SP MUST be a tag on its first line. Its text
  and lines MUST have at least WCAG's contrast (4.5:1 and 3:1).
- **FR-402**: A memory window MUST label a slot's outlines by its card, and
  outline and label each part of the system ROM apart.
- **FR-403**: The heat map's tip MUST appear as soon as the pointer is on a
  cell, with placeholders for the last writer and reader that are filled in
  when the machine's lookup arrives.
- **FR-404**: In a range set, each range MUST be drawn as a boxed section
  labeled with its title and span.
- **FR-405**: All to new window on a group of several tabs MUST float the whole
  group in one window, keeping its selected tab.
- **FR-406**: Each window MUST draw its text in its theme's typography; the
  debugger following the emulator's theme draws in the emulator's.
- **FR-407**: The disk in drive 1 once a machine is built and its disks are
  mounted MUST be its boot disk for the debug project's scope.
- **FR-408**: A breakpoint MUST be able to log, as Visual Studio's actions do:
  at each hit it writes a message to the console, with each `{expression}` in
  the message evaluated at the hit, and it either stops or runs on. `BPLOG #
  [GO] "text"` sets the message, GO making the hit run on, and `BPLOG # CLEAR`
  removes it. The message and whether a hit stops MUST be saved in the debug
  project, and the Breakpoints pane's When hit column MUST list the message.
- **FR-409**: A breakpoint MUST be in at most one group, which has a name. A
  group's name MUST match without regard to case and MUST be displayed as
  first typed.
- **FR-410**: While any group exists, the Breakpoints pane MUST list the
  ungrouped breakpoints first with no heading, then each group's breakpoints
  under a heading with the group's name and its number of breakpoints. A
  heading MUST collapse and expand its rows. With no group, the pane MUST list
  the breakpoints with no headings.
- **FR-411**: A breakpoint row's context menu MUST have Add to breakpoint
  group, a submenu of the existing groups, New group..., and Remove from group
  when any selected breakpoint is in a group; each MUST act on every selected
  breakpoint.
- **FR-412**: A group heading's context menu MUST have Enable all, Disable all,
  Rename group..., Ungroup, after which the breakpoints are in place with no
  group, and Delete group and its breakpoints, which MUST be confirmed first.
- **FR-413**: The console MUST have BPGROUP: `BPGROUP` lists each group and its
  breakpoint ids; `BPGROUP name id[,id...]` puts breakpoints in a group,
  creating it; `BPGROUP ! id[,id...]` takes them out of their groups; `BPGROUP
  ENABLE name`, `BPGROUP DISABLE name`, `BPGROUP RENAME old new`, `BPGROUP
  UNGROUP name` and `BPGROUP DELETE name` act on a group. An unknown group or id
  MUST be an error whose text has the name or id.
- **FR-414**: Each group action taken in the Breakpoints pane MUST be one step
  on the pane's undo list, as its other actions are.
- **FR-415**: A breakpoint's group MUST be saved and restored by the debug
  project, and a breakpoint MUST be in the same group after BPEDIT. A project
  with no groups MUST load. BPSAVE's file is AppleWin's script and has no
  groups.
- **FR-416**: A group MUST cease to exist once it has no breakpoints.
- **FR-417**: A debug project MUST NOT save or restore the window's layout:
  the panes' places and sizes, the closed panes, the focused pane, where the
  command bar and the timeline are docked, and the open views. Switching
  projects, by loading or unloading a debug file or loading a saved state,
  MUST NOT change them. A project saved with them MUST load, without them.
- **FR-418**: A disassembly MUST start a row at the target of each relative
  branch, JMP and JSR the machine has executed, where a decode from the row
  before would run over that address, except in the instruction at the PC.
  An instruction the machine has not executed, an indirect jump and a target
  in the I/O page MUST NOT add a row.
- **FR-419**: The infobar over a source found in a folder other than the
  debug file's MUST have Browse..., to pick another copy, unless the copy's
  hash is the one in the debug file; then it MUST have, in place of
  Browse..., that the copy's contents are the ones the program was built from.

**The cards in a machine state (owner decisions 2026-12-06)**

- **FR-420**: Every machine state file MUST record the machine's cards: each
  slot's card, whether it is turned on, its switches and the drives and
  devices on its ports, and the machine's ports. Loading MUST compare them
  with the running machine's cards before any part of the machine changes.
- **FR-421**: Opening a state file or resuming the automatic state whose cards
  differ from the machine's MUST rebuild the machine with the saved cards and
  then load the state, with no dialog first. The machine's cards in settings
  MUST NOT change. A state whose cards can't be built (a card or ROM this Casso
  doesn't have) MUST fail with a message that includes the card's name, and the machine
  MUST NOT change. If the saved cards can't be built, the machine MUST start
  fresh with the cards in settings and an infobar MUST give the reason: "The
  saved history for the Apple //e couldn't be loaded because the cards it was
  saved with can't be built." followed by the loader's reason.
- **FR-422**: (Replaced 2026-12-08 by FR-421 and FR-424: no dialog offers a choice of
  cards to resume with.)
- **FR-423**: When an update changes a stock machine's cards, the new stock
  cards MUST be merged with the user's cards for that machine, slot by slot
  and port by port, against the stock cards the user's changes were made
  from. A slot or port that only one side changed takes that change. A slot
  or port that both changed differently is a conflict: a dialog MUST appear at
  the first launch after the update, listing each conflict with the user's
  card beside the new stock card, and the user picks one for each. Closing the
  dialog MUST be the same as picking the user's card for each. The merged cards MUST be saved to settings,
  and a merge with no conflicts MUST NOT show a dialog.
- **FR-424**: A power cycle (the Power button or Ctrl+Alt+P) MUST discard the
  history with no question, delete the automatic state, and start fresh with
  the cards in settings. The toolbar's Power button MUST power-cycle the machine
  on Ctrl+click only, and its tip is "Power-cycle the Apple //e (Ctrl+click)". A
  switch to another machine type MUST have no question either. Quitting Casso
  MUST NOT power-cycle the machine, and saves its state. (Replaced 2026-12-24:
  until `e52d1f565`, a warning titled "Casso Wayback Machine" came first.)
- **FR-425**: The toolbar MUST have a Reboot button that cold-starts the
  software on every model without a power cycle: memory, the running cards
  and the inserted disks are kept. Ctrl+Alt+R and Ctrl+Alt+Break MUST do the
  same. A //e or //c MUST do what Ctrl+Open Apple+Reset does, whichever Alt keys
  are down: the right Alt key is Closed Apple, which would start the self-test
  instead. Ctrl+Alt+F12 MUST reset with the Apple keys that are down, so
  Ctrl+right Alt+F12 starts the //e's self-test. A ][+ MUST make the power-up
  byte at $03F4 fail the Autostart ROM's warm-start check and then reset, so
  the ROM boots. A ][
  MUST reset and then start the startup disk controller's ROM at $Cn00. It
  MUST NOT apply the cards in settings, MUST NOT show a warning, and MUST be
  journaled as a reset, so a replay of history reboots the same way.
- **FR-426**: While the machine is on, a card or slot edit in settings MUST apply
  at once when the user picks OK, rebuilding and power-cycling the machine, with
  no question. OK MUST read "OK (power cycle)", or "OK (switch machine)" when the
  machine type changes. With both, the switch machine wording applies. (Changed
  2026-12-24: a warning came first.)
- **FR-428**: Load State, the Super Serial Card notice's Restart, and plugging in,
  unplugging or swapping a disk-port drive MUST discard the history with no
  question. (Replaced 2026-12-24: the FR-424 warning came before each.)
  A hard disk image change is a media change, not a power cycle: it MUST
  reboot the machine as Reboot does (FR-425), after the confirmation "Change
  hard disk image" with the line "Changing the image in <drive> to <file>
  reboots the Apple //e.", Reboot (the default) and Cancel.
  The change MUST be part of history, as a floppy insert is: seeking back
  before it MUST put the earlier image back in the drive, from memory even
  if its file is gone, and seeking forward across it MUST put the new image
  in and reboot at the same point.
- **FR-427**: While the machine runs on saved cards that differ from those in
  settings, the Machine page MUST show the cards in settings and the notice
  "The Apple //e is running with the slot configuration from its
  history. Changes take effect when it's power-cycled." Each slot or port that
  differs MUST have a row with its running card ("Slot 4: Empty") followed by
  an info icon. The icon's tip MUST give the card in the saved history and
  the one the next power cycle builds: "This slot is empty in the saved
  history that loaded with this machine. When the Apple //e is power-cycled,
  this slot will contain Mockingboard A (sound)." A slot that holds a card
  reads "This slot contains ...", one empty in settings ends "this slot will
  be empty.", and a port reads "Nothing is attached to this port" or "...
  is attached to this port". The notice, rows and icons MUST disappear once
  the machine runs on the cards in settings.

- **FR-429**: The debugger window MUST have a general walkthrough, built on
  the shared walkthrough (spec 053, FR-001 to FR-008), with a step for each of
  these areas, in this order: the toolbar's run, step and reverse buttons;
  the Wayback Machine strip, with going back in time and what starts a new
  history; the disassembly; the inputs and results beside the instruction at
  the PC, outlined; the branch arrows, with a picture of a branch taken, one
  not taken, and the dotted arrow from a branch just taken, and the arrows
  at the PC outlined where it has any; source debugging, beside
  the File menu, open;
  the console and its dialects; the registers; the breakpoints; the
  watches, autos and locals; memory, with its changed bytes and heat tint;
  and the call stack.
- **FR-430**: After the area steps, the general walkthrough MUST have a step
  on docking (dragging a tab to dock or float a pane, and View > Reset window
  layout), then the heat map's steps, a step on the profiler, a step on the
  device panels beside View > Device panels, open, a step on the logs beside
  View > Logs, open, and last a step beside Help > Walkthroughs, open, on
  the walkthroughs it lists. The profiler step opens
  the profiler pane when it is closed, and closes it again on the next or
  previous step and when the walkthrough closes. A menu opened by a step
  closes on the next step, the previous one, or the walkthrough closing.
  The heat map's steps are: the heat map; its labeled memory regions,
  pointing at the first region in view; the Bank drop-down; the range set
  drop-down, with its list open; two steps that demonstrate its zoom on the stretch of
  memory, a view's worth at the second step's zoom, with the most bytes that
  ran, at the middle of its heat (the PC on a cold map): the first animates
  the map partway in, where each byte has its value, and the second to the
  largest zoom, no larger than one step short of all the way in, at which
  each instruction has its mnemonic and a data byte has no room for its
  bits, so more of the map fits. That zoom is worked out from the pane's
  width and the display scale by the rule the map draws a cell's lines by;
  where the display scale draws mnemonics only past that limit, the second
  step stops at the smallest zoom that draws them. A last step opens a
  byte's tip and its menu together beside a data byte, the one read and
  written most outside the I/O page (else the one written most, else the
  busiest code), zoomed in as far, once
  the machine has looked up its last reader and writer, with the outline
  around the byte, the tip and the menu. Its text covers the tip and the
  menu's last reader and writer and its rewind to the last read or write.
  The tip and menu close on the next or previous step and when the
  walkthrough closes. A menu, list, or tip a step opens is for display only:
  the pointer passes through it, and only the next step, the previous one,
  or the walkthrough closing closes it. The outline around a part of a pane,
  a list, or a menu clears it by a few pixels. The map is fitted to its
  pane again on a step without a demonstration and when the walkthrough
  closes. On the range set step, the map shows a set of ranges (the Default
  set, or else the first set) when it shows all memory, and the map shows
  all memory again on the next or previous step and when the walkthrough
  closes; the list closes then too. The heat map topic has the same seven
  steps. A step the general
  walkthrough shares with a topic (going back in time, the heat map, the
  logs and device panels) is marked as that topic's, so the general
  walkthrough closed by any means but Show later marks those topics seen
  too. The source debugging and profiler steps aren't, since those topics
  are full tours of their panes.
- **FR-431**: The general walkthrough MUST open the first time the machine is
  paused while the debugger window is open in a profile, after the window is
  drawn. It MUST NOT open by itself while the machine runs. Once it has opened
  and closed, at any step and by any means but Show later (FR-438), it MUST
  NOT open by itself again in that profile.
- **FR-432**: A step whose pane is a background tab MUST bring that tab to
  the front while the step is current. A step whose pane is closed or floating
  MUST place its card at the center of the dimmed window, with no outline.
  When the walkthrough closes, the tabs in front MUST be the ones in front
  before it opened.
- **FR-433**: The debugger MUST have these topics, each a separate
  walkthrough that opens by itself the first time its trigger happens:
  - **Going back in time**: stepping and running backward, the Wayback
    Machine strip and seeking, and what history contains. Trigger: the
    machine first behind live, after a reverse step, a reverse run or a seek.
  - **Debugging assembly**: loading symbols or a debug file beside the open
    File menu, the source in its tab, stepping by line or by instruction,
    line breakpoints and heat, and source in the disassembly. Trigger: the
    first debug file loaded with source files and no C debug info.
  - **Debugging C**: loading an llvm-mos ELF file, stepping by C statement,
    the Locals and Autos panes, C expressions in watches and conditions, the
    call stack in C, and the imaginary registers and soft stack. Trigger:
    the first debug file loaded with C debug info.
  - **Debugging BASIC**: the BASIC program pane, stepping by statement and
    by line, BASIC breakpoints, BASIC variables, and the GOSUBs and FOR
    loops on the call stack. Trigger: the BASIC program pane first opened or
    clicked.
  - **The heat map**: the Apple's 64 KB memory space by reads, writes and
    execution, the sections past main RAM, the banks, the ranges, the zoom,
    and a byte's tip and menu. Trigger: the heat map pane first opened or clicked.
  - **Logs and device panels**: the device panels beside View > Device
    panels, open, and the disk, input, video, sound, serial and network logs
    beside View > Logs, open. Trigger: the first log or device panel
    opened.
  - **The profiler**: a tour of the pane, which it opens when closed and
    closes again at the end: what it counts, the Show period, the timeline
    of frames, the views and sorting, and the flame graph, which the last
    step shows and the view from before replaces when the step ends.
    Trigger: the profiler pane first opened or clicked.

  A click in a pane open from the start counts as that pane's trigger, as
  opening it does.
- **FR-434**: The debugger window MUST have a Help menu with a Walkthroughs
  item that lists the general walkthrough, labeled "Intro to the debugger",
  a separator, and every topic. Choosing one MUST open it at its first step,
  whether or not it was seen. A walkthrough MUST open only while the machine
  is paused: choosing one while the machine runs MUST pause it, and the
  walkthrough MUST open at the pause.
- **FR-435**: A topic MUST NOT open by itself while the machine runs, while
  another walkthrough is open, while a modal dialog is open, or before the
  general walkthrough has opened once. A trigger that happens while the
  machine runs or another walkthrough is open MUST NOT count, so no topic
  opens later at a pause with nothing to prompt it. A topic triggered before
  the general walkthrough has opened MUST open when it closes, if the
  debugger window is open. A topic that has opened and closed, at any step and by any
  means but Show later (FR-438), MUST NOT open by itself again in that
  profile.
- **FR-436**: The debugger's Options dialog MUST have a "Show walkthroughs
  automatically" setting, on by default, and a command that marks every topic
  as not seen. With the setting off, no topic opens by itself; the general
  walkthrough's first opening (FR-431) doesn't depend on it. Which
  walkthroughs were seen and the setting MUST be saved in the profile, and a
  topic added in a later release MUST start as not seen.
- **FR-437**: When the general walkthrough opens by itself, a welcome card
  with the debugger's icon MUST come ahead of its first step, as Casso
  Explorer's does (spec 053), with Take the tour and No thanks in place of
  Next and Close. Take the tour MUST go on to the first step. No thanks MUST
  close the walkthrough, mark the general walkthrough as seen, and turn
  "Show walkthroughs automatically" off. The card's text MUST include where to take
  the tour later: Help > Walkthroughs. Opened from the Help menu, the general
  walkthrough MUST have no welcome card.
- **FR-438**: Every walkthrough's cards, the welcome card among them, MUST
  have a Show later button. Show later MUST close the walkthrough without
  marking it as seen, so it opens by itself again the next time the machine is
  paused in a later debugger window (the general walkthrough) or its trigger happens in a later debugger
  window (a topic). It MUST NOT open by itself again in the same debugger
  window. Beside Show later, the Close button MUST read "Don't show again",
  since it marks the walkthrough seen.

- **FR-439**: `HISTORY SAVE` MUST accept, besides a cycle range and `LAST`:
  `HITS [n]`, the instructions between the last two hits of breakpoint n (the
  last breakpoint hit when n is left out); `FRAMES n`, the last n video frames;
  `COUNT n`, the last n instructions; and `MARKS`, the instructions between the
  start and end marks. `HISTORY MARK START [cycle]`, `HISTORY MARK END [cycle]`
  and `HISTORY MARK CLEAR` MUST set and clear the marks, at the given cycle or
  the Trace pane's current row.
- **FR-440**: File > "Save trace..." and the Trace pane's save MUST offer the
  choices of FR-439 (since the last stop, between breakpoint hits, last N
  frames, last N instructions, between the marks, and the newest entries),
  with "Since last stop" chosen while the machine is stopped, and MUST run the
  matching `HISTORY SAVE` command. The Trace pane's row menu MUST have "Trace
  start here" and "Trace end here".
- **FR-441**: `HISTORY SAVE` MUST accept `CYCLES OFF`, which omits the
  cycle column, and `CYCLES FROM0`, which counts cycles from the first line
  saved, so two runs' saves can be compared with a text diff. The save dialog
  MUST offer the same choice.
- **FR-442**: `HISTORY SAVE` MUST accept `IF expression`, which saves only the
  instructions for which the expression, evaluated as a breakpoint condition is
  against the registers before the instruction, is true; and `COLLAPSE`, which
  writes a loop that repeats the same instructions once, with a line giving the
  number of times it repeated.
- **FR-443**: The Trace switch on the command bar and in the menu MUST be
  unavailable while history recording is on, as in the reference, and its
  tooltip MUST read that history is recording the trace.
- **FR-444**: The debugger MUST offer a stop option, off by default, that
  stops the machine before it runs an unstable undocumented opcode on an NMOS
  6502: `ANE` ($8B), `LXA` ($AB), `SHA` ($93, $9F), `SHX` ($9E), `SHY` ($9C)
  or `TAS` ($9B). The stop's reason MUST contain the opcode's mnemonic and
  address. The option MUST be unavailable on a 65C02 machine, and MUST be
  saved with the debug project as the other stop options are. The stable
  undocumented opcodes MUST NOT stop.

**Whole disk images in a machine state (owner decisions 2026-12-22)**

- **FR-445**: A machine state file MUST contain the whole image of each hard
  disk and 3.5-inch disk, WOZ disks included, and MUST load when their files
  are missing. The state's disk MUST NOT overwrite a file that another program
  changed.
- **FR-446**: After the user loads a state, and after an automatic resume, a
  disk of any type whose file changed since the save MUST have a prompt that
  offers the changed file or the state's disk. The state's disk MUST be in the
  drive until the user answers. Using a hard disk's changed file MUST restart
  the machine. Nothing else about a changed file restarts it.
- **FR-447**: A save of the machine's state that takes more than 0.5 seconds
  MUST have a progress dialog, at exit too. Hiding the dialog MUST NOT stop the
  save. A save MUST NOT pack an image again that hasn't changed.
- **FR-448**: While the machine runs, a hard disk or 3.5-inch disk whose file
  another program changes MUST have the prompt a 5.25-inch disk has. Guest
  writes that aren't in the file MUST go to a new file, or stay in memory with
  an infobar when no file can be written. The changed file MUST NOT be written.
  A hard disk's file MUST be read whole when it is attached, as a 3.5-inch
  disk's is, so the disk that stays in the drive has none of the changed file's
  blocks. When part of the file can't be read, the prompt MUST have that risk.
- **FR-450**: A hard disk or 3.5-inch disk that is only in memory, since its
  file changed or didn't open, MUST be saved to a new file beside it before it
  leaves its drive: on eject, when another disk replaces it, when a state is
  loaded, and on a machine switch, a rebuild or exit. An automatic state with
  the disk MUST NOT replace that file, and MUST be saved after it, so it has the
  new file. When the user picks the changed file, the disk MUST be saved first
  if the guest wrote to it since it was on a file. When the disk can't be saved,
  it MUST stay in the drive, with an error. (Changed 2026-12-26: an exit or
  switch that saved an automatic state wrote no file.)
- **FR-450a**: When a disk of any kind needs a new file and none can be written
  in its folder, the new file MUST go to the `Saved Disks` folder in Casso's
  data folder, and the message about it MUST have that folder. This doesn't
  apply to a file the user picked.
- **FR-451**: Picking the changed file of a hard disk restarts the machine, and
  MUST NOT read the file of any other disk again. A reset, a restart and a power
  cycle MUST NOT replace a 5.25-inch disk whose prompt is on screen. No disk or
  state MUST replace a 5.25-inch disk whose writes couldn't be saved.
- **FR-452**: When a disk can't be saved to its file or a new one, a machine
  switch or a rebuild MUST NOT go ahead unless an automatic state with the disk
  was saved, and a notice MUST have the disk's file name. At exit, with a saved
  state or without, the user MUST be offered a file dialog for each such disk,
  again after a picked file fails, until it is saved or the dialog is canceled.
- **FR-453**: When a write to a hard disk's or 3.5-inch disk's file fails and
  the file hasn't changed, the write MUST be tried again a second later. A
  second failure MUST have one notice, with no other until a write to the disk
  succeeds. An eject that leaves the disk in the drive, since its changes
  couldn't be saved, MUST have a notice, whether the user or the guest ejected
  it.
- **FR-454**: Each disk that is only in memory since its file didn't open MUST
  have an infobar with "Save as...". The next disk's infobar MUST appear after
  the user saves the first disk or closes its infobar. When the file dialog is
  canceled or the save fails, the disk's infobar MUST appear again.
- **FR-455**: A machine switch or a rebuild that stops before the running
  machine is gone MUST NOT change a setting. The color mode, the external
  drive, the mouse and the cassette recorder change after the last check that
  can stop it.
- **FR-456**: The buttons and the close box of every infobar MUST work from the
  keyboard: Tab and Shift+Tab stop on each one, Left and Right move between them,
  Enter and Space press the focused one, and Esc closes an infobar that has a
  close box. The focused one MUST have a focus ring in every theme. An infobar
  MUST NOT close by itself while one of its buttons has the focus.
- **FR-457**: `EXIT` and the MCP `close` tool MUST take a choice for a disk whose
  changes can't be saved to its file: copy (the default for a client of the debug
  channel) saves it to a new file that the reply lists, discard closes and lists
  each disk that lost changes, and fail returns an error with Casso open and no
  new file. Copy MUST return the same error when the new file can't be written.
  No dialog about a disk may open for any of them, and an inspector with unsaved
  edits MUST return an error with Casso open.
- **FR-458**: A disk inserted, ejected, reset or loaded with a state for a client
  of the debug channel MUST open no dialog. Its errors MUST be infobars. A
  5.25-inch disk that can't be saved MUST stay in its drive after an eject, and
  a disk whose file changed since the state was saved MUST get the answer that
  doesn't write to that file. When that answer fails, an infobar MUST have the
  error, and the disk MUST stay in its drive.
- **FR-449**: A disk image file that is missing, locked or write-protected MUST
  NOT fail the load of a state. A disk image in the state file that is damaged,
  or doesn't fit its drive, MUST be reported as a damaged state file, with
  nothing loaded.
- **FR-459**: Loading a state while the machine is behind live MUST drop the
  later history only after the state's checks pass. A state file that can't be
  read or loaded MUST NOT change the history or the position in it.
- **FR-460**: A state load MUST be checked before the history is dropped, a disk
  is saved or another machine is opened. The checks MUST include the ROM images,
  each disk image and each device's state, for the running machine and for
  another one. Then every disk in the drives MUST be saved, and the load MUST be
  declined when one can't be, with the history and the machine as they were.
- **FR-461**: A temporary machine MUST NOT attach a hard disk, SmartPort or
  3.5-inch image from the saved machine it is a copy of. The only one it
  attaches at launch is the image given to the launch.
- **FR-462**: A rebuild of a temporary machine MUST build the temporary machine
  again, with each card the user changed in settings, and MUST NOT open the
  saved machine or write its settings. When another machine is opened after it,
  the settings of every machine but that one MUST be what they were before the
  temporary machine started. A power cycle of a temporary machine MUST NOT
  rebuild it because its cards differ from settings.
- **FR-463**: A save of the disks behind live MUST NOT put a disk's earlier
  content over a later write. A state load, a debugger client's close, closing
  Casso, a switch to another machine and a power cycle that discards history
  MUST save the disks as they are at the live end of history, also after a yes
  to the question about discarding the later history. No other flush
  behind live, as when a drive's motor stops or a hard disk command ends, MUST
  write a disk's file or a new file. This is for hard disk, SmartPort and
  3.5-inch disks as for 5.25-inch ones. When the machine runs on from a point
  in history, the next flush MUST write the disks as they were there, and MUST
  NOT write the file of a disk that wasn't in a drive there. Closing
  Casso and switching machines MUST save the machine's automatic state from
  there too. Before the machine goes back in history, each disk's unsaved
  writes MUST go to its file.
- **FR-464**: A state saved in the middle of a disk transfer MUST load: a SCSI
  command of up to 65,535 blocks, a ProFile transfer or reset at any point, and
  a Disk II write to a flux track that has run for any number of turns.
- **FR-465**: A machine built to draw or replay history MUST NOT attach a disk
  image file, so the running machine can attach it.
- **FR-466**: Going back to before an image was attached to an empty hard disk
  drive MUST empty the drive, and going forward again MUST put the image back
  with its writes. A machine that runs on from before the attach MUST release
  the image file.
- **FR-467**: A state MUST be reported as damaged when a hard disk transfer in
  it isn't the length its command moves, or a written 3.5-inch track in it is
  empty.
- **FR-468**: A notice about a disk that was saved to a new file MUST have the
  cause. It MUST be about another program only when the disk's file changed.
  When the file hadn't changed and couldn't be written, the notice MUST have that
  cause, the new file's name, and that it is in the same folder.
- **FR-469**: A state loaded on a temporary machine MUST have its hard disk,
  SmartPort and 3.5-inch disks in the drives, only in memory. Their files MUST
  NOT be opened, reserved or written, unless a drive was on the file before the
  load, as with the image given to the launch. The machine MUST be temporary
  after the load, for a state of another machine too. A disk the guest wrote to
  after the load MUST be saved to a new file on eject, on replacement and at
  exit, as in FR-450, and `unsaved_disks` applies to it. A disk with no such
  write MUST NOT be saved, since the state file has its contents.
- **FR-470**: A global preference changed only while a temporary machine ran MUST
  NOT be written to the user's preferences file, not after a switch to a saved
  machine either. One changed after the switch MUST be written, with the last
  selected machine. A recent disk or a window position from the temporary part
  MUST NOT be written with a later one.
- **FR-471**: When the history can't be replayed up to live, no disk's file MUST
  be written with older contents than it has, for every kind of disk. A state
  load MUST be declined, with the machine where it was and its history all
  there. A machine switch, a power cycle that discards history, closing Casso
  and `EXIT` MUST go ahead, and `EXIT` with the choice fail MUST return an error
  with Casso open. A disk that differs from its file MUST be saved to a new file
  beside it before the switch or the close, with a notice about both files, and
  `EXIT` with the choice discard MUST list it as not saved.
- **FR-472**: When a replay doesn't match its history and the machine becomes
  live at the last point that did, a hard disk or 3.5-inch disk that differs
  from its file MUST stay in memory with an infobar, as in FR-454, and be saved
  as in FR-450. A 5.25-inch disk that differs MUST go to a new file beside it,
  with an infobar. The earlier file MUST NOT be written. A disk that has its
  file's contents MUST stay on the file. A disk with later writes that were in
  no file MUST be reported in a notice. Go live MUST work when a point in
  history can't be loaded: the machine becomes live at the last point that can,
  under the same rules.
- **FR-473**: The debugger window's console MUST print one line for each stop
  that isn't a step, a run to an address or a budget stop, whatever set the
  breakpoint: a console command, the window or a debug channel client. The
  status bar MUST have the same text. The line MUST have the breakpoint's
  number, its name in quotes when it has one, and what it was set on: an
  address with its symbol, a source line, a memory range and its access, an
  opcode, a register condition, a disk event, a BASIC line or variable, and its
  IF expression. A stop at a scanline or a beam position MUST have the place.
  One removed by its stop MUST have "Breakpoint removed." A disk report's other
  lines MUST follow. A channel client MUST get its stop event and no second
  report. Its JSON MUST have the breakpoint, or the place in the frame.
- **FR-474**: A machine state saved while the machine is behind live MUST NOT
  put a disk's older contents over its newer file when the state is loaded, in
  the same Casso or in another one, for every kind of disk. A disk whose file
  has other contents MUST be handled as one whose file changed after the state
  was saved. A disk whose file has the same contents MUST be on its file after
  the load.
- **FR-475**: A keyframe MUST be taken where the machine leaves live, unless the
  newest one is already there. Go live MUST load it, so the machine is exactly
  as it was. A machine that runs forward from the past up to live MUST be
  checked against it. When they differ, the history MUST be cut at the last
  keyframe that matched, under the rules of FR-472, and no disk's newer file
  MUST be written.
- **FR-476**: An edit, an undo, a redo or a format stamp that the disk
  inspector saves while the machine is live MUST be a change to the drives in
  the history, as an insert is. Going back past it and then forward again, or
  going live, MUST have the edit in the drive and in the file.
- **FR-477**: When the machine goes on from a point in the past, the user MUST
  get a notice for each disk with writes after that point that no file has and
  that couldn't go to a new file (FR-487): `"X" doesn't have the disk's latest
  changes. They were only in the Wayback Machine, and it could not save them
  before its history was discarded, so they're lost.` The notice of FR-472 is
  only for a replay that doesn't match its history. A disk whose contents are
  the same as at live MUST NOT be in a notice, and nothing is reported while
  the machine is live or when it goes live.
- **FR-478**: A replay MUST reset the machine with the same Apple keys and
  Escape down as the reset had live, and MUST count the time they are down in
  machine cycles, so they come up at the same instruction as they did live. The
  same applies to Escape in a power cycle. Going on from the past while the
  keys are down MUST let them come up.
- **FR-479**: When the history can't be cut for a command in the past, such as
  when a keyframe can't be read, the command MUST be dropped. The machine, its
  disks, their files and the recorded input MUST be the same as before the
  command, and the machine MUST be behind live. The user MUST get the notice
  `The Wayback Machine couldn't discard its history, so the reset wasn't made.
  Choose Debug > Go live, then try again.` For an insert or an eject it has `the
  disk wasn't inserted` or `the disk wasn't ejected`, and for any other command
  `the change wasn't made`. A debugger edit is dropped the same way, as in
  FR-483.
- **FR-480**: While history is on, a hard disk image that another image replaced
  MUST attach to the drive again. Each point in history MUST have the blocks
  from the time the image was in the drive then. When the machine goes on from
  an earlier one of those times, FR-486 applies.
- **FR-481**: When the user answers No to the question about discarding history
  for a reset, a reboot, a power cycle or the Reset key, a paused machine MUST
  stay paused. After a Yes it runs.
- **FR-482**: In the past, a reset, an insert or an eject from the console or a
  debug channel client discards the history after that point with no question,
  and its reply MUST have the line `The Wayback Machine discarded its history
  after this point.` The reply's JSON data MUST have `historyDiscarded` with the
  value `true`. Neither is in the reply while the machine is live. When the
  history can't be cut, neither is in the reply, the change isn't made, and the
  reply MUST be an error with the text of the notice of FR-479.
- **FR-483**: When the history can't be cut for a debugger edit made in the past,
  such as a register or memory change, the edit MUST be dropped, and the user
  MUST get an infobar with the text of FR-479 for any other command: `The
  Wayback Machine couldn't discard its history, so the change wasn't made.
  Choose Debug > Go live, then try again.` The console MUST have the same
  sentence as an error.
- **FR-484**: A disk's lost writes MUST be reported in an infobar for every kind of
  disk, with the text of FR-477, and once for each disk. No message box
  reports them.
- **FR-485**: A change that Casso makes to a mounted disk from outside the machine
  MUST be a change to the drives in the history, as an insert is. That includes
  a reload of a file that another program changed, the answers to the question
  about it, a disk saved as another file, a disk that is back in its drive after
  a failed eject, and write protection. Going back past it and then going live
  MUST match the history.
- **FR-486**: When the history after a point in the past is discarded, by a Yes to
  the question or by a debug channel client's reset, power cycle, insert or
  eject, a disk that is older than its file MUST NOT be written over the file. A
  hard disk or 3.5-inch disk MUST stay in memory with an infobar, as in FR-454,
  and be saved as in FR-450. A 5.25-inch disk MUST go to a new file beside it,
  with an infobar. The infobars MUST NOT have the clause about a part of the
  history that couldn't be replayed. A disk that has its file's contents, or
  every write from live, MUST stay on the file.
- **FR-487**: When history is discarded, or cut by a replay that doesn't match it, a
  hard disk's or 3.5-inch disk's later writes that no file has MUST go to a new
  file beside the disk's, as a 5.25-inch disk's do, with an infobar. They are
  reported as lost only when that file can't be written.
- **FR-488**: In the past, the question about discarding history MUST come before
  every command that changes the machine or a disk, including a BASIC program
  dropped on the window, a start from a slot, and a serial connector, a printer
  or a Super Serial Card's switches applied in Settings. After a No, nothing
  changes, and no notice reports a change that wasn't made. One Yes is for every
  command posted before the history is discarded. Settings applied with the same
  Super Serial Card switches MUST NOT change the card.
- **FR-489**: When the history can't be cut after a Yes for a key, a paste, the
  game port, the mouse or the 80/40 switch, the input MUST be dropped as after a
  No, and the user MUST get the infobar of FR-483.
- **FR-490**: A debug project MUST have three levels in effect together: the
  machine's, the disk's and the program's. The breakpoints, data breakpoints,
  watches, zero-page pointers, bookmarks, data directives, step filters and
  symbol files of all three MUST apply at once. Each level MUST be saved in
  a separate file. This replaces the single project of FR-167. Added
  2026-12-28 (owner).
- **FR-491**: The disk's level MUST be for the disk last booted: the disk in
  the drive of the slot whose card's ROM last jumped to $0801, found by the
  image file's path, with no machine in the key. Changing the disk without
  booting it MUST NOT change the level. At a power cycle the level MUST stay
  while that disk is in its drive, so a breakpoint in the boot code is set
  before the boot. The machine MUST note each boot while the debugger is
  closed. This replaces FR-407.
- **FR-492**: The program's level MUST be for whichever came later: a file
  loaded into memory from the host, found by its path (File > Load file into
  memory, `BLOAD` of a host file, an ELF file, and a BASIC listing loaded
  from the menu, with `BASICLOAD` or by a drop); or a program started from
  the booted disk, found by the disk's path and the file's name (the ProDOS
  system program last read to $2000 and started there, a file started with
  `BRUN` under DOS 3.3 or BASIC.SYSTEM, and a BASIC program started with
  `RUN` or loaded with `LOAD`). A command a program issues MUST count as a
  typed one does. `BLOAD` on the machine and a tape MUST NOT change the
  level. A boot or a power cycle MUST end the level of a file loaded from the
  host.
- **FR-493**: The machine's level MUST be for the machine type alone, and
  MUST be the only level when no disk was booted and no program was loaded.
- **FR-494**: A symbol file, a debug file and a source file MUST NOT choose
  or switch a level. Each MUST be added to the innermost level in effect and
  loaded again, by its path, when that level loads. A listed file that is
  missing MUST add one console line and stay in the list. This replaces
  FR-365 and the first signal of FR-167.
- **FR-495**: A boot or a program start MUST replace only its level and the
  levels inside it. It MUST take effect before the program's first
  instruction runs, so a saved breakpoint at the program's entry stops. A
  program's level with no saved file MUST start with the program-level items
  in effect before the switch. Casso MUST NOT offer to bring the earlier
  project's items over; `PROJECT MERGE` stays. This replaces FR-169.
- **FR-496**: A new item MUST go to the level chosen in Keep new items for,
  which starts at the innermost level in effect. A breakpoint at a ROM
  address MUST go to the machine's level. A breakpoint on a source line or a
  symbol MUST go to the level of its debug file. The command mode, the trace,
  the profiler, the stopwatch and each other setting with one value MUST come
  from the innermost level.
- **FR-497**: An item of an outer level whose number is in use at an inner
  level MUST take the next free number when the levels load. Undo and redo of
  breakpoints and watches MUST work across the levels.
- **FR-498**: A debug file, a binary and the source folders found for a
  program MUST be matched by path, not by a hash of the file's content, so
  that a rebuilt program has the project it had.
- **FR-499**: A machine state MUST have the disk last booted and the program
  last started or loaded. A launch that resumes the saved machine, and File >
  Load state, MUST choose the levels from them.
- **FR-500**: The debugger's status bar MUST show the levels in effect, as
  the machine, the disk and the program in that order, and the window's title
  MUST show the same in place of "booting". Its menu MUST list each level
  with the count of its items, show its file in Explorer, save a copy and
  clear its items, and MUST set Keep new items for. The Breakpoints, Watches,
  Bookmarks, Step filters and Data blocks panes MUST show each item's level
  in a Keep for column, and each Symbols heading MUST show its file's level.
  A row's menu, for one row or several, and the breakpoint dialog MUST move
  an item to another level with Keep for. All of it MUST work from the
  keyboard. The labels need the owner's approval.
- **FR-501**: `PROJECT` MUST list the levels in effect with their files. A
  console command MUST move an item to another level. One console line MUST
  be added when a level changes, with the level, the disk or program and the
  count of its breakpoints. This replaces the text of FR-364.
- **FR-502**: A project file saved before the levels MUST NOT be converted
  or loaded.
- **FR-503**: A pane whose rows expand MUST use a standard Dxui control. One
  level of groups with columns MUST be `DxuiListView` with group headings.
  Several levels with no columns MUST be `DxuiTreeView`. Several levels with
  columns MUST be `DxuiListView` with tree rows. `DxuiListView` MUST handle
  Left, Right and a click on the chevron for a tree row, and report the
  change to the pane through one callback; a pane MUST NOT handle them. A
  group heading MUST be able to have a check box.
- **FR-504**: The Symbols and Machine symbols panes MUST be grouped lists.
  Casso Explorer's listing preview MUST use tree rows, since an array's row
  has a type and a length and is sorted among the simple variables. No row's text may begin with a
  typed triangle as its expander. `.github/copilot-instructions.md` MUST have
  the rule of FR-503, `docs/dxui-controls.md` MUST list each Dxui control
  with its use and what it handles, and `DxuiListView.h` and `DxuiTreeView.h`
  MUST each have a comment on when to use the control.
- **FR-505**: A drag on the profiler's timeline MUST mark cycles, moving
  with the pointer, not whole frames.
- **FR-506**: The lists, the flame graph and the summary line MUST cover the
  span the timeline is zoomed to, both while the machine is paused and while
  it runs. A profile counted as the machine ran, with no history, has routine
  totals for each frame and nothing finer, so it MUST NOT be zoomed.
- **FR-507**: A drag on the profiler's timeline MUST zoom to the span dragged
  over, as on the serial log's graph, and the mouse's back button MUST return
  to the zoom before it. A drag on a zoomed flame graph MUST pan it. A drag
  with the middle button MUST pan the timeline, the flame graph and the
  serial and network logs' graphs. A view with nothing outside it MUST NOT
  pan.
- **FR-508**: In the Profiler pane, Ctrl+Plus, Ctrl+Minus and Ctrl+0 MUST
  act on the part with the focus, the timeline or the flame graph, and on the
  timeline when neither has it. Each MUST be a Tab stop with a focus
  rectangle. The keys MUST work in a floating Profiler pane.
- **FR-509**: In the serial and network logs, sent data MUST have the hotter
  of the two colors and received data the cooler, in the graph, the hex view
  and the tooltips.
- **FR-510**: The serial log MUST mark a modem's command-mode traffic, the AT
  commands and their result codes, apart from the data of a call, and MUST
  have a filter that hides it.
- **FR-511**: The Disk II log, the Drive log and the DOS log MUST have the
  hex view of the serial and network logs. It MUST display the bytes of the
  selected read or write as they were at the row's time, also after a seek in
  the Wayback Machine, and two writes of one block MUST each display its
  data. The bytes MUST come from the recorded history, and the state file
  MUST NOT grow for them. A row older than the history MUST display no bytes.
  DOS 3.3 changes a file read's parameters as it runs, so a file read rebuilt
  from a keyframe inside it has no bytes; the RWTS rows after it have each
  sector's.
- **FR-512**: The serial and network logs' graphs MUST show the left edge as
  a time of day, in the format of the list's Time column, and the width as
  a time. The serial log's graph MUST also show the width in bit times at the
  port's baud rate. The tooltip MUST show the cycles.
- **FR-513**: The serial and network logs MUST have a splitter between the
  graph and the list and one between the list and the hex view. Each MUST be
  the standard Dxui splitter, MUST move with the keyboard, and MUST have its
  position saved with the log's options.
- **FR-514**: The video log MUST show, for each change: the display mode
  that results; the instruction that changed the switch, with its symbol and
  whether it read or wrote, and the row's menu MUST go to it in the
  disassembly; and
  whether the beam was in the picture, in horizontal blanking or in vertical
  blanking. Changes that repeat at the same scanlines in every frame MUST
  collapse to one row with a count of frames that expands. The log MUST have a graph
  with one lane for each switch, as the serial log's, and a picture of one
  frame with a band for each mode and a mark at the selected change.
  Enter, a double-click or the row's menu MUST seek the Wayback Machine to
  just after it. Selecting a row MUST NOT, since the rows after the machine's
  position are hidden. Reads of the vertical blanking switch and of the
  floating bus MUST be rows the user can turn on, found as the machine runs
  and again when older rows are rebuilt. The first read of the switch after a
  keyframe can have no row, and its frame is still counted. The state file
  MUST NOT grow for any of it.

### Key Entities

- **Debug session**: The debugger's attachment to one running machine; holds
  breakpoints, watchpoints, the selected mode and the paused/running state.
- **Source document**: One source file shown in a tab of its own: the file, the
  line it shows, whether it holds the program counter, and its warning or
  not-found notice; the set of open documents is restored with the layout.
- **Breakpoint**: A stop condition by address, by opcode, by a register
  comparison, by a memory value, by a disk event, or by an expression
  evaluated when the location hits; can be enabled or disabled.
- **Disk breakpoint**: A breakpoint on a disk event: its event (sector read,
  address field, head position, write, DOS 3.3 sector, ProDOS block, RWTS
  call, ProDOS driver call, motor, drive select, disk inserted, disk ejected),
  the drive it is limited to, the event's arguments and options, any marks of
  its own, and, for an RWTS or driver call, the vector it follows and the
  routine that vector holds now, or none while it is unresolved.
- **Disk report**: What a disk stop reports: the event, drive, head position,
  motor state and responsible instruction, and the fields, checksums, request
  or disk the event concerns (FR-154).
- **Recent nibbles**: The controller's record, saved with the machine, of the
  last nibbles the CPU received from or wrote to the drives, each with its
  drive, direction, spin-up or protection flag and instruction address; every
  disk breakpoint on a field is matched from it.
- **Disk values**: The controller state an `IF` condition can read under
  `DISK.` names: selected drive, each drive's head, motor, write mode, write
  protection, disk present, and the last address field.
- **Head position**: Each drive's own quarter track, which the head-state
  record of the disk inspector (040) reports as well.
- **Recorded history**: The keyframes and input journal research R-040
  records while the machine runs, which a step back, a seek, reverse continue
  and running forward from history replay (FR-159).
- **Watchpoint**: A stop condition on a read or write of an address or range,
  stopping either after the access (the default, which reports the value and
  the value a write replaced) or before the instruction that would make it;
  may carry an expression condition.
- **Command mode**: AppleWin, Apple II Monitor, GSSquared or WinDbg;
  determines how a command line is read.
- **Output format**: AppleWin, Monitor, GSSquared or WinDbg; determines how
  replies are written. Follows the command mode when it changes, and can be
  set alone.
- **Call-stack frame**: One call in the chain to the current instruction: its
  call site, its target, the mechanism that produced it, and any break
  reported at it.
- **Step filter**: The routines a step into treats as a step over.
- **Command**: One line of input in a mode; produces a reply.
- **Reply**: The result of a command, in text and in structured form.
- **Notification**: An unsolicited message to an attached client: breakpoint
  hit, stop, reset.
- **Cycle budget**: The maximum number of emulated CPU cycles a run may
  execute. Always set for batch and `--attach` runs; optional otherwise.
- **Debug file**: A cc65-format file describing a program: its source files
  with their sizes and hashes, its segments, the address spans each source
  line produced, its symbols, and its modules and scopes.
- **Line table**: The mapping from addresses to source lines and back, built
  from a debug file or a listing; carries macro nesting.
- **Source path list**: The remembered folders where source files were found,
  per program and globally.
- **Memory window**: One view of memory at an address with a grouping, with
  its own undo history.
- **Undo history**: The ordered list of a memory window's edits, each with the
  address, the value written and the value replaced.
- **Trace entry**: One executed instruction's record: cycle count, program
  counter, opcode bytes, registers, and any memory access.
- **Diagnostic panel**: A device's published state as groups of labeled rows,
  optionally with bit decodes and a visual.
- **Layout**: The tree of split groups, tab groups, floating panes and
  auto-hidden panes, with sizes and monitors, saved between sessions.

- **Debug project**: the saved state of FR-166, its scope signal (FR-167), its
  file, and its startup commands; saved automatically, one open at a time.
- **BASIC program view**: the Applesoft program's lines, the line and
  statement being run, its variables and arrays, and its GOSUB and FOR stack,
  all read from memory without side effects.
- **Editable grid row**: a range set entry being edited in place, with its
  required fields and whether it is the trailing "Add new range" row.
- **Debug event**: One thing a view reports the machine did, with its cycle
  count and the facts its kind has: a disk event (drive, kind, track, sector,
  address field, value), an input event (source, kind, value, host or guest),
  a video or sound log entry, a trace entry.
- **Event cache**: A view's newest debug events as the running machine
  produced them, bounded, recorded from the start of the session and cut back
  on rewind; a cache of what replaying history would produce, never a second
  record.
- **Automatic state**: The machine state file for one machine kind in the
  state folder, written at exit and on switching away from that machine, and
  resumed at startup or on switching to it while the automatic save setting is
  on.
- **Machine state file** (amended 2026-10-12): in addition to the machine and
  its disks, the date and time it was saved and a thumbnail of the emulated
  screen at that moment. Amended 2026-12-06: and the machine's cards (FR-420).
  Amended 2026-12-22: and the images of its hard disks and 3.5-inch disks
  (FR-445).

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A user can stop a running disk at an address and see registers
  and memory in under 1 minute from launching the debugger, using any of the
  three ways in.
- **SC-002**: 100% of Monitor command-table entries across all shipped Apple II
  ROMs are accepted in Monitor mode on every machine.
- **SC-003**: Disassembly of the original Apple ][ Monitor ROM matches the
  published listing for 100% of instructions.
- **SC-004**: Repeated batch runs of the same script produce byte-identical
  output in 100% of runs.
- **SC-005**: No batch script or `--attach` run can run indefinitely: every
  such run ends within its cycle budget.
- **SC-006**: A breakpoint set through any way in stops the machine at the
  correct instruction in 100% of test cases, and is visible from the other two.
- **SC-007**: An independent client written only from the channel
  documentation can set a breakpoint, resume, and receive the stop notification.
- **SC-008**: With the debugger window closed, emulation throughput is within
  1% of the release before this feature, measured the same way on the same
  machine.
- **SC-009**: With the debugger window open and the trace off, emulation
  throughput is within 3% of that baseline.
- **SC-010**: Every source line that produced code in the fixture programs
  resolves to its address and back, including lines inside included files
  and macro expansions, in 100% of cases.
- **SC-011**: A source-level step over lands on the next source line in 100%
  of the fixture cases, including a call with inline parameters and a
  recursive call.
- **SC-012**: A user can edit a byte in a memory window and see the machine
  use it within one frame, and undo it, without touching the command line.
- **SC-013**: The trace retains 100,000 instructions, and the trace pane shows
  any retained entry within one second of the user scrolling to it.
- **SC-014**: A layout with two floating panes on a second monitor is
  restored exactly after closing and reopening the debugger, and restored
  onto the primary monitor when the second is absent.
- **SC-015**: Every device panel in FR-050 updates within one frame of the
  state it shows changing.
- **SC-016**: Every command in GSSquared's command list produces the same
  engine effect as its AppleWin equivalent in 100% of test cases.
- **SC-017**: A debug file written by `CassoCli as65 -g` is read without
  error by cc65's own debug-info reader.
- **SC-018**: On the call-stack fixture (a recursive routine, an
  inline-parameter routine and an interrupt), the recorded mechanism reports
  the true chain at 100% of stops, and each break in FR-069 is detected at the
  instruction that caused it in 100% of the cases that provoke it.
- **SC-019**: Every command in FR-022c produces the same engine effect as its
  AppleWin equivalent in 100% of test cases, and every excluded WinDbg command
  replies that it has no meaning here.
- **SC-020**: With `COUT` in the step filter, no step into `JSR COUT` stops
  inside the ROM, in 100% of fixture cases.
- **SC-021**: Stepping through any run of instructions that stays on the code
  pane's shown lines changes its first line 0 times; a step that leaves them
  puts the PC within one line of the pane's vertical middle, in 100% of cases.
- **SC-022**: Every address from $0000 to $FFFF can be brought into the code
  pane by scrolling alone.
- **SC-023**: For each addressing form in FR-090, a Go to entry lands the memory
  pane with its effective address as the first cell, matching a hand-computed
  address in 100% of test cases.
- **SC-024**: Between two updates, every shown memory byte and watch value that
  changed is highlighted and no unchanged one is, in 100% of test cases.
- **SC-025**: For an instruction of each 6502 addressing mode, the automatic
  watches list exactly the registers, flags and addresses it reads or writes --
  none missing, none extra.
- **SC-026**: A text-size change reaches every debugger content pane, floating
  ones included, and changes the size of nothing outside them.
- **SC-027**: Stepping through a program built from several source files
  leaves exactly one document per file visited, in 100% of cases; the
  documents open at close all reopen, each at its line.
- **SC-028**: Every pane's tab title is shown in full or reachable by the
  strip's arrows, at any group width down to the pane's minimum.
- **SC-031**: In every mode, every command its help lists runs when typed as
  listed -- 100% of them -- and every Casso command the mode runs appears in
  its help, itself or as the mode's own form of it.
- **SC-029**: Every breakpoint the console can set can also be set, enabled,
  disabled, deleted and found from the breakpoints pane alone, with no command
  typed.
- **SC-030**: Any sequence of breakpoint changes made from the pane can be undone
  step by step back to the state before the first, and exported breakpoints
  imported into a cleared session match the originals in every column.
- **SC-032**: For every command of every mode, typing it in each other mode
  produces a suggestion that, accepted with Tab, has the same effect, or a
  reply that the mode has no equivalent.
- **SC-033**: Every help section of every mode lists only commands of that
  section, and together the sections list every command `help all` lists.
- **SC-034**: The generated command reference matches help for 100% of
  commands in every mode.
- **SC-035**: From the trace pane alone, with no mouse, a user can step, step
  over, step out and run, and see the next instruction before it runs.
- **SC-036**: On a //e with the language card and auxiliary memory switched
  into each of their combinations, `map` shows, for 100% of address ranges,
  the same read and write targets the machine then uses.
- **SC-037**: Booting DOS 3.3 and ProDOS, a sector read breakpoint on each
  sector the Disk II boot ROM or the operating system reads stops once for
  each time it reads that sector, and never for a sector only passed over
  while searching, in 100% of the reads in the boot fixtures.
- **SC-038**: Every disk breakpoint kind stops at its event on fixture disks
  built in the tests -- 16-sector, 13-sector, an address field with a failed
  checksum, a write-protected disk, a step onto a half track, nonstandard
  marks -- in 100% of cases, and every field of its report matches the value
  the fixture was built with.
- **SC-039**: Every disk breakpoint kind can be set, listed and cleared from
  each of the five modes, and set, edited, disabled, deleted, undone,
  exported and imported from the Breakpoints pane alone, in 100% of kinds.
- **SC-040**: With disk breakpoints armed, reverse continue lands on the
  instruction a forward run from an earlier point stops at in 100% of fixture
  cases, including a field that began before the snapshot its replay started
  from, and no step back, seek or reverse continue changes a hit count.
- **SC-041**: With a disk breakpoint armed and the drive idle, emulation
  throughput is no lower than with one memory watchpoint armed, measured the
  same way, and with an RWTS or a driver breakpoint armed no lower than with
  one address breakpoint and one write watchpoint on its vector's bytes; with
  none armed and the Disk ][ debug window closed, SC-008 still holds.
- **SC-042**: For the same run, the Disk ][ debug window shows identical rows
  with disk breakpoints armed and with none.
- **SC-043**: After any step back or seek, every disk value an `IF` can read
  equals its value at that position in an uninterrupted run, at 100% of the
  fixture's positions.
- **SC-044**: After one drive's head moves and the other drive is selected,
  the other drive's head is where it was in 100% of cases, and the scenario
  suite's DOS 3.3 and ProDOS boots still pass.
- **SC-045**: After Casso closes and starts again, 100% of a project's FR-166
  state is restored when the same debug file, binary or boot disk is loaded,
  with no user action.
- **SC-046**: After a crash, no more than the last 2 seconds of debugger state
  changes are lost, and the project file is never damaged.
- **SC-047**: For every fixture Applesoft program, the BASIC view's listing
  matches LIST's output line for line, and a statement step stops at 100% of
  the program's statements in order.
- **SC-048**: At every stop in the fixture programs, every variable the BASIC
  view shows equals what PRINT gives for it.
- **SC-049**: 100% of the entries FR-180 to FR-198 require work without typing
  a console command.
- **SC-050**: 100% of menu items with a key in the active scheme show it.
- **SC-051**: A user adds three ranges to a set with the editable grid in under
  a minute without using the + button or a dialog.
- **SC-052**: With history recording on and every event cache recording,
  emulation speed at maximum is unchanged within measurement noise from before
  User Story 24 and FR-218, and the host's processor time at normal speed rises
  by no more than measurement noise, both measured idle at a DOS prompt and
  during a disk boot.
- **SC-053**: For a recorded run, the Disk II event log rebuilt from history
  shows the same events, in the same order and at the same cycles, as the
  log recorded live.
- **SC-054**: Scrolling a log back through history shows each newly reached
  screen of events within a quarter second.
- **SC-055**: Every feature on the approved FR-217 list works in the new
  panes, and neither standalone debug window remains.

- **SC-056**: With the automatic save setting on, a user who closes Casso
  mid-program and starts it again is back at the same point, with the same
  screen and disk contents and the program continuing, with no action beyond
  starting Casso.
- **SC-057**: Starting Casso by resuming an automatic state takes no more than
  one second longer than starting the same machine cold, with two 140 KB disks
  mounted.
- **SC-058**: In every tested case (a resume that fails, a session started
  with command-line media, a save at exit that fails partway) the previous
  automatic state is intact afterward unless the user chose to replace it.

- **SC-059**: For every release of Casso that saves machine states, a state
  that release saved for each machine kind is in the test suite, and every
  later build loads each one and runs it for one second of emulated time
  without error.

- **SC-060**: The project builds with `/bigobj` on no file.
- **SC-061**: No debugger window source file is over about 3,000 lines, and
  no pane class is over about 1,500.
- **SC-062**: Adding a pane takes its class and one line in the pane list,
  with no other edit to the window, as a unit test with a trivial test pane
  demonstrates.
- **SC-063**: Through `CassoCli mcp` alone, an MCP client starts Casso,
  waits five seconds, presses Ctrl+Reset, types and runs an Applesoft program
  that draws lo-res color bars, and takes a screenshot that has the bars, one
  tool call a step.
- **SC-064**: In a new profile, the debugger's general walkthrough opens on
  the first pause with the window open, after a welcome card with Take the tour, No
  thanks and Show later, every step's card sits beside its area or
  centered when the pane is closed, and neither it nor any topic opens by
  itself a second time.

**Out of scope for the automatic states**: a state picker or browser, more than
one automatic state per machine kind, and states saved on a timer.

**Out of scope, for a follow-on spec**: video thumbnails (making GSSquared's
`video` and `novideo` real), a beam view while stepping, per-session trace
files with seamless scroll-back (kept in User Story 21's debug projects),
and source-level debugging of languages other than Applesoft. The MCP adapter
over the debug channel moved into 035 (User Story 26).

## Assumptions

- **Engine-command markers per mode**: Monitor `/` (the text after it is read
  as an AppleWin-mode command line, `/bpl`; Ctrl-Y is the machine's own user
  command and `!` its mini-assembler), AppleWin bare names, GSSquared bare
  names (`/` is its bank separator), WinDbg `!` (its extension-command
  prefix), Casso bare names (it has no dialect of its own to step around).
- **Casso commands and equivalents**: which Casso commands a dialect has an
  equivalent for is decided command by command from each dialect's published
  command set; a Casso command stands in the Casso section of a dialect's
  help exactly when it does not.
- **AppleWin command coverage**, by name from AppleWin's command table:
  - **Phase 1 (headless)**:
    - Assembler: `A`.
    - CPU: `=`, `G`, `GG`, `IN`, `KEY`, `JSR`, `NOP`, `OUT`, `LBR`, `PROFILE`,
      `R`, `POP`, `PPOP`, `PUSH`, `P`, `RTS`, `T`, `TF`, `TL`, `U`.
    - Bookmarks: `BM`, `BMA`, `BMC`, `BML`, `BMG`, `BMSAVE`.
    - Breakpoints: `BRK`, `BRKOP`, `BRKINT`, `BP`, `BPA`, `BPR`, `BPX`, `BPIO`,
      `BPM`, `BPMR`, `BPMW`, `BPC`, `BPD`, `BPEDIT`, `BPE`, `BPL`, `BPSAVE`,
      `BPCHANGE`.
    - Config: `BENCHMARK`, `LOAD`, `SAVE`, `PWD`, `CD`.
    - Cycles: `CYCLES`, `RCC`.
    - Disassembler data: `Z`, `X`, `B`, `DB`, `DB2`, `DB4`, `DB8`, `DW`, `DW2`,
      `DW4`, `ASC`, `DF`, `DA`.
    - Disk: `DISK`.
    - Flags: `CL`, `CLC`, `CLZ`, `CLI`, `CLD`, `CLB`, `CLR`, `CLV`, `CLN`, `SE`,
      `SEC`, `SEZ`, `SEI`, `SED`, `SEB`, `SER`, `SEV`, `SEN`.
    - Help: `?`, `HELP`, `VERSION`, `MOTD`.
    - Memory: `MC`, `ME`, `MEB`, `MEW`, `BLOAD`, `M`, `BSAVE`, `S`, `@`, `SH`,
      `F`, `TSAVE`.
    - Output and scripts: `CALC`, `ECHO`, `LOG`, `PRINT`, `PRINTF`, `RUN`.
    - Symbols: `SYM`, `SYMMAIN`, `SYMBASIC`, `SYMASM`, `SYMUSER`, `SYMUSER2`,
      `SYMSRC`, `SYMSRC2`, `SYMDOS33`, `SYMPRODOS`, `SYMINFO`, `SYMLIST`.
    - Watch: `W`, `WA`, `WC`, `WD`, `WE`, `WL`, `WSAVE`.
    - Zero page: `ZP`, `ZP0`-`ZP7`, `ZPA`, `ZPC`, `ZPD`, `ZPE`, `ZPL`, `ZPSAVE`.
    - Startup: `STARTUP`.
    - Aliases: `INPUT`, `RC` `RZ` `RI` `RD` `RB` `RR` `RV` `RN`, `SC` `SZ` `SI`
      `SD` `SB` `SR` `SV` `SN`, `D`, `ME8`, `ME16`, `MM`, `MS`, `P0`-`P4`,
      `REGISTER`, `TRACE`, `SYMDOS`, `SYMPRO`, `ZAP`.
    - Deprecated: `BENCH`, `EXITBENCH`, `MDB`.
  - **Phase 3 (with the window; delivered)**, commands whose only effect is on
    a display:
    - Cursor: `.`, `RET`, `^`, `v` and their Shift forms, `PAGEUP`,
      `PAGEUP256`, `PAGEUP4K`, `PAGEDN`, `PAGEDOWN256`, `PAGEDOWN4K`, and the
      `->` cursor aliases.
    - Window: `WIN`, `WINDOW`, `CODE`, `CODE1`, `CODE2`, `CONSOLE`, `DATA`,
      `DATA1`, `DATA2`, `SOURCE1`, `SOURCE2`, `\`. With docking, `CODE`,
      `DATA`, `CONSOLE`, `SOURCE1` and `SOURCE2` bring the matching pane to
      the front; the numbered forms select a memory window.
    - Mini memory panes: `MD1`, `MD2`, `MA1`, `MA2`, `MT1`, `MT2`, `M1`, `M2`:
      each moves a memory window and sets its grouping and text column.
    - Views: `TEXT`, `TEXT1`, `TEXT2`, `TEXT80`, `TEXT81`, `TEXT82`, `TEXT40`,
      `TEXT41`, `TEXT42`, `GR`, `GR1`, `GR2`, `DGR`, `DGR1`, `DGR2`, `HGR`,
      `HGR0`-`HGR8`, `DHGR`, `DHGR1`, `DHGR2`: not available; the emulator
      window shows the screen.
    - Appearance: `BW`, `COLOR`, `FONT`, `HCOLOR`, `MONO`: not available; the
      Casso theme sets the window's colors and font.
  - **Not available** (accepted, reported as not available, and tracked as
    follow-ups): `SHR` (needs a IIgs), `SYNC` (needs an assembler-listing
    link beyond what the source pane provides), `NTSC` (AppleWin's palette
    file has no Casso equivalent), `DISASM` (its settings set the layout of
    AppleWin's text console; the disassembly view's check boxes set its
    options, FR-200). `BPV` and `VIDEOINFO` are phase 1, served
    from the machine's video timing. `SOURCE` becomes the source documents.
  - The table is consulted for names and behavior only; `RUN` runs a script of
    commands through the same engine batch mode uses.
- **GSSquared command coverage** is taken from its published debugger
  documentation and, for its command table, its tokenizer's behavior and its
  window's step keys, from a reading of its source on 2026-09-18; its code is
  not copied.
- **WinDbg command coverage** is taken from Microsoft's published command
  reference; the mode is WinDbg-flavored, and its output layouts follow
  WinDbg's documented examples.
- **No standalone console**: interactive command entry is through the window's
  command line; scripting is through batch mode and the channel.
- **The window builds on `032-dxui-command-widgets`** (merged) and on the
  resizable-pane control delivered by `033-casso-explorer`; the docking framework is
  new to this feature and belongs to the UI library so other windows can use
  it.
- **cc65's debug-info format** is version 2 as written by its linker. Its
  reader skips unknown keys and record types with a warning, so the `sha1`
  key on `file` records is read by Casso and ignored by cc65-based tools. The
  format's own documentation calls it subject to change; this feature pins
  version 2. cc65's linker writes `.dbg` by default, the same extension as
  Casso's earlier symbol file, which is why formats are recognized from
  contents. The `mtime` and `size` keys cc65 writes are kept for
  compatibility; only `size` and `sha1` decide a match.
- **Listings from Merlin 8/16** carry line numbers, addresses, bytes and
  source text but no file records. Whether an included (`PUT`) file is marked
  in the listing, and how its lines are numbered, is verified against the
  Merlin corpus during planning.
- **Macros in cc65's format**: a `line` record's `type` and `count` keys
  carry the macro nesting; the exact values are verified against cc65's
  reader during planning.
- **Casso has no cassette device**, so `R`/`W` use host files. `.wav` is
  reserved for cassette audio in a later feature; this feature does not produce
  audio.
- **There is no promise to leave guest state untouched**: commands such as `I`,
  `N`, `^K`, `^P` and `:` change guest memory by design.
- **The CPU's registers are the single truth in all modes.** The real
  Monitor keeps a copy at $45-$49 and reloads it on `G`; Casso's `^E` and `:`
  write both the registers and $45-$49, and `G`, `S` and `T` never reload from
  memory, so a register set in AppleWin mode survives a Monitor `G`.
- **The command mode and output format are session state**: both start as
  AppleWin each time Casso or the batch tool starts, and neither is saved in
  preferences. The layout is saved in preferences. The batch tool's mode
  option sets both; a separate option sets the output format alone.
- **`GG` in the emulator** runs at full speed and restores the previous speed
  setting when the run stops. In batch, every run is unthrottled.
- **Debug channel**: a Windows named pipe whose name holds the process ID, carrying
  one structured record per line, per the Windows-only platform scope. A
  per-instance channel is required because users run several Casso instances
  from different worktrees at once.
- **Trace cost while on** is accepted: the emulator is throttled to 1 MHz in
  normal use, and the cost shows only at full speed.
- **Memory-window edits and I/O**: an I/O write changes banking and switches
  under the running program, so a stray keystroke in a memory window must not
  do it; `OUT` exists for the deliberate case.
- **Docking targets**: a pane's minimum size is what shows one row of its
  content; the default layout is the first version's arrangement with the
  source documents tabbed with the disassembly and the trace tabbed with the
  console.
- **Out of scope**: WinDbg beyond FR-022c (the process, thread, module,
  exception, kernel, dump, type, `dx` and scripting families, and `wt`, which
  maps onto the trace and the profile once they exist); gdb syntax; the VS Code debug adapter (GH #54); whole-program
  disassembly (GH #121); the IIgs, C64 and NES monitors, which arrive with
  those machines as additional modes; beam-position debugging (a crosshair at
  the emulated beam position over a partial frame), deferred until the color
  video model; importing Merlin 32 listings (follow-up issue); the 6502's dummy reads and double writes (GH #150); the `$C3xx`
  write latch (GH #151); command lists attached to breakpoints (GH #152); a
  binary channel framing; disk breakpoints on a nibble sequence with `??`
  wildcards, on a field passing under the head with no CPU read, and on a
  latch read during the motor's spin-up, which are deferred to the disk inspector's
  preservation stories (User Story 20, research R-041).
- **Existing starting points**: the CPU's instruction trace and the windowless
  host used by the command-line tool.
- **Clean-room**: AppleWin is consulted for command names and behavior only,
  and its implementation is not read. GSSquared's source was read for its
  command table and input behavior; no code from it is copied.

- **Call-stack recording starts when the debugger attaches**, as FR-068 says,
  and from power-on only when asked for (FR-100). Measured 2026-09-21, pinned,
  against the bare machine: +1.9% at boot and +1.4% at the Applesoft prompt,
  and +124% on a loop that is one-third JSR/RTS, still about 220 times real
  //e speed. Attaching with recording off costs nothing measurable. Watching
  the stack page for FR-101 adds nothing measurable at boot or idle and 30% on
  the call loop. The cost is host time only; the guest's clock is unchanged.
- **Backward disassembly can be wrong over data** (FR-073). The code pane
  assumes code above the line it scrolls from, as other disassemblers do.
- **The annotation format of FR-078 is settled in planning** after a survey of
  other disassembly viewers; the requirement fixes what an annotation says, not
  how it is laid out.
- **Whether FR-083 is a font-size change or a zoom** is a planning decision;
  either satisfies the requirement if nothing outside the content panes changes
  size.

- **The main Disk II card**: every shipped machine has one Disk II
  controller, in slot 6 (the //c's built-in drive included). A machine can
  have a second card. A disk breakpoint's drive without a slot is the main
  card's, and `S<slot>` selects a card.
- **Where RWTS and the ProDOS driver find their requests**: DOS 3.3 calls
  RWTS with the IOB's address in Y (low) and A (high); the IOB holds the slot
  times 16 at +1, the drive at +2, the volume at +3, the track at +4, the
  sector at +5, the buffer at +8 and +9 and the command at +$0C (0 seek, 1
  read, 2 write, 4 format), as *Beneath Apple DOS* gives them. ProDOS calls a
  device driver with the command at $42 (0 status, 1 read, 2 write, 3
  format), the unit at $43 (drive in bit 7, slot in bits 4-6), the buffer at
  $44-$45 and the block at $46-$47, and keeps each slot's and drive's driver
  address in its global page from $BF10, as the *ProDOS 8 Technical Reference
  Manual* gives them.
- **Numbers in `BPDISK`** follow the mode's syntax, hex unless marked, like
  every other command, so `BPDISK READ 11 0` is track 17. The report gives
  tracks in hex and decimal.
- **13-sector logical order**: Casso has sector order tables for DOS 3.3 and
  ProDOS only, and opens no 13-sector sector image (GH #164), so `DOS` and
  `BLOCK` are for 16-sector disks; `READ` and `ADDRESS` work on 13-sector
  fields by their physical numbers.
- **No 13-sector boot**: `AssetBootstrap` and `scripts/FetchRoms.ps1` fetch
  `Disk2_13Sector.rom`, but every machine wires `Disk2.rom`, whose sector
  routine matches only D5 AA 96, so a 13-sector disk does not boot in Casso.
  The 13-sector cases run on disks and programs built in tests.
- **The read test** of FR-145 was checked by reading code, not by running it.
  DOS 3.3's RWTS as the System Master holds it searches for an address field
  in RDADR16 ($B944), whose `LDA $C08C,X` at $B94F reads every nibble that
  passes, data fields included, and reads a data field in READ16 ($B8DC),
  whose checksum nibble comes in at $B925. The Disk II boot ROM's sector
  routine at $Cn5C reads the first nibble of the address prologue and of the
  data prologue with one `LDA $C08C,X` at $Cn5E, since it branches back to
  $Cn5D after a sector match, and reads the body and the checksum nibble
  ($CnCB) with `LDY` instructions of their own. ProDOS's driver is reasoned to
  follow DOS's pattern. The first task of the story measures all three on
  real boots before anything relies on the test; if a loader reads a data
  field's checksum nibble with the instruction that found its address
  prologue, `PASSED` is the way to stop on its reads.
- **Where DOS 3.3 enters RWTS**: the System Master's DOS image holds a single
  `JSR` to RWTS's entry ($BD00 once relocated), at $B7B7 in the routine at
  $B7B5 that DOS's own reads and writes go through, and no call through
  $03D9; every `JSR` to RDADR16 and READ16 lies in RWTS's own pages, $BD to
  $BF. That is a reading of the image, not a run: the first task records every
  entry at the JMP's target and every call to RDADR16 on a real boot, and
  scenario 9 and the "A relocated DOS" edge case change with the owner if a
  call reaches RWTS's routines by another entry.
- **The stepper with the motor off**: per Sather's *Understanding the Apple
  IIe*, chapter 9 ("The Drive ENABLE' Input"), head positioning is enabled
  only at the drive whose ENABLE' is low, which is while its motor runs, its
  spin-down included. `Disk2Controller::HandlePhase` latches the phases
  either way and moves the selected drive's head only then; the phases on
  when a drive is next enabled pull its head at that moment (GH #176, fixed
  2026-10-15).
- **The Disk II log's "Sector read" rows** follow the read test (research
  R-041): a data field after an address field is a sector read when an
  instruction other than the one that read its address prologue reads its
  checksum nibble, and is logged then. The DE AA epilogue that spec 006's
  window waited for is never read by the boot ROM or ProDOS, and the
  searches read it for every sector they pass over (GH #175, fixed
  2026-10-15); a DOS 3.3 boot now logs the 98 sectors it requests and no
  others.

- **Exit**: closing the main window by any route (its close button, Alt+F4,
  File > Exit, or the restart that applies an update) counts as exit for
  FR-220. A crash or an ended process does not.
- **The machine running at exit** is the one the existing preferences already
  record as last used, so FR-221 requires no new record of it.
- **Switching away from a command-line session's machine** is treated as its
  end for FR-223's prompt, since a silent automatic save there would replace
  the earlier state the prompt exists to protect. The owner's decision was
  about exit; this extends it to the switch, which has the same effect.
- **The thumbnail** is of the emulated screen alone, without the window's
  chrome or the desk scene, small enough to add little to the file.
- **Compatibility starts at the first release with state files.** Forms of
  the saved state written only by unreleased builds, among them `DiskImage`
  versions 1 and 2 and `Disk2NibbleEngine` version 1, are not read by FR-226.

### References

- GH #51 (debugger), GH #59 (merged into #51), GH #121 (whole-program
  disassembly), GH #148 (boot sector listing), GH #54 (VS Code extension),
  GH #150 (dummy reads), GH #151 (`$C3xx` write latch), GH #152 (breakpoint
  command lists), GH #135 (both Disk II drives share one head position), GH
  #159 and spec 040 (the disk inspector, `specs/040-disk-inspector/spec.md`
  on `origin/040-disk-inspector`), GH #164 (13-sector sector images).
- *Beneath Apple DOS* (Worth and Lechner, 1981): field layout, the IOB and
  RWTS. *ProDOS 8 Technical Reference Manual* (Apple Computer, 1985): device
  driver calls and the global page.
- AppleWin debugger tutorial:
  https://github.com/AppleWin/AppleWin/blob/master/help/dbg-toc-intro.html
- AppleWin command table:
  https://github.com/AppleWin/AppleWin/blob/master/source/Debugger/Debugger_Commands.cpp
- AppleWin symbol tables:
  https://github.com/AppleWin/AppleWin/blob/master/help/dbg-symbols.html
- WinDbg command reference:
  https://learn.microsoft.com/windows-hardware/drivers/debugger/commands
- Mesen's call-stack window and VICE's `bt` command, as the call stack's
  parity targets.
- GSSquared debugger:
  https://github.com/jawaidbazyar2/gssquared/blob/main/Docs/UsingTheDebugger.md
  and https://github.com/jawaidbazyar2/gssquared/blob/main/Docs/Debugger.md
- cc65 debug-info format, reader source (record keys and lookups):
  https://github.com/cc65/cc65/blob/master/src/dbginfo/dbginfo.c
- Apple II System Monitor, *Apple II Reference Manual* (1979), chapter 3:
  https://archive.org/details/Apple_II_Reference_Manual_1979_Apple
- Woz Monitor (Apple-1), a subset of the Apple II Monitor's syntax:
  https://www.sbprojects.net/projects/apple1/wozmon.php
- cdb command reference (out of scope, cited for the rationale):
  https://learn.microsoft.com/en-us/windows-hardware/drivers/debuggercmds/commands

### Monitor ROM findings

Read from the ROMs in `UnitTest\Fixtures`: 23 encoded command characters at
$FFCC, handler offsets at $FFE3, dispatched through the routine at $FFBE.

| Command | ROMs whose table has it |
|---|---|
| examine, range, deposit, `L`, `M`, `<`, `V`, `+`, `-`, `G`, `^E`, `I`, `N`, `^K`, `^P`, `^B`, `^C`, `^Y`, space, Return | all |
| `S` step, `T` trace | original ][, //c |
| `S` search (`value<start.endS`) | Enhanced //e |
| `!` mini-assembler | Enhanced //e, //c |
| `R`, `W` | original ][, ][+, //e, Enhanced //e |

- The ][+ and //e (Autostart ROM) dropped step and trace; those slots hold `^Y`.
- The //c dropped `R`/`W` and put `S`/`T` in the freed slots. Its step is the
  original ]['s moved into internal ROM at $CA43 (`T` = `DEC $34`, `JMP $CA43`;
  `S` = `JMP $CA43`), updated for the 65C02's `JMP (abs,X)` and checking Open
  Apple ($C061) to slow and Solid Apple ($C062) to stop.
- The //c's last entry decodes to `Q` but is filler: character byte `$EA`,
  handler byte `$00`, landing on the operand of `DEC $34` at $FE00.
- The Enhanced //e's `S` at $FED7 compares a one- or two-byte value ($42/$43)
  against each address from A1 to A2 and prints matches.
