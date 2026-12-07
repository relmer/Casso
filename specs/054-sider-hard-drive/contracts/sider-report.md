# Contract: Sider report

The report is two files in a folder the user picks, and optionally a third.

| File | Contents |
|---|---|
| `SiderReport.txt` | The findings, as text |
| `SiderReport.bin` | The bytes read, as tagged entries |
| `SiderDrive.img` | The whole drive, when the user accepts the pull |

## Steps

1. Sider probe (`link-whole-drive-unit.md`).
2. List block devices.
3. Read sectors 0 and 1 of the whole-drive unit.
4. With a Sider table: for each partition, read its structural sectors (a
   DOS volume's VTOC and first catalog sector, a CP/M volume's first
   directory sector, a ProDOS volume's block 2, a Pascal unit's block 2).
5. Read the first sector of each alternate track. After a failure, request
   sense.
6. Read a run of 256 blocks from the first ProDOS volume, or from block 0
   with no table, and time it.
7. Offer the whole-drive pull.

The drive is accessed only by the reads of steps 1 to 6. No step writes.

## `SiderReport.txt`

Sections, in order, each with a heading line:

- **Report**: Casso Explorer's version, the date, the link's kind and speed,
  the link program's and block module's versions.
- **Slots**: each slot's five signature bytes and what they identify.
- **Card**: the slot, the ROM's size, CRC-32 and SHA-1, and whether it is
  the known Multi-OS ROM.
- **Status register**: each sample with its label, in hex.
- **Drive**: cylinders, heads, alternate tracks and size from the table, or
  that sector 0 or sector 1 was not recognized, with a hex dump of both.
- **Partitions**: one line each: kind, number or letter, first sector, size,
  and "found" or what was read in its place.
- **Alternate tracks**: one line each: track, "read" or the error and the
  four sense bytes.
- **Timing**: blocks, seconds and bytes a second.
- **Whole drive**: whether it was pulled, the time, and unread sectors.

A step that fails writes its error in its section and the report goes on.

## `SiderReport.bin`

Entries, each: a four-byte tag, a four-byte number (a sector, or 0), a
four-byte length, then the bytes. Numbers are little-endian. Tags:

| Tag | Number | Bytes |
|---|---|---|
| `ROM ` | 0 | The card's 2K ROM: `$C800-$CEFF`, then the slot page |
| `STAT` | 0 | The probe's status page |
| `SECT` | The sector | One sector |
| `SENS` | The sector whose read failed | Whether request sense failed, then the four sense bytes |

`SiderReport` has a reader for the file, used by the tests and for reading a
tester's report.
