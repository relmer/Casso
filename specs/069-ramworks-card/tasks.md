# Tasks: RamWorks Auxiliary-Slot Memory Card

**Input**: [spec.md](spec.md), [plan.md](plan.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/)

**Tests**: Required by the spec. Write each story's tests with its code, and check that each fails with the code it tests disabled.

Paths under `CassoEmuCore/` are given without that prefix. New files also go in the project files.

## Phase 1: Setup

- [x] T001 Update `spec.md` and `research.md` with the owner's decisions and the design review
- [x] T002 Run `scripts/FetchRoms.ps1 -Fixtures`, build with `scripts/Build.ps1`, and record the //e boot and memory tests' results in `research.md` as the baseline

## Phase 2: Foundational - Auxiliary banks

- [x] T003 Copy the banking code for `Apple2eMmu` and `LanguageCard` from `claude/z80-cpm-debugger` (research R4), and route auxiliary accesses in `Machines/Apple2/Apple2e/Apple2eMmu.cpp` through a read pointer and a write pointer
- [x] T004 Add `SelectAuxRam` to `Machines/Apple2/Common/LanguageCard.cpp` and use it in `SelectBank4K`, `SelectMainHigh`, `WriteRam`, and `GetWriteTarget`
- [x] T005 Add `SetAuxBanks` and `SelectAuxBank` to `Apple2eMmu`, with the $FF and scratch buffers for a bank that isn't installed, and the banks other than 0 in one allocation (FR-003, FR-007)
- [x] T006 Fill the banks and select bank 0 in `Apple2eMmu::OnPowerCycle`, from one copy of the `Prng` used for every bank in turn (FR-008, FR-015, FR-019)
- [x] T007 Run the MMU and language card tests with no banks set, and compare with the baseline (FR-014)

## Phase 3: User Story 1 - Run software that uses a RamWorks (P1)

**Independent test**: a guest program finds the banks in the manual's chart at each size.

- [x] T008 [US1] Add `RamWorksCard` in `Machines/Apple2/Apple2e/RamWorksCard.h` and `.cpp`: the sizes, `GetNearestSizeKB`, `GetSizeText`, and the bank numbers for each size (FR-005, FR-006). Add `Apple2eMmu::WriteAuxBankRegister`, and call it from `Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.cpp` for writes to $C071, $C073, $C075, and $C077 (FR-001, FR-002, FR-009)
- [x] T009 [US1] Register the factory as `ramworks` in `Core/ComponentRegistry.cpp`
- [x] T010 [US1] Add `auxCard` and `auxMemoryKB` to `Core/MachineConfig.h` and `.cpp`, and build the card in `Shell/MachineBuilder.cpp` for the //e and enhanced //e only (FR-010)
- [x] T011 [US1] Test in `UnitTest/EmuTests/RamWorksCardTests.cpp`: each switch path in `contracts/bank-register.md` reads and writes only the selected bank, for reads and writes separately
- [x] T012 [US1] Test the register in the same file: every address in $C070-$C07F for reads and writes, the paddle timers, each size's banks, a bank that isn't installed in every path including the language card, main memory after writes to such a bank, a reset, and a power cycle
- [x] T013 [US1] Test the settings in the same file: a missing size, an unlisted size, an unknown `auxCard`, and `auxCard` on another machine
- [x] T014 [US1] Test in `UnitTest/EmuTests/RamWorksGuestTests.cpp` a 6502 program that finds the banks by the manual's method, with the write to $C076, at every size on both machines (SC-001)
- [x] T015 [US1] Test in the same file that 80-column text and double hi-res draw bank 0 with another bank selected (FR-004), and that a program running in one bank can switch to another
- [x] T016 [US1] Test in the same file a //e with both a RamWorks and the slot memory card
- [x] T016a [US1] Test in `UnitTest/EmuTests/RamWorksCardTests.cpp` that a write to the register addresses changes nothing in the MMU without the card (FR-014), and that two banks differ after power-on (FR-019)

## Phase 4: User Story 2 - Choose the card (P1)

**Independent test**: a size picked on the Slots tab is selected after a restart.

- [x] T017 [US2] Load, save, and compare `auxCard` and `auxMemoryKB` in `Ui/Settings/SettingsJson.cpp`, and include them in `SettingsPanelState::RequiresReset`
- [x] T018 [US2] Add both keys to `UserConfigStore::GetCards` in `Config/UserConfigStore.cpp`, and test that they are saved, and removed when the user picks the extended 80-column card
- [x] T019 [US2] Add the "Auxiliary:" row to `Ui/Settings/SlotsPage.cpp` for the //e and enhanced //e, with the size in the Memory list, and rebuild it when the picked machine changes (FR-011)
- [x] T020 [US2] Change the `ramworks` text in `Core/DeviceDisplayNames.cpp` to match the approved strings
- [x] T021 [US2] Test the settings in `UnitTest/UiTests/SlotCardsTests.cpp`: a round trip, no keys for the default, and the restart
- [x] T022 [US2] Test the list with the page's existing tests: its choices, its visibility for each machine, and its place in the tab order

## Phase 5: User Story 3 - Software that doesn't use the card (P1)

**Independent test**: the existing //e tests have the same results with the card installed.

- [x] T022a [US3] Not needed: `TestMachine`'s `configure` callback installs the card
- [x] T023 [US3] Test in `UnitTest/EmuTests/RamWorksGuestTests.cpp` that a //e with the card and one without have the same registers, main memory, bank 0, and screen after the same boot, on both machines (FR-015)
- [x] T024 [US3] Test in the same file that ProDOS's /RAM disk works with the card, and that the ROM's self-test finishes with no error
- [x] T025 [US3] Run every //e boot and memory test, including the scenario suite, with the card installed in every //e by a temporary edit to `TestMachine`. Record the results in `research.md` and discard the edit (SC-002)
- [x] T026 [US3] Measure a benchmark's speed with and without the card, and record both in `research.md` (SC-004)

## Phase 6: User Story 4 - Saved states and rewind (P2)

**Independent test**: a pattern in every bank survives a save and load.

- [x] T027 [US4] Add `SaveAuxBanks` and `LoadAuxBanks` to `Apple2eMmu`, with 16 KB chunks, and `SaveState` and `LoadState` to `RamWorksCard`, with either section order on load (FR-012)
- [x] T028 [US4] Add the card and its size to `Core/MachineCards.cpp` (`Write`, `Splice`, `Compare`, and `Merge`) and to the comparison in `Shell/MachineStateStream.cpp`
- [x] T029 [US4] Test in `UnitTest/EmuTests/RamWorksStateTests.cpp`: a 3 MB round trip (SC-003), a state with another size, a bank that isn't installed as the selected bank, and a keyframe that copies only the written chunk, and a state with no card that has the same bytes as the golden files (FR-018)
- [x] T030 [US4] Test in `UnitTest/EmuTests/MachineCardsTests.cpp` that the text without a card matches the text from before this feature, and that a card or size difference is listed
- [x] T031 [US4] Test that a state file saved before this feature loads, with the //e files in `UnitTest/Fixtures/States`
- [x] T032 [US4] Test in `UnitTest/EmuTests/RamWorksHistoryTests.cpp` that a seek back restores the banks and the selected bank (FR-013)
- [x] T033 [US4] Measure a keyframe's cost with a 3 MB card that isn't written to (SC-005), and its size after a program writes to every bank, against the history's memory limit (SC-007). Record both in `research.md`

## Phase 7: Debugger

- [x] T034 Treat every installed bank as auxiliary memory in `Apple2eMmu::GetRamSource`, `Debugger/DebugMemoryView.cpp`, and the heat map regions in `Debugger/MachineDebugTarget.cpp`, with one range test for the banks other than 0, and measure a benchmark with the heat map on and a 3 MB card (FR-016, FR-017, SC-008)
- [x] T035 Use the selected bank in the AUX, AUXLC1, and AUXLC2 views
- [x] T036 Add the "Aux bank (RamWorks)" row and its tip to `Apple2eMmu::GetDiagnostics`
- [x] T037 Test T034 to T036 in `UnitTest/DebuggerTests/RamWorksDebugViewTests.cpp`, and that a breakpoint at an auxiliary address stops in two different banks (FR-017)

## Phase 8: Third-party software and finish

- [ ] T038 [US1] Request from the owner a disk with RamWorks support. With one, add `ScenarioTests/RamWorksDiskTests.cpp`. Without one, state in the report that SC-006 wasn't checked
- [x] T039 Get the owner's permission to open a window, then check the list and the MMU panel on screen, and Tab through the Slots tab on a //e. A //c has a Ports tab with no auxiliary row
- [x] T040 Run the unit, machine, debugger, and scenario suites, and `scripts/CheckStyle.ps1 -Mode Tree`
- [x] T041 Update `CHANGELOG.md` and `README.md`. The README states that the card is off by default and why
- [x] T042 Draft the closing comment for issue 104 for the owner's approval

## Dependencies

- Phase 2 comes before every other phase.
- US1 and US2 need T010. US3 and US4 need US1. Phase 7 needs US1.
- US2 can be done in parallel with US3 and US4, since it changes the settings files and they don't.
- T038 waits for the owner and blocks only SC-006.

## Implementation Strategy

US1 to US3 are one usable feature: the banks work, the user can turn them on, and other software is unaffected. US4 and the debugger views follow before the feature is offered for merging. Commit once per phase.
