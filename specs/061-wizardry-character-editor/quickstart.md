# Quickstart: Validating the Character Editor

## Prerequisites

- A Debug build from `scripts/Build.ps1`.
- A copy of a Wizardry I scenario capture in a test folder, never the original. For example, copy `Captures\...\Wizardry I scenario.woz` to `Downloads\Casso\061-test\`.
- A Wizardry II capture copy for the restart check.
- The Wizardry V test save `Downloads\Casso\061-test\wiz5\Wiz5-ScenarioA-4chars.woz`, copied before use. It has ALPHA (`SECRET1`), BRAVO (none), CHARLIE (`GONE`), and DELTA (deleted, `XYZ`).
- A copy of a Wizardry IV side A with at least one saved game.

## Unit tests

Run `scripts/RunTests.ps1` with a filter for `Wizardry*` and `RosterEdit*`. Tests use synthetic records from `WizardryScenarioBuilder` and a mocked write target. Nothing touches a disk.

## In Casso Explorer

1. Open the test copy, select `SCENARIO.DATA`, and confirm "Edit characters..." is enabled.
2. Open the editor. Confirm ARNOLD's password is masked, and that Show reveals `LUNCH`.
3. Clear ARNOLD's password, raise CHUNKY's gold, and choose OK. The preview shows the new gold.
4. Run `CassoCli disk get` for the file on the copy and on the original. Compare them: only the edited bytes differ.
5. Write-protect the copy and reselect the file. The button is disabled, with the write-protect tooltip.
6. Tab through the whole dialog with no mouse, and confirm every control is reachable.

Then, on the Wizardry IV copy:

1. Select `WERDNA.DATA`. The preview lists the saved games, and states how many slots are free.
2. Open the editor. Confirm the status can't be edited, and that no Priest row is displayed. Change the gold, the keys, and a group's count, copy the slot to a free one, and choose OK.
3. Compare the file with the original's, as in step 4 above. Only the edited bytes and the target slot differ.

## In the game (Casso)

1. Boot the edited copy. At Gilgamesh's Tavern, add ARNOLD and press Return at the password prompt. ARNOLD joins.
2. Restore a Lost character, boot, and confirm it is listed at the Training Grounds.
3. Return an out character to town, boot, and confirm the roster doesn't show OUT for it.
4. On Wizardry II: use Join party to add a town character to a party out in the maze, then take another party to the square. Confirm it picks up the character. Record the result in research.md R-005.
5. On Wizardry IV: load the edited slot and the copied slot. Confirm the gold, keys, hit points, mage points, and group counts on the game's screens, then start a game from a slot that was freed. Record the result in research.md R-015.
