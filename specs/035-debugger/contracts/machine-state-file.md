# Contract: machine state file (`.cassostate`)

Version 5, 2026-12-22 (User Story 25, FR-420). Little-endian throughout.

## Header (28 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | magic `CASSOSTA` |
| 8 | 2 | format version: 5 |
| 10 | 2 | reserved, 0 |
| 12 | 8 | payload size, as stored, without the disk images |
| 20 | 8 | hash of the payload, as stored |

Loading fails on a format version above the reader's, a payload size that does
not match the file, or a hash that does not match, before any field is read.
Versions 1 to 4 came from test builds and fail as an old format. Version 4 has
no hard disk or 3.5-inch disk images, so a load would put older contents over a
newer file.

## Compression

The stored payload is the section's size before compression (u64), then the
section packed with the Windows Compression API's MSZIP algorithm (deflate)
in buffer mode. A size above 512 MB, or a stream that does not unpack to exactly
that size, is a damaged file.

## Payload: one `SFIL` section

Section header: tag `SFIL` (u32), version 5 (u16), size (u32).

| Field | Encoding |
|---|---|
| machine name | u32 length, then that many UTF-16 code units |
| ROM identity | u64 |
| disk count | u32, then per disk: slot u8, drive u8, format u8, path (u32 length + bytes), image (u32 length + bytes), has file identity u8, file size u64, file modified time u64, unflushed writes u8 |
| machine state | u32 length + bytes (`MachineStateStream::SaveState`) |
| saved at | u64 `FILETIME`, UTC |
| thumbnail | u32 length + PNG bytes, 280 by 192; length 0 for none |
| image count | u32, then per image: kind u8, slot u8, drive u8, path (u32 length + bytes), has file identity u8, file size u64, file modified time u64, write protected u8, unflushed writes u8, image size u64, position u64, packed size u64, hash of the packed bytes u64 |
| boot disk | its image file's path (u32 length + bytes, empty for none), slot u8, drive u8 |
| program | kind u8 (0 none, 1 a file on the host, 2 a file on a disk), path of the host file or disk image (u32 length + bytes), path on the disk (u32 length + bytes) |
| ProDOS prefix | u32 length + bytes |

A version 4 section has no boot disk, program or prefix, and loads with none. An
earlier version is a damaged file, and a newer one is a newer format.
The section must be read exactly, with nothing after it.

## Disk images

The payload is followed by the image of each hard disk and 3.5-inch disk, in the
order of the list, each packed with MSZIP separately. A position is counted from
the end of the payload. Kinds: 0 a hard disk's blocks, 1 a 3.5-inch disk's blocks
in ProDOS order, 2 a WOZ file. An image is the disk as it was attached; the
blocks and tracks written since are in the machine state. An image of more than
512 MB is not saved. A wrong position, size or hash is a damaged file.

The images are outside the section so that a drive's packed image is written to
the next save without packing it again.

## Disk image files changed after the save

Each disk is mounted from the bytes in the state. A changed file is found by its
size and time, and then by its bytes. The rules are the same for every type of
disk, and for a state the user loads and an automatic resume at startup or on a
machine switch:

| The disk's file | Unflushed writes 0 | Unflushed writes 1 |
|---|---|---|
| as it was at the save, or with the state's bytes | the disk is on its file | the writes are flushed to the file |
| changed | the disk is in memory, and a prompt appears | the disk goes to a new file, and a prompt appears |
| missing, locked by another program or unreadable | the disk is in memory, with the "Save as..." infobar | the disk goes to a new file, with a notice |
| write-protected, with the state's bytes | the disk is on its file, write-protected | the disk is in memory, with the "Save as..." infobar |

A new file that can't be written has the disk in memory instead. A new file is
beside the first one: `.hdv`, `.po` or `.woz` for a hard disk or 3.5-inch disk,
with the date and time in its file name. A 5.25-inch disk with a missing file has
the deleted-file prompt, and one with unflushed writes and a write-protected file
goes to a new file at its next flush, with a notice.

The prompt is "Disk modified outside Casso", with "Insert the modified disk" and
"Keep your current version", which is the default. Its first line is "This disk's
file changed after the state was saved." The same prompt appears for a file that
changes while the machine runs, with the first line for that case. The changed
file is never written.

- "Insert the modified disk" for a hard disk restarts the machine.
- "Insert the modified disk" puts the guest's disk in a new file first when the
  guest wrote to it since it was on a file.
- "Keep your current version" puts the disk in a new file when it isn't in one.
- Each changed disk has a prompt.

## Disks that can't be loaded

No disk image file has to open for a load to succeed. A load that fails for a
disk doesn't change the machine:

| Cause | Error |
|---|---|
| a packed image that doesn't unpack, a wrong hash or a wrong size | "The state file is incomplete or was modified." |
| an image that doesn't fit its drive, or a drive the machine doesn't have | the same; also an assert, since Casso doesn't write one |
| a disk in the machine with writes that can't be saved to any file | `"<file>" has changes that couldn't be saved, so nothing was loaded.` |
| any other failure | "The machine's state in the file could not be read, so nothing was loaded." |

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
  per machine kind. One that doesn't load is renamed
  `<machine name> <date> <time>.cassostate`, so the next exit doesn't replace it.
- Every write goes to a temporary file in the same folder, renamed over the
  target only once complete.

## Compatibility

From the first release that writes state files, every later version loads
each file a release wrote, for the same machine kind and ROM images; each
part's section is read at every version a release wrote. A file from a newer
version, a file saved with different ROM images, and a damaged file each fail
with their own message. `UnitTest/Fixtures/States/<version>/` has one state
per machine kind from each release.
