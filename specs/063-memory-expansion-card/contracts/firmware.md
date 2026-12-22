# Contract: Slot Card Firmware

## Slot page

| Address | Value |
|---|---|
| $Cn01, $Cn03, $Cn05, $Cn07 | $20, $00, $03, $00 (SmartPort device) |
| $CnFB | bit 0 = 1: RAM card |
| $CnFC-$CnFD | 0: a status call returns the size |
| $CnFE | $4F: status, read, write, format; one volume |
| $CnFF | low byte of the ProDOS entry. The SmartPort entry is 3 bytes later |

## ProDOS call

Command at $42, unit at $43, buffer at $44-$45, block at $46-$47. The C flag is clear for success. Errors: $27 I/O error, $28 no device (drive 2), $2B write protected isn't used. Status returns the block count in X (low) and Y (high).

## SmartPort call

| Call | Number | Parameters |
|---|---|---|
| Status | 0 | 3 |
| Read block | 1 | 3 |
| Write block | 2 | 3 |
| Format | 3 | 1 |
| Control | 4 | 3 |
| Init | 5 | 1 |
| Read | 8 | 4 |
| Write | 9 | 4 |

Units: 0 is the card (status, control, init), 1 is the RAM disk. Errors: $01 bad call, $04 parameter count, $11 bad unit, $21 bad code, $2D bad block.

Status code 0 for unit 0 returns eight bytes, the first $01. Code 0 for unit 1 returns $F8 and the block count. Code 3 returns the 25-byte device information block with the name RAMCARD.
