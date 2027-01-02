# Tasks: Ultima Character Editor

**Input**: Design documents from `/specs/064-ultima-character-editor/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/character-editor-ui.md](contracts/character-editor-ui.md), [quickstart.md](quickstart.md), [survey.md](survey.md)

**Tests**: Required by constitution principle II and FR-038. A test task comes before the code it tests.

## Rules for every task

- Read `.github/copilot-instructions.md` and `docs/class-design.md` before writing code. Build with `scripts/Build.ps1`, and run tests with `scripts/RunTests.ps1`.
- Unit tests build each disk in memory, and don't access files. A test that runs an emulated machine goes in `MachineTests/MachineTests.vcxproj`, and any other in `UnitTest/UnitTest.vcxproj`. A test that opens a real disk image goes in `ScenarioTests/`, with the `OnDemand_` prefix when the disk isn't fetched.
- **A field is written only after a check in the game confirms its place on the disk (FR-047).** Until then its `isConfirmed` is false in the game's table. A cap that isn't confirmed doesn't block the field: its `most` is the highest value seen on a real save, and widens to the cap when C-5 confirms it (FR-014). A fact marked "From S-n" in research.md is from the web and isn't confirmed on an Apple II disk.
- Run each check on a copy of a disk, never on an original. Record the disk, the values, and the result in research.md, under the R item the task cites, and correct data-model.md and the UI contract when the result differs. When the check of a field's place fails or has no result, the field isn't in the dialog. The checks for different games can run at the same time.
- "Agent" at the end of a task: an agent can do it with the emulator. "Owner": it needs the owner. The owner supplies any lookup or copy-protection material (FR-048).
- Commit at the end of each phase, and commit each move of a shared part separately. This feature has no GitHub issue, so commits have no `Refs` line.

## Phase 1: Setup and test disks

**Purpose**: Empty files in the projects, and the disks that the checks need. The disks don't block Phases 3 to 6.

- [x] T001 Add empty files for every new class in plan.md, and register them with their filters in `CassoEmuCore/CassoEmuCore.vcxproj`: `UltimaFields`, `UltimaGameTables`, `UltimaRules`, `UltimaParty`, and `UltimaSavedGame` in `CassoEmuCore/Machines/Apple2/Common/`; `UltimaEditSession`, `UltimaLevelPlanner`, `EditSessionTools`, `DiskImageBackup`, and `ImageSectorsTarget` in `CassoEmuCore/CassoExplorer/Model/`; `CharacterPanel`, `UltimaCharacterDialog`, and `UltimaLevelDialog` in `CassoEmuCore/CassoExplorer/`
- [x] T002 Add empty test files, and register them with their filters in `UnitTest/UnitTest.vcxproj`: `UltimaFieldsTests.cpp`, `UltimaGameTablesTests.cpp`, `UltimaRulesTests.cpp`, `UltimaPartyTests.cpp`, and `UltimaSavedGameTests.cpp` in `UnitTest/FileTypes/`; `UltimaEditSessionTests.cpp`, `UltimaLevelPlannerTests.cpp`, `EditSessionToolsTests.cpp`, `DiskImageBackupTests.cpp`, and `ImageSectorsTargetTests.cpp` in `UnitTest/CassoExplorer/`
- [x] T003 Find the program and player disks for each game on this machine, including the ones made for spec 033, and record the place of each in `specs/064-ultima-character-editor/research.md`, Test disks the checks need. List the ones that are missing. Agent
- [ ] T004 Supply the program disks that T003 lists as missing, and any lookup material a check needs, such as Ultima IV's mantras and Ultima V's words. Record them in `specs/064-ultima-character-editor/research.md`. Owner
- [x] T005 Make a playable Ultima III player disk with a party of four, spare characters on the roster, a mark, a ship, and a dead member, and record it in `specs/064-ultima-character-editor/research.md`. The owner's player disk stops the game at its unreadable sector on track 4, so the playable candidate is the repaired one, `Ultima III (Player) (Repaired).woz`, which hasn't been run in the game. Check C-12 needs only one living member, so it doesn't wait for the rest of this task. A mark or a ship can come from an edit of the game's memory. Agent, or Owner when no playable program disk is found
- [x] T006 Make an Ultima III player disk with a roster and no party, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T007 Record the starting hit points of a new character on each Ultima III program disk found in T003, in `specs/064-ultima-character-editor/research.md`. One forum post, seen only as an excerpt, has starting values of 100 or 150 (R-010). Agent
- [x] T008 Make Ultima IV saves from a copy of the owner's Disk C: one with a companion who can join, and one aboard a ship. Record them in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T009 Make an Ultima I (1986) save with experience, gems, a full inventory, and a vehicle in use, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T010 Make an Ultima (1981) save with items, armor, spells, and a vehicle in use, as a 13-sector `.d13` and `.woz`, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T011 Make an Ultima II save with torches, keys, tools, spells, items, and a vehicle in use, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T012 Make an Ultima V save with a party of several members, and record it in `specs/064-ultima-character-editor/research.md`. The saves before and after each action are made in the C-16 tasks. Agent
- [X] T013 Make a save with a stranded party, on an island with no ship, for Ultima III, IV, and V, and record each in `specs/064-ultima-character-editor/research.md`. Agent

## Phase 2: The food in the Ultima III preview

**Purpose**: Settle a possible defect in the preview. It doesn't depend on any other code in this feature.

- [x] T014 Run check C-12 on the prepared disks: confirm every offset from $0E, the food at $20 or $21, and the counts as BCD with a count of 10 or more. Change the values in the game's memory or on a copy of the disk, and read the game's screen. S-4 and S-5 have the food at $21, and `Ultima3Save` reads $20 (R-010, From S-4 and S-5, not confirmed). Record the result in `specs/064-ultima-character-editor/research.md`. Agent
  - Result on 2026-12-23: the food is at $20, as `Ultima3Save` reads it, and the counts are BCD. No code change is needed for T015 and T016. R-010 has the values, the disks, and the offsets that are open.
- [x] T015 Not needed: C-12 found the food at $20. If C-12 finds the food at $21, add a test to `UnitTest/FileTypes/Ultima3SaveTests.cpp` of a record with different bytes at $20, $21, and $22, and confirm that it fails
- [x] T016 Not needed: C-12 found the food at $20. If C-12 finds the food at $21, correct `Ultima3Save::TryReadCharacter` in `CassoEmuCore/Machines/Apple2/Common/Ultima3Save.cpp`, and the food in the lines of `ScenarioTests/GameDataTests.cpp`

## Phase 3: Parts shared with the Wizardry editor

**Purpose**: The moves in R-006, each a separate commit with no change in behavior. Every caller calls the new class, and the old method is deleted. Tests move with the code. Record the line counts before and after in the task.

- [x] T017 Get the owner's approval of the split in R-006, with the interface of each new class, as `docs/class-design.md` requires before code moves. Owner. Approved 2026-12-23.
- [x] T018 Move `RosterEditSession::WriteFile`, `TryParseNumber`, and `GetEditBlockReason` from `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` to `CassoEmuCore/CassoExplorer/Model/EditSessionTools.cpp`, and their tests from `UnitTest/CassoExplorer/RosterEditSessionTests.cpp` to `UnitTest/CassoExplorer/EditSessionToolsTests.cpp`. Change the callers in `CassoEmuCore/CassoExplorer/Model/WizardrySlotSession.cpp`, `CassoEmuCore/CassoExplorer/WizardryLevelDialog.cpp`, and `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerCommandManager.cpp`. Line counts: `RosterEditSession.cpp` 1944 to 1831, `EditSessionTools.cpp` new, 123, `WizardrySlotSession.cpp` 956 to 956, `WizardryLevelDialog.cpp` 440 to 441, `ExplorerCommandManager.cpp` 1082 to 1082, `RosterEditSessionTests.cpp` 1856 to 1845, `EditSessionToolsTests.cpp` new, 123
- [x] T019 Move the text of `RosterEditSession::GetDiscardQuestion` to `CassoEmuCore/CassoExplorer/Model/EditSessionTools.cpp`, with the count and the noun as parameters, and use it in `CassoEmuCore/CassoExplorer/Model/RosterEditSession.cpp` and `CassoEmuCore/CassoExplorer/Model/WizardrySlotSession.cpp`. Test each noun with one and with several in `UnitTest/CassoExplorer/EditSessionToolsTests.cpp`. Line counts: `RosterEditSession.cpp` 1831 to 1822, `EditSessionTools.cpp` 123 to 145, `WizardrySlotSession.cpp` 956 to 947, `EditSessionToolsTests.cpp` 123 to 138
- [x] T020 Write tests in `UnitTest/CassoExplorer/DiskImageBackupTests.cpp`, with a mocked `IDiskFileIo` and a time passed in: the file name "NAME backup YYYY-MM-DD HHMMSS" with the image's extension, the copied bytes, a failed read, and a failed write
- [x] T021 Move `ImageRosterTarget::BackUp` from `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerProperties.cpp` to `CassoEmuCore/CassoExplorer/Model/DiskImageBackup.cpp`. The caller passes the time, so a test doesn't read the clock. Line counts: `ExplorerProperties.cpp` 762 to 741, `DiskImageBackup.cpp` new, 60, `DiskImageBackupTests.cpp` new, 86
- [x] T022 Move the inset areas, the list, the columns, the access keys, and the button widths of `WizardryCharacterPanel` from `CassoEmuCore/CassoExplorer/WizardryCharacterDialog.cpp` to `CassoEmuCore/CassoExplorer/CharacterPanel.cpp`, a base with no spell grid. Change the callers in `CassoEmuCore/CassoExplorer/WizardrySlotDialog.cpp`, `CassoEmuCore/CassoExplorer/WizardryLevelDialog.cpp`, and `CassoEmuCore/CassoExplorer/WizardrySpellBookDialog.cpp`. Line counts: `WizardryCharacterDialog.cpp` 1741 to 1363, `CharacterPanel.cpp` new, 429, `WizardrySlotDialog.cpp` 1085 to 1085, `WizardryLevelDialog.cpp` 441 to 441, `WizardrySpellBookDialog.cpp` 769 to 769
- [x] T023 Compare the Wizardry character, saved games, Level, and Spell book dialogs with a build from before the moves, by the last section of `specs/064-ultima-character-editor/quickstart.md`. Agent

## Phase 4: The write path

**Purpose**: Write the changed sectors of any Ultima disk in one operation, behind an interface that a test can replace (R-001, R-002).

- [x] T024 [P] Write tests in `UnitTest/EmuTests/Dos33VolumeTests.cpp` for the buffer offset of each byte of a DOS 3.3 file: a file in several sectors out of order, a second track and sector list, a missing file, and a sector number out of range
- [x] T025 Add the function to `CassoEmuCore/Machines/Apple2/Common/Dos33Volume.cpp`
- [x] T026 [P] Write tests in `UnitTest/EmuTests/ProDosVolumeTests.cpp` for the buffer offset of each byte of a ProDOS file: a seedling, a sapling, a sparse block, a missing file, and a block number out of range
- [x] T027 Add the function to `CassoEmuCore/Machines/Apple2/Common/ProDosVolume.cpp`
- [x] T028 [P] Write tests in `UnitTest/CassoExplorer/DiskOperationsTests.cpp`, with the mocked file I/O of its other tests, for `ReadRawSectors` and `WriteSectors`:
  - A disk with no file system is read and written.
  - Only the changed sectors differ, and the image is the same size.
  - A copy whose size differs from the buffer's fails with no write.
  - After a failed commit, the image is as it was, and the message has the reason.
  - A 13-sector `.d13`, a 13-sector WOZ, and a 16-sector WOZ are written. A WOZ with an unreadable sector on another track is written, and one with it on the changed track isn't (FR-004, FR-033)
- [x] T029 Add `ReadRawSectors` and `WriteSectors` to `CassoEmuCore/CassoExplorer/Model/DiskOperations.cpp`, through `DiskImageSession::OpenImage` with `requireFilesystem` false, and `CommitEdit`
- [x] T030 [P] Write tests in `UnitTest/CassoExplorer/ImageSectorsTargetTests.cpp`: a changed sector anywhere on the disk makes `IsSameFile` false, the backup copy is saved once for each dialog session and before the first write, and nothing is written after a failed backup (FR-031, FR-032, SC-006)
- [x] T031 Implement `ImageSectorsTarget` in `CassoEmuCore/CassoExplorer/Model/ImageSectorsTarget.cpp` over `DiskOperations::WriteSectors` and `DiskImageBackup`
- [x] T032 Add an on-demand test to a new `ScenarioTests/UltimaWriteTests.cpp`, registered in `ScenarioTests/ScenarioTests.vcxproj`, that writes a byte at a given offset through `ImageSectorsTarget` on a temporary copy of a test disk, and confirms the rest of the disk's sectors are identical. The C-1 checks use the disks it writes

## Phase 5: The field codec, the session, and the dialog's frame

**Purpose**: The parts that every game uses. No game has a confirmed field at the end of this phase.

- [x] T033 [P] Write tests in `UnitTest/FileTypes/UltimaFieldsTests.cpp` for `UltimaFields::Read` and `Write` in each encoding of data-model.md: "Byte 0 to 255", "Word, low byte first, 0 to 65,535", "Bcd1 0 to 99", "Bcd2, high byte first, 0 to 9,999", "Float, whole numbers up to 4,294,967,295 exactly", Letter, Bit, and Index. Test that `Write` changes only the field's bytes, and that a field with `isConfirmed` false isn't written (FR-013, FR-047)
- [x] T034 Implement `UltimaFields` in `CassoEmuCore/Machines/Apple2/Common/UltimaFields.cpp`
- [x] T035 [P] Write tests in `UnitTest/FileTypes/Ultima1981SaveTests.cpp` for `Ultima1981Save::WriteFloat` against `ReadFloat`: 0, 1, 99,999, and 4,294,967,295, and the bytes of known Applesoft numbers (R-003)
- [x] T036 Implement `WriteFloat` in `CassoEmuCore/Machines/Apple2/Common/Ultima1981Save.cpp`
- [x] T037 Write tests in `UnitTest/FileTypes/UltimaSavedGameTests.cpp`: a disk of each game built in memory is recognized, with its characters, their places in the buffer, and the members in order; an empty slot isn't listed; and a disk with no Ultima save fails. In Ultima III a member is listed once, with the party's values
- [x] T038 Implement `UltimaSavedGame` in `CassoEmuCore/Machines/Apple2/Common/UltimaSavedGame.cpp`, with the decoders in `CassoEmuCore/Machines/Apple2/Common/` and the offsets from T025 and T027. Read the size of Ultima IV's party from `PRTY` $0F in `CassoEmuCore/Machines/Apple2/Common/Ultima4Save.cpp` (R-014, From S-7)
- [x] T039 Write tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp`, with a mocked `IRosterWriteTarget` and a table with confirmed and unconfirmed fields:
  - `GetEntries` has Party first, then "the members in order, then the other characters", and one entry in Ultima I and II (FR-007).
  - `GetFields` has only confirmed fields, and a name with a character the game doesn't accept, or longer than its field, is invalid (FR-009).
  - The choices of status are the game's (FR-018).
  - A value out of range, text that isn't a number, and a value out of range that is the same as on the disk, which is valid (FR-015). A limit that is the highest value seen, and the same field with a confirmed cap (FR-014).
  - "Dead, or Ashes in Ultima III, sets the hit points left to 0", and a living status after either sets them to 1 when they are 0 (FR-017). Hit points left over the most are invalid (FR-016).
  - An unrecognized status letter is a choice for that character only, and a weapon number past the end of the list is valid until it is edited.
  - `BuildSectors` is the same size, and differs only in the edited fields (FR-030).
  - `Commit` writes once, and doesn't write when the disk changed or nothing changed (FR-032)
- [x] T040 Implement `UltimaEditSession` in `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`: `Open`, `GetEntries`, `GetFields`, the setters, `Validate`, `GetWarnings`, `CanCommit`, `BuildSectors`, and `Commit`
- [x] T041 Build the frame of `UltimaCharacterDialog` in `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp` on `CharacterPanel`: the title, the list with its groups in the games with a party, the header with the read-only race, class, and sex (FR-008), the name, editable only when its field is confirmed (FR-009), the character's sections made from the session's fields, the note, and OK and Cancel. The layout is the Wizardry dialog's (FR-005), and the size is the same for every entry (FR-006). Small numbers have up and down buttons, and gold, experience, food, and hit points don't (FR-010). Invalid fields are marked, and OK is disabled while a field is invalid or nothing changed
- [x] T042 Set the Tab order (the list, "Level up...", the name, the attributes column, the status column, then the rest), the access keys, and the arrow keys from the contract's Keyboard section in `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`, and skip disabled controls (FR-011)

## Phase 6: User Stories 7 and 9, the button and safe changes

**Goal**: The button opens the editor only when the disk can be written, and unsaved changes aren't lost without a question.

**Independent Test**: The Independent Tests of stories 7 and 9 in spec.md, through the model tests here and on a disk of each game after its phase.

- [x] T043 [P] [US9] Write tests in `UnitTest/CassoExplorer/EditSessionToolsTests.cpp` and `UnitTest/FileTypes/DiskSaveTableTests.cpp`: the reason for a write-protected image, an image that can't be written, a CassoLink drive, and a disk with no characters (FR-002); `ultimaGame` and `ultimaCharacters` for a disk of each game; and no Ultima game for the game disk of Ultima I
- [x] T044 [US9] Add `ultimaGame` and `ultimaCharacters` to `CassoEmuCore/FileTypes/DecodedFile.h`, set them in `CassoEmuCore/FileTypes/DiskSaveTable.cpp`, and copy them to the preview in `CassoEmuCore/CassoExplorer/Model/PreviewDecoder.cpp`. Display "Edit characters..." for them (FR-001) in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerPreviewManager.cpp`, and return the reason from `GetEditCharactersBlock` in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerCommandManager.cpp`
- [x] T045 [US9] Add `ShowUltimaCharacters` to `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerProperties.cpp`, and call it from `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerCommandManager.cpp` for an Ultima preview. After a write, preview the disk again (FR-034). A disk that can't be opened in the editor has the contract's message
- [x] T046 [US7] Write tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp`: `UndoChanges` for a character and for Party returns only that entry to the disk's values, `CountChanged`, and each discard question in the contract, including changes to the party only and to both
- [x] T047 [US7] Implement `UndoChanges`, `CountChanged`, and `GetDiscardQuestion` in `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`, and add "Undo changes" and the unsaved changes message box, with "Keep editing" as the default, to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp` (FR-035, FR-036)

## Phase 7: Ultima III, the characters (US1, US2, US3, US6)

**Goal**: Revive a party, and edit every field of a character.

**Independent Test**: User story 1 on a copy of the disk from T005.

- [x] T048 [US1] Run check C-1 on the disk from T005: one changed byte of a character is accepted, and no second copy of the characters is on the disk. S-4 has a comparison of two checksum bytes at the start (R-011, From S-4). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T049 [US1] Run the first part of check C-13 on the disk from T005: edit a member in sector 6 only, resume, save, disperse the party, and read the roster. The result selects whether one copy of the member is written or both (R-011, FR-037). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T050 [US1] Run check C-3 on the disk from T005: 0 hit points with a living status (R-010). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T051 [US2] Run check C-4 on the disk from T005, and on a disk with each starting value from T007: the experience just below and at a threshold, the most hit points after one visit to Lord British and after several, with and without the Mark of Kings (R-010, From S-4, S-6, and S-11). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T052 [US2] Run check C-5 on the disk from T005: the cap of each field, the attribute caps for each race, the most magic points for each class, and the highest value on a real save of each field whose cap isn't confirmed (R-010, FR-014, FR-021). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T053 [US2] Run check C-7 on the disk from T005: the weapons and armor each class can use, the exotic ones included, what the game does with others, and that a count includes the equipped item (R-010, FR-020, FR-023). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T054 [US2] Run check C-8 on the disk from T005: the longest name, each kind of character, and another copy of the name (R-016). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T176 [US1] Recognize the second Ultima III disk layout, with the party on track 3 sector 6, the members on sector 7, and the roster on sectors 8 to 12 (R-010, found in C-12 on the woz-a-day release). Write tests first in `UnitTest/FileTypes/Ultima3SaveTests.cpp` and `UnitTest/FileTypes/DiskSaveTableTests.cpp`, then read both layouts in `CassoEmuCore/Machines/Apple2/Common/Ultima3Save.cpp`
- [x] T055 [US2] Write tests in `UnitTest/FileTypes/Ultima3SaveTests.cpp` for decoding the marks, cards, torches, gems, keys, powders, and the counts of weapons and armor
- [x] T056 [US2] Decode those fields in `CassoEmuCore/Machines/Apple2/Common/Ultima3Save.cpp`
- [x] T057 [US1] Write tests in `UnitTest/FileTypes/UltimaGameTablesTests.cpp` and `UnitTest/FileTypes/UltimaRulesTests.cpp`: every field in the Ultima III table is written and read back with every other byte identical; the ranges in data-model.md, as "Strength, Dexterity, Intelligence, Wisdom: 0 to the cap for the race, 25 to 99"; the level, "Experience / 100 + 1"; the most magic points for each class; and the equipment for each class
- [x] T058 [US1] Add the Ultima III table to `CassoEmuCore/Machines/Apple2/Common/UltimaGameTables.cpp` and its rules to `CassoEmuCore/Machines/Apple2/Common/UltimaRules.cpp`, with `isConfirmed` set only for the fields whose places are confirmed
- [x] T059 [US1] Write tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp` for Ultima III: a dead party revived in one commit; an edit of a member written to the copy or copies from T049; an equipped item whose count is lowered to 0, if T053 finds that the count includes it; the warning for a class; and read-only magic points for a class with none
- [x] T060 [US1] Add those rules and the warning to `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`
- [x] T061 [US1] Add the Ultima III character page to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`: status, attributes, hit points, magic points, food, gold, weapon, armor, inventory, marks, and cards

### The inventory, after the owner's review

- [x] T177 [US1] Write tests in `UnitTest/CassoExplorer/UltimaInventoryTests.cpp` for the list of what is carried, an item lowered to 0, equipping an item that isn't carried, the picker of the "Add items" dialog, and names in mixed case
- [x] T178 [US1] Factor the fields and the character's page out of `UltimaCharacterDialog` into `CassoEmuCore/CassoExplorer/UltimaFieldControls.cpp` and `CassoEmuCore/CassoExplorer/UltimaCharacterPage.cpp`
- [x] T179 [US1] Edit the counts in the inventory's list with `CassoEmuCore/CassoExplorer/UltimaItemList.cpp`, and list only what is carried with `CassoEmuCore/CassoExplorer/Model/UltimaInventory.cpp`
- [x] T180 [US1] Add the "Add items" dialog in `CassoEmuCore/CassoExplorer/UltimaAddItemsDialog.cpp` on `CassoEmuCore/CassoExplorer/Model/UltimaItemPicker.cpp`
- [x] T181 [US1] Display the names in mixed case with `UltimaSavedGame::GetDisplayName`

## Phase 8: Ultima IV, the members and the stores (US1, US2, US3, US5, US6)

**Goal**: Edit every field of a member, and write the stores and the quest progress. The Party page is in Phase 13.

**Independent Test**: User story 2's test on a copy of a save from T008.

- [x] T062 [US2] Run check C-1 on a save from T008 (R-012), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T063 [US3] Run check C-14 on a save from T008: each field of R-013 on the status screens, the class's bit at $17, Avatar at 0, and the size of the party at `PRTY` $0F (R-014). The offsets are from S-7, a remaster, and the orders of the reagents and mixtures from S-9, about the PC version, so none is confirmed (R-013). Record it in `specs/064-ultima-character-editor/research.md`. Agent, with the mantras from T004 for a shrine
- [x] T064 [US1] Run check C-3 on a save from T008 (R-012), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T065 [US2] Run check C-4 on a save from T008: each threshold, and what Lord British changes at a higher and a lower experience (R-012, From S-7). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T066 [US2] Run check C-5 on a save from T008: the cap of each field, the most magic points for each class, and the highest value on a real save of each field whose cap isn't confirmed (R-012, R-013, FR-014, From S-7). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T067 [US2] Run check C-7 on a save from T008: the classes that can use each item. The table in R-012 depends on an inference about the class's bit. Confirm that a count is without the equipped item. Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T068 [US2] Run check C-8 on a save from T008 (R-016), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T069 [US3] Write tests in `UnitTest/FileTypes/Ultima4SaveTests.cpp` for decoding the transport from `PRTY`, and the stores, reagents, mixtures, counts, stones, runes, and quest items from `ROST`
- [x] T070 [US3] Decode those fields in `CassoEmuCore/Machines/Apple2/Common/Ultima4Save.cpp`
- [x] T071 [US3] Write tests in `UnitTest/FileTypes/UltimaGameTablesTests.cpp` and `UnitTest/FileTypes/UltimaRulesTests.cpp`: every field in the Ultima IV tables is written and read back with every other byte identical; the ranges in data-model.md, as "Virtues: 1 to 99, or Avatar, stored as 0" and "Skull: 0 none, 1 in the party, $FF used"; the level at "0, 100, 200, 400, 800, 1,600, 3,200, and 6,400"; and the magic points and equipment for each class
- [x] T072 [US3] Add the Ultima IV tables to `CassoEmuCore/Machines/Apple2/Common/UltimaGameTables.cpp` and the rules to `CassoEmuCore/Machines/Apple2/Common/UltimaRules.cpp`, with `isConfirmed` set only for the fields whose places are confirmed
- [x] T073 [US5] Write tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp` for Ultima IV: the first records of `ROST` are the members, a companion who hasn't joined is read-only (FR-028), `SetVirtue` and Avatar, `SetFlag`, each warning for a combination the game can't produce (FR-025), and an equipped item with a count of 0, which is valid
- [x] T074 [US5] Add those rules and warnings to `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`
- [x] T075 [US2] Add the Ultima IV character page to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`, with the note for a companion who hasn't joined

## Phase 9: Ultima I, 1986 (US2, US3, US6)

**Goal**: Edit the one character and its stores, on a page with no list.

**Independent Test**: User story 2's test on a copy of the disk from T009.

- [X] T076 [US2] Run check C-9 on the disk from T009: the files the game writes on the volume `U1.PLAYER`, with the character in `U1.VARS` (R-008). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T077 [US3] Run check C-10 on the disk from T009: the experience at $7A, the gems at $08, the readied spell at $0C, and the transport at $0F (R-008, From S-1, a cracked copy). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T078 [US2] Run check C-1 on the disk from T009 (R-008), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T079 [US2] Run check C-3 on the disk from T009, which has no status field (R-008). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T080 [US2] Run check C-4 on the disk from T009: 1,000 experience for a level, with no other change (R-008, From S-1 and S-11). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T081 [US2] Run check C-5 on the disk from T009: the caps, with the open cap of a count, and the highest value on a real save of each field whose cap isn't confirmed (R-008, FR-014). Record it, and the text of each race, "Bobbit" or "Hobbit" (survey.md, item 15), in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T082 [US2] Run check C-7 on the disk from T009, with an equipped item whose count is lowered to 0 (R-008). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T083 [US2] Run check C-8 on the disk from T009 (R-008, R-016), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T084 [US3] Write tests in `UnitTest/FileTypes/Ultima1SaveTests.cpp` for decoding the experience, level, gems, readied spell, and transport
- [X] T085 [US3] Decode those fields in `CassoEmuCore/Machines/Apple2/Common/Ultima1Save.cpp`
- [X] T086 [US2] Write tests in `UnitTest/FileTypes/UltimaGameTablesTests.cpp` and `UnitTest/FileTypes/UltimaRulesTests.cpp`: every field in the table is written and read back with every other byte identical, the ranges in data-model.md, as "Hit points, food, coin, experience: 0 to 9,999", the vehicles are read-only (FR-026), and the level is "Experience / 1,000 + 1"
- [X] T087 [US2] Add the Ultima I (1986) table to `CassoEmuCore/Machines/Apple2/Common/UltimaGameTables.cpp` and its rules to `CassoEmuCore/Machines/Apple2/Common/UltimaRules.cpp`, with `isConfirmed` set only for the fields whose places are confirmed
- [X] T088 [US2] Write tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp`: one entry and no list, the level that follows an edited experience, and the message for an equipped item whose count is 0
- [X] T089 [US2] Add those rules to `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`
- [X] T090 [US2] Add the page for a game with one character to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`, with no list, the experience and the level beside it, "Coin", the readied spell, the inventory, and the read-only location

## Phase 10: Ultima, 1981 (US2, US3, US6)

**Goal**: Edit the character's Applesoft numbers on a 13-sector disk.

**Independent Test**: User story 2's test on copies of both images from T010.

- [x] T091 [US2] Run check C-1 on both images from T010 (R-007), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T092 [US3] List the Applesoft variables of the save on the disk from T010, and find the equipped weapon and armor, the gems, and the transport by comparing saves (R-007, Open). Record them in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T093 [US2] Run check C-3 on a disk from T010 (R-007), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T094 [US2] Run check C-4 on a disk from T010: change the experience and the time separately. S-2 and S-11 disagree on the level (R-007). If the rule isn't found, the experience is editable, and no level is written (FR-019). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T095 [US2] Run check C-5 on a disk from T010: the cap of each number, above and below 99,999, and the highest value on a real save of each field whose cap isn't confirmed (R-007, FR-014, From S-2). Record it, and the text of each race (survey.md, item 15), in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T096 [US2] Run check C-7 on a disk from T010, if T092 finds the equipped items (R-007). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T097 [US2] Write tests in `UnitTest/FileTypes/Ultima1981SaveTests.cpp` and `UnitTest/FileTypes/UltimaGameTablesTests.cpp`: the decoding of the variables from T092; every field in the table is written and read back with every other byte identical; and a food with a fraction has the same five bytes after an edit of the gold only
- [x] T098 [US2] Decode the variables in `CassoEmuCore/Machines/Apple2/Common/Ultima1981Save.cpp`, and add the table to `CassoEmuCore/Machines/Apple2/Common/UltimaGameTables.cpp`, with the level and the name read-only (R-007) and `isConfirmed` set only for the fields whose places are confirmed
- [x] T099 [US2] Add this game's rules to `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`, with tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp` of each range, and of an edited experience when the level's rule isn't known, which doesn't write a level (FR-019)
- [x] T100 [US2] Add this game's fields to the page from T090 in `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`

## Phase 11: Ultima II (US2, US3, US6)

**Goal**: Edit the character and every count in the inventory.

**Independent Test**: User story 2's test on a copy of the disk from T011.

- [x] T101 [US3] Run check C-11 on the disk from T011: every count at the tree's offsets, and the candidates for the food's hundredths, the equipped weapon and armor, the readied spell, and the spell counts. Look for the transport by comparing saves. The offsets are the PC version's plus 4, and none is confirmed (R-009, From S-3). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T102 [US2] Run check C-1 on the disk from T011 (R-009), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T103 [US2] Run check C-3 on the disk from T011 (R-009), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T104 [US2] Run check C-4 on the disk from T011: look for a level on the status screen (R-009, From S-11, a weak source). If the rule isn't found, the experience is editable, and no level is written (FR-019). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T105 [US2] Run check C-5 on the disk from T011: the caps, and the highest value on a real save of each field whose cap isn't confirmed (R-009, FR-014, From S-3). Record it, and the text of each race (survey.md, item 15), in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T106 [US2] Run check C-7 on the disk from T011: the agility for a weapon and the strength for armor, more than 8 times its number, compared with the raw BCD byte of the attribute (R-009, From S-3). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T107 [US2] Run check C-8 on the disk from T011 (R-016), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T108 [US2] Write tests in `UnitTest/FileTypes/Ultima2SaveTests.cpp`, `UnitTest/FileTypes/UltimaGameTablesTests.cpp`, and `UnitTest/FileTypes/UltimaRulesTests.cpp`: the decoding of the fields from T101; every field in the table is written and read back with every other byte identical; the ranges in data-model.md, as "Hit points, food, experience, gold: 0 to 9,999"; and the attribute each item needs
- [x] T109 [US2] Decode the fields in `CassoEmuCore/Machines/Apple2/Common/Ultima2Save.cpp`, and add the table to `CassoEmuCore/Machines/Apple2/Common/UltimaGameTables.cpp` and the rules to `CassoEmuCore/Machines/Apple2/Common/UltimaRules.cpp`, with `isConfirmed` set only for the fields whose places are confirmed
- [x] T110 [US2] Add this game's rules, and the warning for an attribute if T106 confirms it, to `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`, with tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp`, including an edited experience that doesn't write a level if T104 doesn't find the rule (FR-019)
- [x] T111 [US2] Add this game's fields to the page from T090 in `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`

## Phase 12: Ultima V, the characters and the stores (US1, US2, US3, US6)

**Goal**: Edit every character on the roster, and the stores that can be found.

**Independent Test**: User story 2's test on a copy of the disk from T012, for a member and for a character outside the party.

No Apple II source was found for the stores and equipment (R-015). The PC file in S-10 indicates only which fields to look for. A field that these tasks don't find isn't in the dialog.

- [X] T112 [US2] Run check C-1 on the disk from T012 (R-015), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T113 [US3] Run check C-16 for the stores: compare saves before and after buying and using food, keys, gems, and torches, and finding each special item. Record the offsets and encodings in `specs/064-ultima-character-editor/research.md`, R-015. Agent
- [X] T114 [US2] Run check C-16 for the equipment: compare saves before and after buying, equipping, and removing a helmet, armor, a weapon in each hand, a ring, and an amulet. Record the offsets, the item numbers, and whether a count includes the equipped item in `specs/064-ultima-character-editor/research.md`, R-015. Agent
- [X] T115 [US6] Run check C-16 for the magic: compare saves before and after buying reagents, mixing and casting a spell, and using a scroll and a potion. Record the offsets in `specs/064-ultima-character-editor/research.md`, R-015. Agent
- [X] T116 [US2] Run check C-16 for a character outside the party: edit one, and have that character join. Record whether the edit remains in `specs/064-ultima-character-editor/research.md`, R-015. Agent
- [X] T117 [US1] Run check C-3 on the disk from T012, and look for a status letter other than G, P, S, and D (R-015). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T118 [US2] Run check C-4 on the disk from T012: the thresholds, the hit points, the attribute, and its cap when the party camps (R-015, From S-10 and S-11). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T119 [US2] Run check C-5 on the disk from T012: the caps, the most magic points for each class, which no source has, and the highest value on a real save of each field whose cap isn't confirmed (R-015, FR-014). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T120 [US2] Run check C-7 on the disk from T012, after T114 (R-015). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T121 [US2] Run check C-8 on the disk from T012 (R-016), and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T122 [US3] Write tests in `UnitTest/FileTypes/Ultima5SaveTests.cpp`, `UnitTest/FileTypes/UltimaGameTablesTests.cpp`, and `UnitTest/FileTypes/UltimaRulesTests.cpp`: the decoding of the fields found; every field in the tables is written and read back with every other byte identical, including the last letter of a name with its high bit clear; the ranges in data-model.md, as "Level: 1 to 8, read-only; follows the experience"; and the magic points and equipment for each class
- [X] T123 [US3] Decode the fields in `CassoEmuCore/Machines/Apple2/Common/Ultima5Save.cpp`, and add the tables to `CassoEmuCore/Machines/Apple2/Common/UltimaGameTables.cpp` and the rules to `CassoEmuCore/Machines/Apple2/Common/UltimaRules.cpp`, with `isConfirmed` set only for the fields whose places are confirmed
- [X] T124 [US2] Add this game's rules to `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`, with tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp` of the equipment, its warnings, and an edit of a character outside the party
- [X] T125 [US2] Add the Ultima V character page to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`, with a drop-down for each piece of equipment found
- [X] T126 Report the Ultima V fields that weren't found to the owner, for a decision on release without them, and record the decision in `specs/064-ultima-character-editor/research.md`, R-015. Owner

## Phase 13: The Party page and the Level dialog (US2, US3, US5, US6)

**Goal**: Edit the stores and the quest progress under "Party", and the experience of a character in Ultima III, IV, and V by the game's rule.

**Independent Test**: User story 3's and 5's tests on a copy of a save from T008.

- [X] T127 [US3] Write tests in `UnitTest/CassoExplorer/UltimaEditSessionTests.cpp` for the fields of the "Party" entry in each game with a party, in the order of the contract. Ultima III has only the location and the transport
- [X] T128 [US3] Add the "Party" entry to the list, and its Supplies page, with the header, location, transport, supplies, and inventory, to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp` and `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp` (FR-007, FR-022 to FR-024). Ultima III has the contract's muted text
- [X] T129 [US5] Add the Quest page, with the virtues, stones, runes, and quest items, to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`, at the same size as the other pages (FR-006, FR-025)
- [X] T130 [US2] Write tests in `UnitTest/CassoExplorer/UltimaLevelPlannerTests.cpp`, with a fixed sequence of rolls: the level at and just below each threshold in Ultima III, IV, and V; the hit points and attributes for each game, as "each attribute up by 1 to 8, to 50 at most" in Ultima IV; the same result until `Reroll`; and "A lower level reduces the hit points, and the attributes and the status aren't edited"
- [X] T131 [US2] Implement `UltimaLevelPlanner` in `CassoEmuCore/CassoExplorer/Model/UltimaLevelPlanner.cpp`, and `ApplyLevelPlan` in `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`, for each game whose C-4 passed (T051, T065, and T118)
- [X] T132 [US2] Build `UltimaLevelDialog` in `CassoEmuCore/CassoExplorer/UltimaLevelDialog.cpp`, and open it with "Level up..." in `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`. Ultima III has no attributes row and no Reroll, and the contract's instructions without the attributes (FR-019)

## Phase 14: User Story 8, the safe place and the members

**Goal**: Move a stranded party, add a member, and remove one, in each game where a check in the game confirms it.

**Independent Test**: User story 8's test on the disks from T013.

An action isn't in a game's dialog until its check passes. When a check fails, record the reason in research.md (FR-027, FR-029).

- [X] T133 [US8] Run check C-6 for Ultima III on the disks from T013 and T005: find the square beside Lord British's castle from the map, and resume there on foot, with and without a ship in use. Confirm $7E for on foot (R-011, From S-4). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T134 [US8] Run check C-6 for Ultima IV on the disks from T013 and T008: column 86, rows 107 to 109, and whether the game computes `PRTY` $02 to $07 on load (R-014). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T135 [US8] Run check C-6 for Ultima I (1986) on the disk from T009, with the place of a new character (R-008). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T136 [US8] Run check C-6 for Ultima (1981) on a disk from T010, with column 40, row 40, after T092 finds the transport (R-007, From S-2). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T137 [US8] Run check C-6 for Ultima II on the disk from T011, if T101 finds the transport (R-009). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T138 [US8] Run check C-6 for Ultima V on the disks from T013 and T012, after finding the location, the level of the map, and the transport in `PRTY.DATA` (R-015). Record it in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T139 [US8] Write tests in `UnitTest/FileTypes/UltimaPartyTests.cpp` for the bytes that the move to a safe place changes in each game whose C-6 passed, and that no action is available in the others. In Ultima IV, the byte at $0E is set to the value $1F. The game saves only in the world, so $0A to $0C have its values
- [X] T140 [US8] Implement the move in `CassoEmuCore/Machines/Apple2/Common/UltimaParty.cpp`, and `CanMoveToSafePlace` and `MoveToSafePlace` in `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`
- [X] T141 [US8] Write tests in `UnitTest/FileTypes/UltimaPartyTests.cpp` for adding and removing a member in Ultima III and IV, by R-011 and R-014: every byte that changes, the order of the members, a full party, the last member, the first character in Ultima IV, an edited character whose record moves, and an Ultima III disk with no party
- [X] T142 [US8] Implement adding and removing members in `CassoEmuCore/Machines/Apple2/Common/UltimaParty.cpp`, and `CanAddMember`, `AddMember`, `CanRemoveMember`, and `RemoveMember` in `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp`, applied in `BuildSectors`. The actions stay disabled for a game until its check below passes
- [X] T143 [US8] Run the rest of check C-13 on the disk from T005: form a party and compare the disk before and after, then repeat with a member added and one removed by the editor's code, through an on-demand test in `ScenarioTests/UltimaWriteTests.cpp` (R-011, From S-4). Record it in `specs/064-ultima-character-editor/research.md`, and enable the actions that pass. Agent
- [X] T144 [US8] Run check C-15 on a save from T008: add a companion and visit the companion's town, then remove one and visit again, through an on-demand test in `ScenarioTests/UltimaWriteTests.cpp` (R-014). If it fails for removal, Ultima IV only adds members, and "Remove from party" isn't displayed (FR-029). Record it in `specs/064-ultima-character-editor/research.md`, and enable the actions that pass. Agent
- [X] T145 [US8] Run check C-16 for the members of Ultima V: compare saves before and after a character joins, leaves at an inn, and dies (R-015). Record the count, the order, and the values of byte 0 in `specs/064-ultima-character-editor/research.md`. Agent
- [X] T146 [US8] If T145 finds every change, add Ultima V's members to `CassoEmuCore/Machines/Apple2/Common/UltimaParty.cpp`, with tests in `UnitTest/FileTypes/UltimaPartyTests.cpp`. If not, the members are read-only, and the reason is in `specs/064-ultima-character-editor/research.md`
- [X] T147 [US8] Add "Move to a safe place", "Add to party", and "Remove from party", with their notes and tooltips from the contract, and only the actions that each game has (FR-029), to `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp`

## Phase 15: User Story 4, the previews

**Goal**: Each label beside its value at every width, and every field that the editor changes.

**Independent Test**: User story 4's test on a disk of each game.

- [x] T148 [P] [US4] Write tests in `UnitTest/FileTypes/Ultima3SaveTests.cpp`, `UnitTest/FileTypes/Ultima4SaveTests.cpp`, and `UnitTest/FileTypes/Ultima5SaveTests.cpp` for the paired attributes with full and three-letter labels, the line with the name in bold and the race, class, sex, and level in italics, each detail line, the "Party" lines, the virtues, "Not in the party", and text in mixed case (FR-039 to FR-043). The position line, the map, and the legend are out of scope (FR-044)
- [x] T149 [P] [US4] Write the same tests for the one character in `UnitTest/FileTypes/Ultima1981SaveTests.cpp`, `UnitTest/FileTypes/Ultima1SaveTests.cpp`, and `UnitTest/FileTypes/Ultima2SaveTests.cpp`. Test that the line of six attributes can break only between two of them (FR-039)
- [x] T150 [P] [US4] Write tests in `UnitTest/FileTypes/UltimaPreviewTests.cpp` with an Ultima table at each form of the table, from the widest to the narrowest: each label is beside its value, the six attributes of Ultima I and II wrap to a second line in the narrowest pane, and a list wraps under its first item (FR-039, SC-007)
- [x] T151 [US4] Change the preview in `CassoEmuCore/Machines/Apple2/Common/Ultima3Save.cpp` (R-005)
- [x] T152 [US4] Change the preview in `CassoEmuCore/Machines/Apple2/Common/Ultima4Save.cpp`, with the stores, virtues, stones, runes, and items
- [x] T153 [US4] Change the preview in `CassoEmuCore/Machines/Apple2/Common/Ultima5Save.cpp`, with the equipment and the stores that were found
- [x] T154 [US4] Change the previews in `CassoEmuCore/Machines/Apple2/Common/Ultima1981Save.cpp`, `CassoEmuCore/Machines/Apple2/Common/Ultima1Save.cpp`, and `CassoEmuCore/Machines/Apple2/Common/Ultima2Save.cpp` to the record form
- [x] T155 [US4] Write tests in `UnitTest/FileTypes/Ultima3SaveTests.cpp` and `UnitTest/FileTypes/DiskSaveTableTests.cpp` for a disk with a roster and no party: it is recognized, has "No party is formed.", and lists its roster. A disk with other data in those sectors isn't recognized (FR-045)
- [x] T156 [US4] Recognize and preview that disk in `CassoEmuCore/Machines/Apple2/Common/Ultima3Save.cpp`, open it in `CassoEmuCore/Machines/Apple2/Common/UltimaSavedGame.cpp`, and confirm it on the disk from T006
- [x] T157 [US4] Write tests in `UnitTest/CassoExplorer/DiskImagePreviewerTests.cpp` for the 1981 disk's `NAME=` file, `U1.VARS`, `ROST`, `PRTY`, `ROSTER`, and `PRTY.DATA` selected inside an open image: the preview and the button are the same as for the disk (FR-003)
- [x] T158 [US4] Preview the saved game for those files in `CassoEmuCore/CassoExplorer/Browser/Preview/DiskImagePreviewer.cpp`, with the image for the editor
- [x] T159 [US4] Change the lines that `ScenarioTests/GameDataTests.cpp` compares for Ultima III and IV, and add on-demand tests of a disk of each other game
- [x] T160 [US4] Preview a disk of each game in Casso Explorer, and drag the splitter from the widest pane to the narrowest, by step 2 of `specs/064-ultima-character-editor/quickstart.md`. Agent

## Phase 16: The round trip in each game (US2)

**Goal**: FR-046, SC-002, SC-003, and SC-004 for each game.

Each task runs check C-2 with the dialog: note the values, edit every field, compare the image with its backup copy, confirm each value in the game, save in the game, and preview the disk again. Record the result in research.md, and fix each defect with a test.

- [x] T161 [US2] Run check C-2 for Ultima III on the disk from T005, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T162 [US2] Run check C-2 for Ultima IV on a save from T008, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T163 [US2] Run check C-2 for Ultima I (1986) on the disk from T009, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T164 [US2] Run check C-2 for Ultima (1981) on both images from T010, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T165 [US2] Run check C-2 for Ultima II on the disk from T011, and record it in `specs/064-ultima-character-editor/research.md`. Agent
- [x] T166 [US2] Run check C-2 for Ultima V on the disk from T012, and record it in `specs/064-ultima-character-editor/research.md`. Agent

## Phase 17: Polish

- [x] T182 Confirm that every game has its complete pages in the editor, with no empty page left, before the merge
- [X] T167 Get the owner's approval of every text in `specs/064-ultima-character-editor/contracts/character-editor-ui.md` that is in the dialogs, messages, tooltips, and previews, after the checks have settled the texts about equipment, and apply the changes (FR-012). Owner. The texts of the Location row, the Level dialog, the tooltips of disabled fields, and the Wizardry name were approved on 2027-01-01
- [x] T168 Walk every page of `UltimaCharacterDialog` and `UltimaLevelDialog` in each game with Tab, Shift+Tab, the access keys, the arrow keys, Space, Enter, and Esc, and with no mouse, by `specs/064-ultima-character-editor/quickstart.md` step 11 (FR-011, SC-005). Repeat for each combination of controls that are disabled or not displayed. Agent
- [x] T169 Run the rest of `specs/064-ultima-character-editor/quickstart.md` for every game, with the time to revive a party of four (SC-001), the time for the dialog to open and to write, and an image that is in a drive of a running Casso, which reloads it. Agent
- [x] T170 Look at the dialogs and the previews of every game in Casso Explorer, with `specs/064-ultima-character-editor/quickstart.md` as the guide. Owner. Done 2027-01-01
- [x] T171 Measure each `.cpp` file that this feature changes or adds, `CassoEmuCore/CassoExplorer/Model/UltimaEditSession.cpp` and `CassoEmuCore/CassoExplorer/UltimaCharacterDialog.cpp` first, and split one that is near the limit in `docs/class-design.md`
- [x] T172 Merge master into the branch, and fix what no longer compiles, by the Hazards section of `CLAUDE.md`
- [x] T173 Add the entries to `CHANGELOG.md` and `README.md`, after the texts in T167 are approved
- [x] T174 Run `scripts/CheckStyle.ps1 -Mode Tree`, and fix each finding
- [x] T175 Run the unit and machine suites, the analysis build, the unit suite under AddressSanitizer, and the scenario tests for disks and game data, with `scripts/RunJob.ps1` or `scripts/RunMergeGate.ps1`, before the merge to master

## Dependencies

- Phase 1's file tasks come first. Each disk task blocks only the checks that cite it. T004 blocks the disk tasks for a game whose program disk is missing.
- Phase 2 needs only the disks prepared for T014, and can be merged to master before the rest.
- Phases 3 and 4 come before Phase 5. T017 blocks the moves in Phase 3.
- Phase 5 blocks every game. Phase 6 blocks the use of the dialog on a disk.
- In each game's phase: the checks, then the decoder, the table and rules, the session, and the page. The check of a field's place blocks that field only, not the rest of the table. C-5 doesn't block a field, only the widening of its limit (FR-014). C-8 blocks the name field.
- Phases 7 to 12 are independent of each other, except that they change the same shared files. Ultima III is first since it is user story 1, and Phases 10 and 11 use the page from Phase 9.
- Phase 13 needs T051, T065, and T118 for the Level dialog, and Phases 8 and 12 for the stores.
- Phase 14 needs Phase 13 for the Party page.
- Phase 15 needs the decoders of Phases 7 to 12, and not the dialog.
- Phase 16 needs Phases 13 to 15. Phase 17 is last.

| Story | Phases |
|-------|--------|
| US1 | 7, 8, 12 |
| US2 | 7 to 13, 16 |
| US3 | 7 to 13 |
| US4 | 15 |
| US5 | 8, 13 |
| US6 | 7 to 13, with the magic points and spells in each game's table |
| US7 | 6 |
| US8 | 14 |
| US9 | 6 |

## Parallel Opportunities

- Phase 4: T024, T026, T028, and T030 are in separate files.
- Phase 5: T033 and T035 are in separate files.
- Phase 15: T148, T149, and T150 are in separate files, and it can run beside Phase 13.
- The checks in the game for different games can run at the same time, each in a separate copy of Casso. Their entries in research.md go in one at a time.
- The tables, the session, and the dialog are each one file for all games, so do the code tasks of Phases 7 to 14 in order.

## Implementation Strategy

All phases ship together, and every game in scope is in the release. No phase is a first release by itself.

1. Phases 1 to 6 have the shared code, the write path, and the first checks. Do the disk tasks early, since a missing disk stops a game's checks.
2. Phases 7 to 12 add one game at a time. Each is complete for its characters when its phase ends, and can be tested then.
3. Phases 13 to 15 add the Party page, the Level dialog, the actions, and the previews.
4. Phase 16 confirms each game, and Phase 17 prepares the merge.
5. A safe place, a membership change, or a field's place on the disk that a check doesn't confirm is left out, with the reason in research.md. Nothing is omitted for any other reason.
