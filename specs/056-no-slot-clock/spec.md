# Feature Specification: No-Slot Clock

**Feature Branch**: `056-no-slot-clock`

**Created**: 2026-12-09

**Status**: Draft

**Input**: User description: "No-slot clock (Dallas DS1216 SmartWatch / DS1215 timekeeper) for every Apple II-family machine: II, II+, //e, enhanced //e, //c, //c Plus. Not the Apple ///. On //e and //c variants it sits behind internal Cx ROM reads, matching AppleWin and MAME. On II and II+ it sits behind F8 monitor ROM reads, matching AppleWin GH#827. Dormant until the 64-bit unlock pattern; reads host local time. On by default, with a Hardware page checkbox to turn it off."

## Clarifications

### Session 2026-12-09

- Q: When software writes a new time to the clock, should Casso ignore it or store it as an offset from the host clock? → A: Store it as an offset from host time until the machine powers off.
- Q: Should a saved machine state include a time offset that software set? → A: Yes. A restored session reads the set time, moved forward by real elapsed time.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - ProDOS dates files on a //e or //c (Priority: P1)

A user boots ProDOS 2.4.3 on a //e, enhanced //e, //c, or //c Plus and saves a file. ProDOS finds the clock at boot, and the file's creation and modification dates match the host's local date and time. Casso Explorer lists the file with that date.

**Why this priority**: Undated files are the reason for this feature. ProDOS stamps every file it writes, and without a clock every stamp is blank.

**Independent Test**: Boot ProDOS 2.4.3 on each of the four machines, save a file from BASIC, and read the catalog. The date column contains today's date.

**Acceptance Scenarios**:

1. **Given** a //e with the clock turned on, **When** ProDOS 2.4.3 boots, **Then** the date and time it reports match the host's local date and time to the minute.
2. **Given** a //c Plus with the clock turned on, **When** a BASIC program saves a file, **Then** `CATALOG` lists the file with the host's local date and time.
3. **Given** a //e with the clock turned on, **When** a ProDOS program that reads the clock runs past midnight, **Then** it reads the new date.

---

### User Story 2 - Turn the clock off (Priority: P2)

A user clears the clock checkbox on the Hardware page, either for a program that fails with a clock present or for a machine without a clock. After the machine restarts, software doesn't find a clock.

**Why this priority**: The clock is on by default, so a way to remove it guards against any program that reacts badly to it. AppleWin offers the same switch.

**Independent Test**: Clear the checkbox, restart, and boot ProDOS 2.4.3. ProDOS doesn't report a date, and saved files have blank dates.

**Acceptance Scenarios**:

1. **Given** a //e with the clock checkbox cleared, **When** ProDOS boots, **Then** ProDOS doesn't detect a clock.
2. **Given** a user who cleared the checkbox, **When** Casso restarts, **Then** the checkbox remains cleared for that machine.
3. **Given** an Apple /// selected, **When** the user opens the Hardware page, **Then** the clock checkbox does not appear.

---

### User Story 3 - Clock on a II or II+ (Priority: P3)

A user on a II or II+ runs software that looks for a no-slot clock under the monitor ROM. The software finds it and reads the host's local date and time.

**Why this priority**: Owners of real II and II+ machines installed the clock this way, and AppleWin emulates it. Fewer programs look there than on the //e, so it ranks below the //e and //c.

**Independent Test**: On a II+, run a program that unlocks and reads the clock under the F8 ROM. It reads the host's local date and time.

**Acceptance Scenarios**:

1. **Given** a II+ with the clock turned on and ROM mapped at $F800, **When** software sends the unlock pattern and reads the clock, **Then** it reads the host's local date and time.
2. **Given** a II+ with language-card RAM mapped at $F800, **When** software reads that range, **Then** it reads the RAM, and the clock does not respond.

---

### Edge Cases

- Software that reads the internal Cx ROM or F8 ROM without sending the unlock pattern reads the ROM bytes as if no clock were present. This covers every boot, the monitor, and BASIC.
- After a partial or wrong unlock pattern, the clock remains locked, and the next read returns ROM.
- When the //e maps slot ROM instead of internal ROM at $C100-$CFFF, the clock does not respond there.
- Software writes a new time to the clock. Later reads return that time plus the time elapsed on the host since the write. A power cycle returns the clock to host local time.
- A reset (Ctrl+Reset) does not change the time. It relocks the clock only if the real chip does; the plan settles this from the DS1215 data sheet.
- The host clock changes for daylight saving or a manual change. The next read returns the new host local time.
- A two-digit year: the chip stores years 00-99. ProDOS 2.4.3 maps those to 1940-2039, so the clock reports the last two digits of the host year.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The II, II+, //e, enhanced //e, //c, and //c Plus MUST each have a no-slot clock emulating a DS1216 SmartWatch with a DS1215 timekeeper.
- **FR-002**: The Apple /// MUST NOT have one.
- **FR-003**: On the //e, enhanced //e, //c, and //c Plus, the clock MUST respond to reads of $C100-$CFFF only while internal ROM is mapped there.
- **FR-004**: On the II and II+, the clock MUST respond to reads of $F800-$FFFF only while ROM, not language-card RAM, is mapped there.
- **FR-005**: The clock MUST stay locked, and every read MUST return the ROM byte, until software sends the full 64-bit unlock pattern.
- **FR-006**: After the unlock, the clock MUST return the host's local date and time in the DS1215's register layout: hundredths of a second, seconds, minutes, hours, day of week, day of month, month, and two-digit year.
- **FR-007**: When software writes a time to the clock, the clock MUST store the difference between that time and host local time, and add it to every later read. A power cycle MUST clear the difference.
- **FR-008**: The clock MUST be on by default for every machine in FR-001.
- **FR-009**: The Hardware page MUST have a checkbox that turns the clock on and off for the selected machine. It MUST NOT appear for the Apple ///.
- **FR-010**: The checkbox setting MUST persist across Casso restarts, and a change MUST take effect when the machine next restarts.
- **FR-011**: Saved machine state MUST contain the clock's offset from host time. A restored machine adds that offset to host local time at each read.

### Key Entities

- **No-slot clock**: A timekeeper hidden under a ROM. It has a locked or unlocked mode, an unlock pattern position, an offset from host time (zero until software sets a time), and an eight-register time readout of host local time plus that offset.
- **Clock setting**: A per-machine on/off value stored in user preferences.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On all four //e and //c machines, ProDOS 2.4.3 displays the host's local date and time to the minute at boot.
- **SC-002**: Every file saved under ProDOS 2.4.3 on those machines has a creation date matching the host's local date.
- **SC-003**: With the clock on, every II-family machine boots every existing scenario disk.
- **SC-004**: A user can turn the clock off from the Hardware page, and after a restart ProDOS doesn't detect a clock.

## Assumptions

- The ProDOS 2.4.3 clock driver searches the //e and //c internal ROM. Whether it also searches the F8 ROM on a II or II+ is not known yet, and the plan settles it. If it does not, the II/II+ clock is for software with a built-in no-slot clock driver, and ProDOS files on those machines have blank dates. That outcome is correct, not a defect.
- The real chip ignores accesses until the exact 64-bit pattern arrives, and ROM code does not produce that pattern. AppleWin and MAME have shipped the clock on by default for years without known breakage.
- The time zone is the host's local time zone. UTC is not offered.
- A save state contains the offset, not a fixed time, so a restored session reads the set date, advanced by the real time elapsed since the save.
- References: AppleWin `NoSlotClock.h`, `NoSlotClock.cpp`, and `Memory.cpp` (GH#827); MAME `src/devices/machine/ds1215.cpp` and `src/mame/apple/apple2e.cpp`. Casso follows clean-room practice: these are behavior references, and no code is copied.
