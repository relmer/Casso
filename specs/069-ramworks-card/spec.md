# Feature Specification: RamWorks Auxiliary-Slot Memory Card

**Feature Branch**: `relmer/ramworks-aux-card-b96d59` (based on `Debugger`)

**Created**: 2026-12-30

**Status**: Design set on 2026-12-30, in implementation

**Input**: GitHub issue 104. A RamWorks-style memory card for the auxiliary slot of the //e and enhanced //e. A write to $C073 selects which 64 KB auxiliary bank the //e's switches use.

The issue's text predates spec 063. That spec shipped the slot memory card, which is addressed through registers. The RamWorks replaces auxiliary memory 64 KB at a time, so the two cards have no hardware in common.

## Terms

- **Auxiliary memory**: the 64 KB on the //e's extended 80-column card, addressed through RAMRD, RAMWRT, ALTZP, 80STORE, and the auxiliary side of the language card.
- **Bank**: 64 KB of auxiliary memory. Bank 0 is the 64 KB that every //e in Casso has.
- **Installed bank**: a bank number that the chosen size has memory for.
- **Bank register**: the write-only register at $C073 that selects the bank.

## Clarifications

### Session 2026-12-30

From the documentation listed under Sources:

- Q: What does a read of $C073 return? → A: The register can't be read. A read does what it does without the card, and doesn't change the bank.
- Q: Which addresses select a bank? → A: Writes to $C071, $C073, $C075, and $C077. The manual documents $C073, and all four are in the patent. The manual's bank-finding routine also writes to $C076, which must not select a bank.
- Q: Does a reset select bank 0? → A: No. Power-on does. According to the manual, programs have to handle a reset themselves.
- Q: Which bank does the video come from? → A: Always bank 0.
- Q: Which bank numbers does each size have? → A: The RamWorks III chart's, in the table below FR-005.

Not in any source found. The owner reviewed these on 2026-12-30 and changed nothing:

- Q: Which sizes are offered? → A: 256 KB, 512 KB, 1 MB, 1.5 MB, and 3 MB. All are RamWorks III configurations in the manual. 8 MB is left out, because only modern cards have it.
- Q: What does a bank that isn't installed do? → A: Reads return $FF and writes are lost, as on the slot memory card.
- Q: Which auxiliary bank is in the debugger's AUX view? → A: The selected bank, with its number on the MMU panel. Viewing a bank that isn't selected is left out.

### Session 2026-12-30, design review

- Q: Which class has the selected bank and the banks? → A: `Apple2eMmu` has both, and saves both. `RamWorksCard` has the size and the list of bank numbers, and has no register. One class then has everything a load must restore together.
- Q: How does a write to the register get to the MMU? → A: `Apple2eSoftSwitchBank` decodes it and calls the MMU, as it does for the $C000-$C00B switches. The bus's I/O observer isn't used, because it has room for one user and two other cards need it.
- Q: Are banks separate in the debugger? → A: No. Every bank is the AUX space. A breakpoint or symbol at an auxiliary address applies in every bank, and the heat map adds every bank's accesses into the AUX maps. A bank number in debugger locations is a separate feature.
- Q: Is the code shared with `claude/z80-cpm-debugger`? → A: The banking functions in `Apple2eMmu` and `LanguageCard` are copied from that branch with the same interface, so the two branches merge in either order.
- Q: How is the card checked against the existing tests? → A: `TestMachine` gets an option that installs the card, and permanent tests boot both //e machines with it. The full run of the existing tests with a card is done once, by a temporary edit.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Run software that uses a RamWorks (Priority: P1)

A user picks a RamWorks for the //e and restarts. A program that looks for RamWorks memory finds every bank of the chosen size, and data written to one bank is there when the program returns to it.

**Why this priority**: The banks are the feature. Everything else depends on them.

**Independent Test**: On a //e at each size, run a program that finds the banks by the RamWorks manual's method, and compare its list with the manual's chart.

**Acceptance Scenarios**:

1. **Given** a //e with a 1 MB RamWorks, **When** a program finds the banks by the manual's method, **Then** it finds banks $00 to $0F and no others.
2. **Given** different bytes written to the same address in two banks, **When** the program selects each bank again, **Then** it reads the byte it wrote there. This is true of the zero page, the stack, $0200-$BFFF, the text and hi-res pages through 80STORE, both $D000 banks, and $E000-$FFFF.
3. **Given** bank 5 selected, **When** a program displays 80-column text or double hi-res, **Then** the picture is from bank 0's memory.
4. **Given** bank 5 selected, **When** the user presses Ctrl+Reset, **Then** bank 5 is selected afterward.
5. **Given** a ProDOS RAM disk driver for the RamWorks, or AppleWorks with an expanded desktop, **When** it starts on a //e with the card, **Then** it reports the extra memory. This depends on a disk from the owner.

---

### User Story 2 - Choose the card (Priority: P1)

A user opens Machine configuration, picks a RamWorks in the "Auxiliary:" row of the Slots tab and its size in the options at the right, and clicks OK. Casso offers the restart it offers for any other hardware change. The choice is saved with that machine.

**Why this priority**: Without the setting, no one can use the banks.

**Independent Test**: Pick a size, restart Casso, and check that the same size is selected and that a bank-finding program reports it.

**Acceptance Scenarios**:

1. **Given** the Slots tab for a //e or enhanced //e, **When** the user opens the list in the Auxiliary row, **Then** the choices are the extended 80-column card, the Premium SoftCard IIe, and the RamWorks III, and with the RamWorks picked, the Memory list has each size.
2. **Given** any other machine, **When** the user opens the Slots tab, **Then** the row isn't there.
3. **Given** a saved machine from before this feature, **When** it loads, **Then** the extended 80-column card is selected.
4. **Given** only a keyboard, **When** the user tabs through the page, **Then** the list gets focus in reading order, and the arrow keys change the choice.

---

### User Story 3 - Software that doesn't use the card (Priority: P1)

A user with a RamWorks installed runs everyday software, and it works the same as without the card.

**Why this priority**: A card that breaks ordinary 128K software can't be left installed.

**Independent Test**: Run the existing //e boot and memory tests with no card, and again with the card installed.

**Acceptance Scenarios**:

1. **Given** a //e with a RamWorks, **When** a program that never writes the bank register runs, **Then** its results are the same as on a 128 KB //e.
2. **Given** a //e with a RamWorks, **When** ProDOS boots, **Then** its 64 KB /RAM disk works as it does without the card.
3. **Given** a //e with a RamWorks, **When** the ROM's self-test runs, **Then** it passes.

---

### User Story 4 - Saved states and rewind (Priority: P2)

A user saves the machine's state while a RAM disk or a desktop is in RamWorks memory, and loads it later. Everything in the banks is back. Rewind works the same way.

**Independent Test**: Write a pattern to every bank, save the state, change the banks, load the state, and compare.

**Acceptance Scenarios**:

1. **Given** a state saved with bank 5 selected, **When** it loads, **Then** bank 5 is selected and every bank has its saved contents.
2. **Given** a state saved with a RamWorks, **When** the running machine has a different card or size, **Then** Casso handles it as it handles any other card difference between a state and a machine.
3. **Given** a state saved before this feature, **When** it loads on a //e with no RamWorks, **Then** it loads as it does today.
4. **Given** a program that writes to several banks, **When** the user rewinds, **Then** memory and the selected bank match what they were at that time.

### Edge Cases

- A program selects a bank that isn't installed: reads return $FF and writes are lost, in every part of auxiliary memory. Main memory isn't affected.
- A write to $C070, $C072, $C074, $C076, or $C078-$C07F doesn't change the bank.
- A bank change while RAMRD or ALTZP is on takes effect on the next memory access. The program may be running in the bank it switches out.
- A write to the bank register also starts the paddle timers, as any access to $C070-$C07F does.
- A 128K program that starts the paddle timers by writing to $C071, $C073, $C075, or $C077 changes the bank, as on a real card. This is why the card is off by default.
- A program in a bank other than 0 writes to the text or hi-res pages: the write goes to that bank, and the picture doesn't change, because the video uses bank 0.
- A settings file has a RamWorks size that isn't in the list: the nearest smaller size is used, or the smallest size.
- A settings file has a RamWorks and no size: 1 MB is used.
- A settings file for another machine has a RamWorks: it is ignored.
- The slot memory card from spec 063 and a RamWorks are installed together: both work.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: With a RamWorks installed, a write to $C071, $C073, $C075, or $C077 MUST select the auxiliary bank with that number. No other access may change the bank.
- **FR-002**: The bank register MUST NOT be readable. A read of its addresses MUST return what it returns without the card.
- **FR-003**: Every access to auxiliary memory by the processor MUST go to the selected bank, through each of RAMRD, RAMWRT, ALTZP, 80STORE with PAGE2 (and HIRES), and the auxiliary side of the language card.
- **FR-004**: The video MUST always come from bank 0.
- **FR-005**: The installed banks MUST be the ones the RamWorks III manual lists for the size:

  | Size | Banks |
  |---|---|
  | 256 KB | $00-$03 |
  | 512 KB | $00-$07 |
  | 1 MB | $00-$0F |
  | 1.5 MB | $00-$17 |
  | 3 MB | $00-$17, $30-$37, $50-$57, $70-$77 |

- **FR-006**: The size MUST include bank 0. A //e with a 1 MB RamWorks has 1 MB of auxiliary memory and 64 KB of main memory.
- **FR-007**: With a bank that isn't installed selected, auxiliary reads MUST return $FF, and auxiliary writes MUST change nothing.
- **FR-008**: A power cycle MUST select bank 0 and clear the banks to the power-on pattern. A reset MUST change neither the bank nor the contents.
- **FR-009**: A write to the bank register MUST also start the paddle timers.
- **FR-010**: The card MUST be offered on the //e and enhanced //e only, and MUST be off by default. It replaces the extended 80-column card.
- **FR-011**: The Slots tab MUST have a row for the auxiliary slot after slot 7, and the size in a Memory list with the card's options, as the slot memory card has. The choice MUST be saved with the machine and MUST take effect at the restart that Casso offers for hardware changes. Both lists MUST be usable from the keyboard.
- **FR-012**: A saved state MUST include the selected bank and every installed bank. The state's list of cards MUST include the auxiliary-slot card and its size. States saved before this feature MUST load on a machine without the card.
- **FR-013**: Rewind MUST restore the bank register and the banks.
- **FR-014**: With no RamWorks installed, writes to $C070-$C07F MUST do what they do today.
- **FR-015**: Installing the card MUST NOT change the power-on contents of any other memory, so a machine that never writes the bank register runs the same as one without the card.
- **FR-016**: The debugger's MMU panel MUST include the selected bank and whether it is installed. Its AUX views MUST use the selected bank, and memory in any installed bank MUST be labeled as auxiliary.
- **FR-017**: A breakpoint at an auxiliary address MUST apply in every bank. The heat map MUST count an access to any installed bank in the AUX maps, and the cost of a heat map lookup MUST NOT grow with the number of banks.
- **FR-018**: With no RamWorks installed, a saved state MUST have the bytes of the golden state files.
- **FR-019**: At power-on the banks MUST NOT all have the same contents.

### Key Entities

- **RamWorks**: the size, the bank register, and the installed banks.
- **Auxiliary-slot setting**: the card in the slot and its size, saved with the machine.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: At every size, on both machines, a bank-finding program lists exactly the banks in FR-005's table.
- **SC-002**: The existing //e boot and memory tests have the same results in three runs: the code before this feature, no card, and a 1 MB RamWorks.
- **SC-003**: A 3 MB card's contents are identical after a state is saved and loaded.
- **SC-004**: With the card installed and bank 0 selected, a benchmark runs within 2% of its speed without the card.
- **SC-005**: Recording history with a 3 MB card that a program isn't writing to is at most 5% slower than without the card.
- **SC-007**: After a program writes to every bank of a 3 MB card, rewind works, and the history's memory is within its limit.
- **SC-008**: With the heat map on and a 3 MB card, a benchmark runs within 2% of its speed with the heat map on and no card.
- **SC-006**: Third-party software that supports the RamWorks reports the card's size, once the owner supplies a disk. If none is available, the report states that this wasn't checked.

## Assumptions

- The RamWorks III's bank numbers are used, not the RamWorks basic's. Programs find the banks by testing, so both work on real machines.
- Bank 0 stays in the memory that Casso's //e already has, so the video and every feature that reads the screen can use it as they do now.
- The RGB options and memory expander boards of the real card aren't emulated, beyond the sizes the expanders allow.
- The //c's Z-RAM, in spec 068 on branch `claude/z80-cpm-debugger`, is a different card with the same register.

## Sources

- **RamWorks III & RamWorks basic User's Manual v1.41**, Applied Engineering ([PDF](https://www.applefritter.com/appleii-box/harrowalsh.de/APPLEBOX/APPLE2/Manuals/AERamWorksIIIand%20RamWorks%20basicUsersManualv141.pdf)):
  - Page 43, Table 6-1: the bank numbers for each block of memory chips and each expander.
  - Page 45: the register at $C073, bank 0 for the video, zero at power-on and not after a reset, and the paddle strobe.
  - Page 46: the register can't be read, and the suggested reset handler.
  - Page 47: the bank-finding routine, which tests $00 to $7F and writes to $C076 between a bank's selection and its check.
- **US patent 4,601,018**, the RamWorks circuit ([text](https://patents.google.com/patent/US4601018A/en)): the register is at $C071, $C073, $C075, and $C077, decoded from address lines A0 and A3 and the write signal. Its reset comes from power-on only, and video cycles always access bank 0. The patent's register is four bits wide, for 16 banks.
- **comp.sys.apple2, "Ramworks, Checkmate et al.", February 2014** ([thread](https://groups.google.com/g/comp.sys.apple2/c/8VNPBtnjtA0)): other makers' cards select a bank on a write to any of $C070-$C07F. Applied Engineering's software writes to another address in that range so that it fails on those cards.
- No emulator's source code was read.

## Unknowns



- What a real card returns from a bank that isn't installed. The manual's routine finds the right banks whether such a bank is empty or repeats another one.
- Whether a real RamWorks III ignores bit 7 of the bank number. The manual's routine stops at $7F. Here, $80-$FF aren't installed.  A card that ignores bit 7 would repeat banks $00-$7F there.
- Whether the RamWorks III decodes the same four addresses as the patent's circuit. The thread's author planned to test one, and the thread has no result.
