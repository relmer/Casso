# Merging 035 into 041 (2026-12-06)

The owner chose to rebuild 041's disk store on master's `Store/` layout
(option 1). 041's last commit before the merge is tagged `041-pre-merge-035`
(`c4f8ff7ba`, local tag only). Read 041's versions with
`git show 041-pre-merge-035:<path>`.

The merge is in progress in the working tree and is committed once, after the
build and the touched tests pass. Nothing is pushed before that.

## Store mapping, 041 component to master class

| 041 (pre-merge)                     | Master (`Devices/Disk/Store/`)                      |
|-------------------------------------|-----------------------------------------------------|
| `DiskStoreTypes.h` `DiskBayEntry`   | `DiskBay.h` (add `isOutOfDrive`, `outOfDriveAt`)    |
| bay array, `IsValidBay`, `IsFileInAnotherBay`, status generation | `DiskBayTable`           |
| `FlushMoment`, `FlushOutcome`, `SaveDone` | `DiskFlusher.h`                               |
| `SalvageAssessment` (`mediaId`, `sourcePath`) | `DiskSalvager.h`                          |
| `DiskFileOps`                       | `Store/DiskFileOps` (value for I/O jobs); `BayFileAccess` builds it |
| `DurableCommit`                     | `DiskFileCommit` (compare; keep one)                |
| `DiskStoreText`                     | `DiskStoreMessages`                                 |
| `DiskStoreSave`                     | `DiskFlusher`                                       |
| `DiskStoreSalvage`                  | `DiskSalvager`                                      |
| `DiskStoreReload` inbox, due check, reload job, question | `ExternalChangeMonitor`        |
| `DiskStoreReload` answers, `CarryOutChangeAction`, lost image, repoint | `ExternalChangeActions` |
| `DiskStoreReload` watches           | `BayWatchRegistry`                                  |
| `DiskStoreMount`                    | new `Store/DiskMounter`                             |
| `DiskStoreMedia`                    | new `Store/RetainedMedia`                           |
| I/O queue, inline queue, file-backed flag | `DiskStoreHooks`                              |
| `DiskImageStore` public API, ownership token | `DiskImageStore` facade                    |

Friend access becomes the injected references and the interfaces in
`DiskStoreInterfaces.h`, as master's components do it.

## Master features to keep, added to the store since 041's base

Pre-split (on the old `DiskImageStore`): 3.5-inch image refusals
(`bdfa75248`, `0a643db94`), drive counts reset at every bay change and state
restore as reload (`5b046676d`, GH #159), changed values and Image tab save
(`83df8f47b`), Casso Explorer credit (`ec4349f40`, `fromCassoExplorer`),
thumbnails (`5193570eb`), inspector from the Storage menu (`cbf2187ff`),
nibble codec moves (`b339e3e98`, `72e1db4ce`, `2f306a108`).

Post-split: Trackstar (`cfbc4f07e`), the //c drive 2 rule (`0152a10cc`,
`809f02d29`, `SetDriveAttached`), 035's media retention changes
(`GetViewerMediaId`, `DiskBay::mediaId`).

## Decisions made during the merge

- 041's reserved blank track slots are dropped. Master's
  `DiskImage::PrepareQuarterTrackWrite` creates a slot for a guest write,
  so the reservation, `TryCreateTrack` and the state tests for a state with
  fewer slots are gone. The test of a track the guest created now goes
  through `PrepareQuarterTrackWrite`.
- 041's long-path tweak to the disk MRU is moot: master moved the MRU into
  the Explorer pickers.
- Where both branches moved a real-file test into the scenario suite, one copy
  stays, with the other branch's edits ported into it.
- `GoLiveForDeploy` moved from `ShellDebuggerReverse.cpp`, which master
  deleted, to `ShellHistory`.
- `IDM_DISK_SALVAGE_WRITE` moved from 40192, which master assigns to
  `IDM_BASIC_LOAD`, to 40403.
- `DiskStoreMessages::FormatDiscardedWritesMessage` and its test are gone. 041
  declines an eject until the writes are in a file, so writes are never
  discarded.
- `BayFileAccess`'s save and recovery helpers live in `DiskFlusher`. Master's
  tests of them on `BayFileAccess` are removed; 041's save tests cover them.
- The Disk II controller's ownership sweep lists only methods declared on
  `Disk2Controller`. Master split the drive, lines and signals out of it.
- The merge takes 035 at `03bb343df`, not `b9ab5b2f9`, for 035's fix to the
  //c Plus block boot test (`564b9e33d`).
- A created track takes the next free slot, as 035 numbers them, so 041's
  tests check that a quarter track resolves to a slot with the write rather
  than to slot 36. A sector image gets a slot for a write past its last track,
  as in 035, so 041's test that it doesn't get one is removed. 035 maps a write's
  slot to the quarter tracks beside it, not all four of a whole track, so the
  flush test checks that the write reads back at track 36 after a save.
- `DiskTrackSnapshot` saves and restores the slot count, the quarter-track map
  and each slot's kind and flux. Without them a reverse keyframe taken before a
  write that added a slot fails to restore, and a flux write is not undone.
- `DiskImage::LoadState` marks the disk dirty when the load changes the slot
  count or the map, since the file then differs from the disk.
- After a layout change `Disk2NibbleEngine` prepares a write again, so a write
  that continues after a step back gets a slot.
- `DiskSettings` reads a machine's default config through the `IFileSystem` its
  caller passes in. A developer build's data folder is the worktree's
  `CassoData`, not `%LOCALAPPDATA%\Casso`, so tests that relied on the real
  folder now put the config in their in-memory file system.
- The store component test rigs install an `InlineDiskIoQueue`, since 041's
  saves post to the I/O queue.
- `BootCheck` moves each machine's disk ownership to the thread that boots it
  and back after the join, as the scratch replayers do.
- 041's test of the //c's external drive sets `machineId`, which 035's //c Plus
  rule reads.

## Status

- [X] Store port
- [X] Other conflicts (Shell, Disk2Controller, Dxui, tests, vcxproj)
- [X] Build clean
- [X] Touched tests pass
- [X] Merge committed
