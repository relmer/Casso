# Contract: CassoLink Stream Rules, Program Version 2

## PC to program

| Byte | Meaning |
|------|---------|
| `$DC` | Escape: the next byte EOR `$20` is a packet byte |
| `$DD` | Heartbeat, about every 50 ms while the program waits |
| `$DE` | Resync: drop any partial packet, wait for `$C1` |
| `$DF` | Cancel the current operation |
| other | Packet bytes, framed as today: `$C1`, length low, length high, command, header EOR, payload, payload EOR |

The PC never sends a heartbeat while a request is being performed on the
Apple (from the last byte of a request to the first byte of its reply), so the
one-byte 6551 buffer only ever contains Cancel.

## Program to PC

Unescaped, as today. The PC times every reply in real time.

## Hello

New command `CMDHELLO`, no payload. The program replies with one Ready. The
PC sends Hello on connect, after the resync limit, and after Load
program.

## Ready

Sent once per Hello, and after each operation's Status. Never on a timer.
Idle no longer requests another Ready; the PC sends heartbeats instead.

## PC timeouts

- Reply to a request: 2 s of PC time from the request's last byte, or from
  the last byte received during the operation (Krunch progress, Acknowledge),
  longer for an operation without progress bytes (Format track, Time drive:
  its worst-case length plus 2 s); then
  resync and the request again, at most 3 times, then the fault is reported.
- Ready after Hello: 1 s, then Hello again.

## Shim

The PC doesn't send the shim an escape, heartbeat or resync, and sends
each program page in one write.

## Versions

`PROGVER` 2 in every build. SOS interpreter version up by one. The shim
version stays at 1.
