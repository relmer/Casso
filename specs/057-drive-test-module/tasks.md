# Tasks: CassoLink drive test

**Input**: Design documents from `specs/057-drive-test-module/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/drive-test-commands.md, quickstart.md

**Tests**: Included. The constitution requires unit tests for new code, and
SC-001 and SC-005 are verified by scenario tests.

**Format**: `[ID] [P?] [Story] Description`. [P] tasks touch different files
and can run in parallel.

Commit at least once per phase. Every module change updates
`CassoEmuCore/CassoLink/Apple/MemoryMap.md` in the same commit.

## Phase 1: Setup

- [ ] T001 Add the module source `CassoEmuCore/CassoLink/Apple/Modules/DriveTest.s` with its header (`'C', 'M', 6, 1`, `PROGVER`, length, CRC) and an empty command dispatch, as `Sider.s` does
- [ ] T002 Add `DriveTest.s` to `CassoEmuCore/CassoLink/Apple/AppleSources.targets` with symbol `s_kDriveTestModuleSource`
- [ ] T003 Add `kDriveTestModuleId = 6`, `kDriveTestModuleVersion = 1`, `GetDriveTestModuleSource`, and `BuildDriveTestModule` to `CassoEmuCore/CassoLink/LinkProgram.h` and `LinkProgram.cpp`, following the Sider module
- [ ] T004 Add `CMDDTSPEED`, `CMDDTSPEEDR`, `CMDDTVERIFY`, `CMDDTTRACK`, `CMDDTSCAN`, `CMDDTSCANR`, `CMDDTRESULTS`, and `CMDDTPAGE` to `CassoLinkCodec::kCommands` in `CassoEmuCore/CassoLink/CassoLinkCodec.h`, and their text in `CassoEmuCore/CassoLink/CassoLinkPacketText.cpp`
- [ ] T005 [P] Add a unit test that assembles the module for every `LinkChip` and checks it fits `kModuleLimit`, in `UnitTest/CassoLink/Diagnostics/DriveTestModuleTests.cpp`

## Phase 2: Foundational

**Blocks every user story.**

- [X] T006 In `DriveTest.s`, add the results area after the code: test id, status (0 running, 1 complete, 2 canceled, 3 write-protected, 4 no disk, 5 no drive), slot, drive, pass, units done (2 bytes), then the test's data, per data-model.md. Document it in `MemoryMap.md`
- [X] T007 In `DriveTest.s`, add `dtsend`, the only routine that sends to the link: it sends a packet and returns at once, whether or not the PC replies (R5, R8)
- [X] T008 In `DriveTest.s`, add `CMDDTRESULTS`: the results area as `CMDDTPAGE` page packets with sequence number, 256 bytes, and CRC-16, then Status
- [X] T009 Verify on the W5100 build that `dtsend` with the socket closed returns without waiting, and fix `Shim.s` or `dtsend` if not. Record the result in research.md R5
- [ ] T010 [P] Add `IAppleDiagnostic` (test id, display name, module id, whether it writes to a disk, `Decode (std::span<const Byte>, DiagnosticReport &)`) in `CassoEmuCore/CassoLink/Diagnostics/IAppleDiagnostic.h`
- [ ] T011 [P] Add `DriveUnderTest` (slot 1 to 7, drive 1 or 2, controller Disk II or IWM, drive type) and `DiagnosticReport` (test id, date and time, `DriveUnderTest`, status, results) with JSON save and load as `.cassodiag`, in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticReport.h` and `.cpp`
- [ ] T012 [P] Add `DiagnosticCatalog`, the list of `IAppleDiagnostic` tests, in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticCatalog.h` and `.cpp`
- [X] T013 Add the requests and replies for the commands in contracts/drive-test-commands.md to `CassoEmuCore/CassoLink/CassoLinkHost.h` and `.cpp`, with module loading through `CMDMODULE` as for the Sider probe
- [X] T014 On connect, when Ready reports module id 6, request `CMDDTRESULTS` before anything else loads, in `CassoEmuCore/CassoLink/CassoLinkSession.cpp`
- [X] T015 Add the "Drive test" item under each connected Apple, and display an empty drive test page for it, in `CassoEmuCore/CassoExplorer/Browser/Preview/CassoLinkPreviewer.cpp` and new `CassoEmuCore/CassoExplorer/Window/DriveTestPage.h` and `.cpp`. The page has a drive picker filled from Ready's drive map, with drive type 5.25-inch
- [X] T016 In `DriveTest.s`, check the selected slot for a Disk II controller or an IWM before any test, and end with status 5 ("no drive") when it has neither. Use the controller's documented signature bytes, and the IWM path on a //c or IIgs (C1, C4)
- [X] T017 While a drive test runs, `CassoLinkHost` sends nothing to the Apple but Cancel; Idle, Label, Log, and block requests wait until the Status arrives (FR-010, C2)
- [ ] T018 [P] Unit tests for `DiagnosticReport` JSON round trip, in memory through the `IFileSystem` fake with no file I/O, and `DiagnosticCatalog`, in `UnitTest/CassoLink/Diagnostics/DiagnosticReportTests.cpp`

## Phase 3: User Story 1, set the drive speed (P1)

**Goal**: A live RPM gauge and 60-second strip chart, accurate to ±0.5 RPM.

**Independent test**: WOZ fixtures of 52,243 and 51,024 bits a track read as 293.0 and 300.0 ± 0.5 RPM.

- [X] T019 [US1] In `DriveTest.s`, add `CMDDTSPEED`: with interrupts off, count cycles from one pass of sector 0's address field to the next with a loop that reads the latch every 32 cycles or less; send `CMDDTSPEEDR` (revolutions, 3-byte cycle total) about once a second through `dtsend`; end with status 4 ("no disk") when no address field is found within 2 revolutions; stop on Cancel or 2 seconds with no byte from the PC, and turn the motor off (R2, FR-011, FR-012, C3)
- [X] T020 [P] [US1] Add `DriveSpeedTest` and `DriveSpeedRun` (readings over the last 60 seconds, RPM from cycles with `TrackMeasures::kCyclesPerMs`) in `CassoEmuCore/CassoLink/Diagnostics/DriveSpeedTest.h` and `.cpp`
- [X] T021 [P] [US1] Add `DxuiStripChart` in `Dxui/Widgets/DxuiStripChart.h` and `.cpp`, drawn only when a value is added
- [X] T022 [US1] Add the speed section to `DriveTestPage`: gauge with the 299 to 301 RPM band, strip chart, Start and Stop, and the message for no disk or an unformatted disk
- [X] T023 [P] [US1] Unit tests for the RPM math and the 60-second window in `UnitTest/CassoLink/Diagnostics/DriveSpeedTestTests.cpp`
- [X] T024 [P] [US1] Add WOZ fixtures of 52,243 and 51,024 bits a track in `UnitTest/Fixtures/CassoLink/DriveTest/`
- [X] T025 [US1] Scenario test, time-limited, in `ScenarioTests/CassoLinkDriveTestTests.cpp`: both fixtures read within 0.5 RPM, the first reading arrives within 3 seconds, and the motor is off after Stop (SC-001)

## Phase 4: User Story 2, format and verify (P2)

**Goal**: A 35 × 16 grid with each failure classified, behind confirmation.

**Independent test**: A WOZ with injected faults reports each one, with its kind, and no others.

- [X] T026 [US2] In `DriveTest.s`, add `CMDDTVERIFY` (drive, first track, last track, pass): check write protection first and end with `ERRPROT`; for each track, format with `p_` routines, write a pattern computed from track, sector, and pass, read each sector back, and store one byte a sector (0 pass, 1 missing, 2 bad address checksum, 3 bad data checksum, 4 data mismatch, `$FF` not tested) plus a capped failure count; send `CMDDTTRACK` after each track; take Cancel between tracks; turn the motor off on end, failure, or Cancel (R3, FR-011)
- [X] T027 [US2] In `DriveTest.s`, add the patterns of research R3a: work backward from the six-bit values on the disk to the sector's data with a running XOR, for dense (`$3F`, written as `$FF`), sparse (values written as two-zero-pair disk bytes), random (16-bit LFSR seeded by track, sector, and pass), and track identity; take the pattern byte from `CMDDTVERIFY` and store it in the results header at offset 5 (FR-006a)
- [X] T028 [US2] In `DriveTest.s`, add the neighbor-track check when bit 7 of the pattern byte is set: after track N passes and N+1 is written, read N again and store result 5, neighbor damage, for a sector that fails only then (FR-006b)
- [X] T029 [P] [US2] Add `TrackVerifyTest` with `VerifySector` and the decoder, totaling failures across passes, in `CassoEmuCore/CassoLink/Diagnostics/TrackVerifyTest.h` and `.cpp`
- [X] T030 [US2] Add the verify section to `DriveTestPage`: the grid, a passes count, a pattern picker with track identity as the default, a neighbor-track check box off by default, and a confirmation whose default button is Cancel; nothing is sent until the user confirms (FR-004)
- [X] T031 [US2] Add the summary of passed sectors and the list of failures to `DriveTestPage`
- [X] T032 [P] [US2] Unit tests for the decoder and the totals in `UnitTest/CassoLink/Diagnostics/TrackVerifyTestTests.cpp`
- [X] T033 [P] [US2] Add a WOZ fixture with a missing sector, a bad address checksum, and a bad data checksum on chosen tracks, built with `DiskFieldFormat`, in `UnitTest/Fixtures/CassoLink/DriveTest/`
- [X] T034 [US2] Scenario tests in `ScenarioTests/CassoLinkDriveTestTests.cpp`: a clean disk passes, the fault fixture reports exactly its faults (SC-005), a write-protected disk ends before writing, each pattern's track in the WOZ has the disk bytes of research R3a and reads back, the neighbor-track check passes on a clean disk, and a pass finishes in under 3 minutes of emulated time (SC-003)

## Phase 5: User Story 3, quarter-track scan (P3)

**Goal**: A heat map of 140 positions with off-center and slip findings, without writing.

**Independent test**: A WOZ with data on track + 0.25 flags that track.

- [X] T035 [US3] In `DriveTest.s`, add `CMDDTSCAN` (drive, first position, last position): at each position read one revolution and count valid nibbles divided by 32, `D5 AA 96` prologues, and good address fields, with a flags byte; odd positions use the capture module's two-phase method; end by stepping back to track 0 and reading it again; send `CMDDTSCANR` every 4 positions; turn the motor off on end, failure, or Cancel (R4, FR-011)
- [X] T036 [P] [US3] Add `QuarterTrackScan` with `QuarterTrackSample` (strength 0 to 1) and `QuarterTrackFinding` (off-center track, track 0 mismatch) in `CassoEmuCore/CassoLink/Diagnostics/QuarterTrackScan.h` and `.cpp`
- [X] T037 [P] [US3] Add `DxuiHeatMap` in `Dxui/Widgets/DxuiHeatMap.h` and `.cpp`
- [X] T038 [US3] Add the scan section to `DriveTestPage`: the heat map and the list of findings
- [X] T039 [P] [US3] Unit tests for strength and findings in `UnitTest/CassoLink/Diagnostics/QuarterTrackScanTests.cpp`
- [X] T040 [P] [US3] Add WOZ fixtures with data on whole tracks only and with one track on + 0.25, in `UnitTest/Fixtures/CassoLink/DriveTest/`
- [X] T041 [US3] Scenario tests in `ScenarioTests/CassoLinkDriveTestTests.cpp`: the whole-track fixture has no findings, the + 0.25 fixture flags its track, the disk image after the scan matches the image before it (FR-007), and the scan finishes in under 5 minutes (SC-004)

## Phase 6: User Story 4, capture a raw track (P4)

**Goal**: One position saved as a WOZ that Casso's disk tools open.

- [X] T042 [P] [US4] Add `TrackCaptureTest`, which runs the capture module at a position and builds a version 2 WOZ with that one track through the existing WOZ writer, in `CassoEmuCore/CassoLink/Diagnostics/TrackCaptureTest.h` and `.cpp`
- [X] T043 [US4] Add the capture section to `DriveTestPage`: a track and quarter picker, Capture, and Save
- [X] T044 [US4] Scenario test in `ScenarioTests/CassoLinkDriveTestTests.cpp`: a captured track matches the fixture's nibbles for that track and opens in Casso's disk tools

## Phase 7: Dropped link and later diagnostics

- [X] T045 Scenario test in `ScenarioTests/CassoLinkDriveTestTests.cpp`: drop the link during a verify and a scan, reconnect, and check the results match an uninterrupted run (FR-012); drop it during a speed test and check the motor is off
- [X] T046 Scenario tests, time-limited, that run US1 to US3 on three machines: a //e with a Disk II controller in slot 6, a //c through its IWM, and a IIgs through its IWM. A slot with no controller ends with status 5 (FR-002, C1)
- [X] T047 Scenario test: a second copy of Casso Explorer that connects to the same Apple during a test fails to connect, because of CassoLink's single-connection check, and the test finishes. If CassoLink has no such check, record the gap in research.md (C6)
- [X] T048 Scenario test: after each test ends, fails, or is canceled, a disk read over CassoLink works without reconnecting (SC-006)
- [X] T049 Add Save report to `DriveTestPage` for each test, through `DiagnosticReport` (FR-014)
- [X] T050 Add a unit test that registers a fake second diagnostic in `DiagnosticCatalog` and checks it is listed, found, and decoded with no change to the drive test classes (FR-017). The page lists the four drive tests directly; a later diagnostic such as a memory test gets its own page, in `UnitTest/CassoLink/Diagnostics/DiagnosticCatalogTests.cpp`

## Phase 8: Polish

- [ ] T051 Tab through every control on `DriveTestPage` in each state, in the emulator (FR-015)
- [X] T052 Run `scripts/CheckStyle.ps1 -Mode Tree` and fix every finding. Check that `DriveTest.s` cites only Apple's documentation and Sather's *Understanding the Apple IIe* for its hardware facts (FR-013, C7)
- [ ] T053 Run the quickstart on the owner's //c: speed, format and verify on a scratch disk, and a scan of a commercial disk. Time a speed adjustment from 295 to inside 299 to 301 RPM with the page alone, which must take under 5 minutes (SC-002, C9)
- [ ] T054 Add the drive test to `CHANGELOG.md` and `README.md`

## Dependencies

- Phase 1 → Phase 2 → each story. US1 to US4 are independent of each other after Phase 2.
- Phase 7 needs US1 to US3. Phase 8 is last.
- MVP: Phases 1, 2, and 3 (the speed test).

## Parallel examples

- Phase 2: T010, T011, T012, and T018 together.
- US1: T020, T021, T023, and T024 together, then T022 and T025.
- US2: T029, T032, and T033 together.
- US3: T036, T037, T039, and T040 together.
