# Quickstart: Checking Pascal Source-Level Debugging

## Prerequisites

- `scripts/FetchRoms.ps1` run in the worktree.
- `scripts/FetchStockDisks.ps1` run, which downloads the system disks of Apple
  Pascal 1.0, 1.1, 1.2, 1.3, and Apple /// Pascal 1.0, 1.1, and 1.2, and the
  Wizardry disks. A
  scenario run does this first.

## Build the fixtures

Needed only after a change to a fixture's source or to the decompiler's
output. The tests use the checked-in files and do not run this.

```powershell
pwsh -File scripts/BuildPascalFixtures.ps1
```

Expected: the fixture code files and listings in
`UnitTest/Fixtures/Debugger/Pascal/` are rebuilt with no difference from the
checked-in files, and each expected decompiled text compiles to its code
file's p-code.

## Unit tests

```powershell
pwsh -File scripts/RunJob.ps1 unit -Where Here -Filter "FullyQualifiedName~Pascal"
```

Expected: all pass, with no disk images needed.

## Scenario tests

```powershell
pwsh -File scripts/RunJob.ps1 scenario -Where Here -Filter "FullyQualifiedName~PascalFixture|FullyQualifiedName~PascalDebugging|FullyQualifiedName~PascalDecompile"
```

Expected: stepping, call stack, variables, breakpoints, execution error stop,
and the decompiled text of every fixture and of Wizardry I, II, and III pass
on each version, with no compiler run. A test whose system disk is absent
fails with the fetch script in its message.

## On screen

1. Boot Apple Pascal 1.3, run the sample program, and open the debugger.
2. Load the sample's listing. Set a breakpoint on a line in a loop and run:
   the Source pane stops there, Locals shows the loop variable.
3. Step by source line, by p-code instruction, and by 6502 instruction.
4. Remove the listing: the Source pane shows decompiled Pascal at the same
   place. Label a procedure and a variable; the text updates.
5. Boot a commercial Pascal program, pause, and read its decompiled text.
   The Pascal tour opens at the first stop.
6. Repeat steps 1 to 4 on the Apple ///.
7. Tab through every new pane and dialog.

See [contracts/user-facing.md](contracts/user-facing.md) for the text and
commands, and [data-model.md](data-model.md) for the entities.
