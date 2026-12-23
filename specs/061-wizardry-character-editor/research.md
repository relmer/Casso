# Research: Wizardry Character Editor

Sources:

- **W1** Wizardry I Pascal source, `Downloads\Casso\wizardry\source\WizardryCode\Wiz1WizardryPascal.txt`. Line numbers below are that file's.
- **W2** Knight of Diamonds player's guide, [mocagh.org/sir-tech/wiz2-manual.pdf](https://mocagh.org/sir-tech/wiz2-manual.pdf).
- **W3** Legacy of Llylgamyn manual, [mocagh.org/sir-tech/wiz3-manual.pdf](https://mocagh.org/sir-tech/wiz3-manual.pdf).
- **W5** Heart of the Maelstrom "What's New", [archive.org](https://archive.org/download/adoc_heart_of_maelstrom_whats_new/heart_of_maelstrom_whats_new.pdf).
- The full Wizardry I, Wizardry V, and trilogy manuals exceed the fetch size limit and were not read.
- Captures of the Wizardry I and II scenario disks in `Downloads\Apple II Disks\Captures`.

## R-001: Character record layout

- **Decision**: Use the `TCHAR` record from W1 (lines 58 to 100). It has the name, the password, `INMAZE`, race, class, age in weeks (offset 38), status (40), alignment (42), and the six attributes packed 0 to 18. Next come the luck and skill bits, gold (three words), the eight possessions, experience, the highest level, the level, hit points left and most, the spells, and derived combat fields. `LOSTXYL` (offset 200) has x, y, and level. The word at 206 is the awards, displayed as marks on the character's sheet (W1 lines 97 and 8962).
- **Rationale**: The offsets match `WizardryScenario`'s constants and the bytes read from both captures.
- **Alternatives considered**: Reverse engineering from captures alone. Rejected, because the source is exact.

## R-002: Passwords

- **Decision**: Plain Pascal `STRING[15]` at offset 16, with no encoding. The password accepts up to 15 of any key the game reads (W1 `GETPASS`, line 7425). An empty password means no prompt. Each game reads the keys in its `GETKEY`:
  - Wizardry I: as typed. Version 2.1 accepted `Kil-7 x` in the game.
  - Wizardry II: as typed. `GETPASS` (`CASTLE` procedure 2) and `GETKEY` (`WIZARDRY` procedure 13) in its p-code are identical to Wizardry I version 2.1's, instruction for instruction. It hasn't been tried in the game.
  - Wizardry III: 32 is subtracted from each key above 95, in both releases read. A saved `Rune7` couldn't be entered in the game, and `RUNE7` was accepted.
  - Wizardry V: the same subtraction (`WIZARDRY` procedure 12).
- **Conversion**: a letter becomes upper case, and the keys `` ` { | } ~ `` become `@ [ \ ] ^`. The editor converts a new password the same way. A password that wasn't edited is written back as it is on the disk.
- **Rationale**: Captured disks show plain text (`LUNCH`, `JUXT`, `RENEE'`). W3 tells players who forget a password to mail the disk to Sir-Tech for "password deletion", so a Clear button matches the vendor's fix.
- **Spec change**: FR-006 accepts printable ASCII, and converts it for Wizardry III and V only.

## R-003: Class and alignment

- **Decision**: W1 `GTCHGLST` (line 7452): Fighter and Mage any; Priest not Neutral; Thief not Good; Bishop not Neutral; Samurai not Evil; Lord Good; Ninja Evil. The attribute minimums there apply only when changing class, so editing attributes on a fixed class doesn't need them.
- **Other ways to a pair**: The rule is for a class change at the Training Grounds. In the maze, the Thieves Dagger's special power sets the class to Ninja with no class or alignment check (W1 line 1097), so a Good or Neutral Ninja is possible. A Good character who fights a friendly group has a 1 in 2000 chance to become Evil (W1 line 4005), so an Evil Samurai or Lord is possible too. HAGAR on the original Wizardry I disk is a Good Ninja.
- **Rule in the editor**: The pair on the disk is valid. A change of alignment offers the class's alignments and the one on the disk.
- **Party mixing**: Gilgamesh's Tavern doesn't accept a Good and an Evil character in one party (W1 line 6734, "BAD ALIGNMENT"). An alignment edit can break a party that is out together, so the dialog warns when the edited character's party mixes Good and Evil. Join party can make such a party too, and has the same warning. A pickup in the maze has no alignment test. A mixed party made that way fought and returned to the castle in Wizardry I, and returned to the castle in Wizardry III. The warning doesn't block the save.
- **Items**: An item equips only when it is unaligned or matches the character (W1 line 1184). The warning lists equipped items whose alignment doesn't match.
- **Wizardry III**: Each character chooses an alignment at the Rite of Passage, and the manual states the quest hinges on it (W3). Changing alignment there changes which parts of the dungeon the character can reach, so the Wizardry III warning states it.

## R-004: Status, Lost, and deleting

- **Decision**: Status order OK, Afraid, Asleep, Paralyzed, Stoned, Dead, Ashes, Lost (W1 line 45). Deleting at the Training Grounds sets Lost and clears `INMAZE`, and changes nothing else (W1 `LOSECHAR`, line 7983). A failed Ashes resurrection, solid rock teleport, and death of old age also set Lost.
- **Rationale**: The rest of the record is intact, so restoring status restores the character. A new character may overwrite a Lost slot; once it does, the old character is gone.
- **Restore rule**: A restored character gets status OK, the in-maze flag clear, and the location zeroed. Hit points left are set to 1 when they are 0, since death of old age zeroes them (W1 line 7164).

## R-005: Out in the maze

- **Decision**: The game treats a character as out when `INMAZE` is set or a `LOSTXYL` location word (x, y, or level) is non-zero (W1 lines 1671, 6729, 7960). The awards at 206 are not part of the location. Every rule below follows from that.
  - Dead party in the maze: status at least Dead, `INMAZE` clear, gold halved, and the location set to the square, or to −1, −1, −1 (unreachable) at random by depth (W1 `BADSTUFF`, line 2303).
  - Wizardry I camp disband: `INMAZE` clear, the location set, and age plus 25 weeks (W1 line 9191).
  - Body pickup: a party in the maze picks up characters whose location is in its room (W1 `LOOKLOST`, `PICKUP`, line 2640). Then the location is cleared and `INMAZE` is set.
  - Limit of five: `LOOKLOST` lists the characters in disk order and stops at five. A sixth is listed only after another is picked up, as seen in Wizardry I. It lists any status, and only characters with `INMAZE` clear. The room is every square with a way to it from the party's square through open sides, not through doors (W1 `EXPLROOM`). Join party counts the same characters and declines a sixth.
  - Castle and maze: `INMAZE` is set for each member of the active party, in the castle and in the maze, with the location 0, 0, 0. Two disk images of one party, saved in the castle and then in the maze, have no byte that distinguishes them, since entering the maze writes nothing. The tavern, a pickup, and the return to the castle set the flag. Removal in the tavern, the Training Grounds, Disband, and leaving the game clear it. The flag with no maze level therefore means the character was in an active party when the disk was last saved, and the editor and the preview display "In a party".
  - Wizardry V differs: its flag for the active party is the word at 38, and the game clears it at the next start (R-013). A character with that flag and no maze level is displayed as "In town".
  - Wizardry II's newer release and Wizardry V add a quit in the maze and "Restart an 'Out' party". Restart picks a leader and lists every character on the leader's square (W2, W5).
- **Return to town**: Clear `INMAZE` and the three `LOSTXYL` location words. This makes the character "in the morgue" or in town by the game's test (W1 `KANDILOC`, line 636).
- **Join party**: Copy the chosen out member's x, y, level, and `INMAZE` to the character. A party that was active when the game was switched off has `INMAZE` set and level 0, so there is no square to copy and it can't be joined. In Wizardry V, the character is then listed for that party's restart. Wizardry I, II, and III have no restart, so the character joins the group of bodies, and the next party to reach the square picks it up with the rest. The dialog note states which applies.
- **Restart by game**: The Apple II releases of Wizardry II (4-Mar-82) and III (version 4) have no restart and no quit in the maze: neither is in their menus or their p-code. Both have Wizardry I's `LOOKLOST` and `PICKUP`. The pickup was confirmed in the game for Wizardry I only.
- **To verify in the game**: Whether Wizardry V's restart checks anything besides the square. It goes in [quickstart.md](quickstart.md).

## R-006: Attribute and age limits

- **Decision**: Attributes 3 to 18. The packed field allows 0 to 18, but a Vitality of 2 kills from old age at the next level check (W1 `GAINLOST`, line 7180).
- **Decision**: Age in whole years, 14 to 99, keeping the weeks past the year. The game shows age as `AGE DIV 52` in two digits (W1 line 2266). Ages up to 1,040 weeks cap one effect (W1 line 1091).

## R-007: Gold, experience, level, and hit points

- **Decision**: Gold and experience are `TWIZLONG`, three words of four decimal digits each, so 0 to 999,999,999,999 (`WizardryScenario::ReadAmount`). Level and hit points are 16-bit integers; 1 to 9,999 matches the game's display widths. The highest level (`MAXLEVAC`) is set to the new level when the new level is greater.

## R-008: Writing the file

- **Decision**: Add a same-size, in-place rewrite to the Apple Pascal volume. It finds the file's directory entry, requires the payload's size to equal the file's, and writes the payload into the file's existing blocks. The directory, the date, and every other block stay as they are. The result goes through `DiskImageSession::SaveAndCommit`, which re-encodes only the changed tracks of a WOZ. It refuses the write as a whole when a changed track can't be encoded with standard sectors.
- **Rationale**: `PascalVolume::Write` deletes and adds the entry again, rewrites the date, and zero-fills the last block. The scenario disk has no free blocks, so that path works only by accident of the gap search. The in-place rewrite touches only the blocks whose bytes changed.
- **Alternatives considered**: `DiskOperations::WritePayload` as is. Rejected for the reasons above. Raw block writes from the dialog's caller. Rejected, because the file system layer belongs in the volume class.

## R-010: Wizardry V record

- **Source**: a test save made in Casso on 2026-12-19, `Downloads\Casso\061-test\wiz5\Wiz5-ScenarioA-4chars.woz` (scenario side A). It has ALPHA (password `SECRET1`), BRAVO (none), CHARLIE (typed `gOnE`), and DELTA (`XYZ`, deleted).
- **Decision**: `PLAYER.DATA` records are 246 bytes. Name 0, password 16, race 32, class 34, alignment 36, status 40, age in weeks 42, attributes 44 (packed three to a word, as in Wizardry I), gold 52, item count 58, items 60, experience 92, level 100, hit points left 102 and most 104, as in `WizardryRoster`.
- **Passwords**: plain text. The game converts them to upper case, so `gOnE` is stored as `GONE`.
- **Deleted and unused**: DELTA keeps every field with status Lost. Unused slots have the name and password `UNSET` and status Lost, and are excluded from the Lost group.
- **Maze location**: worked out later from the game's code. It is in R-013.

## R-009: Where the code goes

- **Decision**: The model goes next to `AppleFileProperties` in `CassoEmuCore/CassoExplorer/Model`. The record codec goes in `CassoEmuCore/FileTypes`, beside `WizardryScenario`. The dialog goes next to `AppleFilePropertiesDialog`. The disk write goes through `DiskOperations`, behind an interface the tests mock. The button goes in `PreviewTextView`, and its enabled state comes from `CassoExplorerBrowser::IsImageLocation`, `IsWriteProtected`, and the drive source.
- **Rationale**: This follows the patterns of the properties dialog, which edits and writes a file on the open disk.

## R-011: Levels, hit points, spells, and swings (Wizardry I)

- **Experience**: `CHNEWLEV` (W1 line 7193) reads the experience table `EXP2NEXT` from the scenario's `ZEXP` zone: for each class, entries 1 to 12 are the experience needed to leave levels 1 to 12, and entry 0 is the step added for each level past 12. A level is made when experience is at least the requirement. The table is read from the scenario file, so the editor uses each disk's own values.
- **Level made** (`MADELEV`, W1 line 7175): the level rises by one, the highest level reached (`MAXLEVAC`) rises with it, then spell points, spells, attributes, and hit points change in that order.
- **Hit points** (`MOREHP`): one roll per level, a die of 10 for Fighters and Lords, 8 for Priests and Samurai, 6 for Thieves, Bishops, and Ninjas, and 4 for Mages, plus 1. Vitality 3 subtracts 2, 4 and 5 subtract 1, and 16, 17, and 18 add 1, 2, and 3. Each roll is at least 1. The new most is the sum of one roll per level, plus one more roll for a Samurai. If that sum isn't greater than the old most, the new most is the old most plus 1. So for a level L with N rolls (L, or L + 1 for a Samurai) and a largest roll R, the new most is at least the larger of N and the old most plus 1, and at most the larger of N times R and the old most plus 1.
- **Spell points** (`SETSPELS`, W1 line 6879): first each spell level gets as many points as spells known in it (`MINMAG`, `MINPRI`). Then, with `count` = level minus an offset, spell level 1 gets at least `count`, spell level 2 at least `count` minus a step, and so on while `count` is positive, each at most 9. Offset and step: Priest 0 and 2 (priest); Mage 0 and 2 (mage); Bishop 3 and 4 (priest), 0 and 4 (mage); Lord 3 and 2 (priest); Samurai 3 and 3 (mage). `MAGESP` and `PRIESTSP` contain the most; the current points are the same arrays during play.
- **Spells known** (`TRYLEARN`): `SPELLSKN` has 50 bits, mage spells 1 to 21 and priest spells 22 to 50. Mage spell levels cover 1-4, 5-6, 7-8, 9-11, 12-14, 15-18, and 19-21; priest levels 22-26, 27-30, 31-34, 35-38, 39-44, 45-48, and 49-50. For each spell level with points, each unknown spell is learned when a roll of 0 to 29 is below I.Q. (mage) or piety (priest), and the first spell of a level with none known is always learned.
- **Attributes** (`GAINLOST`): for each attribute, a 3 in 4 chance of a change. A drop when a roll of 0 to 129 is below the age in years; at 18, a drop happens only 1 time in 6. Otherwise a gain, up to 18. Vitality falling to 2 kills from old age. There's no starting age for decline: the chance of a drop is the age in years over 130, about 15% at 20 and 38% at 50, per changed attribute.
- **Swings** (W1 line 1447): 1, plus level DIV 5 for Fighters, Samurai, Lords, and Ninjas, plus 1 more for a Ninja, at most 10. Weapons with extra swings replace this (W1 line 1186). Set on entering the maze.
- **To-hit bonus** (`HPCALCMD`, W1 line 1426): 2 + level DIV 3 for Priests, Fighters, Samurai, Lords, and Ninjas, otherwise level DIV 5, plus strength over 15, or minus 6 less strength under 6.
- **Record offsets of the spell fields**: from the packed layout of `TCHAR`, `SPELLSKN` is four words at offset 138 (bit n of the 64 is spell n; bit 0 is unused), `MAGESP` is seven words at 146, and `PRIESTSP` seven words at 160. Then `HPCALCMD` 174, `ARMORCL` 176, `HEALPTS` 178, `CRITHITM` 180, `SWINGCNT` 182, `HPDAMRC` 184, the weapon bits 190 to 199, and `LOSTXYL` 200, which matches R-001. Checked on 2026-12-20 against `Downloads\Casso\061-test\parties\Wiz1 - game in progress.dsk`: MOROCK, a level 6 Priest, knows spells 22 to 33 and has priest points 5, 4, 1 of the formula's 6, 4, 2; RANDAL, a level 1 Priest, knows 23 and 24 and has 2; JOHN PAUL, a level 2 Bishop, knows mage spells 1, 3 and 4 and priest spells 22 to 26 and has 3 and 5; COREL, a level 2 Mage, knows 1, 3 and 4. The stored arrays are the current points; the most is the formula's, so the editor shows current over most and sets both to the formula when it sets spell points.
- **Inspecting a chest** (`INSPCHST`, W1 line 9788): agility, times 6 for a Thief or 4 for a Ninja, at most 95, percent.
- **Disarming a trap** (`DISARM`, W1 line 9845): a roll of 0 to 69 below the level, less the maze level, plus 50 for a Thief or a Ninja. On a miss, a roll of 0 to 19 below agility ends the attempt with the trap set; otherwise the trap goes off.
- **Identifying an item** (`IDITEM`, W1 line 589): a Bishop succeeds when a roll of 0 to 99 is below 10 plus 5 per level. Then, whatever the result, a roll of 0 to 99 below 35 less 3 per level curses the Bishop with the item.
- **Dispelling** (`DODISPEL`, W1 line 6434): a Priest at any level, a Lord above level 8, and a Bishop above level 3 can dispel (W1 line 4415). Each undead monster of the group dissolves when a roll of 0 to 99 is below 50 plus 5 per level, less 10 per monster level, less 40 for a Lord or 20 for a Bishop.
- **Raising the dead** (`DIKADORT`, W1 line 8551): DI and KADORTO succeed when a roll of 0 to 99 is at most 4 times vitality; vitality then drops by 1, and a character at vitality 3 is lost.
- **Not taken from the source**: the Wizardry II and III rules in this section are assumed to match, except the to-hit bonus and swings, which match characters the games wrote (R-014). The Level dialog applies the hit points from the plan's final Vitality, where the game rolls them after each level's attribute changes; for one level at a time, as the inn gains them, the two are the same.

## R-012: Spell table

- **Decision**: a table in the codec, one per game, with each spell's index in `SPELLSKN`, name, meaning, kind, level, roll, effect, target, and where it can be cast. Names and levels come from the W1 constants (W1 line 3693) and the manuals; rolls and effects from the casting code in W1, `CASTASPE` and its callers.
- **Rationale**: the names and numbers are facts of the game. No text from the manuals is copied: the meanings and effects are written in plain words.
- **Wizardry V**: its spell list differs. Its table and offsets are in R-013.

## R-013: Wizardry V

These facts are from the p-code of the Apple II release and the records of a test save. A second pass on 2026-12-21 read the casting, combat, camp, and save code, and corrected the first pass where they differ. A third pass read the maze level and monster records. No pass ran the game.

- **Record offsets**: the level is the word at 100. The word at 98 is the level when the game last checked for a drain, after a combat, and not the highest level ever made, so the editor sets it to the level whenever the level changes, up or down. Spells known are the 8 bytes at 106, where bit n of the 64 is spell n and bit 0 is unused. Mage spell points are 7 bytes at 114 and priest spell points 7 bytes at 122, one byte for each spell level, where Wizardry I has words. BRAVO, a level 1 Elf Mage, has `06 00 00 00 00 00 00 00` at 106, which is KATINO and HALITO, and 2 at 114.
- **Spell numbering**: mage spells are 1 to 31, with spell levels at 1-4, 5-9, 10-13, 14-17, 18-22, 23-26, and 27-31. Priest spells are 32 to 63, at 32-36, 37-40, 41-45, 46-50, 51-55, 56-59, and 60-63. The order on the disk differs from the printed card's within a spell level. Rolls and effects are from the casting code, in plain words.
- **Experience table**: zone 7 of `DRAGON.DATA`, a record of 624 bytes. The first block of the file has the record size of each zone in words from byte 78, and the first block of each zone, counted from the start of the file, in words from byte 96. Zone 7 starts at block 104 of the file. The encoding is Wizardry I's: for each class, entry 0 is the step for each level past 12, entries 1 to 12 are the experience needed to leave that level, and each is three words of four decimal digits, low word first. The amounts differ from Wizardry I's: a Mage leaves level 1 at 1,000 and level 12 at 344,388, and each later level adds 294,388.
- **Finding the blocks**: the directory is one volume of 1,600 blocks over several disk sides, so its block numbers aren't the side's. `SYSTEM.RELOC` maps them: a word, then for each side its number, a count of segments, and each segment's first block on the volume, first block on the side, and length, up to a side number of 0. The word at offset 510 of block 1 is the side's number. On side A, `DRAGON.DATA` starts at volume block 294, side block 183, and the table is at volume block 398, side block 193. `PLAYER.DATA` and `SYSTEM.RELOC` are at the same blocks in both.
- **Hit points**: one roll per level, 4 to 10 for Fighters and Lords, 3 to 8 for Priests and Samurai, 3 to 6 for Thieves, Bishops, and Ninjas, and 2 to 4 for Mages. The Samurai's extra roll, the Vitality modifier, the least of 1 per roll, and the old most plus 1 match Wizardry I.
- **Spell points**: the same formula as Wizardry I, with Wizardry V's spell level ranges and at most 9.
- **Learning**: for each spell level the class can cast, when no spell of it is known, one at random is learned, where Wizardry I teaches the first. Then each unknown spell is learned when a roll of 0 to 29 is below I.Q. (mage) or Piety (priest). Spell 30, ABRIEL, is never learned at a new level. Spells are learned before the attributes change.
- **Attributes**: for each attribute, a 3 in 4 chance of a change. When a roll of 0 to 149 is below the age in years, the attribute drops only if a roll of 0 to 19 is over its value and a roll of 0 to the new level is over 3. Otherwise it rises, up to 18, only if a roll of 0 to 41 is over its value. Vitality at 3 or less in the first case kills the character of old age. The Level dialog stops Vitality at 3 with its note instead, as it does for Wizardry I.
- **Manual and code**: the manual has other values for MOGREF (armor class 2, the code has 4), TZALIK (24-58, the code rolls 20d3), LADALTO (34-98, 10d10), TILTOWAIT (10-100, 10d15), BADIAL (3-32, 6d5), BARIKO (6-15, 5d3), KAKAMEN (18-38, 7d7), and MABARIKO (18-58, 12d6). The spell table has the code's.
- **Special spells**: MAMOGREF sets the armor class to -10 for the combat. ZILWAN rolls 10d200 against the undead only. MAHAMAN does nothing below level 13. From level 13 it costs a level and offers three of seven boons. ABRIEL is offered to a Mage or Bishop after the final victory. It ends the magic shield of the last fight's enemy, and otherwise does 20d20 damage or summons a monster. IHALON raises an attribute by 1, lowers the age by 5 to 8 years, or uncurses items. LOKTOFEIT can fail in combat, and the caster forgets the spell even then. DESTO and CALIFIC are cast from the menu at a maze door, and CALFO from the menu at a chest.
- **Removed levels**: the game's level drain (`SWINGASW` procedure 14) sets the most hit points to the old most DIV the old level, times the new level, and limits the hit points left to it. Attributes, spells known, and spell points don't change. The Level dialog does the same, with the experience set by its slider. The game sets the experience to the least for the new level, plus 1.
- **Swings**: 1, plus level DIV 5 for Fighters, Samurai, Lords, and Ninjas, plus 1 more for a Ninja, at most 10. A Thief has 1 plus level DIV 8, at most 4. Mages, Priests, and Bishops have 1 plus level DIV 12, at most 2, or 3 for a Priest.
- **Inspecting a chest**: the same as Wizardry I.
- **Disarming a trap**: a roll of 0 to 99 below the level, less the maze level, plus 60 for a Thief or a Ninja.
- **Hiding**: only Thieves and Ninjas are offered it in combat. A roll from 0 to the level plus 1 hides the character when it is over 1, so the chance is the level over the level plus 2.
- **To-hit bonus** (`UTILITIE` procedure 15): level DIV 2, plus 1 for a Fighter and 2 for a Samurai, Lord, or Ninja; level DIV 3, plus 1 for a Priest, or with nothing added for a Thief; level DIV 4 for a Mage or Bishop. Strength over 15 adds the difference. Strength under 6 subtracts 6 less strength, and the bonus doesn't go below 0. Items add more, which isn't in the editor's line.
- **Dispelling** (`SWINGASW` procedure 24): a Priest at any level, a Bishop from level 4, and a Lord from level 9. The chance is 50 plus 5 per level, less 10 per monster level, less 20 for a Bishop or 30 for a Lord, and at least 5 percent.
- **Identifying an item** (`CAMP` procedure 53): a Bishop succeeds with a chance of 20 percent for each level from the item's level to the Bishop's, both included, from 5 to 75 percent. When twice the item's level is over the Bishop's, a second roll can touch the item, with a quarter of 95 less the first chance. A touched item that is cursed is equipped. For an item of the Bishop's level the chances are 20 and 18 percent. The Abilities line has the first chance only. The item's level is word 16 of its record, and that meaning is inferred.
- **Critical hits** (`SWINGASW` procedure 20): the flag is the word at 140, set for every Ninja and for a weapon that has it. The word at 150 is the weapon's range, which the first pass had as the flag. The chance is 2 per level, at most 50 percent, times 24 less the monster's level, over 35. The Abilities line has the first part as the upper limit.
- **Maze location**: the word at 170 has x and y in an 8 by 8 block in bits 0 to 2 and 3 to 5, the block in bits 6 to 9, and the maze level in bits 10 to 13. The level is 0 in town. Four words saved by a party that quit on level 1, 0x0421, 0x0439, 0x0513, and 0x0551, match this, and are in `WizardryMazeTests`. The bytes at 206 to 229 are the level's flags and the party's counters.
- **Maze levels**: the game has 8 levels, one to a disk side, B to I. A level's record is 922 bytes from physical block 135 of its side. Bytes 0 to 255 are each square's east side and bytes 256 to 511 its north side. A square's word is the block times 8 plus x, with two bits at twice y. Bytes 512 to 527, the start of block 136, are the y origin of each of the 16 blocks, and bytes 528 to 543 the x origins, one unsigned byte each.
- **Coordinates**: a square's place on its level is its block's origin plus x and y in the block. Blocks don't overlap, and some are apart from the rest: level 1's block 15 is at 20, 20, and level 8 has four groups. The level doesn't wrap. A square with no block to its south or west has a wall there, and a point in no block is rock. The game prints a place as its distance from the castle stairs, which are at 129, 129, such as "3 East, 2 North", with West and South in the other directions. The preview, the editor, and the Join party dialog have the same numbers. On level 8 the game prints the level as 777 in the blocks above block 8, which the editor doesn't.
- **Monster kinds**: kind 10 is the undead and kind 11 demons, from the monster records. MOGATO, ZILWAN, and dispelling use them.
- **Swim**: the skill the game displays is the byte at 192 plus Agility, DIV 10. The editor displays it and doesn't change it.
- **The word at 38**: 1 while the character is in the active party, and not a flag for the maze. It is cleared by a quit in the maze, and set by a quick save, along with the location. The game clears it at the next start. The preview used to take a set flag to mean the character was in town, so it had no map after a quick save.
- **Return to town**: clears the words at 170 and 38, as the game does when a party returns to the castle. The status isn't changed.
- **Join party**: copies the word at 170 and the bytes at 206 to 229 from the member, and clears the word at 38, as the game does when a party picks up a character, except that the game then sets 38. A restart lists the characters whose word at 170 equals the leader's.
- **Open questions**: the priest offsets are from the code, as the test save has no Priest. A level made in the game hasn't been compared with the dialog. No save from level 2 or below has been read, so bits 11 to 13 of the location are from the code.

## R-014: Combat fields

The game computes these fields from the rest of the record when a party enters the maze, and an edit of the level, Strength, or Luck left them out of date until then.

- **Source**: `EQUIPCHR` and `ARMORPOW` in the Wizardry I source, and `UTILITIE` procedure 15 in Wizardry V's p-code. The formulas were compared with the records on Wizardry I, II, and III disks and in the Wizardry V round trip. They match every character that had been in the maze since its last change.
- **Saving throws**: five values of five bits each, three to a word, at 48 and 50. Each starts at 20, less level DIV 5, less Luck DIV 6, and at least 1. Wizardry V also limits this to 16. Then the class and the race each subtract from some of the five, numbered from 0, with a result of at least 1:

| Class   | Subtracted                              | Race   | Subtracted |
|---------|-----------------------------------------|--------|------------|
| Fighter | 3 from 0                                | Human  | 1 from 0   |
| Mage    | 3 from 4                                | Elf    | 2 from 2   |
| Priest  | 3 from 1                                | Dwarf  | 4 from 3   |
| Thief   | 3 from 3                                | Gnome  | 2 from 1   |
| Bishop  | 2 from 1, 2, and 4 (3 from 4 in V)      | Hobbit | 3 from 4   |
| Samurai | 2 from 0 and 4                          |        |            |
| Lord    | 2 from 0 and 1                          |        |            |
| Ninja   | 3 from 0, 2 from 1, 4 from 2, 3 from 3, 2 from 4 | |          |

- **Wizardry I to III, with items**: an equipped item matches when it is unaligned or has the character's alignment.
  - To-hit bonus (174): R-011's formula, plus the item's word at 64 for each match, and less 1 for each equipped item that doesn't match.
  - Damage bonus (188): Strength over 15, plus the word at 70 of each matching weapon.
  - Swings (182): the larger of R-011's formula and the word at 72 of each match.
  - Armor class (176), for a Ninja with nothing equipped: 8 less level DIV 3.
- **Wizardry V, with nothing equipped**: to-hit bonus (130) and swings (142) by R-013's formulas, and damage bonus (148) of Strength over 15. A Ninja also has armor class (132) of 8 less level DIV 2, damage dice sides (146) of 4 plus 2 for each 8 levels, at most 10, and range (150) of 1 over level 8.
- **Not written for Wizardry V**:
  - With an item equipped, the fields at 130, 132, and 142 to 150 depend on the item's record. It is Huffman-coded in `DRAGON.DATA`, and the editor doesn't decode it. The game computes them on entering the maze.
  - The word at 162 is a count of kills, displayed as marks. It isn't computed from the other fields.
  - The bytes at 206 to 229, which include 206 to 209 and 214, are the maze state saved with the party (R-013). They aren't computed from the character's fields.
- **When written**: only after an edit of the level, Strength, or Luck. An edit of the alignment alone doesn't write them.

## R-015: Wizardry IV save slots

`WERDNA.DATA` is 24 blocks, first at block 44 of side A. The first eight blocks are the save slots, one block each. The other sixteen contain the game's title and the race, class, status, and alignment words, and the editor doesn't change them.

Four saves made in the game on two disks were compared with the game's screens. A slot no game was saved to is the starting Werdna at level 0. The free slots of one disk aren't all identical: slot 3 has 999,994 keys instead of 999,996, and leftover text and bytes differ.

- **Verified**, on the saves and the screens:

| Offset | Field |
|--------|-------|
| 0 to 207 | Werdna in the Wizardry I record (R-001): name, race 34, class 36, age in weeks 38, status 40, alignment 42, attributes 44, gold 52, items 58 to 123, level 132, hit points 134 and 136, mage points 146, priest points 160 |
| 124 | Keys, as three base 10,000 digits, down from 999,999 with each keypress |
| 208, 210, 212 | The count of each summoned group |
| 214, 216, 218 | The monster number of each group, or -1 for none |
| 220, 236, 252 | Each group's text, a Pascal string of up to 15 characters. With no monster it is left over from another use |
| 270, 272 | Position, East and North |

- **Inferred**:
  - The level is at 274, stored one higher than displayed: 11 for "10 Down". All four saves are on that level, so the rule wasn't checked on another. Position text is read-only.
  - The facing is at 276, 0 to 3 for North, East, South, and West. Only 2 and 3 were seen.
  - A slot is free when the level is 0 and the words below are those of a slot never saved to. No mark for a used slot was found, and a game saved before the first pentagram is also at level 0. The combat fields aren't enough to separate the two: the game changes them when the player opens camp, not when it saves. The keys go down with every keypress.

    | Offset | Never saved to | New game, saved at once | Saved after two turns | Saved after camp |
    |--------|----------------|-------------------------|-----------------------|------------------|
    | 124, 126, 128 (keys) | 999,996, or 999,994 in slot 3 | 999,996 | 999,991 | 999,991 and 999,994 |
    | 270, 272, 274 (position) | 10, 9, 11 | the same | the same | the same |
    | 276 (facing) | 3 | 3 | 1 | 3 |
    | 48, 50 (saving throws) | 16912, 528 | the same | the same | 20082, 531 |
    | 174 (to-hit bonus) | 1 | 1 | 1 | 0 |
    | 184, 186 (damage dice and sides) | 1, 4 | 1, 4 | 1, 4 | 2, 2 |

    The level 0 slots of every image in the two test folders were compared. Any difference from the first column makes the slot a saved game, so it is never replaced without a question. A new game saved at once differs from an unused slot only in leftover text, so it is listed as free. It has no progress to lose.
  - The spell points are the ones left. The saves have no table of the most, so Restore to health doesn't change the points.
  - The word at 280 is the status window's switch, 1 for on and 0 for off. Pressing O before a save changed it from 1 to 0, and the owner's slot with 0 has no window.
  - The word at 278 is probably a progress flag. It changed from 0 to 1 in the save after the Inner Guardian was beaten, seen once.
  - The word at 290 is probably the light left. It went from 33 to 30 over a fight and a few moves.
  - An item's name is message 14001 plus twice the item number, and the message before it is the name of an item that isn't identified. It matched the game's screens for the nine items seen: 25, 28, 29, 31, 34, 35, 36, 47, and 48. `SCENARIO.DATA` has 120 item records, and the item messages run from 14000 to 14239, two for each. By this rule the records of items 21 to 36 also start with the same bytes for items of the same kind: weapons, shields, armor, and potions. Items 0, 95, and 96 have no name.
- **Unknown, and written back as read**: the words at 200, 202, 204, 268, and 294, and the bytes from 296. The words at 278, 280, and 290 are also written back as read. The three words at 200 are a maze location in Wizardry I, but the position isn't there, so they aren't decoded. The words at 282, 284, and 286 repeat the position in the starting record.
- **Limits**:
  - Group members: 1 to 9. The game's limit isn't known. The largest group seen has 7.
  - A group's text is stored in the singular or plural for its count, as "Lvl 1 Mage" with 1. Both forms are in the game's messages, at 13002 plus four times the monster number for the singular and one more for the plural, and the editor writes the form for the edited count. The game writes the length and the characters in the message's case, and the bytes after them are left from the text before. Every group the game wrote on the test images matches its message. The only ones that don't are a group an earlier build of the editor changed from 1 to 9, and an edit of its count corrects it. When either form of a monster's name in the slot can't be read, the counts of the slot's groups are read-only.
  - Spell points: 0 to 9 for each spell level, since the game displays one digit for each.
  - Keys: 0 to 999,999.
  - Age: 14 to 629 years, the most that fits the word of weeks. Werdna starts at 100, past the limit for the other games.
  - Gold, attributes, and hit points: as in R-006 and R-007.
- **Status**: read-only. A slot edited to Paralyzed, with 2 of 10 hit points left, made the game start a new game instead of loading the save, both times. The check didn't include the other statuses, or a status edit alone. Restore to health sets the status to OK.
- **Priest spell points**: read-only, and displayed only when a slot has some. No priest spell is in Werdna's record. With 6 points, casting DIOS gave "You can't cast that".
- **Combat fields**: not written after an edit of Strength or Luck. The game computes them again. In a game loaded from an edited slot, the next save had new saving throws (words 48 and 50), to-hit bonus (174), and damage bonus (188).
- **Messages**: `ASCII.KRN` is 118 blocks of the 2,048-block volume, and `SYSTEM.RELOC` maps them to the sides. Side A doesn't have every block, but it has the index, the Huffman tree `ASCII.HUFF`, and every monster and item name. All 38 image files found with `WERDNA.DATA` also have `ASCII.KRN`, so the editor reads only the save's disk. The format is in `CassoEmuCore/FileTypes/WizardryMessages.h`. The decoder was compared with a separate Python one on the 1,929 messages of side A, with no difference.
- **Embedded starting record**: made from a free slot, with zeros in place of the leftover text and the bytes from 302. It is used only when the disk has no free slot with at least 999,996 keys.
- **Checked in the game**: edits of the gold, keys, hit points, age, attributes, mage points, and group counts were loaded in Wizardry IV, and its screens had the edited values. Another save from the game after a fight matched its screens.
- **The "Insert SCENARIO Diskette B" prompt**: before the game reads the item names, it writes block 262 of drive 2. When the side B image is write-protected, the write fails and the prompt repeats. A copy of side B with the protection flag cleared works, in drive 2, with side A or the save disk in drive 1. A save disk in drive 2 at that prompt would be written to.
- **Not checked in the game**: a slot made by Copy to slot, Free slot, or Restore to health, and a maze level other than "10 Down".
