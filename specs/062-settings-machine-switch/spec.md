# Feature Specification: Settings Follow the Picked Machine

**Feature Branch**: `062-settings-machine-switch`

**Created**: 2026-12-21

**Status**: Draft

**Input**: User description: "Settings window: picking a machine on the Machine tab loads that machine's settings into every per-machine tab. Today, picking another machine on the Machine tab only stages the switch for OK (\"OK (switch machine)\"), and every other tab keeps showing the running machine's settings. New behavior: picking a machine loads that machine's config, with the user's saved changes, into the staged state and rebuilds every per-machine tab (Slots or Ports, Printing, Storage, the Machine tab's device list). One staged copy is kept per machine visited, so switching back restores unsaved edits. Cancel discards all of them. OK saves each visited machine's edits and switches to the picked machine, with the existing Wayback \"discards history\" prompt. Machine-independent tabs (Theme, CRT effects, Screenshots, print quality) don't change."

## Terms

- **Running machine**: the machine Casso is emulating while the Settings window is open.
- **Picked machine**: the machine selected in the Machine tab's machine list. When the window opens, the picked machine is the running machine.
- **Machine list**: the Machine tab's drop-down list of machines.
- **Visited machine**: a machine that has been the picked machine at any time since the window opened. The running machine is always a visited machine.
- **Staged settings**: a visited machine's settings as edited in the window and not yet saved.
- **Per-machine setting**: a setting saved with one machine: its cards and slots, built-in ports, devices, drives, printer connection, speed, and monitor type.
- **Machine-independent setting**: a setting saved once for every machine: theme, CRT effect values, screenshots, print quality and printer sound, controller profiles, and the General tab.

## Clarifications

### Session 2026-12-21

- Q: When the user edits machine A, picks machine B, and clicks OK, are A's unsaved edits saved too? → A: Yes. OK saves every visited machine's edits, then switches to the picked machine.
- Q: Settings has no Apply button. What do the edits that take effect before OK (monitor type preview, drive sound test) do while another machine is picked? → A: The running machine previews the picked machine's monitor type and drive sounds. Picking the running machine again or Cancel reverts the preview.
- Q: Does the Controllers tab follow the picked machine? → A: No. It stays with the running machine.
- Q: Does the machine list mark machines that have unsaved edits? → A: Yes, with a marker such as an asterisk until OK or Cancel.
- Owner review, 2026-12-21: the mark is "(unsaved)", not an asterisk, and the window title includes the picked machine and whether it is running (FR-028).
- Owner walk, 2026-12-21: the machine list marks the running machine (FR-029), and a pick updates the tabs without a flicker (FR-030).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - See the picked machine's settings on every tab (Priority: P1)

A user running an Apple //e opens Settings and picks the Apple //c on the Machine tab. Today the Slots, Storage, and Printing tabs go on showing the //e, so the user can't look at or change the //c's settings until after the switch. With this feature, picking the //c fills every per-machine tab with the //c's settings, including the changes the user saved for the //c earlier: the Slots tab is replaced by the Ports tab, the Machine tab's device list is the //c's, and Storage and Printing show the //c's drives and printer connection.

**Why this priority**: This is the whole point of the change. The other stories depend on it.

**Independent Test**: Open Settings on one machine, pick each other machine in turn, and compare every per-machine tab with what Settings shows when that machine is the running one.

**Acceptance Scenarios**:

1. **Given** the //e is running and Settings is open, **When** the user picks the //c, **then** the Ports tab appears, the Slots tab is removed, and the Machine tab's device list, Storage tab, and Printing tab show the //c's settings.
2. **Given** the user earlier saved a change for the //c (for example, a second drive on the disk port), **When** the user picks the //c while the //e is running, **then** the tabs show that saved change, not the //c's shipped defaults.
3. **Given** the //c is picked while the //e is running, **When** the user picks the //e again, **then** the Slots tab returns, the Ports tab is removed, and every per-machine tab shows the //e's settings.
4. **Given** any machine is picked, **When** the user looks at the Theme, Screenshots, General, or Controllers tab, or the print quality and printer sound settings, **then** those show the values they had ahead of the pick.
5. **Given** a machine is picked with the keyboard (arrow keys in the machine list), **When** the tabs are rebuilt, **then** focus stays in the machine list, and Tab moves focus through every control of the rebuilt tabs in reading order.

---

### User Story 2 - Edit more than one machine before OK (Priority: P1)

A user changes a card on the //e's Slots tab, picks the //c to check its serial ports, changes one, then picks the //e again. The //e's card change is there as they left it, unsaved. Picking the //c again shows the serial port change. Nothing has been written to disk yet.

**Why this priority**: Without it, picking another machine would throw away unsaved edits, which makes the first story unsafe to use.

**Independent Test**: Edit a per-machine setting on two machines, pick back and forth between them, and confirm each one shows its unsaved edit every time, each is marked in the machine list, and no settings file changed on disk.

**Acceptance Scenarios**:

1. **Given** the user edited a per-machine setting on machine A, **When** the user picks machine B and then picks A again, **then** A's tabs show the unsaved edit.
2. **Given** unsaved edits exist for machines A and B, **When** the user picks back and forth between them any number of times, **then** each machine shows its edits and nothing is written to disk.
3. **Given** a machine was visited and not edited, **When** the user picks it again, **then** it shows its saved settings.
4. **Given** the user edits a per-machine setting on machine A, **When** the user looks at the machine list, **then** A has "(unsaved)" after its name, and machines without unsaved edits do not.
5. **Given** machine A is marked, **When** the user changes the edited setting back to its saved value, **then** the mark goes away.

---

### User Story 3 - OK saves every visited machine and switches to the picked one (Priority: P1)

The user from Story 2 finishes with the //c picked and clicks OK. The existing switch confirmation appears (the Wayback Machine's "discards history" prompt when it applies). On Yes, the //e's card change and the //c's serial port change are saved, the window closes, and Casso switches to the //c. If the user had clicked Cancel instead, neither edit is saved and the //e goes on running with its settings as they were.

**Why this priority**: The edits from Stories 1 and 2 are worth nothing until they can be saved or discarded predictably.

**Independent Test**: Edit two machines, click OK, and check each machine's saved settings and which machine is running. Repeat with Cancel and confirm nothing was saved and nothing switched.

**Acceptance Scenarios**:

1. **Given** unsaved edits exist for the running machine and for the picked machine, **When** the user clicks OK and confirms the switch, **then** both machines' edits are saved and Casso switches to the picked machine with its edits in effect.
2. **Given** the picked machine is not the running machine, **When** the user clicks OK, **then** the existing switch confirmation appears, including the Wayback Machine's "discards history" text when the running machine has history.
3. **Given** the switch confirmation is showing, **When** the user answers No, **then** the window stays open, every visited machine's staged settings are as they were, and nothing is saved.
4. **Given** unsaved edits exist for several visited machines, **When** the user clicks Cancel, **then** no machine's edits are saved and the running machine and its settings are the ones from when the window opened.
5. **Given** the user edited machine B and then picked the running machine again, **When** the user clicks OK, **then** B's edits are saved, the running machine's edits are saved and applied as they are today, and no switch happens.
6. **Given** the picked machine is not the running machine, **When** the user looks at the OK button and the pending notice, **then** they read "OK (switch machine)" and "Pending. Press OK to switch to the <machine>." as they do today.

---

### User Story 4 - Preview the picked machine's monitor type and drive sounds (Priority: P2)

Some settings take effect before OK: choosing a monitor type changes the emulator's picture right away, and the Storage tab's play buttons sound the drive noises. While another machine is picked, the running machine's picture and sound are the preview for the picked machine's settings. The user picks the //c while the //e runs and the picture changes to the //c's monitor type. Changing the //c's monitor type changes the picture again. Picking the //e again puts the picture back to the //e's staged monitor type, and Cancel puts it back to what it was when the window opened.

**Why this priority**: The first three stories work without it, but the monitor type and drive sound controls would otherwise have nothing to preview on while another machine is picked.

**Independent Test**: With another machine picked, change its monitor type and play its drive sounds, then pick the running machine again and then Cancel, checking the emulator's picture and sound at each step.

**Acceptance Scenarios**:

1. **Given** the running machine and another machine have different monitor types, **When** the user picks the other machine, **then** the emulator's picture changes to the picked machine's monitor type.
2. **Given** another machine is picked, **When** the user changes its monitor type, **then** the emulator's picture changes to match, and the change is staged for the picked machine only.
3. **Given** another machine is picked and its monitor type was changed, **When** the user picks the running machine again, **then** the monitor type control and the picture both go to the running machine's staged value.
4. **Given** another machine is picked, **When** the user clicks a Storage tab play button, **then** the drive sound plays with the picked machine's staged mechanism, levels, and pan.
5. **Given** any sequence of picks and monitor type or drive sound edits, **When** the user clicks Cancel, **then** the running machine's picture and drive sound levels return to what they were when the window opened.
6. **Given** another machine is picked and previewed, **When** the user clicks OK and answers No to the switch confirmation, **then** the window stays open and the preview stays as it was.

---
### Edge Cases

- **A machine's settings can't be read.** When the picked machine's config can't be loaded, the previous machine stays picked, a message with the reason appears, and every staged copy is intact.
- **A machine whose ROMs are not installed.** Picking it loads its settings without downloading anything. The download offer comes at OK, as it does today. After a declined download, the edits are saved, per FR-014.
- **A save fails at OK.** The existing "Settings not saved" notification is posted. A failure for one machine does not stop the other visited machines from being saved.
- **A tab that is open disappears.** A pick is made on the Machine tab, so the tab in view is never the one removed. A later tab change goes only to tabs the picked machine has.
- **A reset-requiring edit on the running machine, then a switch.** The switch confirmation is the one shown. The power cycle warning is not shown as well.
- **The monitor type preview and a switch.** After OK switches machines, the new machine starts with its saved monitor type, so there is no preview to undo.
- **A reset-requiring edit on a machine that is not running.** There is no warning. The edit takes effect the next time that machine starts.
- **A machine's saved settings change on disk while the window is open** (a disk mounted behind the window, the //c's case switches). Those changes are in the running machine's file after the save at OK, as today.
- **Pending download or firmware prompts** (Super Serial Card firmware) raised by an edit on a machine that is not running are the same as for the running machine.

## Requirements *(mandatory)*

### Functional Requirements

**Loading the picked machine**

- **FR-001**: Picking a machine in the Machine tab's list MUST load that machine's settings, made of its shipped defaults with the user's saved changes applied, as the settings every per-machine tab shows and edits.
- **FR-002**: After a pick, every per-machine tab and control MUST show the picked machine: the Machine tab's device list and machine details, the Slots tab or the Ports tab, the Storage tab, the Printing tab's printer connection, the speed setting, and the monitor type.
- **FR-003**: Tabs that depend on the machine MUST appear and disappear for the picked machine by the rules used for the running machine today: Ports for a machine with built-in serial ports, Slots for a machine with slots, Storage for a machine with a drive controller.
- **FR-004**: Machine-independent settings MUST show the same values before and after a pick: theme, CRT effect values, screenshots, print quality and printer sound, controller profiles, and the General tab.
- **FR-005**: A pick MUST NOT write anything to disk or download anything, and MUST NOT change the running machine apart from the previews in FR-020 and FR-021.
- **FR-006**: When the picked machine's settings can't be loaded, the previously picked machine MUST stay picked, with its tabs as they were, and a message MUST report that the machine's settings could not be read.

**One staged copy per visited machine**

- **FR-007**: The staged settings of every visited machine MUST last until OK or Cancel.
- **FR-008**: Picking a visited machine again MUST show its staged settings, including every unsaved edit, exactly as the user left them.
- **FR-009**: Whether a visited machine has unsaved edits MUST be worked out per machine, by comparing its staged settings with the settings it had when it was first loaded in this window.

**OK**

- **FR-010**: OK MUST save the staged settings of every visited machine that has unsaved edits, each to that machine's saved settings.
- **FR-011**: OK MUST switch to the picked machine when it is not the running machine, after the existing switch confirmation, including the Wayback Machine's "discards history" text when it applies.
- **FR-012**: After No in the switch confirmation, the window MUST stay open with every staged copy as it was and nothing saved.
- **FR-013**: When the picked machine is the running machine, OK MUST apply the running machine's edits as it does today, including the power cycle warning for an edit that needs one, and MUST also save the other visited machines' edits.
- **FR-014**: When OK switches machines, the saves MUST be complete before the switch starts, so the picked machine starts with its edits, and the edits are saved even when the user then abandons the switch (declining a ROM download).
- **FR-015**: Edits to a machine that is not running MUST NOT be applied to the running machine at OK. Only the running machine's edits are applied to it, and only when OK does not switch away from it.
- **FR-016**: The OK button's text and the pending notice MUST follow today's rules: "OK (switch machine)" and the switch notice when the picked machine is not the running machine, "OK (power cycle)" and its notice when the picked machine is the running machine and one of its edits needs a power cycle, plain "OK" otherwise.
- **FR-017**: A failed save for one machine MUST be reported with the existing "Settings not saved" notification and MUST NOT stop the saves for the other visited machines.

**Cancel**

- **FR-018**: Cancel MUST discard the staged settings of every visited machine and MUST NOT switch machines.
- **FR-019**: Cancel MUST undo every preview (monitor type, drive sound levels), returning the running machine to its state when the window opened, whichever machine is picked at the time.

**Previews on the running machine**

- **FR-020**: The emulator's picture MUST preview the picked machine's staged monitor type: it changes on a pick and on every monitor type edit, whichever machine is picked.
- **FR-021**: The Storage tab's play buttons MUST sound the drives with the picked machine's staged mechanism, levels, and pan.
- **FR-022**: A preview MUST NOT stage or save anything for a machine other than the picked one. The running machine's staged monitor type and drive sound settings change only while the running machine is picked.
- **FR-023**: Edits other than the monitor type and drive sound previews MUST NOT change the running machine while another machine is picked.
- **FR-024**: Status that Settings reads from the running machine's live devices (for example, a serial port's listening problem) MUST be shown only while the running machine is picked.

**Marking machines with unsaved edits**

- **FR-025**: The Machine tab's machine list MUST mark every visited machine that has unsaved edits, with "(unsaved)" after the machine's name. The mark appears when the first unsaved edit is made and goes away when the machine's staged settings again match its saved settings, and at OK.
- **FR-026**: The mark MUST be part of the list item's text, so it is visible with the keyboard alone and does not change which machine is picked.

**Keyboard access**

- **FR-027**: After a pick, focus MUST stay in the machine list, and Tab and Shift+Tab MUST move focus through every visible, enabled control of every rebuilt tab in reading order.

**Window title**

- **FR-028**: The Settings window's title MUST include the picked machine's name and whether it is the running machine: "Settings for Apple //c (running)" for the running machine and "Settings for Apple //e Enhanced (pending switch)" for any other. The title changes on a pick.

**Machine list and tab strip**

- **FR-029**: The machine list MUST mark the running machine with "(running)" after its name, or "(running, unsaved)" when it has unsaved edits, whichever machine is picked.
- **FR-030**: A pick MUST update the tab strip, the tabs, the OK button, and the title in one repaint, so the strip is never painted partway through the change.

### Key Entities

- **Machine settings document**: one machine's shipped defaults and the user's saved changes for it. Each machine has one; a pick reads it and OK writes it.
- **Staged machine settings**: one visited machine's settings as first loaded in this window and as currently edited. There is one per visited machine.
- **Picked machine**: which visited machine's staged settings the per-machine tabs show and edit.
- **Running machine**: the machine being emulated. OK switches when the picked machine is a different one, and only the running machine's edits are applied live.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: For every machine Casso lists, picking it from any other running machine shows the same per-machine tabs and values that Settings shows when that machine is the running one.
- **SC-002**: A user can change settings on two or more machines and save them all with one OK, without switching machines in between.
- **SC-003**: After any sequence of picks and edits followed by Cancel, no settings file differs from its contents before the window opened, and the running machine's picture and sound are as they were.
- **SC-004**: After any sequence of picks, picking a machine again shows every unsaved edit made to it in this window.
- **SC-005**: A pick shows the picked machine's tabs with no delay a user notices (under a quarter of a second).
- **SC-006**: While another machine is picked, the only changes to the running emulator are the monitor type and drive sound previews, and Cancel undoes both.
- **SC-008**: At any moment, the machines marked in the machine list are exactly the machines whose saved settings OK would change.
- **SC-007**: Every control on every rebuilt tab is reachable and usable from the keyboard after any pick.

## Assumptions

- The Settings window has OK and Cancel and no Apply button. "Apply" in the original request refers to edits that take effect before OK; Story 4 covers them. The Theme tab's "Apply now" is machine-independent and is not part of this feature.
- The speed setting on the Machine tab and the monitor type on the CRT effects tab are saved per machine, so they follow the picked machine even though the request did not list them. The CRT effect values themselves are machine-independent.
- The Controllers tab stays with the running machine, including whether it offers the Joyport: its profiles are machine-independent and its live readouts come from the running machine's controllers.
- The General tab is machine-independent.
- ROM and drive-audio downloads for a machine that isn't installed stay at OK, where they are today. Loading a machine's settings needs only its config, which ships inside Casso.
- A visited machine without unsaved edits has the same saved settings after OK.
- Other places that switch machines (the File menu's machine picker, the startup picker, the command line) do not change.
- The feature builds on the Ports tab from `060-ports-tab`, which is the branch this work is cut from.
