# Tasks: Apple /// Machine

**Input**: Design documents in `specs/050-apple3/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/, quickstart.md

**Tests**: Required by FR-068 to FR-070. Each test task is written before the
code it covers and is confirmed to fail without that code.

**Rules for every task**: follow `.github/copilot-instructions.md`. Write
device code only from rows of `contracts/hardware-map.md` whose **Checked**
column is filled. Build and run the touched tests per task; the full gate
runs once, in the last phase. New UI strings come from
`contracts/ui-strings.md` and ship only after the owner approves them.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel (different files, no dependency on an
  unfinished task)
- **[Story]**: the user story in spec.md the task is part of

## Phase 1: Setup

- [x] T001 Collect the Apple documents listed in research.md R1 into `%USERPROFILE%\Downloads\Casso\apple3\docs` and list each file with its source URL in `specs/050-apple3/research.md` under R1
- [x] T002 (the refresh states moved to T018a; `ENSEL` and `ENSIO` are accepted and ignored) Check every row of `specs/050-apple3/contracts/hardware-map.md` against the documents: fill **Checked** with document and page, correct rows the documents contradict, settle rows the documents do not cover by consulting an existing emulator under the limits in research.md R1, and add the rows marked as missing (every VIA port line, drive select, character set loading, smooth scroll, color encoding, timing)
- [x] T003 Update `specs/050-apple3/spec.md`, `data-model.md` and `research.md` wherever T002 changed a fact a requirement or decision depended on, and list the changes for the owner
- [x] T004 [P] Add `Apple3.rom` (each accepted revision with size and CRC) to the ROM catalog and to `scripts/FetchRoms.ps1 -Fixtures`
- [x] T005 [P] Add the Business BASIC, System Utilities, Confidence Test and Apple II Emulation disks to `scripts/FetchStockDisks.ps1` and to `.gitignore`'s existing fetched-disk entries under `Disks/Apple/`
- [x] T006 [P] Create `CassoEmuCore/Machines/Apple3/`, `UnitTest/Apple3Tests/` and their entries in `CassoEmuCore/CassoEmuCore.vcxproj` and `UnitTest/UnitTest.vcxproj` (neither project has a filters file)
- [x] T007 Merge `035-debugger` into `050-Apple-III` when its merge of master is announced, fix stale call sites the compiler reports, and run `scripts/CheckStyle.ps1 -Mode Tree`

---

## Phase 2: Foundational

**Blocks every user story.** Memory, the CPU hook, time, the VIAs, the
machine definition and the debugger's address type.

### Tests

- [x] T008 [P] Write mapping tests for every environment register value, each bank and each zero page value, including the alternate stack and write protection, in `UnitTest/Apple3Tests/Apple3MmuTests.cpp`
- [x] T009 [P] Write extended addressing tests, each for the `(zp),Y` and the `(zp,X)` form (extension byte off, `$80-$8E`, `$8F`, bank pair boundary, absent bank, zero page outside `$18-$1F`, a pointer at `$0000-$00FF` going to the current zero page) in `UnitTest/Apple3Tests/Apple3ExtendedAddressingTests.cpp`
- [x] T010 [P] Write VIA wiring tests (register writes change the mapping; input lines set interrupt flags) in `UnitTest/Apple3Tests/Apple3SystemViasTests.cpp`
- [x] T010a [P] Write slot tests with every slot empty (`$C090-$C0CF` and `$C100-$C4FF` read the floating bus value the Apple II machines use; `$C020` deselects the `$C800` space; slot interrupt requests appear at E VIA port A bits 4 and 5, `$C064` and `$C065` bit 7 and D VIA CA1) in `UnitTest/Apple3Tests/Apple3SlotsTests.cpp`
- [x] T011 [P] Write tick tests (cycle cost at 2 MHz, at 1 MHz and while slowed by each term of the 1 MHz rule; device time across a speed switch inside a frame; 130 ticks per line) in `UnitTest/Apple3Tests/Apple3TimeBaseTests.cpp`
- [x] T012 [P] Write `DebugAddress` tests (equality, conversion from `Word`, text form parse and print per `contracts/debugger-addresses.md`, error cases) in `UnitTest/DebuggerTests/DebugAddressTests.cpp`
- [x] T013 [P] Write machine definition tests (both machines load; `characterRom`, bad `memory`, bad `externalDrives` and unsupported slot devices fail with the listed messages) in `UnitTest/Apple3Tests/Apple3MachineConfigTests.cpp`

### Implementation

- [x] T014 Add an `isExtendedIndirect` flag to `CassoCore/Microcode.h` and, in `CassoCore/Cpu.cpp`, a call to the virtual `ResolveExtendedIndirect` for a flagged instruction once its pointer is read and to `EndExtendedAccess` once it completes; implement `Cpu6502Apple3` (derived from `MemoryBusCpu`; every `(zp,X)` and `(zp),Y` entry flagged) in `CassoEmuCore/Machines/Apple3/Cpu6502Apple3.h` and `.cpp`, created by the Apple /// builder since its constructor takes the memory map. With a flag, the addressing modes the disassembler, assembler and debugger switch on are untouched
- [x] T015 Run Dormann and full-depth Harte against `Cpu6502Apple3` with extended addressing inactive and against the existing cores (`scripts/RunDormannTest.ps1`, `scripts/RunHarteTests.ps1 -SkipGenerate`), and the per-instruction timing comparison from `docs/testing.md` for the existing cores before and after T014; store the results in `specs/050-apple3/research.md` under R4.
- [x] T016 Implement `Apple3Mmu` (RAM for 128K and 256K, the three registers, page table mapping through `MemoryBus::SetReadPage` and `SetWritePage`, ROM, I/O, write protection, zero page and stack pages, `IMachineState`) in `CassoEmuCore/Machines/Apple3/Apple3Mmu.h` and `.cpp`
- [x] T017 Implement extended access resolution in `Apple3Mmu` (extension byte lookup, the one-page remap from the bank pair for the rest of the instruction, the `$8F` case with the RAM under the VIAs, the restore, and the resolved `DebugAddress`) in `CassoEmuCore/Machines/Apple3/Apple3Mmu.cpp`
- [x] T018 Implement the tick time base (cycle cost by environment bit 7 and the 1 MHz rule of `contracts/hardware-map.md`; the beam position in states and lines; device clocks derived from ticks) in `CassoEmuCore/Machines/Apple3/Apple3TimeBase.h` and `.cpp`, wired through `ICycleSink`. Each instruction is charged by its fetch region, with the VIA, 6551 and clock chip accesses at 1 MHz (Apple3System::OnInstruction)
- [x] T018a Calibrate the refresh states: spread them evenly through each line and choose their count so a loop of RAM accesses averages 1.8 MHz with the screen off and 1.4 MHz with it on, each within 0.05 MHz (SC-005); add the check to `UnitTest/Apple3Tests/Apple3TimeBaseTests.cpp`, and write the count and the measured averages in the open row of `specs/050-apple3/contracts/hardware-map.md`
- [x] T019 Implement `Apple3SystemVias` (two `Via6522` at `$FFD0-$FFEF`, output change detection, calls into `Apple3Mmu`, input line setters, interrupt wiring) in `CassoEmuCore/Machines/Apple3/Apple3SystemVias.h` and `.cpp`
- [x] T019a Implement `Apple3Slots` with four empty slots (slot I/O and memory spaces, the `$C800` space selection and its deselect at `$C020`, each slot's interrupt and NMI request wired to the VIAs and the switch register, `IMachineState`) in `CassoEmuCore/Machines/Apple3/Apple3Slots.h` and `.cpp`
- [x] T020 Add `GetBuiltInDriveCount` and `HasBankedMemory` to `CassoEmuCore/Machines/IMachine.h` with Apple ][ defaults, and implement `Apple3` in `CassoEmuCore/Machines/Apple3/Apple3.h`
- [x] T021 Register `Apple3` in `CassoEmuCore/Machines/MachineDefinitions.cpp` and add `Resources/Machines/Apple3/Apple3.json` per `contracts/machine-config.md`, with the new keys parsed and validated in `CassoEmuCore/Core/MachineConfig.h` and its loader, and the version step in `CassoEmuCore/Core/MachineConfigUpgrade.cpp`
- [x] T022 Factor an `Apple3MachineBuilder` class out of the build path (`CassoEmuCore/Shell/Apple3MachineBuilder.h` and `.cpp`), called from `CassoEmuCore/Shell/MachineBuilder.cpp` for the Apple /// family: create the MMU, VIAs, `Cpu6502Apple3` and the bus wiring
- [x] T023 Implement `DebugAddress` (address, space, bank; implicit conversion from `Word`; parse and print) in `CassoEmuCore/Debugger/DebugAddress.h` and `.cpp`
- [x] T024 Add the `DebugAddress` forms of `TryPeek`, `TryPoke`, `TryPatch` and `GetRegion`, and the current-view resolver, to `CassoEmuCore/Debugger/IDebugTarget.h`, with Apple II implementations in `CassoEmuCore/Debugger/MachineDebugTarget.cpp` and `DebugMemoryView.cpp` that accept the current view only

**Checkpoint**: an Apple /// machine builds headless, maps memory and
resets into the ROM. The Apple II debugger tests pass with their
expectations as they were.

---

## Phase 3: User Story 1 - Boot SOS and run Business BASIC (Priority: P1)

**Goal**: a Business BASIC disk boots to its prompt and runs a typed program.

**Independent Test**: boot headless, type `10 PRINT 6*7` and `RUN`, compare
the screen text.

### Tests

- [x] T025 [P] [US1] Write character set tests (loading through the documented mechanism changes glyphs; nothing else does; power-on contents) in `UnitTest/Apple3Tests/Apple3CharacterSetTests.cpp`
- [x] T026 [P] [US1] Write text mode decoding tests for 40-column, 40-column color and 80-column: normal, inverse, and flashing in the 40-column black and white mode, in `UnitTest/Apple3Tests/Apple3TextModeTests.cpp`
- [x] T027 [P] [US1] Write keyboard tests (code and flags for every key of the Apple /// layout, strobe, repeat, interrupt) in `UnitTest/Apple3Tests/Apple3KeyboardTests.cpp`
- [x] T028 [P] [US1] Write disk controller tests for the built-in drive (select, motor, read latch, write) in `UnitTest/Apple3Tests/Apple3DiskControllerTests.cpp`
- [x] T029 [US1] Write scenario tests (no-disk screen with an empty drive; Business BASIC prompt on 128K and 256K; `PRINT 6*7` prints 42; a missing disk or ROM fails the test) in `ScenarioTests/Apple3SosTests.cpp`

### Implementation

- [x] T030 [P] [US1] Implement `Apple3CharacterSet` and its loader behind a glyph source interface in `CassoEmuCore/Machines/Apple3/Apple3CharacterSet.h` and `.cpp`
- [x] T031 [US1] Implement `Apple3Video` (mode switches, display buffer, video enable, vertical blanking to the VIAs, beam position) in `CassoEmuCore/Machines/Apple3/Apple3Video.h` and `.cpp`
- [x] T032 [P] [US1] Implement `Apple3TextMode`, `Apple3ColorTextMode` and `Apple380ColTextMode` in `CassoEmuCore/Machines/Apple3/`
- [x] T033 [P] [US1] Implement `Apple3Keyboard` and add the `Apple3` layout to the keyboard layout tables in `CassoEmuCore/Machines/Apple3/Apple3Keyboard.h` and `.cpp`. The Keyboard map dialog lists the Apple /// keys (`KeyboardMapText`), the host modifiers reach the KB port (`ShellInput::ApplyApple3ModifierKeys`), and the input log shows the KB port's journal records
- [x] T034 [US1] List in `specs/050-apple3/research.md` under R8 every place `Disk2Controller` and its consumers assume two drives
- [x] T035 [US1] Implement `Apple3DiskController` over `Disk2NibbleEngine` with the built-in drive working, in `CassoEmuCore/Machines/Apple3/Apple3DiskController.h` and `.cpp`
- [x] T036 [US1] Wire video, keyboard, disk and power-on state into `CassoEmuCore/Shell/Apple3MachineBuilder.cpp` and the frame renderer in `CassoEmuCore/Video/MachineFrameRenderer.cpp`
- [x] T037 [US1] Report a missing or wrong-size `Apple3.rom` through the existing missing-ROM path (FR-005) in `CassoEmuCore/Shell/Apple3MachineBuilder.cpp`
- [x] T038 [US1] Boot the Business BASIC disk headless, fix what stops it, and get T029 passing

**Checkpoint**: SOS boots to Business BASIC.

---

## Phase 4: User Story 2 - Read and write disks in four drives (Priority: P1)

**Goal**: `.D1` to `.D4` read, write and format.

**Independent Test**: format a blank image in `.D2`, copy a file to it, read
it back with Casso's disk tools.

### Tests

- [x] T039 [P] [US2] Extend `UnitTest/Apple3Tests/Apple3DiskControllerTests.cpp` for four drives: selection, an unconnected drive, write protect, and that selecting one drive does not affect the others' motors or lamps
- [x] T040 [US2] Add scenario tests (volumes listed for all four drives; format; copy between drives and read back byte for byte; write-protect error; `.D3` with one external drive) to `ScenarioTests/Apple3SosTests.cpp`. `.D2` and `.D3` are listed and saved to; `.D4` is not defined by the stock SOS.DRIVER files, and format is T040a
- [x] T040a [US2] Add scenario tests for formatting a disk with the System Utilities and for `.D4`, with a SOS.DRIVER configured for four drives, in `ScenarioTests/Apple3UtilitiesTests.cpp`. The System Configuration Program is on the System Utilities disk (S in its main menu). It reads the Utilities disk's `.D1/SOS.DRIVER`, its Change System Parameters item sets Number of Disk III Drives to 4, and Generate New System writes the driver back. In the System Utilities booted from that disk, a file copied to `.D4` reads back from the image (`Scp_FourDriveDriver_D4IsWritable`). The formatter works on a disk with tracks of 51,200 bits (`Utilities_FormatADisk`) and reports "drive is too fast" (error #34) on a disk image nibblized from a 140K sector image, whose tracks are 50,624 bits (`NibblizeDsk_TracksAreShorterThanATurn` in `UnitTest/EmuTests/NibblizationTests.cpp` checks the track length); see research.md R26

### Implementation

- [x] T041 [US2] Add the external drives and the Apple /// drive selection to `CassoEmuCore/Machines/Apple3/Apple3DiskController.cpp`, with the count from `externalDrives`
- [x] T042 [US2] Change each two-drive assumption listed by T034 (event drive field, `DebugDiskState`, audio sources, mount and eject paths) in `CassoEmuCore/Machines/Apple2/Common/` and `CassoEmuCore/Debugger/`, with the Apple II behavior the same
- [x] T042a [US2] Extend the disk inspector (`ShellInspectorHost`, `InspectorStatusPublisher`, `InspectorRequestQueue`), the nibble record's drive flag, `DiskFieldTracker` and the disk breakpoint drive filter to the Apple ///'s four drives. Inspect is offered for drives 1 to 4. The `DISK.QTRACK` symbols and the RWTS call vectors still cover drives 1 and 2 only, and an external drive's visit counts and access log restart when the select lines connect another external drive
- [x] T043 [P] [US2] Add Drive 3 and Drive 4 to the disk menus, drop targets, drive widgets and `--disk3`, `--disk4` (errors on an Apple II machine; both in `--help`) in `CassoEmuCore/Shell/` and `CassoEmuCore/Cli/`
- [x] T044 [P] [US2] Give each of the four drives the Disk II drive sounds through `Disk2AudioSource` in `CassoEmuCore/Shell/Apple3MachineBuilder.cpp`
- [x] T045 [US2] Make the boot disk picker work for the built-in drive (FR-017), with SOS disks offered from `CassoEmuCore/Machines/Apple2/Common/StockBootDisks.h` and the picker in `CassoEmuCore/Ui/Dialogs/`
- [x] T148 [US2] Start fast floppies on any access to an Apple /// drive that has a disk and a running motor, not only on reads and writes, for the built-in drive and each external drive while it is connected. The Apple ///'s Disk II logic was missing from `MachineRefs::diskControllers`, which `FloppyTurboGovernor::ConsumeActivity` reads, so fast floppies never started on the Apple ///; `Apple3MachineBuilder::WireDiskDrive` adds it. Unit tests in `UnitTest/Apple3Tests/Apple3DiskControllerTests.cpp` (a status read on each of the four drives; an unplugged drive) and `Apple3BootTests.cpp` (the list)

**Checkpoint**: four drives work under SOS.

---

## Phase 5: User Story 3 - See every video mode (Priority: P1)

**Goal**: all seven modes match MAME by color index.

**Independent Test**: `scripts/CompareMameFrame.ps1` per mode.

### Tests

- [x] T046 [P] [US3] Write decoding tests for the four graphics modes (known buffer bytes to color indices) in `UnitTest/Apple3Tests/Apple3GraphicsModeTests.cpp`
- [x] T047 [P] [US3] Write tests for gray levels in the monochrome styles, the color style, the video enable bit and smooth scroll in `UnitTest/Apple3Tests/Apple3VideoTests.cpp`

### Implementation

- [x] T048 [P] [US3] Implement `Apple3HiResMode`, `Apple3ColorHiResMode`, `Apple3Color140Mode` and `Apple3HiRes560Mode` in `CassoEmuCore/Machines/Apple3/`
- [x] T049 [US3] Implement smooth scroll and mode selection for all seven modes in `CassoEmuCore/Machines/Apple3/Apple3Video.cpp`
- [x] T050 [US3] Add the 16-color palette and the 16 gray levels, applied by the color, green, amber and white styles (FR-021), in `CassoEmuCore/Machines/Apple3/Apple3Palette.h`
- [x] T051 [US3] Add `AppleMonitorIII` with green as its phosphor to `CassoEmuCore/Config/MonitorCatalog.h` (its mesh arrives in Phase 12; until then it uses the Monitor II mesh)
- [x] T052 [US3] Write `scripts/CompareMameFrame.ps1` (headless MAME snapshot, headless Casso frame at the same emulated time, color index mapping, differing pixel report)
- [x] T053 [US3] Run T052 for each mode with a disk that draws in it; check each difference against the documents before changing code; store the results in `specs/050-apple3/validation/mame-frames.md`
- [x] T054 [US3] Confirm screenshot capture and the CRT effects work with each mode (FR-023)

**Checkpoint**: every mode matches.

---

## Phase 6: User Story 6 - Choose and set up the machine (Priority: P1)

**Goal**: the machine is in the list, with its settings and no Apple II-only options.

**Independent Test**: set each option, restart, check SOS's report.

- [x] T055 [US6] Get the owner's approval of the machine list, settings (the ProFile placement options included), menu and message strings in `specs/050-apple3/contracts/ui-strings.md` and mark each approved
- [x] T056 [P] [US6] Write settings model tests (options offered per machine; Apple II-only options absent; values saved and applied on restart) in `UnitTest/UiTests/Apple3SettingsTests.cpp`
- [x] T057 [US6] Add the Apple /// options (memory, external drives, slots, serial port, joystick ports) to the machine settings page in `CassoEmuCore/Ui/Settings/`. The choices in each joystick port row are Player 1, Player 2, or no joystick. The row is saved as the `joystickA` and `joystickB` port devices. An empty device is Player 1 on port A and Player 2 on port B
- [x] T058 [US6] Audit every feature that depends on the machine type (menus, command line, debug channel, MCP adapter, screenshot capture, disk tools, game controllers, drive audio, cassette, printer, update check) and make each work or be disabled with "Not available on the Apple ///" (FR-035); list the audit in `specs/050-apple3/validation/feature-audit.md`
- [x] T059 [P] [US6] Add `--machine Apple3` and `--machine Apple3Plus` handling (both in `--help`) and drag-and-drop mounting to the built-in drive in `CassoEmuCore/Cli/` and `CassoEmuCore/Shell/`
- [x] T060 [P] [US6] Extend the flat themes' drive and status widgets to four drives (FR-067) in `CassoEmuCore/Ui/Chrome/`
- [x] T149 [US6] Show the Apple ///'s real clock rates in the CPU speed list and the status bar: 2 MHz, and `2 MHz (1 MHz software requested)` while software has the 1 MHz mode selected for longer than a short drop, without flicker. Done: `SlowdownReason::SlowClock`, fed to `AcceleratorSlowdownGovernor` once a frame from `Apple3TimeBase::IsOneMhz` in `EmulatorShell::UpdateAcceleratorSlowdown`, and shown by `EmulatorCommands::GetSpeedLabel` with no icon; unit tests in `ChromeStatusBarTests.cpp`, `AcceleratorSlowdownGovernorTests.cpp` and `HardwarePageTests.cpp`. Checked on screen on 2026-12-28

---

## Phase 7: User Story 7 - Debug an Apple /// program across banks (Priority: P1)

**Goal**: every debugger feature works with banks, a moved zero page and a moved stack.

**Independent Test**: a test program calls into another bank through
extended addressing with a bank-qualified breakpoint set.

Steps T061 to T069 migrate one layer each. After each one the Apple II
debugger tests pass with their expectations as they were.

### Tests

- [x] T061 [P] [US7] Write bank-qualified stop tests (breakpoint, data breakpoint and watch in a bank; all-banks entries; 1,000 alternating executions for SC-007) in `UnitTest/DebuggerTests/BankBreakpointTests.cpp`
- [x] T062 [P] [US7] Write command tests for the text form in each of the four modes (accept, print, the "illegal address" errors) in `UnitTest/DebuggerTests/BankAddressCommandTests.cpp`
- [x] T063 [P] [US7] Write disassembly tests for the extended access annotation and for SOS calls in `UnitTest/DebuggerTests/Apple3DisassemblyTests.cpp`
- [x] T064 [P] [US7] Write stack tests (stack pane, call stack, step over and step out across a zero page change and the alternate stack bit) in `UnitTest/DebuggerTests/Apple3StackTests.cpp`
- [x] T064a [P] [US7] Write tests for the trace record's banks, numbered banks in the heat map and profiler, the bank, environment and zero page change breakpoints, and a project round trip with an older project loading as current view (T067, T068, T073, T076) in `UnitTest/DebuggerTests/Apple3DebuggerStateTests.cpp`. Done: the trace record's banks, the project round trip, the heat map's space count (an Apple II allocates what it did before), the packing of two banks to a space, an access counted in its bank, the heat map options' numbered banks, the profile's banked addresses, the heat map and profile rebuilt from history in the banks, and the bank, environment and zero page change breakpoints through a project and on an Apple ///'s registers; the rest of the change breakpoint tests are in `RegisterChangeBreakpointTests.cpp`
- [x] T064b [P] [US7] Write tests for binding a debug file's addresses to the bank a program loaded in (T077) in `UnitTest/DebuggerTests/BankSourceBindingTests.cpp`

### Implementation

- [x] T065 [US7] Implement the `DebugAddress` target methods for the Apple /// (any bank, the system bank, ROM, with no side effects) in `CassoEmuCore/Debugger/MachineDebugTarget.cpp` and `DebugMemoryView.cpp`
- [x] T066 [US7] Store `DebugAddress` in `BreakpointTable`, `WatchpointTable`, `WatchTable`, `SymbolTable`, `DataBlockTable` and bookmarks in `CassoEmuCore/Debugger/`, with the matching rule from `data-model.md`. Done: every table stores the space; breakpoints, value breakpoints and data breakpoints match by it, including an extended access; a watch in a bank reads that bank; a project saves the space in its commands. A replay restores each state into the same machine, so breakpoint matching during a replay resolves the bank from the replayed registers
- [x] T067 [US7] Add the bank of the program counter and the `DebugAddress` of the data access to `Cpu::TraceEntry` in `CassoCore/Cpu.h` and `TraceRecord` in `CassoEmuCore/Debugger/Reply.h`. No saved state or history file contains trace entries (history rebuilds them by replay), so no format version changes
- [x] T068 [US7] Add numbered banks to `HeatSpace` and resolve them in `CassoEmuCore/Debugger/HeatBankMap.cpp`, the profiler and the heat map panes (FR-046). Done: the heat map's space count is per machine; the Apple /// adds a space for each two installed banks, bank n at (n % 2) * 32K of space `HeatSpace::Banks` + n / 2, and `HeatBankMap` converts between that and the bank's $2000-$9FFF. The heat map pane lists "Bank n" for each installed bank. The profiler counts each address in its bank and prints `BANK2:$3000`; its JSON has an `at` field
- [x] T069 [US7] Parse and print the text form in the command parsers and formatters of the Casso, Apple II Monitor, GSSquared and WinDbg modes, the debug channel JSON and the MCP adapter, per `contracts/debugger-addresses.md`. Done: a bank prefix on BP, BPM, BPMR, BPMW, BPMV, BPX, watch and bookmark commands stores the address in that bank in every mode (the line interpreter takes `:` or `/` by mode); the breakpoint lists of the Casso, WinDbg and GSSquared modes, saved projects and the JSON (an `at` field) print it; the MCP tool text lists the Apple /// words. Symbols and data directives take the prefix too; the watch, bookmark, symbol and data block lists print it (`/` in the Monitor and GSSquared modes), a watch in a bank reads that bank, and their JSON has the `at` field. The Monitor mode has no breakpoint list to print it in
- [x] T069a [US7] Move `DebugAddress`'s text form (built in T012 as `2:3000`) to the words in `contracts/debugger-addresses.md` (`BANK2:3000`, `SYSTEM:A000`, `ROM:F000`), and hook the Apple /// into 035's bank prefix (035-debugger `93b7d304f`): return the Apple ///'s rows from `IDebugTarget::GetMemorySpaces` (BANKb on $2000-$9FFF for each installed bank only, SYSTEM on $0000-$1FFF and $A000-$FFFF, ROM on $F000-$FFFF), select them in `IDebugTarget::TrySelectMemorySpace`, and give the banks memory regions of their own for `AppleWinFormatter::GetBankPrefix`. `DebugLineInterpreter::TryTakeBankPrefix` and `DebugSession::ExecuteInSpace` already take the words
- [x] T070 [US7] Add the bank column and bank selection to the memory windows, disassembly views, trace pane, breakpoints, watches, bookmarks, symbols and data blocks panes and every Go to box in `CassoEmuCore/Ui/Debugger/Panes/`, hidden on machines without banks. The disassembly and memory window bars have a bank list, a memory window's tab title includes its bank, and the Go to boxes of memory windows and code views take `BANK2:3000`, `SYSTEM:A000` and `ROM:F000` (`/` in the Monitor and GSSquared modes)
- [x] T071 [US7] Add E, B and Z to the registers pane with bit tips and editing, and to the register commands of every mode (FR-040)
- [x] T072 [US7] Make the stack pane, call stack, step over, step out and the stack stop rules use the stack page in use (FR-041) in `CassoEmuCore/Debugger/CallStack.cpp` and the stack pane
- [x] T073 [US7] Add the bank, environment and zero page change breakpoints (FR-043) to `CassoEmuCore/Debugger/` and the Breakpoints pane
- [x] T074 [US7] Add the machine helper to `CassoCore/Disassembler.h` and `.cpp`: the resolved access annotation (FR-039) and inline call formatting (FR-044). `IDebugTarget::GetDisassemblyMachine` supplies the Apple /// machine to the code views and their line list, `MonitorRun`, the step trace and the history pane; a trace line takes its annotation from the access the entry recorded. A trace entry has three bytes, so a SOS call there is listed as a BRK
- [x] T075 [P] [US7] Write `SosCallNames` and `Apple3Symbols` (I/O addresses, VIA registers, documented ROM entry points) from the Apple documents in `CassoEmuCore/Machines/Apple3/`. The ROM's labels are from Apple's boot ROM source listing (David T. Craig's document 085, on apple3.org), and apply only while the ROM is mapped. The debugger loads the Apple /// table in place of the Monitor table
- [x] T076 [US7] Store and load `DebugAddress` in debugger projects, with older projects loading as current view (FR-047), in `CassoEmuCore/Debugger/Project/`
- [x] T077 [US7] Bind a debug file's addresses to the bank a program loaded in for source-level debugging (FR-048) in `CassoEmuCore/Debugger/Source/`. Done: `SYM<table> LOAD "file",BANK2:offset` binds a debug file or Merlin listing to the bank; its source lines in the switched region match only while that bank is mapped; a project stores the bank; a step by source line ends only at a line in the bank; and the file's labels in the switched region are in the bank, so an address looks up to one only while the bank is mapped
- [x] T078 [US7] Get the owner's approval of the debugger strings and the device panel titles in `specs/050-apple3/contracts/ui-strings.md`

**Checkpoint**: the P1 stories are complete.
- [x] T160 [US7] Find the disk an Apple /// booted and the program it started, for the debug projects, in `CassoEmuCore/Debugger/Project/ProgramStartMonitor.cpp`. A boot is the ROM's jump to $A000, the interpreter starts at the SOS loader's jump through its zero page, and a Business BASIC program when a SOS READ has put it at `TXTTAB`. `ICpuCallSink::OnBreak` reports the BRK of a SOS call. A Pascal program runs in the interpreter and has no project. Tests: `Apple3ProgramStartTests`, and `Apple3SosTests` with a real boot and programs on .D2 and .D3

---

## Phase 8: User Story 4 - Type, hear and tell the time (Priority: P2)

**Goal**: full keyboard, the three sound paths, the clock and joysticks.

**Independent Test**: a test disk reads every key, drives each sound path,
reads the clock and both joystick ports.

- [x] T079 [P] [US4] Write `Mm58167` tests (counters, latches, set and read, interrupts, host time through the input journal) in `UnitTest/EmuTests/Mm58167Tests.cpp`
- [x] T080 [P] [US4] Write sound tests (speaker toggle, beeper tone and length, DAC samples and pitch at both speeds for SC-006) in `UnitTest/Apple3Tests/Apple3SoundTests.cpp`
- [x] T081 [P] [US4] Write analog input tests (axes and buttons on ports A and B) in `UnitTest/Apple3Tests/Apple3AnalogInputsTests.cpp`
- [x] T082 [P] [US4] Implement `Mm58167` in `CassoEmuCore/Devices/Mm58167.h` and `.cpp` and wire its address lines and interrupt through `Apple3SystemVias`
- [x] T083 [P] [US4] Implement `Apple3Sound` (speaker through `AppleSpeaker`, beeper, DAC, mixing) and its audio source in `CassoEmuCore/Machines/Apple3/Apple3Sound.h` and `.cpp`
- [x] T084 [P] [US4] Implement `Apple3AnalogInputs` over 034's controller assignments in `CassoEmuCore/Machines/Apple3/Apple3AnalogInputs.h` and `.cpp`
- [ ] T085 [US4] Complete the keyboard: PC key mappings for every Apple /// key in the settings key list, repeat rates, pasted text (FR-025), and Control with Reset obeying the environment register's reset bit, in `CassoEmuCore/Machines/Apple3/Apple3Keyboard.cpp` and `CassoEmuCore/Ui/Settings/`. Done: repeat at 10 and 30 per second (SVC 8.8), and Control-Reset ignored with environment bit 4 clear (`MachineHost::SoftReset`). Done: the PC key mappings (Shift, Ctrl, left Alt as Apple 1, right Alt as Apple 2, Caps Lock as Alpha Lock, the numeric keypad with plus as the keypad comma) in the Keyboard map dialog, and pasted text, which latches each character with the Shift and Control of its stroke. The keypad Enter key has no mapping, since the host key event does not distinguish it from Return. Done: Reset alone on F12 (`MachineHost::PressResetKey`), an NMI gated by bit 4 that also resets the slot cards under the lockout (SVC sheet 9). F12 is in the Keyboard map dialog. The key is written to the reverse execution journal as `InputKind::ResetKey`, and a replay raises the NMI again (`RestartKeyShellTests`)
- [x] T086 [US4] Run the Confidence Test disk in the scenario suite (SC-002) in `ScenarioTests/Apple3ConfidenceTests.cpp`, after T089. Machine Configuration passes at 128K and 256K, and the Memory Test at 128K. The disk tests run: the program makes its external drive test diskette from a formatted disk, and Seek, Read, Write and Align pass on .D1 to .D4 (`ConfidenceProgram_DiskTestsPassOnFourDrives`). `ConfidenceProgram_VideoTests` checks the ten video screens, and `ConfidenceProgram_ContinuousTestPasses` runs two passes of the Continuous Test. The disk has no loopback test of the serial port: its serial check is the ACIA interrupt in Machine Configuration, which passes with and without a loopback plug. Not run: the Disk Switch Detection Test, which requires a disk switch the emulator does not model (see research.md R26)
- [x] T087 [US4] Write a timing test program and check SC-005 at 2 MHz and 1 MHz in `UnitTest/Apple3Tests/Apple3TimingTests.cpp`. Timed by D VIA timer 2, the ROM loop takes 5161 VIA cycles at 2 MHz (5159.8 predicted) and 10319 at 1 MHz (10319.6 predicted); the RAM loop averages 1.789 MHz with the screen off, 1.442 MHz with it on and 1.020 MHz at 1 MHz

---

## Phase 9: User Story 5 - Use the built-in serial port (Priority: P2)

- [x] T088 [P] [US5] Write a loopback test through `.RS232` at each baud rate in `ScenarioTests/Apple3SosTests.cpp` and a wiring test in `UnitTest/Apple3Tests/Apple3SerialTests.cpp`. Business BASIC reads back a line it wrote to `.RS232`, at the driver's default rate; Business BASIC can't set the rate, so the unit test programs the 6551 at each internal rate. A looped-back byte arrives after two character times. A real plug returns it after one, because the receiver shifts the bits in as they are sent; the shared 6551 model queues the byte when the transmitter finishes
- [x] T089 [US5] Create the `Acia6551` at its documented address with its interrupt wired, and attach it through the `serial` port configuration, in `CassoEmuCore/Shell/Apple3MachineBuilder.cpp`
- [x] T090 [US5] Offer every attachment the Super Serial Card offers for the built-in port in settings, and label its traffic "Built-in" in the serial log (FR-053), in `CassoEmuCore/Ui/Settings/` and `CassoEmuCore/Debugger/Events/`

---

## Phase 10: User Story 8 - Inspect the Apple ///'s devices (Priority: P2)

**Goal**: the twelve panels of `contracts/device-panels.md`, three new visuals and the logs.

- [x] T091 [P] [US8] Write panel tests: set each device to a known state and compare every row, per panel id, in `UnitTest/DebuggerTests/Apple3PanelTests.cpp`; include that no Apple /// panel is listed on an Apple II machine
- [x] T092 [US8] Implement `IDiagnosticsProvider` on `Apple3Mmu`, `Apple3SystemVias` (one panel per VIA, port bits labeled by function), `Apple3Video`, `Apple3CharacterSet`, `Apple3Keyboard`, `Apple3DiskController`, `Apple3Sound`, `Mm58167`, `Apple3AnalogInputs` and `Apple3Slots`. Done: each provider and the panel list in `Apple3System::GetDiagnosticsProviders`, registered in `MachineClockPanel::GetProviders`; the VIA panels are `Apple3ViaPanel` objects the VIA pair owns, and `apple3.serial` is the existing `Acia6551`. The memory map and disk head visuals are in T093, T096 and T098. Out of scope, with no model behind them: the Apple II layout rows of `apple3.memory` under the lockout, the Plus interlace switch and the beam column of `apple3.video`
- [x] T093 [US8] Add the character set, DAC trace and page source payloads to `CassoEmuCore/Debugger/DiagnosticsSnapshot.h`
- [x] T094 [P] [US8] Implement `CharacterSetView` (glyph grid, code under the pointer) in `CassoEmuCore/Ui/Debugger/Panes/CharacterSetView.h` and `.cpp`
- [x] T095 [P] [US8] Implement `DacMeterView` (meter and waveform) in `CassoEmuCore/Ui/Debugger/Panes/DacMeterView.h` and `.cpp`
- [x] T096 [US8] Add banks, I/O and write-protected RAM to `CassoEmuCore/Ui/Debugger/Panes/MemoryMapBar.cpp` and its legend (FR-042)
- [x] T097 [US8] Add the new graphic kinds to `CassoEmuCore/Ui/Debugger/Panes/DiagnosticsPane.h` and `.cpp`
- [x] T098 [US8] Extend the disk event log, the drive filter, the disk head graphic and disk breakpoints to four drives (FR-051, FR-055) in `CassoEmuCore/Debugger/Events/` and `CassoEmuCore/Ui/Debugger/Panes/`
- [x] T099 [P] [US8] Add the Apple /// keyboard and joystick reads to the input log (FR-052) and the Apple /// function labels to the I/O log (FR-054) in `CassoEmuCore/Debugger/Events/`
- [x] T100 [US8] Measure that every panel updates within one frame (SC-008)

---

## Phase 11: User Story 9 - Rewind an Apple /// session (Priority: P2)

- [x] T101 [P] [US9] Write save and load round-trip tests for every new device and the MMU in `UnitTest/Apple3Tests/Apple3StateTests.cpp`
- [x] T102 [US9] Write a history test: store a SOS boot, seek to 100 random cycles, compare the full state hash with the live run at each (SC-009), in `ScenarioTests/Apple3HistoryTests.cpp`. `SosBoot_SeeksToScatteredCycles_MatchLive` compares the whole saved state at each
- [x] T103 [US9] Register every bank with history's page diff and keyframes, and add every new device to the machine state list, in `CassoEmuCore/Shell/Apple3MachineBuilder.cpp`
- [x] T104 [US9] Route the clock chip's host time and the analog inputs through `InputJournal` (FR-057) in `CassoEmuCore/Devices/Mm58167.cpp` and `CassoEmuCore/Machines/Apple3/Apple3AnalogInputs.cpp`
- [x] T105 [US9] Rebuild the stack and call stack panes for the stack in use after a seek, and report banks in the rebuilt trace, heat map and event logs, in `CassoEmuCore/Debugger/CallStack.cpp` and `CassoEmuCore/Debugger/Reverse/`. Done: the call stack rebuilt after a seek puts each frame on the stack page in use (`ScratchCallReplayer`), as the live call stack does; the stack pane shows the current view, which follows the moved stack. The rebuilt heat map sizes its tables for the banks before it starts, so a replay counts in them; the rebuilt profile counts each address in its bank. The rebuilt trace already has banks (T067). The disk, input and I/O logs have no program addresses, so there is no bank to show

---

## Phase 12: User Story 10 - See the Apple /// on the desk (Priority: P2)

**Goal**: measured models and the stacked arrangement. Independent of
Phases 3 to 11; can start after T001.

- [ ] T106 [US10] Find a square-on side photograph of the Apple ///, replace each estimate in `contracts/desk-models.md` with a value measured by script from the photographs listed there (the Monitor ///'s foot positions included, for the fit rule), and fill the remaining dimension tables of `specs/050-apple3/contracts/desk-models.md` from the Service Reference Manual and Owner's Guides; where a dimension is in no Apple document, measure it from photographs as a fraction of a documented one and mark it `measured`; tell the owner which dimensions are measured
- [x] T107 [P] [US10] Write `scripts/modelgen/cad_apple3.py` (body ending at the front of the upper body, drive bay with door, latch and lamp in the existing palette colors, back panel with every connector at its position, badge variants) and `Resources/Models/Apple3/README.md` with sources
- [x] T108 [P] [US10] Write `scripts/modelgen/cad_monitor3.py` (case, spherical-sag glass, anti-glare mesh, controls, lamp, brand stamp) and `Resources/Models/Monitor3/README.md`
- [x] T109 [P] [US10] Write `scripts/modelgen/cad_disk3.py` and `Resources/Models/Disk3/README.md`
- [x] T110 [US10] Render a preview of each model with `scripts/modelgen/preview.py`, check each mesh for bad fillets, and send the previews to the owner before wiring. The Disk /// was approved 2026-11-18, and its case color was then changed to the photographs' white-balanced cream
- [x] T111 [US10] Copy the generated meshes to `Resources/Models/`, add them to the `BakedMesh` list in `Casso/Casso.vcxproj` and the `RCDATA` lines in `Casso/Casso.rc`, and update `scripts/modelgen/README.md`. The Disk /// is wired in. The Apple ///'s drives are a Disk /// pair on the desk. The latch moves like the Disk II's door, and the click boxes are measured from `cad_disk3.py`
- [x] T112 [P] [US10] Write layout tests for the stack and fit rules of `contracts/desk-models.md` (each arrangement; containment by the camera; side row clear of the stack) in `UnitTest/UiTests/DeskSceneStackTests.cpp`
- [x] T112a [P] [US10] Write hit test tests for the built-in drive's and the Disk ///'s door, lamp, drop and eject (T115) in `UnitTest/UiTests/DeskSceneStackTests.cpp`
- [x] T113 [US10] Add `Apple3Body`, `Monitor3` and `Disk3` to `DeskDeviceKind` and the model loader in `CassoEmuCore/Ui/Scene/DeskSceneModel.h` and `.cpp`
- [x] T114 [US10] Add the stack to `CassoEmuCore/Ui/Scene/DeskSceneLayout.h` and `.cpp`: body, optional ProFile, monitor, with the side row for other drives
- [x] T115 [US10] Give the built-in drive and the Disk /// the lamp, door, drop and eject interactions (FR-062, FR-063) in `CassoEmuCore/Ui/Scene/DeskSceneHitTester.cpp` and the scene's drive state
- [x] T116 [US10] Point `AppleMonitorIII` in `CassoEmuCore/Config/MonitorCatalog.h` at the Monitor /// mesh, with the emulated screen on its tube
- [x] T117 [US10] Ask the owner, then launch Casso with `--title` on the portrait monitor, capture each arrangement and compare with the reference photographs

From the owner's walk of 2026-12-26. The photographs are in
`%USERPROFILE%\Downloads\Casso\apple3\photos`; the ones in `monitor3` that end
in `-owner` are the owner's.

- [x] T150 [US10] Draw the "monitor" lettering from the photographs in `scripts/modelgen/cad_monitor3.py`, in place of Century Gothic Bold: no dot on the i, and a foot on the t that curves toward the o (`monitor3\mon3-name-plate-owner.png`, `commons\a3plus.jpg`)
- [x] T151 [US10] Draw the "apple" lettering from the photographs in `scripts/modelgen/cad_apple3.py`, in place of Century Gothic Bold: a flat-topped a with an open bowl, and an e with a slanted, open crossbar (`commons\a3plus.jpg`)
- [x] T152 [US10] Match the slashes on both plates to the lettering in `cad_apple3.py` and `cad_monitor3.py`, in place of the Arial slashes: the bottom on the baseline and the top no higher than the i and t of "monitor", with the slant and weight of the photographs
- [x] T153 [US10] Add the labels on the rear of the Monitor /// in `cad_monitor3.py`: V.SIZE, V.HOLD, and BRIGHTNESS over the knobs, and VIDEO IN over the RCA jack. Each is molded in relief in the case's plastic and color, with no paint (`monitor3\mon3-rear-owner.webp`)
- [x] T154 [US10] Add the text and marks of the label on the monitor's tube housing in `cad_monitor3.py`, with Casso's silhouette in place of the logo, and the upright rib at each side of the label (`monitor3\mon3-neck-label-owner.webp`)
- [x] T155 [US10] Add the CAUTION-WARNING text to the label at the lower right of the monitor's rear in `cad_monitor3.py` (`monitor3\mon3-rear-owner.webp`)
- [x] T156 [US10] Add the screw to the right of the RCA jack on the monitor's rear in `cad_monitor3.py` (`monitor3\mon3-rear-owner.webp`)
- [x] T157 [US10] Match the ProFile's case color to the Apple /// and the Monitor ///. The ProFile is (0.88, 0.85, 0.76) in `scripts/modelgen/cad_profile.py`, and the other two and the Disk /// are (0.905, 0.84, 0.70)
- [x] T158 [US10] Mold CONTRAST, ON, and OFF on the front of the Monitor /// in relief in `cad_monitor3.py`, in the plate's plastic and color, in place of the painted legends (`monitor3\mon3-front-controls-owner.webp`)
- [x] T159 Add a way to press Open Apple+Escape, the System Demo's key to end a demo. Alt+Escape switches windows in Windows, so while the main window has the focus and the machine is an Apple ///, `Win32Apple3KeyHook` posts it to the window instead
- [x] T160 [US10] Move the auto-hide drives clear of the Apple ///'s keyboard. The row was placed just in front of the monitor, so the Disk /// drives cut through the keys. It is now moved toward the viewer until it is in front of the whole machine, and scaled to be the same size on the screen
- [x] T161 [US10] Don't show the auto-hide drives during a drag, such as turning the desk, when the pointer gets to the bottom of the window
- [x] T162 [US10] Put the auto-hide drives in one row when the monitor is hidden, in `DeskSceneLayout::ComputeStrip`. The extra Disk /// drives were stacked on the Apple ///. The row has every drive as a Disk ///, the built-in one included, and the Apple /// is on the desk only with its monitor
- [x] T163 [US10] Add Hide Apple /// case to the right-click menus of the case and the built-in drive. The monitor and the drives are on the desk without it, and the built-in drive is a separate Disk ///
- [x] T164 Add a key layout with both Apple keys to the left of the Space bar, as on the Apple ///: the left Windows key is Open Apple, and the left Alt key is Closed Apple. The check box is in the Keyboard map dialog, and it is off by default
- [x] T165 [US10] Grow the auto-hide drives under the pointer when the monitor is hidden, as they do with the monitor, in `DeskSceneLayout::MagnifyStrip`
- [x] T166 Fix the Screenshot button with the monitor hidden. The picture's area came from the desk scene, which is empty without the monitor, so the capture failed. The rectangles are now chosen in `ScreenshotPlan::PlaceSurfaces`
- [x] T167 Make Reboot work while a program has turned the Apple ///'s reset key off, as System Demo does. Reboot reset the machine through `MachineHost::SoftReset`, which does nothing then. It now calls `ResetDevices`, and on an Apple /// it doesn't write the Apple II's power-up byte at $03F4
- [x] T168 [US10] Offer Show Apple /// case while the monitor is hidden too. The monitor comes back with the case
- [x] T169 [US10] Trim the empty sides of the 100% view. The camera is fitted to each device's box and centered on the picture, not on one box around the whole desk, and the window's height includes the drive label rows
- [x] T170 [US7] Use the bank everywhere the debugger has an address: saved views and memory windows, undo, the symbols of breakpoints, watches, calls and profiled routines, the routines themselves, automatic watches of an indirect access, Go to disassembly, and SOS calls listed in a capture. A register breakpoint loads in Apple II mode
- [x] T171 [US4] Offer the 5 MB and 10 MB ProFile, and no drive, for the ProFile card in Settings > Slots
- [x] T172 [US10] Limit the eye's height above the desk in the default view, so a ProFile under the monitor doesn't raise the camera
- [x] T173 [US10] Zoom about the center of the window at the fitted size and smaller, so the desk stays centered
- [x] T174 [US7] Load the Applesoft symbols only in Apple II emulation, since SOS has code at their addresses in the native mode
- [x] T175 [US7] Make disk breakpoints work for drives 3 and 4: insert and eject events, `DISK.QTRACK3` and `DISK.QTRACK4`, and RWTS and driver breakpoints only in Apple II emulation. `Apple3DiskBreakpointTests` counts each drive's hits under Business BASIC

---

## Phase 13: User Story 13 - Run an Apple /// Plus (Priority: P2)

- [x] T118 [P] [US13] Write Plus tests (256K only; every Plus key's code; interlace decoding) in `UnitTest/Apple3Tests/Apple3PlusTests.cpp`. The Plus keyboard has the Apple ///'s keys and codes (Plus Owner's Guide, chapter 2 and appendix D), so the `Apple3KeyboardTests` cover it, and `Apple3PlusTests` checks the layout and a keypad key on the Plus. The interlace tests check the switch off at power-on, the 384-line picture, and a second field with the first's dots
- [x] T119 [US13] Implement `Apple3Plus` in `CassoEmuCore/Machines/Apple3/Apple3Plus.h`, register it, and add `Resources/Machines/Apple3Plus/Apple3Plus.json`
- [x] T120 [P] [US13] Add the `Apple3Plus` keyboard layout and its PC key mappings in `CassoEmuCore/Machines/Apple3/Apple3Keyboard.cpp`. The Plus keyboard has the Apple ///'s keys and codes (Plus Owner's Guide, chapter 2 and appendix D), so the Plus uses the `apple3-layout` id and the Apple ///'s table and PC key mappings (T033, T085); `Apple3PlusTests` checks the layout and a keypad key on the Plus
- [x] T121 [US13] Implement text interlace (560 by 384) in `CassoEmuCore/Machines/Apple3/Apple3Video.cpp`, turned on by a case switch on the Plus and its setting. The owner chose a switch on the model over the switch bar on 2026-12-26. Done, from the Plus Owner's Guide's description of the effect (a second field of the same dots, a 560 by 384 display): `Apple3Video::SetInterlace` and a 384-line picture whose second field repeats the first, the CRT pass drawing 384 scanlines for it, an Interlace row in the video panel, and the switch position restored from the machine's `textInterlace` pref. The Plus has a working switch on the left side of the desk's 3D model (`DeskCaseSwitch`) and a Text interlace checkbox on the Machine tab, both on that pref. Open: approval of the new strings, and the garbled graphics the guide reports in programs that use both grids, since no document here covers the circuit
- [x] T122 [US13] Use the Plus badge variant of the body model for the Plus (FR-073) and add a Plus boot to `ScenarioTests/Apple3SosTests.cpp` (`Plus_BootsBusinessBasic`). The green "plus" is in the model with the Plus's interlace switch, `scripts/modelgen/cad_apple3_switch.py`, which is drawn only on a Plus

---

## Phase 14: User Story 14 - Debug a Business BASIC program at source level (Priority: P2)

Depends on Phase 7.

- [x] T123 [US14] Find the interpreter's pointers from Apple's Business BASIC source listing in the docs folder, and match each release on the fetched disks to it by signature and by observing it in Casso's debugger; write the releases, signatures and pointers in `specs/050-apple3/research.md` under R19
- [x] T124 [US14] Factor the interface the BASIC panes and `BasicStopMonitor` use out of `ApplesoftProgram` in `CassoEmuCore/Debugger/Basic/`, if they use the class directly, with the Applesoft tests passing as they were
- [x] T125 [P] [US14] Write Business BASIC tests (listing as `LIST` prints it, every variable type including long integers, arrays, GOSUB and FOR frames, an unknown release reported; statement and line stepping, line and variable breakpoints and the error stop through `BasicStopMonitor`) from memory images the test builds: program lines, variable and array tables and stack frames written at the release's pointers, never an image of the interpreter, which is Apple's software. In `UnitTest/DebuggerTests/BusinessBasicProgramTests.cpp`
- [x] T126 [US14] Implement `BusinessBasicProgram` (token table from the Reference Manual, release identification, lines, variables, arrays, frames) in `CassoEmuCore/Debugger/Basic/BusinessBasicProgram.h` and `.cpp`
- [x] T127 [US14] Add Business BASIC statement and line stepping, line and variable breakpoints and the error stop to `CassoEmuCore/Debugger/Basic/BasicStopMonitor.cpp`
- [x] T128 [US14] Select the BASIC dialect by machine and interpreter in the BASIC panes, the commands of every mode and the debug channel (FR-076), in `CassoEmuCore/Debugger/Basic/`, `CassoEmuCore/Debugger/Channel/` and `CassoEmuCore/Ui/Debugger/Panes/`
- [x] T129 [US14] Add a scenario test in `ScenarioTests/Apple3SosTests.cpp`: the release on each fetched Business BASIC disk is identified; type the ten-line program of the story's Independent Test, break on line 40, check variables and stack, step a statement

---

## Phase 15: User Story 12 - Run Apple II software in emulation mode (Priority: P3)

- [x] T130 [P] [US12] Write lockout tests (set by the documented write; register writes ignored afterward; survives reset; cleared by power-off; the Apple II mapping) in `UnitTest/Apple3Tests/Apple3EmulationModeTests.cpp`. Setting the lockout, the register writes it discards and its end at a VIA reset are tested in `Apple3SystemViasTests` and `Apple3MmuTests`, and the display switches in `Apple3VideoTests`. SVC 8.5 reads "it cannot be used for recovery from Apple ][ mode": the keyboard logic (SVC sheet 9) sends Control-Reset to the system reset line, so the Apple II session is lost and the ROM boots. Reset alone is an NMI, and in Apple II mode the NMI also resets the slot cards. The emulation disk locks with environment `$FC`, bit 4 set, and `Emulation_BootsDos33_AndDrawsAsAnApple2Plus` checks that Control-Reset ends the lockout. "Survives reset" is tested in `Apple3ResetKeyTests`: under the lockout, Reset alone (F12, T085) raises the NMI and resets the slot cards, and the lockout stays on. A power cycle ends it
- [x] T131 [US12] Implement the lockout and the Apple II mapping in `CassoEmuCore/Machines/Apple3/Apple3Mmu.cpp`. The lockout is implemented, and the emulation disk sets the mapping through the registers before it locks them. Control-Reset ends the lockout (T130)
- [x] T132 [US12] Select the Apple II text, lo-res and hi-res classes in emulation mode, with the text mode reading glyphs from `Apple3CharacterSet`, in `CassoEmuCore/Machines/Apple3/Apple3Video.cpp`
- [x] T133 [US12] Produce Apple II keyboard codes, speaker, paddle and disk behavior at their Apple II addresses in emulation mode (FR-031b), in `CassoEmuCore/Machines/Apple3/`. No hardware change is made for these (SVC 8.7, 10.3-10.6): the emulation disk's Monitor reads the KA port and the A/D inputs, and the built-in drive is at the Apple II's slot 6 addresses
- [x] T134 [US12] Make the debugger follow the mode: machine info, symbols, memory map, the lockout row, and history storing the lockout (FR-031d), in `CassoEmuCore/Debugger/` and `CassoEmuCore/Machines/Apple3/Apple3Mmu.cpp`. Done: in the mode the machine info, soft switches and registers are a ][+'s, the Main symbols are the Monitor's and change back after a reset or a seek, the memory panel's mapping rows and `MAP` have the Apple II layout, and `MAP` on the Apple /// has its banks. The lockout was already in the memory map's saved state, so in history; a test seeks across the switch
- [x] T135 [US12] Add a scenario test: boot the Apple II Emulation disk, start emulation, boot the DOS 3.3 System Master, draw in lo-res and hi-res, compare frames with the ][+ machine

---

## Phase 16: User Story 11 - Use a ProFile on the Apple /// (Priority: P3)

Blocked until a merge from `035-debugger` includes 048.

- [x] T136 [US11] Merge `035-debugger` once it contains 048; confirm `ProFileDrive`, `ProFileCard` and the ProFile models are present. 048 reached 050 through 035 earlier, and merge `dcfc62663` brings 035 to `e1803dcda`
- [x] T137 [P] [US11] Write tests for the ProFile interface card in an Apple /// slot (handshake, read, write, both sizes) in `UnitTest/Apple3Tests/Apple3ProFileTests.cpp`
- [x] T138 [US11] Add card support to `Apple3Slots` (from T019a) and implement the Apple /// ProFile interface card over 048's `ProFileDrive` in `CassoEmuCore/Machines/Apple3/`. `Apple3ProFileCard` reuses 048's `ProFileDrive` and decodes the line latch as the Apple /// interface schematic (050-5007-A) has it: a 9334 with A0, A1 and A3 selecting the line and A2 its level
- [x] T139 [US11] Offer the card in slot settings, attach it by default in slot 4 in both machine files, and add the ProFile placement setting (on the computer, to the side, hidden). The card is offered, in slot 4 in both files, and built by `Apple3MachineBuilder`; the placement is saved as `proFilePlacement` and set on the Machine tab. The Slots tab has the drive: not connected, ProFile 5 MB, or ProFile 10 MB. An image is inserted and ejected at the drive on the desk, as for every other drive. The embedded files are at `$cassoMachineVersion` 1, since no release has an Apple /// machine file
- [x] T140 [US11] Place 048's ProFile models in the stack, check the fit rules against the body's measured top (FR-065), and model the card's connector in its slot opening (FR-060). The ProFile is on the machine, beside it, or on the drive bar, from the placement setting, and the fit rules are tested. The card's connector is `Apple3ProFileCard`, drawn in the opening of each slot with the card
- [x] T141 [US11] Add a scenario test: boot SOS with `.PROFILE`, format, copy files, read them back from the image, for 5 MB and 10 MB. `Apple3UtilitiesTests` formats `.PROFILE` with the System Utilities, copies a file to it, compares the file in the image, and copies it back to a floppy. The block transfer behind the ROM's page `$F8` is `Apple3PseudoDma` (research.md R26). `.PROFILE` 1.30 has a fixed size of 9,728 blocks for both models. Apple's universal `.PROFILE` 2.00 reads the drive's size and formats a 10 MB drive as 19,456 blocks. The tests install it with the System Configuration Program from a Washington Apple Pi disk that `scripts/FetchStockDisks.ps1` fetches

---

## Phase 17: Polish and merge

- [ ] T142 Run the quickstart's in-app checks with the owner's go-ahead for anything on screen, and fix what they find Walked 2026-12-30 on a test copy by posted input. Open: dropping a disk on a drive, which needs real mouse input, and `BASICLOAD` and `BASICCLEAR` for Business BASIC (FR-076), which fail with a message.
- [x] T143 Confirm each Apple II machine's unlimited-speed throughput, the best of five runs, is within 1% of the same measurement before the feature (SC-011) and store the numbers in `specs/050-apple3/validation/performance.md`
- [x] T144 [P] Document the Apple /// in `docs/` (machine, settings, debugger addresses) and update the agent doc for `CassoCli --attach` with the address text form. The machine and Apple II emulation are in `docs/Apple3.md`, and the debugger in `docs/Debugger-Reference.md`. Found while writing: `U` has no bank prefix, which FR-036 requires
- [ ] T145 Write the `CHANGELOG.md` and `README.md` entries last and get the owner's approval of the text
- [ ] T146 Merge `035-debugger`, run `scripts/CheckStyle.ps1 -Mode Tree`, then `scripts/RunMergeGate.ps1`, Dormann and full-depth Harte
- [ ] T147 Run `/checkpoint` to reconcile spec, plan and tasks with what was built

---

## Dependencies & Execution Order

### Phase dependencies

- Phase 1 blocks everything. T002 gates all device code.
- Phase 2 blocks every story.
- Phase 3 (US1) blocks Phases 4, 5, 8, 9, 11, 13, 14 and 15.
- Phase 7 (US7) depends on Phase 2 only for T061 to T070 and can run beside
  Phases 3 to 6; T071 onward use a booted machine.
- Phase 10 depends on Phases 7 and 8. Phase 11 depends on Phase 8.
- Phase 12 depends on T001 only.
- Phase 14 depends on Phases 3 and 7.
- Phase 16 depends on the 048 merge and on Phase 12 for the fit check.
- Phase 17 is last.
- T086 runs after T089: the Confidence Test checks the serial port.
- T101 depends on Phase 9 for the 6551's state in the machine.
- T113 to T116 depend on T007 and T051; T122 depends on Phase 12.
- T134 depends on Phases 7 and 11.
- T018a depends on T018; T019a depends on T019.

### Within a story

Tests first, confirmed failing; then devices; then wiring; then the scenario
check.

### Parallel opportunities

- T004 to T006; T008 to T013; the test tasks at the head of each story.
- Phase 12 beside any other phase.
- Phase 7's migration steps beside Phases 3 to 6, by one person at a time
  per file.

## Implementation Strategy

The feature ships whole, in one merge to master. There is no reduced first
release. The phase checkpoints are for validation along the way: the ROM's
diagnostics screen, the SOS boot, four drives, the seven modes, then the
debugger, then the rest. Work serially in this checkout unless the owner
says otherwise.

## Notes

- Apple's documents come first. An existing emulator is consulted only for a
  point the documents do not settle, for the fact and never for code, under
  the limits in research.md R1. Never commit Apple's software.
- Ask the owner before launching Casso or MAME on screen; every Casso launch
  has `--title`.
- A test that cannot find its ROM or disk fails.
- Commit after each task or small group; push freely on this branch.

## Open items (2026-12-26)

050's parent branch is `Debugger`; `035-debugger` is retired. The owner paused
050 on 2026-12-24 and restarted it on 2026-12-26 for this merge.

- The branch tip merges `Debugger` at `6f53adca7`.
- Finished on 2026-12-26: the text interlace switch and setting (T121), SOS
  disks in the disk check, the Apple keys' symbols in the UI's text, the
  Controllers page and the paddles on the ///, the SOS driver disk as a stock
  disk, one key per command in the debugger's menus, the feature audit (T058),
  and the MAME comparison (T052, T053). `Debugger` needs the one-key change,
  `ba22dd6b6`.
- The strings in `contracts/ui-strings.md` were approved on 2026-12-26. A
  CHANGELOG entry for the key changes awaits the owner.
- `validation/feature-audit.md` lists what the audit left open.
- The System Demo's DSK file, which the file listing and CassoLink tests use, stops with
  `SYSTEM FAILURE = $06`: the disk is copy protected. Its WOZ,
  `Disks/Apple/apple3-system-demo.woz`, boots, and is the disk to run the demo
  from. It also found the page 2 bug in `validation/mame-frames.md`.
- Code that comes from `Debugger` can assume two drives per slot. 050 has
  four (`DiskBayTable::kDriveCount`), and a Disk II controller has two
  (`Disk2Controller::kDriveCount`). Check new loops over drives in each merge.
