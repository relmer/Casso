# Quickstart: Validating C Source-Level Debugging

## Prerequisites

- A Debug build from this worktree (`scripts/Build.ps1`).
- ROMs fetched (`scripts/FetchRoms.ps1`).
- Fixtures in `UnitTest/Fixtures/Debugger/LlvmMos` and `Cc65C`.

## Unit tests

```powershell
scripts/RunTests.ps1 -Filter "ElfImage*|Dwarf*|CDebugInfo*|CExpression*|CFrameUnwinder*|Cc65Notice*"
```

Expected: all pass. They build their input in memory and read no files.

## Scenario tests against the checked-in ELF files

```powershell
scripts/RunTests.ps1 -Scenario -Filter "CDebugFixture*|CSourceDebugging*"
```

Set a time limit on the run.

## Scenario: variables and stepping (US1, US2)

1. Launch Casso (Apple //e Enhanced), open the debugger.
2. Load `bounce.sys.elf` as a program. The PC is at $2003.
3. Set a breakpoint on the first line of `step`, and run.
4. Check Watches: `b` is `struct ball *`, members expand, values match memory.
5. Step into from the `draw` call in `main`: the call stack shows `draw`
   (inlined) above `main`.
6. Step out of `put`: the stop is in `draw` after the call.
7. Load `calls.sys.elf`, break in the recursive function at its third call:
   the call stack has three frames for it, each with its locals.

## Scenario: expressions and registers (US3, US4)

1. Add the watch `b->x + b->dx` and the condition `b->y == 23 && b->dy > 0`.
2. Run: the stop happens only when the condition is true.
3. The Imaginary registers pane lists RC0-RC31 and RS0-RS15, and the Soft
   stack pane has each slot labeled with its variable.

## Scenario: cc65 notice (US5)

1. Load `UnitTest/Fixtures/Debugger/Cc65C/bounce.dbg`.
2. The infobar and the console line read as in `contracts/user-facing.md`.
3. Load it again: no infobar, the console line appears.

## Rebuild script (US6)

```powershell
pwsh -File scripts/BuildCFixtures.ps1
git status UnitTest/Fixtures/Debugger/LlvmMos
```

Expected: the SDK downloads once outside the tree, and `git status` has no
changes when the source is the same, from any checkout folder.
