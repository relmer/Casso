# Tasks: Memory Expansion Card

**Input**: plan.md, spec.md, research.md, data-model.md, contracts/firmware.md

## Phase 1: The card (FR-001 to FR-005)

- [x] T001 Add `MemoryExpansionCard` in `CassoEmuCore/Machines/Apple2/Common/MemoryExpansionCard.h/.cpp`: registers, byte rollover, enable latch, sizes, reset and power cycle
- [x] T002 Unit tests in `UnitTest/EmuTests/MemoryExpansionCardTests.cpp`: each register, rollover on write and on advance, wrap, reads past the end, the high nibble, the latch, reset, and power cycle

## Phase 2: Firmware (US2, FR-008 to FR-011)

- [x] T003 Write `MemoryExpansion.s` and `MemoryExpansionFirmware.h/.cpp` to contracts/firmware.md
- [x] T004 Unit tests in `UnitTest/EmuTests/MemoryExpansionFirmwareTests.cpp` that run the firmware on a 6502 for every slot: ID bytes, no 65C02 opcode, format of a blank card, no format of a valid volume, every ProDOS and SmartPort call and error, and startup with and without a boot block

## Phase 3: Machines (US1, US2, FR-006, FR-007)

- [x] T005 Register `memory-expansion` in `ComponentRegistry.cpp` and wire it in `MachineBuilder.cpp`
- [x] T006 Add `memoryExpansionKB` and `SlotConfig::memoryKB` to `MachineConfig`, with tests
- [x] T007 Create the //c and //c Plus device at $C0C0 when the size isn't 0

## Phase 4: Settings (US3, FR-012, FR-013)

- [x] T008 Offer the card in `SlotCards.cpp` on the slot machines and save its size in `SettingsJson.cpp`, with tests
- [x] T009 Display the size list on the Slots tab with the existing count list
- [x] T010 Add the "Memory expansion" list to the Machine tab on the //c machines, with state and round-trip tests

## Phase 5: Proof under ProDOS (SC-001 to SC-004)

- [x] T011 `ScenarioTests/MemoryExpansionBootTests.cpp`: boot ProDOS on the //c, //c Plus, ][+, and //e; check the device list, the volume, its free blocks, a saved file, a file after a reset, and a boot with the memory off

## Phase 6: //c self-test (US4, FR-014)

- [x] T012 Reset both //c models with both apple keys down in `ScenarioTests/Apple2cSelfTestTests.cpp`, check the result with and without expansion memory, fix a failure, and record the result in research.md

## Phase 7: Finish

- [x] T013 Tab through both settings pages
- [x] T014 CHANGELOG and README
- [x] T015 Merge master, analysis build, touched tests, scenario classes, tree style check

## Dependencies

T001 before T003 and T005. T003 before T004. T005 to T007 before T011. T006 before T008 to T010.
