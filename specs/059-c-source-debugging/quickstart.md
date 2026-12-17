# Quickstart: Validating C Source-Level Debugging

## Prerequisites

- A Debug build from this worktree (`scripts/Build.ps1`).
- ROMs fetched (`scripts/FetchRoms.ps1`).
- Fixtures in `UnitTest/Fixtures/Debugger/LlvmMos` and `Cc65C`.

## Unit tests

```powershell
scripts/RunTests.ps1 -Filter "FullyQualifiedName~ElfImage|FullyQualifiedName~Dwarf|FullyQualifiedName~CDebugInfo|FullyQualifiedName~CExpression|FullyQualifiedName~CFrameUnwinder|FullyQualifiedName~Cc65Notice"
```

Expected: all pass. They build their input in memory and read no files.

## Scenario tests against the checked-in ELF files

```powershell
scripts/RunTests.ps1 -Scenario -Filter "FullyQualifiedName~CDebugFixture|FullyQualifiedName~CSourceDebugging"
```

Set a time limit on the run.

## Scenario: variables and stepping (US1, US2)

1. Launch Casso (Apple //e Enhanced), open the debugger.
2. Load `bounce.sys.elf` as a program. The PC is at $2003.
3. Set a breakpoint with `BP bounce.c:47 IF bounces > 2`, and run: it stops
   when the ball turns around with `bounces` at 3. Line 101 has no statement,
   since `showCount` is inlined.
4. Load `calls.sys.elf` and `BP calls.c:56`, and run. Check Watches: `p` is
   `struct point *`, its members `x` and `y` expand, and the values match
   memory. Hover `p` in the source: the tip has the same members.
5. Clear the breakpoint, set `BP calls.c:115`, turn on `SRC ON`, and run.
   Step into the call of `move`: the call stack lists `move` above `main`.
6. Step out of `move`: the stop is in `main` right after the call, on line
   115, and the call stack has `main` at line 115. From line 115 again, step
   over: the stop is line 121, past the inlined calls of `show`.
7. In the recursive function `sumTo`, break at its third call: the call stack
   has three frames for it, each with its locals.

## Scenario: expressions and registers (US3, US4)

1. In `move` of `calls.sys.elf`, add the watch `p->x + 1` and the condition
   `p->x == 11 && p->y == 9`.
2. Run: the stop happens only when the condition is true, on the second call.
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
