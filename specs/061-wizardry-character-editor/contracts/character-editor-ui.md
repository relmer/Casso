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
| Alignment     | Drop-down limited to the class                               |
| Level         | Number edit                                                  |
| Hit points    | Two number edits, left and most                              |
| Age           | Number edit, years                                           |
| Gold          | Number edit                                                  |
| Experience    | Number edit                                                  |
| Attributes    | Six number edits: Strength, I.Q., Piety, Vitality, Agility, Luck |
| Location      | Text: "In town", "Out: level N", or "Unreachable", plus buttons "Return to town" and "Join party..." |
| (note)        | Warnings and validation messages                             |

For a Lost character, a "Restore" button replaces the Location row.

Buttons: OK (Enter), Cancel (Esc). OK is disabled while any field is invalid or nothing changed.

Join party opens a list of the out members, grouped by square. Choosing one applies R-005, and the note states how the game picks the character up.

## Keyboard

- Tab and Shift+Tab move through the list and every field in table order.
- Up and Down move in the list, and the right side follows the selection.
- Every label has an access key, and Alt with the key focuses its control.
- Enter is OK, and Esc is Cancel.

## Messages

- File changed: "SCENARIO.DATA changed on the disk since the editor opened. Nothing was written."
- Write failed: the reason from the write, then "The disk wasn't changed."
