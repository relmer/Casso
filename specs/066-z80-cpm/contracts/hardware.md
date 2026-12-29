# Contract: what a guest program observes

Sources for each row are in spec.md.

## Z80 card control page

| Access | By | Effect |
|---|---|---|
| Write $Cn00-$CnFF | 6502 | The 6502 stops after the instruction. The Z80 runs |
| Write E n00-E nFF (Z80 address) | Z80 | The Z80 stops after the instruction. The 6502 runs |
| Read | either | No effect. The SoftCard returns the floating bus. On a //c the firmware ROM is read |
| Reset | | 6502 runs. Z80 reset |

n is the slot for a SoftCard, and a constant (7 until a source has it) for the Z-RAM Ultra 3.

## Z80 address translation

| Z80 | Apple |
|---|---|
| 0000-AFFF | 1000-BFFF |
| B000-BFFF | D000-DFFF |
| C000-CFFF | E000-EFFF |
| D000-DFFF | F000-FFFF |
| E000-EFFF | C000-CFFF |
| F000-FFFF | 0000-0FFF |

## Z80 ports

`IN` returns $FF. `OUT` does nothing. A maskable interrupt is never delivered to the Z80.

## Z-RAM Ultra bank register

| Access | Effect |
|---|---|
| Write $C073 | Selects the auxiliary bank. Also triggers the paddle strobe |
| Read $C073 | What a //c without the board returns |
| Power-on | Bank 0 |
| Reset | No change |

Bank 0 is the //c's auxiliary 64 KB and is always the video's source. On a Z-RAM Ultra, banks 1 to N are the board's, where N is the size in KB divided by 64 (15 at 960 KB). On a Z-RAM II the board's banks are 3, 7, 11, and 15 at 256 KB, with 1, 5, 9, and 13 added at 512 KB, 2, 6, 10, and 14 at 768 KB, and 4, 8, and 12 at 960 KB.

## Z-RAM Ultra clock (models 2 and 3)

| Access | Effect |
|---|---|
| Read $C06x | Bits 0-3 are clock register x. Bits 4-7 are the //c's. The write count for the clock becomes 0 |
| Write $C06x | The third write in a row stores bits 0-3 in register x |

| Register | Content |
|---|---|
| 0, 1 | Seconds, ones and tens |
| 2, 3 | Minutes |
| 4, 5 | Hours. Bit 2 of register 5 is PM in 12-hour mode |
| 6, 7 | Day of month |
| 8, 9 | Month |
| A, B | Year, two digits |
| C | Weekday |
| D | Bit 0 stops the count for a read (the chip's HOLD bit), bit 1 busy (reads 0), bit 2 interrupt flag, bit 3 30-second adjust |
| E, F | Control. In F, bit 0 is REST, bit 1 is STOP, and bit 2 selects 24-hour mode. Bit 2 changes only while REST is set |
