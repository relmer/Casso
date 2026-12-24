# Tasks: Wizardry Character Editor

**Input**: Design documents from `/specs/061-wizardry-character-editor/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/character-editor-ui.md](contracts/character-editor-ui.md), [quickstart.md](quickstart.md)

**Tests**: Required by constitution principle II. Every task that adds logic has a test task before it.

**Rules**: Read `.github/copilot-instructions.md` before writing code. Build with `scripts/Build.ps1`, and run tests with `scripts/RunTests.ps1`. Add new files to `CassoEmuCore/CassoEmuCore.vcxproj` and `UnitTest/UnitTest.vcxproj`, with their `.filters` entries. This feature has no GitHub issue, so commits have no `Refs` line.

## Phase 1: Setup

- [x] T001 Add empty `WizardryCharacter.h`/`.cpp` to `CassoEmuCore/FileTypes/`, `RosterEditSession.h`/`.cpp` and `IRosterWriteTarget.h` to `CassoEmuCore/CassoExplorer/Model/`, and `WizardryCharacterDialog.h`/`.cpp` to `CassoEmuCore/CassoExplorer/`, registered in `CassoEmuCore/CassoEmuCore.vcxproj` and its filters
- [x] T002 [P] Add empty `UnitTest/FileTypes/WizardryCharacterTests.cpp` and `UnitTest/CassoExplorer/RosterEditSessionTests.cpp`, registered in `UnitTest/UnitTest.vcxproj` and its filters

## Phase 2: Foundational (record codec and in-place write)

These tasks block every story.

- [x] T003 [P] Write tests in `UnitTest/FileTypes/WizardryCharacterTests.cpp`, using `UnitTest/FileTypes/WizardryScenarioBuilder.h` and a synthetic 246-byte Wizardry V record built from the R-010 values (ALPHA: attributes 16, 8, 5, 8, 8, 9; password `SECRET1`). Cover decode of every field in data-model.md, an encode round trip, and an encode that changes one field and leaves every other byte of the 208-byte record identical. Also cover an attribute encode that keeps the other bits of each packed word
- [x] T004 Implement `WizardryCharacter` decode and encode in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`, with a layout per game:
  - Wizardry I to III, 208 bytes (research.md R-001): name 0, password 16, in-maze 32, race 34, class 36, age 38, status 40, alignment 42, attributes 44, gold 52, item count 58, items 60, experience 124, highest level 130, level 132, hit points 134 and 136, location 200.
  - Wizardry V, 246 bytes (R-010): name 0, password 16, race 32, class 34, alignment 36, status 40, age 42, attributes 44, gold 52, item count 58, items 60, experience 92, level 100, hit points 102 and 104. T069 added the maze fields.
  - Convert a new password on encode as the game reads it from the keyboard. T086 corrected this to Wizardry III and V.
  - Share `WizardryScenario::ReadWord`, `ReadString`, and `ReadAmount`, and add matching write helpers there
- [x] T005 [P] Write rule tests in `UnitTest/FileTypes/WizardryCharacterTests.cpp`:
  - The alignments allowed per class: "Fighter and Mage any; Priest not Neutral; Thief not Good; Bishop not Neutral; Samurai not Evil; Lord Good; Ninja Evil".
  - The ranges: password "0 to 15 printable ASCII characters"; attributes "3 to 18 each"; age "years 14 to 99"; gold and experience "0 to 999,999,999,999"; level "1 to 9,999"; hit points most "1 to 9,999", hit points left "0 to hpMost"
- [x] T006 Implement the rules as `WizardryCharacter` static members in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`: `IsAlignmentAllowed`, `GetAllowedAlignments`, and the range constants
- [x] T007 [P] Write tests in `UnitTest/EmuTests/PascalVolumeTests.cpp` for `PascalVolume::RewriteInPlace`:
  - A same-size rewrite changes only the file's blocks, and the directory bytes are identical.
  - A size mismatch fails with `E_INVALIDARG`, and a missing file fails with `HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND)`.
  - A full volume with no free blocks succeeds
- [x] T008 Implement `PascalVolume::RewriteInPlace (const FilePath &, std::span<const Byte>, vector<Byte> & outBuffer)` in `CassoEmuCore/Machines/Apple2/Common/PascalVolume.cpp` (research.md R-008)
- [x] T009 [P] Write tests in `UnitTest/CassoExplorer/DiskOperationsTests.cpp` for `DiskOperations::RewriteFile`, with the mocked file I/O that the file's other tests use. Cover success through `CommitEdit`, a refused commit with the image unmodified, and a non-Pascal volume rejected
- [x] T010 Implement `DiskOperations::RewriteFile (imagePath, name, bytes)` in `CassoEmuCore/CassoExplorer/Model/DiskOperations.cpp`. It opens the volume, calls `RewriteInPlace`, and calls `CommitEdit`, following `WritePayload`
- [x] T011 Define `IRosterWriteTarget` in `CassoEmuCore/CassoExplorer/Model/IRosterWriteTarget.h`, with `IsSameFile (std::span<const Byte>)` and `Write (std::span<const Byte>) -> Outcome`, per data-model.md
- [x] T012 Commit Phase 2

## Phase 3: User Story 1, recover or clear a password (P1) 🎯 MVP

**Goal**: Show a masked password, reveal it, clear it, or change it, and write the change.

**Independent Test**: The quickstart.md Explorer steps 1 to 4 and game step 1.

- [x] T013 [P] [US1] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp`:
  - Open from file bytes.
  - Edit, clear, and set a password.
  - `CanCommit` false with no change.
  - `BuildBytes` is the same size and differs only in the password bytes.
  - A stale file through a mock `IRosterWriteTarget` causes no write.
  - A failed write is reported
- [x] T014 [US1] Implement `RosterEditSession` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`: open, the per-character edits (`CharacterEdit` with `original`, `edited`, `IsChanged`, `Validate`), `CanCommit`, `BuildBytes`, and `Commit (IRosterWriteTarget &)` (FR-012, FR-018, FR-021, FR-022)
- [x] T015 [US1] Build `WizardryCharacterDialog` in `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`, on `DxuiDialogWindow` and following `AppleFilePropertiesDialog`:
  - The character list, the read-only race and class, and the password row (masked edit, Show check box, Clear button), per contracts/character-editor-ui.md.
  - OK, Cancel, Enter, and Esc
- [x] T016 [US1] Add an editable-roster indicator to the decoded file in `CassoEmuCore/FileTypes/DecodedFile.h`, set by `WizardryScenario::Decode` and by `WizardryRoster::Decode` for `PLAYER.DATA`. Add the "Edit characters..." button to `CassoEmuCore/CassoExplorer/Window/Panes/Preview/PreviewTextView.cpp`, shown only when the decoded file has that indicator
- [x] T017 [US1] Add `ExplorerProperties::ShowWizardryCharacters` in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerProperties.cpp`:
  - Read the file and open the dialog.
  - Implement `IRosterWriteTarget` over `DiskOperations::RewriteFile`.
  - Decode the preview again after a successful write (FR-020)
- [x] T018 [US1] Commit Phase 3

## Phase 4: User Story 2, edit a character's stats (P2)

**Goal**: Edit status, alignment, level, hit points, age, gold, experience, and attributes, with validation and warnings.

**Independent Test**: The spec's User Story 2 acceptance scenarios, run through the model tests and in Explorer.

- [x] T019 [P] [US2] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp`:
  - Each field's range is invalid at its bounds plus one.
  - Lost is offered only for a Lost character.
  - The alignment list is limited by class.
  - The highest level is raised with the level.
  - Age keeps the weeks past the year.
  - A warning appears for an equipped item whose alignment doesn't match, and for an out party that would mix Good and Evil.
  - The Wizardry III alignment warning appears (FR-009).
  - The alignment on the disk is valid for any class (T088)
- [x] T020 [US2] Add the field edits, validation messages, and `GetWarnings` to `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` (FR-004, FR-007 to FR-013, FR-017)
- [x] T021 [US2] Add the status, alignment, hit point, age, gold, and attribute rows, the level and experience (read-only since T052), and the note area for warnings, to `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`. Show invalid fields in red, and disable OK while any field is invalid
- [x] T022 [US2] Commit Phase 4

## Phase 5: User Story 3, bring back a lost or deleted character (P2)

**Goal**: List Lost records with a name, and restore one.

**Independent Test**: quickstart.md game step 2.

- [x] T023 [P] [US3] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp`:
  - Lost records with a name are in the lost group. Lost records with an empty name, and Wizardry V `UNSET` slots, are skipped.
  - `Restore` sets status OK, clears the in-maze flag, zeroes the location, and sets hit points left to 1 when they are 0 (research.md R-004)
- [x] T024 [US3] Implement the lost group and `Restore` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`
- [x] T025 [US3] Add the "Lost characters" group and the Restore button to `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`
- [x] T026 [US3] Commit Phase 5

## Phase 6: User Story 4, rescue a character from the maze (P3)

**Goal**: Return to town, and Join party.

**Independent Test**: quickstart.md game steps 3 and 4.

- [x] T027 [P] [US4] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp`:
  - `ReturnToTown` clears the in-maze flag and the three location words. The word at 206 is the awards, and isn't written.
  - `JoinParty` copies the in-maze flag and the location from the chosen member.
  - Join party is disabled with no member out, or when the party is full: five characters in the room in Wizardry I, II, and III (T100), or six in Wizardry V.
  - The note text depends on the game (FR-014, FR-015).
  - Both actions are disabled for Wizardry V (R-010) until T070
- [x] T028 [US4] Implement `ReturnToTown`, `JoinParty`, and `outMembers` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` (research.md R-005)
- [x] T029 [US4] Add the Location row, the Return to town button, and the Join party... button to `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`. The button opens the dialog from T077
- [x] T030 [US4] Run quickstart.md game step 4 on a Wizardry II copy. Record whether the Apple II release has the restart, in `specs/061-wizardry-character-editor/research.md` R-005, and adjust the note text in T028. T087 corrected the note from the game's p-code, which has no restart. Done on 2026-12-22 with version PV3S2V1: Inspect found the joined characters and the party picked them up (R-016). The fight after the edit, the stay at the inn for a character with a level plan, and the Dead character at the temple were checked on 2026-12-23
- [x] T031 [US4] Commit Phase 6

## Phase 7: User Story 5, know when editing is not possible (P3)

**Goal**: Disable the button, with a tooltip stating the reason.

**Independent Test**: quickstart.md Explorer step 5.

- [x] T032 [P] [US5] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp` for a pure `GetEditBlockReason (isImage, isWriteProtected, isLink, characterCount)` that returns the tooltip strings from contracts/character-editor-ui.md
- [x] T033 [US5] Implement `GetEditBlockReason` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`. Wire it to the button state and tooltip in `CassoEmuCore/CassoExplorer/Window/Panes/Preview/PreviewTextView.cpp`, from `CassoExplorerBrowser::IsImageLocation`, `IsWriteProtected`, and the drive source
- [x] T034 [US5] Commit Phase 7

## Phase 8: Polish

- [x] T035 Show the owner every new UI string: the button, tooltips, dialog labels, notes, and messages, and apply the changes before the first push. Approved on 2026-12-23
- [x] T036 Walk the whole dialog with Tab, Shift+Tab, the access keys, Enter, and Esc, with no mouse, in a Debug build (FR-023). Done on 2026-12-23. The access keys didn't work, because Alt wasn't passed to the dialog, and are fixed for every dialog in `Dxui/Window/DxuiDialogController.cpp`. A list with a hidden header took two Tab stops, and now takes one
- [x] T037 Run every quickstart.md step on copies of the disks for each game. Done on 2026-12-22 for the game steps and on 2026-12-23 for the Explorer steps (R-016). Not seen on screen: the tooltip of the disabled "Edit characters..." button, whose text has a unit test, and the Wizardry IV disk with an unreadable `ASCII.KRN`
- [x] T038 [P] Add a CHANGELOG.md entry. The entries are in the Unreleased section, and match the UI text approved in T035
- [x] T039 Run `scripts/CheckStyle.ps1 -Mode Tree`, the analysis build, and the full unit tests, then commit

## Phase 9: User Story 8, undo changes to one character (P3)

- [x] T040 [US8] Add `RosterEditSession::UndoChanges` and the Undo changes button, Alt+U, enabled when the character has unsaved changes, with a test in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp` (FR-034)
- [x] T041 Save a backup copy of the image before the first write, in `ImageRosterTarget` in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerProperties.cpp` (FR-035)
- [x] T042 Commit Phase 9

## Phase 10: Level rules and spell table (foundation for US6 and US7)

- [x] T043 [P] Write tests in `UnitTest/FileTypes/WizardryLevelRulesTests.cpp` for the experience needed for each level from a synthetic `ZEXP` table, including past level 13; the hit point range for each class and vitality, with the Samurai's extra roll and the old-most-plus-1 floor; spell points for each casting class at several levels; and swings and the to-hit bonus (R-011)
- [x] T044 Implement `WizardryLevelRules` in `CassoEmuCore/FileTypes/WizardryLevelRules.cpp`: read `ZEXP` through `WizardryScenario`, and the functions T043 tests
- [x] T045 [P] Write the Wizardry I spell table in `CassoEmuCore/FileTypes/WizardrySpells.cpp`, and tests that every spell's index falls in its spell level's range (R-012)
- [x] T046 Decode `SPELLSKN`, `MAGESP`, and `PRIESTSP` in `WizardryCharacter`, with round-trip tests that leave every other byte of the record identical
- [x] T047 Find the disarm, identify, and dispel formulas in W1 and record them in research.md R-011
- [x] T048 Commit Phase 10

## Phase 11: User Story 6, level a character up or down (P2)

- [x] T049 [P] [US6] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp` for `BuildLevelPlan (edit, experience)` and `ApplyLevelPlan`: level from experience, the hit point range and default, spell points, new spells, the highest level kept on a lower level, hit points left limited, attribute rolls per level gained that repeat for the same slider position, removal of those rolls, declines below the starting level, overrides, and the Vitality floor (FR-025 to FR-029). T078 replaced the choice of new spells with the game's rolls
- [x] T050 [US6] Implement `LevelPlan`, `BuildLevelPlan`, and `ApplyLevelPlan` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`
- [x] T051 [US6] Build `WizardryLevelDialog` in `CassoEmuCore/CassoExplorer/WizardryLevelDialog.cpp`: the experience slider, level, hit point range and value, spell points, the new spells, the attributes with +n and -n changes in the theme's good and bad colors and an override for each, and Reroll, keyboard accessible
- [x] T052 [US6] Make level and experience read-only in `WizardryCharacterDialog`, beside a "Level up..." button, and remove the level spinner
- [x] T053 [US6] Run a level change on a copy of the Wizardry I capture and compare the game's character screen (SC-007). Two characters raised to level 3 matched on 2026-12-22 (R-016)
- [x] T054 [US6] Commit Phase 11

## Phase 12: User Story 7, see spells and class abilities (P3)

- [x] T055 [P] [US7] Write tests for the session's spell point lines, known spells, Spell book checks, swings, and abilities text (FR-030 to FR-033)
- [x] T056 [US7] Add the Mage and Priest spell point lines, the line of known spells, swings per round, and class abilities to `WizardryCharacterDialog`
- [x] T057 [US7] Build `WizardrySpellBookDialog` in `CassoEmuCore/CassoExplorer/WizardrySpellBookDialog.cpp`: every spell of the game with all details and a check for each known spell
- [x] T058 [US7] Commit Phase 12

## Phase 13: Wizardry V levels, spells, and abilities

- [x] T059 [P] Write tests in `UnitTest/FileTypes/WizardryCharacterTests.cpp` for Wizardry V's spells known, spell points of a byte each, and highest level, with BRAVO's record and a check that every other byte is identical (R-013)
- [x] T060 Decode and encode those fields in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`
- [x] T061 [P] Write Wizardry V's spell table and spell level ranges in `CassoEmuCore/FileTypes/WizardrySpells.cpp`, and tests of the ranges and of spells by bit
- [x] T062 Read a file's blocks through `SYSTEM.RELOC` in `CassoEmuCore/FileTypes/WizardryVolume.cpp`, and the experience table through the header of `DRAGON.DATA` in `WizardryLevelRules`, with tests on a synthetic disk
- [x] T063 Add Wizardry V's hit dice, spell points, swings, and abilities to `WizardryLevelRules`, with tests
- [x] T064 [US6] Add Wizardry V's spell learning and attribute changes to `WizardryLevelPlanner`, with tests that use a fixed sequence of rolls
- [x] T065 [US6] Pass the disk's sectors to `RosterEditSession`, and enable the Level dialog, spell grid, and Spell book for Wizardry V
- [x] T067 [P] Replace the rolls and effects in Wizardry V's spell table in `CassoEmuCore/FileTypes/WizardrySpells.cpp` with the casting code's, in the terms of the Wizardry I to III table, with tests (R-013)
- [x] T068 [P] Add the to-hit bonus, identify, dispel, and critical hit lines for Wizardry V to `CassoEmuCore/FileTypes/WizardryLevelRules.cpp`, with a test of each formula
- [x] T069 [US4] Decode and encode Wizardry V's maze location, saved counters, and active party's flag in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`, with a check that every other byte is identical
- [x] T070 [US4] Enable Return to town and Join party for Wizardry V in `RosterEditSession`, with tests of the bytes written
- [x] T071 [US4] Find a party saved by a quick save in `CassoEmuCore/FileTypes/WizardryRoster.cpp`, with a test
- [x] T072 [US6] Lower a Wizardry V level by the game's drain rule in `WizardryLevelPlanner`, and set the word at 98 to the level whenever it changes, with tests
- [x] T074 [P] Read Wizardry V's block origins in `CassoEmuCore/FileTypes/WizardryMaze.cpp`, with the place of a square, walls without wrapping, block clusters, and the text of a location, with tests on level 1's and level 8's origins (R-013)
- [x] T075 Draw every maze level in the preview, in `CassoEmuCore/FileTypes/WizardryScenario.cpp` for Wizardry I to III and `CassoEmuCore/FileTypes/WizardryRoster.cpp` for Wizardry V, with tests
- [x] T076 [US4] List the parties out in the maze and make the map of a party's level in `RosterEditSession`, with tests
- [x] T077 [US4] Build `WizardryJoinDialog` in `CassoEmuCore/CassoExplorer/WizardryJoinDialog.cpp` in place of the Join party menu
- [x] T078 [US6] Learn spells by the game's rolls for every game in `WizardryLevelPlanner`, and make the Level dialog's list of new spells read-only (FR-028), with tests that use a fixed sequence of rolls
- [x] T079 [P] [US7] Correct Wizardry V's identify line and add the Swim line in `CassoEmuCore/FileTypes/WizardryLevelRules.cpp`, with tests
- [x] T080 [US6] Add the instructions and the line beside Reroll to `CassoEmuCore/CassoExplorer/WizardryLevelDialog.cpp` (FR-025, FR-028)
- [x] T081 [US2] Add the line under the status in `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`. The text is in `WizardryCharacterText`. Add tests (FR-007)
- [x] T082 [US3] Apply the restore rule when a Lost character gets a living status, and split the list by edited status, in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`. Test the bytes written (FR-007a)
- [x] T083 Decode only the tracks a maze side needs with `VolumeImage::LoadTracks`, and store the sides in `CassoEmuCore/FileTypes/WizardrySideCache.cpp`. Add tests (FR-036)
- [x] T084 Decode the maze sides on a background thread in `CassoEmuCore/CassoExplorer/Browser/Preview/DiskImagePreviewer.cpp`, and draw the maps faster in `CassoEmuCore/FileTypes/WizardryScenario.cpp`. The save summary skips the maps (FR-036)
- [x] T085 Preview a Wizardry disk's text first, and draw its maps on a background thread in `CassoEmuCore/CassoExplorer/Browser/Preview/PreviewMaps.cpp`. Add each level's maps to the preview as they arrive. Add tests (FR-036)
- [x] T086 [US1] Convert a new password as Wizardry III and V read it, in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`, and show the converted text in the dialog as the user types. Add tests (FR-006)
- [x] T087 [US4] Correct the Join party note for Wizardry II and III in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with a test for each game (FR-015)
- [x] T088 [US2] Accept the alignment on the disk for any class, and offer it with the class's alignments, in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`. Add tests (FR-008)
- [x] T089 [US2] Write the combat fields after an edit of the level, Strength, or Luck, in `CassoEmuCore/FileTypes/WizardryCombatFields.cpp`. Test them against records the games wrote (FR-037)
- [x] T090 [US2] Ask before discarding unsaved changes in `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`. Test the count and the question (FR-019)
- [x] T091 [P] Show the age in the Wizardry I to III roster in `CassoEmuCore/FileTypes/WizardryScenario.cpp`, with tests (FR-038)
- [x] T092 [P] End long status bar text before the zoom slider in `Dxui/Widgets/DxuiStatusBar.cpp`, with a test
- [x] T093 [P] Accept directory entries for files on another side of the disk in `CassoEmuCore/Machines/Apple2/Common/PascalVolume.cpp`, and report invalid entries once with their count. Add tests
- [x] T094 [P] Move the large locals in `UnitTest/CassoExplorer/PreviewMapsTests.cpp` to the heap for the code analysis build, and match the toolbar's "Edit characters..." text to FR-001
- [x] T095 [US9] Decode and encode a Wizardry IV save slot in `CassoEmuCore/FileTypes/WizardrySaveSlot.cpp`, with a test of each field's bytes and of the starting record (R-015)
- [x] T096 [US9] List the summoned groups, the position, and the count of free slots in `CassoEmuCore/FileTypes/WizardryRoster.cpp`, and enable the button for `WERDNA.DATA`. Add tests (FR-039, FR-040)
- [x] T097 [US9] Edit, validate, heal, copy, and free slots in `CassoEmuCore/CassoExplorer/Model/WizardrySlotSession.cpp`, with tests of the bytes written (FR-041 to FR-045)
- [x] T098 [US9] Build `WizardrySlotDialog` and `WizardrySlotCopyDialog` in `CassoEmuCore/CassoExplorer/`, and open them from `ExplorerProperties` (FR-040 to FR-044)
- [x] T099 [US9] Edit, copy, and free Wizardry IV slots on a copy of a disk, load them in the game, and compare its screens with the editor (R-015). Run on 2026-12-22, along with Restore to health. T112 has the checks that weren't part of it
- [x] T100 [US4] Decline Join party in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` when the room has five characters that Inspect would list, with the room from `WizardryScenario::FindRoom`. Add tests for Wizardry I, II, and III (FR-015a)
- [x] T101 [US4] Warn when Join party mixes Good and Evil, in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with tests (FR-009)
- [x] T102 [US4] Display "In a party" for the in-maze flag with no maze level, in the preview, the location and its tooltip, and the list groups, with tests (FR-015b)
- [x] T103 [US9] Make the status read-only in `CassoEmuCore/CassoExplorer/WizardrySlotDialog.cpp`, and remove the status edit from `CassoEmuCore/CassoExplorer/Model/WizardrySlotSession.cpp` (FR-041)
- [x] T104 [US9] Separate a game saved at level 0 from a free slot in `CassoEmuCore/FileTypes/WizardrySaveSlot.cpp`, and list it in the preview and the editor. Add tests of the listing, the copy question, and Free slot (FR-039, FR-040, FR-043, FR-044)
- [x] T105 [US9] Make Wizardry IV's priest spell points read-only, and display them only for a slot with some, with a test (FR-041)
- [x] T106 [US9] Record the results of the Wizardry IV check in the game in `specs/061-wizardry-character-editor/research.md` R-015
- [x] T107 [US9] Match a group's text to an edited count in `CassoEmuCore/CassoExplorer/Model/WizardrySlotSession.cpp`, with tests. T109 has the final design: the text is from the game's message file, and the counts are read-only when that file can't be read (FR-041a)
- [x] T108 [US9] Decode Wizardry IV's `ASCII.KRN` in `CassoEmuCore/FileTypes/WizardryMessages.cpp`, and read a file's blocks on side A in `CassoEmuCore/FileTypes/WizardryVolume.cpp`. Add tests with invented text and damaged data (R-015)
- [x] T109 [US9] Write a group's name from the game's messages with every edited count in `CassoEmuCore/CassoExplorer/Model/WizardrySlotSession.cpp`, and make the counts read-only when the messages can't be read. Remove the copy of a name from another slot. Add tests of both forms, the correction of a wrong name, and a disk with no messages (FR-041a)
- [x] T110 [US9] List Wizardry IV's items by name in the editor and the preview, with tests (FR-039, FR-041)
- [x] T111 [US9] Compare the keys, position, and facing with an unused slot's before a level 0 slot is listed as free, in `CassoEmuCore/FileTypes/WizardrySaveSlot.cpp`, with tests (FR-040)
- [x] T112 [US9] In Wizardry IV, load a slot after an edit of a group's count and compare the group's text, load a save from a level other than "10 Down" and compare the position, and compare the Explorer preview with the game (R-015). Done on 2026-12-23
- [x] T113 [US9] Find the format of Wizardry IV's maze levels and compare it with the game's screenshots (R-017)
- [x] T114 [US9] Read Wizardry IV's levels from the other disk sides, in `CassoEmuCore/FileTypes/WizardryMaze.cpp` and `WizardryVolume.cpp`, with tests (FR-039a)
- [x] T115 [US9] Add the maps and the saved games' squares to the preview, in `CassoEmuCore/FileTypes/WizardryRoster.cpp` and `WizardryScenario.cpp`, with tests (FR-039a)
- [x] T116 [US9] Read the other sides on the preview's background thread for `WERDNA.DATA`, in `CassoEmuCore/CassoExplorer/Browser/Preview/DiskImagePreviewer.cpp`, with a test (FR-036, FR-039a)
- [x] T117 [US9] Look at the Wizardry IV maps in Casso Explorer, and compare a level other than "10 Down" with the game (R-017). Done on 2026-12-23
- [x] T118 [US2] Accept a value that is the same as on the disk in Wizardry I, II, III, and V, in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with tests (FR-045)
- [x] T119 Read the item names and the maze sides for `PLAYER.DATA` selected inside a disk image, in `CassoEmuCore/CassoExplorer/Browser/Preview/DiskImagePreviewer.cpp`, with a test (FR-016b)
- [x] T120 Add "Out, in the maze" and the red names of the dead to the Wizardry V preview, in `CassoEmuCore/FileTypes/WizardryRoster.cpp`, with tests (FR-016b)
- [x] T121 Look for an equipped character on the Wizardry V test disks. None has one, so Wizardry V's items have no states (R-010)
- [x] T122 [US1] Add the Items row to the character dialog, with `RosterEditSession::GetItemsText` and tests (FR-016a)
- [x] T123 Remove messages, fields, and parameters the dialogs don't use, and correct the caption of the message box for an unreadable `WERDNA.DATA`
- [x] T124 Equip an item on a Wizardry V character in the game, save, and compare the item's flags. If bit 0 is set, add the equipped state to the preview and the editor (R-010)
- [x] T125 Look at the Items row in Casso Explorer for a character with eight items, and check that the dialog's sections fit. Done on 2026-12-23
- [x] T126 Mark every party out in the maze on the preview's maps, with numbered lines and circles for more than one and the members in the tooltip, in `CassoEmuCore/FileTypes/WizardryScenario.cpp` and `CassoEmuCore/FileTypes/WizardryRoster.cpp`, with tests (FR-038a)
- [x] T127 Add the preview's tooltips, legend, and zoom to the map in `CassoEmuCore/CassoExplorer/WizardryJoinDialog.cpp`, and its legend and members to `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with tests (FR-015)
- [x] T128 [US9] Add the race, class, and alignment to the Wizardry IV preview, and the age to its narrow form, in `CassoEmuCore/FileTypes/WizardryRoster.cpp`, with tests (FR-039)
- [x] T129 [US9] List Werdna's spells in `CassoEmuCore/CassoExplorer/WizardrySlotDialog.cpp`, with names from `CassoEmuCore/FileTypes/WizardryMessages.cpp` and tests (FR-041)
- [x] T130 Look at the Join party dialog's map, legend, and zoom, and at the spells line and "Spell book..." in the saved games dialog, in Casso Explorer. Done on 2026-12-23
- [x] T131 Find the meaning of each award in Wizardry I, II, and III, and the offsets of Wizardry V's marks and deaths (R-018)
- [x] T132 [US2] Display the awards, and Wizardry V's marks and deaths, read-only in `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp` and the previews, with tests of the text and that an edit doesn't write them (FR-046)
- [x] T133 [US2] Warn of a Wizardry III character without the descendant mark in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with a test for each game (FR-046)
- [x] T134 Add "All items..." to `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp` and `CassoEmuCore/CassoExplorer/WizardrySlotDialog.cpp`, with tests of the text (FR-016a, FR-041)
- [x] T135 Look at the awards row and "All items..." in both dialogs in Casso Explorer, and check that the sections fit. Done on 2026-12-23
- [x] T136 Correct the four spell names cut to eight letters in `CassoEmuCore/FileTypes/WizardrySpells.cpp`, from the names on the disks, with a test (R-012)
- [x] T137 Decode the special squares and zones of Wizardry V's levels, with the evidence for each kind (R-019)
- [x] T138 Read the stairs and special squares in `CassoEmuCore/FileTypes/WizardryMaze.cpp`, with tests from sides built in memory (FR-038b)
- [x] T139 Draw them in the maps, legend, and tooltips in `CassoEmuCore/FileTypes/WizardryScenario.cpp`, with tests for the preview and the Join party dialog (FR-038b)
- [x] T140 Compare the decoded squares of the eight real sides with a separate script's (R-019)
- [x] T141 Look at a Wizardry V map's stairs, special squares, and legend in Casso Explorer. Done on 2026-12-23
- [x] T142 Skip Wizardry IV's sides when finding a Wizardry V level in `CassoEmuCore/FileTypes/WizardryMaze.cpp`, with tests for both orders of the sides in the folder (R-013)
- [x] T143 Fit the abilities, items, and note to their measured text in `CassoEmuCore/CassoExplorer/Model/WizardrySheetLayout.cpp`, cut with an ellipsis in `Dxui/Core/DxuiTextElide.cpp`, with tests (FR-016a)
- [x] T144 Use one size for the buttons in the body of the character and saved games dialogs
- [x] T145 Add an inset background, a border, and a scroll bar at full width to the Level dialog's new spells, and omit the list for a class with no spells, with tests of `IsSpellClass` and the scroll bar
- [x] T146 Find disk sides in any disk image format in `CassoEmuCore/FileTypes/WizardryMaze.cpp`, and reword the line for a missing side, with tests (FR-039a)
- [x] T147 List equipped and carried items apart in the previews and both dialogs with `CassoEmuCore/FileTypes/WizardryItemLists.cpp`, with tests (FR-016a, FR-039)
- [x] T148 Edit Wizardry IV's mage spells in the Spell book through `CassoEmuCore/CassoExplorer/Model/WizardrySpellBook.cpp`, with tests (FR-041)
- [x] T149 Display the record's name in the saved games dialog and the Wizardry IV preview, with tests (FR-039, FR-041)
- [x] T150 Look at the changed dialogs in Casso Explorer. Done on 2026-12-23
- [x] T151 [US2] Set the hit points left to 0 with Dead or Ashes, and to at least 1 with a living status after either, in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with the field read-only in `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp` while the status is Dead or Ashes. Add tests of each transition (FR-007b, FR-011)
- [x] T152 [US1] Correct the password prompt for a character with no password in `specs/061-wizardry-character-editor/research.md` R-002 and `spec.md` SC-002
- [x] T153 [US1] Read the equipped, cursed, and identified bits of Wizardry V's items in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`, and list the equipped and carried items apart in the preview, the editor, and All items..., with tests (FR-016a, R-010)
- [x] T154 Decode Wizardry V's item records in `CassoEmuCore/FileTypes/WizardryItemRecords.cpp`, with tests from a disk built in memory (R-014)
- [x] T155 [US1] Write a Wizardry V character's combat fields with items equipped in `CassoEmuCore/FileTypes/WizardryCombatFields.cpp`, with tests of the characters from the game check (FR-037, R-014)
- [x] T156 [US1] Warn about a Wizardry V character's equipped item of another alignment in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`, with tests (FR-009)
- [x] T157 Read darkness in `CassoEmuCore/FileTypes/WizardryMaze.cpp` and draw it on Wizardry V's maps, with tests (FR-038b, R-019)
- [x] T158 Read the picture characters in Wizardry V's item names in `CassoEmuCore/FileTypes/WizardryText.cpp`, with a test (R-010)
- [x] T159 [US1] Test that only the slots in the item count are read, in the editor and the preview of every game (FR-016a, R-010)
- [x] T160 [US1] Write a Wizardry V character's swings, critical hits, healing, bonuses, protection, and resistance, and an equipped Ninja's fields, in `CassoEmuCore/FileTypes/WizardryCombatFields.cpp`, with the item words they depend on in `CassoEmuCore/FileTypes/WizardryItemRecords.cpp`. Test them against the characters from the game check (FR-037, R-014)
- [x] T161 [US1] Test that old combat fields have no warning and aren't written for a character without an edit of the level, Strength, or Luck (FR-037, R-014)
- [x] T162 [US1] Correct Wizardry V's warning about an equipped item of another alignment, in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` (FR-009, R-010)
- [x] T163 List each character's attributes in the previews, with the name, alignment, class, and level on one line, in `CassoEmuCore/FileTypes/WizardryScenario.cpp`, `CassoEmuCore/FileTypes/WizardryRoster.cpp`, and `CassoEmuCore/CassoExplorer/Model/PreviewText.cpp`, with tests (FR-038c)
- [x] T164 [US1] Label the numbers of the spell grid and the maximum hit points, and shorten Wizardry V's Join party note, with tests (FR-015, FR-026)
- [x] T165 Put Wizardry V's marks and deaths on one line of the preview, as "Marks 20,034   RIP 3", in `CassoEmuCore/FileTypes/WizardryRoster.cpp`, and use "RIP" in the editor's marks row in `CassoEmuCore/FileTypes/WizardryCharacter.cpp`, with tests (FR-046)
- [x] T166 Add the tooltips "Monsters killed" and "Deaths" to the marks and deaths in the preview, in `Dxui/Widgets/DxuiTextView.cpp` and `CassoEmuCore/CassoExplorer/Window/Panes/Preview/PreviewTextView.cpp`, with tests of the text at a point (FR-046)
- [x] T167 Move the gold and experience to the line after the attributes in the previews of Wizardry I, II, III, and V, and omit them from that line under a table, which has them in columns, in `CassoEmuCore/FileTypes/WizardryScenario.cpp`, `CassoEmuCore/FileTypes/WizardryRoster.cpp`, and `CassoEmuCore/CassoExplorer/Model/PreviewText.cpp`, with tests (FR-038)
- [x] T168 List the items of every game and Wizardry IV's monsters in mixed case, in the previews and the dialogs, with `WizardryText::GetItemCase` in `CassoEmuCore/FileTypes/WizardryText.cpp`, with tests (FR-016a, FR-039, FR-041)
- [x] T169 Look at the preview at its wider widths, and the changed text in the character, Level, and Join party dialogs, in Casso Explorer
- [x] T170 Look at the marks and deaths tooltips in Casso Explorer with the mouse
- [x] T066 Compare Wizardry V with the Level dialog and with the maze location word (R-013, R-016)
  - Done on 2026-12-22: planned levels 3 and 4 matched the game's sheets, and the experience for the next level. The spells and spell points of a Priest and a Bishop matched. Two characters gained level 2 in the game. Return to town and Join party worked on a save from level 1.
  - Done on 2026-12-23: 50 levels gained in the game matched the editor's rules, for every class. A quit on level 2 saved a location word that matched DUMAPIC, and Return to town and Join party worked on that save. The checks ran the editor's code, and the dialogs weren't opened

## Dependencies

- Phase 2 blocks every story.
- US1 builds the session, the dialog, the button, and the opener, so US2 to US5 depend on it.
- US2, US3, US4, and US5 are independent of each other after US1.
- T030 needs T028 and a Debug build.
- Phase 10 blocks US6 and US7. US6 and US7 are independent of each other after it; both change `WizardryCharacterDialog`, so do their dialog tasks in order.
- T035 to T038 also cover the new UI from Phases 9 to 12.

## Parallel Opportunities

- T003, T005, T007, and T009 are tests in separate files.
- After US1, the model tasks of US2, US3, and US4 touch one file. Do them in order, or the dialog tasks will conflict.

## Implementation Strategy

1. Phases 1 to 3 deliver password recovery, the request that started the feature.
2. Add US2 and US3, then US4, after its in-game check, then US5.
3. Commit at the end of each phase.
