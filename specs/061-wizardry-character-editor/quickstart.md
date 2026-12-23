# Quickstart: Validating the Character Editor

## Prerequisites

- A Debug build from `scripts/Build.ps1`.
- A copy of a Wizardry I scenario capture in a test folder, never the original. For example, copy `Captures\...\Wizardry I scenario.woz` to `Downloads\Casso\061-test\`.
- Copies of a Wizardry II and a Wizardry III scenario disk. For the game steps, Wizardry II also needs its original boot disk and factory scenario master (research.md R-016), and Wizardry III a write-protected scenario master.
- The Wizardry V test save `Downloads\Casso\061-test\wiz5\Wiz5-ScenarioA-4chars.woz`, copied before use. It has ALPHA (`SECRET1`), BRAVO (none), CHARLIE (`GONE`), and DELTA (deleted, `XYZ`). Put copies of the maze sides B to I in the same folder for the maps.
- A disk with a party left in the maze, and one saved while a party was active.
- A copy of a Wizardry IV side A with at least one saved game, and a copy of side B that isn't write-protected.

## Unit tests

Run `scripts/RunTests.ps1` with a filter for `Wizardry*`, `RosterEdit*`, and `PreviewMaps*`. Tests use synthetic records from `WizardryScenarioBuilder` and a mocked write target. Nothing touches a disk.

## In Casso Explorer

### Wizardry I, II, and III

1. Open the test copy, select `SCENARIO.DATA`, and confirm "Edit characters..." is enabled on the preview's toolbar. The preview has the roster with each character's age, and a map of every maze level.
2. Open the editor. Confirm ARNOLD's password is masked, and that Show reveals `LUNCH`.
3. Clear ARNOLD's password, raise CHUNKY's gold, and choose OK. The preview shows the new gold.
4. Run `CassoCli disk get` for the file on the copy and on the original. Compare them: only the edited bytes differ. A backup of the image, made before the write, is beside it.
5. Write-protect the copy and reselect the file. The button is disabled, with the write-protect tooltip.
6. Tab through the whole dialog with no mouse, and confirm every control is reachable. Do the same in the Level, Spell book, and Join party dialogs.
7. Change two characters and press Esc. The question is "Discard changes to 2 characters?". Press Enter for Keep editing, and confirm the changes are in place. Choose Undo changes on one character, press Esc again, and confirm the count is 1. Choose Discard. The file isn't changed.
8. Choose "Level up..." and drag the slider. The level, hit points, attributes, and new spells change with it. Choose Reroll, then OK. The level and experience in the editor are the plan's.
9. Choose "Spell book...", check a spell, and choose OK. The line under the grid includes the spell.
10. Restore a character in the "Lost" group. It moves to "In town".
11. With a party out in the maze, select a character in town and choose "Join party...". The dialog lists each party with its members and location, and a map with the square marked. A party with five characters in its room is muted, OK is disabled for it, and the line under the list has the reason. Join another party, and confirm that the character moves to "In the maze" and the note states how the game picks the character up. Then choose Return to town.
12. Join a Good character to an Evil party. The note has a warning, and OK is enabled.
13. On the disk saved while a party was active, the members' status in the preview and their group in the editor are "In a party". Return to town is available for them, and Join party has no square to offer for that party.
14. On Wizardry III, type a password in lower case. It appears in upper case. Change an alignment, and confirm the note has the warning about the quest.

### Wizardry V

1. Select `PLAYER.DATA`. The preview has the roster, and a map of each maze level whose disk side is in the folder. The Pascal directory has no warnings for files on the other sides.
2. Open the editor. Confirm that CHARLIE's password is `GONE` and that DELTA is in the "Lost" group.
3. Do steps 7 to 12 above. A Wizardry V party is full at six characters, with no limit for the room.
4. Move the images of the other sides out of the folder. The location of a character in the maze has the level only, and the Join party dialog has a line of text in place of the map.

### Wizardry IV

1. Select `WERDNA.DATA`. The preview lists the saved games, and states how many slots are free. Each saved game has its summoned groups, its position, and the names of its items. With the images of sides B to E in the same folder, a map of each maze level follows, and each saved game's square has the number of its slot.
2. Open the editor. The list has the groups "Saved games" and "Free". Confirm the status can't be edited, and that no Priest row is displayed.
3. Change the gold, the keys, and a group's count. With a count of 1, the monster beside it is in the singular.
4. Choose "Copy to slot..." with a free slot, then with a slot that has a saved game. The second needs a confirmation. Choose "Free slot" on a third slot, which also needs one.
5. Press Esc. The question counts saved games. Choose Keep editing, then OK.
6. Compare the file with the original's, as in step 4 for Wizardry I. Only the edited bytes, the text of a group with a new count, and the copied and freed slots differ.
7. Edit a slot's status outside the editor, or use a save with a status other than OK. Choose "Restore to health". The status is OK, and the hit points left equal the most.
8. On a disk whose `ASCII.KRN` can't be read, items are listed by number, the group counts are disabled, and the note has the reason.

## In the game (Casso)

1. Boot the edited copy. At Gilgamesh's Tavern, add ARNOLD and press Return at the password prompt. ARNOLD joins.
2. Restore a Lost character, boot, and confirm it is listed at the Training Grounds.
3. Return an out character to town, boot, and confirm the roster doesn't show OUT for it.
4. On Wizardry I, II, and III: use Join party to add a town character to a party out in the maze, then take another party to the square. Confirm that Inspect finds the character and that the party picks it up. Record a Wizardry II result in research.md R-016.
5. On Wizardry V: use Join party, boot, and restart the out party. Confirm the character is with it.
6. Compare a character from the Level dialog with the game's character sheet: the level, hit points, attributes, spells, and spell points.
7. On Wizardry IV: load the edited slot, the copied slot, and one restored to health. Confirm the gold, keys, hit points, mage points, and group counts and names on the game's screens, then start a game from a slot that was freed. At the prompt for diskette B, use the copy of side B that isn't write-protected, in drive 2.
