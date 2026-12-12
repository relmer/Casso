# Implementation Plan: CassoLink Timing at Any Apple Speed

**Branch**: `058-cassolink-heartbeat` | **Date**: 2026-12-11 | **Spec**: [spec.md](spec.md)

## Summary

Replace the program's poll-count timeouts with PC heartbeats, move packet
recovery to the PC (real-time timeout, resync, resend), send Ready only on
Hello, and send each packet in one write with `TCP_NODELAY`. Then let a IIgs
and a //c Plus run at full speed outside the disk loops, and measure
throughput per machine before and after.

## Technical Context

**Language**: C++ (host, MSVC), 6502 assembly (`Program.s`, modules,
`SosInterp.s`) built by the tree's assembler through `AppleSources.targets`
**Testing**: UnitTest with mocks for the host (`CassoLinkHost`, codec);
ScenarioTests for the guest (`CassoLinkFastGuestTests.cpp`, the existing
CassoLink scenario classes)
**Constraints**: Shim and bootstraps left as they are; NMOS 6502 code; the 6551 has
a one-byte receive buffer

## Constitution Check

Clean-room: protocol and code are written for Casso. Tests use mocks only in
UnitTest; real guests run in ScenarioTests. No line limits apply.

## Design

### Apple side

- **Reader** (`getbt`, `getbtq`, `getenvt`, `getpayload` in each byte-I/O
  build): `getbt` returns the next unescaped byte, consumes heartbeats,
  returns a resync flag that unwinds to the packet start, and maintains the
  silence state. `getbtq`'s one-second limit is removed; it becomes `getbt`.
- **Silence** (R2): polls between heartbeats, 20 times the longest gap, with a
  floor. Reported on the status row; Escape abandons the wait to the main loop.
- **Ready**: sent on Hello and after Status. The "Ready after a second" loop
  and Idle's 100 ms Ready are removed; Idle becomes a no-op reply.
- **Cancel**: `pollcancel` compares with `$DF` and ignores other bytes.
- **Speed** (R3): `slow` and `fast` macros around the disk loops on a IIgs and
  a //c Plus; the session-wide slowdown is removed.
- **Wait for key**: "Key with 0 each second" stays poll counted; its exact
  length doesn't matter.
- **SOS interpreter**: the same reader and Ready rules.
- **Version**: `PROGVER` 2; SOS interpreter version up.

### PC side

- **`CassoLinkHost`**: escaping in `SendPacket`, one write a packet; a
  heartbeat timer that runs while a reply is awaited or a slow PC step runs;
  real-time reply timeout with resync and resend; Hello on connect;
  throughput counters (R8).
- **Transports**: `TCP_NODELAY` on every TCP socket (Casso on port N,
  Uthernet II); serial writes as one `WriteFile`.
- **Shim path**: no escaping.

### Throughput

`scripts/LinkThroughput.ps1` runs a whole-disk read and write per machine and
transport and writes `specs/058-cassolink-heartbeat/throughput.md`. Run once
on the current master for "before", again after.

## Project Structure

```text
CassoEmuCore/CassoLink/Apple/Program.s, Modules/*.s, SosInterp.s, NetStack.s
CassoEmuCore/CassoLink/CassoLinkHost*.cpp, CassoLinkCodec.*, Session/, Host/
UnitTest/CassoLinkHeartbeatTests.cpp, CassoLinkCodecTests.cpp
ScenarioTests/CassoLinkFastGuestTests.cpp
scripts/LinkThroughput.ps1
```

## Risks

- The 6551 buffer: the PC never sends a heartbeat during a request (contract).
- Old programs: the PC must recognize a timed Ready from version 1 and
  load the program (FR-013).
- Data in modules (`Block.s` runs) uses `$DB` as a run escape; the
  stream escape sits beneath it and doesn't interact.
