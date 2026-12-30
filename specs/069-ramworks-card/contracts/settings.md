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
| //e Machine tab | Drop-down label | "Auxiliary slot:" |
| //e Machine tab | Choices | "Extended 80-column card", "RamWorks III (256 KB)", "RamWorks III (512 KB)", "RamWorks III (1 MB)", "RamWorks III (1.5 MB)", "RamWorks III (3 MB)" |
| Saved state card differences | Place | "Auxiliary slot" |
| Saved state card differences | Card | "RamWorks III (1 MB)", and the same for each size |
| Debugger, MMU panel | Row | "Aux bank", with a value such as "$05" or "$20 (not installed)" |
| Debugger, MMU panel | Tip | "The 64 KB auxiliary bank that the switches above use. A write to $C073 selects it." |

The label and first choice match the ones on `claude/z80-cpm-debugger`.
