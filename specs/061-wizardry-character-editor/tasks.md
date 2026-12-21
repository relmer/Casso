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
  - Wizardry V, 246 bytes (R-010): name 0, password 16, race 32, class 34, alignment 36, status 40, age 42, attributes 44, gold 52, item count 58, items 60, experience 92, level 100, hit points 102 and 104, with no maze fields.
  - Upper-case the password on encode for Wizardry V only.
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
  - A saved alignment the class doesn't allow shows as invalid until a valid one is chosen
- [x] T020 [US2] Add the field edits, validation messages, and `GetWarnings` to `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` (FR-004, FR-007 to FR-013, FR-017)
- [x] T021 [US2] Add the status, alignment, level, hit point, age, gold, experience, and attribute rows, and the note area for warnings, to `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`. Show invalid fields in red, and disable OK while any field is invalid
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
  - `ReturnToTown` clears the in-maze flag and all four location words.
  - `JoinParty` copies the in-maze flag and the location from the chosen member.
  - Join party is disabled with no member out, or when the member's square already has six characters.
  - The note text depends on the game (FR-014, FR-015).
  - Both actions are disabled for Wizardry V (R-010)
- [x] T028 [US4] Implement `ReturnToTown`, `JoinParty`, and `outMembers` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` (research.md R-005)
- [x] T029 [US4] Add the Location row, the Return to town button, and the Join party... picker, grouped by square, to `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp`
- [ ] T030 [US4] Run quickstart.md game step 4 on a Wizardry II copy. Record whether the Apple II release has the restart, in `specs/061-wizardry-character-editor/research.md` R-005, and adjust the note text in T028
- [x] T031 [US4] Commit Phase 6

## Phase 7: User Story 5, know when editing is not possible (P3)

**Goal**: Disable the button, with a tooltip stating the reason.

**Independent Test**: quickstart.md Explorer step 5.

- [x] T032 [P] [US5] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp` for a pure `GetEditBlockReason (isImage, isWriteProtected, isLink, characterCount)` that returns the tooltip strings from contracts/character-editor-ui.md
- [x] T033 [US5] Implement `GetEditBlockReason` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`. Wire it to the button state and tooltip in `CassoEmuCore/CassoExplorer/Window/Panes/Preview/PreviewTextView.cpp`, from `CassoExplorerBrowser::IsImageLocation`, `IsWriteProtected`, and the drive source
- [x] T034 [US5] Commit Phase 7

## Phase 8: Polish

- [ ] T035 Show the owner every new UI string: the button, tooltips, dialog labels, notes, and messages, and apply the changes before the first push
- [ ] T036 Walk the whole dialog with Tab, Shift+Tab, the access keys, Enter, and Esc, with no mouse, in a Debug build (FR-023)
- [ ] T037 Run every quickstart.md step on copies of the Wizardry I and II captures and the Wizardry V test save
- [ ] T038 [P] Add a CHANGELOG.md entry, after the owner approves the UI text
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

- [ ] T049 [P] [US6] Write tests in `UnitTest/CassoExplorer/RosterEditSessionTests.cpp` for `BuildLevelPlan (edit, experience)` and `ApplyLevelPlan`: level from experience, the hit point range and default, spell points, new spells checked with one per castable spell level guaranteed, the highest level kept on a lower level, hit points left limited, attribute rolls per level gained that repeat for the same slider position, removal of those rolls, declines below the starting level, overrides, and the Vitality floor (FR-025 to FR-029)
- [ ] T050 [US6] Implement `LevelPlan`, `BuildLevelPlan`, and `ApplyLevelPlan` in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp`
- [ ] T051 [US6] Build `WizardryLevelDialog` in `CassoEmuCore/CassoExplorer/WizardryLevelDialog.cpp`: the experience slider, level, hit point range and value, spell points, the new spells, the attributes with +n and -n changes in the theme's good and bad colors and an override for each, and Reroll, keyboard accessible
- [ ] T052 [US6] Make level and experience read-only in `WizardryCharacterDialog`, beside a Level... button, and remove the level spinner
- [ ] T053 [US6] Run a level change on a copy of the Wizardry I capture and compare the game's character screen (SC-007)
- [ ] T054 [US6] Commit Phase 11

## Phase 12: User Story 7, see spells and class abilities (P3)

- [ ] T055 [P] [US7] Write tests for the session's spell point lines, known spells, Spell book checks, swings, and abilities text (FR-030 to FR-033)
- [ ] T056 [US7] Add the Mage and Priest spell point lines, the known-spells list (Spell, Meaning, Kind, Level, Roll, Effect), swings per round, and class abilities to `WizardryCharacterDialog`
- [ ] T057 [US7] Build `WizardrySpellBookDialog` in `CassoEmuCore/CassoExplorer/WizardrySpellBookDialog.cpp`: every spell of the game with all details and a check for each known spell
- [ ] T058 [US7] Commit Phase 12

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
