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

1. Boot Apple Pascal 1.3 with the debugger open. Compile the sample program in
   the emulator, with `(*$S+,L+*)` as its first line, set
   `BP PASCAL TOUR.3+0` in the console, and run it. The listing opens with no
   step outside the emulator, and an infobar has its name.
2. Click in the margin of a line in a loop and run: the source pane stops there,
   and Locals has the procedure's variables.
3. Step by source line, by p-code instruction, and by 6502 instruction.
4. Choose "Show decompiled Pascal" on a line's menu: the decompiled program opens
   at the same place. A program with a listing has nothing to label, so remove
   the listing's disk, or use the program of step 5, to label a procedure and a
   variable. The text, the call stack, and the replies have the label.
5. Boot a commercial Pascal program, pause, and read its decompiled text.
6. Open Help > Walkthroughs > Debugging Pascal with a Pascal program stopped,
   then with a DOS 3.3 disk in the drive. Each card is at its pane, first with the
   program's values and then with the sample's. The walkthrough opens by itself
   at the first stop in a Pascal program, unless the user or the computer's
   policy has walkthroughs turned off.
7. Choose View > Profiler, then "Pascal procedures".
8. Repeat steps 1 to 4 on the Apple ///, with a SOS disk for the program.
9. Tab through every new pane and dialog, and through a code file's preview and
   "Copy to folder with options" in Casso Explorer.

See [contracts/user-facing.md](contracts/user-facing.md) for the text and
commands, and [data-model.md](data-model.md) for the entities.
