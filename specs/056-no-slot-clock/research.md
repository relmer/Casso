# Research: No-Slot Clock

## R1. Where the clock attaches

- **Decision**: Add a second handler pointer to `CxxxRomRouter`, `SetClockHandler (IRomWindowHandler *)`, consulted after the MIG handler and only when the access resolves to internal ROM. The clock's `HandlesPage` returns true for $C3 and $C8, so those pages are off the //c fast map.
- **Rationale**: The router has one handler pointer, used by the //c Plus MIG on $CC and $CE. A second pointer avoids a composite handler, and the MIG code is untouched. Checking "resolves to internal ROM" in the router reuses its INTCXROM, SLOTC3ROM, and INTC8ROM logic.
- **Alternatives**: A composite handler list (more code for two users); a `MemoryDevice` on the bus (a second copy of the mapping rules).
- **Ordering**: The clock is attached before `Apple2eMmu::RebindCxxxInternalRom` runs, as `WireMig` does.

## R2. Which accesses the chip sees

- **Decision**: Reads and writes of $C300-$C3FF and $C800-$C8FF. Address bit 2 set is a read of the next clock bit, returned in data bit 0 with the other bits from ROM. Address bit 2 clear is a write of address bit 0 into the chip.
- **Rationale**: These are the pages the standard driver uses, and the DS1216's ROM socket wiring decodes A0 and A2 this way. AppleWin watches the same pages.

## R3. Reset

- **Decision**: `Reset` and `SoftReset` abandon a partial unlock unless the reset-disable bit (register 4, bit 4) is set. Neither changes the time or the offset. `PowerCycle` also clears the offset.
- **Rationale**: DS1215 data sheet behavior; MAME matches.

## R4. Host time and offset

- **Decision**: `HostClock` supplies a `HostTime` struct (year, month, day, day of week, hour, minute, second, hundredths) through `std::function<HostTime()>`, defaulting to `GetLocalTime`. A written time is converted to seconds since 2000-01-01 and stored as a signed offset from host time. Reads add the offset and convert back.
- **Rationale**: Matches the existing `std::function<time_t()>` seams (`UserConfigStore::SetTimestampSource`), and makes tests deterministic.

## R5. Save states

- **Decision**: None. Casso has no machine save-state feature; the spec was amended.

## R6. Setting and checkbox

- **Decision**: A top-level `noSlotClock` bool in `MachineConfig` and the settings JSON, default true, following `languageCard`. The Hardware page has a checkbox row only when the machine has the MMU device (the //e family). A change marks the settings as requiring a restart, following `SetHardwareEnabled`.
- **Label**: "No-slot clock". Sentence case; the owner approves it before push.

## R7. The driver

- **Decision**: `CassoNsc.s`, AS65 dialect, embedded through `AppleSources.targets` and assembled at install time with `CassoCore`'s assembler, as `LinkProgram` does. Layout:
  1. Loaded at $2000 by ProDOS. Copy itself to $1000 and continue there, so loading the next system file at $2000 doesn't overwrite it.
  2. If MACHID ($BF98) bit 0 is set, a clock driver is already installed: skip to step 5.
  3. If MACHID doesn't indicate a //e or //c, skip to step 5, so a II, II+, or Apple /// doesn't touch $C3xx.
  4. Read the clock twice with the resident routine. If both reads have valid BCD fields, copy the resident routine to the address at DATETIME+1 in language card bank 1, patch its absolute references, write a JMP at DATETIME, and set MACHID bit 0.
  5. Find the next system file after `CASSONSC.SYSTEM` in the boot volume directory (type $FF, name ending `.SYSTEM`), load it at $2000, and jump to it. If none is found, quit through the MLI QUIT call.
- **Resident routine**: Saves RDCXROM, sets INTCXROM, sends the 64-bit pattern as reads of $C300/$C301, reads 64 bits from $C304, restores SLOTCXROM if it was set, and encodes DATELO/DATEHI/TIMELO/TIMEHI ($BF90-$BF93). Uses $200-$207 for the bytes. At most 125 bytes.
- **Rationale**: The ProDOS 8 Technical Reference protocol for clock routines, written fresh.

## R8. Installing on the stock disk

- **Decision**: `CassoNscInstaller::Install (vector<Byte> & image)` uses `ProDosVolume::Write` to add `CASSONSC.SYSTEM` (type $FF, aux $2000) and `ProDosVolume::SetStartupProgram` to move it ahead of `BASIC.SYSTEM`. `AssetBootstrap` calls it after a download, and on startup for an existing copy whose SHA-256 matches the catalog's pinned hash. A copy with any other hash is left alone, which covers copies already patched.
- **Rationale**: `SetStartupProgram` already swaps directory records to put a chosen system file first. A match against the pinned hash is the FR-015 test for a copy identical to the download.
- **Risk**: Anything else that re-hashes the stock disk after install would see a mismatch. The survey found the hash checked only at download.
