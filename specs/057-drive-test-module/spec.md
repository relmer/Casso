# Feature Specification: CassoLink drive test

**Feature Branch**: `057-drive-test-module`

**Created**: 2026-12-11

**Status**: Draft

**Input**: User description: "CassoLink drive-test module: a deployable CassoLink
module that tests a real 5.25-inch drive (Disk II on a slotted Apple II via a Disk
II controller, or the //c internal or external drive via the IWM). Clean-room 6502
code on the Apple side drives the hardware and streams raw results over CassoLink;
the PC side presents them. Tests: (1) spindle speed, a live RPM gauge with drift
over time for trimpot adjustment, target 300 RPM; (2) destructive
format-and-verify of tracks 0 to 34 on a scratch disk, shown as a per-track grid
with failures broken down by bad address field, bad data checksum, or missing
sector, behind explicit confirmation and never run by default; (3) non-destructive
quarter-track scan of a commercial disk, shown as a heat map of sync and readable
nibbles per quarter-track step to reveal stepper slip and off-track alignment; (4)
raw nibble capture of a track that can be opened in Casso's WOZ tooling beside a
known-good image. Timing-critical loops run with interrupts off and cycle-exact
timing; CassoLink serial traffic pauses during a measurement and resumes
afterward. No code or data from Locksmith, Copy II Plus, or other commercial
utilities."

## Clarifications

### Session 2026-12-11

- Q: Can a user test the drive CassoLink booted from? → A: Yes. The drive test
  downloads into memory over CassoLink, the same way CassoLink loads, and runs
  without a disk, so any drive can be tested, the boot drive included.
- Q: If the connection drops during a test, what does the Apple do? → A: It
  finishes the test, stores the results in memory, and sends them when CassoLink
  reconnects. The speed test has no end, so it stops when the connection drops.
- Q: Where does the drive test open? → A: As a page in Casso Explorer's CassoLink
  folder, beside the other CassoLink tasks.
- Q: Are memory tests and other system tests part of this spec? → A: No. They get
  a later spec. This spec builds the drive tests as the first members of a set of
  Apple diagnostics that later tests join without changes to the existing ones.
- Q: Is a bootable disk that runs the tests without the PC part of this spec?
  → A: No. It gets a later spec, with only the tests that work without the PC.
  In this spec, each test's Apple-side code is usable without the PC, so that
  the disk can reuse it.
- Q: Which drives does this spec cover? → A: The 5.25-inch drives the Apple
  steps and reads directly: the Disk II, the Apple 5.25 Drive, the //c's
  internal drive, and 5.25-inch drives on a IIgs. The Apple ///'s built-in
  drive, the Apple 3.5 Drive, and the UniDisk 3.5 each get a later module and
  spec. One drive is tested at a time.
- Q: Does format and verify test with more than one pattern? → A: Yes. The user
  picks a pattern: track identity (the default), dense, sparse, or random.
  Dense and sparse are chosen by the bytes on the disk after
  encoding, not by the data. An optional neighbor-track check rereads each
  track after both of its neighbors are written.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Set the drive speed (Priority: P1)

A user has just acquired an old Disk ][ and has their Apple connected to Casso
over CassoLink. They open the drive test, pick the drive, insert any formatted
disk, and start the speed test. The PC displays the spindle speed on a gauge, updated
about once a second, against the 300 RPM target, with a strip chart of the last
minute of readings. With the drive's cover off, they turn the speed trimpot and
watch the gauge settle inside the green band. They stop the test and the drive
motor turns off.

**Why this priority**: Wrong speed is the most common fault on these drives, the
fix needs only a screwdriver, and every other test is misleading on a
drive that runs fast or slow.

**Independent Test**: Run the speed test against a drive whose speed is known
(measured with Applesauce, or a drive in the emulator set to a chosen speed) and
compare the readings.

**Acceptance Scenarios**:

1. **Given** a connected Apple with a formatted disk in the drive, **When** the
   user starts the speed test, **Then** a reading appears within 3 seconds and
   updates at least once a second until the user stops it.
2. **Given** the speed test is running, **When** the drive's speed changes, **Then**
   the change appears on the gauge and strip chart within 2 seconds.
3. **Given** the speed test is running, **When** the user stops it or closes the
   window, **Then** the drive motor turns off and the CassoLink connection works
   for other tasks.
4. **Given** the drive is empty or its disk is unformatted, **When** the user starts
   the speed test, **Then** a message states that the test needs a formatted disk.

---

### User Story 2 - Check every track writes and reads back (Priority: P2)

The user inserts a scratch disk and chooses Format and verify. A warning states
that everything on the disk is erased, with a button to confirm. After they
confirm, the Apple formats tracks 0 through 34, writes a known pattern to every
sector, and reads each one back. A grid of 35 tracks by 16 sectors fills in as
the test runs. Each cell indicates a pass, or the kind of failure: an unreadable
address field, a bad data checksum, data that read back different from what was
written, or a missing sector. The user can run more passes to catch
intermittent errors, pick a pattern that stresses the drive differently, and
turn on a neighbor-track check that finds a head that damages the tracks next
to the one it writes.

**Why this priority**: This is the direct answer to "does this drive read and write
on all tracks". Its results are trustworthy only after the speed test.

**Independent Test**: Run it in the emulator against a disk image with known bad
sectors injected, and against a real drive with a known-good disk.

**Acceptance Scenarios**:

1. **Given** the user chooses Format and verify, **When** the confirmation appears,
   **Then** the default button cancels, and nothing is written until the user
   confirms.
2. **Given** the disk is write-protected, **When** the test starts, **Then** it stops
   before writing and reports that the disk is write-protected.
3. **Given** a test is running, **When** each track finishes, **Then** its row in the
   grid updates before the next track starts.
4. **Given** the test finishes, **Then** a summary lists how many sectors passed and
   lists each failing track and sector with its kind of failure.
5. **Given** a test is running, **When** the user cancels, **Then** the test stops at
   the end of the current track and the disk is partly formatted.

---

### User Story 3 - Scan quarter tracks for alignment and stepper faults (Priority: P3)

The user inserts a commercial disk, or a disk written on a drive they trust, and
starts a quarter-track scan. Nothing is written to the disk. The head steps
through every quarter-track position from 0 to 34.75, and at each position the
Apple measures how much of the track is readable. On a heat map, a healthy drive has strong
signal on the whole tracks and weak signal between them. On a
drive with an aligned head, the strongest signal sits exactly on each whole
track. On a slipping stepper, the pattern breaks partway in.

**Why this priority**: It finds alignment and stepper faults that format and verify
misses, because a misaligned drive reads back what it wrote without error.

**Independent Test**: Scan a disk image in the emulator with data on known quarter
tracks, and compare the heat map with the image's track map.

**Acceptance Scenarios**:

1. **Given** any disk, **When** the scan runs, **Then** no write occurs.
2. **Given** the scan finishes, **Then** the heat map has a value for every
   quarter-track position from 0 to 34.75.
3. **Given** a whole track reads weaker than its neighboring quarter track, **Then**
   the result flags that track as possibly off-center.
4. **Given** the scan began at track 0, **When** the scan steps back to track 0 at the
   end, **Then** the reading there matches the first reading, and a mismatch is
   reported as possible stepper slip.

---

### User Story 4 - Capture a raw track (Priority: P4)

The user picks a track and quarter-track position and captures it. The Apple reads
the raw nibble stream from at least one full revolution and sends it to the PC.
The user saves it and opens it in Casso's disk tools next to a known-good image
of the same disk, to see where their drive reads differently.

**Why this priority**: It is a diagnostic tool for experienced users once the other
tests point at a problem.

**Independent Test**: Capture a track in the emulator and compare the result with
the image's nibbles for that track.

**Acceptance Scenarios**:

1. **Given** a drive with a disk, **When** the user captures a track, **Then** the
   capture covers at least one full revolution.
2. **Given** a saved capture, **When** the user opens it in Casso's disk tools,
   **Then** it appears as a single track that can be compared with another image.

---

### Edge Cases

- The drive has no disk, the door is open, or the disk is upside down.
- The drive does not spin, or spins far outside the 250 to 350 RPM range.
- The user selects a slot that has no Disk II controller.
- The CassoLink connection drops during a test.
- The Apple is reset or powered off during a destructive test.
- The disk is write-protected when a destructive test starts.
- Two copies of Casso connect to the same Apple.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The drive test MUST run over an existing CassoLink connection. Its
  Apple-side program MUST download into memory over that connection and run
  without a disk, so that any drive can be tested, including the one CassoLink
  booted from.
- **FR-002**: The drive test MUST support a Disk II or Apple 5.25 Drive on a Disk
  II controller in any slot, the //c's internal drive, a 5.25-inch drive on the
  //c's external disk port, and a 5.25-inch drive on a IIgs. It MUST test one
  drive at a time.
- **FR-003**: The speed test MUST report spindle speed to within ±0.5 RPM at least
  once a second, and MUST display the last 60 seconds of readings.
- **FR-004**: Format and verify MUST require confirmation before writing, MUST cancel
  by default, and MUST NOT run automatically or as part of any other test.
- **FR-005**: Format and verify MUST cover tracks 0 to 34 and all 16 sectors per
  track, and MUST record each failure as an unreadable address field, a bad data
  checksum, a data mismatch, or a missing sector.
- **FR-006**: Format and verify MUST support repeated passes and MUST total failures
  across passes.
- **FR-006a**: Format and verify MUST offer four patterns: track identity, which
  mixes the track, sector, and pass into the data, and is the default; dense,
  where most disk bytes written are `$FF`; sparse, where most disk bytes
  written have the most zero bits that encoding allows; and random, seeded by
  the track, sector, and pass. Dense and sparse MUST be chosen by the disk bytes
  after 6-and-2 encoding.
- **FR-006b**: Format and verify MUST offer a neighbor-track check, off by
  default. With it on, each track is read again after the tracks on both sides
  are written, and a sector that fails only then is reported as neighbor
  damage.
- **FR-007**: The quarter-track scan MUST NOT write to the disk.
- **FR-008**: The quarter-track scan MUST measure every quarter-track position from 0
  to 34.75 and MUST flag positions where the strongest signal lies off a whole
  track.
- **FR-009**: Raw track capture MUST cover at least one full revolution and MUST be
  saved in a form that Casso's disk tools can open.
- **FR-010**: During a measurement, the drive test MUST pause other CassoLink traffic,
  and MUST restore it when the measurement ends, fails, or is canceled.
- **FR-011**: When any test ends, fails, or is canceled, the drive motor MUST turn
  off.
- **FR-012**: If the connection drops during format and verify, the quarter-track
  scan, or a track capture, the Apple MUST finish the test, store its results in
  memory, and send them when CassoLink reconnects. The PC MUST then display them
  as a completed run. If the connection drops during the speed test, the Apple
  MUST stop the test and turn off the motor.
- **FR-013**: The Apple-side program MUST be written for Casso from Apple's documented
  controller behavior, and MUST NOT contain code or data from commercial disk
  utilities.
- **FR-014**: Results of each test MUST be savable with the date, the slot, the
  drive number, and the drive type, so that a user can compare a drive before and after a repair.
- **FR-015**: Every control in the drive test MUST be reachable and usable from the
  keyboard.
- **FR-016**: The drive test MUST open as a page in Casso Explorer's CassoLink
  folder.
- **FR-017**: The drive tests MUST be the first members of a set of Apple
  diagnostics. A later test, such as a memory test, MUST be able to join the set,
  appear on the same page, and use the same download, results, and save paths
  without changes to the drive tests.
- **FR-018**: Each test's Apple-side code MUST run its measurement without the PC
  and produce its results in memory. Sending the results over CassoLink MUST be a
  separate step, so that a later offline disk can run the same code and display
  the results on the Apple's screen.

### Key Entities

- **Drive under test**: the slot or port, the drive number, the kind of
  controller, and the drive type, so that a later 3.5-inch test fits the same
  report.
- **Speed reading**: a time and an RPM value.
- **Sector result**: a track, a sector, a pass number, the pattern, and a pass or
  one kind of failure, neighbor damage included.
- **Quarter-track sample**: a quarter-track position and the readable-signal
  measures taken there.
- **Track capture**: a quarter-track position, the raw nibble stream, and the time
  of one revolution.
- **Test report**: one test run with its drive, its date, and its results.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On a drive whose speed has been measured by another tool, the speed
  test result is within 0.5 RPM of that measurement.
- **SC-002**: A user can bring a drive's speed into the 299 to 301 RPM range with the
  speed test alone, in under 5 minutes.
- **SC-003**: A full single-pass format and verify of 35 tracks finishes in under 3
  minutes.
- **SC-004**: A quarter-track scan of 140 positions finishes in under 5 minutes.
- **SC-005**: Against a disk image with injected faults in the emulator, format and
  verify reports every injected fault at its track and sector, with the right kind
  of failure, and doesn't report faults that were not injected.
- **SC-006**: After any test ends, fails, or is canceled, other CassoLink tasks work
  without reconnecting.

## Assumptions

- The user already has a working CassoLink connection, set up by the Getting
  started with CassoLink wizard.
- Only 5.25-inch drives that the Apple steps and reads directly are in scope.
  The Apple ///'s built-in drive needs CassoLink's SOS build to load modules
  first. The Apple 3.5 Drive has speed zones, two sides, and a different encoding.
  The UniDisk 3.5 has a controller inside the drive, so only a block-level check applies.
  Each is a later module, added through FR-017.
- Head alignment is checked by comparing positions on a trusted disk. Absolute
  alignment against an analog alignment disk with an oscilloscope is out of scope.
- Memory tests, other system tests, and a bootable offline test disk are out of
  scope. Each one is planned as a separate spec, built on FR-017 and FR-018.
- The emulator's Disk II and IWM emulation is used for automated testing of every
  test. A real drive is used for final validation on the owner's //c.
