# Feature Specification: Wizardry Character Editor

**Feature Branch**: `061-wizardry-character-editor`
**Created**: 2026-12-19
**Status**: Draft
**Input**: User description: "Button on the preview of a Wizardry scenario disk's characters that opens a character editor dialog. The dialog edits each character's password, status, gold, level, hit points, and age, and writes the changes back to the disk image."

## Clarifications

### Session 2026-12-19

- Q: Should the editor offer Lost characters, including deleted ones? → A: Yes. Lost records with a name are listed in a separate group, and setting a living status restores one. Deleted and lost characters both have status Lost, so both are offered.
- Q: Should the in-maze flag be editable? → A: Yes, through two actions: "Return to town" clears it, and "Join party" copies it with the maze location of a chosen party member who is out in the maze. Check in the game what else needs resetting for each.
- Q: Which fields beyond the original list are editable? → A: Alignment (limited to the alignments valid for the class), experience, and the six attributes. Race and class are read-only in the first release, since equipment and spells depend on them. Items and spells are out of scope for the first release.
- Q: Is Wizardry V included? → A: Yes. A test save made in Casso confirms that `PLAYER.DATA` stores passwords as plain text, in upper case, and that a deleted character keeps its record.
- Q: Is Wizardry IV included? → A: Yes, as an editor for saved games. Wizardry IV has no roster, only Werdna in each of eight save slots. Four saves made in the game confirm the slot's layout (research.md R-015). A slot never saved to is the starting Werdna at level 0 and is free. A new game saved at once has the same values and is also listed as free.

### Session 2026-12-20

- Q: Should level be edited directly? → A: No. Level changes only through a Level dialog driven by experience, so level, hit points, spell points, and spells stay consistent with each other, as the game keeps them.
- Q: Where do spell points appear? → A: For the selected character only, as the game's character screen shows them: one line each for mage and priest, current over most for each of the seven spell levels.
- Q: How are spells shown? → A: A grid of the casts for each spell level, and one line with the number of known spells and a list of them. The meanings, rolls, and effects are in the Spell book. A Spell book button opens the full spell list of the game with every detail, and the known spells checked.
- Q: Should derived abilities show? → A: Yes, read-only: swings per round, and the class abilities that depend on level.
- Q: Does the Level dialog change attributes? → A: Yes. For each level gained, it rolls the game's attribute changes, so the result is what the inn could produce. For each level removed below the starting level, it applies a decline. Each attribute shows its change from the starting value as +n or -n, in the theme's good and bad colors, and can be overridden.
- Q: Can changes to one character be undone? → A: Yes. Undo changes returns the selected character to the values on the disk, even after visiting other characters.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Recover or clear a forgotten password (Priority: P1)

An owner of an old Wizardry scenario disk has characters whose passwords they no longer remember. They select `SCENARIO.DATA` in Casso Explorer, click "Edit characters...", pick a character, and choose Show to read the password, or Clear to remove it. After OK, the game accepts the character with no password.

**Why this priority**: Recovering access to old characters is the request that started the feature.

**Independent Test**: Open the editor on a scenario disk image with a password-protected character, show the password, and compare it with the bytes on the disk. Clear it, choose OK, and confirm the record on the image has an empty password and the game accepts Return alone at the password prompt.

**Acceptance Scenarios**:

1. **Given** a character with a password, **When** the editor opens, **Then** the password field shows masked characters, not the password.
2. **Given** a masked password, **When** the user turns on Show, **Then** the field shows the password as stored on the disk.
3. **Given** a character with a password, **When** the user chooses Clear and then OK, **Then** the record on the disk image has an empty password and every other byte of the file is identical to the original.
4. **Given** a typed new password, **When** the user chooses OK, **Then** the record contains the new password as the game reads it from the keyboard, at most 15 characters.

---

### User Story 2 - Edit a character's stats (Priority: P2)

The user revives a dead character, gives one more gold, raises an attribute, or fixes a character aged by a bad rest. They change the fields in the dialog and choose OK. The preview then shows the new values.

**Why this priority**: The same dialog and write path serve every field; passwords alone would leave the obvious next request undone.

**Independent Test**: Change each editable field on one character, choose OK, and confirm the preview and a fresh decode of the file show the new values, with the other characters' records identical.

**Acceptance Scenarios**:

1. **Given** a dead character, **When** the user sets the status to OK and chooses OK, **Then** the preview shows the character as OK.
2. **Given** hit points left greater than the new most, **When** the user tries to choose OK, **Then** the dialog marks the field as invalid and doesn't write.
3. **Given** a Good Lord, **When** the user opens the alignment list, **Then** Good is the only choice.
4. **Given** an equipped item restricted by alignment, **When** the user changes the alignment, **Then** the dialog shows a warning that names the item.
5. **Given** changes to several characters, **When** the user chooses Cancel and then Discard, **Then** the disk image is not modified.
6. **Given** changes to three characters, **When** the user presses Esc, **Then** a message box appears with the text "Discard changes to 3 characters?", and Keep editing returns to the dialog with the changes in place.
7. **Given** a Good Ninja on the disk, **When** the user changes the password and chooses OK, **Then** the record is written and the alignment is Good.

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

**Independent Test**: Return an out character to town and confirm the game lists it in the Castle as in town. Join a town character to an out party and confirm the game puts it in a party: by a restart of that party in Wizardry V, or when the next party reaches the square in Wizardry I, II, and III.

**Acceptance Scenarios**:

1. **Given** a character out in the maze, **When** the user chooses Return to town and OK, **Then** the record's in-maze flag and maze location are clear, and the preview shows its status.
2. **Given** a character in town and a party member out in the maze, **When** the user chooses Join party, picks that member's party, and chooses OK in both dialogs, **Then** the record's in-maze flag and maze location match the party's. The flag is clear for a dead party.
3. **Given** no character out in the maze, **When** the dialog opens, **Then** Join party is disabled.
4. **Given** parties on two squares, **When** the Join party dialog opens, **Then** it lists each party with its members and location, and a map of the selected party's level with its square marked.
5. **Given** a scenario disk, **When** it is previewed, **Then** the roster is followed by a map of every maze level in order, with the party's square marked on its level.

---

### User Story 5 - Know when editing is not possible (Priority: P3)

A user previews `SCENARIO.DATA` on a write-protected image or on a drive reached through CassoLink. The button is grayed out, and its tooltip explains why.

**Why this priority**: Prevents a failed write and a confusing error after the user has made edits.

**Independent Test**: Preview the file on a write-protected image and confirm the button is disabled with an explanatory tooltip.

**Acceptance Scenarios**:

1. **Given** a write-protected image, **When** the preview shows the roster, **Then** "Edit characters..." is disabled and its tooltip states that the disk is write-protected.
2. **Given** a CassoLink drive, **When** the preview shows the roster, **Then** "Edit characters..." is disabled and its tooltip states that editing is available only for disk images.

---

### User Story 6 - Level a character up or down (Priority: P2)

A player wants a character at a higher level without the grind, or wants to undo a level drain. They choose "Level up...", drag the experience slider, and watch the level, hit points, spell points, and new spells follow as the game would set them at the inn.

**Why this priority**: Level, experience, hit points, and spells only make sense together. Editing one alone leaves a character the game never produces.

**Independent Test**: Open the Level dialog on a level 1 Mage, move the slider to the experience the class needs for level 5, and choose OK. Confirm level 5, hit points within the range the game rolls for level 5, and the spell points from the game's formula, and that the same values appear on the game's character screen.

**Acceptance Scenarios**:

1. **Given** the Level dialog, **When** the experience slider moves, **Then** the level shown is the highest level whose experience requirement, from the scenario's experience table for the class, is met.
2. **Given** a new level, **When** it is shown, **Then** the most hit points are offered within the range the game can roll for that level, class, and vitality, and can be set anywhere in that range.
3. **Given** a new level above the current one, **When** OK is chosen, **Then** spell points are set by the game's formula, and the character learns new spells by the game's rolls, listed in the dialog.
4. **Given** a lower level, **When** OK is chosen, **Then** the highest level reached is kept, as after a level drain in the game.
6. **Given** the slider moves up past a level, **When** the level is gained, **Then** each attribute changes by the game's roll for that level, and its change from the starting value appears as +n or -n in the theme's good or bad color.
7. **Given** the slider moves back down, **When** levels gained in the dialog are removed, **Then** their attribute changes are removed too. **When** it moves below the starting level, **Then** attributes decline for each level removed.
8. **Given** a rolled attribute, **When** the user types or steps a value, **Then** the typed value replaces the roll and stays while the slider moves.
9. **Given** the Reroll button, **When** it is chosen, **Then** the attribute changes and hit points are rolled again for every level gained.
5. **Given** the main dialog, **When** a character is selected, **Then** level is shown read-only, beside the "Level up..." button.

---

### User Story 7 - See spells and class abilities (Priority: P3)

A player wants to know what a character can do: its spell points, the spells it knows and what they do, its swings per round, and its class abilities.

**Why this priority**: The game shows little of this, and the values follow from the record and the rules.

**Independent Test**: Select a Bishop of level 8 and compare the spell points, the spells known, and the swings per round with the game's character screen and the formulas in research.md R-011.

**Acceptance Scenarios**:

1. **Given** a spellcaster, **When** it is selected, **Then** the dialog has a grid with a Mage row and a Priest row of spell points, current over most for spell levels 1 to 7.
2. **Given** a character, **When** it is selected, **Then** a line under the grid has the number of known spells and a list of them. With a spell level selected in the grid, the line lists the spells known at that level.
3. **Given** the Spell book button, **When** it is chosen, **Then** a dialog lists every spell of the game with its full details, with the character's known spells checked.
4. **Given** any character, **When** it is selected, **Then** swings per round and the class abilities that depend on level are shown read-only.

---

### User Story 8 - Undo changes to one character (Priority: P3)

A player has changed several characters and wants to discard the changes to one of them without losing the rest.

**Independent Test**: Change two characters, choose Undo changes on one, and confirm it shows the disk values while the other keeps its changes.

**Acceptance Scenarios**:

1. **Given** a character with unsaved changes, **When** Undo changes is chosen, **Then** every field of that character returns to the value on the disk, and other characters keep their changes.
2. **Given** a character with no unsaved changes, **When** it is selected, **Then** Undo changes is disabled.

---

### User Story 9 - Edit a Wizardry IV saved game (Priority: P3)

A Wizardry IV player refills a saved Werdna's hit points, keys, or summoned groups, or makes a copy of a saved game before a risky move.

**Independent Test**: On a copy of a disk with a saved game, change the gold, and a group's count from 7 to 3, choose OK, and confirm that only those bytes of `WERDNA.DATA` differ.

**Acceptance Scenarios**:

1. **Given** a disk with two saved games, **When** `WERDNA.DATA` is selected, **Then** the preview lists each with the slot number, level, hit points, gold, keys, name, summoned groups, position, and the names of its equipped and carried items, and states that six slots are free.
2. **Given** the editor is open, **When** a saved game's fields are changed and OK is chosen, **Then** only the bytes of those fields change, and a group's name when its count changes between one and more than one.
3. **Given** a saved game with a status other than OK, **When** Restore to health is chosen, **Then** the status is OK and the hit points left equal the most.
4. **Given** a saved game, **When** Copy to slot is chosen with a target slot, **Then** the target has every byte of the saved game with its edits. For a target with a saved game, the dialog states that the copy replaces it, and a message box confirms it first.
5. **Given** a saved game, **When** Free slot is chosen and confirmed, **Then** the slot is the starting Werdna at level 0.

---

### Edge Cases

- A roster with no character records with a name, active or Lost: the button is disabled, with a tooltip stating that the disk has no characters.
- A typed password with characters outside printable ASCII: rejected, since the game reads only keys the keyboard can type.
- A character has an alignment that the Training Grounds don't allow for the class, such as a Good Ninja made by the Thieves Dagger: the pair on the disk is valid, and the alignment list has the class's alignments and the current one.
- A value on the disk is outside the editor's range, such as an attribute of 25 written by another program: the value is valid until it is edited, and the character's other changes can be saved (FR-045).
- Join party when the selected Wizardry V party has a full six characters: OK is disabled in the Join party dialog, and a line under the list states that the party is full.
- Join party in Wizardry I, II, or III when five characters are already in the party's room: OK is disabled, and the line under the list states the reason. Inspect lists only the first five characters in a room (research.md R-005).
- A Wizardry I, II, or III disk saved while a party was active: each member has the in-maze flag and no square, in the castle or in the maze. The location is "In a party".
- The image changes on disk while the dialog is open: OK reports that the file changed and doesn't write.
- The write fails partway: the user sees an error. The image is left as it was before OK.
- A slot not in use: the game fills it with the name `UNSET` and status Lost. It isn't listed, in either group.
- Wizardry V saves the maze location in one word: Return to town clears it, and Join party copies it with the saved party counters (R-013). The location is displayed as the game prints it, the level and the distance east or west and north or south of the castle stairs.
- A Wizardry V level's map and distances are on that level's disk side. When its image isn't in the saved game's folder, the location has the level only, the preview omits that level, and the Join party dialog has a line of text in place of the map.
- Wizardry IV's maze levels are on disk sides B to E. The preview omits a level whose side isn't in the saved game's folder, and has a line with the side to add when a saved game is on that level. The saved games dialog has no map.
- A Wizardry IV disk with no saved game: the button is disabled, with a tooltip stating that the disk has no saved games.
- A Wizardry IV game saved before the first pentagram is at level 0, as a slot never saved to is. The keys, position, facing, and combat fields separate the two (research.md R-015). With a difference in any of them it is listed as a saved game, can be edited, and is replaced only after the question in FR-043. Free slot never copies it. A new game saved at once matches an unused slot in all of them and is listed as free. It has no progress to lose.
- A Wizardry IV slot with a status other than OK: the status is displayed, and Restore to health sets it to OK. The game starts a new game instead of loading such a slot (research.md R-015).
- A Wizardry IV group whose name doesn't match its count, as an earlier build of the editor wrote it: the next edit of that group's count corrects the name. A group without an edit isn't written.
- A Wizardry IV disk with damage to the game's messages: items are listed by number, and the count fields of the summoned groups are disabled. The note states the reason.
- A character whose experience already exceeds its level, such as one that hasn't visited the inn: the Level dialog opens at the current level, and the slider shows the level the experience allows.
- A class with no spells: each cell of the grid is "-", the line under it is "Knows no spells", and the Spell book lists every spell with none checked.
- A disk whose experience table can't be read: the "Level up..." button is disabled, with a tooltip stating why. The other fields can be edited.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The preview of a Wizardry I, II, or III `SCENARIO.DATA` file, a Wizardry V `PLAYER.DATA` file, or a Wizardry IV `WERDNA.DATA` file MUST have an "Edit characters..." button on its toolbar.
- **FR-002**: The button MUST be disabled, with a tooltip stating the reason, when the image is write-protected, the file can't be written, the drive is reached through CassoLink, or no character record has a name.
- **FR-003**: The dialog MUST list every character in use, in disk order, by name, level, and class. Lost records with a name MUST appear in a separate Lost characters group. `UNSET` slots MUST NOT be listed.
- **FR-004**: For the selected character, the dialog MUST edit the name, password, status, alignment, gold, hit points left, hit points most, age in years, and the six attributes. Race, class, level, and experience MUST be read-only; level and experience change through the Level dialog (FR-025). A name MUST have 1 to 15 characters that aren't all spaces, and MUST differ from the name of every other character that isn't Lost. It MUST be written in capitals, as the game types it, except for a name that has a lowercase letter on the disk.
- **FR-005**: The password MUST be masked by default. A Show toggle MUST reveal it, and a Clear button MUST empty it.
- **FR-006**: The password MUST accept at most 15 printable ASCII characters. A new password MUST be stored as the game reads it from the keyboard: as typed for Wizardry I and II, and with letters in upper case for Wizardry III and V (research.md R-002). The field MUST show the converted text as the user types. A password that wasn't edited MUST NOT be converted.
- **FR-007**: Status MUST be chosen from the game's status names read from the scenario file. Lost MUST be a choice only for a character that was Lost when the editor opened. A line under the status MUST state what the status does in the game and what ends it, and it is empty for OK. The dialog MUST be the same size for every status.
- **FR-007a**: Choosing any status except Dead, Ashes, and Lost for a character that was Lost MUST write the same fields as Restore, with the chosen status. The list MUST show a character under Lost characters only while its status is Lost.
- **FR-007b**: In Wizardry I, II, III, and V, changing the status to Dead or Ashes MUST set the hit points left to 0, and the field MUST be read-only for either status. Hit points left on the disk for a dead character MUST NOT change until the status is edited. A change from Dead, Ashes, or Lost to a living status MUST set the hit points left to 1 when they are 0, and the field MUST be editable again.
- **FR-008**: Alignment MUST be chosen only from those valid for the class: Lord Good; Samurai Good or Neutral; Ninja Evil; Thief Neutral or Evil; Bishop Good or Evil; Priest Good or Evil; Fighter and Mage any. The alignment on the disk MUST also be offered, and MUST be valid whatever the class, since the game can make other pairs (research.md R-003).
- **FR-009**: Changing the alignment MUST show a warning that lists each equipped item whose alignment doesn't match, and states what the game does with it, and a warning when the character's party would then mix Good and Evil. The same warning MUST appear after Join party when a Good character joins an Evil member or an Evil character joins a Good one, without a change of alignment. Neutral mixes with either. The warning MUST NOT block OK. On Wizardry III, the warning after a change of alignment MUST also state that alignment decides which parts of the quest the character can reach.
- **FR-010**: Gold and experience MUST accept 0 to 999,999,999,999, the range of the game's three-word amount.
- **FR-011**: Hit points left MUST be 1 to hit points most for a living character, and 0 to hit points most for a Lost one; hit points most MUST be 1 to 9,999. FR-045 has the exception for a value on the disk. Level MUST be 1 to 9,999 in the Level dialog.
- **FR-012**: Each attribute MUST accept 3 to 18, the range the game rolls and allows.
- **FR-013**: Age MUST be edited in whole years from 14 to 99. The weeks past the last whole year MUST be kept.
- **FR-014**: Return to town MUST clear the in-maze flag and the maze location of a character out in the maze, since the game treats either one as out.
- **FR-015**: Join party MUST copy the in-maze flag and the maze location of a party out in the maze to a character in town. In Wizardry V, it MUST copy the maze location and the saved party counters, and clear the active party's flag. The party MUST be chosen in a dialog that lists each party's members and location and has a map of the selected party's level with its square marked. The map MUST have the tooltips, legend, and zoom of the preview's maps. The editor MUST then state that the character is in the party in Wizardry V, or, in Wizardry I, II, and III, that the next party to reach the square picks up the character.
- **FR-015a**: In Wizardry I, II, and III, Join party MUST be declined, with the reason in the dialog, when the room of the party's square already has five characters that Inspect would list.
- **FR-015b**: In Wizardry I, II, and III, a character with the in-maze flag and no maze level MUST be displayed as "In a party" in the preview and in the editor, and MUST be in a separate list group. Return to town MUST clear the flag. A character with a saved square MUST be displayed with its position in the editor.
- **FR-016**: Any other field the game requires for FR-014 and FR-015 MUST be determined by testing in the game before release, and set by the same actions. The awards beside the location MUST NOT be written. In Wizardry III, a character without them can't adventure (research.md R-001).
- **FR-016a**: The dialog and the preview MUST list the character's items by name, read-only, and in the dialog as text and not a Tab stop. There is one list of the equipped items and one of the carried ones, with cursed and unidentified marked (research.md R-010). Only the items in the character's item count are listed or used, since the slots after them can have old data. The items MUST NOT change the size of the dialog or overlap another row: text past the room for it ends in an ellipsis. The full list MUST be available from the keyboard.
- **FR-016b**: The preview of a Wizardry V roster MUST have the status "Out, in the maze" for a character with a square in the maze, except a dead one, and the names of dead characters and ashes in red, as in Wizardry I, II, and III. It MUST NOT have "In a party", since the game clears the active party's flag at the next start (R-013). `PLAYER.DATA` selected inside a disk image MUST have the item names and maps of the disk's preview.
- **FR-017**: The dialog MUST show an invalid field in red with a message, and OK MUST be disabled while any field is invalid.
- **FR-018**: OK MUST write all changed records to the file in one operation. The file MUST stay the same size, and bytes outside the edited fields MUST stay the same, except the combat fields in FR-037.
- **FR-019**: Cancel, Esc, and the close box MUST NOT write. With no unsaved changes, they MUST close the dialog. With unsaved changes, a message box MUST appear first, with the text "Discard changes to 3 characters?", where the number is the count of changed characters, or "Discard changes to 1 character?". Its buttons are Discard, and Keep editing, which is the default and what Esc does.
- **FR-020**: After a successful write, the preview MUST decode the file again and show the new values.
- **FR-021**: If the file changed after the dialog opened, OK MUST report the change and not write.
- **FR-022**: A failed write MUST leave the image as it was before OK and MUST show the error.
- **FR-023**: Every control in the dialog MUST be reachable and operable by keyboard: Tab order through the list and fields, arrow keys in the list, access keys on the buttons, Enter for OK, and Esc for Cancel.
- **FR-024**: The edit logic MUST be testable without a window or a disk, with the write performed through a replaceable interface.
- **FR-025**: A "Level up..." button MUST open a Level dialog with an experience slider, and the resulting level, most hit points, and spell points. Moving the slider MUST set the level from the scenario's experience table for the class: the table's entries for levels 2 to 13, and a fixed step for each level past 13 (research.md R-011). The dialog MUST have a line of instructions at the top.
- **FR-026**: The Level dialog MUST offer most hit points only within the range the game can produce for the level, class, and vitality (R-011). The value MUST default to the current most hit points when that is in range, and otherwise to the nearest end of the range.
- **FR-027**: On OK, the Level dialog MUST set experience, level, most hit points, spell points by the game's formula, and the highest level reached when the new level is greater. Hit points left MUST be limited to the new most.
- **FR-028**: For each level gained, the Level dialog MUST teach spells by the game's rule: in each spell level the character can cast, the first spell when none is known (one at random in Wizardry V), then each unknown spell when a roll of 0 to 29 is below I.Q. for a mage spell or Piety for a priest spell. Wizardry V never teaches ABRIEL. The rolls MUST be stored per level, so the same slider position produces the same spells until Reroll is chosen, which rolls them again with the attributes. The dialog MUST list the spells learned, read-only. A line beside Reroll MUST state what it rolls again.
- **FR-029**: For each level gained, the Level dialog MUST apply the game's attribute changes (R-011), with one stored roll per level, so the same slider position produces the same result until Reroll is chosen. Removing a level gained in the dialog MUST remove its changes. Each level removed below the starting level MUST lower each attribute with the chance the game uses for a gain, never below 3. In Wizardry V, a level below the starting level MUST follow the game's level drain instead: the most hit points drop in proportion, and attributes and spells don't change (research.md R-013). Each attribute's change from the starting value MUST appear as +n or -n in the theme's good or bad color. Each attribute MUST accept an override within 3 to 18 that stays while the slider moves. A Vitality that would fall to 2 MUST stop at 3, with a note that the game would have killed the character of old age.
- **FR-030**: The main dialog MUST display spell points for the selected character in a grid with a Mage row and a Priest row, current over most for spell levels 1 to 7, read-only.
- **FR-031**: The main dialog MUST have a line under the grid with the number of known spells and a list of them. With a cell of the grid selected, the line MUST list the spells known at that spell level.
- **FR-032**: A Spell book button MUST open a dialog listing every spell of the character's game with name, meaning, kind, level, roll, effect, target, and where it can be cast, with the character's known spells checked. Changing a check MUST add or remove the spell, and spell points MUST then follow the game's formula.
- **FR-033**: The main dialog MUST show swings per round and the class abilities that depend on level, read-only, from the formulas in R-011, and in R-013 for Wizardry V.
- **FR-034**: An Undo changes button MUST return every field of the selected character to the disk values, discarding its unsaved changes and keeping other characters' changes. It MUST be disabled when the character has no unsaved changes.
- **FR-035**: Before the first write of a dialog session, a copy of the whole image file MUST be saved beside it, named `<name> backup <date> <time>.<extension>`. If the copy fails, the image MUST NOT be written.

- **FR-036**: The preview of a Wizardry V disk image MUST appear in under half a second in a Debug build once its folder's images are decoded. Those images MUST be decoded on a background thread, once each until a file's size or modification time changes. The roster, the party's line, the legend and the level headings MUST appear before any map is drawn, without waiting for those images. The maps MUST be drawn on a background thread and added level by level under their headings, for Wizardry I to III as well. Once a map's size is known, its space MUST be the size of the map, so the text below doesn't move when the map is added. Selecting another file MUST discard maps not drawn yet, and a map MUST NOT be added to another file's preview. The finished preview MUST have the text, the maps and the tooltips of one made in a single pass.
- **FR-037**: After an edit of the level, Strength, or Luck, OK MUST also write the combat fields the game computes from them: the saving throws, the to-hit bonus, the damage bonus, the swings, and a bare-handed Ninja's armor class (research.md R-014). In Wizardry V, OK MUST also write the armor class, damage dice, range, critical hits, healing, the protection and resistance bits, the two bonuses, the weapon's monster kinds, and the body armor's class, from the equipped and carried items. A field whose rule wasn't confirmed in the game for the character's items MUST be left as on the disk. When the record of an equipped item, or of any item in Wizardry V, can't be read, only the saving throws are written. The combat fields of any other character MUST NOT be written, and a difference between a character's combat fields and the rule MUST NOT cause a warning, since a character the game saved can have old values in them.
- **FR-038**: The preview of a Wizardry I, II, or III roster MUST show each character's age in years, as Wizardry V's does.
- **FR-038c**: The preview of every game MUST show the six attributes of each character or saved game. Below the width of a table, each character of Wizardry I, II, III, and V MUST start with a line of the name in bold, then the alignment, the race, the class, and the level in italics. Each attribute MUST have its value beside its label, and three-letter labels when a character's line doesn't fit.
- **FR-038a**: In the preview of Wizardry I, II, III, and V, every party out in the maze MUST have a line with its place, and its square MUST be marked on the map of its level. With more than one party, the lines and marks MUST be numbered alike, in the order of the Join party dialog's list. The tooltip of a party's square MUST list the members.
- **FR-038b**: A Wizardry V level's map, in the preview and in the Join party dialog, MUST have the level's stairs, darkness, and special squares, with the symbols, legend entries, and tooltip text of Wizardry I to III's maps. Stairs include ladders and ropes. Every other special square has the one symbol. Monster lairs and the squares without teleports MUST NOT be drawn, since their decode isn't verified (research.md R-019).
- **FR-039**: The preview of Wizardry IV's `WERDNA.DATA` MUST list each slot with a saved game, including one saved at level 0: the slot number, name, level, race, class, alignment, status, hit points, age, gold, keys, item count, the three summoned groups with their counts, the position in the game's wording, and the names of its equipped and carried items from the game's messages. It MUST state how many slots are free.
- **FR-039a**: The preview of a Wizardry IV disk MUST have a map of each maze level whose disk side is in the image's folder, in any disk image format, after the save slots, in the order of the number the game displays. A saved game's square MUST be marked with the number of its slot, and its tooltip MUST list every slot on the square. For a level with a saved game and no disk side, a line MUST specify the side to add. The maps MUST be drawn as in FR-036, after the text (research.md R-017).
- **FR-040**: "Edit characters..." MUST be enabled for a `WERDNA.DATA` with a saved game, by the conditions in FR-001. The editor MUST list saved games and free slots in separate groups. A slot is free only when Werdna is at level 0 and the keys, position, facing, and combat fields are those of a slot never saved to (research.md R-015).
- **FR-041**: For a saved game, the editor MUST edit the gold, keys, hit points left and most, mage spell points of each spell level, age, six attributes, the known mage spells, and the count of each summoned group. The status, level, position, items, and the monster of each group are read-only. The name in the record MUST be displayed for each saved game, or the slot number when it is blank. Items MUST be displayed in one list of the equipped and one of the carried, by name from the game's messages, or by number when the messages can't be read or an item has no name in them. Priest spell points MUST be displayed, read-only, only for a slot with some, since Werdna has no priest spells. The Spell book of FR-032 MUST edit the mage spells and MUST NOT list priest spells. Its changes MUST NOT change the spell points. The spells known MUST be listed by their names in the game's messages, or by Wizardry I's names when those can't be read. The full lists of the spells and the items MUST be available from the keyboard. The fields and actions for passwords, race, class, alignment, levels, parties, and the maze don't apply to Wizardry IV.
- **FR-041a**: The game stores a group's name in the singular for one monster and in the plural for more. When an edit changes a count, the group's name MUST be the game's form for the new count, from `ASCII.KRN` on the same disk, written as the game writes it. This also corrects a name that didn't match its count. A group without an edit MUST NOT be written, and a count changed back to the slot's count MUST have the slot's bytes. When the monster names can't be read, the counts of the slot's groups MUST be read-only, with the reason in the dialog.
- **FR-042**: Restore to health MUST set the status to OK and the hit points left to the most. The spell points don't change, since the record has no most for them.
- **FR-043**: Copy to slot MUST copy every byte of the saved game, with its unsaved edits, to a slot chosen in a dialog. The dialog MUST state when the chosen slot has a saved game that the copy replaces, and MUST confirm before replacing it.
- **FR-044**: Free slot MUST replace the slot with the starting Werdna, after a confirmation. The bytes MUST be from a slot of the same disk that was never saved to, or from an embedded starting record on a disk without one.
- **FR-045**: In every game, a value MUST be valid when it is in its range or equal to the value on the disk. Wizardry IV's ranges are in R-015. The hit points left are checked again when the most hit points change. FR-041a also limits a group's count. The write, the backup copy, and Undo changes follow FR-018, FR-034, and FR-035, and the discard question counts saved games.
- **FR-046**: The editor and the preview MUST display the awards of a Wizardry I, II, or III character, and the marks and deaths of a Wizardry V character, read-only. Each award MUST have the game's letter and its meaning, or its bit number when the meaning isn't known (research.md R-018). The preview has no awards line for a character without one. For a Wizardry III character without the descendant mark, the editor MUST display a warning that the character can't join a party in the tavern. The warning MUST NOT block OK.

### Key Entities

- **Character record**: one 208-byte record in the character zone of `SCENARIO.DATA`, or one 246-byte record of Wizardry V's `PLAYER.DATA`, with different offsets (research.md R-010). It contains the name and password (each a Pascal string of up to 15 characters), the in-maze flag, race, class, alignment, status, age in weeks, the six attributes, gold, items, experience, level, hit points left and most, and the maze location (x, y, and level).
- **Character edit**: the editable fields of one record, its index in the zone, whether it is Lost, and whether any field differs from the disk.
- **Roster edit session**: the file's bytes as read when the dialog opened, the edits, and their validity.
- **Save slot**: one 512-byte block of Wizardry IV's `WERDNA.DATA`: Werdna in the Wizardry I record's layout with the keys in place of the experience, three summoned groups, and the position (research.md R-015).
- **Spell**: one entry of a game's spell table: index in the known-spells bits, name, meaning, kind (mage or priest), spell level, roll, effect, target, and where it can be cast.
- **Level plan**: the experience, level, most hit points, spell points, and spells the Level dialog would set, with the hit point range for the level.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A user recovers a character's password in under 30 seconds from selecting `SCENARIO.DATA`.
- **SC-002**: After a cleared password, the game accepts the character on the first try. The game displays the password prompt for a character with no password, and Return alone is accepted.
- **SC-003**: After any edit, every byte outside the edited fields of the edited records, and the combat fields in FR-037, is identical to the original file.
- **SC-004**: A restored Lost character and a character returned to town appear in the game's Training Grounds roster on the first boot after the edit.
- **SC-005**: Every dialog action can be done without a mouse.
- **SC-006**: No write occurs on Cancel, on invalid input, or when the file changed underneath the dialog.
- **SC-007**: After a level change, the level, most hit points, spell points, and spells set in the Level dialog appear on the game's character screen, and the next inn visit raises the level only when experience allows.

## Assumptions

- Passwords are stored as plain Pascal strings at offset 16 of each record. This was confirmed on Wizardry I, II, and III disks and a Wizardry V test save.
- The password entry of Wizardry I and II takes any key as typed. Wizardry III and V convert letters to upper case. An Apple II Plus keyboard types only upper case.
- A deleted character's record keeps its name and stats until a new character reuses the slot, so restoring it brings back the character as it was.
- The class and alignment rules in FR-008 are from the Wizardry I source (research.md R-003). Wizardry II and III are assumed to have the same rules.
- Writing goes through the existing Apple Pascal file writer as a same-size rewrite. Copy-protected WOZ images accept the write, since only the file's data sectors change. The checks in the game used copies written this way (research.md R-016).
- CassoLink drives are excluded until writes through them are proven for this file.
- Out of scope for the first release: editing race, class, and items. Spells are edited through the Level dialog and the Spell book.
- Wizardry I's rules come from its source (R-011). Wizardry II and III are assumed to match. Wizardry III matched in the game. Wizardry II hasn't been checked, for lack of a usable boot disk and scenario master (research.md R-016). Wizardry V's spell table and rules are from its code (R-013), and planned levels matched the game's sheets.
- Wizardry V's maze location offsets are from the game's code (R-013). They were checked in the game on levels 1 and 2.
