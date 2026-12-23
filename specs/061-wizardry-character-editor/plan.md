# Implementation Plan: Wizardry Character Editor

**Branch**: `061-wizardry-character-editor` | **Date**: 2026-12-19 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/061-wizardry-character-editor/spec.md`

## Summary

Add "Edit characters..." to the preview of a Wizardry I, II, or III `SCENARIO.DATA`, or a Wizardry V `PLAYER.DATA`, and to Wizardry IV's `WERDNA.DATA` for its save slots. It opens a dialog that edits each character's password, status, alignment, hit points, age, gold, and attributes. Level and experience change through a Level dialog, and spells through a Spell book. The dialog can also restore Lost characters and move characters into or out of the maze. OK writes the changed records back into the file's existing blocks with a same-size Pascal rewrite. The preview has a map of every maze level. The record rules come from the Wizardry I source, the manuals, and the p-code of the later games ([research.md](research.md)).

## Technical Context

**Language/Version**: C++ stdcpplatest, MSVC v145

**Primary Dependencies**: Dxui (dialog and controls), CassoEmuCore FileTypes and CassoExplorer Model, `PascalVolume`, `DiskImageSession`

**Storage**: Disk image files through `DiskOperations` and `DurableCommit`

**Testing**: CppUnitTestFramework in `UnitTest/`, with synthetic records and a mocked write target

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application (Casso Explorer) over a core library

**Performance Goals**: The dialog opens and commits without a visible delay (a 59 KB file)

**Constraints**: A same-size write only. Bytes outside the edited fields stay the same. All or nothing on the image.

**Scale/Scope**: One file, at most a few dozen characters

## Constitution Check

| Principle                          | Status | Note                                                         |
|------------------------------------|--------|--------------------------------------------------------------|
| I. Code quality (EHM, layout)      | Pass   | New code follows copilot-instructions                         |
| II. Testing discipline, isolation  | Pass   | Codec, model, and in-place write tested on buffers and mocks |
| III. UX consistency                | Pass   | Follows the properties dialog's patterns                     |
| IV. Performance                    | Pass   | Small file                                                   |
| V. Simplicity                      | Pass   | One new volume method; no new framework                      |
| VI. Thin executable, testable core | Pass   | All logic in CassoEmuCore; the dialog's binding is thin       |

Post-design re-check: no violations.

## Project Structure

### Documentation (this feature)

```text
specs/061-wizardry-character-editor/
├── spec.md
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/character-editor-ui.md
└── checklists/requirements.md
```

### Source Code (repository root)

```text
CassoEmuCore/
├── FileTypes/
│   ├── WizardryCharacter.{h,cpp}          # record decode and encode, rules (R-001 to R-007, R-013)
│   ├── WizardryCombatFields.{h,cpp}       # the fields computed from level, Strength, and Luck (R-014)
│   ├── WizardryLevelRules.{h,cpp}         # experience, hit points, spell points, abilities (R-011, R-013)
│   ├── WizardrySpells.{h,cpp}             # a spell table per game (R-012)
│   ├── WizardryMaze.{h,cpp}               # Wizardry IV and V maze levels and places
│   ├── WizardryScenario.{h,cpp}           # + maps of every level, ages, "In a party"
│   ├── WizardryRoster.{h,cpp}             # + Wizardry IV and V maps, Wizardry IV slots
│   ├── WizardrySideCache.{h,cpp}          # decoded disk sides
│   ├── WizardryVolume.{h,cpp}             # files spread over disk sides
│   ├── WizardrySaveSlot.{h,cpp}           # Wizardry IV's save slot (R-015)
│   └── WizardryMessages.{h,cpp}           # Wizardry IV's messages (R-015)
├── Machines/Apple2/Common/
│   └── PascalVolume.{h,cpp}               # + RewriteInPlace (R-008), entries for files on another side
├── CassoExplorer/
│   ├── Model/
│   │   ├── RosterEditSession.{h,cpp}      # edits, validation, actions, BuildBytes
│   │   ├── IRosterWriteTarget.h
│   │   ├── WizardryLevelPlanner.{h,cpp}   # the Level dialog's model
│   │   ├── WizardryCharacterText.{h,cpp}  # text for the dialogs
│   │   ├── WizardrySlotSession.{h,cpp}    # Wizardry IV edits, copy, free
│   │   └── DiskOperations.{h,cpp}         # + RewriteFile, through PascalVolume::RewriteInPlace
│   ├── Browser/Preview/PreviewMaps.{h,cpp} # maps drawn on a background thread
│   ├── CassoExplorerCommands.{h,cpp}      # the button, on the preview's toolbar
│   ├── WizardryCharacterDialog.{h,cpp}    # Wizardry I, II, III, and V
│   ├── WizardryJoinDialog.{h,cpp}
│   ├── WizardryLevelDialog.{h,cpp}
│   ├── WizardrySpellBookDialog.{h,cpp}
│   ├── WizardrySpellGrid.{h,cpp}          # spell points by spell level
│   ├── WizardrySlotDialog.{h,cpp}         # Wizardry IV
│   ├── WizardrySlotCopyDialog.{h,cpp}
│   └── Window/
│       ├── Managers/ExplorerCommandManager.cpp     # the button's enabled state and tooltip
│       └── Managers/ExplorerProperties.cpp         # opens the dialogs, implements the write target
UnitTest/
├── FileTypes/Wizardry*Tests.cpp
├── CassoExplorer/RosterEditSessionTests.cpp, Wizardry*Tests.cpp, PreviewMapsTests.cpp
└── EmuTests/PascalVolumeTests.cpp           # + RewriteInPlace tests
```

**Structure Decision**: Follow the Apple file properties feature. The model goes beside `AppleFileProperties`, the dialog beside `AppleFilePropertiesDialog`, and the opener in `ExplorerProperties`.

## Phases (for /speckit-tasks)

1. **Codec**: `WizardryCharacter` decode and encode, plus the class, alignment, and range rules. Tests round-trip every field and confirm untouched bytes.
2. **In-place write**: `PascalVolume::RewriteInPlace` and `DiskOperations::RewriteFile`. Tests check a size mismatch, a missing file, and a directory identical to the original.
3. **Session model**: validation, warnings, Restore, Return to town, Join party, the stale-file check, and BuildBytes.
4. **Dialog and button**: the layout, keyboard order, and tooltips from the contract.
5. **Validation in the game**: the [quickstart.md](quickstart.md) steps. Record what the game shows for R-005 in research.md.
6. **Level rules**: the experience table read from the scenario, the hit point range, spell points, and spell learning, in a `WizardryLevelRules` class beside the codec, testable without a window (R-011).
7. **Spell table**: per game (R-012), with tests that every index matches the spell level ranges of R-011.
8. **Level dialog**: the slider, the hit point range, and the new spells, on a `LevelPlan` the session builds and applies.
9. **Spell and ability displays**: the spell grid, the line of known spells, the Spell book dialog, swings, and class abilities.
10. **Wizardry V**: levels, spells, abilities, and the maze location, from the game's code (R-013).
11. **Preview maps**: every maze level, drawn on a background thread after the text (FR-036).
12. **Combat fields**: written after an edit of the level, Strength, or Luck (R-014).
13. **Wizardry IV**: the save slot, the game's messages, and the saved games dialog (R-015).

## Risks

- **Join party on the Apple II Wizardry II and III**: resolved. Those releases have no restart (R-005), so the action works as Wizardry I's body grouping.
- **WOZ re-encode**: a scenario file that sits on a non-standard track is refused as a whole, with a clear message, rather than written in part.

- **Wizardry II rules**: R-011 comes from Wizardry I. The Level dialog is enabled for Wizardry II, and its results haven't been compared with the game (R-016). Wizardry III and V matched the game's sheets.

## Complexity Tracking

None.
