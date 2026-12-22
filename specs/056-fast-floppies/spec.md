# Feature Specification: Fast Floppies

**Feature Branch**: `056-fast-floppies`
**Created**: 2026-12-08
**Status**: Draft
**Input**: User description: "A fast floppy mode: the Disk II and the other floppy drives finish reads and writes in a fraction of wall-clock time. On by default, with a switch to run at real speed. Hard drives already have a real-timing switch that is off by default; floppies get the equivalent."

## Background

Today every floppy runs at the speed the CPU runs. Casso has three speed
modes (Authentic, Double, Maximum), and the user picks one for the whole
machine. Booting a DOS 3.3 disk or loading a large program at Authentic speed
takes as long as it did on a real Apple II.

This feature follows two precedents:

- **Fast tape loading** (spec 037) runs the whole machine at Maximum while a
  tape is moving and the guest has touched the cassette port within the last
  tenth of a second, then returns to the user's speed. The user's choice is
  never overwritten. Its toggle is on the Disk page of Settings. Audio during
  a fast load consists of slices of the tape at true pitch.
- **Hard drive real timing** (ProFile, HD 20SC, Sider) is a per-port switch,
  off by default. With it off, a hard drive skips its spin-up and seek delays.

A floppy differs from a hard drive in one important way: the guest reads the
disk bit by bit, in step with CPU cycles. A Disk II has no delay that can be
skipped without changing the bits the guest reads. So fast floppies run the whole
machine faster while a drive is busy, the way fast tape does, rather than
removing delays inside the drive.

## Clarifications

### Session 2026-12-09

- Q: Drop to normal speed when a program reads the disk during music or animation? → A: No. Opt-out only.
- Q: Where is a disk's real-speed mark stored? → A: In the user's prefs, keyed by content hash.
- Q: Does the status bar indicate a fast load? → A: Yes. The speed readout reads Max beside a floppy icon, or a cassette icon for fast tape.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Disks load quickly by default (Priority: P1)

A user boots a DOS 3.3 or ProDOS disk, or loads a program from a floppy. The
drive finishes in a fraction of the time it takes at Authentic speed. When the
drive stops, the machine returns to the speed the user picked, so the program
runs at its proper speed.

**Why this priority**: This is the feature. Waiting for floppies at 1 MHz is
the most common wait in the emulator.

**Independent Test**: At Authentic speed with the switch on, boot a stock
DOS 3.3 disk and time it from power-on to the prompt. Repeat with the switch
off. Then run a timing-sensitive program loaded from that disk and confirm it
runs at Authentic speed.

**Acceptance Scenarios**:

1. **Given** a new install at Authentic speed, **When** the user boots a
   floppy, **Then** the prompt appears in at most a quarter of the
   time it takes with the switch off.
2. **Given** a fast load in progress, **When** the drive stops, **Then** the
   machine returns to the user's chosen speed within a short, fixed window of
   emulated time.
3. **Given** the user picked Double or Maximum, **When** a drive is in use,
   **Then** the machine doesn't run slower than the user's choice.
4. **Given** a fast load, **When** the user looks at the toolbar speed drop-down,
   **Then** it indicates the user's choice, not Maximum.
5. **Given** a fast load, **When** the user looks at the status bar,
   **Then** its speed readout reads Max beside a floppy icon.

---

### User Story 2 - Real speed on request (Priority: P1)

A user who wants period-accurate loading, or who runs a program that breaks
when sped up, turns fast floppies off. Disks then load at the user's chosen
speed, as they do today.

**Why this priority**: The switch is the safety valve for every risk below.

**Independent Test**: Turn the switch off, boot a disk, and confirm the boot
time matches Authentic speed.

**Acceptance Scenarios**:

1. **Given** the switch is off, **When** a floppy is read or written, **Then**
   the machine runs at the user's chosen speed throughout.
2. **Given** the user changes the switch, **When** Casso restarts, **Then**
   the choice is restored.

---

### User Story 3 - Programs that keep the drive running (Priority: P2)

In some programs the motor stays on during music, a title animation,
or a menu, and a few read the disk continuously during music or animation.
Speeding the whole machine during those stretches would speed up the music
too fast or race the animation.

**Why this priority**: Without it, the default setting breaks the first
impression of a class of games.

**Independent Test**: Run a program whose motor stays on during its title
music and confirm the music is at its proper tempo.

**Acceptance Scenarios**:

1. **Given** the motor is on but the guest is not reading or writing the
   disk, **When** time passes, **Then** the machine runs at the user's speed.
2. **Given** the guest reads the disk while also driving the speaker or
   showing animation, **When** time passes, **Then** the machine stays at
   Maximum. No speaker or video detection is attempted; the per-disk opt-out
   (Story 4) is the remedy.
3. **Given** the motor is on during the 1-second spindown after an access,
   **When** no further access follows, **Then** the spindown does not count
   as drive use.

---

### User Story 4 - Opt-out for one disk or one machine (Priority: P2)

A user finds one game that misbehaves when sped up. They turn fast floppies
off for that disk only, or for one machine configuration, and leave it on
everywhere else.

**Why this priority**: A global switch forces a user to choose between the
one game and every other disk.

**Independent Test**: Mark one disk image as real speed, boot it, and confirm
it loads at the user's speed. Boot another disk and confirm it loads fast.

**Acceptance Scenarios**:

1. **Given** a disk marked real speed, **When** it is in any drive in use,
   **Then** the machine does not speed up for accesses to that drive.
2. **Given** a machine configuration with fast floppies turned off, **When**
   that machine runs, **Then** no floppy speeds it up.
3. **Given** a per-disk mark, **When** the image moves to another folder or
   is opened in another machine configuration, **Then** the mark applies,
   because it is stored in the user's prefs and matched by the image's
   content hash. The image file is never modified.

---

### User Story 5 - Drive sounds while fast (Priority: P3)

A user with drive sounds on hears the drive while it loads fast. The sound
is recognizable as the drive and does not chirp at a raised pitch.

**Independent Test**: Boot a disk with drive sounds on and the switch on, and
listen.

**Acceptance Scenarios**:

1. **Given** a fast load, **When** the drive steps and spins, **Then** the
   sounds are at their true pitch, as slices that fit in real time, the same as
   during a fast tape load.
2. **Given** a fast load, **When** the head steps many tracks in a short
   wall-clock time, **Then** the step clicks are thinned so the result is not
   a continuous buzz.

### Edge Cases

- **Copy protection that depends on bit timing.** The machine speeds up as a
  whole, so the drive and CPU stay in step in emulated cycles, and a WOZ
  image's bit timing is preserved. Protection that measures elapsed wall-clock
  time (none known on the Apple II) or that reads the keyboard or VBL as a
  clock during a load may fail; the per-disk opt-out covers it.
- **Writes**: formatting or copying a disk is sped up the same as reading.
  The image is saved by the existing motor-off flush.
- **Two drives at once** (a copy program): either drive in use counts.
- **3.5-inch drives** on the IIGS-style IWM card, the //c Plus port and the
  UniDisk 3.5 count as floppies. SmartPort hard drives do not; they follow
  the hard-drive real-timing switch.
- **Fast tape and fast floppy together**: either one in use selects Maximum.
- **Debugger**: stepping or a breakpoint during a fast load works the same as at any
  other speed.
- **Paused machine**: no speed change while paused.
- **Mockingboard or other timed cards** during a load run fast with the CPU,
  which matches fast tape.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The machine MUST run at Maximum speed while a floppy drive is
  in use and fast floppies apply to it, and at the user's chosen speed
  otherwise.
- **FR-002**: A drive counts as in use while the guest has accessed it, with a
  disk in the drive and the motor on, within a short window of emulated time
  (on the order of a tenth of a second): a data read or write, a head step, a
  command or a status read. A motor that is on with no accesses MUST NOT
  count.
- **FR-003**: The user's chosen speed MUST NOT be overwritten, and the toolbar
  speed drop-down MUST display it during a fast load.
- **FR-004**: Fast floppies MUST be on by default.
- **FR-005**: A global switch MUST turn fast floppies off. It lives on the
  Disk page of Settings, beside the fast tape loading toggle, and is saved in
  the user's prefs.
- **FR-006**: A machine configuration MUST be able to turn fast floppies off
  for that machine.
- **FR-007**: The user MUST be able to mark one disk image as real speed, from
  the drive's context menu. The mark is stored in the user's prefs, keyed by
  the image's content hash, and the image file is never modified.
- **FR-008**: The drive and CPU MUST stay in step in emulated cycles, so the
  bits a guest reads are the same at either setting.
- **FR-009**: Drive sounds during a fast load MUST be at true pitch, as
  slices that fit in real time.
- **FR-010**: The feature MUST apply to the Disk II and to 3.5-inch floppy
  drives, and MUST NOT apply to hard drives. On an IWM (the //c family and
  the 3.5-inch cards), an access counts only while the selected device is a
  5.25-inch or 3.5-inch floppy drive, not a SmartPort hard drive.
- **FR-011**: Fast floppies and fast tape loading MUST combine: either one in
  use selects Maximum.
- **FR-012**: While a fast load runs, the status bar speed readout MUST read
  Max beside a floppy icon. A fast tape load MUST get the same treatment
  with a cassette icon. When the override ends, the readout returns to the
  user's chosen speed.
- **FR-013**: No speaker or video detection: once the guest is reading or
  writing a floppy, the machine stays at Maximum regardless of music or
  animation. The per-disk and per-machine opt-outs are the remedy.

### Key Entities

- **Fast floppy preference**: global, on by default.
- **Machine opt-out**: a per-machine-configuration flag.
- **Disk opt-out**: a per-image mark.
- **Drive activity window**: the recent-access test for "in use".

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: At Authentic speed, a stock DOS 3.3 boot gets to the prompt in
  at most a quarter of the wall-clock time it takes with the switch off.
- **SC-002**: Within a tenth of a second of emulated time after the last
  access, the machine runs at the user's chosen speed.
- **SC-003**: A WOZ test disk with bit-timing protection boots the same with
  the switch on and off.
- **SC-004**: In a program whose motor stays on during title music, the music runs at
  its proper tempo with the switch on.
- **SC-005**: Every byte written to an image during a fast copy matches the
  same copy made with the switch off.

## Assumptions

- The speed-up is a whole-machine Maximum, the same mechanism fast tape
  loading uses, not a change inside the drive emulation.
- Hard-drive timing is handled by spec 054 and is out of scope here.
