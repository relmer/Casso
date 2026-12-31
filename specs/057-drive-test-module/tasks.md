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

- [X] T001 Add the module source `CassoEmuCore/CassoLink/Apple/Modules/DriveTest.s` with its header (`'C', 'M', 6, 1`, `PROGVER`, length, CRC) and an empty command dispatch, as `Sider.s` does
- [X] T002 Add `DriveTest.s` to `CassoEmuCore/CassoLink/Apple/AppleSources.targets` with symbol `s_kDriveTestModuleSource`
- [X] T003 Add `kDriveTestModuleId = 6`, `kDriveTestModuleVersion = 1`, `GetDriveTestModuleSource`, and `BuildDriveTestModule` to `CassoEmuCore/CassoLink/LinkProgram.h` and `LinkProgram.cpp`, following the Sider module
- [X] T004 Add `CMDDTSPEED`, `CMDDTSPEEDR`, `CMDDTVERIFY`, `CMDDTTRACK`, `CMDDTSCAN`, `CMDDTSCANR`, `CMDDTRESULTS`, and `CMDDTPAGE` to `CassoLinkCodec::kCommands` in `CassoEmuCore/CassoLink/CassoLinkCodec.h`, and their text in `CassoEmuCore/CassoLink/CassoLinkPacketText.cpp`
- [X] T005 [P] Add a unit test that assembles the module for every `LinkChip` and checks it fits `kModuleLimit`, in `UnitTest/CassoLink/Diagnostics/DriveTestModuleTests.cpp`

## Phase 2: Foundational

**Blocks every user story.**

- [X] T006 In `DriveTest.s`, add the results area after the code: test id, status (0 running, 1 complete, 2 canceled, 3 write-protected, 4 no disk, 5 no drive), slot, drive, pass, units done (2 bytes), then the test's data, per data-model.md. Document it in `MemoryMap.md`
- [X] T007 In `DriveTest.s`, add `dtsend`, the only routine that sends to the link: it sends a packet and returns at once, whether or not the PC replies (R5, R8)
- [X] T008 In `DriveTest.s`, add `CMDDTRESULTS`: the results area as `CMDDTPAGE` page packets with sequence number, 256 bytes, and CRC-16, then Status
- [X] T009 Verify on the W5100 build that `dtsend` with the socket closed returns without waiting, and fix `Shim.s` or `dtsend` if not. Record the result in research.md R5
- [X] T010 [P] Add `IAppleDiagnostic` (test id, display name, module id, whether it writes to a disk, `Decode (std::span<const Byte>, DiagnosticReport &)`) in `CassoEmuCore/CassoLink/Diagnostics/IAppleDiagnostic.h`
- [X] T011 [P] Add `DriveUnderTest` (slot 1 to 7, drive 1 or 2, controller Disk II or IWM, drive type) and `DiagnosticReport` (test id, date and time, `DriveUnderTest`, status, results) with JSON save and load as `.cassodiag`, in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticReport.h` and `.cpp`
- [X] T012 [P] Add `DiagnosticCatalog`, the list of `IAppleDiagnostic` tests, in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticCatalog.h` and `.cpp`
- [X] T013 Add the requests and replies for the commands in contracts/drive-test-commands.md to `CassoEmuCore/CassoLink/CassoLinkHost.h` and `.cpp`, with module loading through `CMDMODULE` as for the Sider probe
- [X] T014 On connect, when Ready reports module id 6, request `CMDDTRESULTS` before anything else loads, in `CassoEmuCore/CassoLink/CassoLinkSession.cpp`
- [X] T015 Add the "Drive test" item under each connected Apple, and display an empty drive test page for it, in `CassoEmuCore/CassoExplorer/Browser/Preview/CassoLinkPreviewer.cpp` and new `CassoEmuCore/CassoExplorer/Window/DriveTestPage.h` and `.cpp`. The page has a drive picker filled from Ready's drive map, with drive type 5.25-inch
- [X] T016 In `DriveTest.s`, check the selected slot for a Disk II controller or an IWM before any test, and end with status 5 ("no drive") when it has neither. Use the controller's documented signature bytes, and the IWM path on a //c or IIgs (C1, C4)
- [X] T017 While a drive test runs, `CassoLinkHost` sends nothing to the Apple but Cancel; Idle, Label, Log, and block requests wait until the Status arrives (FR-010, C2)
- [X] T018 [P] Unit tests for `DiagnosticReport` JSON round trip, in memory through the `IFileSystem` fake with no file I/O, and `DiagnosticCatalog`, in `UnitTest/CassoLink/Diagnostics/DiagnosticReportTests.cpp`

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

- [X] T051 Tab through every control on `DriveTestPage` in each state, in the emulator (FR-015)
- [X] T052 Run `scripts/CheckStyle.ps1 -Mode Tree` and fix every finding. Check that `DriveTest.s` cites only Apple's documentation and Sather's *Understanding the Apple IIe* for its hardware facts (FR-013, C7)
- [X] T053 Run the quickstart on the owner's //c: speed, format and verify on a scratch disk, and the alignment test on a commercial disk that isn't copy-protected. The speed adjustment (SC-002, C9) is T160, in the emulator. On 2026-12-27 the speed test (299.9 RPM) and the quick suite passed on it. On 2026-12-28 format and verify passed in the built-in drive, with no failed sectors, and the alignment test ran on DOS 3.3 System Master in the external drive: a warning, with the head about 0.6 quarter tracks toward the hub
- [X] T054 Add the drive test to `CHANGELOG.md` and `README.md`

## Dependencies

- Phase 1 → Phase 2 → each story. US1 to US4 are independent of each other after Phase 2.
- Phase 7 needs US1 to US3. Phase 8 is last.
- MVP: Phases 1, 2, and 3 (the speed test).

## Parallel examples

- Phase 2: T010, T011, T012, and T018 together.
- US1: T020, T021, T023, and T024 together, then T022 and T025.
- US2: T029, T032, and T033 together.
- US3: T036, T037, T039, and T040 together.

## Redesign of 2026-12-13

The spec's 2026-12-13 session replaced the quarter-track scan and the
single page. T035 to T041 and T049 are done but superseded: the scan's module
code moves out in T060, and T067 replaces Save report. US numbers below
are the new spec's. T053 and T054 run after Phase 20.

## Phase 9: Faults from the first hardware run

- [ ] T055 Reproduce and fix the CassoLink program crashing to the monitor prompt on the //c after Stop in the speed test, in `CassoEmuCore/CassoLink/Apple/Modules/DriveTest.s` (FR-011). Add a scenario test that sends a disk read after Stop. 2026-12-13: not reproduced in the emulator across 44 Stop points or again on the //c; the `]` prompt matches the Escape key path to `exitlink`. Scenario tests added. Reopen with a trace if it recurs. 2026-12-23: 13 Stops on the //c, none crashed
- [X] T056 Reproduce the motor running after Stop on the emulated //c, and fix it in `DriveTest.s` or `CassoEmuCore/Devices/Disk2Controller.cpp`. Extend T025's motor check to the IWM path. 2026-12-13: not reproduced; the motor turned off in every emulated //c run. Probably the phantom drive 2 fixed in 664a9ccda. 2026-12-23: the external drive's light went out after each of 3 Stops on the //c

## Phase 10: Foundation

**Blocks every phase below.**

- [X] T057 [P] Add `Computer`, `Drive`, `DrivePosition`, `TestDisk`, and `DiagnosticRun` per data-model.md in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticCatalogModel.h`
- [X] T058 Add `DiagnosticStore`: load and save `Diagnostics/Catalog.json` and one `.cassodiag` a run under `Diagnostics/Runs/<drive id>/` through `IFileSystem`, in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticStore.h` and `.cpp` (FR-014, R22)
- [X] T059 Add `DriveAssignment`: match a connection to the computer last seen with its model, assign each position its drive from last time, create a drive for a detected position without one, and move a drive between positions and "Not attached", in `CassoEmuCore/CassoLink/Diagnostics/DriveAssignment.h` and `.cpp` (FR-020 to FR-024)
- [X] T060 Add modules `StepTest.s` (id 7) and `DiskScan.s` (id 8) with the common results header, move the scan's position read from `DriveTest.s` into `StepTest.s`, and add both to `AppleSources.targets`, `LinkProgram.h/.cpp`, and `MemoryMap.md` (R13)
- [X] T061 Add `DriveFaultModel` to the emulator's floppy drive: speed offset, head offset, short step, backlash, intermittent read fault, and bad spots by angle, in `CassoEmuCore/Machines/Apple2/Common/DriveFaultModel.h` and `.cpp` (R21). The speed fault changes reads only, and bit faults skip flux tracks
- [X] T062 [P] Unit tests for `DiagnosticStore` round trips and `DriveAssignment` rules, with the `IFileSystem` fake, in `UnitTest/CassoLink/Diagnostics/DiagnosticStoreTests.cpp` and `DriveAssignmentTests.cpp` (SC-011)
- [X] T063 [P] Unit tests for each `DriveFaultModel` fault in `UnitTest/Devices/DriveFaultModelTests.cpp`

## Phase 11: US2, browse computers, drives, and runs (P1)

- [X] T064 [US2] Rebuild `DriveTestWindow` as one window with a `DxuiTreeView` of computers, drives, runs, and "Not attached", and a page host, in `CassoEmuCore/CassoExplorer/Window/DriveTestWindow.h` and `.cpp`. Dim a computer that is not connected and a drive that is not detected (FR-016, FR-019, FR-026)
- [X] T065 [US2] Add `ComputerPage`: label, model, connection, one row a position with a drive dropdown, the computer picker of FR-020, overall health, and "Test all drives", in `CassoEmuCore/CassoExplorer/Window/ComputerPage.h` and `.cpp` (FR-023)
- [X] T066 [US2] Add `DrivePage`: label, kind, last test date, a health tile for each check, the verified state, and commands for the suite and each test, in `CassoEmuCore/CassoExplorer/Window/DrivePage.h` and `.cpp` (FR-025, FR-027)
- [X] T067 [US2] Add `RunPage`, which displays a saved run with the sections of the test pages, and save every run when it ends, fails, or is canceled, in `CassoEmuCore/CassoExplorer/Window/RunPage.h` and `.cpp` (FR-014)
- [X] T068 [US2] Move the test sections of `DriveTestPage` into pages opened from `DrivePage`, with the page cross-fade and a progress bar on the drive's tree row
- [X] T069 [US2] Add rename in place (F2), "Move to...", delete with confirmation, and drag and drop of a drive in the tree, each with a keyboard path (FR-015, FR-024)
- [X] T070 [P] [US2] Add `HealthReport`, which builds one self-contained HTML file from a drive's latest runs, and the Export report toolbar button, in `CassoEmuCore/CassoLink/Diagnostics/HealthReport.h` and `.cpp` (FR-028)
- [X] T071 [US2] Select the drive when the window opens from a drive's right-click menu (FR-016)
- [X] T072 [P] [US2] Unit tests for the tree model, the page models, and `HealthReport` in `UnitTest/CassoExplorer/DriveTestTreeTests.cpp` and `UnitTest/CassoLink/Diagnostics/HealthReportTests.cpp`
- [X] T073 [US2] Extend the Tab walk test of T051 to the tree and each page

## Phase 12: US4, disk check (P2)

- [X] T074 [US4] In `DriveTest.s`, add `CMDDTCHECK`: write-protect sense, address field counts for both prologues on all 35 tracks, tracks 0, 1, 2, 3, and 17 as sectors, then wait with the motor on for the go-ahead (R16, FR-030, FR-033)
- [X] T075 [P] [US4] Add `DiskCheck`: classify the reply as blank, blocked, or data with its format and volume name, through the existing file system readers, in `CassoEmuCore/CassoLink/Diagnostics/DiskCheck.h` and `.cpp` (FR-031, FR-032)
- [X] T076 [US4] Add the blocked message and the confirmation, Cancel by default, to every writing test's start (FR-004)
- [X] T077 [P] [US4] Unit tests for `DiskCheck` with sector bytes of each format and each blocked disk, in `UnitTest/CassoLink/Diagnostics/DiskCheckTests.cpp`
- [X] T078 [US4] Scenario tests: each blocked disk, each recognized format, a 13-sector disk, data on one track only, a blank disk, and a write-protected disk; the image has no writes before confirmation (SC-007)

## Phase 13: US5, format and verify changes (P2)

- [X] T079 [US5] In `DriveTest.s`, rewrite data fields in place on passes after the first, and add the half-sector format at the midpoint with results for each half (R15, FR-034)
- [X] T080 [US5] In `DriveTest.s`, add the alternating pattern, and send a `CMDDTPHASE` packet when a track's write, read, and neighbor reread start (FR-006a, FR-035)
- [X] T081 [US5] Color the grid's current track with Full Send's writing and reading colors in the verify page (FR-035)
- [X] T082 [US5] Add "Leave the disk formatted as" with ProDOS, DOS 3.3, and a volume name: build the empty volume on the PC and run it as a final verified pass (R17, FR-036, FR-013)
- [X] T083 [US5] Write the disk ID sector in every format and read it in the disk check (R17, FR-037)
- [X] T084 [P] [US5] Add the oxide shedding rule to `TrackVerifyTest` (FR-038)
- [X] T085 [P] [US5] Unit tests for the half results, the oxide rule, and the empty volumes in `UnitTest/CassoLink/Diagnostics/TrackVerifyTestTests.cpp`
- [X] T086 [US5] Scenario tests: sectors are at the same bit offsets across passes, the midpoint format moves them by half a sector, and a disk left as ProDOS or DOS 3.3 opens as an empty volume in Casso's readers

## Phase 14: US6, stepper test (P3)

- [X] T087 [US6] In `StepTest.s`, add `CMDSTSTEP` per R14: the whole-track stage, the quarter-step stage with erased strips, both directions, and track 0 at start and end (FR-007, FR-008, FR-039, FR-040)
- [X] T088 [P] [US6] Add `StepperTest` with `StepResult` and the findings in `CassoEmuCore/CassoLink/Diagnostics/StepperTest.h` and `.cpp`
- [X] T089 [US6] Add the stepper page: a 35 by 4 map with row and column labels, the findings, and the "Leave the disk formatted as" pass
- [X] T090 [P] [US6] Unit tests for the findings in `UnitTest/CassoLink/Diagnostics/StepperTestTests.cpp`
- [X] T091 [US6] Scenario tests with `DriveFaultModel`: a healthy drive, a short step, and backlash

## Phase 15: US3, full suite (P2)

- [X] T092 [US3] Add `DriveSuite`: disk check, format track 0, a 10-second speed measurement, stop on a red speed, the stepper test, and format and verify with every pattern, in `CassoEmuCore/CassoLink/Diagnostics/DriveSuite.h` and `.cpp` (FR-041, FR-042)
- [X] T093 [US3] Add the suite's progress and full results page, the passes setting, and "Test all drives" (FR-043)
- [X] T094 [P] [US3] Unit tests for the suite's sequence and stops in `UnitTest/CassoLink/Diagnostics/DriveSuiteTests.cpp`
- [X] T095 [US3] Scenario tests: a clean drive, and one injected fault each for speed, a step, and a bad sector; the suite finishes in under 35 minutes of emulated time (SC-004). The four tests are in `ScenarioTests/DriveSuiteScenarioTests.cpp` and `MachineTests`' `DriveSuiteMachineTests.cpp`, over one or two tracks. No test runs the suite at its default settings. One such run on a clean emulated drive took 30.0 minutes of emulated time, 9.1 of them in the stepper test and about 4 in each of the five patterns
- [X] T153 [US3] Add the quick suite: the whole tracks of the stepper test, and one pass each of Dense and Sparse without the neighbor-track check, in `DriveSuite`, `DriveSuiteRun`, and `DriveTestRuns` (FR-043a)
- [X] T154 [US3] Add "Run quick suite" to the drive's page, and "Quick suite" to the tree, the run's page, and the health report. A quick pass doesn't verify a drive, and a fault removes the state (FR-043b, FR-047)
- [X] T155 [US3] Unit tests for the quick suite's plan, options, saved run, and effect on a verified drive, and a run on a clean emulated drive over two tracks. One run on all 35 tracks took 4.0 minutes of emulated time (SC-017)
- [X] T156 [US1] Add the green, yellow, and red bands to the speed gauge, the readings chart, and the health report's chart, and the band's color to the speed's number (FR-029)
- [X] T157 Fade the cells of the format and verify grid, the stepper map, the suite's segments, and the quarter-track scan's map when their colors change, with `DxuiColorFade` (FR-029)
- [X] T158 [US1] Count a speed test stopped after 10 seconds, by the average of its last 10 seconds, with a countdown and a Cancel button before that (FR-003a)
- [X] T159 [US1] Save the lowest and highest speeds of the whole speed test, and display them in the text and on the chart (FR-003b)
- [X] T160 [US1] Adjust a drive's speed from 295 RPM to inside 299.5 to 300.5 with the speed page alone, in the emulator (SC-002, C9). 2026-12-27: from 294.3 to 299.8 RPM in 35 seconds, past the target to 300.9 and back. The owner's drives are already adjusted, so it isn't run on them

## Phase 16: US7 and US8, alignment and cross-check (P3, P4)

- [X] T096 [US7] In `StepTest.s`, add `CMDSTALIGN` per R18, with no write (FR-044)
- [X] T097 [P] [US7] Add `AlignmentTest` with the three findings and the centering estimate in `CassoEmuCore/CassoLink/Diagnostics/AlignmentTest.h` and `.cpp` (FR-045)
- [X] T098 [US7] Add the alignment page: three status lines and a labeled chart for each test track
- [X] T099 [US8] Add `CrossCheck`, which runs format on one drive and the alignment reads on the other, both ways, with prompts to move the disk (FR-046)
- [X] T100 [P] [US7] Add the verified rule of R19 to `Drive` (FR-047)
- [X] T101 [P] [US7] Unit tests for the estimate, the findings, the cross-check outcomes, and the verified rule
- [X] T102 [US7] Scenario tests with a head offset in each direction and a centered drive; the image has no writes (SC-009)

## Phase 17: US9, disk or drive diagnosis (P3)

- [X] T103 [P] [US9] Add `FailureDiagnosis`: classify a run's failures as a bad spot, the drive, an off-center disk, or undetermined, from the two halves and the passes, in `CassoEmuCore/CassoLink/Diagnostics/FailureDiagnosis.h` and `.cpp` (FR-049)
- [X] T104 [US9] Add the diagnosis line and the second-disk request to the results pages, a label for a disk, and the reference disk mark (FR-048)
- [X] T105 [P] [US9] Add the comparison across disks to `HealthReport` (FR-050)
- [X] T106 [P] [US9] Unit tests for each diagnosis and the comparison
- [X] T107 [US9] Scenario tests: a bad spot by angle and an intermittent drive fault (SC-010)
- [X] T124 [US9] Save the disk's ID with each run, write the same ID again when the disk is formatted, and add the "Same disk" or "Different disk" prompt for a disk whose ID can't be read (FR-050d)
- [X] T125 [US9] Add the rerun of format and verify alone to the results pages, with the request to clean the head and the request for the confirming run (FR-050a, FR-050b)
- [X] T126 [US9] Add the likely and confirmed verdicts, and separate verdicts for the drive and each disk, to `HealthReport` and the drive's health (FR-050b, FR-050c, FR-050e)
- [X] T127 [P] [US9] Unit tests for each row of the spec's verdict table, the confirming runs, and a disk with no readable ID

## Phase 18: US10, surface test (P3)

- [X] T108 [US10] Add `SurfaceTest`: every pattern, several passes, several reads of each write, the midpoint format, and the verdict, in `CassoEmuCore/CassoLink/Diagnostics/SurfaceTest.h` and `.cpp` (FR-051)
- [X] T109 [US10] Add the drive watch to disk tests: speed against the last good result and the track byte of every address field (FR-052)
- [X] T110 [US10] Add "Test a disk" to `DrivePage`, with the warning for a drive that has not passed the suite, and the reference disk check
- [X] T111 [P] [US10] Unit tests for the verdict and the drive watch
- [X] T112 [US10] Scenario test: one bad spot is the only sector listed

## Phase 19: US11, read-only scan and recovery (P4)

- [X] T113 [US11] In `DiskScan.s`, add `CMDDSREAD`: read every sector once, then retry the failed ones, with no write (FR-053)
- [X] T114 [P] [US11] Add `SectorRecovery` per R20 in `CassoEmuCore/CassoLink/Diagnostics/SectorRecovery.h` and `.cpp` (FR-054)
- [X] T115 [US11] Add `DiskRecoveryScan`, which runs the sector reads, then captures failed tracks at three offsets through the capture module, and saves a `.dsk` or `.po` (FR-055)
- [X] T116 [US11] Add the scan page: the sector map with four classes, Stop, and Save image
- [X] T117 [P] [US11] Unit tests for `SectorRecovery` with captures that have dropped bits, added bits, and a damaged address field
- [X] T118 [US11] Scenario test with an intermittent bad spot: the saved image matches the original, and the image under test has no writes. It is a machine test in `UnitTest/`, with read errors on one whole track, since the fault model has no intermittent bad spot

## Phase 20: Calibration and polish

- [X] T119 Run the stepper and alignment tests on the owner's //c, set their thresholds from the results, and record them in research.md R14 and R18 (SC-008)
- [X] T120 Compare the speed bands with Apple's service figures and update FR-029 if they differ (R23)
- [X] T121 Tab through the tree and every page in each state, in the emulator (FR-015, SC-012)
- [X] T122 Run `scripts/CheckStyle.ps1 -Mode Tree`, and check the new modules cite only Apple's documentation and Sather for hardware facts (FR-013)
- [X] T123 Update quickstart.md, then run T053 and T054 against the new design
- [X] T128 Before the merge to master, move this branch's tests in `ScenarioTests/` that don't need a fetched disk to `UnitTest/`, and shorten any over the limits in `docs/testing.md`. A test that runs a machine goes in `MachineTests/MachineTests.vcxproj`. `MoreProtectedDisks_AreCaptured_AndBoot` needs a fetched disk and takes 344 seconds in Release, so capture only the protected tracks of each game, as the tests beside it do. `MoreProtectedDisks_AreCaptured_AndBoot` takes 195 seconds in Release; The Print Shop and Carmen Sandiego are captured whole, since their protected tracks are not known. `StepperMachineTests::ShortStep_IsFound` and `Backlash_IsFound` fail, as they did before the move

## Phase 21: US13, read test (P2)

This phase is next, before Phase 18.

- [X] T129 [US13] Research R24 in research.md: whether the Apple can time the angle from one track's sector 0 to the next track's, with the motor on, and how closely. Measure it on the owner's //c. If it can't, record how the line toward the hub is estimated from the errors
- [X] T130 [US13] Draw mockups of the page during a read, with a clean disk, with unreadable sectors, and with two drives compared, and get the owner's approval of them and of the verdict text before T135 (FR-058, FR-062 to FR-064). Approved on 2026-12-25: `mockups/read-test-page.html`
- [X] T131 [US13] Add `ReadTest` in `CassoEmuCore/CassoLink/Diagnostics/ReadTest.h` and `.cpp`, on `CMDDSREAD` and the parts of `DiskRecoveryScan` that don't capture, with the classes good, weak, and unreadable (FR-056, FR-057)
- [X] T132 [P] [US13] Add `ErrorPattern`, the pattern the unreadable sectors are in: a line toward the hub, a spot, a ring, or scattered, in `CassoEmuCore/CassoLink/Diagnostics/ErrorPattern.h` and `.cpp` (FR-058)
- [X] T133 [P] [US13] Add `AffectedFiles`: the files, catalog, and free space that the failed sectors are in, for ProDOS and DOS 3.3, in `CassoEmuCore/CassoLink/Diagnostics/AffectedFiles.h` and `.cpp` (FR-059)
- [X] T134 [US13] Add the comparison of two runs, the same disk and side confirmation, the verdict, and the suggestion of Save image and then format and verify to `ReadTest` and `HealthReport`, with the health report's line for a disk that later passes (FR-058a, FR-060)
- [X] T135 [US13] Add the disk picture as a control that has no knowledge of the drive test, reusing `PlatterGeometry` and `PlatterCells` from `CassoEmuCore/Ui/DiskInspector/` where they fit (FR-062, FR-063, FR-065, FR-066)
- [X] T136 [US13] Add the read test page: the picture, the flat map as a second view, the verdict, the file list, the two-drive view, Stop, and Save image (FR-056, FR-061, FR-064)
- [X] T137 [P] [US13] Unit tests for each class, each pattern, each file system, each comparison verdict, and an unreadable catalog
- [X] T138 [US13] Machine tests: a clean image, an image with injected read errors, no writes in either, and the saved image (SC-013)
- [X] T139 [US13] Run it on the owner's //c with a clean disk and side B of the old CassoLink disk, in both drives (SC-014, SC-015). Side A was erased on 2026-12-25. Side B is the only disk with real read errors, so don't erase it before this

## Phase 22: US14, disks in the tree (P2)

This phase is after T139 and before Phase 19.

- [X] T140 [US14] Draw mockups of the Disks group in the tree, a disk's page with reads from two drives, and the disk choice on the read test's results page, and get the owner's approval of them and of their text before T143 (FR-067, FR-069, FR-071)
- [X] T141 [US14] Add sides and disks with no ID to `TestDisk` and `DiagnosticStore`, and read catalogs saved before this change, in `CassoEmuCore/CassoLink/Diagnostics/DiagnosticCatalogModel.h` and `DiagnosticStore.cpp` (FR-068, FR-073)
- [X] T142 [P] [US14] Add the checksum of each cleanly read sector to `ReadTestData`, and `DiskMatch`, which finds the catalog disk a run matches, in `CassoEmuCore/CassoLink/Diagnostics/DiskMatch.h` and `.cpp` (FR-070)
- [X] T143 [US14] Add the Disks group and its disk, side, computer, drive, and run nodes to `DriveTestTreeModel`, with rename and delete on the context menu (FR-067, FR-073)
- [X] T144 [US14] Add the Disk line and the disk choice to `ReadTestPage`, and the same choice to a run's context menu (FR-069, FR-070)
- [X] T145 [US14] Add the disk page: the name, the sides, the latest picture from each drive, the verdict over every read test, the writing tests, and Read test with the drive choice (FR-071)
- [X] T146 [US14] Add the ID that format writes to a disk chosen by name, and include such a disk in the "Same disk" prompt, in `DriveRunRecorder` (FR-072)
- [X] T147 [US14] Group runs by disk side in `HealthReport` and `DiskDiagnosis`, and make the read in another drive an ordinary button with no suggestion after a clean read (FR-074, FR-075)
- [X] T148 [P] [US14] Unit tests for the catalog, the match, the tree, the disk choice, the disk page's verdict, and the format of a disk chosen by name
- [X] T149 [US14] In the emulator, run the Independent Test by keyboard alone, and Tab through the disk page and the disk choice
- [X] T150 [US14] On the owner's //c, check SC-016. 2026-12-28: side A's format and verify and side B's read tests from both drives are under one disk
- [X] T151 [US14] Add a label for each side of a disk to the store, the tree, the disk page, and the disk choice (FR-068, FR-073)
- [X] T152 [US13] Fix the picture's unread tracks, which rotated during a read test and a recovery scan
- [X] T161 Fix the lowest and highest speeds on a saved run's page, which could be 0.1 RPM more than in its summary
- [X] T162 [US13] Report a disk with whole tracks of no standard data as one that may be copy-protected (FR-058b)
- [X] T163 [US13] Draw a track with no sector read as a plain ring (FR-062)
- [X] T164 [US3] Stop the suite's clock while a question is open (FR-042a)
- [X] T166 [US13] Remove the dots and X's from the disk picture and its legend (FR-065)
- [X] T167 [US2] Add "Replace with..." to a drive's menu, and enable Delete for a drive on a connected computer (FR-024a)
- [X] T168 [US2] Move a run, or it and the later ones, to another drive by dragging and from its menu, in `CassoEmuCore/CassoExplorer/Window/DriveTestTreeEditor.cpp` and `CassoEmuCore/CassoExplorer/Model/DriveTestTreeActions.cpp` (FR-014a)
- [X] T165 [US13] Run the read test on a copy-protected disk on the owner's //c (FR-058b). 2026-12-28: The Coveted Mirror's 18 tracks with standard data had no errors, and its 17 others were reported as copy protection
- [X] T169 [US13] Fix the read of a data field whose first byte is late, as on some commercial disks, in `CassoEmuCore/CassoLink/Apple/Modules/DiagCommon.s`
- [X] T170 [US13] Include tracks with no address fields in the copy protection check (FR-058b)

## Walk of 2026-12-28

Findings from the owner's walk through the drive test. They are fixed together
after the walk. New text needs the owner's approval.

- [x] T171 [US7] Make the band of the alignment chart that the result is in glow, and dim the others, as on the speed gauge (FR-029, FR-045)
- [x] T172 [US7] Replace "toward the hub" and "toward the edge" with inward and outward in the alignment test's result, chart, and health report
- [x] T173 [US7] Remove the alignment test's first "Warning" line, which has no text beside it
- [x] T174 [US13] Don't draw the dashed outline and its "Tracks 1 to 33" label on a disk that may be copy-protected, and make the outline's meaning clear on other disks (FR-063)
- [x] T175 [US13] List the affected tracks in the read test's verdict, so that every other track isn't mistaken for all of them, and make single tracks more distinct in the picture (FR-058, FR-058b)
- [x] T176 [US13] Add to the copy protection verdict that the results may not be valid, since copy protection is often designed to cause read errors (FR-058b)
- [x] T177 [US11] Make it clear in the recovery scan's result that nothing is written to the disk, and that recovered data is saved only with Save image
- [X] T178 [US11] Save the recovered data with a recovery scan's run, with Save image on the run's page and a link to the saved file. A saved run has only each sector's class
- [X] T179 [US11] Add to the result how many times the failed sectors were retried, and how many turns of each track were read. The turns aren't saved with a run
- [x] T180 [US2] Don't request an alignment test for a drive that has had one that didn't pass (FR-047)
- [x] T181 [US2] Separate the drive's tests from the disk tests on the drive's page, each in a section with a heading, and mark the tests that erase the disk (FR-025)
- [x] T182 [US2] Separate the runs that test the drive from the runs that test a disk under a drive in the tree. A failed read test is red under a drive that is green (FR-019)
- [x] T183 [US13] Replace the button that switches between the disk and the grid with a Disk and Grid segmented control above the picture, on every page that has them (FR-065)
- [x] T184 [US14] Remove the drive dropdown and the Read test button from a disk's page for one drive, and add text on the disk's page that they read this disk again (FR-071)
- [x] T185 [US14] Add a prompt before saving a read test under the disk whose page it was started from when the disk in the drive has other data or another ID (FR-070, FR-071)
- [x] T186 [US13] Draw the outlines on the disk picture as a moving marquee, without the motion when Windows animations are off (FR-063, FR-066)
- [X] T187 [US12] Add a result to a raw track capture: whether it succeeded, the time it took, its errors, and how many of its reads matched. The run's page has only the size of the track (FR-009)
- [x] T188 [US14] Add a way to sort the Disks group by name or by the latest test (FR-067)
- [x] T189 [US2] Add a running test to the tree under its drive, and under its disk when the disk is known, so that it can be opened again after another page was opened (FR-019)
- [x] T190 [US14] Move runs to a disk or to the other side of one by dragging them in the tree, with several runs selected at a time. Only "Choose disk..." on a run's menu changes its side, one run at a time (FR-067, FR-069)
- [x] T191 [US14] Add "Swap sides" to a disk's menu, which also changes the side of a disk with only one side tested (FR-068)
- [x] T192 [US14] Add "Choose disk..." to the page of a run that has a disk. It is only on the page of a run with no disk, and on the run's menu (FR-069)
- [x] T193 [US2] Add the health and the date of the run at the top right of each check's tile on the drive's page. Add the reason below for a warning or a failure, with the full reason in a tooltip. A Good Speed tile has the RPM, and a Good Stepper or Format and verify tile has only the one line. When recent runs of the check disagree, add how many failed. For a warning or a failure, also add the limit that was passed and what to do next, on the tile without a click or a tooltip (FR-025)
- [x] T194 [US2] Open a check's history from its tile, by mouse or keyboard: every run of that test on the drive, by date, with its result, reason, and disk, and a link to the run. Mark the run that the health is from, and the runs that don't count because the disk was at fault (FR-025, FR-015)
- [x] T195 [US14] Replace the disk suggestion with the question "Is this disk "name"?", with Yes and No buttons and the reasons for the match under it. No opens a dropdown, where the user picks another disk or types a new name, with a choice of side. With no match, the dropdown is there from the start. It replaces the "Which disk is this?" dialog, and is also on the page of a saved run with no disk (FR-069, FR-070)
- [x] T196 [US14] Move the Disk line of a finished read test from below the files to the top of the page, where a saved run has it (FR-069)
- [x] T197 [US13] Arrange the buttons of a finished read test and recovery scan in one row under the title: Read again, Read in another drive, and Save disk image (FR-061, FR-075)
- [x] T198 [US13] Rename "Save image" to "Save disk image..." everywhere in the drive test, since it can be mistaken for a picture (FR-061)
- [x] T199 [US13] Collapse the file list of a read test with no errors to one line with the number of files, which opens the list (FR-059, FR-063)
- [x] T200 [US2] Select the row of the test, not the row of its drive, in the tree while the test's page is open, both while it runs and after it finishes. Needs T189 (FR-019)
- [x] T201 [US2] Replace the "Needs ..." lines on a drive's page with the state and date of each requirement for "Verified", for example "Full suite: not run yet" and "Alignment: warning on Dec 28". Covers T180 (FR-047)
- [x] T202 [US2] Add a Retest button at the bottom right of the tile of each check whose health is Warning or Bad, which opens a prompt with the disk that the check needs and the Start and Cancel buttons. Start opens the test's page and runs the test, and the disk check's messages follow for a test that erases. For a check that erases the disk, add a note to the left of the button. Disable the button when the drive can't be tested now (FR-025)
- [x] T203 [US2] Display only the chosen test on the page that opens from a drive's page, in place of all the tests one under another, and put the name of the test in the title with the drive, for example "Format and verify: Apple 5.25". Back returns to the drive's page (FR-025)
- [x] T204 [US2] Lay out each test's page in three areas with a rule between them: Settings at the top, Results in the middle, and a bar at the bottom of the pane with one button at the right, Start before the test and Stop while it runs, and the note for a test that erases at the left. The bar doesn't scroll with the page. Use "Start" on every test in place of "Verify" and "Scan". Wherever a page has more than one test, put a rule and a heading between them (FR-025)
- [x] T205 Fix the segmented control so that a label is never closer to the ends of its segment than the control's padding: size each segment to its label in `Dxui/Widgets/DxuiSegmentedControl.cpp`, and size the pickers in `DriveTestPage.cpp` from `GetMinWidthPx` in place of fixed widths
- [x] T206 [US2] Put the state at the left and the time at the right of the Results heading on each test's page, the time labeled "Elapsed" while the test runs and "Took" once it ends, in place of the time at the end of the state line. Stop the time while a prompt is open. While the test loads, display a progress bar under the heading if the load has progress to report (FR-025)
- [x] T207 [US2] Remove "the Apple" from the drive test's text in `DriveTestPageModel.cpp` and `DriveSuiteRun.cpp`: "Loading the test...", "The test stopped because the connection was lost.", and the computer's model in "This Apple //c has no 5.25-inch drive to test."
- [x] T208 [US14] Move the verdict and its reason to the top of a disk's page, under the title and above the pictures and the runs (FR-071)
- [x] T209 [US13] Add the unit to the counts under each disk picture in `ReadTestView.cpp` and to the count in `ReadTestRun.cpp`, for example "Side A: 3 unreadable sectors, 1 weak sector" and "1 weak sector, 3 unreadable sectors so far" (FR-063)
- [ ] T210 Reword "the Apple" in the rest of Casso Explorer's text (Full Send, the connection and bootstrap dialogs, the options, the walkthrough), with the computer's model where it is known and "the computer" where it is not. The PC is "this PC" in the same text. Commit it apart from 057, on master
- [X] T211 Draw a graph on each result tile of the drive page: a bar with the
  measured value for speed and alignment, and a strip of tracks for the stepper
  and read/write tests, in `DriveCheckGraph` and `DriveCheckGraphView`
- [X] T212 Rename Format and verify to Read/write

## Phase 23: US15, find the drive test and learn how it works (P2)

Added 2026-12-30. T213 to T216 are the node and its page. T217 to T219 are the tour. T220 and T221 are the help page. T220 can start first. T221 needs T220.

- [X] T213 [US15] Add the Drive Test node under CassoLink, after the connections, with its label, icon, and location, in `CassoEmuCore/CassoExplorer/Model/TreeModel.cpp`, and Open Casso Drive Test on its right-click menu in `CassoEmuCore/CassoExplorer/Window/Managers/CassoLinkManager.cpp` (FR-076)
- [X] T214 [P] [US15] Add `DriveTestHomeModel`: the catalog's drives that have a result, under their computers, each with its health, kind, and the date of its last test, and the line for a catalog with no results, in `CassoEmuCore/CassoExplorer/Model/DriveTestHomeModel.h` and `.cpp`, with unit tests (FR-078)
- [X] T215 [US15] Add `DriveTestHomePage`, drawn in the list's place as `CassoLinkEmptyState` is: the description, a picture, the Open Casso Drive Test, Take the tour, and How the tests work buttons, and the drive list, each a Tab stop, in `CassoEmuCore/CassoExplorer/Window/Panes/DriveTestHomePage.h` and `.cpp` and `ExplorerListPane.cpp`. Needs T213 and T214 (FR-077, FR-015)
- [X] T216 [US15] Open the window with the chosen drive selected from the page's list, and build the list again when a run is saved. Needs T215 (FR-078)
- [X] T217 [US15] Add the tour's steps in `CassoEmuCore/CassoExplorer/Model/DriveTestWalkthrough.h` and `.cpp`, and a `DxuiWalkthrough` in `DriveTestWindow` that is painted last and offered each mouse and key event first, with a Tour button in the window's header. Open it the first time the window opens when walkthroughs open automatically, with Show later, and mark it seen in the prefs when it closes (FR-079)
- [X] T218 [US15] Add the example computer, its drives, and its runs for the tour's duration, select the page of each step, and remove the example when the tour closes, with a unit test that no example run is saved. Needs T217 (FR-080)
- [X] T219 [US15] Add Drive Test to Help > Walkthroughs in `ExplorerWalkthroughTopics.cpp`, which opens the window and starts the tour, and add a step on the Drive Test node to the CassoLink walkthrough. Needs T213 and T217 (FR-079)
- [X] T220 [P] [US15] Add the Drive Test page to `CassoEmuCore/CassoExplorer/Model/ExplorerHelpTopics.cpp`, with a section for speed, read/write and its patterns, stepper, alignment, cross-check, read test, surface test, recovery scan, track capture, the full suite, and the quick suite. Add a unit test that each limit in the text is the value of the test's constant (FR-081)
- [X] T221 [US15] Open the help window at a section in `CassoEmuCore/CassoExplorer/ExplorerHelpWindow.cpp`, and add the How this test works link to each test's page and each saved run's page. Needs T220 (FR-081)
- [X] T222 [US15] Add every new string to `contracts/ui-strings.md` as awaiting approval, and the CHANGELOG and README entries
- [X] T223 [US15] Walk the node's page, the tour, and each help link on screen with an emulated //c, by mouse and by Tab
- [X] T224 [US9] Replace the "Same disk" or "Different disk" prompt with a choice of disk for a disk with no ID, in `CassoEmuCore/CassoExplorer/Window/DiskChooser.cpp` and `CassoEmuCore/CassoLink/Diagnostics/TestDiskId.cpp` (FR-050d)

## Phase 24: Find the cause (P1)

Added 2026-12-31. T225 and T226 come first and can run together.

- [x] T225 [P] Add the rules for a disk that fails in two drives, and a diagnosis of read tests, in `CassoEmuCore/CassoLink/Diagnostics/DiskDiagnosis.cpp`, with unit tests (FR-085, FR-088)
- [x] T226 [P] Add a read/write kind of suite, with every pattern and no speed or stepper step, in `CassoEmuCore/CassoLink/Diagnostics/DriveSuite.cpp` and `CassoEmuCore/CassoExplorer/Model/DriveSuiteRun.cpp`, with unit tests (FR-084)
- [x] T227 Add `CauseChecklist`, the checklist of a drive or a disk as data, in `CassoEmuCore/CassoExplorer/Model/CauseChecklist.h` and `.cpp`, with unit tests. Needs T225 (FR-083 to FR-087)
- [x] T228 Add `CauseChecklistPage` in `CassoEmuCore/CassoExplorer/Window/CauseChecklistPage.h` and `.cpp`, and its view in `DriveTestWindow`, with a page test that visits every control by Tab. Needs T226 and T227 (FR-082, FR-084)
- [x] T229 Add Find the cause to `RunPage`, `DrivePage`, `TestDiskPage`, and `VerifyTestView`. Needs T228 (FR-082, FR-083)
- [x] T230 Walk both checklists on screen with an emulated //c

## Dependencies after the redesign

- Phase 9 first. Phase 10 blocks Phases 11 to 19.
- Phase 12 blocks Phases 13, 14, 15, and 18. Phase 15 needs 13 and 14.
- Phase 16 needs Phase 14's module. Phase 17 needs Phase 13. Phase 18 needs 16 and 17. Phase 19 needs Phase 10 only.
- Phase 22 needs Phases 17 and 21, and comes before Phase 19.
- Phase 21 needs Phase 10 and T113, and comes before Phase 18. T129 and T130 come before the rest of it. T136 needs T131 to T135.
