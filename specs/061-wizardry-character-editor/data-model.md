# Data Model: Wizardry Character Editor

## WizardryCharacter (FileTypes)

The decoded editable fields of one record, and the means to put them back. A layout per game supplies the offsets: the 208-byte Wizardry I to III record ([research.md](research.md) R-001) or the 246-byte Wizardry V record (R-010). The awards of the 208-byte record, and the marks and deaths of the 246-byte one, are read and not written (R-018). The Wizardry V layout has the swimming skill, which is read and not written, a one-word maze location, the saved party counters, and the active party's flag (R-013).

| Field          | Type                | Range or rule                                        |
|----------------|---------------------|------------------------------------------------------|
| index          | int                 | Record number in the character zone                  |
| name           | string              | Read-only                                            |
| password       | string              | 0 to 15 printable ASCII characters; converted as Wizardry III and V read it (R-002) |
| inMaze         | bool                | Wizardry I to III; cleared by Return to town and Restore, copied by Join party |
| inParty        | bool                | Wizardry V's active party flag; cleared by Return to town and Join party |
| race, kind     | int                 | Read-only                                            |
| ageWeeks       | int                 | Edited as years 14 to 99; weeks past the year kept   |
| status         | int                 | 0 to 7; Lost is a choice only when Lost now (R-004)  |
| alignment      | int                 | Allowed set by class, or the one on the disk (R-003) |
| attributes[6]  | int                 | 3 to 18 each (R-006)                                 |
| gold           | uint64              | 0 to 999,999,999,999                                 |
| experience     | uint64              | 0 to 999,999,999,999; set only by the Level dialog   |
| level          | int                 | 1 to 9,999; set only by the Level dialog, with the highest level |
| hpLeft, hpMost | int                 | hpMost 1 to 9,999; hpLeft 0 to hpMost                |
| location[3]    | int                 | x, y, and level; set only by Return to town, Restore, and Join party; one packed word for Wizardry V |
| swim           | int                 | Wizardry V's swimming skill before Agility; read-only |
| awards         | int                 | The word at 206 in Wizardry I to III, a bit for each award; read-only |
| marks, rip     | uint64, int         | Wizardry V's monsters killed, three words at 162, and deaths, the word at 168; read-only |
| mazeState[24]  | byte                | Wizardry V's saved level flags and party counters; set only by Join party |
| spellsKnown    | uint64              | A bit for each spell; set by the Level dialog and the Spell book |
| mageSp[7], priestSp[7] | int         | Set to the game's formula with the spells known (R-011, R-013) |
| items          | list of item, equipped, cursed, identified | Read-only; displayed, and used for the alignment warning and the combat fields. Only the slots in the item count are read. Cursed and identified aren't read for Wizardry IV |

Encoding writes only the bytes of edited fields. After an edit of the level, Strength, or Luck, `WizardryCombatFields` writes the fields computed from them (R-014). The attribute words are rewritten with the other bits of each word kept.

## CharacterEdit (Model)

- `original`: the record as read.
- `edited`: the working copy.
- `IsChanged()`: whether any field differs.
- `Validate()`: a list of field and message pairs; empty when valid. A value equal to the one in `original` is valid (FR-045).
- `lost`, `restored`: whether the status was Lost when the editor opened, and whether the character was then restored.

## RosterEditSession (Model)

- `fileBytes`: `SCENARIO.DATA` or `PLAYER.DATA` as read when the dialog opened.
- `game`: Wizardry I, II, III, or V, from the file.
- `active`, `lost`: the edits, split by their edited status, so a restored character moves to `active`.
- `outParties`: the parties out in the maze, one for each square, with the members, the location text, and why a character can't join, for Join party. The limit is five characters in the room for Wizardry I, II, and III, and six on the square for Wizardry V.
- `IsInActiveParty(i)`: the in-maze flag with no maze level, displayed as "In a party". Return to town is available, and Join party isn't.
- `GetWarnings(i)`: a list of messages for the alignment rules (R-003), and for a Wizardry III character without the descendant mark (R-018).
- `itemNames`: Wizardry V's item names, from the disk's sectors; empty when they can't be read.
- `GetItems(i)`: the character's items by name, as `WizardryItemLists`: the equipped and the carried ones, with their states.
- `itemRecords`: Wizardry V's item records, as `WizardryItemRecords`; empty when they can't be read. The alignment warning and the combat fields use them.
- `GetAwardsLine(i)`: the awards with their letters and meanings, or Wizardry V's marks and deaths.
- `mazeLevels`: Wizardry V's maze levels, each with its walls and block origins, from the disk sides in the image's folder.
- `MakePartyMap(member)`: the map of a party's level with its square marked and its members in the square's tooltip, or the text in its place. `MakeMapLegend()` returns the map's legend.
- `ReturnToTown(i)`, `JoinParty(i, member)`: the actions in R-005.
- `Restore(i)`: the Lost restore rule in R-004.
- `SetStatus(i, status)`: sets the status. For a character that was Lost, any status except Dead, Ashes, and Lost applies the restore rule first. A change to Dead or Ashes sets the hit points left to 0, and `SetNumber` doesn't change them for either status. A living status after either sets them to 1 when they are 0.
- `ApplyLevelPlan(i, planner)`, `SetSpellKnown(i, spell, known)`: the results of the Level dialog and the Spell book.
- `UndoChanges(i)`: the character as it is on the disk.
- `CountChanged()`, `GetDiscardQuestion()`: the characters with unsaved changes, and the question before they are discarded.
- `CanCommit()`: true when an edit changed and every edit is valid.
- `BuildBytes()`: the file with every changed record encoded. Same size as `fileBytes`.

### State transitions

```
Lost ──Restore──▶ OK, in town
Lost ──status edit──▶ OK to Stoned, in town
Lost ──status edit──▶ Dead or Ashes (hit points left 0)
In town ──Join party──▶ Out (location of chosen member)
In a party ──Return to town──▶ In town (in-maze clear)
Out ──Return to town──▶ In town (location zero, in-maze clear)
Any non-Lost ──status edit──▶ any non-Lost (hit points left 0 for Dead or Ashes, at least 1 after either)
```

## WizardryLevelPlanner and LevelPlan (Model)

- `LevelPlan`: the experience, level, highest level, hit point range and choice, attributes with their changes, new spells, spells known, and spell points.
- `SetExperience`, `SetLevel`, `SetHpMost`, `SetAttribute`: each rebuilds the plan. The rolls are stored by level, so the same level has the same result until `Reroll()`.
- `Apply(character)`: the plan's values into a character.

## WizardrySaveSlot (FileTypes)

One 512-byte slot of Wizardry IV's `WERDNA.DATA` (R-015).

| Field          | Type               | Notes |
|----------------|--------------------|-------|
| werdna         | WizardryCharacter  | The first 208 bytes, with the keys in `experience`. The in-maze flag and the location aren't read |
| groups[3]      | members, monster, name | Members 1 to 9 for a group with a monster; the monster is read-only, and the text changes only with the count (FR-041a). The count is read-only when the monster names can't be read |
| east, north, level, facing | word   | Read-only. `WizardryMaze::GetDisplayedLevel(level)` is the number the game displays |
| isUsed         | bool               | False at level 0 with the keys, position, facing, and combat fields of a slot never saved to. An edit doesn't change it |

`IsFree()` is true when `isUsed` is false. `Encode` writes only edited fields. `MakeStartBlock()` returns the embedded starting record. `SetName` writes a group's name as the game does. `GetItems(messages)` returns the equipped and the carried items by name, or by number without the messages. `GetDisplayName()` returns the name in the record, or "Save slot N" when it is blank.

## WizardryScenario::Party (FileTypes)

| Field  | Type           | Notes                                                       |
|--------|----------------|-------------------------------------------------------------|
| number | int            | From 1 in the order of level and square, or 0 for the only party |
| square | Square         | Level, x, y, and in Wizardry V the block                    |
| order  | two ints       | The square's words in the record, for grouping and sorting  |
| names  | list of text   | The members, in roster order                                |

`WizardryScenario::FindParties` returns the parties of Wizardry I, II, and III, and `WizardryRoster::FindParties` those of Wizardry V. Every character out in the maze and not Lost is in one.

## WizardryMaze::Level (FileTypes)

A Wizardry V level, from physical blocks 135 to 137 of its disk side (R-013, R-019).

| Field              | Type                 | Notes |
|--------------------|----------------------|-------|
| walls              | 512 bytes            | Two bits for the east and north side of each square |
| xOrigins, yOrigins | 16 bytes each        | The place of each block's southwest square |
| features           | a value for each square | None, Stairs, or Special, by block, x, and y. Stairs come before another entry on the same square |
| dark               | a flag for each square  | By block, x, and y |

`WizardryMaze::GetFeature(level, point)` is None for rock.

## WizardryItemRecords::Item (FileTypes)

A Wizardry V item, from zone 4 of `DRAGON.DATA` (R-014). Only the fields that were verified in the game are read.

| Field                               | Type | Notes |
|-------------------------------------|------|-------|
| type                                | int  | 0 is a weapon, 1 is armor |
| alignment                           | int  | 0 for any |
| isCursed                            | bool |       |
| isCritical                          | bool | A weapon with critical hits |
| classes                             | int  | A bit for each class |
| healing                             | int  | Can be negative |
| protection, resistance              | int  | A bit for each kind |
| armorClass, toHit                   | int  | armorClass is subtracted from the character's |
| damageDice, damageSides, damageBonus, range | int | For a weapon |
| swings                              | int  | 0 for the character's |
| monsterKinds                        | int  | For a weapon, a bit for each kind |
| bonuses[2]                          | int  | Added to the bytes at 134 and 135 of the character's record |

`TryRead(diskSectors, items)` returns false when a record can't be read.

`WizardryCombatFields::WriteWizardry5` computes the combat fields from every item of the character, as `CarriedItem`: the item's record, and whether it is equipped. `WizardryCombatFields::Write` does so for Wizardry I to III, from the equipped items only.

## WizardryMaze: Wizardry IV's levels (FileTypes)

Records of 1,024 bytes in `SCENARIO.DATA`, over disk sides B to E (R-017). The save disk has the table of contents and the map of the volume.

- `CountWizardry4Levels(disk)`: 0 when the table can't be read.
- `FindWizardry4Side(disk, level)`: the number of the side with a level, 2 for B, or 0.
- `FindWizardry4Level(disk, sides, level)`: a level's record from the disk or one of the other sides.
- `GetDisplayedLevel(level)`: -1 for 13, -2 for 14, and one less than the level for the rest.

`WizardryVolume::TryReadBlocks` with another side reads the blocks the save disk doesn't have. `WizardryScenario::MakeWizardry4Map` makes the map with the slots' numbers.

## WizardryMessages (FileTypes)

Wizardry IV's numbered text, from `ASCII.KRN` and `ASCII.HUFF` (R-015).

- `Open(strings, tree)`, `OpenDisk(sectors)`: from the two files' bytes, or from the disk they are on. Each fails for a missing file or a bad index.
- `Read(number)`: a message's characters as stored. It fails for a number with no message, or damaged data.
- `TryGetMonsterName(monster, isOne)`: message 13002 plus four times the monster number, or the next one for the plural.
- `TryGetItemName(item)`: message 14001 plus twice the item number.

`TryGetSpellName(spell)` returns the name of spell 1 to 50, message 5000 plus the spell, without the mark on the first spell of each spell level.

## SlotEdit and WizardrySlotSession (Model)

- `SlotEdit`: the block the edits apply to, the slot decoded from it, the working copy, and `Validate()`, a list of field, index, and message.
- `GetUsed()`, `GetFree()`: the slots with a saved game, and the free ones.
- `CanEditGroups(i)`: false when a group's monster in the slot has no name in the messages. The counts are read-only then.
- `Heal(i)`, `CopyTo(i, target)`, `FreeSlot(i)`, `UndoChanges(i)`: the actions in FR-042 to FR-045.
- `CountChanged()`, `GetDiscardQuestion()`: the slots whose bytes differ from the disk, and the question before the changes are discarded.
- `BuildBytes()`, `Commit(target)`: the whole file, written once through `IRosterWriteTarget`.

```
Used ──Free slot──▶ Free
Free ──Copy to slot, as the target──▶ Used
Used ──Copy to slot, as the target──▶ Used, replaced
Any ──Undo changes──▶ as on the disk
```

`GetSpellsLine(slot)` and `GetSpellsText(slot)` return the known spells on one line and by spell level, with names from the messages or from Wizardry I's table.

## IRosterWriteTarget (Model interface)

- `IsSameFile(fileBytes) -> bool`: the file on the disk equals the bytes read at open (FR-021).
- `Write(bytes) -> Outcome`: the same-size, in-place rewrite (R-008). On failure, the image is not modified.
