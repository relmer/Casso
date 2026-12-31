# Research: RamWorks Auxiliary-Slot Memory Card

The register's behavior and its sources are in [spec.md](spec.md).

## R1. Where the banks go

**Decision**: `Apple2eMmu` has the banks and the selected bank. It gets one pointer for auxiliary reads and one for auxiliary writes. Every place that uses `m_auxRam.data()` to route the processor uses those pointers. `SelectAuxBank` changes them and calls `RebindPageTable`.

**Rationale**: `ResolveZeroPage`, `SelectMainRead`, `SelectMainWrite`, `ResolveText04_07`, and `ResolveHires20_3F` are the only places that route auxiliary memory below $C000. The page table is changed only at a bank switch, so ordinary accesses cost nothing extra.

**Alternatives considered**: Copying 64 KB in and out of the auxiliary buffer at each bank change. A RAM disk changes banks twice per block, and the video would need a separate copy of bank 0.

## R2. The auxiliary language card

`LanguageCard` has separate vectors for the auxiliary $D000 banks and $E000-$FFFF. They are bank 0's. For another bank, `LanguageCard::SelectAuxRam` points the auxiliary side at the bank's last 16 KB: $D000 bank 1, $D000 bank 2, then $E000-$FFFF. That is the order the heat map already uses for its indexes.

Bank 0's language card memory stays where it is, so saved states from before this feature load.

## R3. A bank that isn't installed

`MemoryBus` sends an access through a null page to the device list, and main RAM is a device there. A null page would therefore read and write main memory. Such a bank is mapped to a buffer of $FF for reads and to a scratch buffer for writes.

## R4. The Z80 branch has the same banking

`claude/z80-cpm-debugger` (spec 068) has `Apple2eMmu::SetAuxBanks`, `SelectAuxBank`, `SaveAuxBanks`, and `LoadAuxBanks`, and `LanguageCard::SelectAuxRam`, added for the //c's Z-RAM. They match R1 to R3. That branch also has the `auxCard` machine setting for the Premium SoftCard //e, and a row for the auxiliary slot on the Slots tab. The row was on the Machine tab until 2026-12-30, and this feature uses the Slots tab to match.

Neither branch is merged into `Debugger`. If this branch adds a second version, whichever merges last has to remove one.

**Decision**: Use the same interface and setting on this branch, and copy that branch's banking code for it. The merge then has matching code on both sides. On that branch the card's state section calls `SaveAuxBanks` and `LoadAuxBanks`, and `LoadAuxBanks` selects the saved bank, so the section loads correctly before or after the MMU's.

| Choice | Result |
|---|---|
| Copy the banking code here (recommended) | The branches can merge in either order, with small conflicts |
| Merge `claude/z80-cpm-debugger` into this branch | No duplicate code, but this feature can't ship before the Z80 |
| Write a separate version here | The last branch to merge has to replace one version |

## R5. The register

**Decision**: `Apple2eSoftSwitchBank` decodes a write to $C071, $C073, $C075, or $C077 and calls the MMU, then starts the paddle timers as it does for any $C070-$C07F access. The call is made only when a RamWorks turned the register on, so a //e without the card and the //c's Z-RAM are unaffected.

**Rationale**: The soft switch bank has these addresses on the bus and already calls the MMU for the $C000-$C00B switches.

**Alternatives considered**: `MemoryBus::SetIoObserver`. The bus has one observer. The //c Plus accelerator uses it, and on the Z80 branch the Premium SoftCard does too.

## R6. Power-on contents

`MachineHost::PowerCycle` passes one `Prng` to each part in turn. Filling the banks from it would change the numbers that later parts get, and a machine with the card would start with different memory. The banks are filled from one copy of the `Prng`, used for every bank in turn, so later parts get the same numbers with or without the card (FR-015) and no two banks start the same (FR-019).

## R7. Saved states and history

`RamPages` splits a buffer into chunks, and a keyframe copies only the written ones. Its default chunk is 1 KB, which is 3072 chunks for a 3 MB card. The slot memory card uses 16 KB chunks for this reason, and the banks use the same size.

The card is an owned device, so `MachineHost::GetStateParts` finds its section with no change. `MachineCards` gets the card and its size, written only when a card is installed. Without a card its text matches what earlier versions wrote.

## R8. Other users of the auxiliary buffer

| Code | Bank it needs | Change |
|---|---|---|
| Video modes, `BootProbe`, `ClipboardManager`, `GetScreenText` | 0 | None |
| `DebugMemoryView::IsAuxPage` | Any installed | Test every bank |
| `DebugMemoryView::TrySelectSpace` and `TrySelectLcSpace` | Selected | Use the selected bank |
| `MachineDebugTarget`'s heat map regions | Any installed | Count every bank in the AUX maps, with a lookup that doesn't search a region per bank (FR-017) |
| `Apple2eMmu::GetRamSource` | Any installed | Test every bank |

## R9. Test disks

`Disks/` has the ProDOS Users Disk and Kermit-65, and neither uses a RamWorks. The software that does, such as Applied Engineering's RamDrive and ProDrive, the ProSEL RAM driver, and AppleWorks, has to come from the owner.

## R10. Results (2026-12-30)

### Compatibility (SC-002)

| Run | Unit, machine, and debugger suites | Scenario suite |
|---|---|---|
| No card | Passed | Passed |
| 1 MB card in every //e | No boot, memory, or guest program test failed | Every guest program passed. The test of released state files failed, since those files' machines have no card |

There is no run of the code before this feature. The editing started while the baseline build was running, so its results weren't usable. The golden state files are from before the feature, and the states without a card match them byte for byte.

With the card in every //e, these tests failed. Each one checks something other than what a program does:

- The tests that compare a saved state's bytes with a golden file, since the state has the card's section.
- This feature's tests of a //e without the card.
- History tests with a limit of 512 KB to 2 MB, or a fixed count of saved chunks. The card adds 960 KB to the state.

### Speed

Release build, median of 101 pairs of runs, alternating with and without the card, after the merge of the Z80 branch.

| Benchmark | Without | With | Difference | Target |
|---|---|---|---|---|
| BASIC prompt, 3 million cycles, 1 MB card (SC-004) | 32.81 ms | 32.45 ms | none measured | 2% |
| History on, 1.7 million cycles, 3 MB card (SC-005) | 19.08 ms | 19.80 ms | 3.7% slower | 5% |
| Heat map on, 1 million cycles, 3 MB card (SC-008) | 24.65 ms | 24.79 ms | 0.6% slower | 2% |

These run at full speed, about 90 times the speed of a //e. The history's cost is per keyframe, and there is one for every 10 frames of emulated time:

| Part of a keyframe | No card | 1 MB | 3 MB |
|---|---|---|---|
| State size | 192 KB | 1152 KB | 3200 KB |
| Save the state, copying only the RAM written since the last one | 3.2 us | 4.5 us | 6.4 us |
| Copy the state into one buffer to compress | 2.7 us | 17.9 us | 51.3 us |

The second copy is of the whole state, and is most of the 72 us that a 3 MB card adds to each keyframe. At a //e's normal speed there are 6 keyframes a second, so the card adds 0.04% of the time.

### History memory (SC-007)

A program selected every bank of a 3 MB card in turn and wrote to each for 60 emulated seconds. The history used 12 MB of its 64 MB limit, and the oldest keyframe was 60 seconds back. Of the 12 MB, 8 MB is the keyframe table and 3 MB is a copy of the newest whole state. The 60 seconds took less than 1 MB, so at that rate 64 MB has room for about an hour. A seek to an early keyframe took 2.7 ms, and the machine's state was identical after returning to the end.

With the first version, SC-007 failed. The history's memory always had room for a group of 36 keyframes that don't compress, and with a 3 MB card that is about 140 MB. A group now ends early when the memory left is only enough to finish it, so the memory needs room for 12 of them, and the 64 MB limit applies. History and its compression buffers reserve 87 MB with a 3 MB card, 171 MB before this change, and 67 MB without a card. The 23 MB over the limit is the buffers, which are 7 copies of the state.

### Third-party software (SC-006)

Two of Applied Engineering's CP/AM programs make a disk drive from the banks of a RamWorks. They were run on a //e with a SoftCard in slot 4, by the tests in `ScenarioTests/RamWorksDiskTests.cpp`.

| Card | RAMDRIVE (CP/AM 4.0B, 1985) reports | MEGDRIVE V1.0 (CP/AM 5.1, 1987) reports |
|---|---|---|
| 256 KB | 256K | not run |
| 512 KB | 512K | not run |
| 1 MB | 1024K | 1010K for files |
| 1.5 MB | 1024K | 1520K for files |
| 3 MB | 1024K | 3040K for files |

The table of sizes in RAMDRIVE's documentation ends at 1024K, which matches its results on the two larger cards. With a 512 KB card, PIP copied every file on the CP/AM 4.0B disk to RAMDRIVE's drive and then to a blank disk, and the copies were identical. The files are larger than one bank.

The CP/AM 4.0B disk is from the owner's collection. The CP/AM 5.1 disk is the stock one.
