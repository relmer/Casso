# Contract: machine JSON, ROM and disk downloads

Extends `specs/048-smartport-drives/contracts/machine-config.md`.

## Slot card

```jsonc
"slots": [
    // Sider host adapter: one or two drives
    { "slot": 7, "device": "sider-card", "rom": "xebec-103684c.rom",
      "ports": [ { "device": "sider-20mb", "image": "C:/Disks/Sider.img" },
                 { "device": "sider-10mb", "image": "C:/Disks/Sider2.img" } ] }
]
```

## Rules

- The card has two ports. The first port's drive is the controller with ID
  bit `$01` and the second port's the controller with ID bit `$02`. A card
  with one port listed has no second controller, and a selection of ID bit
  `$02` is not answered.
- `device` on a port is `sider-10mb` or `sider-20mb`. The rules below apply
  to each port.
- An image mounts when its size is the drive model's size. An image of the
  other model's size changes the port's device to that model, with a notice.
  Any other size is declined with the two valid sizes stated.
- With `"image": ""` the drive is attached and empty: the controller reports
  the drive not ready and the ROM's boot falls through to the next slot.
- The Machine tab's "Create blank image" for the Sider writes zeros of the
  model's size.
- The card is offered on the machines that have slots. Slot 7 is suggested
  first.
- No embedded machine has the card, so no `$cassoMachineVersion` changes.
- The ROM resolves under `Devices/SiderCard/` in the ROM cache.

## ROM catalog

| File | Size | CRC-32 | Description |
|---|---|---|---|
| `xebec-103684c.rom` | 2,048 | `9e62e15f` | Sider Multi-OS ROM (Xebec 103684C) |

A SHA-1 is pinned at the first fetch, as for the ProFile ROMs.

## Stock disk downloads

From Asimov, `images/hardware/storage/disk/sider/`, offered from the Sider's
menu and the disk picker:

- SiderWare installation utilities
- SiderWare support utilities for DOS 3.3
- SiderWare support utilities for ProDOS
- SiderWare support utilities for CP/M
- SiderWare support utilities for Pascal

The exact file list and hashes are pinned by the download task.
