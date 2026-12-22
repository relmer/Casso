# Feature Specification: Ports Tab and Printer Attachment on Its Connector

**Feature Branch**: `060-ports-tab`

**Created**: 2026-12-13

**Status**: Implemented

**Input**: User description: "Ports settings tab for the Apple //c and //c Plus, and printer attachment moved to its connector on every machine."

## Overview

The settings sheet for a slotted machine lists its slots on a Slots tab: one row per slot on the left, and the selected slot's options on the right. The //c and //c Plus have no slots. Their connectors are spread across the sheet instead: the two serial ports are on a Serial ports tab, the disk port has a separate tab, and the printer is attached from the Printing tab.

This feature adds a Ports tab to the //c and //c Plus that works like the Slots tab, with one row per connector on the back of the machine. It also moves the choice of where the ImageWriter II is plugged in to the connector itself, on every machine, so the Printing tab covers only how printed pages look and sound.

Each connector is independent. The ImageWriter II can be attached to more than one, and every connector that has it prints to the same paper.

## Clarifications

### Session 2026-12-16

- Q: On the Ports tab, is a serial port's device dropdown in the left row or in the right pane? → A: In the right pane. The left rows are text summaries.
- Q: Do the //c serial ports get the editable TCP port number the Super Serial Card has? → A: Yes. Spec 047's "TCP connection" device has one. The separate CassoLink entry has a fixed number, 6501 for Port 1 and 6502 for Port 2.
- Q: Which branch is this feature built on? → A: Spec 047's branch, which is built on 035. This feature merges into 047, and 047 ships after 035.
- Q: Does an update attach the ImageWriter II to Port 1 of an existing //c whose connectors were never changed? → A: Yes. A saved configuration that lists its connectors loads as saved.
- Q: Can the ImageWriter II be attached to more than one connector? → A: Yes. Choosing it on one connector doesn't change any other, and all of them print to the same paper and print preview.
- Q: How is the switch to printer mode reported when the ImageWriter II is chosen on a Super Serial Card? → A: No message box. The mode and the attachment are on the same page.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Set up a //c's serial ports on the Ports tab (Priority: P1)

A //c user opens Settings and finds a Ports tab in place of the Serial ports and Disk port tabs. The left side lists "Port 1 (Printer)", "Port 2 (Modem)", and "Disk port", each with its current device as text. When the user selects Port 2, its device dropdown appears on the right. The user picks a host COM port, closes the sheet with OK, and the machine uses that COM port on port 2.

**Why this priority**: The serial ports are the connectors most users change, and they are currently on a different tab from the other connectors.

**Independent Test**: On a //c, open Settings, pick a device for each serial port on the Ports tab, press OK, reopen Settings, and confirm both choices appear and the machine uses them.

**Acceptance Scenarios**:

1. **Given** a //c, **When** the user opens Settings, **Then** the sheet has a Ports tab, no Serial ports tab, and no Disk port tab.
2. **Given** the Ports tab with Port 2 selected, **When** the user picks "TCP port 6502 on this PC" and presses OK, **Then** port 2 is connected to that TCP port on the running machine, with no restart.
3. **Given** the Ports tab, **When** the user opens the Port 1 dropdown and the Port 2 dropdown, **Then** both lists contain the same devices in the same order, and only the number in the CassoLink entry differs.
4. **Given** a //c Plus, **When** the user opens Settings, **Then** the Ports tab has the same three rows and does not list the internal 3.5-inch drive.
5. **Given** Port 2 set to "TCP connection" and listening, **When** the user changes the port number to 7000 and presses OK, **Then** port 2 uses TCP port 7000.

---

### User Story 2 - Attach the ImageWriter II to any connector that can drive it (Priority: P1)

A user attaches the ImageWriter II where it plugs in: on a //c, by choosing it in a serial port's dropdown; on a slotted machine, by choosing it in the Super Serial Card's attachment list or the parallel printer card's details on the Slots tab. It can be attached to more than one connector, and all of them print to the same paper.

**Why this priority**: The printer is the device people attach most often, and today the place to attach it differs from the place every other device is attached.

**Independent Test**: On a //c, choose ImageWriter II on Port 2, press OK, print from software set to port 2, and confirm the page appears in the print preview and that Port 1 has the device it had.

**Acceptance Scenarios**:

1. **Given** a //c with the printer on Port 1, **When** the user chooses ImageWriter II on Port 2, **Then** both ports are set to ImageWriter II, and software that prints to either one prints to the same paper.
2. **Given** a slotted machine with a Super Serial Card, **When** the user selects its slot, **Then** its attachment list includes ImageWriter II.
3. **Given** a slotted machine, **When** the user puts a parallel printer card in a slot, **Then** its details read "Attached: ImageWriter II", and the user can change it to "Nothing".
4. **Given** a slotted machine with the printer on a parallel card, **When** the user chooses ImageWriter II on a Super Serial Card, **Then** the parallel card has the printer too.
5. **Given** a new //c configuration, **When** the user first opens the Ports tab, **Then** Port 1 is set to ImageWriter II and Port 2 to "None".
6. **Given** a Super Serial Card in communications mode, **When** the user chooses ImageWriter II, **Then** the mode on the same page changes to printer mode and no message box opens.
7. **Given** Super Serial Cards in slots 1 and 2, **When** the user selects slot 2 and chooses ImageWriter II, **Then** slot 2's card has the printer and slot 1's card has the device it had.

---

### User Story 3 - See and reach the printer's connectors from the Printing tab (Priority: P2)

On the Printing tab, the top reports where the printer is attached, with one line per connector, such as "ImageWriter II on Port 1" or "ImageWriter II on the Super Serial Card in slot 2", or that no printer is attached. Activating a line opens the Ports or Slots tab with that port or slot selected. The rest of the tab (resolution, dot style, and sound) works the same way it does today.

**Why this priority**: Users who look for the printer on the Printing tab need to find it, but the line only leads them to the real control.

**Independent Test**: With the printer on a Super Serial Card in slot 2, open the Printing tab, activate the line with the mouse and again with the keyboard, and confirm each time that the Slots tab opens with slot 2 selected.

**Acceptance Scenarios**:

1. **Given** no printer attached, **When** the user opens the Printing tab, **Then** the line reports that no printer is attached and indicates where to attach one.
2. **Given** a //c with the printer on Port 2, **When** the user activates the line, **Then** the Ports tab opens with Port 2 selected.
3. **Given** the Printing tab, **When** the user looks for a way to choose the printer's connector, **Then** the tab has no such dropdown.
4. **Given** a //c with the printer on both ports, **When** the user opens the Printing tab, **Then** it has a line for each port, and each line opens the Ports tab with that port selected.

---

### User Story 4 - Edit the //c disk port chain on the Ports tab (Priority: P2)

When the user selects "Disk port" on the Ports tab, the right side has the same drive chain editor the Disk port tab had: one row per drive, a Remove button on each, and a row to add a drive. The drives allowed depend on the model, the same as today. The left row summarizes the chain, such as "Disk port: UniDisk 3.5, 5.25-inch drive".

**Why this priority**: The chain editor works today. This story moves it into the new tab.

**Independent Test**: On a //c Plus, add an Apple 3.5 Drive and two 5.25-inch drives on the Ports tab, press OK, and confirm the machine has those drives and that the left row lists them.

**Acceptance Scenarios**:

1. **Given** a //c, **When** the user adds drives on the Disk port row, **Then** one 5.25-inch drive and any number of UniDisk 3.5 drives up to the chain limit are allowed, and the Apple 3.5 Drive is not offered.
2. **Given** a //c Plus, **When** the user adds drives, **Then** up to two 5.25-inch drives and one Apple 3.5 Drive are allowed, plus UniDisk 3.5 drives up to the chain limit.
3. **Given** a chain change, **When** the user looks at the left list, **Then** the Disk port row lists the drives in chain order, or "Empty" when there are none.

---

### User Story 5 - Use the Ports tab from the keyboard alone (Priority: P1)

A keyboard user tabs through the Ports tab the same way as the Slots tab: Tab moves down the port rows, and after the selected row it moves through that row's options before going on to the next row.

**Why this priority**: All Casso UI must be keyboard accessible.

**Independent Test**: Open the Ports tab and the Slots tab with no mouse, and use Tab and the arrow keys to change every control on each, including the printer lines on the Printing tab.

**Acceptance Scenarios**:

1. **Given** the Ports tab with focus on Port 1, **When** the user presses Tab, **Then** focus moves through Port 1's options and then to Port 2, which becomes the selected row.
2. **Given** the Disk port row selected, **When** the user presses Tab, **Then** every row's dropdown and Remove button in the chain editor is reachable in order.
3. **Given** focus on a port row, **When** the user presses the Down or Up arrow key, **Then** the next or previous row is selected.

### Edge Cases

- A saved //c configuration has the printer on Port 2 and nothing on Port 1. It loads as saved.
- A //c configuration with no saved connector change gets the ImageWriter II on Port 1 after the update. One with any saved connector change, the disk port included, loads as saved.
- A saved configuration has a serial device that is no longer offered, such as a COM port the host no longer has. The list has it as the current choice, marked as not present.
- The user removes or replaces a slot card the printer is attached to. The Printing tab no longer has a line for it.
- The user turns off a slot card the printer is attached to. The card's attachment stays set, and the Printing tab has no line for the card while it is off.
- The user changes a Super Serial Card out of printer mode while the ImageWriter II is attached to it. The attachment on the same page changes to "None", with a note about the reason.
- The user replaces the ImageWriter II on a Super Serial Card with another device. If choosing the printer changed the card's mode, the earlier mode is restored, unless the user changed the mode since.
- Two connectors are set to the same TCP port number. The second one can't open it, and the machine reports that in an infobar, as spec 047 does for any connection that fails.
- The user switches the sheet from a //c to a slotted machine while editing. The Ports tab is replaced by the Slots tab, and the Printing tab's lines follow the staged machine.
- A machine has no connector that can drive the printer, such as an Apple II with no serial or parallel card. The Printing tab line reports that no printer is attached and opens the Slots tab.
- The user cancels the sheet after changing connectors. Every connector returns to its previous device.
- A configuration saved with the printer on more than one connector is opened in an earlier version. That version attaches the printer to the first of them.
- A later feature adds a serial device. It appears in both //c ports' lists and the Super Serial Card's list with no change to this feature's rules.

## Requirements *(mandatory)*

### Functional Requirements

**Ports tab**

- **FR-001**: On the //c and //c Plus, the settings sheet MUST include a Ports tab and MUST NOT include the Serial ports tab or the Disk port tab.
- **FR-002**: The Ports tab MUST list "Port 1 (Printer)", "Port 2 (Modem)", and "Disk port" in that order on the left, each with its current choice as text, and MUST display the selected row's options on the right, with the same layout and selection as the Slots tab.
- **FR-003**: The Ports tab MUST NOT list the game port or the //c Plus internal 3.5-inch drive.
- **FR-004**: The settings sheet for a machine with slots MUST NOT include a Ports tab.

**Serial ports**

- **FR-005**: Port 1 and Port 2 MUST offer the same devices in the same order: those of spec 047, the ImageWriter II, and every serial device a later feature adds.
- **FR-006**: No behavior may differ between Port 1 and Port 2 except the row label, the default for a new configuration, the number of the CassoLink TCP port (6501 and 6502), and the ImageWriter II's note. On Port 2 the note adds that the port doesn't add a line feed after each line, so lines print over each other unless the software turns line feeds on.
- **FR-007**: A new //c or //c Plus configuration MUST attach the ImageWriter II to Port 1 and set Port 2 to "None". An existing configuration with no saved connector change MUST get the same default.
- **FR-008**: A serial port's detail pane MUST contain the device dropdown, a note on the chosen device, and every option spec 047 has for that device, including an editable TCP port number.
- **FR-009**: Changing a serial port's device or the printer's attachment MUST take effect on the running machine when the sheet closes with OK, with no restart.

**Disk port**

- **FR-010**: The Disk port row's detail pane MUST provide the drive chain editor of the former Disk port tab, with its add, remove, change, and sort behavior. A chain change takes effect with the machine rebuild it causes today.
- **FR-011**: The drives the chain accepts MUST follow the model's rules: on a //c, one 5.25-inch drive and UniDisk 3.5 drives; on a //c Plus, up to two 5.25-inch drives, one Apple 3.5 Drive, and UniDisk 3.5 drives; on both, no more drives in total than the chain limit.
- **FR-012**: The Disk port row MUST list its drives in chain order with the labels the chain editor has, or "Empty" when there are none.

**Printer attachment**

- **FR-013**: The ImageWriter II MUST be attachable to more than one connector of a machine at once. Choosing a device on one connector MUST NOT change the device on any other. All connectors with the printer MUST print to the same paper and print preview.
- **FR-014**: The Super Serial Card's attachment list on the Slots tab MUST include ImageWriter II. Choosing it MUST set the card to printer mode with no message box, and the pane MUST have a note that the printer requires printer mode.
- **FR-015**: The parallel printer card MUST have a detail pane on the Slots tab with an "Attached" choice of ImageWriter II or Nothing. A parallel card put in a slot MUST start with ImageWriter II.
- **FR-016**: The Printing tab MUST NOT offer a choice of connector. Its top MUST have one line for each connector the printer is attached to, or one line that reports that none is.
- **FR-017**: Activating one of those lines by mouse or keyboard MUST open the Ports or Slots tab with that connector's row selected. With no printer attached, the line MUST open the tab where one can be attached.
- **FR-018**: The Printing tab's resolution, dot style, sound, and Restore defaults controls MUST work the same way they do today, with or without a printer attached.
- **FR-022**: With more than one Super Serial Card, the Slots tab MUST edit the switches and the attachment of the card in the selected slot, and OK MUST apply them to that card.

**Shared**

- **FR-019**: The Slots tab and the Ports tab MUST share one implementation of the row list, the Tab order through the selected row's options, and the detail panel, so a fix to one applies to both.
- **FR-020**: Saved configurations from earlier versions that list a connector MUST load with the same device on it, and configurations saved by this version MUST load in earlier versions that read the same fields.
- **FR-021**: Every control this feature adds or moves MUST be reachable and operable by keyboard alone, and Cancel MUST undo every change this feature makes.

### Key Entities

- **Connector**: A place a device plugs into: a //c serial port, the //c disk port, or a slot card's serial or parallel connector. Each has a label, a list of devices it accepts, and the device attached to it.
- **Serial device**: What a serial connector is attached to: nothing, the ImageWriter II, one of spec 047's devices, or a device a later feature adds.
- **Disk port chain**: The ordered drives on a //c disk port, with limits per drive kind that depend on the model.
- **Printer attachments**: The connectors, if any, that have the ImageWriter II. They all print to the machine's one paper.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every //c and //c Plus connector setting is on one tab. A user can change any of them without visiting a second tab.
- **SC-002**: A user can attach the printer on any machine from the connector it plugs into, in three or fewer actions after the tab is open.
- **SC-003**: Every control on the Ports tab, the Slots tab, and the Printing tab is operable with the keyboard alone.
- **SC-004**: Every saved configuration from the previous release that lists a connector loads with the identical device on it.
- **SC-005**: Software that prints to either //c serial port produces the same printed page when the ImageWriter II is attached to that port, whether or not the other port has it too.
- **SC-006**: No edit to one connector changes the device on another connector.

## Assumptions

- The saved settings format already supports the printer on any connector, so no field is added to it.
- Bytes from several connectors are printed in the order they arrive. Software that prints to two connectors at the same moment mixes its output, as it would through a shared printer.
- The printer receives bytes from the serial port without timing the serial line, so a baud rate mismatch between the port and the printer's real switch settings does not garble output in Casso. This feature does not emulate that mismatch.
- The //c ROM's port 1 and port 2 differ only in their power-up mode and line settings. Both are the same serial hardware, so a printer on Port 2 works once the software sets that port up.
- This feature is built on spec 047's branch and ships with it, after spec 035.
- The Port 1 and Port 2 labels follow the printer and modem icons on the //c back panel.
- Separate paper and a separate print preview for each connector are out of scope.
