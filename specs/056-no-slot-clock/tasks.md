# Tasks: No-Slot Clock

**Input**: Design documents from `specs/056-no-slot-clock/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/cassonsc-driver.md, quickstart.md

**Tests**: Required by the constitution (Principle II). Every new class gets unit tests; booting real ProDOS is a scenario test.

**Rules for every task**: Read `.github/copilot-instructions.md` first. Follow the EHM, alignment, banner, and blank-line rules. Run `scripts/CheckStyle.ps1 -Mode Staged` before each commit.

## Phase 1: Setup

- [X] T001 Add `NoSlotClock.h/.cpp`, `HostClock.h/.cpp` under `CassoEmuCore/Machines/Apple2/Common/`, `CassoNscInstaller.h/.cpp` under `CassoEmuCore/Common/`, and the matching test files `UnitTest/EmuTests/NoSlotClockTests.cpp`, `UnitTest/EmuTests/CassoNscInstallerTests.cpp`, to `CassoEmuCore.vcxproj`, `UnitTest.vcxproj`, and their `.filters` files

## Phase 2: Foundational

- [X] T002 [P] Add `HostTime` (year, month, day, dayOfWeek with 1 = Sunday, hour, minute, second, hundredths) and `HostClock::GetLocalHostTime` (wraps `GetLocalTime`) plus `HostClock::ToSeconds`/`FromSeconds` (seconds since 2000-01-01, day of week derived) in `CassoEmuCore/Machines/Apple2/Common/HostClock.h/.cpp`, with conversion tests in `UnitTest/EmuTests/NoSlotClockTests.cpp`
- [X] T003 Add `NoSlotClock` implementing `IRomWindowHandler` in `CassoEmuCore/Machines/Apple2/Common/NoSlotClock.h/.cpp`: constructor takes `std::function<HostTime()>`; state per data-model.md ("Locked until the 64-bit pattern matches"; pattern bytes $C5 $3A $A3 $5C $C5 $3A $A3 $5C, bit 0 first); address bit 2 set is a read of the next bit returned in data bit 0 with the other bits from the ROM byte passed in, bit 2 clear writes address bit 0; registers are BCD per the data-model table; a complete 64-bit write sets `offsetSeconds` = written time minus host time; `Reset` abandons a partial unlock unless register 4 bit 4 is set; `PowerCycle` clears the offset; `HandlesPage` is true for $C3 and $C8 only. Add `OnInternalRomAccess (Word address, Byte romByte)` returning the byte to the CPU
- [X] T004 Unit tests for T003 in `UnitTest/EmuTests/NoSlotClockTests.cpp` with a fake time source: locked reads return ROM; wrong bit restarts the pattern; full pattern then 64 reads returns the BCD registers of the fake time; written time produces the offset and later reads advance with the fake clock; reset abandons a partial unlock; reset with register 4 bit 4 set doesn't; power cycle clears the offset; year 2026 reads as $26; hundredths and day of week
- [X] T005 Add `CxxxRomRouter::SetClockHandler (NoSlotClock *)` in `CassoEmuCore/Machines/Apple2/Common/CxxxRomRouter.h/.cpp`: on read and write, when the clock is set, the page is $C3 or $C8, and the address resolves to internal ROM (//c always; //e by INTCXROM, SLOTC3ROM, INTC8ROM as `ResolveByte` decides), pass the access to the clock and return its byte. `GetFastMapReadPtr` returns null for a page the clock handles. The MIG handler is consulted first, as today
- [X] T006 [P] Router tests in `UnitTest/EmuTests/CxxxRomRouterClockTests.cpp`: clock sees $C3xx with INTCXROM on; clock doesn't see $C3xx when slot 3 ROM is mapped; $C8xx only while internal C8 ROM is mapped; //c pages other than $C3 and $C8 keep a fast pointer; //c $C8 page has none with a clock attached

**Checkpoint**: Commit `feat(clock): Add the no-slot clock chip`.

## Phase 3: User Story 1 - ProDOS dates files on a //e or //c (P1)

**Goal**: A //e or //c boots the stock ProDOS 2.4.3 disk and files get the host date.

**Independent test**: Scenario test boots the stock disk with the driver on each of the four machines and finds the injected date in `CATALOG`.

- [X] T007 [US1] Add `noSlotClock` (bool, default true, JSON key `noSlotClock`) to `MachineConfig` following `languageCard` in `CassoEmuCore/Core/MachineConfig.h/.cpp`, with parse and default tests in `UnitTest/EmuTests/MachineConfigTests.cpp`
- [X] T008 [US1] First confirm which machines have the MMU device (enhanced //e, //c, //c Plus definitions); then create the clock in `CassoEmuCore/Shell/MachineBuilder.cpp` for machines with the MMU device when `noSlotClock` is true, owned next to the MMU, attached with `SetClockHandler` before `RebindCxxxInternalRom`; route `Reset`, `SoftReset`, and `PowerCycle` to it. Expose a time-source setter for tests
- [X] T009 [US1] Write `CassoEmuCore/Machines/Apple2/Common/CassoNsc.s` per contracts/cassonsc-driver.md and research.md R7 (relocate to $1000; MACHID checks; probe twice; resident routine of at most 125 bytes with a relocation table; chain to the next system file, found in the directory from the MLI GET_PREFIX call or, with an empty prefix, ON_LINE for DEVNUM, or MLI QUIT; no screen, keyboard, or speaker access). Embed it via `CassoEmuCore/CassoLink/Apple/AppleSources.targets` as `s_kCassoNscSource`
- [X] T010 [US1] Add `CassoNscInstaller` in `CassoEmuCore/Common/CassoNscInstaller.h/.cpp`: `Assemble` returns the driver bytes; `Install (vector<Byte> & image)` writes `CASSONSC.SYSTEM` (type $FF, aux $2000) with `ProDosVolume::Write` and calls `SetStartupProgram ("CASSONSC.SYSTEM")`; installing on a volume that already has the file is a no-op
- [X] T011 [US1] Installer tests in `UnitTest/EmuTests/CassoNscInstallerTests.cpp` on an in-memory ProDOS volume: the driver assembles and its resident routine is at most 125 bytes; after install the first system entry is `CASSONSC.SYSTEM` and `BASIC.SYSTEM` follows it; a second install changes nothing
- [X] T012 [US1] Call the installer from `CassoEmuCore/AssetBootstrap.cpp` after the stock ProDOS 2.4.3 download, and for an existing copy whose SHA-256 matches the catalog's pinned hash; leave any other copy alone. Test the decision with a fake file store in `UnitTest/EmuTests/AssetBootstrapTests.cpp`
- [X] T013 [US1] Scenario test `ScenarioTests/NoSlotClockBootTests.cpp`: install the driver on the stock disk in memory, boot it on Apple2e, Apple2eEnhanced, Apple2c, and Apple2cPlus with a fixed time source, and assert `CATALOG` contains that date; save a file and assert its creation date. Done by reading the date ProDOS stores after `CREATE`, since CATALOG shows file dates, not the current date. The test machines run with video timing: ProDOS's //c memory card probe waits on the floating bus

**Checkpoint**: Commit `feat(clock): Date ProDOS files on the //e and //c`.

- [X] T021 [US1] Install the driver on the stock ProDOS 1.0.1 User's Disk after download and on a byte-identical cached copy, in `CassoEmuCore/AssetBootstrap.cpp`. The `.dsk` file is in DOS sector order, so `CassoNscInstaller::PatchStockDisk` takes the file's sector order
- [X] T022 [US1] Install the driver on a new bootable ProDOS disk for the Apple II in `CassoEmuCore/Machines/Apple2/Common/BlankDiskBuilder.cpp`, after the boot files; not on a disk that boots only the Apple ///
- [X] T023 [US1] Tests: `PatchStockDisk` on a DOS-order disk; a new bootable ProDOS disk lists `CASSONSC.SYSTEM` first and an Apple /// only disk doesn't; a scenario test boots the patched User's Disk on a //e and reads the clock
## Phase 4: User Story 2 - The stock disk boots normally without a clock (P1)

**Goal**: The driver is silent and harmless on machines without the clock.

**Independent test**: Boot the patched stock disk on a II+ and on a //e with the clock off; BASIC starts and nothing extra is on screen.

- [X] T014 [US2] Extend `ScenarioTests/NoSlotClockBootTests.cpp`: II+ and a //e with `noSlotClock` false boot to BASIC with the screen matching an unpatched boot apart from the date; catalog dates are blank. Done by checking MACHID and the date after `CREATE`. The II+ has a language card, which ProDOS 2.4.3 requires
- [X] ~~T015 [US2] Scenario test in the same file: with a clock driver already installed (MACHID bit 0 set by a stub system file ahead of `CASSONSC.SYSTEM`), the driver leaves DATETIME alone~~ Dropped: Casso adds the driver only to disks it supplies or creates, and none of them has another clock driver

**Checkpoint**: Commit `test(clock): Boot the stock disk without a clock`.

## Phase 5: User Story 3 - Turn the clock off (P2)

**Goal**: A Hardware page checkbox turns the clock off after a restart.

**Independent test**: Settings state tests and a by-hand check on the Hardware page.

- [X] T016 [US3] Add `noSlotClock` to the settings JSON read, write, compare, and preserve paths in `CassoEmuCore/Ui/Settings/SettingsJson.cpp`, and to `SettingsPanelState` with a setter that marks a restart required, following `languageCard` and `SetHardwareEnabled`
- [X] T017 [US3] Add the "No-slot clock" checkbox row to `CassoEmuCore/Ui/Settings/HardwarePage.cpp`, shown only for machines with the MMU device, following the mouse row
- [X] T018 [US3] Tests in `UnitTest/UiTests/SettingsPanelStateTests.cpp`: default on; toggling marks dirty and restart required; round trip through JSON; row absent for Apple2Plus and Apple3

**Checkpoint**: Commit `feat(settings): Add a no-slot clock checkbox`.

## Phase 6: Polish

- [ ] T019 Add a CHANGELOG entry under `[Unreleased]` and a README line for the clock and driver
- [ ] T020 Run `scripts/CheckStyle.ps1 -Mode Tree`, the full unit suite, and the scenario suite; run quickstart.md by hand on a Debug build

## Dependencies

- T001 before everything. T002 before T003; T003 before T004, T005, T008. T005 before T006.
- US1: T007 before T008; T009 before T010; T010 before T011, T012, T013; T008 before T013.
- US2 needs US1. US3 needs T007 only.

## Parallel opportunities

- T002 and T009 (C++ time code and 6502 source) are independent.
- After Phase 2: T009-T011 (driver) and T016-T018 (settings) touch separate files.

## Implementation strategy

Phases 2 and 3 deliver the feature. Phase 4 checks the stock disk on every machine. Phase 5 adds the switch. Commit at each checkpoint.
