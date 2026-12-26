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
section version   2 bytes   5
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
| Hard disks and 3.5-inch drives | `HIMG` | Each drive's part of the history, in `MachineStorage`'s order: the hard disk drives, then the 3.5-inch drives. See [Hard disks and 3.5-inch drives](#hard-disks-and-35-inch-drives) |
| Branch disks | `HBDV` | After 041 (R-011): per segment, its `BranchDiskVersion` entries |
| Resume | `HPOS` | The position and cycle the machine was at when saved; equal to the live end unless it was behind live |

The disks in the bays and drives at the save are the payload's and the disk images', as every state file has them. Until Phase 7, history is not saved while the disk store retains a 5.25-inch disk that left a bay, since its keyframes may refer to it: such a file is written with no section.

### Hard disks and 3.5-inch drives

**Update (2026-12-23)**: section version 4 has every path a disk had, and each hard disk and 3.5-inch disk that left its drive and is in a keyframe. Version 3 had only the write log of each hard disk in a drive and the number of each 3.5-inch disk in one, so history was not saved after a disk was changed, ejected or saved to a new file. A section in version 3 is ignored, and its state loads. In version 5, the cards in a keyframe's header don't have the 3.5-inch disks' paths, which are in the drives' state. A disk's new file is saved in the machine's settings, so the next machine to load the section can have another path in its cards. A section in version 4 is ignored too.

**Update (2026-12-26)**: in version 6, the cards in a keyframe's header have no disk images, as in the `Debugger` branch. Version 5 had the images' paths. A section in version 5 is ignored, and its state loads.

`HIMG` is a hard disk drive count, that many hard disk drives, a 3.5-inch drive count and that many 3.5-inch drives. Counts and byte lengths are 32-bit, except where noted.

| Record | Contents |
|---|---|
| Hard disk drive | Paths, write log, retained disks |
| 3.5-inch drive | Paths, the drive's 64-bit number for its disk (1 for an empty drive), a number list with the number of the disk in the drive at each keyframe in segment order, retained disks |
| Paths | Count, then the byte length and bytes of each path the disk had, from the first, which its keyframes have, to the latest. No paths for an empty drive |
| Number list | Count, then that many 64-bit numbers |
| Write log | The version now, 0 with no image; a number list with the version at each keyframe in segment order, 0 for a keyframe the image isn't in; then the 64-bit byte count and the bytes of the log (`BlockWriteLog::Export`), empty with no image |
| Retained disks | Count, then per disk: paths; whether it is a WOZ image; its write protection (image flag, user setting, read-only file, no permission, and the kind of the image flag); its file's identity when the disk was last on it (whether it is set, size, time), for a hard disk; the 3.5-inch drive's number for it; its write log, empty for a 3.5-inch disk; the image's 64-bit size, and the 64-bit byte count and bytes of the image packed with MSZIP |

Per stretch of a write log: base version, whether it forks and the version it forks from, its base blocks, and each write's version, block and content. A stretch that doesn't fork has every block written anywhere in the log in its base, so a version resolves the same whatever blocks the loaded image has.

A retained disk's image is as the image was when it was attached, in the same form as a disk image in the state file. A WOZ image's is its file as last read or written. The keyframes have the blocks or tracks written since, and a hard disk's are in its write log.

A retained disk that no keyframe is in is not saved.

**A retained disk is not written over a file another program changed**:

- A hard disk goes back to its file without a comparison only when the file has the saved identity. After "use the changed file" the identity is not set, and the disk then goes back only to a file with the same contents. Otherwise it stays in memory.
- A 3.5-inch disk is always compared with its file after a load, since the version numbers of its files are not saved. When the two differ, the disk is saved to a new file beside it.

**Paths at the load**: a disk can be saved to a new file between the save of the section and that of the state at exit, or as the state loads. The last saved path is the disk's path now when the two are the same, and an earlier path otherwise.

**Size**: a retained disk adds its packed image and its write log, which is not packed. A blank 800K ProDOS disk packs to about 2 KB and one with files to 20 to 30 KB, and a sparse 5 MB hard disk to about 27 KB. Full disks pack less.

## Reading

| Condition | Result |
|---|---|
| No bytes after the disk images | The state loads; history starts fresh at the load (a file saved with history off) |
| Bytes after the disk images of a file in version 5 | The file is damaged, and nothing loads |
| Section tag, version, size or hash wrong | The section is ignored; the state loads; history starts fresh; no message (FR-024) |
| `HFMT` differs from the running build's | As above |
| Any section fails to parse | As above |
| Arena larger than the current budget | The oldest groups are dropped, branches left behind first (FR-016), until it fits |
| Saved with another keyframe interval | As a bad section |
| The bays with media differ from `HMED`'s | As a bad section |
| The hard disks or 3.5-inch drives, or which of them have disks, differ from `HIMG`'s | As a bad section |
| A retained disk's image doesn't unpack to whole blocks, to the size of a 3.5-inch disk, or to a WOZ file; a keyframe has a version its write log doesn't, or a number no disk of the drive has | As a bad section |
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
