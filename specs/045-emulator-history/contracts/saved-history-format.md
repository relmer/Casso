# Contract: Saved History in a Machine State File

**Requirements**: FR-022 to FR-026, SC-007 | **Research**: R-010

`MachineStateFile` writes every save (the automatic state at exit and at a machine switch, and File > Save state) in format version 6. Version 6 is version 5 with an optional history section after the disk images. A file without history is written as version 6 with no section.

**Update (2026-12-22)**: 035-debugger took version 5 for the disk images that follow the payload (each hard disk's and 3.5-inch disk's image, a stream each), so the history section moved from version 4 to version 6 and from after the payload to after the images. A build without this feature reports a file in version 6 as from a newer Casso.

## File layout

```text
magic             8 bytes   "CASSOSTA"
format version    2 bytes   6
reserved          2 bytes   zero
payload size      8 bytes
payload hash      8 bytes   StateHash over the payload as stored
payload           as version 5: size before compression, then the 'SFIL' section packed with MSZIP
disk images       as version 5: the image of each hard disk and 3.5-inch disk in the payload's list
history section   optional; present when the file continues past the disk images
```

All values are little-endian. A reader checks the header, the payload size and the payload hash first, as version 5 does; the history section is read only after the payload and the disk images parse.

## History section

```text
tag               4 bytes   'HIST'
section version   2 bytes   3
reserved          2 bytes   zero
body size         8 bytes
body hash         8 bytes   StateHash over the body
body              a StateWriter stream of the sections below, in this order, stored unpacked
```

The body is not compressed: the keyframes in it are packed already (XPRESS, by `KeyframeStore`).

| Section | Tag | Contents |
|---|---|---|
| Fingerprint | `HFMT` | 64-bit checksum over the tag and version of every top-level section each state part of the machine writes (`MachineHost::ComputeStateFingerprint`) |
| Settings | `HSET` | `intervalCycles`, `wholeEvery`, `longestGroup` |
| Segments | `HSEG` | Segment count; per segment: `id`, `parent` (0 for a branch forked from the active path), `forkPosition`, `forkCycle`, `firstJournalIndex`, `leftAtWallTime`, live-end position and cycle, keyframe count; then the next branch id. The first segment is the active path, whose id, parent and fork fields are zero; the branches left behind follow, oldest first |
| Keyframes | `HKEY` | Per segment, oldest first: every `KeyframeInfo` field, and the keyframe's offset into `HARN` |
| Arena | `HARN` | Byte count, then the packed bytes and side bytes of every keyframe, end to end in segment order |
| Journal | `HJRN` | Per segment: entry count, then every `InputRecord` field; the active path's are the journal's from its first index |
| Media | `HMED` | Per bay with a medium: slot, drive and the medium's id, which the keyframes use for it |
| Hard disks and 3.5-inch drives | `HIMG` | Per hard disk drive, in `MachineStorage`'s order: the version of its write log at the save, 0 when it has no image, and its version at each keyframe in segment order, 0 for a keyframe the image isn't in, then the byte count and bytes of the write log (`BlockWriteLog::Export`), empty with no image. Per stretch of the log: base version, whether it forks and the version it forks from, its base blocks, and each write's version, block and content. A stretch that doesn't fork has every block written anywhere in the log in its base, so a version resolves the same whatever blocks the loaded image has. Then, per 3.5-inch drive, the drive's number for its disk |
| Branch disks | `HBDV` | After 041 (R-011): per segment, its `BranchDiskVersion` entries |
| Resume | `HPOS` | The position and cycle the machine was at when saved; equal to the live end unless it was behind live |

The disks themselves are the payload's, as every state file has them. Until Phase 7, history is not saved while the disk store retains a disk that left a bay, since its keyframes may refer to it: such a file is written with no section.

The same applies to a hard disk whose image was changed or that a state load replaced in the history, and to a 3.5-inch disk that was written, changed or ejected in it: the file has only the images in the drives at the save, and a keyframe from before then needs the earlier ones. A hard disk written in the history is saved, since its write log has the earlier blocks. It applies to a 3.5-inch disk saved to a new file too, because another program changed its file: the keyframes have the earlier path.

## Reading

| Condition | Result |
|---|---|
| No bytes after the disk images | The state loads; history starts fresh at the load (a file saved with history off) |
| Bytes after the disk images of a file in version 5 | The file is damaged, and nothing loads |
| Section tag, size or hash wrong | The section is ignored; the state loads; history starts fresh; no message (FR-024) |
| `HFMT` differs from the running build's | As above |
| Any section fails to parse | As above |
| Arena larger than the current budget | The oldest groups are dropped, branches left behind first (FR-016), until it fits |
| Saved with another keyframe interval | As a bad section |
| The bays with media differ from `HMED`'s | As a bad section |
| The hard disks or 3.5-inch drives, or which of them have disks, differ from `HIMG`'s | As a bad section |
| All present and valid | Each bay's medium is given its saved id, and the id counter moves past it; the store is rebuilt with these segments; the machine state is the live end of the active branch, where a boundary keyframe is taken; the machine then seeks to `HPOS`, paused |

**Rules**:

- The state in the payload is always the live end of the active branch. A save made behind live seeks there first and records the position on screen in `HPOS` (R-010, FR-020).
- Loading a file with a history section replaces the current history. Loading one without makes the load a marked point in the current history (`InputKind::StateLoad`), and forks it when the machine is behind live (FR-025).
- With history off, a save writes no section, and a load ignores any section.

## Writing

The section is laid out from the store directly: settings, segments, keyframe infos, then each keyframe's stored bytes copied in order, so the file has none of the arena's free space. The writer waits for keyframes in flight to finish packing before laying out the arena. At exit, the section is built as the CPU thread stops, before recording stops, and the automatic save then writes it to the temporary file the state file already uses, and renames it over the old file.

## Tests

- Round trip: a history with forks, saved and loaded, has the same segments, keyframe checksums, journal records and fork marks, and a branch switch after the load lands at the branch's live end with its checksum (SC-004, SC-007).
- Each discard row above, from synthetic bytes: the state loads, history is fresh, and no error is reported.
- A file in format version 5 or older loads, with no history.
