# Implementation Plan: Z80 and CP/M

**Branch**: `claude/z80-cpm-debugger` | **Date**: 2026-12-28 | **Spec**: [spec.md](spec.md)

## Summary

Add a Z80 to `CassoCore` behind the existing `ICpu` interface, with memory and ports supplied through a new `IZ80Bus`. Add one Apple II device, `Z80Card`, that implements that bus by translating each address and calling the machine's `MemoryBus`, and that toggles which processor runs on a write to its control page. `MachineHost::StepOne` steps the card's Z80 in place of the 6502 while the card has control, and converts T-states to machine cycles. The SoftCard is a `Z80Card` in a slot. The Z-RAM Ultra is a //c board made of a `Z80Card` (model 3), auxiliary-memory banks in the MMU selected at $C073, and an OKI 6242B clock at $C060-$C06F (models 2 and 3).

## Technical Context

**Language/Version**: C++ (stdcpplatest, MSVC v145)

**Primary Dependencies**: Windows SDK and STL only

**Storage**: `UserPrefs.json` machine settings

**Testing**: `UnitTest` for the Z80 (per-instruction vectors, cases written for Casso) and for settings; `MachineTests` for the cards on an emulated Apple; `ScenarioTests` for the exercisers and the CP/M boots

**Target Platform**: Windows 10/11, x64 and ARM64

**Performance Goals**: A machine without a Z80 card runs the 6502 at today's speed. With the Z80 running, the emulator runs at least as fast as it does for 6502 code.

**Constraints**: Clean room. No code or tables from another emulator. Sources are the manuals in the spec, Zilog's Z80 CPU User Manual, and published descriptions of undocumented Z80 behavior. No ROM for either card.

**Scale/Scope**: One CPU core, two cards, two settings pages, and three test suites.

## Constitution Check

| Principle | Status |
|---|---|
| I. Code quality | Rules in `.github/copilot-instructions.md`, checked with `CheckStyle.ps1`. The Z80 is split by instruction group so that no file grows past the class-design limit |
| II. Testing | The Z80 is tested alone through `IZ80Bus` with an in-memory bus. Card tests are machine tests on virtual time. CP/M boots and the exercisers are scenario tests |
| III. UX consistency | One add-on card on the Slots tab and two drop-down lists on the //c's Machine tab, sentence case, keyboard reachable. The labels in contracts/settings.md are approved |
| IV. Performance | One null check per instruction when no card is installed. No per-cycle work is added |
| V. Simplicity | `ICpu`, `MemoryBus`, the slot and settings code, the Harte runner, and the stock disk downloads are reused. One card class serves both boards |
| VI. Thin exe | Nothing goes in `Casso.exe` |

No violations. The check was repeated after the design below, with the same result.

## Project Structure

### Documentation (this feature)

```text
specs/068-z80-cpm/
├── spec.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   ├── z80-bus.md         # IZ80Bus, ICoprocessor
│   ├── hardware.md        # addresses and registers a guest program observes
│   └── settings.md        # machine settings keys
└── tasks.md
```

### Source Code

```text
CassoCore/
├── IZ80Bus.h                         # memory, ports, interrupt acknowledge
├── IZ80DebugInfo.h                   # register access for tests and a later debugger
└── Z80/
    ├── CpuZ80.h / .cpp               # ICpu, reset, interrupts, HALT, prefixes
    ├── CpuZ80Main.cpp                # unprefixed group, and DD and FD, which replace HL in it
    ├── CpuZ80Cb.cpp                  # CB, DDCB, and FDCB groups
    ├── CpuZ80Ed.cpp                  # ED group and block instructions
    ├── Z80Registers.h                # plain data
    └── Z80Alu.h / .cpp               # flag arithmetic

CassoEmuCore/
├── Core/ICoprocessor.h                               # what MachineHost steps in place of the 6502
├── Machines/Apple2/Common/Z80Card.h / .cpp           # control page, IZ80Bus over MemoryBus, timing
├── Machines/Apple2/Common/Z80AddressMap.h / .cpp     # the translation table
├── Machines/Apple2/Apple2c/ZRam.h / .cpp        # model, bank register, clock placement
├── Devices/Oki6242.h / .cpp                          # clock registers and the three-write rule
├── Machines/Apple2/Apple2e/Apple2eMmu.h / .cpp       # auxiliary bank set and selection
├── Core/MachineConfig.h / .cpp, ComponentRegistry.cpp
├── Shell/MachineBuilder.cpp, MachineHost.h / .cpp
├── DiskCheck/UnemulatedHardware.cpp, BootProbe.cpp, and the boot check's machine choice
└── Ui/Settings/SlotCards.cpp, HardwarePage.cpp, SettingsPanelState, SettingsJson

UnitTest/
├── Z80/Z80VectorTests.cpp, Z80InterruptTests.cpp, Z80AluTests.cpp, TestZ80Bus.h
├── HarteVectors/z80/                                 # reduced per-instruction vectors
├── EmuTests/Z80AddressMapTests.cpp, Oki6242Tests.cpp, MachineConfigTests.cpp
├── EmuTests/Z80CardTests.cpp, ZRamTests.cpp     # machine tests, in MachineTests.vcxproj
└── UiTests/SlotCardsTests.cpp, HardwarePageTests.cpp

ScenarioTests/CpmBootTests.cpp, Z80ExerciserTests.cpp
scripts/GenerateZ80Vectors.py, RunHarteTests.ps1 -Cpu z80, RunZ80Exercisers.ps1
```

**Structure Decision**: The Z80 goes in `CassoCore` beside the 6502, because it is a CPU and depends on nothing in the Apple II. Everything Apple-specific goes in `CassoEmuCore`. The Z-RAM Ultra's files go under `Apple2c/` because only the //c has the board.

## Design

### Z80

- `CpuZ80` implements `ICpu`. `Step` executes one instruction, or one interrupt acceptance, and returns its T-states. `GetCycleCount` is the T-state total.
- Instructions are decoded by the opcode's bit fields (the x, y, z, p, q fields of the published decoding scheme), not by a table of one handler per opcode. Flag results come from `Z80Alu`.
- The internal WZ register and the Q latch are modeled, because the vectors check bits 3 and 5 of F after `BIT n,(HL)`, `SCF`, and `CCF`, which depend on them.
- `IZ80DebugInfo` returns and sets every register. The test harness uses it now. A Z80 debugger would use it later.

### Passing control

- `Z80Card` is a `MemoryDevice` on its control page. Its `Write` flips `m_isZ80Active`. Its `Read` returns the floating-bus value.
- `Z80Card` implements `ICoprocessor`: `IsActive`, `Step` (returns machine cycles), and `Reset`.
- `MachineHost::StepOne` calls the coprocessor's `Step` when one is installed and active, and the 6502's otherwise. The rest of `StepOne` (the accelerator scale, `AddCycles`, and the device ticks) runs on the returned cycles in both cases.
- The write that passes control is the last bus access of the instruction on both processors (`STA abs` on the 6502, `LD (HL),A` on the Z80), so finishing the instruction and switching at the next `StepOne` matches the hardware.
- `Step` converts the instruction's T-states to Apple cycles. For a SoftCard the part of a cycle left over counts toward the next instruction. For a Z-RAM it's dropped.
- The 6502's interrupt lines are not touched while the Z80 runs. They stay asserted in `InterruptController`, and the 6502 takes them on its first step.

### Memory

- `Z80Card::ReadMemory` and `WriteMemory` call `MemoryBus::ReadByte` and `WriteByte` with `Z80AddressMap::ToApple (address)`. The language card, the MMU, soft switches, and slot cards don't need a change.
- On a //c the control page is firmware ROM. How a second device observes writes to a ROM page is research item R7.

### Z-RAM Ultra memory

- `Apple2eMmu` gets a set of 64 KB banks and `SelectAuxBank`. Bank 0 is the existing auxiliary buffer. Selecting a bank changes the buffer that every auxiliary mapping uses and rebinds the page table, as a banking soft switch does today.
- Video reads bank 0 through a separate accessor, whichever bank is selected.
- `ZRam` handles the $C073 write, then lets the paddle strobe proceed.
- The //e's RamWorks (issue 104) can use the same bank set with a //e setting. That setting is not part of this feature.

### Clock

- `Oki6242` has the sixteen registers, the status bits of register D, and the three-write counter. It reads time through the time-source interface the ThunderClock and no-slot clock use.
- `ZRam` merges the clock's nibble into reads of $C060-$C06F.

### Settings

- Slot device token `softcard`. Machine keys `zramModel` (0 to 4) and `zramKB`. See [contracts/settings.md](contracts/settings.md).
- The Slots tab lists the SoftCard with the other add-on cards, in one slot at a time.
- The //c's Machine tab gets a model list and a size list. The size list is hidden for None.

### Boot check

- `UnemulatedHardware::Find` stops returning the Z80 reason for a CP/M system disk.
- The boot check builds a machine with a Z80 card for a disk `IsCpmSystem` accepts: a //e with a SoftCard, or a //c with a Z-RAM Ultra 3 when the check is for a //c.
- `BootProbe::Judge` reports booted for a text screen whose last line is a CP/M prompt.

### Premium SoftCard IIe

- `PremiumSoftCard`, in `CassoEmuCore/Machines/Apple2/Apple2e/`, has the register, a `CpuZ80`, and the 1 KB under the text page. It implements `IZ80Bus` over the MMU's auxiliary buffer, the bus's I/O observer for the write to $C07E, and a new `IParallelProcessor`.
- `IParallelProcessor::Advance (machineCycles)` is called by `MachineHost::StepOne` after `AddCycles`, with the cycles of the instruction that just ran. The card adds 6,000,000 units of credit for each cycle and runs Z80 instructions while the credit is positive, at 1,020,484 units for each T-state. A stopped Z80 has no credit.
- After each Z80 instruction the card compares bit 7 of I with its value before the instruction, and stops the Z80 on a change from 0 to 1.
- `Apple2eMmu` gets three settings that the card changes on a register write: the inverted address, a page that every auxiliary read outside the text page returns while the Z80 runs, and the auxiliary language card's memory inside the auxiliary buffer at $C000, so that the buffer is the Z80's address space. The page has I in every byte, and the card fills it when I changes.
- Settings: machine key `auxCard`, and an auxiliary slot row on the //e's Slots tab.
- Boot check: a machine id suffix for a //e with the card, used for a disk `UnemulatedHardware::IsPremiumSoftCard` accepts. `BootProbe::kpszNoPremiumSoftCard` is removed. `ThumbnailRecord::kVersion` becomes 4, and a version 3 record is checked again.

### Z80 debugging

Status: approved by the owner 2026-12-30. The decisions are at the end.

#### One instruction for each step

- Every call of `MachineRunner::StepOne` runs one instruction of one processor. That is already so for a SoftCard and a Z-RAM. It becomes so for the Premium SoftCard IIe.
- `PremiumSoftCard::Advance` ran several Z80 instructions after each 6502 instruction, inside the 6502's step. Now `Advance` only adds the credit. `IParallelProcessor` gets `IsDue`, which is true while the Z80 runs and its credit is positive, and `Step`, which runs one instruction. `MachineRunner::StepOneParallel` calls it and returns 0 machine cycles. The card isn't an `ICoprocessor`, because a //e can have a SoftCard in a slot at the same time.
- The order of the instructions is the same as today: a 6502 instruction, then Z80 instructions until the credit is used. The CP/M 2.25 boot test and the timing tests check that.
- With this, a history position, a hook call, and a trace entry are each for one instruction of one processor, on every card. Nothing in the debugger needs a second way to stop inside a step.
- `ICoprocessor` and `IParallelProcessor` get `GetZ80`, which returns the card's `IZ80DebugInfo`. A SoftCard or a Z-RAM is exclusive (one processor at a time), and the Premium SoftCard IIe isn't (both run). On a //e with both cards, the debugger's Z80 is the SoftCard's while it has the bus, then the Premium SoftCard IIe's while it runs, and the SoftCard's otherwise.

#### The processors of a machine

- New `enum class DebugProcessor { M6502, Z80 }`, in `Debugger/DebugProcessor.h`.
- `IDebugTarget` gets, each with a default for a target that has no Z80:
  - `HasZ80`, false by default. With false, every other addition is unused and the debugger is as it is today.
  - `GetNextProcessor`: the processor whose instruction the next step runs.
  - `IsZ80Exclusive`, true when the Z80 is an `ICoprocessor`'s.
  - `GetZ80Registers` and `SetZ80Registers`, over `IZ80DebugInfo`. `SetZ80Registers` reports the edit to history as `SetRegisters` does.
- `DebugSession` has the current processor (FR-058). At each stop it is set to `GetNextProcessor` on an exclusive card. On a Premium SoftCard IIe it is set to the processor of the breakpoint or step that stopped the machine, and a pause sets it to the active processor: the Z80 while it runs, or the 6502 while the Z80 is stopped or waiting for it. The `CPU` command and the window's control change it.
- `DebugCpuKind` gets `Z80`. `GetCpuKind` is the 6502's kind. The kind of the current processor is `DebugSession::GetCurrentCpuKind`.

#### Z80 addresses

- A new memory space with the word `Z80`, for `$0000-$FFFF`, in `GetMemorySpaces`. It is the existing bank prefix mechanism, so `D Z80:0100`, `S Z80:0100:7FFF C3`, and the MCP tools' `bank` argument work with no new syntax.
- On a SoftCard or a Z-RAM, `TryPeek`, `TryPoke`, and `TryPatch` in that space use `Z80AddressMap::ToApple` and then the current view, so the bytes are the ones the Z80 reads. On a Premium SoftCard IIe they use the card's 64 KB.
- An address in a Z80 view is a Z80 address (FR-060). A command with no prefix uses the current processor's addresses, so `U 0100` while the Z80 is current disassembles Z80 address `$0100`. `MAIN:` and the other prefixes select Apple memory.
- `M6502:` is the prefix for the 6502's current view of memory. A `][` or a `][+` has no `MAIN:`, so without it a command can't use a 6502 address while the Z80 is current. The word can't be `6502:`, because `6502:6600` is an address range.
- `Z80:` or `M6502:` before a whole command selects the processor for that line, as in `Z80:R` and `Z80:U 0100`. The MCP tools' `cpu` argument uses it. In Monitor and GSSquared modes the separator is `/`, as for the other prefixes.
- `CPU` displays the current processor, and `CPU 6502` and `CPU Z80` change it. A command that writes 6502 code or uses its stack (`A`, `JSR`, `NOP`, `POP`, `PUSH`) is an error while the Z80 is current.
- `DebugViewCapture` gets a second `DebugMemoryImage` for the Z80 space, taken only when `HasZ80` is true.

#### Disassembler

- `CassoCore/Z80/Z80Disassembler`: `TryDecode (address, bytes)` returns the length, the bytes, the mnemonic and operands in Zilog's form, a kind (plain, jump, conditional jump, call, conditional call, return, conditional return, restart, repeating block, halt), and the target address where the instruction has one.
- It decodes by the same bit fields as `CpuZ80`, covers the undocumented instructions, and has a line for every byte sequence. A `DD` or `FD` before `DD`, `FD`, or `ED` is a one-byte `NOP*` line. Before any other opcode it is part of that instruction's line, even where it changes nothing, because `CpuZ80` runs both in one step. Hex is written with `$`, as in the rest of the debugger.
- The test table is made from Zilog's manual, one row for each opcode, and a second test checks that the length matches the bytes `CpuZ80` fetches for every opcode in the published vectors.

#### The hook

- `DebugHook` gets `ShouldStopBeforeZ80 (Word pc)`, `OnZ80Instruction (Word pc)`, and `ShouldStopAtZ80RunStart (Word pc)`, each with a default that does nothing. `DebugHookFilter` gets `z80Pages`, empty by default.
- `MachineRunner::StepOneCoprocessor` reads the Z80's PC and, when a hook is installed and the PC's page is marked in `z80Pages`, calls `ShouldStopBeforeZ80`. The 6502's functions `StepOneWithHook`, `StepOneAsked`, and `StepOneMoved` don't change, which is how the speed with no Z80 card stays where it is (FR-069).
- `HasPendingStop` is shared, for a memory breakpoint hit during an instruction of either processor.

#### Breakpoints

- `Breakpoint` gets `processor`, `M6502` by default. A saved breakpoint for the Z80 is a line with the prefix, such as `Z80:BP 0100`, and a line with no prefix is the 6502's, whichever processor is current when it is loaded (FR-061). In the channel's replies, a breakpoint, a stop, and a hit have `"cpu": "z80"` for the Z80 and no key for the 6502.
- `BreakpointTable` gets a second address bitmap for Z80 breakpoints. `IsAddressHit` and `TryMatchBeforeInstruction` have Z80 versions, so the 6502's check is the same one load.
- `BP 0100` sets a breakpoint for the current processor. `BP Z80:0100` and `BP M6502:0100` select the processor whichever is current, and so does `BP MAIN:0100` on a machine with that space. `BPEDIT` changes the processor only when its definition has a prefix. The list and the gutter have the processor for each entry. The dialog has a Processor list for the types that can be for either, starting at the current processor or at an edited breakpoint's, and an edit there can change it.
- The kinds for the Z80 are the address breakpoint, the register condition, and the opcode breakpoint. `BRK`, interrupt, disk, and Applesoft BASIC breakpoints are the 6502's.
- A Z80 opcode breakpoint is one opcode with its prefix: `76`, `CB 46`, `ED B0`, `DD 21`, `FD 21`, `DD CB 46`, or `FD CB 46`. For the last two the opcode is the fourth byte of the instruction. `Z80Opcode` has the prefix and the opcode, reads them from an instruction's bytes, and finds the opcodes of a mnemonic. `BreakpointTable` reads the instruction's bytes only while an enabled entry is for a Z80 opcode, and compares both parts. `Z80:BRKOP ED B0` or `Z80:BRKOP LDIR` sets one, or `BRKOP` with no prefix while the Z80 is the current processor. The Breakpoint dialog's opcode field takes the same text when the processor is the Z80.
- In a condition, a log message, and an action, a register is one of the breakpoint's processor. The Z80's are `A F B C D E H L`, `AF BC DE HL`, `AF' BC' DE' HL'`, `IX IY SP PC`, `I R`, `IM`, `IFF1`, `IFF2`, and the flags `F.S F.Z F.H F.P F.N F.C`. `X`, `Y`, and `P` in a Z80 condition are an error, reported once as for any condition that can't be evaluated.
- A memory breakpoint stops for either processor (FR-062). It is stored and listed at the address it was set with, 6502 or Z80, and its condition uses that processor's registers. `ProcessorAddress` has both processors' addresses of an accessed byte, and the breakpoint is compared with the one of its processor. On a SoftCard or a Z-RAM every byte has both, so a breakpoint at either address stops for the same accesses.
- On a Premium SoftCard IIe a `Z80:` address is in auxiliary memory, and the card reports its reads and writes to the watch sink, because they don't go through `MemoryBus`. A 6502 access has a Z80 address while the soft switches select that memory. The Z80's accesses don't have a 6502 address, so a breakpoint at a 6502 address there stops only for the 6502.
- `Z80AccessPredictor` runs the next Z80 instruction on a second `CpuZ80` over a bus that stores nothing, and returns the reads and writes, for a memory breakpoint that stops before the access.
- `StopEvent` gets `processor`, so the stop text and the channel's reply have the processor that ran the instruction.

#### Steps

- `Z80StepTracker` finds where a run for the Z80 ends, beside the 6502's code in `RunStopHook`, with separate state: the stack pointer is a `Word`, a call is `CALL`, a conditional `CALL` that is taken, or `RST`, and a return is `RET`, a conditional `RET`, `RETI`, or `RETN`. The kind comes from `Z80Disassembler`.
- A step is for the current processor. Instructions of the other processor during a step over, a step out, or a run to cursor only go to the breakpoints (FR-063).
- Step over on a call, a restart, or a repeating block instruction ends when the Z80's PC is the address after the instruction and the stack pointer is back at its level. A return past inline bytes after the call, and a return that discards the call's return address, end it too. A higher stack pointer alone doesn't, because the BDOS switches to another stack.
- Step into ends before the next instruction of the current processor. On an exclusive card it also ends before the first instruction of the other processor when control passes, and the current processor changes to that one (FR-064). A count of steps into goes on in the other processor's code. A 6502 step into by source line stops there only when the instruction that passed control is on a source line. On a Premium SoftCard IIe the other processor's instructions run through, which is the advance by the time the step took (FR-065). If the current processor stops, as the Z80 does at a load of I, the step ends at the other one's next instruction.
- Step over on the write that passes control runs the other processor's turn and ends at the instruction after the write (FR-064).
- A Z80 step out ends on the stack pointer, as a 6502 step out does where the call-stack record has no frame.
- A step by source line, the step filter, and the C steps are for the 6502. A step from Z80 code is by instruction.
- `RunRequest` gets `processor`, used for `untilPc` and the skip range.

#### Trace

- `CpuTrace::Entry` gets a processor tag in a byte that is padding today, and stays 32 bytes. A Z80 entry has `AF BC DE HL SP IX IY` and a fourth instruction byte in place of the 6502's registers, interrupt tags, and access fields. The alternates, `I`, and `R` aren't in the trace.
- `MachineRunner::StepOneCoprocessor` pushes the entry when the trace is on. `Replayer::MakeStep` makes the same entry for a Z80 position, so the live trace and the one rebuilt from history match (FR-066).
- `ReplayStep` and `TraceRecord` get the processor and the Z80's registers. `TraceRowText` writes a Z80 row with the Z80 disassembly and the register columns `AF BC DE HL SP IX IY`. `TraceFinder` matches the Z80's registers on Z80 rows.
- The rows of the two processors are in one trace, in the order the instructions ran. With a SoftCard or a Z-RAM they are in blocks, because one processor runs at a time. With a Premium SoftCard IIe each 6502 row is followed by the Z80 rows that ran in that instruction's time.
- `TraceEntryFilter` gets a processor choice of both, 6502, or Z80, applied before the skipped routines and the condition. The skipped routines are followed on 6502 rows only, and a Z80 row inside one passes. `TraceRowMap` maps the rows that pass, as it does for a condition today, and `TraceFinder` searches only those rows. A saved trace has the rows the pane lists.
- The Trace pane gets a list labeled "Show:" with "Both processors", "6502" or "65C02", and "Z80". It is hidden when `HasZ80` is false, and the choice is saved with the pane's layout. The labels go to the owner with T084.
- `TraceLookahead` for the Z80 disassembles forward from the PC and ends at the first jump, call, or return that it can't follow without running. It doesn't simulate.

#### History

- Positions are steps of `MachineRunner`, so Z80 instructions have positions today, and with the change above so do the Premium SoftCard IIe's. The keyframes have the Z80's state from T062.
- `ReverseStepper` and `ReverseStopTest` read the processor, PC, and stack pointer from `ReplayStep`, so step back, back over, back out, and reverse run use the Z80 rules above for a Z80 position (FR-067).
- `HistoryRecorder::OnInstructionStart` marks the page of the 6502's PC. For a Z80 step the runner passes the Z80's PC, and its page is marked by the Z80's address. Both processors share the marks, so a reverse run can replay a stretch where only the other processor ran in the page. It never passes over a stretch with a stop in it.

#### Panes

- `DebuggerViewSnapshot` is built for the current processor. For the Z80:
  - Disassembly: lines from `Z80Disassembler` over the Z80 image, with branch arrows from the targets, the breakpoint gutter for Z80 breakpoints, labels and operand names from the Z80's symbols, operand tips, and the effect of the instruction at the PC. No source lines, because the source maps are for 6502 programs (FR-068).
  - Registers: `AF BC DE HL`, `AF' BC' DE' HL'`, `IX IY SP PC`, `I R IM IFF1 IFF2`, each editable, with the changed-value color from a history for each processor.
  - Flags: `S Z Y H X P/V N C`. `Y` and `X` are bits 5 and 3.
  - Stack: words from the Z80's `SP` up, in the Z80 space, with no call annotations.
- The memory panes are Apple addresses as today, and their bank list gets `Z80`.
- Call Stack has the current processor's frames.
- Source, Applesoft BASIC, C, and the soft registers are as for a 6502 stop outside such a program (FR-068).
- There is one of each pane, and it changes with the current processor. On a machine with a Z80 the title of the Disassembly, Registers, Flags, Stack, and Call Stack panes has the processor, as "Disassembly - Z80", and the addresses in them have no prefix. A second set of panes for the other processor is not in this feature.
- A list with rows of both processors, the Breakpoints pane, the Trace pane, and the Symbols pane, gets a "CPU" column with "6502" or "65C02", or "Z80". The column is hidden when `HasZ80` is false.
- In text, a Z80 address always has the `Z80:` prefix and a 6502 address doesn't: the console's output, a stop's message, the status bar, a breakpoint's log message, and the channel's replies. With no Z80 card the text is the same as today.
- The control: the current processor, "6502" or "65C02", or "Z80", on the debugger's status bar. A click opens a menu of the two. It is hidden when `HasZ80` is false. A command in the Debug menu and a key change it too. The control's tip has the processor that runs next, when that is the other one. The labels go to the owner with T084.

#### Console and channel

- `CPU` prints the current processor. `CPU Z80` and `CPU 6502` change it. On a machine with no Z80 card, `CPU Z80` is an error.
- `R` prints and sets the current processor's registers. The Z80's lines are the same in the AppleWin, GSSquared, and Monitor styles, because none of the three has a form for them.
- The MCP tools `registers`, `set_registers`, `disassemble`, `step`, `set_breakpoint`, and `list_breakpoints` get an optional `cpu` argument of `6502` or `z80`, and their replies have `cpu`. With no argument they use the current processor.

#### Diagnostics

- `Z80Card`, `ZRam`, and `PremiumSoftCard` implement `IDiagnosticsProvider`: which processor has control, the turns and instructions of each, the control page, the Z-RAM's bank register and clock registers, and the Premium card's register.

#### Symbols

- `DebugSession` gets a second `SymbolTable` for Z80 addresses. The console's symbol commands, the Symbols pane, the Add symbol dialog, and a name in an expression use the table of the current processor. A name in a breakpoint's condition uses the table of the breakpoint's processor.
- The Z80's table has a built-in set for CP/M's page zero and entry points: `WBOOT` 0000, `IOBYTE` 0003, `CDISK` 0004, `BDOS` 0005, `FCB` 005C, `FCB2` 006C, `DBUFF` 0080, and `TPA` 0100. The entries of the BIOS jump table are added while page zero has CP/M's jumps at 0000 and 0005, from the address in the first one: `BOOT`, `WBOOTE`, `CONST`, `CONIN`, `CONOUT`, `LIST`, `PUNCH`, `READER`, `HOME`, `SELDSK`, `SETTRK`, `SETSEC`, `SETDMA`, `READ`, `WRITE`, `LISTST`, and `SECTRAN`. The second entry is `WBOOTE`, as in the sample BIOS in the CP/M 2.2 Alteration Guide, because `WBOOT` is the jump at 0000.
- `SymbolFileReader` gets the `.SYM` file that Digital Research's MAC, RMAC, and LINK write and Microsoft's L80 can write: pairs of a four-digit hex address and a name. The format was checked against a file from L80 3.43. The disks here don't have MAC, RMAC, or LINK, so their files were checked only against the manuals. A symbol file loaded while the current processor is the Z80 goes into the Z80's table.
- A Z80 symbol file is not looked for beside a disk image. The user loads it.

#### Call stack

- `Z80CallStackRecorder` makes the Z80's frames from the instructions `MachineRunner::StepOneCoprocessor` runs: a frame for `CALL`, a conditional `CALL` that is taken, `RST`, and an interrupt that is taken, removed by a `RET` of any kind when the stack pointer is above the frame's. A `POP` that removes a return address is a break in the list, as it is for the 6502. An `EX (SP),HL` that replaces a return address adds a note to the frame.
- CP/M changes stacks at every BDOS call, so a load of `SP` differs from the 6502's `TXS`. A load above the outermost frame of the current stack is a change to another stack: the earlier frames stay in the list, under a line with the `LD SP` instruction, and are verified. A load into the range of an earlier stack removes the frames of the later ones. A load inside the current stack removes the frames at or below the new `SP`, and a lower load, as compiled code does for its variables, removes nothing.
- `CallStackHistory` and the rebuild job get the processor, so the Z80's stack is right after a step back or a move in the history.
- A frame's text is the Z80 address and the name from the Z80's symbols. A click on a frame goes to that address in the Disassembly pane.
- On a SoftCard or a Z-RAM, the row above the bottom of the Z80's stack is the 6502 store that first passed control after the reset, and the 6502's stack has a row for the Z80 instruction that passed control to the turn that is running. Both have the kind `switch`. The pane lists the current processor's stack.
- With no record, a walk of the stack finds return addresses that have a `CALL` before them. It doesn't look for `RST`, because one-byte matches are too common to trust.

#### Operand tips and instruction effects

- `ShadowZ80` runs one instruction on a copy of the Z80's registers with the machine's Z80 core, over the Z80's memory image, and collects the writes, the reads, and the port accesses without changing the machine, as `ShadowCpu` does for the 6502.
- `Z80CodeAnnotations::GetEffect` writes the effect: the registers and flags that changed, the memory written, a push with its value and return address, and the new `PC` for a jump, a call, or a return. A repeating block instruction has the effect of one repetition.
- An operand tip for a memory operand, `(HL)`, `(BC)`, `(DE)`, `(IX+d)`, `(IY+d)`, `(nn)`, or `(SP)`, has the address, its symbol, and the byte or word there. A tip for a jump or a call has the target and its symbol. A tip for `IN` or `OUT` has the port number only, because a read would change the device.

#### Heat map

- A fetch by the Z80 is counted as an execution at the address its memory is at: the translated Apple address on a SoftCard or a Z-RAM, and auxiliary memory on a Premium SoftCard IIe. Reads and writes are counted there too, and the last writer and reader of an address can be a Z80 instruction. `CpuZ80` reports each access to an `IZ80AccessSink`, which `AccessHeatMap` implements, so the counts are rebuilt from the history as the 6502's are.
- The heat map's bank list gets `Z80`, which lists the same counts in the order of Z80 addresses, with names from the Z80's symbols. Its cells have the Z80's instructions, breakpoints, `PC`, and `SP`, and a click goes to the Z80's disassembly.
- The Premium SoftCard IIe's `$0400-$07FF` is separate memory from the auxiliary text page, so its counts have a separate place.
- The heat columns in the Disassembly pane are at the current processor's addresses.
- `BRKUNINIT` stops for a 6502 read only. A Z80 read of memory that wasn't written is counted and doesn't stop.

#### Not in this feature

- Source lines for Z80 code.

#### Decisions for the owner

1. The Premium SoftCard IIe's Z80 runs one instruction for each machine step, in place of a batch inside the 6502's step.
2. `Z80:` is the address prefix, an address with no prefix is the current processor's, and a register in a condition is one of the breakpoint's processor.
3. The trace has the Z80's main registers and not the alternates, `I`, or `R`.
4. The Z80 gets symbols, a call stack, operand tips, instruction effects, opcode breakpoints, and execution counts in the heat map, which the owner asked for 2026-12-30.
5. The command is `CPU`, and the control on the status bar has no label. The processor is written "Z80" in every label, with no hyphen.
6. The Trace pane's processor list, which the owner approved 2026-12-30: one trace with the rows of both processors, and a "Show:" list to limit it to one.
7. The owner approved the rest 2026-12-30, with one set of panes that changes with the current processor, the processor in the panes' titles, a "CPU" column in the lists with both, and the `Z80:` prefix in text.

## Risks

- **A wrong Z80 flag found late.** The per-instruction vectors run before any card work starts.
- **The //c control page** (R7) and the **unknown facts** in the spec. Each is one constant.
- **The exerciser download** was allowed by the owner (R5).
- **The Premium SoftCard IIe's hardware is inferred from the code on two disks** (R13). The check is that those disks boot and run their programs.
- **A merge of master after `Debugger` lands** will rename call sites in `MachineHost` and the settings pages. The new code touches each in few places.

## Complexity Tracking

No violations to justify.
