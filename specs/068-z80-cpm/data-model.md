# Data Model: Z80 and CP/M

## Z80 state (`Z80Registers`)

| Field | Width | Notes |
|---|---|---|
| A, F, B, C, D, E, H, L | 8 | Main set |
| A', F', B', C', D', E', H', L' | 8 | Alternate set, swapped by `EX AF,AF'` and `EXX` |
| IX, IY, SP, PC | 16 | IX and IY are also used as byte halves |
| I, R | 8 | R's low 7 bits count opcode fetches. Bit 7 changes only on `LD R,A` |
| WZ | 16 | Internal. Affects bits 3 and 5 of F after `BIT n,(HL)` |
| Q | 8 | F as the last instruction set it, or 0. Affects `SCF` and `CCF` |
| IFF1, IFF2 | 1 | Interrupt enables |
| IM | 0-2 | Interrupt mode |
| halted | 1 | Set by `HALT`, cleared by an interrupt or reset |
| eiPending | 1 | Blocks an interrupt for the instruction after `EI` |

Reset: PC, I, R, IFF1, IFF2, and IM are 0. SP and AF are $FFFF. The other registers aren't changed.

## Z80 card (`Z80Card`)

| Field | Notes |
|---|---|
| controlPage | $C1 to $C7. The slot for a SoftCard. A constant for the Z-RAM Ultra 3 |
| isZ80Active | False after reset and power-on. Toggled by a write to the control page |
| odd T-state | The card runs 2 T-states in each Apple cycle. For an instruction with an odd number, the one left over counts toward the next instruction on a SoftCard, and is dropped on a Z-RAM |
| remainder | The part of a cycle that is left over, for a rate whose instructions don't start on a cycle |
| cpu | A `CpuZ80` |

State transitions:

```text
6502 runs  -- write to control page -->  Z80 runs
Z80 runs   -- write to control page -->  6502 runs
either     -- reset or power cycle  -->  6502 runs, Z80 reset
```

## Address map (`Z80AddressMap`)

A pure function from a Z80 address to an Apple address: the table in FR-015. It is one-to-one over the whole 64 KB.

## Z-RAM Ultra (`ZRam`)

| Field | Notes |
|---|---|
| model | Z-RAM II, or Ultra 1, 2, or 3 |
| memoryKB | 256 or 512 for Ultra 1. 256, 512, 768, or 960 for the others |
| bankRegister | 8 bits, write-only, 0 at power-on, not changed by reset |
| banks | memoryKB / 64 buffers of 64 KB (15 at 960 KB), with the bank numbers of FR-027 for the board. Bank 0 is the //c's auxiliary memory |
| clock | An `Oki6242`, on Ultra 2 and 3 |
| z80 | A `Z80Card`, on the Z-RAM II and Ultra 3 |

A bank number that the board doesn't have at its size doesn't select any memory.

## Clock (`Oki6242`)

| Field | Notes |
|---|---|
| registers 0-C | Seconds, minutes, hours, day, month, year, and weekday, one BCD digit each, read from the time source |
| registers D, E, F | Control. D has the count-stop, busy, and interrupt-flag bits. F has the 24-hour, STOP, and REST bits |
| offset | Seconds between the clock's time and the time source's. 0 until a program sets the clock |
| writeCount | 0 to 2. A read sets it to 0. The third write in a row to one register is stored |

## Settings

| Where | Key | Values | Default |
|---|---|---|---|
| A slot's device | `softcard` | present or absent | absent |
| A //c machine | `zramModel` | 0 (none), 1, 2, 3 (Ultra 1 to 3), 4 (Z-RAM II) | 0 |
| A //c machine | `zramKB` | 256, 512, 768, 960 | 256 |

Validation: a size the model can't have becomes the nearest smaller size, or 256. A second `softcard` in a settings file is ignored. `zramModel` on a machine that isn't a //c is ignored.
