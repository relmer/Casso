# Feature Specification: Getting started with CassoLink

**Feature Branch**: `055-cassolink-wizard`

**Created**: 2026-12-08

**Status**: Draft

**Input**: User description: "A Getting started with CassoLink wizard in Casso Explorer
that gets a user's Apple connected to CassoLink for the first time and ends with a
CassoLink boot disk and a saved connection. The user first checks off what they
have, and the shortest route is chosen from that: a floppy emulator or storage
card, a PC disk writer, an ADTPro disk, or the one-time setup over a serial or
audio cable."

## Clarifications

### Session 2026-12-08

- Q: Where does the user enter the PC side of the connection (COM port and
  baud, the Wi-Fi modem's address, or the Uthernet's address)? → A: On a
  connection page after the checklist, with only the fields for the checked
  connection, reusing the connection dialog's fields and defaults.
- Q: Should the checklist list the original Uthernet and the LANceGS? → A:
  Yes, as one item, "Uthernet or LANceGS", which leads to the ADTPro route
  only.
- Q: May verification launch Casso and Casso Explorer windows? → A: Yes,
  Debug builds on the portrait monitor, closed when done.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Connect for the first time over a cable (Priority: P1)

A user with an Apple II, a null-modem serial cable and a Super Serial Card (or
a //c, with its serial port) has never used CassoLink. They open the CassoLink
folder, read what CassoLink is, and choose Get started. On the first page,
they read that the first connection takes a one-time setup, and that the result
is a CassoLink disk to boot whenever they want to connect. They check what
they have, follow the steps to start CassoLink on the Apple by typing one
command, and write a CassoLink disk to a blank floppy in the Apple's drive.
They boot that disk, the link is up, and the connection is saved. The
Apple's drives appear under CassoLink.

**Why this priority**: The one-time setup is the route for a user with only
a cable, and it is the hardest one to get right without guidance. Every other
route is a shortcut past part of it.

**Independent Test**: With an emulated Apple on a serial connection and no
saved connections, run the wizard with only the serial items checked; it ends
with a saved connection and the Apple's drives listed.

**Acceptance Scenarios**:

1. **Given** no CassoLink connections, **When** the user opens the CassoLink
   folder, **Then** the folder has a short description of CassoLink and a Get
   started button, and Get started opens the wizard on its introduction page.
2. **Given** the checklist with a serial cable and a Super Serial Card in slot
   2, **When** the user chooses Next, **Then** the one-time setup route is
   chosen and the page lists the command to type on the Apple for slot 2.
3. **Given** the setup page, **When** the user types the command and chooses
   Send, **Then** a progress bar runs while CassoLink is sent, and Next is
   enabled once the link is up.
4. **Given** CassoLink running on the Apple, **When** the user puts a blank
   floppy in the Apple's drive and chooses Write, **Then** the CassoLink disk
   is written to it, with progress, and the next page has the steps to boot
   it.
5. **Given** the user boots the CassoLink disk, **When** the link is up,
   **Then** the connection is saved, the last page offers Take the CassoLink
   tour, and Finish closes the wizard with the Apple's drives under CassoLink.

---

### User Story 2 - Skip the setup with a floppy emulator, storage card or disk writer (Priority: P2)

A user has a Floppy Emu, a CFFA3000 or a BOOTI, or a drive on the PC that
writes Apple disks such as an Applesauce or a Greaseweazle. The one-time setup
is skipped: the CassoLink disk image is saved in the right size for their
Apple and their disks, and the page lists the steps to put it on the device. They boot the
disk, the link is up, and the connection is saved.

**Why this priority**: These users skip the setup entirely, so this route is the
fastest, but it depends on hardware many users lack.

**Independent Test**: Check a floppy emulator in the checklist; an image of
the chosen size is saved and the boot page follows.

**Acceptance Scenarios**:

1. **Given** a floppy emulator or storage card is checked, **When** the user
   chooses Next on the checklist, **Then** the save-the-image route is chosen
   and the user picks where to save the CassoLink disk image.
2. **Given** a //c Plus with only blank 3.5" disks checked, **When** the image
   is saved, **Then** it is the 800K CassoLink disk.
3. **Given** a PC disk writer is checked and no floppy emulator, **When** the
   route page opens, **Then** its steps are to save the image and write it with
   the disk writer's software.

---

### User Story 3 - Use an ADTPro disk the user already has (Priority: P2)

A user already has an ADTPro disk that boots on their Apple, over a serial
cable, an audio cable or an Uthernet II. The CassoLink disk is offered to
ADTPro's client: the user boots ADTPro, chooses Receive, types the CassoLink
file name and writes it to a blank disk. They boot that
disk, the link is up, and the connection is saved.

**Why this priority**: This route is the only one for an Apple whose only
connection is an Uthernet II, and it spares an ADTPro user the setup.

**Independent Test**: With an emulated Apple running ADTPro's client on a
serial connection, choose the ADTPro route and receive the CassoLink disk;
Next is enabled once the whole disk has been sent.

**Acceptance Scenarios**:

1. **Given** an ADTPro disk and a serial cable are checked, **When** the user
   chooses Next on the checklist, **Then** the ADTPro route is chosen and its
   steps are listed: boot ADTPro, press S at its startup menu, choose
   Configure and set the serial settings, choose Receive, type the CassoLink
   file name and write it to a blank disk.
2. **Given** the ADTPro page, **When** ADTPro's client asks for the file name
   and the user types it, **Then** ADTPro receives the CassoLink disk image.
3. **Given** ADTPro is receiving the disk, **When** the last block is sent,
   **Then** Next is enabled and the next page has the steps to boot the disk.
4. **Given** an ADTPro disk and only an Uthernet II are checked, **When** the
   user chooses Next, **Then** the ADTPro route is chosen over the network.

---

### User Story 4 - Choose a different route (Priority: P3)

A user who has more than one route open wants a different one than the
shortest, for example the one-time setup even though they have an ADTPro
disk. The route page has a radio list of every route their checklist allows,
and the steps change to the one they select.

**Why this priority**: The automatic choice fits most users; this covers a
user who prefers another way or whose first route failed.

**Independent Test**: Check items that allow two routes, and select the
second in the radio list; its steps replace the first route's.

**Acceptance Scenarios**:

1. **Given** a floppy emulator and a serial cable are checked, **When** the
   route page opens, **Then** the save-the-image and one-time setup routes are
   listed as radio options, and routes the checklist doesn't allow are not.
2. **Given** a route failed, **When** the user goes Back to the route page,
   **Then** the radio list is there and the checklist is as they left it.

---

### User Story 5 - Find out what is missing (Priority: P3)

A user's checklist doesn't allow any route, for example an Uthernet II with no ADTPro
disk and no cable. The route page lists what is missing: a serial cable, Wi-Fi
modem or audio cable for the one-time setup, an ADTPro disk, or a floppy
emulator, storage card or disk writer. It links to the CassoLink help.

**Why this priority**: Without it, a user with no route would be left at a
disabled Next button with no explanation.

**Independent Test**: Check only an Uthernet II and the Apple model; the route
page lists what is missing and Next is disabled.

**Acceptance Scenarios**:

1. **Given** only an Uthernet II is checked, **When** the user chooses Next on
   the checklist, **Then** the route page lists what is missing, links to the
   CassoLink help, and Next is disabled.

---

### Edge Cases

- The Apple doesn't answer after Send, or after the CassoLink disk is booted:
  the page lists what to check (the cable, the slot or port, the command
  typed) and offers Try again. The wizard can be left open on that page and
  returned to.
- The user cancels partway: only the checklist is saved. An image already
  saved stays where the user put it. A connection is saved only on the last
  page.
- The user reopens the wizard: the checklist has the same items checked as the
  last time.
- An Apple /// is chosen: its CassoLink disk is made from the user's SOS disk,
  so the checklist adds an item for an SOS disk image, and every route
  requires it. The Apple /// has no one-time setup, so its routes are the
  image routes and ADTPro.
- A //c is chosen: its serial port is checked and locked, and a Super Serial
  Card is not offered. A IIgs has its two serial ports checked the same way.
- The checked disks don't fit the model, for example only 3.5" disks for an
  Apple II Plus: the route page lists the mismatch, and a floppy emulator, storage card
  or disk writer route can apply.
- A connection with the same settings exists already: it is reused rather
  than added a second time.
- The serial port in use is taken by another program: an error message appears
  when Send starts or the ADTPro page opens the port.
- The CassoLink folder has a connection already: the folder lists the
  connections without Get started, and the wizard opens from the CassoLink
  menu instead.

## Requirements *(mandatory)*

### Functional Requirements

#### Starting the wizard

- **FR-001**: The CassoLink folder with no connections MUST contain a short
  description of CassoLink and a Get started button. The description MUST
  read: "CassoLink lets you connect your PC to your Apple and transfer files or
  whole disks between them. CassoLink can connect to your Apple over a serial
  null-modem cable, an Ethernet cable, a Wi-Fi modem, or an audio cable."
- **FR-002**: Get started MUST open the wizard. The CassoLink folder's
  context menu MUST have "Get started with CassoLink..." to open it at any
  time.
- **FR-003**: Only one wizard MUST be open per Casso Explorer process; opening
  it again MUST bring the open one forward.

#### Pages and navigation

- **FR-004**: Every page MUST have Back, Next and Cancel, except that the
  first page has no Back, and the last page has Finish in place of Next and no
  Cancel.
- **FR-005**: The first page's text MUST cover two points: the first
  connection takes a one-time setup, and its result is a CassoLink disk to boot
  for every later connection.
- **FR-006**: Back MUST return to the previous page with its choices as the
  user left them.

#### Checklist

- **FR-007**: The checklist page MUST have the Apple model as a list: Apple
  II or II Plus, Apple //e, Apple //c, Apple //c Plus, Apple IIgs, Apple ///.
- **FR-008**: The checklist MUST have these connections: a null-modem serial
  cable with a Super Serial Card (and its slot), the Apple's built-in serial
  port, an audio cable to the cassette port, an Uthernet II (and its slot), an
  Uthernet or LANceGS (and its slot), and a Wi-Fi modem.
- **FR-009**: The checklist MUST have these disks and tools: an ADTPro disk
  that boots on this Apple, blank 5.25" floppies, blank 3.5" disks, a floppy
  emulator or storage card that reads image files (for example Floppy Emu,
  CFFA3000 or BOOTI), and a drive on the PC that writes Apple disks (for
  example Applesauce or Greaseweazle).
- **FR-010**: Choosing a model MUST check and lock its built-in hardware and
  hide hardware the model cannot have.
- **FR-011**: The checklist MUST be saved when the wizard closes and restored
  when it opens.
- **FR-033**: A connection page MUST follow the checklist, with only the PC
  side's fields for the connection the route uses: the COM port and speed for
  a serial cable, the address for an Uthernet II or an Uthernet or LANceGS,
  and the audio devices for an audio cable. For a Wi-Fi modem, which dials
  the PC, the page lists the PC's address and port to dial, then the speed
  the modem is set to, kept apart from the serial cable's and 9600 by
  default; on a //c or //c Plus it also asks for the modem on port 2, the
  modem port, the only port the boot disk dials on. For a serial cable on a
  Super Serial Card, the page asks for the card's jumper block toward MODEM.
  Its fields and
  defaults MUST match the connection dialog's, and the COM port list MUST
  contain the PC's ports.

#### Choosing a route

- **FR-012**: The route MUST be the first of these that the checklist allows:
  (1) save the image to a floppy emulator or storage card; (2) save the image
  and write it with a PC disk writer; (3) receive the CassoLink disk in ADTPro
  over a checked connection; (4) the one-time setup over a serial cable, a
  Wi-Fi modem, or an audio cable. Every route also requires a connection,
  since every route ends by connecting to CassoLink. One exception: on an
  Apple //c (not the //c Plus) with a serial cable on port 1, (4) comes ahead
  of (3) when both are allowed, because ADTPro sends nothing on that port
  (research R14).
- **FR-013**: The route page MUST contain a radio list of every route the
  checklist allows, with the chosen route selected, and below it the chosen
  route in a sentence and its steps.
- **FR-014**: When no route is allowed, the route page MUST list what is
  missing (a connection, an ADTPro disk, a floppy emulator, storage card, or
  disk writer, a blank disk the model reads, or for an Apple /// its SOS
  disk), link to the CassoLink help, and disable Next.
- **FR-015**: The CassoLink disk's size MUST follow from the model and the
  checked disks: 140K for 5.25" floppies, 800K for 3.5" disks, and for a
  floppy emulator or storage card the larger size the model boots. An Apple ///
  MUST get the 5.25" SOS disk.

#### Routes

- **FR-016**: The save-the-image routes MUST save the CassoLink disk image
  where the user picks and list the steps to put it on the device or disk.
- **FR-017**: The ADTPro route MUST list the steps in ADTPro, one action
  per numbered step: booting the ADTPro disk, the startup menu key for the
  connection (not on the Apple ///), G for Configure and each Configure
  setting for a serial cable (COMMS DEVICE and BAUD RATE) or an Ethernet card
  (ETHERNET SLOT and SERVER IP ADDR), Return back to the menu, R for Receive,
  the file name, and the drive to write. It MUST include a HOST TIMEOUT hint for a serial cable or
  an Ethernet card, and a line above the progress bar that reports what the
  PC has received from the Apple since the disk was offered: nothing yet,
  data that isn't ADTPro's (serial and audio only), ADTPro's request, or the
  connection's open failure. It MUST serve the CassoLink disk image under the file name the
  user types in ADTPro's Receive, run a progress bar while ADTPro receives it,
  and enable Next when ADTPro acknowledges the last block. An Ethernet card is
  served by an ADTPro server on Ethernet, which listens on UDP port 6502 once
  Windows Firewall admits it. BAUD RATE offers 19200
  and 115200 only, so a serial cable is served at 19200 when that speed is
  chosen and at 115200 otherwise. A serial cable is served by an ADTPro
  server connection on the COM port, since a CassoLink Serial connection
  does not serve ADTPro's client. ADTPro's client is never found by the
  port search, so a serial cable with COM port Any uses the PC's only COM
  port. With several, the page lists what to choose ("Go back and choose
  the COM port your serial cable is plugged into. ADTPro can't be found
  with Any."), does not open the connection or offer the disk, and has no
  Try again button. Each Configure step ends with pressing Return.
- **FR-018**: The one-time setup route MUST list the steps for the checked
  port and slot, with the command to type in a monospace box. For a Wi-Fi
  modem the steps are IN# with the port or slot (port 2 on a //c), Ctrl+A
  14B, Ctrl+A T, the dial command, and Ctrl+A Q. The typed loader runs at
  9600, so at any other speed the page lists no steps, asks for 9600, and
  disables Bootstrap. Send MUST send
  CassoLink with a progress bar; Next MUST be enabled once the link is up.
- **FR-019**: After the one-time setup, the route MUST write the CassoLink
  disk over the link to a blank disk in the Apple's drive, with progress.
- **FR-020**: Every route MUST end on a page with the steps to boot the
  CassoLink disk, with Next enabled once the link is up.

#### Finishing

- **FR-021**: The last page MUST save the connection, reusing one with the
  same settings, and list the Apple's drives under CassoLink.
- **FR-022**: The last page MUST offer Take the CassoLink tour, which closes
  the wizard and starts the CassoLink walkthrough.
- **FR-023**: When the Apple doesn't answer, the page MUST list what to check
  and offer Try again.
- **FR-024**: Cancel MUST close the wizard without saving a connection.

#### Text

- **FR-025**: The owner MUST approve the wizard's text before the feature
  merges.

#### Window

- **FR-026**: The wizard MUST be a window that doesn't block Casso Explorer,
  at a fixed design size, with the same frame, theme, and buttons as the
  Options dialog.
- **FR-027**: A list of the steps down the left side MUST mark the current
  step. Its labels MUST match the chosen route.
- **FR-028**: A route page's status line MUST have a progress bar and one of:
  waiting for the Apple, a percentage, done, or failed with what to check.

#### The Dxui wizard

- **FR-029**: The page hosting in the Dxui property sheet MUST be factored out
  into a base class that the property sheet and a new Dxui wizard both derive
  from: the pages, the page area, scrolling on small or scaled screens, sizing
  the window to the largest page, the button row, and Tab between a page and
  the buttons. The tab strip and OK, Cancel, and Apply stay in the property
  sheet.
- **FR-030**: The split MUST be a separate commit, with no wizard code.
  Casso's Settings, Casso Explorer's Options, and a WOZ image's Properties
  MUST match before and after it, in appearance and in Tab order, at
  125% and 150% display scales.
- **FR-031**: The Dxui wizard MUST display one page at a time, with the step list,
  Back, Next or Finish, and Cancel.
- **FR-032**: A wizard page MUST be a Dxui property page, with a way to enable
  or disable Next, hooks for when it opens and when Next or Back is chosen, and
  a way to choose the page after it.

### Key Entities

- **Checklist**: The Apple model, the checked connections with their slot or
  port, and the checked disks and tools. Saved in Casso Explorer's prefs.
- **Route**: One way to get the CassoLink disk onto the Apple: save to a
  device, save for a disk writer, receive in ADTPro, or the one-time setup.
  Each route has the checklist items it requires and its steps.
- **Connection**: The existing CassoLink connection. Its PC side is entered on
  the connection page, and it is saved at the end.
- **Wizard page**: One page of the wizard, a Dxui property page with the
  wizard's hooks. The pages in order, and which one follows the route page,
  depend on the checklist and the chosen route.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A user with a serial cable and a blank floppy gets from Get
  started to the Apple's drives under CassoLink in under 10 minutes, without
  opening the help.
- **SC-002**: A user with a floppy emulator gets there in under 3 minutes.
- **SC-003**: Every checklist that allows a route gets the shortest one first;
  every checklist without a route gets a page that lists what is missing.
- **SC-004**: No route's steps require something the checklist didn't
  include.
- **SC-005**: Cancel on any page doesn't add a connection.
- **SC-006**: Screenshots of Settings, Options, and WOZ Properties taken
  before and after the property sheet split match at both display scales.

## Assumptions

- The CassoLink empty state from spec 053 (T053, branch `053-help-pages`) is
  merged first; FR-001 replaces its text and adds Get started.
- The wizard uses the existing connection settings, the existing Bootstrap
  the Apple steps, Write CassoLink disk to, Save CassoLink disk image, and the
  existing support for ADTPro's client. The feature doesn't add a link protocol.
- A running Casso is listed without setup and is outside the wizard's scope.
- The Apple /// route requires the user's SOS disk image, since the SOS disk
  is Apple's and cannot be shipped.
- A user who already has connections can run the wizard from the CassoLink
  menu to add another Apple.
