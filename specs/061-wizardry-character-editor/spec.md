# Feature Specification: Wizardry Character Editor

**Feature Branch**: `061-wizardry-character-editor`
**Created**: 2026-12-19
**Status**: Draft
**Input**: User description: "Button on the preview of a Wizardry scenario disk's characters that opens a character editor dialog. The dialog edits each character's password, status, gold, level, hit points, and age, and writes the changes back to the disk image."

## Clarifications

### Session 2026-12-19

- Q: Should the editor offer Lost characters, including deleted ones? → A: Yes. Lost records with a name are listed in a separate group, and setting a living status restores one. Deleted and lost characters both have status Lost, so both are offered.
- Q: Should the in-maze flag be editable? → A: Yes, through two actions: "Return to town" clears it, and "Join party" sets it and copies the maze location of a chosen party member who is out in the maze. Check in the game what else needs resetting for each.
- Q: Which fields beyond the original list are editable? → A: Alignment (limited to the alignments valid for the class), experience, and the six attributes. Race and class are read-only in the first release, since equipment and spells depend on them. Items and spells are out of scope for the first release.
- Q: Is Wizardry V included? → A: Yes. A test save made in Casso confirms that `PLAYER.DATA` stores passwords as plain text, in upper case, and that a deleted character keeps its record.
- Q: Is Wizardry IV included? → A: Deferred until a real saved `WERDNA.DATA` with a saved Werdna is available. Wizardry IV has no roster, only Werdna in each save slot, and every slot on the master disk is the starting Werdna.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Recover or clear a forgotten password (Priority: P1)

An owner of an old Wizardry scenario disk has characters whose passwords they no longer remember. They select `SCENARIO.DATA` in Casso Explorer, click "Edit characters...", pick a character, and choose Show to read the password, or Clear to remove it. After OK, the game accepts the character with no password.

**Why this priority**: Recovering access to old characters is the request that started the feature.

**Independent Test**: Open the editor on a scenario disk image with a password-protected character, show the password, and compare it with the bytes on the disk. Clear it, choose OK, and confirm the record on the image has an empty password and the game enters the character's menu with no password prompt.

**Acceptance Scenarios**:

1. **Given** a character with a password, **When** the editor opens, **Then** the password field shows masked characters, not the password.
2. **Given** a masked password, **When** the user turns on Show, **Then** the field shows the password as stored on the disk.
3. **Given** a character with a password, **When** the user chooses Clear and then OK, **Then** the record on the disk image has an empty password and every other byte of the file is identical to the original.
4. **Given** a typed new password, **When** the user chooses OK, **Then** the record contains the new password as typed, at most 15 characters.

---

### User Story 2 - Edit a character's stats (Priority: P2)

The user revives a dead character, gives one more gold, raises an attribute, or fixes a character aged by a bad rest. They change the fields in the dialog and choose OK. The preview then shows the new values.

**Why this priority**: The same dialog and write path serve every field; passwords alone would leave the obvious next request undone.

**Independent Test**: Change each editable field on one character, choose OK, and confirm the preview and a fresh decode of the file show the new values, with the other characters' records identical.

**Acceptance Scenarios**:

1. **Given** a dead character, **When** the user sets the status to OK and chooses OK, **Then** the preview shows the character as OK.
2. **Given** hit points left greater than the new most, **When** the user tries to choose OK, **Then** the dialog marks the field as invalid and doesn't write.
3. **Given** a Lord, **When** the user opens the alignment list, **Then** Good is the only choice.
4. **Given** an equipped item restricted by alignment, **When** the user changes the alignment, **Then** the dialog shows a warning that names the item.
5. **Given** changes to several characters, **When** the user chooses Cancel, **Then** the disk image is not modified.

---

### User Story 3 - Bring back a lost or deleted character (Priority: P2)

A user deleted a character years ago, or lost one to a failed resurrection. The editor lists it under Lost characters. The user sets its status to OK and chooses OK, and the character is back on the roster.

**Why this priority**: Recovering characters is the purpose of the feature, and a deleted character is often the one most wanted back.

**Independent Test**: On an image with a Lost record that has a name, restore it and confirm the game lists the character in the Training Grounds.

**Acceptance Scenarios**:

1. **Given** a Lost record with a name, **When** the editor opens, **Then** the record is listed in a Lost characters group, apart from the active roster.
2. **Given** a selected Lost character, **When** the user sets a living status and chooses OK, **Then** the preview lists the character on the roster.
3. **Given** a Lost record with an empty name, **When** the editor opens, **Then** the record isn't listed.

---

### User Story 4 - Rescue a character from the maze (Priority: P3)

A party died or never returned, and its members show as out in the maze. The user returns a character to town, or adds a character in town to that party so it can be restarted together.

**Why this priority**: Rescue otherwise means a second party trip to the bodies, but it depends on in-game verification of what the game expects.

**Independent Test**: Return an out character to town and confirm the game lists it in the Castle as in town. Join a town character to an out party and confirm the game's restart of that party includes it.

**Acceptance Scenarios**:

1. **Given** a character out in the maze, **When** the user chooses Return to town and OK, **Then** the record's in-maze flag and maze location are clear, and the preview shows its status.
2. **Given** a character in town and a party member out in the maze, **When** the user chooses Join party, picks that member, and chooses OK, **Then** the record's in-maze flag is set and its maze location matches the chosen member's.
3. **Given** no character out in the maze, **When** the dialog opens, **Then** Join party is disabled.

---

### User Story 5 - Know when editing is not possible (Priority: P3)

A user previews `SCENARIO.DATA` on a write-protected image or on a drive reached through CassoLink. The button is grayed out, and its tooltip explains why.

**Why this priority**: Prevents a failed write and a confusing error after the user has made edits.

**Independent Test**: Preview the file on a write-protected image and confirm the button is disabled with an explanatory tooltip.

**Acceptance Scenarios**:

1. **Given** a write-protected image, **When** the preview shows the roster, **Then** "Edit characters..." is disabled and its tooltip states that the disk is write-protected.
2. **Given** a CassoLink drive, **When** the preview shows the roster, **Then** "Edit characters..." is disabled and its tooltip states that editing is available only for disk images.

---

### Edge Cases

- A roster with no character records with a name, active or Lost: the button is disabled, with a tooltip stating that the disk has no characters.
- A typed password with characters outside printable ASCII: rejected, since the game reads only keys the keyboard can type.
- A character's class makes its current alignment invalid (a record edited elsewhere): the dialog shows the alignment as invalid until a valid one is chosen.
- Join party when the chosen member's party has a full six characters: Join party is disabled for that member, with a tooltip stating that the party is full.
- The image changes on disk while the dialog is open: OK reports that the file changed and doesn't write.
- The write fails partway: the user sees an error. The image is left as it was before OK.
- A Wizardry V slot not in use: the game fills it with the name `UNSET`, password `UNSET`, and status Lost. It isn't listed, in either group.
- Wizardry V's maze fields aren't confirmed: Return to town and Join party are disabled for Wizardry V until a save with an out party confirms them.
- Wizardry IV `WERDNA.DATA`: no button in the first release.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The preview of a Wizardry I, II, or III `SCENARIO.DATA` file, or a Wizardry V `PLAYER.DATA` file, MUST show an "Edit characters..." button at the top right of the preview.
- **FR-002**: The button MUST be disabled, with a tooltip stating the reason, when the image is write-protected, the file can't be written, the drive is reached through CassoLink, or no character record has a name.
- **FR-003**: The dialog MUST list every character in use, in disk order, by name, level, and class. Lost records with a name MUST appear in a separate Lost characters group. Wizardry V `UNSET` slots MUST NOT be listed.
- **FR-004**: For the selected character, the dialog MUST edit the password, status, alignment, gold, experience, level, hit points left, hit points most, age in years, and the six attributes. Race and class MUST be shown read-only.
- **FR-005**: The password MUST be masked by default. A Show toggle MUST reveal it, and a Clear button MUST empty it.
- **FR-006**: The password MUST accept at most 15 printable ASCII characters. It MUST be stored as typed for Wizardry I, II, and III, and in upper case for Wizardry V, as each game stores it.
- **FR-007**: Status MUST be chosen from the game's status names read from the scenario file. Lost MUST be a choice only for a character that is Lost now.
- **FR-008**: Alignment MUST be chosen only from those valid for the class: Lord Good; Samurai Good or Neutral; Ninja Evil; Thief Neutral or Evil; Bishop Good or Evil; Priest Good or Evil; Fighter and Mage any.
- **FR-009**: Changing the alignment MUST show a warning that lists each equipped item whose alignment doesn't match, and a warning when the character's out party would then mix Good and Evil. On Wizardry III, the warning MUST also state that alignment decides which parts of the quest the character can reach.
- **FR-010**: Gold and experience MUST accept 0 to 999,999,999,999, the range of the game's three-word amount.
- **FR-011**: Level MUST accept 1 to 9,999; hit points left MUST be 0 to hit points most; hit points most MUST be 1 to 9,999.
- **FR-012**: Each attribute MUST accept 3 to 18, the range the game rolls and allows.
- **FR-013**: Age MUST be edited in whole years from 14 to 99. The weeks past the last whole year MUST be kept.
- **FR-014**: Return to town MUST clear the in-maze flag and the maze location of a character out in the maze, since the game treats either one as out.
- **FR-015**: Join party MUST copy the in-maze flag and the maze location of a chosen member who is out in the maze to a character in town. The dialog MUST state how that game picks the character up: by restarting the out party, or, in Wizardry I, when the next party reaches the square.
- **FR-016**: Any other field the game requires for FR-014 and FR-015 MUST be determined by testing in the game before release, and set by the same actions.
- **FR-017**: The dialog MUST show an invalid field in red with a message, and OK MUST be disabled while any field is invalid.
- **FR-018**: OK MUST write all changed records to the file in one operation. The file MUST stay the same size, and bytes outside the edited fields MUST stay the same.
- **FR-019**: Cancel, Esc, and closing the dialog MUST discard every change without writing.
- **FR-020**: After a successful write, the preview MUST decode the file again and show the new values.
- **FR-021**: If the file changed after the dialog opened, OK MUST report the change and not write.
- **FR-022**: A failed write MUST leave the image as it was before OK and MUST show the error.
- **FR-023**: Every control in the dialog MUST be reachable and operable by keyboard: Tab order through the list and fields, arrow keys in the list, access keys on the buttons, Enter for OK, and Esc for Cancel.
- **FR-024**: The edit logic MUST be testable without a window or a disk, with the write performed through a replaceable interface.

### Key Entities

- **Character record**: one 208-byte record in the character zone of `SCENARIO.DATA`, or one 246-byte record of Wizardry V's `PLAYER.DATA`, with different offsets (research.md R-010). It contains the name and password (each a Pascal string of up to 15 characters), the in-maze flag, race, class, alignment, status, age in weeks, the six attributes, gold, items, experience, level, hit points left and most, and the maze location (x, y, and level).
- **Character edit**: the editable fields of one record, its index in the zone, whether it is Lost, and whether any field differs from the disk.
- **Roster edit session**: the file's bytes as read when the dialog opened, the edits, and their validity.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A user recovers a character's password in under 30 seconds from selecting `SCENARIO.DATA`.
- **SC-002**: After a cleared password, the game accepts the character with no password prompt on the first try.
- **SC-003**: After any edit, every byte outside the edited fields of the edited records is identical to the original file.
- **SC-004**: A restored Lost character and a character returned to town appear in the game's Training Grounds roster on the first boot after the edit.
- **SC-005**: Every dialog action can be done without a mouse.
- **SC-006**: No write occurs on Cancel, on invalid input, or when the file changed underneath the dialog.

## Assumptions

- Passwords are stored as plain Pascal strings at offset 16 of each record. This was confirmed on Wizardry I and II captures and a Wizardry V test save; Wizardry III uses the same record as I.
- The game's password entry takes any key, case as typed; an Apple II Plus keyboard types only upper case.
- A deleted character's record keeps its name and stats until a new character reuses the slot, so restoring it brings back the character as it was.
- The class and alignment rules in FR-008 are from the Wizardry I source (research.md R-003). Wizardry II and III are checked in the game during testing.
- Writing goes through the existing Apple Pascal file writer as a same-size rewrite. Copy-protected WOZ images accept the write, since only the file's data sectors change; this is checked on a copy before release.
- CassoLink drives are excluded until writes through them are proven for this file.
- Out of scope for the first release: editing race, class, items, and spells, and Wizardry IV save slots.
- Wizardry V's in-maze flag and maze location offsets are not yet known; the maze actions wait for a save with an out party.
