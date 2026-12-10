---

description: "Task list for spec 054, Sider hard drive"
---

# Tasks: Sider hard drive

**Input**: Design documents from `specs/054-sider-hard-drive/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md), [data-model.md](data-model.md), [contracts/](contracts/), [quickstart.md](quickstart.md)

**Tests**: Tests first, per the constitution's testing discipline. Each
implementation task follows the test task for it, and each test is checked
to fail before the code exists. Unit tests use in-memory stores and fakes,
with no file I/O. A test without its ROM or image fails; it never skips.
The MAME tests run only with `CASSO_SIDER_EMULATOR` set, as the other MAME
link tests do, and are run before the master merge.
Every scenario run has a time limit.

**Research status**: `research.md` marks each hardware fact as checked or to
verify. A task that depends on a "to verify" fact comes after the task that
checks it, and the checking task updates `research.md`, `data-model.md` and
the contracts before any test is written from them.

**Organization**: Phases follow the plan's delivery order, not the spec's
story numbering. The Sider report (story 7) comes first, with the partition
table reader and the link program's whole-drive unit it depends on, so a
tester's results arrive before the emulation is written. Then the rest of
the partition code (stories 1 and 6), the emulation (story 2), the desk
(story 3) and the rest of the link (stories 4 and 5). Task numbers are
stable and are not in execution order; the phases are.

**Gates while iterating**: build, the touched unit tests and the touched
scenario tests. Tree style, the full unit tests and the full scenario tests
run in the last phase.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies on incomplete tasks)
- **[Story]**: The spec's user story (US1 to US7)

---

## Phase 1: Setup

**Purpose**: The ROM, the reference images, the SiderWare disks and the MAME target for tests.

- [X] T001 Find a stable URL for the Multi-OS ROM (research R11) and add its row to `scripts/FetchRoms.ps1`: `xebec-103684c.rom`, 2,048 bytes, under `Devices/SiderCard/`, with CRC-32 `9e62e15f` checked and a SHA-1 pinned at the first fetch. A mismatch deletes the file and fails the fetch. Add it to `-Fixtures`. Write the URL and the SHA-1 into `research.md` R11 and `contracts/machine-config.md`
- [X] T002 Add the SiderWare installer and the four support disks (Asimov, `images/hardware/storage/disk/sider/`) to the `-Fixtures` fetch in `scripts/FetchRoms.ps1`, with pinned hashes, for scenario tests only. Write the file list and hashes into `contracts/machine-config.md`
- [X] T003 Write `scripts/MakeSiderReferenceImages.ps1`: the MAME run of `docs/file-formats/sider-layout.md` ("How this was found"), with the diagnostic patches, producing the default and variant raw images under `ScenarioTests/Fixtures/Sider/` (untracked). The script takes the MAME folder as a parameter and stops MAME with a time limit
- [X] T065 Add an `IIeSider` target to `scripts/EmuTargets/Mame.ps1`: `apple2ee` with a Super Serial Card in slot 2 on a listening socket, as the `IIeSuperDrive` target has it, and the Sider 1 card in slot 7 (`-sl7 sider1 -hard <chd>`). Add `-HardImage` taking a raw Sider image, converted to a CHD of 612 or 306 cylinders, 4 heads, 32 sectors of 256 bytes with `chdman`, and `-ExtractHard` converting the CHD back to raw after MAME stops. Copy the ROM to MAME's `roms\a2sider1` from Casso's data folder if it isn't there

---

## Phase 2: Foundational

**Purpose**: The in-memory drive builder that every later unit test uses.

- [X] T004 Write `UnitTest/EmuTests/SiderImageBuilder.h`: builds a Sider drive in a memory block store from a description (small and large DOS volume counts, CP/M parameter blocks, ProDOS starts and sizes, Pascal starts and sizes, drive parameters), writing sector 0's text at `$D0`, sector 1's table by the offsets of `docs/file-formats/sider-layout.md`, each DOS VTOC and catalog, CP/M directories filled with `$E5`, ProDOS volume headers and Pascal directories. Add `DefaultDrive ()` and `VariantDrive ()` with the two reference drives' values from the format document
- [X] T005 [P] Write `UnitTest/EmuTests/SiderImageBuilderTests.cpp`: the default drive's sector 1 bytes equal the reference table's bytes listed in the format document, for each documented offset

**Checkpoint**: Unit tests can build any Sider drive without a file.

---

## Phase 3: User Story 7 - Report on a real Sider (Priority: P1)

**Goal**: A tester with a real Sider runs a read-only report over the link and sends back its files.

**Independent Test**: The report against MAME's Sider and `FakeApple`, with the drive byte-identical afterward.

### Partition table (also story 1's foundation)

- [X] T006 [P] [US1] Write `UnitTest/EmuTests/SiderLayoutTests.cpp`: recognition by each step of the format document (a miss on any step returns `PartitionLayoutKind::None`); the default and variant drives' partitions with the `volumeKind`, `name`, `type`, `dosSectors`, `firstBlock` and `blockCount` of data-model.md's table; absent entries skipped (no large volumes, all-`$FF` CP/M block, zero-size ProDOS drive, `$FFFF` Pascal start); a partition past the end of the store has `damaged` set and `blockCount` cut to the store; a Pascal unit with an unreadable directory is damaged and extends to the next unit's start; volume 1 with VTOC number 254 is `Volume 1`
- [X] T007 [US1] Add `PartitionLayoutKind::Sider`, its `GetLayoutName` text "Sider" and the optional `cpm` field (`CpmDiskParameters`) on `Partition` in `CassoEmuCore/Devices/Disk/Partitions/PartitionLayout.h` and `.cpp`
- [X] T008 [US1] Write `CassoEmuCore/Devices/Disk/Partitions/SiderLayout.h` and `.cpp`: `SiderTable` parsed from sector 1 (data-model.md), `TryDetect (IBlockStore &, std::vector<Partition> &)`, and add it to `PartitionLayout::Detect`'s list ahead of the layouts that accept any ProDOS-looking store. Table offsets are constants
- [X] T009 [US1] Add the Sider cases to `UnitTest/EmuTests/PartitionLayoutTests.cpp`: `Detect` on a Sider drive returns `Sider`, and on each existing layout's fixture returns what it returned before

### Whole-drive unit in the link program

- [X] T049 [P] [US7] Add a whole-drive unit over an in-memory Sider image (from `SiderImageBuilder`) to `UnitTest/CassoLink/FakeApple.h`, and tests under `UnitTest/CassoLink/`: kind `$FE` sets `CassoLinkBlockDevice::isWholeDrive`; a whole-drive unit with 0 blocks is not listed; an older host ignores the unit
- [X] T050 [US7] Add `isWholeDrive` and the unit's description to `CassoEmuCore/CassoLink/Session/CassoLinkSessionTypes.h`, `CassoLinkCodec.*` and `CassoLinkBlockDevices.*`
- [X] T047 [US7] Add the whole-drive unit to `CassoEmuCore/CassoLink/Apple/Modules/Block.s` by `contracts/link-whole-drive-unit.md`: detect the ROM (`$59` at `$CnFF` and `(C) XEBEC` at `$Cn50`), read sectors 0 and 1 through `$Cn1A` for the size, add the unit to the list, and route Read and Write blocks for unit 0 to a command block call. Update the module's header comment. Increase `kBlockModuleVersion` in `CassoEmuCore/CassoLink/LinkProgram.h`
- [X] T048 [US4] Check the SOS block module (`LinkProgram::MakeSosBlockModule`) builds and the Apple /// link tests succeed with the module change
- [X] T068 [US7] Write `ScenarioTests/CassoLinkMameSiderTests.cpp`, in the form of `CassoLinkMame35Tests.cpp`, run when `CASSO_SIDER_EMULATOR` is `mame` and time-limited: the link program on MAME's //e with the `IIeSider` target and the default reference image lists the whole-drive unit with the drive's block count; reads of the first block, a block in each partition kind and the last block equal the image's; a blank CHD's unit has 0 blocks; verify and run packets work on the unit

- [X] T081 [US7] List the Sider's ProDOS drives: in `CassoEmuCore/CassoLink/Apple/Modules/Block.s`, when a ProDOS driver's STATUS fails for drive 1 or 2, read block 0 of that drive and call STATUS again (research R8). Add a case to `ScenarioTests/CassoLinkMameSiderTests.cpp`: the slot 7 list has `/HARD1` and `/HARD2` with the table's sizes ahead of the whole-drive unit

### Report

- [X] T071 [US7] Read `CassoEmuCore/CassoLink/Apple/Program.s` and `CassoLinkCodec.h` for a command that returns memory bytes (research R14). Write the finding into `research.md` R14 and adjust `contracts/link-whole-drive-unit.md`'s probe to use it for the signature bytes and the ROM if it exists
- [X] T072 [P] [US7] Add a Sider probe reply and a count of every Write blocks request to `UnitTest/CassoLink/FakeApple.h`, and write `UnitTest/CassoLink/SiderReportTests.cpp`: against a `FakeApple` with the default drive, the report has each section of `contracts/sider-report.md` in order; the partitions section has one line per partition with "found"; a failing alternate-track read is listed with its sense bytes and the report goes on; a fake with no Sider card produces the slots section and "no Sider was found"; an unknown ROM or a drive with no table produces the ROM, a hex dump of sectors 0 and 1 and the unrecognized parts; `SiderReport.bin` read back has a `ROM ` entry and a `SECT` entry for each sector read; the fake's write count is 0 after every case
- [X] T073 [US7] Add the Sider probe as a module, `CassoEmuCore/CassoLink/Apple/Modules/Sider.s`, by `contracts/link-whole-drive-unit.md` (the command's six bytes are zeros in the module, the REQ wait is bounded, a timeout ends with a reset pulse), its code to `CassoLinkCodec::kCommands`, its build to `LinkProgram`, and its request and reply to `CassoLinkHost`
- [X] T074 [US7] Write `CassoEmuCore/CassoLink/Session/SiderReport.h` and `.cpp` to T072: the steps of `contracts/sider-report.md` over a session, the text formatter, the entry writer and reader, with file output through an injected writer. It calls the probe, List block devices and Read blocks, and has no call to Write blocks
- [X] T057 [US7] Add continue-past-error to the block transfer in `CassoEmuCore/CassoLink/Session/CassoLinkBlockTransfer.*` if it stops at the first failed block today: the failed blocks are filled with zeros, listed at the end, and the choice is offered once per transfer
- [~] T075 (not taken: no tester with a real Sider is expected, so MAME and Casso are the only test targets; owner, 2026-12-08) [US7] Add the "Sider report" command for a linked Apple in `CassoEmuCore/CassoExplorer/Actions/ActionsSiderReport.h` and `.cpp`, with its menu entry in `CassoExplorerCommands.*`: a folder picker, progress with cancel, the whole-drive pull offer (through `CassoLinkBlockTransfer`, with FR-032's continue past a failed block, T057), and a finish message with the folder. Take the command's text to the owner before push. **Postponed (owner, 2026-12-06)**: the tester's Sider isn't connected, so the menu entry is removed and the report's code stays. When it returns: no folder picker and no whole-drive pull offer; write the report to `%TEMP%` or to the folder where Casso stores its settings, open a tab on that folder when the report is done, and show the report in the preview so the tester can copy it
- [x] T076 [US7] Add report cases to `ScenarioTests/CassoLinkMameSiderTests.cpp`: the report run against MAME's Sider with the default reference image lists every partition as found, its `SECT` entries equal the image's sectors, the whole-drive pull equals the image, and the CHD extracted after MAME stops is byte-identical to the one it started with (SC-010)
- [~] T077 (not taken: no tester with a real Sider is expected, so MAME and Casso are the only test targets; owner, 2026-12-08) [US7] Write `docs/sider-hardware-test.md` for the tester: the equipment (an Apple II with slots, a Sider with the Multi-OS ROM, a CassoLink connection, a Windows PC), getting and starting the build, linking, running the report, and the files to send back, with the statement that the report doesn't write to the drive. Follow it step by step against MAME to check it (SC-011). Take it to the owner before it goes out
- [~] T078 (not taken: no tester with a real Sider is expected, so MAME and Casso are the only test targets; owner, 2026-12-08) [US7] Package a build for the tester with the owner: confirm how the tester gets Casso Explorer (a release, or a zip of this branch's build) and where a developer build stores its data on the tester's PC

**Checkpoint**: The build and its document go to the tester. The phases below go on without waiting.

- [~] T079 (not taken: no tester with a real Sider is expected, so MAME and Casso are the only test targets; owner, 2026-12-08) [US7] When a tester's report arrives: read it with `SiderReport`'s reader, write the status register values into `research.md` R3 and `contracts/card-and-controller.md`, the table and any differences from the format document into `docs/file-formats/sider-layout.md`, the alternate-track result into `research.md` R8 (closing T059), and the ROM's hash into R11 if it differs. Add the tester's sectors 0 and 1 as a third drive in `SiderImageBuilder` and `SiderLayoutTests`

---

## Phase 4: User Story 1 - Open a Sider image in Casso Explorer (Priority: P1)

**Goal**: A Sider image opens with every partition listed and usable.

**Independent Test**: quickstart section 1, steps 1 to 4 and 6.

### CP/M geometry

- [x] T010 [P] [US1] Extend `UnitTest/EmuTests/CpmVolumeTests.cpp`: a volume built from `CpmDiskParameters` with 2K blocks and with 4K blocks lists, reads, writes, deletes and renames files; 16-bit block numbers when DSM is over 255; the extent mask from EXM for files over one extent; a directory of DRM + 1 entries; no sector skew; and the existing 140K floppy cases succeed through `CpmDiskParameters::Floppy140K`
- [x] T011 [US1] Add `CpmDiskParameters` (SPT, BSH, BLM, EXM, DSM, DRM, AL0, AL1, CKS, OFF, and the derived values of data-model.md) and the constructor from a block store and a `CpmDiskParameters` to `CassoEmuCore/Machines/Apple2/Common/CpmVolume.h` and `.cpp`. Move the fixed 140K geometry into `CpmDiskParameters::Floppy140K`
- [x] T012 [US1] Pass `Partition::cpm` to the CP/M volume where partitions are opened (`CassoEmuCore/Devices/Disk/Partitions/PartitionAccess.cpp` and its callers), with a unit test in `UnitTest/CassoExplorer/ExplorerPartitionTests.cpp` that opens a Sider CP/M partition and lists a file

### DOS 3.3 large volumes

- [x] T013 [P] [US1] Add tests to the DOS 3.3 volume tests under `UnitTest/EmuTests/` for a volume of 50 tracks and 32 sectors in sector order: catalog, read, write, delete and free-sector count, with tracks and sectors taken from the VTOC (research R7)
- [x] T014 [US1] Fix whatever T013 finds in `CassoEmuCore/Machines/Apple2/Common/Dos33Volume.*`, `Dos33VolumeWriter.*` and `Dos33VolumeRemover.*`. If T013's tests succeed without a change, mark this task done with a note in `research.md` R7

### Casso Explorer

- [x] T015 [P] [US1] Add tests to `UnitTest/CassoExplorer/TreeModelTests.cpp` and `ExplorerPartitionTests.cpp`: a Sider store lists one drive entry with its partitions grouped by operating system, each with its name and size; a damaged partition is marked; a zero-filled store of a Sider drive's size is listed as an unformatted Sider drive; a store of another size with no table is listed as today
- [x] T016 [US1] Add the Sider drive, its operating system groups and the unformatted case to `CassoEmuCore/CassoExplorer/Model/TreeModel.*`, `DiskImageCatalog.*`, `ImageRecordCodec.cpp` and `Browser/BrowserLoader.*`, and its preview to `Browser/Preview/DiskImagePreviewer.*`. Take any new user-facing text to the owner before push
- [x] T017 [US1] Add the Sider cases to `ScenarioTests/PartitionTests.cpp`: the default and variant reference images open; every partition's file list is non-empty where the installer put files (DOS volume 1's utilities); a file written to a large DOS volume, a CP/M volume, `/HARD1` and a Pascal unit reads back identical
- [x] T066 [US1] Write `ScenarioTests/SiderMameTests.cpp`, run when `CASSO_SIDER_EMULATOR` is `mame` and time-limited: copy the default reference image, add a file to a small DOS volume, a large DOS volume and `/HARD1` with Casso Explorer's volume code, boot the copy in MAME through the `IIeSider` target, and read the text screen after `CATALOG,S7,D1,Vn` and a ProDOS `CAT` with a Lua script: each file is listed with its type and size, and a BASIC file loads and lists. Do the same for a CP/M volume and a Pascal unit if MAME boots those systems from the Sider with its Z80 card and the support disks; if it doesn't, write that into `validation.md`

### Format document

- [x] T018 [US1] Determine the bytes `docs/file-formats/sider-layout.md` lists as unknown (`$01-$02`, `$05`, `$18`) by disassembling the installer's table writer on the installation disk, and update the document. If a byte stays unknown, list the approaches that failed

**Checkpoint**: Story 1's acceptance scenarios are met on the reference images.

---

## Phase 5: User Story 6 - Partition images in an image file (Priority: P3)

**Goal**: Extract a partition to an image file and replace one from a file.

**Independent Test**: quickstart section 1, step 5.

- [x] T019 [P] [US6] Add tests to `UnitTest/CassoExplorer/ExplorerPartitionTests.cpp`: the bytes extracted from each kind of Sider partition equal the bytes `PartitionLayout::ReadPartition` returns, in the image kind for its file system (a small DOS volume as a 140K DOS-order image); replacing from an image of the same size writes it and the other partitions' bytes are the same after; an image of another size is declined with both sizes in the message; the replace is confirmed first with the text of FR-030
- [x] T020 [US6] Add extract and replace for a Sider partition to `CassoEmuCore/CassoExplorer/Actions/ActionsPartition.*`, using the existing partition actions where they fit. Take the confirmation and the size message to the owner before push
- [x] T021 [US6] Add a case to `ScenarioTests/PartitionTests.cpp`: extract a 400K DOS volume from the default image, open the result as a DOS 3.3 volume and compare its files; write a 140K DOS 3.3 image to a small volume and catalog it

**Checkpoint**: Casso Explorer's image file support is complete.

---

## Phase 6: User Story 2 - Install and run a Sider in Casso (Priority: P1)

**Goal**: The unmodified SiderWare install runs, and the drive boots.

**Independent Test**: quickstart section 2.

### Verify the hardware facts

- [x] T022 [US2] Disassemble the host adapter and controller tests on the DOS 3.3 support disk around the compares at disk offsets `$0AB62`, `$0ABDC`, `$0AC1E` and `$0AC8D` (format document, "How this was found"). Write every status register bit the tests read, the idle and selected values, and the timing each test allows into `research.md` R3 and `contracts/card-and-controller.md`
- [x] T023 [US2] Log every controller command the installer and the four support disks send, in MAME with a Lua write tap on `$C0F0`, through a full install and a boot of each operating system. Write the set, the meaning of `$0E`, and the sense codes the bad-block scan reads into `research.md` R4 and `contracts/card-and-controller.md`. Bound the MAME run with a time limit
- [x] T024 [US2] Run the installer on a 10 MB CHD in MAME, read the "Sider Characteristics" screen and sector 1, and write the 10 MB drive's parameters and table into `research.md` R6, `data-model.md` and `docs/file-formats/sider-layout.md`
- [x] T025 [US2] Read `CassoEmuCore/Devices/BlockDevice/IScsiTarget.h` and `ScsiHardDisk.*` and settle whether `XebecS1410` implements `IScsiTarget` (research R5). Write the answer into `research.md` R5 and `data-model.md`

### Controller

- [x] T026 [P] [US2] Write `UnitTest/BlockDeviceTests/XebecS1410Tests.cpp` over an in-memory image: each command of `contracts/card-and-controller.md` with its data bytes; Read and Write with the 21-bit sector, the count and a count of 0 as 256 sectors; Request sense's 4 bytes after an error; Initialize drive characteristics changes the size; Format drive and Format track fill with `$6C`; Read long and Write long move 4 more bytes; the sector buffer commands; a sector past the end and a drive with no image complete with the error bit and sense data; an unknown command completes with the invalid command sense code; reset from each phase returns to Idle; one `BlockDeviceEvent` per completed Read, Write and Format
- [x] T027 [US2] Write `CassoEmuCore/Devices/BlockDevice/XebecS1410.h` and `.cpp` to T026: the phases and state of data-model.md, command codes and sense codes as constants, the drive models' parameters, `IBlockDeviceEventSource`, and seek reports for the hard disk audio source

### Card

- [x] T028 [P] [US2] Write `UnitTest/BlockDeviceTests/SiderCardTests.cpp` with a fake controller: ROM bytes `$700-$7FF` at `$Cn00` and `$000-$6FF` at `$C800`; the expansion ROM selected by a slot page access and deselected at `$CFFF`; the SEL pulse with the ID bit selects; the reset pulse resets; REQ and bit 6 of the status in each phase; the idle and selected status values from T022; a card with no ROM is absent from the slot
- [x] T029 [US2] Write `CassoEmuCore/Devices/BlockDevice/SiderCard.h` and `.cpp` to T028, with the header comment in the form of `ProFileCard.h`'s. Register bits are constants
- [x] T030 [US2] Add `sider-card`, `sider-10mb` and `sider-20mb` to `CassoEmuCore/Devices/BlockDevice/BlockDeviceCatalog.*`, register `SiderCard::Create` in `CassoEmuCore/Core/ComponentRegistry.cpp`, and add the Sider image sizes to `BlockDeviceMedia.*`, with tests in `UnitTest/BlockDeviceTests/HardDiskAttachTests.cpp` for the rules of `contracts/machine-config.md` (a model's size mounts; the other model's size changes the port's device with a notice; any other size is declined with both valid sizes; an empty image is not ready)
- [x] T031 [US2] Wire the card in `CassoEmuCore/Shell/StorageCardWiring.*` and `MachineBuilder.*`: ROM load from `Devices/SiderCard/`, the drive from the port, the event source in `MachineRefs::blockDeviceSources`, and the audio source. Add the idle-cost case to `UnitTest/EmuTests/IdleDevicePerformanceTests.cpp`

### Boot and install

- [x] T032 [US2] Write `ScenarioTests/SiderInstallTests.cpp`, each case time-limited: (a) a machine with the card and the default reference image boots to the Sider menu; (b) `CATALOG,S7,D1,V3` from DOS 3.3 lists volume 3; (c) ProDOS booted from the drive has `/HARD1` and `/HARD2` online with the table's sizes; (d) the unmodified installer and DOS 3.3 support disk on a blank 20 MB image complete with no failed test, and the resulting sector 1 equals the default reference image's; (e) the same on a 10 MB image against T024's table; (f) a file written under DOS 3.3 is in the image afterward, and a file added through `SiderLayout` and `Dos33VolumeWriter` is listed by `CATALOG`
- [x] T033 [US2] Fix `XebecS1410` and `SiderCard` until T032 succeeds. Add a unit test for each defect found before fixing it
- [x] T034 [US2] Add CP/M and Pascal cases to `ScenarioTests/SiderInstallTests.cpp` from their support disks (set up, boot, list a Sider volume). They require a CP/M card and a language card setup on `TestMachine`; if Casso has no Z80 card, write that limit into `spec.md`'s assumptions and `quickstart.md`, and cover CP/M volumes through Casso Explorer's reader only
- [x] T035 [US2] Add interchange cases to `ScenarioTests/SiderMameTests.cpp`: the image T032(d) installs in Casso boots in MAME to the Sider menu, and DOS 3.3 and ProDOS start from it there; the MAME reference image boots in Casso (T032(a)). Write the result into `specs/054-sider-hard-drive/validation.md`
- [x] T067 [US2] Compare Casso with MAME on the same install: run the installer with the same keys in both (MAME with the diagnostic patches), and compare the controller command sequence Casso's event feed logs with T023's MAME log, and the two resulting images sector by sector. Write the cause of each difference into `validation.md`; a difference outside the three diagnostics MAME fails is a defect to fix in Casso or a fact to add to `research.md`

### Configuration and downloads

- [x] T036 [P] [US2] Add tests to `UnitTest/UiTests/SlotCardsTests.cpp` and `UnitTest/EmuTests/AssetBootstrapTests.cpp`: the Sider card is offered on machines with slots and not on the //c or //c Plus; its drive sizes are 10 MB and 20 MB; slot 7 is suggested first; the ROM download is offered when the ROM is missing and the card is absent until it arrives; "Create blank image" makes zeros of the model's size; the SiderWare disks are listed as downloads
- [x] T037 [US2] Add the card and its drive to `CassoEmuCore/Ui/Settings/SlotCards.*` and `HardwarePage.*`, the ROM row and the SiderWare stock disk rows to `CassoEmuCore/AssetBootstrap.*`, and the drive's label to `CassoEmuCore/Shell/Layout/DriveLabel.*`. Take the new user-facing text to the owner before push
- [x] T038 [US2] Add the machine JSON form of `contracts/machine-config.md` to the machine config loader with a load and save round-trip test under `UnitTest/EmuTests/`, and the Sider's image change, write protection and save rules by the other hard disks' code paths, with the Sider added to their existing tests

### Second drive

- [x] T082 [US2] Add tests to `UnitTest/BlockDeviceTests/SiderCardTests.cpp` and `HardDiskAttachTests.cpp`: a card with two controllers routes a selection with ID bit `$01` to the first and `$02` to the second; with one controller a selection of `$02` raises neither BSY nor REQ; each port takes a drive model and an image by the size rules; a reset resets both controllers; each controller is an event source
- [x] T083 [US2] Give `SiderCard` a second controller and the card's catalog row a second port in `CassoEmuCore/Devices/BlockDevice/SiderCard.*`, `BlockDeviceCatalog.*`, `CassoEmuCore/Shell/StorageCardWiring.*`, `MachineBuilder.*` and `MachineHost.cpp`, to T082 and `contracts/machine-config.md`. The Hardware page and the drive bar list both drives (with T037)
- [x] T084 [US2] Find how SiderWare sets up and addresses a second drive (the installer's subsystem choice, DOS 3.3's `D2`, ProDOS's units), from the ROM and the installer in Casso, and write it into `research.md` R4 and `contracts/card-and-controller.md`. Add a case to `ScenarioTests/SiderInstallTests.cpp`: an install on a second drive, a file written there is in the second image and the first image has no change (acceptance scenarios 8 and 9)

**Checkpoint**: Story 2's acceptance scenarios are met.

---

## Phase 7: User Story 3 - The Sider on the desk (Priority: P2)

**Goal**: A model of the Sider's case, with light, sounds and drive bar entry.

**Independent Test**: quickstart section 3.

- [x] T039 [US3] Collect the Sider ][ case's dimensions and details from the manual's specifications page and photographs (research R12). Write the dimensions, the sources and the photograph links into `scripts/modelgen/README.md`. Before modeling, get the owner's choice between the Sider ][ case and the 10 MB Sider's
- [x] T040 [US3] Write `scripts/modelgen/cad_sider.py` with CadQuery, on `cadkit.py` as `cad_hd20sc.py` and `cad_profile.py` are: the case, front panel, activity light, badge and feet. Render previews into `scripts/modelgen/previews/` and judge them against the photographs as a whole before going on
- [x] T041 [P] [US3] Add `Sider` to the model lists in `ScenarioTests/DeskModelAssetTests.cpp`, and cases to `UnitTest/UiTests/DeskDrivePlanTests.cpp`, `DeskSceneLayoutTests.cpp` and `DeskSceneModelTests.cpp`: a Sider is class `HardDisk`; it is placed by its case width under the existing rules; it has a face label and a light
- [x] T042 [US3] Add `DeskDriveModel::Sider` ahead of `Count` in `CassoEmuCore/Ui/Scene/DeskDrivePlan.*`, the baked model and its light to `DeskScene.*` and `DeskSceneModel.*`, its label to `DeskSceneFaceLabels.h` and `DeskSceneHardDiskLabels.h`, and the mesh to the build's asset list in `Casso/Casso.vcxproj`
- [x] T043 [US3] Add the Sider to the drive bar and to the hard disks' click, right-click and drop handling in `CassoEmuCore/Shell/Components/ShellDeskScene.*` and `CassoEmuCore/Ui/Chrome/EmulatorCommands.*`, and its seeks to `CassoEmuCore/Audio/HardDiskAudioSource.*`, with the Sider added to those files' existing tests
- [X] T044 [US3] Launch the Debug build with a Sider attached, capture the desk and the drive bar, and compare with the photographs. Send the captures to the owner

**Checkpoint**: Story 3's acceptance scenarios are met.

---

## Phase 8: User Story 4 - Files on a real Sider over CassoLink (Priority: P2)

**Goal**: A linked Sider is listed once, with every partition usable.

**Independent Test**: quickstart section 4, steps 1 to 3 and 7.

- [X] T045 [US4] Read how a linked block device with partitions is handled today in `CassoEmuCore/CassoLink/Session/CassoLinkBlockDevices.*` and `CassoEmuCore/CassoExplorer/Window/Managers/CassoLinkDriveManager.*` (research R9). Write the finding into `research.md` R9. If linked devices have no partition level, T051 and T052 add it for every layout
- [X] T046 [P] [US4] Add cases to `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`, once the emulated card exists (T031), the link program running on a machine with a `SiderCard` over an in-memory image: List block devices has the slot's two ProDOS drives and then a unit with unit 0, kind `$FE` and blocks of cylinders × heads × 16; a blank drive's unit has 0 blocks; Read blocks of the unit returns the image's bytes for the first block, a block in each partition kind and the last block; Write blocks changes exactly those bytes; verify, run packets for a formatted area and a stride above 1 work on the unit; Eject returns `ERRDRIVE`; a controller error returns `$27`; a machine with an HD20SC in slot 7 has no `$FE` unit. Done as `CassoLinkSiderTests` in that file. A blank drive lists no unit in slot 7 at all, so that case is open; stride, run packets and a controller error are covered only through the reads and the read past the end
- [X] T051 [P] [US4] Add tests to `UnitTest/CassoExplorer/TreeModelTests.cpp` and the CassoLink drive tests with `FakeApple`: a linked Sider is listed once with its partitions, and the slot's units 1 and 2 are not listed; a whole-drive unit whose layout is not `Sider` is not listed and the slot's ProDOS drives are; a file put, got, deleted and renamed on a linked DOS 3.3, CP/M, ProDOS and Pascal partition changes only the blocks the operation touched (counted on `FakeApple`); a dropped line during a put follows the rules for other linked drives
- [X] T052 [US4] Run `PartitionLayout::Detect` on a whole-drive unit's `LinkStore` and open each partition's volume over an offset store in `CassoEmuCore/CassoLink/Session/CassoLinkBlockDevices.*`; list the drive and its partitions and omit the slot's ProDOS drives in `CassoEmuCore/CassoExplorer/Model/CassoLinkConnections.*`, `TreeModel.*` and `Window/Managers/CassoLinkDriveManager.*`; and route `ActionsAppleDrive` put, get, delete, rename and make to a partition's volume
- [X] T053 [US4] Add a scenario case to `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`: through the session against the emulated machine, put a file on a DOS 3.3 volume and on `/HARD2`, then boot the machine's image and read each from the Apple side. Done as `FilesPutThroughTheSession_AreOnTheMachinesDrive`: DOS 3.3 lists the file after booting from the drive; booting ProDOS from the drive requires SiderWare's ProDOS application, so the /HARD2 file is read from the machine's image and through the link
- [x] T080 [US4] Add file cases to `ScenarioTests/CassoLinkMameSiderTests.cpp`: Casso Explorer's session lists every partition of MAME's drive; a file put on a DOS 3.3 volume and on `/HARD2` is in the CHD extracted after MAME stops, and is listed by `CATALOG` and `CAT` in a second MAME boot

**Checkpoint**: Story 4's acceptance scenarios are met against Casso's drive and MAME's.

---

## Phase 9: User Story 5 - Back up and restore a real Sider (Priority: P2)

**Goal**: Whole-drive and partition images move in both directions.

**Independent Test**: quickstart section 4, steps 4 to 6.

- [X] T054 [P] [US5] Add tests under `UnitTest/CassoLink/` and `UnitTest/CassoExplorer/` with `FakeApple`: a whole-drive pull equals the fake's image; a pull interrupted by a dropped line resumes and completes with an identical result, repeating only the packet in flight; a partition pull produces the image kind for its file system; a partition push of another size is declined with both sizes; a whole-drive push is declined when the image's size or bytes `$19-$1B` of its sector 1 differ from the drive's; each push is confirmed first, and the whole-drive confirmation has the text of FR-030; a block that fails in a pull is reported with its sector, and with "continue" chosen the pull completes and lists the unread sectors. The last clause is open: a linked block device's pull has no "continue" choice for a failed block
- [X] T055 [US5] Add whole-drive pull and push for a whole-drive unit to `CassoEmuCore/CassoExplorer/Actions/ActionsDriveImage.*` over `CassoLinkBlockTransfer`, with the size and drive parameter checks and the confirmation. Take the confirmation text to the owner before push
- [X] T056 [US5] Add partition pull and push on a linked Sider to `CassoEmuCore/CassoExplorer/Actions/ActionsPartition.*`, sharing T020's code for the image kind, the size check and the confirmation
- [X] T058 [US5] Add scenario cases to `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`, time-limited: pull the whole emulated drive and compare with its image; push a changed image and compare the machine's image; measure a freshly installed 20 MB drive's pull at 115,200 baud in emulated time and write the figure into `specs/054-sider-hard-drive/validation.md` against SC-005
- [x] T069 [US5] Add whole-drive cases to `ScenarioTests/CassoLinkMameSiderTests.cpp`: a whole-drive pull from MAME equals the raw image MAME was started with; a partition pull of DOS volume 1 equals that partition's bytes; a whole-drive push of the variant image followed by `-ExtractHard` equals the variant image, and MAME boots it
- [~] T059 (not taken: no real controller is available; the open question goes into `validation.md` and the README's Sider notes under T060 and T063; owner, 2026-12-08) [US5] Check on a real controller, when someone with a Sider is available, that the alternate tracks at the end of the drive read through READ (research R8). Until then, write the open question into `validation.md` and the README's Sider notes

**Checkpoint**: Story 5's acceptance scenarios are met against Casso's drive and MAME's.

---

## Phase 10: Polish and merge gates

- [x] T060 Walk every section of `quickstart.md` in a Debug build and write the results into `specs/054-sider-hard-drive/validation.md`
- [x] T061 Check SC-009: run the existing scenario tests and the idle-cost test for a machine without the card and a linked Apple without a Sider
- [x] T062 Update `docs/file-formats/sider-layout.md` with everything found (FR-007) and the "Card and ROM" section with the entry points of `research.md` R1
- [ ] T063 Write the `CHANGELOG.md` and `README.md` entries, last, and run Check-Prose on them. Take them to the owner before push
- [x] T070 Run the MAME tests (`CASSO_SIDER_EMULATOR=mame`): `SiderMameTests` and `CassoLinkMameSiderTests`, and write the results into `validation.md`
- [ ] T064 Merge master into the branch, then run `scripts/CheckStyle.ps1 -Mode Tree`, the full unit tests, the scenario tests with a time limit and the analysis build

## Phase 11: Sider drives in .hdv and MAME CHD files

**Goal**: Casso and Casso Explorer open a Sider drive in a `.hdv` file or a MAME CHD file. New images are `.sider`.

- [X] T085 Open a `.hdv` file as a Sider drive when its size and sector 1 match a Sider's: `BlockVolumeOpener::TryOpen` passes over a Sider drive, and `SiderLayout::IsDrive` checks the size, then the partition table. Unit test with `SiderImageBuilder`; scenario test with a copy of `default.raw` named `.hdv`
- [X] T086 Add the CHD bit reader and the Huffman decoder of the `huff` codec and the compressed map, in `CassoEmuCore/Devices/Disk/Chd/`
- [X] T087 Add the LZMA decoder (lc 3, lp 0, pb 2, no header) of the `lzma` codec
- [X] T088 Add the FLAC decoder of the `flac` codec, with the byte-order flag
- [X] T089 Read and write CHD files of version 5 in `ChdImage`: the codecs `none`, `zlib`, `lzma`, `huff` and `flac`, the compressed and uncompressed maps, the CRC-16 of each hunk and of the map, copies of a hunk, and the metadata. Decline a file with a parent, of another version or with an unknown codec. Write the `zlib` codec, copies of a hunk, the `GDDD` metadata and both SHA-1s. `SiderChdFile` checks the geometry. Unit tests with chdman's bytes, one per decoder, and a damaged hunk
- [X] T090 Open a CHD file through `ContainerPath`, `WrappedImageFileIo` and `VolumeImage`, so the tree, partitions, extract, write and file copy work; size the Sider card's drive from the CHD header. List `*.chd` in the image dialogs, add "MAME hard disk image (CHD)" to the catalog, and classify a CHD file by its header
- [X] T091 Write `ScenarioTests/SiderChdTests.cpp`: chdman makes CHD files of `default.raw` and `default-10mb.raw` with each codec, each reads back byte-identical with the same partitions; a CHD file Casso writes passes `chdman verify` and `chdman extracthd` returns its bytes
- [X] T092 Add FR-040 to `spec.md` and a CHD section to `docs/file-formats/sider-layout.md`
- [X] T093 Open a CHD file of any hard disk: `ChdDiskFile` (was `SiderChdFile`) unpacks every hard disk, which opens by its content as a `.hdv` does. A Sider card checks for a Sider drive, and SCSI and ProFile drives check for 512-byte units, before they attach a CHD file
- [X] T094 Add a Zstandard decoder (`ZstdDecoder`, from RFC 8878) for the `zstd` codec. Unit tests with chdman's bytes; scenario cases with `-c zstd`
- [X] T095 Decline CHD files of versions before 5 with the message "Casso supports CHD v5 only. This file is v{n}."
- [X] T096 Reword the version, size and codec messages, with messages for CD-ROM and LaserDisc files
- [X] T097 Move the CHD notes to `docs/file-formats/chd.md`, and widen FR-040 to every hard disk
## Phase 12: New Sider images

- [x] T098 Add a Partitions choice, Default or Custom, to Casso Explorer's save picker, for a new Sider image (`PickerRequest`, `FileDialogSpec`, `ExplorerPickerBar`)
- [x] T099 Build a new image with SiderWare's default partitions without running the installer: `SiderDefaultImage` puts the boot area together from the downloaded installer and DOS 3.3 support disks and the machine's monitor ROM, copies the support disk to DOS volume 254, and formats the empty volumes. Scenario test: the 20 MB and 10 MB images equal `default.raw` and `default-10mb.raw` byte for byte
- [x] T100 For Custom partitions, write the image blank and restart into the SiderWare installer from slot 6 (`IDM_START_FROM_SLOT_ONCE`). Answer the introduction, subsystem and size screens for the user (`ClipboardManager::QueueTypingSteps`), and run at Maximum speed until the installer prompts for the support disk
- [x] T101 List the SiderWare disks in the Disk ][ picker's Stock disks on a machine with a Sider
- [x] T102 Show a hard drive's size in the header of its right-click menu, as "Sider 20 MB, drive 1"

---

## Apple ///

The Apple /// Sider card is not part of this feature. It follows in 050-Apple-III after this feature merges into master (owner, 2026-12-08). See the Apple /// assumption in spec.md. Apple /// work here is paused.

## Dependencies

- Phase 2 (T004) precedes every unit test that builds a drive.
- Phase 3 depends only on phases 1 and 2. Its link tests run against MAME (T065) and `FakeApple`, since Casso's card comes in phase 6.
- T079 waits for a tester and blocks nothing. If a report arrives before phase 6, T022's status register findings are checked against it.
- Phases 4 and 5 follow phase 3's partition table tasks. Phase 5 follows phase 4.
- In phase 6, T022 to T025 precede T026 to T029. T032 follows T031.
- Phase 7 follows T031 (a drive to attach).
- Phase 8 follows phases 3 and 4 and T031 (T046 runs against Casso's card).
- Phase 9 follows phase 8, and T056 follows T020.

## Parallel opportunities

- T006 and T049 are in different test files. T072 can be written while T047 is built.
- T010, T013 and T015 are in different test files and can be written together.
- T022, T023 and T024 are separate MAME and disassembly investigations.
- T026 and T028 are different test files; T027 and T029 follow them.
- Phase 4 and the verify tasks of phase 6 don't share files.
- Phase 7's model work (T039, T040) doesn't share files with phase 8.

## Implementation strategy

Deliver in phase order. After phase 3 a tester can report on a real Sider;
after phase 4 Casso Explorer reads Sider images; after phase 6 Casso runs
one; after phase 7 it is on the desk; after phase 9 a linked drive has
everything an image file has. The branch merges to master once, after
phase 10, or earlier for the report if the owner chooses.
