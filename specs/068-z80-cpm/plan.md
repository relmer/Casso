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

- `UnemulatedHardware::Find` stops returning the Z-80 reason for a CP/M system disk.
- The boot check builds a machine with a Z80 card for a disk `IsCpmSystem` accepts: a //e with a SoftCard, or a //c with a Z-RAM Ultra 3 when the check is for a //c.
- `BootProbe::Judge` reports booted for a text screen whose last line is a CP/M prompt.

### Premium SoftCard IIe

- `PremiumSoftCard`, in `CassoEmuCore/Machines/Apple2/Apple2e/`, has the register, a `CpuZ80`, and the 1 KB under the text page. It implements `IZ80Bus` over the MMU's auxiliary buffer, the bus's I/O observer for the write to $C07E, and a new `IParallelProcessor`.
- `IParallelProcessor::Advance (machineCycles)` is called by `MachineHost::StepOne` after `AddCycles`, with the cycles of the instruction that just ran. The card adds 6,000,000 units of credit for each cycle and runs Z80 instructions while the credit is positive, at 1,020,484 units for each T-state. A stopped Z80 has no credit.
- After each Z80 instruction the card compares bit 7 of I with its value before the instruction, and stops the Z80 on a change from 0 to 1.
- `Apple2eMmu` gets three settings that the card changes on a register write: the inverted address, a page that every auxiliary read outside the text page returns while the Z80 runs, and the auxiliary language card's memory inside the auxiliary buffer at $C000, so that the buffer is the Z80's address space. The page has I in every byte, and the card fills it when I changes.
- Settings: machine key `auxCard`, and an auxiliary slot row on the //e's Slots tab.
- Boot check: a machine id suffix for a //e with the card, used for a disk `UnemulatedHardware::IsPremiumSoftCard` accepts. `BootProbe::kpszNoPremiumSoftCard` is removed. `ThumbnailRecord::kVersion` becomes 4, and a version 3 record is checked again.

## Risks

- **A wrong Z80 flag found late.** The per-instruction vectors run before any card work starts.
- **The //c control page** (R7) and the **unknown facts** in the spec. Each is one constant.
- **The exerciser download** was allowed by the owner (R5).
- **The Premium SoftCard IIe's hardware is inferred from the code on two disks** (R13). The check is that those disks boot and run their programs.
- **A merge of master after `Debugger` lands** will rename call sites in `MachineHost` and the settings pages. The new code touches each in few places.

## Complexity Tracking

No violations to justify.
