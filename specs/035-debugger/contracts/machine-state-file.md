# Contract: machine state file (`.cassostate`)

Version 5, 2026-12-22 (User Story 25, FR-420). Little-endian throughout.

## Header (28 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | magic `CASSOSTA` |
| 8 | 2 | format version: 5 |
| 10 | 2 | reserved, 0 |
| 12 | 8 | payload size, as stored; from version 5, without the disk images |
| 20 | 8 | hash of the payload, as stored |

Loading fails on a format version above the reader's, a payload size that does
not match the file, or a hash that does not match, before any field is read.
Version 4 has no hard disk or 3.5-inch disk images, and those disks come from
their files. Versions 1 to 3 came from test builds and fail as an old format: their
machine state has no list of its cards.

## Compression

The stored payload is the section's size before compression (u64), then the
section packed with the Windows Compression API's MSZIP algorithm (deflate)
in buffer mode. A size above 512 MB, or a stream that does not unpack to exactly
that size, is a damaged file.

## Payload: one `SFIL` section

Section header: tag `SFIL` (u32), version (u16), size (u32). Version 2 adds
the saved time and the thumbnail; a version 1 section ends after the machine
state. Version 3 adds four fields to the end of each disk. Version 4 adds the
list of hard disk and 3.5-inch disk images.

| Field | Encoding |
|---|---|
| machine name | u32 length, then that many UTF-16 code units |
| ROM identity | u64 |
| disk count | u32, then per disk: slot u8, drive u8, format u8, path (u32 length + bytes), image (u32 length + bytes), then from v3: has file identity u8, file size u64, file modified time u64, unflushed writes u8 |
| machine state | u32 length + bytes (`MachineStateStream::SaveState`) |
| saved at (v2) | u64 `FILETIME`, UTC |
| thumbnail (v2) | u32 length + PNG bytes, 280 by 192; length 0 for none |
| image count (v4) | u32, then per image: kind u8, slot u8, drive u8, path (u32 length + bytes), has file identity u8, file size u64, file modified time u64, write protected u8, unflushed writes u8, image size u64, position u64, packed size u64, hash of the packed bytes u64 |

Section versions 1 through the reader's own load; the section must be read
exactly, with nothing after it.

## Disk images (format version 5)

The payload is followed by the image of each hard disk and 3.5-inch disk, in the
order of the list, each packed with MSZIP separately. A position is counted from
the end of the payload. Kinds: 0 a hard disk's blocks, 1 a 3.5-inch disk's blocks
in ProDOS order, 2 a WOZ file. An image is the disk as it was attached; the
blocks and tracks written since are in the machine state. An image of more than
512 MB is not saved. A wrong position, size or hash is a damaged file.

The images are outside the section so that a drive's packed image is written to
the next save without packing it again.

## Disk image files changed after the save

Each disk is mounted from the bytes in the state. A disk whose image file has
another identity and other bytes than the state is handled a moment later:

| Load | Unflushed writes 0 | Unflushed writes 1 |
|---|---|---|
| the user loads a state file | a prompt offers the file or the state's disk | the state's disk goes to a new file, then the prompt |
| automatic resume, at startup or on a machine switch | the file is mounted with no prompt | the state's disk goes to a new file, then the prompt |

A hard disk or 3.5-inch disk follows the same table, with these additions:

- A file with the same size and time, or the same bytes as the state's disk, is
  back in the drive, and unflushed writes are flushed to it.
- When a hard disk's changed file is used, the machine restarts. An automatic
  resume that uses one starts cold, with a notice.
- When the file is missing, the state's disk is in memory, or in a new file when
  it had unflushed writes. A hard disk in memory has the infobar with "Save
  as...".
- A write-protected file with the same bytes is in the drive, and a disk with
  unflushed writes is in memory.
- A new file is beside the first one: `.hdv`, `.po` or `.woz`, with the date and
  time in its file name.

## Machine state header

The machine state opens with a `MACH` section, version 4: the machine name
(u32 length, then UTF-16 code units), the ROM identity (u64), the cards (u32
length, then UTF-8 JSON from `MachineCards::Write`: `languageCard`, `slots`
and `ports` as a machine config lists them), the media ID in each drive bay,
the part count, and the power-on Prng. A state whose cards differ from the
machine's doesn't load into it.

The ROM identity is a hash of the machine's ROM images. A slot page with
Casso's firmware, for the parallel printer card or the ThunderClock, is hashed
as a fixed ID and not its bytes, so a change to that firmware doesn't stop a
state from loading.

## Locations

- Default folder: `%LOCALAPPDATA%\Casso\SavedState\`.
- Automatic state: `<machine name>.autosave.cassostate` in that folder, one
  per machine kind.
- Every write goes to a temporary file in the same folder, renamed over the
  target only once complete.

## Compatibility

From the first release that writes state files, every later version loads
each file a release wrote, for the same machine kind and ROM images; each
part's section is read at every version a release wrote. A file from a newer
version, a file saved with different ROM images, and a damaged file each fail
with their own message. `UnitTest/Fixtures/States/<version>/` has one state
per machine kind from each release.
