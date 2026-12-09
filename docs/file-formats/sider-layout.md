# Sider Multi-OS drives

The First Class Peripherals Sider is a SASI hard disk for the Apple II: a
Xebec S1410 controller in an external case, cabled to a host adapter card,
usually in slot 7. The 10 MB Sider, the 20 MB Sider ][ and the 20 MB Sider D2
ship with the Multi-OS ROM, part 103684C, and SiderWare, which divides the
drive among DOS 3.3, CP/M, ProDOS and Apple Pascal. This document is the
specification for reading such a drive.

The later 40 MB and 90 MB Siders, and older Siders refitted with a third-party
ProDOS-only ROM, use a different layout. See [Other Sider layouts](#other-sider-layouts).

Source of the facts: a 20 MB drive formatted by SiderWare's Installation
Utility 3.00 (1/20/86) in MAME, twice, with different partition sizes. See
[How this was found](#how-this-was-found). The Sider User's Guide (First Class
Peripherals, 1985, P/N 106109-01) has the parameter block and the system
area in its Technical Addenda, pages 141 to 143, for an earlier release of
SiderWare. Its fields match the drives, with the exceptions
under [Where the field meanings come from](#where-the-field-meanings-come-from).

## Drive

- Sectors are 256 bytes, 32 to a track. A track here is one head on one
  cylinder, so track t starts at sector t × 32.
- The 20 MB drive has 612 cylinders and 4 heads: 2,448 tracks, 20,054,016
  bytes. The last 24 tracks are alternates for bad tracks.
- The 10 MB drive has 612 cylinders and 2 heads: 1,224 tracks, 10,027,008
  bytes. The last 12 tracks are alternates.
- An image is the drive's sectors in order, with no header.
- The formatter fills every sector with `$6C`.

## Sector 0: boot

Sector 0 contains the 6502 boot code that the host adapter ROM loads. Bytes
`$D0` through `$E8` are the ASCII text `FIRST CLASS PERIPHERIALS` (sic).
Tracks 0 through 31 (sectors 0 to 1023) are the boot track and SiderWare's
system area. From the user's guide:

| Sectors | Contents |
|---|---|
| 0 | Boot code. The ROM loads it at `$0800` and jumps to it |
| 1 | Partition table (the guide's "parameter block") |
| 2 to 36 | DOS boot image, loaded at `$9D00` to `$BFFF` |
| 37 to 84 | RAM card image for DOS |
| 85 to 135 | CP/M boot image, part 1 |
| 136 to 255 | Reserved |
| 256 to 258 | CP/M boot image, part 2 |
| 259 to 462 | Free for applications, allocated from 462 down |
| 463 to 1023 | DOS volume `$FD`, the backup utility's volume |

## Sector 1: partition table

Multi-byte values are little-endian unless marked. `$FF` fills every byte
the table doesn't use.

| Offset | Size | Value |
|---|---|---|
| `$00` | 1 | Number of small DOS volumes |
| `$01` | 1 | Check byte: `$00` EOR `$A5` |
| `$02` | 1 | Interleave the drive was formatted with: `$10`, 16 |
| `$04` | 1 | Total number of DOS volumes, small and large |
| `$05` | 1 | `$01` in both drives; meaning unknown |
| `$18` | 1 | Check byte: (`$20` + `$21`) EOR `$A5`. `$B7` for both drive sizes |
| `$19` | 9 | Xebec drive parameters, big-endian: cylinders (2), heads (1), reduced write current cylinder (2), write precompensation cylinder (2), ECC burst length (1), control byte (1) |
| `$29` | 15 | CP/M volume A disk parameter block |
| `$38` | 15 | CP/M volume B disk parameter block |
| `$47` | 1 | `$00` when CP/M volume A is online |
| `$48` | 1 | `$00` when CP/M volume B is online |
| `$50` | 1 | `$09`: the first Pascal unit of the next two entries |
| `$51` | 2 | Pascal unit 9, first track |
| `$53` | 2 | Pascal unit 10, first track |
| `$64` | 8 | Installation release date, `01/20/86`, some characters with bit 7 set |
| `$6C` | 8 | Date the partitions were last changed, in the same form |
| `$74` | 8 | Date of the last backup, or `$FF` bytes before the first backup |
| `$82` | 15 | CP/M volume C disk parameter block |
| `$91` | 15 | CP/M volume D disk parameter block |
| `$A0` | 1 | `$00` when CP/M volume C is online |
| `$A1` | 1 | `$00` when CP/M volume D is online |
| `$A3` | 2 | ProDOS drive 1, first track |
| `$A5` | 2 | ProDOS drive 1, size in 512-byte blocks |
| `$A7` | 1 | ProDOS drive 1 status, unused: `$00` |
| `$A8` | 2 | ProDOS drive 2, first track |
| `$AA` | 2 | ProDOS drive 2, size in 512-byte blocks |
| `$AC` | 1 | ProDOS drive 2 status, unused: `$00` |
| `$AD` | 1 | `$0B`: the first Pascal unit of the next two entries |
| `$AE` | 2 | Pascal unit 11, first track |
| `$B0` | 2 | Pascal unit 12, first track |
| `$FF` | 1 | Number of alternate tracks: `$18`, 24 |

The 20 MB drive's parameters at `$19` are `$02 $64 $04 $02 $64 $02 $64 $0B
$07`: 612 cylinders, 4 heads, 612, 612, 11, 7. The installer displays the
same values under "Sider Characteristics".

The 10 MB drive has 612 cylinders and 2 heads, not 306 cylinders and 4
heads. Its image is the same 10,027,008 bytes. **Checked** (T024): the
installer's 10 MB choice in MAME, default partitions. Its "Sider
Characteristics" screen lists 612 cylinders, 2 heads, reduce write cylinder
612, pre-comp cylinder 612, control byte 7, 12 alternate tracks and
interleave 16. Its default partitions:

| Partition | Installer's figures | First track | Size |
|---|---|---|---|
| DOS 3.3 | 8 small and 3 large volumes, 11.4% and 12.3% | | |
| CP/M A to D | 2.37 MB, 24.9% | 323, 399, 475, 551 | 75 on the screen, DSM `$012F` |
| ProDOS 1 and 2 | 2.37 MB, 4,864 blocks, 24.9% | 628, 780 | 2,432 blocks each |
| Pascal 9 to 12 | 2.17 MB, 4,448 blocks, 22.8% | 933, 1002, 1071, 1140 | 1,104, 1,104, 1,104, 1,136 blocks |

Its sector 1 differs from the 20 MB drive's default table at these bytes:

| Offset | 10 MB | 20 MB |
|---|---|---|
| `$00`, `$01` | `$08 $AD` | `$11 $B4` |
| `$04` | `$0B` | `$17` |
| `$1B` (heads) | `$02` | `$04` |
| DSM at `$2E`, `$3D`, `$87` | `$012F` | `$025F` |
| DSM at `$96` | `$012F` | `$0267` |
| OFF at `$36`, `$45`, `$8F`, `$9E` | `$0143 $018F $01DB $0227` | `$0276 $030E $03A6 $043E` |
| `$51`, `$53` | `$03A5 $03EA` | `$073C $07CA` |
| `$A3`, `$A5` | `$0274 $0980` | `$04D9 $1310` |
| `$A8`, `$AA` | `$030C $0980` | `$060A $1310` |
| `$AE`, `$B0` | `$042F $0474` | `$0858 $08E6` |
| `$FF` | `$0C`, 12 | `$18`, 24 |

Every other byte matches, the drive parameters at `$19` included apart
from the heads. CP/M volume D ends at track 627, so on this drive no
unused track lies between it and ProDOS drive 1.

Each CP/M disk parameter block has the standard CP/M 2.2 layout: SPT (2),
BSH, BLM, EXM, DSM (2), DRM (2), AL0, AL1, CKS (2), OFF (2). SPT is 64
(in 128-byte units, so 8K a track) and OFF is the volume's first track. The
block size follows the volume's size: 2K blocks (BSH 4, BLM 15) for a
152-track volume and 4K blocks (BSH 5, BLM 31) for a 454-track one.

A volume's size is (DSM + 1) blocks. The installer's Partition Data screen
lists a size one track less than that: 151 for a volume whose DSM is `$025F`,
which is 608 blocks of 2K, 152 tracks. Volumes A, B and C start 152 tracks
apart. Volume D is followed by one unused track before ProDOS drive 1.

The table has no Pascal sizes. Each Pascal unit's directory, at block 2 of
the unit, contains its size in blocks.

### Where the field meanings come from

- `$01`: the Multi-OS ROM's DOS 3.3 entry, at `$C9D5` to `$CA46`, reads
  sector 1 and compares byte `$01` with byte `$00` EOR `$A5`. If they differ,
  the call fails. If they match, the ROM copies byte `$00` to `$0578+n` and
  byte `$04` to `$0778+n` in the screen holes. The ROM's ProDOS entry, at
  `$CCE1`, reads sectors 1 and 2 and copies bytes `$21` and `$A3` to `$AB`
  from them. Neither entry reads `$02`, `$05`, `$18`, `$47` or `$A0`.
- `$02`, `$6C` and `$74`: the BASIC program `READ PARAMETER BLOCK` on the
  DOS 3.3 support disk prints `$02` as "INTERLEAVE", `$6C` to `$73` as
  "STRUCTURE MODIFIED" and `$74` to `$7B` as "LAST BACKUP", and skips `$FF`
  bytes in the last.
- `$18`, `$47`, `$48`, `$A0`, `$A1`, `$A7` and `$AC`: the user's guide,
  page 142 and 143. The check byte at `$18` was confirmed on both drives:
  `$0B` + `$07` is `$12`, and `$12` EOR `$A5` is `$B7`.
- Where the guide and the drives differ, the table above is from the
  drives. In the guide the interleave is at offset 3; in the drives and
  `READ PARAMETER BLOCK` it is at `$02`. In the guide `$04` to `$17` are
  reserved; installer 3.00 writes the DOS volume total at `$04` and the ROM
  reads it. In the guide `$D3` to `$FF` are free for applications,
  allocated from `$FF` down; installer 3.00 writes the alternate track count
  at `$FF`.

### Bytes that remain unknown

`$05` is `$01` in both reference drives. It is reserved in the user's guide, and the ROM doesn't read it.

## Partitions

The partitions follow one another in this order: DOS 3.3, CP/M, ProDOS,
Pascal. Resizing a partition in the installer moves only its end, and the
last Pascal unit ends at track 2422.

### DOS 3.3

The DOS area starts at sector 1024 (track 32). It has the small volumes
first, then the large ones, with no space between them.

| Volume | DOS tracks | Sectors a DOS track | Sectors | Size |
|---|---|---|---|---|
| Small | 35 | 16 | 560 | 140K |
| Large | 50 | 32 | 1,600 | 400K |

- Small volume v, counted from 1, starts at sector 1024 + 560 × (v − 1).
- Large volume v, counted on from the small ones, starts at sector
  1024 + 560 × S + 1600 × (v − S − 1), where S is the number of small
  volumes.
- A volume's DOS track t, sector s is the volume's sector t × (sectors a DOS
  track) + s, with no interleave. The VTOC is at DOS track 17, sector 0, and
  the catalog starts at track 17, sector 15.
- Volume 1 contains the Sider menu and utilities, and its VTOC has volume
  number 254. The VTOCs of the other volumes have numbers 2, 3 and so on.
- On the Apple, all of them are one DOS 3.3 drive, selected by volume number:
  `CATALOG,S7,D1,V3`.

The first CP/M track is the first whole track after the DOS area. With 17
small volumes and no large ones, the DOS area ends at sector 10543, part way
through track 329, and CP/M starts at track 330.

### CP/M

Four volumes, A to D, each located by its disk parameter block's OFF. The
formatter fills the volumes with `$E5`, the CP/M empty directory byte.

### ProDOS

Two volumes, `/HARD1` and `/HARD2`, the Apple's slot 7 drives 1 and 2. A
volume's block n is sectors (first track × 32) + 2n and the next, so its
512 bytes are two consecutive sectors in order. Block 2 is the volume
directory header.

### Pascal

Four units, 9 to 12. Their volumes are `HARD1` to `HARD4`. Blocks are two
consecutive sectors, as on ProDOS. Block 2 is the Pascal directory, whose
bytes 14 and 15 are the unit's size in blocks.

## Recognizing a Sider drive

1. The image is a multiple of 256 bytes and has at least 1,024 sectors.
2. Sector 0 contains `FIRST CLASS PERIPHERIALS` at `$D0`.
3. In sector 1, `$01` is `$00` EOR `$A5`, `$04` is not less than `$00`,
   and the heads byte at `$1B` is 1 to 8.
4. The VTOC of small volume 1 (sector 1024 + 272) is a DOS 3.3 VTOC: byte 1
   is `$11`, byte 3 is 3, and bytes `$34` and `$35` are 35 and 16.

Each partition is then read from the table. A partition that extends past
the end of the image is damaged.

## CHD and .hdv

A Sider drive can be in a MAME CHD file; [chd.md](chd.md) has what Casso
reads and writes. MAME's `chdman createhd -chs 612,4,32 -ss 256` writes one
(612,2,32 for 10 MB). A Sider card takes a CHD file when its `GDDD`
metadata is 612 cylinders, 2 or 4 heads and 32 sectors of 256 bytes, or,
with no `GDDD`, when its data is a Sider drive's size with a Sider partition
table in sector 1.

A `.hdv` file opens as a Sider drive when its size is a Sider drive's and
sector 1 is a Sider partition table. New images are `.sider`.
## Card and ROM

- The Multi-OS ROM is 2K. MAME emulates its card as the "Sider 1" card
  (`a2sider1`, `xebec-103684c-1986.bin`, CRC `9e62e15f`). MAME's "Sider 2"
  card is the ProDOS-only ROM, not the Sider ][.
- The ROM's slot page has `$20`, `$00`, `$03` and `$3C` at `$Cn01`, `$Cn03`,
  `$Cn05` and `$Cn07`, and `$59` at `$CnFF`. To ProDOS it is a block device
  with its entry at `$Cn59`, so a block device scan finds the two ProDOS
  volumes, and only those.
- The ROM's last page is the slot page, `$Cn00` to `$CnFF`. Its first
  `$700` bytes are `$C800` to `$CEFF`.

### Entry points

Each entry but the last two reads `$CFFF`, calls `$C80C` and jumps to a
vector at the start of `$C800`. `$C80C` takes the slot from the caller's
return address and stores `$Cn` in `$07F8` and `$n0` in `$0778`, so every
entry has to be called through the slot page.

| Slot page | Vector | Use |
|---|---|---|
| `$Cn08` | `$C800` | Boot: reads sector 0 to `$0800` and jumps to it |
| `$Cn11` | `$C803` | DOS 3.3 RWTS replacement. A and Y point to an IOB |
| `$Cn1A` | `$C806` | Runs a controller command block. A (high) and Y (low) point to it |
| `$Cn23` | `$C809` | CP/M disk access through tables at `$BFB0` |
| `$Cn2C` | `$C824` | REQUEST SENSE into a caller's buffer |
| `$Cn35` | none | Sets up the slot's screen holes and returns |
| `$Cn59` | none | ProDOS block device entry |

`$Cn50` has the text `(C) XEBEC`. The `$Cn23` and `$Cn2C` uses are from the
disassembly and weren't run.

### Command block

The block at `$Cn1A` is a six-byte controller command followed by the data
buffer's address, low byte first. The boot block is `08 00 00 00 01 00`
then `00 08`: READ, sector 0, one sector, to `$0800`.

- Command `$0C` returns success at once and isn't sent.
- A count above 1 works: the routine moves 256 bytes a sector and adds a
  page to the buffer address after each.
- The routine returns with C set on an error, and the status in Y.
- Bit 5 of the command's second byte selects a second controller ID. The
  bit is cleared before the byte is sent.
- It uses `$2C` to `$2F` and `$FF` in the zero page, and the slot's two
  screen holes.

### Host adapter registers

| Address | Access | Meaning |
|---|---|---|
| `$C0n0` | write | Data out: a command byte, a data byte, or the controller's ID bit during selection |
| `$C0n0` | read | Status |
| `$C0n1` | read | Data in |
| `$C0n1` | write | Control: `$80` then `$00` pulses SEL, `$20` then `$00` pulses reset, `$60` sets status bit 3 |

| Status bit | Meaning |
|---|---|
| 7 | REQ |
| 6 | C/D: set in the command, status and message phases |
| 5 | Set when the controller isn't driving the data lines: bus free, command and data out |
| 4 | MSG |
| 3 | BSY: the controller's BSY, or control bit 6 |
| 2, 1 | Not compared by the ROM or the installer's tests |

From these, bus free reads `$20`, the command phase with REQ `$E8`, data out
`$A8`, data in `$88`, status `$C8` and message `$D8`. The bits come from the
ROM and the host adapter tests in `INSTALL PT#4` on the DOS 3.3 support
disk, which pass against them. Bits 4 and 0 aren't confirmed on a real card.
MAME's status bit 5 has the opposite sense, which is why those tests fail in
MAME.

## Other Sider layouts

- The 40 MB Siders (D4, D4A, D4T) and 90 MB Siders (D9, C96) are ProDOS only.
  Their ROM divides the drive into fixed volumes: two equal volumes on a
  40 MB drive, and 32 MB, 32 MB and 23 MB on a 90 MB drive.
- The third-party ProDOS-only ROM from Advanced Tech Services (MAME's "Sider
  2" card) uses 512-byte sectors with the two halves of each block
  interleaved: byte 0, byte `$100`, byte 1, byte `$101` and so on.

Neither was examined for this document.

## How this was found

MAME 0.289 ran an enhanced //e with the Sider 1 card in slot 7 and a blank
CHD of 612 cylinders, 4 heads, 32 sectors of 256 bytes:

```powershell
chdman createhd -o sider.chd -chs 612,4,32 -ss 256 -c none
```

The installer disk is `SIDERWARE_INSTALLATION_UTILS.dsk` from
`apple.asimov.net/images/hardware/storage/disk/sider/`, booted from slot 6
with `C600G` because slot 7 boots first. Midway through, the installer
prompts for `SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk`, which tests the host
adapter before it writes the partitions. Three of its checks fail under
MAME: with the bus idle, the real card reads the I/O line inverted from
MAME's, and MAME's controller sets REQ later after selection than the test
allows. The card ROM tests only REQ, so these failures affect the
diagnostics and nothing else. Replacing the `BNE` after each of these
compares with two `NOP`s, in both copies of the code on the disk, lets the
install run:

- `CMP #$28` at disk offsets `$0AC1E` and `$1761E`
- `CMP #$20` at `$0ABDC`, `$0AC8D`, `$175DC` and `$1768D`
- `CMP #$E8` at `$0AB62` and `$17562`

The first drive used the installer's defaults: 17 small and 6 large DOS
volumes, CP/M A to D of 152, 152, 152 and 154 tracks (listed as 151, 151,
151 and 153), ProDOS volumes of
4,880 blocks and Pascal units of 2,272, 2,272, 2,272 and 2,304 blocks. The
second had no large volumes, a 454-track CP/M volume D, 96-block ProDOS
volumes and an 11,872-block Pascal unit 12. The installer's Partition Data
screens list each partition's start and size. The offset of each value comes
from comparing sector 1 of the two drives.
