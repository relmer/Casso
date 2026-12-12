# Tasks: CassoLink Timing at Any Apple Speed

**Input**: `specs/058-cassolink-heartbeat/` spec.md, plan.md, research.md, contracts/protocol.md, quickstart.md

**Tests**: UnitTest with mocks for the host; ScenarioTests for guests, each run time limited.

## Phase 1: Setup and baseline

- [x] T001 Copy `CassoLinkFastGuestTests.cpp` from the 054 worktree into `ScenarioTests/` and add it to `ScenarioTests.vcxproj`
- [ ] T002 Add `scripts/LinkThroughput.ps1`: whole-disk read and write per machine and transport, KB/s each way and line busy, written to `specs/058-cassolink-heartbeat/throughput.md`
- [ ] T003 Add byte and line-time counters to `CassoLinkHost` and write them to the session trace (FR-014), with tests in `UnitTest/CassoLinkHeartbeatTests.cpp`
- [ ] T004 Record the "before" column of `throughput.md` on this branch's base (SC-003), and the fast-guest matrix result

## Phase 2: Foundational: stream rules (blocks every story)

- [ ] T005 [P] Tests: escaping of `$DC`..`$DF` in packets, one write a packet, no heartbeat to the shim, in `UnitTest/CassoLinkCodecTests.cpp`
- [ ] T006 Escape the PC stream to the program in `CassoLinkCodec` and `CassoLinkHost::SendPacket`; send each packet in one write
- [ ] T007 [P] Set `TCP_NODELAY` on every TCP link socket (Casso on port N, Uthernet II)
- [ ] T008 Add `CMDHELLO` to `CassoLinkCodec` and the program's command table

## Phase 3: User Story 1 - A fast Apple transfers without errors (P1)

- [ ] T009 [US1] Tests: heartbeat timer runs while a reply is awaited and during a slow PC step, stops while a request runs on the Apple, with a mock clock and transport
- [ ] T010 [US1] Heartbeat timer in `CassoLinkHost` (FR-001)
- [ ] T011 [US1] Tests: reply timeout, resync and resend, retry limit, fault report
- [ ] T012 [US1] Real-time reply timeout with resync and resend in `CassoLinkHost` (FR-005)
- [ ] T013 [US1] `Program.s` reader: unescape, consume heartbeats, resync to packet start, no poll-count limit inside a packet; serial, IIgs, network and W5100 builds (FR-003, FR-004)
- [ ] T014 [US1] `Program.s` silence state from heartbeat gaps (FR-002, R2)
- [ ] T015 [US1] `Program.s` Ready on Hello and after Status only; remove the timed Ready and Idle's Ready (FR-006)
- [ ] T016 [US1] `pollcancel` takes only `$DF` as Cancel; the host sends Cancel as `$DF` (FR-010)
- [ ] T017 [US1] Same reader and Ready rules in `Modules/*.s` that read packets (`Block.s`, `RawWrite.s`, `Capture.s`, `Sider.s`, `ThirteenSector.s`)
- [ ] T018 [US1] Same in `SosInterp.s` (R7)
- [ ] T019 [US1] `PROGVER` 2 and the SOS interpreter version up (FR-012)
- [ ] T020 [US1] Host: Hello on connect and after Load program; load the program on a version 1 timed Ready (FR-013, FR-015)
- [ ] T021 [US1] Run the fast-guest matrix (SC-001, SC-002) and the CassoLink scenario classes
- [ ] T022 [US1] MAME unthrottled //c Plus block and 3.5" classes

## Phase 4: User Story 4 - Existing CassoLink disks keep working (P1)

- [ ] T023 [US4] Scenario: an old shim disk connects and the program loads (SC-005)
- [ ] T024 [US4] Scenario: a version 1 program running on the Apple is replaced on connect
- [ ] T025 [US4] Typed and audio bootstraps connect

## Phase 5: User Story 2 - A faster Apple fills the line (P1)

- [ ] T026 [US2] Remove the session-wide 1 MHz on a IIgs and a //c Plus; slow only around the cycle-counted disk loops (FR-011, R3)
- [ ] T027 [US2] Disk scenario classes on a IIgs and a //c Plus at full speed
- [ ] T028 [US2] Record the "after" column of `throughput.md` and check SC-004

## Phase 6: User Story 3 - The PC goes away (P2)

- [ ] T029 [US3] "PC not answering" on the status row, Escape to the main loop, cleared on the next byte (FR-008)
- [ ] T030 [US3] Full Send on PC silence: motor off, ended-incomplete screen, Escape or Hello returns to the standard screen (FR-009)
- [ ] T031 [US3] Scenario: PC closed during a read, a write and a Full Send (SC-006)

## Phase 7: Polish

- [ ] T032 [P] Confirm the shim's page load at full guest speed with one write a page (R4)
- [ ] T033 [P] Measure the guest's speed during a Full Send from Casso at Normal to confirm fast floppies (R5)
- [ ] T034 Update the protocol comments at the top of `Program.s` and `SosInterp.s`, and the CassoLink docs
- [ ] T035 CHANGELOG entry; tree CheckStyle; full unit tests

## Dependencies

Phase 1, then Phase 2, then US1. US4 follows US1 (version and Hello). US2
follows US1 (timing must be speed-free first). US3 follows T014.
