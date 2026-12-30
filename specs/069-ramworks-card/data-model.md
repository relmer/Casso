# Data Model: RamWorks Auxiliary-Slot Memory Card

## RamWorksCard

| Field | Values | Reset | Power cycle |
|---|---|---|---|
| Size | 256, 512, 1024, 1536, or 3072 KB | no change | no change |
| Installed banks | FR-005's table | no change | no change |
| Selected bank | $00-$FF | no change | $00 |
| Contents of each bank | 64 KB | no change | power-on pattern |

Bank 0 is `Apple2eMmu`'s auxiliary buffer and `LanguageCard`'s auxiliary banks. The other banks are 64 KB each:

| Offset | Contents |
|---|---|
| $0000-$BFFF | the same addresses |
| $C000-$CFFF | $D000 bank 1 |
| $D000-$DFFF | $D000 bank 2 |
| $E000-$FFFF | the same addresses |

## Settings

| Key | Values | Default |
|---|---|---|
| `auxCard` | `"ramworks"`, or absent for the extended 80-column card | absent |
| `auxMemoryKB` | 256, 512, 1024, 1536, 3072 | 1024 |

`auxMemoryKB` is written only with `auxCard`. A size that isn't listed becomes the largest listed size below it, or 256.

## Saved state

Section `RWKS`, version 1. It loads correctly before or after the MMU's section:

| Field | Type |
|---|---|
| Size in KB | uint32 |
| Selected bank | byte |
| Every installed bank except 0, in order by number | 64 KB each |

A section with a different size fails with `ERROR_INVALID_DATA` before any field is set. The MMU's and language card's sections don't change.
