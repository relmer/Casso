# Implementation Plan: RamWorks Auxiliary-Slot Memory Card

**Branch**: `relmer/ramworks-aux-card-b96d59` | **Date**: 2026-12-30 | **Spec**: [spec.md](spec.md)

## Summary

`Apple2eMmu` and `LanguageCard` get the ability to route auxiliary accesses to one of several 64 KB banks. The MMU also has the selected bank. A new device, `RamWorksCard`, has the size, and the MMU is set up with the bank numbers for it. `Apple2eSoftSwitchBank` calls the MMU when software writes to the bank register. A machine setting installs the card, from a row on the Slots tab.

## Technical Context

**Language/Version**: C++ (stdcpplatest, MSVC v145)

**Primary Dependencies**: Windows SDK and STL only

**Storage**: `UserPrefs.json` machine settings, and the saved machine state

**Testing**: `UnitTest` for the MMU, card, settings, and state; `MachineTests` for guest programs; `DebuggerUnitTest` for the debugger's views; `ScenarioTests` for third-party disks, if the owner has one

**Target Platform**: Windows 10/11, x64 and ARM64

**Constraints**: No added cost on an ordinary memory access. No emulator's source code is read. The branch ships after `Debugger` and is never merged to master from here.

## Constitution Check

| Principle | Status |
|---|---|
| I. Code quality | Rules in `.github/copilot-instructions.md`, checked with `CheckStyle.ps1` |
| II. Testing | Unit tests run in memory with no files or window |
| III. UX consistency | One drop-down list on the existing page, sentence case, keyboard reachable |
| IV. Performance | The page table is rebuilt only at a bank switch (SC-004, SC-005) |
| V. Simplicity | One device and one pair of pointers. State, history, and settings use existing code |
| VI. Thin exe | Nothing goes in `Casso.exe` |

No violations.

## Design

### Banking

These functions match `claude/z80-cpm-debugger` (research R4):

| Function | Purpose |
|---|---|
| `Apple2eMmu::SetAuxBanks (banks)` | Allocates the banks with these numbers |
| `Apple2eMmu::SelectAuxBank (bank)` | Routes auxiliary accesses to a bank |
| `Apple2eMmu::SaveAuxBanks`, `LoadAuxBanks` | Save and load the selected bank and the contents |
| `LanguageCard::SelectAuxRam (ram, isWritable)` | Sets the RAM behind the auxiliary side; null is bank 0's |

Two things differ from that branch. The banks are filled from a copy of the `Prng` (R6), and they use 16 KB history chunks (R7). Three functions are added here. Two are for the debugger: one returns the selected bank's number, and the other tests whether an address is in an installed bank. The third, `WriteAuxBankRegister`, is called by `Apple2eSoftSwitchBank` and selects a bank only after `RamWorksCard` turned the register on.

### The card

`RamWorksCard` is a `MemoryDevice` and an `IMachineState`. It has no register and no bank memory. `ComponentRegistry` has its factory under `ramworks`. `MachineBuilder` creates it from the registry when `auxCard` is `ramworks` on a //e, and connects it to the MMU with its size. It goes in the owned devices and not on the bus, because `Apple2eSoftSwitchBank` decodes its addresses. The bus's I/O observer isn't used (research R5).

`Apple2eMmu::OnPowerCycle` fills the banks from one copy of the `Prng` and selects bank 0.

### Settings

`MachineConfig` and `SettingsUiPrefs` get `auxCard` and `auxMemoryKB`. `MachineCards` writes, splices, and compares them as one place, "Auxiliary slot", and `UserConfigStore::GetCards` includes both keys. `MachineStateStream` includes them when it checks whether the cards changed.

### Debugger

`GetRamSource`, `IsAuxPage`, and the heat map treat every installed bank as auxiliary memory. The banks other than 0 are one allocation, so the heat map finds a bank's byte with one range test and not a search of a region per bank (FR-017). Breakpoints are by address, so one at an auxiliary address applies in every bank. AUX, AUXLC1, and AUXLC2 use the selected bank. The MMU panel gets an "Aux bank (RamWorks)" row, only with the card installed.

## Source Code

```text
CassoEmuCore/
├── Machines/Apple2/Apple2e/RamWorksCard.h / .cpp      # size, bank numbers, state section
├── Machines/Apple2/Apple2e/Apple2eMmu.h / .cpp        # banks, selected bank, routing, MMU panel
├── Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.cpp  # register decode
├── Machines/Apple2/Common/LanguageCard.h / .cpp       # auxiliary side by bank
├── Core/ComponentRegistry.cpp, DeviceDisplayNames.cpp # factory, display name
├── Core/MachineConfig.h / .cpp, MachineCards.h / .cpp # settings, a state's cards
├── Shell/MachineBuilder.h / .cpp                      # wiring
├── Shell/MachineStateStream.h / .cpp                  # card comparison
├── Debugger/DebugMemoryView.cpp, MachineDebugTarget.cpp
└── Ui/Settings/                                       # SlotsPage, SettingsJson, SettingsPanelState
UnitTest/EmuTests/RamWorksCardTests.cpp, RamWorksStateTests.cpp    # UnitTest
UnitTest/EmuTests/RamWorksGuestTests.cpp, RamWorksHistoryTests.cpp # MachineTests
UnitTest/DebuggerTests/RamWorksDebugViewTests.cpp                  # DebuggerUnitTest
ScenarioTests/RamWorksDiskTests.cpp                                # if the owner has a disk
```

## Phases

1. Banking in the MMU and language card, then the card and its register (US1).
2. Settings and wiring (US2).
3. Checks that software without RamWorks support is unaffected (US3).
4. Saved state and history (US4).
5. Debugger views.
6. Third-party disks, documentation, and the issue comment.
