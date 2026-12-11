# Contract: Sider card and Xebec S1410 controller

Facts marked (ROM) are checked in the ROM's disassembly. Facts marked
(tests) come from the task that disassembles the SiderWare host adapter and
controller tests, and this contract is updated by that task.

## ROM mapping

- `$Cn00-$CnFF`: ROM bytes `$700-$7FF`. (ROM)
- `$C800-$CFFE`: ROM bytes `$000-$7FE`, the whole ROM, while the card's
  expansion ROM is selected. The slot page's bytes are visible here a
  second time, at `$CF00-$CFFE`. (installer)
- An access to the slot page selects the expansion ROM. Only an access to
  `$CFFF` deselects it; `$CF00-$CFFE` is ROM, and the ROM's ProDOS driver
  runs code there. (installer, ROM)
- The installer's ROM test (`INSTALL PT#4`, `$6F3E`) reads `$CFFF`, then
  `$Cn00`, then takes the exclusive OR of `$CFFE` down to `$C800` and
  compares it with `$79`. The exclusive OR of the ROM's bytes `$000-$7FE`
  is `$79`. (installer)

## Registers

| Address | Access | Behavior |
|---|---|---|
| `$C0n0` | write | Latch a byte for the controller. In the Command and DataOut phases the controller takes it and REQ drops until the controller is ready for the next byte. (ROM) |
| `$C0n0` | read | Status; the bits are below. (ROM, tests) |
| `$C0n1` | read | The controller's byte in the DataIn, Status and Message phases; reading it acknowledges the byte. In every other phase, the data latch last written to `$C0n0`. (ROM, tests) |
| `$C0n1` | write | Control. Bit 7: SEL, asserted while set. Bit 5: reset, asserted while set. Bit 6: BSY driven by the host, read back in status bit 3. (ROM, tests) |

The data latch during selection is the controller's ID bit: the ROM writes
`$01`, or `$02` when bit 5 of command byte 1 is set. (ROM)

The card's bus has up to two controllers, one for each drive. The first
drive's controller answers a selection with ID bit `$01` and the second
drive's answers ID bit `$02`. With no second drive, a selection of ID bit
`$02` is not answered: BSY and REQ aren't raised, and the ROM's wait for REQ
runs out. The ROM clears bit 5 of command byte 1 before it sends the byte,
so the second controller receives logical unit 0. (ROM)

How the software addresses the second drive (installer, ROM, Casso):

- The installer's "Is this Subsystem 1 or 2?" answer 2 sets up the second
  drive. Every command it sends selects ID bit `$02`.
- DOS 3.3: drive 2 in the IOB sets bit 5 of command byte 1, so `D2`
  selects ID bit `$02`. With no second drive, DOS reports I/O ERROR.
- ProDOS: the slot's units 1 and 2 are the first drive's two ProDOS
  partitions, `/HARD1` and `/HARD2`. The ROM's ProDOS entry selects ID bit
  `$01` for both.
- CP/M: an entry in the CP/M tables at `$BFB3` with bit 5 set selects the
  second drive. (ROM; not run)

### Status bits

| Bit | Set when |
|---|---|
| 7 | REQ (ROM, tests) |
| 6 | C/D: Command, Status and Message phases (ROM, tests) |
| 5 | The controller isn't driving I/O: bus free, reset, Command and DataOut phases. Clear in DataIn, Status and Message. (tests; the clear cases are to verify) |
| 4 | MSG: Message phase (to verify) |
| 3 | BSY: the controller is selected, or control bit 6 is set (tests) |
| 2, 1 | Any value; the tests mask them (tests) |
| 0 | Always clear (tests) |

Values: bus free `$20`; bus free with control bit 6 `$28`; Command with REQ
`$E8`; DataOut with REQ `$A8`; DataIn with REQ `$88`; Status with REQ `$C8`;
Message with REQ `$D8`. Only `$20`, `$28` and `$E8` are compared by the tests;
the others follow from the bits (to verify).

### Selection and reset timing

- Selection doesn't wait for SEL to drop. While control bit 7 is set,
  the controller asserts BSY and enters the Command phase with REQ within
  166,000 cycles; asserting both at once passes. The ROM drops SEL after one
  write and then polls REQ, so the same behavior serves it. (tests, ROM)
- While control bit 5 is set the controller is in reset: BSY, REQ, C/D, MSG
  clear, and a selection in progress is canceled. Writing bit 5 with bit 7
  clear drops SEL. (tests)
- Status bit 3 follows control bit 6 within 4 cycles, and `$C0n1` returns
  the data latch within 4 cycles of a write to `$C0n0`; both are read on the
  next instruction. (tests)

### Host adapter tests

`INSTALL PT#4` on the DOS 3.3 support disk runs these in order, with X = slot
times 16. Each read is `LDA $C080,X` then `AND #$F9`. (tests)

1. Initial status (`$700D`, disk `$0AC11`): write `$60` to `$C0n1`, read
   status at once. A pass requires `$28`.
2. Busy bit toggles (`$707C`, disk `$0AC80`): write `$00` to `$C0n1`, read
   status at once. A pass requires `$20`.
3. Data register (`$70C6`, disk `$0ACCA`): for A = `$80`, `$40` ... `$01`,
   write A to `$C0n0` and read `$C0n1` at once. A pass requires each read to equal A.
4. Controller select (`$713C`, disk `$0AB40`): write the ID bit to `$C0n0`,
   `$80` to `$C0n1`, call the monitor WAIT with A = `$FF` (about 166,000
   cycles), read status. A pass requires `$E8`. SEL stays asserted.
5. Reset works (`$71C3`, disk `$0ABC7`): write `$20` to `$C0n1`, call WAIT
   with A = `$FF`, read status. A pass requires `$20`. Then write `$00` to `$C0n1`.

Each test reads once; there is no retry or poll loop. Controller commands
`$E4` (result ignored) and `$E0` (must complete without error) follow.

## Handshake

1. The host writes the ID bit to `$C0n0`, then `$80` and `$00` to `$C0n1`.
2. REQ rises. The host writes six command bytes to `$C0n0`, waiting for REQ
   before each.
3. For each data byte REQ rises; the host reads `$C0n1` or writes `$C0n0`.
4. Bit 6 of the status rises. The host reads the completion status from
   `$C0n1`, waits for REQ, and reads the message byte.

Bit 1 of the completion status is the error bit. The ROM waits a bounded
count of polls for REQ and resets the controller when it runs out.

## Commands

The table in [research.md](../research.md) R4. Required behavior:

- **Read, Write**: the sector number is 21 bits in command bytes 1 to 3, the
  count is byte 4, and a count of 0 is 256 sectors. Each sector is 256 bytes.
- **Request sense**: 4 bytes: the error code, with bit 7 set when the
  address is valid, and the sector number of the error.
- **Initialize drive characteristics**: 8 bytes: cylinders (2), heads (1),
  reduced write current cylinder (2), write precompensation cylinder (2),
  ECC burst length (1). The drive's size follows cylinders and heads.
- **Format drive, Format track**: fill with `$6C` from the command's sector
  on, or that track.
- **Read long, Write long**: the sector and 4 ECC bytes, which are zeros.
- **Sector buffer read and write**: a 256-byte buffer in the controller.
- **Format alternate track** (`$0E`): 3 bytes out, the alternate track's
  address. The emulated drive has no bad tracks, so the command completes
  with no error and no change to the image.
- **Diagnostics**: complete with no error.
- An unknown command completes with the invalid command sense code.

What the software sends (MAME log, research R4): the installer sends `$E4`,
`$E0`, `$00`, `$0F`, `$04`, `$08` and `$0A`; DOS 3.3, ProDOS and Pascal
started through the Sider menu send `$08`, and `$0A` when they write. After a
failed command the ROM sends Request sense and treats sense code `$18` (a
corrected data error) as success.

## Events

One `BlockDeviceEvent` per completed Read, Write and Format: the device
kind (Sider), the slot, the operation, the first block (sector / 2), the
count and the result.
