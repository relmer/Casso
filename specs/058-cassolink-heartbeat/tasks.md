# Tasks: CassoLink Timing at Any Apple Speed

**Input**: `specs/058-cassolink-heartbeat/` spec.md, plan.md, research.md, contracts/protocol.md, quickstart.md

**Tests**: UnitTest with mocks for the host and the in-memory program rig (`UnitTest/CassoLink/ProgramRig.h`); ScenarioTests for emulated machines and real files.

**Format**: `[ID] [P?] [Story?] Description`. `[P]` marks a task that can run in parallel with the others in its group: different files, and no dependency on an open task. `[USn]` is the user story in spec.md.

**Rules for every task**

- Follow `.github/copilot-instructions.md`. New code goes in `CassoEmuCore`.
- Unit tests use mocks alone, with no file I/O, no sockets, and no real clock. Tests with real files or an emulated machine go in `ScenarioTests/`.
- Build with `scripts/Build.ps1`. Run tests with `scripts/RunTests.ps1`, filtered to the touched classes. Run scenarios with `scripts/RunScenariosParallel.ps1`, which has a time limit for each test, or with another limit set.
- Add each new `.cpp` file to its `.vcxproj`, and run `scripts/CheckStyle.ps1 -Mode Staged` before its first commit.
- Write each test ahead of the code it checks, and confirm that it fails first.
- Commit at least once per phase, at the phase's last task.

## Phase 1: Baseline

**Goal**: the "before" numbers for SC-003, measured on the current code. No task in this phase changes the protocol or the program.

- [x] T001 Copy `CassoLinkFastGuestTests.cpp` from the 054 worktree into `ScenarioTests/` and add it to `ScenarioTests/ScenarioTests.vcxproj`
- [x] T002 Add tests for the throughput counters (bytes each way, elapsed time, line-busy share, and no line-busy figure without a baud rate) with a mock stream and clock in `UnitTest/CassoLink/CassoLinkThroughputTests.cpp`, and add the file to `UnitTest/UnitTest.vcxproj`
- [x] T003 Add the counters to `CassoEmuCore/CassoLink/CassoLinkHost.h` and `CassoLinkHost.cpp`, and write them to the session trace at the end of each operation in `CassoEmuCore/CassoLink/CassoLinkSession.cpp` (FR-014, R8)
- [x] T004 Add on-demand whole-disk read, whole-disk write, and block transfer scenarios for each machine and transport of SC-003 in `ScenarioTests/CassoLinkThroughputTests.cpp`, using the rigs of `CassoLinkFastGuestTests.cpp`, `CassoLinkIIgsTests.cpp`, `CassoLinkMame35Tests.cpp`, and `CassoLinkUthernetBlockTests.cpp`, and add the file to `ScenarioTests/ScenarioTests.vcxproj`
- [x] T005 Add `scripts/LinkThroughput.ps1`: run those scenarios one at a time under a time limit, gather the figures from the trace, and write a "before" or "after" column to `specs/058-cassolink-heartbeat/throughput.md`
- [x] T006 Run `scripts/LinkThroughput.ps1` for the "before" column of `specs/058-cassolink-heartbeat/throughput.md`: Casso //e and //c at Normal and Maximum, //c Plus and IIgs, serial at 115,200 baud, Uthernet II, and MAME unthrottled (SC-003)
- [ ] T007 Measure the owner's real //c for the same column through `ScenarioTests/CassoLinkHardwareTests.cpp` or Casso Explorer's session trace, with the owner at the machine (SC-003)
- [x] T008 Run the fast-guest matrix of quickstart.md step 4 on the current code, add the failing cells to `specs/058-cassolink-heartbeat/throughput.md`, and commit the phase

**Checkpoint**: `throughput.md` has a committed "before" column. Phase 2 and later depend on it.

## Phase 2: Early checks

**Goal**: settle the facts the design depends on, before any code depends on them.

- [x] T009 Check the `$C7C7` accelerator calls in emulation (R9) with a small guest program in `ScenarioTests/CassoLinkAcceleratorTests.cpp`, added to `ScenarioTests/ScenarioTests.vcxproj`, on Casso's //c Plus (`CassoEmuCore/Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.cpp`) and on MAME's: Read Accelerator and Write Accelerator work with the program's memory and stack in place, the serial port's bit stops the 50 ms slowdown, and `$C05A` and `$C05B` writes do or don't change the control word
- [x] T010 From T009, choose the write that sets 1 MHz around a cycle-counted loop on a //c Plus without a change to the saved control word, and add it and the results to `specs/058-cassolink-heartbeat/research.md` R9. If the serial port's bit can't be set, stop and take SC-004 for the //c Plus to the owner
- [x] T011 [P] Read the end address of each build from `TheProgram_EndsBelowItsPageBuffer` in `UnitTest/CassoLink/CaptureProgramTests.cpp` and the module space from `UnitTest/CassoLink/ModuleFitTests.cpp`. Assemble a draft of the new reader, silence count, and speed macros against `CassoEmuCore/CassoLink/Apple/Program.s`, and confirm that every chip fits below `$3800`, with and without faults. If one doesn't, choose what moves to a module or the overlay area of `CassoEmuCore/CassoLink/Apple/MemoryMap.md` before Phase 4
- [x] T012 [P] Confirm in `ScenarioTests/CassoLinkFastGuestTests.cpp` that the shim loads each program page on the first attempt at full guest speed, with one write a page (R4)
- [x] T013 [P] Measure the guest's speed during a Full Send from Casso at Normal speed in `ScenarioTests/CassoLinkFastGuestTests.cpp`, and add the result to `specs/058-cassolink-heartbeat/research.md` R5
- [x] T014 Commit the phase. R12 and the contract's "Idle link" section have the idle link rule: a resync after 2 seconds with no packet from the Apple

**Checkpoint**: R9 and R12 have no open question, and the program's space is known.

## Phase 3: Foundational host stream rules (blocks every story)

**Goal**: the PC's half of the contract that every story uses. The host and the program change together, so the link scenarios pass again at the end of Phase 4.

- [x] T015 [P] Add tests for the escaping of `$DC` to `$DF` in every packet position in `UnitTest/CassoLink/CassoLinkCodecTests.cpp`, and for one write per packet in `UnitTest/CassoLink/CassoLinkHostTests.cpp`
- [x] T016 Add tests that the shim, a program of another version, ADTPro's client, the ProDOS virtual drive driver, and a cassette link get no escape, heartbeat, or resync, in `UnitTest/CassoLink/CassoLinkHostTests.cpp` and `UnitTest/CassoLink/CassoLinkVirtualDrivesTests.cpp` (FR-004, FR-023)
- [x] T017 Add the four reserved values and the escaping to `CassoEmuCore/CassoLink/CassoLinkCodec.h` and `CassoLinkCodec.cpp` (FR-004)
- [x] T018 Send each packet as one write, escaped for the program alone, in `CassoLinkHost::SendPacket` and `CassoLinkHost::Send` in `CassoEmuCore/CassoLink/CassoLinkHost.cpp`. Check that `CassoEmuCore/Seams/Win32ComPort.cpp` makes one `WriteFile` call for it (FR-007)
- [x] T019 [P] Set `TCP_NODELAY` on the connected and the accepted sockets in `CassoEmuCore/Seams/Win32TcpStream.cpp`, and on TCP sockets in `CassoEmuCore/Seams/Win32HostSocket.cpp`. Check it in `ScenarioTests/CassoLinkWin32SeamTests.cpp`, since it uses real sockets (FR-007)
- [x] T020 Add `kHello` (`$FF`) and its `CMDHELLO` symbol to `CassoEmuCore/CassoLink/CassoLinkCodec.h`, and its text to `CassoEmuCore/CassoLink/CassoLinkPacketText.cpp`
- [x] T021 Update `UnitTest/CassoLink/FakeApple.h` and `FakeAppleContractTests.cpp` to the new program's rules (one Ready per return to `main`, unescaping, Hello, resync, and Cancel as `$DF`), with an option for an older program's timed Ready. Commit the phase

**Checkpoint**: the codec, transport, and fake Apple test classes pass.

## Phase 4: User Story 1 - A fast Apple transfers without errors (P1)

**Goal**: heartbeats, recovery by the PC, and one Ready per return to `main`.

**Independent test**: the fast-guest matrix in `UnitTest/CassoLink/CassoLinkFastGuestMatrixTests.cpp`.

### Host tests

- [x] T022 [P] [US1] Add heartbeat tests with a mock clock and stream in `UnitTest/CassoLink/CassoLinkHeartbeatTests.cpp`, added to `UnitTest/UnitTest.vcxproj`: about every 50 ms after a Ready and after an Acknowledge that requests a packet, none after an Acknowledge that is the reply, none while a reply is due, a stop at the packet's first byte, never inside a packet, and running during slow PC work (FR-001)
- [x] T023 [P] [US1] Add recovery tests in `UnitTest/CassoLink/CassoLinkResendTests.cpp`: resync on a reply timeout, a resend only after the Ready that follows, a late valid reply used with no resend, a second resync after 1 s, a Ready passed over with no resync outstanding, a Ready taken as the reply to a command that has no other, the resend limit, and the fault report (FR-005)
- [x] T024 [US1] Add tests for the commands with a resend guard in `UnitTest/CassoLink/CassoLinkResendTests.cpp`: no Krunch after its first progress packet, no Set speed, Load program, or Exit (FR-019, contract "What a resend does")
- [x] T025 [P] [US1] Add tests for the turn flag and Hello in `UnitTest/CassoLink/CassoLinkHostTests.cpp`, `CassoLinkConnectorTests.cpp`, `CassoLinkSearchTests.cpp`, and `SessionDeadlineTests.cpp`: a Ready is good until a packet is sent, however old it is; of several buffered Readies, the newest is used; Hello each second until a Ready; Hello after the port opens at a new speed; Hello at both speeds after a lost Set speed Acknowledge (R12, FR-015)
- [x] T026 [P] [US1] Add tests for Idle in `UnitTest/CassoLink/CassoLinkSessionTests.cpp`: one with a payload byte when the PC's work starts, one without when the user's operation ends, and none in answer to a Ready (FR-018)
- [x] T027 [US1] Add tests for an idle link in `UnitTest/CassoLink/CassoLinkSessionTests.cpp`: a link with a quiet Apple stays connected, a resync is sent after 2 seconds with no packet from the Apple and a Ready follows, the link disconnects after the third resync without a Ready, and a heartbeat sent doesn't count as a packet in `CassoLinkHost::GetSilenceMs` (R12)

### Host code

- [x] T028 [US1] Add the heartbeat timer to `CassoEmuCore/CassoLink/CassoLinkHost.h` and `CassoLinkHost.cpp`, under `m_sendLock` (FR-001)
- [x] T029 [US1] Replace the stale-Ready discard (`kStaleReadyMs`) in `CassoLinkHost::AwaitReady` and the second-Ready test in `CassoLinkHost::ReadReply` with the turn flag in `CassoEmuCore/CassoLink/CassoLinkHost.cpp`. The newest buffered Ready is the one used (R12, FR-015)
- [x] T030 [US1] Add the real-time reply timeout, resync, late-reply use, and resend after Ready to `CassoEmuCore/CassoLink/CassoLinkHost.cpp`, `CassoLinkHostBlocks.cpp`, and `CassoLinkHostModules.cpp`, with `kMaxResends` as the resend limit, and each command's worst-case length (FR-005, R10)
- [x] T031 [US1] Apply the `taken` guard in `CassoLinkHost::Krunch` to resends, and exclude Set speed, Load program, and Exit from resends, in `CassoEmuCore/CassoLink/CassoLinkHost.cpp` and `CassoLinkHostProgram.cpp` (FR-019)
- [x] T032 [US1] Send Hello in place of Idle in `CassoLinkHost::PromptReady` (`CassoEmuCore/CassoLink/CassoLinkHost.h`) and `CassoLinkSearch::Probe` (`CassoEmuCore/CassoLink/CassoLinkSearch.cpp`), and after a port opens at a new speed in `CassoEmuCore/CassoLink/Session/CassoLinkConnector.cpp`. Send neither one on a cassette link (R12)
- [x] T033 [US1] Remove the Idle after each Ready from `CassoLinkHost::ServeReady` in `CassoEmuCore/CassoLink/CassoLinkHostProgram.cpp`, and send one without a payload at the end of the user's operation in `CassoEmuCore/CassoLink/CassoLinkSession.cpp` (FR-018)
- [x] T034 [US1] Change `CassoLinkHost::AnswerBusy` to one Idle with a payload byte when the work starts, with heartbeats until it ends, and update its callers in `CassoEmuCore/CassoLink/Session/CassoLinkCapture.cpp` and `Session/CassoLinkFullSend.cpp` (FR-018)
- [x] T035 [US1] Replace the `kSilenceMs` disconnect of an idle link in `CassoEmuCore/CassoLink/CassoLinkSession.cpp` with the resync rule of the contract's "Idle link" section (R12, FR-024)
- [x] T036 [US1] Send Cancel as `$DF` from `CassoEmuCore/CassoLink/CassoLinkHost.cpp`, and as a packet on the cassette link (FR-010)
- [x] T037 [US1] Read Key packets during the heartbeats in `CassoEmuCore/CassoLink/CassoLinkHost.cpp` and `CassoEmuCore/CassoLink/Host/CassoLinkAdtProServer.cpp`, with no change to the turn flag (FR-016)

### Program tests and code

- [x] T038 [P] [US1] Add program tests on the in-memory rig in `UnitTest/CassoLink/ProgramWaitTests.cpp`, added to `UnitTest/UnitTest.vcxproj`: unescaping in and outside packets, heartbeats consumed, resync at each point the contract lists, no poll limit inside a packet, one Ready per return to `main`, a stale resync discarded before a Ready and an Acknowledge with a Cancel acted on, and the silence measure after a speed change, a new wait, and a Hello (FR-002, FR-003, FR-004, FR-006)
- [x] T039 [P] [US1] Add tests for F, V, Q, and Escape in the wait at `main` in `UnitTest/CassoLink/ProgramKeyTests.cpp`: one Key packet at once, no Ready after it, and the same conditions for each key (FR-016)
- [x] T040 [P] [US1] Add tests for the motor run-on (40 heartbeats, restarted by an operation, stopped by an Idle with a payload byte), the label clear, and `$DF` as the one Cancel in `UnitTest/CassoLink/ProgramDriveTests.cpp` and `ProgramScreenTests.cpp` (FR-010, FR-017, FR-018)
- [x] T041 [US1] Move Measure track to a module, `CassoEmuCore/CassoLink/Apple/Modules/Measure.s`, loaded with `CassoLinkHost::EnsureModule` before each `CassoLinkHost::MeasureTrack` (R14). Then write the new reader in `CassoEmuCore/CassoLink/Apple/Program.s`: `getbt` unescapes, consumes heartbeats, and unwinds to `main` on a resync, for the 6551, firmware card, IIgs, W5100, and network builds. Replace `getbtq` with `getbt`, and remove `drain`. Select the cassette build's existing reader with `CASSETTE` (FR-003, FR-004, FR-023)
- [x] T042 [US1] Add the silence measure to `CassoEmuCore/CassoLink/Apple/Program.s`: the polls of the most recent measured gap, times 20, with a floor in each build's polls, and the starting value set at startup and after each Hello (FR-002, R2)
- [x] T043 [US1] Send Ready once per return to `main` in `CassoEmuCore/CassoLink/Apple/Program.s`, and add Hello to its command table with the new connection's work from `pcok`. Remove the timed Ready and the delay after an Idle, and discard received bytes before a Ready and before an Acknowledge that requests a packet (FR-006)
- [x] T044 [US1] Move the poll of Escape, F, V, and Q from the top of `main` into its wait for a packet in `CassoEmuCore/CassoLink/Apple/Program.s` (FR-016)
- [x] T045 [US1] Count the motor run-on in heartbeats in place of `IDLEOFF`, and add the PC-at-work flag set and cleared by Idle, in `CassoEmuCore/CassoLink/Apple/Program.s` (FR-017, FR-018)
- [x] T046 [US1] Compare with `$DF` in `pollcancel`, drop other bytes, and end `dowaitkey` on a resync or a packet start, in `CassoEmuCore/CassoLink/Apple/Program.s` (FR-010)
- [x] T047 [US1] Use the new reader in the modules that read packets: `CassoEmuCore/CassoLink/Apple/Modules/Block.s` (with its wait for a disk), `RawWrite.s`, and `ThirteenSector.s`. Remove their `p_getbtq` and `p_drain` calls, and check `Capture.s` and `Sider.s` for the same (FR-003)
- [x] T048 [US1] Write the same reader, silence, Ready, Hello, Idle, and Cancel rules in `CassoEmuCore/CassoLink/Apple/SosInterp.s` (R7)
- [x] T049 [US1] Raise `LinkProgram::kProgramVersion` from 126 to 130 in `CassoEmuCore/CassoLink/LinkProgram.h`, as master has used 127 and 128, and `Debugger` 129. `LinkProgram::kShimVersion` is 14 (FR-012)
- [x] T050 [US1] Run `TheProgram_EndsBelowItsPageBuffer`, `ModuleFitTests`, and `LinkProgramTests` again, and update `CassoEmuCore/CassoLink/Apple/MemoryMap.md` for any address that moved

### Scenarios

- [x] T051 [US1] Add scenarios to `ScenarioTests/CassoLinkFastGuestTests.cpp`: a byte dropped or damaged in a request and in a sector sent for a write, by `CassoEmuCore/Seams/FaultInjectingByteStream.h`; a reply delayed past the PC's timeout; and F, V, and Q pressed on an idle link (US1 scenarios 3 to 5)
- [x] T052 [US1] Run the fast-guest matrix of quickstart.md step 4, three runs a cell, each time limited, and check whole-disk reads for sectors marked unreadable (SC-001, SC-002)
- [x] T053 [US1] Run the affected scenario classes, each time limited: `CassoLinkSessionScenarioTests`, `CassoLinkSuperSerialScenarioTests`, `CassoLinkBlockScenarioTests`, `CassoLinkCaptureScenarioTests`, `CassoLinkThirteenSectorScenarioTests`, `CassoLinkNetworkScenarioTests`, `CassoLinkUthernetBlockTests`, `CassoLinkOldApplesTests`, and the ProDOS virtual drive classes of `CassoLinkVirtualDriveTests.cpp` and `CassoLinkUthernetVirtualDriveTests.cpp` in `ScenarioTests/`
- [x] T054 [P] [US1] Run `CassoLinkCassetteScenarioTests` in `ScenarioTests/CassoLinkCassetteTests.cpp` and confirm that the PC's bursts have no heartbeat, resync, Hello, or escape (FR-023)
- [x] T055 [P] [US1] Run `CassoLinkMame35Tests` with MAME unthrottled, and `CassoLinkAppleIIITests` for the SOS interpreter, in `ScenarioTests/`. Commit the phase

**Checkpoint**: SC-001 and SC-002 pass. A IIgs and a //c Plus run at 1 MHz until Phase 6.

## Phase 5: User Story 4 - Existing CassoLink disks keep working (P1)

**Goal**: an old shim or program connects, and the PC loads the new program.

**Independent test**: boot a disk from a released Casso, connect, and read a disk.

- [x] T056 [P] [US4] Add tests for the version check in `UnitTest/CassoLink/CassoLinkHostTests.cpp`: a timed Ready from version 126 or earlier gets the new program and no heartbeat, escape, or resync before version 130's Ready (FR-013)
- [x] T057 [US4] Load the program on a Ready of another version, from the shim or a timed program, and send Hello after Load program, in `CassoEmuCore/CassoLink/CassoLinkHostProgram.cpp` and `CassoEmuCore/CassoLink/Session/CassoLinkConnector.cpp` (FR-013)
- [x] T058 [US4] Add a scenario to `ScenarioTests/CassoLinkSuperSerialTests.cpp`: boot a CassoLink disk saved by the released Casso, and `UnitTest/Fixtures/CassoLink/link-shim11-19200.dsk`, connect, and read a disk (SC-005)
- [x] T059 [US4] Add a scenario to `ScenarioTests/CassoLinkSessionScenarioTests.cpp`: a version 126 program running on the Apple is replaced on connect (FR-013)
- [x] T060 [US4] Run the typed bootstrap scenarios in `ScenarioTests/CassoLinkSessionScenarioTests.cpp` and the audio bootstrap scenarios in `ScenarioTests/CassoLinkSuperSerialTests.cpp`
- [x] T061 [US4] Confirm that a SOS disk with an older version gets the message to make the disk again, in `UnitTest/CassoLink/CassoLinkHostTests.cpp`
- [x] T062 [US4] Confirm with `git diff` that `CassoEmuCore/CassoLink/Apple/Shim.s`, `NetStack.s`, `Universal.s`, and the bootstrap sources `CassoEmuCore/CassoLink/LinkBootstrap.cpp` and `LinkAudioBootstrap.cpp` have no change (FR-012). Commit the phase

**Checkpoint**: SC-005 passes.

## Phase 6: User Story 2 - A faster Apple fills the line (P1)

**Goal**: a IIgs and a //c Plus run at their fast speed outside the cycle-counted loops.

**Independent test**: the throughput table, before and after.

- [x] T063 [P] [US2] Add program tests in `UnitTest/CassoLink/ProgramSpeedTests.cpp`, added to `UnitTest/UnitTest.vcxproj`: the fast speed after startup when the shim set 1 MHz, 1 MHz inside each cycle-counted loop and delay, bits 0-3 of `$C036` never changed, port 6's bit never changed, the original settings back at exit and at Control-Reset, and 1 MHz at the jump to the shim (FR-011, FR-020, FR-021, FR-022)
- [x] T064 [US2] Add the `slow` and `fast` macros to `CassoEmuCore/CassoLink/Apple/Program.s`, and use them around the player, `msread`, `readtrack` and the other field reads, Time drive, `delayms`, and the tone. The player, `msfind`, and their page checks (`PLAYSPAN`, `MSSPAN`) stay as they are (FR-011)
- [x] T065 [US2] Use the macros around the cycle-counted loops of `CassoEmuCore/CassoLink/Apple/Modules/Capture.s`, `RawWrite.s`, and `ThirteenSector.s`, and remove `gsfast` and `gsslow1` from `Modules/Block.s` (FR-011, R3)
- [x] T066 [US2] Undo the shim's slowdown at the program's startup in `CassoEmuCore/CassoLink/Apple/Program.s`, in the same commit as T064 and T065: set bit 7 of `$C036` on a IIgs, and on a //c Plus read, save, and write the control word through `$C7C7` with the serial port's bit clear (R9). Change the W5100 build's `gsslow` call to store the speed and set the fast one (FR-020, FR-021, FR-022)
- [x] T067 [US2] Restore the IIgs's speed and the //c Plus's control word in `gsrestore`, and set 1 MHz before the jump to the shim in `doload`, in `CassoEmuCore/CassoLink/Apple/Program.s` (FR-020)
- [x] T068 [US2] Run `TheProgram_EndsBelowItsPageBuffer` and `ModuleFitTests` again, and update `CassoEmuCore/CassoLink/Apple/MemoryMap.md` for any address that moved
- [x] T069 [US2] Run the disk reads, writes, formats, captures, and raw writes on a //c Plus in `ScenarioTests/CassoLinkSessionScenarioTests.cpp` and on a IIgs in `ScenarioTests/CassoLinkIIgsTests.cpp` and `CassoLinkSccTests.cpp`, each time limited. MAME's IIgs doesn't pass the read-back check of a 5.25-inch write, so a format, a capture, and a raw write on a IIgs are only in `ProgramSpeedTests`
- [x] T083 [US2] Test 230,400 baud on a fast IIgs (R13): in a trial build, accept rate 1 in `dospeed` of `CassoEmuCore/CassoLink/Apple/Program.s` on the 8530 build alone, run block transfers with no 5.25 motor on in `ScenarioTests/CassoLinkSccTests.cpp`, and run a 5.25 read to find what happens at 1 MHz. Add the result to `specs/058-cassolink-heartbeat/research.md` R13, and discard the trial unless the owner approves it
- [ ] T070 [US2] Run `scripts/LinkThroughput.ps1` for the "after" column of `specs/058-cassolink-heartbeat/throughput.md`, with the real //c and the owner at the machine as in T007, and check SC-004: a IIgs's block transfers separately from its 5.25 reads, and no slower on a 1 MHz Apple (SC-003, SC-004). Commit the phase. The emulated rows are measured, and the real //c awaits the owner

**Checkpoint**: SC-003 and SC-004 pass.

## Phase 7: User Story 3 - The PC goes away (P2)

**Goal**: a clear status on the Apple, and a way out.

**Independent test**: close the PC side during a read, a write, and a Full Send.

- [x] T071 [P] [US3] Add tests in `UnitTest/CassoLink/ProgramScreenTests.cpp`: "PC not answering" after 20 missed heartbeats, cleared by the next byte, with no end to the wait; Escape to the standard screen; and Escape there with no operation as the end of CassoLink (FR-008)
- [x] T072 [US3] Add tests in `UnitTest/CassoLink/ProgramScreenTests.cpp` for five silence periods: the motor off, the link-lost line, the Full Send's incomplete text, and a return to the standard screen on Escape and on Hello (FR-009)
- [x] T073 [US3] Add the silent state to the status row, and Escape as the end of the wait, in `CassoEmuCore/CassoLink/Apple/Program.s` and `CassoEmuCore/CassoLink/Apple/SosInterp.s`. Get the owner's approval of the text (FR-008). The owner approved the text on 2026-12-22
- [x] T074 [US3] Replace `PCGONE` and the seconds of `nopc` with five silence periods in `CassoEmuCore/CassoLink/Apple/Program.s`: the motor goes off, `lostlog` draws its line, and a Full Send's screen reads that the send ended incomplete until Escape or Hello. Get the owner's approval of the text (FR-009). The owner approved the text on 2026-12-22
- [x] T075 [US3] Run `TheProgram_EndsBelowItsPageBuffer` again, and update `CassoEmuCore/CassoLink/Apple/MemoryMap.md` for any address that moved
- [x] T076 [US3] Add scenarios to `ScenarioTests/CassoLinkSessionScenarioTests.cpp`: close the PC side during a read, a write, and a Full Send on a 1 MHz Apple, check the row within 2 s and Escape, then connect again (SC-006). Commit the phase

**Checkpoint**: SC-006 passes.

## Phase 8: Polish

- [x] T084 Add a rig with the host, the assembled program, and an in-memory Apple on one virtual clock in `UnitTest/CassoLink/VirtualTimeLine.h` and `VirtualTimeRig.h`, and move the fast-guest matrix, the damaged and lost bytes, the late reply, and the keys on an idle link of T051 and T052 to `UnitTest/CassoLink/CassoLinkFastGuestMatrixTests.cpp` (SC-001, SC-002)
- [x] T085 Compute the Casso serial rows of `specs/058-cassolink-heartbeat/throughput.md` in guest time in `UnitTest/CassoLink/CassoLinkGuestThroughputTests.cpp`, and run it from `scripts/LinkThroughput.ps1` (SC-003)
- [x] T086 Remove the real-time matrix and the Casso throughput scenarios from `ScenarioTests/`, except two on-demand cells over loopback TCP in `CassoLinkFastGuestTests.cpp` that check the virtual-time results against a real line
- [x] T077 [P] Update the protocol comments at the top of `CassoEmuCore/CassoLink/Apple/Program.s` and `SosInterp.s`, and the comments on Idle, Ready, and silence in `CassoEmuCore/CassoLink/CassoLinkHost.h` and `CassoEmuCore/CassoLink/Session/CassoLinkConnector.cpp`
- [ ] T078 Walk through `specs/058-cassolink-heartbeat/quickstart.md` in emulation, and with the owner on the real //c
- [ ] T079 Run `scripts/Build.ps1 -Target Rebuild -RunCodeAnalysis`, the unit suite with `scripts/RunTests.ps1`, and the CassoLink scenario classes again, each time limited. The rebuild and the unit suite are done, and the scenario classes haven't been run again
- [x] T080 Run `scripts/CheckStyle.ps1 -Mode Tree`
- [ ] T081 Add the `CHANGELOG.md` entry, and update `README.md` where the CassoLink text changed. Check both with `C:/Users/relmer/.claude/scripts/Check-Prose.ps1`, then commit
- [ ] T082 Before the merge to master, run the gates in `.github/copilot-instructions.md` with `scripts/RunMergeGate.ps1`

## Phase 9: IIgs parts and 230,400 baud (FR-021, FR-025)

The steps, sources, and tests of each task are in `iigs-parts-plan.md`.

- [x] T087 Record the decisions in `spec.md`, `research.md`, and this file
- [x] T088 Factor `ISerialChannel` out of `CassoEmuCore/Devices/Acia6551.h`, and use it in the endpoints, `MachineConnectors`, and `MachineRefs`
- [x] T089 Add `Scc8530` and `Scc8530Channel` in `CassoEmuCore/Devices/`
- [x] T090 Add `UnitTest/EmuTests/Scc8530Tests.cpp`
- [x] T091 Factor `ICpuClockScaler` out of `Apple2cPlusAccelerator`, and add `FpiClock` in `CassoEmuCore/Machines/Apple2/Apple2gs/` with `UnitTest/EmuTests/FpiClockTests.cpp`
- [x] T092 Add the `Apple2eGs` machine and its configuration, and create its parts in `CassoEmuCore/Shell/MachineBuilder.cpp`
- [x] T093 Hide experimental machines unless `GlobalUserPrefs::showExperimentalMachines` is true, with tests in `UnitTest/EmuTests/Apple2eGsMachineTests.cpp`
- [x] T094 Move `UnitTest/CassoLink/SccLinkRig.h` to the machine, remove `FakeScc8530.h`, and add the machine to `CassoLinkFastGuestMatrixTests.cpp`
- [x] T095 Clear the slot 6 motor detector and accept 230,400 baud in `CassoEmuCore/CassoLink/Apple/Program.s`, and update `ProgramSpeedTests.cpp` (FR-021)
- [x] T096 Request 230,400 baud on a IIgs in `CassoLinkConnector.cpp`, with the fallback to 115,200, and test it in `UnitTest/CassoLink/CassoLinkIIgsBaudTests.cpp` (FR-025)
- [x] T097 Measure both rates on the machine with `scripts/LinkThroughput.ps1`, and add the rows to `throughput.md`
- [x] T098 Send to the 8530 directly in `CassoEmuCore/CassoLink/Apple/Program.s`, and measure both rates again (FR-025)
- [x] T099 Set the W5100's address once for each run of bytes in `CassoEmuCore/CassoLink/Apple/Program.s`, `Modules/RawWrite.s`, `Modules/ThirteenSector.s`, and `Modules/Block.s`, with a test in `UnitTest/CassoLink/UthernetProgramTests.cpp`
- [x] T100 Collect a write's run in memory, and read, write, and verify a run in the request's order, in `CassoEmuCore/CassoLink/Apple/Modules/Block.s`, with tests in `UnitTest/CassoLink/BlockRunReadTests.cpp` and `UniDiskLinkTests.cpp` (R16)
- [x] T101 Make a run's order from its track in `CassoEmuCore/CassoLink/Host/BlockOrderTuner.cpp`, with `UnitTest/CassoLink/BlockOrderTunerTests.cpp` (R16)

## Dependencies

- Phase 1 comes first. Its numbers can't be measured after the protocol or the program changes.
- Phase 2 follows Phase 1. T010 blocks T063 to T067. T011 blocks T041.
- Phase 3 follows Phase 2 and blocks every story.
- US1 (Phase 4) follows Phase 3. The host code (T028 to T037) and the program (T041 to T049) work only together, so T051 to T055 follow both.
- US4 (Phase 5) follows T049.
- US2 (Phase 6) follows US1, because the waits must not depend on the speed first. T064 to T067 go in together: the fast speed at startup breaks disk writes without the 1 MHz loops.
- US3 (Phase 7) follows T042. It can go ahead of US2, but both edit `Program.s`, so not at the same time.
- Phase 8 comes last, and `CHANGELOG.md` and `README.md` last in it, ahead of the merge gate.

## Parallel examples

- Phase 2: T011, T012, and T013 beside T009.
- Phase 3: T015 or T016 beside T019. T015 and T016 both edit `CassoLinkHostTests.cpp`, so one follows the other.
- US1: T022, T025, and T038 to T040 are in separate test files. T023 and T024 share a file, and so do T026 and T027.
- US4: T056 and T061 share a file and run beside T058.
- US2: T063 beside the module edits of T065.
- US3: T071 and T072 share a file and run beside no code task in `Program.s`.

## Coverage

| Requirement | Tasks |
|---|---|
| FR-001 | T022, T028 |
| FR-002 | T038, T042 |
| FR-003 | T038, T041, T047 |
| FR-004 | T015 to T018, T038, T041 |
| FR-005 | T023, T030 |
| FR-006 | T038, T043 |
| FR-007 | T015, T018, T019 |
| FR-008 | T071, T073 |
| FR-009 | T072, T074 |
| FR-010 | T036, T040, T046 |
| FR-011 | T063 to T065 |
| FR-012 | T049, T062 |
| FR-013 | T056, T057, T059 |
| FR-014 | T002, T003 |
| FR-015 | T025, T029 |
| FR-016 | T037, T039, T044 |
| FR-017 | T040, T045 |
| FR-018 | T026, T033, T034, T040, T045 |
| FR-019 | T024, T031 |
| FR-020 | T063, T066, T067 |
| FR-021 | T063, T066, T095 |
| FR-022 | T009, T063, T066 |
| FR-023 | T016, T032, T036, T041, T054 |
| FR-024 | T027, T035 |
| FR-025 | T096, T097, T098 |
| SC-001, SC-002 | T051, T052 |
| SC-003 | T004 to T007, T070 |
| SC-004 | T010, T070 |
| SC-005 | T058, T060 |
| SC-006 | T071, T076 |

## Implementation strategy

US1 is the first deliverable: it ends the data loss, and it needs Phases 1 to 3. US4 ships with it, since the version goes up. US2 and US3 follow as separate increments, and the feature merges once all four pass.
