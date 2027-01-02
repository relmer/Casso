# Feature Specification: Ultima Character Editor

**Feature Branch**: `064-ultima-character-editor`
**Created**: 2026-12-23
**Status**: Implemented
**Input**: User description: "Add the character editor of the Wizardry previews for Ultima (all versions). An Edit characters button on the preview of an Ultima saved game opens a dialog that edits each character and the party's stores, and writes the changes back to the disk image. The Ultima III, IV, and V previews also get the layout of the Wizardry previews, with each attribute's label beside its value."

## Games in scope

| Game | Characters in a saved game |
|------|----------------------------|
| Ultima, the 1981 original | One |
| Ultima I, the 1986 re-release | One |
| Ultima II | One |
| Ultima III | A roster, and a party of up to four from it |
| Ultima IV | A party of up to eight |
| Ultima V | A roster, and a party of up to six from it |

"Ultima I" below means both releases unless one is specified. The file formats, the fields already decoded, and the open research items are in [survey.md](survey.md).

## Clarifications

### Session 2026-12-23

- Q: Should the editor have an action that moves a stranded party to a safe place? → A: Yes. "Seems like a good idea...? There must be other ultima (and wizardry) character/save editors to draw from." The action is in each game where research and a check in the game find a safe location. Published save editors and format notes are an allowed source.
- Q: Should Ultima V's characters outside the party be editable? → A: "editable". They are in a second group of the list.
- Q: Should the editor add characters to the party and remove them? → A: "Yes, do the research." It is in scope for the games with a party. A game in which the other changes on the disk can't be established and confirmed is read-only, with the reason recorded.
- Q: How do level and experience relate in the editor? → A: "Yes, presumably this is a lot like wiz". An edit of the experience sets the level by the game's rule. A Level dialog is only for a game whose level gain changes other values, such as hit points, attributes, or magic points.
- Q: What are the upper limits? → A: "Yes" to the game's cap for each field. A value already on the disk is always valid.
- Q: Can a character equip something the class can't use? → A: "Yes, but we'll need to test some of that in-game". It is allowed with a warning, and a check in each game finds what the game does with it.
- Q: Can any of Ultima IV's quest progress be edited? → A: "Yes". Any virtue, stone, rune, or item, with a warning for a combination the game can't produce.
- Q: Where do the party's stores go in the dialog? → A: "Party entry in list". A "Party" entry is at the top of the character list, and selecting it displays the stores at the right in place of a character's details. Ultima I and II have no party, so their gold and food are on the character's page.
- Q: What is the limit of a field whose place on the disk is confirmed in the game, and whose cap isn't? → A: The highest value seen for it on a real save. The field is editable up to that value, a value already on the disk is always valid, and the limit widens when the cap is confirmed.
- Q: What does the editor do with the level in a game whose rule for level and experience isn't found, such as the 1981 Ultima and Ultima II? → A: The experience is editable, and the level is left as the game computes it. The editor doesn't write a level there.
- Q: What is the Tab order of the dialog? → A: The order in the UI contract, as in the Wizardry dialog: the character list, "Level up...", the name, down the attributes column, then the status column.
- Q: What tooltip does the disabled button have when the image can't be written? → A: The Wizardry contract's text for that reason, or a new one in its style if it doesn't have one.
- Q: What happens in the preview when the six attributes of Ultima I and II don't fit on one line at the narrowest pane width? → A: They wrap to a second line, and each label stays with its value.

## User Scenarios & Testing *(mandatory)*

Every story ships in this feature. The priorities set the order of the work, not what is optional.

### User Story 1 - Revive and repair a party (Priority: P1)

A player has an old Ultima III player disk on which the whole party is dead. They select the disk in Casso Explorer, click "Edit characters...", set each member's status to Good, and raise the hit points. After OK, the game resumes with a living party.

**Why this priority**: A dead or poisoned party is the most common reason an old saved game can't be continued. The story also needs every part of the feature: the button, the dialog, the rules, and the write.

**Independent Test**: On a copy of an Ultima III player disk with a dead party, set each status to Good and choose OK. Confirm the preview has the new values, and that the game resumes with the party alive.

**Acceptance Scenarios**:

1. **Given** a dead character, **When** the user sets the status to Good, **Then** the hit points left change from 0 to 1, and the field can be edited.
2. **Given** a living character, **When** the user sets the status to Dead, **Then** the hit points left are 0 and read-only.
3. **Given** changes to several characters, **When** the user chooses OK, **Then** a backup copy of the disk image is saved first, every change is written together, and the preview has the new values.
4. **Given** an edited disk, **When** the game loads it, **Then** the game's status screen has the same values as the dialog.
5. **Given** a value on the disk that is outside the editor's range, **When** the user edits another field and chooses OK, **Then** the change is written, and the value out of range isn't.

---

### User Story 2 - Edit a character's stats and equipment (Priority: P1)

A player raises an attribute, adds experience, and equips a better weapon, in any of the games.

**Why this priority**: These are the fields a player most often changes, and each game has them.

**Independent Test**: For each game, change every editable field of one character and choose OK. Confirm a fresh preview and the game's status screen have the new values, and that every byte outside the edited fields is identical to the original.

**Acceptance Scenarios**:

1. **Given** a saved game of any game in scope, **When** the editor opens, **Then** each field has the value the game displays.
2. **Given** a game with one character, **When** the editor opens, **Then** the dialog has no list of characters.
3. **Given** a game with several characters, **When** the user selects another one, **Then** the details change, and the size of the dialog doesn't.
4. **Given** a game in which the level follows from another value, **When** that value changes, **Then** the displayed level is the one the game would have.
5. **Given** a game whose level gain changes other values, **When** the user raises the experience in the Level dialog, **Then** the level and the other values are ones the game can produce.
6. **Given** a weapon the class can't use, **When** the user equips it, **Then** the dialog has a warning, and OK is enabled.
7. **Given** a character of any game, **When** the race, class, or sex is displayed, **Then** it is read-only.
8. **Given** a value outside its range, **When** it is typed, **Then** the field is marked as invalid with a message, and OK is disabled.

---

### User Story 3 - Restock the party (Priority: P2)

A player who ran out of food, gold, keys, or reagents deep in a dungeon adds more.

**Why this priority**: Running out of food ends a game as surely as death, but the fields differ in each game.

**Independent Test**: For each game, change the food, the gold, and every other store, and choose OK. Confirm the game's status and inventory screens have the new amounts.

**Acceptance Scenarios**:

1. **Given** a game that stores food and gold for the whole party, **When** the user selects "Party" at the top of the list, **Then** they are at the right, in place of a character's details.
2. **Given** a game in which each character has food and gold, **When** a character is selected, **Then** they are with the character's other fields.
3. **Given** a count of 0 for a weapon, **When** the user sets it to 1, **Then** the game lists the weapon.
4. **Given** a game whose count includes the equipped weapon, and a character with that weapon equipped, **When** the user lowers its count to 0, **Then** the weapon is set to "Hands" and OK stays enabled.

---

### User Story 4 - Read an Ultima preview at any width (Priority: P2)

A user previews an Ultima III, IV, or V disk in a pane of medium width. Before this feature, the attributes were in one field as "Str / Dex / Int / Wis 20 / 15 / 5 / 10". The user can read each attribute's value beside its label at every width.

**Why this priority**: The unpaired labels are a defect in every preview of three games, and the preview is where an edit is confirmed.

**Independent Test**: Preview a disk of each game and drag the splitter from the widest pane to the narrowest. Confirm that at every width each label has its value beside it.

**Acceptance Scenarios**:

1. **Given** an Ultima III disk in a pane of any width, **When** it is previewed, **Then** each attribute's value is beside its label, as "Strength 1   Dexterity 2   Intelligence 3   Wisdom 4", or "Str 1   Dex 2   Int 3   Wis 4" in a narrow pane.
2. **Given** a pane too narrow for a table, **When** a character is displayed, **Then** the first line has the name in bold, then the sex, race, class, and level in the style of the Wizardry previews.
3. **Given** a character's list of weapons, **When** it is longer than the pane, **Then** it wraps between two items, under its first item.
4. **Given** the virtues of Ultima IV in a narrow pane, **When** they are displayed, **Then** each virtue has its value beside it, in bold.

---

### User Story 5 - Edit Ultima IV's quest progress (Priority: P3)

A player repairs a virtue lost to one mistake, or adds a stone, a rune, or an item to a party.

**Why this priority**: It matters only in one game, and needs the most research on what the game accepts.

**Independent Test**: Change one virtue, add one stone, one rune, and one item, and choose OK. Confirm each on the game's status screens.

**Acceptance Scenarios**:

1. **Given** an Ultima IV saved game, **When** "Party" is selected, **Then** the details have the eight virtues with their values, and the stones, runes, and items the party has.
2. **Given** a stone the party doesn't have, **When** the user checks it and chooses OK, **Then** the game lists it.
3. **Given** a virtue in which the party is an Avatar, **When** the editor opens, **Then** the virtue is displayed as completed, not as a number the game doesn't display.

---

### User Story 6 - Prepare magic (Priority: P3)

A player restores magic points, or adds mixed spells in Ultima IV and V or purchased spells in Ultima I and II.

**Why this priority**: Magic recovers with time in the later games, so the need is less urgent.

**Independent Test**: In each game with stored spells, add one and choose OK. Confirm that the game lists it and that it can be cast.

**Acceptance Scenarios**:

1. **Given** a character with magic points, **When** the user raises them and chooses OK, **Then** the game displays the new number.
2. **Given** a game with counts of mixed or purchased spells, **When** a count is changed, **Then** the game's list has the new count.
3. **Given** a class with no magic, **When** the character is selected, **Then** the magic points are read-only.

---

### User Story 7 - Discard changes safely (Priority: P2)

A player changes several characters, restores one of them to the values on the disk, and later discards the rest.

**Why this priority**: The disk is often the only copy of a long game.

**Independent Test**: Change two characters, choose Undo changes on one, and confirm that only the other has changes. Then press Esc and confirm the question about unsaved changes.

**Acceptance Scenarios**:

1. **Given** a character with unsaved changes, **When** Undo changes is chosen, **Then** the character has the values on the disk, and the changes to other characters and to the party's stores remain.
2. **Given** unsaved changes, **When** the user presses Esc, **Then** a message box has the question whether to discard them, and "Keep editing" is the default.
3. **Given** a disk image that another program changed while the dialog was open, **When** the user chooses OK, **Then** nothing is written, and a message states the reason.
4. **Given** a backup copy that can't be saved, **When** the user chooses OK, **Then** the disk image isn't written.

---

### User Story 8 - Move a stranded party and change its members (Priority: P3)

A player's party is on an island with no ship, and one member is a character they no longer want. They move the party to a safe place, remove the member, and add another from the roster.

**Why this priority**: A stranded party can't be continued, but it is rarer than a dead one. Both actions need a check in each game before they can be offered.

**Independent Test**: On a copy of a disk with a stranded party, choose the action, change the members, and choose OK. Confirm that the game resumes at the safe place with the new party, and that it can be saved again.

**Acceptance Scenarios**:

1. **Given** a game with a confirmed safe location, **When** the user chooses "Move to a safe place" and OK, **Then** the game resumes with the party there, on foot.
2. **Given** a game without one, **When** the location is displayed, **Then** the action isn't in the dialog.
3. **Given** a full party, **When** a character outside it is selected, **Then** "Add to party" is disabled, with a tooltip stating that the party is full.
4. **Given** a party with one member, **When** that member is selected, **Then** "Remove from party" is disabled, with a tooltip stating the reason.
5. **Given** a game whose party can't be edited, **When** the editor opens, **Then** the members are read-only.

---

### User Story 9 - Know when editing is not possible (Priority: P3)

A user previews an Ultima disk that is write-protected, or one in a CassoLink drive. The button is disabled, and its tooltip states why.

**Why this priority**: It prevents a failed write after the user has made edits.

**Independent Test**: Preview a write-protected image of each game and confirm the disabled button and its tooltip.

**Acceptance Scenarios**:

1. **Given** a write-protected image, **When** its saved game is previewed, **Then** "Edit characters..." is disabled, and its tooltip states that the disk is write-protected.
2. **Given** a CassoLink drive, **When** its disk is previewed, **Then** the button is disabled, and its tooltip states that editing is available only for disk images.
3. **Given** the game disk of Ultima I, which has maps and no character, **When** it is previewed, **Then** there is no "Edit characters..." button.

---

### Edge Cases

- **Ultima III, two copies of a member**: the disk has each party member both in the party and on the roster, where the copy is from when the party was formed. The dialog lists the member once, with the party's values.
- **An unreadable sector**: a captured disk with an unreadable sector in its map can be edited, since the characters are elsewhere. When a changed character is on a track with an unreadable sector, the write fails as a whole, the image is as it was, and the message states the reason.
- **A disk with no party**: an Ultima III disk on which no party is formed has a preview with its roster, and its characters can be edited (FR-045).
- **An empty roster or party slot**: it isn't listed.
- **A new player disk with no character**: the button is disabled, with a tooltip stating that the disk has no characters.
- **A character with 0 hit points and a living status on the disk**: both values are valid until one is edited.
- **A status letter the editor doesn't recognize**: it is displayed as on the disk and is one of the choices for that character only.
- **A weapon or armor number past the end of the game's list**: it is displayed by number, and is valid until it is edited.
- **A lower most hit points than the hit points left**: the hit points left are marked as invalid.
- **Ultima I and II characters**: no maximum hit points and no status are known for these games. The dialog has only the fields the game has.
- **Ultima I (1981) numbers**: a value such as food can have a fraction on the disk. The dialog displays the whole number, and the fraction is written over only when the field is edited.
- **A saved game made inside a town or a dungeon**: the characters and stores can be edited as anywhere else.
- **A disk image open in a running Casso**: the running machine reloads the image, as after every other Casso Explorer write.

## Requirements *(mandatory)*

### Functional Requirements

#### Opening the editor

- **FR-001**: The preview of a saved game of every game in scope MUST have the "Edit characters..." button, in the same place and with the same behavior as in the Wizardry previews.
- **FR-002**: The button MUST be disabled, with a tooltip stating the reason, when the image is write-protected, the image can't be written, the drive is a CassoLink drive, or the disk has no characters.
- **FR-003**: Selecting the disk image MUST preview the saved game. Selecting the saved game's file inside an open disk image MUST have the same preview and the same button, in the games whose saved game is a file in the disk's catalog.
- **FR-004**: The editor MUST work with every disk image format in which Casso Explorer can write a sector, including 13-sector images for the 1981 Ultima.

#### Dialog

- **FR-005**: The dialog MUST follow the Wizardry character dialog's layout: a list of characters at the left, when the game has more than one, and the selected character's details at the right, on darker inset areas, with body buttons of one size.
- **FR-006**: The size of the dialog MUST be the same for every entry of the list in a game.
- **FR-007**: For Ultima III, IV, and V, the list MUST have a "Party" entry at the top. For Ultima III and V, under it MUST be the party's members, in party order, in one group and the other characters in another. For Ultima IV, the members MUST be in party order, and the companions who haven't joined in a second group.
- **FR-008**: The header MUST have the character's name, race, class, sex, and level, where the game has them. Race, class, and sex are read-only.
- **FR-009**: The name MUST be editable in a game where the check in the game confirms that nothing else on the disk depends on it, and read-only in any other. An edited name MUST have only characters the game accepts, at most as many as its field has.
- **FR-010**: Small numbers, the attributes and the counts of items, MUST have up and down buttons. Large numbers, the gold, experience, food, and hit points, MUST NOT.
- **FR-011**: Every control MUST be reachable and usable from the keyboard. The Tab order MUST be the character list, "Level up...", the name, down the attributes column, down the status column, then the rest of the dialog, as in the Wizardry dialog. The button for the membership is at the bottom, where the Wizardry dialog has Join party. Every field and button MUST have an access key or be next in the Tab order after one that has.
- **FR-012**: Every text in the dialog, its messages, and its tooltips MUST be in sentence case, and MUST be listed in a UI contract that the owner approves before release.

#### Character fields

- **FR-013**: The dialog MUST edit each of these fields that the game stores: attributes, hit points left and most, magic points, experience, status, food, gold, equipped weapon, equipped armor, and the count of each weapon and armor. The level follows from another value (FR-019). In Ultima IV, the most hit points follow the level, and MUST be read-only. In Ultima III and V, they MUST be editable.
- **FR-014**: The upper limit of each field MUST be the game's cap for it, confirmed in the game. Until the cap is confirmed, the field MUST be editable up to the highest value seen for it on a real save, one whose value is from play and not from an edit. When the cap is confirmed, the limit MUST widen to it.
- **FR-015**: A value that is the same as on the disk MUST be valid, whatever its range. A field MUST be validated only when its value differs from the value on the disk.
- **FR-016**: Hit points left MUST be from 1 to the most for a living character, in the games that store a most.
- **FR-017**: In the games with a status, setting it to Dead, or to Ashes in Ultima III, MUST set the hit points left to 0 and make that field read-only. A change from either to a living status MUST set the hit points left to 1 when they are 0, and make the field editable.
- **FR-018**: The choices of status MUST be the game's: Good, Poisoned, Dead, and Ashes in Ultima III, Good, Poisoned, Asleep, and Dead in Ultima IV, and the same four and Charmed in Ultima V.
- **FR-019**: Level and experience MUST follow the game's relation between them. An edit of the experience MUST set the level by the game's rule, and the level MUST NOT be a separate field. In the 1981 Ultima, the level follows from the game's clock, so the experience MUST NOT change it. In a game whose level gain changes other values, such as hit points, attributes, or magic points, the experience MUST be edited in a Level dialog with the layout of Wizardry's, which changes those values by the game's rule. The attributes MUST be editable in it, and the most hit points too where more than one value is possible in the game for a level. An edit MUST NOT produce a pair that the game can't. In Ultima I and II, the game computes the level and doesn't save it, so the editor MUST NOT write a level.
- **FR-020**: The equipped weapon and armor MUST be chosen from the game's list. A choice that the class can't use MUST have a warning that doesn't block OK. The plan MUST include a check in each game of what happens with such equipment.
- **FR-021**: Magic points MUST be limited to the most the game allows for the class and attributes, once that rule is confirmed. Until then, the limit is the one in FR-014.
- **FR-049**: The inventory MUST list only the items the character or the party has, and MUST have a dialog that adds any other item of the game. An item whose count is changed to 0 MUST stay in the list until the editor closes.
- **FR-050**: The count of an item MUST be edited in its row of the list.
- **FR-051**: Numbers of four or more digits MUST have thousands separators in the editor and the previews.

#### Party fields

- **FR-022**: The dialog MUST edit the party's stores that the game saves for the whole party: food, gold, keys, gems, torches, reagents, and the game's equivalents, such as Ultima V's special items. They MUST be displayed at the right when "Party" is selected in the list, in place of a character's details. Ultima I and II have no party, so their gold, food, and other stores MUST be on the character's page. In Ultima III each character has these stores, and they MUST be with that character's fields.
- **FR-023**: Where the game counts weapons and armor for the party, the counts MUST be in the "Party" entry's details. A weapon or armor that a character has equipped MUST be treated as the game does, in the count or outside it.
- **FR-024**: The dialog MUST edit the counts of mixed spells in Ultima IV and V, and the counts of purchased spells in Ultima I and II, where the disk has them.
- **FR-025**: For Ultima IV, the dialog MUST edit the eight virtues, the stones, the runes, and the quest items, each to any value the game has for it. A combination the game can't produce MUST have a warning that doesn't block OK.
- **FR-026**: For Ultima I and II, the dialog MUST edit the counts of the other items in the inventory. The vehicles in Ultima I's inventory MUST be displayed read-only, as transport is in FR-027.
- **FR-027**: The location and the transport MUST be displayed, and MUST be changed only by an action that moves a stranded party to a safe place. The action MUST be in each game where a safe location is found by research and confirmed in the game, and MUST NOT be in any other. After it, the game MUST resume with the party on foot at that place.
- **FR-028**: The dialog MUST edit the characters in the party, and the characters outside it in Ultima III and V. In Ultima IV, a companion who hasn't joined MUST be read-only until added to the party.
- **FR-029**: In Ultima III, IV, and V, the dialog MUST add characters to the party and remove them, up to the game's largest party and down to one member. Everything else that the game changes on the disk with the membership MUST be changed too. In a game where that can't be established and confirmed in the game, the membership MUST be read-only, and research.md MUST have the reason. On an Ultima III disk with no party, the dialog MUST NOT add members, since only the game can form a party.

#### Saving

- **FR-030**: OK MUST write every changed character and store in one operation. The number of sectors on the disk MUST stay the same, and so MUST every byte of them outside the edited fields, except a value the game derives from an edited field. A sector-order image file MUST stay the same size. In a WOZ image, the bits of every sector without an edit MUST stay the same. Casso's `CASS` chunk is written again for the changed tracks, as after every Casso Explorer write, so the size of a WOZ file can change.
- **FR-031**: Before the first write of a dialog session, a copy of the disk image MUST be saved beside it, with the name and date format of the Wizardry editor's backup. If the copy fails, the image MUST NOT be written.
- **FR-032**: If the saved game on the disk changed after the dialog opened, OK MUST report it and not write.
- **FR-033**: After a failed write, the image MUST be as it was before OK, and a message MUST state the reason.
- **FR-034**: After a successful write, the preview MUST be decoded again and have the new values.
- **FR-035**: Cancel, Esc, and the close box MUST NOT write. With unsaved changes, a message box MUST appear first, with the choices Discard and Keep editing, the default. Selecting another character MUST NOT discard or write the changes to the first.
- **FR-036**: Undo changes MUST return the selected entry, a character or "Party", to the values on the disk, and MUST be disabled when that entry has no changes. An added or removed member is a change to "Party".
- **FR-037**: In Ultima III, an edit of a party member MUST be the value the game uses when it resumes, and MUST remain after the party is dispersed to the roster in the game.
- **FR-038**: The edits MUST be made on copies, in a model that can be tested without a window or a disk. The write MUST go through an interface that a test can replace. Unit tests MUST build each game's saved game in memory, and MUST NOT access files.

#### Preview

- **FR-039**: At every width, the preview of every game in scope MUST have each attribute's value beside its label. The attributes MUST be on one line per character, with full labels when they fit and three-letter labels when they don't. When the six attributes of Ultima I and II don't fit on one line with three-letter labels, they MUST wrap to a second line, with each label on the same line as its value.
- **FR-040**: Below the width of a table, each character MUST start with a line of the name in bold, then the sex, race, class, and level in italics, where the game has them. At every width, the order, the columns, and the style of a character MUST match the Wizardry previews.
- **FR-041**: Under that line, each list MUST have a label with no colon, and its items in the next column in the text color, not in bold. A list MUST have commas between its items, MUST wrap between two items, and MUST wrap under the first item. When only two fields fit on a line, the value MUST be on the line under its label, indented one stop. A heading or a line of attributes that needs two lines MUST be split into lines of about the same width.
- **FR-042**: Weapons, armor, items, and other text from the game MUST be in mixed case. A character's name in the editor MUST be in mixed case, with a Roman numeral in capitals. A name with a lowercase letter MUST be displayed as it is on the disk.
- **FR-043**: Every field the editor can change MUST be in the preview, so an edit can be confirmed there. This includes the fields that the previews didn't have before this feature: Ultima I's experience, Ultima III's marks and party stores, Ultima IV's food, gold, reagents, stones, runes, and items, and Ultima V's equipment and stores.
- **FR-044**: The changes to each preview MUST be limited to the position line, the characters, the party, and the stores, and a command that copies a map as a picture (FR-052). The pictures of the maps and the legends are out of scope.
- **FR-045**: An Ultima III player disk with a roster and no party MUST be previewed with its roster, and its characters MUST be editable.
- **FR-052**: The menu of a map in a preview MUST have a command that copies the whole map as a picture. The Wizardry previews MUST have it too.

#### Rules of the games

- **FR-046**: Every rule and range in the editor MUST match its game. The checks in the game MUST run during implementation, each before the fields that depend on it are writable. For each game in scope, the finished editor MUST then have a round trip in the game: start a game and note the values, confirm them in the preview, edit every field, confirm the values in the game, continue the game until it saves again, and confirm the preview once more.
- **FR-047**: A field whose place on the disk isn't confirmed by such a check MUST NOT be written. A value that the editor computes by a rule that isn't confirmed MUST NOT be written either. A field whose place is confirmed and whose cap isn't MUST be editable, with the limit in FR-014.
- **FR-048**: The facts of each game MUST come from this repository, from the owner's disks, from observation of the game, or from published save editors and format notes. A published fact MUST have its source recorded, and is subject to FR-047 until it is confirmed on an Apple II disk. No code or long text may be copied from a source. Material that a game uses as copy protection or as a lookup MUST be used only when the owner supplies it.

### Key Entities

- **Saved game**: one game's characters, party, and stores on one disk image, and which game it is.
- **Character**: a name, race, class, sex, and status, the attributes, hit points, magic points, experience, and level, and the equipped weapon and armor. A game has only some of these.
- **Roster**: in Ultima III and V, the characters on the disk, in the party or not.
- **Party**: the members in order, their location, their transport, and the stores they have in common. It is the first entry of the list in Ultima III, IV, and V.
- **Stores**: what the party has in common: food, gold, and counts of items, weapons, armor, reagents, and mixed spells.
- **Quest progress**: in Ultima IV, the virtues, stones, runes, and items.
- **Edit session**: the saved game as read when the dialog opened, the edits, which fields are invalid, and what differs from the disk.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A user revives a dead party of four in under one minute from selecting the disk.
- **SC-002**: For every game in scope, each edited value matches the game's status and inventory screens on the first load after the edit.
- **SC-003**: For every game in scope, an edited saved game can be continued and saved again in the game, and the preview then differs only by what happened in the game.
- **SC-004**: After any edit, every byte of the disk's sectors outside the edited fields, and the values the game derives from them, is identical to the original.
- **SC-005**: Every dialog action can be done without a mouse.
- **SC-006**: No write occurs on Cancel, on invalid input, when the backup copy fails, or when the disk changed after the dialog opened.
- **SC-007**: At every width of the preview pane, in every game in scope, no attribute label is apart from its value.

## Assumptions

- "All versions" means every Ultima with an Apple II release: I, II, III, IV, and V. Both releases of Ultima I are in scope. Their disks and formats have little in common, but Casso Explorer previews both, and "all versions" includes both.
- Akalabeth isn't in scope. Nothing in the repository decodes or mentions it, and it has no saved game.
- Only the Apple II versions are in scope.
- Race, class, and sex are read-only. The survey didn't rule out that other fields depend on them.
- The button's text is "Edit characters..." in every game, including the ones with one character.
- A disk side with only the program or the maps has no editor.
- CassoLink drives are excluded, under the same rule as the Wizardry editor.
- In Ultima III the "Party" entry has the members, the location, and the transport, since the game has no stores for the whole party.
- The Wizardry editor's dialog layout, unsaved-changes question, backup copy, and write interface are the model. A part that both use is shared, not copied.
- The Wizardry editor and previews change only where the two features have to match, as in the name field and "Copy map". The changes are in [spec 061](../061-wizardry-character-editor/spec.md).
- The owner's Ultima III and IV disks are available for the checks. Saved games of Ultima I, II, and V are made in Casso.
