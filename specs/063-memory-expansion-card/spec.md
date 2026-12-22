# Feature Specification: Memory Expansion Card

**Feature Branch**: `claude/memory-expansion-93-b69de5`

**Created**: 2026-12-21

**Status**: Draft

**Input**: GitHub issue 93. A memory expansion ("Slinky") card that ProDOS uses as a RAM disk: built in on the //c and //c Plus at slot 4, and a slot card on the ][, ][+, and //e with firmware written for Casso. Also check that the //c self-test starts from the keyboard.

## Clarifications

### Session 2026-12-21

- Q: Which kind of memory card? → A: The register-addressed card (Apple II Memory Expansion Card, AE RamFactor). RamWorks, which extends the //e auxiliary slot, is issue 104.
- Q: Does a //c have the memory by default? → A: No. A stock //c and //c Plus were sold without it, and with it the firmware's startup order changes.
- Q: Which sizes? → A: 256 KB, 512 KB, 768 KB, and 1 MB on both forms. The slot card adds 4 MB and 8 MB, the larger RamFactor sizes.
- Q: What happens to the contents at a reset and at a power cycle? → A: Ctrl+Reset doesn't change them. A power cycle clears them, as on the real card.
- Q: Which operating systems does the slot card's firmware support? → A: ProDOS and any program that makes ProDOS block calls or SmartPort calls. DOS 3.3 and Pascal formatting, and the RamFactor's partition manager, are left out.
- Q: Is there a conflict with the Mockingboard option for the //c? → A: No. The tree has no Mockingboard option for the //c, so slot 4 is free there.
- Q: Is the card's memory included in a saved machine state? → A: Casso has no saved machine state on master for any card, so only the size setting is saved.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - RAM disk on a //c (Priority: P1)

A user picks a memory size for the //c on the Machine tab and restarts. ProDOS boots from the internal drive and lists the volume /RAM4 along with the floppy. The user copies files there, and they load instantly.

**Why this priority**: The //c's ROM has firmware for this card at slot 4, and the memory is the only part missing.

**Independent Test**: Boot ProDOS on a //c with 1 MB, then catalog /RAM4, save a file there, and read it back.

**Acceptance Scenarios**:

1. **Given** a //c with 1 MB of expansion memory, **When** ProDOS boots, **Then** slot 4 drive 1 is in the ProDOS device list and /RAM4 can be cataloged.
2. **Given** that machine, **When** a program is saved to /RAM4 and loaded again, **Then** the loaded program matches.
3. **Given** a //c with no expansion memory, **When** ProDOS boots, **Then** slot 4 isn't in the device list, and the boot matches today's.
4. **Given** files on /RAM4, **When** the user presses Ctrl+Reset and boots ProDOS again, **Then** the files are intact.

---

### User Story 2 - RAM disk on a ][+ or //e (Priority: P1)

A user adds a memory expansion card to a free slot on the Slots tab and picks a size. After the restart, ProDOS lists a RAM disk in that slot, with no ROM file to supply.

**Why this priority**: The issue covers both forms, and slot machines are the ones most users run.

**Independent Test**: Boot ProDOS on a ][+ and on a //e with the card in slot 7, catalog /RAM7, save a file there, and read it back.

**Acceptance Scenarios**:

1. **Given** a ][+ with a card in slot 7, **When** ProDOS boots, **Then** /RAM7 can be cataloged and written.
2. **Given** a //e with a card in any slot from 1 to 7 that ProDOS scans, **When** ProDOS boots, **Then** the volume's number matches the slot.
3. **Given** a program that makes SmartPort calls, **When** it requests the device information block, **Then** it gets a RAM disk with the block count for the chosen size.
4. **Given** the card in a slot above the disk controller, **When** the machine powers on, **Then** it boots from the disk controller, because the card has nothing to boot.
5. **Given** a RAM disk that a program has made bootable, **When** the machine restarts without a power cycle, **Then** it can boot from the RAM disk with PR#n.

---

### User Story 3 - Choose the size (Priority: P2)

A user picks the memory size from a list, by mouse or by keyboard. The choice is saved for that machine.

**Independent Test**: Pick a size, close Casso, start it again, and check that the same size is selected and ProDOS reports the matching capacity.

**Acceptance Scenarios**:

1. **Given** the Machine tab for a //c or //c Plus, **When** the user opens the memory expansion list, **Then** the choices are None and four sizes from 256 KB to 1 MB.
2. **Given** a memory expansion card selected on the Slots tab, **When** the user opens its size list, **Then** the choices are sizes from 256 KB to 8 MB.
3. **Given** a changed size, **When** the user applies it, **Then** Casso offers the restart it offers for any other hardware change.

---

### User Story 4 - Start the //c self-test (Priority: P3)

A user resets a //c with both Alt keys (open and closed apple) down, and the built-in self-test runs. Right Alt alone isn't enough: the ROM tests for both keys (research.md, R8).

**Independent Test**: Reset each //c model with both apple keys down and check that the self-test starts and passes.

**Acceptance Scenarios**:

1. **Given** a running //c or //c Plus, **When** the user resets it with both Alt keys down, **Then** the self-test starts.
2. **Given** a //c with expansion memory, **When** the self-test runs, **Then** it doesn't report a failure in that memory.

### Edge Cases

- Software reads or writes past the installed memory: reads return $FF and writes are lost.
- The address passes the end of a block or the end of memory while data is read: the address advances and wraps at the top of the address range.
- Software loads the low or middle address byte and its top bit goes from 1 to 0: the next byte up increments, as on the real card, so software loads low, middle, high.
- After a reset, the slot card's registers don't respond until the card's slot ROM page is accessed.
- The screen holes are cleared by a program or a reset while the RAM disk has files: the firmware finds the valid ProDOS volume and doesn't format it.
- A block number past the end of the RAM disk, a call with the wrong parameter count, or an unknown command returns the ProDOS or SmartPort error code for it.
- A settings file has a size that isn't in the list: the nearest smaller size is used, or the smallest size.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The card MUST have an address register in three bytes at $C080+slot×16, offsets 0 to 2 (low, middle, high), and a data register at offset 3. Each read or write of the data register MUST access memory at the address and then advance the address by one.
- **FR-002**: The address registers MUST be readable. On a card of 1 MB or less, the top four bits of the high byte MUST read as 1s.
- **FR-003**: When the low or middle byte's bit 7 changes from 1 to 0, whether by a write or by an advance, the next byte up MUST increment.
- **FR-004**: On the slot card, the registers MUST be disabled after a power cycle or reset until any access to the card's $Cn00-$CnFF page.
- **FR-005**: A reset MUST NOT change the memory's contents. A power cycle MUST.
- **FR-006**: The //c and //c Plus MUST have the registers at $C0C0-$C0C3 when the user picks a size, and MUST NOT have them otherwise. The machine's ROM firmware runs the RAM disk.
- **FR-007**: The ][, ][+, //e, and enhanced //e MUST offer the card in every slot that accepts other cards. The card MUST be off by default.
- **FR-008**: The slot card's firmware MUST be written for Casso, built from source in the Casso tree, and run on a 6502. It MUST NOT contain Apple's or Applied Engineering's code.
- **FR-009**: The firmware MUST answer the ProDOS block calls (status, read, write, format) and the SmartPort calls (status, read block, write block, format, control, init, read, write), with the published error codes.
- **FR-010**: On the first call to a card with no ProDOS volume, the firmware MUST format the memory as an empty ProDOS volume called /RAMn, where n is the slot. It MUST NOT format a card that has a valid ProDOS volume.
- **FR-011**: The firmware MUST boot a bootable RAM disk, and otherwise pass the startup scan to the next slot, or return to BASIC after PR#n.
- **FR-012**: The size MUST be saved with the machine's other settings and MUST take effect at the restart that Casso offers for hardware changes.
- **FR-013**: Every new control MUST be reachable and usable from the keyboard.
- **FR-014**: A reset of a //c or //c Plus with both Alt keys down MUST start the ROM's self-test. The check's result MUST be written in research.md.

### Key Entities

- **Memory expansion card**: The memory, the 24-bit address, and the register enable. Sizes from 256 KB to 8 MB.
- **Card size setting**: For a slot card, a value saved with the slot. For a //c, a value saved with the machine.
- **Card firmware**: A 6502 program for the slot page and the shared expansion ROM window, built from source for each slot.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On a //c, a //c Plus, a ][+, and a //e, ProDOS lists the RAM disk after one boot, with no format step by the user.
- **SC-002**: The free space ProDOS reports matches the chosen size, less the volume's directory and bitmap blocks, for every size offered.
- **SC-003**: A file saved to the RAM disk reads back identical, before and after a reset.
- **SC-004**: With the memory off, every machine boots every existing scenario disk with the same result.
- **SC-005**: Both //c models start the self-test with both Alt keys down during a reset.

## Assumptions

- Register behavior comes from Apple II Technical Note Memory Expansion Card #1 and chapter 6 of the AE RamFactor manual. Where they are silent (reads past the end of memory), the behavior of other emulators is followed.
- The //c's ROM 4 and the //c Plus ROM have the memory card firmware. Casso supports those two ROMs.
- On the //c the registers are always enabled, because the ROM isn't known to access the $C4 page first.
- ProDOS needs 64 KB, so a RAM disk on a ][ or ][+ needs a language card.
