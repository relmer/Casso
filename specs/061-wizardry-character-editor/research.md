# Research: Wizardry Character Editor

Sources:

- **W1** Wizardry I Pascal source, `Downloads\Casso\wizardry\source\WizardryCode\Wiz1WizardryPascal.txt`. Line numbers below are that file's.
- **W2** Knight of Diamonds player's guide, [mocagh.org/sir-tech/wiz2-manual.pdf](https://mocagh.org/sir-tech/wiz2-manual.pdf).
- **W3** Legacy of Llylgamyn manual, [mocagh.org/sir-tech/wiz3-manual.pdf](https://mocagh.org/sir-tech/wiz3-manual.pdf).
- **W5** Heart of the Maelstrom "What's New", [archive.org](https://archive.org/download/adoc_heart_of_maelstrom_whats_new/heart_of_maelstrom_whats_new.pdf).
- The full Wizardry I, Wizardry V, and trilogy manuals exceed the fetch size limit and were not read.
- Captures of the Wizardry I and II scenario disks in `Downloads\Apple II Disks\Captures`.

## R-001: Character record layout

- **Decision**: Use the `TCHAR` record from W1 (lines 58 to 100). It has the name, the password, `INMAZE`, race, class, age in weeks (offset 38), status (40), alignment (42), and the six attributes packed 0 to 18. Next come the luck and skill bits, gold (three words), the eight possessions, experience, the highest level, the level, hit points left and most, the spells, and derived combat fields. `LOSTXYL` (offset 200) has x, y, level, and a fourth word.
- **Rationale**: The offsets match `WizardryScenario`'s constants and the bytes read from both captures.
- **Alternatives considered**: Reverse engineering from captures alone. Rejected, because the source is exact.

## R-002: Passwords

- **Decision**: Plain Pascal `STRING[15]` at offset 16, with no encoding. The password accepts up to 15 of any key the game reads, case as typed (W1 `GETPASS`, line 7425). An empty password means no prompt.
- **Rationale**: Captured disks show plain text (`LUNCH`, `JUXT`, `RENEE'`). W3 tells players who forget a password to mail the disk to Sir-Tech for "password deletion", so a Clear button matches the vendor's fix.
- **Spec change**: FR-006 no longer forces upper case. It accepts printable ASCII and keeps the case.

## R-003: Class and alignment

- **Decision**: W1 `GTCHGLST` (line 7452): Fighter and Mage any; Priest not Neutral; Thief not Good; Bishop not Neutral; Samurai not Evil; Lord Good; Ninja Evil. The attribute minimums there apply only when changing class, so editing attributes on a fixed class doesn't need them.
- **Party mixing**: Gilgamesh's Tavern doesn't accept a Good and an Evil character in one party (W1 line 6734, "BAD ALIGNMENT"). An alignment edit can break a party that is out together, so the dialog warns when the edited character's party mixes Good and Evil.
- **Items**: An item equips only when it is unaligned or matches the character (W1 line 1184). The warning lists equipped items whose alignment doesn't match.
- **Wizardry III**: Each character chooses an alignment at the Rite of Passage, and the manual states the quest hinges on it (W3). Changing alignment there changes which parts of the dungeon the character can reach, so the Wizardry III warning states it.

## R-004: Status, Lost, and deleting

- **Decision**: Status order OK, Afraid, Asleep, Paralyzed, Stoned, Dead, Ashes, Lost (W1 line 45). Deleting at the Training Grounds sets Lost and clears `INMAZE`, and changes nothing else (W1 `LOSECHAR`, line 7983). A failed Ashes resurrection, solid rock teleport, and death of old age also set Lost.
- **Rationale**: The rest of the record is intact, so restoring status restores the character. A new character may overwrite a Lost slot; once it does, the old character is gone.
- **Restore rule**: A restored character gets status OK, the in-maze flag clear, and the location zeroed. Hit points left are set to 1 when they are 0, since death of old age zeroes them (W1 line 7164).

## R-005: Out in the maze

- **Decision**: The game treats a character as out when `INMAZE` is set or `LOSTXYL` is non-zero (W1 lines 1671, 6729, 7960). Every rule below follows from that.
  - Dead party in the maze: status at least Dead, `INMAZE` clear, gold halved, and the location set to the square, or to −1, −1, −1 (unreachable) at random by depth (W1 `BADSTUFF`, line 2303).
  - Wizardry I camp disband: `INMAZE` clear, the location set, and age plus 25 weeks (W1 line 9191).
  - Body pickup: a party in the maze picks up characters whose location matches its square (W1 `LOOKLOST`, `PICKUP`, line 2640). Then the location is cleared and `INMAZE` is set.
  - Wizardry II's newer release and Wizardry V add a quit in the maze and "Restart an 'Out' party". Restart picks a leader and lists every character on the leader's square (W2, W5).
- **Return to town**: Clear `INMAZE` and all four `LOSTXYL` words. This makes the character "in the morgue" or in town by the game's test (W1 `KANDILOC`, line 636).
- **Join party**: Copy the chosen out member's `LOSTXYL` and `INMAZE` to the character. For games with a restart, the character is then listed for that party's restart. For Wizardry I, which has no restart, the character joins the group of bodies, so the next party to reach the square picks it up with the rest. The dialog note states which applies.
- **To verify in the game**: Whether the Apple II Wizardry II and III have the restart (the W2 guide covers a newer release). Whether a restart checks anything besides the square. Both go in [quickstart.md](quickstart.md).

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
- **Not known yet**: the in-maze flag and maze location. A party leaving the castle needs a Magic Word from the sheet in the game box, so an out party wasn't made.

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
- **Not taken from the source**: the Wizardry II and III rules are assumed to match. The Level dialog applies the hit points from the plan's final Vitality, where the game rolls them after each level's attribute changes; for one level at a time, as the inn gains them, the two are the same.

## R-012: Spell table

- **Decision**: a table in the codec, one per game, with each spell's index in `SPELLSKN`, name, meaning, kind, level, roll, effect, target, and where it can be cast. Names and levels come from the W1 constants (W1 line 3693) and the manuals; rolls and effects from the casting code in W1, `CASTASPE` and its callers.
- **Rationale**: the names and numbers are facts of the game. No text from the manuals is copied: the meanings and effects are written in plain words.
- **Wizardry V**: its spell list differs. Its table and its `PLAYER.DATA` offsets for spells known and spell points are confirmed from a save before its spell displays are enabled.
