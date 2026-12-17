# Tasks: Fast Floppies

**Input**: Design documents from `specs/056-fast-floppies/`
**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/ui.md, quickstart.md

**Tests**: Unit tests with mocks only. Scenario checks are in quickstart.md.

## Phase 1: Setup

- [x] T001 Add `FloppyTurboGovernor.h` and `.cpp` to `CassoEmuCore/Shell/` and the CassoEmuCore project file
- [x] T002 [P] Add `FloppyTurboGovernorTests.cpp` and `RealSpeedDiskListTests.cpp` to the UnitTest project

## Phase 2: Foundational (blocks every story)

- [x] T003 Replace the override bool in `CassoEmuCore/Shell/CpuManager.{h,cpp}` with an `OverrideReason` enum (`None`, `Tape`, `Floppy`); `GetEffectiveSpeedMode` returns Maximum for any reason other than `None`
- [x] T004 Record the bus cycle of each data-latch access in `CassoEmuCore/Machines/Apple2/Common/Disk2Controller.{h,cpp}` and expose `GetLastDataAccessCycle`
- [x] T005 [P] Record the bus cycle of each data-register access in `CassoEmuCore/Devices/Floppy35/Iwm.{h,cpp}` only while the selected device is a 5.25-inch or 3.5-inch floppy drive, not a SmartPort hard drive; expose `GetLastDataAccessCycle`
- [x] T006 Rename `EmulatorShell::ApplyTapeTurbo` to `ApplyLoadTurbo` in `CassoEmuCore/Shell/EmulatorShellCpuThread.cpp` and set the reason from both governors (floppy first)

## Phase 3: User Story 1 - Disks load quickly by default (P1) 🎯 MVP

- [x] T007 [P] [US1] Tests in `UnitTest/FloppyTurboGovernorTests.cpp`: read access inside the window, write access inside the window, outside it, motor on with no access, tape and floppy together, IWM traffic to a //c 5.25-inch drive counts, IWM traffic to a SmartPort hard drive doesn't
- [x] T008 [US1] Implement `FloppyTurboGovernor::ShouldRunAtMaximum` (window `clockSpeed / 10`) in `CassoEmuCore/Shell/FloppyTurboGovernor.cpp`
- [x] T009 [US1] Gather every floppy controller in the machine (Disk II slots, IWM card, //c Plus port, UniDisk 3.5) for `ApplyLoadTurbo`
- [x] T010 [US1] Show "Max" with a floppy or cassette icon in `CassoEmuCore/Shell/Components/ShellStatusBar.cpp` when the override reason is set; add the glyphs to `UnicodeSymbols.h`
- [x] T010a [P] [US1] Tests: status bar speed text and icon for each override reason, with a mock `CpuManager` state
- [x] T011 [US1] Confirm the toolbar speed drop-down and Machine > Speed checkmarks read `GetSpeedMode`, not the effective mode

## Phase 4: User Story 2 - Real speed on request (P1)

- [x] T012 [US2] Add `ui.fastFloppyLoading` (default true) to `CassoEmuCore/Config/UserConfigStore.cpp` and load it in the shell
- [x] T013 [US2] Add the "Fast floppy loading" toggle beside fast tape in `CassoEmuCore/Ui/Settings/DiskPage.{h,cpp}` and its settings state and apply adapter
- [x] T014 [US2] Tests: preference off never returns true; `fastFloppyLoading` defaults to true when absent

## Phase 5: User Story 3 - Programs that keep the drive running (P2)

- [x] T015 [US3] Governor test: motor on through the spindown with no access returns false (FR-002, FR-013)

## Phase 6: User Story 4 - Opt-out per disk or machine (P2)

- [x] T016 [US4] Add `fastFloppies` (default true) to `CassoEmuCore/Core/MachineConfig.{h,cpp}`; the governor returns false when it is off. Test reading the flag, absent and false
- [x] T017 [P] [US4] Tests in `UnitTest/RealSpeedDiskListTests.cpp`: add, remove, lookup, `hasMore` uses the file hash
- [x] T018 [US4] Implement the `ui.realSpeedDisks` list (SHA-256 keys from `DiskIdentity`) in CassoEmuCore config
- [x] T019 [US4] Compute the disk identity at insert and cache `isRealSpeed` on the drive; the governor skips such drives
- [x] T020 [US4] Add the checkable "Load at real speed" item to the drive context menu in `CassoEmuCore/Ui/Chrome/DriveWidget.cpp`

## Phase 7: User Story 5 - Drive sounds while fast (P3)

- [x] T021 [US5] Listen to a fast boot with drive sounds on; if seeks buzz, limit step clicks to one per 10 ms wall-clock in `Disk2AudioSource` and `Floppy35AudioSource` while the override is on

## Phase 8: Polish

- [ ] T022 Run quickstart.md scenarios 1 through 7
- [x] T023 [P] CHANGELOG and README entries (run Check-Prose.ps1)
- [x] T024 `scripts/CheckStyle.ps1 -Mode Tree` and the touched unit tests

## Dependencies

- Phase 2 blocks every story. US1 before US2 through US5. US4's T018 before T019 and T020.
- [P] tasks touch different files.
