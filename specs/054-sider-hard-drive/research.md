# Research: Sider hard drive

Each fact is marked **checked** (against the ROM, a drive image or the code
in this tree) or **to verify**, with the task that verifies it.

Sources: the Multi-OS ROM (`xebec-103684c-1986.bin`, CRC `9e62e15f`)
disassembled with MAME's `unidasm`; the two drive images made for
`docs/file-formats/sider-layout.md`; the SiderWare disks; the published Xebec
S1410 command set; this tree at `2c701c51c`.

## R1. ROM map and entry points

**Decision**: Map the 2K ROM as the ProFile card's is mapped: its last page is
the slot page `$Cn00-$CnFF`, and its first `$700` bytes are `$C800-$CEFF`.

**Checked** in the disassembly. The slot page has the block device signature
and these entries, each of which reads `$CFFF`, calls `$C80C` and jumps to a
vector at the start of `$C800`:

| Slot page | Vector | Use |
|---|---|---|
| `$Cn08` | `$C800` | Boot: reads sector 0 to `$0800` and jumps to it |
| `$Cn11` | `$C803` | DOS 3.3 RWTS replacement; A and Y point to an IOB |
| `$Cn1A` | `$C806` | Run a controller command block; A (high) and Y (low) point to it |
| `$Cn23` | `$C809` | CP/M disk access through tables at `$BFB0` (to verify) |
| `$Cn2C` | `$C824` | REQUEST SENSE into a caller's buffer (to verify) |
| `$Cn35` | none | Sets up the slot's screen holes and returns |
| `$Cn59` | none | ProDOS block device entry |

`$C80C` takes the slot from the caller's return address, stores `$Cn` in
`$07F8` and `$n0` in `$0778`, so every entry has to be called through the
slot page. `$Cn50` has the text `(C) XEBEC`.

## R2. The command block call at `$Cn1A`

**Decision**: The link program reads and writes sectors through `$Cn1A`. A
SASI driver in the link program is not written.

**Checked**. The block is a six-byte command followed by the data buffer's
address, low byte first. The boot code's block is `08 00 00 00 01 00` then
`00 08`: READ, sector 0, one sector, to `$0800`. The routine at `$CAC5`:

- returns success at once for command `$0C`, without sending it;
- selects the controller, sends the six bytes, then follows the controller's
  phases, moving 256 bytes a sector and adding one page to the buffer
  address after each, so a count above 1 works;
- reads the completion status and message, and returns with the C flag set for
  an error and the status in Y;
- with bit 5 of the command's second byte set, selects a second controller
  ID. That bit is cleared before the byte is sent.

It uses `$2C-$2F` and `$FF` in the zero page and the two screen holes. The
block module already saves and restores the zero page around a firmware
call.

**Alternatives**: Sending commands through `$C0n0` and `$C0n1` from the link
program. It repeats code the ROM has, and has to be right about timing on
real hardware that is not available for testing.

## R3. Host adapter registers

**Checked** from the ROM, for the bits the ROM uses:

| Address | Access | Meaning |
|---|---|---|
| `$C0n0` | write | Data out: a command byte, a data byte, or the controller's ID bit during selection |
| `$C0n0` | read | Status: bit 7 is REQ; bit 6 set is the status phase |
| `$C0n1` | read | Data in |
| `$C0n1` | write | Control: `$80` then `$00` pulses SEL; `$20` then `$00` pulses reset |

**Checked** (T022) from the host adapter tests in `INSTALL PT#4` on the
DOS 3.3 support disk. The memory addresses below are where the program
loads (disk offset `$0AC11` is `$700D`, `$0AB40` is `$713C`). Every test masks the status with
`AND #$F9`, so status bits 1 and 2 are never compared. The tests run in this
order after "TESTING HOST ADAPTER", each one jumping to the next on a pass
and to an error screen on a failure:

| Memory | Disk offset | Test | Control write | Wait before the read | Pass value |
|---|---|---|---|---|---|
| `$700D` | `$0AC11` | Initial status | `$60` | none: the read is the next instruction | status AND `$F9` = `$28` |
| `$707C` | `$0AC80` | Busy bit toggles | `$00` | none | status AND `$F9` = `$20` |
| `$70C6` | `$0ACCA` | Data register | none | none | `$C0n1` reads back each of `$80`, `$40` ... `$01` written to `$C0n0` |
| `$713C` | `$0AB40` | Controller select | ID bit to `$C0n0`, then `$80` | `JSR $FCA8` with A = `$FF` | status AND `$F9` = `$E8` |
| `$71C3` | `$0ABC7` | Reset works | `$20`, then `$00` after the read | `JSR $FCA8` with A = `$FF` | status AND `$F9` = `$20` |

In the select test SEL is asserted (control `$80`) through the wait and the read,
so the controller asserts BSY and goes to the command phase with REQ before
the host releases SEL. The reset test writes `$20` over that `$80`, which
drops SEL and asserts reset. `$FCA8` is the monitor's WAIT; with A = `$FF` it
runs about 166,000 cycles, about 163 ms. The read after a control or data
write with no wait comes 4 cycles after the write (`STA abs,X` then
`LDA abs,X` with no page crossing), so status bit 3 and the `$C0n1` loopback
follow the writes at once.

After these tests the program issues controller command `$E4` through
`$8157`; a failure there is ignored (both branches go to `$72B5`). Command
`$E0` follows, and a failure of it ends the install with "RAM TEST FAILED".

The status bits this implies:

| Bit | Meaning | Evidence |
|---|---|---|
| 7 | REQ | ROM; set in the select test |
| 6 | C/D: set in the command, status and message phases | set in the select test (command phase); the ROM reads it as the status phase after data |
| 5 | Set when the controller isn't driving I/O: bus free, command and data out phases | set in every idle, reset and select read |
| 4 | MSG | clear in the select test; to verify on a real card |
| 3 | BSY: the controller's BSY, or control bit 6 | set with control `$60`, clear the next instruction after `$00`; set after selection |
| 2, 1 | Not compared | masked by every test |
| 0 | Clear in every test | to verify |

Values derived from these bits, to verify on a real card: bus free `$20`,
command phase with REQ `$E8`, data out `$A8`, data in `$88`, status `$C8`,
message `$D8`.

MAME fails these compares because its status bit 5 has the opposite sense:
its idle `$00` fails the `$28` and `$20` compares, and its `$C8` in the
command phase fails `$E8`. Bit 5 alone accounts for every failing compare.
Whether MAME also waits for SEL to drop before it raises REQ isn't settled
(to verify); the select test requires REQ while SEL is asserted.

**Measured** in MAME with the Sider probe (T076), for comparison with a
tester's report and not as the reference: `$00` with the bus idle, `$C8`
after selection and before each command byte with REQ at the first poll,
`$E8` after the last command byte, `$F8` at the message byte's REQ and `$00`
after it. Test drive ready's completion and message bytes are both `$00`.
A real card's samples from the report's Status register section replace
these.

## R4. Controller commands

**Checked** from the ROM's phase table, which matches the Xebec S1410 set:

| Code | Command | Data |
|---|---|---|
| `$00` | Test drive ready | none |
| `$01` | Recalibrate | none |
| `$03` | Request sense | 4 bytes in |
| `$04` | Format drive | none |
| `$05` | Check track format | none |
| `$06` | Format track | none |
| `$08` | Read | 256 bytes in per sector |
| `$0A` | Write | 256 bytes out per sector |
| `$0B` | Seek | none |
| `$0C` | Initialize drive characteristics | 8 bytes out |
| `$0D` | Read ECC burst length | 1 byte in |
| `$0E` | Format alternate track | 3 bytes out |
| `$0F` | Write sector buffer | 256 bytes out |
| `$10` | Read sector buffer | 256 bytes in |
| `$E0`, `$E3`, `$E4` | RAM, drive and controller diagnostics | none |
| `$E5` | Read long | 256 bytes and 4 ECC bytes in |
| `$E6` | Write long | 256 bytes and 4 ECC bytes out |

**Checked** (T023, MAME 0.289): every command was logged with a Lua tap on
`$C0F0` and `$C0F1` (`scripts/EmuTargets/SiderInstall.lua` with
`CASSO_SIDER_LOG` set). Each log line has the ID bit, the six command
bytes, the short data bytes and the completion status and message.

| Run | Commands sent |
|---|---|
| Install on a blank 20 MB drive, default partitions, DOS 3.3 support disk | `$E4`, `$E0`, `$00`, `$0F`, `$04`, then 235,139 `$08`, 1,421 `$0A` and 23 more `$00` |
| Boot DOS 3.3 from the menu, `CATALOG` of volumes 3 and 4 | `$08` only |
| Boot the ProDOS Users Disk through the menu's slot 6 choice, `CAT` of `/HARD1` and `/HARD2` | `$08` only |
| Boot Apple Pascal 1.3 through the menu's Pascal choice, the Filer's volume list | `$08` only |

- The install sends, in order: controller diagnostic `$E4`, RAM diagnostic
  `$E0`, test drive ready, Write sector buffer, then Format drive with
  interleave `$10` and control byte `$A7`. It doesn't send Initialize drive
  characteristics (`$0C`): the drive's geometry is the controller's.
- The bad-block scan reads every sector of the drive, one sector a command,
  three times: 235,008 of the reads. Every command completed with status
  `$00` and message `$00`, so the scan sent no Request sense and no `$0E`.
- The other test drive ready commands have a sector address in bytes 1
  to 3, one command for each of the 23 DOS volumes by the count.
- Every command byte 5 is `$07`, the step rate, except Format drive's.
- No command uses the logical unit bits of byte 1. The ROM clears bit 5 of
  byte 1 before sending it (R2).
- The same install in Casso sends the same commands with the same
  completion bytes (T067, `validation.md`).
- The ProDOS, CP/M and Pascal support disks aren't bootable: each is a
  data disk for its operating system. CP/M runs only with a Z80 card, which
  Casso doesn't emulate, and wasn't run. None of the three sent a command.

`$0E` is Format alternate track in the S1410 set: its 3 data bytes are the
alternate track's address. For it, Format drive and drive diagnostic
`$E3`, the ROM's `$CAC5` waits longer for REQ, as for a format, and it
sends the 3 bytes from the command block's buffer. No SiderWare run here
sent it.

The sense codes: after a failed command the ROM's error routine at `$CC41`
sends Request sense with the failed command's byte 1 and takes the first
sense byte with bit 7 cleared. Code `$18`, a data error the controller
corrected, is success, and any other code is an error. No run here had an
error, so how the installer reads sense data isn't observed.

### The second drive

**Checked** (T084) from the ROM and the installer in Casso with two drives
attached:

- **Installer**: the installer's prompt is "Is this Subsystem 1 or 2?". Subsystem
  2 sets up the second drive. Every command it sends selects ID bit `$02`,
  and it ends with "FORMAT AND INITIALIZATION OF DRIVE 2 IS COMPLETE" at a
  DOS prompt, with no backup prompt. Its sector 1 equals a first drive's
  installed with the same choices.
- **DOS 3.3**: the ROM's RWTS entry (`$C803`) takes the IOB's drive number,
  shifts it so drive 2 sets bit 5 of command byte 1, and `$CAC5` turns that
  bit into ID bit `$02`. `D2` addresses the second drive's volumes:
  `SAVE X,S7,D2,V3` writes volume 3 of the second drive. With no second
  drive, no controller raises BSY and DOS reports I/O ERROR.
- **ProDOS**: the ROM's ProDOS entry (`$Cn59`, through `$CF5A`) maps unit
  bit 7 to the second ProDOS partition of the first drive. Units 1 and 2 of
  the slot are `/HARD1` and `/HARD2` of the first drive, and every command
  selects ID bit `$01`. ProDOS through the ROM has no unit on the second
  drive.
- **CP/M**: the CP/M entry (`$C809`) takes bit 5 from the CP/M tables at
  `$BFB3`, so a CP/M drive table entry can address the second drive. Not
  run: CP/M runs only with a Z80 card.
- **Pascal**: units 9 to 12 are the first drive's Pascal volumes (T034).
  How Pascal addresses a second drive wasn't checked.

**Decision**: The formatter's fill byte is `$6C`, as on the reference
images.

## R5. Emulation structure

**Decision**: Two classes in `CassoEmuCore/Devices/BlockDevice/`.

- `SiderCard`: `MemoryDevice` and `IExpansionRomCard`, as `ProFileCard` is.
  It has the two registers, the SEL and reset pulses and the REQ handshake.
- `XebecS1410`: the controller and its drive over `BlockDeviceMedia`. It
  runs the commands of R4, the drive parameters from command `$0C`, and the
  sense data. It is an `IBlockDeviceEventSource` and has a seek model for
  the audio source.

The NCR 5380 and `ScsiBus` are not used. The Sider's adapter is two latches
with no arbitration, and the ROM polls REQ.

**Checked** (T025): `XebecS1410` does not implement `IScsiTarget`. It
implements `ISasiController`, an interface at the level of the bus: select,
reset, the phase, REQ, and a byte in or out.

- `IScsiTarget` assumes that `ScsiBus` runs the phases and the handshake. On
  the Sider the card reads REQ, C/D, I/O, MSG and BSY from the controller
  directly.
- `IScsiTarget::IsSelectable` is false for a drive with no image. The Sider
  controller answers selection with no image and reports the drive not
  ready.
- The card's tests use a fake controller at the level of the phases, which
  `BeginCommand` and `FinishDataOut` don't provide.

**Decision**: No timing by default, as for the other hard disks. Each
command completes when its last byte is taken.

## R6. Drive images

**Decision**: An image is the drive's 256-byte sectors in order: 20,054,016
bytes for 20 MB (612 cylinders, 4 heads, 32 sectors). The count of sectors
is even, so `BlockDeviceMedia` and `IBlockStore` handle it as 39,168 blocks
of 512 bytes, and sector s is half of block s / 2.

**Checked**: MAME's raw image of the same geometry is byte-compatible; the
reference images were extracted from MAME's CHDs.

**Checked** (T024): the installer's 10 MB choice in MAME lists 612
cylinders and 2 heads, not 306 and 4: 10,027,008 bytes, 12 alternate
tracks. Its default table and partitions are in
`docs/file-formats/sider-layout.md`. The reference image is
`ScenarioTests/Fixtures/Sider/default-10mb.raw`, extracted from the CHD.

**Decision**: A blank image is zeros. The installer formats it. CHD is
mounted only if `BlockDeviceMedia` mounts CHD for the other drives, which it
does not today, so CHD is left out.

## R7. Partition code

**Decision**: `SiderLayout` in `CassoEmuCore/Devices/Disk/Partitions/`, with
`PartitionLayoutKind::Sider`, added to `PartitionLayout::Detect`'s list. It
follows the recognition steps of the format document and fills in a
`Partition` for each volume.

- **DOS 3.3**: `dosSectors` is true. A small volume is 35 tracks of 16
  sectors and a large one 50 tracks of 32. **Checked** (T013, T014):
  `Dos33Volume` takes tracks and sectors from the VTOC. A volume of 50
  tracks and 32 sectors lists, reads, writes and deletes files with no
  change to the volume code.
- **CP/M**: `Partition` gains the volume's disk parameter block.
  `CpmVolume` gains a constructor from one: block size from BSH, directory
  entries from DRM, the extent mask from EXM, 16-bit block numbers when DSM
  is over 255, and no sector skew. The 140K floppy becomes one fixed
  parameter block.
- **ProDOS**: start track and size from the table.
- **Pascal**: start track from the table; size from the unit's directory,
  bounded by the next unit's start or the end of the usable tracks.

`PartitionLayout::ReadPartition` and `WritePartition` already move a
partition's bytes, which is all a partition image requires.

**Alternatives**: A Sider-only CP/M reader. Not chosen: every CP/M disk
has a parameter block, and the floppy geometry is one case of it.

## R8. Link access

**Decision**: Extend the block module (`Modules/Block.s`), not a new module.
List block devices reports one more unit for a slot whose ROM is the
Multi-OS ROM: the whole drive, with kind `$FE`. Read blocks and Write blocks
for that unit call `$Cn1A` with a READ or WRITE of two sectors at sector 2n
for block n.

**Rationale**: A block is two consecutive sectors everywhere on the drive
(R6), so the whole drive is a block device like any other. Everything on the
PC that works on a linked block device then works on it: `LinkStore`, the
cache, whole-device transfer with resume, run packets for blank space, the
stride tuner and Full Send progress. No command, packet or session type is
added.

- **Detecting the ROM**: the block device signature, `$59` at `$CnFF` and
  `(C) XEBEC` at `$Cn50`.
- **Size**: the link program reads sector 1 and takes cylinders and heads
  from `$19-$1B`. With no Sider table there (a blank drive), the unit is
  reported with a size of 0 and the PC lists the slot's ProDOS drives, as
  today.
- **Errors**: the C flag set from `$Cn1A` is `$27`, the I/O error the block
  module already reports.

**Checked** (T068, MAME 0.289): the whole-drive unit lists 39,168 blocks
for the default reference drive and 0 for a blank one. Reads of block 0,
block 1, a DOS volume's VTOC, ProDOS drive 1's first block and the last
block equal the image, as do runs with verify. A write of one block in the
system area changes exactly that block in the extracted image.

**Found** (T068): the ROM's ProDOS STATUS fails until the drive has had a
READ. The routine at `$CCE1` loads the ProDOS partition's start and size
from sector 1 into the slot's screen holes on the first READ, and returns
an error for any other command before that. A STATUS-first list therefore
has no ProDOS drives for a Sider. T081 reads block 0 and calls STATUS again.

**Found** (T068): with the whole-drive unit the module passed the address
of its block buffer. The buffers moved up one block and a run is 19 blocks,
down from 20. The probe is in a separate module (R14).

**To verify** (task): that the alternate tracks at the end of the drive are
readable through READ on a real controller. In the emulation they are
ordinary sectors. On a read error there, the transfer rules of FR-032
apply.

**Alternatives**: A separate Sider module with sector commands. It
duplicates the block module's transfer loop for no gain. A second drive
(command bit 5, ID bit `$02`) is not read over the link until someone has
one. The emulated card runs two drives (spec clarification, 2026-12-06).

## R9. Casso Explorer over the link

**Decision**: When a linked slot has a whole-drive unit and
`PartitionLayout::Detect` on its `LinkStore` returns `Sider`, the tree lists
that unit with its partitions and omits the slot's two ProDOS drives.
Otherwise the whole-drive unit is left out. Each partition's volume is
opened over an offset store on the `LinkStore`, as partitions of an image
file are.

**To verify** (task): how `CassoLinkBlockDevices::OpenVolume` and
`CassoLinkDriveManager` handle a linked device that has partitions today,
such as a CFFA card. If linked devices have no partition level yet, this
spec adds it for every layout, not only the Sider.

**Finding** (2026-12-06): linked devices have no partition level.
`CassoLinkBlockDevices::List` makes one unit for each device the block
module lists, and `OpenVolume` opens the whole device as one HFS or ProDOS
volume, or fails with `ERROR_UNRECOGNIZED_VOLUME`. `CassoLinkConnections::
AddBlockDevices` and `TreeModel::ListLink` list one flat row for each unit,
and `CassoLinkDriveManager` reads and writes a unit whole. A CFFA card
never reaches this code with partitions: its firmware maps each partition
to a separate ProDOS unit, and the block module lists each unit as a
device.

**Decision**: the partition level is added for the whole-drive unit only.
Each partition of a Sider becomes a unit of the session after the whole
drive, with the partition's number and first block, read and written
through `CassoLinkPartitionIo`, which adds the first block to each request
on the whole drive. Every unit operation then applies to a partition with
no change: catalog, file put, get, delete and rename, and the whole-unit
read and write that pull and push a partition. Detecting a layout on every
other device is left out: no firmware lists such a device with partitions
today, and a probe of each would add reads to every list of a linked
Apple's drives.

## R10. Testing against the emulated drive

**Checked**: `ScenarioTests/CassoLinkBlockEmulatorTests.cpp` runs the link
program on an emulated machine against emulated block cards. The Sider tests
are added there: list, read, write and whole-drive transfer against a
`SiderCard` over an in-memory image.

**Decision**: MAME's Sider is the second target, since no real drive is
available. Three kinds of check use it, through a new `IIeSider` target in
`scripts/EmuTargets/Mame.ps1`:

- **Casso Explorer's writes**: files added to an image by Casso Explorer
  are listed and loaded by the Sider's software running in MAME. Reading
  them back with Casso Explorer checks only its reader against its
  writer.
- **Casso's emulation**: the same install in Casso and in MAME sends the
  same controller commands and produces the same image, and each one's
  image boots in the other.
- **The link**: the link program runs on MAME's //e with MAME's Sider card,
  as `CassoLinkMame35Tests` runs it against MAME's 3.5-inch drives. The
  call at `$Cn1A` is then exercised against a card and controller written
  by someone else.

MAME is not the reference for the host adapter's status bits: three of
SiderWare's tests fail there (R3). For those the SiderWare tests are the
reference.

Unit tests build drive images in memory with a fixture builder that writes
a table, VTOCs and directories. No unit test reads a file. The reference
images are used by scenario tests only.

## R11. ROM and SiderWare disks

**Decision**: `scripts/FetchRoms.ps1` and the in-app ROM catalog gain the
Multi-OS ROM under `Devices/SiderCard/`, with its size and hash pinned. The
SiderWare installer and the four support disks are stock disk downloads
from Asimov's `images/hardware/storage/disk/sider/`.

**To verify** (task): a stable URL for the ROM. It was fetched from the
apple2.org.za mirror for the format work.

## R12. Desk model

**Decision**: `scripts/modelgen/cad_sider.py`, a CadQuery model baked to
`.dmesh` like `cad_hd20sc.py` and `cad_profile.py`.
`DeskDriveModel::Sider` is added ahead of `Count`, with a face label, a
drive bar glyph and the hard disk seek sounds. Placement follows the
existing rule by case width.

**To verify** (task): the case's dimensions and details, from the manual's
specifications page and photographs. The 10 MB Sider and the Sider ][ had
different cases; the model is the Sider ][ unless the owner prefers the
other.

## R14. Sider report

**Decision**: A read-only report command in Casso Explorer, run over the
link by a tester with a real Sider, delivered ahead of the emulation.

- **Probe**: a separate module, `Modules/Sider.s`, has one command, Sider
  probe, for the facts block reads can't supply. Its replies have every slot's signature bytes
  (`$Cn01`, `$Cn03`, `$Cn05`, `$Cn07`, `$CnFF`), the card's 2K ROM, and the
  status register (`$C0n0`) read before selection, after the selection
  sequence the ROM uses, before each byte of a test drive ready command and at
  its status phase, then the completion status and message. Test drive
  ready has no data and changes nothing on the drive.
- **Sense data**: after a failed read, a request sense through `$Cn1A`, a
  part of the same probe.
- **Everything else**: block reads of the whole-drive unit.
- **Commands sent**: test drive ready (`$00`), request sense (`$03`) and
  read (`$08`). The write, format and parameter commands are not in the
  probe's code, and the report doesn't call Write blocks.

**Checked**: the link program has no command that returns memory bytes, so
the probe reads the signature bytes and the ROM itself. The block module has
267 bytes free ahead of its buffers, too few for the probe, which is why the
probe is a separate module.

**Rationale**: Real hardware settles R3 (status bits), R6 (a real table), R8
(alternate tracks) and R11 (ROM revisions) through the report, and it runs the
whole-drive unit the product ships with.

**Alternatives**: A standalone floppy diagnostic. It works without a link, but
it is separate code that proves the hardware facts and not the product's
link path, and a floppy can't store a whole-drive image. It is a fallback
only.

## R13. Order of work

1. The Sider report (story 7): the partition table reader, the block
   module's whole-drive unit and probe, and the report, tested against
   MAME's Sider.
2. The rest of the partition code and Casso Explorer on image files
   (stories 1 and 6).
3. Card and controller in Casso (story 2), then its machine configuration,
   Machine tab entry and downloads.
4. Desk model, sounds and drive bar (story 3).
5. Link access and Casso Explorer over the link (stories 4 and 5), tested
   against step 3 and MAME.
