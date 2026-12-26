# Implementation Plan: CassoLink Timing at Any Apple Speed

**Branch**: `058-cassolink-heartbeat` | **Date**: 2026-12-11 | **Spec**: [spec.md](spec.md)

## Summary

Measure today's throughput first. Then replace the program's poll-count
timeouts with PC heartbeats, move packet recovery to the PC (real-time timeout,
resync, Ready, resend), send Ready once per return to `main`, and send each
packet in one write with `TCP_NODELAY`. Then run a IIgs and a //c Plus at full
speed outside the cycle-counted loops, and measure throughput again.

## Technical Context

**Language**: C++ (host, MSVC), 6502 assembly (`Program.s`, modules,
`SosInterp.s`) built by the tree's assembler through `AppleSources.targets`
**Testing**: UnitTest with mocks for the host (`CassoLinkHost`, codec), and with
the host, the assembled program, and an in-memory Apple on one virtual clock for
the fast-guest matrix and the guest-time throughput (`VirtualTimeRig.h`);
ScenarioTests for the guest over a real line (two cells in
`CassoLinkFastGuestTests.cpp`, MAME's throughput, the existing CassoLink
scenario classes)
**Constraints**: Shim and bootstraps left as they are; NMOS 6502 code; the 6551 has
a one-byte receive buffer

## Constitution Check

Clean-room: protocol and code are written for Casso. UnitTest has no real time,
files, sockets, or devices. The fast-guest matrix is there by the owner's
decision, since the Apple, its disks, and the clock are all in memory. Guests that need a real line or another emulator run in ScenarioTests.
No line limits apply.

## Design

### First step: baseline

SC-003's "before" numbers are measured on the current code, before any other
step. Add the host's throughput counters (R8) and `scripts/LinkThroughput.ps1`,
run the script on this branch's base for each machine and transport, and commit
`throughput.md`. The counters and script change neither the protocol nor the
program.

### Apple side

- **Reader** (`getbt`, `getbtq`, `getenvt`, `getpayload` in each byte-I/O
  build): `getbt` returns the next unescaped byte, consumes heartbeats,
  unwinds to `main` on a resync, and maintains the silence state. The short
  limit of `getbtq` is removed; it becomes `getbt`. The network build's timed
  receive is in the shim, so the program calls it for a single check and counts
  the polls itself.
- **Resync** (R10): the stack is reset and the program jumps to `main`, which
  sends Ready. This path is separate from `cancel`, which turns the motor off
  and clears a Full Send's prompt.
- **Damaged packets**: `drain` finds the end of a damaged packet by a gap in
  polls, so it is removed. A sector whose bytes all arrive but whose CRC fails
  gets its NAK at once. Any other damage is recovered by the PC's resync.
- **Stale bytes**: received bytes are discarded directly before a Ready and
  before an Acknowledge that requests a packet, except for a Cancel.
- **Silence** (R2): polls between heartbeats, 20 times the most recent measured
  gap, with a floor. A new wait does not reset the gap. Reported on the status
  row; Escape abandons the wait to the main loop. Five silence periods replace `PCGONE`: the
  motor goes off, the link-lost line is drawn, and a Full Send reads that it
  ended incomplete. The seconds counted by `nopc` are removed. The work `pcok`
  does for a new connection moves to Hello.
- **Ready**: sent on each return to `main` (the contract has the list) and not
  repeated. The "Ready after a second" loop and the 100 ms delay after an Idle
  are removed.
- **Keys**: `main` polls Escape, F, V, and Q once per Ready today. With one
  Ready per return to `main`, that poll moves into the wait for the next packet,
  between polls for a byte, and a Key packet is sent as soon as a key is
  pressed.
- **Idle** (R11): the motor run-on counts 40 heartbeats in place of `IDLEOFF`
  Idles. An Idle with a payload byte sets a flag that stops the run-on count, and
  one without clears the flag and the label. Ready follows both. The count
  starts at zero with each operation, as `idles` does in `begin`.
- **Cancel**: `pollcancel` compares with `$DF` and drops other bytes, including
  a resync. The pauses, `dowaitkey` and the block module's wait for a disk, also
  end on a resync or a packet start.
- **Speed** (R3, R9): `slow` and `fast` macros around each cycle-counted loop
  and delay on a IIgs and a //c Plus.
  - The shim's `slow` routine puts both machines at 1 MHz before the program is
    loaded, and the shim can't change. The program sets the fast speed at its
    startup. `SHIMGS` has the speed from before the shim, so the program
    doesn't clear it until exit.
  - The W5100 build has no slowdown in its shim. Its startup call to `gsslow`,
    which also stores the original speed in `SHIMGS`, is changed to store the
    speed and set the fast speed.
  - IIgs: bit 7 of `$C036` alone is changed, and `gsrestore` restores it at exit.
    `gsfast` and `gsslow1` in `Block.s` are removed.
  - //c Plus: the control word is read, saved, and written through `$C7C7` with
    the serial port's bit clear, as a set bit makes a port slow, and restored at
    exit. Port 6 stays at its default. A read of `$C0D0` sets 1 MHz around a
    loop, and on each round of `delayms` and the tone (R9).
  - Load program restores the control word and sets 1 MHz before the jump to
    the shim.
- **Space** (R14): Measure track (`domeasure`, `sendmeasure`, and `msfind`) moves
  from `Program.s` to a new module, `Modules/Measure.s`, which the PC loads with
  `CassoLinkHost::EnsureModule` before each `MeasureTrack`. It moves before the
  new reader goes in. If a build doesn't fit after that, startup code moves to
  `$3800`, under `PAGEBUF`.
- **Wait for key**: "Key with 0 each second" stays poll counted; its exact
  length doesn't matter.
- **Cassette build**: its reader, timed Ready, and Cancel packet stay, selected
  by the `CASSETTE` conditional.
- **SOS interpreter**: the same reader, silence, and Ready rules.
- **Version**: `LinkProgram::kProgramVersion` from 126 to 130, which is the
  `PROGVER` of every build and of the SOS interpreter.

### PC side

- **`CassoLinkHost`**: escaping in `SendPacket`, one write a packet; a
  heartbeat timer that runs from a Ready, or an Acknowledge that requests a
  packet, to the first byte of the PC's packet, and shares the send lock so a
  heartbeat never lands inside a packet; throughput counters (R8).
- **Recovery** (R10): real-time reply timeout, then resync. A complete valid
  reply is used if it arrives before the Ready; otherwise the Ready is followed
  by the resend, up to the limit.
- **Resend guards**: the `taken` check in `CassoLinkHost::Krunch` stays, so a
  krunch the Apple has started is never run again. Set speed is not resent. The
  contract lists every command.
- **Turn** (R12): a flag for whose turn it is to send replaces the stale-Ready
  discard in `CassoLinkHost::AwaitReady` and the second-Ready test in
  `CassoLinkHost::ReadReply`.
- **Hello**: replaces Idle in `CassoLinkHost::PromptReady` and
  `CassoLinkSearch::Probe`, and is sent after `CassoLinkConnector` opens the port
  at a new speed.
- **Idle**: `CassoLinkHost::ServeReady` no longer sends one after each Ready.
  The session sends an Idle without a payload when the user's operation ends.
  `CassoLinkHost::AnswerBusy` becomes one Idle with a payload byte when the work
  starts, and heartbeats run until it ends.
- **Cancel**: sent as `$DF`.
- **Cassette link**: no heartbeats, resync, Hello, or escaping.
- **Transports**: `TCP_NODELAY` on every TCP socket (Casso on port N,
  Uthernet II); serial writes as one `WriteFile`.
- **Other receivers**: no escaping, heartbeats, or resync to the shim, a program
  of another version, ADTPro's client, or the ProDOS virtual drive driver
  (`VirtualDrive.s`).
- **Idle link** (R12): `CassoLinkSession::Run` disconnects after `kSilenceMs`
  with no packet, and an idle Apple sends nothing under the new Ready rule. The PC sends a resync after 2 s with no packet from the Apple, and disconnects after the third resync without a Ready (FR-024).

### Throughput

`scripts/LinkThroughput.ps1` writes `specs/058-cassolink-heartbeat/throughput.md`.
The first step measured whole-disk reads and writes per machine and transport in
real time for "before", and again after the speed work. The script now computes
Casso's serial rows in guest time, from a few tracks and runs of blocks in
`UnitTest/CassoLink/CassoLinkGuestThroughputTests.cpp`, and measures MAME's in
real time with `-Mame`.

On a IIgs, whole-disk 5.25 reads run with the motor on and so at 1 MHz. The gain
there is in block transfers with the motor off.

## Project Structure

```text
CassoEmuCore/CassoLink/Apple/Program.s, Modules/*.s, SosInterp.s, MemoryMap.md
CassoEmuCore/CassoLink/CassoLinkHost*.cpp, CassoLinkCodec.*, CassoLinkSearch.cpp, CassoLinkSession.cpp, Session/, Host/
CassoEmuCore/CassoLink/LinkProgram.h
CassoEmuCore/Seams/Win32TcpStream.cpp, Win32HostSocket.cpp
UnitTest/CassoLink/VirtualTimeLine.h, VirtualTimeRig.h, CassoLinkFastGuestMatrixTests.cpp, CassoLinkGuestThroughputTests.cpp
UnitTest/CassoLink/CassoLinkHeartbeatTests.cpp, CassoLinkThroughputTests.cpp, ProgramWaitTests.cpp, ProgramSpeedTests.cpp, and the existing classes there
ScenarioTests/CassoLinkFastGuestTests.cpp, CassoLinkThroughputTests.cpp, CassoLinkAcceleratorTests.cpp
scripts/LinkThroughput.ps1
```

## Risks

- Program space: the program must end below `PAGEBUF` at `$3800` in every build,
  and it is nearly full. A draft of the new code fits in every build once
  Measure track is a module (R14).
- The 6551 buffer: heartbeats run only while the next packet is the PC's to send
  (contract). A request can follow a heartbeat directly, so the program's work
  on a heartbeat must fit in one byte time at 115,200 baud. The exception is
  redrawing the status row after a silence. A request lost there is recovered
  by resync.
- A key pressed as a request arrives: the Key packet and the request cross, and
  the 6551 can lose a byte. Recovered by resync, at the cost of one timeout.
- A reply damaged ahead of a Ready can make the PC read the Ready as part of the
  damaged packet. The PC sends resync again after a second.
- Old programs: the PC must recognize a timed Ready from version 126 or
  earlier and load the program (FR-013).
- //c Plus: the serial port's bit depends on the `$C7C7` firmware, and
  no real //c Plus is available to confirm it, so it is checked in emulation
  (R9). With the bit set, the program runs
  at 1.023 MHz, as fast as today.
- Startup at the fast speed before every loop has its explicit 1 MHz would break
  disk writes, so both changes go in together.
- Data in modules (`Block.s` runs) uses `$DB` as a run escape; the
  stream escape sits beneath it and doesn't interact.
