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
2. **The PC recovers a packet.** The Apple reads the rest of a packet with
   no poll-count timeout. A lost or damaged byte is recovered by the PC: its
   real-time reply timeout, then a resync byte that the Apple's packet reader
   recognizes anywhere. On resync the Apple drops any partial packet, returns
   to `main`, and sends Ready. The PC resends only after that Ready, and uses a
   complete valid reply if one arrives first. Heartbeat and resync can never be
   mistaken for packet bytes.
3. **Ready once per return to `main`.** The Apple sends Ready on each return to
   `main`: after a Hello, after a resync, after an operation's Status, and
   after the commands that end without a Status (the contract lists them). It
   does not repeat Ready during the wait that follows, so Readies can't pile
   up. `CassoLinkHost::AwaitReady` answering the newest buffered Ready
   (`1f4271979`) remains as a safety net.
4. **One write a packet.** The PC sends each packet in a single write, with
   `TCP_NODELAY` on TCP streams.
5. **PC gone.** When heartbeats stop, the Apple reports the PC silent and the
   wait continues; Escape abandons it. A long poll-count limit is acceptable
   only where its exact length doesn't matter.
6. **The shim stays.** `Shim.s` and the typed and audio bootstraps are
   left as they are, so saved CassoLink disks work. The PC loads the new
   program at connect when the versions differ.
7. **The program version goes up.** This covers `Program.s`, its modules, the
   network and W5100 builds, and `SosInterp.s`, which times its waits the same
   way. ADTPro and other foreign protocols are out of scope, and so is the
   cassette link, which uses its existing timing.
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
- Q: What does the Apple do once the PC is silent? → A: The status row reads "CassoLink: No reply", the wait continues, and Escape is accepted. A heartbeat
  or any packet clears the state. Silence never ends an operation by itself;
  the PC chooses when to resend or report a fault.
- Q: How are "20 missed heartbeats" measured without a clock? → A: The
  heartbeats are the clock. The Apple counts polls between heartbeats. The
  2026-12-22 session has the measure. A speed change can only report silence
  early, which costs a status row and nothing else.
- Q: Does a IIgs or //c Plus run at 1 MHz? → A: The program puts it at 1 MHz
  only around cycle-counted loops and delays. The hardware also slows itself
  for a 5.25 drive (see the 2026-12-22 session).
- Q: Is a resent request safe to perform twice? → A: Reads and writes are: a
  read reads again, and a write writes the same data again. Krunch is not, and
  the PC never resends it once the Apple has taken it. The contract lists what
  a resend does for each command.

### Session 2026-12-22

- Q: What happens after a resync byte? → A: The Apple drops any partial packet,
  returns to `main`, and sends Ready. The PC resends only after that Ready, and
  uses a complete valid reply if one arrives first, so a late reply on a
  buffered link never becomes a duplicate.
- Q: Which heartbeat gap is the silence measure? → A: The most recent measured
  gap, times 20, with a floor. A new wait does not reset it. It starts at a safe value at
  startup and after each Hello.
- Q: What replaces Idle's three jobs? → A: The motor run-on counts heartbeats.
  The PC-at-work indication and the label clear stay on the Idle packet, which
  the PC sends only when that state changes.
- Q: Does the cassette link take part? → A: No. It is half duplex with a long
  tone leader, so it can't take heartbeats. It uses its existing timing.
- Q: How is a IIgs run fast? → A: The program sets bit 7 of `$C036` at startup,
  clears it around each cycle-counted loop and delay, and restores the register
  at exit. (Revised 2026-12-26) It also clears the slot 6 motor detector, bit 2,
  so a IIgs stays fast while a 5.25 drive motor is on. Each cycle-counted disk
  loop sets 1 MHz itself.
- Q: How is a //c Plus run fast? → A: At startup the program clears the serial
  port's bit in the control word through the accelerator firmware at `$C7C7`
  (a set bit makes a port slow), and it restores
  the saved control word at exit. Port 6 stays at its default, so drive
  access slows the machine for about 50 ms.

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
   the PC's reply timeout runs out, **Then** the PC sends resync, the Apple
   sends Ready, the PC resends the request, and the operation succeeds.
4. **Given** a reply that arrives after the PC has sent resync, **When** the
   reply is complete and valid, **Then** the PC uses it and does not resend.
5. **Given** the Apple at the standard screen or in a Full Send with the PC
   connected, **When** the user presses F, V, or Q, **Then** the Key packet is
   sent at once, without another Ready.

### User Story 2 - A faster Apple fills the line (Priority: P1)

A user with a IIgs, a //c Plus, an accelerator, or Casso at Maximum gets
transfers run faster than on a 1 MHz Apple.

**Why this priority**: The speed of these machines is lost today, because the
whole session runs at 1 MHz.

**Independent Test**: The throughput matrix (SC-003) before and after.

**Acceptance Scenarios**:

1. **Given** a //c Plus on serial at 115,200 baud, **When** a whole disk is
   read, **Then** the line is busy a larger share of the time than at 1 MHz,
   and the KB/s rise accordingly.
2. **Given** a 1 MHz Apple, **When** the same disk is read, **Then** its KB/s
   are no lower than before.
3. **Given** a IIgs with no 5.25 drive motor on, **When** blocks are read from
   a hard disk, **Then** the KB/s rise as on a //c Plus. With a 5.25 motor on,
   the IIgs runs at 1 MHz and its KB/s are no lower than before.

### User Story 3 - The PC goes away (Priority: P2)

A user closes Casso Explorer, or the cable or network drops, in the middle of
an operation or a Full Send.

**Independent Test**: Close the PC side during a read, a write and a Full Send.

**Acceptance Scenarios**:

1. **Given** the Apple waiting for the PC, **When** heartbeats stop, **Then**
   about a second later (PC time on a 1 MHz Apple) the status row reads "CassoLink: No reply", and Escape ends the wait.
2. **Given** a Full Send in progress, **When** the PC closes, **Then** after
   about five seconds of silence the drive motor stops and the session screen
   reads that the send ended incomplete. Escape returns to the standard screen,
   and a PC that connects again (Hello) also clears the session and gets Ready.
3. **Given** the PC silent, **When** it starts sending again, **Then** the
   status row clears and the wait continues.

### User Story 4 - Existing CassoLink disks keep working (Priority: P1)

A user boots a CassoLink disk saved before this change, or types the bootstrap
or sends it as audio.

**Why this priority**: Users have boot disks from earlier versions, and a disk
that stopped connecting would look like a broken cable.

**Independent Test**: Boot a disk saved from the released Casso, connect, and
read a disk. Repeat with the typed and audio bootstraps.

**Acceptance Scenarios**:

1. **Given** an old shim, **When** it connects, **Then** the PC loads the new
   program and the link works.
2. **Given** an old program already running on the Apple, **When** the new PC
   connects, **Then** the PC reads the old version in its Ready and loads the
   new program.
3. **Given** the shim at full guest speed, **When** the PC sends the program
   one page per write, **Then** every page loads on the first attempt.
4. **Given** a shim that put a IIgs or //c Plus at 1 MHz, **When** the new
   program starts, **Then** the program sets the machine to its fast speed.

### Edge Cases

- A heartbeat or resync arrives at the shim. It must not: the PC sends neither
  until the program's Ready arrives.
- The CassoLink ProDOS disk's block driver uses the same link. It gets plain
  packets, as the shim does: no heartbeat, resync, or escaping.
- A heartbeat arrives while the Apple is busy with a drive. The 6551 has one
  byte of buffer; `pollcancel` takes any byte as Cancel today. A heartbeat
  must never cancel, so Cancel becomes a reserved-value test, and the PC sends
  heartbeats only when the next packet is the PC's to send.
- A resync arrives while the Apple is busy with a drive. It is not read inside
  a cycle-counted loop, and `pollcancel` drops it between sectors. The operation
  finishes and replies normally, and the PC uses that reply.
- A resync arrives in a write, between sectors. The write ends and the status
  row is briefly idle. The motor stays on, and the label, bars, Full Send
  screen, error row, and history do not change.
- A resync arrives while the Apple is idle or in the middle of a packet.
  Nothing visible changes.
- A key is pressed at the moment the PC starts a request. The 6551 can lose a
  byte of the request while the Key packet is sent. The PC's timeout and resync
  recover the request.
- Krunch stops replying after the Apple has taken it. The PC does not resend
  it, because a second krunch would run on a directory that no longer matches.
  The PC reports the fault.
- The Apple's speed rises 100 times mid-wait. Silence is reported early; nothing
  fails.
- A UDP datagram is lost (network build). The PC resends after its timeout;
  the Apple discards a partial packet on resync.
- A Casso guest is paused, in the debugger or otherwise, during an operation or
  on an idle link. The PC's timeouts run in real time, so the operation fails or
  the link disconnects. The owner accepted this on 2026-12-22.
- The cassette link. It is out of scope and uses its existing timing: no
  heartbeats, resync, or escaping (see Assumptions).
- An Apple /// running the SOS interpreter. Same heartbeat and resync rules.
  Its boot disk contains the program and no shim, so an older disk must be made
  again, and the PC reports that when it connects.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The PC MUST send a heartbeat about every 50 ms when, and only
  when, the next packet is the PC's to send: after a Ready, or an Acknowledge
  that requests a packet, including during a slow PC operation. The heartbeats
  MUST stop with the first byte of the PC's packet.
- **FR-002**: The program MUST treat PC silence as 20 times the most recent
  measured heartbeat gap, in polls, with a floor. A new wait MUST NOT reset
  the gap, and it MUST be set to a safe value at startup and after each Hello. The program
  MUST NOT end a wait on silence alone.
- **FR-003**: The program MUST read the rest of a packet with no poll-count
  timeout, except that with no byte for five silence periods the PC is gone. On
  resync, or with the PC gone, it MUST drop a partial packet, return to `main`,
  and send Ready.
- **FR-004**: The PC stream to the program MUST escape the four reserved
  values; the program MUST unescape them, inside and outside packets.
- **FR-005**: The PC MUST time each reply in real time and send resync on
  timeout. It MUST resend the request only after the Ready that follows the
  resync, MUST use a complete valid reply that arrives before that Ready, and
  MUST report the fault after a limited number of resends.
- **FR-006**: The program MUST send Ready on each return to `main`: after a
  Hello, after a resync, after an operation's Status, and after the commands
  that end without a Status (the contract lists them). It MUST NOT repeat Ready
  during the wait that follows.
- **FR-007**: The PC MUST send each packet in one write, and MUST set
  `TCP_NODELAY` on every TCP link.
- **FR-008**: The program MUST report PC silence on the status row, accept Escape
  to abandon the wait, and clear the state on the next byte from the PC.
- **FR-009**: A Full Send MUST stop the motor and report that it ended
  incomplete when the PC has been silent for about five seconds (five silence
  periods), and MUST return to the standard screen on Escape or on a new Hello.
- **FR-010**: Cancel MUST be a reserved value, so a heartbeat never cancels.
- **FR-011**: The program MUST run a IIgs or //c Plus at its fast speed except
  around cycle-counted loops and delays, which it MUST run at 1 MHz explicitly.
  A slowdown by the hardware for a 5.25 drive is accepted.
- **FR-012**: `LinkProgram::kProgramVersion`, the `PROGVER` of every build and
  of the SOS interpreter, MUST go up; the shim and the bootstraps MUST NOT
  change.
- **FR-013**: The PC MUST load the new program when Ready reports another
  version, from the shim or from an old program that sends Ready on a timer.
- **FR-014**: The PC MUST record, per link, bytes each way, elapsed time and
  line-busy share, and write them to the session trace.
- **FR-015**: `CassoLinkHost::AwaitReady` MUST continue to answer the newest
  buffered Ready.
- **FR-016**: The program MUST poll the keys (Escape, F, V, and Q) during the
  wait at `main`, and MUST send a Key packet as soon as F, V, or Q is pressed
  where that key applies.
- **FR-017**: The motor run-on after an operation MUST be counted in
  heartbeats, about two seconds of them.
- **FR-018**: The PC MUST send Idle only when its state changes: with a payload
  byte when its work between an operation's requests starts, and without one
  when the user's operation ends. After the first, the label and motor MUST
  stay on. After the second, the program MUST clear the label and start the motor
  run-on.
- **FR-019**: The PC MUST NOT resend Krunch once a Krunch progress packet has
  arrived.
- **FR-020**: The program MUST set a IIgs or //c Plus to its fast speed at
  startup, since the shim puts it at 1 MHz, and MUST restore the speed settings
  at exit.
- **FR-021**: On a IIgs the program MUST clear the slot 6 motor detector (bit 2
  of `$C036`) while it runs, MUST NOT change the detectors of the other slots,
  and MUST restore the register at exit.
- **FR-025**: On a IIgs's serial port the link MUST run at 230,400 baud, and
  MUST fall back to 115,200 when that rate fails.
- **FR-022**: On a //c Plus the program MUST clear the serial port's bit in
  the accelerator's control word, which makes the port fast, and MUST NOT
  change the bit for port 6.
- **FR-023**: The PC MUST NOT send heartbeats, resync, or escaped bytes on the
  cassette link, and the cassette build MUST use its existing timing.

- **FR-024**: On an idle link the PC MUST send a resync after 2 s with no packet
  from the Apple, and MUST disconnect after the third resync without a Ready.
  The Ready that follows MUST NOT change the screen or restart the motor
  run-on.

### Key Entities

- **Heartbeat**: a reserved byte from the PC, meaning "PC present".
- **Resync**: a reserved byte from the PC, meaning "drop any partial packet,
  return to `main`, and send Ready".
- **Escape**: a reserved byte from the PC; the next byte has bit 5 inverted.
- **Hello**: a packet from the PC requesting one Ready.
- **Throughput record**: machine, transport, speed, KB/s each way, line busy.

## Success Criteria *(mandatory)*

- **SC-001**: The fast-guest matrix passes every cell, three runs each: //e
  and //c; reply delay 0, 100, 200, and 1,000 ms; split 0 and 20 ms; gap 150
  and 1,000 ms. Today the cells with a late reply or a split packet fail.
- **SC-002**: No whole-disk read in the matrix marks a readable sector
  unreadable.
- **SC-003**: A throughput table, before and after, lists KB/s each way and
  line busy for each machine and transport measured. The "before" numbers are
  measured on the current code, ahead of any change to the protocol or the
  program. The table has Casso //e and //c at
  Normal and Maximum, //c Plus and IIgs at their speed, serial at 115,200, a IIgs
  at 230,400 in the "after" column if the trial in research R13 succeeds,
  Uthernet II, MAME unthrottled, and the owner's
  real //c.
- **SC-004**: No machine is slower than before, and a //c Plus and a IIgs are
  faster. Measured on 2026-12-22 (`throughput.md`): //c Plus reads 14 to 15%
  faster and writes 10 to 25% faster, and a IIgs 800K read 35% faster in MAME.
  The first draft's 50% figure was a guess. The line rate and the disk's
  rotation set a floor that the CPU's speed doesn't move: a 5.25 read at
  115,200 baud takes about 20 s of rotations and line time.
- **SC-005**: A CassoLink disk saved before this change connects and works.
- **SC-006**: With the PC closed mid-operation, the Apple status row reads "CassoLink: No reply" within 2 s on a 1 MHz Apple, and Escape returns to the standard
  screen. On the standard screen, with no operation, Escape ends CassoLink.

## Assumptions

- Real Apple serial cards and the //c ports deliver bytes at the line rate;
  the PC's heartbeat adds under 1% of line time at 115,200 baud.
- A IIgs with its default motor-on detector setting runs at 1.024 MHz from the
  moment the slot 6 motor goes on (`$C0E9`) until it goes off (`$C0E8`), not
  only during disk access. The program clears that detector while it runs.
- A //c Plus runs at 1.023 MHz for about 50 ms after any access to the I/O of
  port 1, 2, 5, or 6 whose bit in the control word is set. The program clears the
  serial port's bit. Without that, each poll of the port starts another 50 ms at
  1.023 MHz.
- Those slowdowns are not relied on for timing. The program sets 1 MHz itself
  around each cycle-counted loop and delay.
- The cassette link can use its existing timing safely. The IIgs, //c, //c Plus,
  and Apple /// have no cassette jacks, an emulated guest's cassette port is
  read in guest time, and Casso guests link over TCP.
- The owner's only real Apple is a //c; other real machines are measured in
  emulation.
