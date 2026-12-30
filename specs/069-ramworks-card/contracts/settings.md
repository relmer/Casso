# Contract: Settings

## Machine JSON

```json
{ "auxCard": "ramworks", "auxMemoryKB": 1024 }
```

The keys are at the top level of a //e or enhanced //e document. Other machines ignore them. A document with neither key has the extended 80-column card.

An `auxCard` that Casso doesn't recognize loads as the extended 80-column card.

## User interface

None of these strings is approved yet.

| Place | Control | Text |
|---|---|---|
| Slots tab, //e | Row label | "Auxiliary:" |
| Slots tab, //e | Choices | "Extended 80-Column Card", "RamWorks III" |
| Slots tab, extended 80-column card selected | Note | "The auxiliary slot is a separate connector on the //e's main board. Apple's extended 80-column card goes in it, with 64K of RAM and the 80-column display." |
| Slots tab, RamWorks selected | Note | "This card replaces Apple's 80-column card in the auxiliary slot. It has the same 80-column display, and more RAM for programs written to use it." |
| Slots tab, RamWorks selected | "Memory:" list | "256 KB", "512 KB", "1 MB", "1.5 MB", "3 MB" |
| Saved state card differences | Place | "Auxiliary slot" |
| Saved state card differences | Card | "RamWorks III (1 MB)", and the same for each size |
| Debugger, MMU panel | Row | "Aux bank", with a value such as "$05" or "$20 (not installed)" |
| Debugger, MMU panel | Tip | "The 64 KB bank that is aux memory now. A write to $C073 selects it. The video is always from bank $00." |

The row label and the first note match the ones on `claude/z80-cpm-debugger`.
