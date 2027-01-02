# Research: Wizardry Character Editor

Sources:

- **W1** Wizardry I Pascal source, `Downloads\Casso\wizardry\source\WizardryCode\Wiz1WizardryPascal.txt`. Line numbers below are that file's.
- **W2** Knight of Diamonds player's guide, [mocagh.org/sir-tech/wiz2-manual.pdf](https://mocagh.org/sir-tech/wiz2-manual.pdf).
- **W3** Legacy of Llylgamyn manual, [mocagh.org/sir-tech/wiz3-manual.pdf](https://mocagh.org/sir-tech/wiz3-manual.pdf).
- **W5** Heart of the Maelstrom "What's New", [archive.org](https://archive.org/download/adoc_heart_of_maelstrom_whats_new/heart_of_maelstrom_whats_new.pdf).
- The full Wizardry I, Wizardry V, and trilogy manuals exceed the fetch size limit and were not read.
- Captures of the Wizardry I and II scenario disks in `Downloads\Apple II Disks\Captures`.

## R-001: Character record layout

- **Decision**: Use the `TCHAR` record from W1 (lines 58 to 100). It has the name, the password, `INMAZE`, race, class, age in weeks (offset 38), status (40), alignment (42), and the six attributes packed 0 to 18. Next come the luck and skill bits, gold (three words), the eight possessions, experience, the highest level, the level, hit points left and most, the spells, and derived combat fields. `LOSTXYL` (offset 200) has x, y, and level. The word at 206 is the awards, displayed as marks on the character's sheet (W1 lines 97 and 8962). It is not part of the location. In Wizardry III, one of its bits marks a character who can adventure, and clearing it made the character ineligible, so the editor doesn't write the word. R-018 has the meaning of each bit.
- **Rationale**: The offsets match `WizardryScenario`'s constants and the bytes read from both captures.
- **Alternatives considered**: Reverse engineering from captures alone. Rejected, because the source is exact.

## R-002: Passwords

- **Decision**: Plain Pascal `STRING[15]` at offset 16, with no encoding. The password accepts up to 15 of any key the game reads (W1 `GETPASS`, line 7425). With an empty password, the game displays the prompt, and Return alone is accepted. This was seen in Wizardry II, where the prompt appears when a member is added in the tavern ("ENTER PASSWORD >") and after a name at the Training Grounds ("PASSWORD >"). The prompt doesn't appear when seeing a member in the tavern, inspecting in camp, choosing a member at the inn, or at Inspect or a pickup in the maze. Each game reads the keys in its `GETKEY`:
  - Wizardry I: as typed. Version 2.1 accepted `Kil-7 x` in the game.
  - Wizardry II: as typed. `GETPASS` (`CASTLE` procedure 2) and `GETKEY` (`WIZARDRY` procedure 13) in its p-code are identical to Wizardry I version 2.1's, instruction for instruction. Version PV3S2V1 accepted `Kil-7 x`, `MixEd9`, and `Zz 9!q` as typed, and didn't accept `MIXED9` or `ZZ 9!Q` (R-016).
  - Wizardry III: 32 is subtracted from each key above 95, in both releases read. A saved `Rune7` couldn't be entered in the game, and `RUNE7` was accepted.
  - Wizardry V: the same subtraction (`WIZARDRY` procedure 12). An edited password was accepted in the game.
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
- **Dead and Ashes**: the game has 0 hit points left. Wizardry II displayed 0 for a character saved as Dead with 3, and wrote 0 at its next save (R-016). The editor sets 0 with either status, and at least 1 with a living status after either.

## R-005: Out in the maze

- **Decision**: The game treats a character as out when `INMAZE` is set or a `LOSTXYL` location word (x, y, or level) is non-zero (W1 lines 1671, 6729, 7960). The awards at 206 are not part of the location. Every rule below follows from that.
  - Dead party in the maze: status at least Dead, `INMAZE` clear, gold halved, and the location set to the square, or to −1, −1, −1 (unreachable) at random by depth (W1 `BADSTUFF`, line 2303). Seen in Wizardry III: a character who died at 18 east, 3 north on level 1 was saved as Dead, with that square and the flag clear.
  - Wizardry I camp disband: `INMAZE` clear, the location set, and age plus 25 weeks (W1 line 9191).
  - Body pickup: a party in the maze picks up characters whose location is in its room (W1 `LOOKLOST`, `PICKUP`, line 2640). Then the location is cleared and `INMAZE` is set.
  - Limit of five: `LOOKLOST` lists the characters in disk order and stops at five. A sixth is listed only after another is picked up, as seen in Wizardry I. It lists any status, and only characters with `INMAZE` clear. The room is every square with a way to it from the party's square through open sides, not through doors (W1 `EXPLROOM`). Join party counts the same characters and declines a sixth.
  - Castle and maze: `INMAZE` is set for each member of the active party, in the castle and in the maze, with the location 0, 0, 0. Two disk images of one party, saved in the castle and then in the maze, have no byte that distinguishes them, since entering the maze writes nothing. The tavern, a pickup, and the return to the castle set the flag. Removal in the tavern, the Training Grounds, Disband, and leaving the game clear it. The flag with no maze level therefore means the character was in an active party when the disk was last saved, and the editor and the preview display "In a party".
  - Wizardry V differs: its flag for the active party is the word at 38, and the game clears it at the next start (R-013). A character with that flag and no maze level is displayed as "In town".
  - Wizardry II's newer release and Wizardry V add a quit in the maze and "Restart an 'Out' party". Restart picks a leader and lists every character on the leader's square (W2, W5).
- **Return to town**: Clear `INMAZE` and the three `LOSTXYL` location words. This makes the character "in the morgue" or in town by the game's test (W1 `KANDILOC`, line 636).
- **Join party**: Copy the chosen out member's x, y, level, and `INMAZE` to the character. The flag is clear for a dead party, so it is clear for the character too. A party that was active when the game was switched off has `INMAZE` set and level 0, so there is no square to copy and it can't be joined. In Wizardry V, the character is then listed for that party's restart. Wizardry I, II, and III have no restart, so the character joins the group of bodies, and the next party to reach the square picks it up with the rest. The dialog note states which applies.
- **Restart by game**: The Apple II releases of Wizardry II (4-Mar-82) and III (version 4) have no restart and no quit in the maze: neither is in their menus or their p-code. Both have Wizardry I's `LOOKLOST` and `PICKUP`. The pickup was confirmed in the game for Wizardry I, II, and III. In Wizardry V, a restart was confirmed on level 1 (R-016).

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
- **Item flags**: an item is two words, the item number and the flags. The meanings were verified in a game check on 2026-12-22, by equipping items on ALPHA, BRAVO, CHARLIE, and GOLF, saving, and reading the records, and by planting items on a copy of the disk. The report and the disk are in `Downloads\Casso\061-test\wiz5-equip`.

| Bit | Meaning | Evidence |
|-----|---------|----------|
| 0 | Equipped | Verified: set by equipping and cleared by taking the item off |
| 1 | Identified | Verified: without it, the game displays the unknown name. Items from the shop have it |
| 2 | Cursed: a cursed item, or one equipped by a character of another alignment | Verified: the game displays "* Cursed *" and sets the bit when the item is equipped |
| 3 | Equipped body armor | Verified. The editor doesn't use it |
| 4 to 15 | Always 0 | |

- **Slots past the count**: when the game removes an item, the later ones move up and the last slot isn't cleared. After Uncurse, ALPHA had 2 items, and the third slot had the removed ring's number with flags 0007. Only the slots in the count at 58 are read, in every game.
- **Identify**: a Bishop's or the shop's Identify sets bit 1 only. A failed attempt doesn't change the item. When the Bishop touches a cursed item, the item is equipped with flags 0005, and the status becomes Afraid.
- **Uncurse**: the shop's Uncurse deletes the item. It works on any item with bit 2, including one that isn't cursed and only has another alignment. It doesn't work on an item without the bit.
- **When bit 2 is set**: verified when the character equips the item. By the code, the game also sets it when the party enters the maze, for an equipped item that doesn't match (`UTILITIE` procedures 30, 15, 25, and 24). The editor's warning for Wizardry V covers both, and what Uncurse does: "It will become cursed, and the shop's Uncurse destroys it."
- **Item names**: characters 9, 10, 11, and 127 of the game's font are pictures of a small "of", a flask, a scroll, and a heart. The first three are on the game's shop pages, and all four are in the font on the disk. The names have " OF ", "POTION", "SCROLL", and "HEART" for them. The decoder used to stop at the first of them in a block of text, so the names from item 46 on were missing or were another item's. All 136 names now match the game's string table.

## R-009: Where the code goes

- **Decision**: The model goes next to `AppleFileProperties` in `CassoEmuCore/CassoExplorer/Model`. The record codec goes in `CassoEmuCore/FileTypes`, beside `WizardryScenario`. The dialog goes next to `AppleFilePropertiesDialog`. The disk write goes through `DiskOperations`, behind an interface the tests mock. The button is a command on the preview's toolbar, in `CassoExplorerCommands`, and its enabled state comes from `CassoExplorerBrowser::IsImageLocation`, `IsWriteProtected`, and the drive source.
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
- **Not taken from the source**: the Wizardry II and III rules in this section are assumed to match, except the to-hit bonus and swings, which match characters the games wrote (R-014). In Wizardry III, a planned level's spells, spell points, and next level's experience also matched the game's sheet (R-016). The Level dialog applies the hit points from the plan's final Vitality, where the game rolls them after each level's attribute changes; for one level at a time, as the inn gains them, the two are the same.

## R-012: Spell table

- **Decision**: a table in the codec, one per game, with each spell's index in `SPELLSKN`, name, meaning, kind, level, roll, effect, target, and where it can be cast. Names and levels come from the W1 constants (W1 line 3693) and the manuals; rolls and effects from the casting code in W1, `CASTASPE` and its callers.
- **Rationale**: the names and numbers are facts of the game. No text from the manuals is copied: the meanings and effects are written in plain words.
- **Names**: a Pascal identifier has eight significant letters, and four names in the constants are cut to eight. `SCENARIO.DATA` on the disks of Wizardry I, II, and III has the 50 names in full, in a list with a `*` before the first of each spell level: TILTOWAIT, LATUMAPIC, LATUMOFIS, and LOKTOFEIT for those four, and the same as the constants for the rest. The table has the names from the disks. The cause of the cut is inferred. Each of the 63 Wizardry V names is the same as the message on the disk.
- **Wizardry V**: its spell list differs. Its table and offsets are in R-013.

## R-013: Wizardry V

These facts are from the p-code of the Apple II release and the records of a test save. A second pass on 2026-12-21 read the casting, combat, camp, and save code, and corrected the first pass where they differ. A third pass read the maze level and monster records. The checks in the game came later, and are in R-016.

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
- **Maze location**: the word at 170 has x and y in an 8 by 8 block in bits 0 to 2 and 3 to 5, the block in bits 6 to 9, and the maze level in bits 10 to 13. The level is 0 in town. Four words saved by a party that quit on level 1, 0x0421, 0x0439, 0x0513, and 0x0551, match this, and are in `WizardryMazeTests`. A quit on level 2 at 5 East, 9 South saved 0x0986, which matches too. The bytes at 206 to 229 are the level's flags and the party's counters.
- **Maze levels**: the game has 8 levels, one to a disk side, B to I. A level's record is 922 bytes from physical block 135 of its side. Bytes 0 to 255 are each square's east side and bytes 256 to 511 its north side. A square's word is the block times 8 plus x, with two bits at twice y. Bytes 512 to 527, the start of block 136, are the y origin of each of the 16 blocks, and bytes 528 to 543 the x origins, one unsigned byte each.
- **A side of another game**: Wizardry IV's sides B to F have the same side numbers in the same place, and no field on sides B to I was found that identifies the game. The volume name is on side A only, and the boot block's text is also on Wizardry IV's sides A and F. A side is accepted as a level only when no two of its 16 blocks overlap. That is true of all eight sides of Wizardry V. Each of Wizardry IV's sides B to F has at least eight overlapping pairs at those bytes.
- **Coordinates**: a square's place on its level is its block's origin plus x and y in the block. Blocks don't overlap, and some are apart from the rest: level 1's block 15 is at 20, 20, and level 8 has four groups. The level doesn't wrap. A square with no block to its south or west has a wall there, and a point in no block is rock. The game prints a place as its distance from the castle stairs, which are at 129, 129, such as "3 East, 2 North", with West and South in the other directions. The preview, the editor, and the Join party dialog have the same numbers. On level 8 the game prints the level as 777 in the blocks above block 8, which the editor doesn't.
- **Monster kinds**: kind 10 is the undead and kind 11 demons, from the monster records. MOGATO, ZILWAN, and dispelling use them.
- **Swim**: the skill the game displays is the byte at 192 plus Agility, DIV 10. The editor displays it and doesn't change it.
- **The word at 38**: 1 while the character is in the active party, and not a flag for the maze. It is cleared by a quit in the maze, and set by a quick save, along with the location. The game clears it at the next start. The preview used to take a set flag to mean the character was in town, so it had no map after a quick save.
- **Return to town**: clears the words at 170 and 38, as the game does when a party returns to the castle. The status isn't changed.
- **Join party**: copies the word at 170 and the bytes at 206 to 229 from the member, and clears the word at 38, as the game does when a party picks up a character, except that the game then sets 38. A restart lists the characters whose word at 170 equals the leader's.
- **Priest offsets**: from the code, then confirmed in the game with a Priest and a Bishop, whose spells and points matched their sheets.
- **Open question**: no save from level 4 or below has been read, so bits 12 and 13 of the location are from the code.
- **Special squares and zones**: R-019.

## R-014: Combat fields

The game computes these fields from the rest of the record when a party enters the maze, and an edit of the level, Strength, or Luck left them out of date until then.

- **Source**: `EQUIPCHR` and `ARMORPOW` in the Wizardry I source, and `UTILITIE` procedure 15 in Wizardry V's p-code. The formulas were compared with the records on Wizardry I, II, and III disks and in the Wizardry V round trip. They match every character that had been in the maze since its last change. In Wizardry I and III, the values the editor wrote were compared with the values the game saved after a fight and a stay at the inn, for characters with and without equipment, and they were the same. In Wizardry II, they were the same as the game's after the party entered the maze. A stay at the inn doesn't compute them there (R-016).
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
- **Wizardry V**: confirmed in the game check of 2026-12-22 for the four characters with items from the shop, and for six with items planted on a copy of the disk. An item matches as in Wizardry I to III. An item is usable when its classes include the character's. In a test harness, the editor wrote the same bytes as the game for all twelve.

  | Offset | Field | Rule |
  |--------|-------|------|
  | 130 | To-hit bonus | R-013's formula, plus word 21 of each equipped match, and less 1 for each equipped item that doesn't match |
  | 132 | Armor class | 10, less word 20 of each equipped match, and plus 1 for each equipped item that doesn't match |
  | 134, 135 | Two bonuses, a byte each. Their use isn't known | The sum of the low and high bytes of word 27 of each equipped match |
  | 136 | Healing | The largest word 17 of the usable, uncursed matches, equipped or not, and at least 0. Then each equipped item's negative word 17 is added |
  | 140 | Critical hits | 1 for a Ninja, or with an equipped match that has bit 1 of word 2. 0 after an equipped item that doesn't match |
  | 142 | Swings | The larger of R-013's formula and word 25 of each equipped match. Confirmed for one weapon, with 3 swings instead of 2 |
  | 144, 146 | Damage dice and sides | Words 22 and 23 of the matching weapon, or 2 and 2 without one |
  | 148 | Damage bonus | Strength over 15, plus word 24 of the matching weapon |
  | 150 | Range | Word 28 of the matching weapon, or 0 |
  | 152, 156 | Protection and resistance bits | Words 18 and 19 of every equipped item, and of every usable, uncursed match that isn't equipped |
  | 160 | Monster kinds the weapon is made for | Word 26 of the matching weapon, or 0 |
  | 204 | Body armor's class | Word 20 of the equipped armor, and at least 0 |

- **Wizardry V Ninja**: with nothing equipped, the armor class is 8 less level DIV 2, the damage dice sides are 4 plus 2 for each 8 levels, at most 10, and the range is 1 over level 8. Confirmed at level 9 with nothing equipped, and with Leather Armor, which removes all three.
- **Wizardry V records that differ from the rule**: a normal saved character can have other values. The game applies a cursed or misaligned item twice when it is first equipped, and corrects the fields the next time it computes them. After Uncurse, the fields include the removed item's effects until the party enters the maze. Buying an item doesn't compute them either. The editor doesn't compare the fields with the rule, has no warning for a difference, and writes them only for a character with an edit of the level, Strength, or Luck.
- **Wizardry V item records**: zone 4 of `DRAGON.DATA`, from block 96 of the file, with a record size of 30 bytes. The 136 records are back to back across the blocks, in the code of `ASCII.HUFF`. Each decodes to its length, 58, and 29 words. Verified against the game's shop pages, equipping, and combat fields: type (0; 0 weapon, 1 armor, 2 shield, 3 helm, 4 gauntlets, 5 not equippable, 6 other), alignment (1; 0 any, 1 Good, 2 Neutral, 3 Evil), cursed (2, bit 0), critical hits (2, bit 1), classes (15, a bit for each), healing (17), protection (18), resistance (19), armor class (20), to-hit (21), dice (22), sides (23), damage bonus (24), swings (25), monster kinds (26), the two bonuses (27), and range (28). The item's level (16) is from the code only, and `WizardryItemRecords` doesn't have it.
- **Not written for Wizardry V**:
  - The critical hits (140), for a Ninja with an equipped item that doesn't match, and for a weapon with critical hits in a slot after such an item. Neither was tried in the game.
  - The two bonuses (134 and 135), when a sum is over 100. The code limits each to 100, and no larger sum was tried.
  - The words at 138, 154, and 158. The code clears the last two, and all three were 0 in every record read.
  - The item flags. After an edit of the alignment, bit 2 of an equipped item that doesn't match is left for the game to set.
  - The three words at 162 are a count of kills, displayed as marks, and the word at 168 is a count of deaths, displayed as Rip (R-018). They aren't computed from the other fields.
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
  - The level is at 274: 11 for "10 Down". All four saves are on that level. The rule for the displayed number is from the game's code (R-017). Position text is read-only.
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
- **Status**: read-only. The game starts a new game instead of loading a slot with any status but OK. Afraid, Asleep, Stoned, Dead, and Ashes were each checked with 10 of 10 hit points left, and Paralyzed with 2 of 10. A slot with status OK and 2 of 10 loaded, so the cause is the status and not the hit points. Lost wasn't checked. Restore to health sets the status to OK.
- **Priest spell points**: read-only, and displayed only when a slot has some. No priest spell is in Werdna's record. With 6 points, casting DIOS gave "You can't cast that".
- **Combat fields**: not written after an edit of Strength or Luck. The game computes them again when the player opens camp. In a game loaded from an edited slot, the next save had new saving throws (words 48 and 50), to-hit bonus (174), and damage bonus (188).
- **Messages**: `ASCII.KRN` is 118 blocks of the 2,048-block volume, and `SYSTEM.RELOC` maps them to the sides. Side A doesn't have every block, but it has the index, the Huffman tree `ASCII.HUFF`, and every monster and item name. All 38 image files found with `WERDNA.DATA` also have `ASCII.KRN`, so the editor reads only the save's disk. The format is in `CassoEmuCore/FileTypes/WizardryMessages.h`. The decoder was compared with a separate Python one on the 1,929 messages of side A, with no difference.
- **Picture characters**: the font is `200.CHARSET`, 8 blocks at block 36 of side A, with 8 bytes for each character and the leftmost pixel in the low bit. The item messages use three pictures:

  | Character | Picture | Word | Evidence |
  |-----------|---------|------|----------|
  | 9 | A small "of" | " OF " | Seen on the camp screen, before DIOS, PORFIC, KATINO, HALITO, and BADIOS |
  | 10 | A flask | "POTION" | Seen on the camp screen, items 35 and 36 |
  | 11 | A curled page with lines of text | "SCROLL" | Seen on the camp screen, items 41, 47, and 48 |

  Character 11 was "STAFF" in the editor until 2026-12-22, which was a guess. Items 25, 40, and 71 have the word STAFF in letters, and item 25 is on the same camp screen as two of the pictures. Wizardry I's items with the same spells are "SCROLL/BADIOS", "SCROLL/HALITO", "SCROLL/DILTO", and "SCROLL/BADIAL", and its "STAFF OF MOGREF" and "STAFF/MONTINO" are the two staffs. The pictures for 9, 10, and 11 are drawn a little differently from Wizardry V's (R-010) and have the same meanings. Character 127 is Wizardry V's heart. It is blank in Wizardry IV's font, and no message uses it. The other characters below 32 are the same in both fonts: window borders, arrows, and blanks.
- **Spells**: messages 5001 to 5050 are the spell names, in the order of Wizardry I's spells (words 138 to 144 have the same bits), and all of them are on side A. A `*` before a name marks the first spell of a spell level, and the levels start at the same spells as Wizardry I's. They are the same as Wizardry I's (R-012). Every slot on the test images has the 21 mage spells and no priest spell.
- **Embedded starting record**: made from a free slot, with zeros in place of the leftover text and the bytes from 302. It is used only when the disk has no free slot with at least 999,996 keys.
- **Checked in the game**: edits of the gold, keys, hit points, age, attributes, mage points, and group counts were loaded in Wizardry IV, and its screens had the edited values. Another save from the game after a fight matched its screens.
- **The "Insert SCENARIO Diskette B" prompt**: before the game reads the item names, it writes block 262 of drive 2. When the side B image is write-protected, the write fails and the prompt repeats. A copy of side B with the protection flag cleared works, in drive 2, with side A or the save disk in drive 1. A save disk in drive 2 at that prompt would be written to.
- **Actions checked in the game**: a copy to a free slot and a copy over a saved game both loaded with the source's values. A freed slot started a new game at level 0. Slots restored to health from Paralyzed with 2 of 10 hit points, and from Dead with 0 of 10, both loaded.
- **Not checked in the game**: a maze level other than "10 Down", and a group's text written with an edited count. The text was added to the edit after the check.

## R-017: Wizardry IV maze levels

From the disk data, and compared with screenshots of the game. No other tool's code was read.

- **Verified**:
  - **File**: the 15 levels are in `SCENARIO.DATA`, blocks 413 to 556 of the 2,048-block volume. Its first block is a table of contents like Wizardry I's, and is on side A. The word at 60 is the count of levels, 15. The word at 76 is the size of a record, 1,024 bytes. The word at 92 is the first level's block, 99, counted from the start of the file. So the levels are in volume blocks 512 to 541, two blocks each.
  - **Sides**: side A has `SYSTEM.RELOC` and no level. Sides B to E have the levels and no map, so the save disk's map locates every level. Side F has no level.

    | Levels as stored | Side |
    |------------------|------|
    | 7 to 11 | B |
    | 2 to 6, 15 | C |
    | 1, 13 | D |
    | 12, 14 | E |

  - **Record**: the first 894 bytes are a level in Wizardry I's format, 20 by 20 squares. The sides are 2 bits each, west at 0, south at 120, east at 240, and north at 360, with 0 for open, 1 for a wall, 2 for a door, and 3 for a hidden door. The bytes at 480 are the fight zones, at 560 each square's special number, and at 760 the type of each special number. Bytes 894 to 1023 are zero in all 15.
  - **Level number**: the game displays -1 for stored level 13, -2 for 14, and one less than the stored level for the rest. This is from the p-code of the position display. The game prints the position as "9 East 10 North 10 Down". Casso displays it as "Level 10, 9 east, 10 north", the form of the other games. The four saves are all at stored level 11, "10 Down".
  - **Walls**: the 3D view in the game's screenshots was compared with the decoded walls at 6 positions, all on "10 Down". Five matched in full: 10 East 9 North and 9 East 10 North facing West, 10 East 10 North facing East, and 9 East 9 North and 9 East 5 North facing South. At the sixth, 9 East 9 North facing West, only the top of the view is visible, and that part matched.
  - **Stairs**: a stairs square's data has a level, a north, and an east. For the pairs between stored levels 11 and 5, each destination is a stairs square with the first one as its destination. This confirms the order of the levels, the direction of both coordinates, and type 1 as stairs.
- **Inferred**: type 5 as darkness, type 9 as rock or water, and the fight zones, as in Wizardry I. They weren't compared with the game.
- **Unknown**: when the game uses levels 12 to 15, and why level 15 is nearly a copy of level 5. The walls of levels other than "10 Down" weren't compared with the game's screens. On levels 5, 7, 12, and 15 the two sides of some walls differ, and levels 5, 7, 12, 13, 14, and 15 have open outer edges.
- **A side of another game**: Wizardry V's sides have the same side numbers in the same place. A record is accepted as a level only when it isn't all zeros, no special type is over 12, and the bytes from 894 are zero. With Wizardry V's sides B and D in the folder, the levels were read from Wizardry IV's sides.
- **Compared**: the C++ decode of the real images has the same bytes as a separate Python decode for all 15 levels, and the tooltips of all 6,000 squares match it.

## R-018: Awards and marks

- **Decision**: display the awards of Wizardry I, II, and III, and Wizardry V's marks and deaths, and never write them. A bit with no known meaning is displayed as its letter and its number.
- **Source**: the word at 206 is `AWARDS[4]` in W1 (line 97). The sheet displays a letter for each bit from bit 0, from the string `>!$#&*<?BCPKODG@` (W1 lines 8939 to 8962). The p-code of Wizardry II and III has the same string. Every procedure of the three scenario disks was searched for access to the word.

| Bit | Letter | Meaning | Evidence |
|-----|--------|---------|----------|
| 0 | `>` | The chevron of the Overlord's Honor Guard, for returning the Amulet: Wizardry I completed | Verified: characters with the bit have `">"` on their sheet. W1 line 2500 sets it |
| 5 | `*` | The Star of Llylgamyn, for completing Wizardry III. The party and characters it chooses get it | From the game's code: Wizardry III `SHOPS` procedures 33 and 34. Not seen on a screen or a disk |
| 11 | `K` | Knight of Llylgamyn, one of the five knighthoods granted by the winners of Wizardry II | Verified: a Wizardry II character with bits 0, 11, and 14, set by a direct write to the disk, has `">KG"` on the sheet. Wizardry II `SHOPS` procedure 31 sets it, and the meaning is from that code |
| 13 | `D` | Descendant. The tavern of Wizardry III displays `** ONLY A MEMORY **` for a character without it | Verified: characters with the bit have `"D"` on their sheet, and the game didn't accept one with the word cleared. `ROLLER` procedure 14, the Rite of Passage, sets it |
| 14 | `G` | Keeper of the Holy Staff of Gnilda, for the first character of the party that returned it: Wizardry II completed | Verified on the same sheet as `K`. Wizardry II `SHOPS` procedure 30 sets it, and the meaning is from that code |
| 1, 2, 3, 4, 6, 7, 8, 9, 10, 12, 15 | `!` `$` `#` `&` `<` `?` `B` `C` `P` `O` `@` | Unknown | The letters are in the string. No code in the three games sets or tests the bits |

- **Sign**: Wizardry I and II display the awards only when the word is over 0 as a signed number, so a word with bit 15 set displays nothing there. Wizardry III has no such test. The editor lists the bits either way.
- **Wizardry V**: `CAMP` procedure 9 displays "Marks" from the three words at 162, four decimal digits each with the low digits first, and "Rip" from the word at 168. Marks rises by 1 for each monster the character kills, and Rip by 1 for each death. Marks is verified: in `roundtrip-wiz5`, BRAVO and GOLF have 1 in the word at 162 and "Marks 1" on their sheets, and the rest have 0 in both. Rip was 0 for every character in the bytes and on the sheets, so its offset is from the code.
- **Not found**: where Wizardry V stores the insignia awarded at its end. The editor doesn't display it.

## R-019: Wizardry V special squares and zones

From the records on sides B to I and the p-code of `RUNNER`, `SPECIAL`, and `REWARDS`. The darkness of levels 1 and 2 was compared with the game on 2026-12-22.

**Decision**: the maps have the stairs, darkness, and one symbol for every other special square, as in Wizardry I to III. Stairs include ladders and ropes. The monster lairs and the squares without teleports aren't drawn, since their meaning is from the code only.

The table of special squares is a record of 752 bytes from physical block 137 of each level's side, the block after the level's record. It has 96 entries, in an array for each field, low bits first:

| Bytes | Field |
|-------|-------|
| 0-47 | Type, 4 bits. 0 is an unused entry |
| 48-87 | y in the block, 3 bits, five to a word |
| 88-127 | x in the block, 3 bits, five to a word |
| 128-175 | Block, 4 bits |
| 176-271 | Game flag, 6 bits, two to a word. The game skips an entry whose flag is set |
| 272-463 | A word that depends on the type: a message number, or the variant |
| 464-559 | A byte that depends on the type |
| 560-751 | A word that depends on the type |

A square can have several entries. The map has a square's symbol whether or not its flag is set.

**Verified** from the data of more than one level:

- **Stairs, ladders, ropes, and portals**: type 1, variants 0 to 3. The word at 560 is the destination: x in bits 0 to 2, y in bits 3 to 5, block in bits 6 to 9, and level in bits 10 to 13, with 0 for the castle. Nine pairs of entries on different levels lead to each other's squares: three of stairs, two of ladders, two of ropes, and two of portals. Every stairs, ladder, and rope entry with a destination in the maze is in a pair, and no destination is in rock. The other stairs lead to the castle, and one of them is at 129, 129, where the game's distances start.
- **Elevator**: type 15 with the byte at 464 equal to 0. Levels 2 to 5 each have it at 136, 125, with the range 2 to 5 in the word at 560.
- **Which squares are special**: the pairs above confirm the type, x, y, and block fields. The game's bitmap of special squares has every entry with a type other than 0.
- **Darkness**: the words at 672 (y) and 704 (x) of the level's record, decoded as the zones below. On level 1, the squares at 8 East, 4 to 6 North and 9 to 11 East, 4 North are marked and are dark in the game, with and without a light spell. The squares at 7 East, 4 and 5 North aren't marked and aren't dark. On level 2, the squares at 7 East, 7 to 9 South are marked and dark, and 6 East, 7 and 9 South are neither. That is 13 of 13 squares, and level 2's are at the edge of a block, where the zone ends. By the same decode, levels 4 and 6 also have darkness, and weren't visited. Levels 3, 5, 7, and 8 have none.
- **Light in the dark**: a dark square puts out a light spell, and the light doesn't come back outside the dark. MILWA cast on a dark square costs the spell point and has no effect. LOMILWA wasn't tried.

**Inferred** from the code only:

- **Other ways down**: type 1, variants 4 to 7, are a chute, a shaft, a trapdoor or slide, and a teleport without a message.
- **Other types**: 2 moves or turns the party, 3 is a search or an item, 4 a placed encounter, 6 an event that checks for an item, 7 a message with a change of a wall or door, 8 a message, 9 a trap, 10 a change of a square's walls, 11 a change of a game flag, 12 a puzzle with lettered choices, 13 a riddle, and 14 a pool. For type 15, 1 to 4 at 464 are a message, a change of the block's encounters, a change of the magic in effect, and a square to use an item on.
- **Zones** in the level's record: two words for each block, one with y and one with x, for up to five squares, where 0, 0 is none. A zone is every square reached from them through open sides inside the block. The y words at 544 and x words at 576 are monster lairs, the nearest to a fight zone. Those at 608 and 640 are squares a random teleport doesn't land on.
- **Encounters** in the level's record: bytes 736 to 921 have each block's groups and percentages, a bit for each block where no teleport lands, and the groups.

**Unknown**: type 5. No entry on the disks has it. No type for water was found other than the pools.

## R-016: Checks in the game, 2026-12-22

Each check edited a copy of a disk, ran the game in Casso, and compared the game's screens and its next save with the editor's values. The edits went through the editor's model and its disk write in a test harness. Nobody used the dialogs, so the editor's windows are not part of any result here.

| Game | Release | Result |
|------|---------|--------|
| Wizardry I | version 2.1, 22-JAN-82 | Checked |
| Wizardry II | version PV3S2V1, 10-MAR-82 | Checked |
| Wizardry III | version 4, 4-MAY-83 | Checked |
| Wizardry IV | Apple II, sides A and B | Checked at "10 Down" |
| Wizardry V | Apple II | Checked on maze levels 1 and 2 |

### Wizardry I

- **Edits**: gold, age, hit points, attributes, alignment, status, and level plans to level 3 matched the game's sheets, with the planned spells and points.
- **Passwords**: case is significant. `Kil-7 x` and `MixEd9` were accepted as typed, and `MIXED9` was not accepted for `MixEd9`.
- **Awards**: the first build cleared the word at 206 in Restore, Return to town, and Join party. After the fix, the marks stay on the sheets of the edited characters.
- **Restore and Return to town**: a restored character and a returned one both joined a party in the tavern.
- **Join party**: the character was found in the room with the rest of the group and picked up.
- **Limit of five**: Inspect listed five of the six bodies in one room, and the sixth after a pickup. Bodies on other squares of the room count too.
- **Active party**: saves of one party in the castle and in the maze have the same bytes.
- **Good Ninja**: HAGAR joined a party, fought, used the temple and the shop, equipped an item, and gained a level at the inn.
- **Mixed party**: an Evil character picked up by a Good party fought and returned to the castle.
- **Derived combat values**: the editor's matched the game's after a fight, a stay at the inn, and leaving the game.
- **Name**: a restored character, renamed to `SIR ROBIN #2` in the dialog, joined a party in the tavern under the new name (2027-01-01). A rename on a second disk changed only the bytes of the name.

### Wizardry II

The check used five characters: BART, DIRTY DAN, PIOUS, JOHN PAUL, and MERLA. The files are in `Downloads\Casso\061-test\roundtrip-wiz2b`.

- **Decode**: name, race, class, alignment, status, level, age, gold, experience, hit points, attributes, spell points, and items with equipped marks matched the sheets of all five. The spell books of MERLA and JOHN PAUL matched.
- **Edits**: gold, attributes, age, alignment, hit points, passwords, spells added and removed, and a level plan from 3 to 6 matched the sheets and spell books. After play, the only differences on the disk were the game's changes.
- **Passwords**: stored and compared as typed (R-002). With no password, the prompt appears, and Return alone is accepted.
- **Awards**: a character with bits 0, 11, and 14, set by a direct write to the disk, has `">KG"` on the sheet. The editor lists the same three, and its save didn't change the word (R-018).
- **Return to town, Restore, and Join party**: three returned characters joined a party in the tavern. A restored character and a Dead one, both joined to a square in the maze, were listed by Inspect there and picked up.
- **Dead**: MERLA was saved as Dead with 3 of 4 hit points left. The game displayed 0 and wrote 0 at its next save. The editor now sets 0 (R-004).
- **Derived combat values**: the game computes them when the party enters the maze, and not at the inn. A level and Strength gained at the inn changed them only after the maze. The editor's values matched the game's for all five characters, including one with a level plan.
- **Experience**: the total for the next level at the inn matched the editor's table.
- **When the game writes the roster**: adding a member in the tavern sets the in-maze flag on the disk. A fight and opening camp write nothing. Disband in camp writes the location, experience, hit points, spell points, and 25 weeks of age, and clears the flag. The results of a stay at the inn are written on leaving the game, which also clears the flag.
- **Checked on 2026-12-23, with edits made in the dialogs**: PIOUS, taken from level 6 to 7 in the Level dialog, matched the sheet. At the inn the character stayed at level 7 and needed 11,578 more points, which is the editor's total for level 8. The temple's price for MERLA, Dead at level 3, was 750 gold, and the character was raised. BART and PIOUS fought ogres and trolls, and BADIAL, a spell from the level plan, was accepted.

### Wizardry III

The game needs a write-protected scenario master to make a playable disk.

- **Edits**: a level plan to level 3 matched the sheet, with the spells, the points, and the experience for the next level.
- **Passwords**: typed letters become upper case. `Rune7` stored as typed couldn't be entered, `RUNE7` could, and after the fix a password edited as `Rune7` worked.
- **Awards**: with the word at 206 cleared, the game didn't accept the character. After the fix, restored and returned characters joined a party and fought.
- **Join party**: an Evil character joined to a dead one was picked up by a Good party, walked, and returned to the castle. The tavern didn't accept the same pair.
- **Forbidden pairs**: a Good Thief was accepted in the tavern and entered a fight, and an Evil Lord was picked up and returned to the castle.
- **Derived combat values**: the editor's matched the game's for a character with nothing equipped after a fight, and for one with several items after a fight and a stay at the inn.
- **Not checked**: a fight with a mixed party, a stay at the inn with a forbidden pair, and a character brought from Wizardry I or II.

### Wizardry IV

The results are in R-015: the edits, Copy to slot, Free slot, Restore to health, the status rule, and the write-protected side B.

### Wizardry V

- **Edits**: no value differed on the game's sheets, in the next save, or in the Explorer preview. Characters lowered to levels 1, 3, and 4 and edited in their other fields matched their sheets. A Bishop set to Dead was dead in the game, and the temple raised the character on its second attempt.
- **Spells**: spells the editor added were cast in the game. A Priest's and a Bishop's spells and points matched.
- **Levels**: on 2026-12-23, characters of every class gained 50 levels at the inn, and no gain differed from the editor's rules. The levels were 1 to 9 and 12 to 14, at ages 20 and 60. Every hit point total was in the range from `WizardryLevelRules::GetHpRange`, and every spell point count matched `WizardryLevelRules::GetSpellPoints`. No attribute changed by more than 1 in a level. Attributes rose 96 times and dropped 6 times, where the rules predict 98 and 6. Beyond the one spell guaranteed in each spell level, 36 spells were learned, where the rules predict 32. Experience didn't change. The attributes and learned spells were compared with a script's version of the rules, not the editor's code. No Vitality was 3.
- **Return to town**: the character was in the tavern again, and not in the list of parties to restart. This was checked on levels 1 and 2.
- **Join party**: an Evil character joined to a party with a Good one was on the restart list with it. The restart began in camp with all three, and the party moved in the maze. This was on level 1. On level 2, a character joined in the editor restarted with the party, and DUMAPIC displayed the party's square, 5 East, 9 South.
- **Write-protected side C**: on level 2, opening camp displayed "Please Insert SCENARIO Diskette C" with side C in drive 2, and Return didn't clear it. The image of side C was write-protected. With the write protection off, camp opened at the same square.
- **Classes**: Fighter, Mage, Priest, and Bishop had level plans. A Thief was restored only.

### Never checked

- The password prompt for a character with no password in Wizardry I, III, and V.
- Wizardry V: a level plan for a Samurai, Lord, or Ninja, a level plan for a Thief, an edit to Ashes or Stoned, and maze level 3 and deeper.
- Wizardry IV: status Lost, and Paralyzed with full hit points.

### The dialogs in Casso Explorer, 2026-12-23

- **Wizardry I**: the fields, Clear, Restore, Return to town, Join party, Level up, Spell book, and Undo changes worked with the mouse and with the keyboard alone. An edit of CHUNKY's gold changed two bytes of the image, and a dated backup was beside it.
- **Limit of five**: Join party stopped after a fourth character on BART's square, because the fifth body in the room was CHUNKY's, a Lost character.
- **Active party**: the four members were "In a party" in the preview and the editor, and Return to town moved one to "In town".
- **Wizardry III**: a password typed in lower case became upper case, a change of alignment had the note about the quest, and a character with eight items fit.
- **Wizardry V**: with only side A in the folder, the preview and the Join party dialog had the line about the missing side in place of the map. With every side, both had the map and the party's square. An Evil character joined to a Good party had the note about the tavern.
- **Wizardry IV**: gold and two group counts edited in the dialog changed four bytes, and the game displayed Kobolds (2), Zombies (7), and 4,321 gold. The items, attributes, position, and view matched the preview. Copy to slot, the question before a slot is replaced, Free slot, and Restore to health worked.
- **Fixed after this check**: the access keys, the second Tab stop of a list with a hidden header, a number field that stayed highlighted without the focus, a long note cut off with blank lines above it, a list with no selected row after a click below its rows, and the damage report of a Wizardry V disk saved by an earlier build (the version of the saved image records is now 5).
