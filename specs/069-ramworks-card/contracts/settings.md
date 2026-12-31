# Contract: Settings

## Machine JSON

```json
{ "auxCard": "ramworks", "auxMemoryKB": 1024 }
```

The keys are at the top level of a //e or enhanced //e document. Other machines ignore them. A document with neither key has the extended 80-column card.

An `auxCard` that Casso doesn't recognize loads as the extended 80-column card.

## User interface

The owner approved the RamWorks strings. The approval of the text from the Z80 branch is in `specs/068-z80-cpm/contracts/settings.md`.

| Place | Control | Text |
|---|---|---|
| Slots tab, //e | Row label | "Auxiliary:" |
| Slots tab, //e | Choices | "Extended 80-column card", "Microsoft Premium SoftCard IIe (Z-80)", "RamWorks III" |
| Slots tab, any auxiliary card | First note | "The auxiliary slot is a separate connector on the //e's main board. It takes only cards made for it, not the cards for slots 1 to 7." |
| Slots tab, RamWorks selected | Second note | "The RamWorks III adds up to 3 MB of RAM and the 80-column display. Only programs written for it use more than the first 64K." |
| Slots tab, RamWorks selected | "Memory:" list | "256 KB", "512 KB", "1 MB", "1.5 MB", "3 MB" |
| Saved state card differences | Place | "Auxiliary slot" |
| Saved state card differences | Card | "RamWorks III (1 MB)", and the same for each size |
| Machine tab, RamWorks selected | "Memory:" line | "64K RAM + 3 MB RamWorks card in the auxiliary slot (3,136K total)", and the same for each size |
| Debugger, MMU panel | Row | "Aux bank (RamWorks)", with a value such as "$05" or "$20 (not installed)" |
| Debugger, MMU panel | Tip | "The RamWorks has many 64K banks, and one at a time is used as auxiliary memory. This is the bank in use now. A program picks it by writing the bank number to $C073. 80-column text and double hi-res graphics always come from bank $00." |

The row label, the first note, and the other two cards' text are from `claude/z80-cpm-debugger`.
