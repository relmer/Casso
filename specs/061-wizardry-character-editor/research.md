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
