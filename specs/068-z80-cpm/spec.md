# Feature Specification: Z80 and CP/M

**Feature Branch**: `claude/z80-cpm-debugger`, based on `Debugger`

**Created**: 2026-12-28

**Status**: Draft

**Input**: GitHub issue 65. A Zilog Z80 CPU, the Microsoft SoftCard for the ][, ][+, and //e, and the Applied Engineering Z-RAM Ultra for the //c, so that Casso boots and runs CP/M.

## Clarifications

### Session 2026-12-28

The owner wasn't in the session, so each answer was the recommended one. The owner reviewed them afterward, and the second group below has the decisions.

- Q: How accurate does the Z80 have to be? → A: Every documented and undocumented instruction, every flag bit, and the T-state count of each instruction. Bus activity inside an instruction isn't timed T-state by T-state, because neither card's software can observe it.
- Q: Does the SoftCard have a ROM, as in issue 65? → A: No. The manual's parts list has no ROM, so there is nothing to download.
- Q: Is the Z-RAM Ultra's memory in scope? Issue 65 has it out of scope. → A: Yes. The owner's request is for the whole board, and CP/AM's RAM drive needs the memory.
- Q: Is the Z-RAM Ultra's clock in scope? → A: Yes, as the lowest priority story. It is the only difference between models 1 and 2.
- Q: What does the debugger do while the Z80 runs? → A: Pause, resume, step, and reset work. Z80 registers, disassembly, and breakpoints are a later spec. The owner added a timeline and a log of the two processors on 2026-12-29 (FR-044).
- Q: Which values are used for the Z-RAM Ultra 3's control page and Z80 rate, which aren't in any source found? → A: Slot 7's page and the SoftCard's rate, each as one constant, until a source or a real board settles them.

The owner's decisions:

- Q: May the tests download ZEXDOC and ZEXALL, which are `.com` files? → A: Yes. A CP/M `.com` file isn't executable on 64-bit Windows, so the rule against downloading executables isn't a concern.
- Q: Is the clock in scope? → A: Yes.
- Q: Can a //c have a Z-RAM Ultra and the memory expansion card at once? → A: Only what fits and works in a real //c is allowed. No source has the two boards together, and both go under the keyboard, so a //c has one or the other.
- Q: What is the Z-RAM Ultra 3's Z80 rate? → A: In the owner's view the board has no oscillator, so its Z80 clock comes from the //c's. FR-019 uses the SoftCard's rate.
- Q: Are the proposed labels approved? → A: Yes, as listed in contracts/settings.md.
- Q: Is the Z-RAM II a //c choice too? → A: Yes. The owner's //c has a board of the Z-RAM II family, so its control page and Z80 rate can be measured on real hardware.

### Session 2026-12-30

- Q: Is the Premium SoftCard IIe in scope? → A: Yes. The owner's WordStar and FORTRAN-80 disks have its CP/M, so the owner added the card (User Story 7).
- Q: Which branch is the feature based on? → A: `Debugger`, because Z80 code has to be debuggable. Z80 debugging is now in this spec (User Story 8). `claude/z80-cpm-1d4c01` has the cards on master, without the debugger.
- Q: What is the tip for a second SoftCard? → A: "Only one SoftCard can be installed." The card works in any free slot, so the tip doesn't mention one.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Boot CP/M on a SoftCard (Priority: P1)

A user adds a Microsoft SoftCard to a free slot on the Slots tab of a ][+ or //e and restarts. The CP/M 2.23 disk boots from slot 6 to the `A>` prompt, and `DIR` lists the disk's files.

**Why this priority**: The SoftCard is the card most CP/M disks for the Apple II were written for, and it doesn't need a ROM file.

**Independent Test**: Boot the stock CP/M 2.23 SoftCard disk on a //e and on a ][+ with a SoftCard in slot 4, wait for `A>`, type `DIR`, and compare the list with the disk's directory.

**Acceptance Scenarios**:

1. **Given** a //e with a SoftCard in any slot from 1 to 7 that is free, **When** the CP/M 2.23 disk boots, **Then** `A>` is on the screen.
2. **Given** a ][+ with a language card and a SoftCard, **When** the CP/M 2.23 disk boots, **Then** `A>` is on the screen.
3. **Given** the `A>` prompt, **When** the user types `DIR`, **Then** the files on the disk are listed.
4. **Given** a machine with no SoftCard, **When** the CP/M 2.23 disk boots, **Then** the loader prints its message that it can't find the card, as it does today.
5. **Given** CP/M running, **When** the user presses Ctrl+Reset, **Then** the 6502 has the machine again and the Z80 is stopped.

---

### User Story 2 - Boot CP/AM on a //c with a Z-RAM Ultra (Priority: P1)

A user picks Z-RAM Ultra 3 on the Machine tab of a //c and restarts. The CP/AM 5.1 disk boots from the internal drive to the `A>` prompt.

**Why this priority**: The //c has no slots, so this board is the only way to run CP/M on it. It uses the same Z80.

**Independent Test**: Boot the stock CP/AM 5.1 disk on a //c with a Z-RAM Ultra 3, wait for `A>`, and type `DIR`.

**Acceptance Scenarios**:

1. **Given** a //c with a Z-RAM Ultra 3, **When** the CP/AM 5.1 disk boots, **Then** `A>` is on the screen in 80 columns.
2. **Given** a //c with a Z-RAM Ultra 1 or 2, or with no Z-RAM, **When** the CP/AM 5.1 disk boots, **Then** the loader prints its message that there is no Z80 card.
3. **Given** the CP/AM 5.1 System Master in the boot check, **When** the check runs, **Then** the result is that the disk boots.

---

### User Story 3 - Run CP/M programs (Priority: P2)

At the `A>` prompt the user runs the programs on the disk: `STAT`, `PIP` to copy a file to a second disk, and Microsoft BASIC. Keys, the screen, both drives, and the printer work as they do for 6502 software, because CP/M calls the Apple's 6502 code for them.

**Why this priority**: A prompt alone runs nothing. Programs exercise most of the Z80's instructions and every switch between the two processors.

**Independent Test**: Boot CP/M, copy a file from A: to a formatted disk in B: with `PIP`, and compare the copied file with the original. Start MBASIC, enter a short program, and run it.

**Acceptance Scenarios**:

1. **Given** CP/M at `A>`, **When** the user copies a file to drive B: with `PIP`, **Then** the copy matches the original byte for byte.
2. **Given** CP/M at `A>`, **When** the user starts MBASIC and runs `PRINT 2+2`, **Then** 4 is printed.
3. **Given** a CP/M program that writes to the printer device, **When** a printer card is in slot 1, **Then** Casso's printer receives the text.
4. **Given** a commercial program such as WordStar, dBASE II, or Turbo Pascal, **When** the user starts it, **Then** its first menu or prompt appears.

---

### User Story 4 - More memory on a //c (Priority: P2)

A user picks a Z-RAM Ultra model and a memory size on the Machine tab of a //c. AppleWorks reports a larger desktop once Applied Engineering's expander has patched it, and AE's RAM disk programs find the memory.

**Why this priority**: Every Z-RAM Ultra model has the memory, and CP/AM's RAM drive uses it.

**Independent Test**: Run the bank-finding routine from the Z-RAM Ultra manual on a //c at each size, and compare the banks it finds with the manual's chart.

**Acceptance Scenarios**:

1. **Given** a //c with a Z-RAM Ultra and 512 KB, **When** a program runs the manual's bank-finding routine, **Then** it finds bank 0 and banks 1 to 8.
2. **Given** a byte written to auxiliary memory in bank 5, **When** the program selects bank 3 and then bank 5, **Then** the byte reads back from bank 5 and not from bank 3.
3. **Given** a //c with no Z-RAM Ultra, **When** a program writes the bank register, **Then** auxiliary memory is the //c's 64 KB.
4. **Given** the Machine tab for a //c, **When** the user opens the Z-RAM Ultra list, **Then** the choices are None, the Z-RAM II, and the three Z-RAM Ultra models, and the size list offers the sizes that model can have.

---

### User Story 5 - Clock on a //c (Priority: P3)

A user with a Z-RAM Ultra 2 or 3 runs Applied Engineering's clock driver, and ProDOS stamps saved files with the PC's date and time.

**Why this priority**: The clock is part of the board, but no CP/M feature depends on it.

**Independent Test**: Run the manual's clock-read routine on a //c with a Z-RAM Ultra 2 and compare the seconds and minutes with the test's time source.

**Acceptance Scenarios**:

1. **Given** a //c with a Z-RAM Ultra 2 or 3, **When** a program reads the clock registers with the manual's routine, **Then** it gets the PC's time.
2. **Given** a //c with a Z-RAM Ultra 1, **When** a program reads the same addresses, **Then** it gets what a //c with no board returns.
3. **Given** the clock, **When** a program reads the paddle buttons at the same addresses, **Then** bit 7 is the button's state.

---

### User Story 6 - Z80 correctness (Priority: P1)

A developer runs the Z80 test suite and gets a pass or a list of failing instructions, as with the 6502 suites.

**Why this priority**: Both cards and every CP/M program depend on the Z80. A wrong flag causes a wrong result in a program long after the instruction ran.

**Independent Test**: Run the per-instruction test vectors and the instruction exerciser on the Z80 alone, with no Apple around it.

**Acceptance Scenarios**:

1. **Given** the Z80 and the per-instruction vectors, **When** the suite runs, **Then** registers, flags, memory, and the T-state count match for every vector.
2. **Given** the Z80 and the exerciser for documented flags, **When** it runs to the end, **Then** every group reports OK.
3. **Given** the exerciser for all flags, **When** it runs to the end, **Then** every group reports OK.
4. **Given** a missing vector file, **When** the suite runs, **Then** it fails and doesn't report a pass.

### User Story 7 - Boot CP/M on a Premium SoftCard IIe (Priority: P2)

A user selects the Premium SoftCard IIe for the auxiliary slot of a //e and restarts. A CP/M 2.25 disk for the card boots from slot 6 to the `A>` prompt in 80 columns, and `DIR` lists the disk's files. With any other disk the //e works as it does with an extended 80-column card.

**Why this priority**: Microsoft's WordStar and FORTRAN-80 packages for the //e came with this card's CP/M, and no other card runs it.

**Independent Test**: Boot a CP/M 2.25 disk on a //e with the card, wait for `A>`, type `DIR`, and compare the list with the disk's directory.

**Acceptance Scenarios**:

1. **Given** a //e with the card, **When** a CP/M 2.25 disk boots, **Then** `A>` is on the screen in 80 columns.
2. **Given** that machine at `A>`, **When** the user types `DIR`, **Then** the screen lists the files in the disk's directory.
3. **Given** a //e with the card, **When** a ProDOS or DOS 3.3 disk boots, **Then** auxiliary memory, 80-column text, and double hi-res work as with an extended 80-column card.
4. **Given** a //e with the card and a SoftCard in a slot, **When** a CP/M 2.23 disk boots, **Then** it runs on the SoftCard as it does without the Premium SoftCard.

### User Story 8 - Debug Z80 code (Priority: P2)

A user debugs a CP/M program as they debug a 6502 program. When the machine stops while the Z80 has control, the Disassembly pane has Z80 instructions at the Z80's program counter, and the Registers pane has the Z80's registers. The user sets a breakpoint on a Z80 address, steps, and can tell where one processor passes control to the other.

**Why this priority**: CP/M programs run without it, but nobody can find a fault in one without seeing the code that runs.

**Independent Test**: Boot CP/M with a SoftCard, set a Z80 breakpoint at $0100, start `STAT`, and step into its first instructions with the registers and the disassembly on the screen.

**Acceptance Scenarios**:

1. **Given** a machine stopped while the Z80 has control, **When** the user looks at the Disassembly and Registers panes, **Then** they have the Z80's instructions and registers.
2. **Given** a Z80 breakpoint at $0100, **When** a CP/M program starts, **Then** the machine stops before the program's first instruction. A 6502 instruction at $0100 doesn't stop it.
3. **Given** the Z80 stopped at a `CALL`, **When** the user steps over, **Then** the machine stops at the instruction after it, also when the 6502 ran during the call.
4. **Given** the Z80 stopped at the write that passes control, **When** the user steps, **Then** the machine stops at the 6502's next instruction, and the panes change to the 6502.
5. **Given** history is on, **When** the user steps back from Z80 code, **Then** the registers, memory, and disassembly are those of the moment before.
6. **Given** a Premium SoftCard IIe, where both processors run, **When** the Z80 stops at a breakpoint, **Then** the 6502 stops too, and the user can change the panes to either one.

### Edge Cases

- A program writes to the SoftCard's slot page while the 6502 runs and no Z80 program is loaded: the Z80 starts where it stopped, or at address 0 after a reset, and runs whatever is there. A reset returns control to the 6502.
- The 6502 reads the SoftCard's slot page: the card has no ROM, so the read returns what an empty slot returns, and the Z80 doesn't start.
- An interrupt arrives while the Z80 runs: the Z80 doesn't take it. It stays pending and the 6502 takes it when it runs again.
- The Z80 executes `HALT`: the machine's clock advances, and a reset recovers.
- The Z80 reads or writes an I/O port: reads return $FF and writes do nothing, because neither card has ports.
- The Z80 writes to the Apple's soft switches through its address for $C000: the switch changes exactly as for a 6502 write.
- The Z80 reads $D000-$FFFF with the language card's RAM off: it gets the Apple's ROM.
- Two SoftCards in one machine: the Slots tab offers the card in one slot at a time.
- A program selects a Z-RAM Ultra bank that isn't installed: reads return floating-bus values and writes are lost.
- A reset on a //c with a bank other than 0 selected: the bank register doesn't change, as the manual warns.
- A settings file has a Z-RAM Ultra size that the model can't have: the nearest smaller size is used.
- The debugger is open while the Z80 runs: see FR-034.
- On a Premium SoftCard IIe, the 6502 reads auxiliary memory while the Z80 runs: the read returns the Z80's I register, except in the text page.
- On a Premium SoftCard IIe, the Z80 executes `HALT`: the card has no interrupt line, so the Z80 stays halted until the 6502 resets it through the register. The 6502 runs throughout.
- A //e has a Premium SoftCard IIe and a SoftCard in a slot: both work. Each Z80 follows the rules of the card it is on.

## Requirements *(mandatory)*

### Functional Requirements

#### Z80

- **FR-001**: Casso MUST have a Z80 that executes every documented instruction, including the CB, DD, ED, FD, DDCB, and FDCB groups.
- **FR-002**: The Z80 MUST execute the undocumented instructions that real Z80s execute: the IXH, IXL, IYH, and IYL forms, `SLL`, the DDCB and FDCB forms that also load a register, and the duplicate ED codes.
- **FR-003**: Every flag bit MUST match a real Z80 after every instruction, including the two undocumented bits (3 and 5) and their values after `BIT`, `SCF`, `CCF`, and the block instructions.
- **FR-004**: Each instruction MUST report the T-states a real Z80 takes for it, including the longer counts for taken conditional jumps, calls, and returns, and for repeating block instructions.
- **FR-005**: The Z80 MUST have the R register, both interrupt flip-flops, interrupt modes 0, 1, and 2, the non-maskable interrupt, the one-instruction delay after `EI`, and `HALT`.
- **FR-006**: The Z80 MUST NOT depend on the Apple II. It reads and writes memory and I/O ports through an interface, so that a test or another machine can supply them.
- **FR-007**: The Z80 MUST be written for Casso from Zilog's documentation and published descriptions of the undocumented behavior. It MUST NOT contain code from another emulator.

#### Passing control

- **FR-008**: A write by the 6502 to any address in a Z80 card's control page MUST stop the 6502 after that instruction and start the Z80. A write by the Z80 to the same page MUST stop the Z80 after that instruction and start the 6502 at the instruction after its write.
- **FR-009**: A read of the control page MUST NOT pass control.
- **FR-010**: Exactly one processor MUST execute at a time. The stopped processor's registers MUST NOT change.
- **FR-011**: A reset or power cycle MUST stop the Z80, run the 6502, and reset the Z80 so that it starts at address 0 the first time it runs.
- **FR-012**: The first time the Z80 runs after a reset it MUST start at Z80 address 0. Each later time it MUST continue after the instruction that passed control.
- **FR-013**: While the Z80 runs, maskable and non-maskable interrupts MUST stay pending for the 6502. The Z80 MUST NOT take them, which matches both cards as shipped.

#### The Z80's memory

- **FR-014**: The Z80 MUST access the Apple's memory through the same bus as the 6502, so that RAM, ROM, the language card, auxiliary memory, soft switches, and slot cards respond the same way for both.
- **FR-015**: Z80 addresses MUST be translated to Apple addresses by this table, on both cards:

  | Z80 address | Apple address |
  |---|---|
  | 0000-AFFF | 1000-BFFF |
  | B000-BFFF | D000-DFFF |
  | C000-CFFF | E000-EFFF |
  | D000-DFFF | F000-FFFF |
  | E000-EFFF | C000-CFFF |
  | F000-FFFF | 0000-0FFF |

- **FR-016**: Z80 I/O port reads MUST return $FF, and port writes MUST do nothing.

#### Time

- **FR-017**: While the Z80 runs, the machine's clock MUST advance with it, so that video, the speaker, disk drives, and every other device run at the right rate.
- **FR-018**: On the SoftCard, two Z80 T-states MUST take one Apple cycle, which is the card's 2.041 MHz. A T-state left over after an instruction MUST count toward the next one.
- **FR-019**: On the Z-RAM Ultra 3, the Z80's timing MUST be set in one place in the code. Until the real timing is found, it is the one measured on the owner's Z-RAM II (see Sources and Unknowns).
- **FR-020**: Casso's speed settings MUST apply while the Z80 runs as they do while the 6502 runs.

#### SoftCard

- **FR-021**: The ][, ][+, //e, and enhanced //e MUST offer the SoftCard in every slot that accepts other cards. The card MUST be off by default.
- **FR-022**: The SoftCard's control page MUST be $Cn00-$CnFF for slot n. The card MUST have no ROM, no expansion ROM, and no registers in the slot's $C0n0 range.
- **FR-023**: The SoftCard MUST be modeled as shipped. All four switches are off, so address translation is on and interrupts do not go to the Z80.
- **FR-024**: Casso MUST NOT prompt for or download a ROM for the SoftCard, because the card doesn't have one. This corrects issue 65.

#### Z-RAM Ultra

- **FR-025**: The //c MUST offer these choices: None, Z-RAM II, and Z-RAM Ultra 1, 2, and 3. The Z-RAM II has memory and the Z80. Ultra 1 has memory. Ultra 2 adds the clock. Ultra 3 adds the Z80. The //c Plus MUST NOT offer them.
- **FR-026**: The Z-RAM II and Ultra 2 and 3 MUST offer 256 KB, 512 KB, 768 KB, and 960 KB. Ultra 1 MUST offer 256 KB and 512 KB.
- **FR-027**: The memory MUST be 64 KB banks of auxiliary memory. A write to $C073 MUST select the bank that every auxiliary-memory switch then uses. Bank 0 MUST be the //c's 64 KB, and the other banks MUST be the board's, numbered as the board's manual has them for 256K chips. On a Z-RAM Ultra they are 1 and up, in order. On a Z-RAM II, 256 KB is banks 3, 7, 11, and 15; 512 KB adds 1, 5, 9, and 13; 768 KB adds 2, 6, 10, and 14; and 960 KB adds 4, 8, and 12.
- **FR-028**: The bank register MUST be 0 after a power cycle, MUST NOT change at a reset, and MUST NOT be readable. A write to $C073 MUST also do what it does on a //c without the board.
- **FR-029**: The video MUST always come from bank 0.
- **FR-030**: A reset MUST NOT change the board's memory. A power cycle MUST clear it.
- **FR-031**: On models 2 and 3, the low four bits of a read at $C060-$C06F MUST be the clock register for that address, and the other bits MUST be what the //c returns without the board. A register MUST change on the third write in a row to its address, and a read MUST start that count again. The clock's time MUST be the PC's, from the same time source Casso's other clocks use.
- **FR-032**: The Z80 on the Z-RAM II and on Ultra 3 MUST pass control and translate addresses as the SoftCard does. Each board's control page and Z80 rate MUST be one constant in the code (see Sources and Unknowns). The Z-RAM II's constants MUST be the values measured on the owner's //c, once measured.
- **FR-033**: The Z-RAM Ultra and the //c's memory expansion card MUST be separate settings, and a //c MUST have at most one of them. Selecting a Z-RAM Ultra model MUST set the memory expansion card to none and disable its list. A settings file with both MUST load with the Z-RAM Ultra alone.

#### Premium SoftCard IIe

- **FR-045**: The //e and the enhanced //e MUST offer the Premium SoftCard IIe for the auxiliary slot, in place of the extended 80-column card. It MUST be off by default. No other machine offers it.
- **FR-046**: For a program that doesn't write to $C07E, auxiliary memory, 80-column text, and double hi-res on a //e with the card MUST work as on a //e with an extended 80-column card.
- **FR-047**: A 6502 write to $C07E MUST set the card's control register, and MUST also do what the write does on a //e without the card. A read of $C07E MUST return what a //e without the card returns. In the register:
  - Bit 0 clear MUST reset the Z80, so that it starts at address 0.
  - Bit 2 set MUST invert address bit 15 of every 6502 access to auxiliary memory, other than the text page.
  - Bit 6 set MUST run the Z80.
- **FR-048**: The Z80's 64 KB MUST be the card's memory, at the addresses the 6502 uses for auxiliary memory: $0000-$01FF is the auxiliary zero page and stack, $0200-$BFFF the auxiliary 48 KB, $C000-$CFFF the first $D000 bank of the auxiliary language card, and $D000-$FFFF its second bank and upper 8 KB. The exception is $0400-$07FF. The 6502's auxiliary text page is the card's display memory, and the Z80's $0400-$07FF is separate memory that the 6502 accesses at $8400-$87FF with bit 2 set.
- **FR-049**: The 6502 MUST run while the Z80 runs. While bit 6 is set and the Z80 isn't stopped by FR-050, the Z80 MUST execute 6,000,000 T-states for each second of the machine's clock. The rate MUST be one constant in the code.
- **FR-050**: The Z80 MUST stop after an instruction that loads its I register with a value that has bit 7 set, when bit 7 of I was clear before. It MUST start again at the next write to $C07E with bit 6 set.
- **FR-051**: While bit 6 is set, a 6502 read of auxiliary memory outside the text page MUST return the Z80's I register, and a 6502 write there MUST change nothing. The auxiliary text page MUST read and write as usual.
- **FR-052**: The Z80 MUST NOT access the Apple's main memory, soft switches, or slots, and MUST NOT take an interrupt. Its port reads MUST return $FF, and its port writes MUST do nothing.
- **FR-053**: A power cycle MUST clear the register and reset the Z80. A reset MUST NOT change the register or the Z80, because the auxiliary slot has no reset line.
- **FR-054**: The boot check MUST test a disk that has this card's CP/M on a //e with the card, and MUST NOT report it as not tested.
- **FR-055**: On a //e with the card, a single step in the debugger MUST execute one 6502 instruction, and the Z80 MUST advance by the time that instruction took.
- **FR-056**: Machine tests MUST cover each register bit, the inverted address, the stop at a load of I, reads of I, the separate text memory, the Z80's rate, reset, and power cycle. A scenario test MUST boot a CP/M 2.25 disk to `A>`.

#### Debugger, disk check, and settings

- **FR-034**: While the Z80 runs, pause, resume, single-step, and reset MUST work, and a step MUST execute one Z80 instruction. The debugger's 6502 views MUST contain the stopped 6502's state. 6502 breakpoints MUST NOT fire on Z80 addresses. Z80 registers, disassembly, and breakpoints are FR-057 to FR-068.
- **FR-044**: On a machine with a Z80 card, the debugger MUST have a timeline and a log of the two processors:
  - A band along the history timeline, colored by the processor that ran, with each processor's share of the visible range as a percentage.
  - A log with one line for each switch: the time, how long the turn lasted, the address of the write that caused it, and the reason for a 6502 turn, such as a disk read or screen output, where it can be determined.
  - A click on the band or on a line of the log moves the history to that moment.
- **FR-057**: Casso MUST disassemble every Z80 instruction, documented and undocumented, in Zilog's mnemonics, with its bytes and its length.
- **FR-058**: The debugger MUST have a current processor. It is the one that has control when the machine stops, and the user MUST be able to change it. On a machine with no Z80 card there is no choice to make and no control for it.
- **FR-059**: The Disassembly, Registers, Stack, and Flags views MUST be those of the current processor. The Z80's registers are AF, BC, DE, HL, their alternates, IX, IY, SP, PC, I, R, the interrupt mode, IFF1, and IFF2, and each MUST be editable where the 6502's are.
- **FR-060**: An address in a Z80 view MUST be the Z80's. The memory panes and the console MUST have a memory space for Z80 addresses, translated as the card translates it. On a Premium SoftCard IIe it is the card's 64 KB.
- **FR-061**: A breakpoint MUST be for one processor. A Z80 breakpoint MUST stop the machine before the Z80 executes the instruction at its address, and its condition and actions MUST be able to use the Z80's registers. A saved breakpoint with no processor is the 6502's.
- **FR-062**: A memory breakpoint MUST stop the machine for an access by either processor, and the stop MUST indicate which one it was. One that is set at a Z80 address MUST stop for the same accesses as one at the Apple address that the card translates it to.
- **FR-063**: Step into, step over, step out, and run to cursor MUST work on Z80 code. A step over a `CALL`, an `RST`, or a repeating block instruction MUST stop at the instruction after it. A 6502 turn during a step over or out MUST NOT end it.
- **FR-064**: A step over the instruction that passes control MUST run the other processor's turn and stop when control returns. A step into it MUST stop at the other processor's next instruction.
- **FR-065**: On a Premium SoftCard IIe, a step MUST execute one instruction of the current processor, and the other processor MUST advance by the time it took.
- **FR-066**: The trace MUST have the Z80's instructions with its registers, in the order the two processors ran.
- **FR-067**: Step back, reverse run, and moving the history MUST work through Z80 code.
- **FR-068**: Where a view is only for 6502 programs, such as Applesoft BASIC or C source, it MUST be empty or as it is for a 6502 stop outside such a program. It MUST NOT have values made from Z80 memory.
- **FR-069**: Tests MUST compare the disassembler with the text in the published per-instruction vectors or a table made from Zilog's manual, and MUST cover breakpoints, each kind of step across a control change, trace, and history on each card. With no Z80 card, the debugger's speed MUST be within 2% of its speed before the change.
- **FR-035**: The boot check MUST test a CP/M disk on a machine that has a Z80 card, and MUST report that it boots when the `A>` prompt appears. It MUST NOT report "Z80 card not available" for a disk it can now test.
- **FR-036**: The card choices MUST be saved with the machine's other settings and MUST take effect at the restart that Casso offers for hardware changes.
- **FR-037**: Every new control MUST be reachable and usable from the keyboard.
- **FR-038**: Every new label and message MUST have the owner's approval before it ships. The labels in contracts/settings.md were approved on 2026-12-28.
- **FR-039**: A machine with no Z80 card MUST run every existing test and boot every existing scenario disk with the same result and at the same speed as a build without this feature.

#### Tests

- **FR-040**: The unit suite MUST run a subset of published per-instruction Z80 vectors that covers every opcode, with the full set run by a script on demand, as the 6502's Harte vectors are.
- **FR-041**: A scenario test MUST run the ZEXDOC and ZEXALL exercisers on the Z80 with a stub for the CP/M calls they make. The programs are downloaded for the run and never committed (research.md, R5). A run MUST finish in less than 15 minutes, or be split into runs that do.
- **FR-042**: Machine tests MUST cover passing control in both directions, address translation, reset during Z80 execution, clock advance, bank selection, and the clock registers, with Z80 and 6502 programs built in memory.
- **FR-043**: Scenario tests MUST boot the stock CP/M 2.23 disk on a //e and a ][+ with a SoftCard, and the stock CP/AM 5.1 disk on a //c with a Z-RAM Ultra 3, to the `A>` prompt.

### Key Entities

- **Z80**: Registers, flags, interrupt state, and a T-state count. It accesses memory and ports through an interface.
- **Z80 card**: The control page, which processor has control, the address translation, and the T-state rate. The SoftCard and the Z-RAM Ultra 3 both have one.
- **Z-RAM Ultra**: The model, the memory size, the bank register, the banks, and the clock.
- **Card settings**: For the SoftCard, a slot's card. For the Z-RAM Ultra, a model and a size saved with the //c.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: The CP/M 2.23 disk boots to `A>` on a //e and on a ][+ with a SoftCard, and the CP/AM 5.1 disk boots to `A>` on a //c with a Z-RAM Ultra 3, with no file for the user to supply other than the disk.
- **SC-002**: Every per-instruction vector passes. ZEXDOC and ZEXALL report OK for every group.
- **SC-003**: A file copied between two disks under CP/M matches its original.
- **SC-004**: On each card, the first menu or prompt of at least one of WordStar, dBASE II, and Turbo Pascal appears.
- **SC-005**: At each Z-RAM Ultra size, the manual's bank-finding routine reports the banks in the manual's chart.
- **SC-006**: With no Z80 card, every existing suite passes and the 6502's speed at full throttle is within 2% of the speed measured before the change.
- **SC-008**: A CP/M 2.25 disk for the Premium SoftCard IIe boots to `A>` on a //e with the card, and WordStar's first menu appears.
- **SC-009**: With a Z80 breakpoint at $0100, each program on the stock CP/M 2.23 disk stops at its first instruction, with its disassembly and registers in the panes.
- **SC-007**: Each stock disk boots to `A>` within 30 seconds of emulated time.

## Sources and Unknowns

This is a clean-room implementation. No other emulator's source was read for it, and none is to be read. Issue 65 lists AppleWin as a reference; that line is not followed.

### What came from each source

- **Microsoft SoftCard manual, Software and Hardware Details** (archive.org, `mscard_software_hardware_details`):
  - The address translation table in FR-015, in both its software chapter and its hardware chapter.
  - Control passes on a write to $Cn00-$CnFF, from either processor. Reset turns the card off.
  - The Z80's rate: 2.041 MHz effective, from a clock made of the Apple's 7 MHz signal.
  - The card stops the 6502 with the DMA line, so the 6502 handles every interrupt.
  - Switches S1-1 to S1-4: translation off, DMA daisy chain, NMI to the Z80, and INT to the Z80.
  - The parts list is U1 to U17: a Z-80A, logic, buffers, and a latch. There is no ROM. Issue 65's "CP/M BIOS ROM" and "bank-switched ROM" are wrong, and so is its description of the translation as an XOR of three address bits.
  - CP/M's 6502 call convention: the routine at $3C0, the subroutine address at $3D0, the card's address at $3DE, and the register area at $45-$49. Casso doesn't implement these. They are what the disk's software does with the card.
- **Applied Engineering Z-RAM Ultra User's Manual v1.1** (apple2online.com):
  - Model 1 has memory to 512 KB. Models 2 and 3 have memory to 1 MB and the clock. Only model 3 has the Z80.
  - The bank register at $C073, its reset and power-up behavior, the write-only rule, and the paddle strobe side effect.
  - The bank chart: blocks A to D of 256K chips are banks 1-4, 5-8, 9-12, and 13-15.
  - The clock: an OKI 6242B at $C060-$C06F, the low four bits, and the three-write rule.
  - Nothing about the Z80's control address, memory map, or rate.
- **Applied Engineering CP/AM 5.1 User's Guide** (Apple II Documentation Project): CP/AM 5.1 supports the Z-80 Plus, Z-RAM Ultra 3, Z-RAM II, Z-RAM, and Z-80c with one disk. Its interrupt steps and 6502 call convention are the SoftCard's, with the card's address read from F3DEH.
- **The CP/AM 5.1 disk's loader**, disassembled from the stock disk: it copies a short Z80 program to $1000, which is Z80 address 0, and writes to $Cnxx for n from 7 down to 1 until the Z80 runs it. It has no code specific to the //c boards. This is the evidence that the Z-RAM Ultra 3 passes control and translates addresses as the SoftCard does.
- **The CP/M 2.23 disk's loader**, disassembled from the stock disk: the same search, and the message for a missing card.
- **Applied Engineering Z-RAM II manual** (Apple II Documentation Project):
  - CP/AM's Z80-to-6502 address table for this board. It is the SoftCard's table.
  - The board has memory from 256 KB to 960 KB and a Z80, and no clock.
  - The bank register is at $C073, with the same rules as the Ultra's.
  - The bank chart: block A is banks 3, 7, 11, and 15; B is 1, 5, 9, and 13; C is 2, 6, 10, and 14; D is 4, 8, and 12.
  - A wire from the board clips to pin 2 of the //c's TMG chip. The signal on that pin isn't in the manual. It is probably the clock that the Z80's clock is made from.
- **Applied Engineering Z-RAM Ultra brochure** (Apple II Documentation Project): model 3's processor is a Z-80B.
- **Microsoft Premium SoftCard IIe manual** (scanned in an Applefritter thread, comment 94160):
  - The card goes in the auxiliary slot, and its 64 KB is the //e's auxiliary memory with the usual switches. A jumper selects double hi-res.
  - Both processors run at the same time. The Z80 can't access the Apple's memory or I/O. It fills a block at $0045-$004B, and a 6502 program does the I/O and stops the Z80 meanwhile.
  - The Z80B isn't locked to the Apple's clock, and is three times as fast as the first SoftCard's Z80.
  - There is no interrupt line to the auxiliary slot.
  - Nothing about the register at $C07E or how the Z80 signals the 6502.
- **The 6502 and Z80 code on the owner's WordStar and FORTRAN-80 disks**, disassembled: the values stored at $C07E, the inverted address, the loads of I, the 6502's reads of auxiliary $2000, and the 6502's writes to the auxiliary text page while the Z80 runs. Research item R13 has the details.

### What is unknown

- **Which page is the Z-RAM Ultra 3's control page.** The loader writes to all seven, so any one boots CP/AM. The plan's first step is to decode the board's GAL equations, which the Apple II Documentation Project has as JEDEC files for the Ultra 2. If they don't settle it, the page is slot 7's, the first one the loader writes to.
- **The Z-RAM Ultra 3's Z80 rate.** The part is rated for 6 MHz and AE calls it high speed. The rate on the board isn't in any source found. The manual and brochure don't mention an oscillator for the Z80, so its clock most likely comes from the //c's, as the SoftCard's does from the Apple's. FR-019 uses the timing measured on the owner's Z-RAM II until then, which is within 17% of 2.041 MHz for every instruction. Disk timing doesn't depend on it, because the 6502 does all disk I/O.
- **The Z-RAM II's control page and Z80 rate.** Neither is in its manual. Both were measured on the owner's //c with a short program (tasks T059 and T060): page $C7, and half the T-states in Apple cycles, rounded down for each instruction. A second program (task T065) timed 32 instructions and short sequences, and all of them match that rule.
- **What the Z80's I/O port instructions do on either card.** Neither manual mentions ports. FR-016 is an assumption.
- **What an unpopulated Z-RAM Ultra bank returns.** The manual's routine works whether such a bank is empty or repeats another bank. The edge case above is an assumption.
- **Whether a Z-RAM Ultra and Apple's //c memory expansion card fit in one //c.** The Z-RAM Ultra plugs into the CPU and MMU sockets and lies under the keyboard, where Apple's card also goes. No source has the two together, so FR-033 allows one or the other.
- **The Premium SoftCard IIe's register bits other than 0, 2, and 6, and what a read of $C07E returns.** The disks' code uses values 0, 1, 4, 5, and $41, and doesn't use the result of a read.
- **The Premium SoftCard IIe's Z80 clock.** FR-049's 6 MHz is the Z80B's rating and three times the first SoftCard's rate. Wait states, if any, aren't in a source.
- **Whether a reset changes the Premium SoftCard IIe's register.** FR-053 follows from the auxiliary slot's signals, and no source has it directly.
- **Whether the Premium SoftCard IIe's display memory is separate from the 64 KB when no CP/M runs.** No program can observe the difference, because the Z80 is in reset then.
- **The 6502's one bus cycle after each Z80 opcode fetch** (the SoftCard's "6502 refresh") is not modeled. No software can observe it.

## Assumptions

- The Z-RAM Ultra's memory is auxiliary-memory banking, which is a different mechanism from the memory expansion card in spec 063. That card is addressed through registers. What this feature reuses from 063 is the size setting, its place on the Machine tab, and the reset and power-cycle rules. The bank register is the same one RamWorks uses on the //e (issue 104), so the banking is built for both, and issue 104 then needs only a //e setting.
- Only 256K chips are modeled on the Z-RAM Ultra and the Z-RAM II. The Ultra's manual allows 64K chips and discourages them. The Z-RAM II's manual allows them in blocks B and C.
- CP/M 2.23 on a ][+ needs a language card, which Casso's ][+ has.
- The clock's interrupt output isn't connected. AE's driver polls the clock.
- The Z-80 Plus, Z-80c, the original Z-RAM, and the SoftCard II are out of scope. The loader evidence suggests the Z-80 Plus would work as the SoftCard does.
- Source for Z80 programs is out of scope. Casso's assembler doesn't assemble Z80 code. Their symbols come from a `.SYM` file or are typed.
- CP/M disks come from the stock disk downloads Casso already has, or from the user.
- The per-instruction vectors are the SingleStepTests Z80 set, if its license allows keeping a subset in the repo as a subset of the 6502 set is. ZEXDOC and ZEXALL are GPL, so they are fetched for a run and never committed.
