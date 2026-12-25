# Plan: later trace work (T1609)

For the owner. Planning only; nothing is built. Sizes: S under one day, M one to three days, L more.

## What exists

- `TraceController` serves entries by index: the ring (`CpuTrace`) for the newest, history rebuilds (`ITraceHistory`, `TraceEventProbe`) for older. `GetWindow` returns `TraceRecord` values (`Reply.h`).
- `CpuTrace::Entry` has the cycle, PC, opcode and operand bytes, the registers before the instruction, an interrupt tag (`kIntrIrq`, `kIntrNmi`), and one data access: the last, with its address, byte and direction.
- `AppleWinFormatter::FormatTraceLine` writes fixed columns and appends `[interrupt]` when `isInterrupt` is set.
- `TraceRowText` has seven columns (cycles, PC, bytes, label, instruction, registers, access) for the pane and for `HISTORY FIND`.
- `TraceHandlers` has the handlers for the window, save, find and the switch. Save formats each entry with `FormatTraceLine`. `GetSaveSpan` computes the span.
- The `command` MCP tool and the debug channel run console commands and return text lines, so `HISTORY` works over MCP as text.
- FR-439 to FR-443 (T1604 to T1608) add the save spans, `CYCLES OFF` and `FROM0`, `IF` and `COLLAPSE`. This plan builds on them, mostly in the same two files.

## 1. Columns the user chooses

- User gets: a Trace pane and `HISTORY SAVE` with the chosen columns in the chosen order, such as PC, instruction and A.
- Fit: replace the fixed layout in `FormatTraceLine` with a column list (`TraceColumns`, a small type next to `TraceRowText`). `TraceRowText::kColumns` and `GetCells` already separate the cells, so `FormatTraceLine` becomes a join of the selected cells. `CYCLES OFF` (T1605) is the first case: build it as a column choice, not a one-off flag. Command: `HISTORY SAVE ... COLUMNS cycles,pc,instr,regs`. Pane: a column chooser on the header, stored in `ShellDebuggerPrefs`. The save dialog (T1607) gets the same chooser.
- Size: M. The menu, prefs and dialog are most of it.
- Risks: `HISTORY FIND` searches the visible columns, so a hidden column changes what matches, as the reference documents. Splitting the registers into A, X, Y, SP and flags cells changes `kColumns` and every test that indexes cells. Saved files in the fixed layout no longer match a text diff of newer ones.

## 2. Skipping subroutines

- User gets: a trace that lists a `JSR` and omits the instructions inside the routine, such as every `JSR $FDED` without COUT's body.
- Fit: a filter over the entry stream, applied in the handlers and not in `TraceController`, so index and cycle lookups stay exact. Track depth from `JSR` and `RTS` in the entries (opcode field) and skip entries deeper than the starting depth, for an address list (`SKIP $FDED,$FC58`) or for all calls (`SKIP CALLS`). The Step filters (`StepFilterEntry`) already store address ranges with labels; reuse them as the skip list. Build one entry predicate (`TraceEntryFilter`) used by `IF` and `COLLAPSE` (T1606) and by this.
- Size: M. Depth tracking is small; the pane is the work, since it indexes rows by trace position.
- Risks: the pane's row index no longer equals the trace position, so scrolling, selection, `HISTORY FIND` and "go to cycle" need a filtered index map, and building it costs a pass over up to millions of rebuilt entries. Code that does not return normally (`PLA PLA RTS`, interrupts inside a routine) breaks depth counting; resynchronize on the stack pointer stored in each entry and do not count `JSR` and `RTS` alone.

## 3. Interrupts marked in the trace

- User gets: a visible marker on the first instruction of each IRQ or NMI handler, with a different marker for IRQ and NMI.
- Fit: partly done. `CpuTrace::Entry::intr` has the kind, `TraceController.cpp` sets `TraceRecord::isInterrupt`, and `FormatTraceLine` appends `[interrupt]`. Left to do: change `isInterrupt` into a kind on the record, write `[IRQ]` and `[NMI]`, add the same marker to the pane's row (color or glyph) and to `TraceRowText` so `HISTORY FIND IRQ` matches, and mark the `RTI` so a reader can fold the handler. History rebuild goes through the same `CpuTrace`, so rebuilt entries have the tag; add a test to confirm.
- Size: S.
- Risks: `BRK` is a software interrupt with no `intr` tag, so settle whether it is marked. A handler entered while another runs nests; the tag is a field of the entry, so nesting needs nothing extra in the pane. Saves made with `[interrupt]` change text, which matters only to a text diff of old against new.

## 4. Trace entries over MCP and the debug channel

- User gets: an agent or script reads trace entries as structured fields, in pages, for a span or with a filter.
- Fit: `Reply.h` has `TraceData` with `TraceRecord` entries, and channel replies have typed `data`. Two parts. First, check how `ChannelProtocol` serializes `TraceData` (the console text path uses `FormatTrace`) and add a JSON writer for `TraceRecord` if it is absent. Second, add an MCP tool `trace` with `first`, `count` or `from_cycle`, `columns`, and the filters from items 1, 2 and 6, so a client doesn't parse text. The `command` tool stays as it is. Cap the entries per call and return the next index, as `HISTORY FIND` returns its go-on command.
- Size: M.
- Risks: reply size (a million entries must be paged); CPU-thread cost of rebuilding history for a call (use `GetWindow` with `isRebuiltNow` for small spans only, and return "being rebuilt" with a retry hint otherwise, as the pane does); the schema becomes an interface once a client depends on it, so reuse the `TraceRecord` field labels and document them in `docs/Debugger-Reference.md`.

## 5. A diff of two runs inside Casso

- User gets: save a run, change something (a disk, a patch, a setting), run again, and find where the two traces first differ and how.
- Fit: FR-441's `CYCLES FROM0` and `CYCLES OFF` make text diffs possible outside Casso; this item does it inside. A trace file or an in-memory span (`TraceSnapshot`) is read back into entries. The comparison walks both in step and compares PC, opcode, registers and access, and compares cycles only with an option. It reports the first difference, then the next after resynchronizing (re-anchor on the next matching PC, or an LCS over PC for small spans). Command: `HISTORY DIFF file1 [file2]`, and a pane mode with the second run beside the first.
- Size: L. The first-difference report is S; resynchronization and the side-by-side pane are most of the cost.
- Risks: memory (millions of entries per side, so compare in chunks from files); runs that depend on timing diverge at once (interrupt timing, disk motor, a frame counter), so add masks (ignore cycles, a register, or a PC range such as the keyboard poll); two runs are comparable only from the same starting state, so the dialog should start from a saved state or a history position. Build the text-diff route (FR-441) first and judge from its use.

## 6. Finding the writer of a byte through the trace

- User gets: the instruction that last wrote an address before a chosen cycle, and a step back to the writer before it.
- Fit: the heat map already finds the newest write per address (`HeatAccessJump`, with rewind). A trace search finds older and repeated writers. `Find` matches text only, so add a match on the access fields (`accessIsWrite`, `accessAddress`) to `TraceFindQuery`, tested before the text: `HISTORY FIND WRITE $0300`, with `BACK FROM cycle` for the direction. The search already runs in the background with progress and a go-on command.
- Size: S for the access match, M with a pane command ("Find writer" on a memory or disassembly address) and tests.
- Risks: an entry stores only the last data access of an instruction. `JSR`, `PHA`, `BRK` and interrupts write more than once, and the earlier writes are not found. Indexed and indirect writes are found by the effective address stored, which is correct. `INC`, `ASL` and the other read-modify-write instructions store the write, as needed. Fixing the multi-write case takes a second access field or a small write log in `CpuTrace::Entry`, which grows every entry (a million in the ring) and touches `TraceEventProbe`; settle whether stack bytes matter before paying for it. DMA-like writers (disk controller, card memory, the language card) execute no instruction and have no entry, so the answer for them is "not written by an instruction in this span", not a wrong instruction.

## Suggested order

1. Interrupt kinds (3), then the shared entry filter with T1606 (`IF`, `COLLAPSE`), then skipping subroutines (2) on it.
2. Columns (1), together with T1605 and the T1607 dialog.
3. Writer search (6), then settle the write log.
4. MCP trace entries (4), after the column and filter choices exist so the tool takes them.
5. Diff (5), after the FR-441 text diff has had use.
