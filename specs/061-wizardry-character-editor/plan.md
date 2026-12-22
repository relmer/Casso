# Implementation Plan: Wizardry Character Editor

**Branch**: `061-wizardry-character-editor` | **Date**: 2026-12-19 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/061-wizardry-character-editor/spec.md`

## Summary

Add "Edit characters..." to the preview of a Wizardry I, II, or III `SCENARIO.DATA`, or a Wizardry V `PLAYER.DATA`, and to Wizardry IV's `WERDNA.DATA` for its save slots. It opens a dialog that edits each character's password, status, alignment, level, hit points, age, gold, experience, and attributes. The dialog can also restore Lost characters and move characters into or out of the maze. OK writes the changed records back into the file's existing blocks with a same-size Pascal rewrite. The record rules come from the Wizardry I source and the manuals ([research.md](research.md)).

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
│   └── WizardryCharacter.{h,cpp}          # record decode and encode, rules (R-001 to R-007)
├── Machines/Apple2/Common/
│   └── PascalVolume.{h,cpp}               # + RewriteInPlace (R-008)
├── CassoExplorer/
│   ├── Model/
│   │   ├── RosterEditSession.{h,cpp}      # edits, validation, actions, BuildBytes
│   │   ├── IRosterWriteTarget.h
│   │   └── DiskOperations.{h,cpp}         # + RewriteFile, through PascalVolume::RewriteInPlace
│   ├── WizardryCharacterDialog.{h,cpp}    # the dialog
│   └── Window/
│       ├── Panes/Preview/PreviewTextView.{h,cpp}   # the button
│       └── Managers/ExplorerProperties.cpp         # opens the dialog, implements the write target
UnitTest/
├── FileTypes/WizardryCharacterTests.cpp
├── CassoExplorer/RosterEditSessionTests.cpp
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
9. **Spell and ability displays**: the spell point lines, the known-spells list, the Spell book dialog, swings, and class abilities.

## Risks

- **Join party on the Apple II Wizardry II and III** depends on whether those releases have a restart (R-005). If they don't, the action works as Wizardry I's body grouping.
- **WOZ re-encode**: a scenario file that sits on a non-standard track is refused as a whole, with a clear message, rather than written in part.

- **Wizardry II, III, and V rules**: R-011 comes from Wizardry I. Each other game's Level dialog stays disabled until its rules are checked in the game.

## Complexity Tracking

None.
