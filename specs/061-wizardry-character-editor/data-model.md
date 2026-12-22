# Data Model: Wizardry Character Editor

## WizardryCharacter (FileTypes)

The decoded editable fields of one record, and the means to put them back. A layout per game supplies the offsets: the 208-byte Wizardry I to III record ([research.md](research.md) R-001) or the 246-byte Wizardry V record (R-010). The Wizardry V layout has the swimming skill, which is read and not written, a one-word maze location, the saved party counters, and the active party's flag (R-013).

| Field          | Type                | Range or rule                                        |
|----------------|---------------------|------------------------------------------------------|
| index          | int                 | Record number in the character zone                  |
| name           | string              | Read-only                                            |
| password       | string              | 0 to 15 printable ASCII characters; converted as Wizardry III and V read it (R-002) |
| inMaze         | bool                | Set only by Return to town and Join party            |
| inParty        | bool                | Wizardry V's active party flag; cleared by Return to town and Join party |
| race, kind     | int                 | Read-only                                            |
| ageWeeks       | int                 | Edited as years 14 to 99; weeks past the year kept   |
| status         | int                 | 0 to 7; Lost only when Lost now (R-004)              |
| alignment      | int                 | Allowed set by class, or the one on the disk (R-003) |
| attributes[6]  | int                 | 3 to 18 each (R-006)                                 |
| gold           | uint64              | 0 to 999,999,999,999                                 |
| experience     | uint64              | 0 to 999,999,999,999                                 |
| level          | int                 | 1 to 9,999; highest level raised to match, or set to it for Wizardry V |
| hpLeft, hpMost | int                 | hpMost 1 to 9,999; hpLeft 0 to hpMost                |
| location[3]    | int                 | Set only by Return to town and Join party; one packed word for Wizardry V |
| swim           | int                 | Wizardry V's swimming skill before Agility; read-only |
| mazeState[24]  | byte                | Wizardry V's saved level flags and party counters; set only by Join party |
| items          | list of item, flags | Read-only; used for the alignment warning            |

Encoding writes only the bytes of edited fields. After an edit of the level, Strength, or Luck, `WizardryCombatFields` writes the fields computed from them (R-014). The attribute words are rewritten with the other bits of each word kept.

## CharacterEdit (Model)

- `original`: the record as read.
- `edited`: the working copy.
- `IsChanged()`: whether any field differs.
- `Validate()`: a list of field and message pairs; empty when valid.
- `GetWarnings()`: a list of messages for the alignment rules (R-003).

## RosterEditSession (Model)

- `fileBytes`: `SCENARIO.DATA` or `PLAYER.DATA` as read when the dialog opened.
- `game`: Wizardry I, II, III, or V, from the file.
- `active`, `lost`: the edits, split by their edited status, so a restored character moves to `active`.
- `outParties`: the parties out in the maze, one for each square, with the members, the location text, and why a character can't join, for Join party.
- `mazeLevels`: Wizardry V's maze levels, each with its walls and block origins, from the disk sides in the image's folder.
- `MakePartyMap(member)`: the map of a party's level with its square marked, or the text in its place.
- `ReturnToTown(i)`, `JoinParty(i, member)`: the actions in R-005.
- `Restore(i)`: the Lost restore rule in R-004.
- `SetStatus(i, status)`: sets the status. For a character that was Lost, any status except Dead, Ashes, and Lost applies the restore rule first.
- `CanCommit()`: true when an edit changed and every edit is valid.
- `BuildBytes()`: the file with every changed record encoded. Same size as `fileBytes`.

### State transitions

```
Lost ──Restore──▶ OK, in town
Lost ──status edit──▶ OK to Stoned, in town
Lost ──status edit──▶ Dead or Ashes (only the status changes)
In town ──Join party──▶ Out (location of chosen member)
Out ──Return to town──▶ In town (location zero, in-maze clear)
Any non-Lost ──status edit──▶ any non-Lost
```

## IRosterWriteTarget (Model interface)

- `IsSameFile(fileBytes) -> bool`: the file on the disk equals the bytes read at open (FR-021).
- `Write(bytes) -> Outcome`: the same-size, in-place rewrite (R-008). On failure, the image is not modified.
