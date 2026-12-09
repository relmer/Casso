# Data Model: Fast Floppies

## Fast floppy preference

- `UserPrefs.json` → `ui.fastFloppyLoading`: bool, default `true`.
- Edited by the Disk page toggle beside `ui.fastTapeLoading`.

## Machine flag

- Machine config JSON → `fastFloppies`: bool, default `true` when absent.
- `MachineConfig::fastFloppies`.

## Real-speed disk list

- `UserPrefs.json` → `realSpeedDisks`: array of `{ "path", "sha256" }`
  objects, where `sha256` is the image file's SHA-256 at mount
  (`DiskIdentity::ComputeFile`).
- A disk matches an entry by path or by hash, so a mark follows a moved file
  or a file the guest wrote to. A match updates the entry to the disk as it is
  now.
- Toggled from a floppy drive's context menu. The toggle always updates this
  list.

## WOZ key

- A writable WOZ file also gets META key `casso_real_speed`, `1` or `0`,
  when the mark is toggled. When present, the key takes precedence over the
  prefs list.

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
