# Research: RamWorks Auxiliary-Slot Memory Card

The register's behavior and its sources are in [spec.md](spec.md).

## R1. Where the banks go

**Decision**: `Apple2eMmu` gets one pointer for auxiliary reads and one for auxiliary writes. Every place that uses `m_auxRam.data()` to route the processor uses those pointers. `SelectAuxBank` changes them and calls `RebindPageTable`.

**Rationale**: `ResolveZeroPage`, `SelectMainRead`, `SelectMainWrite`, `ResolveText04_07`, and `ResolveHires20_3F` are the only places that route auxiliary memory below $C000. The page table is changed only at a bank switch, so ordinary accesses cost nothing extra.

**Alternatives considered**: Copying 64 KB in and out of the auxiliary buffer at each bank change. A RAM disk changes banks twice per block, and the video would need a separate copy of bank 0.

## R2. The auxiliary language card

`LanguageCard` has separate vectors for the auxiliary $D000 banks and $E000-$FFFF. They are bank 0's. For another bank, `LanguageCard::SelectAuxRam` points the auxiliary side at the bank's last 16 KB: $D000 bank 1, $D000 bank 2, then $E000-$FFFF. That is the order the heat map already uses for its indexes.

Bank 0's language card memory stays where it is, so saved states from before this feature load.

## R3. A bank that isn't installed

`MemoryBus` sends an access through a null page to the device list, and main RAM is a device there. A null page would therefore read and write main memory. Such a bank is mapped to a buffer of $FF for reads and to a scratch buffer for writes.

## R4. The Z80 branch has the same banking

`claude/z80-cpm-debugger` (spec 068) has `Apple2eMmu::SetAuxBanks`, `SelectAuxBank`, `SaveAuxBanks`, and `LoadAuxBanks`, and `LanguageCard::SelectAuxRam`, added for the //c's Z-RAM. They match R1 to R3. That branch also has the `auxCard` machine setting and an "Auxiliary slot" list on the //e's Machine tab, for the Premium SoftCard //e.

Neither branch is merged into `Debugger`. If this branch adds a second version, whichever merges last has to remove one.

**Decision proposed to the owner**: Use the same interface and setting on this branch, and copy that branch's banking code for it. The merge then has matching code on both sides.

| Choice | Result |
|---|---|
| Copy the banking code here (recommended) | The branches can merge in either order, with small conflicts |
| Merge `claude/z80-cpm-debugger` into this branch | No duplicate code, but this feature can't ship before the Z80 |
| Write a separate version here | The last branch to merge has to replace one version |

## R5. The register

**Decision**: `RamWorksCard` watches the soft switches through `MemoryBus::SetIoObserver` and returns false, so `Apple2eSoftSwitchBank` also gets the write and starts the paddle timers.

**Rationale**: The soft switch bank owns $C050-$C07F on the bus. The observer is used only by the //c Plus accelerator on this branch, and a //e doesn't have one. On the Z80 branch the Premium SoftCard uses it too, and that card goes in the same slot, so the two can't be installed together.

## R6. Power-on contents

`MachineHost::PowerCycle` passes one `Prng` to each part in turn. Filling the banks from it would change the numbers that later parts get, and a machine with the card would start with different memory. The banks are filled from a copy of the `Prng`, so later parts get the same numbers with or without the card (FR-015).

## R7. Saved states and history

`RamPages` splits a buffer into chunks, and a keyframe copies only the written ones. Its default chunk is 1 KB, which is 3072 chunks for a 3 MB card. The slot memory card uses 16 KB chunks for this reason, and the banks use the same size.

The card is an owned device, so `MachineHost::GetStateParts` finds its section with no change. `MachineCards` gets the card and its size, written only when a card is installed. Without a card its text matches what earlier versions wrote.

## R8. Other users of the auxiliary buffer

| Code | Bank it needs | Change |
|---|---|---|
| Video modes, `BootProbe`, `ClipboardManager`, `GetScreenText` | 0 | None |
| `DebugMemoryView::IsAuxPage` | Any installed | Test every bank |
| `DebugMemoryView::TrySelectSpace` and `TrySelectLcSpace` | Selected | Use the selected bank |
| `MachineDebugTarget`'s heat map regions | Any installed | Add a region for each bank |
| `Apple2eMmu::GetRamSource` | Any installed | Test every bank |

## R9. Test disks

`Disks/` has the ProDOS Users Disk and Kermit-65, and neither uses a RamWorks. The software that does, such as Applied Engineering's RamDrive and ProDrive, the ProSEL RAM driver, and AppleWorks, has to come from the owner.
