# Implementation Plan: Memory Expansion Card

**Branch**: `claude/memory-expansion-93-b69de5` | **Date**: 2026-12-21 | **Spec**: [spec.md](spec.md)

## Summary

Add one device, `MemoryExpansionCard`, with the four registers and the memory. On the //c machines the machine builder puts it at $C0C0 with no firmware. On the slot machines it also has a slot ROM page and an expansion ROM window, filled from a 6502 source file that Casso's assembler builds for the slot. Two settings choose the size.

## Technical Context

**Language/Version**: C++ (stdcpplatest, MSVC v145); 6502 assembly for `CassoCore`'s assembler

**Primary Dependencies**: Windows SDK and STL only

**Storage**: `UserPrefs.json` machine settings

**Testing**: `UnitTest` for the registers, firmware, and settings; `ScenarioTests` for real ProDOS boots

**Target Platform**: Windows 10/11, x64 and ARM64

**Constraints**: The firmware fits in the 256-byte slot page plus $C800-$CEFF and runs on a plain 6502. No byte comes from Apple's or Applied Engineering's ROM.

## Constitution Check

| Principle | Status |
|---|---|
| I. Code quality | Rules in `.github/copilot-instructions.md`, checked with `CheckStyle.ps1` |
| II. Testing | Unit tests run without files or a window. ProDOS boots are scenario tests |
| III. UX consistency | Two drop-down lists in the existing pages, sentence case, keyboard reachable |
| IV. Performance | One bus device on an I/O page. No per-cycle work |
| V. Simplicity | Existing expansion ROM, slot, and assembler code is reused |
| VI. Thin exe | Nothing goes in `Casso.exe` |

No violations.

## Source Code

```text
CassoEmuCore/
├── Machines/Apple2/Common/MemoryExpansionCard.h / .cpp       # registers, memory, ROM windows
├── Machines/Apple2/Common/MemoryExpansionFirmware.h / .cpp   # builds the firmware for a slot
├── Machines/Apple2/Common/MemoryExpansion.s                  # 6502 source
├── Core/ComponentRegistry.cpp, Core/MachineConfig.h / .cpp   # device type, size settings
├── Shell/MachineBuilder.cpp                                  # //c device, slot card wiring
└── Ui/Settings/                                              # SlotCards, SlotsPage, HardwarePage, SettingsJson
UnitTest/EmuTests/MemoryExpansionCardTests.cpp, MemoryExpansionFirmwareTests.cpp
ScenarioTests/MemoryExpansionBootTests.cpp, Apple2cSelfTestTests.cpp
```
