# Feature Specification: Sider hard drive

**Feature Branch**: `054-sider-hard-drive`

**Created**: 2026-12-06

**Status**: Draft

**Input**: User description: "Implement Sider emulation in Casso, including a 3D model, and full Sider support in CassoLink and Casso Explorer."

## Overview

The First Class Peripherals Sider was the low-cost hard disk for the Apple II:
an external drive cabled to a card in slot 7. SiderWare divides one drive among
DOS 3.3, CP/M, ProDOS and Apple Pascal, so a single Sider has dozens of
volumes in four file systems. No tool on a PC reads such a drive today. Its
partition table was undocumented until it was decoded for this spec
(`docs/file-formats/sider-layout.md`).

This spec covers the Multi-OS Sider: the 10 MB Sider, the 20 MB Sider ][ and
the 20 MB Sider D2. It has three parts, and the partition table code is common
to all of them:

1. **Casso** emulates the card and the drive, running the card's real ROM, so
   SiderWare installs, boots and runs as on a real machine. The drive appears
   on the 3D desk as a model of the real unit.
2. **Casso Explorer** opens an image of a whole Sider and lists every
   partition, with the file operations it has on any other volume.
3. Over **CassoLink**, Casso Explorer has the same access to a Sider attached
   to a real Apple: files on any partition, an image of one partition, and an
   image of the whole drive, in both directions.

## Clarifications

### Session 2026-12-06

- Q: Is the work checked against MAME's Sider as well as Casso's? → A: Yes.
  MAME's Sider is a second test target for the files Casso Explorer writes,
  for Casso's emulation, and for the link program.
- Q: How does someone with a real Sider help validate this? → A: With a
  read-only "Sider report" command in Casso Explorer, run over a CassoLink
  connection. It writes a report file and the drive's structural sectors on
  the PC. A tester with a link is assumed.
- Q: Does the report pull the tester's whole drive? → A: No (owner,
  2026-12-06). A tester's drive has their personal files on it, so we
  don't request a copy of it. The report reads only the sectors in FR-035 and
  FR-036.
- Q: Was a standalone floppy diagnostic considered? → A: Yes, and left out of
  scope. It is the fallback for a tester without a link.
- Q: When is the report built? → A: First, with the partition table code and
  the link program's whole-drive unit, so a tester's results arrive before
  the emulation is written.
- Q: How many drives does one card run? → A: Two. The ROM selects a second
  controller with ID bit `$02` when bit 5 of a command's second byte is set,
  so a second Sider is chained to the first. Casso's card has two drive
  ports, each with a drive of 10 MB or 20 MB and an image.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Open a Sider image in Casso Explorer (Priority: P1)

Someone has an image of a whole Sider, dumped from a real drive or made by an
emulator. They open it in Casso Explorer. The tree lists the drive with its
partitions under it, grouped by operating system: each DOS 3.3 volume, CP/M
volumes A to D, ProDOS drives 1 and 2, and Pascal units 9 to 12. They browse
any of them, view files, and copy files to and from the PC.

**Why this priority**: The partition table code is the foundation of the other
two parts, and this story delivers it with no emulation or link work. It is
also the only way anyone can read a Sider dump on a PC.

**Independent Test**: Open the two images made for the format document
(default partition sizes and a variant) and check every partition's contents
against what the Sider's utilities list in MAME.

**Acceptance Scenarios**:

1. **Given** an image of a 20 MB Sider with the installer's default
   partitions, **When** it is opened in Casso Explorer, **Then** the tree
   lists every small and large DOS 3.3 volume, CP/M A to D, `/HARD1` and
   `/HARD2`, and Pascal `HARD1` to `HARD4`, each with its size.
2. **Given** an open Sider image, **When** the user selects DOS 3.3 volume 1,
   **Then** the file list has the Sider menu and utilities, with the types
   and sizes in `CATALOG`'s listing.
3. **Given** an open Sider image, **When** the user copies a file from the PC
   to a 400K DOS 3.3 volume, to a CP/M volume with 4K blocks, to `/HARD1` and
   to a Pascal unit, **Then** each file reads back identical, and each volume
   lists it when the image boots in an emulator.
4. **Given** an image whose partition table has a partition past the end of
   the file, **When** it is opened, **Then** that partition is marked damaged
   and the others open normally.
5. **Given** a file of the right size without a Sider partition table,
   **When** it is opened, **Then** Casso Explorer treats it as it does today.

---

### User Story 2 - Install and run a Sider in Casso (Priority: P1)

A user adds the Sider card to slot 7 of an emulated //e on the Machine tab
and picks a drive size. Casso creates a blank drive image. The user boots the
SiderWare installer floppy, chooses partition sizes, and lets it format the
drive, swapping in the support disks at each prompt. After a restart the machine
boots from the Sider into its menu, and the user runs DOS 3.3, ProDOS, CP/M
and Pascal from it.

**Why this priority**: This is the emulation that was requested, and the
emulated drive is the only Sider available to test the CassoLink part.

**Independent Test**: Run the full SiderWare install on a blank image with
unmodified disks, restart, and boot each operating system from the drive.

**Acceptance Scenarios**:

1. **Given** a //e with the Sider card and a blank 20 MB drive, **When** the
   unmodified SiderWare installer and DOS 3.3 support disk run, **Then**
   every test in the installer passes and the install completes.
2. **Given** an installed drive, **When** the machine restarts with no
   floppy, **Then** it boots from the Sider to the Sider menu.
3. **Given** the Sider menu, **When** the user starts DOS 3.3 and types
   `CATALOG,S7,D1,V3`, **Then** volume 3's catalog is listed.
4. **Given** an installed drive, **When** the user boots ProDOS from it,
   **Then** `/HARD1` and `/HARD2` are online with the sizes chosen at install.
5. **Given** an installed drive with CP/M and Pascal set up from their
   support disks, **When** each is booted, **Then** its Sider volumes are
   usable.
6. **Given** files written to the drive in Casso, **When** Casso closes and
   the image is opened in Casso Explorer, **Then** the files are there; and
   files added in Casso Explorer are there when Casso next boots the image.
7. **Given** a drive image made by MAME, **When** it is attached in Casso,
   **Then** it boots, and an image from Casso boots in MAME.
8. **Given** a card with a drive on each port, **When** SiderWare sets up
   the second drive and the user reaches it from an operating system the
   first drive boots, **Then** files written to the second drive are in its
   image, and the first drive's image has none of them.
9. **Given** a card with a drive on the first port only, **When** software
   selects the second drive, **Then** no controller answers, as on a real
   card with one Sider.

---

### User Story 3 - The Sider on the desk (Priority: P2)

With a Sider attached, the 3D desk has a model of the Sider's case beside the
machine, placed by the rules for hard disks. Its activity light follows drive
access and the drive makes seek sounds. Clicking it or dropping an image on it
works as for the other hard disks, and it has an entry on the drive bar.

**Why this priority**: Every other drive Casso emulates has a model, and one
was requested here. The drive is usable without it.

**Independent Test**: Attach a Sider, compare the model with photographs of
the real unit in the desk scene, and exercise its light, sounds, menu and
drive bar entry.

**Acceptance Scenarios**:

1. **Given** a machine with a Sider, **When** the desk is drawn, **Then** the
   Sider model appears where the hard disk rules place a drive of its width,
   and it is recognizable against a photograph of the real unit.
2. **Given** a running machine, **When** the Sider is read or written,
   **Then** its light is on for the access and a seek is audible.
3. **Given** the Sider on the desk or the drive bar, **When** the user clicks
   or right-clicks it, **Then** the menu offers what the other hard disks
   offer: choose an image, create a blank one, open it in Casso Explorer.
4. **Given** the debugger's device log, **When** the Sider is accessed,
   **Then** each operation is logged with its sector and result.

---

### User Story 4 - Files on a real Sider over CassoLink (Priority: P2)

A user links Casso Explorer to an Apple that has two floppy drives and a
Sider. The tree lists the floppies as it does today, and the Sider as one
drive with every partition under it, as for an image file. The user copies
files between the PC and any partition, and deletes and renames files there.

**Why this priority**: Today only the two ProDOS volumes are available over a
link. The DOS 3.3, CP/M and Pascal volumes, which are most of a Multi-OS
drive, are not.

**Independent Test**: Link Casso Explorer to a Casso machine with an installed
Sider, copy files to and from one partition of each kind, and check them from
the Apple side.

**Acceptance Scenarios**:

1. **Given** a linked Apple with a Multi-OS Sider, **When** its drives are
   listed, **Then** the Sider appears once, with all of its partitions, and
   its ProDOS volumes are not listed a second time as slot 7 drives.
2. **Given** the linked Sider, **When** the user copies a file to a DOS 3.3
   volume, **Then** `CATALOG` on the Apple lists it and it loads.
3. **Given** the linked Sider, **When** the user copies files from a CP/M
   volume and a Pascal unit to the PC, **Then** each is identical to the file
   on the drive.
4. **Given** a linked Apple whose slot 7 drive is not a Multi-OS Sider (a
   40 MB Sider, or another ROM), **When** its drives are listed, **Then** its
   ProDOS volumes appear as block devices, as today.
5. **Given** a file copy in progress, **When** the link drops, **Then** the
   volume on the Sider is left consistent or a message identifies the
   incomplete file, by the rules for other linked drives.

---

### User Story 5 - Back up and restore a real Sider (Priority: P2)

Over the same link, the user pulls the whole Sider to one image file on the
PC, or pulls one partition to an image of its kind (a DOS 3.3 volume as a
`.dsk`, a ProDOS volume as a `.po`). Later they push a partition image back
into a partition of the same size, or push a whole-drive image back to the
drive.

**Why this priority**: These drives are forty years old, and a whole-drive
image is the only complete backup. It depends on story 4's link work.

**Independent Test**: Pull the whole emulated drive and compare it byte for
byte with the image file under the emulator; push a changed image back and
compare again.

**Acceptance Scenarios**:

1. **Given** a linked Sider, **When** the user pulls the whole drive,
   **Then** the image file is identical to the drive's contents and opens in
   Casso Explorer and boots in Casso.
2. **Given** a pull in progress, **When** the link drops and is restored,
   **Then** the pull resumes from where it stopped.
3. **Given** a linked Sider, **When** the user pulls a small DOS 3.3 volume,
   **Then** the result is a 140K image that boots or catalogs in a floppy
   drive.
4. **Given** a partition image of the wrong size for the target partition,
   **When** the user pushes it, **Then** the push is declined with the two
   sizes stated.
5. **Given** a whole-drive image, **When** the user pushes it, **Then** a
   confirmation states that every partition and operating system on the
   drive is replaced, and the push starts only on a clear yes.
6. **Given** a whole-drive image whose drive parameters differ from the
   linked drive's, **When** the user pushes it, **Then** the push is declined.
7. **Given** a freshly formatted drive, **When** it is pulled over a serial
   link, **Then** blank space transfers in a small fraction of the time of
   full data.

---

### User Story 6 - Partition images in an image file (Priority: P3)

With a Sider image file open, the user extracts one partition to an image
file of its kind, or replaces a partition with an image of the same size. A
140K floppy image can be put on a small DOS 3.3 volume and a ProDOS volume
image on a ProDOS drive.

**Why this priority**: It moves whole volumes between a Sider image and
floppy or hard disk images without a file-by-file copy. Stories 1 and 5
come first because they are the common cases.

**Independent Test**: Extract each kind of partition, open the result as an
image in Casso Explorer, write it back, and compare the Sider image before
and after.

**Acceptance Scenarios**:

1. **Given** an open Sider image, **When** the user extracts a 400K DOS 3.3
   volume, **Then** the result opens in Casso Explorer as a DOS 3.3 volume
   with the same files.
2. **Given** a 140K DOS 3.3 floppy image, **When** the user writes it to a
   small volume, **Then** the Sider lists it under that volume number.
3. **Given** an image of a different size than the partition, **When** the
   user writes it, **Then** the write is declined with the two sizes stated.

---

### User Story 7 - Report on a real Sider (Priority: P1)

Someone with a real Sider links their Apple to Casso Explorer and chooses
"Sider report". Casso Explorer reads the card and the drive without writing
to either, and saves a report on the PC: a text file with what it found and
a file with the sectors it read. The tester can also have it pull the whole
drive. They send the files back.

**Why this priority**: No real Sider is available to the project. The emulation
depends on hardware facts only the report can supply, so it is delivered
first, and it exercises the same link code the product uses.

**Independent Test**: Run the report against MAME's Sider and against a
fake Apple, check the report's contents against the drive image, and check
that the image is byte-identical afterward.

**Acceptance Scenarios**:

1. **Given** a linked Apple with a Multi-OS Sider, **When** the user runs the
   report, **Then** the PC has a text report and a file of the sectors read,
   and the report lists the card's slot, the ROM's checksum, the drive's
   parameters and every partition with whether its structure was found
   where the format puts it.
2. **Given** a report run, **When** it finishes, **Then** every sector of the
   drive is as it was before the run.
3. **Given** a report run, **When** a sector in the alternate tracks fails
   to read, **Then** the report lists the sector and the controller's error
   code, and the run continues.
4. **Given** a linked Apple with no Sider card, **When** the user runs the
   report, **Then** it lists each slot's firmware signature and that no
   Sider was found.
5. **Given** a card whose ROM is not the Multi-OS ROM, or a drive without a
   Sider table, **When** the report runs, **Then** it saves the ROM and
   sectors 0 and 1 and lists what it could not recognize.

---

### Edge Cases

- The card is added and its ROM is missing: the Machine tab offers the
  download, as for other card ROMs, and the card is absent until it arrives.
- A blank or zero-filled drive image: Casso boots a floppy, and Casso
  Explorer lists the image as an unformatted Sider drive when its size is a
  known Sider size, and otherwise as it does today.
- A drive image whose size is not a known Sider size: Casso derives
  cylinders from the size at 4 heads, and declines sizes that are not a whole
  number of cylinders.
- An image dumped with 512-byte sectors, or with the halves of each block
  interleaved (the third-party ProDOS-only ROM): not recognized as a
  Multi-OS drive.
- DOS 3.3 volume 1 has volume number 254 in its VTOC, and the tree lists it
  as volume 1.
- A drive with no large DOS volumes, no CP/M space or a zero-size ProDOS
  drive: empty entries in the table are skipped and not listed.
- Pascal sizes are absent from the table. A Pascal unit with an unreadable
  directory is listed as damaged and extends to the next unit's start.
- The Sider's alternate tracks: a real drive's controller substitutes them
  out of sight, so a pulled image has no bad tracks; a controller error on a
  sector is reported with its number and the pull continues or stops by the
  user's choice.
- A CassoLink write while the Apple is running the Sider's DOS: the link
  program runs alone on the Apple, as for other drives, so there is no
  second writer.
- The Sider is in a slot other than 7.
- Two Siders, or a Sider beside a SCSI card or ProFile.
- A //c or //c Plus has no slots, so the Machine tab does not offer the card.

## Requirements *(mandatory)*

### Functional Requirements

#### Partition table

- **FR-001**: Casso Explorer MUST recognize a Multi-OS Sider drive by the
  steps in `docs/file-formats/sider-layout.md`, in an image file and on a
  linked drive, and MUST NOT take any other image for one.
- **FR-002**: For a recognized drive it MUST list every DOS 3.3 volume, small
  and large, each CP/M volume, each ProDOS drive and each Pascal unit, with
  the volume's number or letter, its operating system and its size.
- **FR-003**: Each partition MUST open with the volume support Casso Explorer
  has for its file system: list, view, copy in and out, delete, rename, and
  create folders where the file system has them.
- **FR-004**: DOS 3.3 support MUST cover the 400K volumes: 50 tracks of 32
  sectors.
- **FR-005**: CP/M support MUST take each volume's geometry from its disk
  parameter block, covering 2K and 4K blocks, directory sizes beyond a
  floppy's, and volumes of several megabytes.
- **FR-006**: A partition extending past the end of the drive, or with an
  unreadable directory, MUST be listed as damaged without affecting the
  others.
- **FR-007**: The format document MUST be completed where this work finds
  the meaning of the bytes it lists as unknown, and extended to the 10 MB
  drive.

#### Emulation in Casso

- **FR-008**: Casso MUST offer the Sider card for any slot of the machines
  that have slots, with slot 7 the default. The card MUST have two drive
  ports, each for a drive of 10 MB or 20 MB. The second port MAY be empty.
  Each drive has a controller, the first with ID bit `$01` and the second
  with ID bit `$02`.
- **FR-009**: The card MUST run the unmodified Multi-OS ROM. Casso MUST
  emulate the host adapter and the drive's controller closely enough that
  the ROM, SiderWare and the operating systems it installs run unmodified.
- **FR-010**: Every test in the unmodified SiderWare installer and its
  support disks MUST pass, including the host adapter and controller tests.
- **FR-011**: The controller MUST accept the commands SiderWare and its
  utilities send, including formatting a drive and a track, verifying, and
  setting the drive's parameters.
- **FR-012**: The ROM MUST be obtained as Casso's other card ROMs are: found
  in the ROM folder, or downloaded on request.
- **FR-013**: Casso MUST create a blank drive image of the chosen size, and
  MUST offer the SiderWare installer and support disks as downloads, as it
  offers other stock disks.
- **FR-014**: A drive image MUST be the drive's sectors in order with no
  header, interchangeable with a raw image from MAME. Casso MUST also mount
  a CHD of the same geometry if it mounts CHDs for other hard disks.
- **FR-015**: Writes MUST be saved to the image by the rules for Casso's
  other hard disks, including write protection and changing the image while
  the machine runs.
- **FR-016**: The Sider MUST NOT be part of any machine's default setup.
- **FR-017**: The Sider MUST produce block device events for the debugger's
  log, as the other hard disks do.

#### Desk scene

- **FR-018**: The desk MUST draw a model of the Sider's case, made by the
  process and to the standard of the HD20SC and ProFile models, placed by
  the rules for hard disks.
- **FR-019**: The model's activity light MUST follow drive access, and the
  drive MUST have seek sounds by the rules for hard disks.
- **FR-020**: The Sider MUST have a drive bar entry, a face label, and the
  click, right-click and drop behavior of the other hard disks.

#### CassoLink

- **FR-021**: The link program MUST detect a Multi-OS Sider card in any slot
  and report the drive's size.
- **FR-022**: The link program MUST read and write any sector of the drive
  by its number, including the partition table and the system area.
- **FR-023**: The Sider part of the link program MUST load only when a Sider
  is present, as its other optional parts do, and MUST work over every
  connection the link supports.
- **FR-024**: Casso Explorer MUST list a linked Sider once, with its
  partitions, and MUST NOT list its ProDOS volumes again as block devices.
- **FR-025**: A slot 7 hard disk that is not a Multi-OS Sider MUST be listed
  as a block device, as today.
- **FR-026**: File operations on a linked partition MUST read only the
  sectors they use and write only the sectors they change.
- **FR-027**: The user MUST be able to pull the whole drive to an image
  file and push an image file to the whole drive.
- **FR-028**: The user MUST be able to pull one partition to an image file
  of its kind and push an image of the same size to a partition.
- **FR-029**: Whole-drive and partition transfers MUST have progress, cancel
  and resume, and MUST compress runs of identical bytes.
- **FR-030**: A push to a partition or to the whole drive MUST be confirmed
  first. The confirmation MUST state what is replaced and that it cannot be
  undone. The whole-drive confirmation MUST state that every operating
  system on the drive is replaced.
- **FR-031**: A push MUST be declined when the image's size, or a whole-drive
  image's drive parameters, differ from the target's.
- **FR-032**: A controller error on a sector MUST be reported with the
  sector's number, and a pull MUST be able to continue past it, with the
  unread sectors listed at the end.

#### Partition images in Casso Explorer

- **FR-033**: With a Sider image file open, the user MUST be able to extract
  a partition to an image file and replace a partition from one, under
  FR-030 and FR-031's rules.

#### Sider report

- **FR-034**: Casso Explorer MUST offer a "Sider report" command for a linked
  Apple. The command MUST NOT write to the drive: it sends the controller
  only test drive ready, read and request sense.
- **FR-035**: The report MUST contain: each slot's firmware signature; the
  Sider card's slot and its ROM's size and checksum; the host adapter's
  status register read before selection, after selection, and through a
  test drive ready command; the drive's parameters from the table; each
  partition with its start, size and whether its structure was found there;
  the result of one read in each alternate track; and the time a run of
  reads took.
- **FR-036**: The report MUST save the card's ROM, sectors 0 and 1, and each
  partition's structural sectors to a file beside the text report.
- **FR-037**: The report MUST complete on a card or drive it does not
  recognize, saving what it read and listing what it could not recognize.
- **FR-038**: The report MUST NOT pull the whole drive, or read any sector
  other than the ones in FR-035 and FR-036.
- **FR-039**: A document for the tester MUST list the equipment required, the steps
  and the files to send back.
- **FR-040**: Casso and Casso Explorer MUST open Sider drives in `.sider`, `.hdv`
  and MAME CHD files, and any other hard disk in a CHD file as a `.hdv` of
  the same content; new images are `.sider`.

### Key Entities

- **Sider drive**: A whole drive, in an image file or on a linked Apple:
  256-byte sectors in order, a boot sector, a partition table, a system
  area and the partitions.
- **Partition table**: Sector 1 of the drive: the DOS volume counts, the
  drive's parameters, the CP/M disk parameter blocks, and the starts and
  sizes of the ProDOS drives and Pascal units.
- **Partition**: One volume on the drive: its operating system, its number
  or letter, its first sector, its size and whether it is damaged.
- **Sider card**: The host adapter in a slot, with its ROM.
- **Drive model**: 10 MB or 20 MB: cylinders, heads and alternate tracks.
- **Partition image**: One partition's contents as a file of its kind.
- **Sider report**: A text file of findings and a file of the sectors read
  from a real card and drive.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every partition of the two reference images (default sizes and
  the variant) opens in Casso Explorer, and each file list matches the
  listing from the Sider's software for that volume.
- **SC-002**: A user installs SiderWare on a blank drive in Casso with
  unmodified disks, start to finish, with no failed test, and boots each of
  the four operating systems from the drive.
- **SC-003**: A drive image moves between Casso and MAME in both directions
  and boots in each.
- **SC-004**: A file copied to each kind of partition, through an image file
  and through a link, is byte-identical when read back by the Apple's
  software.
- **SC-005**: A whole-drive pull over a link is byte-identical to the
  drive, and a freshly installed 20 MB drive pulls over a 115,200 baud
  serial link in under 15 minutes.
- **SC-006**: A whole-drive push followed by a pull returns the pushed image
  byte for byte.
- **SC-007**: After a dropped link during a whole-drive transfer, the
  resumed transfer repeats only the packet in flight and completes with an
  identical result.
- **SC-008**: A person familiar with the hardware, looking at the desk scene
  beside a photograph, identifies the model as a Sider.
- **SC-010**: A report run against a drive image under an emulator lists
  every partition correctly, and the image is byte-identical afterward.
- **SC-011**: A tester completes the report by following its document, with
  no help beyond it.
- **SC-009**: A machine without the Sider card boots and runs exactly as
  before this work, and a linked Apple without a Sider lists the drives it
  lists today.

## Assumptions

- **Scope**: The Multi-OS ROM (part 103684C) and the 10 MB and 20 MB drives.
  The ProDOS-only 40 MB and 90 MB Siders, the third-party ProDOS-only ROM
  with its interleaved 512-byte sectors, the B-Sider tape backup and GS/OS
  drivers are out of scope, as is a standalone floppy diagnostic. Over a link, those drives work as ProDOS block
  devices today.
- **Apple ///**: This feature ships the Sider for the Apple II only. The
  Apple /// card follows in 050-Apple-III after this feature merges into master
  (owner, 2026-12-08). SOS accesses the drive through On Three's Universal
  Sider Driver (1988, `SIDER.CODE`), which uses the same First Class card and
  exposes the ProDOS partition's volumes as .PROFILE and .PROFILE2. The driver
  accesses only the card's registers at $C080,X and $C081,X, so the Apple ///
  card has no ROM. 050 adds a slot adapter over `XebecS1410`, the way its
  ProFile card uses `ProFileDrive`. Casso Explorer reads such a drive already,
  since SOS uses the ProDOS volumes and can't read the DOS 3.3, CP/M and
  Pascal partitions. The driver disk is on apple3.org. A MAME build with the
  Sider added to the Apple /// slots boots that disk and lists both devices,
  but reads fail and a format reports an I/O error. That investigation is
  paused, so MAME isn't a working Apple /// reference yet.
- **Clean room**: The emulation is written from the ROM's behavior, the
  SiderWare disks, the published Xebec S1410 command set and the manuals.
  MAME's source is consulted for facts about the hardware and none of its
  code is copied.
- **ROM and disks**: The ROM and the SiderWare disks are downloaded to the
  user's machine on request and are not distributed with Casso. No
  pre-installed drive image ships with Casso.
- **Creating a partitioned drive**: SiderWare's installer, run in Casso, is
  the way to partition a blank image. Casso Explorer does not create or
  resize Sider partitions in this spec, since a bootable drive requires boot
  code and utilities that are First Class Peripherals' work.
- **10 MB geometry**: 306 cylinders and 4 heads, to be confirmed from the
  installer's "Sider Characteristics" screen for that model.
- **Test target for the link**: The owner's real Apple is a //c, which has
  no slots. The link work is tested against the Sider emulated in Casso
  and the one in MAME, through the link to each emulated machine. A check on real hardware is the
  Sider report of story 7, run by a tester who has a Sider and a link.
- **How the link program reads sectors**: Through a routine in the card's
  ROM if it has one that takes an absolute sector, and otherwise by sending
  controller commands through the card. The choice is made in the plan, after the
  ROM is read.
- **Block size**: Every partition starts on an even sector, so the drive is
  handled as 512-byte blocks wherever Casso Explorer's volume code works
  in blocks.
- **CP/M and Pascal file support**: Casso Explorer's existing CP/M and
  Pascal volume support is the base. CP/M gains disk-parameter-block
  geometry here; nothing else is added to either.
- **No CP/M in Casso**: CP/M runs only with a Z80 card, and Casso doesn't
  emulate one, so the Sider menu's CP/M choice doesn't start CP/M in Casso.
  The drive's CP/M volumes are covered through Casso Explorer's reader
  only. Pascal is covered: the Sider menu's Pascal choice boots Apple
  Pascal 1.3 from slot 6 with the Sider's units attached.
- **Dependencies**: Spec 048's hard disk framework in Casso (media, events,
  audio, desk placement, drive bar), spec 033's partition layouts and linked
  drives in Casso Explorer, and the link program's block device part.
