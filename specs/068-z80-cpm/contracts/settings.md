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

A Premium SoftCard IIe is one key on a //e machine:

```json
{ "auxCard": "premium-softcard" }
```

Missing means the extended 80-column card.

## User interface

The owner approved the strings below on 2026-12-28 and 2026-12-30.

| Place | Control | Text |
|---|---|---|
| Slots tab, card list | Add-on card | "Microsoft SoftCard (Z-80)" |
| Slots tab, card list | Tip on the SoftCard while another slot has one | "Only one SoftCard can be installed." |
| //c Machine tab | Drop-down label | "Z-RAM" |
| //c Machine tab | Choices | "None", "Z-RAM II (memory, Z-80)", "Z-RAM Ultra 1 (memory)", "Z-RAM Ultra 2 (memory, clock)", "Z-RAM Ultra 3 (memory, clock, Z-80)" |
| //c Machine tab | Drop-down label | "Z-RAM size" |
| //c Machine tab | Choices | "256 KB", "512 KB", "768 KB", "960 KB" |
| //e Slots tab | Row label, after slot 7 | "Auxiliary" (proposed) |
| //e Slots tab | Choices | "Extended 80-column card", "Microsoft Premium SoftCard IIe (Z-80)" (proposed) |
| //e Slots tab | Note, with Apple's card | "The auxiliary slot is a separate connector on the //e's main board. It takes only cards made for it, not the cards for slots 1 to 7." Then, as a second paragraph, "The extended 80-column card adds 64K of RAM and the 80-column display." (proposed) |
| //e Slots tab | Note, with the Premium SoftCard | The same first paragraph, then "The Premium SoftCard IIe adds the same 64K of RAM and 80-column display, plus a Z-80 for CP/M." (proposed) |

The size list is hidden while no model is selected, and it is in the tab order only while visible. While a model is selected, the memory expansion card's list is set to none and disabled, because a real //c has room for one of the two boards (FR-033). A file with both loads with the Z-RAM Ultra alone. A change offers the same restart as any other hardware change.

## Boot check

A CP/M system disk is booted on machines that have a Z80 card: the machine it was captured from, an enhanced //e, and a //c. A disk whose sectors can't be read is booted without a card first, and then with one if its loader prints that it found no card. `BootProbe::kpszNoZ80` is the reason only when no such machine could be built.

A disk with CP/M for Microsoft's Premium SoftCard IIe is booted on an enhanced //e with that card.

The owner approved these strings on 2026-12-30, apart from the ones marked as proposed.

| Place | Text |
|---|---|
| Machine in a boot result | "Apple //e with a Premium SoftCard", "enhanced Apple //e with a Premium SoftCard" (proposed), "Apple ][ with a SoftCard", "Apple ][+ with a SoftCard", "Apple //e with a SoftCard", "enhanced Apple //e with a SoftCard", "Apple //c with a Z-RAM II" |
| Reason a disk booted | "CP/M booted to the A> prompt." |
