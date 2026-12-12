# Feature Specification: CassoLink Timing at Any Apple Speed

**Feature Branch**: `058-cassolink-heartbeat`
**Created**: 2026-12-11
**Status**: Draft
**Input**: Description from the owner: "CassoLink times every wait on the Apple by counting poll loops, so when the Apple runs faster than real time (an emulator at full speed, an accelerator, a IIgs or //c Plus) its timeouts shrink and transfers fail or lose data. Fix it inside CassoLink with PC heartbeats and recovery by the PC. Measure throughput per machine."

## Background

The Apple side of CassoLink (`CassoEmuCore/CassoLink/Apple/`) measures every
wait in poll loops. `Program.s` converts a count of seconds (`tmolen`) into
rounds of polls; `SosInterp.s` assumes 1,000 polls a second (`POLLS`). A
second at 1 MHz is a tenth of a second at 10 MHz and a hundredth at 100 MHz.

Three things follow today:

- **Emulators at full speed fail.** A Casso //e or //c run unpaced against
  `CassoLinkSession` over loopback TCP ran 41 to 102 times real speed. It
  passes only when the PC replies at once. A PC reply 100 to 200 ms late fails
  a put (`8007000D`, `800704D5`), and a whole-disk read marks sectors
  unreadable: silent data loss. A packet split into two writes 20 ms apart
  fails every operation. MAME unthrottled failed until `1f4271979` made
  `CassoLinkHost::AwaitReady` answer the newest buffered Ready.
- **Fast Apples are slowed to 1 MHz.** `Program.s` puts a IIgs or a //c Plus
  at 1 MHz for the whole session because its waits are cycle-counted.
- **Throughput is bounded by the 6502.** A 2026-11-28 measurement (T1558)
  found the wire busy about 40% of the time: about 21 ms compressing and
  23 ms computing CRCs per page, reads of 3.3 to 4.6 KB/s, and a send loop of
  about 86 cycles a byte against 89 on the wire at 115,200 baud and 1 MHz.
  Higher baud, bigger packets and windowing gained nothing. A faster Apple
  fills the line only if its waits stop depending on its speed.

Fast floppies (spec 056) put Casso at Maximum whenever a floppy drive is
active (`EmulatorShell::ApplyLoadTurbo`). A Full Send from a Casso Apple reads
or writes its drive throughout, so it runs at Maximum even at Normal speed.
Every Casso user therefore has a fast guest on the link today.

## Decisions

The owner agreed to this design before the spec was written. It is settled,
not open.

1. **Heartbeats.** While the Apple waits for the PC, before a reply and during
   a slow PC operation, the PC sends a heartbeat byte about every 50 ms. The
   Apple's measure of PC silence is "about 20 heartbeats missed" (about 1 s of
   PC time), whatever the guest's speed, including a speed change during the
   wait. No calibration step, and no poll-count timeout on these waits.
2. **The PC recovers a packet.** The Apple waits for the rest of a packet with
   no poll-count timeout. A lost or damaged byte is recovered by the PC: its
   real-time reply timeout, then a resync byte that the Apple's packet reader
   recognizes anywhere, then a resend. Heartbeat and resync can never be
   mistaken for packet bytes.
3. **Ready once, on request.** The Apple sends Ready once, in answer to a
   short Hello from the PC, never on a timer, so Readies can't pile up.
   `CassoLinkHost::AwaitReady` answering the newest buffered Ready
   (`1f4271979`) remains as a safety net.
4. **One write a packet.** The PC sends each packet in a single write, with
   `TCP_NODELAY` on TCP streams.
5. **PC gone.** When heartbeats stop, the Apple reports the PC silent and
   waits; Escape abandons the wait. A long poll-count limit is acceptable only
   where its exact length doesn't matter.
6. **The shim stays.** `Shim.s` and the typed and audio bootstraps are
   left as they are, so saved CassoLink disks work. The PC loads the new
   program at connect when the versions differ.
7. **The program version goes up.** This covers `Program.s`, its modules, the
   network and W5100 builds, and `SosInterp.s`, which times its waits the same
   way. ADTPro and other foreign protocols are out of scope.
8. **`$C0E0` slowdown.** Settled in the plan (research R6): not adopted.

## Clarifications

### Session 2026-12-11

- Q: How are heartbeat and resync distinguished from packet bytes? → A: The PC
  escapes its stream to the program. Four byte values are reserved: escape,
  heartbeat, resync and cancel. A packet byte with one of those values is sent as the
  escape byte and the value with bit 5 inverted. The packet start `$C1` and
  the header and EOR checks are retained. The Apple's stream to the PC is not
  escaped, since the PC times it in real time. Escaping applies only to the
  program, not to the shim.
- Q: What does the Apple do once the PC is silent? → A: The status row reads "PC not
  answering", the wait continues, and Escape is accepted. A heartbeat
  or any packet clears the state. Silence never ends an operation by itself;
  the PC chooses when to resend or report a fault.
- Q: How are "20 missed heartbeats" measured without a clock? → A: The
  heartbeats are the clock. The Apple counts polls between heartbeats and
  declares silence after 20 times the longest gap seen in the current wait,
  with a floor. A speed change can only report silence early, which costs a
  status row and nothing else.
- Q: Does a IIgs or //c Plus run at 1 MHz? → A: Only inside the
  cycle-counted disk loops and the cassette build. The rest of the program
  runs at the machine's speed, which is where the throughput gain comes from.
- Q: Is a resent request safe to perform twice? → A: Yes. Every request is
  idempotent: a read reads again, a write writes the same data again.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - A fast Apple transfers without errors (Priority: P1)

A user links Casso Explorer to a Casso Apple at Maximum (or during a fast
floppy load), to MAME unthrottled, or to an accelerated real Apple. Reads,
writes, puts and Full Sends finish without errors, whatever the PC's delays.

**Why this priority**: Today this loses data silently.

**Independent Test**: The fast-guest matrix in
`ScenarioTests/CassoLinkFastGuestTests.cpp`.

**Acceptance Scenarios**:

1. **Given** a Casso //e or //c running unpaced, **When** the PC replies to each
   request 0, 100, 200 or 1,000 ms late, **Then** every operation succeeds and
   a whole-disk read has no sector marked unreadable that the disk can read.
2. **Given** the same guest, **When** each packet arrives at the Apple in two
   pieces 20 ms apart, **Then** every operation succeeds.
3. **Given** a byte dropped or damaged inside a packet to the Apple, **When**
   the PC's reply timeout runs out, **Then** the PC sends resync, resends the
   request, and the operation succeeds.

### User Story 2 - A faster Apple fills the line (Priority: P1)

A user with a IIgs, a //c Plus, an accelerator, or Casso at Maximum gets
transfers run faster than on a 1 MHz Apple.

**Independent Test**: The throughput matrix (SC-003) before and after.

**Acceptance Scenarios**:

1. **Given** a //c Plus or IIgs on serial at 115,200 baud, **When** a whole
   disk is read, **Then** the line is busy a larger share of the time than
   at 1 MHz, and the KB/s rise accordingly.
2. **Given** a 1 MHz Apple, **When** the same disk is read, **Then** its KB/s
   are no lower than before.

### User Story 3 - The PC goes away (Priority: P2)

A user closes Casso Explorer, or the cable or network drops, in the middle of
an operation or a Full Send.

**Independent Test**: Close the PC side during a read, a write and a Full Send.

**Acceptance Scenarios**:

1. **Given** the Apple waiting for the PC, **When** heartbeats stop, **Then**
   about a second later (PC time on a 1 MHz Apple) the status row reads "PC
   not answering", and Escape ends the wait.
2. **Given** a Full Send in progress, **When** the PC closes, **Then** the
   drive motor stops, the session screen reads that the send ended
   incomplete, Escape returns to the standard screen, and a PC that connects
   again (Hello) also clears the session and gets Ready.
3. **Given** the PC silent, **When** it starts sending again, **Then** the
   status row clears and the wait continues.

### User Story 4 - Existing CassoLink disks keep working (Priority: P1)

A user boots a CassoLink disk saved before this change, or types the bootstrap or sends it as audio.


**Acceptance Scenarios**:

1. **Given** an old shim, **When** it connects, **Then** the PC loads the new
   program and the link works.
2. **Given** an old program already running on the Apple, **When** the new PC
   connects, **Then** the PC reads the old version in its Ready and loads the
   new program.
3. **Given** the shim at full guest speed, **When** the PC sends the program
   one page per write, **Then** every page loads on the first attempt.

### Edge Cases

- A heartbeat or resync arrives at the shim. It must not: the PC sends neither
  until the program's Ready arrives.
- A heartbeat arrives while the Apple is busy with a drive. The 6551 has one
  byte of buffer; `pollcancel` takes any byte as Cancel today. A heartbeat
  must never cancel, so the PC doesn't send a heartbeat while the Apple is busy on
  a request, and Cancel becomes a reserved-value test.
- The Apple's speed rises 100 times mid-wait. Silence is reported early; nothing
  fails.
- A UDP datagram is lost (network build). The PC resends after its timeout;
  the Apple discards a partial packet on resync.
- The cassette build. Its audio encoding is timed in cycles and requires
  1 MHz; its timing stays and is outside the throughput goal.
- An Apple /// running the SOS interpreter. Same heartbeat and resync rules.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The PC MUST send a heartbeat about every 50 ms whenever the
  program waits for its next packet, including during a slow PC operation.
- **FR-002**: The program MUST treat PC silence as about 20 heartbeat gaps
  measured by polls between heartbeats in the current wait, never as a fixed
  poll count, and MUST NOT end a wait on silence alone.
- **FR-003**: The program MUST read the rest of a packet with no poll-count
  timeout, and MUST drop a partial packet and wait for a new start on resync.
- **FR-004**: The PC stream to the program MUST escape the four reserved
  values; the program MUST unescape them, inside and outside packets.
- **FR-005**: The PC MUST time each reply in real time, and on timeout send
  resync and resend the request, up to a retry limit, then report the fault.
- **FR-006**: The program MUST send Ready only in answer to Hello, and after an
  operation's Status, never on a timer.
- **FR-007**: The PC MUST send each packet in one write, and MUST set
  `TCP_NODELAY` on every TCP link.
- **FR-008**: The program MUST report PC silence on the status row, accept Escape
  to abandon the wait, and clear the state on the next byte from the PC.
- **FR-009**: A Full Send MUST stop the motor and report that it ended
  incomplete when the PC goes silent, and MUST return to the standard screen
  on Escape or on a new Hello.
- **FR-010**: Cancel MUST be a reserved value, so a heartbeat never cancels.
- **FR-011**: The program MUST run a IIgs or //c Plus at the machine's speed
  except inside the cycle-counted disk loops.
- **FR-012**: `PROGVER` MUST go up in every build (serial, IIgs, network,
  W5100); the SOS interpreter's version MUST go up; the shim and the
  bootstraps MUST NOT change.
- **FR-013**: The PC MUST load the new program when Ready reports another
  version, from the shim or from an old program that sends Ready on a timer.
- **FR-014**: The PC MUST record, per link, bytes each way, elapsed time and
  line-busy share, and write them to the session trace.
- **FR-015**: `CassoLinkHost::AwaitReady` MUST continue to answer the newest
  buffered Ready.

### Key Entities

- **Heartbeat**: a reserved byte from the PC, meaning "PC present".
- **Resync**: a reserved byte from the PC, meaning "drop any partial packet".
- **Escape**: a reserved byte from the PC; the next byte has bit 5 inverted.
- **Hello**: a packet from the PC requesting one Ready.
- **Throughput record**: machine, transport, speed, KB/s each way, line busy.

## Success Criteria *(mandatory)*

- **SC-001**: The fast-guest matrix passes every cell, three runs each: //e
  and //c; reply delay 0, 100, 200 and 1,000 ms; split 0 and 20 ms; gap 150
  and 1,000 ms. Today 8 of 12 cells fail on each machine.
- **SC-002**: No whole-disk read in the matrix marks a readable sector
  unreadable.
- **SC-003**: A throughput table, before and after, lists KB/s each way and
  line busy for each machine and transport measured: Casso //e and //c at
  Normal and Maximum, //c Plus and IIgs at their speed, serial at 115,200 and
  230,400 where supported, Uthernet II, MAME unthrottled, and the owner's
  real //c.
- **SC-004**: On a //c Plus, IIgs or Casso at Maximum, whole-disk reads are at
  least 50% faster than before; on a 1 MHz Apple they are no slower.
- **SC-005**: A CassoLink disk saved before this change connects and works.
- **SC-006**: With the PC closed mid-operation, the Apple status row reads "PC not
  answering" within 2 s on a 1 MHz Apple, and Escape returns to the standard
  screen.

## Assumptions

- Real Apple serial cards and the //c ports deliver bytes at the line rate;
  the PC's heartbeat adds under 1% of line time at 115,200 baud.
- The IIgs and //c Plus slow themselves for slot 6 and IWM disk access, so
  only the program's cycle-counted loops need an explicit 1 MHz.
- The owner's only real Apple is a //c; other real machines are measured in
  emulation.
