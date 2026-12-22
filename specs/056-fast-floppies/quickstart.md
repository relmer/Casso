# Quickstart: Fast Floppies Validation

## Prerequisites

- Debug build via `scripts/Build.ps1`; `scripts/FetchRoms.ps1` run in the worktree.
- Speed set to Authentic.

## Scenarios

1. **Boot time (SC-001)**: Boot the stock DOS 3.3 disk with the switch on,
   then off. Time power-on to the `]` prompt. On must be at most a quarter of
   off.
2. **Return to speed (SC-002)**: After boot, run a BASIC `FOR` loop timed
   against a stopwatch; it matches Authentic.
3. **Status bar (FR-012)**: During the boot the speed field reads Max with a
   floppy icon. Load a tape with fast tape on: Max with a cassette icon.
4. **Protection (SC-003)**: Boot the Archon WOZ test disk with the switch on
   and off; both boot.
5. **Copy integrity (SC-005)**: Copy a disk with COPYA twice, switch on and
   off; the target images are byte-identical.
6. **Per-disk opt-out (Story 4)**: Mark a disk "Load at real speed", rename
   the file, reinsert it; it loads at Authentic.
7. **Per-machine opt-out**: Set `fastFloppies: false` in a machine config;
   every disk loads at Authentic on that machine.

## Unit tests

- `FloppyTurboGovernorTests`: access within the window, outside it, motor on
  with no access, real-speed drive, machine flag off, tape and floppy
  together.
- `RealSpeedDiskListTests`: add, remove, lookup, `hasMore` falls back to
  the file hash.
