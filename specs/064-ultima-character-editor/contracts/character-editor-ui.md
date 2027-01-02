# UI Contract: Ultima Character Editor

N, X, Y, NAME, ITEM, and FILE in a string below are values filled in at run time. A string that is in [the Wizardry contract](../../061-wizardry-character-editor/contracts/character-editor-ui.md) has the same words here. A field is in the dialog only once its place on the disk is confirmed in the game ([research.md](../research.md)).

The owner approves these strings before release (FR-012).

## Preview button

- Text: "Edit characters...", on the toolbar of the preview. The menu has the same command with the access key E.
- Displayed for every Ultima saved game, and not for a disk with only maps or a program.
- Tooltip: "Edit the characters on the disk"
- Disabled tooltips:
  - "Characters can be edited only on a disk image."
  - "The disk is write-protected."
  - "The disk image can't be written."
  - "The disk has no characters."
- When the saved game can't be opened in the editor, a message box, "Edit characters": "FILE can't be read as an Ultima saved game."

## Preview text

- The title, the map, and the legend are out of scope (FR-044).
- Position line: "Saved game, the party in Britannia (column 86, row 108)", with "the player" in the games with one character. For a map with no name: "Saved game, the party at column 86, row 108". Ultima V has the date and time after it.
- A number of four or more digits has thousands separators.
- The menu of a right-click on a map, or of the Menu key or Shift+F10 with a map in view, has "Copy map" after "Copy". It copies the whole map as a picture. The Wizardry previews have it too.
- Each character has the same lines in the same order as in the Wizardry previews. The first has the name in bold, then the sex, race, class, and level in italics, as "GOLF   Female Elf Wizard, level 5". Ultima IV and V have no race. A game whose level isn't known omits it. In a table, the columns are "Name", "Level", "Race", "Class", "Sex", "Status", "Hit points", "Magic points", "Gold" ("Coin" in Ultima I, 1986), "Experience", and "Food".
- Status line: under the first one, as "Status Good   Hit points 123/150". The games with one character have no status and no most hit points.
- Attributes: under the status line, with no label, as "Strength 20   Dexterity 15   Intelligence 5   Wisdom 10". The values are bold and in the highlight color. When a character's line doesn't fit, every line has three-letter labels: "Str", "Dex", "Int", and "Wis", and in Ultima I and II "Str", "Agi", "Sta", "Cha", "Wis", and "Int". When the six attributes of Ultima I and II don't fit on one line with those labels, they wrap to a second line, and each label stays with its value.
- Gold line: under the attributes, as "Magic 2   Gold 55   Exp 30   Food 35   Torches 5   Gems 0   Keys 0   Powders 0". A table has the first four in columns, so its line starts with the counts.
- Lists under a character, in this order: "Marks", "Cards", "Equipped", "Carried", "Spells", and "Vehicles". Each has a label with no colon, and its items in the next column in the text color, not in bold, as in the Wizardry previews. A list has commas between its items. It wraps between two items and under the first one, and an item that fits on a line isn't split. When only two fields fit on a line, the list is on the line under its label, indented one stop.
- "Equipped" is the weapon, the armor, and in the games with one, the spell. "Carried" is the weapons, armor, gems, and other items that aren't equipped. Ultima IV and V don't have it, since the party has the items. An empty "Equipped" or "Carried" is "None", and the other lists are omitted when they are empty. An item with a count over 1 is "Dagger (3)".
- The word before a dead character's other details is red, as in the Wizardry previews.
- Heading before the party's stores in Ultima IV and V: "Party". The gold, the food, and the counts are on one line. Its lists are "Weapons", "Armor", "Reagents", "Mixtures", "Stones", "Runes", and "Quest items", and the virtues, in Ultima IV, and "Weapons", "Armor", "Rings and amulets", "Reagents", "Mixtures", "Scrolls", "Potions", "Items", and "Special items" in Ultima V. An empty list is omitted. A stone or a quest item already used is "Skull (used)".
- Virtues: each with its value beside it in bold, as "Honesty 55   Compassion 60", and "Avatar" for a completed one.
- Headings: "In the party" and "Not in the party". The games with one character have none.
- An Ultima III disk with a roster and no party: "No party is formed." in place of the position line, then the heading "Roster".
- A save's file selected inside an open image has the same preview, and "Saved game" is its default view under "View as".

## Dialog

Title: "Characters on <volume>:<file name>" for a saved game in a file, and "Characters on <image name>" for a disk with no file system.

The layout, the inset areas, and the sizes are the Wizardry character dialog's. The size is the same for every entry of the list.

### List

- Ultima III, IV, and V: "Party" at the top, then the group "In the party", then the group "Not in the party". A group with no characters isn't displayed.
- Each row of a character has the name, class, and level. "Party" has the number of members, as "4 members", or "1 member".
- Ultima I and II have no list. The character's page has every field, the gold and food included.
- The dialog opens with the first member selected.

### Character

| Label         | Control                                                      |
|---------------|--------------------------------------------------------------|
| (header)      | Read-only text: the name, and "Level N" at the right with the button "Level up..." in Ultima III, IV, and V. Under it, a line with the race, class, and sex, and "Experience N" at the right |
| Name          | Edit, in a game where it can be changed                      |
| Attributes    | A number edit with up and down buttons for each attribute, with its full name |
| Condition     | The heading of the rows from Status to Gold                  |
| Status        | Drop-down of the game's statuses. Not in Ultima I and II     |
| Hit points    | Two number edits, left and most, with "of" between them. One number edit in Ultima I and II. The most is read-only in Ultima IV, whose level is its hundreds. Left is read-only while the status is Dead or Ashes |
| Magic points  | Number edit, then "of N". Read-only for a class with no magic |
| Experience    | Number edit in Ultima I and II, then "Level N" where the level is known |
| Food          | Number edit, in Ultima I, II, and III                        |
| Gold          | Number edit, in Ultima I, II, and III. "Coin" in Ultima I, 1986 |
| Weapon        | Drop-down of the game's weapons, with "Hands" first          |
| Armor         | Drop-down of the game's armor, with "Skin" first             |
| Readied spell | Drop-down, in Ultima I, 1986, and Ultima II                  |
| Inventory     | The button "Add items..." at the right of the heading, and a list with the columns Item and Count. It has only the items the character carries, in groups "Weapons", "Armor", "Spells", and "Items" that collapse as in the other lists of the app |
| Marks, Cards  | A check box for each, in Ultima III                          |
| Location      | Read-only, in Ultima I and II, as "The Lands of Lord British (column 40, row 40)", and the button "Move to a safe place" |
| Transport     | Read-only, in Ultima I, as "On foot"                         |
| Location      | At the bottom, in Ultima III, IV, and V: "In the party" or "Not in the party", and the button "Remove from party" or "Add to party" |
| (note)        | Warnings and validation messages                             |

#### Counts in an inventory

The lists of the character and of the party work the same way.

- The Count cell of the selected row has a number edit with up and down buttons. F2, a double-click on the row, or a click on the number or its buttons starts an edit. Enter ends it and returns to the list, Esc returns to the count from before it, and Enter in the list is OK.
- Up and Down go to a group's heading too. Left closes the group and Right opens it. No item is selected while a heading has the focus.
- Delete sets the selected item's count to 0. An item whose count is 0 is muted, and is in the list until the dialog closes. OK writes the 0 to the disk, so the item isn't in the list the next time.
- Setting the weapon or the armor to one the character doesn't carry adds it with a count of 1, in a game whose count includes the equipped item. Setting the count of the equipped item to 0 sets the weapon to "Hands", and the armor to the game's word for none.

#### Numbers

A number has thousands separators, and they are added while the user types.

#### Names

A name with no lowercase letter on the disk is displayed in mixed case, as "Rob" or "Lokil II", and an edit of it is written in capitals.

Ultima V has six pieces of equipment, below the magic points: drop-downs "Helmet", "Armor", "Left hand", "Right hand", "Ring", and "Amulet", each with "None" first. A drop-down for a hand has the items for one hand and for both.

An Ultima IV companion who hasn't joined has every field disabled, and the note is "This companion hasn't joined the party. Add the companion to the party to make changes."

### Party

Displayed at the right when "Party" is selected.

| Label       | Control                                                        |
|-------------|----------------------------------------------------------------|
| (header)    | "Party", "4 members" at the right, and the name of each member on one line, in party order |
| Location    | Read-only, as "Britannia (column 86, row 108)", or "Column 86, row 108" for a map with no name, and the button "Move to a safe place" |
| Transport   | Read-only: "On foot", "Horse", "Ship", "Balloon", or "Transport N" for another value |
| Supplies    | Number edits, two in a row: Food, Gold, Torches, Gems, Keys, Sextants. Ultima IV and V. The sextant of Ultima V is in its inventory |
| Inventory   | As in a character, with the groups "Weapons", "Armor", "Reagents", and "Mixtures". Ultima IV and V |
| Virtues     | For each of the eight, a number edit and a check box "Avatar". The number is disabled while it is checked. Ultima IV |
| Stones      | Eight check boxes: Blue, Yellow, Red, Green, Orange, Purple, White, Black. Ultima IV |
| Runes       | Eight check boxes, by virtue. Ultima IV                        |
| Quest items | Drop-downs "Bell", "Book", "Candle", and "Skull" with "None", "In the party", and "Used"; check boxes "Horn", "Wheel", "Key of Courage", "Key of Love", and "Key of Truth". Ultima IV |

- Ultima III has only the header, Location, and Transport, and the muted text "Each character has separate food, gold, and items."
- The virtues, stones, runes, and quest items are on a second page of the Party details, so the size doesn't change. The pages are "Supplies" and "Quest".
- Ultima V's inventory has the groups "Weapons", "Armor", "Rings and amulets", "Reagents", "Mixtures", "Scrolls", "Potions", "Items", and "Special items". "Items" has the skull keys, magic carpets, and the grapple. "Special items" has the shards, the quest's items, and the moonstones. An item the party has or hasn't, as the sextant, has a count of 1 or 0.

### Buttons

"Undo changes", OK (Enter), and Cancel (Esc). Undo changes applies to the selected entry, and is disabled when the entry has no unsaved changes. The list has the focus after it. OK is disabled while any field is invalid or nothing changed.

Disabled tooltips:

- Add to party: "The party is full.", or "No party is formed on this disk."
- Remove from party: "The party needs at least one member.", or "The first character can't leave the party." in Ultima IV and V
- Add to party and Remove from party, when a member's record can't be read: "The record of a party member is damaged on this disk."
- Level up...: "The character isn't in the party." for an Ultima IV companion who hasn't joined
- Hit points left of a dead character: "The character is dead. Choose another status to change the hit points."
- Hit points most in Ultima IV: "In Ultima IV, the maximum hit points are 100 for each level. Use Level up... to change them."
- Magic points of a class without magic: "This class has no magic points."
- Move to a safe place, when the disk has the party or the character there: "The party is already there, outside Lord British's castle." or "The character is already there, at the starting place of a new game."

In a game with no confirmed safe place, "Move to a safe place" isn't displayed. In a game whose membership can't be edited, the buttons for it aren't displayed. If check C-15 fails for removal, Ultima IV has "Add to party" for a companion who hasn't joined, and "Remove from party" isn't displayed.

### Actions

- Move to a safe place: the location changes to the safe place and the transport to "On foot". The note is "The party will be outside Lord British's castle, on foot." in Ultima III, IV, and V, or "The character will be at the starting place of a new game, on foot." in Ultima I and II. With a vehicle in use, a second sentence is "The ship is lost.", with the vehicle's name.
- Add to party: the character moves to the end of "In the party". Remove from party: the character moves to "Not in the party". The selection stays on the character. In Ultima V, a character who leaves stays at the inn in Britain. An Ultima IV companion who joined and left in the same edit has no changes.

### Validation messages

A value that is the same as on the disk is valid, and has no message.

- "Enter a whole number."
- "Enter the hit points left from 1 to N."
- "Enter hit points from 0 to N." in Ultima I and II
- "Enter the maximum hit points from 1 to N."
- "Enter the magic points from 0 to N."
- "Enter the experience from 0 to N."
- "Enter food from 0 to N."
- "Enter gold from 0 to N.", or "Enter coin from 0 to N." in Ultima I, 1986
- "Enter the ATTRIBUTE from 0 to N.", such as "Enter the strength from 0 to 25.". In Ultima III, the most depends on the race and the attribute
- "ITEM: enter a count from 0 to N."
- "Enter each virtue from 1 to 99, or check Avatar."
- "Use 1 to N letters, digits, or spaces."
- "ITEM is equipped, so its count must be at least 1." in a game whose count includes the equipped item

### Warnings

A warning doesn't disable OK.

- For equipment the class can't use: "The character's class can't use ITEM in the game."
- In Ultima II: "The character needs a higher agility to use ITEM in the game.", with "strength" for armor
- In Ultima V: "The character needs a strength of N to use all of this equipment in the game.", and "The character needs both hands to use ITEM in the game."
- In Ultima IV, for each combination the game can't produce:
  - "The party is an Avatar in VIRTUE without its rune. The game can't produce this."
  - "The bell, book, and candle are used in that order in the game."
  - "In the game, a party can't have more members than the first character's level."

The texts about equipment are final only after C-7, which finds what the game does with it.

## Level dialog

For Ultima III, IV, and V. Title: "NAME: Level up"

- Instructions at the top, muted: "Drag the slider to set the experience. The level, hit points, and attributes follow the game's rules for each level gained." In Ultima III, whose levels don't change the attributes: "Drag the slider to set the experience. The level and hit points follow the game's rules for each level gained."

| Label             | Control                                                      |
|-------------------|--------------------------------------------------------------|
| "Experience:"     | Slider with a step for each level, and a number edit         |
| "Level:"          | Read-only: the level before and after, as "1 → 2", or just the level when it doesn't change |
| "Max hit points:" | Number edit. In Ultima III, "from X to Y" is beside it, with the values that are possible in the game for the level. In Ultima IV and V, the edit is disabled, and beside it is "100 for each level" or "30 for each level" |
| "Max magic:"      | Read-only: the most the game allows for the class and the attributes |
| "Attributes:"     | A number edit with up and down buttons for each attribute, two in a row, and its change from the start beside it, as "+3" in the good color or "-2" in the bad color |

- A field with a value outside its limits changes to the limit when the user moves to another field. A typed attribute isn't rolled.
- Button "Reroll" in Ultima IV and V, and beside it, muted: "The game rolls dice for attribute changes. Reroll rolls them again." Reroll is disabled while the level isn't higher
- Buttons: OK (Enter) and Cancel (Esc).

## Add items dialog

Title: "Add items to NAME", or "Add items to the party".

- "Search:": an edit with the hint "Search items". The list has the items with that text in their name, in any case.
- A list with every item of the game in the groups of the inventory, and the columns Item and Count. A count is edited as in the inventory. An item with a count of 0 is muted.
- Below the list: "ITEM: enter a count from 0 to N." for an invalid count, or "No items match." when the list is empty.
- Buttons: "Add" (Enter) and "Cancel" (Esc). Add is disabled while nothing changed or a count is invalid. It changes the inventory in the editor. The disk is written by the editor's OK.

## Unsaved changes

Cancel, Esc, and the close box with unsaved changes open a message box, "Edit characters":

- Text: "Discard changes to 1 character?", or "Discard changes to 3 characters?" with the count. With changes to the party only: "Discard changes to the party?" With both: "Discard changes to the party and 1 character?", or "and 3 characters?"
- Buttons: "Discard" and "Keep editing". Keep editing is the default, and Esc and the close box of the message box do the same.

## Keyboard

- Tab and Shift+Tab move through the list and every field: the list, "Level up...", the name, the attributes from top to bottom, the fields from Status to Readied spell, "Add items...", the inventory's list and its count, the marks and cards, the membership's button or the location's, and the dialog's buttons. In the Party details: the list, the pages, the location's button, the supplies, the inventory, then the dialog's buttons; on the Quest page, the virtues, the quest items beside them, the stones, and the runes.
- A disabled control is skipped.
- Up and Down move in the list, and the right side follows the selection. Left and Right change the page while the pages have the focus. Space changes a check box.
- Alt with an access key focuses a field or presses a button. The key of the first mark focuses it and doesn't change it. Tab moves to the fields with no key.
- Enter is OK, and Esc is Cancel.

| Dialog    | Access keys |
|-----------|-------------|
| Character | N list, L Level up, A Name, T the first attribute, S Status, H Hit points, M Magic points, E Experience, F Food, G Gold or Coin, W Weapon or Left hand, R Armor, Y Readied spell, I inventory, D Add items, K the first mark, V Move to a safe place, P Add to party or Remove from party, U Undo changes |
| Party     | N list, V Move to a safe place, F Food, I inventory, D Add items, T the first virtue, B the first stone, R the first rune, Q the first quest item, U Undo changes |
| Add items | S Search, I list |
| Level     | E slider, X experience, H Max hit points, T the first attribute, R Reroll |

## Messages

In a message box, "Edit characters". FILE is the image's file name for a disk with no file system.

- Disk changed: "FILE changed on the disk since the editor opened. Nothing was written."
- Backup failed: "The disk wasn't changed: a backup copy of it couldn't be saved (0x80070005).", with the error code.
- Write failed: the reason from the write, then "The disk wasn't changed."
