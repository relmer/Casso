# Data model: Sider hard drive

The on-disk format is in `docs/file-formats/sider-layout.md`. This document
lists what the code adds.

## Partition layout

### `PartitionLayoutKind::Sider`

Added to the enum and to `PartitionLayout::Detect`'s list, and to
`GetLayoutName` ("Sider").

### `SiderTable`

Sector 1, parsed.

| Field | Source | Notes |
|---|---|---|
| `smallDosVolumes` | `$00` | |
| `totalDosVolumes` | `$04` | Not less than `smallDosVolumes` |
| `cylinders`, `heads` | `$19`, `$1B` | Big-endian; heads 1 to 8 |
| `cpm[4]` | `$29`, `$38`, `$82`, `$91` | A `CpmDiskParameters` each; all `$FF` means absent |
| `prodos[2]` | `$A3`, `$A8` | First track and blocks; zero blocks means absent |
| `pascalStart[4]` | `$51`, `$53`, `$AE`, `$B0` | First track; `$FFFF` means absent |
| `alternateTracks` | `$FF` | |

Validation is the format document's recognition steps. A table that fails
them is not a Sider drive, and `Detect` goes on to the next layout.

### `Partition` additions

| Field | Meaning |
|---|---|
| `cpm` | The volume's `CpmDiskParameters`, present for a CP/M partition |

Existing fields as `SiderLayout` fills them in:

| Partition | `volumeKind` | `name` | `type` | `dosSectors` | Size |
|---|---|---|---|---|---|
| DOS 3.3 small | `Dos33` | `Volume 3` | `DOS 3.3` | true | 280 blocks |
| DOS 3.3 large | `Dos33` | `Volume 20` | `DOS 3.3` | true | 800 blocks |
| CP/M | `Cpm` | `A:` to `D:` | `CP/M` | false | from DSM and the block size |
| ProDOS | `ProDos` | the volume's name | `ProDOS` | false | from the table |
| Pascal | `Pascal` | the volume's name | `Pascal` | false | from the unit's directory |

`index` counts all partitions in drive order. `damaged` is set by the rules
of FR-006.

### `CpmDiskParameters`

The CP/M 2.2 disk parameter block: SPT, BSH, BLM, EXM, DSM, DRM, AL0, AL1,
CKS, OFF. Derived values: block size (128 shifted left by BSH), directory
entries (DRM + 1), block numbers of 8 or 16 bits (DSM over 255), first
sector of the data area (OFF tracks of SPT 128-byte units).

`CpmVolume` is constructed from a block store and a `CpmDiskParameters`.
The 140K floppy is `CpmDiskParameters::Floppy140K`, with the sector skew
its format has; a Sider volume has no skew.

## Emulation

### `SiderCard`

| State | Meaning |
|---|---|
| `m_rom` | The 2K ROM, or empty |
| `m_selected` | Expansion ROM selected |
| `m_dataOut` | The last byte written to `$C0n0` |
| `m_control` | The last byte written to `$C0n1` |
| `m_controller` | The `XebecS1410` |

### `XebecS1410`

Bus phases, as the card reads them:

```text
Idle -> (SEL pulse with the ID bit on the data lines) -> Command
Command -> (6 bytes) -> DataIn | DataOut | Status
DataIn / DataOut -> (the command's bytes) -> Status
Status -> (status byte read) -> Message -> (message byte read) -> Idle
any -> (reset pulse) -> Idle
```

| State | Meaning |
|---|---|
| `m_phase` | The phase above |
| `m_command[6]` | The bytes taken so far |
| `m_buffer`, `m_position` | The data being moved |
| `m_parameters` | Cylinders, heads and the rest, from command `$0C`; the drive model's until then |
| `m_sense[4]` | The last error and its sector, for REQUEST SENSE |
| `m_media` | `BlockDeviceMedia` |

A sector number past the drive's last, or a drive with no image, completes
with an error status and sense data.

### Drive models

| Device | Cylinders | Heads | Sectors | Bytes |
|---|---|---|---|---|
| `sider-10mb` | 612 (checked, T024) | 2 | 39,168 | 10,027,008 |
| `sider-20mb` | 612 | 4 | 78,336 | 20,054,016 |

### `DeskDriveModel::Sider`

Class `HardDisk`. Placed by case width under the existing rules.

## Link

### Whole-drive unit

One more entry in the block module's device list for a slot with the
Multi-OS ROM:

| Field | Value |
|---|---|
| slot | The card's slot |
| unit | 0 |
| SmartPort flag | 0 |
| blocks | Sectors / 2 from the table's drive parameters, or 0 with no table |
| kind | `$FE` |
| volume name | zeros |

On the PC, `CassoLinkBlockDevice` gains `isWholeDrive` for kind `$FE`.

### Linked Sider in Casso Explorer

```text
Linked Apple
├── Slot 6, drive 1          (floppy, as today)
├── Slot 6, drive 2
└── Sider (slot 7)           whole-drive unit
    ├── DOS 3.3: Volume 1 ... Volume n
    ├── CP/M: A: ... D:
    ├── ProDOS: /HARD1, /HARD2
    └── Pascal: HARD1: ... HARD4:
```

The slot's ProDOS drives 1 and 2 are left out when the whole-drive unit's
layout is `Sider`. When it is not, the whole-drive unit is left out.
