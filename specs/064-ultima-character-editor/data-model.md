# Data Model: Ultima Character Editor

The offsets are in [research.md](research.md) and [survey.md](survey.md). A field marked "open: R-nnn" or "Place open" has no confirmed place on the disk, so it isn't in the dialog. The highest number of a range below is the cap to confirm. Until C-5 confirms it, the limit is the highest value seen for the field on a real save, and a range marked "Cap open" has no cap from a source (FR-014).

## UltimaField (Machines/Apple2/Common)

One field that the editor reads and writes.

| Member | Type | Notes |
|--------|------|-------|
| id | enum | Name, HitPointsLeft, HitPointsMost, Attribute, Experience, Food, and so on |
| index | int | For a field in a list: which attribute, weapon, reagent, or virtue |
| label | text | From the UI contract |
| scope | enum | Character or Party |
| offset | int | From the start of the character's record, or of the party's data |
| encoding | enum | Byte, Word, Bcd1, Bcd2, Float, Letter, Bit, Mask, Flag, Index, Text, HighText, HighTextEnd |
| textBytes | int | The size of a text field. `most` is then the most characters |
| least, most | int | The game's range. Until the cap is confirmed, `most` is the highest value seen on a real save (FR-014) |
| isConfirmed | bool | False for a field whose place isn't confirmed in the game. It isn't written (FR-047). A cap that isn't confirmed doesn't make it false |

`UltimaFields::Read(buffer, field)` and `Write(buffer, field, value)` convert one field. `Write` changes only that field's bytes.

## Encodings

| Encoding | Bytes | Can store |
|----------|-------|-----------|
| Byte | 1 | 0 to 255 |
| Word | 2, low byte first | 0 to 65,535 |
| Bcd1 | 1 | 0 to 99 |
| Bcd2 | 2, high byte first | 0 to 9,999 |
| Float | 5 | Whole numbers up to 4,294,967,295 exactly |
| Letter | 1, high bit set | A status |
| Bit | One bit | Yes or no |
| Index | 1 | An entry of a list |
| Text | `textBytes` | ASCII, with zeros after the last character |
| HighText | `textBytes` | The same, with the high bit set |
| HighTextEnd | `textBytes` | The same, with the high bit clear in the last character |

## Fields by game

### Ultima, 1981 (R-007)

| Field | Encoding | Range |
|-------|----------|-------|
| Hit points, gold | Float, array `C` | 0 to 99,999 |
| Attributes (6): Strength, Agility, Stamina, Charisma, Wisdom, Intelligence | Float, array `C` | 0 to 99 |
| Food, experience | Float, `FO` and `EP` | 0 to 99,999 |
| Weapons (15), armor (5), spells (10) | Float, arrays `PW`, `AR`, `SP` from 1 | 0 to 99,999 |
| Gems (4) | Float, `G1` to `G4`. The editor adds the ones that aren't in the save | 0 to 99,999 |
| Equipped weapon and armor | Float, `RE(1)` and `RE(2)`, 0 for none | An item with a count of at least 1 |
| Readied spell | Float, `RE(0)`, 0 for none | 0 to 10 |
| Level | From the time, `TI` | Displayed and not written |
| Name, race, class, position, continent, transport, time | | Read-only |

### Ultima I, 1986 (R-008)

| Field | Encoding | Range |
|-------|----------|-------|
| Hit points, food, coin, experience | Word | 0 to 9,999 |
| Attributes (6) | Word | 0 to 99 |
| Weapons (15), armor (5), spells (10) | Byte | 0 to 255 |
| Gems (4) | Byte | 0 to 255 |
| Equipped weapon and armor | Index from 1, 0 for none | An item with a count of at least 1 |
| Readied spell | Index from 1, 0 for none | 0 to 10 |
| Level | Computed | Experience / 1,000 + 1, read-only |
| Name | ASCII, 14 | 1 to 13 |
| Vehicles, race, class, sex, position, transport | | Read-only |

### Ultima II (R-009)

| Field | Encoding | Range |
|-------|----------|-------|
| Hit points, food, experience, gold | Bcd2 | 0 to 9,999 |
| Attributes (6) | Bcd1 | 0 to 99 |
| Torches, keys, tools | Bcd1 | 0 to 99 |
| Weapons (9), armor (6), items (16) | Bcd1 | 0 to 99 |
| Spells (9) | Bcd1 | 0 to 99 |
| Equipped weapon and armor | Index from 1, 0 for none | An item with a count of at least 1. A warning when the attribute's raw BCD byte isn't more than 8 times the item's number |
| Readied spell | Index from 1, 0 for none | 0 to 9 |
| Level | Computed | Experience / 100, read-only |
| Name | High-bit ASCII, 16 | 1 to 15 |
| Race, class, sex, position, period | | Read-only |

### Ultima III (R-010, R-011)

All of these are in the character's record. The party has no stores.

| Field | Encoding | Range |
|-------|----------|-------|
| Status | Letter | Good, Poisoned, Dead, Ashes |
| Strength, Dexterity, Intelligence, Wisdom | Bcd1 | 0 to the cap for the race, 25 to 99 |
| Hit points left | Bcd2 | 1 to the most for a living character, 0 for Dead and Ashes |
| Hit points most | Bcd2 | 1 to 2,550, or to 2,500 for a character that starts with 100: R-010. Set in the Level dialog |
| Experience | Bcd2 | 0 to 9,999. Set in the Level dialog |
| Magic points | Bcd1 | 0 to the most for the class: R-010 |
| Food | Bcd2 | 0 to 9,999 |
| Gold | Bcd2 | 0 to 9,999 |
| Gems, keys, powders, torches | Bcd1 | 0 to 99 |
| Weapons (15), armor (7) | Bcd1 | 0 to 99, with the equipped one included |
| Equipped weapon and armor | Index from 0 | Weapon 0 to 15, armor 0 to 7. An item with a count of at least 1, or hands and skin |
| Marks (4), cards (4) | Bit | Yes or no |
| Level | Computed | Experience / 100 + 1, read-only |
| Name | High-bit ASCII, 13 | R-016 |
| Race, class, sex | | Read-only |

A count includes the equipped item, confirmed by C-7: R-010. The exotic weapon and armor have no restriction by class.

### Ultima IV, a member (R-012)

| Field | Encoding | Range |
|-------|----------|-------|
| Status | Letter | Good, Poisoned, Asleep, Dead |
| Strength, Dexterity, Intelligence | Bcd1 | 0 to 50 |
| Hit points left | Bcd2 | 1 to the most, 0 for Dead |
| Hit points most | Bcd2 | Read-only; follows the level |
| Experience | Bcd2 | 0 to 9,999. Set in the Level dialog |
| Magic points | Bcd1 | 0 to the most for the class, up to 99 |
| Equipped weapon and armor | Index | Weapon 0 to 15, armor 0 to 7. Any, since the counts don't include it |
| Level | The hundreds of the most hit points | 1 to 8, read-only |
| Name | High-bit ASCII, 15 | R-016 |
| Class, sex | | Read-only |

### Ultima IV, the party (R-013, R-014)

| Field | Encoding | Range |
|-------|----------|-------|
| Food, gold | Bcd2 | 0 to 9,999 |
| Torches, gems, keys, sextants | Bcd1 | 0 to 99 |
| Reagents (8), mixtures (26) | Bcd1 | 0 to 99 |
| Weapons (15), armor (7) | Bcd1 | 0 to 99, without the equipped ones |
| Virtues (8) | Bcd1 | 1 to 99, or Avatar, stored as 0 |
| Stones (8), runes (8) | Bit | Yes or no |
| Bell, book, candle | Bit, and a bit for used | None, In the party, Used |
| Parts of the key (3) | Bit | Yes or no |
| Horn, wheel | Byte | 0 or 1. Another value on the disk is Yes |
| Skull | Byte | 0 none, 1 in the party, $FF used |
| Size | Byte | 1 to 8. Changed by adding and removing members |
| Position, transport | Byte | Changed by the action for a safe place |

### Ultima V (R-015)

| Field | Encoding | Range |
|-------|----------|-------|
| Status | Letter | Good, Poisoned, Asleep, Dead, Charmed |
| Strength, Dexterity, Intelligence | Bcd1 | 0 to 30 |
| Hit points left | Bcd2 | 1 to the most, 0 for Dead |
| Hit points most | Bcd2 | 30 to 240. Set in the Level dialog |
| Experience | Bcd2 | 0 to 9,999. Set in the Level dialog |
| Level | Bcd1 | 1 to 8. Set in the Level dialog |
| Magic points | Bcd1 | 0 to the intelligence for the Avatar and a mage, to half of it for a bard, and 0 for the other classes |
| Food, gold (party) | Bcd2 | 0 to 9,999 |
| Equipment | Index | An item number plus 1, or 0 for none, in six bytes in any order. An item in each of six places: helmet, armor, left hand, right hand, ring, and amulet |
| Keys, gems, torches, skull keys, magic carpets, armaments, reagents, mixtures, scrolls, potions (party) | Bcd1 | 0 to 99 |
| Grapple, special items, moonstones (party) | Flag | 0, or $FF for one the party has |
| In the party | Byte | 0 for a member. Changed by adding and removing members |
| Name | High-bit ASCII, 8 | R-016 |
| Class, sex | | Read-only |

## UltimaSavedGame (Machines/Apple2/Common)

A disk's saved game, decoded for the editor.

| Member | Type | Notes |
|--------|------|-------|
| game | enum | Ultima1981, Ultima1, Ultima2, Ultima3, Ultima4, Ultima5 |
| sectors | bytes | The whole disk as read when the dialog opened |
| characters | list | Each with its place in the buffer, its slot, and whether it is in the party |
| members | list of int | The party, in order. Empty for Ultima I and II |
| partyAt | places | The party's data in the buffer |

For Ultima III, a member is listed once, with the values in the party's records (R-011).

## UltimaEditSession (Model)

- `Open(sectors)`: decodes the disk. It fails when no Ultima saved game is found.
- `GetEntries()`: the list's entries. Ultima III, IV, and V have Party first, then the members in order, then the other characters. Ultima I and II have one entry, and the dialog has no list.
- `GetFields(entry)`: the fields of the entry that are confirmed, in the order of the contract.
- `SetName(entry, text)`: the name, in a game whose name field is confirmed.
- `SetNumber(entry, field, text)`: a number from its text. Text that isn't a number marks the field as unreadable, and the value is as it was.
- `SetStatus(entry, status)`: Dead, or Ashes in Ultima III, sets the hit points left to 0. A living status after either sets them to 1 when they are 0.
- `SetEquipped`, `SetFlag`, `SetVirtue`: the lists, the check boxes, and the virtues.
- `ApplyLevelPlan(entry, planner)`: the result of the Level dialog.
- `GetAddMemberProblem`, `AddMember`, `GetRemoveMemberProblem`, `RemoveMember`: R-011, R-014, and R-015. The problem is the reason the change can't be made, or empty. An Ultima III disk with no party has no adding. The entries' positions don't change, and `GetMembers` has the party order.
- `CanMoveToSafePlace`, `MoveToSafePlace`, `GetSafePlaceNote`: R-007 to R-015.
- `UndoChanges(entry)`: the entry's values on the disk. For Party, that includes the members, the position, and the transport.
- `Validate(entry)`: field and message pairs. A value equal to the one on the disk is valid.
- `GetWarnings(entry)`: messages that don't block OK.
- `CountChanged()`, `GetDiscardQuestion()`, `CanCommit()`: as in the Wizardry session.
- `BuildSectors()`: a copy of `sectors` with every edit. Same size.
- `Commit(target)`: one write through `IRosterWriteTarget`.

### Rules

- Hit points left are at most the hit points most.
- A character's equipped item in Ultima I and III needs a count of at least 1 when the game's count includes it.
- An edit of an attribute doesn't change the magic points. Magic points over the new most are invalid only when they are edited.
- Adding and removing members is applied in `BuildSectors`, so an edit of a character is written to the record's new place.

### State transitions

```text
Good, Poisoned, Asleep ──Dead or Ashes──▶ hit points left 0, read-only
Dead, Ashes ──living status──▶ hit points left at least 1, editable
Outside the party ──Add to party──▶ last member (party not full)
Member ──Remove from party──▶ outside the party (at least one member left)
Anywhere ──Move to a safe place──▶ the game's safe place, on foot
Any ──Undo changes──▶ as on the disk
```

## UltimaLevelPlanner (Model)

- `SetExperience(value)`: the level by the game's rule, and the plan built from it.
- `SetLevel(level)`: the least experience for that level, for the slider.
- `SetHitPointsMost(value)`: only where the game allows more than one value for a level.
- `Reroll()`: new rolls for the attributes. The same level has the same result until then.
- `Apply(entry)`: the experience, level, hit points, and attributes.

| Game | Level | Changes |
|------|-------|---------|
| III | Experience / 100 + 1 | Hit points most: 100 more for each visit to Lord British, from the starting 100 or 150. The hundreds are at most the level, and at most 25. The tens and ones don't change. To confirm in C-4: R-010 |
| IV | 1 to 8, at 0, 100, 200, 400, 800, 1,600, 3,200, and 6,400 | Hit points most and left to 100 for each level, status Good, and each attribute up by 1 to 8, to 50 at most |
| V | 1 to 8, at Ultima IV's experience | 30 hit points most for each level, and an attribute. Open: R-015 |

A lower level reduces the hit points, and the attributes and the status aren't edited.

## ImageSectorsTarget (Model)

Implements `IRosterWriteTarget` for a disk image.

- `IsSameFile(bytes)`: the disk's sectors now equal the buffer read when the dialog opened.
- `Write(bytes)`: saves the backup copy before the first write, then calls `DiskOperations::WriteSectors`. On failure, the image is as it was, and the message has the reason.

## UltimaPreview (EmuCore)

`AddCharacters(sectors, ioParagraphs)`: opens an `UltimaSavedGame`, reads each field of `UltimaGameTables`, and adds a `RecordTable` for the members, one for the other characters, and one for the party's stores. Every decoder calls it after the position line and the map.

## DecodedFile additions

- `ultimaGame`: which game the preview is, or none.
- `ultimaCharacters`: the characters listed, for the disabled button's reason.
