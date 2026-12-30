# Quickstart: Checking Pascal Source-Level Debugging

## Prerequisites

- Disk images of Apple Pascal 1.0, 1.1, 1.2, 1.3, and Apple /// Pascal in a
  folder, with `CASSO_PASCAL_DISKS` set to it. Casso does not include them.
- `scripts/FetchRoms.ps1` run in the worktree.

## Build the fixtures

```powershell
pwsh -File scripts/BuildPascalFixtures.ps1
```

Expected: the fixture code files and listings in
`UnitTest/Fixtures/Debugger/Pascal/` are rebuilt with no difference from the
checked-in files.

## Unit tests

```powershell
pwsh -File scripts/RunJob.ps1 unit -Where Here -Filter "FullyQualifiedName~Pascal"
```

Expected: all pass, with no disk images needed.

## Scenario tests

```powershell
pwsh -File scripts/RunJob.ps1 scenario -Where Here -Filter "FullyQualifiedName~PascalDebug"
```

Expected: stepping, call stack, variables, breakpoints, execution error stop,
and the decompile round trip pass on each version. Each test that needs
Apple's disks reports that it was skipped when `CASSO_PASCAL_DISKS` is not
set.

## On screen

1. Boot Apple Pascal 1.3, run the sample program, and open the debugger.
2. Load the sample's listing. Set a breakpoint on a line in a loop and run:
   the Source pane stops there, Locals shows the loop variable.
3. Step by source line, by p-code instruction, and by 6502 instruction.
4. Remove the listing: the Source pane shows decompiled Pascal at the same
   place. Label a procedure and a variable; the text updates.
5. Boot a commercial Pascal program, pause, and read its decompiled text.
6. Repeat steps 1 to 4 on the Apple ///.
7. Tab through every new pane and dialog.

See [contracts/user-facing.md](contracts/user-facing.md) for the text and
commands, and [data-model.md](data-model.md) for the entities.
