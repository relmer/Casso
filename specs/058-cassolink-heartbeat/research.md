# Research: CassoLink Timing at Any Apple Speed

## R1: Keeping heartbeat and resync apart from packet bytes

**Decision**: Byte stuffing on the PC stream to the program. Reserved values
`$DC` escape, `$DD` heartbeat, `$DE` resync, `$DF` cancel. A packet byte in
`$DC`..`$DF` goes out as `$DC` followed by the byte EOR `$20`.

**Rationale**: Sector data contains every byte value, so a reserved value
needs escaping or framing. Escaping costs the Apple one compare and branch a
byte in the common case (about 4 cycles against 89 on the wire at 115,200
baud). The reserved range is one compare (`and #$FC` / `cmp #$DC`). On random
data 4 bytes in 256 grow by one byte: under 2% more traffic to the Apple, and
reads, where the big traffic flows from the Apple, aren't escaped at all.

**Alternatives**: Length-prefixed framing with a break or a gap as the resync
signal (a gap is timing, which is the problem being solved). COBS (needs a
buffer pass on the 6502). Reserving `$C1` (packet start appears in data).

## R2: Measuring silence without a clock

**Decision**: The program counts polls between heartbeats. Silence is 20
times the most recent measured gap, with a floor of the poll count for 50 ms at
1 MHz. A new wait does not reset it. The measure starts at a safe value, the
polls in 50 ms at the fastest guest supported, at startup and after each Hello. A
heartbeat found on the first poll was already received and isn't measured.

**Rationale**: The owner ruled out calibration. The heartbeats themselves
supply the time base and follow speed changes. A false early silence is
harmless because silence ends nothing (FR-002). The motor and a Full Send's
ended-incomplete screen depend on five silence periods, so a short one costs a
status row alone.

**Alternatives**: The longest gap seen in the current wait. It starts empty in
each wait, so at high guest speed the floor alone applies and the row falsely
reads "PC not answering". It also never shrinks, so after the guest slows down
from a high speed the report comes far too late.

## R3: Where the 1 MHz drop is still needed

**Decision**: Set 1 MHz explicitly around each cycle-counted loop (the player,
`readtrack`, `msread`, Time drive, and the loops in `Capture.s`, `RawWrite.s`, and
`ThirteenSector.s`) and delay (`delayms` and the tone). The
program runs fast everywhere else. The cassette build has no speed control, as
no machine with one has cassette jacks.

**Rationale**: A IIgs or //c Plus runs at 1 MHz for the whole session only
because the waits are counted in cycles. Byte I/O to a 6551, an 8530, or a W5100
polls status registers and has no cycle timing.

**IIgs** (Apple IIgs Hardware Reference, Speed register `$C036`): bit 7 set is
2.8 MHz. Bits 0-3 are the Disk II motor-on detectors for slots 4 to 7. With the
slot 6 bit set, turning the slot 6 motor on (`$C0E9`) puts the whole machine at
1.024 MHz until the motor goes off (`$C0EB`), not only during disk access. The
manual requires that bits 0-3 be changed only through firmware calls, so the
program does not touch them. It sets bit 7 at startup, clears it around each
loop and delay, and restores the register at exit. The loops are then correct
whether or not a detector bit is set.

**Consequence**: With the default detector setting, a IIgs runs at 1 MHz for as
long as a 5.25 drive motor is on. The speed gain on a IIgs applies to transfers
with the motor off and to non-floppy work.

**Block module**: `Block.s` has `gsfast` before a firmware call and `gsslow1`
after it. With the program at the fast speed already, a IIgs
would run at 1 MHz for the rest of the session after `gsslow1`, so both are
removed.

## R4: Shim page loads at full speed

**Decision**: No change to the shim. The PC sends each page in one write and replies to
the shim at once; no heartbeat or escaping goes to the shim. The program sets
1 MHz on a IIgs or //c Plus before Load program jumps back to the shim.

**Rationale**: The shim's waits are poll counted, but its pages arrive whole.
The fast-guest scenario loads the program at 41 to 102 times speed with a prompt
PC. Task T012 confirms that each page loads on the first attempt at full speed.

## R5: Fast floppies during a Full Send

**Finding**: `FloppyTurboGovernor` reports a floppy active when the data latch
was touched in the last tenth of a second of cycles, and
`EmulatorShell::ApplyLoadTurbo` then sets Maximum. A Full Send touches the
latch continuously, so it runs at Maximum. Task T013 measures the guest's
speed during a Full Send to confirm.

## R6: `$C0E0` accesses to slow accelerators

**Decision**: Not adopted.

**Rationale**: ADTPro uses it so that cycle-counted waits are accurate on a Zip Chip
or TransWarp. With heartbeats the waits are independent of speed, and the
goal is to run the encoding faster. Accelerators slow for slot 6 automatically.

## R7: The SOS interpreter

**Finding**: `SosInterp.s` counts `POLLS = 1000` a second and waits `tmolen`
seconds the same way. It takes the same reader, escaping, silence, and Ready
rules. It assembles with the same `PROGVER` as the program. Its boot disk has no
shim, so the PC can't load a new version into it. `CassoLinkHost::ServeReady`
reports that the disk must be made again.

## R8: Throughput measure

**Decision**: The host counts bytes each way and the time the line would need
for them at its rate (10 bits a byte). Line busy is that time over elapsed
time. A link with no baud rate, as over Ethernet, has KB/s alone. On an emulator
faster than real time, the figure can exceed 100%. Written to the session trace at the end of each operation and gathered
by `scripts/LinkThroughput.ps1` into a table. The counters and the script come
first, and the "before" numbers are measured with them on the current code,
ahead of any change to the protocol or the program.

## R9: The //c Plus accelerator

**Finding** (Apple IIc Technical Reference, 2nd ed.): any access to the I/O of
port 1, 2, 5, or 6 (`$C0nx`) drops the accelerator to 1.023 MHz for about
50 ms. The program polls the serial port's status register throughout a wait
and a transfer, so it would never run fast.

**Decision**: At startup the program calls Read Accelerator (`$C7C7`, command
`$05`), saves the control word, sets the serial port's speed bit in it, and
calls Write Accelerator (command `$06`). Bits 0-6 of the low byte are ports 1 to
7, and 1 is fast. The saved word is restored at exit. Port 6 stays at its
default, so drive access slows the machine automatically for 50 ms. The
cycle-counted loops also set 1 MHz explicitly.

**Open**: no real //c Plus is available, so the check is made in emulation,
on Casso's //c Plus and on MAME's. The question is whether the per-port bits can be
changed only through `$C7C7`. Today's code turns the accelerator on and off by
writing `$C05A` and `$C05B` directly, in both the shim and `gsrestore`. The
check also covers whether those direct writes change the control word that Read
Accelerator returns, and which write sets 1 MHz around a cycle-counted loop
(tasks T009 and T010).

## R10: Resync, late replies, and resends

**Decision**: A resync returns the Apple to `main`, and a Ready follows. The PC
resends only after that Ready, and uses a complete valid reply that arrives
first.

**Rationale**: A reply has no field that identifies its request. On a buffered
link (a W5100 or the network build) a reply can be in transit when the PC times
out. A PC that resent at once would read the first reply as the second one's,
and every reply after it would be one request behind. The Ready marks the point
after which nothing from the old request can arrive.

**Early resyncs are harmless**: a busy Apple drops the byte in `pollcancel`, or
discards it before its next Ready or Acknowledge, and replies normally.

**Alternatives**: A sequence number in each request and reply (more bytes and
code in every module). A blind resend (duplicate replies, as above).

## R11: What Idle does today

**Finding**: Idle has three jobs in `main`. A payload byte indicates that the PC
is at work between an operation's requests, so the label and motor stay on. An
Idle without a payload clears the label. `IDLEOFF` of those in a row, about two
seconds, turn the motor off.

**Decision**: The run-on counts heartbeats, 40 of them. The other two jobs stay
on the Idle packet, sent only when the PC's state changes. Ready follows an
Idle, as after Label.

**Rationale**: A heartbeat has no payload, so it can't clear the label or
indicate work. Clearing a row takes longer than a byte takes on the line, so a
request sent directly after an Idle with no Ready between them would lose bytes
in the 6551's one-byte buffer.

## R12: Host code that depends on repeated Readies

**Finding**: Some of the PC side is correct only because an older program
repeats Ready each second:

- `CassoLinkHost::AwaitReady` discards received Readies after `kStaleReadyMs`
  without a packet, and reads the next one. With one Ready per return to `main`,
  no next one arrives.
- `CassoLinkHost::ReadReply` treats a second Ready as a lost request.
- `CassoLinkConnector` opens the port again at the link's speed after Set speed
  without a prompt. The Ready after Set speed can be sent before the port is
  open.
- `CassoLinkHost::PromptReady` and `CassoLinkSearch::Probe` send Idle to get a
  Ready.

**Decision**: The host has a flag for whose turn it is to send. A Ready sets it,
and a packet sent by the PC clears it, so a Ready is good for as long as it is
unused. Hello replaces Idle as the prompt, and is also sent after a port opens
at a new speed.

**Decision** (owner, 2026-12-22): the idle link. `CassoLinkSession::Run`
disconnects when `CassoLinkHost::GetSilenceMs` passes `kSilenceMs`, 3 seconds
with no packet sent or received. The repeated Ready and the Idle after it
prevent that today. Under the new rules an idle link is quiet, so every idle
link would disconnect. On an idle link, where the next packet is the PC's to
send and no operation is in progress, the PC sends a resync after 2 seconds with
no packet from the Apple. The Apple sends one Ready, and nothing visible changes.
With no Ready after 1 second the PC sends resync again, and after the third
resync without a Ready it disconnects. A heartbeat sent does not count as a
packet in `GetSilenceMs`, or a missing Apple would never be detected. A Hello
was not chosen, because it would end a Full Send and clear the error row.

## R13: 230,400 baud on a IIgs

**Finding**: `dospeed` in `Program.s` sends a NAK for 230,400 baud on every
serial build. A 6551 has no setting for that rate: its fastest is the crystal
divided by 16, 115,200 baud, on a //c, a //c Plus, an Apple ///, and a Super
Serial Card. A IIgs's 8530 has the rate, but at 1 MHz a byte arrives every 44
cycles, faster than the program can read it.

**Open**: whether a IIgs at its fast speed can run the link at 230,400 baud. The
machine is at 1 MHz whenever a 5.25 drive motor is on (R3), so the rate could
apply to block transfers alone. Task T083 is the trial. SC-003 has a 230,400
row for a IIgs in its "after" column only if the trial succeeds and the owner
approves the change.
