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
times the longest gap seen in the current wait, with a floor of the poll
count for 50 ms at 1 MHz.

**Rationale**: The owner ruled out calibration. The heartbeats themselves
supply the time base and follow speed changes. A false early silence is
harmless because silence ends nothing (FR-002).

## R3: Where the 1 MHz drop is still needed

**Decision**: Drop to 1 MHz only around the cycle-counted disk loops (the
player, `readtrack`, `msread`, Time drive) and in the cassette build.

**Rationale**: `Program.s` slows a IIgs and a //c Plus for the whole session
only because its waits are counted in cycles. Byte I/O to a 6551, an 8530 or
a W5100 polls status registers and has no cycle timing. Both machines also
slow themselves for disk access; the explicit drop is belt and braces.

## R4: Shim page loads at full speed

**Decision**: No change to the shim. The PC sends each page in one write and replies to
the shim at once; no heartbeat or escaping goes to the shim.

**Rationale**: The shim's waits are poll counted, but its pages arrive whole.
The fast-guest scenario loads the program at 41 to 102 times speed with a prompt
PC. Task T032 confirms that each page loads on the first attempt at full speed.

## R5: Fast floppies during a Full Send

**Finding**: `FloppyTurboGovernor` reports a floppy active when the data latch
was touched in the last tenth of a second of cycles, and
`EmulatorShell::ApplyLoadTurbo` then sets Maximum. A Full Send touches the
latch continuously, so it runs at Maximum. Task T033 measures the guest's
speed during a Full Send to confirm.

## R6: `$C0E0` accesses to slow accelerators

**Decision**: Not adopted.

**Rationale**: ADTPro uses it so that cycle-counted waits are accurate on a Zip Chip
or TransWarp. With heartbeats the waits are independent of speed, and the
goal is to run the encoding faster. Accelerators slow for slot 6 automatically.

## R7: The SOS interpreter

**Finding**: `SosInterp.s` counts `POLLS = 1000` a second and waits `tmolen`
seconds the same way. It takes the same reader, escaping and silence rules.

## R8: Throughput measure

**Decision**: The host counts bytes each way and the time the line would need
for them at its rate (10 bits a byte). Line busy is that time over elapsed
time. Written to the session trace at the end of each operation and gathered
by `scripts/LinkThroughput.ps1` into a table.
