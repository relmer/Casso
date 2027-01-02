# Survey: Ultima Character Editor

A working note for the plan phase, from the code, tests, and specs on local master at `912a5248f`, on 2026-12-23. Nothing was built or run, and no web source was used. "Not decoded" means that no code reads the field. Where the note infers something, it is marked as an inference.

## Versions

| Game | Decoder | In scope |
|------|---------|----------|
| Ultima, 1981 (California Pacific) | `Ultima1981Save` | Yes |
| Ultima I, 1986 (Origin). The preview's title is "Ultima I: The Beginning" | `Ultima1Save`, `Ultima1Map` | Yes |
| Ultima II | `Ultima2Save` | Yes |
| Ultima III | `Ultima3Save` | Yes |
| Ultima IV | `Ultima4Save` | Yes |
| Ultima V | `Ultima5Save` | Yes |
| Akalabeth | None. The word isn't in the tree | No: it has no saved game |

The decoders are in `CassoEmuCore/Machines/Apple2/Common`, and their tests in `UnitTest/FileTypes`.

## Summary

No Ultima decoder has a writer. Each one reads a 140K or 13-sector buffer in DOS logical order.

| Game | Saved game's place | File system | Numbers | Characters |
|------|--------------------|-------------|---------|------------|
| 1981 | Sectors 416 to 427 of the 13-sector buffer, last sector first: track 32 of the disk. The game's file `BEVERY`. The character's name is in the catalog, as the file `NAME=<character>` | DOS 3.2, 13 sectors, with a second catalog outside the VTOC's chain | Applesoft 5-byte floats | 1 |
| I (1986) | File `U1.VARS`, at least 128 bytes | ProDOS | Binary, little-endian words, and counts of one byte | 1 |
| II | Track 4 sector 8, 256 bytes | None readable. The catalog is moved to track 17 sector 1, and the maps are files in it | BCD, high byte first | 1 |
| III | Party: track 3 sector 5. Members: sector 6. Roster: sectors 7 to 11 | None: raw sectors | BCD, high byte first | 4 members, 20 roster slots, 64 bytes each |
| IV | Files `ROST` (512 bytes) and `PRTY` (32 bytes) on Disk C | DOS 3.3, with the world map on tracks 0 to 15 outside the catalog | BCD, high byte first | 8, 32 bytes each |
| V | Files `ROSTER` (1,024 bytes) and `PRTY.DATA` (at least 48 bytes) on the Britannia disk | ProDOS, with the world map in blocks 152 to 279 | BCD, high byte first | 16 slots |

## Fields

### Ultima, 1981

The variables are found by a search, not at fixed offsets. `TryFindStats` finds the header of array `C`, and the simple variables are the 7-byte entries before it.

| Field | Place |
|-------|-------|
| Hit points, Strength, Agility, Stamina, Charisma, Wisdom, Intelligence, gold, race (from 1), class (from 1) | Array `C`, elements 0 to 9, in that order |
| Food, experience | Variables `FO` and `EP` |
| Position, continent | Variables `TX`, `TY`, and `FA` |
| Counts of weapons, armor, and spells | Arrays `PW` (15), `AR` (5), and `SP` (10), from element 1 |
| Name | The catalog entry `NAME=<character>` |

- Not decoded: sex, the equipped weapon and armor, transport, gems or other quest items, and level. The other Applesoft variables of the file aren't listed anywhere in the tree.
- A write needs an encoder for Applesoft floats. Only `ReadFloat` exists.
- A name edit would be a catalog edit, not an edit of the variables. Whether the name is also in a string variable is unknown.
- `Ultima1981Save.cpp` calls the place track 32, and spec 033 calls it track 26. Both are the same sectors: 26 is by 16 sectors to a track.

### Ultima I, 1986: `U1.VARS`

| Offset | Field | Encoding |
|--------|-------|----------|
| $02 | Continent | Low two bits |
| $06, $07 | Column, row | Byte |
| $0D, $0E | Equipped weapon, equipped armor | Index from 1, 0 for none |
| $11 to $15 | Armor counts (5) | Byte each |
| $17 to $25 | Weapon counts (15) | Byte each |
| $27 to $30 | Spell counts (10) | Byte each |
| $32 to $3B | Vehicle counts (10) | Byte each |
| $4A | Sex, 1 for female | Byte |
| $4B to $58 | Name, 14 bytes, ended by a byte under $20 | ASCII |
| $59 to $65 | Hit points, Strength, Agility, Stamina, Charisma, Wisdom, Intelligence | Words |
| $67, $69, $6B | Gold, race (from 1), class (from 1) | Words |
| $78 | Food | Word |

- Not decoded: experience, level, gems or other quest items, and the vehicle in use. The bytes $10, $16, $26, and $31, before the armor, weapon, spell, and vehicle counts, may be the count of "hands" and the like. That is an inference.
- The food, equipped items, and counts were found by changing memory in the game and reading its inventory screen. The rest was matched to a character made in Casso (spec 033, T798 and T801).

### Ultima II: track 4 sector 8

| Offset | Field | Encoding |
|--------|-------|----------|
| $04 to $13 | Name, ended by 0 | High-bit ASCII |
| $14 | Sex, F or M | High-bit ASCII |
| $15, $16 | Class, race, each from 0 | Byte |
| $17, $18 | Period, area: the map's file `MAP <period><area>` | Byte |
| $19 to $1E | Strength, Agility, Stamina, Charisma, Wisdom, Intelligence | BCD byte each |
| $1F, $21, $24, $26 | Hit points, food, experience, gold | BCD, two bytes each |
| $28, $29 | Column, row | Byte |
| $32, $33, $34 | Torches, keys, tools | BCD byte each |
| $45 to $4D | Weapon counts (9) | BCD byte each |
| $65 to $6A | Armor counts (6) | BCD byte each |
| $A4 to $B3 | Item counts (16) | BCD byte each |

- Not decoded: the equipped weapon and armor, spells, transport, and level. $23, between food and experience, is unread.
- The inventory's offsets are the PC version's plus 4. They weren't checked in the Apple II game, so they need a check before a write (FR-047).

### Ultima III: track 3

The party sector: size at $01, column at $03, row at $04, and each member's roster slot, from 1, at $06 to $09. The transport's tile is at $00, by the header comment, and isn't read. The members' characters are in sector 6, in party order.

| Offset in a character | Field | Encoding |
|--------|-------|----------|
| $00 to $0D | Name, ended by 0 | High-bit ASCII |
| $11 | Status: G, P, D, A | High-bit ASCII |
| $12 to $15 | Strength, Dexterity, Intelligence, Wisdom | BCD byte each |
| $16, $17, $18 | Race, class, sex, as letters | High-bit ASCII |
| $19 | Magic points | BCD byte |
| $1A, $1C, $1E, $20, $23 | Hit points left, most, experience, food, gold | BCD, two bytes each |
| $28 | Equipped armor, 0 to 7 | Byte |
| $30 | Equipped weapon, 0 to 15 | Byte |

- Not decoded: $0E to $10, $22, $25 to $27, $29 to $2F, and $31 to $3F. The two gaps after the equipped armor and weapon are 7 and 15 bytes, the number of armors and weapons after "Skin" and "Hands", so they are probably the counts of each. That is an inference. Marks, cards, gems, keys, powders, and torches aren't decoded. FR-305 of spec 033 requires the marks in the preview, so the gap predates this spec.
- The offsets past the stats are from a published layout, and spec 033 (T792) states that they need a check in the game.
- The level isn't decoded. Whether it is stored or follows from another value is open.
- A member is on the disk twice: in sector 6, and in the roster as it was when the party was formed. The preview displays the first. Which copy the game reads on resume, and when it writes the roster back, is open (FR-037).
- `IsFound` requires a formed party, so a disk that has a roster and no party isn't recognized (FR-045).

### Ultima IV: `ROST` and `PRTY`

| Offset in a character | Field | Encoding |
|--------|-------|----------|
| $00 to $0F | Name, ended by 0 | High-bit ASCII |
| $10 | Sex: $7B for female, $5C for male in the tests | The game's glyph |
| $11 | Class, 0 to 7: Mage, Bard, Fighter, Druid, Tinker, Paladin, Ranger, Shepherd | Byte |
| $12 | Status: G, P, S, D | High-bit ASCII |
| $13 to $15 | Strength, Dexterity, Intelligence | BCD byte each |
| $16 | Magic points | BCD byte |
| $18, $1A, $1C | Hit points left, most, experience | BCD, two bytes each |
| $1E, $1F | Equipped weapon (0 to 15), armor (0 to 7) | Byte |

- `ROST` $100 to $107 has the eight virtues, a BCD byte each: Honesty, Compassion, Valor, Justice, Sacrifice, Honor, Spirituality, Humility.
- `PRTY` $00 and $01 have the party's column and row.
- Not decoded: $17 of a character, `ROST` $108 to $1FF, and `PRTY` $02 to $1F. The food, gold, torches, gems, keys, sextants, reagents, mixtures, stones, runes, items, and the counts of weapons and armor aren't decoded. FR-304 of spec 033 requires the food, gold, reagents, keys, stones, and runes, so the gap predates this spec.
- The level isn't read from the disk. `AddCharacter` displays the most hit points divided by 100. The 4am save matched the game's Ztats screen with it.
- All eight records can have a character. The size of the party isn't read, so whether a record is in the party is open.
- A completed virtue's value is open.

### Ultima V: `ROSTER` and `PRTY.DATA`

`ROSTER` has 16 names of 8 bytes from $00, high-bit ASCII with the high bit clear in the last letter, then 16 records of 16 bytes from $80.

| Offset in a record | Field | Encoding |
|--------|-------|----------|
| 0 | In the party when 0 | Byte. Other values may be a place; not decoded |
| 1 | Sex: $3D for female | The game's glyph |
| 2, 3 | Class (A, F, B, M), status (G, P, S, D) | High-bit ASCII |
| 4 to 7 | Strength, Dexterity, Intelligence, magic points | BCD byte each |
| 8, 10, 12 | Hit points left, most, experience | BCD, two bytes each |
| 14 | Level | BCD byte |

- `ROSTER` $180 and $182 have food and gold, BCD, two bytes each.
- `PRTY.DATA` has the column and row at $00 and $01, the year at $1A (two bytes), and the month, day, hour, and minute at $1C to $1F.
- Not decoded: byte 15 of a record, `ROSTER` $184 to $3FF, and the rest of `PRTY.DATA`. Equipment, reagents, mixed spells, keys, gems, torches, scrolls, potions, shards, and transport aren't decoded.
- The decoder checks only the woz-a-day Britannia disk, after a step in the game.

## How the preview reaches a decoder

- `DiskSaveTable` (`CassoEmuCore/FileTypes`) has an entry for each game: a test of the disk's sectors, and a decoder to a `DecodedFile`. Ultima I (1986) also has a companion entry for the game disk, for the map.
- `DiskImagePreviewer::TryDecodeDiskSave` calls `DiskSaveTable::DecodeImage`. It is called for a disk with no file system, and for a DOS 3.3 or ProDOS disk. The result has a "Saved game" view beside the catalog.
- Only a selected disk image has this preview. Selecting `U1.VARS`, `ROST`, or `ROSTER` inside an open image previews a plain file. FR-003 is new behavior, except for the disk.
- `DecodedFile::rosterCharacters` is -1 for every Ultima disk, so the preview's toolbar has no "Edit characters..." button. `rosterImage`, `rosterFile`, and the other fields of the roster are set only in `PreviewSavedGame`, for Wizardry.
- There is no `SaveSummary` class in the tree.

### Tests

- Each decoder has unit tests with a disk built in memory: `Ultima1981SaveTests`, `Ultima1SaveTests`, `Ultima1MapTests`, `Ultima2SaveTests`, `Ultima3SaveTests`, `Ultima4SaveTests`, and `Ultima5SaveTests`. The `MakeDisk` helpers can be reused.
- `ScenarioTests/GameDataTests.cpp` has on-demand tests with real disks for Ultima III and IV. They compare whole card lines, such as "Str 50   Dex 49   Int 32" and "Good   HP 632 / 800   MP 32", so the preview work changes them. There are none for Ultima I, II, or V.

### Cause of the unpaired attributes

- `Ultima3Save::MakeTable` has one heading, "Str / Dex / Int / Wis", and one cell, "20 / 15 / 5 / 10". Ultima IV and V have the same with three attributes.
- `PreviewTextView::FillRows` selects the widest `TableForm` that fits. In `TwoFields`, `ThreeFields`, and `FourFields`, `PreviewText::AddFieldRows` writes the heading and then the cell, so the labels and the values are apart. `Cards` has them paired. `Table` has the same heading above the values.
- Wizardry has the fix in place: `RecordTable::Record::heading`, `details`, `notInFields`, and `Paragraph::shortRuns` and `cellRuns`. The Ultima decoders don't use them.
- Ultima I and II use plain paragraphs, not a `RecordTable`. Their attributes are paired, on two lines of three.
- In a card, Ultima IV's virtues are one run without a style.

## The Wizardry editor's parts

| Part | Where | For Ultima |
|------|-------|------------|
| `IRosterWriteTarget` | `CassoExplorer/Model` | Reusable. It has one span of bytes for one file, and Ultima IV and V each have two files, so the plan needs a span for the whole disk or a list of edits |
| `RosterEditSession::WriteFile`, `GetEditBlockReason`, `TryParseNumber` | `CassoExplorer/Model` | Reusable as they are, and static. Move them to a shared class |
| The backup copy and the compare before the write, `ImageRosterTarget` | `ExplorerProperties.cpp`, in the file only | The backup is reusable once it is moved out. The write calls `RewriteFile`, which is for Pascal only |
| `RosterEditSession`, `CharacterEdit` | `CassoExplorer/Model` | Wizardry only. The pattern applies: original and edited copies, `unreadable` fields, `Validate`, `UndoChanges`, `CountChanged`, `GetDiscardQuestion`, `CanCommit`, `BuildBytes`, and `Commit` |
| `WizardrySlotSession` | `CassoExplorer/Model` | Wizardry IV only |
| `WizardryCharacterPanel` | `WizardryCharacterDialog.h` | Mostly reusable: the inset areas, the list, the columns, access keys, and button widths. It has a pointer for the spell grid |
| `WizardryCharacterDialog` | `CassoExplorer` | Wizardry only. The Cancel question and the fixed size are the model |
| `AppleFilePropertiesPanel`, `DxuiTextInput::SetSpinRange` | Shared | Reusable as they are |
| `CassoExplorerCommands::kEditCharacters` | `CassoExplorerCommands.h` | Reusable. Its tooltip is general |
| `ExplorerCommandManager::GetEditCharactersBlock` | `Window/Managers` | The reason for a file with no roster is "The file isn't a Wizardry roster." |
| `ExplorerProperties::ShowWizardryCharacters` | `Window/Managers` | Wizardry only. The Ultima dialog needs a branch by game |

## Writing

- `DiskOperations::RewriteFile` returns `ERROR_NOT_SUPPORTED` for any volume except Apple Pascal. No in-place rewrite exists for DOS 3.3 or ProDOS. `Dos33Volume::Write` and the ProDOS write replace the file, which can move its sectors and change the catalog, so they don't satisfy FR-030.
- `DiskOperations::ReadSectors` calls `OpenVolume`, which fails for a disk with no file system. Ultima II and III need `DiskImageSession::OpenImage` with `requireFilesystem` false, as `IsUnrecognized` does.
- `DiskOperations::SectorWrite` writes from a host file through the command runner, so it isn't usable for bytes in memory.
- A likely design for the plan: each codec edits a copy of the disk's sector buffer, with the file's sectors or blocks found from the catalog, and one new call commits the buffer through `DiskOperations::CommitEdit`. That covers all six formats, and two files in one operation.
- `VolumeImage::Save` writes 13-sector buffers to `.d13`, and to WOZ through `ThirteenSectorCodec::CollectSectorWrites`. A WOZ write changes only the data fields of the changed sectors. It fails as a whole when a changed track can't be decoded in full. An unreadable sector on another track doesn't stop it.
- The owner's Ultima III disk has an unreadable sector on track 4. The characters are on track 3, so the disk can be edited, but the game stops on that sector.

## Unmerged work

- `git log --all --grep ultima` and `-S"UltimaEdit"` find nothing about editing. No local or remote branch has a commit that changes a file with "Ultima" in its path and isn't on master. No stash exists.
- The uncommitted files of other worktrees weren't examined.

## Open research for the plan phase

1. Every game: the range of each field, and what the game does with a value past its limit.
2. Every game: level. Whether it is stored, and its relation to experience and to the most hit points. Which action in the game raises it.
3. Ultima I and II: whether 0 hit points is the only mark of a dead character, and whether the game resumes with one.
4. Ultima I (1986): the place of experience, gems, and the vehicle in use.
5. Ultima, 1981: the variables for the equipped weapon and armor, transport, and quest items, and whether the name is stored in the variables too.
6. Ultima II: a check in the game of every inventory offset, and the places of the equipped items and spells.
7. Ultima III: a check of every offset from $19, the counts, the marks and cards, and the stores. Which of a member's two copies the game reads and writes, and when.
8. Ultima III: the most magic points for each class, and which weapons and armor each class can use.
9. Ultima IV: the layout of `ROST` from $108 and `PRTY` from $02: the party's size, stores, reagents, mixtures, stones, runes, items, and counts of equipment. The value of a completed virtue.
10. Ultima IV: whether the most hit points divided by 100 is the level in every case, and how experience and the most relate.
11. Ultima V: the layout of `ROSTER` from $184 and `PRTY.DATA`, the equipment of each character, byte 15 of a record, the meaning of byte 0 when it isn't 0, and any other status letters.
12. Every game: whether a checksum or a second copy of the saved game exists. The decoders don't check one.
13. Every game: which characters a name can have, and whether the name is used elsewhere.
14. Every game: whether the save has a safe location that can be set without another change, if the owner approves the action in FR-027.
15. Ultima I and II: the race is "Bobbit" in `Ultima1Save` and "Hobbit" in `Ultima1981Save` and `Ultima2Save`. Check each in its game.
