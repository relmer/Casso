# Contract: settings

## Machine settings JSON

A SoftCard is a slot entry, like any other card:

```json
{ "slot": 4, "device": "softcard" }
```

A Z-RAM Ultra is two keys on a //c machine:

```json
{ "zramUltraModel": 3, "zramUltraKB": 512 }
```

- `zramUltraModel`: 0 (none), 1, 2, or 3. Missing means 0.
- `zramUltraKB`: read only when the model isn't 0. Missing means 256.
- A file written before this feature has neither key and no `softcard` entry, and loads with no Z80.

## User interface

The owner approved every string below on 2026-12-28.

| Place | Control | Text |
|---|---|---|
| Slots tab, card list | Add-on card | "Microsoft SoftCard (Z-80)" |
| //c Machine tab | Drop-down label | "Z-RAM Ultra" |
| //c Machine tab | Choices | "None", "Z-RAM Ultra 1 (memory)", "Z-RAM Ultra 2 (memory, clock)", "Z-RAM Ultra 3 (memory, clock, Z-80)" |
| //c Machine tab | Drop-down label | "Z-RAM Ultra memory" |
| //c Machine tab | Choices | "256 KB", "512 KB", "768 KB", "960 KB" |

The size list is hidden while no model is selected, and it is in the tab order only while visible. While a model is selected, the memory expansion card's list is set to none and disabled, because a real //c has room for one of the two boards (FR-033). A file with both loads with the Z-RAM Ultra alone. A change offers the same restart as any other hardware change.

## Boot check

`BootProbe::kpszNoZ80` remains for a CP/M loader's message on a machine that the check built without a Z80 card. A CP/M system disk is no longer in `UnemulatedHardware`'s list.
