# Data Model: Memory Expansion Card

## MemoryExpansionCard

| Field | Values | Reset | Power cycle |
|---|---|---|---|
| `m_ram` | 256 KB to 8 MB | no change | random |
| `m_address` | 24 bits (20 used on 1 MB or less) | no change | 0 |
| `m_enabled` | slot card: false until a $Cn page access; //c: always true | false on the slot card | false on the slot card |

## Settings

| Machine | JSON | Values | Default |
|---|---|---|---|
| //c, //c Plus | `memoryExpansionKB` on the machine | 0, 256, 512, 768, 1024 | 0 |
| ][, ][+, //e | `memoryKB` on the slot | 256, 512, 768, 1024, 4096, 8192 | 1024 |

A value that isn't listed becomes the largest listed value below it, or the smallest nonzero one. On the //c, 0 stays 0.

## Screen holes used by the firmware (n = slot)

| Address | Contents |
|---|---|
| $478+n | number of 64 KB banks |
| $4F8+n | $A5 after the volume check |

## RAM disk

Blocks = size in KB × 2. The volume directory is blocks 2 to 5 and the bitmap starts at block 6. An 8 MB card has 16384 blocks and a four-block bitmap.
