# Implementation Plan: Sider hard drive

**Branch**: `054-sider-hard-drive` | **Date**: 2026-12-06 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/054-sider-hard-drive/spec.md`

## Summary

Add the Multi-OS Sider (10 MB and 20 MB) in three places: as a card and drive
in Casso with a desk model, as a partition layout in Casso Explorer, and as a
whole-drive unit over CassoLink.

The approach, from [research.md](research.md):

- **One partition reader.** `SiderLayout` reads sector 1's table from any
  `IBlockStore` and returns a `Partition` per volume. An image file and a
  linked drive are both block stores, so Casso Explorer's tree, file
  operations and partition images work on both through the same code.
  `CpmVolume` gains geometry from a disk parameter block.
- **Real ROM over two small classes.** `SiderCard` is the host adapter's two
  registers and `XebecS1410` is the controller and drive. The acceptance
  test is the unmodified SiderWare install, including the tests that fail
  under MAME.
- **No new link protocol.** The ROM has a call at `$Cn1A` that runs a
  controller command block, so the link program has no SASI driver.
  Every partition starts on an even sector, so the whole drive is a block
  device of 39,168 blocks. The block module lists it as one more unit, and
  the PC's existing store, cache, transfer, resume and compression apply.

A read-only **Sider report** command in Casso Explorer is delivered first,
with the partition reader and the link program's whole-drive unit. A tester
with a real Sider runs it over a link, and its results settle hardware
facts before the emulation is written.

Research marks each hardware fact as checked or to verify. The ROM's map,
the command block call, the registers the ROM uses and the on-disk format
are checked. The status register's other bits, the full command set and the
10 MB geometry are not, and each has a task ahead of the code that depends
on it.

## Technical Context

**Language/Version**: C++ (MSVC v145, C++23 as the solution sets it), 6502
assembly in Casso's ca65 dialect for the link program, Python 3 with
CadQuery for the desk model, PowerShell 7 for scripts.

**Primary Dependencies**: `CassoEmuCore`: the block device framework from
spec 048 (`BlockDeviceMedia`, the event feed, the hard disk audio source,
desk placement, the drive bar), the partition layouts and volumes from spec
033 (`PartitionLayout`, `Dos33Volume`, `CpmVolume`, `PascalVolume`, the
ProDOS volume code), and CassoLink's block module, `LinkStore` and block
transfer. No new third-party code.

**Storage**: Headerless drive images on the host, 256-byte sectors in
order. Writes go through `BlockDeviceMedia` in Casso and the caching block
store in Casso Explorer.

**Testing**: `UnitTest` for the layout, the CP/M geometry, the controller's
commands and the card's handshake, all over in-memory stores built by a
fixture builder. `ScenarioTests` for the SiderWare install and boots on
`TestMachine`, the reference images, MAME interchange, and the link program
against the emulated card. MAME 0.289's Sider is the second target: for
files Casso Explorer writes, for comparing Casso's emulation, and for the
link program on MAME's //e (research R10). Every scenario run has a time
limit.

**Target Platform**: Windows 11 x64 and ARM64 (ARM64 build-only).

**Project Type**: Desktop application over static core libraries.

**Performance Goals**: An idle Sider costs nothing per cycle. A whole 20 MB
drive, freshly installed, pulls over 115,200 baud in under 15 minutes
(SC-005).

**Constraints**: Clean-room (the spec's assumption). The ROM and the
SiderWare disks are fetched, never committed. No real Sider is available:
the link work is verified against Casso's emulation and MAME's.

**Scale/Scope**: One slot card, one controller, two drive sizes, one desk
model, one partition layout, one change to the CP/M volume, and one more
unit kind in the block module.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Status | How the design satisfies it |
|---|---|---|
| I. Code quality | Pass | EHM throughout; one class per `.h`/`.cpp` pair; table offsets, command codes and register bits are constants. |
| II. Testing discipline | Pass | Tests first per task. Unit tests use in-memory stores and a fake bus, with no file I/O. Each story has a scenario test. A test without its ROM fails; it does not skip. |
| III. UX consistency | Pass | The Sider uses the other hard disks' desk interaction, menus and wording, and the tree lists it as it lists other partitioned drives. Sentence case. New user-facing text is approved before push. |
| IV. Performance | Pass | The controller does no per-cycle work. Linked file operations read and write only the blocks they use. |
| V. Simplicity | Pass | The link reuses the block protocol; the layout reuses `Partition` and the volume classes; CP/M geometry replaces a fixed case with the general one. |
| VI. Thin exe, testable core | Pass | Everything is in `CassoEmuCore`. No executable gains code. |

No violations. Complexity Tracking is empty.

**Post-design re-check**: Pass. The data model doesn't add exe-side state, and
each contract in [contracts/](contracts/) is exercised from `UnitTest` or
`ScenarioTests`.

## Project Structure

### Documentation (this feature)

```text
specs/054-sider-hard-drive/
├── plan.md              # This file
├── research.md          # Phase 0 decisions
├── data-model.md        # Entities and state machines
├── quickstart.md        # Validation guide
├── contracts/
│   ├── machine-config.md    # JSON for the card and drive, ROM and disk downloads
│   ├── card-and-controller.md   # Registers, handshake, commands
│   ├── link-whole-drive-unit.md # The block module's Sider unit, and the probe module
│   └── sider-report.md          # The report's contents and files
├── checklists/
│   └── requirements.md
└── tasks.md             # /speckit-tasks output
```

### Source Code (repository root)

```text
CassoEmuCore/
├── Devices/
│   ├── BlockDevice/
│   │   ├── SiderCard.*              # new: host adapter, ROM mapping
│   │   ├── XebecS1410.*             # new: controller and drive
│   │   ├── BlockDeviceCatalog.*     # sider-card, sider-10mb, sider-20mb
│   │   └── BlockDeviceMedia.*       # Sider image sizes
│   └── Disk/Partitions/
│       ├── SiderLayout.*            # new: sector 1 table to Partition list
│       └── PartitionLayout.*        # PartitionLayoutKind::Sider, Detect list,
│                                    # Partition's CP/M parameter block
├── Machines/Apple2/Common/
│   ├── CpmVolume.*                  # geometry from a disk parameter block
│   └── Dos33Volume.*                # 50-track, 32-sector volumes if not handled
├── Core/ComponentRegistry.cpp       # register SiderCard
├── Shell/
│   ├── StorageCardWiring.*, MachineBuilder.*   # wire the card, events, audio
│   └── Layout/DriveLabel.*          # the Sider's label
├── Ui/
│   ├── Settings/SlotCards.*         # the card and its drive sizes on the Machine tab
│   └── Scene/
│       ├── DeskDrivePlan.*          # DeskDriveModel::Sider
│       ├── DeskScene.*, DeskSceneFaceLabels.h   # model, light, label
│       └── DeskSceneHardDiskLabels.h
├── AssetBootstrap.*                 # ROM and SiderWare disk downloads
├── CassoLink/
│   ├── Apple/Modules/Block.s        # whole-drive unit through $Cn1A
│   ├── LinkProgram.h                # block module version
│   ├── Session/CassoLinkBlockDevices.*   # the unit's kind, partitions
│   └── Session/SiderReport.*        # new: gathers and formats the report
└── CassoExplorer/
    ├── Model/TreeModel.*, CassoLinkConnections.*   # Sider drive and its partitions
    ├── Actions/ActionsSiderReport.*                # new: the report command
    ├── Window/Managers/CassoLinkDriveManager.*     # hide the slot's ProDOS drives
    └── Actions/ActionsPartition.*, ActionsDriveImage.*   # partition images, confirmations

scripts/
├── FetchRoms.ps1                    # the Multi-OS ROM
└── modelgen/cad_sider.py            # new: the case model

docs/file-formats/sider-layout.md    # completed as facts are found (FR-007)

UnitTest/
├── BlockDeviceTests/SiderCardTests.cpp, XebecS1410Tests.cpp
├── DiskTests/SiderLayoutTests.cpp, CpmGeometryTests.cpp, SiderImageBuilder.h
├── CassoLink/                       # FakeApple's whole-drive unit
├── CassoExplorer/TreeModelTests.cpp
└── UiTests/DeskDrivePlanTests.cpp, SlotCardsTests.cpp

ScenarioTests/
├── SiderInstallTests.cpp            # unmodified install, boots, MAME interchange
├── PartitionTests.cpp               # the reference images
├── CassoLinkBlockEmulatorTests.cpp  # link program against SiderCard
└── DeskModelAssetTests.cpp          # the Sider model
```

**Structure Decision**: Everything goes in the existing directories of
`CassoEmuCore`, next to the code it follows: the card beside `ProFileCard`,
the layout beside the other partition layouts, the link change inside the
block module. The test directories above are the nearest existing ones;
`/speckit-tasks` uses the real paths.

## Phases

A phase is done when its stories' scenario tests succeed. Phase 5
depends on phases 1 and 3.

1. **Report on a real Sider** (story 7): `SiderImageBuilder`, `SiderLayout`,
   the MAME target, the block module's whole-drive unit and probe,
   `SiderReport`, the command and the tester's document. Tested against
   MAME's Sider and `FakeApple`. The build goes to the tester here.
2. **Partition code** (stories 1 and 6): CP/M geometry, DOS 3.3 large
   volumes, tree entries, partition extract and replace. Complete the
   format document for the unknown bytes.
3. **Emulation** (story 2): verify tasks for R3 and R4, `XebecS1410`,
   `SiderCard`, catalog and machine JSON, Machine tab, ROM and disk
   downloads, the install scenario, the 10 MB drive, MAME interchange.
4. **Desk** (story 3): reference dimensions, `cad_sider.py`, model
   registration, label, light, sounds, drive bar.
5. **Link** (stories 4 and 5): partitions on linked devices, hiding the slot's ProDOS
   drives, whole-drive and partition transfers with their confirmations.

The tester's report can arrive during any later phase. Its findings go
into research and the format document when it does.

## Complexity Tracking

No violations.
