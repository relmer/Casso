# The Casso debugger reference

Casso's debugger stops a running Apple II program, displays and changes its
memory and registers, and runs it again under your control. One engine sits
behind every way in, and every command works the same in each.

The walk-throughs in [Debugger-Tutorial.md](Debugger-Tutorial.md) use the demo
disks in `Apple2/Demos`. Every command of every mode, with its syntax, is in
[Debugger-Commands.md](Debugger-Commands.md); what the commands and the window
do is documented here, with links there for the syntax.

## Contents

1. [Ways in](#ways-in)
   - [Opening the window](#opening-the-window)
   - [Attaching](#attaching)
   - [Batch mode](#batch-mode)
2. [The window](#the-window)
   - [Menus](#menus)
   - [Walkthroughs](#walkthroughs)
   - [The command bar](#the-command-bar)
   - [The console](#the-console)
   - [The status bar](#the-status-bar)
   - [Panes and docking](#panes-and-docking)
   - [Registers and stack](#registers-and-stack)
3. [Code views](#code-views)
   - [Disassembly views](#disassembly-views)
   - [Source rows](#source-rows)
   - [Branch arrows](#branch-arrows)
   - [The row menu](#the-row-menu)
   - [Data marking](#data-marking)
   - [Bookmarks](#bookmarks)
   - [Heat columns](#heat-columns)
4. [Breakpoints](#breakpoints)
   - [Execution breakpoints](#execution-breakpoints)
   - [Data breakpoints](#data-breakpoints)
   - [Opcode and interrupt breakpoints](#opcode-and-interrupt-breakpoints)
   - [Beam breakpoints](#beam-breakpoints)
   - [Disk breakpoints](#disk-breakpoints)
   - [Conditions](#conditions)
   - [Breakpoint name](#breakpoint-name)
   - [Breakpoint logging](#breakpoint-logging)
   - [The Breakpoints pane](#the-breakpoints-pane)
   - [Breakpoint groups](#breakpoint-groups)
5. [Stepping and history](#stepping-and-history)
   - [Running and stopping](#running-and-stopping)
   - [Controlling the machine](#controlling-the-machine)
   - [The step filter](#the-step-filter)
   - [Stepping back](#stepping-back)
   - [History options](#history-options)
   - [The history timeline](#the-history-timeline)
   - [The network in history](#the-network-in-history)
   - [The call stack](#the-call-stack)
6. [Symbols and source](#symbols-and-source)
   - [Symbol tables](#symbol-tables)
   - [Symbol tips](#symbol-tips)
   - [Symbols for a program that isn't in memory](#symbols-for-a-program-that-isnt-in-memory)
   - [Debug files](#debug-files)
   - [Source documents](#source-documents)
   - [The Symbols pane](#the-symbols-pane)
7. [Memory, watches and heat](#memory-watches-and-heat)
   - [Memory windows](#memory-windows)
   - [Bank prefixes](#bank-prefixes)
   - [Loading and saving binaries](#loading-and-saving-binaries)
   - [Watches](#watches)
   - [The heat map](#the-heat-map)
8. [Devices and logs](#devices-and-logs)
   - [Device panels](#device-panels)
   - [Disk II](#disk-ii)
   - [The disk log](#the-disk-log)
   - [The Mockingboard](#the-mockingboard)
   - [Video and sound logs](#video-and-sound-logs)
   - [Serial and network logs](#serial-and-network-logs)
   - [DOS, memory, interrupt, and device logs](#dos-memory-interrupt-and-device-logs)
   - [The input log](#the-input-log)
   - [The cassette deck](#the-cassette-deck)
9. [Applesoft BASIC](#applesoft-basic)
   - [BASIC breakpoints and steps](#basic-breakpoints-and-steps)
   - [Loading and saving programs](#loading-and-saving-programs)
   - [BASIC in the window](#basic-in-the-window)
   - [Business BASIC](#business-basic)
10. [The Apple ///](#the-apple-)
    - [Addresses in a bank](#addresses-in-a-bank)
    - [The bank, environment, and zero page registers](#the-bank-environment-and-zero-page-registers)
    - [Extended addressing and SOS calls](#extended-addressing-and-sos-calls)
    - [Apple /// panels](#apple--panels)
    - [The debugger in Apple II emulation](#the-debugger-in-apple-ii-emulation)
11. [C programs](#c-programs)
    - [Building and loading a C program](#building-and-loading-a-c-program)
    - [C watches and locals](#c-watches-and-locals)
    - [C expressions](#c-expressions)
    - [C conditions](#c-conditions)
    - [Stepping and the call stack in C](#stepping-and-the-call-stack-in-c)
    - [RC and RS registers and the soft stack](#rc-and-rs-registers-and-the-soft-stack)
    - [C over MCP](#c-over-mcp)
    - [cc65 programs](#cc65-programs)
    - [C debugging limits](#c-debugging-limits)
12. [Pascal programs](#pascal-programs)
    - [Listings and decompiled Pascal](#listings-and-decompiled-pascal)
    - [Labels](#labels)
    - [Pascal steps and breakpoints](#pascal-steps-and-breakpoints)
    - [Pascal panes](#pascal-panes)
    - [Pascal expressions](#pascal-expressions)
    - [Pascal commands](#pascal-commands)
    - [The profiler in a Pascal program](#the-profiler-in-a-pascal-program)
    - [Pascal debugging limits](#pascal-debugging-limits)
13. [Z80 code](#z80-code)
    - [The current processor](#the-current-processor)
    - [Z80 addresses](#z80-addresses)
    - [Z80 registers](#z80-registers)
    - [Z80 breakpoints](#z80-breakpoints)
    - [Stepping, trace, and history for Z80 code](#stepping-trace-and-history-for-z80-code)
    - [Z80 symbols](#z80-symbols)
    - [The Z80 call stack](#the-z80-call-stack)
    - [Z80 cards in the panes](#z80-cards-in-the-panes)
14. [Profiling and trace](#profiling-and-trace)
    - [The profiler](#the-profiler)
    - [The Profiler pane](#the-profiler-pane)
    - [The flame graph and timeline](#the-flame-graph-and-timeline)
    - [The stopwatch](#the-stopwatch)
    - [The instruction trace](#the-instruction-trace)
15. [Projects](#projects)
16. [Command modes and scripting](#command-modes-and-scripting)
    - [Command modes](#command-modes)
    - [GSSquared mode](#gssquared-mode)
    - [WinDbg mode](#windbg-mode)
    - [Output format](#output-format)
    - [Getting help](#getting-help)
    - [Mistyped commands](#mistyped-commands)
    - [Casso commands](#casso-commands)
    - [The debug channel](#the-debug-channel)
    - [MCP](#mcp)
17. [Colors and keys](#colors-and-keys)
    - [Themes](#themes)
    - [Color keys](#color-keys)
    - [Key schemes](#key-schemes)

## Ways in

| Way in | How | Best for |
|---|---|---|
| Batch | `CassoCli debug --machine Apple2e --script steps.txt` | repeatable scripts, tests, CI |
| Debugger window | **Debug > Debugger...**, or start Casso with `--debugger` | manual debugging beside the emulator |
| Debug channel | `CassoCli debug --attach <pid>`, or a separate client on its pipe | tools, editors, attaching to a running program |
| MCP server | `CassoCli mcp`, added to an MCP client's servers | AI assistants, with or without a shell |

The window and the channel share one session: a breakpoint set in either
appears in the other. The channel is documented in
[DebugChannel.md](DebugChannel.md).

### Opening the window

**Debug > Debugger...** (F7) in the emulator window opens the debugger beside
the emulator. `--debugger` on Casso's command line opens the window at start
without moving the foreground or the keyboard focus off the emulator window; the
focus moves to the debugger when you click in it. When the window opens, the
keyboard focus goes to the pane that had it when the window last closed,
including a pane that opens a moment later, such as a second disassembly view or
a device panel, unless you have clicked or typed in the window by then.

**Debug > Restart under debugger** in the emulator window power-cycles the
machine with the debugger open, so [the call stack](#the-call-stack) shows every
call from power-on. With the debugger open, its **Machine > Power cycle** does
the same.

**Debug > Detach** closes the debugger and lets the machine run, resuming it
first if it is stopped. Closing the window closes the debug channel. The
breakpoints are restored when the window opens again.

### Attaching

`CassoCli debug --attach <pid>` runs a script against a running Casso, as
batch mode runs one against a new machine; `CassoCli debug --list` lists the
instances with a channel open. See
[DebugChannel.md](DebugChannel.md#from-the-command-line), and
[DebuggerForAgents.md](DebuggerForAgents.md) for scripts an AI agent runs.

### Batch mode

`CassoCli debug` builds a machine, stops it at power-on, runs the script's lines
and then each `--command` line, and exits after the last one. No step pauses
for input, so a batch run gets the same result every time; `--seed` fixes the
power-on memory pattern, so two runs match byte for byte.

```
CassoCli debug --machine Apple2e --script stop.txt
CassoCli debug --machine Apple2e --disk1 game.woz --command "bpmr C000" --command g --json
```

A script has one command per line. Lines starting with `;` are comments, and
blank lines are skipped except in the line assembler, where a blank line ends
it.

```
; Stop in COUT and list the stack above it.
BP COUT
G
STACK
```

- Every run has the `--max-cycles` budget (default 100,000,000), so a script
  whose breakpoint is never hit ends anyway.
- Guest disk writes go to an in-memory copy unless `--write-disks` is given.
- `--tape file` puts a WAV, AIFF or FLAC recording in the cassette recorder,
  stopped at its start; see [the cassette deck](#the-cassette-deck).
- `--json` prints one JSON record per reply and stop, in the format the debug
  channel uses.
- `--mode` sets the [command mode](#command-modes) the script starts in, and
  `--output` the [output format](#output-format).

| Exit status | Meaning |
|---|---|
| 0 | every command returned ok or not available |
| 1 | at least one command returned error or unknown |
| 2 | usage error, or the machine, a disk or a tape could not be loaded |
| 3 | the last run ended on its cycle budget |

The commands that act through the emulator, listed under
[controlling the machine](#controlling-the-machine), reply in a batch run that
they are not available.

## The window

The window displays the code around the PC, the registers and flags,
breakpoints, watches, the stack and memory, and has a command box and console
below the code.

Counts of 1,000 or more in the window are written with the locale's thousands
separator. The tip on **Undo** or **Redo** is the change it undoes or redoes,
as "Undo delete all breakpoints".

- **Step**, **Step over**, **Run**, **Run to cursor** and **Pause** run the
  machine. **Follow PC** returns the code pane to the PC. Run to cursor sends
  Casso's `G address` in Casso mode, whatever mode the console is in, since
  GSSquared's `g` doesn't take an address.
- Double-clicking a code line sets or clears its breakpoint. Double-clicking a
  breakpoint in the Breakpoints pane clears it.
- The Address box moves the memory pane. Type over the bytes, or use a write
  command at the console such as AppleWin's `MEB 0300 A9`, to write memory.
- The command box runs any command in the current mode, with the same reply
  batch mode prints.

AppleWin's window commands work in the command box: `.` returns to the PC,
`RET` goes to the return address on the stack, `^` and `V` move one
instruction, `PAGEUP` and `PAGEDN` a pane, and `MD1 addr` (or `MA1`, `MT1`)
moves the first memory window and `MD2`, `MA2` and `MT2` the second; the
address is an expression. `CODE`, `DATA` and `CONSOLE` bring the disassembly,
a memory window or the console forward, and `CODE2` and `DATA2` open the second
view. The screen views (`TEXT`, `HGR` and their forms) and the appearance
commands (`BW`, `COLOR`, `FONT`) are not available; the emulator window
displays the screen.

Ctrl+F opens a find bar over the pane with the keyboard focus, as Visual Studio
Code's does: the console, a source document, the disassembly, an event log, or
a list pane (Breakpoints, Watches, Stack, Call stack, Trace, BASIC program,
Symbols, Bookmarks, Data ranges). From any other pane it opens over the
console. The search button on the disassembly's bar opens the same find bar.
In a list it searches the text of the visible columns of the rows that pass the
filters, and selects the match's row. One pane has the bar at a time. The bar has the text to find, then toggles for
match case (Aa), match whole word (ab) and regular expression (.*), the match's
place among all of them ("2 of 5"), up and down arrows for the previous and
next match, and a close button. With no toggle on, the text is found as a plain
substring, ignoring case. Enter and F3 find the next match, Shift+Enter and
Shift+F3 the one before, and Escape closes the bar.

In a disassembly view, while the machine is stopped, the find searches every
line of the address space, not only the rows on screen: the address, the
bytes, the label and the instruction with its symbols, each while its column
is visible, and with source rows on, the source line above an instruction.
The operand and result column isn't searched, since its values are worked
out for the rows on screen alone. A match is brought into view and selected,
and Enter walks the matches round the end of memory. The lines' text is made
once the machine has been stopped for a moment with no step, so it costs
nothing while you step; until then, and while the machine runs, the find
searches the rows on screen.

In the Trace pane, typing searches the rows already read, as in any list. Enter,
F3 and the down arrow search all of history from the selected row toward newer
instructions, and Shift+Enter, Shift+F3 and the up arrow toward older ones,
rebuilding from history the rows not rebuilt yet. The search runs in the
background on all of the host's cores, and the debugger and the machine go on
running. While it runs, the bar shows "Searching... 40%". The match is
selected and scrolled to, and the bar shows its cycle ("Match at cycle
1,234,567") in place of a count, since counting every match would replay all
of history. A search stops at either end of history rather than going round,
and the bar shows "No more matches back to the start of history" or "No more
matches up to the newest instruction". Escape stops a running search, and the bar shows
"Search canceled"; the next Escape closes the bar, and closing the bar
stops the search too. The match case, whole word and regular expression
toggles apply, and only the visible columns are searched, with the text in the
rows.

### Menus

- **File**: Open source file..., Open symbol or debug file..., Unload symbol
  file (a row for each loaded symbol or debug file, which clears its table as
  `SYM<table> CLEAR` does), Load breakpoints..., Save breakpoints..., Save
  trace..., Load file into memory..., Save memory to file..., Load BASIC
  program..., Save BASIC program..., Open project..., Save project as...,
  Project settings..., Debug projects (a row for each open project) and
  Close.
- **Edit**: Copy, Select all, Find, Find next and Find previous.
- **Machine**: Reset, Power cycle, and Reboot.
- **View**: every pane, in sections divided by separators. The code first:
  the disassembly views and the source files, each a submenu, then Call stack,
  Breakpoints, Bookmarks and the symbol tables. Then the machine's state and
  memory: Registers, Stack, Watches, the memory windows' submenu, Data ranges
  and the heat map's panes. Then Console, Trace, Profiler and the **Logs**
  submenu, then the **Device panels** submenu, and last **Reset window
  layout**. Each pane's key is beside it; see [key schemes](#key-schemes).
- **Debug**: Run, Break and Detach; Step into, Step over, Step out, Run to
  cursor, Run one frame, Show beam on screen and Show next statement; Step back
  into, Step back over, Step back out, Reverse continue and Go live; Step by
  source line, Trace and Step filters....
- **Tools**: Keyboard scheme, Theme and Options....
- **Help**: Walkthroughs.

What the colors mean is behind each pane's info button; see
[color keys](#color-keys).

### Walkthroughs

The first time the machine is paused with the debugger open, a welcome card
offers a tour of the window. **Take the tour** steps through each part of the
window with a card beside it, and a pane behind another tab comes to the front
for its card. A card about a menu opens the menu, and its submenu where the
card is about one, and the profiler's card opens the profiler and closes it
again after. The heat map's cards open the range set list, and a byte's tip
and menu. **No thanks** closes the card and turns off the walkthroughs that
open by themselves. **Show later** closes it until you open the debugger again
and the machine is paused. **Don't show again** closes it for good.

A short walkthrough opens the first time you go back in time, load a debug file
with source, open the heat map, a log or a device panel, the BASIC program, or
the profiler. A debug file with C debug info opens debugging C, and any other
opens debugging assembly. The first stop in a Pascal program opens debugging
Pascal. Clicking in one of those panes that is already open
counts too, but only while the machine is paused. The tour of
the window includes the cards of going back in time, the heat map, and the logs
and device panels, so those walkthroughs don't open after it. Debugging
assembly, C, Pascal, and BASIC, and the profiler, are tours of their panes. **Help >
Walkthroughs** opens any walkthrough at any time, pausing the machine first if
it's running. **Intro to the debugger** there is the tour of the window. **Tools > Options... >
General** turns off the walkthroughs that open by themselves, and **Reset
walkthroughs** lets each open again.

### The command bar

The command bar below the menu bar has the run and step buttons as icons, and
Trace. Each button's tip lists the command and its key in the scheme in force.
A command with two keys has the first in its tip and menu row. Both work, and
[the key tables](#key-schemes) list them.

Drag the bar's grab handle to move it along its edge or, pulled well away, to
float it in a separate window, icons alone. While it is dragged, the bar lifts
off its place, raised over a shadow. Dragged back over any edge of the window,
a floating bar snaps into that edge, which makes room for it, and slides along
it with the pointer until the button is released; a long bar also snaps into
the edge its far end is dragged up to. Its place is saved between sessions.

### The console

The console has a toolbar with **Dialect**, which sets the
[command mode](#command-modes) the console and the memory Address box read.

The command box completes as PowerShell does. Tab completes the command word
from the current mode's commands, and pressing it again steps through the
other matches; Shift+Tab steps back. Where nothing completes, Tab moves the
focus to the next stop, as it does from an empty box. The newest earlier line that starts with
what is typed appears in gray, and Right arrow at the end of the line takes it.
F8 steps back through the earlier lines that start with what is typed, and F7
lists the earlier lines to pick from, above the command line with the newest
at the bottom. A line too long for the list ends in an ellipsis and is drawn
whole while it is highlighted.

`CLS`, or `CLEAR`, clears the console's output, in every command mode and
with or without the mode's prefix, as does Ctrl+L in the command box or
**Clear** on the output's context menu. The command box and its earlier lines
are left as they are.

`UNDO` takes back the newest console line that changed the registers or
memory, such as `R A 12`, `MEB 2000 AA` or `F 2100:2103 55`, and `REDO` puts
it back. Either takes a count, as in `UNDO 3`, and works in every command mode
with or without the mode's prefix. Only lines typed in the console are undone;
undo a pane's edits with that pane's **Undo** and **Redo**. Running the machine
clears what can be undone, since the old values are out of date.

Every command that changes breakpoints, watches, memory, registers, flags,
symbols, disks or settings prints one line about what changed, such as
"Removed breakpoint 3 (exec C000)" or "Removed watch 0 (0400)".

An action taken in the window prints nothing in the console unless it fails,
or unless its reply is what it produces, as a search's matches are. **Show UI
actions as commands** on the console output's context menu prints each action
as the command that does the same, with its reply.

A file that a console line mentions, such as the file `SYM LOAD`, `BLOAD`,
`BSAVE` or `BPSAVE` read or wrote, is a link with the file's name in place of
its full path. Its tip shows the full path, and a click on it opens a new File
Explorer window at the file's folder with the file selected. When a debug project
opens, the console shows "Opened the disk project for demo.dsk: 3 breakpoints",
where "project" is a link to the `.cassoproj` file. The debug
channel and batch mode write the full paths, without links.

### The status bar

A status bar runs along the bottom of the window. From the right:

- **Text size**, as a percentage. Clicking it opens a slider from 50% to 300%
  in steps of 10%, the same size Ctrl+Plus, Ctrl+Minus and Ctrl+wheel set.
  A click anywhere else, or Escape, closes the slider; the arrow keys move it
  while it is open. The size is saved and restored the next time the
  debugger opens.
- **Ln, Col**, the line and column of the cursor in the source document last
  used, for example `Ln 12, Col 5`. The column is the caret's on the focused
  line, and 1 on a line the keys moved to. It is blank while no source line
  is focused.
- **Step by source line** or **Step by instruction**, the unit the step
  commands go by. Clicking it switches between the two, as
  **Debug > Step by source line** does.
- **History full**, the share of the reverse-execution memory budget the
  history uses, with a meter that is green while empty and blends smoothly to
  blue as it fills. A full budget is not a fault: the oldest snapshots make
  room for new ones. The text is "History off" while history recording is off.
- **Begins at**, the time of day the history begins at, in your regional time
  format, then in parentheses the emulated time since the machine started, for
  example `Begins at 10:42:07 PM (0.0 s)`. Once the budget is full the oldest
  snapshots are dropped to make room, so both times move forward as the
  machine runs.
- **The current processor**, on a machine with a Z80 card. Clicking it opens a
  menu of the two. See [the current processor](#the-current-processor).
- **Scanline:cycle**, where the video beam is, in decimal and then in hex
  as `VIDEOINFO` prints it, for example `192:1 ($0C0:01)`. Clicking it turns
  **Show beam on screen** on and off.
- **Speed**, the emulator's: 1x, 2x or Maximum. Clicking it opens a menu of
  the three, which sets the speed as the emulator's speed menu does.
- **The debug projects open**, for the machine, the disk last booted, and the
  program last started. Clicking them opens [their menu](#the-project-menu).
- At the left, **Replaying history** while a reverse command or a seek is
  replaying history to get to its point. Once a reverse run, a step back over
  or a step back out has searched for longer than about 200 ms, the note adds
  how much of the history it has covered. Escape or Pause stops the search,
  and the machine stops at the last position the search got to, with
  **Stopped** in the history band. The window responds throughout; commands
  typed meanwhile run once the replay ends.

### Panes and docking

Every pane can be moved. Drag a tab onto the drop zones that appear to dock it
beside another pane, against an edge of the window, or as a tab of another
group; drag a divider to resize. A tab dragged out of the window floats in a
separate window. Every pane, docked or floating, has a close button; the
**View** menu lists every pane and brings the chosen one back where it was,
docked or floating. Right-click a pane's tab or title bar, or press Shift+F10,
for **Dock to**, which offers each edge, each group, Float and Auto hide; a
right-click over a pane's content opens only the content's menu, if it has one; Alt+Shift with an
arrow key moves the focused pane. The pin on a pane's title bar hides it too.
An auto-hidden pane is a tab on the window's edge: click it and the pane
slides out over the others, click it again or anywhere else and it slides
back; the tab is marked when its pane has new output. A slid-out pane has a
title bar: its pin docks the pane back where it was, and dragging it docks the
pane wherever it is dropped. The arrangement, including floating windows and
the monitor each is on, is saved between sessions, and **View > Reset window
layout** restores the default layout. Panes that start closed, such as the
logs, are closed again.

There are two default arrangements. On a landscape monitor, the logs open in a
column between the Disassembly and the memory windows. On a portrait monitor, or
in a window taller than it is wide, they open in a band across the bottom. The
large device panels, such as **Mockingboard** and **Video**, and the
**Profiler** open as tabs beside the logs. The small panels, such as **Speaker**,
open in a strip under the Disassembly on a landscape monitor, and as tabs beside
the logs on a portrait monitor.

The panes are the disassembly, the source, the console, registers,
breakpoints, watches, the stack, the call stack, the trace, the heat map, up to
four memory windows, and one panel for each device the machine has. The View
menu also opens these, which stay closed until first opened:
[Symbols](#the-symbols-pane), [Bookmarks](#bookmarks),
[Profiler](#the-profiler-pane), [Data ranges](#data-marking),
[Heat map ranges](#ranges), [BASIC program](#basic-in-the-window) and
[the logs](#devices-and-logs).

### Registers and stack

Under the registers, **Cycles** is the CPU's count since power-on and **Trip**
the count since the trip count was last reset, by **Reset trip count** on
either row's menu or by `RCC`; the total is never reset. **Last branch** is
the last instruction that sent the PC elsewhere, a taken branch, a jump, a
call, a return or BRK, and where it went, as `$8759 → $8751`; its menu has
**Go to branch** and **Go to target**. While the machine is stopped, a click
or a double-click on a register's value opens a box over it for a new value,
PC's among them, and the stack pane's menu has **Push byte...**, **Pop byte**
and **Pop word**, which run `PUSH`, `POP` and `PPOP`.

## Code views

### Disassembly views

Each disassembly view's toolbar has check boxes for its viewing options, as
Visual Studio's: Show address, Show code bytes, Show source code, Show symbol
names, Show line numbers and [Show heat](#heat-columns). Source and line
numbers are offered once a debug file maps the code. All start checked; the
choices apply to every view and are saved. Show source code's tip lists the
ways to get source while no source is available, and Show symbol names' tip lists where
the symbols came from. **Tools > Options...** has a Disassembly page with a
check box for every option (the ones above, Show operand values, Show pointers,
Show branch arrow and Show colon after address), **While source is visible, dim** (Source lines, Disassembly
lines or Neither), and a Preview. **View > Disassembly** opens another view.

- Hovering a disassembly view's breakpoint column draws a gray breakpoint on
  an instruction's row or the source line representing it, where a click sets
  one. The PC's yellow arrow is to the right of the breakpoint's dot, never
  over it.
- The Label column is fitted to the labels again whenever symbols or a debug
  file load, in place of a width it was dragged to or a project saved.
- With source rows, the view counts only the instructions whose rows are in
  view: a stop on one below them brings the view to put the PC in the middle.
- While a C program is loaded, a stop with the PC within two lines of the top
  or bottom row of the view that follows it also puts the PC in the middle.
  Loading the program puts the PC in the middle at once.
- While paused, dragging the PC's yellow arrow to another instruction sets the
  PC there without running anything, as **Set next statement** on a row's
  context menu does.
- A drag selects text across the columns; a Ctrl+drag selects only in the
  column it began in.
- While the machine runs, the view following the PC isn't moved to the PC for
  five seconds after the wheel, the arrow keys or the scroll bar last scrolled
  it, or while its row menu is open, so the code around can be read. It then
  follows the PC again, with the PC in its middle. **Follow PC** brings it
  back at once.
- A disassembly row starts at the PC, at each symbol's address and at the
  target of each branch, jump and call the machine has executed, where a
  decode from the row before would run over that address. The bytes before
  it are listed as data.
- The tips over a symbol, a branch arrow or a heat cell in a code view or a
  source document open at once, without the hover delay.
- A code view's scroll bar covers the whole address space. The top of the
  puck is the first address in view and its length the addresses in view, so
  dragging it moves the view anywhere in memory; the arrows scroll an
  instruction and the track a view's worth.
- Right-click a symbol in a code view or a source document for **Go to
  definition**: the source line that defines it opens in its document, or,
  without a debug file that maps it, its address comes into view in the
  disassembly. A constant has no definition to go to.

### Source rows

With source displayed, each source line sits on a row above the code it
produced, and the row represents the first instruction under it: its
breakpoint, the PC's arrow and the branch arrow are on the source line, and a
click in its breakpoint column sets or clears the instruction's breakpoint. A
line that produced one instruction shows the instruction's operand and result in
their column, before the line's comment. A macro or a C line shows them on its
instructions' rows. A source line shows the heat of the instructions it assembled
to; see [heat columns](#heat-columns).

### Branch arrows

The branch arrow at the PC is in the PC's yellow when the current flags take
the branch, and gray when they do not. Its tip is "This branch will be taken"
or "This branch won't be taken", or "jump" or "call" for a JMP or JSR, and
the row where the branch goes is in the accent color. A dotted arrow marks
the branch, jump or call the last step took; its tip is "This branch was
taken". A green row is the line brought into view by Go to, the call stack or
a branch arrow.

Click the PC's arrow to go to where it points, and the dotted arrow to go to
the branch taken by the last step, even where the two overlap; the next click
on either goes back to the PC. In a source document the click scrolls the
document rather than bringing up the disassembly.

An arrow whose PC row or target is scrolled out of view runs to that edge of
the view, in the disassembly and in a source document, so it can be followed
while any part of it crosses the view. Where the dotted arrow ends at the PC
and the PC's arrow starts there, the two lines reach the PC's row a little apart,
and when both run the same way from the row, the PC's is drawn a lane further
left. A label is cut off short of the arrows' lanes rather than drawn under
them.

### The row menu

A disassembly row's menu has these, each acting on the row, or on the selected
rows when it is among them:

- **Set next statement**, while paused.
- **Mark as bytes**, **words**, **addresses**, **text** or **floats** and
  **Clear data marking**; see [data marking](#data-marking).
- While the heat columns are on, on a row whose bytes were read or written and
  never run, **Mark $60C1-$60FF as data (read or written, never run)** marks
  the run of such bytes around the row as bytes, up to the first byte that ran
  or that nothing touched.
- **Add symbol here...**, which runs `SYM name = addr`.
- **Never step into this routine**, which runs `SKIP` on the routine a `JSR`
  row calls, or on the row's address; the call stack's menu has it for a
  frame's routine. See [the step filter](#the-step-filter).
- **Add bookmark** or **Remove bookmark**, which run `BMA` and `BMC`.
- **Start stopwatch here**, then **Stop stopwatch here** on another row,
  which runs `STOPWATCH start stop`; see [the stopwatch](#the-stopwatch).
- While the machine is stopped, **Call subroutine here**, which runs `JSR`;
  **Edit instruction...**, which assembles an instruction over the row's,
  padded with NOP when it is shorter and, when it is longer, written only
  after a prompt that lists the instructions it covers; and **Replace with
  NOPs**. Neither changes ROM, both write only over the bytes in the rows,
  and **Undo** and **Redo** on the menu put the bytes back and write them
  again.

### Data marking

**Mark as bytes**, **words**, **addresses**, **text** or **floats** and
**Clear data marking** on a row's menu run `DB`, `DW`, `DA`, `ASC`, `DF` and
`X` over the rows' bytes. A drag across rows selects them for these. A range
marked without a name is called after the symbol at its start, or after its
kind and address without a symbol there, and a symbol labels its line. The
commands and their forms are in [Debugger-Commands.md](Debugger-Commands.md).

The bytes a debug file maps to a data directive (`.byte`, `.word`, `.addr`,
`.asciiz`, `.res`, Merlin's `ASC`, `DA` and `HEX`, and the like) are
disassembled as data while the file matches memory: text for a string, words
for a word directive and bytes for the rest, each line under the label of its
symbol. After **Clear data marking**, or `X`, they are disassembled as code
until the file loads again.

A data line's directive is in italics, and the tip over it shows the reason the
bytes are data: marked by a data directive, or mapped to one by the debug file.
A data line's text runs on across the operand column, and the zero byte or
other control characters that end a string follow its quotes as bytes:
`ASC "SYMBOLS DEMO",$00`.

**View > Data ranges** lists each range marked as data, with **Go to** and
**Delete**. A click on a heading sorts the list by that column, and a second
click reverses the order. The Kind heading's chevron opens a menu of the kinds
in the list, each checked while its ranges are listed.

### Bookmarks

**View > Bookmarks** lists each bookmark's number, address and symbol, with
**Go to** and **Delete**. A click on a heading sorts the list by that column,
and a second click reverses the order. Ctrl+K, K adds or removes a bookmark on the selected
disassembly line, and Ctrl+K, N and Ctrl+K, P go to the next and the previous
bookmark.

### Heat columns

**Show heat** on a disassembly view's bar adds a column after the margin,
filled from a scale for what touched the line's hottest byte most: red to
yellow for a byte run, blue to pale cyan for one read and purple to pink for
one written as data more than it is run, brighter the hotter. A byte nothing
touched is gray. The tip over a heat cell lists the run, read and write
counts of the line's bytes and draws the cell's scale with an arrow at its
level. A source line between the instructions shows the heat of the
instructions it assembled to. The heading's tip shows the scales' definitions.

With the option on, the source view fills a space for each byte, up to four,
ahead of each line's number, over the range of bytes the line assembled to. A C
line that compiled to code in several places, as a loop or an inlined call
does, shows the range with the hottest byte. A C line with no row in the ELF's
line table, because the compiler attributed its code to other lines, has no
heat. The BASIC program pane shows a **Heat** column that colors each line by
how often BASIC began it: hotter for more often, with no color for a line that
hasn't run. A line of several statements, split by colons, has its busiest
statement's color there, and where its statements differ in heat, each is also
tinted in place by how often it ran. Point at such a line and its tints fade
to the usual syntax colors; they come back when the pointer moves off. The tip
over a line or a statement shows the count. **Heat** on a memory window's bar
tints each byte by its heat.

The columns follow [the heat map](#the-heat-map)'s fade or cumulative choice
and read the CPU's address space, and the heat is counted while any of them is
on, as it is while the heat map is visible.

## Breakpoints

Every kind of breakpoint is a row of the [Breakpoints pane](#the-breakpoints-pane)
and of `BPL`. `BPL`, `BPC`, `BPD`, `BPE`, `BPCHANGE`, `BPEDIT` and `BPSAVE`
treat every kind alike; their syntax is in
[Debugger-Commands.md](Debugger-Commands.md). `BPLOAD` runs a script `BPSAVE`
wrote, which replaces the breakpoints with the saved ones. Watches (`W`, `WL`, `WC`) are in
[watches](#watches), the BASIC breakpoints in
[BASIC breakpoints and steps](#basic-breakpoints-and-steps), and the break on
a read of unwritten RAM in
[reads before written and changed values](#reads-before-written-and-changed-values).

### Execution breakpoints

`BP addr` (or `BPX`) stops before the instruction at an address runs; F9 or a
double-click on a code line sets or clears one. `BP file:line` sets a
breakpoint on the first instruction of a source line, at each place a macro
body line was expanded.
`BP addr addr ...` sets one breakpoint at each address. `BPSAVE`, a debug project
and the `bl` and GSSquared breakpoint lists write all of them, and a source line
breakpoint is written the same way, by its addresses.

A source line that already has a breakpoint with the same condition is not set again: the reply is `breakpoint already set` with `Skipped duplicate breakpoint: #3 at $20FA, $2101, calls.c line 76.` When only some of the line's addresses are set, the new breakpoint has the addresses that are not, and the reply adds `$20FA is already set by breakpoint #0.`

A line with no code moves the breakpoint to the next line that has code, and the reply says so: `Line 97 has no code, so the breakpoint was set on line 98.` A line past the end of the source file is `Line 200 is not a valid line in calls.c.` A line in the file with no code at or after it is `Line 140 is past the last generated code in calls.c.` When the source file can't be read beside the debug file, the second form is used for any line after the last one with code.

An execution breakpoint set by a symbol's name, as `BP COUT`, is a function
breakpoint: its Kind is "Function", `BPSAVE` writes it by name, and when a
symbol load puts the name at another address, the breakpoint moves there. One
set by address is "Breakpoint", a symbol at that address included.

### Data breakpoints

`BPM`, `BPMR` and `BPMW` stop on a read or write, a read, or a write of memory,
after the instruction that made the access unless `BEFORE` is given.
`BPMV addr[,len|:last] value` stops after a write sets a byte of the range to
`value`, and on no other write. `BPR IF expr` stops before any instruction at
which the expression is true, wherever the PC is; the breakpoint dialog's
Condition type sets it.

### Opcode and interrupt breakpoints

`BRK ON` stops on the `BRK` instruction, and `BRKOP op` on any opcode: a byte,
or a mnemonic for every opcode of it on the machine's CPU (`BRKOP JSR` is
`$20`; `BRKOP LDA` is each `LDA`). For the Z80, see
[Z80 breakpoints](#z80-breakpoints). `BRKOP 00` and `BRKOP BRK` are `BRK ON`.
`BRK 1 ON`, `BRK 2 ON` and `BRK 3 ON` add an opcode breakpoint for each
undocumented opcode of that instruction length on the machine's CPU,
`BRK ALL ON` adds all of them plus `BRK`, and `BRK` alone reports which lengths
are on. The length is the one the CPU executes:

- **6502**: the stable undocumented opcodes (`SLO`, `LAX`, the multi-byte
  `NOP`s and the rest) take the length of their addressing mode, and the
  unstable ones (`ANE`, `SHX`, `LAS` and the rest) the length of their operand.
  Only the twelve `JAM` opcodes, which halt the CPU, are one byte.
- **65C02**: every opcode is defined, and the undocumented ones are `NOP`s: 32
  one-byte, eleven two-byte and three three-byte (`$5C`, `$DC`, `$FC`).

`BRKUNSTABLE ON` stops before the undocumented opcodes whose result varies
between 6502 chips, or with what the bus did before them: `ANE` (`$8B`), `LXA`
(`$AB`), `SHA` (`$93`, `$9F`), `SHX` (`$9E`), `SHY` (`$9C`) and `TAS` (`$9B`).
A program that uses one can run on some Apple IIs and fail on others. The stop
is reported with the mnemonic and the address, as "Unstable opcode: SHX at
$0300", and with no breakpoint's id; a breakpoint at the same instruction is
reported instead. The stable undocumented opcodes, such as `LAX` and `SBX`,
run on. `BRKUNSTABLE OFF` turns it off, and `BRKUNSTABLE` alone reports the
setting, which is off by default. A reverse run stops on it too. A 65C02 has no
unstable opcodes, so `BRKUNSTABLE ON` is an error on a machine with one, and
loading a debug project or a `BPSAVE` file that has it skips it there.
`BPC *` clears it with the breakpoints, `BPSAVE` writes it, the debug project
saves it, and opening another machine or loading a machine state turns it off.

`BRKINT ON` stops on an interrupt.

### Beam breakpoints

`VIDEOINFO` reports where the beam is: the scanline (0 to 261) and the cycle
within it (0 to 64), in hex. The status bar shows the same, in decimal and then
in hex. A scanline draws in its last 40 cycles; the 25 before them are
horizontal blank, and scanlines 192 to 261 are vertical blank.

| Command | Effect |
|---|---|
| `BPBEAM line cycle` | stops when the beam gets to that scanline and cycle |
| `BPBEAM VBL` | stops where vertical blank starts, scanline `C0` |
| `BPV line[,len]` | stops when the beam enters a scanline |
| `BPBEAM OFF`, `BPV OFF` | clear the beam position or scanline breakpoint |
| `FRAME [n]` | runs until the beam comes back to where it is, `n` times |

An instruction takes several cycles, so `BPBEAM` stops at the first instruction
at or past the place it was given. It fires once and then clears, as `BPV`
does, and `BPC *` clears it. The Breakpoints pane lists each as a row after the
table's breakpoints. `FRAME` stops early when anything else stops the machine
first, and its frame break goes with that stop.

**Debug > Run one frame**, or F6 in every key scheme, runs `FRAME` in Casso
mode whatever the console's mode. **Debug > Show beam on screen** marks the
beam on the emulator's screen while the machine is stopped: its scanline is a
red line across the picture, and the cycle it is on a bar across that line. A
beam in horizontal blank is marked at the left edge, and one in vertical blank
along the bottom edge.

The beam also determines what a read returns when nothing drives the data
bus. On the ][, ][+ and //e, a read of an unused I/O address or of a display switch ($C050 to $C05F)
returns the byte the video scanner fetched from main memory on that cycle, as
real hardware does, so a program that polls for a byte it placed in screen
memory (vapor lock) syncs to the correct scanline. In blanking the scanner
fetches as well, from the addresses the hardware's counters produce, which in
horizontal blank are the row's screen holes. On the //c a read returns the last
value on the bus.

### Disk breakpoints

`BPDISK` stops on what the Disk II controller does: a sector read, an address
field, a head move, a write, a DOS 3.3 sector, a ProDOS block, a call to RWTS
or to ProDOS's disk driver, the motor, a drive select, and a disk going in or
out. It is a Casso command, `/bpdisk` in Monitor mode, `bpdisk` in GSSquared
mode and `!bpdisk` in WinDbg mode. `D1` or `D2` before the event limits it to
one drive; numbers are hex, and `*` matches any. On a machine with two Disk II
cards, a breakpoint without a drive is for both, and `D1` and `D2` are the main
card's drives. A slot before the drive, `S5` for slot 5, limits the breakpoint
to that slot's card. The slot must have a Disk II card. The breakpoint
dialog's **Drive** list shows each card's drives. An Apple /// also has `D3` and
`D4`: `D1` is the built-in drive, and `D2` to `D4` are the external ones.

| Example | Stops |
|---|---|
| `BPDISK READ 11 0` | after the instruction that reads the checksum nibble of track $11's physical sector 0 |
| `BPDISK READ 11 0 PASSED` | the same, and also on a data field the program's search passed over |
| `BPDISK ADDRESS 11 * FE BADSUM` | after an address field of track $11, volume $FE, whose checksum is wrong (`WRONGTRACK`: one whose track is not the head's) |
| `BPDISK HEAD T 11` | when the head arrives on track $11 (`QT 44` in quarter tracks, `HALF` on any half track, `BUMP` on a step against the end stop) |
| `BPDISK WRITE`, `BPDISK WRITE 11 0`, `BPDISK WRITE BLOCKED` | on entering write mode, on a data prologue written after track $11 sector 0's address field, and on a write a write-protected disk drops |
| `BPDISK DOS 11 5` | when DOS 3.3's logical sector 5 of track $11 is read, through the physical sector it is stored in |
| `BPDISK BLOCK 7` | when both halves of ProDOS block 7 are read on one visit to its track |
| `BPDISK RWTS 11 5 READ` | before RWTS's first instruction, when its IOB's request is that track, sector and command |
| `BPDISK DRIVER BLOCK 2 WRITE` | before the ProDOS driver's first instruction, for that block and command |
| `BPDISK MOTOR ON` | when the motor starts (`OFF` when it is switched off, `STOPPED` when it stops a second later) |
| `BPDISK SELECT` | when the drive selected changes (`EVERY` on each selection) |
| `BPDISK D2 INSERT`, `BPDISK EJECT` | when a disk goes into drive 2, or out of either |
| `BPDISK S5 D1 READ 11 0` | the first example, for drive 1 of the Disk II card in slot 5 |

Custom marks follow the event: `ADDR D5 AA ?? DATA D5 AA AD` matches fields with
those prologues in place of the standard ones, and `SECTORS 13` reads a 5-and-3
data field after custom address marks. `IF` adds a [condition](#conditions), as
on any breakpoint. The Breakpoints pane has "Disk event..." on its New menu.

**The stop.** A disk breakpoint stops at the instruction boundary after the
event, as a data breakpoint does; an RWTS or driver breakpoint stops before the
routine runs. The report shows the event, the track, sector and volume of the
field, the address and data checksums as stored and as computed, the three
nibbles after the data field, the head's position, the motor, and the
addresses of the instructions that found the address prologue, the data
prologue and the checksum nibble:

```text
Disk breakpoint #3: sector read, track $11 (17) sector $00 volume $FE, drive 1, 16-sector
  address checksum $EF, expected $EF; data checksum $2C, expected $2C; epilogue DE AA EB
  head on track 17 (quarter track $44), motor on; read by $B925, address field found by $B94F, data field by $B8E1
```

A breakpoint or data breakpoint that stops at the same boundary reports its
reason, with the disk report after its line.

**Which reads count.** RWTS and the boot ROM search for a sector by reading
every field that passes, so most data fields go by unread. A data field counts
as read when the instruction that read its checksum nibble is not the one that
found its address field: the search loop that passes a field over reads both
in one place, and the read routine reads the data in another. `PASSED` counts
the fields passed over as well.

**Disk values.** Any expression (an `IF`, `CALC`, an address) can read
`DISK.DRIVE`, `DISK.QTRACK`, `DISK.QTRACK1`, `DISK.QTRACK2`, `DISK.MOTOR`,
`DISK.WRITING`, `DISK.PROTECTED`, `DISK.INSERTED`, and `DISK.ADDR.TRACK`,
`DISK.ADDR.SECTOR` and `DISK.ADDR.VOLUME`, the selected drive's last address
field with a good checksum ($FFFF until one is read). `DISK.QTRACK` is where
the head is; `DISK.ADDR.TRACK` is the track written on the disk, which a
copy-protected disk can make differ. `DISK.ATRACK`, `DISK.ASECTOR` and
`DISK.AVOLUME` are older names for the address field's values. They come from the
controller, never through the bus, so reading them changes nothing, and they
take precedence over a program symbol of the same name. An Apple /// also has
`DISK.QTRACK3` and `DISK.QTRACK4`. On a machine with no
Disk II they are unknown. They are the main card's, except in the `IF` of a
disk breakpoint, where they are the values of the card with the event.

```text
BPDISK MOTOR ON IF DISK.QTRACK == 0
CALC DISK.ADDR.TRACK
```

**RWTS and driver breakpoints follow their vectors.** DOS 3.3 can be loaded at
other addresses, and a program can patch RWTS or install a replacement, so
`BPDISK RWTS` stops at the routine the `JMP` at $03D9 leads to, and
`BPDISK DRIVER` at the routine slot 6's device vector points to ($BF1C for
drive 1, $BF2C for drive 2) once ProDOS's global page begins with its `JMP`.
The routine is looked up again whenever a vector's bytes change. Until the
vector has a target the breakpoint is unresolved, which `BPL` and the pane's
Address column indicate, and it stops on nothing. A call that does not go
through the vector, as DOS's calls through $B7B5 do, stops at the routine too.
SOS uses neither vector, so on an Apple /// these breakpoints are unresolved
outside its Apple II emulation.

**The head.** Casso's stepper moves the head in half-track steps, so a head
breakpoint matches whole and half tracks only; a `QT` range matches whatever
positions in it the head arrives at.

**Reverse continue** stops on disk breakpoints of every kind, at the boundary a
forward run stops at, including a sector whose reading began before the
snapshot the replay starts from. Replays count no hits.

**Not yet.** Three kinds are deferred until the disk inspector's preservation
work:

- **A nibble sequence with `??` wildcards.** What a protection check reads
  depends on where the latch frames the bits, which the inspector displays and
  searches; built here, it would be a second matcher that ignores framing.
- **A field passing under the head with no CPU read.** It depends on where each
  field lies on the track, which the inspector's analyzer finds.
- **A latch read during the motor's spin-up.** The spin-up window is a
  constant taken from AppleWin's model, while real cards vary up to about three
  times as long, so the breakpoint would stop on an approximation.

The [disk log](#the-disk-log) lists the same events as they happen, whether or
not a breakpoint is set.

### Conditions

`BP`, `BPX`, `BPM`, `BPMR`, `BPMW`, `BPMV`, `BP file:line`, `BRKOP`, `BRK ON`,
`BRKINT ON`, `BPDISK`, `BPBASIC`, `BPBASICVAR` and `BRKBASIC ON` take a
trailing `IF` and an expression over registers, flags, symbols and memory,
where `*addr` reads a byte:

```text
BP Loop IF X == 3 & *PTR != 0
BPMW 400 BEFORE IF Y = 2
```

The expression is evaluated only when the address or the access hits. A false
one neither stops the machine nor counts a hit; a true one stops, and the stop
line shows the expression and its value. On a data breakpoint, `ACCESS` and
`VALUE` are the address and byte of the access. An expression is checked as it
is set, so an unknown symbol or a read of an I/O address is an error then, not
at the first hit.

An expression has `+ - * / %`, `& | ^ ~`, the shifts `<< >>`, `! && ||`, the
comparisons `== != < > <= >=`, and parentheses. Numbers are hex; `0n10` is decimal. A condition
typed in a dialog reads numbers as the console's mode does. A register is
`A`, `X`, `Y`, `P`, `S` or `PC`, in either case, whether or not a symbol or a C
variable has the same name; a symbol is its address; `*addr` is the
byte at an address, and `<` and `>` before a value are its low and high byte.
After a value, `.b` is the byte at that address and `.w` the word there, as in
a watch, so `count.b == 5` compares the byte at `count`. A watch also takes
`.s` for the text there; an expression doesn't, since text isn't a number.
`P.C`, `P.Z`, `P.I`, `P.D`, `P.B`, `P.V` and `P.N` are the flags, each 0 or 1:

```text
BPR IF P.C && A >= 80
BP COUT IF *FB == 0
```

While a C program's debug info is loaded, a condition that has a C variable
in it, other than a register letter alone, is a C expression, with C's numbers and operators: see
[C conditions](#c-conditions).

### Breakpoint name

After `BPNAME 3 "Loop top"`, breakpoint or data breakpoint #3 has that name, and
`BPL`, the Breakpoints pane's Name column and the channel use it in place of
the default; `BPNAME 3` with no name returns it to the default. In the pane,
F2 or Rename on the row's menu edits the name in place, and Ctrl+Z undoes it
as it undoes the pane's other changes. A double-click on a row goes to the
breakpoint's source line, or to its address in the disassembly. The name
survives `BPEDIT`. `BPSAVE` doesn't write the name, so its script is one
AppleWin reads.

### Breakpoint logging

After `BPLOG 3 "A={A} count={count.b}"`, each hit of breakpoint #3 writes a
line to the console, with each expression in braces evaluated at the hit, as
`Breakpoint #3: A=$42 count=$07`, and then stops. `BPLOG 3 GO "..."` writes the
line and runs on, as Visual Studio's Continue execution does, and `BPLOG 3
CLEAR` removes the message. The Breakpoints pane's When hit column lists the
message, and the debug project saves it. The breakpoint dialog sets the message and Continue
after logging, which is `GO`.

In `CassoCli debug`, each message is printed after the line whose run wrote it,
before the stop; with `--json`, as `{"type":"log","text":"Breakpoint #3: A=$42"}`.

`BPLOGS [n]` lists the last n messages, 20 by default, of the last 1000
written. A debug channel client whose hello sets `"logs":true` receives each
one as a `log` notification ([DebugChannel.md](DebugChannel.md)); the MCP
server's `breakpoint_messages` tool lists them with `BPLOGS`.

### The Breakpoints pane

The Breakpoints pane's **New** drop-down lists Execution's types (Address,
Source line, Condition, Opcode, BRK, BRK on interrupt, Unstable opcodes) and
the Memory, BASIC and Hardware submenus. **Delete all** opens a confirmation with Delete and Cancel first. A
type with fields opens the breakpoint dialog on it, sized to those fields;
BRK, BRK on interrupt, Unstable opcodes, Reading uninitialized memory and BASIC
errors have none, so they are set or cleared at once and checked while on, and
**Edit...** on the row adds a condition. **Unstable opcodes** is unavailable on
a machine with a 65C02. Every type that is a row of the table takes a
condition, and the info tip after the Condition label lists what it can use,
with examples; the tip stays open while the pointer is over it or its tip, or
while it has the focus. **Source line** takes a file of the loaded debug file
and a line number in it, and is offered only while a debug file is loaded.
Every type but Reading uninitialized memory and Unstable opcodes has **Log message**, which sets `BPLOG` (see [breakpoint logging](#breakpoint-logging)),
and **Don't break**: a hit is counted, and logged when there is a message,
and the machine runs on. The Breakpoints pane marks such a breakpoint's hit
count "(don't break)".

A field is checked when the focus moves off it, and OK checks the whole
breakpoint first, against the debugger's symbols and breakpoints: a definition
that does not parse, a number out of range, an unknown name in the condition,
or an execution breakpoint already set is reported under the fields, and the
dialog stays open. While C debug info is loaded the Condition field also takes a C expression;
see [C conditions](#c-conditions). The Address field takes an address, a symbol or a range, as
`300:3FF` or `300,100`; Memory's Address has Read and Write on one line, and
Value takes a range. A Disk event has a field for each of its arguments, the
volume in decimal, and the address and data prologues and the 13-sector format
for the events that read or write a field; the info tips after Disk event and
Stops at list the events and the positions.

Reading uninitialized memory, unstable opcodes, a video line and a beam position
are rows of the pane after the table's breakpoints; unchecking or removing one
runs `BRKUNINIT OFF`, `BRKUNSTABLE OFF`, `BPV OFF` or `BPBEAM OFF`, and a read
before written is listed as counting from the next power cycle until the heat
map tracks writes.

The Kind, Trigger and File headings each have a chevron that opens a menu of
the column's values, each checked while its breakpoints are listed. Clearing a
check hides those rows at once and the menu stays open, as File Explorer's
does. A filtered heading shows a funnel, and **Clear filter** on its menu lists
every row again. Hiding a column clears its filter. The filters last until the
debugger window closes.

### Breakpoint groups

As in Visual Studio, breakpoints can be put in groups, each with a name.
A breakpoint or a data breakpoint is in at most one group, and a group
exists while something is in it. A group's name matches without regard to
case and is displayed as first typed.

While any group exists, the Breakpoints pane lists the breakpoints in no group
first, then each group under a heading with its name and how many breakpoints
it has; a click on a heading collapses or expands it. A row's **Add to
breakpoint group** submenu shows each group and **New group...**, and acts on
every selected breakpoint; **Remove from group** takes them out. A heading's
menu has **Enable all**, **Disable all**, **Rename group...**, **Ungroup**,
after which the breakpoints are in no group, and **Delete group and its
breakpoints**, after a confirmation. Each is one step on the pane's undo list.

| Command | Effect |
|---|---|
| `BPGROUP` | List each group and its breakpoint ids |
| `BPGROUP name #[,#...]` | Put breakpoints in a group, making it; a name with spaces is quoted |
| `BPGROUP ! #[,#...]` | Take breakpoints out of their groups |
| `BPGROUP ENABLE name`, `BPGROUP DISABLE name` | Enable or disable every breakpoint in a group |
| `BPGROUP RENAME old new` | Rename a group |
| `BPGROUP UNGROUP name` | Take every breakpoint out of a group |
| `BPGROUP DELETE name` | Delete a group and its breakpoints |

The debug project saves each breakpoint's group, and a breakpoint is in the
same group after `BPEDIT`. `BPSAVE` writes AppleWin's script, which has no
groups.

## Stepping and history

### Running and stopping

| Command | Effect |
|---|---|
| `G` | runs until something stops it |
| `G addr` | runs until the PC gets to `addr` |
| `addrG` | sets the PC to `addr`, then runs |
| `T [n]` | steps into `n` instructions (default 1) |
| `P [n]` | steps over `n` instructions, running a `JSR` to its return |
| `RTS [n]` | steps out of `n` subroutines |
| `FRAME [n]` | runs `n` video frames (default 1), 17,030 cycles each |

The debugger window's console prints a line for each stop, whether the
breakpoint was set in the console, in the window or by a debug channel client.
The status bar shows the same line. A step, a run to an address and a run that
used up its budget print no line. A stop shows the breakpoint, its name and what
it was set on, then what happened:

```text
Stopped: Breakpoint #3 "draw loop" at $1205 (DRAWSPR)
Stopped: Breakpoint #4 at $1205, game.c line 42
Stopped: Breakpoint #5 at $1205 (DRAWSPR) if X > 5
Stopped: Breakpoint #6 on opcode $6C, at $1205
Stopped: Data breakpoint #2 "score" on write of $0400-$04FF: wrote $05 to $0412, by $1203
Stopped: Beam position, scanline $54, cycle $30, at $1205. Breakpoint removed.
Stopped: Scanline $54, at $1205. Breakpoint removed.
Paused at $1205
```

`CassoCli debug` prints the line without `Stopped:`, and prints one for a step
too, such as `Step at $0302`. In the Monitor output format a
stop prints the register line first. The whole list, with `PAUSE` and
`BUDGET`, is in [Debugger-Commands.md](Debugger-Commands.md); the window's
buttons and keys run the same commands (see [key schemes](#key-schemes)).

In Monitor mode, `addrG` first pushes the Monitor's return address ($FF69), as
the Monitor's `G` does, so a program that ends in `RTS` comes back and stops
there as a run to, rather than running on into the ROM. That stop stays armed
until the program gets to it, through any breakpoint or step along the way;
another Monitor `addrG`, a reset or a machine change replaces or clears it.

In Monitor mode, `addrS` steps one instruction from `addr`, and a bare `S`
steps one instruction from the current PC, as the Monitor does after the
first `S`.

`SRC ON` makes every step command step by source line; see
[source documents](#source-documents).

### Controlling the machine

These do what the menu command of the same purpose does, so a reset or a disk
change is in history as the menu's is. They act through the emulator, so a
batch run replies that they are not available.

In the past, a reset, an insert or an eject discards the history after that
point with no question, and the reply shows the line
`The Wayback Machine discarded its history after this point.` If the history
can't be discarded, the reply is an error and the change isn't made. A disk
that is older than its file afterward doesn't go over the file: a 5.25-inch
disk is saved to a new file, and a hard disk or 3.5-inch disk is in memory
until it's saved to one.

A change to memory or the registers made in the past also discards the history
after that point, but there is a question first. For a command typed in the
console, the question is a line in the console. Type `Y` to discard the history
and make the change, or `N` to cancel the change. Typing another command also
cancels the change, and that command runs. For a change made in a pane, such as
Memory or Registers, the question is a message box over the debugger.

| Command | Effect |
|---|---|
| `RESET`, `RESET POWER` | resets the machine as its reset key does, or power cycles it |
| `PASTE "text"` | types the text as Edit > Paste does; `\n` is a return, and `\t`, `\"` and `\\` are a tab, a quote and a backslash |
| `PASTE` | reports the characters pasted that the guest hasn't read yet |
| `DISK INSERT [D1\|D2] file`, `DISK EJECT [D1\|D2]` | inserts or ejects a disk, drive 1 by default. An Apple /// also has `D3` and `D4` |
| `SCREEN` | lists the text screen as displayed, 40 or 80 columns |
| `SCREENSHOT [file]` | saves the machine's picture as a PNG file, by default `casso-screenshot-` and the date and time in the current directory |
| `EXIT [KEEP\|REPLACE\|ASK] [COPY\|DISCARD\|FAIL]` | closes Casso, as File > Exit does. `KEEP` or `REPLACE` keeps or replaces the machine state an earlier session saved, with no prompt, and `ASK` prompts first. The second choice is for a disk whose changes can't be saved to its file: `COPY` saves it to a new file, `DISCARD` closes and the changes are lost, and `FAIL` returns an error with Casso open. Without it, the console opens a dialog, and a debug channel client gets `COPY` |

A paused machine doesn't read the keyboard, so the text `PASTE` types stays in
the paste buffer until the machine runs again.

### The step filter

`SKIP name`, `SKIP addr` or `SKIP first.last` adds a routine to the step
filter: a step into its `JSR` runs the call and stops after it, so stepping
never lands inside `COUT` and its like. `SKIP` lists the filter, `SKIP - name`
removes an entry and `SKIP CLEAR` empties it. **Debug > Step filters...** lists
the routines a step goes over, each a symbol, an address or a range as `SKIP`
takes it; one is added on the last row and deleted with Delete or its row's
menu. **Never step into this routine** on a disassembly row's menu or the call
stack's menu adds one.

An interrupt taken during a step over or a step out runs to its `RTI`
without ending the step, which then goes on from where the interrupt came
in: `P` on a `JSR` with an interrupt pending runs the handler, then the call,
and stops after it. A breakpoint in the handler stops there. A step into stops
on the handler's first instruction.

A step out ends when the innermost call on record returns. With call
recording on but no call on record, or with the PC moved since the stop, the
calls on record were made by other code, so the step out ends at the first
`RTS` or `RTI` that raises the stack above where it began. The console and
the status bar show a line about it.

### Stepping back

While history recording is on (see [history options](#history-options)), the
machine can run backward through the history:

| Debug menu | Command | Effect |
|---|---|---|
| Step back into | `T-` | steps back one instruction |
| Step back over | `P-` | steps back over a whole subroutine call as one step |
| Step back out | `GU-` | steps back out to the `JSR` that called the current subroutine |
| Reverse continue | `G-` | runs backward through the history to the latest breakpoint |
| Go live | `LIVE` | returns to where the machine was running |
| Seek | `SEEK -5s`, `SEEK CYCLE n`, `SEEK POS n` | moves to a time back from live (`s` or `ms`), a cycle or a position, as a click on the history band does |

Each mode's forms are in [Debugger-Commands.md](Debugger-Commands.md), and the
keys in [key schemes](#key-schemes): in every scheme, a reverse command's key
is its forward command's key with Alt added. While a reverse command replays,
the status bar shows **Replaying history**; see [the status bar](#the-status-bar).
A change made in the past makes the machine live there.

Reverse continue stops on [disk breakpoints](#disk-breakpoints) and
[BASIC breakpoints](#basic-breakpoints-and-steps) where a forward run does, and
doesn't stop on a [read before written](#reads-before-written-and-changed-values).
[The heat map](#the-heat-map), [the call stack](#the-call-stack), the logs and
[the instruction trace](#the-instruction-trace) follow the machine through
history.

Keys and mouse buttons released while the machine is behind live are released
in the machine when it goes live again; a key pressed down at that point stays
down.

### History options

**Tools > Options...** has a History page. **Record history for stepping
back**, on by default, turns history recording on and off, and **Memory for
history** sets its budget, 64 MB by default. History has a keyframe every ten
frames of machine time by default. Once the budget is full, the oldest part of
the history is dropped. History is recorded at every speed, including Maximum.

### The history timeline

Above the command bar, the history timeline displays small pictures of the
screen at points in the history: the oldest at the left, the live end at the
right, and evenly spaced points between, as many as fit across the window.
Each picture is the screen at a snapshot of history, so the point it marks is
exactly where a click goes. Pictures are drawn in the background, a few a
second and only while the timeline is visible, so an empty cell fills in
shortly; while the machine runs, the points stay put until the live end has
moved on by a whole point. Resting the pointer on a picture displays it full
size beside the timeline. Clicking one moves the machine to that point in
history, stopping the machine first if it is running, and the machine stays
stopped there; clicking the live end goes live, also stopped. The timeline
docks and floats, and its place is restored, as the command bar's is.
Floating, it is as long as it was docked, and dragging either end resizes it.

### The network in history

History covers the Uthernet II in use. What the network sends the card is
stored in history as it arrives, and a step back or a seek replays it from
there. A replay sends nothing to the network and receives nothing from it.
A change made in the past makes the machine live there. Each connection
that matches a socket the program has open at that point stays open, so a
session goes on without connecting again. A connection the other end has
closed since reads as closed by it, and a socket whose connection is gone
reads as closed by the remote end. A connection the program has no socket
for at that point is closed. What the network sent between that point and
where the machine had run to is delivered again, ahead of anything new, and
the same goes for a serial port. This includes a program that runs a TCP/IP
stack on socket 0 in MACRAW mode. What the program sent in that time was
delivered to the other end, so the other end can get it twice. Loading a state
file closes every connection.

### The call stack

`CALLS` lists the chain of calls to the PC, innermost first. Each frame shows
its call site, the routine it entered, and how it was found:

- **Recorded** frames come from watching `JSR`, `BRK` and interrupts go by
  while the debugger is open, and `RTS` and `RTI` end them.
- **Guessed** frames come from walking the stack page for return addresses
  whose `JSR` is two bytes below; with a debug file loaded, only calls to
  known routines count.

`CALLS MODE RECORDED|WALK|HYBRID` chooses the mechanism. Hybrid, the default,
uses those frames and extends below them with the walk.

A program that manages the stack itself breaks the chain, and the call stack
marks where rather than guessing past it: a `TXS`, a pull into a return
address, a frame left by a jump, a return to somewhere other than its call
site, the stack wrapping, a reset, and the point where recording began or
where history starts. A routine that returns a few bytes past its call site,
over inline parameters the way ProDOS's MLI does, is noted and not treated as
a break. A store into a return address marks its frame when it runs, with the
store's address. In the window, the call stack pane lists the active `GOSUB`
returns and `FOR` loops first while a BASIC program runs; see
[BASIC in the window](#basic-in-the-window).

Recording starts when the debugger opens. While history recording is on, the
calls made before then are rebuilt from history right away: history is
replayed on a second machine, so the running machine, its sound and its
picture are left alone, and the record from the replay takes over from the one
begun when the debugger opened. Until then the call stack displays "Rebuilding
earlier calls from history" and how far along it is. This first rebuild takes
roughly half a second to two seconds for each minute of machine time it
replays, depending on what the program was doing, and it replays nothing
before the last change of disk or power cycle in history, since the
record starts again there anyway.

Every move through history rebuilds the record for wherever the machine
lands, and that is quick: a copy of the record is saved at each of history's
keyframes, so the rebuild replays at most from the nearest keyframe at or
before the landing. A copy takes a few dozen bytes for a program a few calls
deep, and the copies may use up to an eighth of history's budget (8 MB at the
default 64 MB); past that the oldest go, and every copy goes with its
keyframe. A reverse command after which the machine is where it was, such as a
step back out with no caller, doesn't rebuild the record.

When history goes back to power-on, the chain ends at power-on, or at the
last reset or power cycle since, just as it does when the debugger was open
for them, and nothing is guessed below it. History may not go back that far:
its oldest part is dropped to stay within its budget, and a stretch with
another disk in a drive cannot be replayed over the disk there now. The chain
then ends where the history it could replay starts, with the note "Calls before
history starts at $xxxx are not available.", and the walk guesses below. The
chain also ends at "disk boot at $xxxx" once a disk has booted, because the
code that started the boot never gets control back. When
no rebuild can follow a move, because history was turned off, could not get to
where the machine landed, or the rebuild failed, the record shows the calls
since the landing and the note is "Calls before $xxxx are not available."
instead. Without history, calls made before the debugger opened come from the
walk; to record everything, start Casso with `--debugger` or choose **Debug >
Restart under debugger** in the emulator window, which power-cycles the machine
with the debugger open.

## Symbols and source

[Tutorial 1](Debugger-Tutorial.md#1-a-first-stop-on-the-symbols-demo) and
[tutorial 2](Debugger-Tutorial.md#2-source-level-debugging-an-as65-program)
walk through the symbol tips and the source pane on the symbols demo.

### Symbol tables

A symbol table maps addresses to symbols for the disassembly and for
expressions. Casso
builds the Monitor, Applesoft BASIC, DOS 3.3 and ProDOS tables in, adding the
//e and //c memory soft switches on those machines. On an Apple /// the Main
table has its I/O addresses, VIA registers, and ROM routines, and the
Applesoft BASIC table is empty. A ROM routine's label appears only while the ROM is
mapped, since SOS runs from RAM at the same addresses. In Apple II emulation
the tables are an Apple II's.

```
SYM LOAD "game.dbg"       load into the User table
SYMUSER2 LOAD "lib.sym",4000   load another table, with a hex offset
SYM COUT                  look a name up in every enabled table
SYM FDED                  look an address up; with a $, never a symbol
SYM                       count the symbols in each table
```

`SYM` alone acts on the User table for `LOAD`, `SAVE`, `CLEAR`, `ON`, `OFF`,
`name = addr` (add) and `! name` (remove). Each other table has a separate
command: `SYMMAIN`, `SYMBASIC`, `SYMUSER2`, `SYMSRC` and so on. Loading
replaces the table's contents, so a second debug file loaded with `SYM LOAD`
replaces the first; `SYMUSER2 LOAD` loads another file's symbols beside it. **File > Open symbol or debug file...**, or a
file dropped on the window, loads a file as `SYM LOAD` does, and **File >
Unload symbol or debug file** clears one. `SRC CLEAR` unloads the debug file
and the symbols it loaded.

A symbol file may be in any of these formats, recognized from its contents:

| Format | Lines look like |
|---|---|
| Casso debug file (`CassoCli merlin -g`, `CassoCli as65 -g`) | `COUT=$FDED` |
| Merlin assembly listing (`CassoCli merlin -l`, or Merlin itself) | the symbol table after `SYMBOL TABLE` |
| AppleWin `.SYM` | `FDED COUT` |
| VICE label file | `al FDED .COUT` |

Lines starting with `;` are ignored.

An equate (`WIDTH = 40`) loads as a constant rather than a label. A constant
works in expressions like any symbol, and `SYM` and `SYMLIST` mark it
`constant`, but it never replaces a number in the disassembly: `LDA #$28` and
`LDA $28` are displayed as they are, and an address never looks up to a
constant. A load offset moves labels and doesn't move constants. A cc65
debug file marks its equates (`type=equ`), and `SYM SAVE` writes constants
under a `; constants` heading so they load back as constants. AppleWin,
VICE and Merlin symbol tables do not distinguish an equate from a label, so
everything in them loads as a label.

### Symbol tips

The registers of the Super Serial Card, the Uthernet II and the //c's serial
ports have no symbols. Hover over an operand at one of them in the
disassembly for a tip with the register's description, under the card's name
and slot: "Super Serial Card, slot 2: 6551 status register".

The tip over a symbol in the disassembly, and the Profiler's tips on a
routine, show the symbol's description and, for a label in a loaded program's
source, the comment on the line that defines it: the first line whose code
starts at the label, or the label alone on the line above it.

The tip over a word of a source line, in a source document or on a source row
of the disassembly, shows the symbol it is and its value, and after `<` or `>`
the byte that operator takes. Over `lda #>count_text` the tip is
`count_text = $60F2` and `#>count_text = #$60, its high byte`, which is why
the instruction under the line is `LDA #$60`.

### Symbols for a program that isn't in memory

After a reboot with another disk, the program a symbol or debug file was made
for may be gone from memory. At each stop, the debugger checks each loaded
file against memory:

- A debug file is checked against its source. On each instruction line, the
  opcode in memory must be the line's mnemonic, and its length the line's.
  A Merlin listing is checked against the bytes on its lines.
- A symbol file without lines (Casso's, AppleWin's, VICE's) is checked
  against the bytes at its labels in RAM, from $0200 to $BFFF. Those bytes
  are read at the first stop with the PC among its labels, so a file loaded
  before its program is matched to the program once it runs. Loading the
  file again reads them again.

A file matches while at least a quarter of its lines or labels do, so a
variable or a patched instruction doesn't count against it. While a file
doesn't match, its labels are hidden in the disassembly. A debug file's
source lines are hidden between the instructions too, its data is
disassembled as instructions, its open source documents aren't mapped to the
code, and steps go by instruction. A banner over each disassembly view, and
over each of the file's source documents, shows the file's name. All of it comes
back at the first stop where the program is in memory again. Symbols resolve
by name in expressions throughout, and equates are never checked.

### Debug files

A debug file maps addresses to source lines. Casso reads cc65's debug format
(`ca65 -g`, `ld65 --dbgfile`), from cc65's tools or from Casso's. `CassoCli`
writes it with `as65 -g` and `merlin -g`. For ca65 source assembled with
`ca65 -g`, `ld65 --dbgfile` or `cl65 --dbgfile` writes it. See
[Assembler.md](Assembler.md#debug-files). Casso also reads a Merlin 8/16
listing, which becomes a source view.

- `SYM LOAD file.dbg` loads the symbols and the line table. The window opens a
  source pane beside the disassembly and follows the PC. With source displayed
  in the disassembly, source lines are [rows of the disassembly](#source-rows).
- At a stop, the source document of the PC's file comes to the front, except
  over the pane you stepped from: after a step from a disassembly view that
  shares the document's tab group, the disassembly stays in front. A step from a
  source document to an instruction with no source line brings the
  disassembly to the front.
- The bytes a debug file maps to a data directive are disassembled as data;
  see [data marking](#data-marking).
- Dropping a debug or symbol file (`.dbg`, `.sym`, `.lbl`, `.vs`) on the
  debugger window, or on one of its floating panes, loads it as `SYM LOAD`
  would. A dropped source (`.a65`, `.s`, `.asm`, `.inc` and the like, Merlin's
  `.S` among them) opens in a separate document, as **File > Open source
  file...** does, with or without a debug file loaded. Any other file loads as
  symbols when it reads as a symbol file; otherwise it is displayed as text, or
  as a hex dump when it is binary.
- Opening a source with no debug file loaded first loads a `.dbg` or `.sym`
  of the same name beside it. A source with no symbols shows a banner with a
  Load symbols button, which picks the debug or symbol file to load; the
  source is matched against it once it loads.
- The source files are looked for beside the debug file, then in the folders
  where sources were found before. A source that is not found doesn't open: a
  load opens the first source that is found, and a stop in a missing one shows
  the disassembly. Going to a missing source, such as from a breakpoint, opens
  a message box with a **Browse...** button. You can also drag the file onto the
  debugger. Either way it is matched by its hash, and its folder is saved for
  next time. A file whose hash differs from the one in the
  debug file opens with a warning.
- A source that is gone from beside the debug file and found in another
  folder opens with an infobar that shows the folder. When the copy's hash is
  the one in the debug file, the infobar reports that its contents are the ones
  the program was built from. Otherwise it has **Browse...**, to pick another
  copy.

### Source documents

- The source pane shows an instruction line's operand and `Result: ` on the
  same row after the code, starting 40 columns in, or after a longer line's
  end. The operand is in the comment color, and the result in the theme's
  result color: cyan, amber in Casso Retro Terminal, and maroon on a light
  theme such as System light. Lines don't wrap: a bar along the bottom, or
  Shift with the wheel, scrolls the text sideways.
- `SRC` reports the current file and line. `SRC ON` makes every step command,
  in every mode, step by source line; `SRC OFF` steps by instruction, as does
  unchecking **Debug > Step by source line**. In the window, the pane with the
  focus determines it: the source pane steps by line, the disassembly by
  instruction.
- `BP file:line` sets a breakpoint on a source line; see
  [execution breakpoints](#execution-breakpoints).
- Source is colored with the grammar of the assembler that wrote it: as65,
  Merlin or ca65, chosen from the file's directives, labels and origin. Text
  with none of them, or as many of one as another, is read as as65's; the
  file's extension doesn't affect the choice among them. The Syntax entry on a
  document's tab menu sets it for that document.
- A `.c` or `.h` file is colored as C: keywords in the mnemonic color, types
  and preprocessor lines in the directive color, and numbers, strings,
  characters and comments in their colors. A block comment runs over as many
  lines as it spans.
- A Merlin or ca65 listing displayed as source shows its address and byte
  columns, colored as an address and bytes, ahead of its colored source.
- The toolbar has **Show heat** (the flame) and **Show line numbers** (`#`),
  both on by default and saved between sessions; **Go to disassembly**, for
  the focused line's code; **Show macro body**, inside a macro, to switch
  between the call and the body; and Find.
- A blinking caret marks your place in the text. The arrow keys move it,
  Ctrl+Left and Ctrl+Right by word, Home and End to the ends of the line,
  Ctrl+Home and Ctrl+End to the ends of the file, and Page Up and Page Down
  a page. Ctrl+Up and Ctrl+Down scroll a line without moving the caret. Press Shift with them to select. The caret's line and column are
  on the status bar.
- With heat on, the source view shows the heat of each line's bytes; see
  [heat columns](#heat-columns).
- In a C file, a step to a line off screen, or within two lines of the top or
  bottom of the view, puts that line in the middle of the view. Other
  source files put a line that is off screen a third of the way down.

### The Symbols pane

**View > Symbols** lists each symbol table under a heading, the name of the
file loaded into it, with its count and a check box that runs `SYM<table> ON`
or `OFF`, and its symbols under it. The tip over the file's name shows its full
path. A symbol's menu has **Go to** and **Remove**, and any row's has **Clear
table** and **Save table...**; Find searches the symbols. AppleWin's spare
tables, USER2, SRC and SRC2, are listed only once `SYMUSER2`, `SYMSRC` or
`SYMSRC2` has loaded something into one.

## Memory, watches and heat

### Memory windows

Each memory window's bar has Undo and Redo, the **Address** box, **Heat** and
**Refresh**. The Address box takes an address, a register, a symbol or an
expression, and its drop-down lists the addresses entered before. **Heat**
tints each byte with its heat map color. **Refresh** reads the window's bytes
again. The window's menu sets **Columns**, the values in a row (Auto, 1, 2, 4,
8 or 16; Auto, the default, fits as many as the window's width allows), and
**Group by**, each value as a byte, a word or a long. **View > Memory** opens
another window, up to four; a window closes from its tab. What does not fit a
narrow pane moves into the bar's **...** menu.

Type over the hex or the text to edit memory, in RAM or in ROM. A hex digit,
Enter or a double-click on a value opens a box over it for the new value;
Enter writes it, and Escape closes the box with the value unwritten. Ctrl+Z
undoes the last edit in that window and Ctrl+Y redoes it. Neither writes over
a byte that has changed since the edit; a note over the window shows that
byte's address instead.
The tip over a byte shows its symbol, its value, its character and the region
of memory it is in.
On a byte's menu, **Go to $2000, the word here** goes to the address that
byte and the next one make, low byte first, as a pointer there reads.

Ctrl+F or **Edit > Find** opens the find bar over the window, which searches
all of memory: hex bytes, as `A9 00` or `$A9 $00`, or else text, matched by
each byte's low seven bits so normal and high-bit characters both match, or a
regular expression. **Find...** on the window's menu searches all of memory
as `S` does: hex bytes, a word, text in quotes (`'text'` with the high
bit set), `??` for any byte and `?n` or `n?` for half of one. The window goes
to the first match and selects it, and F3 and Shift+F3 walk the matches, round
to the other end. On a selection, while the machine is stopped, **Fill
selection...** fills it with the bytes typed, repeated, as `F` does, and
**Copy selection to...** copies it to the address typed, as `M` does.
**Compare with...** compares the selection with the range at the address
typed, as `MC` does: the bytes that differ are drawn in the result color, and
each one's tip shows the other range's value. **View the other range's values**
draws those values in their place, and **Clear comparison** ends it.

A window reads the bytes around its rows as it scrolls. Until a read gets to
rows scrolled into view, they display what an earlier read left there, in the
same colors; rows that no read has gotten to yet are zeros in a muted color, with
the tip "not read yet". Addresses are always the 64K's four digits, wherever
Go to starts the rows.

Each region of memory a window displays that is not main RAM has a box drawn
around its bytes: ROM, each slot's ROM (labeled with its slot, such as Slot 6
ROM), a card's expansion ROM, I/O, the Language Card's two banks and aux RAM,
as the machine's memory map was when the window was read. The box follows
the values: where a region starts or ends partway along a row, its outline
steps around the bytes rather than taking in the whole row. Its label sits on
the box's top edge, centered and breaking the line; where that edge is too
short for it, as when a region starts near a row's end, the label moves down
to the edge along the next row. Rows move apart only where an edge runs
between them, so no line or label covers a byte. ROM and I/O boxes are drawn
in their bytes' colors, and the Language Card's and aux RAM's in the memory
map's. While the boxes are drawn, the gaps before and after the values are a
character wider, so a box's edge doesn't crowd the addresses or the text.

Right-click a byte for **Show last writer**, **Show last reader**, **Rewind to last
write time** and **Rewind to last read time**; see
[last writer and last reader](#last-writer-and-last-reader).
**Add as pointer watch** over a byte in zero page runs `ZP`.

### Bank prefixes

A memory command reads and writes the memory the CPU has switched in at that
moment. On a //e or //c, a program that switches aux RAM in for reading, as
Apple Pascal does, makes a search or a save read aux RAM. Put `MAIN:` or `AUX:`
ahead of an address to choose the memory instead:

```
S AUX:0800:BFFF 41 01 00 00
D MAIN:5AF2
BSAVE main.bin MAIN:0000:BFFF
```

The word can be in any case. The Monitor and GSSquared modes separate it with
a slash: `AUX/300.3FF`. A prefix works in the memory commands: dump,
disassemble, enter, move, compare, fill, search, `BLOAD`, `BSAVE` and the
Monitor's examine, list, deposit, verify, `R` and `W`. `MAIN` and `AUX` cover
`$0000-$BFFF`. With a RamWorks, the `AUX` prefixes are for the bank selected
with `$C073`. Its number is on the MMU panel.

`U AUX:0800` disassembles aux RAM, and `D AUX:0800` dumps it. Each line starts
with the word, `U` or `D` without an address continues in the same memory, and
the listing stops at the end of it.

On a machine with a language card, `LC1:` and `LC2:` choose its RAM at
`$D000-$FFFF` with bank 1 or bank 2 at `$D000-$DFFF`, whichever is switched
in. On a //e or //c, `AUXLC1:` and `AUXLC2:` choose the aux language card RAM
the same way. A prefix outside its range, on another command, or on a machine
without that memory is an illegal address. An Apple /// has other words; see
[Addresses in a bank](#addresses-in-a-bank).

A search hit read from aux RAM prints as `AUX:$5E1A`. A `BSAVE` that read part
of its range from aux RAM lists each part and where it came from. On the debug
channel, `searchHits` has a `regions` list beside `addresses`, and a save's
`fileIo` reply has `regions`. The MCP `read_memory` and `write_memory` tools
take a `bank` argument of `MAIN`, `AUX`, `LC1`, `LC2`, `AUXLC1` or `AUXLC2`.

### Loading and saving binaries

```
BLOAD file[,format] [addr[,len]]
BSAVE file addr.last
```

`BLOAD` detects AppleSingle, Intel HEX and Motorola S-record files from their
contents; anything else loads as raw bytes. A DOS 3.3 binary cannot be
distinguished from raw data, so it requires `,DOS`. The file extension is never used.

The reply shows the byte count and the address, such as `Loaded 17 bytes at
$0300`. A load that would stop short loads nothing and is an error: a file
smaller than the length you pass, or one that would run past `$FFFF`. When a
debug file (`.dbg`) or, failing that, a symbol file (`.sym`) sits beside the
binary under the same base name, `BLOAD` loads it too, as `SYM LOAD` would,
and reports it in one more line. An llvm-mos ELF file loads as a program, and
a file `<program>.elf` beside a program loads as its debug file; see
[C programs](#building-and-loading-a-c-program).

Every file command's reply includes the file's path only when you typed it
relative, and then as the absolute path it resolved to.

| Format word | Format | Address |
|---|---|---|
| `RAW` | raw bytes | required |
| `DOS` | DOS 3.3 binary (4-byte address and length header) | from the header, unless you pass one |
| `AS` | AppleSingle | from the ProDOS aux type, unless you pass one |
| `HEX` | Intel HEX | from the file; passing one is an error |
| `SREC` | Motorola S-record | from the file; passing one is an error |
| none | llvm-mos ELF, found from its contents | from the file; passing one is an error |

`BSAVE` and the Monitor's `W` write raw bytes. The Monitor's `R` reads raw
bytes: `300.3FFR "data.bin"`. In batch and on the channel, `R` and `W` require
a file name; the debugger window prompts for one when it is missing.

In the debugger window, **File > Load file into memory...**, or its button at
the end of the toolbar, runs `BLOAD` of a file you pick, with the format,
address and length typed in a dialog after it; it is off while the machine
runs. **File > Save memory to file...** runs `BSAVE` of the address and length
typed. The dialogs open with the fields typed last time, and the console shows
the command each one ran and its reply.

### Watches

`W addr` adds a watch, `WL` lists the watches and `WC` clears one; the rest are
in [Debugger-Commands.md](Debugger-Commands.md). The console's `W` is
AppleWin's address watch, and `W EXPR text` is the typed form.

The Autos pane, a tab beside Watches and Locals, lists what the code at the
stop uses, with a blank ID column. Its rows match the code that's on screen:

| On screen | Autos lists |
|---|---|
| Disassembly | The registers, flags, and memory that the 6502 or Z80 instruction at the PC and the one just run touch |
| C or Pascal source | The [C](#c-watches-and-locals) or [Pascal](#pascal-panes) line's variables |
| P-code | What the [p-code instruction](#pascal-panes) uses |
| A BASIC program | The [BASIC](#basic-in-the-window) statement's variables |

With more than one of them on screen, Autos lists the rows of each, and a
variable that two of them use once. A disassembly view with **Show source code**
on counts as C source too. Switch tabs and the rows switch with them. When all
the code is behind other tabs, Autos goes by the code you last had on screen.
When the stop isn't in any code on screen, such as a ROM routine called from the
C source in front, Autos lists the registers, flags, and memory.

The Watches pane
shows an ID column with the watch's number for a watch, and ZPn for a
zero-page pointer. What is typed in the add row is watched as what it is,
resolved once: a register's value, the word at an address or a symbol
(followed to wherever the symbol moves), or an expression's value, each read
again at every stop. A `.b` or `.w` after an address, a symbol or an
expression reads a byte or a word there, as `FB+205.w`, and `.s` reads the text
there, to a zero byte; a `$` before a number makes it hex and doesn't set a
width. A symbol at the start of a text data block, such as a debug file's
`.byte "COUNT:"`, reads as its text without `.s`. A symbol's Type cell shows its
address, as `Symbol at $60F2`, and `&count_text` watches the address itself.
When an entry can't be watched, the reason runs across the add row, and its
tip shows all of it. An entry that doesn't parse as any of these stays in the edit box with
the reason above the list. In a BASIC program, the pane lists the
variables as well; see [BASIC in the window](#basic-in-the-window).

Under **Zero-page pointers** the pane lists the zero-page pointers: each
zero-page address, then the address its two bytes form and the first four
bytes there, as `$0800: 00 00 00 00`, with Remove on its menu running `ZPC`.
**Add pointer watch...** on the pane's menu, and **Add as pointer watch**
on a Memory pane's menu over a byte in zero page, run `ZP`.

### The heat map

The heat map is below the memory windows in the default layout, and **View >
Heat map** (Ctrl+Alt+H) brings it forward. Each memory region, such as zero
page, the text and hi-res pages, the I/O, each slot's ROM, and the ROM, is
outlined and labeled. Where the outline's top edge has room, the label lists
the soft switches that select the region, as `Hi-res page 1 (HIRES, PAGE2,
80STORE)`. It displays the whole 64 KB address
space as a grid, one cell an address, filling the pane: each row has a power of
two of addresses from 1 to 1,024, so every row starts at a round address and
its label down the left (such as $0400) is the first address in it. The row
has the count whose cells come nearest the zoom's size, and the cells are then
widened or narrowed so the row spans the pane's whole width, every column
within a pixel of the others; a cell is between three quarters and one and a
half times the zoom's width (wider at the smallest zoom, which cannot narrow a
one-pixel cell, and in rows of 1,024, and narrower in a pane too narrow for
even one cell at the zoom's width), and always the zoom's height. A row never
runs past the pane, so the map never scrolls across: a larger zoom puts fewer
addresses in a row and more rows down the map. Each address is drawn in the
color of what touched it most: code (the bytes of every instruction run) from
yellow through orange to red, reads from blue to pale cyan, and writes from
purple to pink, further along each scale the more often it happened. An address
nothing touched is a dark gray (a light gray on a light theme), and every cell
is set apart from its neighbors by a one-pixel gap of the page. **All**, **Code**, **Data** and **Changed**
above the map choose what it displays: everything, with code ahead of data
where an address is both; executes alone; reads and writes alone; or only the
writes that changed a value (see
[reads before written and changed values](#reads-before-written-and-changed-values)).

The pane's bar has the rest. **Fading**, the default, marks how recently and
how often each address was touched. An address the program touches constantly is
bright, and its brightness follows how many times a second it is touched, on a
logarithmic scale, so a byte read a few times a second and a tight loop's
thousands both appear. Once the program moves off an address it dims, and a
single access is gone after the fade time, 10 seconds of machine time unless
the **Fade** drop-down sets 2, 5, 10, 20, 30 or 60 seconds; a busy address
takes a few times longer to dim away. **Cumulative** counts everything: nothing
fades, and each address's brightness is its total count on a logarithmic scale
against the busiest address, so a few hot loops do not wash out the rest.
The Reset counts glyph starts the totals over. The choice and the fade time
are saved between sessions.

The mouse wheel over the map scrolls it up and down; a scrollbar appears
beside the map when its rows are taller than the pane, and dragging the map
pans it up and down. Ctrl with the wheel over the map zooms it in and out;
elsewhere in the debugger Ctrl with the wheel sizes the text. Zooming changes
the cells' height at every step and, about every third step, how many
addresses a row has; the row under the mouse stays at the mouse's height, and
when the row length does not change, the address under the mouse stays under
it too.

The zoom appears in the map's bottom-right corner as a percentage of the
starting size, three pixels a cell at 100% scaling. Hovering over it brings up
a tip about Ctrl with the wheel. Clicking it opens a slider above it, from one
pixel a cell at the left to the largest at the right, each step along it
scaling the cells by the same factor, and **Reset**, which goes back to the
starting size with $0000 at the top left. Clicking it again, or anywhere else
on the map, closes the slider.

The address the mouse is over appears at once in a tip beside it, with what
touched it and how much, and then its last writer and reader (see below):
"$C65E  executed 120/s, read 3.4/s" while fading, or "$C65E  executed 1,200
times, read once" while cumulative, the numbers to two figures since the map
has 255 levels; a frame is drawn around its cell. While cells are small, a
mouse over an untouched cell picks the busiest cell within a few pixels
instead, so a lone hot byte is easy to land on. Clicking a cell displays its
address in a memory window: the one last used if it is in view, otherwise the
first one that is, otherwise Memory 1, whose tab comes forward.

Over the heat the map marks where the machine is and what will stop it. The
cell at the PC is outlined in the disassembly's PC yellow, and the stack
pointer's byte on page $01 in cyan; in a bank's view each is outlined only
when that bank contains it, so aux RAM's view marks the stack only while the
zero page and stack are switched to aux. Every enabled breakpoint is
outlined: one on an address in the disassembly's breakpoint red, a read data
breakpoint in green and a write data breakpoint in orange, a data breakpoint
on both with both rings. An address with a symbol is tinted toward the symbol
color. Each outline lies around the cell like the hover frame, and a second
one on the same cell sits inside the first. The tip lists what marks the cell:
"PC", "Stack pointer", "Breakpoint #2", "Read data breakpoint #3", "Write data
breakpoint #4", "Read and write data breakpoint #5" and "Symbol COUT".
Breakpoints and symbols are on the CPU's addresses, so in a RAM bank's view a
breakpoint at $D100 marks both language card banks. ROM's view marks none
below $C100, where ROM starts.

Code is drawn two ways. A byte fetched as an instruction's opcode takes the
full code color, and a byte only ever run as an operand is drawn part of the
way to the gray, so each instruction's start is clear and code entered at
an odd offset appears as a dim byte drawn bright. The tip for such a byte is
"executed as an operand".

Zoomed in far enough, a cell displays its contents. Once the text fits at a
size of 9 pixels or more at 100% scaling (cells about 15 pixels), the cell shows
its value in hex; once two lines fit with ten characters across (about 26
pixels tall and 58 wide), a second line shows the instruction's mnemonic with
its operand's form, such as "LDA (..),Y", for a byte fetched as an opcode,
and the byte's bits otherwise. The text is the theme's text color or its page
color, whichever contrasts more with the cell. The values are the bank's as
they are now: the CPU's view reads what the CPU would, leaving I/O unread;
ROM's view only where a read gets to ROM now; a RAM bank's straight from that
bank. A set of a few small ranges is the easy way to look at this, since a set
starts at the largest zoom that fits.

**Blend** on the bar mixes the colors of an address touched more than one
way, each weighted by how hot it is, instead of the hottest kind alone. An
address both run as code and written, self-modifying code, takes a separate
magenta, which the key lists while Blend is on. Blend is off by default and is
saved between sessions. Whether or not Blend is on, the tip of such an address
is "Self-modifying: run as code and written".

#### Ranges

The map can be focused on the regions a program uses rather than all 64 KB.
The bar's set drop-down, **All memory** until a set is chosen, lists **All
memory** and every saved set; choosing a set displays only its ranges, stacked
in the set's order, each under a header with its name and span, such as
"Hi-res page 1  $2000-$3FFF". Each range's rows follow the same rule as the
whole map, starting at the range's first address and stretched to the pane,
and a range smaller than a row is one row across the pane. A newly chosen set
starts at the largest zoom at which every range fits the pane without
scrolling, and fits again as the pane is resized until the map is zoomed; one
zoom applies to every range, and the zoom's **Reset** fits the set again.
Hovering, the tip, the pick of a busy cell nearby and a click to display the
address in memory all work in every range as on the whole map.

**Edit ranges...** on the bar, or **View > Heat map ranges** (Ctrl+Alt+Shift+H),
opens the pane that edits the sets; it stays closed until first opened. Its bar
has the set being edited as a drop-down, **New set**, **Rename set** and
**Delete set**, then **Edit**, **Remove**, **Move up** and **Move down** for
the set's ranges. The list shows each range's **Name**, **Start**, **End**,
**Size** and whether it is **Built-in**, with a check box in front to include
the range in the map or not.

Every set has the built-in ranges: **Zero page**, **Stack**, **Text page 1**,
**Text page 2**, **Hi-res page 1**, **Hi-res page 2**, **I/O**, **Language
Card**, and **My program**, which spans the symbols loaded from files and is
listed only while some are loaded. The first time the pane is used there is a
set called **Default** with all of them included; a new set starts with all of
them left out. A built-in range can be checked in or out and moved, but not
edited or removed.

The list's last row, **Add new range**, adds a range: a click opens its cell
for typing, Enter or Tab goes on along the row, and once it has a start the
range is added and a new last row follows it. A start accepts a whole span:
`$6000-$95FF`, `ZP_VARS..+$20` (a symbol and a length), the console's
`$300:$3FF` and `$300,$100`, or a symbol alone, which takes the size its cc65
debug file has for it. A click on a cell, **Edit** or F2 edits a range's name,
start, end or size in place; a size is stored as a length. Every start and end
is read by the console's evaluator, so symbols, decimal and arithmetic work as
in any command. For a range that does not read, the reason is under the bar
and the box stays open; Escape cancels the edit. The gripper at a row's left
drags it to another place in the set. Delete, or **Delete** on the row's menu,
removes the selected range, and Insert starts a new one. The sets, and the set
on the map, are saved between sessions.

#### Counting and history

The machine counts accesses for the heat map only while its pane is open and in
front, or while a [heat column](#heat-columns) is on. Closed, or behind another
tab, it counts nothing and costs nothing, and the cumulative totals include
only what was counted.

The heat map displays the machine where it is in reverse execution's history,
not where the host's clock has gotten to. After a step back, a seek, a click or
a drag on the timeline, a reverse run or a return to live, it displays the map
as it was at the instruction the machine landed on, and running or stepping on
from there counts on from there:

- **Cumulative** totals are the counts from **Reset counts**, or from when the
  pane was opened, up to the current position. History saves the counts made
  between each keyframe and the next, packed small, beside the keyframe, so
  any position's totals follow from them. They count against the history
  budget and appear in its meter: a few percent more history for an idle
  machine, and about two thirds more for a busy game, so the default 64 MB
  covers about 26 minutes of such a game rather than 43. A position before a
  reset, or before the pane was opened, is blank.
- **Fading** heat is rebuilt after each move by replaying three times the
  fade time before the landing, since a busy address stays warm well past
  the fade time, as far back as history goes, on a second machine in the
  background, so neither the machine nor the debugger is delayed. The newest
  two seconds come first and the older seconds fill in after them, and the bar
  shows **Rebuilding** in place of the color key until they are all in.
  During a drag of the timeline the rebuild starts once the button is
  released.

A stretch of history made while the pane was closed has no counts, so a
seek across it adds nothing for it.

#### Banks

On a machine with banked memory (the //e, the //c, and a ][+ with its
Language Card), the **Bank** drop-down on the bar, after the ranges, chooses
which memory the map displays. **CPU**, the default, is the 64 KB the CPU
addresses, whatever is banked in at the time of each access. The others
display where each access really landed:

- **Main RAM** and **Aux RAM** (on the //e and //c) are 64 KB each, laid out
  as the //e's memory chips contain them: $0000-$BFFF is the RAM the CPU
  accesses there, and the top 16 KB has the Language Card's RAM, bank 1 of
  $D000 at $C000-$CFFF, bank 2 at $D000-$DFFF and the high RAM at
  $E000-$FFFF. A write with RAMWRT on appears in Aux RAM, a read with ALTZP on
  of $0000-$01FF or of the Language Card appears in Aux RAM, and so on.
- **Language card** and **Aux language card** display that top 16 KB alone.
- **ROM** displays the reads that got to ROM, at the addresses they were made
  at, and any write to an address where ROM is banked in.

I/O ($C000-$C0FF) appears in the CPU's view only. Each view fades, counts,
resets and follows history just as the CPU's does, and the tip includes where
in the bank the cell is: "Aux RAM $2000", "Main language card bank 1 $D123",
"High RAM $E000" on a ][+, "ROM $F800". The choice is saved between sessions;
on a machine without that bank the map displays the CPU's view.

#### Last writer and last reader

For every address, in every bank, the heat map also tracks the instruction
that last wrote it and the one that last read it as data. Once the mouse has
been over a cell for a moment, the tip adds them on two more lines: "Last
written by $6A12 STA ($06),Y at cycle 1,234,567", with the symbol at that
address when one is loaded ("$6A12 DRAWROW: STA ($06),Y"), and "Not read
since counting started" when nothing has read it. The instruction is
disassembled from the code at that address as it is now. An interrupt's
pushes onto the stack count as the interrupted instruction's.

- **Ctrl+click** a cell to display its last writer in the disassembly, and
  **Ctrl+Shift+click** to display its last reader. A plain click displays the
  address in a memory window.
- **Ctrl+Alt+click** a cell to go back through history to its last write, and
  **Ctrl+Alt+Shift+click** to its last read. The machine stops first if it is
  running, and lands just after the instruction that made the access: the
  byte shows the value it wrote, the instruction is the one just above the
  PC, and a step back runs to it. A write older than the history, or made
  while history recording was off, is reported in the console instead.
- Right-click a cell, or a byte in a memory window, for the same four actions
  as menu rows: **Show last writer**, **Show last reader**, **Rewind to last
  write time** and **Rewind to last read time**, labeled **Fast-forward** instead while
  history is replayed from before the access. A row is grayed out for an access
  that never happened, or a rewind to one older than the history. A memory window's rows use the CPU's view
  of the byte.

The last writers and readers follow the machine through history as the
totals do: after a seek, a step or a run on from the past, they are what was
true at that position. They add nothing to history. The map tracks, for each
address, the latest access up to the furthest the machine has run; where that
is later than where the machine is, the access before it is found when the tip
or a click requires it: the counts in history identify the stretch between
keyframes it was in, and that one stretch is replayed on a second machine,
which takes a few milliseconds. An access older than the history is reported
as such. Nothing from before the pane was opened, or from before **Reset
counts**, is displayed.

#### Reads before written and changed values

For every byte of main and aux RAM, the Language Card's banks among them,
the heat map tracks whether the CPU has written it since power-on. A read of
a byte nothing has written is a **read before written**: the program is
reading whatever power-on left there. In **All** and **Data** such reads
are drawn in violet over whatever else the cell displays, as hot as they
were, and the tip adds "read before written" with how often. An instruction
fetched from RAM nothing wrote is code, not a read, and is not counted. Only
a power cycle makes RAM unwritten again; after a reset (Ctrl+Reset) RAM counts
as written, as the RAM retains its bytes.

The debugger's writes (a memory window's edit, a poke, a fill, a binary
loaded, the line assembler) are not the program's, so the heat map counts
them as nothing: no write, no change, no last writer, and not written for
the purpose above. Each byte the debugger wrote is marked as edited instead,
the tip over it ends with "Edited in the debugger", and a read of it is no
read before written, since the debugger put the value there. A power cycle
clears the marks with the RAM.

The map can track what was written only from power-on. Opened later, it
counts every byte as written and so doesn't find reads before written until
the next power cycle; a power cycle with the pane open (or with
`BRKUNINIT` on) starts the tracking. The ROM's start-up code reads some bytes
before anything writes them, such as the power-up byte at $03F4, and a
program may probe memory the same way.

`BRKUNINIT ON` stops the machine after such a read, as a data breakpoint does:
"Read before written: $00 from $2000 by $0300" is the value, the address read
and the instruction that read it. `BRKUNINIT OFF` turns it off, and
`BRKUNINIT` alone reports the setting, whether the map is tracking yet, and
how many reads before written it has counted at how many addresses. While the
break is on, the heat map counts whether or not its pane is open. `BPC *`
clears it with the breakpoints, `BPSAVE` writes it, and opening another
machine or loading a machine state turns it off. A reverse run doesn't stop on
it.

To exclude known reads, put their ranges in a set (see [ranges](#ranges))
and choose it in the bar's **Uninitialized reads** drop-down: reads before
written in its included ranges neither stop the machine nor appear on the map
nor count in what `BRKUNINIT` reports, though the map counts them. A range
given in a bank's view is matched at the address the CPU accesses the byte at,
so bank 1 of the Language Card is at $D000. While the chosen set is renamed or
deleted, every read before written counts until a set is chosen again.

A write that stores the value a byte already has changes nothing. **Ignore
writes that don't change the value** on the bar excludes such writes from the
writes displayed, in every view, fading or cumulative; the **Changed** view
displays only the writes that changed a value, in rose. A write to I/O, or to
an address that no memory responds to, cannot be read back first, and always counts
as a change.

Both follow the machine through history as the totals do. Beside each
keyframe, history saves which RAM had been written, which bytes the
debugger edited and which were fetched as opcodes (the marks that distinguish
an operand from code), packed, or a note that they are as at the keyframe
before; a seek, a step back or a run on from the past puts it back, so a read
counts as a read before written exactly as it did the first time, and a
rebuild of fading heat starts from it. **Reset counts** zeroes their counts
with the rest and doesn't change what was written. Loading a machine state
starts the counts over, and, as the map comes on again away from power-on,
every byte counts as written.

The map's tables, with what is saved to follow history, take about 60 MB of
memory while the pane is open (or `BRKUNINIT` is on), and 35 MB more while
fading heat is rebuilt; none while it is closed. Which RAM was written adds
little to history: saved whole, with the edited and opcode marks, only at
the keyframes where any of them changed, it packs to about 64 bytes each.

## Devices and logs

### Device panels

The **View > Device panels** submenu lists the machine's devices: the Disk II
controller, the hard disk cards, the 3.5-inch drives, the //e MMU and its
memory map, the language card on a ][ or ][+, the video switches, the
keyboard, the game port on a ][ or ][+, the mouse, the Sirius Joyport while
attached, the no-slot clock, the ThunderClock, the speaker, the Mockingboard,
the printer card, the Super Serial Card, the //c's two serial ports, the
Uthernet II, the cassette deck, the //c's memory expansion card, the //c Plus's
accelerator, the Z80 cards, and the CPU timing. Each opens as a pane
with its registers and state, and the disk head position, the memory map, or
level meters where the device has them. `PANEL LIST`, `PANEL name` (or
`PANEL OPEN name` or `PANEL name OPEN`) and `PANEL CLOSE name` (or
`PANEL name CLOSE`) do the same from the command box. In GSSquared mode,
`debug` lists the panels, `debug "name"` opens one and `nodebug "name"` closes
it.

Click a heading's chevron, or double-click the heading, to collapse or expand
it. The Left and Right arrow keys collapse and expand the selected heading.

A register's value is displayed in hex along with its individual bits decoded. A
set bit is in bold capitals, and a clear bit is dimmed and in lowercase: in
`$80  BSY req`, BSY is set and REQ is clear. A switch that is on shows a bold
**ON**, and one that is off shows a dimmed off. A `#` at the end of a name
indicates an active-low signal, which is on when its bit is clear.

These rows put a device's state in words:

| Panel | Rows |
|---|---|
| CPU timing | The time since power-on, the measured speed as a percent of the machine's clock, the devices requesting an interrupt now, and where the beam is. |
| Keyboard | The last key by character or name, the characters of a paste not typed yet, and on a //e or later the Apple keys and Shift. |
| Video | The addresses and the bank on the screen, such as `$2000-$3FFF, main`. |
| MMU | The memory each range of addresses reads from and writes to, as `MAP` lists it. |
| Speaker | The current tone's frequency and note. |
| Disk II | For each drive, the image's name and format, whether it is write protected, and whether it has unsaved changes. |
| Hard disks | The cards, in slot order, including registers from their controller chips and the drives attached to them. For a drive, the image's name, path, and format, the volume, whether it is write protected, whether it has unsaved changes, the last read or write, such as `Read blocks 64 to 71`, the result of that transfer, and the total data read and written. |
| 3.5-inch drives | The cards, in slot order, or the //c's disk port, including registers from their controller chips and the drives attached to them. For a drive, the image, whether it is write protected, whether the motor is on, and the track and side the head is on. |
| Mockingboard | Each tone as a frequency and note, and how often a repeating T1 timer ends. |
| Super Serial Card | The mode, baud rate, and data format its switches set. What is attached, and whether it is connected. |
| Uthernet II | For each open socket, the peer's address and how full its buffers are. |
| Printer | The printer attached and the last line of text printed. |
| No-slot clock | The time a program would read now. |
| Z-80 SoftCard | The processor that is running, whether the Z80 is halted, how many times it was switched to, and its instructions. |
| Premium SoftCard IIe | Whether the Z80 is running, stopped, or in reset, the bits of its register at `$C07E`, and its instructions. |
| Z-RAM | The model, its memory, the bank in use, the processor that is running, and the clock. |

The logs are in the **View > Logs** submenu, in the same sections as the device
panels: the Disk II, input, video, sound, serial and network logs, and the
[drive, DOS, memory, interrupt, and device
logs](#dos-memory-interrupt-and-device-logs).

Each log filters its rows from its columns' headings, as File Explorer does.
Point to a heading for a chevron at its right, which opens the column's filter.
Tab moves the focus from the list to its headings, and the Left and Right arrow
keys move along them. Alt+Down opens the filter of the heading with the focus.
Click a heading, or press Enter on it, to sort by its column. An arrow at the top
of the heading shows the order. A column of a
few values, such as Source, Severity, Event or Track, lists each value its
events show with a check box, and checking values lists only their rows. A
column of numbers, such as Time, Cycle, Address or Interval, filters by Less
than, Greater than, Equal to or Between, typed as the column shows the value:
a count with its commas, an address after a $, a time of day. Any other column,
such as Event, Text, PC, or Instruction, filters by text it contains or doesn't
contain. A filtered column's heading shows a funnel in place of the chevron,
Clear filter on its menu ends the filter, and the filters are saved with the
log's settings.

### Disk II

A machine with two Disk II cards has a panel for each, and the second card's
title shows its slot, as in "Disk II, slot 5" (`PANEL disk-5`). A second
Mockingboard's panel is the same (`PANEL mockingboard-5`).

The Disk II panel's bar chooses the drives it draws: **D1**, **D2** or
**Both**, the default, which is saved with the debugger's settings. With both,
each drive is drawn side by side where the pane is wide enough and one over
the other where it isn't. Each drive's name is ahead of its head's ruler.
Under the ruler are the head's track, the word Motor, lit while the motor is
on, and the stepper's phases in the order 3 2 1 0, each digit before its lamp,
the last ending at the ruler's right edge. Only the selected drive's phases
and motor are lit. In the rows under the drawing, the Head group lists the
track, then the quarter track, then the phases in the same order.

The drives' reads, writes, and head movements are in [the disk
log](#the-disk-log). To stop on them, see [disk
breakpoints](#disk-breakpoints).

### The disk log

The **disk log** (Ctrl+Alt+L, D) lists what every drive does, in the order it
happened: the Disk II's 5.25-inch drives, 3.5-inch drives, and hard disks. It
also opens from the panels of those devices. Each row has a Severity of Info,
Warning, or Error.

- For a 5.25-inch drive, it shows the motor, a head step or bump, an address
  field, a sector read or written, a disk inserted or ejected, and the drive
  selected.
- For a 3.5-inch drive, it shows the motor, a head step, a change of side, a
  block read or written, and a disk inserted or ejected.
- For a hard disk, it shows each block read or written and each other command,
  such as a status check. If a command fails, its row shows the error. When you
  change a drive's image, it shows a disk ejected and a disk attached.

A row for a disk inserted, attached, or ejected shows the full path of the image
file. If you insert a disk while another one is in the drive, a row for the disk
that came out is first.

The Drive column shows the drive, such as `5.25-inch drive 1`, `3.5-inch drive 2`,
`SCSI ID 6`, or `ProFile`, and the Slot column shows its card. The Location column
shows the place on the disk, such as `Track 17, sector 5`, `Track 17.25` for a
head step to a quarter track, or `Block 412`. If the program hasn't read the track
number yet, it shows `Sector 3, track unknown`.
Sorting by Location puts tracks and sectors in order, and then blocks.

The File column shows the file each sector or block is in. Casso finds it from
the DOS 3.3 catalog and track and sector lists, or the ProDOS directories and
index blocks, that the program read or wrote earlier. A sector or block
read before them has no file.

A seek is one row, from its first track to its last, and so are the address
fields that pass on a track before the sector a program is waiting for. A file's
blocks read one after another are one row, such as `Blocks 63-65`. How to open
these rows is in [one row for several entries](#one-row-for-several-entries).

When a program outside Casso changes the file of a disk that is in a drive, a
row shows it, with the file's new date and what Casso did, such as
`Work.dsk, saved 12/29/2026 3:41:04.417 PM. Casso loaded the new version.` For a
hard disk or a 3.5-inch disk, Casso asks which version to use. Your answer
starts the history again, so the log begins with a row that shows the answer.

The graph over the list has a lane for each drive. The line is gray while a
5.25-inch or 3.5-inch drive's motor is on, blue while it reads, and orange while it writes.
Its height is the track or block, with the first one near the bottom and the last at the top. A drive that
is off, or a hard disk that is idle, is at the very bottom. A mark across the lane is a
disk inserted or ejected in green, a changed file in purple, a warning in
yellow, or an error in red. Rest the pointer on a lane for the track, sector, or
block. **Graph** on the bar hides it.

Under the list, a hex view shows the bytes of the selected sectors and blocks.
The parts of a DOS 3.3 VTOC, catalog sector, or track and sector list, and of a
ProDOS directory or index block, are in labeled boxes, such as `Prev`, `Next`,
and `Entry 3: HELLO`. Rest the pointer on a byte for its field.

### The Mockingboard

The Mockingboard panel is a graphical view of the card's chips, in as many
columns as fit the pane. On a Mockingboard C, the SSI-263's card is across the
top: the phoneme by name, its waveform, its three formants over the pitch's
harmonics, a strip of the recent phonemes with widths by duration under a
Recent phonemes heading, a row under the strip with the same phonemes' labels
in order and an arrow under the one playing, its timing values and its lamps.
To go back through the strip, tilt the wheel over it or turn the wheel while
pressing Shift. Each AY-3-8910's card shows a row per channel: a mute, the
note and frequency, tone and noise indicators, a level meter and a scope. Below
them are a picture of the envelope, the noise frequency, and its 6522's bus
state, AY write count, last AY write, registers, T1 rate and lamps. A tip on
each part shows the raw register values. A mute is for the panel's card alone. It
changes the host's audio only, so it isn't part of machine state or history,
and the muted channel's scope is unaffected. `PANEL` in the console and a saved
state show the chips' values as rows and fields.

### Video and sound logs

The video log shows an entry for each change of video mode (`TEXT`, `MIXED`,
`PAGE2`, `HIRES`, `80COL`, `DHIRES`, `ALTCHARSET` and `80STORE`) with the
machine's cycle count and the scanline and cycle within the line the beam was
at, grouped under the frame each fell in. An access that does not change the
mode doesn't make an entry. While `80STORE` is on, `PAGE2` selects main or
auxiliary memory and page 1 stays on the screen, so the video log omits it; the
memory log lists it. Turning `80STORE` on or off with `PAGE2` on changes the
page on the screen, and that entry lists both.

The video log also shows the reads a program times itself by. A read of the VBL
switch (`$C019`) makes an entry when bit 7 differs from the last read. A read of
the floating bus in a loop, through `$C050` to `$C05F`, makes one entry for the
loop.

The sound log shows an entry for each speaker toggle and each write to a Mockingboard's 6522s, with its cycle count and the cycles
since the last entry of its kind; a port B write that clocks a value into an AY
register also makes an entry for that write, with the register and the value.
A write to a Mockingboard C's speech chip makes an entry too, decoded by
register: the phoneme by name and its duration, the rate, the inflection, the
power state, the articulation and amplitude, or the filter. Entries are added
to both logs all the time, from the start of the session, whether or not the
debugger started the run.

`VIDEOLOG` and `SOUNDLOG` take `CLEAR`, which hides the entries made so far,
`LIST [n]` (the last `n` entries, 100 unless given; a bare `VIDEOLOG` or
`SOUNDLOG` lists) and `SAVE [file]`, which writes every entry since the log
was cleared (`VideoLog.txt` or `SoundLog.txt` unless given). The newest entries
are in memory; older ones are rebuilt from history for each listing, as far
back as history goes, and a rewind drops the entries after the position it
rewinds to. A listing stops rebuilding after five seconds, and its first line
then ends `older history was not searched:`. The cycle count and beam position
are those at the access.

The debugger window lists each log in a separate pane, **Video log** and
**Sound log**, opened from **View > Logs** or from the Video and Mockingboard
panels' menus. A row is an entry, with the text the command lists divided into
columns that can be sorted, displayed, or hidden. The video log shows the
scanline and the line cycle (the CPU cycle within the scanline), whether the
beam was in the picture, in horizontal blanking, or in vertical blanking, and
the display mode after the access. The PC column shows the address and symbol of
the instruction that made it, such as `$0803 SPLIT+3`, and the Instruction column
shows the instruction, such as `STA $C057`. It is the instruction at the time,
even if the program has changed that memory since. The sound log's Interval
column shows the cycles since the last event from the same source, in any sort
order. All the Mockingboards count as one source. The log also shows the Mockingboard's slot
(`S4` for slot 4 on an AY write's line in `SOUNDLOG`), and its source: the
speaker, a 6522, an AY-3-8910, or the SSI-263. A Mockingboard has two 6522s with
an AY wired to each, and `AY 2` is the one wired to `6522 2`. The Source
heading's chevron narrows the rows to the sources checked. Its PC and
Instruction columns show the instruction that made the sound. Scrolling to the top rebuilds older entries from history. Clear and
Save on the pane's bar do what `CLEAR` and `SAVE` do, so the pane and the
command always list the same log.

The sound log combines entries into sounds. The speaker's toggles are one row
for each tone, such as `440 Hz (A4) for 250 ms`, or `Toggled 312 times in 40 ms`
for a sound with no steady pitch. A program's writes to a Mockingboard chip for
one update are one row with the notes, volumes, and noise they set. How to open
these rows is in [one row for several entries](#one-row-for-several-entries).

Many programs change the mode at the same place in every frame. The video log
shows those changes as one row, and its Repeats column shows the number of
frames. Click the arrow there, or press the Right arrow key, to show each one,
and the Left arrow key to hide them again. Turn off **Group entries** on the bar
to show every row, and turn on **Timing reads** to add the reads described
above, in the list and in a lane of the graph.

Over the sound log's list is a graph with a lane for the speaker, one for
each channel of each AY-3-8910 a program wrote to, and one for each SSI-263
speech chip. A lane is up while its channel sounds, and higher for a higher
note. A speech chip's lane is up from each phoneme to the next pause or power
down, at the pitch its inflection sets. With more than one card, each lane
shows the card's slot, such as `Slot 4 AY 1 A`. The tip shows each lane's note,
noise, volume, or phoneme at the pointer. Zoom the graph and select a region of
it as you do in the serial log, and turn it off with **Graph** on the bar.

Over the video log's list are a graph with a lane for each switch and a picture
of the display modes in one frame. The picture shows a band for each mode, with
the blanking dimmed, and the frame's time under it. It is the frame at the
pointer while you point to the graph, and otherwise the selected row's, with a
mark at that row's place. Point to a band for the mode, the scanlines and time it
was on, and the instruction that turned it on. The blanking and the mark have
tips too. Zoom the graph and select a region of it as you do in the serial log.
**Graph** on the bar hides both.

Press Enter on a row, double-click it, or choose **Go to this point in history**
from its menu to move the Wayback Machine to just after the access. The menu can
also show the instruction in the disassembly.

A speaker toggle costs about fourteen nanoseconds of host time, so a program
sounding a note runs one to three percent slower at maximum speed, and a loop
that toggles the speaker as fast as a 6502 can about a sixth slower. Other
I/O, a keyboard poll among it, costs nothing measurable.

### Serial and network logs

The serial log shows the traffic of each 6551: the Super Serial Card's and the
//c's two ports. The network log shows the Uthernet II's sockets. Each opens from
**View > Logs**, or from the serial and Uthernet II panels' menus.

Each pane shows a graph across the top and a list under it, with a splitter
between them. Drag the splitter, or press Tab to get to it and use the arrow
keys, to make the lanes taller or shorter. The serial log's
graph shows a lane for each of TxD, RxD, RTS, CTS, DTR, DSR, DCD and the
interrupt line. TxD and RxD are drawn bit by bit: each byte's start bit, data
bits low bit first, parity bit and stop bits, laid out from the word length,
parity and stop bits in force and the baud rate, as the 6551 times them. A
line rests at mark. The network log's graph shows a lane for each socket, with
the host and port it is connected to, such as `Socket 0: bbs.example.com:80`.
Each state is a band in its color with the state in it. A tick up is a send and
a tick down is a receive.
Sent bytes are orange and received bytes are blue in both logs.

The bar has a toggle for each lane, and Zoom in and Zoom out. The
serial graph is of the selected row's port. Under the graph are the time it is at and
how much time it is wide, with the number of bits that is at the port's baud
rate. The wheel over the graph zooms it around the pointer. Shift+wheel, a
horizontal wheel, or a drag with the middle button pans it. The mouse's back and
forward buttons, or Alt+Left and Alt+Right, move through the zooms, and Ctrl+0
resets the zoom. Selecting a row that isn't on the graph moves the graph to it.

Drag across the graph to select a region, which is shown in amber. Drag either
end of it to change its size, or drag anywhere else to select another. The region
stays selected while you zoom, pan, and select rows. The list scrolls the
region's first row to the top and marks the region's rows in amber, with a bar at
the left edge, a line above the first row and below the last, and a strip on the
scroll bar. If there are no rows in the region, a line marks its place in the
list. Double-click the region, or choose **Zoom to region** on the bar, to fit it
to the graph. A click outside the region, **Clear region** on the bar, or Esc
clears it.

From the keyboard, press Tab to get to the graph. The Left and Right arrow keys
move a cursor across it, and with Ctrl they take bigger steps. Hold Shift to
select a region from the cursor. Press Enter to zoom to the region.

The graph shows the whole log until you zoom in. The **Timeline** strip over it
always shows the whole log. Its marks are taller where there are more entries,
and the part that is on the graph is highlighted. Drag the highlighted part to
move the graph, or drag one of its edges to zoom. Click anywhere else on the
strip to move the highlight there. Double-click the strip to show the whole log
again. When the strip has the focus, Left and Right move the highlight, Up and
Down zoom, Home and End go to the ends of the log, and Enter zooms out to all of
it.

The graphs of the other logs work the same way. To choose the lanes in one, use
**Lanes** on its bar, or right-click a lane and choose **Hide**. **Show all lanes**
brings them back. The serial and network logs also have **Hide** when you
right-click a lane.

To compare two logs, choose **Lanes from the sound log**, or another log, on the
**Lanes** menu. The other log's lanes are drawn under this log's, over the same
time. Rest the pointer on one for its state, or hide it as you do any other.
Choose the command again to take them away. The lanes from a serial log are of
the port with the newest row. A part of an added lane that is older than the
rows Casso loaded for it is marked **not loaded**.

To profile a region of a log, select it and choose **Show region in Profiler** on
the bar. The Profiler opens with the region's cycles as its period.

Rest the pointer on the graph for the state
of each lane turned on: on or off for a control line, mark or space for a data
line with which bit of which byte it is, and for a socket its state and the
bytes it has sent and received. A line that is on, a byte in progress and an
open socket are in their graph colors, and the others are dimmed. A vertical
line marks the pointer's cycle across every lane.

The serial log's list groups the bytes a port sent or received into rows, each
with its length and the start of its text. A row ends with a line of
text, after a pause of half a second, at 64 bytes, or when the other end
answers. An echo doesn't end a row, so a command and its echo are one row each.
The text ignores the high bit, which Apple software sets in text. Bytes that
arrived before the program read the last one are dropped, as on the chip. This is
called an overrun. They are in the row with the bytes around them, which is
marked **Received, 3 dropped (overrun)**, or **Dropped (overrun)** if every byte
was. Bytes received with a framing, parity or overrun error
list the error beside **Received**. A port attached to TCP or the modem also
shows a row for each connection opening and closing, with the other end's
address as its text.

Each block, header, or packet of a file transfer is one row. It shows the protocol,
the block's number, and whether the checksum or CRC is good:

| Protocol | Examples |
|---|---|
| XMODEM, with a checksum or a CRC, and with blocks of 128 bytes or 1K | `XMODEM block 3, checksum good` |
| YMODEM and YMODEM-G | `YMODEM block 0, HELLO.BAS, 1234 bytes, CRC good` |
| ZMODEM, with a CRC of 16 or 32 bits, and with up to 8K of data in a row | `ZMODEM ZRPOS, offset 1024, CRC good`, `ZMODEM data at offset 1024, 1024 bytes, CRC good` |
| Kermit, with all three check types and long packets | `Kermit packet 1, file HELLO.BAS, checksum good` |
| MODEM7 | `MODEM7 file HELLO.BAS`, and then XMODEM blocks |
| SEAlink, Telink, and WXMODEM | `SEAlink block 3, CRC good` |

The `ACK`, `NAK`, `EOT`, and `CAN` between blocks are shown by name. Two or more `CAN`
bytes are shown as `Transfer canceled`. A block that ends early is shown as
`incomplete`. In the hex view, each field of a block is in a labeled box, such as
`SOH`, `Blk`, `Data`, and `CRC`. The line ending and `XON` after a ZMODEM header
are labeled `EOL` and `XON`. If a label is an abbreviation, rest the pointer on
one of the field's bytes for the full name. When the log begins in the middle of a YMODEM, SEAlink, or Telink
transfer, the blocks are shown as XMODEM, because only block 0 is different.

The AT commands a program sends to a modem and the modem's replies are purple,
and are marked **To modem** and **From modem** in place of Sent and Received.
Turn **Modem commands** off on the bar to list only what was sent and received
in a call.

The network log's list shows a row for each send and receive of a socket. It
also shows a row for each register the program writes, each command
to open, listen, connect or close, each change of a socket's state, and each
DHCP message. The registers written for a command are
one row with it, or one row with the address, port, or value they set when no
command follows. Reads of the 6551's status register
don't make an entry. Both logs are rebuilt from history, as the video and sound
logs are, so they follow a rewind or a seek.

Under the list, a hex view shows the bytes of the selected rows, or of the
newest row when none is selected. Bytes sent and received are in the colors
of their lanes, and bytes that were dropped are dimmed. **All bytes** on the bar
shows everything that port or socket sent and received, including dropped bytes,
with the selected
rows' bytes highlighted. Click a byte to select its row and mark its cycle on
the graph, or rest the pointer on it for its time and cycle. Drag the
splitter to resize the hex view, and turn **Hex view** off on the bar to hide
it. Right-click it to copy bytes.

History replays what a serial attachment sends to the Apple at the instruction
it arrived at, and sends nothing to the PC while behind live. The attachments
themselves are in [Serial ports](Serial.md).

What a step back does to the network's connections is in
[the network in history](#the-network-in-history).

### DOS, memory, interrupt, and device logs

Each of these opens from **View > Logs**, and all but the DOS and interrupt
logs from their devices' panels too. A row shows the time, the cycle, the
address of the access or call, the slot, the source and what happened. They
follow a rewind or a seek as the other logs do, and go back as far as history.
The memory, interrupt, and device logs also show the PC and the instruction there,
where the program and not the hardware caused the entry.

- The **DOS log** shows ProDOS's MLI calls and DOS 3.3's file manager and RWTS
  calls: the call, its file, block, or track and sector, how long it took, and,
  if it fails, the error and what it means. A call for an open file shows the
  file's name in the File column. A call that DOS or BASIC.SYSTEM makes for a
  program shows the address of the program's call. DOS 3.3 is found only at its
  48K addresses.
- The **memory log** shows each change of the memory map: 80STORE, RAMRD, RAMWRT,
  INTCXROM, ALTZP, SLOTC3ROM, the auxiliary display pages, the language card,
  and the //c's ROM bank. The Memory column shows the memory the
  program reads and writes after the change. A change that one instruction makes again and again is one
  row with the number of times. The graph over the list has a lane for each
  language card switch, and for any other switch that was on in the time it
  covers. Zoom it, select a region of it, and hide it as you do the sound log's.
- The **interrupt log** shows each interrupt a device requests, from the request to
  the handler's RTI, in one row. It has [columns for the timing and a
  graph](#the-interrupt-log).
- The **device log** shows the bytes a program prints, the //c mouse's movement
  and interrupt switches, the cassette output and input, and the times read
  from a no-slot clock or ThunderClock. A printed line, a tone on the cassette,
  and a movement of the mouse are one row each.

#### The interrupt log

Each request is one row, with the instruction that was interrupted. Its Event is
`Serviced`, `Not serviced` if the device ended the request first, or `Pending`.
A request for a movement of the mouse shows its directions.

| Column | What it shows |
| ------ | ------------- |
| Vector | The address the CPU's interrupt vector points to. |
| Handler | The address and symbol of the program's interrupt handler. When the vector points to Apple's ROM, this is the address at `$03FE` for an IRQ, or `$03FC` for an NMI. |
| Latency | Cycles from the request to the first instruction of the handler. Its tip shows how many of them were with interrupts disabled, to finish the instruction, for the CPU to start the interrupt, and in the ROM. |
| Acknowledged | Cycles from the handler's first instruction until the handler clears the request. |
| Handler time | Cycles from the handler's first instruction to the end of its RTI. When that RTI is to Apple's ROM, the tip shows how many more cycles the ROM ran before the interrupted program went on. |
| Rate | How often the device requests an interrupt. |

The ROM of a //c can end a mouse or serial interrupt without a jump to the
program's handler. Turn off **Group entries** for a row for each step: the request, the
handler's first instruction, the end of the request, and the RTI.

The graph over the list has these lanes. Zoom it, select a region of it, and
hide it as you do the sound log's.

| Lane | What it shows |
| ---- | ------------- |
| One for each device | Up while the device requests an interrupt. |
| Interrupts disabled | Up while the CPU's I flag is set, and yellow while an IRQ waits for it. |
| In handler | Up while a handler runs, and higher for a handler inside another. The cycles in the ROM before and after the program's handler are gray. The label shows the part of the time on the graph that is spent in handlers. |
| Handler stack size | The most bytes of the stack a handler uses. |
| Latency | The latency of each interrupt, until the next one. The bottom of the lane is near the lowest latency on the graph and the top near the highest, and the label shows both, so small differences are visible. |
| Scanline at handler start | The scanline the display is at when a handler starts. |
| Warnings | A missed timer tick, a handler that ends without ending the request, and other problems. Rest the pointer on a mark for the text. |
| BRK and reset | Each BRK and reset, when there are any. |

#### One row for several entries

In the disk, sound, input, network, DOS, memory, interrupt, and device
logs, entries that are parts of one thing are one row. Click its arrow, or press
the Right arrow key, to show each entry under it, and the Left arrow key to hide
them again. The first entry is under the row too, so the bytes of the entries
add up to the row's. The row's tip shows the number of entries and the first of
them.
Turn off **Group entries** on the bar to show every entry on a separate row.
When a filter hides the row but not an entry under it, the log shows that entry
on a row. In the DOS log, a call's row shows its result, so it has no arrow.

Under the disk, DOS, and device logs' lists, a hex view shows what the selected
rows read, wrote, or printed, or the newest row's bytes when none is selected. They are
the bytes at the time of the row, so two writes of the same block each show
their data, also after a rewind or a seek. For a DOS call they are the bytes
the program read or wrote, and the rows of the disk log show each
sector's or block's. A read or write that failed has no bytes. Drag the splitter
to resize the hex view, and turn **Hex view** off on the bar to hide it.
Right-click it to copy bytes.

### The input log

The **Input log** (Ctrl+Alt+L, I) lists the machine's input. Its filters and
columns are saved with the [project](#projects). Text typed or pasted is one row,
such as `Typed "RUN" and Return`, with the program's reads of the keys under it.
The row also shows how many keys were lost because the next one replaced them
before the program read them. The PC and Instruction columns show the instruction
that read the key, button, or paddle.

### The cassette deck

`TAPE PLAY`, `TAPE STOP`, `TAPE REWIND` and `TAPE EJECT` work the transport,
`TAPE INSERT file` loads another tape, and `TAPE` reports the transport, the
place and the length. In batch mode, `--tape file` puts a recording in the
recorder. The //c has no cassette jacks.

## Applesoft BASIC

This section is about Applesoft BASIC. For an Apple ///, see
[Business BASIC](#business-basic).

The debugger stops an Applesoft BASIC program where the interpreter itself passes:
as a line begins, after a statement changes a variable, and on an error. The
commands are Casso commands: `/bpbasic` in Monitor mode, `bpbasic` in GSSquared
mode and `!bpbasic` in WinDbg mode.
[Tutorial 4](Debugger-Tutorial.md#4-debugging-applesoft-basic) uses them on the
Joyport test program.

### BASIC breakpoints and steps

| Command | Effect |
|---|---|
| `BPBASIC 100` | stops as line 100 begins, before its first statement runs |
| `BPBASICVAR A`, `BPBASICVAR N$`, `BPBASICVAR X(2,3)` | stops after the statement that changes the variable or array element |
| `BRKBASIC ON` | stops on an error, whether `ONERR` handles it or not; `BRKBASIC OFF` removes the stop |
| `BASICSTEP` | runs to the start of the next statement, into a subroutine a `GOSUB` calls |
| `BASICLINE` | runs to the start of the next line |
| `BASICOUT` | runs to the statement after the newest `GOSUB` returns |
| `BASICVARS` | lists the simple variables and the arrays, each value as `PRINT` writes it |
| `BASICSTACK` | lists the active `GOSUB` returns and `FOR` loops, newest first |

```text
Breakpoint #0 on BASIC line 100
Breakpoint #1 on BASIC variable A changing: changed from 0 to 1 in line 10, stopped at line 20
BASIC step to line 30
Breakpoint #2 on BASIC error: ?DIVISION BY ZERO ERROR IN 20 (code $85, ONERR on)
```

- A variable is matched as BASIC matches it, by the first two characters
  of its name and its type, so `BPBASICVAR COUNT` watches `CO`. A variable
  that does not exist yet reads as 0 or the empty string, so a breakpoint set
  before the program runs stops the first time the program sets another
  value.
- A variable's value at each statement's start is compared with its value at
  the start of the statement before. A value typed at the prompt, and the
  variables `RUN` clears, stop nothing.
- A line breakpoint may be set before the line is in the program.
- After a line, variable or step stop the PC is $D820, where the interpreter
  starts each statement; after an error stop it is $D412, before the message
  is printed or `ONERR`'s handler runs.
- The steps and the two lists work only with Applesoft BASIC in the $D000 bank. On
  a machine with other code there, they report that Applesoft BASIC is not in
  memory.
- In the Breakpoints pane their Kind is "BASIC" and their Trigger "Line",
  "Variable change" or "Error", and its New menu has "BASIC line...", "BASIC
  variable change..." and "BASIC error...".
- Reverse continue stops on them where a forward run does. A change made
  before the snapshot a replay starts from, by a statement that ends after
  it, is not found. The BASIC steps run forward only.
- With none set, nothing is tested: the interpreter's pages are watched only
  while a BASIC breakpoint or step is active.

### Loading and saving programs

`BASICLOAD file`, or **File > Load BASIC program...**, replaces the BASIC
program in memory with the listing in a text file; the window prompts before
replacing a program, and opens the BASIC program pane. `BASICSAVE file`, or
**File > Save BASIC program...**, saves the program in memory to a text file as
a listing.

### BASIC in the window

**View > Source files > BASIC program** (Ctrl+Alt+P, P) opens the program in a
pane, which stays open across restarts until closed. The pane also opens at
the line when the machine stops in the interpreter while a program runs, and
when a BASIC line breakpoint is set.

- **BASIC program**, a tab beside the disassembly, lists the program as LIST
  prints it, colored, read from memory as the program changes. The line being
  run appears in the PC's row color and arrow; its statement is in full color and the
  line's other statements are muted. Enter or a double-click on a row sets a
  line breakpoint there, or clears the one there. With the keyboard focus in
  this pane, Step into runs `BASICSTEP`, Step over `BASICLINE` and Step out
  `BASICOUT`. With heat on, its **Heat** column colors each line by how often
  it ran; see [heat columns](#heat-columns).
- **Autos** lists the variables while the machine is stopped in a running
  program and the program pane is on screen: the ones the statement being run uses, then the ones the statement
  just run used, so a step past `I = I + 1` lists I there too. An array
  element is listed as the statement writes it: `S(I)` shows the element for
  the current value of I. An element that doesn't exist yet, or whose
  subscript calls a function such as `INT`, isn't listed. A value that changed
  since the last stop is in the changed color.
- **Watches** lists the variables you add. `W` with a variable or array
  element as BASIC writes it, such as `A$`, `N%` or `X(2,3)`, watches it, as
  it does a plain name the stopped program has, unless a symbol has the name;
  text typed in the add row is read the same way. `W BASIC name` always
  watches the variable. A subscript can be an expression with numbers,
  variables, other elements, `+`, `-`, `*`, `/` and parentheses, so `S(I)` and
  `N$(I+1)` follow I as it changes. Subscripts can't call functions. An
  element that doesn't exist shows `--`. `WL` lists each with its value, and
  the debug project saves them as `WA BASIC name`.
- **BASIC variables**, a tab beside Watches, lists every simple variable and
  array element, each value as `PRINT` writes it. The tab opens at the first
  stop in a BASIC program and stays closed once you close it;
  **View > BASIC variables** opens it again. BASIC reads only a name's first
  two characters, so `HIGH` and `HI` are one variable, and in Autos and
  Watches the characters past the second are dimmed.
- **Call stack** lists the active `GOSUB` returns and `FOR` loops first,
  newest first, each with its line; Enter or a double-click brings the line
  into view in the program pane.

At the `]` prompt no line is marked.

### Business BASIC

On an Apple ///, the BASIC commands and panes work with a Business BASIC
program. Releases 1.0, 1.1, 1.2, 1.23 and 1.3 are supported, and the debugger
detects which one is in memory. In [Apple II
emulation](Apple3.md#apple-ii-emulation), they work with Applesoft BASIC.

- Every character of a variable's name counts, so `BPBASICVAR TOTAL` and
  `BPBASICVAR TOTALS` are for two variables. A name can have periods.
- A long integer's name ends with `&`, as in `BPBASICVAR BIG&`.
- After a stop, the PC is in the interpreter, at an address that depends on the
  release.
- `BASICLOAD` stores a listing as typing its lines would, and clears the
  variables. Load a program at the `)` prompt, not while another one runs. A
  listing dropped on the emulator window loads the same way.
- `BASICLOAD` reads a text listing only. A tokenized program is loaded from a
  disk with Business BASIC's `LOAD`.
- Before Business BASIC is in memory, each command is the error `Business BASIC
  is not in memory.`

## The Apple ///

The Apple /// and Apple /// Plus have up to 256K of memory in banks, and three
registers that select what the processor accesses. The machines themselves are
documented in [Apple3.md](Apple3.md).

### Addresses in a bank

One 32K bank at a time is switched in at `$2000-$9FFF`. Put a word ahead of an
address to choose the memory, whatever is switched in:

| Address | Memory |
|---|---|
| `3000` | `$3000` in the memory the CPU has switched in |
| `BANK2:3000` | `$3000` in bank 2. Banks cover `$2000-$9FFF`. |
| `SYSTEM:A000` | `$A000` in the system bank, which covers `$0000-$1FFF` and `$A000-$FFFF` |
| `ROM:F000` | `$F000` in the ROM, which covers `$F000-$FFFF` |

The words work in the memory commands, as [bank prefixes](#bank-prefixes) do,
and in execution and data breakpoints, watches, bookmarks, symbols, and data
marking. The Monitor and GSSquared modes separate them with a slash:
`BANK2/3000`.

- A breakpoint on `BANK2:3000` stops in bank 2 only. One on `3000` stops in
  every bank.
- `SYM LOAD prog.dbg,BANK2:0` loads a debug file for a program in bank 2.
- A bank the machine doesn't have, or an address outside the word's range, is
  an illegal address.

### The bank, environment, and zero page registers

`R` lists the environment, bank, and zero page registers as `E`, `B` and `Z`
after the 6502's, and sets them: `R B 1` switches in bank 1. In the Registers
pane, the tip over each one lists what its bits do.

```text
A:3F X:00 Y:00 P:24 S:FF PC:F511 E:77 B:01 Z:1A  ..R..I..
```

`BPREG` stops when one of them changes:

| Example | Stops |
|---|---|
| `BPREG BANK` | when the bank register changes |
| `BPREG BANK 2` | when it changes to 2 |
| `BPREG ENV BIT 0 1` | when bit 0 of the environment register changes to 1 |
| `BPREG ZP 1A` | when the zero page register changes to $1A |

### Extended addressing and SOS calls

With the zero page moved, an instruction such as `LDA ($BC),Y` can access any
bank. When the machine is stopped at one, the disassembly shows the address it
accesses:

```text
6814: B1 BC    LDA  ($BC),Y  ; -> BANK0:289C
```

A SOS call is one line, with the call's name and the address of its parameter
list, and Step over runs the whole call:

```text
3120  00 C8 40 31  SOS OPEN, $3140
```

### Apple /// panels

**View > Device panels** lists Memory and banking, VIA D, VIA E, Video,
Character set, Keyboard, Floppy drives, Sound, Clock, Serial port, Joystick
ports, and Slots. `PANEL` lists them in the command box.

### The debugger in Apple II emulation

In [Apple II emulation](Apple3.md#apple-ii-emulation), the symbols, `MAP`, the
soft switches, and the BASIC commands are those of an Apple ][ plus.

## C programs

A program built with llvm-mos and `-g` has DWARF 5 debug info in its ELF
file. With that file loaded, the debugger lists a function's parameters and
locals with their C types, expands structs, arrays and pointers, evaluates C
expressions in watches and breakpoint conditions, steps by C statement, and
lists inlined functions on the call stack. [Tutorial 9](Debugger-Tutorial.md#9-debugging-a-c-program-built-with-llvm-mos)
is a walk-through. A cc65 program has source lines, breakpoints, and stepping, but no C values; see
[cc65 programs](#cc65-programs). Calypsi's 6502 compiler and SDCC's 6502 port
aren't supported. Support will be added if there is interest.

### Building and loading a C program

```text
mos-apple2-clang -Os -g -o prog.sys prog.c
```

`prog.sys` is a ProDOS SYS file that loads at $2000, and it can be run from
the monitor. The linker writes the ELF file `prog.sys.elf` beside it. The
debugger finds an ELF by its contents, not its extension.

| To | Use | Result |
|---|---|---|
| Run the program | `BLOAD prog.sys.elf`, or **File > Load file into memory...** | The ELF's segments are in memory at their addresses, the PC is at its entry point, and its debug info is loaded. The reply has the entry point and the count of C functions and source files. An address is an error, since the ELF has the load addresses. |
| Read only the debug info | `SYM LOAD prog.sys.elf`, or **File > Open symbol or debug file...** | The symbols, the C source lines and the C debug info are loaded. The program is not touched. |
| Load a program that has its ELF beside it | `BLOAD prog.sys` | `prog.sys.elf` loads as a debug file, source-statement stepping turns on, and an open debugger window opens the source with the PC's line in the middle of the document, or `main`'s line while the PC has no source line, and puts the PC in the middle of the disassembly. Without it, `prog.dbg` and then `prog.sym` beside the program load, as for any binary. |

An ELF with no DWARF 5 debug info loads its symbols only, and the reply shows the
line `<file> has no DWARF 5 debug info, so only its symbols are loaded. Build
with -g for C debugging.` Source paths in the ELF are relative; they are
looked for beside the ELF, then in the folders where sources were found before.

At the first stop with the PC in the ELF's code, the code segments are
compared with memory. When they differ, the file's C info is turned off, and
the console shows the line `The program in memory doesn't match <file>, so its C
debug info is off. Load the ELF that was built with this program.` Data
segments aren't compared, since the program changes them. When an ELF and a
cc65 debug file are loaded for the same addresses, the later load replaces the
earlier one, as for any two debug files.

### C watches and locals

While the PC is in C code with debug info, the **Locals** pane shows the
parameters and locals in scope at the PC of the selected frame,
the inlined function's when the PC is in one. A block's variables are listed
only while the PC is inside the block. Each row shows the variable's C type in
the Type column, and its value read from wherever the compiler put it at the
PC: a register, a zero-page byte, a soft stack slot, or a constant.

The Autos, Locals, Watches and BASIC variables panes are tabs of one group, in
that order.
A layout saved before the Autos pane gets it as a tab beside Watches. The
Autos pane is in the View menu with or without C debug info. The Locals pane appears when the debug info of an
llvm-mos ELF file loads and goes away when no C debug info is loaded, as the
Imaginary registers and Soft stack panes do. A pane closed while the info is
loaded stays closed until the next ELF file loads; **View > Locals** opens it
again. It has no add row, so a C watch is typed into the Watches pane.

- A struct, union or array shows a triangle in a slot before its name. While a
  list has such a row, a row with no triangle has the same slot blank, so
  names at one depth line up with each other. A list with no such row, as
  Autos and Locals often are, has no slot, and its names start at the
  column's left edge. The Right arrow opens it and
  the Left arrow closes it; so do one click on the slot, which is at least a
  row high, Enter and a double-click. Its members or elements are listed under
  it, one step in. A pointer opens to what it points to. The Left arrow on a
  member selects its parent row.
- A value that can't be read shows the reason in the Value cell, in the error
  color. A variable with no location at the PC is a dimmed `<not live here>`
  when the debug info puts it elsewhere at other addresses, and its tip shows
  the places and the range (`in RC3 from $20F0 to $20FB`). It is a dimmed
  `<optimized out>` when it never has a location. A struct's summary shows the
  same short forms: `{whole=<not live here>, ...}`. A variable with a constant value shows the value. The
  other texts are `not available` where the location can't be read, such as a register of an
  outer frame with no history at its call, `'x' isn't in scope here`,
  `'x' has no member 'm'`, or `can't read memory at $hhhh`. A struct's members
  are read one at a time, so one member can have no value while the others
  have values.
- In a C function with line info, and with its source on screen, the Autos
  pane lists C variables: everything the current source
  line reads or writes, in the order the line has it. They are parameters,
  locals and globals, and each member expression such as `p->x`, `p.y` or `a[2]`
  is a row after its variable. A variable that has members, such as
  a pointer or a struct, is a row that starts closed. Then, in red, what
  the statement above the line in the source assigned: the target of `=` or of
  a compound assignment such as `+=`, and the operand of `++` or `--`. What
  that statement only read is not listed, and a variable it assigned that the
  line also uses is listed once. For an element or member, such as
  `gGrid[r][col]` or `p->y`, there are two rows: the variable it is in, in red,
  and the element or member itself, in red. Opened, the rows down to the element
  or member are red, as `[0]` and then `[1]` inside it, picked by the
  subscripts' values when the statement ran. As in Visual Studio, any row whose value changed since the last stop is
  red, opened rows included, and no row is in italics. The text is read as C: names in
  comments and string literals, and called functions, are not rows. The
  statement above is the nearest line above with code; a brace in the first
  column ends the search, so a function's first statement has no statement above.
- Typing a C expression in the add row adds a C watch, with the expression's
  type in the Type column. Its rows are read again at every stop, against the
  selected frame; a global is always in scope.
- A scalar's value is edited in place, as any watch's is. The new value is
  written to the variable's location. A struct, union or array has no value
  to edit, and editing a value that is a constant in the optimized code is an error:
  `This value is a constant in the optimized code, so it can't be edited.`
- A global or file static that shares its name with one in another file is
  listed as `file.c::name`, and typed that way.
- Hovering a C variable in a source document, or in a source row of a
  disassembly view, shows a tip with its type, name
  and value, and a line for each member, element or target one level down.
  A local that is not in scope in any frame has no tip.

### C expressions

A watch or a breakpoint condition is a C expression when a name in it, other
than a member after `.` or `->`, is a C variable of the loaded program: a
parameter, a local, a global or a file static, whether or not it is in scope
at the PC. Any other text is read by the evaluator of the other expressions, so
`$C000.b`, `@A` and `10 + 5` read as they do in
[a condition](#conditions): there, a bare number is hex and `10 + 5` is $15.

A C expression has C's operators and precedence over:

- variables, `.` and `->` members, `[ ]` elements, `*` and `&`;
- casts to a type of the program, such as `(uint8_t) x` or `(struct ball *) p`;
- numbers and character constants as C writes them;
- `@A`, `@X`, `@Y`, `@P`, `@S` and `@PC`, the CPU registers as in other
  expressions, and the soft registers `RC0` to `RC31` and `RS0` to `RS15`.

Numbers are C's, so a bare number is decimal:

| Written | Value |
|---|---|
| `10` | decimal 10 |
| `010` | octal, 8 |
| `0x10` | hex, 16 |
| `$10` | hex, 16, unless the program has a variable called `$10` |

`bounces > 10` compares with decimal 10. A literal can have the `u` and `l`
suffixes, and values have C's integer types and promotions. Calls and
assignments are errors: `Function calls aren't supported in watches.` and
`Assignments aren't supported in watches; edit the value instead.`

While the PC is in C code, a name is the variable in scope, then an RC or RS
register, then a symbol. Elsewhere a symbol comes first. A name that is a
variable of the program but isn't in scope is an error, never a symbol.

```text
b->x + b->dx
rowBase[y]
bounces > 10 && b->y == 23
(uint8_t) (bounces + 1)
RC2 == 0
```

### C conditions

`BP`, `BPX` and the other breakpoint commands take a C expression after `IF`,
and so does the **Condition** field of the breakpoint dialog while C debug
info is loaded: `BP bounce.c:101 IF bounces > 2`. The dialog checks
a C condition with the C parser, against the program's variables and types, so
a syntax error, a call or an assignment is an error when the breakpoint is
set. It can't check scope: a local is in scope only where the breakpoint
stops, so the dialog accepts a local's name. With no C debug info loaded, a C
name is an unknown symbol, which is an error in the dialog.

In a condition, `a`, `x`, `y`, `p`, `s` and `pc` alone are the registers, even
when the program has a variable of that name, so `IF x == 5` tests the X
register. For the variable, write what only C reads: `p->x`, `a[2]`, or a cast,
as in `IF (int) x == 5`.

A C condition is evaluated against the innermost frame at each hit. A false one
neither stops the machine nor counts a hit. Nor does one with a variable that
isn't in scope there, and the console shows one message for the breakpoint:
`Breakpoint #3 didn't stop: IF count > 5 can't be evaluated: 'count' isn't in scope here.`
One that can't be evaluated for another reason, such as a division by zero,
stops the program, and the stop line shows
`if <condition>, which can't be evaluated: <reason>`.

### Stepping and the call stack in C

With `SRC ON`, **Debug > Step by source line**, or the focus in the source
pane, a step goes by C statement:

- Step into stops at the first statement of another line, or of an inlined
  call it enters. A function the compiler inlined has no `JSR`; step into
  enters it at its first statement.
- Step over stops at the next statement of the same function or its caller,
  running through calls and inlined calls.
- Step out of an inlined call stops at the first statement after it, in the
  function that contains it. Step out of a function stops right after the call
  returns, on the caller's line.
- A line the compiler split into several ranges is one stop per statement
  boundary its line table marks, not one per range.

The call stack pane lists the C frames first, innermost first. A row shows the
file and line in the **Call site** column, the function in **Routine**, and
`C`, or `C, inlined` for a function the compiler inlined, in **Origin**; a
frame in code with no C function shows its address and `no C function`. Enter or
a double-click on a C row selects that frame, so the Watches pane lists its
parameters and locals, and brings its line into view in the source. A caller's
line is its call site. Each call of a recursive function is a separate frame, with separate soft
stack slots. An inlined function shares the soft stack
frame of the function that contains it.

A caller's variable that is in A, X, Y or an RC register reads from history at
the call, where history has that point, and `not available` otherwise. A frame
found only by the stack walk has no soft stack locals.

### RC and RS registers and the soft stack

While llvm-mos debug info is loaded, the **Imaginary registers** pane lists
**RC0** to **RC31**, the bytes of zero page llvm-mos uses as registers, and
**RS0** to **RS15**, the words over each pair of them. Each register is a cell
such as `RC5  $1F` or `RS0  $BF00`. The cells fill down a column and then
across, in as many columns as fit the pane's width, so a wide pane shows all 48
at once and a narrow one scrolls. A register that changed since the last stop
is in the color the Registers pane uses for a changed value. The tip over RS0
is **RS0 (soft stack pointer)**; a changed RS0 shows that line and the
usual changed-value line below it.

A segmented control at the top of the pane chooses **RC (8-bit)**, **RS
(16-bit)** or **Both**. The choice is saved with the debugger's other
settings, and **Both** is the default. RS0 is in every choice: in **RC (8-bit)**
it is the last cell, after RC31.

Tab goes to the segmented control and then to the cells, and Shift+Tab goes
back, at any text size. The segmented control takes the focus from a Tab or a
click, and from nothing else: activating another pane does not move it there. The arrow
keys move between cells, Home and End go to the first and last, and Page Up and Page Down
go to the top and bottom of a column. Enter, F2 or a double-click edits the
selected value in place while the machine is paused: Enter commits it and
Escape cancels. An RC cell takes a byte and an RS cell a word, and each writes
zero page. Ctrl+Z and Ctrl+Y undo and redo an RC edit. `R` lists the
registers, each with its label, eight to a line: `RC0:  00    RC1:  11 ...`, then `RS0:  BEFE  RS1:  0000 ...`. A register's label and value are joined by no-break spaces, so a long line wraps between registers and never between a register and its value. `R RC3 5` or `R RS1 1234` sets one. Without llvm-mos debug info
they are not registers.

The pane appears when the debug info of an llvm-mos ELF file loads, and goes
away when no C debug info is loaded, as with no debug file or a cc65 one. A pane closed
while the info is loaded stays closed until the next ELF file loads; **View >
Imaginary registers** opens it again.

The **Soft stack** pane shows a line with RS0, such as **RS0 (soft stack
pointer): $BEFE**, over a list of the soft stack. Each row shows the **Function**
whose frame has the bytes, the **Address**, up to eight **Bytes**, and the
**Local** that has them, or `(no local)` in the muted color. A function's
name is on every row of its frame, and in the muted color on every row after the
first, so each frame starts where a name is not muted. A function's
rows run from its RS0 up to that of the next function out, or to the top of the
soft stack for the outermost. A frame past 512 bytes ends in a row of `...`, and
a byte that can't be read is `??`. A variable of an inlined function labels a row
of the function that contains it, with the inlined function's name and
`(inlined)` as the row's function. A double-click or Enter on a row goes to its
address in memory. The pane appears and goes away
with the Imaginary registers pane, and stays closed after a close until the
next ELF file loads. The Registers and Stack panes show only their usual rows.

### C over MCP

With llvm-mos debug info loaded, the `registers` reply has the maps `rc`, with
a number for each of `RC0` to `RC31`, and `rs`, with one for each of `RS0` to
`RS15`. A stop reply in C code has `frames`, a list of the C frames, innermost
first, each with `function`, `file`, `line` and `inlined`; a stop on a C
condition that couldn't be evaluated has `conditionError`. The reply to a
`BLOAD` of an ELF has `entry`, the PC it set. [DebuggerForAgents.md](DebuggerForAgents.md)
lists the tools.

### cc65 programs

A cc65 debug file (`ca65 -g`, `ld65 --dbgfile`) has no types and no reliable
locations for local variables, so the debugger can't show C values. It does the
following:

- Stops, steps, and breakpoints go by C line. A step into a call to cc65's
  library runs the library's code and stops at the next C line. A step into
  hand-written assembly in the program stops there. To step through the
  library, use `SRC OFF`.
- A function or global can be typed by its C name: `BP main` and `WA count` find
  the labels `_main` and `_count`. A C name is matched in its exact case, ahead
  of any other symbol, so `draw` is the program's function and `DRAW` is the
  ROM's. A global is watched as bytes, since the file has no type for it.
- The call stack, the profiler, stop messages, and the Breakpoints pane list a
  function by its C name. The disassembly and the symbols panes list its label.

When a cc65 debug file with C symbols loads, the console and MCP replies end
with the line

```text
<file> is a cc65 debug file. cc65 debug files have no types and no reliable locations for local variables, so C values aren't shown. You can step and set breakpoints by source line, and use functions and globals by name. For full C debugging, build with llvm-mos.
```

`<file>` is the file's name without folders. The window also shows an infobar
with that text the first time a path loads. Tab stops on **Don't show again**
and the close button, and a click on one focuses it. **Don't show again** turns
it off for every file, and the choice is saved. The close button closes the
infobar for that path. Click it, or press Enter or Space on it. A debug file
with no C symbols doesn't show a notice. **Tools > Options... > C debugging > Show the cc65 debug
file notice** turns the infobar back on, and it shows again for files it was
shown for before.

### C debugging limits

- A function entered by a `JMP`, a tail call, has no frame: the
  function that jumped isn't on the call stack, as in any debugger with no
  unwind info.
- Code with no line in the ELF, such as the SDK's runtime or an interrupt
  handler, has no source line; the call stack lists it by address.

## Pascal programs

Programs for Apple Pascal 1.0, 1.1, 1.2, and 1.3 on the Apple II, and for
Apple /// Pascal 1.0, 1.1, and 1.2, are compiled to p-code, which an
interpreter runs. While one of those interpreters is in memory, the debugger
works at three levels: lines of Pascal, p-code instructions, and the
interpreter's 6502 instructions. The run-time versions that Apple licensed
for selling programs work too, as in Wizardry, and so does an interpreter
Casso doesn't have in its table when its p-code loop can be found. Otherwise
the Pascal panes aren't in the View menu, and the `PASCAL` commands fail with
the reason.

### Listings and decompiled Pascal

A program's source comes from the listing its compiler wrote, or from its
p-code.

**A listing** is the text file the compiler writes with `(*$L+*)` or
`(*$L <file>*)` in the program. It has each line with the code's position, so
it's the source as it was written, with its identifiers and types. There are
three ways to load one:

- Put its disk in a drive. The listing loads when the program stops, and an
  infobar has its file name.
- Drop the file on the debugger, or use **File > Open symbol or debug file...**.
- `PASCAL LISTING <path>`.

A program can have a listing for each unit it was compiled from. Each listing
is compared with the program's code, line by line. One that is from another
version of the program isn't used, and an infobar has the reason.

**Decompiled Pascal** comes from the p-code when no listing has the procedure. It has the program's loops, branches, `CASE` statements, and
expressions, with made-up identifiers: `PROC2` is procedure 2, and `L3` is the
word 3 of its variables. Its lines have breakpoints, steps, and variables as
a listing's have. With a listing loaded, **Show decompiled Pascal** on a line's
menu opens this text, and **Show listing** goes back.

A procedure is listed as p-code, with the reason, when:

- its p-code was changed after it was compiled;
- its p-code is damaged or encrypted;
- it was built with another compiler, such as Apple FORTRAN's or Apple Pilot's;
- it has an instruction pattern Casso doesn't recognize.

An assembly procedure is listed as 6502 instructions.

`PASCAL DECOMPILE` prints the running procedure's Pascal, and `PASCAL DECOMPILE
<file>` a code file's. Casso Explorer has the same text in the preview of a
code file and in **Copy to folder with options**.

### Labels

Change the identifier and type of a decompiled procedure, variable, or record
field. **Label <identifier>...** is on the menus of the source, the P-code pane,
Locals, and the call stack, and Ctrl+K, L opens it from the keyboard. The new
identifier replaces the old one in the text, the panes, and the commands. A
type is written as Pascal writes it, such as `ARRAY[1..3] OF INTEGER`.

```text
PASCAL LABEL PROC2 ADDSCORE
PASCAL LABEL PROC2.L3 BONUS : INTEGER
PASCAL LABEL
PASCAL UNLABEL PROC2.L3
```

Labels are saved in the debug project. While a listing is loaded, its
identifiers are used instead.

### Pascal steps and breakpoints

The step unit is a 6502 instruction, a p-code instruction, or a line. A click
in the source, the P-code pane, or the disassembly sets it, and so does
**Step by** on the status bar or `PASCAL STEP 6502|PCODE|LINE`. Step into, over,
out, and back go by that unit. A step over a line runs the procedures it calls
to their ends. A step by line into a procedure stops at its first line, and
into an assembly procedure at its first 6502 instruction.

| Command | Stops |
|---|---|
| `BP PASCAL <file>:<line>` | before the line's first instruction, or the next line's that has code |
| `BP PASCAL <segment>.<procedure>+<offset>` | before that p-code instruction |
| `BP PASCAL CHANGE <expression>` | at the line after one that changes the variable, with its old and new values |
| `BP PASCAL ERROR [<number>]` | at the instruction with an execution error, before the system restarts |

F9 sets a breakpoint on the selected line or p-code instruction, and the
breakpoint dialog has all four kinds. A breakpoint is for one version of one
program, and works wherever the segment loads. One in a segment that isn't in
memory starts to work when it loads. ` IF <condition>` after the first two
takes a Pascal expression:

```text
BP PASCAL LOOPS.LST:21 IF (I > 3) AND (PLAYERS[I].NAME = 'ADA')
```

### Pascal panes

**P-code** lists the instructions of the procedure selected on the call stack,
with the next one marked. The Comment column shows what each one does, such as
`Push the address of PLAYERS`, so you don't need to know p-code. The next
instruction also shows the values it uses and its result, and an arrow to its
target if it jumps.
The Pascal lines are above their instructions. The toolbar turns the comments,
the source lines, and the heat column on and off. Drag the yellow arrow to another
instruction to run that one next. View > "P-code" opens up to four views, each
on a different procedure. Ctrl+K, G goes from a Pascal line to its p-code, and
from an instruction to its line. **Pascal registers** has the Pascal
interpreter's registers and position. **Pascal stack** has the intermediate
values that p-code instructions work on. Double-click a value to
change it. The three open when a Pascal program is in memory, and are in the
View menu then. A pane you close stays closed until the next program.

The call stack lists the Pascal procedures in progress, each with its line, or
its segment, number, and offset when it has no line. **Locals** lists the
selected procedure's parameters and variables. Expand a record, an array, a set,
or a pointer for its parts. A `VAR` parameter has the value of the variable that
was passed. A pointer that is `NIL` or outside the heap has that
in place of a value.

With the Pascal source on screen, **Autos** lists the variables the line uses and,
in red, the ones the last line you stopped at assigned. With the P-code pane on
screen, it lists what the next instruction uses: the variable it reads or writes,
and the values it takes from the Pascal stack, as `stack 0` for the top one. What
the instruction before it wrote is in red. A variable with no declaration, as
in a program with no listing, is `word 5` in a procedure or `global 5` in the
program. A variable in a unit's data isn't listed for an instruction.

A bookmark added on a Pascal line or a p-code instruction is at the address of
its code. Going to it opens the source at the line while the segment is there.

### Pascal expressions

A watch and the condition of a breakpoint can be a Pascal expression, by the
rules of the program's types: variables and their parts, constants, sets, the
arithmetic, Boolean, and relational operators, `IN`, and the functions `ABS`,
`CHR`, `EOF`, `EOLN`, `LENGTH`, `ODD`, `ORD`, `PRED`, `ROUND`, `SQR`, `SUCC`,
and `TRUNC`. A variable is the one that the selected procedure would use.

```text
WA EXPR PLAYERS[I].SCORE DIV 10
PASCAL SET PLAYERS[1].NAME := 'BLAISE'
```

An expression with no value has the reason in its place. A condition with no
value stops the machine once, with the reason.

### Pascal commands

| Command | Does |
|---|---|
| `PASCAL` | prints the interpreter's version, and the current segment, procedure, offset, and line |
| `PASCAL LISTING <path>` | loads a listing |
| `PASCAL SEGMENTS` | lists the segments in memory, each with its code file |
| `PASCAL REGISTERS`, `PASCAL STACK` | print the interpreter's registers and its stack |
| `PASCAL VARIABLES [<frame>]` | lists the variables of a procedure on the call stack, 0 for the innermost |
| `PASCAL SET <variable> <value>` | changes a variable, a register, or with `PASCAL STACK <index> <value>` a stack word |
| `PASCAL STEP 6502\|PCODE\|LINE` | sets the step unit |
| `PASCAL PROFILE PROCEDURES\|6502` | sets what the profiler lists |
| `PASCAL PCODE [<segment> <procedure>]` | lists p-code |
| `PASCAL DECOMPILE [<segment> <procedure>]`, `PASCAL DECOMPILE <file>` | prints decompiled Pascal |
| `PASCAL LABEL <target> <identifier> [: <type>]`, `PASCAL UNLABEL <target>` | add, change, and remove labels |

Over MCP, the `pascal` tool returns these lists, `step` has a `unit`, and
`command` runs the rest. A stop in a Pascal program has a `pascal` section with
the segment, procedure, offset, file, and line.

### The profiler in a Pascal program

The Profiler lists the Pascal procedures, and its flame graph and call tree go
by the procedure that made each call. A procedure's cycles include those the
interpreter, the ROM, and the disk drivers took to run its p-code. Choose
**6502 routines** in the pane's bar to list the interpreter's routines instead.

### Pascal debugging limits

- A line with several statements is one line to a step or a breakpoint.
- A variable has the value in memory, so before its first assignment it has
  whatever was there.
- Apple FORTRAN and Apple Pilot programs debug by p-code instruction.

## Z80 code

On a machine with a Z80 card, the debugger works on the code of either
processor. The cards are the Microsoft Z-80 SoftCard, the Microsoft Premium
SoftCard IIe, and a Z-RAM with a Z80. One processor at a time is current. The
panes and commands are for that one.

### The current processor

At each stop, the current processor is the one with the next instruction. On a
Premium SoftCard IIe both processors run, so there it is the one whose
breakpoint or step stopped the machine. A pause there selects the Z80 while it
runs, and the 6502 while the Z80 is stopped or waiting for it.

To change it, click the processor on the status bar, or use **Debug > Switch to
Z80**, Ctrl+Alt+Z, or the `CPU` command:

```text
CPU               the current processor
CPU Z80           the Z80
CPU 6502          the 6502 or 65C02
Z80:R             one command for the Z80
M6502:U 0300      one command for the 6502
```

The Disassembly, Registers, Flags, Stack, and Call Stack panes switch together,
with the processor in the title, as in "Disassembly - Z80". The Breakpoints and
Trace panes list both processors and have a **CPU** column. When the
other processor runs next, the tip over the status bar's processor specifies it.

`A`, `JSR`, `NOP`, `POP`, and `PUSH` are for the 6502 only. So are source lines,
Applesoft BASIC, C, and `BRK`, interrupt, and disk breakpoints. There is no Z80
assembler.

### Z80 addresses

A Z80 card maps memory differently from the 6502. With a SoftCard or a Z-RAM,
Z80 address `$0100` is the 6502's `$1100`. A Premium SoftCard IIe's Z80 runs in
auxiliary memory. An address in a Z80 view is always the Z80's.

In text, only a Z80 address has a prefix, as in "at Z80:$0100". The same prefix
goes ahead of an address in a command:

```text
D Z80:0100              dump from Z80 address $0100
S Z80:0100:7FFF C3      search the Z80's memory
D M6502:0400            dump 6502 address $0400 while the Z80 is current
```

An address with no prefix is the current processor's. In the Monitor and
GSSquared modes the separator is a slash: `Z80/100`. A memory window's bank list
has **Z80** too, except for a Premium SoftCard IIe.

### Z80 registers

`R` prints and sets the Z80's registers while it is current: `AF`, `BC`, `DE`,
`HL`, the alternates `AF'`, `BC'`, `DE'`, and `HL'`, `IX`, `IY`, `SP`, `PC`, `I`,
`R`, `IM`, `IFF1`, and `IFF2`. A click on a value in the Registers pane changes
it. The flags are `S`, `Z`, `Y`, `H`, `X`, `P/V`, `N`, and `C`. `Y` and `X` are the
undocumented bits 5 and 3.

### Z80 breakpoints

A breakpoint is for one processor. `BP 0100` sets one for the current processor
and `BP Z80:0100` for the Z80. A Z80 breakpoint is saved with the prefix, as
`Z80:BP 0100`.

```text
BP Z80:0100                     stop before the instruction at $0100
BP Z80:0100 IF HL == 4000       with a condition
Z80:BPR SP =3000                stop when SP is $3000
Z80:BPMW 2000:20FF              stop on a write to Z80 memory
Z80:BRKOP ED B0                 stop on an opcode
Z80:BRKOP LDIR                  stop on every opcode of a mnemonic
```

- A condition, a log message, or an action uses the registers of the
  breakpoint's processor. For the Z80's flags, use `F.S`, `F.Z`, `F.H`, `F.P`,
  `F.N`, and `F.C`.
- A memory breakpoint stops for a read or a write by either processor. It is
  listed at the address it was set with.
- An opcode with a prefix needs the prefix: `CB 46`, `ED B0`, or `DD 21`. For
  `DD CB` and `FD CB`, type the opcode that follows the offset, as in
  `DD CB 46`.
- `BRKUNINIT` stops only for the 6502's reads.
- The breakpoint dialog has a **Processor** list for the types that can be for
  either processor. It starts at the current one, or at an edited breakpoint's.

### Stepping, trace, and history for Z80 code

The step commands are for the current processor. On a SoftCard or a Z-RAM:

- A step into a write that passes control to the other processor stops at that
  processor's first instruction, and it becomes the current one.
- A step over the same write runs the other processor's turn and stops at the
  instruction after the write.

On a Premium SoftCard IIe the other processor runs on for the time the step
takes. Step over runs a call, an `RST`, or a repeating instruction such as
`LDIR` to its end.

The trace lists both processors' instructions in the order they ran. The
**Show:** list in the Trace pane chooses both processors or one. `HISTORY SAVE`
has the same choice, and columns for the Z80:

```text
HISTORY SAVE run.txt CPU Z80
HISTORY SAVE run.txt COLUMNS CPU,PC,INSTR,AF,HL
```

The step back, reverse run, and history commands work for Z80 code.
`HISTORY FIND WRITE` finds writes by both processors, and takes a Z80 address
with the prefix, as in `Z80:HISTORY FIND BACK WRITE $2000`.

### Z80 symbols

The Z80 has a separate set of symbols. While the Z80 is current, the symbol
commands and the Add symbol dialog use it. CP/M's addresses are built in:
`WBOOT`, `IOBYTE`, `CDISK`, `BDOS`, `FCB`, `FCB2`, `DBUFF`, and `TPA`. While CP/M
is in memory, so are the entries of its BIOS, such as `CONIN` and `CONOUT`.

`SYM LOAD prog.sym` loads the `.SYM` file that Microsoft's L80 and Digital
Research's MAC, RMAC, and LINK write. Switch to the Z80 first, or use
`Z80:SYM LOAD prog.sym`.

### The Z80 call stack

`CALLS` and the Call Stack pane list the Z80's calls while it is current: each
`CALL`, `RST`, and interrupt. CP/M switches stacks at each BDOS call. The list
then has a line with the `LD SP` instruction, and the earlier calls are below
it. On a SoftCard or a Z-RAM, a "switch" row is where one processor passed
control to the other.

### Z80 cards in the panes

- The heat map's **Z80** bank lists the counts by the Z80's addresses. The
  other banks include the Z80's accesses at the memory they used.
- Watches and bookmarks are for the processor that was current when they were
  added, and the text of a Z80 one has the prefix, as in `Z80:HL`.
- **View > Device panels** has a panel for the card, with which processor is
  running, the number of Z80 instructions, and the card's registers. The Z-RAM's
  panel also has its memory bank and clock.

## Profiling and trace

### The profiler

`PROFILE HISTORY seconds` builds the profile of the last that many seconds of
history, and `PROFILE HISTORY ALL` of all of it: the history is replayed on a
scratch machine in the background, so the machine does not slow down, and the
finished counts become the profile the lists below read. The history is cut
into blocks at keyframes and the blocks are replayed on several scratch
machines at once; each block's counts are cached, so a longer period, the
same one built again, or a zoom into part of it replays only the blocks not
counted before.

`PROFILE ON` counts every instruction the machine executes, in a run the
debugger starts or one the machine makes by itself, and `PROFILE OFF` stops.
The machine runs slower while profiling is on. `PROFILE LIST` lists the
count, cycles and share for each mnemonic and addressing mode, and the penalty
cycles apart: page crossings on indexed reads, taken branches, and branches
that cross a page. `PROFILE LIST ADDR` lists the twenty hottest addresses.

Profiling also counts the cycles of each routine. A JSR, a BRK or an interrupt
starts a routine at the address it lands on, and the routine ends when the
stack pointer rises back to where it was before the call, so RTS, RTI and a
routine that pulls its return address all end it. A disk that boots ends every
routine, because the code that started the boot never gets control back. Code
outside any call is Top level. `PROFILE LIST ROUTINES` lists each routine's
self cycles, its total with every routine it called, its calls, and its cycles
per call; a routine that calls itself is counted once in its total. `PROFILE
LIST TREE` lists the call tree, each routine under its caller. `PROFILE SAVE
file` writes every table; `PROFILE RESET` clears them.

### The Profiler pane

**View > Profiler** lists the profile as `PROFILE` lists it, read while the
machine is paused. Its bar builds the profile of a period of history with
**Show** (Last 5 s, Last 10 s, Last 60 s, Last 5 min or Since history start),
starts the counts over with the Reset glyph, writes them to a text file with
the Save glyph, and chooses **Routines**, the view it opens on, **Call tree**,
**Flame graph**, **Addresses**, or **Opcodes**. While the pane is open, the
chosen period's profile is built again at a stop a frame or more from the last
build, so a step doesn't rebuild it. "Loading profile... (n%)" appears over the
list during a build that takes longer than half a second. When you choose
another period, the profile on screen is dimmed until the new one is ready.
Symbols you load later appear in the profile without building it again.

A click on a column's heading sorts the list by it, and a second click reverses
the order; each view opens sorted by cycles, by self for the routines, or by
total for the call tree, most first, and the call tree sorts each routine's
callees under it. The routines and the call tree show a square of each
routine's timeline color before its name. A line above the list shows the totals
and the time the profile's cycles cover, so a period longer than the history
is reported as the shorter time there is; while a profile builds, its progress
bar is drawn over the list. In every view, activating a routine moves the
disassembly to it.

### The flame graph and timeline

A timeline of the period runs across the top of the Profiler pane, each bar a
frame, or several frames joined when the period has more than fit, with its
cycles by routine, the eight hottest in color and the rest in gray. A routine
has the same color wherever you zoom, and one that is among the eight hottest
only in a zoomed view gets another color. Resting
the pointer on a bar lists its routines. The wheel over the timeline zooms it
around the pointer, with or without Ctrl, and a horizontal wheel or
Shift+wheel pans it; once the wheel stops, the zoomed span is profiled from
history, with bars as short as a few cycles. A zoom into a period that was already
profiled takes a moment at most. A drag with the middle button pans a zoomed
timeline. The strip over the timeline shows the whole period and highlights the
part on the timeline. It works the same way as
[the Timeline strip in the logs](#serial-and-network-logs).

Drag across the timeline to select a region. The list and the flame graph then
cover the region alone. Drag either end of it to change its size, or drag
anywhere else to select another. The region stays selected while you zoom and
pan. Double-click it, or choose **Zoom to region** on the bar, to fit it to the
timeline. A click outside the region, **Clear region** on the bar, or Esc clears
it. When no region is
selected, the list and the flame graph cover the time on the timeline, whether the
machine is paused or running. A profile counted by `PROFILE ON` with no
history has only each frame's totals, so it can't be zoomed, and you can't select a
region of it.

The flame graph draws Top level across the top and each routine under its
caller, as wide as its total: a click selects a routine, outlining its bar,
moves the disassembly to it and selects its row the next time you switch to
the routines or the call tree; a double-click zooms into it, and a
double-click on Top level or a caller above zooms back out. Ctrl+wheel over the
flame graph zooms it around the pointer, so a bar too narrow to read gets
wider, and Shift+wheel, a horizontal wheel, or a drag pans it. The timeline and
its period don't change.

Ctrl+Plus, Ctrl+Minus, and Ctrl+0 zoom the timeline from anywhere in the pane.
While the flame graph has the focus, from a click or Tab, they zoom it instead,
around the selected bar. On the timeline, Left and Right move a cursor, and
with Ctrl they take bigger steps. Hold Shift to select a region from the
cursor, and press Enter to zoom to it. On the flame graph, Left and Right pan it.
Shift+Left and Shift+Right pan it from anywhere else in the pane.

Each zoom and pan is a step that the mouse's back
and forward buttons, or Alt+Left and Alt+Right, move through, as in a
browser, without profiling again.

### The stopwatch

`STOPWATCH start [stop]` times every pass from one address to another in runs
the debugger starts: a lap begins when the instruction at `start` is about to
run and ends when the one at `stop` is, and is the exact cycle count between
the two. Each address is an expression, as `BP` takes one, so `STOPWATCH
DrawRow DrawRow_Exit` times a routine from its entry to its exit. With one
address, each lap is the time from one arrival to the next, such as a game
loop's period. A routine that calls itself is timed from its outermost entry.
A bare `STOPWATCH` lists the laps: their count, the last, the shortest, the
longest and the average. `STOPWATCH RESET` clears the laps, and `STOPWATCH OFF`
stops timing without clearing them. **Start stopwatch here** and **Stop
stopwatch here** on a disassembly row's menu set the two addresses.

To time between two breakpoints instead, stop at the first, run `RCC`, run to
the second, and `CYCLES PART` reports the cycles in between.

### The instruction trace

With `HISTORY ON`, every instruction the machine runs is saved, up to the
newest 1,000,000: the cycle count, the registers before it, and the memory access it
made, with symbols. `HISTORY OFF` turns that off without clearing the trace. The
Wayback Machine has its instructions with the trace on or off, and `HISTORY`
lists them.

While history recording is on, the trace starts where history starts,
`HISTORY ON` or not, and the window's Trace switch is unavailable: the window
turns the live ring on only while the trace pane is visible and the machine
runs at 1x, the only time the newest instructions are watched as they come.
Older instructions are rebuilt from history by replaying it, on every core of
the host, at once while the machine is stopped and in the background while it
runs. The 1,000,000 newest are a cache that makes the newest quick to list,
and the rebuilt ones a cache of up to as many again; the debugger setting
`traceWindowEntries` sets both. While the machine runs, the trace ends at
history's newest keyframe unless `HISTORY ON` is set, and then the ring has
the instructions since. A row history cannot replay, because its disks were
changed since, reads "Not available".

`HISTORY SAVE` with no span writes the newest 1,000,000 entries. With a span
in cycles, or `LAST` for the instructions since the last stop, it writes the
whole span, however long. The status bar shows the save's progress, and Esc
cancels it. A window or a span that starts before history reports the cycle
history starts at.

```text
HISTORY                  the newest 20 entries
HISTORY LAST 40          the newest 40 entries
HISTORY 1175751201 40    40 entries from the first at or after that cycle (decimal)
HISTORY AT 5000 40       40 entries from index 5000 (decimal), 0 for the oldest
HISTORY SAVE run.txt     the newest 1,000,000 entries
HISTORY SAVE run.txt 1175751201:1176000000
                         the entries from the first cycle up to the second
HISTORY SAVE run.txt LAST
                         the entries since the last stop
```

Each entry is identified by its cycle count, which no later instruction
changes.

The first instruction of an interrupt's handler ends with `[IRQ]` or `[NMI]`,
a `BRK` with `[BRK]`, and an `RTI` with `[RTI]`, in `HISTORY`, in a saved
trace, and in the trace pane's access column. `HISTORY FIND [IRQ]` finds the
handler's entry, and `HISTORY FIND IRQ` also finds a symbol with IRQ in it.

The interrupt has a separate entry ahead of its handler's, for the seven
cycles it takes. Its instruction is `IRQ` or `NMI`, it has no bytes, and its
address is the one the handler returns to.

`HISTORY SAVE` can choose its entries by an event or a count instead of a
cycle span.

```text
HISTORY SAVE run.txt HITS      between the last two hits of the breakpoint that stopped
HISTORY SAVE run.txt HITS 3    between the last two hits of breakpoint 3
HISTORY SAVE run.txt FRAMES 2  the newest 2 video frames
HISTORY SAVE run.txt COUNT 500 the newest 500 instructions
HISTORY SAVE run.txt MARKS     from the start mark to the end mark
```

`HITS` takes an address breakpoint. A hit is an entry at one of its
addresses. When the machine is stopped at the breakpoint, that stop is the
newest hit, so the save runs from the hit before it up to the stop. Otherwise
it runs from the second newest hit up to, but not including, the newest.
A breakpoint with fewer than two hits fails with "too few hits". `FRAMES` and
`COUNT` take a number above 0, and a trace shorter than the number is saved
whole.

`HISTORY MARK START [cycle]` and `HISTORY MARK END [cycle]` set the marks
`MARKS` spans, at a cycle in decimal or with none at the newest entry.
`HISTORY MARK CLEAR` clears both. The end mark must be after the start mark.
`MARKS` with one mark set saves from the start mark to the newest entry, or
from the oldest entry to the end mark, and fails with "no marks" when neither
is set. As with a cycle span, the entry at the end mark is not saved.

`CYCLES OFF` omits the cycle column, and `CYCLES FROM0` makes the first line
saved cycle 0, so two runs' saves can be compared with a text diff.
Either goes after the file name and the span:

```text
HISTORY SAVE run.txt COUNT 5000 CYCLES FROM0
HISTORY SAVE run.txt LAST CYCLES OFF
```

The options follow the file name in any order, except that `IF` comes last. Put
quotation marks around a file name with spaces:

```text
HISTORY SAVE "my run.txt" SKIP CALLS LAST
```

`COLUMNS list` chooses the columns and their order. The list has commas, and
each column goes in it at most once:

| Column | Text |
|---|---|
| `CYCLES` | The cycle count |
| `PC` | The instruction's address |
| `BYTES` | Its bytes |
| `LABEL` | The symbol at its address |
| `INSTR` | The instruction |
| `REGS` | Every register and the flags |
| `ACCESS` | The memory access, `R` or `W`, with its address, byte, and symbol |
| `A`, `X`, `Y`, `SP` | One register |
| `FLAGS` | The flags |
| `CPU` | The processor, on a machine with a Z80 card |
| `AF`, `BC`, `DE`, `HL`, `IX`, `IY` | One Z80 register |

The first seven, in that order, are the columns without `COLUMNS`.

```text
HISTORY SAVE run.txt LAST COLUMNS PC,INSTR,A
HISTORY SAVE run.txt COLUMNS INSTR,FLAGS COLLAPSE
```

`COLLAPSE` writes a loop once: when a run of up to 64 instructions repeats
straight after itself, the run is written once, followed by a line such as
`; the 3 instructions above ran 120 more times`.

`SKIP CALLS` skips the instructions of every routine called with a
`JSR`. The `JSR` is saved, and the next line is where the routine returned.
`SKIP list` skips only the routines in the list, which has commas. Each is a
name, an address, or a range: `$F800.$FFFF` or `$F800:$FFFF` is every routine
that starts at an address from `$F800` to `$FFFF`. What a listed routine calls
is skipped too, and so is an interrupt taken inside a skipped routine:

```text
HISTORY SAVE run.txt LAST SKIP CALLS
HISTORY SAVE run.txt SKIP COUT, $FDED, $F800.$FFFF
```

`IF condition` saves only the instructions for which the condition is true,
evaluated as a breakpoint's condition is, against the registers before the
instruction ran. Memory is not available there, since the trace stores only
each instruction's last data access, so a condition that reads memory is
never true. `IF` comes last, after every other option:

```text
HISTORY SAVE run.txt LAST COLLAPSE
HISTORY SAVE run.txt COUNT 5000 IF X == 0
```

While the machine is paused, File > "Save trace..." and the Trace pane's `S`
open a dialog with the same choices: the file, which entries to save, the
cycle column, the columns, skipping calls, collapsing loops, and a filter. The
columns and the calls to skip start as the Trace pane's, and "Choose..." opens
the same list the pane's columns are chosen from. Use the Browse button to change the
default trace filename. The dialog opens set to save what ran since the machine
last stopped. OK runs the matching `HISTORY SAVE` in the console.

You can mark a section of the trace log to save by right-clicking and choosing
"Trace start here" and "Trace end here". The dialog then opens set to save that
section.

The Trace pane can skip calls too. `K`, or "Skip all calls" on a row's menu,
skips every routine called with a `JSR`, and `K` again lists them. On a
`JSR`, "Skip calls to" skips only that routine, and "Show every call"
lists them all again. While calls are skipped, the pane lists the entries in
memory, up to a million, and a find searches only its rows. A machine at top
speed can run faster than the pane filters its entries, and then the pane lists
only the newest few thousand.

`C` in the Trace pane, or "Choose columns..." on its headings' menu, opens a
list of every column. Check the ones to display, and use Move up and Move down
to change their order. The headings' menu also has a check for each column, a
heading can be dragged to another place, and `B` hides or displays the bytes.
The choice is saved. In the GSSquared command mode the pane shows GSSquared's
columns, which are fixed.

`HISTORY FIND [BACK] [CASE] [FROM cycle] [MAX n] [LIMIT seconds] text`
searches all of history for text in the trace's default columns, as the
pane's find does in its visible columns, ignoring case unless `CASE` is given. It searches from the
oldest entry toward the newest, or with `BACK` from the newest toward the
oldest; `FROM` starts at a cycle instead, and `BACK FROM` searches the entries
before it. Each match is listed as `HISTORY` lists it, up to `MAX` matches (1
by default, 100 at most), followed by "No more matches up to the newest
instruction." or "No more matches back to the start of history." when the
search gets to the end ("No matches ..." when nothing matched).

Typed in the console, the search has no time limit unless `LIMIT` is given.
While it runs, the percentage of history searched and the matches so far
appear on a line under the output, and Esc in the command box cancels it. The
matches found are listed, then "Search canceled at cycle N, 2 matches found.
To go on, use HISTORY FIND FROM N ..." with the command to continue.

Through MCP and in other callers that wait for the reply, the search stops
after `LIMIT` seconds, 10 by default, with "Stopped after 10 seconds, 40%
searched, at cycle N. To go on, use HISTORY FIND FROM N ..." and the command
to continue. Through MCP, run it with the `command` tool.

```
HISTORY FIND JSR $FDED           the oldest call to COUT
HISTORY FIND BACK MAX 5 STA $C0  the five newest matches
HISTORY FIND FROM 1175751201 LIMIT 60 ROMIN
```

`HISTORY FIND [BACK] WRITE address` finds the instructions that wrote an
address, with any addressing mode. `BACK` finds the newest one, and the reply ends with the command for the write before it. The address can be
a symbol, and the options can also follow it. "Find what wrote" in a memory
window's menu and in the disassembly's runs the search with `BACK`, for the byte
or for the address of the operand clicked; on an operand with an index it is for
the line's address. The reply appears over the pane, or in the console with
**Show UI actions as commands** on.

A stack write is found too: the two bytes `JSR` pushes, the three `BRK` pushes,
and the three an interrupt pushes, which match its handler's first instruction.
The address is the one the CPU used, so a write to main memory and one to
auxiliary memory or a bank at the same address both match. A write by a card is
not an instruction and is not found.

```
HISTORY FIND BACK WRITE $0400              the newest write to $0400
HISTORY FIND BACK FROM 1175751201 WRITE $0400
                                           the newest one before that cycle
HISTORY FIND WRITE $01FF MAX 10            the ten oldest writes to $01FF
```

#### Trace entries as fields

A program reads the trace with the MCP server's `trace` tool, or by sending
`HISTORY` on the debug channel. The tool takes `count`, 50 by default and 500 at
most, and either `first`, an index with 0 for the oldest entry, or `from_cycle`,
for the first entry at or after a cycle count. With neither, the entries are the
newest.

The reply's `data` has:

| Field | Value |
|---|---|
| `on` | whether the trace is on |
| `total` | how many entries the trace has |
| `first` | the index of the first entry in the reply |
| `next` | the index to pass as `first` for the entries after these, or null at the newest |
| `historyStart` | the oldest entry's cycle count when the requested cycle is before it, or null |
| `entries` | the entries, oldest first |

Each entry has:

| Field | Value |
|---|---|
| `cycles` | the cycle count when the instruction began |
| `pc`, `bytes` | the address, and the opcode and the two bytes after it |
| `instruction`, `symbol` | the instruction's text, and the symbol at `pc` or null |
| `a`, `x`, `y`, `sp`, `p` | the registers before the instruction |
| `interrupt` | `"irq"` or `"nmi"` on the first instruction of an interrupt's handler, or null |
| `access` | the last data access: `address`, `direction` (`"read"` or `"write"`), `data` and `symbol`, or null |

A Z80 instruction's entry has `cpu`, `"z80"`, and `af`, `bc`, `de`, `hl`, `sp`,
`ix`, and `iy` in place of the 6502's registers. Its `bytes` has the opcode and
the three bytes after it. An entry with no `cpu` is the 6502's.

An entry history can't replay has only `available`, false, and `rebuilding`.

The trace discards its oldest entries as the machine runs, which shifts every
index. Pause the machine to read by index, or go on with `from_cycle`, one more
than the last entry's `cycles`.

The trace costs nothing while it is off.

The window's trace pane lists its keys above its rows, and a click on a key
there does what the key does. With the pane focused, `Space`, `O` and `R` step
into, over and out, `Enter` runs, `T` turns the trace off and on, `B` turns
the bytes column off and on, and `S` saves the trace to a file you pick, as
`HISTORY SAVE` does. **File > Save trace...** saves it too. After a save, an
infobar has Open and Show in folder for the file. While the machine
is stopped, the next few instructions from the PC follow the last entry,
taking each branch the way the current flags send it and ending at one an
earlier instruction may have changed the flags for.

The Mode drop-down above the keys is the console's: a choice in either pane
sets the command mode for both. In GSSquared mode the trace shows GSSquared's
columns: Cycle in decimal, A, X, Y, SP and P in hex, PC, Bytes, Instruction,
the address and value an instruction read (`>`) or wrote (`<`), and Label.
Label is the symbol of that address, or of the PC, or of the operand. Bytes
is off at first in GSSquared mode, as in GSSquared, and `B` turns it on. Each
set of columns has separate column widths and a separate Bytes setting.

## Projects

A debug project has the debugger's configuration for one machine, one disk, or
one program, and up to three are open together:

1. **Machine**: the machine type, such as Apple //e. It is always open.
2. **Disk**: the disk last booted, found by its path. Changing the disk in the
   drive doesn't change it until the new disk boots.
3. **Program**: the program last started from that disk or loaded from a host
   file. On a ProDOS disk that is the last system program started. Under DOS
   3.3 or BASIC.SYSTEM it is also a file started with `BRUN` and a BASIC
   program started with `RUN` or loaded with `LOAD`. A host file is one loaded
   with **File > Load file into memory...**, `BLOAD`, `BASICLOAD`, or a drop.
   On an Apple /// it is the interpreter, `SOS.INTERP`, or a Business BASIC
   program started with `RUN` or loaded with `LOAD`. Apple /// Pascal programs
   run in the interpreter, so their project is the interpreter's.

A boot opens the disk's project and closes the last program's, and a program's
start opens the program's. Its breakpoints are set before its first instruction
runs, so one at its entry stops. The console prints a line for each project
opened. `BLOAD` typed on the machine and programs loaded from tape don't open a
project.

The items of all three projects are in effect at once:

- breakpoints and the name of each, watches, zero-page pointers, bookmarks,
  data directives, step filters, and loaded symbol files.

The rest come from the innermost project, which is the program's when one is
open:

- the symbols you added with `SYM name = addr` or **Add symbol here...**, and
  which symbol tables are on;
- the command mode, the `CD` directory, the instruction trace and trace file,
  the profiler, the stopwatch and where the trip count starts;
- the console history, each pane's find history and options, the column
  widths you set, and the undo history of the breakpoints, the watches, the
  registers, the stack and the memory windows;
- the disassembly options, the heat map's options and range sets, and the
  Disk II and input logs' filters and columns.

The key scheme, the theme, the text size, the history settings, and the window's
layout (the panes, the closed panes, the pane with the focus, the docks, and the
open views) are yours rather than a program's, and are the same for every
project.

### Where an item is saved

A new item goes to the innermost project. To send new items to another one,
choose it in **Keep new items for** on the status bar's project menu. Two kinds of
breakpoint go elsewhere: one at a ROM address goes to the machine's project,
and one on a source line or a symbol goes to the project of its debug file.

The **Keep for** column of the Breakpoints, Watches, Bookmarks, Step filters,
and Data ranges panes shows each item's project as **Machine**, **Disk**, or
**Program**, and a heading in the symbols panes shows it for a loaded file. To
move items to another project, select them and choose **Keep for** on the row's
menu, or on the heading's for a symbol file. The breakpoint dialog has
**Keep for** too.

Each breakpoint, data breakpoint, watch and bookmark comes back under the
number it had. When two open projects have an item with the same number, the
program's item gets it before the disk's, and the disk's before the machine's.
The other takes the next free number.

### The project menu

The status bar and the window's title show the open projects, as in
`Apple //e › demo.dsk › HELLO`. Clicking them on the status bar opens a menu
with a row for each project and the number of its items. **File > Debug
projects** has the same rows for the keyboard. Each project's submenu has:

- **Show in folder**, once the project has been saved;
- **Open...**, which puts another file's items in place of the project's and
  saves to that file from then on;
- **Save as...**, which writes the project to a file of your choosing and
  saves to that file from then on;
- **Delete all items...**, after a confirmation.

**File > Open project...** and **File > Save project as...** do the same for the
innermost project.

| Command | Effect |
|---|---|
| `PROJECT` | List the open projects, the number of items and the file of each, and where new items are kept |
| `PROJECT KEEP level BP #...` | Move breakpoints to `MACHINE`, `DISK`, or `PROGRAM`; `W`, `BM`, and `ZP` in place of `BP` move watches, bookmarks, and zero-page pointers |
| `PROJECT KEEP level SKIP range` | Move a step filter, given by its range or its routine's name |
| `PROJECT KEEP level DATA addr` | Move the data directive that starts at an address |
| `PROJECT KEEP level SYM table` | Move the file loaded into a symbol table |
| `PROJECT NEW level` | Choose where new items are kept |
| `PROJECT CLEAR level` | Delete a project's items |
| `PROJECT SAVEAS [level] file` | Save a project to a file, the innermost with no level |
| `PROJECT OPEN [level] file` | Open a file as a project, the innermost with no level |
| `PROJECT MERGE` | Add the items of the project open before the last switch |

### Saving

Projects are saved in `%LOCALAPPDATA%\Casso\DebugProjects` two seconds after a
change and when the debugger is closed. A program with no project yet starts
from the program items set so far. A symbol file that is missing when its
project opens prints a line in the console and stays in the project. A saved
machine state has the disk last booted and the program last started, so loading
the state opens their projects.

### Startup commands and unreadable files

**File > Project settings...** lists the startup commands, each with its
command mode, which run in order each time the innermost project opens. The list is
edited in place, as the heat map's ranges are: the last row, **Add startup
command**, adds one, a click on a command or its mode edits it, a mode left
empty is AppleWin, a row's gripper drags it to another place in the order, and
Delete or the row's menu deletes it. A project file that cannot be read is
copied to the same file name with `.unreadable-` and the date appended, and an
empty project opens in its place.

## Command modes and scripting

### Command modes

The debugger reads each line in one of five modes.

- **AppleWin** (the default) uses AppleWin's debugger commands: `BP`, `G`,
  `T`, `D`, `U`, `SYM` and so on. Values may be expressions and symbols. A
  bare number is hex; `$` or `#` also marks hex, as in AppleWin, so does
  `0x`, and `0n` marks decimal, as in `0n192`. A word is a loaded symbol first, as in
  AppleWin, then a register, then a hex number. `FADD`, `FAC` and `ACC` are
  ROM symbols and hex numbers too: while their tables are on, `FADD` is the
  routine at $E7BE, `FAC` is $9D and `ACC` is $45, and `$FADD`, `$FAC` and
  `$ACC` are the numbers. The same rule applies wherever the debugger takes an
  expression: a command, a condition, a watch, the address boxes of the Memory
  and Heat map panes, **Go to**, and a step filter. In a condition a register
  letter is always the register. `@A`, `@X`, `@Y`, `@P`,
  `@S` and `@PC` are always the register. A word resolves the same way in
  Casso and GSSquared modes.
- **Monitor** uses the Apple II Monitor's syntax: `300.30F`, `300: A9 41`,
  `300L`, `300G`, `^E`. Values are plain hex digits; there are no expressions
  or symbols. Control-key commands are typed as `^` and a letter.
- **GSSquared** uses the GSSquared emulator's debugger commands; see
  [GSSquared mode](#gssquared-mode).
- **WinDbg** is WinDbg-flavored: the WinDbg commands a 6502 session uses, with
  WinDbg's arguments and layouts; see [WinDbg mode](#windbg-mode). It is
  not WinDbg; the rest of WinDbg has no meaning on this machine, and the reply
  to it is an error.
- **Casso** is Casso's complete native command set: every command Casso has,
  AppleWin's and Casso's additions, each under its full word, with replies in
  AppleWin's format.

Switch with `MODE MONITOR`, `MODE GSSQUARED`, `MODE WINDBG`, `MODE CASSO` and
`MODE APPLEWIN`, or from the **Dialect** drop-down on the console's toolbar;
`MODE` alone reports the current mode. Batch mode starts in the mode `--mode`
sets. Every mode's commands are in [Debugger-Commands.md](Debugger-Commands.md).

In Monitor mode, a line starting with `/` is read as a Casso command, so it
gets to everything the Monitor has no command for. Its numbers are read as
in AppleWin mode:

```
*/BPL
*/SYM LOAD "game.dbg"
```

### GSSquared mode

| Command | Effect |
|---|---|
| `addr` | examine one byte |
| `first.last` | dump the range, sixteen bytes a line with the characters after them |
| `addr: b b ...`, `set addr b b ...` | deposit bytes |
| `move first.last dest` | copy a range |
| `l addr`, `addrl`, `l` | disassemble from an address, or continue |
| `bp addr`, `bp first.last`, `bp` | set an execution breakpoint, or list the breakpoints and data breakpoints |
| `bpd addr r\|w\|rw`, `bpi addr r\|w\|rw` | stop on a read, a write or either; `bpi` takes an I/O address, $C000-$C0FF |
| `nobp id`, `nobp addr` | clear a breakpoint by id, or the execution breakpoint at an address |
| `watch addr`, `watch first.last`, `watch`, `nowatch id` | add, list and clear watches; a range adds one watch per address |
| `load "file" addr`, `save "file" first.last` | load and save a binary, as `BLOAD` and `BSAVE` |
| `sload "file"`, `slookup addr`, `sclear` | load, look up and clear symbols |
| `s`, `o`, `r`, `g` | step into, step over, step out, run |

- Addresses and bytes are hex. `$` or `0x` also marks hex, and `0n` marks a
  decimal one, as in `bp 0n768`; ids are decimal and may also have `0n`.
  Command words are case-insensitive. `bp`, `bpd` and `bpi` take a trailing
  `IF expression`, as in AppleWin mode.
- An address may have a bank, as on a IIgs: `00/300` is $0300. Any other bank
  is an error, since only bank 00 exists on these machines.
- `map` lists the current machine's memory map, as `MAP` does. `m`, `x`,
  `video` and `novideo` are IIgs commands; the reply to these is that they are
  not available. In the debugger window, `debug` lists the device panels,
  `debug "name"` opens one and `nodebug "name"` closes it, as `PANEL` does.
- GSSquared itself steps by key rather than by command. In the debugger
  window, with the command line empty, Space and F10 step and Return runs, as
  in GSSquared; `s`, `o`, `r` and `g` are how a script does the same.
- A breakpoint set in GSSquared mode is the same breakpoint `BPL` lists in
  AppleWin mode.

### WinDbg mode

Each command has the effect of the AppleWin command beside it.

| Command | Effect | AppleWin |
|---|---|---|
| `t`, `p`, `gu` | step into, over, out | `T`, `P`, `RTS` |
| `g [addr]`, `pa addr`, `ta addr` | resume, or run to an address | `G` |
| `bp addr`, ``bp `file:line` `` | execution breakpoint | `BP` |
| `ba r1\|w1\|e1 addr` | stop on a read or a write (`r`), a write (`w`), or execution (`e`) of one byte; a larger size covers more | `BPM`, `BPMW`, `BP` |
| `bl`, `bc n\|*`, `bd n\|*`, `be n\|*` | list, clear, disable, enable | `BPL`, `BPC`, `BPD`, `BPE` |
| `db`, `dw`, `dd`, `da` `addr [l n]` | bytes, words, double words, a string to a zero | `D` |
| `eb addr b ...`, `ew addr w ...`, `ea addr "text"` | deposit | `MEB`, `MEW` |
| `f addr l n b`, `s addr l n b ...`, `m src l n dest` | fill, search, move | `F`, `S`, `M` |
| `r`, `r a=41` | display or set registers (`a`, `x`, `y`, `sp`, `pc`, `fl`) | `R` |
| `u [addr]`, `x pattern`, `k` | disassemble, find symbols (`*` and `?` match), call stack | `U`, `SYM`, `CALLS` |
| `? expr`, `.formats value` | evaluate | `CALC` |
| `l+s`, `l-s` | step by source line on, off | `SRC ON`, `SRC OFF` |
| `lsa [file:line]` | the source around a line, or around the PC's, with `>` at the line | none |

- A bare number is hex; `0x300` and `$300` are the same, and `0n10` is
  decimal. A loaded symbol comes before a number, so `FAC` is the symbol and
  `0xFAC` or `$FAC` the number; `a` is $0A, not the register. `@a`, `@x`, `@y`, `@sp`,
  `@pc` and `@fl` are the registers. A length is `l` and a count in the
  command's units.
- The prompt is `0:000>`. A stop prints AppleWin's stop line, then `r`'s.
- Threads, modules, exceptions, the kernel, dump files, types and scripting
  (`~`, `lm`, `sxe`, `!pte`, `.dump`, `dt`, `.foreach` and the like) reply
  `Error: no meaning on this machine` with the family. `wt`, `s -a` and
  `s -b` are not available yet.

### Output format

Replies are written in an output format: AppleWin, Monitor, GSSquared or
WinDbg. `MODE` sets the format along with the mode; `OUTPUT name` then changes
the format alone, and `OUTPUT` reports it. Batch mode takes `--output`. A reply
a format has no layout for is written as AppleWin writes it, and GSSquared has
no stop line, so in its format a stop is written as in AppleWin's.

### Getting help

Each mode's help command (`HELP` or `?`, `/HELP` in Monitor, `help` in
GSSquared, `.help` in WinDbg) alone lists the help sections and the command for
each: `help breakpoints`, `help memory` and so on list one section, and `help
all` lists everything that can be typed in that mode, grouped by category and
alphabetical within each, syntax on the left and what it does on the right:
the mode's commands first, then the Casso commands available in it, written as
they are typed there. A Casso command the mode has a form of is not repeated,
and one whose word the mode already uses (GSSquared's `r`, or any hex word,
which GSSquared reads as an address) is not listed. Help for one command
is its description, or the modes that run it; for a word that is both a command
and a section, help is the command's description, with a line on the command
for the section.
Any other text is a search: every command whose syntax or description contains
it, ignoring case, with `*` and `?` as wildcards (`help bp*`) or a regular
expression between slashes (`help /^bp[de]/`).
[Debugger-Commands.md](Debugger-Commands.md) lists every mode's `help all`,
generated from the same table.

### Mistyped commands

The reply to a word that is another mode's command is that mode's title and the
current mode's equivalent, with the same arguments: in WinDbg mode, the reply
to `nobp 0` is "nobp is a GSSquared command. WinDbg's is bc 0." A word several
modes use is matched to the first of AppleWin, Casso, Monitor, GSSquared and
WinDbg that has it. When the current mode has no equivalent the reply reports
that. The reply to a word no mode has is the command whose letters are closest.
The suggested line appears in gray after the caret in the command box; Tab runs
nothing but puts it into the box, and any other key clears it. The reply to a
command given the wrong arguments is its syntax line.

### Casso commands

Every mode gets to Casso's commands (AppleWin's and Casso's additions) through
a marker, unless the mode uses the word for something else:

| Mode | Marker | Example |
|---|---|---|
| AppleWin, Casso | the bare word | `SWITCHES`, `DISK` |
| Monitor | `/` | `/switches`, `/disk` |
| GSSquared | the bare word; `/` is its bank separator | `switches`, `disk` |
| WinDbg | `!` | `!switches`, `!disk` |

These are Casso's additions to AppleWin's set:

| Command | Effect |
|---|---|
| `MODE [APPLEWIN\|MONITOR\|GSSQUARED\|WINDBG\|CASSO]` | reports or sets the command mode, and sets the output format to match |
| `OUTPUT [APPLEWIN\|MONITOR\|GSSQUARED\|WINDBG]` | reports or sets the output format alone |
| `PAUSE` | stops a running machine |
| `BUDGET n` | limits every later run to `n` cycles (decimal); `BUDGET 0` removes the limit |
| `SWITCHES` | lists the soft switches and whether each is on |
| `MAP` | lists, for each address range, where reads and writes go now (main or auxiliary RAM, ROM, language card bank 1 or 2, slot or internal ROM) as the language card, auxiliary memory and ROM switches set them. $C800-$CEFF is the ROM of the slot whose card is selected there, or unused (floating bus) when no card is |
| `STACK` | lists the stack pointer and the stack page above it |
| `PATCH addr value...` | writes bytes the way a memory window edit does: into RAM, or into ROM so the machine runs the patched code; it doesn't write an I/O address, which is what `OUT` is for |

The rest, among them the [BASIC](#applesoft-basic), [disk](#disk-breakpoints),
[profiler](#the-profiler) and [machine](#controlling-the-machine) commands,
are in the Casso commands of each mode in
[Debugger-Commands.md](Debugger-Commands.md).

### The debug channel

The debug channel is a Windows pipe, open whenever the debugger window is. A tool
attaches to it with `CassoCli debug --attach <pid>` (see
[attaching](#attaching)), or connects to the pipe directly; the protocol, its
replies and its notifications are in [DebugChannel.md](DebugChannel.md).
Attaching from an AI agent or another automated tool is in
[DebuggerForAgents.md](DebuggerForAgents.md).

### MCP

`CassoCli mcp` is a Model Context Protocol server for an AI assistant whose
client supports MCP, with or without a shell. It connects to Casso through the
debug channel only, and can launch a Casso with its debugger open. Its setup and
its tools are in
[DebuggerForAgents.md](DebuggerForAgents.md#through-an-mcp-client).

## Colors and keys

### Themes

**Tools > Theme** sets the debugger's theme: Same as Casso, Casso Skeuomorphic,
Casso Dark Modern, Casso Retro Terminal, System light or System dark. The theme
under the menu's highlight is previewed until the menu closes. The theme is the
same for every project.

### Color keys

Every pane whose colors mean something has an info button (an i in a circle)
at the end of its toolbar; the call stack and a device panel with a memory
map or a disk head, which have no toolbar, have a band for it. Resting the
pointer on the button displays that pane's color key under it: a line for each
color, its swatch beside its meaning, in the theme in force. The key goes away
when the pointer moves off. Clicking the button, or tabbing to it and pressing
Space or Enter, pins the key open until the button is pressed again, Escape is
pressed, the focus moves on, or a click lands elsewhere. Hovering over any of
these colors in the window brings up the same meaning as a tip; where the
element already has a tip, such as a symbol or the flags, the meaning is added
to it. The colors of syntax (mnemonics, directives, labels, numbers, strings
and addresses) mean what the text is and are not listed.

- **Disassembly**: the PC's yellow arrow and row, the next instruction to run,
  whose arrow can be dragged to set the next statement; a green row, the line
  brought into view by Go to, the call stack or a branch arrow; a row in the
  accent color, where the branch at the PC goes; the branch arrows (see
  [branch arrows](#branch-arrows)); a red dot for a breakpoint, a red ring for
  a disabled one, and a gray dot where a click sets one; bytes in the changed
  color, changed since the last stop; the operand in the comment green, what
  the instruction reads; and `Result: `, its result, in the result
  color.
- **Source**: the PC's row, a red dot for a breakpoint and a red ring for a
  disabled one, and `Result: ` in the result color.
- **Registers, watch and stack**: values in the changed color, changed since
  the last stop; in the watch pane, a dimmed automatic watch, touched by the
  previous instruction, and a dimmed watch, disabled.
- **Call stack**: a dimmed frame, unverified, which may no longer be a live
  call; the dimmed last return, a call that has returned and exited the stack.
- **Memory**: bytes in the changed color; ROM bytes and I/O bytes in their
  colors, with the boxes around them; bytes that no read has gotten to yet in the
  muted color; and the boxes around the Language Card's banks and aux RAM.
- **Memory map**: main RAM, aux RAM, each Language Card bank, ROM, slot ROM and
  I/O, each in a color of the theme's, with a key below the map.
- **Heat map**: code from yellow to red, an operand byte dimmer, reads from
  blue to pale cyan and writes from purple to pink; with Blend on, magenta for
  self-modifying code; a cell tinted toward the symbol color for an address
  with a symbol; outlines in the PC's yellow for the PC, cyan for the stack
  pointer, the breakpoint red for a breakpoint, green for a read data
  breakpoint and orange for a write data breakpoint; violet for a read before
  written, and rose for a write that changed a value in the **Changed** view.
- **Disk head**: the head muted while the motor is off, flashing as it steps,
  and settling to the accent on its track; a lamp lit while its phase magnet
  or the motor is on.
- **Breakpoints**: a red dot for a breakpoint and a red ring for a disabled
  one.
- **Status bar**: the history meter, green while the buffer is empty, blending
  to blue as it fills; its tip shows the same meaning, and it has no info button.

### Key schemes

**Tools > Keyboard scheme** chooses Visual Studio (the default), AppleWin or
GSSquared. Each command's key in the scheme in force is beside it on the menus
and in the command bar's tips.

| Command | Visual Studio | AppleWin | GSSquared |
|---|---|---|---|
| Run | F5 | Enter | Enter |
| Break | Shift+F5, Ctrl+Break | Shift+F5 | Shift+F5 |
| Step into | F11 | Space | Space |
| Step over | F10 | Ctrl+Space | O |
| Step out | Shift+F11 | Shift+Space | R |
| Run to cursor | Ctrl+F10 | Ctrl+Down | Ctrl+F10 |
| Toggle breakpoint | F9 | F9 | F9 |
| Run one frame | F6 | F6 | F6 |
| Step back into | Alt+F11, or Ctrl+R, F11 | Alt+Space | Alt+Space |
| Step back over | Alt+F10, or Ctrl+R, F10 | Ctrl+Alt+Space | Alt+O |
| Step back out | Alt+Shift+F11, or Ctrl+R, Shift+F11 | Alt+Shift+Space | Alt+R |
| Reverse continue | Alt+F5 | Alt+Enter | Alt+Enter |
| Find, find next, find previous | Ctrl+F, F3, Shift+F3 | Ctrl+F, F3, Shift+F3 | Ctrl+F, F3, Shift+F3 |

In every scheme a reverse command's key is its forward command's key with Alt
added. In the AppleWin and GSSquared schemes the debugger window takes
Alt+Space and Alt+Enter, so they do not open the window menu. In every scheme,
these keys work as in the emulator window by default: Ctrl+F12 resets the
machine, F12 presses the Reset key without Control, which resets only a ][ or
][ plus, Ctrl+Alt+R or Ctrl+Alt+Break reboots the machine, and Pause runs or
pauses it.
Power cycle has no key in the debugger window, where Ctrl+Alt+P starts the BASIC
program pane's chord. Choose **Machine > Power cycle** instead. A shortcut
changed on the **Keyboard** tab in Settings applies only to the emulator window.

Every scheme has the same keys to open a pane, or bring it forward, and focus
it, and the View menu shows each pane's key beside it. They are Visual Studio's
where it has the window, and keys of the same kind where it does not. A chord's
second key may be pressed with the first key's Ctrl and Alt down.

| Pane | Key |
|---|---|
| Disassembly | Ctrl+Alt+D |
| Breakpoints | Ctrl+Alt+B |
| Call stack | Ctrl+Alt+C |
| Watches | Ctrl+Alt+W, 1 |
| Memory 1 to 4 | Ctrl+Alt+M, 1 to 4 |
| Registers | Ctrl+Alt+G |
| Console | Ctrl+\` or Ctrl+Alt+I |
| Stack | Ctrl+Alt+K |
| Trace | Ctrl+Alt+T |
| Heat map | Ctrl+Alt+H |
| Heat map ranges | Ctrl+Alt+Shift+H |
| Disk log, Input log | Ctrl+Alt+L, D and Ctrl+Alt+L, I |
| BASIC program | Ctrl+Alt+P, P |

Bookmarks have Visual Studio's Ctrl+K chords in every scheme; see
[bookmarks](#bookmarks). In GSSquared mode, with the command line empty, Space
and F10 step and Return runs, whatever the scheme; see
[GSSquared mode](#gssquared-mode).
