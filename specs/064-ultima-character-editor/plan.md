# Implementation Plan: Ultima Character Editor

**Branch**: `064-ultima-character-editor` | **Date**: 2026-12-23 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/064-ultima-character-editor/spec.md`

## Summary

Add "Edit characters..." to the preview of every Ultima saved game: the 1981 original, the 1986 re-release, and Ultima II to V. It opens one dialog whose fields come from a table for each game. The dialog edits the characters, the party's stores, Ultima IV's quest progress, and who is in the party, and can move a stranded party to a safe place. In the games with a party, a "Party" entry is at the top of the character list. OK writes the changed sectors in one operation, after a backup copy of the image. The Ultima previews get the layout of the Wizardry previews.

The offsets come from this repository's decoders and from published notes. The published ones, and every rule, need a check in the game before the editor writes them ([research.md](research.md)).

## Technical Context

**Language/Version**: C++ stdcpplatest, MSVC v145

**Primary Dependencies**: Dxui (dialog and controls), the Ultima decoders in `CassoEmuCore/Machines/Apple2/Common`, CassoExplorer Model, `DiskImageSession`

**Storage**: Disk image files, through `DiskOperations` and `DiskImageSession::SaveAndCommit`

**Testing**: CppUnitTestFramework in `UnitTest/`, with disks built in memory and a mocked `IRosterWriteTarget`

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application (Casso Explorer) over a core library

**Performance Goals**: The dialog opens and commits without a visible delay on a 140K image

**Constraints**: The number of sectors stays the same, and a sector-order image file stays the same size. A WOZ file's size can change, since its `CASS` chunk is written again (FR-030). Bytes of the sectors outside the edited fields, and the values the game derives from them, stay the same. All or nothing on the image. A field whose place on the disk isn't confirmed in the game isn't written, and one whose cap isn't confirmed is limited to the highest value seen on a real save.

**Scale/Scope**: Six formats, and at most 20 characters on a disk

No item is marked NEEDS CLARIFICATION. The facts that are open are listed in research.md, each with the check that settles it.

## Constitution Check

| Principle                          | Status | Note                                                                |
|------------------------------------|--------|---------------------------------------------------------------------|
| I. Code quality (EHM, layout)      | Pass   | New code follows copilot-instructions and docs/class-design.md      |
| II. Testing discipline, isolation  | Pass   | Codecs, session, and write tested on buffers and mocks, with no files |
| III. UX consistency                | Pass   | The Wizardry editor's layout, texts, and backup copy                |
| IV. Performance                    | Pass   | One 140K buffer                                                     |
| V. Simplicity                      | Pass   | One session and one dialog for six games, one new disk operation    |
| VI. Thin executable, testable core | Pass   | All logic in CassoEmuCore; the dialog's binding is thin             |

Post-design re-check: no violations.

## Project Structure

### Documentation (this feature)

```text
specs/064-ultima-character-editor/
├── spec.md
├── survey.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/character-editor-ui.md
├── checklists/requirements.md
└── tasks.md
```

### Source Code (repository root)

```text
CassoEmuCore/
├── CassoEmuCore.vcxproj                   # + the new files
├── Machines/Apple2/Common/
│   ├── Ultima1981Save.{h,cpp}             # + WriteFloat (R-003), and the preview's records (R-005)
│   ├── Ultima1Save, Ultima2Save, Ultima3Save, Ultima4Save, Ultima5Save
│   │                                      # + the fields the previews don't have, and the records
│   ├── UltimaFields.{h,cpp}               # reads and writes one field in a buffer, by encoding (R-004)
│   ├── UltimaGameTables.{h,cpp}           # each game's fields, lists, and caps (R-007 to R-015)
│   ├── UltimaRules.{h,cpp}                # levels, magic points, and equipment by class
│   ├── UltimaParty.{h,cpp}                # members added and removed, and the safe locations
│   ├── UltimaSavedGame.{h,cpp}            # a disk's saved game, decoded for the editor
│   ├── UltimaPreview.{h,cpp}              # the characters and the party of every game's preview (R-005)
│   ├── Dos33Volume.{h,cpp}                # + the buffer offsets of a file's bytes (R-001)
│   └── ProDosVolume.{h,cpp}               # the same
├── FileTypes/
│   └── DecodedFile.h, DiskSaveTable.{h,cpp}  # + which Ultima game a preview is, for the button
├── CassoExplorer/
│   ├── Model/
│   │   ├── UltimaEditSession.{h,cpp}      # edits, validation, warnings, actions, and Commit
│   │   ├── UltimaLevelPlanner.{h,cpp}     # the Level dialog's model
│   │   ├── EditSessionTools.{h,cpp}       # factored out of RosterEditSession (R-006)
│   │   ├── DiskImageBackup.{h,cpp}        # factored out of ExplorerProperties.cpp (R-002)
│   │   ├── ImageSectorsTarget.{h,cpp}     # IRosterWriteTarget over the whole disk (R-002)
│   │   ├── DiskOperations.{h,cpp}         # + ReadRawSectors and WriteSectors (R-001)
│   │   ├── PreviewDecoder.cpp             # + the Ultima game and its characters, for the button
│   │   └── RosterEditSession, WizardrySlotSession
│   │                                      # call EditSessionTools (R-006)
│   ├── Browser/Preview/
│   │   └── DiskImagePreviewer.cpp         # the saved game's file inside an open image (FR-003)
│   ├── CharacterPanel.{h,cpp}             # factored out of WizardryCharacterPanel (R-006)
│   ├── UltimaCharacterDialog.{h,cpp}
│   ├── UltimaLevelDialog.{h,cpp}
│   ├── WizardryCharacterDialog, WizardrySlotDialog, WizardryLevelDialog, WizardrySpellBookDialog
│   │                                      # use CharacterPanel (R-006)
│   └── Window/Managers/
│       ├── ExplorerCommandManager.cpp     # the button's enabled state and tooltip
│       ├── ExplorerPreviewManager.cpp     # the button on an Ultima preview
│       └── ExplorerProperties.cpp         # + ShowUltimaCharacters
UnitTest/
├── FileTypes/Ultima*SaveTests.cpp         # + the new fields and records
├── FileTypes/UltimaFieldsTests.cpp, UltimaGameTablesTests.cpp, UltimaRulesTests.cpp
├── FileTypes/UltimaPartyTests.cpp, UltimaSavedGameTests.cpp
├── FileTypes/DiskSaveTableTests.cpp       # + the game of each disk, and a roster with no party
├── EmuTests/Dos33VolumeTests.cpp, ProDosVolumeTests.cpp
│                                          # + the buffer offsets of a file's bytes
├── CassoExplorer/UltimaEditSessionTests.cpp, UltimaLevelPlannerTests.cpp
├── CassoExplorer/EditSessionToolsTests.cpp, DiskImageBackupTests.cpp, ImageSectorsTargetTests.cpp
├── CassoExplorer/RosterEditSessionTests.cpp
│                                          # tests of the moved functions go to EditSessionToolsTests
├── CassoExplorer/DiskOperationsTests.cpp, DiskImagePreviewerTests.cpp, RecordTableRowsTests.cpp
└── UnitTest.vcxproj                       # + the new files
ScenarioTests/
├── GameDataTests.cpp                      # the card lines that change with the preview
├── UltimaWriteTests.cpp                   # on-demand writes to a copy of a test disk
└── ScenarioTests.vcxproj                  # + the new file
CHANGELOG.md, README.md
```

**Structure Decision**: The codecs go beside the decoders. The session goes beside `RosterEditSession`, and the dialogs beside the Wizardry ones. Parts used by both editors move out of the Wizardry classes first, one commit each, with no change in behavior.

## Phases (for /speckit-tasks)

1. **Shared parts**: the moves in R-006. The Wizardry tests pass with no change to what they check.
2. **Write path**: file offsets for DOS 3.3 and ProDOS, `WriteSectors`, `ImageSectorsTarget`, and the backup copy. Tests check a size mismatch, a changed disk, a failed backup, and identical bytes outside the edit.
3. **First checks in the game**: C-1, C-3 to C-5, C-7, and C-8 for each game they apply to, and C-9 to C-12 and C-14, on test disks. The name field is editable only after C-8. Record each result in research.md, and correct the tables. Fix the Ultima III food in the preview if C-12 confirms the defect.
4. **Fields**: `UltimaFields`, `WriteFloat`, and a table for each game, in which only the fields with a confirmed place are written, each with the limit in FR-014. A test for each game writes and reads back every field.
5. **Session model**: validation, warnings, the status rule, Undo changes, and the changed-disk check.
6. **Previews**: paired attributes, the heading line, mixed case, and every field the editor can change.
7. **Dialog and button**: the layout, the "Party" entry, keyboard order, and tooltips from the contract. Selecting the file inside an open image has the same preview (FR-003), and an Ultima III disk with no party has one (FR-045).
8. **Level dialog**: Ultima III, IV, and V, each after its C-4.
9. **Party**: members added and removed, after C-13, C-15, and C-16.
10. **Safe location**: the action, in each game that passes C-6.
11. **Ultima V's stores and equipment**: after C-16.
12. **Final checks**: C-2 for every game, and [quickstart.md](quickstart.md).

A game whose checks are done can be finished before the others. Ultima IV has the most complete sources, and Ultima III is the first user story, so they come first.

## Risks

- **Ultima V**: no Apple II source was found for its stores and equipment. Finding them by comparing saves is the largest unknown in the feature. A field that isn't found isn't in the dialog.
- **Ultima III test disk**: the owner's disk stops the game at an unreadable sector, so the checks need a playable one.
- **Two sources are changed or cracked games**: S-7 is a remaster, and S-1 is from a crack. A rule can differ from the original disk.
- **Ultima III releases**: the hit points for a level may differ between releases.
- **WOZ writes**: a changed track that can't be decoded in full makes the write fail as a whole, with a message.
- **Safe location**: a vehicle in use may be lost. The action isn't offered in a game where C-6 finds a state the game can't resume.

## Complexity Tracking

None.
