# Feature Specification: No-Slot Clock

**Feature Branch**: `056-no-slot-clock`

**Created**: 2026-12-09

**Status**: Draft

**Input**: User description: "No-slot clock (Dallas DS1216 SmartWatch / DS1215 timekeeper) for the Apple II family. Dormant until the 64-bit unlock pattern; reads host local time. On by default, with a Hardware page checkbox to turn it off."

## Clarifications

### Session 2026-12-09

- Q: When software writes a new time to the clock, should Casso ignore it or store it as an offset from the host clock? → A: Store it as an offset from host time until the machine powers off.
- Q: Should a saved machine state include a time offset that software set? → A: Yes. Planning found no machine save-state feature in Casso, so FR-011 covers the session only, and a future save-state feature saves the offset.
- Q: Which machines get the clock? → A: The //e, enhanced //e, //c, and //c Plus. The II and II+ are dropped: the standard no-slot clock driver for ProDOS probes slot ROMs and the //e internal ROM, never the F8 monitor ROM, so a clock there has no software to serve.
- Q: Which internal ROM addresses does the clock watch? → A: The $C3xx and $C8xx pages, matching AppleWin. Those are the pages the ProDOS driver probes, and the //c's other internal ROM pages remain on the fast read path.
- Q: How does ProDOS get a driver for the clock? → A: Stock ProDOS 2.4.3 has only a ThunderClock driver, and the common `NS.CLOCK.SYSTEM` has no license that permits redistribution. Casso supplies a clock driver written for Casso, `CASSONSC.SYSTEM`, and installs it on the stock ProDOS 2.4.3 disk. ProDOS file names are limited to 15 characters.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - ProDOS dates files on a //e or //c (Priority: P1)

A user boots the stock ProDOS 2.4.3 disk on a //e, enhanced //e, //c, or //c Plus and saves a file. The Casso clock driver on the disk finds the clock at boot and installs itself, then starts BASIC.SYSTEM. The file's creation and modification dates match the host's local date and time, and Casso Explorer lists the file with that date.

**Why this priority**: Undated files are the reason for this feature. ProDOS stamps every file it writes, and without a clock every stamp is blank.

**Independent Test**: Boot the stock ProDOS 2.4.3 disk on each of the four machines, save a file from BASIC, and read the catalog. The date column contains today's date.

**Acceptance Scenarios**:

1. **Given** a //e with the clock turned on, **When** the stock ProDOS 2.4.3 disk boots, **Then** BASIC.SYSTEM starts and `CATALOG` displays the host's local date and time to the minute.
2. **Given** a //c Plus with the clock turned on, **When** a BASIC program saves a file, **Then** `CATALOG` lists the file with the host's local date and time.
3. **Given** a //e with the clock turned on, **When** a ProDOS program that reads the clock runs past midnight, **Then** it reads the new date.

---

### User Story 2 - The stock disk boots normally without a clock (Priority: P1)

A user boots the stock ProDOS 2.4.3 disk on a machine without a no-slot clock: a II, II+, or a //e with the clock turned off. The Casso clock driver doesn't find a clock, doesn't install anything, and starts BASIC.SYSTEM. The boot is identical to a boot without the driver.

**Why this priority**: The stock disk boots on every II-family machine. A driver that hangs, beeps, or prints a message on machines without the clock would make the stock disk worse for most users.

**Independent Test**: Boot the stock disk on a II+ and on a //e with the clock off. BASIC.SYSTEM starts, and files saved there have blank dates.

**Acceptance Scenarios**:

1. **Given** a II+, **When** the stock ProDOS 2.4.3 disk boots, **Then** BASIC.SYSTEM starts and the screen doesn't contain a message from the clock driver.
2. **Given** a //e with a ThunderClock-style clock already installed by ProDOS, **When** the stock disk boots, **Then** the Casso driver doesn't replace the installed clock driver.

---

### User Story 3 - Turn the clock off (Priority: P2)

A user clears the clock checkbox on the Hardware page, either for a program that fails with a clock present or for a machine without a clock. After the machine restarts, software doesn't find a clock.

**Why this priority**: The clock is on by default, so a way to remove it guards against any program that reacts badly to it. AppleWin offers the same switch.

**Independent Test**: Clear the checkbox, restart, and boot the stock ProDOS 2.4.3 disk. ProDOS doesn't report a date, and saved files have blank dates.

**Acceptance Scenarios**:

1. **Given** a //e with the clock checkbox cleared, **When** ProDOS boots, **Then** ProDOS doesn't detect a clock.
2. **Given** a user who cleared the checkbox, **When** Casso restarts, **Then** the checkbox remains cleared for that machine.
3. **Given** a II, II+, or Apple /// selected, **When** the user opens the Hardware page, **Then** the clock checkbox does not appear.

---

### Edge Cases

- Software that reads the internal ROM without sending the unlock pattern reads the ROM bytes as if no clock were present. This covers every boot, the monitor, and BASIC.
- After a partial or wrong unlock pattern, the clock remains locked, and the next read returns ROM.
- When the //e maps slot ROM instead of internal ROM at $C300 or $C800, the clock does not respond there.
- Software writes a new time to the clock. Later reads return that time plus the time elapsed on the host since the write. A power cycle returns the clock to host local time.
- A reset (Ctrl+Reset) abandons a partial unlock and does not change the time. When software has set the chip's reset-disable bit, a reset does not abandon the unlock either, matching the DS1215.
- The host clock changes for daylight saving or a manual change. The next read returns the new host local time plus any offset.
- A two-digit year: the chip stores years 00-99. ProDOS 2.4.3 maps those to 1940-2039, so the clock reports the last two digits of the year.
- A user who already downloaded a stock ProDOS disk before this feature: the driver is installed on that copy only if the copy is byte-identical to the original download, so a disk the user changed is left alone.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The //e, enhanced //e, //c, and //c Plus MUST each have a no-slot clock emulating a DS1216 SmartWatch with a DS1215 timekeeper.
- **FR-002**: The II, II+, and Apple /// MUST NOT have one.
- **FR-003**: The clock MUST respond to accesses of $C300-$C3FF and $C800-$C8FF only while internal ROM is mapped at the address accessed.
- **FR-004**: The clock MUST stay locked, and every read MUST return the ROM byte, until software sends the full 64-bit unlock pattern.
- **FR-005**: After the unlock, the clock MUST return the host's local date and time plus the stored offset, in the DS1215 register layout: hundredths of a second, seconds, minutes, hours, day of week, day of month, month, and two-digit year.
- **FR-006**: When software writes a time to the clock, the clock MUST store the difference between that time and host local time, and add it to every later read. A power cycle MUST clear the difference.
- **FR-007**: A reset MUST abandon a partial unlock unless the reset-disable bit is set, and MUST NOT change the time or the offset.
- **FR-008**: The clock MUST be on by default for every machine in FR-001.
- **FR-009**: The Hardware page MUST have a checkbox that turns the clock on and off for the selected machine. It MUST NOT appear for the II, II+, or Apple ///.
- **FR-010**: The checkbox setting MUST persist across Casso restarts, and a change MUST take effect when the machine next restarts.
- **FR-011**: The offset MUST NOT persist beyond the session. Casso has no machine save-state feature, so a Casso restart clears the offset as a power cycle does.
- **FR-012**: Casso MUST supply a ProDOS clock driver for the no-slot clock, written for Casso and built from source in the Casso tree. It MUST follow the ProDOS clock driver protocol: do nothing if a clock driver is already installed, probe for the clock and do nothing if absent, install a routine of at most 125 bytes, and then start the next `.SYSTEM` file on the volume.
- **FR-013**: The driver MUST probe the //e and //c internal ROM. It MUST NOT print messages, beep, or wait for a key, whether or not it finds a clock.
- **FR-014**: The stock ProDOS 2.4.3 disk and the stock ProDOS 1.0.1 User's Disk MUST contain the driver, as `CASSONSC.SYSTEM`, in the root directory, ahead of BASIC.SYSTEM, so ProDOS runs the driver first. Casso MUST install it when either disk is downloaded.
- **FR-015**: A stock ProDOS disk downloaded before this feature MUST receive the driver once, only if the copy is byte-identical to the original download.
- **FR-016**: A new bootable ProDOS disk for the Apple II, made by Casso, MUST contain the driver ahead of BASIC.SYSTEM. A disk that boots only the Apple /// MUST NOT.

### Key Entities

- **No-slot clock**: A timekeeper hidden under the internal ROM. It has a locked or unlocked mode, an unlock pattern position, an offset from host time (zero until software sets a time), a reset-disable bit, and an eight-register time readout of host local time plus that offset.
- **Clock setting**: A per-machine on/off value stored in user preferences.
- **Clock driver file**: `CASSONSC.SYSTEM`, a ProDOS system file built from 6502 source in the Casso tree, installed ahead of BASIC.SYSTEM in the root directory of both stock ProDOS disks and of every new bootable ProDOS disk for the Apple II.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On all four //e and //c machines, the stock ProDOS 2.4.3 disk boots to BASIC with the host's local date and time available to the minute.
- **SC-002**: Every file saved under the stock ProDOS 2.4.3 disk on those machines has a creation date matching the host's local date.
- **SC-003**: The stock ProDOS 2.4.3 disk boots to BASIC on every II-family machine, with or without a clock, and the screen doesn't contain a message from the clock driver.
- **SC-004**: With the clock on, every II-family machine boots every existing scenario disk.
- **SC-005**: A user can turn the clock off from the Hardware page, and after a restart ProDOS doesn't detect a clock.

## Assumptions

- ProDOS 2.4.3 has a built-in ThunderClock driver and no no-slot clock driver. The release notes on the stock disk mention only the ThunderClock, and neither stock disk contains the unlock pattern.
- The common `NS.CLOCK.SYSTEM` (a2stuff `prodos-drivers`, adapted from an earlier driver by "CAP") has no license file, so Casso has a new driver written from the documented ProDOS clock driver protocol and the DS1215 data sheet, without copying that source.
- The real chip ignores accesses until the exact 64-bit pattern arrives, and ROM code does not produce that pattern. AppleWin and MAME have shipped the clock on by default for years without known breakage.
- The time zone is the host's local time zone. UTC is not offered.
- Casso has no machine save-state feature. If one is added later, it saves the offset, per the earlier clarification.
- Casso doesn't install the driver on an existing disk that it didn't download. On real hardware, the owner of the chip installed a driver on each boot disk. A Casso user can copy the file with Casso Explorer and set it as the startup program.
- A ThunderClock card is a separate feature.
- References: AppleWin `NoSlotClock.h`, `NoSlotClock.cpp`, and `Memory.cpp`; MAME `src/devices/machine/ds1215.cpp` and `src/mame/apple/apple2e.cpp`; the ProDOS 8 Technical Reference section on adding clock routines. Casso follows clean-room practice: these are behavior references, and no code is copied.
