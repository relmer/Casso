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
1.024 MHz until the motor goes off (`$C0E8`), not only during disk access. The
manual requires that bits 0-3 be changed only through firmware calls, for
compatibility with later Apple products. The program sets bit 7 at startup,
clears it around each loop and delay, and restores the register at exit. The
loops are then correct whether or not a detector bit is set.

**Revised** (owner, 2026-12-26): the program also clears the slot 6 detector at
startup. No later product has a register to be compatible with, and the
detector only repeats what `slow` and `fast` do. R15 has the machine that tests
this.

**Consequence of the first decision**: With the default detector setting, a IIgs runs at 1 MHz for as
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

**Observed** (task T012) in `OnDemand_FastGuest_LoadsEachPageOnce_*`, which log
each write to the line: all 48 pages load on the first attempt, one write a
page. Over two runs the machine ran at 95 to 131 times its real speed on a
//e and a //c, 95 on a //c Plus, and 75 on a //e over an Uthernet II. `CassoLinkHost::SendPacket`
and `CassoLinkHost::LoadImageOnce` already pass a whole packet to one
`IByteStream::Write`. The host change is to escape into the same buffer, and to
set `TCP_NODELAY`.

## R5: Fast floppies during a Full Send

**Finding** (task T013): a Full Send runs at Maximum for about half of its
cycles, not throughout. `FloppyTurboGovernor` reports a floppy active when the
data latch was accessed in the last tenth of a second of the machine's time, and
`EmulatorShell::ApplyLoadTurbo` then sets Maximum. Sending a track over the line
takes longer than that and doesn't access the latch, so the machine goes back to
Normal speed until the next track is read.

**Observed** in `OnDemand_NormalGuest_FullSendSpeed_*`: a Casso //e at Normal
speed over serial at 115,200 baud, both 5.25 drives sent, with the governor
applied after each slice as `ApplyLoadTurbo` does.

| Fast floppies | Time | Speed | Cycles at Maximum |
|---|---|---|---|
| On | 31.3 s | 2.03 times real time | 51% |
| Off | 63.1 s | 1.00 times real time | 0% |

**Consequence**: the machine's speed changes several times a second during a
Full Send, by a factor of up to about 100. The silence measure (R2) must follow each change,
and a heartbeat gap measured at one speed is applied to a wait at the other.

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

**Problem** (Apple IIc Technical Reference, 2nd ed.): any access to the I/O of
port 1, 2, 5, or 6 (`$C0nx`) drops the accelerator to 1.023 MHz for about
50 ms. The program polls the serial port's status register throughout a wait
and a transfer, so it would never run fast.

**Decision**:

- **Startup**: call Read Accelerator (`$C7C7`, command `$05`) and store the
  control word. Clear the serial port's bit in its low byte, set bits 5 and 6
  (the default for ports 5 and 6), and call Write Accelerator (command `$06`).
  Then write `$C05F`.
- **Around each cycle-counted loop**: read `$C0D0`, which sets 1 MHz for about
  50 ms. The disk loops access port 6 the whole time, so each access starts
  another 50 ms. `delayms` and the tone read `$C0D0` on each round. Nothing has
  to be undone when a Cancel or a resync ends a loop early. `$C0D0` is slot 5's
  I/O on other machines, so the read is made on a //c Plus alone.
- **Exit**: call Write Accelerator with the stored word. When bit 7 of `SHIMGS`
  indicates that the accelerator was off, turn it off with the `$C05A` write, as
  Write Accelerator turns it on.
- **Load program**: call Write Accelerator with the stored word, then set 1 MHz
  with the `$C05A` write.

**Observed** in `CassoLinkAcceleratorTests`, on Casso's //c Plus and on MAME's
`apple2cp` with the same guest program. The link program is in memory and the
guest's stack is the link program's. The results are the same on both, except
where one is specified:

| Control word | Access in the loop | Speed |
|---|---|---|
| The ROM's, `$0067` | none | 3.99 MHz |
| The ROM's, `$0067` | port 1, 2, or 6 | 1.02 MHz |
| Port 2's bit clear, `$0063` | none, or port 2 | 3.99 MHz |
| Port 2's bit clear, `$0063` | port 1 or 6 | 1.02 MHz |
| Port 1's bit clear, `$0065` | port 1 | 3.99 MHz |
| Port 1's bit clear, `$0065` | port 2 | 1.02 MHz |
| `$0067` written back | port 2 | 1.02 MHz |

- The `$C05A` and `$C05B` writes turn the accelerator off and on, and Read
  Accelerator returns the same word after each. Port 2's I/O runs fast after
  the accelerator is turned on again.
- A read of `$C0D0` sets 1 MHz for about 52 ms, and the word doesn't change.
- Both calls work with the program in place. Of the memory below `$C000`, other
  than the stack below its pointer, only `$00` changes. It is 0 afterward. The
  program uses `$00` only as the operand of a timed `bit`.
- Write Accelerator takes 0.18 ms and returns 0 in A.
- On MAME, double high resolution is on after Write Accelerator, so the program
  writes `$C05F`. On Casso, `$C07F` reads the same before and after.
- The ROM's Wait (`$FCA8`) runs four times too fast with port 1's bit clear, and
  correctly with port 2's. The program and its modules don't call it.

**Read in the ROM 05 listing**, and then confirmed by the table:

- A set bit makes a port **slow**, and bit 0 is the speaker: bits 1 to 7 are
  ports 1 to 7. Table H-1 of the manual has the opposite sense and starts at port
  1. The bit to clear is `1 << port`: `$04` for port 2, `$02` for port 1.
- Write Accelerator takes the control word itself on the stack, high byte
  first. In Appendix H the parameter is a pointer.
- Each call unlocks and locks the accelerator, so neither needs the Unlock or
  Lock command.
- Read Accelerator returns a copy that the firmware stores. It doesn't read the
  accelerator's registers, which can't be read.

**From the manual alone**: the main ROM must be selected at the call, and
`$C0D0` is the address for a temporary slowdown. No real //c Plus is available,
so nothing here is checked on one.

**Not chosen**: the `$C05A` and `$C05B` writes around each loop. They also set
the speed without a change to the word. They need the unlock sequence each time, and a loop
ended early would need the accelerator turned on again.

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

**Trial** (task T083): rate 1 was accepted on the 8530 alone, with its clock
mode set to divide by 16, in `CassoLinkSccTests.cpp`. The test's 8530 received
its bytes at the line's rate into three bytes of buffer, as the real one does.

| Case | Cycles a byte | Result |
|---|---|---|
| Block module loaded, 40 blocks written and read, 2.8 MHz | 121 | passes, no byte lost |
| The same with a margin for the slower `$C0xx` accesses | 100 | passes, no byte lost |
| Block module loaded at 1 MHz | 44 | fails with 800704D5, bytes lost |
| 5.25 read at 1 MHz | 44 | fails with 800704D5, the request itself is lost |
| 5.25 read at 1 MHz and 115,200 baud | 88 | passes, no byte lost |

A IIgs is at 1 MHz while a 5.25 drive motor is on (R3), and the motor is on
between the tracks of a disk read or write. So the first request that arrives
with the motor on is lost, and so is each of its resends. Block transfers with
no 5.25 motor on work.

**First decision**: 230,400 baud stays off. It would need the link's speed changed
before each 5.25 operation and after its motor stops, and an operation on
either kind of drive can follow the other at any time. The trial's change to the
program is discarded unless the owner approves it. No emulator here has a IIgs
whose port and speed are both timed, so a real IIgs is needed to measure what
the rate gains.

**Revised** (owner, 2026-12-26): 230,400 baud is used wherever the chip has it,
which is a IIgs's 8530 alone. With the slot 6 motor detector clear (R3), a
IIgs stays at 2.8 MHz with the motor on, so the link's speed doesn't change
between operations. R15 has the machine that tests this.

**What the program and the PC do**: the link starts at 115,200 baud. When Ready
identifies a IIgs, the PC sends Set speed with rate 1. The program sets the 8530
through the shim, and then sets its register 4 to divide RTxC by 16. The PC
opens its port again at 230,400. If no Ready arrives in three seconds, or the port
doesn't open, the PC goes back to 115,200 for the rest of the session. It also
goes back when the link is lost before the session's first transfer ends. The
program goes back when the PC is gone, or after three groups of bytes that
aren't a packet, which is what 115,200 baud looks like at twice the speed. A
wrong-speed byte is never `$C1`, as its bits are read in pairs.

**Result on the machine of R15** (guest time, `throughput.md`): every transfer
passes with nothing sent again, motor on or off. 230,400 baud is 20% faster than
115,200 for a 5.25 write, 37% for a 5.25 read, 21% for an 800K read, and 0% for an
800K write. `throughput.md` has the time in each part of a transfer.

**Sends**: at first the program sent each byte through the shim's 8530 routines,
which take about 88 microseconds a byte, so 230,400 baud was 5% faster for a 5.25
read. Version 132 writes to the 8530 directly.

## R14: Space for the program

**Finding** (task T011): the new reader, silence measure, keys, and speed control
don't fit below `PAGEBUF` at `$3800` in most builds. A draft of them was
assembled against `Program.s` with the assembler `LinkProgram::Assemble` uses.
The draft was not run. "Left" is the bytes from the end to `$3800`.

| Build | Faults | Today's end | Draft's end | Left | Without Measure track | Left |
|---|---|---|---|---|---|---|
| Serial | off | `$370B` | `$389D` | -157 | `$36B9` | 327 |
| W5100 | off | `$3772` | `$3900` | -256 | `$371C` | 228 |
| Cassette | off | `$35BF` | `$35C5` | 571 | `$33EA` | 1046 |
| Network | off | `$35FF` | `$377B` | 133 | `$3597` | 617 |
| Serial | on | `$37E9` | `$3998` | -408 | `$37B4` | 76 |
| W5100 | on | `$37E7` | `$3972` | -370 | `$378E` | 114 |
| Cassette | on | `$36D6` | `$36DC` | 292 | `$3501` | 767 |
| Network | on | `$368E` | `$3807` | -7 | `$3623` | 477 |

The cassette build uses its timed reader, so it barely changes.

**Decision**: move Measure track (`domeasure`, `sendmeasure`, and `msfind`) to a
module. Every build then fits. The module is 436 bytes and has no buffers.
Measure track is used for a copy to a WOZ image, once for each track,
and a track read overwrites the module area, so the PC loads the module
again for each track. That is about 45 ms a track at 115,200 baud and half a
second at 9,600. Time drive stays in the program.

**In reserve**: the code that runs once at startup (the table builder,
`selfcrc`, `readid`, `readslots`, `probe`, `prdrive`, and `lccheck`) is about 480
bytes. Up to 256 of them can go at `$3800`, as `PAGEBUF` isn't used until after
startup. The image then ends below `ZPSAVE` at `$3900`, with no change to the
shim. The serial build with faults has the least room, so this is the next step
if the final code is larger than the draft.

**The other modules** get smaller. Bytes on a serial link: block 3,161 to 3,132,
raw write 858 to 843, 13-sector 826 to 809. Capture (1,313) and Sider (483) don't
read packets. `slow` and `fast` calls around the loops of Capture, raw write,
and 13-sector add 6 bytes each. The module area is 16 KB, so space there isn't
a limit.

**Found while drafting**:

- `lostlog` puts its text in `PKTBUF`. At five silences in the middle of a write,
  `PKTBUF` has the request's sector list, and the wait doesn't end there. The
  write would continue with the text as its list of sectors. The line must be
  drawn from its place in the program.
- `showpc`, called in the middle of a packet, changes `ptr`, `scr`, `tmp`, and
  `tmp2`, which the packet readers use. They must be saved around it.
- The silence can be measured with addition alone. A count of whole gaps, compared with 20
  and with 100, does it in the time of a poll round. On a gap longer than the
  measure, the measure is doubled at each heartbeat until it fits.
- `sendkey` uses `savex` and, on a 6551, `tmo`, so a key is sent only between
  packets.

## R15: A machine with IIgs parts

**Decision** (owner, 2026-12-26): build the IIgs parts that CassoLink uses as
real devices, on a hidden machine, `Apple2eGs`, derived from the enhanced //e.
A later IIgs can use the parts. The steps are in `iigs-parts-plan.md`.

**Parts**: `Scc8530`, the serial chip with both channels, and `FpiClock`, the
CPU's 2.8 MHz clock with the speed register.

**Sources**: Zilog's *SCC User's Manual* (1992) and Apple's *Apple IIgs Hardware
Reference*. No code is from another emulator.

**Hidden**: an experimental machine isn't in the wizard, the Machine page, or the
machine list unless `showExperimentalMachines` is true in `UserPrefs.json`. `--machine Apple2eGs` starts it in either case.

**Rationale**: Casso has no IIgs. MAME's null modem stops at 115,200 baud.
GSSquared doesn't time a byte above 115,200 baud, delivers a byte only once the
one before it is read, and doesn't model the motor detectors. None of them can
lose a byte at 230,400 baud the way a IIgs would.

**Where the machine differs from a IIgs**:

- It has a 65C02 and the //e's memory, video, keyboard, and ROM.
- Slow accesses are those to `$C000` to `$CFFF`. Writes to shadowed video memory
  and accesses to banks `$E0` and `$E1` run at the fast speed.
- A slow access takes one machine cycle. On a IIgs the wait for the Mega II's
  clock varies by part of a cycle.
- The ID call and the port firmware in slots 1 and 2 are written for this
  machine.
- `$C036` is `$84` after a reset: fast, with slot 6's motor detector on. On a
  IIgs the ROM sets the detectors.
- Only a Disk II in slot 6 has its motor detected. A Disk II in slot 4, 5, or 7
  never slows the CPU.

**Found with it**: a UniDisk 3.5 card's ROM called at 2.8 MHz doesn't find its
drive. Its loops are counted in cycles, and the *Hardware Reference* has the same
rule for a card made for earlier machines. The block module now calls a
SmartPort card's ROM at 1 MHz on a IIgs when it is a UniDisk 3.5 card's.

**Overrun**: `Scc8530` loses a byte when a fourth arrives with three unread. Some
Zilog text has a fifth byte as the first one lost, counting the shift register
as a place to wait. The stricter reading is used, so a transfer without an
overrun here is also free of one under the other reading.

**Not confirmed**, as it needs a real IIgs: 230,400 baud on its 8530, the change
of register 4 with the receiver on, and a UniDisk 3.5 card at 1 MHz.

## R16: The order of an 800K disk's blocks

**Decision** (owner, 2026-12-26): collect a run of blocks in memory and then
write them, and read and write a run in an order made for its track.

**Before**: a read's run was in passes of every stride'th block, by block
number, and a write had one block at a time. By the time a write's next block
arrived, its sector had passed the head, so each block took a turn of the disk.

**The order**: a sector passes the head in about 12.7 ms on every track, and the
drive's ROM needs about 4 to 5 sectors' time for a block. So the next block is
the first one left whose sector is at least a step of places farther round the
track. `BlockOrderTuner` makes the order from `Gcr35Track::GetInterleave`, one
side ahead of the other, since the two sides are formatted apart.

**The step** depends on the machine and drive, so each of steps 2 to 8 is used
for one run, for reads and writes apart, and the one with the lowest average time
is used after that. A disk formatted with other sector places has an order that
fits it less well, and its times choose among the steps all the same.

**A block that fails**: the run is started again with the blocks as they are
numbered, so Status counts the blocks ahead of the one that failed. Blocks after
it may have been written as well. They are the request's data in any case.

**A link that drops** partway through a run: the blocks collected are not
written, and the resume record has the last run that was.

**Verify**: the run is read again and compared once all of it is read or
written, not block by block, so it takes the same order.
