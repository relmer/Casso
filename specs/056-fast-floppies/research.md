# Research: Fast Floppies

## R1. How to speed up

- **Decision**: Whole-machine Maximum through `CpuManager::SetMaximumOverride`,
  the mechanism fast tape loading uses.
- **Rationale**: The Disk II is read bit by bit in step with CPU cycles, so the
  drive has no delay to skip. Running every component faster keeps WOZ bit
  timing and copy protection intact (FR-008).
- **Alternatives**: Patching RWTS or trapping the boot ROM to copy sectors
  directly. Rejected: breaks custom loaders and protection, and differs per
  DOS.

## R2. What counts as "in use"

- **Decision**: Any access to a floppy drive with a disk in it and its motor
  on, within the last `clockSpeed / 10` cycles: a Disk II or IWM switch, or
  on a 3.5-inch drive a cell read or written, a command, a phase change or a
  status read. On an IWM the access counts only while the selected device is
  a floppy: a 5.25-inch drive (the //c internal and external drives) or a
  3.5-inch drive. SmartPort hard drive traffic on the same IWM doesn't count
  (FR-010). An empty drive, a drive set to load at real speed, a motor left
  on with no access and the 1-second spindown don't count.
- **Rationale**: Matches `TapeTurboGovernor::kAccessWindowSeconds`. A program
  idling with the motor on doesn't access the drive. Data accesses alone
  were the trigger until 2026-12-16. They missed head steps and status
  reads, and the //c Plus's accelerator slows to 1 MHz for those, so Max
  ended while the accelerator ran at 1 MHz.
- **Alternatives**: Motor-on as the signal. Rejected: speeds up title music
  in programs that leave the motor on (Story 3).

## R3. Combining with tape

- **Decision**: One override with a reason enum (`None`, `Tape`, `Floppy`).
  The per-frame apply step asks both governors; floppy wins the icon when
  both are active.
- **Rationale**: FR-011 and FR-012 need to know why the machine is at Max.
- **Alternatives**: Two independent booleans in `CpuManager`. Works, but the
  status bar would duplicate the precedence rule.

## R4. Per-disk mark

- **Decision**: A `realSpeedDisks` array in `UserPrefs.json` of path and
  file SHA-256 pairs (`DiskIdentity::ComputeFile`). A disk matches by either.
- **Rationale**: Clarification 2026-12-09. The file hash survives moves and
  renames, and doesn't modify the image. A file hash alone breaks when the
  guest writes to the disk, so the path covers that case. A volume hash
  ignores protected tracks, which are what the mark is usually for.
- **Addition**: A writable WOZ file also gets a `casso_real_speed` META key.
  The key, when present, takes precedence over the list, so the mark follows
  the file to other machines. The list is the fallback for every other disk.
- **Alternatives**: WOZ metadata (fails for .dsk and .po), path key (breaks on
  move).

## R5. Hash cost

- **Decision**: Compute the identity once at insert, on the thread that loads
  the image, and cache the result on the drive. The governor reads a bool.
- **Rationale**: Keeps the per-frame path free of hashing.

## R6. Drive sounds at Max

- **Decision**: No new audio code. At Maximum the audio path already keeps
  only what fits in real time, faded at each cut (the comment in
  `ApplyTapeTurbo`). Thin step clicks in `Disk2AudioSource` and
  `Floppy35AudioSource` to at most one per 10 ms of wall-clock time while the
  override is on.
- **Open for implementation**: confirm by ear that seek buzz is acceptable
  before adding the thinning; drop it if not needed.

## R7. Status bar readout

- **Decision**: `ShellStatusBar` reads `CpuManager`'s override reason. When
  set, the speed field reads "Max" with a floppy or cassette glyph from
  `UnicodeSymbols.h` (Segoe MDL2 or Fluent icon, matching the drive widgets).
  The toolbar speed drop-down and menu checkmarks continue to reflect the
  user's choice.
