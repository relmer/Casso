# Quickstart: Validating the Ultima Character Editor

## Prerequisites

- A Debug build from `scripts/Build.ps1`.
- A copy of each test disk in research.md, [Test disks the checks need](research.md#test-disks-the-checks-need), in a test folder. Never use an original.
- The results of the checks in research.md. A field whose place on the disk isn't confirmed isn't in the dialog. One whose cap isn't confirmed is limited to the highest value seen on a real save.

## Unit tests

Run `scripts/RunTests.ps1` with a filter for `Ultima*`, `ImageSectorsTarget*`, `RosterEdit*`, and `Wizardry*`. The tests build each disk in memory and use a mocked write target. The Wizardry tests cover the parts that both editors share.

## In Casso Explorer, for every game

1. Select the disk image. Confirm the preview has every field in [data-model.md](data-model.md) for the game, and that "Edit characters..." is enabled.
2. Drag the splitter from the widest pane to the narrowest. At every width, each attribute's value is beside its label, including when the six attributes of Ultima I and II wrap to a second line.
3. Open the editor. Confirm the list, or no list in Ultima I and II, and the fields against the [contract](contracts/character-editor-ui.md).
4. Change every field and choose OK. Confirm the preview has the new values, and that a backup copy is beside the image.
5. Compare the image with the backup copy. Only the bytes of the edited fields differ.
6. Load the disk in the game. Confirm each value on its screens, continue, save, and preview the disk again.
7. Type a value out of range. The field is marked, and OK is disabled.
8. Change two entries, choose Undo changes on one, then press Esc. The question is about the other only.
9. Write-protect the copy. The button is disabled, with the write-protect tooltip.
10. Open the editor, change the image with another program, and choose OK. The message states that the disk changed, and nothing is written.
11. Do steps 3 and 4 again with the keyboard only.

## By game

- **Ultima, 1981**: use a 13-sector image, both `.d13` and `.woz`. Edit the gold only, and confirm that a food with a fraction has the same five bytes as on the original.
- **Ultima I, 1986**: raise the experience past 1,000, and confirm the level. Lower the count of the equipped weapon to 0, and confirm that the weapon becomes "Hands". Preview the game disk, and confirm it has no button.
- **Ultima II**: change each count, and confirm the game's inventory.
- **Ultima III**: revive a dead party (user story 1). Edit a member, disperse the party in the game, and confirm the roster has the edit. Add and remove a member. Preview a disk with a roster and no party.
- **Ultima IV**: edit a virtue, a stone, a rune, and an item. Check Avatar in a virtue without its rune, and confirm the warning. Raise the level of a member, and confirm that Lord British doesn't change it again. Add a companion.
- **Ultima V**: edit a character outside the party, and confirm the edit after that character joins.

## The party and the safe place

1. In Ultima III, IV, and V, select "Party". The stores are at the right, and the size of the dialog doesn't change.
2. On a disk with a stranded party, choose "Move to a safe place" and OK. The game resumes at the place in research.md, on foot. Move, enter the castle, exit it, and save.
3. In Ultima I and II, "Move to a safe place" is on the character's page. Repeat step 2 there.

## The Wizardry editor

Open a copy of a Wizardry I and a Wizardry IV disk, edit a field in each, and choose OK. Compare each dialog with a build from before the shared parts moved.
