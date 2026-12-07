# Contract: the block module's whole-drive unit

Extends the block module's commands as its header in
`CassoEmuCore/CassoLink/Apple/Modules/Block.s` documents them. The module's
version increases by one. The Sider probe is a separate module,
`Modules/Sider.s`, loaded for the Sider report alone.

## Detecting the card

A slot has a Multi-OS Sider ROM when its firmware has the block device
signature, `$59` at `$CnFF`, and the nine bytes `(C) XEBEC` at `$Cn50`.

## List block devices

After the slot's ProDOS drives, the reply has one more unit:

| Field | Value |
|---|---|
| slot | n |
| unit | 0 |
| SmartPort flag | 0 |
| blocks | cylinders × heads × 16, from bytes `$19-$1B` of sector 1; 0 when sector 0 doesn't have `FIRST CLASS PERIPHERIALS` at `$D0` or sector 1 can't be read |
| kind | `$FE` |
| volume name | 16 zeros |
| device name and subtype | 17 zeros |

An older host ignores a unit of an unrecognized kind, and an older module
doesn't send the unit.

## Read blocks and Write blocks

For slot n, unit 0, block b, the module calls `$Cn1A` with A and Y pointing
to this block:

| Byte | Read | Write |
|---|---|---|
| 0 | `$08` | `$0A` |
| 1-3 | sector 2b, high byte first, 21 bits | same |
| 4 | 2 | 2 |
| 5 | 0 | 0 |
| 6-7 | the 512-byte buffer's address, low byte first | same |

The C flag set on return is error `$27`. Verify, CRC, run packets, RUNMAX, stride
and progress are as for any other unit. The zero page is saved and restored
around the call, and the Disk II motor is turned off first, as for other
firmware calls.

## Sider probe

The Sider module (id 5) has one command. Its header in
`CassoEmuCore/CassoLink/Apple/Modules/Sider.s` documents each byte.

Request: the part, the card's slot and a page. Reply: one packet of the same
command with the part, 256 bytes and their CRC-16/XMODEM.

| Part | Reply |
|---|---|
| 0, slots | For each slot 1 to 7, the bytes at `$Cn01`, `$Cn03`, `$Cn05`, `$Cn07` and `$CnFF`; then the Sider card's slot, or 0 with none |
| 1, ROM | Page 0 is `$Cn00-$CnFF`. Pages 1 to 7 are `$C800-$CEFF`, read with the card's expansion ROM selected |
| 2, status | Bytes read from `$C0n0`: with the bus idle; after the ID bit is written and SEL is pulsed as the ROM does it; at the first REQ, with the polls until it; before each of the six bytes of a test drive ready command; at the status phase. Then the completion byte and the message byte read from `$C0n1` |
| 3, sense | Request sense through `$Cn1A`: whether the call failed, and the four sense bytes |

A wait for REQ is bounded as the ROM's is, and a timeout ends the samples
with a reset pulse and a mark of where it stopped.

The module sends the controller test drive ready and request sense, and no
other command. Both commands' bytes are in the module's code, not taken from
the request. Loading the module replaces the block module, which the host
loads again before its next block request.

## Eject and Wait

Eject for the unit returns `ERRDRIVE`. Wait treats the unit as having a
disk.

## Host

- `CassoLinkBlockDevice::isWholeDrive` is true for kind `$FE`.
- A whole-drive unit with 0 blocks is not listed.
- `PartitionLayout::Detect` runs on the unit's `LinkStore`. For `Sider`,
  the drive and its partitions are listed and the slot's units 1 and 2 are
  not. For any other result the whole-drive unit is not listed.
- Whole-drive push is declined unless the image's size is the unit's and
  bytes `$19-$1B` of the image's sector 1 match the drive's.
- `FakeApple` gains a whole-drive unit over an in-memory image for unit
  tests.
