# Research: Ultima Character Editor

## How to read this file

Each fact has one of these marks:

- **Tree**: from a decoder, a test, or a spec in this repository. [survey.md](survey.md) has the offsets. Some were checked in the game when the decoder was written, and those are marked "checked".
- **From S-n**: from a published source below, not yet confirmed on an Apple II disk. A mark of "PC" means the source is about the PC version, which can differ.
- **Open**: not established. A field whose place is open isn't written (FR-047). A field whose cap is open has the limit in R-004.

"Not yet confirmed in the game" at the end of a decision refers to an item in [Checks in the game](#checks-in-the-game), by number. S-1 to S-12 were read again in full on 2026-12-23, the repository files as raw text and the wiki pages as HTML, and the items below were corrected from that reading. No game was run for it, so every item from a source is a lead until its check in the game.

## Sources

| Mark | Source | Version |
|------|--------|---------|
| S-1 | ultima1_reveng, a disassembly of the 1986 Ultima I, [github.com/XekriRedmane/ultima1_reveng](https://github.com/XekriRedmane/ultima1_reveng) (`main.nw`) | Apple II |
| S-2 | open-sosaria, a reimplementation of the 1981 Ultima, [github.com/delcodigo/open-sosaria](https://github.com/delcodigo/open-sosaria) (`docs/engine-reinterpretation-notes.md`, `uiztats.c`) | Apple II |
| S-3 | ultima2-engine, a reimplementation of Ultima II, [github.com/lilgoomba/ultima2-engine](https://github.com/lilgoomba/ultima2-engine) (`crates/u2-assets/src/save.rs`, `docs/SPEC.md`) | PC |
| S-4 | ult3edit, an editor for Ultima III, [github.com/BradHawthorne/ult3edit](https://github.com/BradHawthorne/ult3edit) (`reference/FILE_FORMATS.md`, `constants.py`, `roster.py`, `save.py`, `engine/ult3/ult3.s`) | Apple II |
| S-5 | Ultima III internal formats, [wiki.ultimacodex.com](https://wiki.ultimacodex.com/wiki/Ultima_III_internal_formats) | PC |
| S-6 | Character attributes in Ultima III, [wiki.ultimacodex.com](https://wiki.ultimacodex.com/wiki/Character_attributes_in_Ultima_III) | Not specified |
| S-7 | u4remasteredA2, a disassembly and remaster of Ultima IV, branch `documented`, [github.com/sean-gugler/u4remasteredA2](https://github.com/sean-gugler/u4remasteredA2/tree/documented) (`ROST.i`, `PRTY.i`, `LORD.s`, `SHRN.s`, `USE.s`, `SEAR.s`, `MIX.s`, `TALK.s`, `NEWGAME.s`, `ULT4.s`, `SUBS.s`) | Apple II, with changes to the game |
| S-8 | Ultima IV: Reflections, notes on the save sectors, [nick.zoic.org](https://nick.zoic.org/art/ultima-iv-reflections/) | Apple II |
| S-9 | Ultima IV internal formats, [wiki.ultimacodex.com](https://wiki.ultimacodex.com/wiki/Ultima_IV_Internal_Formats) | PC |
| S-10 | Ultima V internal formats, [wiki.ultimacodex.com](https://wiki.ultimacodex.com/wiki/Ultima_V_internal_formats) | PC |
| S-11 | Character advancement, [wiki.ultimacodex.com](https://wiki.ultimacodex.com/wiki/Character_advancement) | Not specified |
| S-12 | u4a2, notes on Ultima IV's memory, [github.com/jtauber/u4a2](https://github.com/jtauber/u4a2) (`zeropage.md`) | Apple II |
| S-13 | ultima-exodus, notes on the Ultima II player file, [github.com/mcmagi/ultima-exodus](https://github.com/mcmagi/ultima-exodus) (`doc/u2tech/player.txt`) | PC |
| S-14 | Ultima Saved Game Editor, an editor for Ultima I to V, [wiki.ultimacodex.com](https://wiki.ultimacodex.com/wiki/Ultima_Saved_Game_Editor) | Not listed |

No published notes on the Apple II saves of Ultima II or Ultima V were found. S-13 and S-14 are new leads from the second reading. The pages of the ultima-exodus wiki, which document the PC files of Ultima II and III, returned an error and weren't read; S-13 is a file in the project's repository.

## R-001: Writing the changed sectors

- **Decision**: One write path for every game. The codec reads the disk as a buffer of sectors, edits a copy of it, and one new call, `DiskOperations::WriteSectors`, commits the copy through `CommitEdit` and `DiskImageSession::SaveAndCommit`.
  - The image is opened with `DiskImageSession::OpenImage` and `requireFilesystem` false, since Ultima II and III have no file system the volume layer recognizes. `ReadSectors` can't be used for them, since it requires one.
  - The buffer is the whole disk, so two files, or the party's sector and the members' sector, are written in one operation.
  - `WriteSectors` fails with no write when the size of the copy differs from the size of the buffer.
- **Finding the bytes of a file**: A write needs the place in the buffer of each byte of a file. Two new functions return it: one for a DOS 3.3 file, from its track and sector list, and one for a ProDOS file, from its index blocks. The rest of the file and its catalog entry aren't touched.

| Game | Container | Place of the saved game |
|------|-----------|-------------------------|
| Ultima, 1981 | DOS 3.2, 13 sectors | Sectors 427 down to 416 of the buffer |
| Ultima I, 1986 | ProDOS | The blocks of `U1.VARS` |
| Ultima II | Raw | Track 4 sector 8 |
| Ultima III | Raw | Track 3 sectors 5 to 11 |
| Ultima IV | DOS 3.3 | The sectors of `ROST` and `PRTY`, after the 4-byte header of each |
| Ultima V | ProDOS | The blocks of `ROSTER` and `PRTY.DATA` |

- **Rationale**: `RewriteFile` is for Apple Pascal only. `Dos33Volume::Write` and the ProDOS write replace a file, which can move its sectors and change the catalog, so they don't satisfy FR-030. `SaveAndCommit` writes only the changed sectors of a WOZ, and a 13-sector buffer through `ThirteenSectorCodec`.
- **Alternatives considered**: An in-place rewrite in each volume class. Not chosen: Ultima II and III have no volume, and two files would need two writes. `DiskOperations::SectorWrite`. Not chosen: it writes from a host file, one run of sectors at a time.
- **Limits**: A WOZ write fails as a whole when a changed track can't be decoded in full. The image is then as it was, and the message has the reason (FR-033).
- **Size of a WOZ file**: It can change, since every save writes Casso's `CASS` chunk again for the changed tracks. Measured on 2026-12-23 with a write to track 3 of `ultima3-player-owner.woz`: the file went from 266,572 to 266,435 bytes, all of it in the `CASS` chunk. The other sectors were identical.
- **Confirmed in the game**: C-1, by the round trips of C-2. Every game loads the edited disk, so none has a checksum of the characters.

## R-002: The interface, the changed-file check, and the backup copy

- **Decision**: Reuse `IRosterWriteTarget` as it is. For Ultima, its bytes are the disk's whole sector buffer. A new `ImageSectorsTarget` implements it:
  - `IsSameFile` opens the image again and compares every sector with the buffer read when the dialog opened (FR-032).
  - `Write` saves the backup copy first, once for each dialog session, then calls `WriteSectors`.
- **Backup copy**: `ImageRosterTarget::BackUp` moves out of `ExplorerProperties.cpp` to a class that both targets use, `DiskImageBackup`. The file name is "NAME backup YYYY-MM-DD HHMMSS" with the image's extension, as in the Wizardry editor.
- **Rationale**: Tests replace the target with a mock and compare the buffers. Comparing the whole disk also finds a change that moved a file, which would make the places from R-001 wrong.
- **Alternatives considered**: A list of changed spans in the interface. Not chosen: both editors would need a different interface, and the target can find the changed sectors from the two buffers.

## R-003: Applesoft numbers for the 1981 save

- **Decision**: `Ultima1981Save::WriteFloat` encodes a whole number in Applesoft's five bytes: the exponent plus 128, then a 32-bit mantissa, high byte first, whose top bit is replaced by the sign. Zero has an exponent of 0. It is written over the five bytes of the variable or array element, so the variable table doesn't change.
- **Precision**: Every whole number the editor accepts is exact in 32 bits.
- **Fractions**: Food can have a fraction, and other values may. The dialog displays the whole number, and an unedited value isn't written (R-004).
- **How this was established**: The reverse of `ReadFloat` (Tree, checked by its tests).
- **Alternatives considered**: Keeping the fraction of an edited value. Not chosen: the user typed a whole number, and the game drops the fraction on its screen.

## R-004: Fields, encodings, and edits

- **Decision**: Each game has a table of its fields: the label, the place, the encoding, the range, and the part of the dialog. Encodings are a byte, a little-endian word, binary-coded decimal of one or two bytes with the high byte first, an Applesoft float, a letter with the high bit set, one bit of a byte, and an index in a list.
- **Writing**: Only the bytes of a field whose value changed are written. A value the game derives from an edited field is written only where a decision below lists it.
- **Validation**: A field is checked against its range only when it differs from the disk (FR-015).
- **Limits**: The most for a field is the game's cap, once C-5 confirms it. Until then, a field whose place is confirmed is editable up to the highest value seen for it on a real save, which is listed under the game's item below (FR-014). A cap "From S-n" isn't used as a limit until C-5 confirms it.
- **Rationale**: The games differ in their fields and not in how a field is edited. A table for each game means one session model and one dialog, and a test can write and read back every field of every table.
- **Alternatives considered**: A model and a dialog for each game. Not chosen: six copies of the validation, undo, and commit code.

## R-005: The preview

- **Decision**: One class, `UltimaPreview`, makes the characters and the party of every game from the fields the editor uses, so a field added to a table is in both. It uses the mechanisms of the Wizardry previews: `RecordTable::Record::heading` for the line with the name, `details` for the lines under it, `notInFields` for the columns that aren't repeated, `Paragraph::shortRuns` for the three-letter labels, and `cellRuns`.
  - The attributes move from the table's cells to the first detail line of each character, with a label beside each value. The line breaks only between two attributes, so the six of Ultima I and II wrap to a second line in the narrowest pane with each label beside its value.
  - The party's stores are lines under a "Party" heading, in Ultima IV and V.
  - Ultima I and II use the same record form for their one character.
  - Text from the game is in mixed case. The names in the decoders' lists already are, as "+2 chain".
- **Cause of the defect**: The heading cell is "Str / Dex / Int / Wis", and a field row writes the heading and then the cell (survey.md, Cause of the unpaired attributes).
- **Tests to change**: `GameDataTests` compares whole lines of Ultima III and IV cards, so it changes with the preview.
- **Alternatives considered**: A table column for each attribute. Not chosen: it widens the table by up to six columns, and the table then fits in fewer panes.

## R-006: Parts shared with the Wizardry editor

- **Decision**: Move these out of Wizardry classes, each in a separate commit with no change in behavior, as docs/class-design.md requires:

| Part | From | To |
|------|------|----|
| The backup copy | `ImageRosterTarget` in `ExplorerProperties.cpp` | `DiskImageBackup` |
| `WriteFile`, `TryParseNumber`, `GetEditBlockReason` | `RosterEditSession`, static | `EditSessionTools` |
| The inset areas, the list, the columns, access keys, and button widths | `WizardryCharacterPanel` | `CharacterPanel`, a base that has no spell grid |
| The question about unsaved changes | `RosterEditSession::GetDiscardQuestion` | `EditSessionTools`, with the count and the noun as parameters |

- **Reused as they are**: `IRosterWriteTarget`, `AppleFilePropertiesPanel`, `DxuiTextInput::SetSpinRange`, and `CassoExplorerCommands::kEditCharacters`.
- **Used as a model only**: `RosterEditSession` and `CharacterEdit`, for the original and edited copies, the fields that can't be read as a number, `Validate`, `UndoChanges`, and `CanCommit`. `WizardryLevelDialog` and `WizardryLevelPlanner`, for the Level dialog.
- **New branch by game**: `ExplorerProperties::ShowWizardryCharacters` is for Wizardry only. A new `ShowUltimaCharacters` opens the Ultima dialog, and the command calls the one for the preview's format.
- **Block reasons**: `GetEditCharactersBlock` has the reason "The file isn't a Wizardry roster." A decoded Ultima save has a separate marker in `DecodedFile`, so that reason isn't used for it.
- **Alternatives considered**: One session class for both series. Not chosen: the maze, passwords, alignments, and spell points are only in Wizardry.

## R-007: Ultima, 1981

- **Layout**: Tree, checked with a character made in the game. Array `C` has the hit points, six attributes, gold, race, and class. `FO` is the food, `EP` the experience, `TX` and `TY` the position, and `FA` the continent. Arrays `PW`, `AR`, and `SP` have the counts of weapons, armor, and spells. Element 0 of each is hands, skin, or prayer, and isn't an item.
- **The file**: `BEVERY`, 7,681 bytes from $7800. Its sector list is at track 32, sector 12. The first twelve sectors are track 32, 11 down to 0, and the rest are track 17, 9 down to 3, and track 18, 12 down to 1. It starts with a DOS header of four bytes, and then the pointers from $69 to $70 of page zero: the simple variables, the arrays, the free space, and the strings.
- **Confirmed in the game on 2026-12-26**: The program disk has the game as plain Applesoft, so its rules were read from its listing and then run on copies in `C:\Users\relmer\Downloads\Casso\064-ultima\u81\`: `prog.woz`, `player.woz`, `player.d13`, and `a.woz` to `d.woz`, whose fields were set on the disk.
  - **T092, the variables**: `RE(0)` is the readied spell, `RE(1)` the weapon, `RE(2)` the armor, and `RE(3)` the transport, each 0 for none: 1 horse, 2 cart, 3 raft, 4 frigate, 5 air car, 6 shuttle. `G1` to `G4` are the red, green, blue, and white gems. `TI` is the time. A character has no sex. `VE`, a count for each vehicle, is displayed in the inventory, and no program changes it from 0.
  - **The gems**: A gem's variable isn't in the save before the player gets the first one. The editor adds the four after the last simple variable, moves the arrays up by 28 bytes, and changes two of the pointers. The game loaded such a disk, displayed the gems, and saved it with every array the same.
  - **C-1**: The game loads an edited `BEVERY`, so it has no checksum. "Quit" writes that file and the current map, `BTERRA0` to `BTERRA3`.
  - **C-3**: With 0 hit points the character is alive. Below 0, the game continues with "Attempting resurrection!": 99 hit points in another place, on foot, with no gold or weapons.
  - **C-4**: The level is the time divided by 1,000, plus 1. With a time of 5,000 and 99,999 experience, the level is 6. The experience has no effect on it, so the editor displays the level and has no edit for it. S-2 is right, and S-11 is for the 1986 release.
  - **C-5**: No number has a cap. The status area displays "*****" above 99,999, so that is the most here. The game's own bonuses don't raise an attribute above 99. The races are "Human", "Elf", "Dwarf", and "Hobbit".
  - **C-6**: From a save aboard a frigate on another continent, `FA` 0, `TX` and `TY` 40, and `RE(3)` 0 gives a character on foot in the Lands of Lord British, who can move. No other variable depends on the position. The game saves outdoors only.
  - **C-7**: "Ready" needs a count of at least 1, and the game readies hands or skin when the last one is sold, so the count includes the equipped item. No weapon or armor has a limit by class. Only a wizard can buy spells 7 to 10, and any class can cast them.
- **Experience as currency**: Buying a spell subtracts its price from the gold and from the experience.
- **Name**: It is in the variable `NA$`, the catalog entry `NAME=...`, and the file `INFO`, which the game compares with the variable. The dialog has it read-only.

## R-008: Ultima I, 1986

- **Layout**: From S-1, the character's block is 458 bytes, the first two of which are its length ($01CA). The structure in S-1 has the offsets below directly, and matches the decoder (Tree) for the sex, the name, and the food. Only the summary table in S-1 is one byte short from the sex onward. The block adds these fields:

| Offset | Field | Encoding | Source |
|--------|-------|----------|--------|
| $00 | Length of the block | Word | From S-1 |
| $03 | The continent again, in the top two bits | Byte | From S-1 |
| $08 to $0B | Red, green, blue, and white gems | Byte each | From S-1 |
| $0C | Readied spell, 0 for prayer | Byte | From S-1 |
| $0F | Transport in use, 0 for on foot | Byte | From S-1 |
| $10, $16, $26, $31 | The counts for skin, hands, prayer, and on foot | Byte each | From S-1; survey.md has the same as an inference |
| $3C to $43 | Quests: 0 not assigned, 1 assigned, $FF done | Byte each | From S-1 |
| $49 | Ships destroyed in space | Byte | From S-1, by position |
| $6D to $76 | Moves | BCD, low byte first | From S-1 |
| $77 | Food, hundredths | BCD byte | From S-1 |
| $7A | Experience | Word | From S-1 |
| $80 | The place the character is in or was last in | Byte | From S-1 |
| Rest | The objects on the map, vehicles included | Open | From S-1 |

- **File name**: The path is `/U1.PLAYER/U1.VARS`: the volume is `U1.PLAYER`, and the file is `U1.VARS`. S-1 has the two parts of the path as two files. The tree reads the block from `U1.VARS`, on a disk made in Casso, which is right. C-9 lists the files the game writes on that volume.
- **Level**: From S-1, not stored: one more than the experience divided by 1,000, and computed each time the status screen is drawn. S-11 has the same rule. No other value changes with it, so there is no Level dialog, and the experience is an ordinary field with the level beside it, read-only.
- **Caps**: From S-1, 9,999 for hit points, food, coin, and experience, and 99 for an attribute. The cap of a count is open, so its limit is the highest count seen on a real save until C-5 confirms one (R-004).
- **Equipped items**: From S-1, dropping or selling the last copy of an equipped item clears the slot, so the count includes the equipped item. No restriction by class was found. From S-1, rope and spikes, the amulet, the wand, and the staff can be equipped and can't be used to attack.
- **Vehicles**: From S-1, the game counts them again from the objects on the map when the character goes outdoors, so an edited count would be lost. FR-026 has them read-only.
- **Saving**: From S-1, the game saves only outdoors. An outdoor position doesn't require a change to the place at $80.
- **Safe location**: The start of a new character, read from a disk made in the game (C-6). The position is $06 and $07, the continent is $02 and $03, and the transport is $0F. A vehicle in use has to become an object on the map or be lost, which is open.
- **Name**: From S-1, 14 bytes padded with zeros. Whether another file has it is open.
- **Confirmed in the game on 2026-12-26**: Run on copies of the owner's program and player disks, in `C:\Users\relmer\Downloads\Casso\064-ultima\u1\`: `u1-prog.woz`, and `u1-rich.dsk`, `u1-a.dsk`, `u1-b.dsk`, `u1-c.dsk`, and `u1-d.dsk`, whose fields were set on the disk.
  - **C-1 and C-9**: The game loads an edited `U1.VARS`, so it has no checksum. That is the only file on `U1.PLAYER`, and "Quit" changes only its sectors. No second copy of the character exists.
  - **C-10**: The experience is $7A, the gems are $08 to $0B in the order red, green, blue, and white, the readied spell is $0C, and the transport is $0F. The inventory has every weapon, armor, spell, and gem at the offset in the table above, and the transport 1 is a horse and 4 a frigate on the map. The coin is displayed as copper pence for the ones, silver pieces for the tens, and gold crowns for the hundreds.
  - **C-3**: With 0 hit points, the game continues with "Attempting resurrection!": the character has 99 hit points in another place, on foot, and the weapons and spells are gone. So 0 is valid, and the character is not lost.
  - **C-4**: 999 experience is level 1, 3,999 is level 4, and 9,999 is level 10. No other value changes.
  - **C-5**: The game's code has a limit of 9,999 for hit points, food, coin, and experience, and 99 for an attribute. It has no limit for a count: buying an item adds 1 to the byte, and 255 is displayed as 255. The most for a count is 255. The race is displayed as "bobbit".
  - **C-7**: An equipped weapon or armor whose count is 0 isn't displayed as equipped, and the game removes it when the last one is sold, so an equipped item needs a count of at least 1. No weapon or armor has a limit by class. A readied spell with a count of 0 is normal: the game displays that the spell is used up.
  - **C-8**: Letters in both cases, digits, spaces, and punctuation are displayed. A name of 14 characters has no zero after it, and the game then displays the bytes of the hit points too, so the most is 13.
  - **C-6**: From a save aboard a frigate on another continent, the map set to 0 in $02 and $03, column 39, row 33, and transport 0 gives a character on foot at the start of a new game, who can move and enter Lord British's castle. The ship isn't on the map there. "Quit" had counted 1 frigate at $35 for the ship in use.

## R-009: Ultima II

- **Layout**: Tree. The name, sex, class, race, attributes, hit points, food, gold, and position are checked. The torches, keys, tools, weapons, armor, and items are the PC version's offsets plus 4, and aren't checked.
- **Candidates from the PC file**: S-3 has these fields in the PC file. The offsets to test are 4 higher:

| Field | PC offset | Candidate | Encoding on the PC |
|-------|-----------|-----------|--------------------|
| Food, hundredths | $1F | $23 | BCD byte |
| Equipped weapon, 0 for hands | $2B | $2F | Index |
| Equipped armor, 0 for skin | $2C | $30 | Index |
| Readied spell, 0 for none | $2D | $31 | Index |
| Spell counts (9), light to kill | $81 | $85 | BCD byte each |
| Transport, written only by a fan patch | $FE | None | A code for the vehicle |

  The candidate for the food's hundredths is a byte that the survey lists as unread. Only a fan patch for the PC version writes $FE. The base game may not save the transport at all, so whether it is on the disk is open.
- **A disagreement**: S-3 has the attributes as binary in one file and BCD in another. The tree has them as BCD, checked in the game.
- **Level**: From S-11, experience levels work as in Ultima I. S-3 found no level rule in the PC version. S-13 (PC) has the byte at $20, the high byte of the experience, as the level. In BCD that byte is the hundreds of the experience. It is a lead for C-4. The rule is open until C-4, and the dialog has no level for this game before then. If C-4 doesn't find the rule, the experience is editable, and the level is left as the game computes it: the editor doesn't write one (FR-019).
- **Caps**: From S-3 (PC), 99 for an attribute and a count, and 9,999 for hit points, food, experience, and gold. They are also what the format can store.
- **Equipment**: From S-3 (PC), a weapon needs an agility of more than 8 times its number, and armor a strength of more than 8 times its number. The product is compared with the raw BCD byte of the attribute, and not with its decimal value: for item 3, the product is 24, or $18, so the attribute has to be at least 19 and not 25. There is no restriction by class. The warning is for the attribute, if C-7 confirms it.
- **Spells**: From S-3 (PC), clerics can buy spells 1 to 6, and wizards 1 to 3 and 7 to 9.
- **Safe location**: Open. The place depends on the period and the area, and the game may not save the transport.
### Confirmed in the game

The program is `ULTIMA II.OBJ`, loaded at $5000. The character is the file `PLAYER`, loaded at $4E00, so the byte at $4E00 + n is at n + 4 in the sector. Two edited copies of the player disk were used: `u2-a.dsk`, with a different number in every count, and `u2-b.dsk`, with 0 hit points and the most of the other numbers. They are the disks for T011. A vehicle can't be in a save, as below.

- **C-1**: No checksum. The game loads `PLAYER` and displays every edited number.
- **C-3**: A character with 0 hit points is alive and can act. The game ends when damage takes the hit points below 0. The game has no status byte.
- **C-4**: The status screen displays the high byte of the experience as the level: 4,567 experience is level 45. The level is the hundreds of the experience, from 0, with nothing else stored. The damage of a magic missile is computed from it.
- **C-5**: The game has no caps. It adds in BCD and goes from 99 or 9,999 to 0, so the most is 99 for a byte and 9,999 for two bytes. The races are Human, Elf, Dwarf, and Hobbit, and the classes Fighter, Cleric, Wizard, and Thief.
- **C-7**: 8 times the number of the item has to be less than the raw BCD byte of the agility for a weapon, or of the strength for armor. An axe (3) was readied with an agility of 19, and chain (3) couldn't be worn with a strength of 18. The check is only in the Ready and Wear commands. An item that is equipped on the disk is used with any attribute and with a count of 0. There is no restriction by class. Readying an item doesn't change its count, so the count includes the equipped item.
- **C-8**: The name is displayed up to its first zero, so 15 characters is the most. "CASSO THE 1!" and "CassoAbcdefg" are displayed as they are.
- **C-11**: One status screen has every count, each at its place:

| Offset | Field |
|--------|-------|
| $17, $18 | Period (0 to 4: the time of legends, 9,000,000 B.C., 1423 B.C., 1990 A.D., 2112 A.D.) and area |
| $23 | Hundredths of the food |
| $2F, $30, $31 | Equipped weapon, equipped armor, and readied spell |
| $32, $33, $34 | Torches, keys, and tools |
| $45 to $4D | Dagger, mace, axe, bow, sword, great sword, light sword, phaser, quick sword |
| $65 to $6A | Cloth, leather, chain, plate, reflect, power |
| $85 to $8D | Light, down ladder, up ladder, passwall, surface, prayer, magic missile, blink, kill |
| $A4 to $B3 | Ring, wand, staff, boots, cloak, helm, gem, ankh, red gem, skull key, green gem, brass button, blue tassle, strange coin, green idol, tri-lithium |

- **Transport and position**: Quit saves only outdoors, on Earth, and on foot. The program has the vehicle in a byte of page 0 and sets it to "on foot" when it loads a character, so no vehicle is in a save. A party can't be stranded by a lost vehicle at sea in a save made by the game. Column 18, row 20 of 1423 B.C. is where the game puts a new character, on grass, so it is the safe place.
- **C-6**: A character at column 40, row 40 of the first period was moved with the editor to column 18, row 20 of 1423 B.C. The game resumed there on foot, the character moved, and the game saved the new column.

## R-010: Ultima III, the character

- **Layout**: Tree, from a published layout, checked against the owner's disks for the stats and not past them. These fields are the same in S-4 and S-5:

| Offset | Field | Encoding |
|--------|-------|----------|
| $0E | Marks and cards, a bit each from bit 0: Love, Sol, Moons, Death, Force, Fire, Snake, Kings. The first four are cards, and the rest are marks | Bits |
| $0F | Torches | BCD byte |
| $10 | In the party: $FF, or 0 | Byte |
| $20 | Food | BCD, two bytes. Confirmed in the game |
| $22 | Food, fraction. Inferred from the bytes | BCD byte |
| $25, $26, $27 | Gems, keys, powders | BCD byte each |
| $29 to $2F | Counts of armor 1 to 7 | BCD byte each |
| $31 to $3F | Counts of weapons 1 to 15 | BCD byte each |

- **The food, C-12, confirmed in the game on 2026-12-23**: The food is at $20 and $21, high byte first. `Ultima3Save` reads the right bytes, so the tree is right. No code change is needed for T015 and T016. S-4 and S-5 are wrong about the food.
  - **Disks**: In `C:\Users\relmer\Downloads\Casso\064-ultima\`, `ultima3-program.woz` is the woz-a-day program side with its copy protection, and `ultima3-player-sideb.woz` is the player disk that was used. It is a copy of the woz-a-day side B, with track 3 sectors 5 to 11 of `ultima3-player.woz` written to sectors 6 to 12.
  - **Two layouts**: `ultima3-player.woz` doesn't run with that program. After "Journey onward", the game crashed into a BRK loop, with roster sector 7 in memory at $4000. The two player disks have the same game data, but each sector is one place later on the woz-a-day disk. There, the party is on track 3 sector 6, the members are on sector 7, the roster is on sectors 8 to 12, and the map starts on sector 14. `Ultima3Save` finds either layout (T176).
  - **Results**: ROB, the first member, in the party panel and in Ztats:

| Offset | Bytes set | Displayed | Result |
|--------|-----------|-----------|--------|
| $20 to $22 | $12, $34, $56 | F:1234 | Confirmed: food at $20 and $21 |
| $0E | $13 | Card of Sol, Card of Love, Mark of Force | Confirmed for bits 0, 1, and 4. The other bits are open |
| $0F | $21 | TRCH..21 | Confirmed |
| $23, $24 | $00, $55, from the original save | GOLD: 0055 | Confirmed |
| $25, $26, $27 | $43, $65, $87 | GEMS..43, KEYS..65, POWD..87 | Confirmed |
| $28 | $02, from the original save | ARMOUR:LEATHER | Confirmed |
| $29, $2A | $10, $01 | 10-CLOTH-(B), 01-LEATHER-(C) | Confirmed, BCD |
| $30 | $05, from the original save | WEAPON:BOW | Confirmed |
| $31, $32, $35 | $10, $0A, $01 | 10-DAGGER-(B), 0:-MACE-(C), 01-BOW-(F) | Confirmed, BCD. $0A isn't a valid count |

  - **Open**: The fraction at $22 isn't displayed. The counts of armor 3 to 7, and of weapons 3, 4, and 6 to 15, weren't set. The weapon list also has 02-HANDS-(A), and the source of that 02 isn't known.
  - **From the bytes on the owner's disks**: Characters with no experience and 100 gold, so probably unused, have $01, $00, $00 at $20 to $22, which is 100 food. In every record read, the low digit of $22 is 0, which fits a fraction that decreases by tenths. LOKIL has $09, $54, $90 on one disk and $01, $06, $60 on another.
- **Counts**: BCD, confirmed in the game by C-12: $10 is displayed as 10. From S-4's code, readying an item doesn't lower its count, so the count includes the equipped item. C-7 confirms the equipped item.
- **Caps**: From S-4 and S-5, 9,999 for hit points, experience, food, and gold, and 99 for the rest. From S-6 and S-4, an attribute's cap depends on the race, in the order Strength, Dexterity, Intelligence, Wisdom: Human 75, 75, 75, 75; Elf 75, 99, 75, 50; Dwarf 99, 75, 50, 75; Bobbit 75, 50, 75, 99; Fuzzy 25, 99, 99, 75.
- **Experience and level**: From S-4, S-6, and S-11, a level is 100 experience points, and the level displayed is one more than the hundreds. From S-4's code, Lord British adds 100 to the most hit points, as many times as the player asks, and only while their hundreds aren't above the hundreds of the experience. He requires the Mark of Kings once the hundreds of the hit points are 5, and stops at 25. He doesn't change the tens and ones, so those are from the start of the character: one that starts with 150 has 100 times the level plus 50 after enough visits, up to 2,550, and one that starts with 100 has 100 times the level, up to 2,500. A character who hasn't visited him has less than the level allows.
- **Starting values**: One thread on the AtariAge forum is about copies whose new characters start with 100 or with 150 hit points, food, and gold. It was seen only as an excerpt in a search result, since the page returned an error (403). The copy with 100 in the post was pirated, so this isn't evidence of two releases. T007 is to record the starting hit points on each program disk found, and C-4 covers each value.
- **Decision on the Level dialog**: Ultima III has one, since Lord British's rule ties the most hit points to the level. The dialog sets the experience and offers the most hit points for the level: the hundreds up to the level, with the character's tens and ones. It is enabled after C-4.
- **Magic points**: From S-6, the most is: Wizard, Intelligence; Cleric, Wisdom; Lark and Alchemist, half of Intelligence; Paladin and Illusionist, half of Wisdom; Ranger, half of the lower of the two; Druid, half of the higher; Fighter, Barbarian, and Thief, none. The most isn't stored. In S-4's disassembly, the points increase by 1 a turn up to the limit. The limit in that code is the same as in S-6 for every class.
- **Equipment by class**: From the game's tables in S-4's disassembly, which match S-6:

| Class | Best weapon | Best armor |
|-------|-------------|------------|
| Fighter | +4 sword | +2 plate |
| Cleric | Mace | Chain |
| Wizard | Dagger | Cloth |
| Thief | Sword | Leather |
| Paladin | +4 sword | Plate |
| Barbarian | +4 sword | Leather |
| Lark | +4 sword | Cloth |
| Illusionist | Mace | Leather |
| Druid | Mace | Cloth |
| Alchemist | Dagger | Cloth |
| Ranger | +2 sword | +2 plate |

  The game doesn't check the class for the exotic weapon and armor, so every class can use them. The limits in S-4's `constants.py` differ from the game's tables and aren't used. The warning isn't displayed for a class until C-7 confirms its limits.
- **Status**: G, P, D, and A (Tree, S-4, and S-5).
- **Checks run in the game on 2026-12-26**, on copies of `ultima3-player-sideb.woz` with the woz-a-day program disk. The members' records are at $4000 in memory, so some values were set there and not on the disk:
  - **C-1**: The game loads a disk with edited members, and saves to it. Between the edited disk and the game's save, only the party's sector, the members' sector, and the map with the 256 bytes before it differ. The roster is the same, and there is no other copy of the characters.
  - **C-3**: A member with 0 hit points and the status Good loads, moves, and regenerates: 1 hit point, then 2, and so on.
  - **C-4, the level**: 99, 100, 300, and 500 experience are displayed as levels 1, 2, 4, and 6. 9,999 is level 100, displayed as 00.
  - **C-4, Lord British**: He adds 100 to the most hit points when their hundreds aren't above the hundreds of the experience. This isn't once a visit: a character with 300 experience went from 150 to 250, 350, and 450 in one visit, and then "Experience more!". 100 with 99 experience isn't raised. He requires the Mark of Kings once the hundreds of the hit points are 5, whatever the experience is: 400 with 500 experience and no mark went to 500, and then "Seek ye, the Mark of Kings!". He stops when the hundreds are 25, at 2,500 and at 2,550: "No more!". He doesn't change the hit points left.
  - **C-5, the caps**: 9,999 for the food and the gold, and 99 for the attributes, gems, keys, powders, torches, and items are displayed correctly. These are also the most the format stores.
  - **C-5, the attribute caps**: The table for a race and an attribute is in the game's code, in the same order on both releases, at T2 S4 +$88 on the woz-a-day disk and T2 S3 +$8E on the owner's. Every value is the same as in the list above. A character with an attribute above the cap loads, and the attribute is displayed as it is on the disk.
  - **C-5, the magic points**: The points increase by 1 a turn and stop at the most for the class. All eleven classes were run with Intelligence 35 and Wisdom 21, and the Ranger and Druid with the two exchanged. Each stops at the value in the list above, with a half rounded down. Points above the most stay as they are.
  - **C-7**: All eleven classes were run with 99 of each item. Each class can ready its best weapon and armor in the table below the caps, and the next one is "Not allowed!". Every class can ready the exotic weapon and armor. An item that the class can't ready stays equipped after a load. Readying doesn't change a count, so the count includes the equipped item.
  - **C-8**: The game accepts 13 characters for a name, with lowercase letters, digits, spaces, and punctuation, and displays each. A name edited in the party's copy only is also on the roster after the party is dispersed.
  - **The marks and cards**: Each bit of $0E was set alone or confirmed by C-12, and all eight match the table.
  - **The fraction at $22**: It decreases as the party moves, and the food decreases when it is below 0. The game writes it with the food.
  - **T007**: A new character has 150 hit points, food, and gold on the woz-a-day release. The unused characters on the owner's disk have 100 of each, so both starting values are on real disks. The other program disk found is a cracked copy, and wasn't run.
- **Stores**: Each character has the food, gold, gems, keys, powders, and torches. There are no stores for the whole party, so the "Party" entry has the members, the location, and the transport.

## R-011: Ultima III, the party, the roster, and the safe location

- **A disk with no party, made in the game on 2026-12-26**: "Disperse the party" on a copy of a player disk set the size, the slots, and the members' records to 0, and the register listed all nine characters. The disk is `C:\Users\relmer\Downloads\Casso\064-ultima\p14\u3-noparty.woz`. The preview has "No party is formed." and the roster, and the editor opens it with no members. Adding a member and moving the party aren't available there, since the game forms a party itself.

- **The party's sector**: The size, the position, and the slots are in the tree, checked against the owner's saves. The same sixteen bytes in S-4:

| Offset | Field |
|--------|-------|
| $00 | Transport: $14 for a horse, $16 for a ship, and $7E for on foot, from the code in S-4 (`ult3.s`) |
| $01 | Size, 0 to 4 |
| $02 | Location: 0 for Sosaria |
| $03, $04 | Column, row |
| $05 | $FF when a party is active |
| $06 to $09 | The members' roster slots |

  The values for the transport in S-4's notes and in S-5 (PC) are different, and aren't the ones the Apple II code writes. The slots count from 1 in S-4's code (`calc_roster_ptr` subtracts 1), in the tree, and in both of the owner's saves, so the editor counts from 1.
- **The two copies of a member**: From S-4, one routine copies the members from the roster to the party's records, and another copies them back. During play, the game saves the party's records and the party's sector. That fits the tree: the roster has a member as it was when the party was formed.
- **Decision for an edit of a member**: Write the party's copy in sector 6, and not the roster's. C-13 confirms that the game reads it on resume, and that dispersing the party copies it to the roster. If the check finds otherwise, both copies are written.
- **Decision for adding a member**: Copy the character's 64 bytes from the roster to the next place in sector 6, set $10 to $FF in both copies, add the slot to the party's sector, and increase the size.
- **Decision for removing a member**: Copy the member's 64 bytes from sector 6 to its roster slot, set $10 to 0 there, move the later members up in sector 6 and in the slots, clear the last place in both, and decrease the size. The last member can't be removed.
- **A disk with no party**: Forming one also sets the position and may reset the map. What the game writes is open (C-13), so "Add to party" isn't available on such a disk.
- **Safe location**: The game saves only in Sosaria (S-5, PC), and the disk has the map (Tree). The action sets the position to column 44, row 20, where the game puts a new party, and the transport to $7E, on foot. A ship that was in use is lost.
- **Checksums**: S-4's disassembly has a comparison of two checksum bytes at the start, and marks it as a check for tampering. Nothing in it or in the tree has a checksum on the disk for the characters. C-1 confirms that an edited disk is accepted.
- **C-13, first part, run in the game on 2026-12-26**: The game reads the members from sector 6 on resume and saves them there. "Disperse the party" copies each member's record to its roster slot with $10 set to 0, clears the members' sector, and sets the size and the slots to 0. It doesn't change the transport, the position, or $05. So an edit is written to the party's copy only (FR-037).
- **C-13, forming a party**: The game copies each character to the members' sector, sets $10 to $FF in both copies, writes the slots and the size, and sets the position to column 44, row 20. It doesn't change the map.
- **The starting position**: Column 44, row 20 is grass, two rows below Lord British's castle and one column to its left. The game puts each new party there, so it is the candidate for the safe place, in place of the square beside the castle. A party with $7E as its transport is on foot, and entered the castle from column 45, row 19.
- **C-6**: A party in a ship ($16) at column 48, row 16, was moved with the editor. The game resumed with it on foot at column 44, row 20, it could move, and the game saved it.
- **C-13, a member added and one removed**: With the editor, MANDI left the party and LOKIL joined it. The game resumed with LOKIL as the fourth member, with the values of the roster, and its save has the members, the slots, and $10 of each copy as the editor wrote them.
- **The move count**: $0C and $0D of the party's sector, BCD.

## R-012: Ultima IV, the characters

- **Layout**: Tree, checked against the game's screen with one save. S-7 and S-8 have the same layout. S-7 adds $17, a bit for the class.
- **The class's bit**: The weapon lists in S-7 fit bit 7 for the Mage down to bit 0 for the Shepherd: the mace excludes only the Mage, and the bow excludes the Mage and the Shepherd. That is an inference. The byte isn't written.
- **Experience and level**: From S-7, Lord British takes the hundreds of the experience, and the level is one more than the number of bits in that number. The levels start at 0, 100, 200, 400, 800, 1,600, 3,200, and 6,400, and the highest is 8. S-9 and S-11 have the same thresholds.
- **What a level changes**: From S-7, when the level differs from the hundreds of the most hit points, the game sets those hundreds to the level, the hit points left to the level times 100, and the status to Good. Each attribute then increases by 1 to 8, up to 50. The level displayed is the hundreds of the most hit points, which is why the tree's division by 100 matched. For item 10 of survey.md: the level is stored, as part of the most hit points.
- **Decision on the Level dialog**: Ultima IV has one. It sets the experience, and the level, the most hit points, the hit points left, and the attributes follow by the rule above, with the rolls made again on request. Raising the experience by 2 levels at once is one increase of the attributes in the game, since Lord British compares only the new level, and the dialog does the same. The most hit points isn't a separate field, since any other value would change the level.
- **A lower experience**: From S-7, the game also lowers the level when it differs, and raises the attributes again. The dialog lowers the level and doesn't change the attributes.
- **Caps**: From S-7, 50 for an attribute, and none by race. 9,999 for the experience, from the format.
- **Magic points**: From S-7, the most is twice the Intelligence for a Mage, three quarters of that for a Druid, half for a Bard, a Paladin, and a Ranger, a quarter for a Tinker, and none for a Fighter and a Shepherd. The most isn't stored. The most for a Mage with an Intelligence of 50 is 100, which a BCD byte can't store, so the limit is 99.
- **Equipment by class**: From S-7, a list of bits for each weapon and armor, with these exclusions if the inference about the class's bit is right:

| Item | Classes that can't use it |
|------|---------------------------|
| Staff, dagger, sling, flaming oil, mystic sword | None |
| Mace | Mage |
| Axe, sword | Mage, Druid |
| Bow, crossbow | Mage, Shepherd |
| Halberd | All but Fighter, Tinker, and Paladin |
| Magic axe | All but Tinker and Paladin |
| Magic sword | All but Fighter, Tinker, Paladin, and Ranger |
| Magic bow | Mage, Fighter, Shepherd |
| Magic wand | All but Mage, Bard, and Druid |
| Cloth, mystic robe | None |
| Leather | Mage |
| Chain mail, plate mail | All but Fighter, Tinker, and Paladin |
| Magic chain | All but Fighter and Paladin |
| Magic plate | All but Paladin |

- **An equipped item and the count**: From S-7, equipping an item returns the one before it to the party's count. The count is therefore of the items that aren't equipped, and lowering it to 0 is valid with the item equipped. A change of the equipped item in the dialog doesn't change the counts, since the user can edit both.
- **Confirmed in the game, 2026-12-26**, with copies of the owner's Disk C:
  - **C-1**: The game accepts an edited disk. After Quit & save, only `ROST`, `PRTY`, `LIST`, and the list of the towne visited changed. There is no checksum and no second copy of a character.
  - **C-3**: A member with 0 hit points and the status Good is accepted on resume and displayed as 000G. A dead member can have hit points, and is displayed as 200D.
  - **C-4**: Lord British gave level 1 at 99 experience, 2 at 100 and 199, 3 at 200, 4 at 400, 5 at 800, 6 at 1,600, and 8 at 6,400. A level also goes down. When it changes, the most hit points and the hit points left are the level times 100, the status is Good, and each attribute increases by 1 to 8, up to 50, even when the level goes down. Nothing changes at the same level.
  - **C-5**: From the game's code, and in agreement with the screens: a count stops at 99, food and gold at 9,999, the experience at 9,999, and an attribute at 50. The most magic points by class are as above. A mixture and a reagent also stop at 99.
  - **C-7**: The lists of bits are at $5A6F for weapons and $5D65 for armor, and match the table above. An item the class can't use stays equipped after a load and is displayed. Readying it in the game has the message "MAY NOT USE". It can be removed, and the item before it then returns to the count, so a count is without the equipped item.
  - **C-8**: A name of 15 characters with lowercase letters, digits, a space, a period, a hyphen, and an apostrophe is accepted. The party's panel displays the first 8.
  - **C-14**: The bit at $17 matches the class of all eight characters.
  - **C-7, in a fight**: A bard with a magic axe and plate mail fought the castle's guards. The combat prompt displays "W:MAGIC AXE", the attacks are accepted, and they hit from a distance.

## R-013: Ultima IV, the party's stores and quest progress

- **`ROST` from $100**: From S-7. S-8 has the virtues, food, gold, and reagents in the same places.

| Offset | Field | Encoding |
|--------|-------|----------|
| $100 to $107 | Virtues (Tree). 0 is an Avatar in that virtue | BCD byte each |
| $108, $109, $10A, $10B | Torches, gems, keys, sextants | BCD byte each |
| $10C | Stones, from bit 7: blue, yellow, red, green, orange, purple, white, black | Bits |
| $10D | Runes, from bit 7, in the order of the virtues | Bits |
| $10E | Candle, book, and bell at bits 0, 1, and 2; each used at the Abyss at bits 4, 5, and 6 | Bits |
| $10F | Parts of the key: courage, love, and truth at bits 0, 1, and 2 | Bits |
| $110, $112 | Food, and its hundredths | BCD, two bytes, then one |
| $113 | Gold | BCD, two bytes |
| $115, $116 | Horn, wheel: not 0 when the party has it | Byte |
| $117 | Skull: 1 when the party has it, $FF once it is used at the Abyss | Byte |
| $118 to $11F | Counts of armor, from skin | BCD byte each |
| $120 to $12F | Counts of weapons, from hands | BCD byte each |
| $138 to $13F | Reagents: sulfurous ash, ginseng, garlic, spider silk, blood moss, black pearl, nightshade, mandrake | BCD byte each |
| $140 to $159 | Mixtures, for spells A to Z | BCD byte each |

  Every offset in this table, and in the table of R-014, matches S-7. The orders of the reagents and the mixtures are from S-9 (PC). S-7 has the numbers of nightshade and mandrake, which are the same, and not the order of the other reagents. The encodings of the torches, gems, keys, sextants, and counts of equipment are from the way S-7 uses them, and are part of C-14.
- **A completed virtue**: From S-7, a virtue at 99 becomes 0 when the party meditates for three cycles at its shrine. The status area then has the ankh. A gain doesn't change a 0. A loss from 0 sets the virtue to 99 minus the loss. The dialog has an "Avatar" check box for each virtue, and a number from 1 to 99 when it is clear. A 0 on the disk is displayed as Avatar.
- **Caps**: 99 for a virtue, a reagent, and a mixture (S-7). 99 for the other counts, and 9,999 for food and gold, from the format.
- **Combinations the game can't produce**, for the warnings of FR-025:
  - Avatar in a virtue without its rune: the shrine requires the rune (S-7).
  - An item used at the Abyss that the party doesn't have, or used out of order: the bell, then the book, then the candle (S-7).
  - More members than the level of the first character: a companion doesn't join then (R-014).
- **Confirmed in the game, 2026-12-26 (C-14)**: Each field above, with a different value in each, on the game's screens. That includes the order of the reagents, the stones, and the runes. The screen has the mixtures A to X. Y and Z are confirmed by casting each one, which lowered its count by 1.
- **The Abyss**: From the game's code for using an item, the bell sets bit 6, the book bit 5 only after the bell, and the candle bit 4 only after the book. The bit for having the item stays set. Mondain's skull is used only at 1, and is then $FF. The horn and the wheel are used at any value but 0.
- **A loss from Avatar**: The game has the message that an eighth is lost, and subtracts from 99, as above.

## R-014: Ultima IV, the members and the safe location

- **`PRTY`**: From S-7, 32 bytes of zero page from $00. The position is at $00 and $01 (Tree).

| Offset | Field |
|--------|-------|
| $02 to $07 | The position in the loaded map, and the part of the map loaded |
| $08, $09 | The position in Britannia while in a town or a dungeon |
| $0A | Location: 0 for the world |
| $0B | Mode: 1 for the world |
| $0C | Dungeon level |
| $0E | Transport: $10 to $13 a ship, $14 and $15 a horse, $18 the balloon, $1F on foot (S-12) |
| $0F | Size of the party |
| $1B | Ship's hull, BCD |
| $1C to $1F | Moves, BCD |

- **Saving**: From S-7, the game saves only in the world, and writes `LIST`, `ROST`, and `PRTY`. `LIST` has the objects on the map. The editor doesn't write it.
- **Members**: From S-7, the first records of `ROST`, as many as the size, are the party. A companion joins when four conditions are true: the virtue of the town is at least 40 or complete, the first character's class isn't the companion's, the size is less than the first character's level, and a record has the town's class. The game then adds 1 to the size and swaps two records in full: the companion's and the one after the last member.
- **Decision for adding a member**: The same swap, and the size plus 1. The dialog doesn't require the conditions, and has a warning for the size (R-013).
- **Decision for removing a member**: The reverse: move the member's record after the last member, with the later members moved up, and the size less 1. The game has no way to dismiss a companion, so what happens in the companion's town is open (C-15). The first character can't be removed. If C-15 fails for removal, the dialog adds members, and "Remove from party" isn't displayed (FR-029).
- **Safe location**: Column 86, row 108, at the entrance to Lord British's castle. Two of the disks in `GameDataTests` have their parties at column 86, rows 107 and 109, in games saved there (Tree). C-6 picks the row. The action sets the position at $00 and $01, the byte at $0E to the value $1F, on foot, and the bytes at $0A to $0C to their values for the world. Whether the game computes $02 to $07 on load is open.
- **Confirmed in the game, 2026-12-26**:
  - **C-14**: The size of the party at $0F. Eight members are displayed at 8.
  - **C-6**: A party put at column 86, row 108, on foot, with $02 to $07 left as they were, resumes there. The game computes the loaded part of the map. Lord British's castle can be entered from it. The game puts a party whose members have all died at the same place, with the transport $1F. A party in a ship ($10) at column 20, row 20, was moved there with the editor. It resumed on foot, moved, and saved.
  - **C-15**: Geoffrey joined a party of one in Jhelom. The game swapped his record with the one after the last member and added 1 to the size, as the editor does. In the town after that, he isn't there. With the size lowered to 1 and his record left after the last member, he is there again. From the code, a companion is in the town while no member has the town's class. Removing a member is therefore safe.

## R-015: Ultima V

- **Layout**: Tree, checked with one disk: the names, the records, the food and gold at $180 and $182 of `ROSTER`, and the position and the date in `PRTY.DATA`. The rest is from the game's code on the Apple II disks, and each place was confirmed on the game's screens. The PC file (S-10) was only a list of fields to look for.
- **Characters outside the party**: Editable, in a second group (spec, Clarifications).
- **Decision on the Level dialog**: Ultima V has one, since a level changes the hit points and an attribute.

### Confirmed in the game

`ROSTER` and `PRTY.DATA` are on the Britannia disk. Three edited copies were used, in `C:\Users\relmer\Downloads\Casso\064-ultima\u5\`: `u5-a.woz`, with every field edited, `u5-b.woz`, with an experience at a threshold, and `u5-c.woz`, with Geoffrey joined and Shamino at an inn. The game saved all three. `u5-c.woz` is the disk for T012.

- **C-1**: No checksum. The game loads the edited files, and only the expected bytes differ after it saves. It saves only outdoors.
- **C-16, `ROSTER`**: Every count is BCD. The statistics screens have each field at its place:

| Offset | Field |
|--------|-------|
| 8 x slot | Name, 8 characters |
| $80 + 16 x slot | Record: +0 where the character is, +1 sex, +2 class, +3 status, +4 strength, +5 dexterity, +6 intelligence, +7 magic points, +8 hit points, +$A most hit points, +$C experience, +$E level, +$F months at an inn |
| $180, $182 | Food and gold |
| $184 to $188 | Keys, gems, torches, grapple, magic carpets |
| $190 + 6 x slot | Equipment: an item number plus 1 in each of six bytes, in any order, and 0 for none |
| $1F0 to $1F6 | Shards of Falsehood, Hatred, and Cowardice, spyglass, HMS Cape plans, sextant, pocket watch |
| $1F7 | Skull keys, a count |
| $1F8 to $1FC | Amulet, crown, scepter, black badge, wooden box |
| $200 to $22F | Counts of the 48 armaments, in the order of S-10 |
| $240 to $26F | Counts of the mixtures for the 48 spells |
| $270, $278 | Counts of the 8 scrolls and of the 8 potions |
| $280, $288, $290 | Moonstones: column, row, and $FF for one the party has |
| $2A0 to $2A7 | Reagents |
| $2C0, $340 | A bit for each person who is dead, and for each who left a town to join |

  The grapple and the special items are 0 or $FF.

- **C-3**: G, P, S, D, and C, Charmed. A character with 0 hit points and the status G is alive and acts. Damage that takes the hit points to 0 sets D.
- **C-4**: The thresholds are Ultima IV's: 100, 200, 400, 800, 1,600, 3,200, and 6,400 for levels 2 to 8. The level changes only when Lord British appears while the party camps, which has a chance of one in four after a full rest. A character then gets the level of the experience, 30 most hit points for each level, all hit points, the status G, all magic points, and 1 more of an attribute picked at random, up to 30. Several levels at one time raise one attribute by 1. With 1,600 experience, the Avatar went to level 6, 180 hit points, and an intelligence of 26 from 25. With 6,400, the level was 8, the hit points were 240, and attributes of 30 didn't change.
- **C-5**: A count goes up to 99, and food, gold, and experience to 9,999. An attribute goes up to 30, in the camp and at the shrines. The most magic points are the intelligence for the Avatar and a mage, half of it for a bard, and 0 for the other classes.
- **C-7**: There is no restriction by class. The Ready command adds the strength needs of everything equipped and the new item, and the sum can't be more than the strength. It allows one helmet, one armor, one ring, one amulet, and two hands, and some weapons need both hands. A bow needs arrows, and a crossbow needs quarrels. The checks are only in that command. A count doesn't include the equipped item. The code of a fight has no check. The Avatar with a strength of 3 and two glass swords, a leather helm, and mystic armor, which need 10, attacked with them and won a fight in Lord British's castle.
- **C-8**: 8 characters.
- **C-16, members**: The first byte of a record is 0 for a member, $FF for a character not met, the number of a place for one who stays at its inn, and $7F for one killed for good. The members are the first records, six at most, with no count on the disk. A character left at an inn is moved with the name and the equipment to the last slot, the later characters move up one, and the months become 1. A character picked up at an inn is moved to the slot after the last member. An edit of a character outside the party remains when that character joins: Geoffrey joined with his edited hit points and attributes.
- **`PRTY.DATA`**: The first 48 bytes of page 0.

| Offset | Field |
|--------|-------|
| $00, $01 | Column and row |
| $02 to $05 | The part of the map loaded, computed on load |
| $09 | Level of the map: 0 for Britannia, and the high bit for the Underworld |
| $0A | Location: 0 outdoors, and 1 and up for a place |
| $0C | Transport: $10 to $13 a horse, $14 and $15 a carpet, $1C on foot, $20 to $27 a ship, $28 to $2B a skiff |
| $17 | Skiffs on the ship |
| $1A to $1F | Year, month, day, hour, and minute |
| $2A | Karma |

- **C-6**: A party in a ship ($20) at column 20, row 200, was moved with the editor to column 86, row 108, at the entrance to Lord British's castle. It resumed there on foot.
- **A companion who joins**: `ROSTER` $340 has 4 bytes for each place, from place 1, with a bit for each person, from the low bit of the first byte. The game sets the bit when a person joins, and the place no longer has that person. The editor sets it for a character not met ($FF) who is added. The place and the person of each companion are from the conversations and the people of each place on the game's disks:

| Character | Place | Person |
|-----------|-------|--------|
| Mariah | 30 | 19 |
| Geoffrey | 24 | 12 |
| Jaana | 4 | 21 |
| Julia | 31 | 16 |
| Dupre | 26 | 4 |
| Katrina | 8 | 7 |
| Sentri | 26 | 5 |
| Gwenno | 2 | 8 |
| Johne | 25 | 1 |
| Gorn | 18 | 16 |
| Maxwell | 32 | 19 |
| Toshi | 31 | 15 |
| Saduj | 17 | 26 |

- **A member added and one removed**: With the editor, Geoffrey left the party for the inn in Britain and Jaana, not met, joined it. The game resumed with Jaana as the third member. Jaana wasn't in Yew, and was there with the disk from before the edit.
- **Fields not in the editor**: Karma and the date, which no requirement has. No field in the requirements is missing, so T126 has no decision to make.

## R-016: Names

- **Decision**: The name is read-only in the 1981 Ultima, whose name is in the disk's catalog. In the other games it is editable after C-8 confirms the characters accepted and that no other copy exists.
- **Lengths**: 14 in Ultima I, 1986 (Tree and S-1). 15 in Ultima II, with a zero after it (S-3, PC, for the same 16 bytes as the tree's). 13 in Ultima III (S-4). 15 in Ultima IV (the 16 bytes of S-7, with a zero). 8 in Ultima V (Tree).
- **Encodings**: ASCII in Ultima I, 1986. High-bit ASCII in the others, with the high bit clear in the last letter in Ultima V (Tree).

## R-017: Summary by game

| Game | Stranded party | Membership | Experience and level |
|------|----------------|------------|----------------------|
| Ultima, 1981 | Confirmed: the start of a new game, 40, 40 | None | Confirmed: 1,000 of the time a level, computed. The experience has no effect |
| Ultima I, 1986 | Confirmed: the start of a new game | None | Confirmed: 1,000 a level, computed |
| Ultima II | Confirmed: the start of a new game, column 18, row 20 of 1423 B.C. A save has no vehicle | None | Experience / 100, from 0. The game computes it |
| Ultima III | Confirmed: the start of a new party, 44, 20 | Confirmed: adding and removing | 100 a level, and 100 more hit points for each visit to Lord British |
| Ultima IV | Confirmed: 86, 108 | Confirmed: adding and removing. The game has no removing | From the game's code, in full |
| Ultima V | Confirmed: 86, 108 | Confirmed: adding and removing | Confirmed: 100 to 6,400, given while the party camps |

Every entry was settled by its check, and the results are in the item for each game.

## Checks in the game

Each check is made on a copy of a disk, in Casso. For a field, the method is the one of spec 033: change the value in the game's memory or on a copy of the disk, and read the game's screen.

- **C-1, all games**: Change one byte of a character through the write path and load the disk. The game accepts it, so no checksum exists. Compare the disk before and after a save in the game for a second copy of the characters.
- **C-2, all games**: Run FR-046's round trip: note the values, edit every field, confirm them in the game, save in the game, and confirm the preview.
  - Run on 2026-12-26 with the finished dialog, on the copies in `064-ultima\c2\`. Every value set in the dialog was the same on the game's screens and on the disk after the game's save, and the preview displayed it. After the edit and the game's save, each disk differs from its backup only in the sectors of the saved game: one sector for Ultima I, and tracks 3 and 4 for Ultima V, for example.
  - **Ultima III**, `u3s.woz`: ROB, removed from the party and added again as the fourth member, with a name of two words, the four attributes, the hit points, the magic points, 765 experience for level 8 and 800 hit points, the food, the gold, a weapon, an armor, all 26 counts, and each mark and card changed. A character outside the party also has a new name and attributes. `ultima3-player.woz` doesn't run with this program disk, edited or not (R-010).
  - **Ultima IV**, `u4.dsk`: The first character with 850 experience for level 5, MARIAH added to the party with new attributes, all six stores, all 56 counts, and the quest page: seven virtues, Avatar in Honor, four stones, four runes, the horn, one key, and the bell, book, candle, and skull. The virtues were read on the disk after the save, since no screen displays them.
  - **Ultima I, 1986**, `u1.dsk`: The name, attributes, hit points, food, experience, coin, equipped items, and all 34 counts.
  - **Ultima, 1981**, `u81.woz` and `u81d.d13`: The same fields without the name. Both images load, and the game saves to both.
  - **Ultima II**, `u2.dsk`: The name, attributes, hit points, experience, food, gold, equipped items, and every count. The status screen cuts off the list of spells after the prayers, so those three counts were read on the disk.
  - **Ultima V**, `u5.woz`: The Avatar with 3,300 experience for level 7 and all six places of equipment, JAANA added to the party with new attributes, the five stores, all 122 counts, and all 21 single items. The game lists the moonstones from new through waxing to full and back, as the editor does.
- **C-3, all games**: Set 0 hit points with a living status, and in Ultima I and II with no status. Record whether the game resumes.
- **C-4, all games**: Set the experience just below and at a threshold. Record the level displayed, and what the action that grants a level changes. For the 1981 Ultima, change the experience and the time separately. For Ultima II, look for a level on the status screen, and compare it with the hundreds of the experience. For Ultima III, repeat with and without the Mark of Kings, with more than one visit to Lord British, and for a character that starts with 100 and one with 150 hit points, if both are found.
- **C-5, all games**: First record the highest value of each field on a real save, which is its limit until the cap is confirmed (R-004). Set each field to the cap in its item above, and to the most the format stores, then increase it in the game. Record a value that wraps or is displayed wrongly. For Ultima III, IV, and V, record the most magic points for each class.
- **C-6, all games but Ultima II until its transport is found**: Set the position to the candidate, on foot, from a save with and without a vehicle in use. Resume, move, enter the place beside it, and save.
- **C-7, all games**: Equip a weapon and armor that the class or the attributes don't allow. Record whether the item is equipped after a load, is used in a fight, is displayed, and can be removed. For Ultima II, use attributes on both sides of the raw BCD limit in R-009. For Ultima III, equip the exotic weapon and armor with a class that has low limits, and confirm that readying an item doesn't lower its count.
- **C-8, all games but the 1981 Ultima**: Edit the name with the longest text and with each kind of character. Look for another copy on the disk.
- **C-9, Ultima I, 1986**: List the files the game writes on the volume `U1.PLAYER` when a character is made and when the game is saved, and confirm that the character is in `U1.VARS`.
- **C-10, Ultima I, 1986**: Confirm the experience at $7A, the gems at $08, the readied spell at $0C, and the transport at $0F.
- **C-11, Ultima II**: Confirm every count at the tree's offsets, and the candidates in R-009. Find whether the game saves the transport, and where.
- **C-12, Ultima III**: Run on 2026-12-23. The food is at $20 and $21, and the counts are BCD. R-010 has each value and the offsets that are open.
- **C-13, Ultima III**: Edit a member in sector 6 only, resume, save, disperse the party, and read the roster. Then form a party and compare the disk before and after. Repeat with an added and a removed member.
- **C-14, Ultima IV**: Confirm each field of R-013 on the status screens, the class's bit at $17, and Avatar at 0.
- **C-15, Ultima IV**: Add a companion with the editor, and visit the companion's town. Remove one, and visit that town again. Record whether the companion is there and can join.
- **C-16, Ultima V**: Find the stores, equipment, spells, and members by comparing saves before and after one action in the game: buy, equip, mix, and have a character join, leave at an inn, and die. Edit a character outside the party, then have that character join.

## Quickstart results

Run on 2026-12-26 with the merged Debug build, on copies in `064-ultima\qs\` and `064-ultima\c2\`.

- **Keyboard (SC-005)**: Tab and Shift+Tab on every page in every game, on the Add items and Level up dialogs, and with controls disabled: no party, a companion who hasn't joined, and OK and Undo changes disabled. Focus goes in the order of the contract, skips a disabled control, and returns to the list after Cancel. Each access key moves the focus to its control.
- **Reviving a party of four (SC-001)**: 24 seconds with the keyboard, by a script that waits after each key.
- **Opening and writing**: Each takes less than half a second in the Debug build.
- **A changed disk (SC-006)**: The message appears, nothing is written, and the edits remain in the dialog.
- **A write-protected file**: "Edit characters..." is disabled. The program disk of Ultima I has no button.
- **A disk in a drive of a running Casso**: Casso reloads it, and Ultima IV loads the edited hit points. The two programs must be on the same Windows desktop, since the message goes to the windows of one desktop.
- **Ultima, 1981**: An edit of the gold changes the bytes of the gold only.
- **Ultima I**: 999 experience is level 1, and 1,001 is level 2.
- **Wizardry I and IV**: An edit of the strength changes that field, and in Wizardry I the two combat values that follow it.

## Test disks the checks need

Found on 2026-12-23. These are the folders in the table:

- **TestDisks**: `C:\Users\relmer\Downloads\Casso\TestDisks\`, which `GameDataTests` reads unless `CASSO_TEST_DISKS` is set
- **Full Send**: `C:\Users\relmer\Downloads\Casso Full Send\`
- **Captures**: `C:\Users\relmer\Downloads\Apple II Disks\Captures\2026-11-19 Casso 1.32.0, copy protection, before 10-cycle reads\`
- **Trackstar**: `C:\Users\relmer\Downloads\Casso\Trackstar\TS01\`
- **033 copies**: `C:\Users\relmer\Downloads\Casso\064-ultima\from-033-scratch\`, a permanent copy of the disks from the temporary folder of a spec 033 session

"Save found" means that the saved game's record or files were read with `CassoCli` and have a character in them. The preview's decoder wasn't run on these disks. "Boots" is from `ScenarioTests/BootInventory.tsv`, and no disk was booted for this list.

| Game | Disk | What it is | Saved game |
|------|------|------------|------------|
| Ultima, 1981 | 033 copies, `ultdl\play\u1orig\Ultima side A - program.woz` | Program, woz-a-day | None |
| Ultima, 1981 | 033 copies, `ultdl\u1orig\x\Ultima (woz-a-day collection)\Ultima side B - player master.woz` | Player master, woz-a-day | None |
| Ultima, 1981 | 033 copies, `Ultima saves\Ultima 1981 player.woz` | Player disk made for spec 033, 13 sectors | Catalog has `NAME=CASSO`. Track 26 wasn't decoded |
| Ultima, 1981 | `C:\Users\relmer\Downloads\Casso\064-ultima\u81\a.woz` | A copy of that disk with every item, armor, spell, and gem, on a horse, saved again in the game | Save found |
| Ultima, 1981 | `C:\Users\relmer\Downloads\Casso\064-ultima\u81\player.d13` | The same sectors as the player disk, as a `.d13` | Save found |
| Ultima I, 1986 | TestDisks, `Ultima1 U1.woz` | Program, ProDOS volume `/U1`. The same bytes are in 033 copies, `Ultima saves\Ultima I game.woz` | None |
| Ultima I, 1986 | 033 copies, `Ultima saves\Ultima I player.dsk` | Player disk made for spec 033, `/U1.PLAYER` | Save found: Casso, in `U1.VARS` |
| Ultima II | 033 copies, `ultdl\play\u2\`, disks 1 and 3 | Program master and galactic disk, revision 3, 4am's copy | None |
| Ultima II | 033 copies, `Ultima saves\Ultima II player.dsk` | Player disk made for spec 033 | Save found: CASSO |
| Ultima III | TestDisks, `ultima3-wozaday.woz` | Program, original with its copy protection. Boots to the title | None |
| Ultima III | 033 copies, `u3dl\x\Ultima III (woz-a-day collection)\Ultima III side B.woz` | Second side of the same original | None, and no roster at track 3 |
| Ultima III | Full Send, `Ultima III (Boot) (Cracked).woz` | Program, the owner's copy, DOS 3.3. Captures, `0021 HH.dsk`, has the same game text | None |
| Ultima III | Full Send, `Ultima III (Player) (Repaired).woz` | The owner's player disk with track 4 readable. Not run in the game | Save found: ROB, MANDI, MIKE, and LISA, all living, with spare characters in the roster |
| Ultima III | Full Send, `Ultima III (Player).woz` | The same disk before the repair. Track 4 sector 10 is unreadable | The same save |
| Ultima III | TestDisks, `ultima3-player-owner.woz` | The owner's other player disk, also in Captures. Every sector of track 4 is readable | Save found: Lisa, ROB, MANDI, and Mike, all dead, with spare characters |
| Ultima III | `C:\Users\relmer\Downloads\Casso\Saved games\Ultima III player disk.woz`; TestDisks, `ultima3-game-player-owner.woz`; Captures, `0091 Ultima III (Game, Player).woz`; Full Send, `Ultima III (Program + Player) (Cracked).woz` | Other captures with that save. Track 4 is readable in each | The same save, all dead |
| Ultima IV | Full Send, `Ultima IV (Boot).woz` and `Ultima IV - Disk A - Boot.woz` | Program, the owner's disk with its copy protection. The second boots to the title | None |
| Ultima IV | `C:\Users\relmer\Downloads\Apple II Disks\References\Ultima IV\Ultima IV Disk 1 side A (woz-a-day).woz` | Program, woz-a-day | None |
| Ultima IV | Full Send, `Ultima IV (Towne).woz` and `Ultima IV (Underworld).woz` | Disks B and D, also in Captures | None |
| Ultima IV | Full Send, `Ultima IV (Britannia).dsk` | The owner's Disk C. The same bytes are in Captures, `Ultima IV (Disk C).dsk` | Save found: JAMES and others, in `ROST` and `PRTY` |
| Ultima V | TestDisks, `Ultima5 Program.woz` | Program, woz-a-day. Boots to the title | None |
| Ultima V | 033 copies, `ultdl\u5\x\Ultima V (woz-a-day collection)\` | All eight sides | Save found on Britannia, the one the game ships with |
| Ultima V | 033 copies, `Ultima saves\Ultima V Britannia.woz` | Britannia after a step in the game | Save found |
| Ultima V | Trackstar, `ULTIMA5A.APP` to `ULTIMA5H.APP` | All eight sides. `CassoCli` reads the format: A is the program, and C is Britannia | Save found on C, with the same `PRTY.DATA` as the woz-a-day disk |

The disks made for the checks are in `C:\Users\relmer\Downloads\Casso\064-ultima\`: `u1\`, `u2\`, `u4\`, `u5\`, and `u81\` for each game's fields, `p14\` for the party and the place, with a disk without a party, and `c2\` for the round trips, with a backup beside each.

What is missing:

- **Ultima IV**: `ultima4-c-4am.dsk`, `ultima4-072.dsk`, and `ultima4-498.dsk`, which `GameDataTests` reads. They weren't found, so those tests log a skip and pass.
