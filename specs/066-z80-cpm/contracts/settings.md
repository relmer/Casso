# Contract: settings

## Machine settings JSON

A SoftCard is a slot entry, like any other card:

```json
{ "slot": 4, "device": "softcard" }
```

A Z-RAM Ultra is two keys on a //c machine:

```json
{ "zramModel": 3, "zramKB": 512 }
```

- `zramModel`: 0 (none), 1, 2, or 3 (Z-RAM Ultra 1 to 3), or 4 (Z-RAM II). Missing means 0.
- `zramKB`: read only when the model isn't 0. Missing means 256.
- A file written before this feature has neither key and no `softcard` entry, and loads with no Z80.

## User interface

The owner approved the strings below on 2026-12-28, apart from the ones marked as proposed, which wait for approval.

| Place | Control | Text |
|---|---|---|
| Slots tab, card list | Add-on card | "Microsoft SoftCard (Z-80)" |
| Slots tab, card list | Tip on the SoftCard while another slot has one | "Casso runs one SoftCard, and it's in slot 4." (proposed) |
| //c Machine tab | Drop-down label | "Z-RAM" (proposed; "Z-RAM Ultra" was approved before the Z-RAM II was a choice) |
| //c Machine tab | Choices | "None", "Z-RAM II (memory, Z-80)" (proposed), "Z-RAM Ultra 1 (memory)", "Z-RAM Ultra 2 (memory, clock)", "Z-RAM Ultra 3 (memory, clock, Z-80)" |
| //c Machine tab | Drop-down label | "Z-RAM memory" (proposed; "Z-RAM Ultra memory" was approved before) |
| //c Machine tab | Choices | "256 KB", "512 KB", "768 KB", "960 KB" |

The size list is hidden while no model is selected, and it is in the tab order only while visible. While a model is selected, the memory expansion card's list is set to none and disabled, because a real //c has room for one of the two boards (FR-033). A file with both loads with the Z-RAM Ultra alone. A change offers the same restart as any other hardware change.

## Boot check

`BootProbe::kpszNoZ80` remains for a CP/M loader's message on a machine that the check built without a Z80 card. A CP/M system disk is no longer in `UnemulatedHardware`'s list.
