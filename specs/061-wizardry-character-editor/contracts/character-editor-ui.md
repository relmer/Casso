# UI Contract: Character Editor

## Preview button

- Text: "Edit characters..." (access key E), at the top right of the preview text.
- Shown only for a decoded Wizardry I, II, or III `SCENARIO.DATA`, a Wizardry V `PLAYER.DATA`, or a Wizardry IV `WERDNA.DATA`.
- Tooltip: "Edit the characters on the disk", or "Edit the saved games on the disk" for Wizardry IV.
- Disabled tooltips:
  - "The disk is write-protected."
  - "Characters can be edited only on a disk image."
  - "The disk has no characters.", or "The disk has no saved games." for Wizardry IV

## Preview text for an active party (Wizardry I, II, and III)

- The status of a character with the in-maze flag and no maze level is "In a party". With a maze level, it is "Out, in the maze".
- The line under the roster: "A party was active when the disk was last saved, in the castle or in the maze, and no square is saved for it. To return it to town, choose Recover in the boot disk's Utilities menu."

## Dialog

Title: "Characters on <volume>:<file name>"

Left: a list with the groups "In town", "In a party", "In the maze", and "Lost". A group with no characters isn't displayed. Each row has the name, class, and level.

Right, top to bottom:

| Label         | Control                                                      |
|---------------|--------------------------------------------------------------|
| Race, Class   | Read-only text                                               |
| Password      | Masked edit, "Show" check box, "Clear" button                |
| Status        | Drop-down of the game's status names                         |
| (status line) | Muted text for the selected status, below              |
| Alignment     | Drop-down of the class's alignments and the one on the disk  |
| Level         | Number edit                                                  |
| Hit points    | Two number edits, left and most                              |
| Age           | Number edit, years                                           |
| Gold          | Number edit                                                  |
| Experience    | Number edit                                                  |
| Attributes    | Six number edits: Strength, I.Q., Piety, Vitality, Agility, Luck |
| Location      | Text: "In town", the place in the maze such as "Level 2, 3 east, 2 north", "Level 2" for Wizardry V without the level's disk side, "In a party", "Out", or "Unreachable", plus buttons "Return to town" and "Join party..." |
| (note)        | Warnings and validation messages                             |

"In a party" is for a Wizardry I, II, or III character with the in-maze flag and no maze level. Its tooltip is "In an active party when the disk was last saved." Return to town is available for it.

A party that would mix Good and Evil has a warning in the note, after a change of alignment or Join party. It doesn't disable OK:

- "The party out in the maze would have Good and Evil characters, which the tavern doesn't allow in one party."
- "The active party would have Good and Evil characters, which the tavern doesn't allow in one party." for "In a party"

While a character's status is Lost, a "Restore" button replaces the location and its buttons.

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

Buttons: OK (Enter), Cancel (Esc). OK is disabled while any field is invalid or nothing changed.

Cancel, Esc, and the close box with unsaved changes open a message box, "Edit characters":

- Text: "Discard changes to 1 character?", or "Discard changes to 3 characters?" with the count.
- Buttons: "Discard" and "Keep editing". Keep editing is the default, and Esc and the close box of the message box do the same.

In Wizardry III and V, a letter typed in the password field in lower case appears in upper case.

Join party opens a dialog, "NAME: Join party":

- "Parties:" (access key P), a list with a row for each square: Party, the members' names, and Location.
- A line under the list with the reason a party can't be joined: "This party is unreachable in the game.", "No square is saved for this party.", "Five characters are already in this room." in Wizardry I, II, and III, or "The party is full." The row is muted and OK is disabled.
- At the right, the map of the selected party's level with its square marked, or one of these: "No map: the disk side for this level isn't in this folder.", "No map: no square is saved for this party.", or "No map: this level isn't in the file."
- OK (Enter) applies R-005 with the selected party, and Cancel (Esc) doesn't. Tab moves from the list to OK to Cancel. The note in the editor then states how the game picks the character up: "The next party to reach the square picks up the character." in Wizardry I, II, and III, or "The character is in the party when the game restarts the out party." in Wizardry V.

## Level dialog

- Instructions at the top, muted: "Drag the slider to set the experience. The level, hit points, attributes, and spells follow the game's rules for each level gained."
- Level is the level before and after, as "1 → 2", or just the level when it doesn't change.
- Beside the Reroll button, muted: "The game rolls dice at each level for attribute changes and new spells. Reroll rolls them again."

## Saved games dialog (Wizardry IV)

Title: "Saved games on <volume>:<file name>". The size, the list, and the buttons are the character dialog's.

Left: a list with two groups, "Saved games" and "Free". Each row has the slot, as "Slot 1", and the level of a saved game.

Right, top to bottom:

| Label           | Control                                                         |
|-----------------|-----------------------------------------------------------------|
| (header)        | "Slot 1", and "Level 1" or "Free"; alignment, race, and class   |
| Attributes      | Six number edits                                                |
| Condition       | Status, read-only, as "OK"; hit points left and most; age; gold; keys |
| Spell points    | Row Mage, a number edit for each spell level 1 to 7; row Priest, read-only, only for a slot with priest points |
| Summoned groups | Rows Group 1 to Group 3, a number edit and the monster, or "None" |
| Position        | Read-only, as "9 East 10 North 10 Down, facing West"            |
| Items           | Read-only, by name, as "STAFF (equipped), POTION OF DIOS", or "None" |
| (actions)       | "Restore to health", "Copy to slot...", "Free slot"             |
| (note)          | Validation messages, the reason the counts can't be edited, and the result of a copy, as "Slot 1 was copied to slot 3." |

- A game saved at level 0 is in "Saved games" with "Level 0", except a new game saved at once, which is in "Free". Its fields and actions are those of any saved game.
- The monster beside a group's count changes with the count, as "Lvl 1 Mage" for one and "Lvl 1 Mages" for more (FR-041a).
- When the game's messages can't be read from the disk, the items are listed as "Item numbers 35, 36 (equipped)". An item with no name in the messages is "Item 95". When the monster names can't be read, the three count fields are disabled and skipped by Tab, and the note of a slot with a group is "The monster names on this disk can't be read, so the group sizes can't be changed."
- For a free slot the fields and actions are disabled, and the note is "This slot is free. A saved game can be copied to it."
- Copy to slot... opens "Copy slot 1": "Copy to:" (access key T), a list of the other slots, and under it "Slot 2 is free." or "Slot 3 has a saved game. The copy replaces it." Buttons: Copy and Cancel. The first free slot is selected.
- Copy to a slot with a saved game opens a message box, "Edit saved games": "Replace slot 3?" and "Its saved game is replaced by a copy of slot 1." Buttons: "Replace" and "Cancel", the default.
- Free slot opens a message box, "Edit saved games": "Free slot 1?" and "Its saved game is replaced by the start of a new game." Buttons: "Free slot" and "Cancel", the default.
- Cancel with unsaved changes: "Discard changes to 1 saved game?", or "Discard changes to 3 saved games?" with the count.

## Keyboard

- Tab and Shift+Tab move through the list and every field in table order.
- Up and Down move in the list, and the right side follows the selection.
- Every label has an access key, and Alt with the key focuses its control.
- Enter is OK, and Esc is Cancel.

## Messages

- File changed: "SCENARIO.DATA changed on the disk since the editor opened. Nothing was written."
- Write failed: the reason from the write, then "The disk wasn't changed."
