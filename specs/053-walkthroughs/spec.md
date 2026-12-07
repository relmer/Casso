# Feature Specification: Walkthroughs

**Feature Branch**: `053-walkthroughs`

**Created**: 2026-12-05

**Status**: Draft

**Input**: User description: "When the Disk Inspector opens, a series of
teaching cards introduces its features. Casso Explorer should have the
same, in general: a general walkthrough at first, then walkthroughs for an area or
feature when the user first reaches it, and on demand, a list of walkthrough
topics the user can start. The walkthrough becomes a Dxui feature."

## Clarifications

### Session 2026-12-05

- Q: Should the walkthrough be a Dxui feature? → A: Yes. The card, the
  dimming, the buttons and the keys move into Dxui, and each window supplies
  its steps and where each step's area is (FR-001 to FR-006).
- Q: Only a general walkthrough in Casso Explorer, or one for each area and
  feature too? → A: Both. The general walkthrough opens first; a topic for
  an area or feature opens the first time the user reaches it, and every
  topic can be started from a list (FR-010 to FR-022).
- Q: Should the Options dialog turn automatic topics off and mark every
  topic as not seen? → A: Yes, both (FR-020, FR-021).
- Q: Which cards does the general walkthrough have? → A: No cards for the
  command bar or the file list. The tabs card includes tearing a tab off
  into a new window; the search card includes the syntax for file name and
  text matches; the navigation pane gets a card for the Casso node and one
  for the CassoLink node; the preview pane card includes a disk image's
  thumbnail and its Disk Inspector or Block Inspector view. The CassoLink
  ProDOS virtual drive disk gets a card, and CassoLink gets a separate,
  full walkthrough as a topic (FR-010, FR-011, FR-014).
- Q: What does a new user open to see the walkthrough's features? → A: A
  set of sample disks built from Casso's sources, shipped in the release zip
  and the MSIX, and listed under the Casso node (FR-023 to FR-028).
- Q: Does someone updating from an earlier release see the general
  walkthrough? → A: Yes, once, like a new profile (FR-012).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - A first look at Casso Explorer (Priority: P1)

Someone opens Casso Explorer for the first time. Before they do anything, a
card about the tabs appears beside them, with the rest of the window
dimmed. Next moves the card to the address bar, then search, the Casso node
and the CassoLink node in the navigation pane, the preview pane and the
status bar. The next steps are on what sets Casso Explorer apart from File
Explorer: disk images and archives open like folders, search looks inside
disks, files convert as they are dragged in and out, a disk image's
right-click menu inserts it into Casso or boots it, Find duplicates, Full
Send, the CassoLink ProDOS virtual drive disk, and the Disk Inspector. Done
or Close ends it, and it does not open again by itself.

**Why this priority**: Casso Explorer looks like File Explorer, so a new user
has no reason to suspect what it can do beyond it. The general walkthrough
is the one place every user sees all of it.

**Independent Test**: Start Casso Explorer with a fresh profile folder. The
walkthrough opens; step through to the end; close and reopen Casso Explorer
and confirm it does not open again.

**Acceptance Scenarios**:

1. **Given** a profile in which Casso Explorer has never run, **When** its
   first window opens, **Then** the general walkthrough opens at its first
   step, over that window.
2. **Given** the general walkthrough is open, **When** the user clicks Next,
   presses Right or presses Enter, **Then** the next step appears, and its
   area of the window is outlined and left undimmed.
3. **Given** a step on a concept rather than an area, **When** it appears,
   **Then** the whole window is dimmed and the card is in the middle of it.
4. **Given** the walkthrough is at its last step, **When** the user clicks
   Done, **Then** it closes.
5. **Given** the walkthrough was closed once, by Close, Escape or Done, at
   any step, **When** Casso Explorer opens again, **Then** the general
   walkthrough does not open.

---

### User Story 2 - The Disk Inspector's walkthrough after the move (Priority: P1)

The Disk Inspector's walkthrough moves onto the shared walkthrough. A user
of the inspector sees the same cards, in the same places, with the same
text, buttons and keys.

**Why this priority**: The shared walkthrough has to replace the inspector's
before Casso Explorer can use it, and the inspector's walkthrough has
shipped.

**Independent Test**: A unit test records every drawing call of each step
before the move, and the same test passes after it.

**Acceptance Scenarios**:

1. **Given** the inspector has never opened in this profile, **When** it
   opens on a disk, **Then** its walkthrough opens, as it does today.
2. **Given** any step of the inspector's walkthrough, **When** its drawing
   calls are compared with the same step's before the move, **Then** the
   card's text, position, buttons, outline and dimming match.
3. **Given** the inspector is open on an image file with no drives, **When**
   the user steps to the menus and toolbar step, **Then** its text is
   the version for an image file.
4. **Given** the inspector, **When** the user chooses Help > Walkthrough or
   clicks "?", **Then** the walkthrough opens at its first step.

---

### User Story 3 - A topic the first time the user reaches a feature (Priority: P2)

Someone who finished the general walkthrough opens a disk image for the
first time. A short walkthrough opens on what is new there: the address bar
inside the image, the Apple file types and columns, and Properties. Later,
the first time an Apple connects over CassoLink, a walkthrough on CassoLink
opens; the first time Full Send opens, one on Full Send. Each opens once.

**Why this priority**: The general walkthrough introduces each feature in a
sentence or two, before the user has a use for it. A topic that opens
at the moment the user reaches the feature can go further, and its steps
outline what is on the screen at that moment.

**Independent Test**: With a fresh profile, close the general walkthrough,
then open a disk image: its topic opens. Open a second disk image: no topic
opens.

**Acceptance Scenarios**:

1. **Given** a topic the user has never seen, **When** the user first
   reaches its feature (FR-015), **Then** the topic opens.
2. **Given** a topic the user has seen, **When** the user reaches its
   feature again, **Then** it does not open.
3. **Given** a walkthrough is open, **When** the user reaches another
   topic's feature, **Then** the open walkthrough is not interrupted, and
   the other topic opens after it closes.
4. **Given** a modal dialog is open, **When** a topic's feature is reached,
   **Then** the topic opens after the dialog closes.
5. **Given** the user turned off automatic walkthroughs (FR-020), **When**
   the user first reaches a topic's feature, **Then** the topic does not
   open.

---

### User Story 4 - Choosing a topic from a list (Priority: P2)

Someone wants to see the CassoLink walkthrough again, or one they turned off
before it opened. Help > Walkthroughs lists every topic. Choosing one opens
it at its first step.

**Why this priority**: Without the list, anyone who closes a walkthrough by
mistake can never see it again, and the automatic topics can be turned off.

**Independent Test**: Choose each topic from Help > Walkthroughs and confirm
each opens at its first step, whether or not it was seen.

**Acceptance Scenarios**:

1. **Given** any Casso Explorer window, **When** the user opens Help >
   Walkthroughs, **Then** every topic is listed, the general walkthrough
   first.
2. **Given** the list, **When** the user chooses a topic, **Then** it opens
   at its first step, in that window.
3. **Given** a topic whose feature is not on the screen, such as CassoLink
   with no Apple connected, **When** it is chosen, **Then** it opens, and
   its steps on areas that are not on the screen appear in the middle of the
   window with the whole window dimmed.

---

### User Story 5 - Learning more than a card can tell (Priority: P2)

A card is a few sentences. Search's syntax and CassoLink's setup each take a
page to explain. The user reaches that page from where the question comes up: the
search box's tip, the CassoLink node's menu, and the CassoLink folder before
any connection exists. The page opens in a help window, rendered from
markdown that ships inside Casso Explorer, with no file written to disk.

The CassoLink folder with no connections shows that page in place of an
empty list, with a button for the CassoLink walkthrough and a button to add
a connection.

**Why this priority**: The walkthroughs point at search and CassoLink and
then have nowhere to send the user for the details.

**Independent Test**: Hover over the search box and click Learn more about
search; the help window opens on search. Remove every CassoLink connection
and open the CassoLink folder; the help page and both buttons fill the list's
area. Right-click the CassoLink node and choose Learn more about CassoLink;
the help window opens on CassoLink. Confirm nothing is written to the
temporary folder.

**Acceptance Scenarios**:

1. **Given** the search box is not being typed in, **When** the pointer rests
   on it, **Then** a tip with one short sentence and a "Learn more about
   search" link appears, and the tip stays open while the pointer moves onto
   it.
2. **Given** the search tip is open, **When** the user clicks its link,
   **Then** the help window opens on the search topic.
3. **Given** no CassoLink connections, **When** the user opens the CassoLink
   folder, **Then** the CassoLink help, a "Take the CassoLink tour" button
   and an "Add a CassoLink connection" button fill the list's area.
4. **Given** at least one connection, **When** the user opens the CassoLink
   folder, **Then** the list shows the connections, with no help file row.
5. **Given** the help window is open, **When** another Learn more link is
   clicked, **Then** the same window shows that topic.

### Edge Cases

- A step's area is hidden: the preview pane is turned off, the window is too
  narrow for the navigation pane, or the window is a picker. The step appears
  in the middle of the window with the whole window dimmed, and its text
  includes where to find the area.
- The window is resized, moved to a monitor with another DPI, or changes
  theme while a walkthrough is open: the card and the outline are placed
  again for the step on screen.
- The window is too small for the card beside the area: the card goes in
  the middle of the window, as in the inspector.
- Several Casso Explorer windows are open: the general walkthrough opens in
  the first window only, and a topic opens in the window where its feature
  was reached. Seen topics are shared by all windows.
- Casso Explorer opens as a picker for Casso (spec 049): no walkthrough opens
  by itself. The general walkthrough opens with the first full window.
- The window closes while a walkthrough is open: the walkthrough counts as
  seen.
- Two topics' features are reached at once: they open one after the other,
  in the order they were reached.
- A topic is triggered in a window that is minimized or not in front: the
  topic opens when the window is next activated.
- The general walkthrough has not opened yet (for example, the first window
  was a picker) and the user reaches a topic's feature: the general
  walkthrough opens first, then the topic.

## Requirements *(mandatory)*

### The shared walkthrough

- **FR-001**: The walkthrough MUST be a Dxui widget that any Dxui window can
  use. It MUST contain nothing specific to Casso Explorer, the Disk
  Inspector or Apple II disks.
- **FR-002**: The window MUST supply the steps: for each step, a title, the
  body text, and an area of the window or no area.
- **FR-003**: For each step, the window MUST supply the area's rectangle when
  the step appears and each time the window is laid out. An empty rectangle
  MUST mean the step has no area.
- **FR-004**: The walkthrough MUST draw a card with the step's title, its
  number and the count of steps, the body text, and Close, Back and Next
  buttons; Next MUST read Done on the last step, and Back MUST be disabled
  on the first. It MUST dim the window around the area and outline it in
  the theme's accent color, and with no area it MUST dim the whole window.
- **FR-005**: The card MUST be placed beside the area where it fits, in the
  order right, left, below and above, and otherwise in the middle of the
  window.
- **FR-006**: While the walkthrough is open, every mouse and key event in the
  window MUST go to it. Escape MUST close it, Left MUST step back, and Right
  or Enter MUST step on; Enter on the last step MUST close it.
- **FR-007**: The window MUST receive a call when the walkthrough closes,
  with whether it closed at the last step or before it.
- **FR-008**: The walkthrough MUST use the window's theme, and redraw
  correctly in every theme Casso Explorer and the Disk Inspector offer.

### The Disk Inspector

- **FR-009**: The Disk Inspector's walkthrough (spec 040, FR-153) MUST use
  the shared walkthrough. Its steps, text, layout, keys, first-visit
  opening, Help > Walkthrough command and "?" button MUST look and work as
  they did before the move.

### Casso Explorer's general walkthrough

- **FR-010**: Casso Explorer MUST have a general walkthrough with a step for
  each of these areas of the window, in this order:
  - **The tabs**, including tearing a tab off into a new window.
  - **The address bar**, with Back, Forward and Up, and the path continuing
    inside a disk image.
  - **Search**, including the syntax for matching file names and the syntax
    for matching text inside files.
  - **The Casso node** in the navigation pane.
  - **The CassoLink node** in the navigation pane.
  - **The preview pane**, including a disk image's preview: its boot screen
    thumbnail, the Apples it boots on, and the Disk Inspector or Block
    Inspector view of the disk.
  - **The status bar**.

  The command bar and the file list get no step.
- **FR-011**: After the area steps, the general walkthrough MUST have a step
  for each of: disk images and archives opening like folders; search inside
  disks and archives; dragging files in and out, and how they convert;
  inserting or booting a disk image in Casso from its right-click menu; Find
  duplicates; Full Send; the CassoLink ProDOS virtual drive disk, which
  makes disk images on the PC appear on the Apple as ProDOS drives; and the
  Disk Inspector.
- **FR-012**: The general walkthrough MUST open the first time a full Casso
  Explorer window opens in a profile, after the window is drawn. This
  includes a profile from a release before walkthroughs.
- **FR-013**: Once the general walkthrough has opened and closed, at any
  step and by any means, it MUST NOT open by itself again in that profile.

### Casso Explorer's topics

- **FR-014**: Casso Explorer MUST have these topics, each a separate
  walkthrough:
  - **Inside a disk image**: the address bar inside an image, the Apple
    file types and columns, Apple file properties, and copying files out.
  - **The preview pane**: the monitors and CRT effects, BASIC listings,
    disassembly, documents, saved games, and for a disk image, the boot
    screen thumbnail, the list of Apples it boots on, and the Disk Inspector
    and Block Inspector views.
  - **Search**: searching inside disks, the syntax for file name matches
    and for text matches, the search options, and the results.
  - **CassoLink**, a full walkthrough: the ways to connect an Apple (serial
    cable, Super Serial Card, Uthernet II, cassette ports); sending the
    link program to an Apple with no software on it; the Apple's drives in
    the navigation pane; copying files and whole disks either way;
    copy-protected disks saved as WOZ images; the boot check of each image
    received and the file name it is given; the jobs window; the CassoLink ProDOS virtual
    drive disk; and Full Send.
  - **Full Send**: feeding disks, duplicates, verification, and the
    reports of disks that did not boot.
  - **Storage cards**: initializing a CFFA or A2Pico card, copying images
    onto it, and assigning images to drives.
- **FR-015**: Each topic MUST open by itself the first time the user reaches
  its feature, as follows: Inside a disk image, when a disk image or archive
  is first opened as a folder; The preview pane, when it first previews an
  Apple II file or a disk image; Search, when the first search runs;
  CassoLink, when the CassoLink node is first opened or an Apple first
  connects, whichever comes first; Full Send, when its window first opens; Storage cards,
  when a CFFA or A2Pico card is first opened.
- **FR-016**: A topic that has opened and closed, at any step and by any
  means, MUST NOT open by itself again in that profile.
- **FR-017**: A topic MUST NOT open by itself while another walkthrough is
  open, while a modal dialog is open, or before the general walkthrough has
  opened once. It MUST open when the last of those ends, in the window where
  its feature was reached, if that window is open.
- **FR-018**: A walkthrough MUST NOT open by itself in a picker window.

### On demand

- **FR-019**: Casso Explorer's Help menu MUST have a Walkthroughs item that
  lists the general walkthrough and every topic. Choosing one MUST open it
  at its first step in that window, whether or not it was seen.
- **FR-020**: The Options dialog MUST have a "Show walkthroughs
  automatically" setting, on by default. Off, no topic MUST open by itself;
  the general walkthrough's first-launch opening (FR-012) MUST NOT depend on
  it.
- **FR-021**: The Options dialog MUST have a command that marks every topic
  as not seen, so each opens again the next time its feature is reached.

### Sample disks

- **FR-023**: Casso MUST ship a set of sample disks built only from Casso's
  sources, with no Apple or third-party software on them:
  - **A ProDOS 800K data disk with folders**, not bootable, with Casso's
    "unable to load ProDOS" boot block and no PRODOS or BASIC.SYSTEM: BASIC (an Applesoft program with
    keywords, strings and variables, and an Integer BASIC program), PICTURES
    (hi-res and double hi-res pictures), SOURCE (a Merlin source file),
    PROGRAMS (an assembled binary whose disassembly has labels) and TEXT
    (text files).
  - **A DOS 3.3 140K disk** with files in its catalog and no DOS on its
    tracks 0 to 2. Casso's own boot code on track 0 draws a title screen,
    as `casso-rocks.dsk` does, so the boot screen becomes its thumbnail.
  - **A WOZ disk** with these features for the Disk Inspector: a
    sector with a bad checksum, a written quarter track, a long sync run and
    a stretch of track with timing variation.
  - **A hard disk image** with folders, for the Block Inspector, not
    bootable.
  - **A ZIP archive** containing the ProDOS and DOS 3.3 disks.
  No sample disk contains Apple's DOS, ProDOS, BASIC.SYSTEM, boot blocks or
  any other Apple code.
- **FR-024**: A script MUST build every sample disk from sources in the
  tree, and CI MUST fail when a committed sample disk differs from what its
  sources build.
- **FR-025**: The release zip and the MSIX MUST include the sample disks.
- **FR-026**: The Casso node MUST list a "Sample disks" folder that opens
  the installed sample disks like any folder, so the ZIP and every disk in
  it can be browsed, searched and previewed.
- **FR-027**: A sample disk in a folder Casso Explorer cannot write to, as
  in an MSIX install, MUST open write-protected, with copying out working.
- **FR-028**: Every walkthrough step that refers to something on a disk
  MUST be true of a sample disk, so a new user can open one and see it.

### Help pages

- **FR-029**: Casso Explorer MUST have a help window that renders a help
  topic from markdown compiled into the program: headings, paragraphs,
  bullets, numbered lists, bold, code and links. A link to another topic
  opens that topic in the same window; a web link opens in the browser. One
  help window serves every Casso Explorer window.
- **FR-030**: Help topics MUST include search (every syntax element the
  search accepts, with an example of each), CassoLink, and ADTPro-compatible
  servers.
- **FR-031**: The search box's tip MUST be one short sentence and a "Learn
  more about search" link. The tip MUST stay open while the pointer is over
  it, and clicking the link MUST open the search topic.
- **FR-032**: The CassoLink node's menu MUST have "Learn more about
  CassoLink", and an ADTPro-compatible server's menu MUST have "Learn more
  about ADTPro-compatible servers".
- **FR-033**: The CassoLink folder with no connections MUST show the CassoLink
  topic, a "Take the CassoLink tour" button and an "Add a CassoLink
  connection" button in place of the list.
- **FR-034**: The "What's CassoLink.md" and "What's an ADTPro-compatible
  server.md" rows MUST be removed, and help MUST NOT be written to the
  temporary folder.
- **FR-035**: The CassoLink.dsk row MUST be removed. "Save the CassoLink boot
  disk..." MUST be on the CassoLink node's menu and in the empty state of
  FR-033, for a floppy emulator, a storage card or a disk writer. The
  empty state's help MUST describe the usual path: connect, bootstrap,
  then write a CassoLink floppy over the link.

### Saved state

- **FR-022**: Which of Casso Explorer's walkthroughs were seen, and the
  setting in FR-020, MUST be saved with Casso Explorer's settings and shared
  by all its windows. Topics added in a later release MUST start as not
  seen.

### Key Entities

- **Walkthrough step**: a title, body text, and an area of the window or
  none.
- **Walkthrough topic**: an identifier, the title listed in Help >
  Walkthroughs, its steps, the event that opens it, and whether it was seen.
- **Seen state**: for each topic, whether it was seen, and the "Show
  walkthroughs automatically" setting.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every step of the Disk Inspector's walkthrough draws the same
  rectangles, strings and buttons, at the same positions and in the same
  colors, before and after the move, at 100%, 125% and 150% scale, with
  drives and on an image file.
- **SC-002**: A new user who steps through the general walkthrough sees a
  card on every area of the window listed in FR-010 and every feature listed
  in FR-011.
- **SC-003**: Each of the topics in FR-014 opens by itself exactly once per
  profile with automatic walkthroughs on, and never with them off.
- **SC-004**: Every walkthrough can be started from Help > Walkthroughs in
  two clicks.
- **SC-005**: No card overlaps its step's area, at any window size where the
  card fits beside it, and no card extends past the window's edges at any
  size.

## Assumptions

- Each topic is a walkthrough of a few steps, with the same card and
  controls as the general walkthrough; there is no separate kind of
  one-card tip.
- Help > Walkthroughs is a submenu of topics, not a dialog with a description
  of each topic.
- The Disk Inspector has one walkthrough. Topics for the inspector,
  and moving its walkthrough into a list, are outside this feature.
- The Full Send window and the other dialogs Casso Explorer opens get no
  walkthrough over themselves; the Full Send topic appears over the Casso
  Explorer window that opened Full Send.
- Card text follows the project's prose rules and is reviewed by the owner
  before it ships.
- The walkthrough text is in English only, like the rest of Casso Explorer.
- A "Getting started with CassoLink" wizard, with steps for choosing a
  connection, bootstrapping the Apple and writing a CassoLink floppy, is a
  separate feature that follows this one (owner, 2026-12-07).
