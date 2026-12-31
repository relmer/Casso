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

### Session 2026-12-13

After the first walk through the drive test on the emulator and the owner's
//c, the design changed. Where an entry below differs from an earlier one, the entry below applies.

- Q: Where does the drive test open? → A: In one drive test window, opened by
  "Drive test..." on the right-click menu of a connection or a drive. The
  window has a tree of computers, their drives, and each drive's saved runs,
  with a page for the selected item.
- Q: Is the quarter-track scan in the drive test? → A: No. On a healthy drive most of its
  map was noise, so a typical run had nothing a user could act on. Two tests
  replace it: a stepper test on a scratch disk, and an alignment test on a disk
  written by a good drive.
- Q: Which tests run in the full suite? → A: Speed, the stepper test, and
  format and verify, in that order, on one scratch disk. The alignment test
  runs alone, because it needs a different disk.
- Q: How does a writing test protect a disk left in the drive by accident? → A:
  It reads every track first. The CassoLink disk, the DOS 3.3 System Master,
  and the ProDOS User's Disk are blocked. Any other disk with readable data
  needs confirmation. So does a disk with no readable data, since a
  copy-protected disk can read the same as an unformatted one (changed on
  2026-12-23; the first answer was that it is written without one).
- Q: Does "a disk with data" depend on finding files? → A: No. Pascal, CP/M,
  and copy-protected disks store their directories in other places or not at
  all, so the rule is any readable address field on any track.
- Q: Can the disk be usable after the tests? → A: Yes. A "Leave the disk
  formatted as" option writes an empty ProDOS or DOS 3.3 volume as one more
  verified pass after the test patterns. Pascal and CP/M are not offered.
- Q: Are results saved by the user? → A: No. Every run is saved when it ends.
  An export command writes a health report for a drive from its latest
  results.
- Q: How are computers and drives identified? → A: By the user. An Apple has no
  serial number, and a Disk ][ is electrically the same as an Apple 5.25
  Drive. Casso detects the model, the controller, the slot, the drive number,
  and whether a drive is built in. The user labels the computer and each
  external drive.
- Q: Which drives does a connection get? → A: The same drives as the last time
  that computer connected, with no prompt. The user changes an assignment on
  the computer's page, by drag and drop in the tree, or with "Move to...".
- Q: Does a labeled drive's history stay with one computer? → A: No. An
  external drive can move between computers, and its history moves with it.
- Q: Can the tests find a bad disk? → A: Yes, in two ways. On a drive that is
  not yet verified, a second scratch disk separates disk faults from drive
  faults. On a verified drive, a disk test reports on the disk: a surface test
  that erases it, or a read-only scan that can also recover its data.
- Q: How is a drive verified? → A: By passing the full suite, and then either
  the alignment test or a cross-check against a second drive.
- Q: Are 3.5-inch drives tested? → A: No. A 3.5-inch drive is listed in the
  tree with no tests, so that later tests fit the saved data.

### Session 2026-12-25

- Q: How is a disk with data checked without erasing it? → A: With a read test,
  which never writes. It ends with a verdict in plain words, so that the user
  never has to study raw reads or a log.
- Q: Is the read test a step of Run full suite? → A: No. The full suite erases
  a scratch disk, and the read test is for disks with data. It is a separate
  test beside the others.
- Q: How are the progress and the findings displayed? → A: As a picture of the
  disk that fills in as it is read, with the unreadable areas marked on it.
- Q: Can a read-only test separate a damaged surface from a weak recording? → A: No.
  Side A of the owner's old CassoLink disk had unreadable sectors on tracks 28
  to 34 in both drives, and then passed format and verify with no errors. The
  read test reports where the disk doesn't read, and format and verify finds out
  whether the disk can be used again.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Set the drive speed (Priority: P1)

A user has just acquired an old Disk ][ and has their Apple connected to Casso
over CassoLink. They open the drive test, select the drive, insert any
formatted disk, and start the speed test. The PC displays the spindle speed on
a gauge, updated about once a second, against the 300 RPM target, with a strip
chart of the last minute of readings. The gauge is green from 298.5 to 301.5 RPM,
yellow from 297.3 to 302.8, and red beyond that. With the drive's cover off, they turn
the speed trimpot and watch the gauge settle in the green band. They stop the
test and the drive motor turns off.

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
   window, **Then** the drive motor turns off, the Apple returns to CassoLink,
   and the connection works for other tasks.
4. **Given** the drive is empty or its disk is unformatted, **When** the user starts
   the speed test, **Then** a message states that the test needs a formatted disk.
5. **Given** a reading of 298.5 to 301.5 RPM, **Then** the gauge is green. **Given**
   297.3 to 302.8 RPM outside that band, **Then** it is yellow. **Given** any other
   reading, **Then** it is red.

---

### User Story 2 - Browse computers, drives, and past runs (Priority: P1)

The user opens the drive test from a connection's right-click menu. The window
has a tree on the left: each computer, the drives on it, and the saved runs
under each drive by date. Selecting a computer displays its page: its label,
model, and connection, and one row for each drive position with a dropdown of
the user's labeled drives. Selecting a drive displays its page: its label and
kind, the date of its last test, the health of each check, and buttons to run
the full suite or one test. Selecting a run displays that run's results. The
user labels their drives "Original Disk ][", "Apple 5.25", and "Disk ][ from
Doug", and later moves one to another computer by dragging it in the tree.

**Why this priority**: Every other story starts from this window, and a result
is only useful when it is filed under the right drive.

**Independent Test**: Connect two emulated Apples of different models, label
their drives, run a test on each, close and reopen Casso Explorer, and check
the tree, the labels, and the runs.

**Acceptance Scenarios**:

1. **Given** a computer that connected before, **When** it connects again,
   **Then** each drive position has the drive it had last time, with no prompt.
2. **Given** a detected drive at a position with no history, **Then** a new
   drive is created there, labeled by its position.
3. **Given** a drive from last time that is not detected, **Then** it is listed
   under its computer, dimmed, and marked "not detected", and its runs can be
   opened.
4. **Given** the computer's page, **When** the user picks a drive in a
   position's dropdown that is on another computer, **Then** the drive moves to
   this position with its runs, and its old position is empty.
5. **Given** a built-in drive, **Then** its position has no dropdown and it
   can't be dragged.
6. **Given** a drive in the tree, **When** the user drags it to another
   computer, to a position, or to "Not attached", or uses "Move to...",
   **Then** the result is the same as the dropdown's.
7. **Given** a test ends, **Then** its run appears under its drive without a
   save step.
8. **Given** a drive with runs, **When** the drive moves, **Then** its runs
   move with it. A run taken after a drive was swapped can be moved to the
   drive it was really taken on.
9. **Given** a drive, **When** the user chooses Export report, **Then** a
   health report is written from the latest result of each check.
10. **Given** "Drive test..." chosen on a drive's right-click menu, **Then**
    the window opens with that drive selected.

---

### User Story 3 - Run the full suite (Priority: P2)

The user inserts a scratch disk, opens a drive's page, and chooses Full suite.
Casso reads the disk first, to make sure it is safe to erase. Then it runs the
speed test, the stepper test, and format and verify with each pattern, without
further input. When the suite ends, the full results page is displayed, with
one section for each test, and the drive's page has the new health of each
check.

**Why this priority**: One step determines whether a drive is healthy.

**Independent Test**: Run the suite in the emulator on a clean drive and on
drives with one injected fault each (speed, a short step, a bad sector), and
check each fault lands in the right section.

**Acceptance Scenarios**:

1. **Given** a blank disk that the user confirmed, **When** the suite starts,
   **Then** it formats track 0 and measures the speed for 10 seconds before any other test.
2. **Given** the speed is in the red band, **Then** the suite stops and reports
   that the speed must be set first.
3. **Given** the default settings, **Then** format and verify runs 2 passes of
   each pattern with the neighbor-track check on.
4. **Given** the suite ends, **Then** the full results page is displayed and
   the run is saved under the drive.
5. **Given** the user cancels, **Then** the suite stops at the end of the
   current track, the motor turns off, and the finished tests are saved.
6. **Given** a computer's page, **When** the user chooses "Test all drives",
   **Then** the suite runs on each attached 5.25-inch drive in turn, with a
   request for a scratch disk before each one.
7. **Given** a drive whose head was just cleaned or whose speed was just
   adjusted, **When** the user chooses "Run quick suite", **Then** the speed,
   the whole tracks of the stepper test, and one pass each of Dense and Sparse
   run, and the run is saved under the drive as a quick suite.
8. **Given** a drive with a passing alignment test, **When** a quick suite
   passes, **Then** the drive isn't verified until it passes the full suite.

---

### User Story 4 - Keep a disk with data from being erased (Priority: P2)

The user starts a writing test with the wrong disk in the drive. Before
anything is written, the Apple reads every track. For the CassoLink disk, the
DOS 3.3 System Master, or the ProDOS User's Disk, the test stops with a message
and can't be continued. For any other disk with readable data, a
confirmation states what the disk is, for example "This is a Pascal disk, volume
APPLE1:", and its default button cancels. For a disk with no readable data, the
confirmation is "Casso Explorer can't read this disk. It may be unformatted or
copy-protected. Erase it and run the test?"

**Why this priority**: The writing tests erase a disk in seconds, and a disk
left in the drive is the likely mistake.

**Independent Test**: In the emulator, start a writing test on images of each
blocked disk, of a disk in each recognized format, of a disk with data on one
track only, and of a blank disk.

**Acceptance Scenarios**:

1. **Given** a write-protected disk, **Then** the test stops before writing with
   a request for a scratch disk.
2. **Given** a blocked disk or a copy of one, **Then** the test stops and
   nothing is written.
3. **Given** a disk with a readable address field on any of its 35 tracks, in
   the 16-sector or the 13-sector format, **Then** a confirmation appears
   before anything is written.
4. **Given** a DOS 3.3, DOS 3.2, ProDOS, Pascal, or CP/M disk, **Then** the
   confirmation states the format and the volume name when the format has one.
5. **Given** readable data in no recognized format, **Then** the confirmation
   states that the disk has data in a format Casso Explorer doesn't recognize.
6. **Given** the check passes, **Then** the first write follows without the
   motor turning off in between.
7. **Given** a disk with no readable address field, which is unformatted or
   copy-protected, **Then** a confirmation appears before anything is written,
   and with Cancel nothing is written.
8. **Given** a run or a full suite that the user confirmed, **When** a later pass
   or step reads a disk with no address field, **Then** no second confirmation
   appears.

---

### User Story 5 - Check every track writes and reads back (Priority: P2)

The user inserts a scratch disk and chooses Format and verify. After the disk
check, the Apple formats tracks 0 through 34 once, then for each pass rewrites
the data of every sector in place with a known pattern and reads each one back.
A grid of 35 tracks by 16 sectors fills in as the test runs. While a track is
written its column has the writing color, and while it is read back it has the
reading color, the same two colors Full Send uses. Each cell then indicates a
pass, or the kind of failure: an unreadable address field, a bad data checksum,
data that read back different from what was written, a missing sector, or
neighbor damage. With "Leave the disk formatted as" on, one more pass writes an
empty ProDOS or DOS 3.3 volume and verifies it.

**Why this priority**: This is the direct answer to "does this drive read and write
on all tracks". Its results are trustworthy only after the speed test.

**Independent Test**: Run it in the emulator against a disk image with known bad
sectors injected, and against a real drive with a known-good disk.

**Acceptance Scenarios**:

1. **Given** a test is running, **When** each track finishes, **Then** its row
   in the grid updates before the next track starts.
2. **Given** a test is running, **Then** the grid has the writing color on the
   track being written, the reading color on the track being read, and a third
   state for the reread of the neighbor-track check.
3. **Given** passes after the first, **Then** each sector is at the same place
   on the disk as in the pass before.
4. **Given** the run is half done, **Then** each track is formatted again with
   every sector moved by half a sector, and the results of the two halves are
   listed apart.
5. **Given** the test finishes, **Then** a summary lists how many sectors passed and
   lists each failing track and sector with its kind of failure.
6. **Given** "Leave the disk formatted as ProDOS" with the volume name BLANK,
   **When** the last pass verifies, **Then** the disk mounts as the empty
   volume /BLANK, and the result states that.
7. **Given** the last pass has a failure, **Then** the disk is not reported as
   ready to use.
8. **Given** a test is running, **When** the user cancels, **Then** the test stops at
   the end of the current track and the disk is partly formatted.
9. **Given** read errors grow from pass to pass on tracks that passed earlier,
   **Then** the result warns that the disk may be shedding oxide, and suggests
   cleaning the head and another scratch disk.

---

### User Story 6 - Check that every step lands (Priority: P3)

The user starts the stepper test on a scratch disk. The same head writes and
reads, so alignment has no effect on it; the test finds steps that land short, long,
or differently from one direction than from the other. In the first stage the
Apple writes all 35 whole tracks, then reads each one at its position and a
quarter step to each side. In the second stage it visits each of the 140
quarter-step positions: it erases the positions half a track to each side,
writes at the position, reads there and a quarter step to each side, moves
away, returns from the other direction, and reads again. Every sector written
has its position in its address field, so each read identifies where the head
is. A map of 35 tracks by 4 quarter steps fills in green, yellow, or red.

**Why this priority**: A stepper fault produces read errors that look like a bad
disk or bad alignment, and format and verify can pass on a drive that has one.

**Independent Test**: Run it in the emulator on a drive with a short step
injected at one position and on a drive with backlash injected.

**Acceptance Scenarios**:

1. **Given** a healthy drive, **Then** every read returns the address of the
   position that was written, and the result is "Every step lands correctly".
2. **Given** a read that returns the address of another position, **Then** that
   position is reported as a missed step.
3. **Given** a position where the read a quarter step to one side fails and the
   other side passes, **Then** it is reported as a short or long step.
4. **Given** a position that reads differently after arriving from the other
   direction, **Then** it is reported as backlash.
5. **Given** track 0 read at the start and again at the end, **Then** a
   difference is reported as a track 0 fault.
6. **Given** the stepper test runs alone with "Leave the disk formatted as"
   on, **Then** one whole-track pass at the end writes and verifies the volume.

---

### User Story 7 - Check head alignment against a good disk (Priority: P3)

The user inserts a commercial disk without copy protection, or a disk written
on a drive known to be aligned, and starts the alignment test. Nothing is
written. On a spread of tracks from the outside of the disk to the inside, the
Apple reads at the track, a quarter step to each side, and half a track to each
side, arriving from each direction. Halfway between two tracks, a centered head
reads the two about equally, and an off-center head reads one of them far more
often. The result is three lines, each green, yellow, or red: head centering
with an estimate of the offset and its direction, whether the stepper lands the
same from both directions, and whether track 0 is consistent. One chart has the
details: a row for each test track, and along the bottom the head's position
error in quarter tracks, from the disk's edge (negative) to its hub (positive),
over green, yellow, and red bands. Each row has a mark for each direction.

**Why this priority**: A misaligned drive passes every test that reads only what
it wrote, and fails on disks written elsewhere.

**Independent Test**: Run it in the emulator on a drive with a chosen head
offset in each direction, and on a centered drive.

**Acceptance Scenarios**:

1. **Given** any disk, **When** the test runs, **Then** no write occurs.
2. **Given** a centered drive, **Then** the result is "Head is centered".
3. **Given** a drive with its head off center, **Then** the result states the
   direction and an estimate of the offset in quarter tracks.
4. **Given** a disk with no readable 16-sector tracks, or with tracks the test
   can't use, **Then** the test stops with a request for an unprotected disk written
   by a good drive.

---

### User Story 8 - Cross-check two drives (Priority: P4)

A user with two drives and no commercial disk chooses Cross-check. Drive A
formats a scratch disk, the user moves the disk to drive B, and B reads it,
with the same reads as the alignment test. Then B formats a disk and A reads
it. When each drive reads the other's disk cleanly and centered, and both
speeds are in the green band, both drives are verified.

**Why this priority**: It verifies alignment with equipment the user already has.

**Acceptance Scenarios**:

1. **Given** two drives that each read the other's disk cleanly, **Then** both are verified.
2. **Given** two drives where either read fails, **Then** neither is verified, and the
   result states that a third drive or a commercial disk is needed to find
   which one is off.
3. **Given** cross-check results among three or more drives, **Then** a drive
   whose results differ from the others is reported.

---

### User Story 9 - Find out whether a disk or the drive is bad (Priority: P3)

A writing test fails, and the cause could be the disk or the drive. The result has
one line of diagnosis from the pattern of the failures. A failure at the same
sector of a track on every pass, which moves to the neighboring sector when the
track is formatted half a sector later, is a bad spot on the disk. Failures
that wander from pass to pass on two tracks or more, or across a track, are
the drive. A failure with the same sector number after the move may be a
place under both sectors, and one that wanders within one place may be a
marginal spot, so neither settles it. Errors that clear after the disk is taken out and put back
are a disk that sat off center. When the pattern doesn't settle it, the result
requests a second scratch disk. Format writes a hidden ID on each scratch disk,
so that Casso recognizes a disk it has tested before and the health report
compares results across disks.

The second disk settles whether the disk or the drive is likely bad, and a
third run confirms it. One rerun can't confirm either, because a drive can fail
intermittently and two disks can both be bad:

| First disk | Second disk, same drive | Verdict | Confirmed when |
|---|---|---|---|
| Fails | Passes | Disk likely bad | The first disk fails again in the same places |
| Fails | Fails the same way | Drive likely bad | One of those disks passes in another drive |
| Fails | Fails differently | Undetermined | Both disks are tested in another drive |

**Why this priority**: Without it, a user with one bad scratch disk replaces a
good drive.

**Acceptance Scenarios**:

1. **Given** failures that follow a place on the disk across the half-sector
   move, **Then** the diagnosis is a bad spot on the disk.
2. **Given** failures that change from pass to pass on two tracks or more,
   or across a track, **Then** the diagnosis is the drive. **Given** failures
   with the same sector number after the move, or that change from pass to
   pass within one place, **Then** the diagnosis is undetermined.
3. **Given** runs of one drive on two disks, where errors appear on one disk
   only, **Then** the health report states that the disk is likely bad.
4. **Given** runs on two disks with the same errors, **Then** the health report
   states that the drive is likely bad.
5. **Given** a disk that Casso formatted before, **Then** a run on it is
   saved with that disk's ID and label.
6. **Given** a disk that is likely bad, **When** it fails again in the same
   drive at the same tracks and sectors, **Then** the verdict is that the disk
   is bad.
7. **Given** a drive that is likely bad, **When** one of the disks that failed
   in it passes in another drive, **Then** the verdict is that the drive is bad.
8. **Given** a disk with a verdict of likely bad or bad, **Then** its failures
   don't lower the drive's health, and the health report lists them under the
   disk.
9. **Given** a test that writes to a disk with no ID, **Then** the user is
   prompted to choose which disk it is, with a new disk selected at first, and
   the prompt doesn't suggest a disk.

---

### User Story 10 - Test a disk on a verified drive (Priority: P3)

The user has a suspect disk and a drive that is verified. They choose
Test a disk on the drive's page and pick the surface test, which erases the
disk. It formats every track, runs each stress pattern over several passes with
several reads of each write, and moves the sectors by half a sector partway
through. The verdict is one of: the disk is good, the disk has bad spots at
these tracks and sectors, or the disk fails across its surface. During the run
the test also watches the drive: its speed against its last good result, and
the track number in every address field. A change there is reported as a drive
fault, and the drive is no longer verified.

**Why this priority**: It confirms a suspect disk, and it catches a verified
drive that has gone bad.

**Acceptance Scenarios**:

1. **Given** a drive that isn't verified, **Then** the surface test is offered
   with a warning that the verdict can't separate the disk from the drive.
2. **Given** a disk with an injected bad spot, **Then** the verdict lists that
   track and sector, and no others.
3. **Given** the drive's speed during the run differs from its last good
   result by more than 1%, **Then** the result reports a drive fault.
4. **Given** a scratch disk the user marked as their reference disk, **When** a
   disk test ends without a clear verdict, **Then** the result requests a
   check on the reference disk, and a failure there removes the drive's
   verified state.
5. **Given** the surface test, **Then** the disk check of User Story 4 runs
   first.

---

### User Story 11 - Recover what a failing disk has (Priority: P4)

The user has a disk with data to save, and the disk may be failing. They
choose the read-only scan. Nothing is written. The Apple first reads every
sector once, so that the easy data is safe before a weak disk is worn further.
It then rereads only the sectors that failed, and for those that fail again it
captures the raw track many times, at the track and a quarter step to each
side. Casso combines the captures of each sector. A map has each sector as
good, recovered, reconstructed, or unreadable, and the user saves a disk image
of everything that was read.

**Why this priority**: It is the only test that helps with a disk the user can't
afford to erase.

**Acceptance Scenarios**:

1. **Given** any disk, **When** the scan runs, **Then** no write occurs.
2. **Given** a sector with two reads that pass their checksum and match,
   **Then** it is good.
3. **Given** a sector that no single read returns whole, **When** the combined
   captures produce data that passes the checksum, **Then** it is recovered
   when two separate combinations match, and reconstructed when only the
   checksum confirms it.
4. **Given** a sector whose address field is damaged and whose data field
   reads, **Then** the sector is identified by its place after the sector
   before it.
5. **Given** the user stops the scan, **Then** everything recovered so far can
   be saved.
6. **Given** a finished scan, **Then** the saved image has zeros in each
   unreadable sector, and the result lists those sectors.
7. **Given** a drive that is not verified, **Then** the scan runs, and the
   result states that failures may come from the drive.

---

### User Story 12 - Capture a raw track (Priority: P4)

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

### User Story 13 - Check a disk without erasing it (Priority: P2)

The user has a disk with data on it, and the disk may be damaged. They
choose Read test on the drive's page. Nothing is written, so there is no erase
prompt and no scratch disk. A picture of the disk fills in as each sector is
read, with the head at its track. When the test ends, a verdict states whether
the disk reads cleanly, which areas don't read, and which files are in them.
If there are errors, the result requests a read of the same disk in
another drive, and then states whether the disk or the drive is at fault. When
it is the disk, the result suggests an image first, and then format and verify,
which erases the disk, to find out whether it can be used again.

**Why this priority**: "Is this old disk good?" is the most common question,
and every other test of a disk erases it. It comes before User Story 10.

**Independent Test**: In the emulator, read a disk image with injected read
errors in a known place. The verdict lists that place and the files in it, and
the image has no writes.

**Acceptance Scenarios**:

1. **Given** any disk, **When** the read test runs, **Then** no write occurs and
   no erase prompt appears.
2. **Given** a disk with no errors, **Then** the verdict is that the disk reads
   cleanly.
3. **Given** a sector that is read only after retries, **Then** it is weak, and
   the verdict counts it apart from the unreadable sectors.
4. **Given** errors at the same angle on neighboring tracks, **Then** the verdict
   states that the errors are in a line toward the hub, without a cause.
5. **Given** errors only in blocks or sectors the disk marks as free, **Then** the
   verdict states that no files are affected. **Given** errors in a file,
   **Then** the verdict lists that file.
6. **Given** a disk with errors in one drive, **When** it has errors at the same
   places in another drive, **Then** the verdict is that the disk doesn't read
   there, from a damaged surface or a weak recording. The result suggests Save
   image, and then format and verify.
7. **Given** a disk with errors in one drive, **When** another drive reads it
   cleanly, **Then** the first drive is the suspect, and the result requests a
   test of that drive.
8. **Given** a disk with no catalog Casso Explorer can read, **Then** the verdict
   states that the files couldn't be checked, and the rest of it is complete.
9. **Given** a finished or stopped test, **Then** the user can save an image from
   the results page without a second read of the disk.
10. **Given** a saved run, **When** the user opens it, **Then** the picture and the
    verdict are the ones from the end of the test.
11. **Given** a disk with unreadable sectors, **When** it later passes format and
    verify, **Then** the health report states that the errors were most likely
    in the old recording and not damage to the disk.

---

### User Story 14 - Keep a disk's tests together (Priority: P2)

A read test is about a disk, and its result is listed only under the drive it
ran on. The user wants every test of one disk in one place, under a name they
gave the disk, whichever drive each test ran on.

The tree has a Disks group below the computers. It lists every disk in the
catalog, including the scratch disks that format and verify has given an ID.
A disk has its sides under it, a side the computers it was tested on, a
computer the drives, and a drive the runs. The computer level separates
the built-in drives of two //c computers. The group is open down to the drives. Each run is also listed under its drive in the computers above.
A disk that Casso Explorer has formatted is recognized by the ID on it.
A disk with data has no ID, and a read test can't write one, so the user
chooses the disk by name on the results page: a new name, or a disk already in
the list. When the sectors of a new read match an earlier read, the page
suggests that disk, and the user accepts it or chooses another.

A floppy has two sides, and each side is tested separately. A side is always in
the tree, including when only one has been tested.

The user can also start from the disk. Its page has the picture from the latest
read in each drive, one verdict over all of them, and a Read test button. When
the user later runs format and verify on a disk they chose by name, the ID it
writes is the disk's in the list, so the tests before and after the format stay
together.

**Why this priority**: The read test's verdict on a disk needs reads from more
than one drive, and the health report's line about a later format is true only
for the same disk. Without a disk in the list, both depend on what the
user remembers. It comes after User Story 13 and before User Story 11, since a
recovery scan's results are about a disk too.

**Independent Test**: In the emulator, read one disk image in both drives and
choose the same name for both runs. The disk is in the tree with both runs, and
each run is also under its drive. Format the image, and the format's run is
under the same disk.

**Acceptance Scenarios**:

1. **Given** saved runs, **Then** the tree has a Disks group with every disk in
   the catalog, in the order disk, side, computer, drive, and run, newest run
   first. The disks, and the drives under them, are closed until the user opens
   them. Each run
   is also listed under its drive.
2. **Given** a disk with an ID, **When** a read test of it ends, **Then** the run
   is under that disk with no question.
3. **Given** a disk with no ID, **When** a read test of it ends, **Then** the
   results page has a Disk line with "No name" and a way to choose the disk:
   type a new name, or pick a disk in the list.
4. **Given** a saved run with no disk, or with the wrong one, **Then** the user
   can choose its disk from the run's context menu.
5. **Given** an earlier read of a disk, **When** a new read's good sectors match
   it, **Then** the page suggests that disk by name. The run isn't added to it
   until the user accepts.
6. **Given** a disk in the tree, **When** the user chooses Read test on its page
   with two drives connected, **Then** the page has a choice of drive, and the run
   is under that disk.
7. **Given** a disk with read tests from two or more drives, **Then** its page has
   the latest picture from each drive side by side and one verdict over all of
   them: the disk, one of the drives, or undetermined.
8. **Given** a disk chosen by name, **When** format and verify runs on it,
   **Then** the format writes that disk's ID, and later tests of it are added to
   the disk with no question.
9. **Given** a disk with a name and no ID, **Then** it is in the list of the
   prompt of FR-050d.
10. **Given** a disk with one side tested, **When** the user chooses its other
    side for a run, **Then** the disk has both sides in the tree, each with its
    computers, drives, and runs.
11. **Given** a disk, **Then** the user can rename it, and can delete it. Its
    runs stay under their drives.
12. **Given** a disk chosen by name that had unreadable sectors, **When** it
    later passes format and verify, **Then** the health report has the line of
    User Story 13's scenario 11.
13. **Given** a disk that read with no errors, **When** the user chooses Read in
    another drive, **Then** the second read runs and both pictures are compared.
    The page doesn't suggest it.

---

### User Story 15 - Find the drive test and learn how it works (Priority: P2)

The drive test opens only from right-click menus, so a user who never
right-clicks a connection never finds it. Its window has many pages and no
introduction, and the method of each test isn't written anywhere.

Casso Explorer's tree has a Drive Test node under CassoLink. Its page takes the
place of the file list. The page has a description of the drive test, buttons
that open the window, start a tour of it, and open its help page, and a list of
the drives that have results with the health of each. The tour is a walkthrough
in the drive test window. The help page has a section for each test, and each
test's page has a link to its section.

**Why this priority**: The tests are of no use to a user who can't find them or
doesn't trust a result they can't account for.

**Independent Test**: Start Casso Explorer with nothing connected, select Drive
Test under CassoLink, take the tour from its page, and open the help page's
section on the alignment test from a saved alignment run.

**Acceptance Scenarios**:

1. **Given** Casso Explorer with or without a connection, **Then** the tree has
   Drive Test under CassoLink, after the connections.
2. **Given** the node is selected, **Then** its page is displayed in place of
   the file list, with the description, the three buttons, and the drive list.
3. **Given** a drive in the page's list, **When** the user chooses it, **Then**
   the drive test window opens with that drive selected.
4. **Given** no drive has a result, **Then** one line in the list's place states
   that a drive is listed after its first test.
5. **Given** a run is saved while the page is displayed, **Then** the list has
   the drive's new health and date.
6. **Given** the drive test window opens for the first time, and walkthroughs
   open automatically, **Then** the tour opens, and it has Show later.
7. **Given** the tour, **Then** it runs on an example computer with example
   results, and the example is gone from the tree when the tour closes.
8. **Given** a test's page or a saved run's page, **When** the user chooses How
   this test works, **Then** the help window opens at that test's section.
9. **Given** the keyboard alone, **Then** every button and every drive on the
   node's page, and every button of the tour, can be reached and chosen.

---

### Edge Cases

- The drive has no disk, the door is open, or the disk is upside down.
- The drive does not spin, or spins far outside the 250 to 350 RPM range.
- The user selects a slot that has no Disk II controller.
- The CassoLink connection drops during a test.
- The Apple is reset or powered off during a destructive test.
- The disk is write-protected when a destructive test starts.
- Two copies of Casso connect to the same Apple.
- The user swaps the disk between the disk check and the first write. The
  drive can't detect a swap, with the motor on or off, so the disk in the drive
  when the user confirms is the one erased.
- A disk has data on one track only, or only in the 13-sector format.
- A copy of a blocked disk, or a blocked disk with files added or deleted.
- Two computers of the same model connect at the same time.
- A drive is moved to another computer while a run on it is in progress.
- A scratch disk's hidden ID is erased by another program.
- The suite's disk fails during the stepper test, before format and verify.
- The user chooses the wrong disk for a run, or the same name for two disks.
- A disk's files change between two reads, so the suggestion has no match.
- A disk with a name is formatted by another program, which erases its ID.

## Requirements *(mandatory)*

### Functional Requirements

**Connection and drives**

- **FR-001**: The drive test MUST run over an existing CassoLink connection. Its
  Apple-side program MUST download into memory over that connection and run
  without a disk, so that any drive can be tested, including the one CassoLink
  booted from.
- **FR-002**: The drive test MUST support a Disk II or Apple 5.25 Drive on a Disk
  II controller in any slot, the //c's internal drive, a 5.25-inch drive on the
  //c's external disk port, and a 5.25-inch drive on a IIgs. It MUST test one
  drive at a time.
- **FR-010**: During a measurement, the drive test MUST pause other CassoLink traffic,
  and MUST restore it when the measurement ends, fails, or is canceled.
- **FR-011**: When any test ends, fails, or is canceled, the drive motor MUST turn
  off, and the Apple MUST return to CassoLink's command loop.
- **FR-012**: If the connection drops during a test other than the speed test,
  the Apple MUST finish the test, store its results in memory, and send them
  when CassoLink reconnects. The PC MUST then display them as a completed run.
  If the connection drops during the speed test, the Apple MUST stop the test
  and turn off the motor.
- **FR-013**: The Apple-side program MUST be written for Casso from Apple's documented
  controller behavior, and MUST NOT contain code or data from commercial disk
  utilities. A volume written by "Leave the disk formatted as" MUST NOT contain
  Apple's boot code.
- **FR-015**: Every control in the drive test MUST be reachable and usable from the
  keyboard, including moving a drive, renaming, and every command on a
  right-click menu.
- **FR-017**: The drive tests MUST be the first members of a set of Apple
  diagnostics. A later test, such as a memory test, MUST be able to join the set
  and use the same download, results, and save paths without changes to the
  drive tests.
- **FR-018**: Each test's Apple-side code MUST run its measurement without the PC
  and produce its results in memory. Sending the results over CassoLink MUST be a
  separate step, so that a later offline disk can run the same code and display
  the results on the Apple's screen.

**Window, computers, and drives**

- **FR-016**: The drive test MUST open in one window, from "Drive test..." on the
  right-click menu of a connection or of a drive, in the tree and in the list.
  Opened from a drive, the window MUST select that drive. "Drive test..." MUST
  be on a connection's menu whether or not the connection is live, and on the
  CassoLink root's menu, so the window opens with nothing connected.
  The Drive Test node's page (FR-077) MUST open it too.
- **FR-019**: The window MUST have a tree of computers, the drives on each, and
  the saved runs of each drive by date, plus a "Not attached" group of drives
  that are on no computer. Every computer in the catalog MUST be in the tree,
  connected or not, and its reports MUST open and its drives MUST move as a
  connected computer's do. A drive's read tests, recovery scans, and surface
  tests MUST be in a "Disk tests" group below its other runs, because they test
  the disk and not the drive. A test that runs MUST have a row at the top of its
  drive's runs, and one under its disk when the test was started for a disk. The
  row MUST open the test's page again. While a test's page is open, the tree MUST
  have the test's row selected, and the saved run's row after the test ends.
- **FR-020**: A computer MUST have a label the user can edit, and its detected
  model. A connection MUST be matched to the computer that last connected with
  that model, and the computer's page MUST offer a choice of another known
  computer of that model or a new one.
- **FR-021**: A drive MUST have a label the user can edit, a kind, and a
  position: built in, external, or a slot and drive number. A built-in drive
  MUST be created with its computer and MUST NOT move.
- **FR-022**: On connection, each position MUST get the drive it had the last
  time that computer connected, with no prompt. A detected drive at a position
  with no drive from last time MUST get a new drive labeled by its position.
- **FR-023**: The computer's page MUST list each position with a dropdown of the
  user's drives that fit it, each with its current place, and "New drive...".
  Picking a drive MUST move it there with its runs.
- **FR-024**: A drive MUST also move by drag and drop in the tree and by a
  "Move to..." command. A drive MUST be deletable, with a confirmation, since
  its runs are deleted with it.
- **FR-024a**: An attached drive's menu MUST have "Replace with...", with the
  entries of its position's dropdown except the drive itself. An external or
  slot drive MUST be deletable while its computer is connected, unless a test
  is running on it. Its position is empty afterward, and the dropdown there
  MUST have no drive selected.
- **FR-025**: The drive's page MUST display the date of the last test, the
  latest health of each check as green, yellow, red, or untested, whether the
  drive is verified, and commands for the full suite and for each test. The
  commands MUST be in two groups, the tests of the drive and the tests of the
  disk in it, with the tests that erase the disk apart from the ones that only
  read it.
- **FR-025a**: The tile of each check MUST have the health and date of its
  newest result, and the speed's MUST also have the reading. For a warning or a
  failure, the tile MUST have the reason with the limit that was passed, what to
  do next, and a Retest button. When some of the last 5 results were good and
  some weren't, the tile MUST have how many weren't. A tip MUST have every
  finding.
- **FR-025b**: Retest MUST first display a prompt with the disk that the check
  needs and whether the test erases it, with Start and Cancel. Start MUST open
  the test's page and run the test. Retest MUST be disabled while the drive
  can't be tested.
- **FR-025c**: A tile MUST open the history of its check, by mouse or keyboard:
  every run of the test on the drive, newest first, with its result, date,
  reason, and disk. The run that the health is from, and each run that isn't
  counted because the disk was at fault, MUST be marked. A run MUST open its
  results.
- **FR-026**: The tree MUST dim a computer that is not connected and a drive
  that is not detected, and both MUST remain browsable.
- **FR-027**: A 3.5-inch drive MUST be listed with its kind and no tests.
- **FR-014**: Every run MUST be saved when it ends, fails, or is canceled, with
  the date, the computer, the drive, the disk's ID when it has one, and the
  results. A run MUST stay with the drive it was taken on: it moves when
  the drive moves.
- **FR-014a**: A run filed under the wrong drive MUST be movable to another
  drive, by dragging it onto that drive or a run under it, and with "Move
  to..." in its menu. When its drive has later runs, the menu MUST also have
  "Move this and later runs to...". The other drive MUST have the same tests,
  and a run MUST NOT move between a built-in drive and another drive, or
  between an emulator and a real Apple.
- **FR-028**: Export report MUST write a health report for one drive from the
  latest result of each check, as one self-contained HTML file. The title
  is "Drive summary report", or "Drive test report" for a report of one run. The
  suggested file name is "{machine} - {drive} - Summary Report {date}", or
  "{machine} - {drive} - Test Report {date} {time}" for one run, which has the
  run's machine, date, and time. In a file name, "//" is "II" and "///" is "III".

**Speed**

- **FR-003**: The speed test MUST report spindle speed to within ±0.5 RPM at least
  once a second, and MUST display the last 60 seconds of readings.
- **FR-003a**: The speed test MUST run until the user stops it. It has a result
  once its readings cover 10 seconds: the average of the last 10 seconds. A test
  stopped after that MUST count toward the drive's health and MUST be labeled
  complete. A test stopped earlier, or that lost its connection, MUST NOT count.
  The page MUST count down to the result, and the button that ends the test MUST
  be Cancel until then and Stop after it.
- **FR-003b**: The lowest and highest speeds of the whole speed test MUST be
  displayed, marked on the readings chart, and saved with the run, however long
  it was, and MUST be in the health report.
- **FR-029**: The gauge MUST be green from 298.5 to 301.5 RPM, yellow from 297.3 to
  302.8 RPM outside that, and red beyond. Yellow is the acceptable range of
  Apple's Disk ][ Technical Procedures, 26 either side of center on the D-Speed
  scale, where one unit measured 0.106 RPM in the emulator. The gauge MUST mark
  299.5 to 300.5 RPM, 300 RPM within FR-003's accuracy, as the target. The
  readings chart and the health report's chart MUST have the same bands, and the
  speed's number MUST be in the color of its band. On the gauge and the readings
  chart, the band with the latest reading, or a saved run's average, MUST be
  brighter than the others, and MUST glow. The color of a cell in a test's grid
  or map MUST fade when it changes, unless Windows animations are off.
  The drive's speed health MUST use the same bands.

**Disk check**

- **FR-030**: Every test that writes MUST first read all 35 tracks of the disk
  and MUST write nothing when the disk is write-protected.
- **FR-031**: A writing test MUST stop, with no way to continue, on the
  CassoLink disk, the DOS 3.3 System Master, and the ProDOS User's Disk. The
  DOS 3.3 System Master MUST be recognized by its catalog, and the ProDOS
  User's Disk by its volume name and its files, so that copies are blocked too.
- **FR-032**: For any other disk with a readable address field on any track, in
  the 16-sector or 13-sector format, a writing test MUST require confirmation,
  with Cancel as the default. The confirmation MUST state the format and the
  volume name for DOS 3.3, DOS 3.2, ProDOS, Pascal, and CP/M disks. A disk with
  no readable address field MUST have a confirmation too, with Cancel as the
  default and this text: "Casso Explorer can't read this disk. It may be
  unformatted or copy-protected. Erase it and run the test?" A run, including a full suite,
  MUST have at most one confirmation of its disk, except when a later pass finds
  a disk with a recognized format. A disk with a disk ID (FR-037) and no files
  doesn't need confirmation, since a format and verify wrote it and nothing was
  saved on it afterward.
- **FR-033**: The drive's motor MUST be off while a confirmation is open,
  and up to speed before the first write.

**Format and verify**

- **FR-004**: Format and verify MUST NOT start without the disk check of FR-030
  to FR-033.
- **FR-005**: Format and verify MUST cover tracks 0 to 34 and all 16 sectors per
  track, and MUST record each failure as an unreadable address field, a bad data
  checksum, a data mismatch, or a missing sector.
- **FR-006**: Format and verify MUST support repeated passes and MUST total failures
  across passes.
- **FR-006a**: Format and verify MUST offer these patterns: track identity, which
  mixes the track, sector, and pass into the data; dense, where most disk bytes
  written are `$FF`; sparse, where most disk bytes written have the most zero
  bits that encoding allows; alternating, which switches between dense and
  sparse within a sector; and random, seeded by the track, sector, and pass.
  Dense, sparse, and alternating MUST be chosen by the disk bytes after
  6-and-2 encoding.
- **FR-006b**: Format and verify MUST offer a neighbor-track check. With it on,
  each track is read again after the tracks on both sides are written, and a
  sector that fails only then is reported as neighbor damage.
- **FR-034**: After the first format, each pass MUST rewrite only the data
  fields, so that a sector is at one place on the disk across passes. Halfway
  through the run, each track MUST be formatted again starting half a sector
  after the old sector 0.
- **FR-035**: The grid MUST mark the track being written and the track being
  read with Full Send's writing and reading colors.
- **FR-036**: "Leave the disk formatted as" MUST offer ProDOS and DOS 3.3 and a
  volume name, BLANK by default for ProDOS. It MUST add one pass after the
  patterns that writes the empty volume and verifies every sector of it. The
  disk MUST be reported as ready only when that pass has no failure.
- **FR-037**: Format MUST write a disk ID where neither DOS 3.3 nor ProDOS
  stores data, and every test MUST read it when the disk has one.
- **FR-038**: A writing test MUST warn of oxide shedding when read failures on
  tracks that passed earlier grow from pass to pass.

**Stepper test**

- **FR-007**: The stepper test MUST write all 35 whole tracks and read each at
  its position and a quarter step to each side.
- **FR-008**: The stepper test MUST then, at each quarter-step position from 0
  to 34.75, erase the positions half a track to each side, write at the
  position, read there and a quarter step to each side, and read again after
  arriving from the other direction.
- **FR-039**: Every sector the stepper test writes MUST have its quarter-step
  position in its address field. A read that returns another position MUST be
  reported as a missed step, a one-sided failure as a short or long step, and
  a difference between directions as backlash.
- **FR-040**: The stepper test MUST read track 0 at its start and end and
  report a difference.

**Full suite**

- **FR-041**: The full suite MUST run the disk check, a 10-second speed
  measurement on a freshly formatted track 0, the stepper test, and format and
  verify with every pattern, 2 passes each by default, with the neighbor-track
  check on. The passes count MUST be a setting.
- **FR-042**: The suite MUST stop after the speed measurement when the speed is
  in the red band.
- **FR-042a**: The times of the suite and its steps MUST NOT include the time a
  question to the user is open.
- **FR-043**: When the suite ends, the full results page MUST be displayed,
  with a section for each test.
- **FR-043a**: The quick suite MUST run the disk check, a 10-second speed
  measurement on a freshly formatted track 0, the stepper test on the whole
  tracks only, and format and verify with one pass of Dense and one of Sparse
  on all 35 tracks, without the neighbor-track check. It MUST stop at a red
  speed as the full suite does (FR-042), and MUST have "Leave the disk
  formatted as".
- **FR-043b**: A quick suite's run MUST be labeled "Quick suite" in the tree,
  on its page, and in the health report.

**Alignment and cross-check**

- **FR-044**: The alignment test MUST NOT write. It MUST read a spread of tracks
  at the track, a quarter step to each side, and half a track to each side,
  from both directions, and MUST estimate centering from which of two
  neighboring tracks is read halfway between them.
- **FR-045**: The alignment test MUST report head centering, stepper
  repeatability, and track 0 consistency, each as green, yellow, or red. The
  band of its chart that the centering result is in MUST glow, and the other
  bands MUST be dimmed.
- **FR-046**: The cross-check MUST have each of two drives format a disk and
  the other read it with the reads of the alignment test, and MUST compare
  their speeds.

**Verified drives**

- **FR-047**: A drive MUST be verified when it has passed the full suite and
  either the alignment test or a cross-check. A later failure of any of those,
  a drive fault reported during a disk test, or a failed check on the
  reference disk MUST remove that state. A quick suite that passes MUST NOT
  count as the full suite. One that finds a fault in the drive MUST remove the
  state. The page of a drive that isn't verified, and its health report, MUST
  have the state and date of the full suite and of the alignment test or
  cross-check.
- **FR-048**: The user MUST be able to mark one scratch disk as their reference
  disk.

**Disk diagnosis and disk tests**

- **FR-049**: The result of a writing test with failures MUST include a
  diagnosis: a bad spot on the disk, the drive, a disk that sat off center, or
  undetermined with a request for a second scratch disk.
- **FR-050**: The health report MUST compare a drive's runs across disks by
  disk ID.
- **FR-050a**: The request for a second scratch disk MUST include cleaning the
  head first, and MUST offer a rerun of format and verify alone, without the
  rest of the suite.
- **FR-050b**: The comparison MUST end with a verdict of likely bad after a
  second disk, and of bad only after a confirming run. With a likely verdict,
  the result MUST request the run that confirms it.
- **FR-050c**: The health report MUST have separate verdicts for the drive and
  for each disk, with the runs behind each one. Failures of a disk that is
  likely bad or bad MUST NOT lower the drive's health, and a later pass on
  another disk MUST NOT hide them. When disks that failed in a drive pass in
  another one, the drive's page and report MUST state that the drive is bad and
  how many disks that was, MUST give the repair as the next step, and MUST NOT
  suggest another disk or drive. The next step MUST count a disk that passes
  after the repair.
- **FR-050d**: Each run MUST be saved with the ID of the disk in the drive.
  Formatting a disk that has an ID MUST write the same ID again. When a disk
  has no ID that reads, a prompt MUST let the user choose which disk it is: a
  new disk, with a name the user can change, or any disk already tested. A new
  disk MUST be selected at first, and the prompt MUST NOT suggest another disk.
  There MUST be no prompt when no disk has been tested before. Cancel ends the
  run before anything is written.
- **FR-050e**: The comparison MUST use writing tests only. A speed result and
  an alignment result MUST NOT change the verdict on a disk.
- **FR-051**: The surface test MUST run every pattern over several passes with
  several reads of each write and the half-sector move, and MUST end with a
  verdict of good, bad spots at listed tracks and sectors, or failing across
  the surface. A track with errors in at least two layouts of the sectors has a
  bad spot, and 12 or more of those tracks is failing across the surface. Errors
  that never repeat MUST end with no clear verdict and a request for a format
  and verify on the reference disk.
- **FR-052**: A disk test that writes MUST compare the drive's speed with its last good
  result and check the track number of every address field, and MUST report a
  difference as a drive fault. A test that only reads can't judge the address
  fields, since another drive may have written them.
- **FR-053**: The read-only scan MUST NOT write. It MUST read every sector once
  before any retry, then retry failed sectors, then capture raw revolutions
  only for sectors that fail again, at the track and a quarter step to each
  side, up to a limit of 50 revolutions a track by default.
- **FR-054**: The read-only scan MUST class each sector as good, recovered,
  reconstructed, or unreadable, as in User Story 11, and MUST align captures
  bit by bit, since a weak spot shifts the bytes after it.
- **FR-055**: The read-only scan MUST save a `.dsk` or `.po` image, with zeros
  in unreadable sectors, at any time after the first pass.
- **FR-055a**: A recovery scan's run MUST have the data it recovered, so its
  page can save a disk image later. The result MUST have how many times the
  failed sectors were read again and how many turns of each track were read. It
  MUST state that nothing was written to the disk.
- **FR-055b**: After a disk image is saved from a read test or a recovery scan,
  the page MUST have a link that opens the image's folder with the image
  selected.

**Read test**

- **FR-056**: The read test MUST NOT write, MUST NOT display an erase prompt, and
  MUST have text on its page that it never writes to the disk. It MUST NOT be a
  step of the full suite.
- **FR-057**: The read test MUST read every sector twice, and retry each one that
  fails. It MUST class each sector as good, weak (read after a retry), or
  unreadable. It MUST NOT capture raw tracks, which is the job of the recovery
  scan of User Story 11, and MUST offer that scan when sectors are unreadable.
- **FR-058**: The result MUST have a verdict in plain words: the disk reads
  cleanly, the disk has weak sectors, or the disk doesn't read on listed tracks.
  With errors, it MUST state the pattern they are in: a line toward the hub, a
  single spot, a ring of whole tracks, or scattered. It MUST NOT state that the
  surface is damaged, since a weak recording has the same errors.
- **FR-058a**: With unreadable sectors, the result MUST suggest saving a disk image first,
  and then format and verify, with text that it erases the disk.
- **FR-058b**: When no read of a track finds a standard data field, or an
  address field with a bad checksum, the verdict MUST be that the disk may be
  copy-protected, with a list of those tracks. On a disk with a readable DOS 3.3
  or ProDOS catalog, a track with no address fields is an error instead. If the other tracks have no errors, the result
  MUST NOT suggest a fault of the disk or the drive, a recovery scan, or format
  and verify, and the disk MUST have the gray dot, since its protected tracks
  can't be judged. Errors on the other tracks MUST count as on any disk.
- **FR-059**: For a ProDOS or DOS 3.3 disk, the result MUST list the files with an
  unreadable or weak sector, or state that the errors are in free space. An
  unreadable sector of the catalog or the free-space map MUST be reported as such.
  With no errors, the list MUST be one line with the number of files, which opens
  the list.
- **FR-060**: With errors, the result MUST request a read of the same disk in
  another drive, and MUST compare the two runs by track and sector. The user
  confirms that it is the same disk and the same side, since the test can't
  write an ID on it. The verdict MUST be the disk, the first drive, or
  undetermined.
- **FR-061**: The results page MUST have Save disk image..., with zeros in unreadable
  sectors and a count of them, from the data already read. After a stopped
  test, the message MUST call it a partial image, and MUST count the unread
  sectors apart from the unreadable ones, with both written as zeros.

**Read test graphics**

- **FR-062**: The page MUST have a picture of the disk: a round platter with a
  ring for each track and a cell for each sector, which fills in as sectors are
  read. The head's place MUST be marked, and the sector being retried MUST be
  distinct from the ones that are done. A track with no sector read MUST be a
  plain ring.
- **FR-063**: When the test ends, the picture MUST mark the unreadable areas, with
  an outline around each and a label for its pattern and its tracks. The dashes of
  an outline MUST move around it. With files on the
  disk, the user MUST be able to highlight the sectors of a file.
- **FR-064**: A comparison of two drives MUST have both pictures side by side,
  with the places that failed in both marked.
- **FR-065**: The picture MUST use the same colors as the other tests' maps. The
  flat sector map MUST be available as a second view, with Disk and Grid buttons
  above the picture. Like those maps, neither
  view has marks on its sectors, only color. Each sector MUST be selectable by mouse and by
  keyboard, with its track, sector, class, retries, and file in text.
- **FR-066**: Animation MUST follow the reads the computer reports, and MUST be off
  when Windows has animation effects turned off.

**Disks in the tree**

- **FR-067**: The tree MUST have a Disks group below the computers, with every
  disk in the catalog. The levels under it MUST be disk, side, computer, drive,
  and run. A disk's side MUST be in the tree when only one side was tested. The
  tree MUST start with only the computers, their drives, and the list of disks in
  view. A disk that is opened MUST be open down to its drives. Each run MUST
  also be listed under its drive. A run is saved once. The disks MUST be in order
  of their latest test, or by name when the user chooses that on the group's
  menu, and the choice MUST be saved. The user MUST be able to select several
  runs with Ctrl+click, Shift+click, or Shift with the arrow keys, and drag them
  to a disk, to a side, or to a drive that every one of them fits. The menu for
  several runs MUST have "Choose disk...", "Move to...", and "Delete".
- **FR-068**: A disk in the catalog MUST have up to two sides. Each side MUST have
  a label, since each side of a floppy has one, and an ID. A disk's row MUST have
  both labels when they aren't the same. A disk chosen by name has nothing on it to recognize, so its
  ID is made when it is added to the list, and a format writes it on the disk. A
  disk's menu MUST have "Swap sides", or "Change to side B" when only one side was
  tested.
- **FR-069**: When a read test ends on a disk with no ID, the results page MUST
  have the choice of the disk at its top, above the picture. With a match
  (FR-070), it MUST be the question "Is this disk "name"?" with Yes and No, and
  the reasons for the match under it. After No, or with no match, it MUST be a
  drop-down list with "New disk" and every disk by name, a field for a new
  disk's name, and a choice of side. The same choice MUST be on the page of a
  saved run, with a disk or without one, and on a saved run's context menu. When a disk has an ID on it, another disk chosen for
  one of its runs applies to all of them, with a prompt first when the run is
  dragged. Choosing the other side of the same disk applies only to that run.
- **FR-070**: A read test's run MUST be saved with a short checksum of each
  sector that read without a retry, and with the disk's volume name. The page MUST
  have the question of FR-069 when at least 75 percent of the sectors match its latest read and
  both reads have the same volume name, or at least 97 percent when either read has no
  volume name. The
  sectors compared are those outside the boot area that both reads returned
  and that have data in either one. It MUST NOT have the question for a disk with another volume
  name, from fewer than 64 sectors, or when fewer than half of the disk's
  sectors read cleanly in both reads. A run MUST NOT be added to a disk from a match
  alone.
- **FR-071**: A disk's page MUST have its name, one verdict over all its read
  tests directly under the name, its sides, the latest read test picture from
  each drive, its writing tests' results, and a button that reads this disk
  again, with a choice of drive when more than one is connected. The page of one
  drive under a disk MUST NOT have that button. When a read test that was started
  from a disk's page finds other data than that disk's latest read, a prompt MUST
  request whether it is the same disk before the run is saved. When the disk in
  the drive has another disk's ID, the run MUST be saved under that disk, with a
  message.
- **FR-072**: Format and verify on a disk chosen by name MUST write the ID of that
  disk's side. An ID already on the disk MUST be added to the side when the user
  chooses the disk for one of its runs. The prompt of FR-050d MUST include a
  disk with a name and no ID.
- **FR-073**: The user MUST be able to rename each side of a disk, and to delete a
  disk. Deleting
  a disk MUST NOT delete its runs.
- **FR-074**: The health report's comparisons by disk ID (FR-050, FR-050c) and
  its line about a later format MUST treat the runs of one side of a disk as
  the same disk, with or without an ID.
- **FR-075**: After a clean read, the read test page MUST have Read in another
  drive as an ordinary button, and MUST NOT suggest it. A disk that every drive
  reads with no errors has the verdict that all of them read it cleanly.

**Finding and learning the drive test**

- **FR-076**: Casso Explorer's tree MUST have a Drive Test node under
  CassoLink, after the connections, whether or not anything is connected. Its
  right-click menu MUST have Open Casso Drive Test.
- **FR-077**: The node's page MUST take the place of the file list. It MUST
  have a description of what the drive test is for and what it needs, a picture,
  and three buttons: one that opens the window, one that opens the window and
  starts the tour, and one that opens the help page (FR-081).
- **FR-078**: The page MUST list every drive in the catalog that has a result,
  under its computer, with the drive's health, its kind, and the date of its
  last test. Choosing a drive MUST open the window with that drive selected.
  The list MUST change when a run is saved. With no results, one line MUST take
  the list's place.
- **FR-079**: The drive test window MUST have a walkthrough with a step for
  each of: what the drive test is for, the tree, a drive's page, the tests that
  erase the disk and the tests that only read it, the two suites, a test while
  it runs, disks, saved runs, and where the help page is. It MUST open the first
  time the window opens when walkthroughs open automatically, and MUST have Show
  later. A Tour button in the window and Help > Walkthroughs in Casso Explorer
  MUST start it. The CassoLink walkthrough MUST have a step on the Drive Test
  node.
- **FR-080**: The tour MUST run on an example computer with example results, so
  that every step has a page to point at. The example MUST NOT be saved, and
  MUST be removed from the tree when the tour closes.
- **FR-081**: The help window MUST have a Drive Test page with a section for
  each test and each suite. A section MUST have what the test checks, what it
  does to the disk, what the result means, and what to do when the test fails.
  A limit in the text MUST be the value the test uses. Each test's page and each
  saved run's page MUST have a How this test works link that opens the help
  window at that test's section.

**Find the cause**

- **FR-082**: After a read/write test or a read test with failures, Find the
  cause MUST open a checklist that ends with a verdict of good, likely bad, or
  bad. It MUST be available on the saved run's page, the drive's page, the
  disk's page, and the page of the single test that just ended.
- **FR-083**: The checklist MUST be for the drive when it is opened from a row
  under a drive, and for the disk when it is opened from a row under Disks. The
  drive's checklist tests another disk in the drive first. The disk's checklist
  tests the disk in another drive first. The verdict of one MUST have a button
  that opens the other when the other is the suspect. A disk's page MUST have the
  checklist's verdict when the disk has no read test, and MUST have the button
  only when the page has a problem with a cause that isn't known. The verdict MUST
  be in a card with its status dot, as on a drive's page.
- **FR-084**: Each step MUST have a result from the saved runs, or a Start button
  that prompts for the disk and the drive, and then runs only the read/write
  test with two passes of every pattern. When that run ends, the checklist MUST
  be on screen again with the step checked off. The steps MUST be found from the
  saved runs only, so a checklist can be closed and opened again at any time.
- **FR-085**: The checklist of a read test's run MUST use read tests only, for its
  evidence and for its steps, and MUST NOT start a test that writes. When a step's
  read test ends, the checklist MUST be on screen again, except when the user has
  to choose the disk first.
- **FR-086**: With no other drive connected, the drive's checklist MUST end with
  likely bad at most, and the disk's MUST use another disk in the same drive.
- **FR-087**: A bad drive's checklist MUST have the steps of its repair: clean the
  head, then a test on each of two disks.
- **FR-088**: A disk that fails in two drives in the same places is bad. In
  different places it is likely bad, and bad once another disk passes in one of
  those drives. A drive that is bad doesn't count as one of the two.

**Raw capture**

- **FR-009**: Raw track capture MUST cover at least one full revolution and MUST be
  saved in a form that Casso's disk tools can open. It MUST read the track three
  times. The result MUST have how many of the reads match, how many standard
  sectors have errors, and the time it took.

### Key Entities

- **Computer**: a label, a model, and the connection it was last seen on.
- **Drive**: a label, a kind, whether it is built in, the computer and position
  it is on or "Not attached", its verified state, and its runs.
- **Position**: built in, external, or a slot and drive number, with the kind
  of controller.
- **Disk**: an ID, an optional label, and whether it is the reference disk.
- **Run**: one test or one suite, with its date, computer, drive, disk, status,
  and results.
- **Speed reading**: a time and an RPM value.
- **Sector result**: a track, a sector, a pass number, the pattern, which half
  of the run it is from, and a pass or one kind of failure.
- **Step result**: a quarter-step position, the address read at it and to each
  side from each direction, and a finding.
- **Alignment result**: for each test track, the reads at each offset from
  each direction, and the three findings.
- **Disk check result**: write protection, whether any track has readable
  data, the format, the volume name, and whether the disk is blocked.
- **Read test result**: each sector's class and retries, the verdict, the
  pattern of the errors and their tracks, the affected files, and the run it was compared with.
- **Recovered sector**: a track, a sector, its class, and its data.
- **Track capture**: a quarter-track position, the raw nibble stream, and the time
  of one revolution.
- **Health report**: for one drive, the latest result of each check and the
  comparison across disks.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On a drive whose speed has been measured by another tool, the speed
  test result is within 0.5 RPM of that measurement.
- **SC-002**: A user can bring a drive's speed into the 299.5 to 300.5 RPM range with the
  speed test alone, in under 5 minutes. Checked in the emulator.
- **SC-003**: A full single-pass format and verify of 35 tracks finishes in under 3
  minutes.
- **SC-004**: The full suite with default settings finishes in under 35 minutes
  (20 until 2026-12-26; a clean emulated drive takes 30.0).
- **SC-005**: Against a disk image with injected faults in the emulator, format and
  verify reports every injected fault at its track and sector, with the right kind
  of failure, and doesn't report faults that were not injected.
- **SC-006**: After any test ends, fails, or is canceled, other CassoLink tasks work
  without reconnecting.
- **SC-007**: In the emulator, a writing test started on each blocked disk and on
  a disk in each recognized format writes nothing before the user confirms.
- **SC-008**: On the owner's //c, a healthy drive has no stepper findings in 5
  runs out of 5.
- **SC-009**: In the emulator, the alignment test reports the direction of an
  injected head offset of a quarter track, and reports a centered drive as
  centered.
- **SC-010**: In the emulator, a disk image with one injected bad spot gets the
  diagnosis "bad spot on the disk", and a drive with an injected intermittent
  fault gets "the drive".
- **SC-011**: After Casso Explorer restarts, every computer, drive, label, and
  run is in the tree as it was.
- **SC-012**: A user can move a drive to another computer in one action, by
  mouse and by keyboard.

- **SC-013**: In the emulator, the read test never writes to a disk, and it
  finds every injected unreadable sector and no others.
- **SC-014**: On the owner's //c, a clean disk is checked in under 2 minutes, and a
  user can state from the results page alone whether the disk is good.
- **SC-015**: Side B of the owner's old CassoLink disk, which had 13 unreadable
  sectors on tracks 28 to 34 on 2026-12-24, gets the verdict that those tracks
  don't read. Side B MUST NOT be erased before this is checked.
- **SC-016**: The owner's old CassoLink disk is one disk in the tree, with side
  A's format and verify and side B's read tests from both drives under it.
- **SC-017**: The quick suite finishes in under 5 minutes on a clean drive (4.0
  on an emulated one). Checked on the owner's //c on 2026-12-27: 4:06, with
  every step passed.

## Assumptions

- The angle between one track and the next, and the spacing of the sectors, are
  not in the sector reads, so the Apple times both (research.md R24). A saved
  run without them has its rings aligned by sector number, evenly spaced.
- The user already has a working CassoLink connection, set up by the Getting
  started with CassoLink wizard.
- Only 5.25-inch drives that the Apple steps and reads directly are tested.
  The Apple ///'s built-in drive needs CassoLink's SOS build to load modules
  first. The Apple 3.5 Drive has speed zones, two sides, and a different encoding.
  The UniDisk 3.5 has a controller inside the drive, so only a block-level check applies.
  Each is a later module, added through FR-017.
- Head alignment is checked by comparing positions on a trusted disk. Absolute
  alignment against an analog alignment disk with an oscilloscope is out of scope.
- The stepper's finest position is a quarter step, so the centering estimate
  separates "fine", "needs a look", and "clearly off", and is no finer.
- The pass thresholds of the stepper and alignment tests are set from runs on
  the owner's //c. The emulator's drive doesn't model a head that reads two
  neighboring positions at once, so it tests the logic and not the thresholds.
- The Apple reads through the controller's data latch, which delivers whole
  bytes. Recovery combines many reads of marginal bits. It can't restore a
  place with no signal, and it is not a flux-level tool.
- The read-only scan recovers disks in the standard 16-sector format.
  Copy-protected disks are out of scope.
- Memory tests, other system tests, and a bootable offline test disk are out of
  scope. Each one is planned as a separate spec, built on FR-017 and FR-018.
- The emulator's Disk II and IWM emulation is used for automated testing of every
  test, with faults injected into its drive: a speed offset, a head offset, a
  short step, backlash, and bad spots. A real drive is used for final
  validation on the owner's //c.
