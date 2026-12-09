# Data Model: Fast Floppies

## Fast floppy preference

- `UserPrefs.json` → `ui.fastFloppyLoading`: bool, default `true`.
- Edited by the Disk page toggle beside `ui.fastTapeLoading`.

## Machine flag

- Machine config JSON → `fastFloppies`: bool, default `true` when absent.
- `MachineConfig::fastFloppies`.

## Real-speed disk list

- `UserPrefs.json` → `ui.realSpeedDisks`: array of lowercase SHA-256 hex
  strings.
- Key: `DiskIdentity::Volume::sha256`, or the file SHA-256 when
  `Volume::hasMore` is set.
- Toggled from the drive's context menu. Removing the last entry removes the
  key.

## Drive activity

- Per controller: `lastDataAccessCycle` (uint64), written on each data-latch
  or data-register access.
- Per drive: `isRealSpeed` (bool), set at insert from the list above.

## Override reason

- `CpuManager` override: enum `None`, `Tape`, `Floppy`.
- Transitions once per frame: `Floppy` when any enabled drive's last access
  falls within `clockSpeed / 10` cycles; else `Tape` when the tape governor
  returns true; else `None`.
- Effective speed is `Maximum` for any reason other than `None`.
