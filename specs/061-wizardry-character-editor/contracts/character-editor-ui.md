# UI Contract: Character Editor

## Preview button

- Text: "Edit characters..." (access key E), at the top right of the preview text.
- Shown only for a decoded Wizardry I, II, or III `SCENARIO.DATA`, or a Wizardry V `PLAYER.DATA`.
- Disabled tooltips:
  - "The disk is write-protected."
  - "Characters can be edited only on a disk image."
  - "The disk has no characters."

## Dialog

Title: "Characters on <volume>:<file name>"

Left: a list with two groups, "Characters" and "Lost characters". Each row has the name, level, and class.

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
| Location      | Text: "In town", the place in the maze such as "Level 2, 3 east, 2 north", "Level 2" for Wizardry V without the level's disk side, "Out", or "Unreachable", plus buttons "Return to town" and "Join party..." |
| (note)        | Warnings and validation messages                             |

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

Choosing OK, Afraid, Asleep, Paralyzed, or Stoned for a Lost character does what Restore does, with the chosen status, and moves the character to the "Characters" group.

Buttons: OK (Enter), Cancel (Esc). OK is disabled while any field is invalid or nothing changed.

Cancel, Esc, and the close box with unsaved changes open a message box, "Edit characters":

- Text: "Discard changes to 1 character?", or "Discard changes to 3 characters?" with the count.
- Buttons: "Discard" and "Keep editing". Keep editing is the default, and Esc and the close box of the message box do the same.

In Wizardry III and V, a letter typed in the password field in lower case appears in upper case.

Join party opens a dialog, "NAME: Join party":

- "Parties in the maze:" (access key P), a list with a row for each square: Party, the members' names, and Location.
- A line under the list with the reason a party can't be joined: "This party is unreachable in the game.", "No square is saved for this party.", or "The party is full." The row is muted and OK is disabled.
- At the right, the map of the selected party's level with its square marked, or one of these: "No map: the disk side for this level isn't in this folder.", "No map: no square is saved for this party.", or "No map: this level isn't in the file."
- OK (Enter) applies R-005 with the selected party, and Cancel (Esc) doesn't. Tab moves from the list to OK to Cancel. The note in the editor then states how the game picks the character up: "The next party to reach the square picks up the character." in Wizardry I, II, and III, or "The character is in the party when the game restarts the out party." in Wizardry V.

## Level dialog

- Instructions at the top, muted: "Drag the slider to set the experience. The level, hit points, attributes, and spells follow the game's rules for each level gained."
- Beside the Reroll button, muted: "The game rolls dice at each level for attribute changes and new spells. Reroll rolls them again."

## Keyboard

- Tab and Shift+Tab move through the list and every field in table order.
- Up and Down move in the list, and the right side follows the selection.
- Every label has an access key, and Alt with the key focuses its control.
- Enter is OK, and Esc is Cancel.

## Messages

- File changed: "SCENARIO.DATA changed on the disk since the editor opened. Nothing was written."
- Write failed: the reason from the write, then "The disk wasn't changed."
