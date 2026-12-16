# Feature Specification: Ports Tab and Printer Attachment on Its Connector

**Feature Branch**: `060-ports-tab`

**Created**: 2026-12-13

**Status**: Draft

**Input**: User description: "Ports settings tab for the Apple //c and //c Plus, and printer attachment moved to its connector on every machine."

## Overview

The settings sheet for a slotted machine lists its slots on a Slots tab: one row per slot on the left, and the selected slot's options on the right. The //c and //c Plus have no slots. Their connectors are spread across the sheet instead: the two serial ports are rows on the Machine tab, the disk port has a separate tab, and the printer is attached from the Printing tab.

This feature adds a Ports tab to the //c and //c Plus that works like the Slots tab, with one row per connector on the back of the machine. It also moves the choice of where the ImageWriter II is plugged in to the connector itself, on every machine, so the Printing tab covers only how printed pages look and sound.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Set up a //c's serial ports on the Ports tab (Priority: P1)

A //c user opens Settings and finds a Ports tab in place of the Disk port tab. The left side lists "Port 1 (Printer)", "Port 2 (Modem)", and "Disk port". When the user selects Port 2, its device dropdown appears on the right. The user picks a host COM port, closes the sheet with OK, and the machine uses that COM port on port 2. The Machine tab no longer has serial port rows.

**Why this priority**: The serial ports are the connectors most users change, and they currently sit on a tab about something else.

**Independent Test**: On a //c, open Settings, pick a device for each serial port on the Ports tab, press OK, reopen Settings, and confirm both choices appear and the machine uses them.

**Acceptance Scenarios**:

1. **Given** a //c, **When** the user opens Settings, **Then** the sheet has a Ports tab, no Disk port tab, and no serial port rows on the Machine tab.
2. **Given** the Ports tab with Port 2 selected, **When** the user picks "TCP" and presses OK, **Then** port 2 is connected to TCP after the machine rebuilds, exactly as the Machine tab row did before.
3. **Given** the Ports tab, **When** the user opens the Port 1 dropdown and the Port 2 dropdown, **Then** both lists contain the same devices in the same order.
4. **Given** a //c Plus, **When** the user opens Settings, **Then** the Ports tab has the same three rows and does not list the internal 3.5-inch drive.

---

### User Story 2 - Attach the ImageWriter II to any connector that can drive it (Priority: P1)

A user attaches the ImageWriter II where it plugs in: on a //c, by choosing it in a serial port's dropdown; on a slotted machine, by choosing it in the Super Serial Card's attachment list or the parallel printer card's details on the Slots tab. Choosing it on a second connector moves it there, because a machine has one printer.

**Why this priority**: The printer is the device people attach most often, and today the place to attach it differs from the place every other device is attached.

**Independent Test**: On a //c, choose ImageWriter II on Port 2, press OK, print from software set to port 2, and confirm the page appears in the print preview. Then choose it on Port 1 and confirm Port 2 is set to "Not connected".

**Acceptance Scenarios**:

1. **Given** a //c with the printer on Port 1, **When** the user chooses ImageWriter II on Port 2, **Then** Port 2 is set to ImageWriter II and Port 1 to "Not connected".
2. **Given** a slotted machine with a Super Serial Card, **When** the user selects its slot, **Then** its attachment list includes ImageWriter II.
3. **Given** a slotted machine, **When** the user puts a parallel printer card in a slot, **Then** its details read "Attached: ImageWriter II", and the user can change it to "Nothing".
4. **Given** a slotted machine with the printer on a parallel card, **When** the user chooses ImageWriter II on a Super Serial Card, **Then** the parallel card is set to "Nothing".
5. **Given** a new //c configuration, **When** the user first opens the Ports tab, **Then** Port 1 is set to ImageWriter II and Port 2 to "Not connected".

---

### User Story 3 - See and reach the printer's connector from the Printing tab (Priority: P2)

On the Printing tab, the top line reports where the printer is attached, such as "ImageWriter II on Port 1" or "ImageWriter II on the Super Serial Card in slot 2", or that no printer is attached. Activating the line opens the Ports or Slots tab with that port or slot selected. The rest of the tab (resolution, dot style, and sound) work the same way they do today.

**Why this priority**: Users who look for the printer on the Printing tab need to find it, but the line only leads them to the real control.

**Independent Test**: With the printer on a Super Serial Card in slot 2, open the Printing tab, activate the line with the mouse and again with the keyboard, and confirm each time that the Slots tab opens with slot 2 selected.

**Acceptance Scenarios**:

1. **Given** no printer attached, **When** the user opens the Printing tab, **Then** the line reports that no printer is attached and indicates where to attach one.
2. **Given** a //c with the printer on Port 2, **When** the user activates the line, **Then** the Ports tab opens with Port 2 selected.
3. **Given** the Printing tab, **When** the user looks for a way to choose the printer's connector, **Then** the tab has no such dropdown.

---

### User Story 4 - Edit the //c disk port chain on the Ports tab (Priority: P2)

When the user selects "Disk port" on the Ports tab, the right side has the same drive chain editor the Disk port tab had: one row per drive, a Remove button on each, and a row to add a drive. The drives allowed depend on the model, the same as today. The left row summarizes the chain, such as "Disk port: UniDisk 3.5, Disk IIc".

**Why this priority**: The chain editor works today. This story moves it into the new tab.

**Independent Test**: On a //c Plus, add an Apple 3.5 Drive and two Disk IIc drives on the Ports tab, press OK, and confirm the machine has those drives and that the left row lists them.

**Acceptance Scenarios**:

1. **Given** a //c, **When** the user adds drives on the Disk port row, **Then** one Disk IIc and any number of UniDisk 3.5 drives up to the chain limit are allowed, and the Apple 3.5 Drive is not offered.
2. **Given** a //c Plus, **When** the user adds drives, **Then** up to two Disk IIc drives and one Apple 3.5 Drive are allowed, plus UniDisk 3.5 drives up to the chain limit.
3. **Given** a chain change, **When** the user returns to the left list, **Then** the Disk port row lists the drives in chain order, or "Empty" when there are none.

---

### User Story 5 - Use the Ports tab from the keyboard alone (Priority: P1)

A keyboard user tabs through the Ports tab the same way as the Slots tab: Tab moves down the port rows, and after the selected row it moves through that row's options before going on to the next row.

**Why this priority**: All Casso UI must be keyboard accessible.

**Independent Test**: Open the Ports tab and the Slots tab with no mouse, and use Tab and the arrow keys to change every control on each, including the printer line on the Printing tab.

**Acceptance Scenarios**:

1. **Given** the Ports tab with focus on Port 1, **When** the user presses Tab, **Then** focus moves through Port 1's options and then to Port 2.
2. **Given** the Disk port row selected, **When** the user presses Tab, **Then** every row's dropdown and Remove button in the chain editor is reachable in order.

### Edge Cases

- A saved //c configuration has the printer on Port 2 and nothing on Port 1. It loads as saved. The Port 1 default applies only to a new configuration.
- A saved configuration has a serial device that is no longer offered, such as a COM port the host no longer has. The dropdown lists it as the current choice, as the Machine tab does today.
- The user removes the slot card the printer is attached to. The printer becomes unattached, and the Printing tab line reports that.
- The user switches the sheet from a //c to a slotted machine while editing. The Ports tab is replaced by the Slots tab, and the printer's connector follows the staged machine.
- A machine has no connector that can drive the printer, such as an Apple II with no serial or parallel card. The Printing tab line reports that no printer is attached and indicates the Slots tab.
- The user cancels the sheet after moving the printer. Both connectors return to their previous devices.
- Spec 047 adds serial devices later. Each device it adds appears in both //c ports' lists and the Super Serial Card's list with no change to this feature's rules.

## Requirements *(mandatory)*

### Functional Requirements

**Ports tab**

- **FR-001**: On the //c and //c Plus, the settings sheet MUST include a Ports tab and MUST NOT include the Disk port tab or the serial port rows on the Machine tab.
- **FR-002**: The Ports tab MUST list "Port 1 (Printer)", "Port 2 (Modem)", and "Disk port" in that order on the left, and MUST display the selected row's options on the right, with the same layout, selection, and display of an unselected row's choice as the Slots tab.
- **FR-003**: The Ports tab MUST NOT list the game port or the //c Plus internal 3.5-inch drive.
- **FR-004**: The settings sheet for a machine with slots MUST NOT include a Ports tab.

**Serial ports**

- **FR-005**: Port 1 and Port 2 MUST offer the identical device list: Not connected, TCP, each host COM port, ImageWriter II, and every serial device a later feature adds.
- **FR-006**: No behavior except the default for a new configuration and the row label may differ between Port 1 and Port 2.
- **FR-007**: A new //c or //c Plus configuration MUST attach the ImageWriter II to Port 1 and set Port 2 to "Not connected".
- **FR-008**: A serial port's detail pane MUST contain the device dropdown and any options of the chosen device that the Machine tab or Printing tab offered before.
- **FR-009**: Changing a serial port's device MUST take effect when the sheet closes with OK, with the machine rebuild the Machine tab row caused before.

**Disk port**

- **FR-010**: The Disk port row's detail pane MUST provide the drive chain editor of the former Disk port tab, with its add, remove, change, and sort behavior.
- **FR-011**: The drives the chain accepts MUST follow the model's rules: on a //c, one Disk IIc and UniDisk 3.5 drives; on a //c Plus, up to two Disk IIc drives, one Apple 3.5 Drive, and UniDisk 3.5 drives; on both, no more drives in total than the chain limit.
- **FR-012**: The Disk port row MUST list its drives in chain order, or "Empty" when there are none.

**Printer attachment**

- **FR-013**: A machine MUST have at most one ImageWriter II attached. Choosing it on a connector MUST set the connector that had it to "Not connected" or "Nothing".
- **FR-014**: The Super Serial Card's attachment list on the Slots tab MUST include ImageWriter II.
- **FR-015**: The parallel printer card MUST have a detail pane on the Slots tab with an "Attached" choice of ImageWriter II or Nothing. A parallel card put in a slot while no printer is attached elsewhere MUST start with ImageWriter II; otherwise it MUST start with Nothing.
- **FR-016**: The Printing tab MUST NOT offer a choice of connector. Its top line MUST report the connector the printer is attached to, or that none is.
- **FR-017**: Activating the Printing tab's top line by mouse or keyboard MUST open the Ports or Slots tab with that connector's row selected. With no printer attached, it MUST open the tab where one can be attached.
- **FR-018**: The Printing tab's resolution, dot style, sound, and Restore defaults controls MUST work the same way they do today.

**Shared**

- **FR-019**: The Slots tab and the Ports tab MUST share one implementation of the row list, the Tab order through the selected row's options, and the detail panel, so a fix to one applies to both.
- **FR-020**: Saved configurations from earlier versions MUST load with the same devices on the same connectors, and configurations saved by this version MUST load in earlier versions that read the same fields.
- **FR-021**: Every control this feature adds or moves MUST be reachable and operable by keyboard alone, and Cancel MUST undo every change this feature makes.

### Key Entities

- **Connector**: A place a device plugs into: a //c serial port, the //c disk port, or a slot card's serial or parallel connector. Each has a label, a list of devices it accepts, and the device attached to it.
- **Serial device**: What a serial connector is attached to: nothing, TCP, a host COM port, the ImageWriter II, or a device a later feature adds.
- **Disk port chain**: The ordered drives on a //c disk port, with limits per drive kind that depend on the model.
- **Printer attachment**: The one connector, if any, that has the ImageWriter II.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every //c and //c Plus connector setting is on one tab. A user can change any of them without visiting a second tab.
- **SC-002**: A user can attach the printer on any machine from the connector it plugs into, in three or fewer actions after opening Settings.
- **SC-003**: Every control on the Ports tab, the Slots tab, and the Printing tab is operable with the keyboard alone.
- **SC-004**: Every saved configuration from the previous release loads with identical devices on identical connectors.
- **SC-005**: Software that prints to either //c serial port produces the same printed page when the ImageWriter II is attached to that port.
- **SC-006**: No machine can end up with the printer attached to two connectors through any sequence of edits.

## Assumptions

- The saved settings format, the staged connector state, and the apply path already support the printer on any connector, so this feature changes which page edits them, not what is stored.
- The printer receives bytes from the serial port without timing the serial line, so a baud rate mismatch between the port and the printer's real switch settings does not garble output in Casso. This feature does not emulate that mismatch.
- The //c ROM's port 1 and port 2 differ only in their power-up mode and line settings. Both are the same serial hardware, so a printer on Port 2 works once the software sets that port up.
- Spec 047's serial devices arrive after spec 035 ships. This feature is designed to accept them and does not depend on them.
- The Port 1 and Port 2 labels follow the printer and modem icons on the //c back panel.
