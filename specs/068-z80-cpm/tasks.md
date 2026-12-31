# Tasks: Z80 and CP/M

**Input**: Design documents from `specs/068-z80-cpm/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/, quickstart.md

**Tests**: Included. The spec requires them (FR-040 to FR-043).

**Rules for every task**: Follow `.github/copilot-instructions.md`. No code, tables, or comments from another emulator (FR-007). Build with `scripts\Build.ps1` and test with `scripts\RunTests.ps1 -Filter <word>`. Commit once per phase. Never open a Casso window without the owner's go-ahead.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies)
- **[Story]**: The task's user story

---

## Phase 1: Setup

- [X] T001 Run `scripts\FetchRoms.ps1 -Fixtures` in this worktree, build with `scripts\Build.ps1`, and record the unit suite's result as the baseline for FR-039
- [X] T002 Add the `CassoCore/Z80/` folder and the new files' entries to `CassoCore/CassoCore.vcxproj` and its filters, and a `Z80` folder to `UnitTest/UnitTest.vcxproj`
- [X] T003 [P] Record the baseline 6502 speed with `ScenarioTests/EmulationPerformanceTests.cpp` for SC-006, in `specs/068-z80-cpm/research.md`

---

## Phase 2: Foundational - the Z80 (User Story 6, P1)

**Goal**: A Z80 that passes the published vectors, tested with no Apple around it. Every other story needs it.

**Independent Test**: `scripts\RunTests.ps1 -Build -Filter Z80` and `scripts\RunHarteTests.ps1 -Cpu z80`.

### Tests first

- [X] T004 [P] [US6] Add `scripts/GenerateZ80Vectors.py`: download the SingleStepTests Z80 JSON, and write one packed file of every opcode with registers (including WZ, Q, IFF1, IFF2, IM, and R), memory, port values, and the T-state count before and after
- [X] T005 [P] [US6] Add `--reduced-out` to it, and commit the reduced set as `UnitTest/HarteVectors/z80/z80.bin`, embedded in the test DLL, with the project's MIT license text beside it
- [X] T006 [US6] Add `UnitTest/Z80/TestZ80Bus.h`, an `IZ80Bus` over a 64 KB array with a list of port values, and `UnitTest/Z80/Z80VectorTests.cpp`, which runs every embedded vector, asserts a nonzero vector count for every opcode of every group first, and fails when a vector file is missing
- [X] T007 [P] [US6] Add `-Cpu z80` to `scripts/RunHarteTests.ps1`, using `CASSO_HARTE_DIR` as the 6502 run does

### Implementation

- [X] T008 [P] [US6] Add `CassoCore/IZ80Bus.h` and `CassoCore/IZ80DebugInfo.h` as in `contracts/z80-bus.md`
- [X] T009 [P] [US6] Add `CassoCore/Z80/Z80Registers.h` with the fields in `data-model.md`
- [X] T010 [P] [US6] Add `CassoCore/Z80/Z80Alu.h` and `.cpp`: 8-bit and 16-bit add, subtract, compare, the logic operations, increments, decrements, rotates, shifts, `DAA`, and the block-instruction flags, each returning the result and F with bits 3 and 5 set as a real Z80 sets them, with `UnitTest/Z80/Z80AluTests.cpp`
- [X] T011 [US6] Add `CassoCore/Z80/CpuZ80.h` and `.cpp`: `ICpu`, `IZ80DebugInfo`, reset ("PC, I, R, IFF1, IFF2, and IM are 0. SP and AF are $FFFF"), the fetch with the R increment, and the unprefixed group decoded by bit fields, with T-states (FR-004)
- [X] T012 [P] [US6] Add the CB group in `CassoCore/Z80/CpuZ80Cb.cpp`, including `SLL` and the WZ effect on `BIT n,(HL)`
- [X] T013 [P] [US6] Add the ED group in `CassoCore/Z80/CpuZ80Ed.cpp`: the block instructions with their repeat T-states, `IN` and `OUT` through `IZ80Bus`, `IM`, `RETN`, `RETI`, `LD A,I`, `LD A,R`, `RRD`, `RLD`, the 16-bit `ADC` and `SBC`, and the duplicate and undefined codes
- [X] T014 [US6] Add the DD, FD, DDCB, and FDCB groups in `CassoCore/Z80/CpuZ80Main.cpp` and `CpuZ80Cb.cpp`, including the IXH, IXL, IYH, and IYL forms, the forms that also load a register, and a prefix followed by another prefix
- [X] T015 [US6] Add interrupts to `CassoCore/Z80/CpuZ80.cpp`: NMI, INT in modes 0, 1, and 2 through `AcknowledgeInterrupt`, the delay after `EI`, `HALT`, and the Q latch, with `UnitTest/Z80/Z80InterruptTests.cpp`
- [X] T016 [US6] Run the reduced vectors and then the full set, fix every failure, and write the full run's result in `specs/068-z80-cpm/research.md`
- [X] T017 [US6] Stub `Z80Alu`'s add to return a constant, confirm `Z80VectorTests` fails, and restore it (the mutation check in copilot-instructions.md)

### Exercisers (research R5)

- [X] T018 [US6] Add `scripts/RunZ80Exercisers.ps1`, which downloads ZEXDOC and ZEXALL to a temporary folder, checks their hashes, runs the tests, and deletes them
- [X] T019 [US6] Add `ScenarioTests/Z80ExerciserTests.cpp`: load the program at 0100H, stub BDOS calls 2 and 9 at 0005H, run each group on a separate Z80, on several threads, and fail on any group that prints an error or when the program is missing from the script's folder

**Checkpoint**: The Z80 passes its vectors. Commit.

---

## Phase 3: User Story 1 - Boot CP/M on a SoftCard (P1)

**Goal**: The stock CP/M 2.23 disk boots to `A>` on a //e and a ][+.

**Independent Test**: `scripts\RunTests.ps1 -Build -Filter Z80Card`, then `-Scenario -Filter CpmBoot`.

### Tests first

- [X] T020 [P] [US1] Add `UnitTest/EmuTests/Z80AddressMapTests.cpp`: every row of the FR-015 table, both ends of each range, and that the map is one-to-one over 64 KB
- [X] T021 [US1] Add `UnitTest/EmuTests/Z80CardTests.cpp` to `MachineTests/MachineTests.vcxproj`: a 6502 write to $C400 starts a Z80 program placed at $1000; the Z80's write to E400H returns to the 6502 at the next instruction; a read of $C400 doesn't switch; the Z80 starts at 0 after reset and continues otherwise; a reset during Z80 execution returns to the 6502; machine cycles advance by half the T-states; a pending IRQ is taken by the 6502 after the switch back; `IN` returns $FF; a Z80 write to E010H clears the keyboard strobe; `HALT` advances the machine's clock until a reset; a read of the card's $C0n0 range and of $C800 returns what an empty slot returns (FR-022)

### Implementation

- [X] T022 [P] [US1] Add `CassoEmuCore/Machines/Apple2/Common/Z80AddressMap.h`
- [X] T023 [P] [US1] Add `CassoEmuCore/Core/ICoprocessor.h` as in `contracts/z80-bus.md`
- [X] T024 [US1] Add `CassoEmuCore/Machines/Apple2/Common/Z80Card.h` and `.cpp`: a `MemoryDevice` on the control page, `IZ80Bus` over `MemoryBus` through `Z80AddressMap`, `ICoprocessor` with "tStatesPerCycle: 2" and the remainder, floating-bus reads, and soft reset and power cycle that stop and reset the Z80
- [X] T025 [US1] Call the coprocessor from `MachineHost::StepOne` in `CassoEmuCore/Shell/MachineHost.cpp` and `.h`, and check that `RunCycles` terminates when a step returns 0 cycles, with a machine test that a slice of N cycles at each speed setting advances the clock by N while the Z80 runs (FR-020)
- [X] T026 [US1] Add `kpszSoftCardDevice = "softcard"` to `CassoEmuCore/Core/MachineConfig.h`, register `Z80Card::Create` in `CassoEmuCore/Core/ComponentRegistry.cpp`, and wire the card to the host in `CassoEmuCore/Shell/MachineBuilder.cpp`, with no entry in `Resources/AssetCatalog.json` (FR-024)
- [X] T027 [US1] Add the SoftCard to the add-on cards in `CassoEmuCore/Ui/Settings/SlotCards.cpp`, in one slot at a time, with the approved label from `contracts/settings.md`, and extend `UnitTest/UiTests/SlotCardsTests.cpp`
- [X] T028 [US1] Add `ScenarioTests/CpmBootTests.cpp`: boot the stock CP/M 2.23 disk on a //e and on a ][+ with a SoftCard in slot 4 until the text screen has `A>`, within 30 seconds of emulated time (SC-007), type `DIR`, and check a file from the disk's directory; fail when the disk can't be fetched
- [X] T029 [US1] Add a test to `ScenarioTests/CpmBootTests.cpp` that the same disk on a //e with no SoftCard ends at the loader's message

**Checkpoint**: CP/M boots on a SoftCard. Commit.

---

## Phase 4: User Story 2 - Boot CP/AM on a //c with a Z-RAM Ultra (P1)

**Goal**: The stock CP/AM 5.1 disk boots to `A>` on a //c with a Z-RAM Ultra 3.

**Independent Test**: `scripts\RunTests.ps1 -Build -Scenario -Filter CpmBoot`.

- [X] T030 [US2] Decode the Z-RAM Ultra 2 GAL fuse maps from the Apple II Documentation Project (research R9) and write the equations and the control page they imply, or that they don't settle it, in `specs/068-z80-cpm/research.md`
- [X] T031 [US2] Read how a write to $C100-$CFFF is dispatched on a //c (`Apple2cRomBank`, `CxxxRomRouter`, `MemoryBus::WriteByte`) and write the chosen way to deliver control-page writes to a `Z80Card` in `specs/068-z80-cpm/research.md` (research R7)
- [X] T032 [US2] Add `zramModel` and `zramKB` to `CassoEmuCore/Core/MachineConfig.h` and `.cpp` with the validation in `data-model.md` ("a size the model can't have becomes the nearest smaller size, or 256"), and to `CassoEmuCore/Ui/Settings/SettingsJson.cpp`, with tests in `UnitTest/EmuTests/MachineConfigTests.cpp`
- [X] T033 [US2] Add `CassoEmuCore/Machines/Apple2/Apple2c/ZRam.h` and `.cpp` with the model and, for the Z-RAM II and Ultra 3, a `Z80Card` on that board's control page constant with its T-state rate constant (FR-019, FR-032), built by `CassoEmuCore/Shell/MachineBuilder.cpp` for a //c only
- [X] T034 [US2] Add machine tests to `UnitTest/EmuTests/ZRamTests.cpp` (in `MachineTests.vcxproj`): on a //c with a Z-RAM II or an Ultra 3 a write to the control page starts the Z80 and the firmware ROM reads the same at that page; with Ultra 1, Ultra 2, or none the write does nothing
- [X] T035 [US2] Add to `ScenarioTests/CpmBootTests.cpp`: the stock CP/AM 5.1 disk on a //c with a Z-RAM Ultra 3, and on one with a Z-RAM II, boots to `A>` in 80 columns within 30 seconds of emulated time, and on a //c with Ultra 2 ends at the loader's message
- [X] T059 [US2] Write a 6502 program for the owner's real //c and Z-RAM II. The program puts a short Z80 program at $1000, writes to one $Cn page at a time from 7 down to 1 and prints the page that starts the Z80, then times two Z80 loops of known T-states, one with mostly memory accesses and one with mostly internal T-states, and prints both. Put it on a disk image and send the owner the steps
- [X] T060 [US2] Set the Z-RAM II's control page and T-state rate constants in `CassoEmuCore/Machines/Apple2/Apple2c/ZRam.h` from the owner's results, write the results in `specs/068-z80-cpm/research.md`, and check that the same program on the emulated //c prints the same page and a count within 2%
- [X] T065 [US2] Run `Apple2/Demos/zram-timing.dsk` on the owner's //c, compare each instruction's cycles with the rule in `Z80Card::Step`, change the rule where they differ, and compare against the real board's counts in the scenario test in `ScenarioTests/CpmBootTests.cpp`

**Checkpoint**: CP/AM boots on a //c. Commit.

---

## Phase 5: User Story 3 - Run CP/M programs (P2)

**Goal**: Programs on the stock disks run, with disk writes and the printer.

**Independent Test**: `scripts\RunTests.ps1 -Build -Scenario -Filter CpmProgram`.

- [X] T036 [US3] Add `ScenarioTests/CpmProgramTests.cpp`: on each card, copy a file from A: to a blank CP/M disk in B: with `PIP`, and compare the copy with the original through `CpmVolume`
- [X] T037 [US3] Add to `ScenarioTests/CpmProgramTests.cpp`: start MBASIC from the CP/M 2.23 disk, run `PRINT 2+2`, and check the screen
- [X] T038 [US3] Add to `ScenarioTests/CpmProgramTests.cpp`: `PIP LST:=` a text file with a printer card in slot 1 and check the text Casso's printer received
- [X] T039 [US3] With a disk the owner supplies, start WordStar, dBASE II, or Turbo Pascal on each card and write the result in `specs/068-z80-cpm/research.md` (SC-004)
- [X] T040 [US3] Fix what T036 to T039 find, each with a Z80 or card test that fails without the fix

**Checkpoint**: Commit.

---

## Phase 6: User Story 4 - More memory on a //c (P2)

**Goal**: The Z-RAM Ultra's banks, selected at $C073.

**Independent Test**: `scripts\RunTests.ps1 -Build -Filter ZRam`.

- [X] T041 [US4] Check whether `MemoryBus` accepts a null page that sends an access to the device list, choose how an unpopulated bank is mapped, and write it in `specs/068-z80-cpm/research.md` (research R8)
- [X] T042 [US4] Add to `UnitTest/EmuTests/ZRamTests.cpp`: the manual's bank-finding routine as a 6502 program at each size reports the manual's banks, for the Ultra and for the Z-RAM II (FR-027); a byte written in bank 5 isn't in bank 3; the register is 0 after a power cycle and the same after a reset; the 80-column and double hi-res screens come from bank 0 with another bank selected; memory survives a reset and not a power cycle; an unpopulated bank drops writes; a //c with no board ignores the write; a //c configuration with the board and the memory expansion card of spec 063 is built with the board alone (FR-033)
- [X] T043 [US4] Add the bank set and `SelectAuxBank` to `CassoEmuCore/Machines/Apple2/Apple2e/Apple2eMmu.h` and `.cpp`, with a separate accessor for the video's bank 0, and no change in behavior with one bank
- [X] T044 [US4] Handle the $C073 write in `CassoEmuCore/Machines/Apple2/Apple2c/ZRam.cpp`, keeping the paddle strobe, and size the bank set from `zramKB` ("256 or 512 for Ultra 1. 256, 512, 768, or 960 for the others") and the bank numbers of FR-027 for each board
- [X] T045 [US4] Add the model and size lists to the //c's Machine tab in `CassoEmuCore/Ui/Settings/HardwarePage.cpp` and `SettingsPanelState`, with the size list hidden and out of the tab order when no model is selected, neither list on a //c Plus (FR-025), the memory expansion card's list set to none and disabled while a model is selected (FR-033), the approved labels from `contracts/settings.md`, and tests in `UnitTest/UiTests/HardwarePageTests.cpp` and `SettingsPanelStateTests.cpp`
- [X] T046 [US4] Add to `ScenarioTests/CpmProgramTests.cpp`: under CP/AM on a //c with model 3 and 512 KB, run the RAM drive program (`MEGDRIVE` on the CP/AM 5.1 disk) and copy a file to the RAM drive and back

**Checkpoint**: Commit.

---

## Phase 7: User Story 5 - Clock on a //c (P3)

**Goal**: The OKI 6242B on models 2 and 3.

**Independent Test**: `scripts\RunTests.ps1 -Build -Filter Oki6242`.

- [X] T047 [P] [US5] Add `UnitTest/EmuTests/Oki6242Tests.cpp`: each time register for a fixed time from a fake time source, 12-hour and 24-hour modes, the third-write rule, and a read that restarts the count
- [X] T048 [US5] Add `CassoEmuCore/Devices/Oki6242.h` and `.cpp` with the registers in `contracts/hardware.md`, on the time-source interface the ThunderClock uses
- [X] T049 [US5] Merge the clock's nibble into $C060-$C06F reads and pass writes to it in `CassoEmuCore/Machines/Apple2/Apple2c/ZRam.cpp`, for models 2 and 3
- [X] T050 [US5] Add to `UnitTest/EmuTests/ZRamTests.cpp`: the manual's `HOLD_CLOCK` and `READ_TIME` routines as a 6502 program return the fake time on model 2; bit 7 of $C061 is the button with the clock present; model 1 reads as a //c with no board

**Checkpoint**: Commit.

---

## Phase 8: Debugger, boot check, and polish

- [X] T051 Add a machine test in `UnitTest/EmuTests/Z80CardTests.cpp` that a single step through `MachineHost::StepOne` during Z80 execution executes one Z80 instruction, and that the 6502's registers don't change (FR-034). Breakpoints are T061
- [X] T052 Remove the CP/M system case from `UnemulatedHardware::Find` in `CassoEmuCore/DiskCheck/UnemulatedHardware.cpp`, build the boot check's machine with a Z80 card for a disk `IsCpmSystem` accepts, and report booted for a CP/M prompt in `CassoEmuCore/DiskCheck/BootProbe.cpp`, with tests in `UnitTest/DiskCheck/`
- [X] T053 Update the CP/M rows of `ScenarioTests/BootInventory.tsv` to their new results
- [X] T054 Run the 6502 speed measurement from T003 again and compare (SC-006)
- [x] T055 Tab through the Slots tab and the //c's Machine tab with each model selected, with the owner's go-ahead for the window, and fix any control that Tab skips (FR-037)
- [X] T056 Send the owner any label or message that isn't in `contracts/settings.md` for approval, and apply the approved text (FR-038)
- [X] T057 Run `scripts\CheckStyle.ps1 -Mode Tree`, the unit, scenario, and AddressSanitizer suites with `scripts\RunJob.ps1`, and the 6502 Harte and Dormann suites, and compare with the T001 baseline (FR-039)
- [X] T058 Update `CHANGELOG.md` and `README.md` last
- [ ] T064 With the owner's go-ahead, comment on issue 65 with the corrections in the spec

---

## Phase 9: On `Debugger`

- [X] T061 Replay the feature onto `Debugger`, following R10 of `specs/068-z80-cpm/research.md`: the coprocessor branch in each of `MachineRunner`'s steps, no breakpoint checks while the Z80 runs, and the coprocessor's bus cycles in `MemoryBus`. Add a test that a 6502 breakpoint at an address the Z80 executes doesn't stop the machine (FR-034)
- [X] T062 Add `SaveState` and `LoadState` to the Z80, `Z80Card`, `ZRam`, `PremiumSoftCard`, and `Oki6242`, and tests in `UnitTest/EmuTests/Z80StateTests.cpp` that a loaded machine runs on as the saved one does, and that a seek back has the same state
- [ ] T066 Add an event for each processor switch in `Z80Card::Write` to the event feed and the debugger's event log, with the turn's length, the address of the write, and the reason for a 6502 turn, and a test that boots CP/M and checks the events (FR-044)
- [ ] T067 Add the processor band and percentages to the history timeline, and moving the history from a click on the band or a log line, with keyboard access. Send the owner the labels for approval (FR-037, FR-038, FR-044)
- [ ] T063 Run T054 and T057 again

---

## Phase 10: User Story 7 - Premium SoftCard IIe (P2)

**Goal**: CP/M 2.25 boots on a //e with the card.

**Independent Test**: `scripts\RunTests.ps1 -Build -Filter PremiumSoftCard`, and the on-demand boot of the owner's WordStar disk.

- [X] T068 [US7] Add `CassoEmuCore/Core/IParallelProcessor.h` with `Advance (uint32_t machineCycles)`, `MachineRefs::parallelProcessor`, and the call in `MachineHost::StepOne` after `AddCycles`
- [X] T069 [US7] Add to `Apple2eMmu` the inverted auxiliary address, the page that auxiliary reads return while the Z80 runs, and the auxiliary language card's memory at $C000 of the auxiliary buffer, with tests in `UnitTest/EmuTests/` that an MMU with none of them set maps every page as an MMU for an extended 80-column card does
- [X] T070 [US7] Add `CassoEmuCore/Machines/Apple2/Apple2e/PremiumSoftCard.h` and `.cpp` with the register in `contracts/hardware.md`, the Z80's memory, the stop at a load of I, and the rate
- [X] T071 [US7] Add `UnitTest/EmuTests/PremiumSoftCardTests.cpp` to `MachineTests.vcxproj`: each register bit, the inverted address, a Z80 program that loads I and the 6502's read of it, the separate text memory, the T-states in a second of machine time, reset, and power cycle (FR-056)
- [X] T072 [US7] Add machine key `auxCard` to `MachineConfig`, build the card in `MachineBuilder` for the //e and the enhanced //e, and set the bus's I/O observer in `MachineHost`
- [X] T073 [US7] Boot a disk that `UnemulatedHardware::IsPremiumSoftCardDisk` accepts on an enhanced //e with the card in `BootCheck`, remove `BootProbe::kpszNoPremiumSoftCard`, make `ThumbnailRecord::kVersion` 4, and update the tests in `UnitTest/DiskCheck/`
- [X] T074 [US7] Add an on-demand test to `ScenarioTests/CpmBootTests.cpp` that boots the owner's WordStar disk to `A>`, lists its directory, and starts WordStar
- [X] T075 [US7] Add the auxiliary slot row to the //e's Slots tab in `SlotsPage`, `SettingsPanelState`, and `SettingsJson`, with tests in `UnitTest/UiTests/`, and send the owner the labels for approval (FR-037, FR-038)
- [X] T076 [US7] Update `CHANGELOG.md` and `README.md`

**Checkpoint**: Commit.

---

## Phase 11: User Story 8 - Debug Z80 code (P2)

**Goal**: Registers, disassembly, breakpoints, steps, trace, and history for Z80 code.

**Independent Test**: The one in the spec's User Story 8.

- [X] T077 [US8] Write the design in `plan.md`: how `IDebugTarget` provides the current processor, what `DebugHook` is called with for a Z80 instruction, how a breakpoint and a trace record identify their processor, and which panes and console commands change. The owner approves it before T078. Written 2026-12-30 as "Z80 debugging" in `plan.md`; approved the same day
- [X] T078 [P] [US8] Add the Z80 disassembler to `CassoCore/Z80/`, with tests in `UnitTest/Z80/` over every opcode (FR-057, FR-069)
- [X] T079 [US8] Add the current processor and the Z80's registers and memory space to the debug target and the console, with tests in `UnitTest/Debugger/` (FR-058 to FR-060)
- [X] T080 [US8] Add the processor to breakpoints and to the stop hook in `MachineRunner`, and to memory breakpoints' stops, with tests on each card (FR-061, FR-062)
- [X] T081 [US8] Add the steps for Z80 code, with tests across a control change and on a Premium SoftCard IIe (FR-063 to FR-065)
- [X] T082 [US8] Add Z80 instructions to the trace and its lookahead, with a test that the order is the one the processors ran in, and add the Trace pane's processor list with keyboard access and tests of the filter (FR-066)
- [X] T083 [US8] Add tests for step back, reverse run, and moving the history through Z80 code, and fix what fails (FR-067)
- [X] T084 [US8] Change the Disassembly, Registers, Stack, and Flags panes to the current processor, add the control that changes it, with keyboard access, and send the owner the labels for approval (FR-037, FR-038, FR-058, FR-059, FR-068)
- [X] T085 [US8] Add diagnostics panels for the Z80 cards and the Z-RAM's bank register and clock
- [X] T088 [US8] Add the Z80's symbol table with the CP/M names and the `.SYM` reader, after checking the format against a file from each tool, with tests in `UnitTest/Debugger/`
- [X] T089 [US8] Add `Z80CallStackRecorder` and the Z80's frames to the Call Stack pane and to the history's rebuild, with tests
- [X] T090 [US8] Add `ShadowZ80`, the Z80's instruction effects, and its operand tips, with tests
- [X] T091 [US8] Add Z80 opcode breakpoints to `BreakpointTable`, the console, and the Breakpoint dialog, with tests
- [X] T092 [US8] Count the Z80's fetches in the heat map and add the `Z80` bank to it, with tests on each card
- [X] T086 [US8] Measure the debugger's speed with no Z80 card before and after (FR-069). Measured 2026-12-31 against `5e766946c` with Release builds, a program of loads, stores, and calls, and seven function paddings of each build, because one build's code layout alone moves a result by up to 14%. The median change is +3.4% with a breakpoint, +2.2% with history on, +1.5% with the trace on, and -0.9% with the heat map on. With no debugger it is +0.7%
- [X] T087 [US8] Update the debugger reference, `CHANGELOG.md`, and `README.md`

**Checkpoint**: Commit after each task that changes code.

---

## Dependencies

- Phase 2 blocks every later phase.
- Phase 3 (US1) blocks Phase 4 (US2), which reuses `Z80Card` and the `MachineHost` change.
- Phase 5 (US3) needs Phases 3 and 4.
- Phase 6 (US4) needs T032 and T033 from Phase 4. T046 needs all of Phase 4.
- Phase 7 (US5) needs T033.
- Phase 8 needs Phases 3 and 4. T055 and T056 need Phases 6 and 7.
- Phase 9 needs the branch to be based on `Debugger`. The feature then can't go to master before `Debugger` does.
- Phase 11 needs T061 and T062. T078 needs neither. T067 and T084 both change the debugger window, so one follows the other.
- Phase 10 needs Phase 2. T062 and T066 in Phase 9 include the Premium SoftCard IIe once Phase 10 is done.

## Parallel opportunities

- T004, T005, T007, T008, T009, and T010 touch different files.
- T012 and T013 are separate files once T011 has the class.
- T020, T022, and T023 are separate files.
- Phases 6 and 7 touch different parts of `ZRam` and can be done in either order.

## Order of delivery

Phase 2 first, to its checkpoint, because a Z80 that passes its vectors is what makes the card work short. Then the SoftCard, then the Z-RAM Ultra's Z80, then programs, memory, and the clock. The cards are done on master in `claude/z80-cpm-1d4c01`. The debugger work is on `claude/z80-cpm-debugger`, which has the same commits on `Debugger`.
