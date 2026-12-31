# Contract: CassoLink Stream Rules, Program Version 133

These rules apply between the PC and the program on a serial, W5100, or network
link, and to the SOS interpreter. The cassette link is excluded (see "Cassette
link"), and so are the other receivers on a link (see "Other receivers").

## PC to program

| Byte | Meaning |
|------|---------|
| `$DC` | Escape: the next byte EOR `$20` is a packet byte |
| `$DD` | Heartbeat, about every 50 ms while the next packet is the PC's to send |
| `$DE` | Resync: drop any partial packet, return to `main`, send Ready |
| `$DF` | Cancel the current operation; at `main`, with no operation, it is dropped, and no Ready is sent |
| other | Packet bytes, framed as today: `$C1`, length low, length high, command, header EOR, payload, payload EOR |

An escaped byte is `$FC` to `$FF`, so a byte in `$DC`..`$DF` is always a reserved
byte, even directly after an escape.

A card run through its Pascal firmware uses the text form, two characters a
byte, for the reserved bytes as for the others: a packet is escaped first and
then written as text.

The PC sends heartbeats only when the next packet is the PC's to send: after a
Ready, or after an Acknowledge that requests a packet (a sector, a block, or a
piece of a track). The heartbeats stop with the first byte of the PC's packet.
Each one is due 50 ms after the end of the one before it, so a slow write isn't
followed by two close together, which the Apple would measure as a short gap.
An Acknowledge that is itself the reply, as for Set speed and Load module, does
not start them; the Ready after it does.

A Ready stays good until the PC sends a packet, a Hello, or a resync, however
old it is. A Hello or a resync ends the PC's turn, so the heartbeats stop until
the Ready that follows. When the PC ends a write at an Acknowledge that
requested a packet, it sends a resync and waits for the Ready before its next
request.

## Program to PC

Unescaped, as today. The PC times every reply in real time.

## Hello

New command `CMDHELLO`, `$FF`, no payload. The program returns to `main` and sends one
Ready. The PC sends Hello on connect, after it opens its port at a new speed,
and after Load program, and again each second until a Ready arrives. Its bytes
are outside `$DC`..`$DF`, so the packet is the same for a shim or an older
program, both of which send Ready after a command they don't have.

A Hello indicates a new connection: the program ends a Full Send's session,
clears the label, the bars, and the error row, and sets the silence measure to
its starting value. It is taken at any wait for a packet, including a write's
wait for a sector, and it ends that operation with no Status.

## Ready

The program sends Ready on each return to `main`, and does not repeat it during
the wait that follows. It returns to `main`:

- once at startup;
- after a Hello and after a resync;
- after an operation's Status, and after Cancel;
- after the commands that end without a Status: Label, Log, Drive note, Session
  screen, Set columns, Idle, Set speed and Load module (after their reply), Wait
  for key and Wait for a disk or key (after the Key packet), List block devices
  and Sider probe (after their reply), a Debug build's fault command, Load
  program on the SOS interpreter, which has no shim, and a command the program
  doesn't have.

Bit 3 of Ready's drive map is set while a Full Send's screen is up. A Hello and a
Session screen without a session both clear it. After it connects, the PC sends
the standard screen until a Ready has the bit clear, at most 5 times.

A damaged packet at `main` is dropped without a Ready. The PC's timeout and
resync recover it.

In a write's wait for a sector, a block, or a piece of a track, a packet that
fails its CRC gets a NAK at once. A packet with a damaged header, another command,
or another sector's or block's number is dropped, and the wait goes on.

Directly before a Ready, and before an Acknowledge that requests a packet, the
program discards the bytes already received, except that a Cancel among them is
acted on. The PC doesn't send a packet before either one, so those bytes can only be
stale resyncs. Without this, a resync sent during a slow operation would be
read after the operation's reply and end the next request.

## Idle

The PC sends Idle only when its state changes, not in answer to each Ready:

| Idle | Sent when | Effect on the Apple |
|------|-----------|---------------------|
| With a payload byte | The PC's work between an operation's requests starts | The label and the motor stay on, with no run-on limit |
| Without a payload | The user's operation ends | The label is cleared and the motor run-on starts |

An Idle with a payload byte is in effect until the next Idle, the next request
of the PC's, or a Hello, whichever is first. The PC sends another when more work follows that
request.

Ready follows either one, as after Label, because clearing a row takes longer
than a byte on the line.

The motor run-on is 40 heartbeats, about two seconds, counted in the wait at
`main` from the end of the last operation. An Idle without a payload starts the
count again. The motor goes off at the last of them unless an Idle with a
payload byte is in effect.

## Keys

The program polls the keys during the wait at `main`, between polls for a byte.
F, V, and Q send a Key packet at once, under the same conditions as today: F on
the standard screen, V and Q during a Full Send. Escape on the standard screen
ends CassoLink. No Ready follows a Key packet sent this way, and the PC's
turn to send continues. The PC reads Key packets during its heartbeats.

A 6551 stores one received byte, so a request that arrives while a Key packet
is sent is lost. During a Full Send the PC's next request follows Ready at once.
So V and Q are sent ahead of Ready, or in the wait only after a heartbeat, which
the PC sends when it has no request ready.

## Silence

The program counts polls between heartbeats. The measure is the most recent
gap measured between two heartbeats of one wait. A new wait does not reset it.
Its floor is the polls in 50 ms at 1 MHz. A heartbeat found on the first poll was
already received and is not measured. The measure starts at a safe value, the
polls in 50 ms at the fastest guest supported, at startup and after each Hello.

- **Silent**: 20 times the measure with no byte. The status row reads "PC not
  answering", and Escape is accepted. The next byte ends the silence, but the
  row is drawn only where the PC doesn't send, as the 6551 loses the bytes that
  arrive while it is drawn: after a whole packet or a resync, before an
  Acknowledge, and at a heartbeat in a pause for a key. With heartbeats alone, an
  idle link's row is drawn after the PC's next resync, within about 2 s. While
  the PC works between an operation's requests, it is drawn at the next request.
  A silence inside a packet doesn't draw the row until the packet is dropped.
- **Gone**: five times that, about five seconds. The motor goes off, a Full Send
  reads that it ended incomplete, and the history gets its link-lost line. The
  label and the bars are not cleared. A write in progress goes on when its next
  packet arrives, and the program starts the motor again before it writes.

Neither ends the wait, with one exception. Inside a partial packet no heartbeat
arrives, so when no byte arrives for the Gone time, the program drops the
partial packet, returns to `main`, and sends Ready. This is the one poll-counted
limit inside a packet, and a resync ends the packet long before it.

The row can read "PC not answering" for a second or more
after a damaged packet, as heartbeats stop while a reply is due.

## Resync on the Apple

- **At `main` or in the middle of a packet**: the partial packet is dropped and
  Ready is sent. Nothing visible changes.
- **In a write, at the wait for a sector**: the write ends, and Ready is sent
  with no Status. The status row is briefly idle. The motor stays on. The label,
  bars, Full Send screen, error row, and history do not change.
- **During drive work**: the byte is not read inside a cycle-counted loop, and
  `pollcancel` drops it between sectors. The operation finishes and replies
  normally.
- **In Wait for key or Wait for a disk or key**: the pause ends and Ready is
  sent. A `$C1` there does the same, as it can only be a new connection's
  packet, and ends the session as a Hello does. A Cancel ends the pause too.
  Heartbeats and other bytes are dropped.

## PC timeouts and resends

- Reply to a request: 2 s of PC time from the request's last byte, or from
  the last byte received during the operation (Krunch progress, Acknowledge),
  longer for an operation without progress bytes (the "First resync" column
  below). Then the PC sends resync.
- After a resync, the PC reads until a Ready or a complete valid reply:
  - A complete valid reply is used, and the request is not resent. The part of
    a reply received before the resync counts: the Apple can stop for seconds
    partway through a packet, as an emulator on a busy PC does. That part is
    dropped when a whole Ready is the last thing received by the time the next
    resync is due. A Ready's bytes with more after them are data, as in a
    block of a disk with CassoLink on it.
  - A Ready with no such reply is followed by the request again, at most 5
    times (`CassoLinkHost::kMaxResends`), and then the fault is reported.
  - With neither after 1 s, the PC sends resync again. Once the operation's
    worst-case length plus 2 s has passed since the last packet from the
    Apple, and three resyncs have had no reply, it reports the fault.
- The PC never resends a request on a timeout alone. No field in a reply
  identifies its request, and on a W5100 or the network build the first reply
  can arrive after a resend and be read as the second one's.
- A Ready read while a reply is due, with no resync outstanding, is passed over.
  The exception is a command that ends with a Ready alone (Label, Log, Drive
  note, Session screen, Set columns, Idle, and a Debug build's fault command):
  that Ready is its reply.
- When a command that ends with a Ready alone gets its Ready only after a
  resync, the PC sends the command again, within the same limit of 5.
- A damaged reply is followed by a wait for the Ready and then the request again,
  within the same limit.
- Set speed has no resync, as the Apple can be at the new speed.
- Ready after Hello: 1 s, then Hello again.

| Command | First resync | Worst case |
|---------|--------------|------------|
| Format track, Time drive | 12 s | 15 s |
| Session screen | 4 s, for its tone | 3 s |
| Read sectors, Read CRCs, Read thirteen-sector track, Write sectors, Write track, nibble and raw track writes, Measure track, Capture | 2 s | 15 s |
| List block devices, Read blocks, Write blocks, Eject, Sider probe, Wait for a disk or key | 2 s | 30 s |
| Krunch | 2 s | 60 s |
| Any other | 2 s | 3 s |

Wait for key sends a Key packet of 0 about each second at 1 MHz, and Wait for a
disk or key about each half second, so no resync is sent during their pauses.
The period is counted in polls, so a faster Apple sends them more often.

## Idle link

A link is idle when the next packet is the PC's to send and no operation is in
progress. After 2 s with no packet from the Apple on an idle link, the PC sends
resync. The Apple sends Ready, nothing visible changes, and the motor run-on
count is not restarted. With no Ready after 1 s the PC sends resync again, and
after the third resync without a Ready it disconnects. A heartbeat sent does
not count as a packet for this measure.

## What a resend does

| Command | Effect of a second one |
|---------|------------------------|
| Read sectors, Read CRCs, Read thirteen-sector track, Read blocks, Time drive, Measure track, Capture, List block devices, Sider probe | Reads again |
| Write sectors, Format track, Write track, nibble and raw track writes, Write blocks | Writes the same data again |
| Krunch | **Not safe.** The Apple rearranges the disk, and a second krunch would run on a directory that no longer matches. The `taken` guard in `CassoLinkHost::Krunch` must stay: once a Krunch progress packet has arrived, the PC reports a fault and does not resend. The directory CRC in the request also fails a second krunch on a changed directory. |
| Set speed | Sets the same speed again, but the Apple switches speed after its Acknowledge. When that Acknowledge is lost, the PC does not resend: it sends Hello at the new speed, then at the old one, and continues at the speed that gets a Ready. |
| Load module | Stores the same bytes at the same offset |
| Fault (Debug builds) | Arms the same fault again |
| Label, Drive note, Set columns, Idle | Draws the same thing again |
| Session screen | Draws the same rows again and can sound the tone twice |
| Log | Can draw the same history line twice |
| Eject | Ejects a drive that is already empty |
| Wait for key, Wait for a disk or key | Draws the prompt again; a key whose Key packet was lost must be pressed again |
| Load program, Exit | Not resent; Hello finds what is running |

A raw track write can include a marker, a run of nibbles at another even
quarter-track position. The program reads there for the marker, for about three
turns at most, and then writes the track at an angle from it. The time is part of
the 15 s worst case, and a second write looks for the marker again. A write
without the marker found is reported by a done count of 2 in its Status.

Measure track is a request of the measure module, which the PC loads before it
when a track read or write has overwritten it. The SOS interpreter doesn't
take modules, and replies to Measure track with a Status of no drive.

## Cassette link

The cassette link uses its existing timing: no heartbeats, resync, Hello, or
escaping, Cancel as a packet, and Ready on the program's timer. It is half duplex
with a long tone leader before each burst, so a byte every 50 ms can't be sent
on it. Its poll-counted waits are safe because the machines with a fast mode
don't use it: the IIgs, //c, //c Plus, and Apple /// have no cassette jacks, an
emulated guest's cassette port is read in guest time, and Casso guests link over
TCP.

## Shim

The PC doesn't send the shim an escape, heartbeat or resync, and sends
each program page in one write.

The shim puts a IIgs or //c Plus at 1 MHz in its startup part, and the program
sets the fast speed when it starts. Before Load program jumps back to the
shim, the program restores the //c Plus's control word and sets 1 MHz.

## Other receivers

The PC sends plain packets, with no escape, heartbeat, or resync, to every
receiver other than the program at the version below: the shim, a program of
another version, ADTPro's client, and the block driver of the CassoLink ProDOS
disk (`VirtualDrive.s`), whose Virtual block requests arrive on the same link. A
Ready from the program at that version starts the stream rules, and a Virtual
block request or a new connection ends them.

## Versions

`LinkProgram::kProgramVersion` goes up from 126 to 133, as master has used 127
and 128, and `Debugger` 129, for programs without these rules. Version 131 adds
230,400 baud on a IIgs's port, version 132 sends to its 8530 directly, and
version 133 moves data to and from an Uthernet II with the card's address set
once for each run of bytes.
`LinkProgram::kStreamRulesVersion` is 131. The version is the `PROGVER` of every build and of the SOS
interpreter. `LinkProgram::kShimVersion` stays at 14.
