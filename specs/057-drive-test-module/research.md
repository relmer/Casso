# Research: CassoLink drive test

## R1. Where the Apple-side code goes

**Decision**: A new link program module, `CassoEmuCore/CassoLink/Apple/Modules/DriveTest.s`,
id 6, loaded at `MODBASE` like the capture, block, raw write, Sider, and
13-sector modules. It runs the speed test, format and verify, and the
quarter-track scan. Raw track capture uses the existing capture module.

**Rationale**: The module mechanism already downloads code into memory over
the link and checks it with a CRC (FR-001), and `LinkProgram::AssembleModule`
assembles a module against the program's symbols, imported as `p_<name>`. The
module calls the program's `stepto`, format, and sector read routines rather
than copying them. The module area, `$5000-$8FFF`, is 16 KB, enough for the
code and every result buffer (R5).

**Alternatives considered**: Extending `Program.s` is ruled out. It
must fit below `$3800` on a 48K machine, and every byte it gains is a byte
that every link session loads. A module per test is ruled out for the drive
tests, which share the stepping, timing, and result code. A later memory test
is a separate module (R7).

## R2. Spindle speed precision

**Decision**: The Apple times each revolution itself, in CPU cycles, from one
pass of sector 0's address field to the next, with interrupts off. A reading
is the mean of the revolutions in about one second, sent as a cycle count.
The PC converts with `TrackMeasures::kCyclesPerMs` (1,020.484 cycles a ms).

**Rationale**: A revolution is about 204,100 cycles. A loop that polls the
data latch every 32 cycles or less resolves a revolution to under 0.02%,
about 0.05 RPM, well inside FR-003's ±0.5 RPM. The existing Time drive
command sends `$A5` on each pass and the PC times the bytes, so USB serial
jitter of a few ms limits it to about ±1 RPM a reading. It also can't work
offline (FR-018).

**Timing as built**: A nibble is in the latch about 8 cycles plus 4 for each
trailing zero bit (Sather, table 9.5), so a search must poll every 7 cycles
and can't also count its polls. Each revolution is timed instead as an exact
delay loop of 32-cycle units, ending a margin before sector 0 is due, and a
search whose length is counted in nibbles: 32 cycles each and 40 for a sync
byte. A revolution is 32 x delay units + 32 x nibbles + 8 x sync bytes + 401
fixed cycles. The nibble count is an estimate, good to about 0.1 RPM.

**Keepalive**: The PC sends one raw byte after each reading, `CMDDTACK`.
After 2 readings with no keepalive the Apple stops, so a PC that is gone
doesn't result in the motor running on.

**Buffers**: The program's floppy routines use buffers at `-`,
which is the module area. The module calls only the program's motor and seek
routines, never those that touch `RAWBUF`, `FSTREAM`, `WSLOTS`, or
`ENCBUF`. The module reads the drive with its code, into buffers after its
code and results area.
**Alternatives considered**: Time drive with averaging over many
revolutions. It is within ±0.5 RPM only with readings several seconds apart,
which is too slow for adjusting the trimpot (SC-002).

## R3. Format and verify

**Decision**: For each track, the module formats it with the program's
Format track routine, writes all 16 sectors with a pattern computed on the
Apple from the track, the sector, and the pass, and reads each sector back.
Each sector's result is one byte: pass, no address field, bad address
checksum, bad data checksum, or data mismatch. A sector whose address field
never appears within two revolutions is missing. Write protection is checked
before the first write, from the drive's write-protect switch.

**Rationale**: A pattern computed on the Apple doesn't need data from the PC, so
the run continues with no link (FR-012) and offline (FR-018). The pattern
changes with the pass, so a second pass doesn't read back the first pass's
data and report a pass.

**Alternatives considered**: The existing Write sectors command with data sent
from the PC. It stops when the link drops, and each sector crosses the link.

## R3a. Patterns and the neighbor-track check

**Decision**: The pattern is chosen by the 342 six-bit values written to the disk
after 6-and-2 encoding, not by the data bytes. Dense uses value `$3F`, written
as disk byte `$FF`. Sparse uses the values written as `$96`, `$9A`, `$B2`, and
similar disk bytes with two pairs of zero bits. The module works backward
from the target values: each value on the disk is the XOR of the data value and
the one before it, so the data values are a running XOR of the targets,
which are then packed into the sector's 256 bytes. Random is a 16-bit LFSR
seeded by the track, sector, and pass. Track identity is the R3 pattern.

The first three values of every pattern are the track, the sector, and the
pass. Without them a dense, sparse, or alternating sector has the same bytes
on every pass, and a rewrite that never happened reads back as good.

The neighbor-track check runs after a track passes: write track N+1, then
read track N again, after N-1 was written on the step before. A sector that
read back on its first read and fails now is result 5, neighbor damage.

**Rationale**: Memtest's RAM patterns don't apply directly, because data bytes
are encoded before they are written to the disk. Dense stresses the head and read
amplifier at the highest flux rate. Sparse stresses the read timing. The
neighbor check finds a head that is too wide, off center, or erasing poorly,
which a single-track verify misses.

**Testing**: A scenario test writes each pattern in the emulator and checks
the track written to the WOZ: after the first three values dense is `$FF` and
sparse is only $96, $9A, $B2, and $A6, and each reads back. The emulator writes only the track
under the head, so the neighbor check passes there. Its decoding is unit
tested with fake results bytes.

## R4. Quarter-track scan

**Decision**: At each quarter-track position from 0 to 139, the module reads
one revolution of the data latch and counts, without storing the bytes:
bytes with the top bit set that are valid 6-and-2 nibbles, address field
prologues (`D5 AA 96`), and address fields with a good checksum. Four bytes
a position. The arm moves between positions by the program's `stepto`, and
odd positions use the capture module's method of two adjacent phases on.
The PC computes the strength of each position and flags off-center tracks
and slip (FR-008).

**Rationale**: Counts are 560 bytes for the whole disk and need nothing from
the PC. A raw capture of every position would be about 3.5 MB over the link
and minutes at serial speeds.

**Alternatives considered**: The capture module at each position. That is
more data than the heat map needs, and takes about 140 times as long.

## R5. Results kept for a dropped link

**Decision**: Each run writes its results to a results area in the module's
memory: a header (test id, run status, drive, slot, pass, complete or
partial) followed by the test's data. A packet is sent after each track or
position. If the PC is silent, the module goes on and the packet is lost. A
new command, Send results, sends the stored run again. On connect, Ready
reports the loaded module's id, so the PC requests results from a module with id 6 for its
results before loading anything else.

**Rationale**: This satisfies FR-012 and the clarification that the Apple finishes the
test and sends the results on reconnect. Speed readings aren't stored: the
speed test stops when the link is silent for two seconds.

**Finding (W5100 send with the socket closed)**: Read from Shim.s and
Program.s, not run on hardware. With the socket not established, the
program's flush drops the buffer and returns at once. With a half-open
connection, where the PC left without a reset, the socket stays established
and flush waits for SEND_OK until the chip's retransmission timeout closes
the socket. The shim sets no RTR or RCR, so the chip's defaults apply, and
that wait can run many seconds. So `dtsend` doesn't call flush on the
W5100: it starts a SEND and returns without waiting, and drops the packet
when the socket isn't established or the previous SEND hasn't completed.
At the end of a test the module waits for the last SEND or a closed socket
before the program sends its Status. On serial, the program's byte send
already gives up on a stuck transmitter.

**Risk to check in tasks**: a send on the W5100 build with the socket closed
must not wait. The serial builds write to the 6551 and go on.

**Finding (a second connection during a test, C6)**: CassoLink has no
single-connection check. Neither the session nor the program stores whether
a PC is connected, so nothing in CassoLink stops a second copy of Casso
Explorer from connecting to an Apple that is running a test. What stops it
today is the transport:

- A serial port: `Win32ComPort` opens the port with no sharing, so a second
  copy on the same PC fails to open it, and the connector reports the port
  as in use by another program. A second PC on the same cable isn't possible.
- A Wi-Fi modem connection listens on a TCP port; a second copy that listens
  on the same port fails with WSAEADDRINUSE, reported as the port being in
  use.
- An Uthernet link has no guard on the PC. The program listens on socket 0
  only and doesn't listen again while it is established, so a second PC's
  connection gets no listener and fails; inferred from the W5100's design,
  not run. The program also stops its UDP announcement while a PC is
  connected, so a second copy can't find the Apple, only connect by address.
- An emulated machine's link is a `Win32TcpStream` listener with a backlog of
  1 that serves one client at a time. A second client's connect succeeds and
  waits in the backlog; its bytes are queued, not refused. When the first
  client disconnects, the second is accepted and its queued bytes reach the
  guest at once. A stale Cancel or request can reach the Apple this way.
- Casso Explorer runs as one process and forwards a second launch to it, so a
  second Casso Explorer window shares the first one's links.

Since no CassoLink check exists, there is no scenario test of one. A test of
the two transport guards would test Windows, not CassoLink. If a second copy
did connect to the Apple during a test, its requests would arrive as the bytes
the test takes between readings: the first byte of any packet is taken as
Cancel. Closing that gap needs a connection token in Ready that the program
stores until the PC that set it disconnects.

**Finding (a IIgs's speed)**: The module needs the IIgs at 1 MHz: the speed
test counts CPU cycles, and the verify's write loop and the reads count
cycles per bit. It doesn't set the speed itself. A serial build's shim clears
bit 7 of the speed register, $C036, in its startup part, and the W5100
build's program does the same (gsslow). Both store the speed found in the
shim's byte at $3A43, and the program puts it back when CassoLink ends. A
test therefore runs at 1 MHz on a IIgs however it was set before. Casso
doesn't emulate a IIgs, so the drive test hasn't run on one: the scenario
tests cover a //e's Disk II card and a //c's IWM, and a IIgs needs
`CassoLinkIIgsTests`' external emulators or hardware.

## R6. Raw track capture

**Decision**: Reuse the capture module and `CassoLinkCaptureStream` to read a
position. The result is saved as a version 2 WOZ file with the one track, through
the existing WOZ writer, so Casso Explorer's disk tools open it (FR-009).

**Rationale**: The capture module already reads any quarter-track position for
two revolutions and the PC already decodes it for Full Send.

## R7. Room for later diagnostics

**Decision**: On the PC, an `IAppleDiagnostic` interface with a test id, a
display name, the module it needs, whether it writes to a disk, and a decoder
from the results area's bytes to a report. A `DiagnosticCatalog` lists the
tests. The drive test page lists the catalog's tests. The results area's
header is the same for every module, so a later memory test module reports
through the same Send results command and save path (FR-017).

**Rationale**: A later test is a module, a class implementing the interface,
and one catalog entry, without changes to the drive test classes.

## R8. Apple-side code usable offline

**Decision**: In `DriveTest.s`, each test's measuring routine writes only to
the results area and calls one routine, `dtsend`, after each track or
position. `dtsend` is the only routine that touches the link. An offline
disk later replaces `dtsend` with a routine that draws the result on the
screen (FR-018).

## R9. Testing without a real drive

**Decision**: Scenario tests run the module in the emulator over the serial
link, against WOZ images:

- Speed: a WOZ track's bit count sets the emulated revolution time, at 4
  cycles a bit. Tracks of 52,243 and 51,024 bits read as 293 and 300 RPM. No
  emulator change is needed.
- Format and verify: a WOZ disk with a sector's data checksum, address field,
  or whole sector removed on chosen tracks, using the existing
  `DiskFieldFormat` and WOZ writer (SC-005).
- Quarter-track scan: a WOZ with data on known quarter tracks.

The decoders, the catalog, and the page's models are unit tested with fake
results bytes.

## R10. Where the page is

**Decision**: An item, "Drive test", that CassoLink adds under each connected
Apple in Casso Explorer's CassoLink folder, next to its drives. Selecting it
displays the drive test page in the preview area, through `CassoLinkPreviewer`.

**Rationale**: `CassoLinkPreviewer::PreviewCassoLinkItem` already displays items
CassoLink adds under a connection (FR-016).

## R11. Charts

**Decision**: Add `DxuiStripChart` and `DxuiHeatMap` to Dxui, and draw the
gauge and the sector grid in a page-specific Dxui control. No Dxui chart
control exists on master. The 035 debugger's heat map is on its branch only,
so it isn't a dependency.

## R12. Redesign of 2026-12-13

The decisions below follow the spec's 2026-12-13 clarifications. R4 and R10
are replaced by R14, R18, and R22.

## R13. Modules

**Decision**: Three modules, loaded one at a time: `DriveTest.s` (id 6: disk
check, speed, format and verify), `StepTest.s` (id 7: stepper test, alignment
reads), and `DiskScan.s` (id 8: sector reads with retries for the read-only
scan). The results area header of data-model.md is common to all three. The
suite loads each module in turn.

**Rationale**: `DriveTest.s` is near `kModuleLimit` once in-place rewrites, the
half-sector format, and the disk check are added. Tests run one after another,
so one loaded module at a time costs only the load between tests.

**Alternatives considered**: Raising `kModuleLimit` moves the results area into
memory the program's buffers use.

## R14. Stepper test

**Decision**: Each sector's address field has the quarter-step position, 0 to
139, in its track byte. A strip is erased by one revolution in write mode with
no flux transitions. At each position: erase position − 2 and position + 2,
write 16 sectors, read at position, position − 1, and position + 1, seek at
least 2 tracks past the position, return, and read again. A read's result is
the count of address fields with a good checksum and the position byte of
each.

**Rationale**: The head is wider than a quarter step, so a read a quarter step
away covers about 60% of the written strip. With the strips beyond it erased,
the other 40% is silence and not older data. The position byte makes a missed
step visible as a wrong value.

**Measured** (2026-12-22, the owner's //c, external Disk II, scratch disk): 5
runs of 5 had no findings (SC-008). All 140 positions were good in each run,
and no read had fewer than 17 good address fields. A read is a little longer
than one turn of 16 sectors, so 17 is a full read. The limit of 12 good fields
(`StepperTest::kMinGoodFields`) is well below that and stays.

**Backlash of a quarter step isn't found**: the head reads a strip from a
quarter step away on either side, and from half a track away on the side it
arrived from. A quarter step of slack is within that, and it has no effect on
whole tracks, so the test has no finding for it. Half a track of slack fails
every position from one direction. A step that lands a quarter step short from
each direction fails at its center from one direction, which is reported as a
short step.

The machine tests check the logic with injected faults (R21).

## R15. Sector places across passes

**Decision**: Format once. Each later pass finds a sector's address field and
rewrites its data field. At the midpoint, each track is formatted again: wait
for sector 0's address field, wait half a sector by cycle count, then format.
Results are stored for each half. A sector N of the first half overlaps
sectors N and N + 1 of the second.

**Rationale**: A Disk II has no index sensor, so a new format starts at an
arbitrary angle. With places fixed, a failure at one sector on every pass is a
place on the disk, and the known move at the midpoint separates a place on the
disk (the failure moves to the overlapping sector) from a sector number (it
does not).

## R16. Disk check

**Decision**: The Apple seeks all 35 tracks and counts address fields with the
16-sector prologue (`D5 AA 96`) and the 13-sector prologue (`D5 AA B5`) in one
revolution each, then sends tracks 0, 1, 2, 3, and 17 as sectors when they
read. The PC identifies the format with Casso's existing file system readers
and matches the blocked disks: the CassoLink disk by its boot sector and
volume name, the DOS 3.3 System Master by its catalog entries, and the ProDOS
User's Disk by the volume name `USERS.DISK` and its file list. The motor
stays on for up to 60 seconds until the PC's go-ahead arrives, so the first
write is in the same motor-on session.

**Rationale**: Every DOS 3.3 disk has the same boot code and the default
volume 254, so only the catalog identifies the System Master. Sending five
tracks covers the directory of every recognized format.

## R17. Disk ID and "Leave the disk formatted as"

**Decision**: The ID is a signature and 16 random bytes in the second half of
ProDOS block 1, which is one physical sector of track 0. ProDOS on an Apple II
doesn't read block 1, and a DOS 3.3 data disk without DOS doesn't use track 0.
The ID sector is written by every format. The empty volumes come from
`ProDosSkeleton` and a DOS 3.3 VTOC and catalog built on the PC and sent as
the final pass's data. Block 0 is Casso's boot block, which prints a message.

## R18. Alignment estimate

**Decision**: On tracks 0, 1, 2, 16, 17, 32, 33, and 34, read at offsets −2,
−1, 0, +1, and +2 quarter steps, from each direction, 4 revolutions each. At
±2, count address fields by track number. At each edge of a track, add the
neighbor's shares of the reads at 1 and 2 quarter steps, with the fields
missing from a full read counted half to each track. A centered head has a
total of a half, and each quarter step of offset adds or removes one. Track 0's
outside edge and track 34's inside edge have no neighbor and don't count.
The chart has the same estimate for each test track and direction.

**Rationale**: On a healthy drive both quarter-step reads return all 16
sectors, so they don't separate a centered head from a slightly offset one.
Halfway between tracks the two signals compete, and a small offset determines
which one is read.

**Measured 2026-12-21**: The owner's external Disk ][ on a disk it had just
formatted, so its head is centered by definition. Every read at ±1 was full.
Coming up, the reads at ±2 had almost no fields of either track. Coming down,
they had the higher track's fields, all of them on tracks 0 to 2 and fewer
toward track 34. The first version of the estimate took the share as linear
across a whole track and discarded reads with few fields, and reported 0.35 of
a track off center, in red. With the version above, the head is 0.14 of a
quarter step off center and 0.28 between directions.

**Measured 2026-12-22**: The same drive on an original Copy II Plus disk, 3
runs. All three findings were good in each run. The head is 0.32 to 0.33 of a
quarter step off center, toward the lower tracks, and 0.33 to 0.36 between
directions. Coming up, both edges of every test track measure exactly -0.5.
Coming down, tracks 0 to 17 measure 0 and tracks 32 to 34 measure -0.3 to -0.5.

**Limits**: 0.5 and 1.0 quarter steps stay. A healthy drive is inside them on
both disks, and its results repeat within 0.03. The estimate for one track and
direction is coarse: when the reads at 2 quarter steps are all of one track,
the result is exactly 0.5 for any offset between about 0 and 1 quarter step.
Only one drive and one commercial disk were measured.

## R19. Verified drives

**Decision**: `Drive::verified` is computed from saved runs: the latest full
suite passed, and the latest alignment test or cross-check passed, with no
later drive fault or failed reference disk check. It is not stored.

## R20. Recovery

**Decision**: `DiskScan.s` reads sectors with the program's read routine and
retries. Sectors that fail are captured with the capture module, 50
revolutions a track by default, at offsets −1, 0, and +1. On the PC,
`SectorRecovery` rebuilds a bit stream from each capture, aligns the streams
of one sector at its data prologue, realigns after each disagreement by
searching a window of ±3 bits, votes bit by bit, and decodes. A sector is good
with two matching reads that pass, recovered when two disjoint sets of
captures vote to the same data, and reconstructed when one vote passes the
checksum.

**Rationale**: Sending raw revolutions for every track is about 11 MB. Sector
reads first sends 140 KB for a good disk. A weak spot drops or adds a bit, so
captures can't be compared byte by byte after it.

## R21. Drive faults in the emulator

**Decision**: Add `DriveFaultModel` to the emulator's floppy drive, set only by
tests: a speed offset, a head offset in quarter steps, a step that lands one
quarter step short at a chosen position, backlash of half a track, an
intermittent read fault, and bad spots as bit ranges of a track by angle.

## R22. Window and storage

**Decision**: `DriveTestWindow` has a `DxuiTreeView` and one page for each kind
of selection: `ComputerPage`, `DrivePage`, `RunPage`, and the running test's
page. `DiagnosticStore` saves `Diagnostics/Catalog.json` (computers, drives,
positions, disks) and one `.cassodiag` file a run under
`Diagnostics/Runs/<drive id>/`, in the profile folder, through `IFileSystem`.
`HealthReport` builds the HTML from a drive's latest runs.

## R23. Speed bands

**Decision**: Yellow is the acceptable range in Apple's Disk ][ Technical
Procedures: 26 either side of center on the D-Speed scale. One unit measured
0.106 RPM in the emulator, so the range is 297.3 to 302.8 RPM. Green is 298.5
to 301.5 RPM, inside that range. The first bands, 1% and 2%, were wider than
Apple's limits.

## R24. The angle between two tracks

**Decision**: The Apple times it. With the motor on, `DiskScan.s` reads an
address field on a track, steps to the next track, and counts the nibbles to
the next address field. The step always takes 51,200 cycles, a nibble is 32
cycles, and a turn at 300 RPM is 204,545 cycles, so the time between the two
fields is the angle between them. A pair of tracks that wasn't timed is given
the median angle of the other pairs.

In the emulator, the measured angles match the angles in the image to within
0.05 of a sector.

**Sector spacing**: The sectors aren't a sixteenth of a turn apart, because the
gap between a formatted track's last sector and its first is of another size.
This was found on 2026-12-26 from two reads of side B of the old CassoLink disk
on the owner's //c. Each pair of tracks where one read crossed the gap and
the other didn't differed by 0.011 to 0.016 of a turn. The differences added up
to 0.117 of a turn at track 34, which put the errors about 40 degrees apart in
the two pictures.

On the first track, `DiskScan.s` counts the nibbles from sector 0 to sector 8,
and in a whole turn. The ratio of the two is the spacing. It is in the first
track's place in the angles, since no track is before it.

**Drive speed**: The rest of the difference, about 0.001 of a turn a track, is
the difference between the two drives' speeds. The comparison of two reads uses
one read's angles for both pictures, so they line up.
