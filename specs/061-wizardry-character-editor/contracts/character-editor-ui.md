# UI Contract: Character Editor

N, X, Y, NAME, and FILE in a string below are values filled in at run time. The names, meanings, rolls, effects, and targets of the spells are data, in `CassoEmuCore/FileTypes/WizardrySpells.cpp`.

## Preview button

- Text: "Edit characters...", on the toolbar of the preview. The menu has the same command with the access key E.
- Shown only for a decoded Wizardry I, II, or III `SCENARIO.DATA`, a Wizardry V `PLAYER.DATA`, or a Wizardry IV `WERDNA.DATA`.
- Tooltip: "Edit the characters on the disk", or "Edit the saved games on the disk" for Wizardry IV.
- Disabled tooltips:
  - "The file isn't a Wizardry roster."
  - "Characters can be edited only on a disk image."
  - "The disk is write-protected."
  - "The disk has no characters.", or "The disk has no saved games." for Wizardry IV
- When the file can't be opened in the editor, a message box, "Edit characters", or "Edit saved games" for Wizardry IV: "FILE can't be read as a Wizardry roster."

## Preview text

### Wizardry I, II, III, and V

- Title: "Wizardry I: Proving Grounds of the Mad Overlord", "Wizardry II: The Knight of Diamonds", "Wizardry III: Legacy of Llylgamyn", or "Wizardry V: Heart of the Maelstrom". For a scenario with another name, "Wizardry: " and the name in the file.
- Heading of the roster: "Saved game: 1 character", or "Saved game: N characters".
- Columns: Name, Level, Race, Class, Alignment, Status, Hit points, Age, Gold, Experience. In a narrower preview, each character has a line with the name in bold, then the alignment, race, class, and level in italics, as "GOLF   Neutral Human Thief, level 5". The other columns are fields under it, and the narrowest preview has the labels Status, HP, and Age. The gold and experience are on the line after the attributes, as "Gold 15,875   Exp 26", and aren't repeated under a table. With no characters: "No characters."
- The races, classes, alignments, and statuses of Wizardry V: "No race", "Human", "Elf", "Dwarf", "Gnome", "Hobbit"; "Fighter", "Mage", "Priest", "Thief", "Bishop", "Samurai", "Lord", "Ninja"; "Unaligned", "Good", "Neutral", "Evil"; "OK", "Afraid", "Asleep", "Paralyzed", "Stoned", "Dead", "Ashes", "Lost". The other games' are read from the scenario file.
- Lines under a character: a label with no colon at the same indent as the labels on the line above it, and its value in the next column, where "Race", "Status", and "Gold" start when the fields are in columns. A long value wraps under its first character. A tab separates the label and the value in copied text.
- Items: in Wizardry I, II, III, and V, the labels "Equipped" and "Carried", each with its items on the same line and a comma between them, as "Silver Gloves, Ring of Healing", or "None" for an empty list. An item is the name, with a capital for each word in place of the game's capitals, or "Item N" for one with no name, then "cursed" or "unidentified", each with a symbol before it. The lines are omitted when Wizardry V's item names can't be read.
- Attributes: the first line under every character, and under a Wizardry IV saved game, with no label and across the whole width, as "Strength 16   I.Q. 9   Piety 6   Vitality 8   Agility 11   Luck 18". The values are bold and in the highlight color. When a character's line doesn't fit, every line has the labels "Str", "I.Q.", "Pie", "Vit", "Agl", and "Lck".
- Awards in Wizardry I, II, and III: a line before the items, only for a character with an award, with the label "Awards" and the value "> (completed Wizardry I), K (Knight of Llylgamyn)". The texts are in Awards under Dialog.
- Marks in Wizardry V: a line before the items for every character, on the line of the gold and experience, as "Marks 20,034   RIP 3". The tooltip of "Marks" and its number is "Monsters killed", and of "RIP" and its number "Deaths".
- Status in Wizardry I, II, and III: "In a party" for the in-maze flag with no maze level, and "Out, in the maze" for the flag with a maze level. A dead party's flag is clear, so the column has the status of each member.
- Status in Wizardry V: "Out, in the maze" for a character with a square in the maze, except a dead one or ashes. There is no "In a party". In every game, the name of a dead character or ashes is red.
- The party's line: "Party: Level 1, 3 east, 0 north". With more than one party, a line for each, numbered in the order of their levels and squares: "Party 1: Level 1, 3 east, 0 north".
- The line for an active party in Wizardry I, II, and III: "A party was active when the disk was last saved, in the castle or in the maze, and no square is saved for it. To return it to town, choose Recover in the boot disk's Utilities menu."
- The party's line in Wizardry V without the level's disk side: "Party: Level 2. That level's map is on disk side C. Add that side's disk image to this folder to see the map." With more than one party, it starts with "Party 2: ".
- Legend: "The party", "Door", "Stairs", "Darkness", "Rock or water", "Fight zone", and "Special square". In Wizardry V: "The party", "Door", "Stairs", "Darkness", "Rock", and "Special square". "The party" is "Party" with more than one, and is omitted with none.
- A party's square has a green circle, with the party's number in it when there is more than one.
- A heading for each map: "Level N".
- Tooltip of a square: its place, as "3 east, 2 north" with "west" and "south" in the other directions, then "The party: ARTHUR, BELLA" with the members' names, or "Party 1: ARTHUR, BELLA" with more than one party, then a line for each of the legend's other terms that apply, and "Door to the north" or "Hidden door to the north" for each side with a door.
- For a damaged file: "The file ends before character N.", "The file ends before maze level N.", "The scenario's table of contents can't be read.", or "The roster's records can't be read."

### Wizardry IV

- Title: "Wizardry IV: The Return of Werdna". Heading: "Saved game: 1 save slot", or "Saved game: N save slots".
- Columns: Save slot, Name, Level, Race, Class, Alignment, Status, Hit points, Age, Gold, Keys, Items. The name is the record's, or "Save slot N" when it is blank. In a narrow preview, two lines: "Save slot 1   WERDNA   Level 10 Human Mage, Evil", and "Status OK   HP 10/10   Age 100   Gold 879   Keys 999,845   Items 4".
- Under each slot, in the same form as the lines under a character: "Summoned groups" and "Skeletons (7)" with a comma between groups, or "None"; "Position" and "Level 10, 9 east, 10 north, facing West"; then "Equipped" and "STAFF", and "Carried" and "ACORN, POTION OF MILK", or "None" for an empty list. The items' lines are omitted when the game's messages can't be read.
- With no saved game: "No game saved yet."
- After the slots: "No slots are free.", "1 slot is free.", or "N slots are free."
- For a level with a saved game and without its disk side: "Save slot 1 is on level 10. That level's map is on disk side B. Add that side's disk image to this folder to see the map." With more slots, it starts with "Save slots 1 and 2 are on level 10.", or "Save slots 1, 2, and 3 are on level 10." The sides are found among the disk images in the folder, in any format.
- Legend: "Saved game", "Door", "Stairs", "Darkness", "Rock or water", "Fight zone", and "Special square". "Saved game" is omitted when no game is saved.
- A heading for each map: "Level 10". The first two are "Level -2" and "Level -1".
- A saved game's square has a green circle with the slot's number, and a plus sign after the lowest number when more slots are on the square.
- Tooltip of a square: its place, as "9 east, 10 north", then "Save slot 1, facing West" for each saved game on it, then the same lines as Wizardry I's.

## Dialog

Title: "Characters on <volume>:<file name>"

Left: a list with the groups "In town", "In a party", "In the maze", and "Lost". A group with no characters isn't displayed. Each row has the name, class, and level.

Right, top to bottom:

| Label         | Control                                                      |
|---------------|--------------------------------------------------------------|
| (header)      | Read-only text: the name, "Level N", "Experience N", and a line with the alignment, race, and class. Button "Level up..." |
| Name          | Edit, under the header. Not in Wizardry IV. A letter becomes upper case, unless the name has a lowercase letter on the disk |
| (awards)      | Read-only, at the right of the name, as "Awards: > (completed Wizardry I)", or "Awards: None". In Wizardry V, "Marks: 12 (monsters killed) · RIP: 1 (deaths)" |
| Attributes    | Six number edits: Strength, I.Q., Piety, Vitality, Agility, Luck |
| Condition     | The heading of the rows from Status to Password              |
| Status        | Drop-down of the game's status names                         |
| (status line) | Muted text for the selected status, below                    |
| Alignment     | Drop-down of the class's alignments and the one on the disk  |
| Hit points    | Two number edits, left and most, with "of" between them. Left is read-only while the status is Dead or Ashes, and 0 after a change to either |
| Age           | Number edit, then "years"                                    |
| Gold          | Number edit                                                  |
| Password      | Masked edit, "Show" check box, "Clear" button. The password can be typed only with Show checked |
| Spells        | Grid of spell points, a line of known spells, and the button "Spell book..." |
| Abilities     | Read-only lines                                              |
| Equipped      | Read-only, by name, as "Long Sword (cursed), Helm", or "None". Button "All items..." |
| Carried       | Read-only, by name, as "ARMOR (unidentified)", or "None"     |
| Location      | Text: "In town", the place in the maze such as "Level 2, 3 east, 2 north", "Level 2" for Wizardry V without the level's disk side, "In a party", "Out", or "Unreachable", plus the button "Return to town" for a character who is out, or "Join party..." for one in town |
| (note)        | Warnings and validation messages                             |

The rows of the abilities, the items, and the note are as high as their text, and each list of items has at most two lines. Text that doesn't fit ends in an ellipsis, and its tooltip has all of it. When there isn't room for every line, the carried items are cut to one line first, then the equipped ones, then the abilities. The size of the dialog doesn't change. An item with no name is "Item 95".

The buttons beside and under the fields have one width and height, wide enough for the longest label. Undo changes, OK, and Cancel have the standard size.

All items... opens a message box, "NAME: Items", with "Equipped:" and "Carried:", each with a line for each item under it, as "Long Sword (cursed)", or "None". Without Wizardry V's item names, a line is "Item 7". Button: OK. All items... is always displayed, so the Tab order is the same for every character. It is disabled, and skipped by Tab, only for a character with no items.

Level and experience are read-only, and change through the Level dialog. When the experience table can't be read, "Level up..." is disabled, with the tooltip "The scenario has no experience table."

"In a party" is for a Wizardry I, II, or III character with the in-maze flag and no maze level. Its tooltip is "In an active party when the disk was last saved." Return to town is available for it.

While a character's status is Lost, a "Restore" button replaces the location's buttons.

The status line has room for two lines, with or without text:

| Status            | Text                                                                   |
|-------------------|------------------------------------------------------------------------|
| OK                | (none)                                                                 |
| Afraid, Asleep    | "Wears off in the game."                                               |
| Paralyzed, Stoned | "Cured at the Temple or by a spell."                                   |
| Dead              | "The Temple can raise the dead. A failed attempt leaves ashes."        |
| Ashes             | "The Temple has one more attempt. If it fails, the character is lost." |
| Lost              | "Gone for good in the game. Restore brings the character back."        |

Choosing OK, Afraid, Asleep, Paralyzed, or Stoned for a Lost character does what Restore does, with the chosen status, and moves the character to the "In town" group.

Buttons: "Undo changes", OK (Enter), and Cancel (Esc). Undo changes is disabled when the character has no unsaved changes. OK is disabled while any field is invalid or nothing changed.

Cancel, Esc, and the close box with unsaved changes open a message box, "Edit characters":

- Text: "Discard changes to 1 character?", or "Discard changes to 3 characters?" with the count.
- Buttons: "Discard" and "Keep editing". Keep editing is the default, and Esc and the close box of the message box do the same.

In Wizardry III and V, a letter typed in the password field in lower case appears in upper case.

### Awards

Each award on the character's sheet in Wizardry I, II, and III, as its letter in the game and its meaning, with commas between them (research.md R-018):

- "> (completed Wizardry I)"
- "* (Star of Llylgamyn)"
- "K (Knight of Llylgamyn)"
- "D (descendant)"
- "G (Keeper of the Staff)"
- For the rest, the letter and the bit: "! (bit 1)", "$ (bit 2)", "# (bit 3)", "& (bit 4)", "< (bit 6)", "? (bit 7)", "B (bit 8)", "C (bit 9)", "P (bit 10)", "O (bit 12)", and "@ (bit 15)"

The row has room for two lines, and Wizardry V's has one. It can't be edited.

### Spells

- The heading of the section is "Spells (casts left / max)".
- The grid has the heading "Spell level" with 1 to 7, and the rows "Mage" and "Priest". A cell is the points left over the most, as "3/5", or "-" for a level the character can't cast.
- The line under it: "Knows no spells", "Knows 1 spell: X", or "Knows 3 spells: X, Y, Z". With a cell selected: "Mage level 2, 3 of 5 casts left: X, Y", or "Mage level 2: none known" for a level the character can't cast.

### Abilities

The lines that apply to the class, in this order:

- "Swings per round: N · To-hit bonus: +2"
- "Disarm a trap on maze level 1: N in 70. Reduced by 1 for each level below." In Wizardry V: "Disarm a trap on maze level 1: N%. Reduced by 1% for each level below."
- "Inspect a chest for traps: N%"
- "Identify an item: N%, with a N% chance of a curse". In Wizardry V: "Identify an item of level N: N%. N% more for each level below, up to N%."
- "Dispel undead of level 1: N%, 10% less for each level more"
- "N% chance to hide during combat", in Wizardry V only
- "Critical hits: can kill with one blow". In Wizardry V: "Critical hits: up to a N% chance to kill with one blow"
- "Swim: N", in Wizardry V only

### Validation messages

A value that is the same as on the disk is valid, and has no message.

- "Enter a whole number."
- "Use 1 to 15 letters, digits, spaces, or punctuation marks." for a name
- "Another character has this name."
- "Use up to 15 letters, digits, spaces, or punctuation marks." for a password
- "The character's class doesn't allow this alignment."
- "Enter the maximum hit points from 1 to 9,999."
- "Enter the hit points left from 1 to N.", or "from 0 to N" for a Lost character, or for a living one with 0 on the disk that wasn't edited. None for Dead or Ashes
- "Enter an age from 14 to 99 years."
- "Enter gold from 0 to 999,999,999,999."
- "Enter each attribute from 3 to 18."

### Warnings

A warning doesn't disable OK.

- In Wizardry III, for a character without the descendant mark, with or without an edit: "Without the descendant mark (D), this character can't join a party in the tavern."
- After a change of alignment, for each equipped item that doesn't match: "ITEM is equipped, and its alignment doesn't match. The character can't equip it again." In Wizardry V, the second sentence is "It will become cursed, and the shop's Uncurse destroys it."
- After a change of alignment in Wizardry III: "In Wizardry III, the alignment determines which parts of the quest are open to the character."
- After a change of alignment or Join party, for a party that would mix Good and Evil: "The party out in the maze would have Good and Evil characters, which the tavern doesn't allow in one party."
- The same for "In a party": "The active party would have Good and Evil characters, which the tavern doesn't allow in one party."

## Join party dialog

Title: "NAME: Join party"

- "Parties:" (access key P), a list with a row for each square: Party, the members' names, and Location. The tooltip of a cell that is cut off is its full text.
- A line under the list with the reason a party can't be joined: "This party is unreachable in the game.", "No square is saved for this party.", "Five characters are already in this room." in Wizardry I, II, and III, or "The party is full." The row is muted and OK is disabled.
- At the right, the map of the selected party's level with its square marked, or one of these: "No map: the disk side for this level isn't in this folder.", "No map: no square is saved for this party.", or "No map: this level isn't in the file."
- The map has the preview's tooltips, with "The party: " and the members' names on the party's square, and the preview's legend under it. Under the legend: "Use Ctrl+scroll to zoom". Ctrl with the wheel zooms the map around the pointer, and a drag pans it. Another party's map starts at its full size.
- OK (Enter) applies R-005 with the selected party, and Cancel (Esc) doesn't. Tab moves from the list to OK to Cancel. The note in the editor is then "The next party to reach the square picks up the character." in Wizardry I, II, and III, or "The character is in the party." in Wizardry V.

## Level dialog

Title: "NAME: Level up"

- Instructions at the top, muted: "Drag the slider to set the experience. The level, hit points, attributes, and spells follow the game's rules for each level gained."

| Label           | Control                                                        |
|-----------------|----------------------------------------------------------------|
| "Experience:"   | Slider with a step for each level, and a number edit            |
| "Level:"        | Read-only: the level before and after, as "1 → 2", or just the level when it doesn't change |
| "Max hit points:" | Number edit, then "from N to N"                               |
| "Mage spells:"  | Read-only spell points                                         |
| "Priest spells:" | Read-only spell points                                        |
| "Attributes:"   | Six number edits, each with its change, as "+1" or "-1"         |
| "New spells:"   | Read-only list: Spell, Meaning, Kind, Level. Not displayed for a Fighter, a Thief, or a Ninja, who learn no spells |

- The list of new spells has the darker background of an inset area and a border. Its scroll bar is always displayed at full width when there are more spells than fit.
- The size of the dialog is the same with and without the list.
- Button "Reroll", and beside it, muted: "The game rolls dice at each level for attribute changes and new spells. Reroll rolls them again."
- Note: "Vitality stops at 3. The game would have killed the character of old age."
- Buttons: OK (Enter) and Cancel (Esc).

## Spell book dialog

Title: "NAME's spell book"

- Line at the top: "Study up, test on Thursday."
- Two pages, "Mage" and "Priest", each with "· knows 3 of 12".
- In each page, a heading for each spell level, as "Level 1 · 3/5 casts", or "no casts" in place of the points. Under it, a check box for each spell, with its name, meaning, and effect.
- For Wizardry IV there is only the "Mage" page, across the dialog, since Werdna has no priest spells. The names are from the game's messages, or Wizardry I's when they can't be read. Its headings have the points left alone: "Level 1 · 3 casts left", "Level 1 · 1 cast left", or "Level 1 · no casts left". Changing a spell doesn't change the points.
- Under the pages, the selected spell: its name, meaning, and effect, then a line such as "Mage level 1 · Combat · One monster · 1d8".
- Buttons: OK (Enter) and Cancel (Esc).

## Saved games dialog (Wizardry IV)

Title: "Saved games on <volume>:<file name>". The size, the list, and the buttons are the character dialog's.

Left: a list with two groups, "Saved games" and "Free". Each row has the slot, then the name and level of a saved game, as "Slot 1  WERDNA  Level 1". The name is omitted when it is blank. A free slot is "Slot 2".

Right, top to bottom:

| Label           | Control                                                         |
|-----------------|-----------------------------------------------------------------|
| (header)        | The record's name, and "Level 1" or "Free"; under it, "Save slot 1 · Evil human mage". For a blank name or a free slot, the header is "Save slot 1", and the line under it is "Evil human mage" |
| Attributes      | Six number edits                                                |
| Condition       | Status, read-only, as "OK"; hit points left and most; age; gold; keys |
| Spell points    | Row Mage, a number edit for each spell level 1 to 7; row Priest, read-only, only for a slot with priest points |
| (spells)        | Read-only, on one line that ends in an ellipsis when it is cut off: "Knows 21 spells: HALITO, MOGREF, KATINO", "Knows 1 spell: HALITO", or "Knows no spells". Button "Spell book..." |
| Summoned groups | Rows Group 1 to Group 3, a number edit and the monster, or "None" |
| Position        | Read-only, as "Level 10, 9 east, 10 north, facing West"         |
| Equipped        | Read-only, by name, as "STAFF", or "None". Button "All items..." |
| Carried         | Read-only, by name, as "ACORN, POTION OF DIOS", or "None"       |
| (actions)       | "Restore to health", "Copy to slot...", "Free slot"             |
| (note)          | Validation messages, the reason the counts can't be edited, and the result of a copy, as "Slot 1 was copied to slot 3." |

- A game saved at level 0 is in "Saved games" with "Level 0", except a new game saved at once, which is in "Free". Its fields and actions are those of any saved game.
- The monster beside a group's count changes with the count, as "Lvl 1 Mage" for one and "Lvl 1 Mages" for more (FR-041a).
- When the game's messages can't be read from the disk, each item is listed as "Item 35". An item with no name in the messages is "Item 95". When the monster names can't be read, the three count fields are disabled and skipped by Tab, and the note of a slot with a group is "The monster names on this disk can't be read, so the group sizes can't be changed."
- Spell book... opens the Spell book dialog. OK changes the known spells, and Undo changes restores them. It is disabled for a free slot.
- Each list of items has at most two lines, and is cut as in the character dialog. All items... opens a message box, "WERDNA: Items", or "Save slot 1: Items" for a blank name or a free slot, with "Equipped:" and "Carried:" as in the character dialog. Button: OK. It is disabled only for a slot with no items.
- The buttons in the body have one width and height, as in the character dialog.
- For a free slot the fields and actions are disabled, and the note is "This slot is free. A saved game can be copied to it."
- Validation messages are the character dialog's for the shared fields, with "Enter an age from 14 to 629 years.", "Enter keys from 0 to 999,999.", "Enter spell points from 0 to 9.", and "Enter 1 to 9 monsters in a group."
- Copy to slot... opens "Copy slot 1": "Copy to:" (access key T), a list of the other slots, and under it "Slot 2 is free." or "Slot 3 has a saved game. The copy replaces it." The list's columns are Slot and Saved game, which is "Free" or "Level 1, on level 10, 9 east, 10 north, facing West". Buttons: Copy and Cancel. The first free slot is selected.
- Copy to a slot with a saved game opens a message box, "Edit saved games": "Replace slot 3?" and "Its saved game is replaced by a copy of slot 1." Buttons: "Replace" and "Cancel", the default.
- Free slot opens a message box, "Edit saved games": "Free slot 1?" and "Its saved game is replaced by the start of a new game." Buttons: "Free slot" and "Cancel", the default.
- Cancel with unsaved changes: "Discard changes to 1 saved game?", or "Discard changes to 3 saved games?" with the count.

## Keyboard

- Tab and Shift+Tab move through the list and every field. In the character dialog the order is the list, "Level up...", the name, the attributes, the fields from Status to Clear, the spell grid, "Spell book...", "All items...", the location's buttons, and the dialog's buttons. In the saved games dialog, "Spell book..." is between the spell points and the group counts, and "All items..." is between the group counts and "Restore to health". In the Spell book of Wizardry IV, the Left and Right keys do nothing.
- Up and Down move in the list, and the right side follows the selection.
- Alt with an access key focuses a field or presses a button. Tab moves to the fields with no key.
- Enter is OK, and Esc is Cancel.

| Dialog      | Access keys |
|-------------|-------------|
| Character   | N list, L Level up, E Name, T Strength, S Status, A Alignment, I Hit points, G Age, D Gold, P Password, H Show, C Clear, K spell grid, B Spell book, M All items, R Return to town, J Join party, O Restore, U Undo changes |
| Level       | E slider, X experience, H Hit points, T Strength, N New spells, R Reroll |
| Saved games | N list, T attributes, I Hit points, G Age, D Gold, K Keys, M Mage, B Spell book, O group count, L All items, R Restore to health, C Copy to slot, F Free slot, U Undo changes |

## Messages

In a message box, "Edit characters" or "Edit saved games":

- File changed: "FILE changed on the disk since the editor opened. Nothing was written."
- Backup failed: "The disk wasn't changed: a backup copy of it couldn't be saved (0x80070005).", with the error code.
- Write failed: the reason from the write, then "The disk wasn't changed."
