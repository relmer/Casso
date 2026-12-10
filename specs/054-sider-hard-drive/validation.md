# Validation: Sider hard drive

## SC-005: whole-drive pull time

Measured 2026-12-06 by `CassoLinkSiderTests::OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession`
in `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`. The drive is
`ScenarioTests/Fixtures/Sider/default.raw`, a freshly installed 20 MB drive
(39,168 blocks), on Casso's emulated Sider card in an enhanced //e. The link
is a Super Serial Card in slot 2 at 115,200 baud. Time is the emulated CPU's
cycles divided by its clock.

| Measure                     | Result           | SC-005 target |
|-----------------------------|------------------|---------------|
| Pull of the whole drive     | 819 s (13.6 min) | under 15 min  |
| Image equals the drive      | yes              | yes           |

SC-005 is **met**. Remeasured 2026-12-07 after the block module's changes:
21,342 cycles a block, about 20.9 ms of emulated time, read over ten
requests of 32 blocks from block 1000 on the same rig, including each
request's round trip. Across the drive's 39,168 blocks that is 819 s. In
the whole-drive scenario test the image equals the drive and the pushed
image is written.

The first measurement, 1,630 s (27 min), was about 40,000 cycles a block,
and in a profile of the Apple's instructions the time was the processor's,
not the line's:

| Where                                   | Cycles a block, before | After  |
|-----------------------------------------|------------------------|--------|
| The Sider ROM's command block call      | 9,571                  | 9,571  |
| Copy from the run buffer                | 8,216                  | 0      |
| Scans for runs (two on a serial link)   | 11,234                 | 5,617  |
| Zero page saved and restored            | 5,770                  | 1,751  |
| Progress drawn on the Apple             | about 2,000            | about 250 |

A block of the blank space goes on the line as a Block runs packet of
about 20 bytes, so the line's time is small beside the ROM's call.

The push direction has no compression: a Write blocks request takes each
block as Block data, 512 bytes, with an Acknowledge for each.

## Acceptance scenario 7: drives move between Casso and MAME

Checked 2026-12-07 by `SiderMameTests` in `ScenarioTests/SiderMameTests.cpp`
with `CASSO_SIDER_EMULATOR=mame`, against MAME 0.289's `apple2ee` with the
Sider card in slot 7 (`scripts/EmuTargets/Mame.ps1 -Target IIeSider`).

| Check | Result |
|-------|--------|
| A blank 20 MB drive set up in Casso by the unmodified installer boots in MAME to the Sider main menu | yes |
| DOS 3.3 from that menu in MAME lists volume 3 with `CATALOG,S7,D1,V3` | yes |
| ProDOS, from the ProDOS Users Disk through the menu's slot 6 choice, lists `/HARD1` in MAME | yes |
| The reference drive, set up in MAME, boots in Casso to the Sider main menu and starts DOS 3.3 | yes |

Both directions are met.

## The same install in Casso and MAME

Checked 2026-12-07. Both installs set up a blank 20 MB drive with the same
keys: `C600G`, Return twice, subsystem 1, the 20 MB drive, `I`, `Y`, Return
until the prompt for the DOS 3.3 support disk, then `GO`.

- **MAME 0.289**: `scripts/MakeSiderReferenceImages.ps1 -Image Default`
  with `CASSO_SIDER_LOG` set, which loads a copy of the support disk with
  the three host adapter tests MAME fails patched out (research R3).
- **Casso**: the unmodified support disk, with the commands logged by
  `ScenarioTests/SiderCommandLog`, in the line format of
  `scripts/EmuTargets/SiderInstall.lua`.

| Measure | Result |
|---------|--------|
| Commands sent | 236,588 in each |
| Command lines that differ: command bytes, short data, status and message | none |
| Image sectors that differ | 4 of 78,336 |

The differing sectors are `$4AB`, `$4AC`, `$575` and `$576`, 4 bytes in
each: `$D0` in Casso's image and `$EA` in MAME's. They are the two copies
of the support disk's host adapter tests that the installer writes to the
drive. MAME's copy has a `BNE` replaced by two `NOP`s after each patched
compare, and Casso's is the unmodified disk. Every difference comes from
the diagnostics MAME fails; none is a Casso defect.

## Files and whole drives between Casso and MAME

Checked 2026-12-08 with `CASSO_SIDER_EMULATOR=mame` against the same
`IIeSider` target. The link tests run MAME unthrottled
(`Mame.ps1 -Unthrottled`). At the machine's speed the emulated Apple reads
the Sider at about 2.4 KB a second, so a whole-drive pull would take more
than two hours.

| Check | Test | Result |
|-------|------|--------|
| Files Casso writes to a small DOS 3.3 volume, a large one and `/HARD1` are listed by `CATALOG` and `CAT` in MAME, and a BASIC file loads, lists and runs | `SiderMameTests::FilesAddedByCasso_AreListedAndLoadInMame` | pass |
| Casso Explorer's session lists every partition of MAME's drive, in 4 to 16 seconds | `CassoLinkMameSiderTests` | pass |
| A file put through the session on volume 3 and on `/HARD2` is in the drive MAME writes out, and `CATALOG` and `CAT` list it in a second boot | `CassoLinkMameSiderTests::FilesPutThroughTheSession_AreOnMamesDrive` | pass |
| A whole-drive pull equals the image MAME started with (1,154 s) | `CassoLinkMameSiderTests::TheWholeDrive_IsPulledAndPushed_OnASiderInMame` | pass |
| A pull of DOS volume 1 equals that partition's bytes | same | pass |
| A whole-drive push of the variant image equals the drive MAME writes out (1,703 s), and MAME boots it to the main menu | same | pass |

CP/M and Pascal weren't checked in MAME. The `IIeSider` target has no Z80
card.

## Quickstart walk (T060)

Walked 2026-12-09 in a Debug build. Each section's automated tests ran, and
the desk was captured from a running copy. Steps that take clicks in a
window weren't walked.

| Section | Checked by | Result |
|---|---|---|
| 0. Sider report | `SiderReportTests`, and `TheReport_ReadsTheCardAndEveryPartition_OnASiderInMame` | pass |
| 1. Casso Explorer on an image | `SiderLayoutTests`, `CpmGeometryTests`, `PartitionTests`, and the MAME file tests | pass |
| 2. Install and run in Casso | `SiderInstallTests`, `XebecS1410Tests`, `SiderCardTests`, `CassoInstall_BootsInMame` and `MameInstall_BootsInCasso` | pass |
| 3. Desk | `DeskModelAssetTests`, `DeskDrivePlanTests`, and a capture of the desk with a 20 MB Sider booted to its main menu | pass. The drive bar and the right-click menus weren't checked |
| 4. Link | `FakeApple` tests and the eight MAME Sider tests | pass |

### Steps walked in the window

Walked 2026-12-09 in a Debug build by posting mouse and key messages to the
window, with no change of focus.

| Step | Result |
|---|---|
| 2.5: ProDOS from the Sider menu, with `PRODOS` and `BASIC.SYSTEM` from the ProDOS Users Disk copied onto `/HARD1` | pass. `CAT /HARD1` lists both files and `CAT /HARD2` lists an empty volume |
| 3.3: the right-click menu of a Sider on the desk and in the drive dock | pass. The header reads "Sider 20 MB, drive 1" |
| 3.3: moving the hard disks between the desk and the dock | pass. The window resizes to fit, as Ctrl+0 does |
| 4.4: a whole-drive pull canceled partway, then resumed | pass, by `OnDemand_AnInterruptedPull_Resumes` |
| New image, Custom: the save picker, the confirmation, and the installer run at Maximum speed to the partition screen, with its first questions typed for the user | pass. The speed returns to 1 MHz at the prompt for the support disk |

Found on the walk:

- The pickers' Formatted size column listed a 20 MB Sider as 19 MB. Fixed.
- The New Sider disk image picker opened on the monitor with the mouse
  pointer, not over the picker that opened it.
- In the dock, a Sider's drive 2 appears only while the pointer is over
  drive 1. Posted input can't drive that, so it wasn't checked.

The owner walked section 2 on an enhanced //e the same day:

| Step | Result |
|---|---|
| 2.1: a 20 MB Sider added on the Machine tab, and a new image with Custom partitions | pass |
| 2.3: the install. "TESTING ROM", "TESTING HOST ADAPTER" and "TESTING CONTROLLER" end with no error, and the install ends at the prompt for the Backup/Restore disk | pass |
| 2.4: a restart with no floppy starts the Sider main menu | pass |
| 2.5: DOS 3.3 from the menu, `CATALOG,S7,D1,V3` and `CATALOG,S7,D1,V1` | pass |
| 2.5: ProDOS 2.4.3 through the menu's slot 6 choice. Bitsy Bye's Tab lists `/HARD1` and `/HARD2` | pass |
| 2.5: Apple Pascal 1.3 through the menu's Pascal choice, from unit 4. The Filer's volume list has `HARD1:` to `HARD4:` as units 9 to 12 | pass |

Pascal started from the floppy without the Sider menu has no units 9 to 12.
The Sider ROM attaches them only through the menu's Pascal choice.

Found on the owner's walk:

- The Custom flow returns to 1 MHz at the prompt for the support disk, so
  the surface check after GO runs at the machine's speed: about 34 minutes
  for 20 MB. The rest of the install should run at Maximum speed too.
- While the install runs at Maximum speed, the status bar has the floppy
  icon and "M" in place of "Max".

## SC-009: machines and links without a Sider (T061)

Checked 2026-12-09. `IdleDevicePerformanceTests` and the CassoLink unit
tests succeed. `TwoTracks_CaptureToAWozOfTheSameTracks` gets 15 progress
reports, not the 6 it asserts, and fails the same way on
master at `531c88be7`, so it isn't from this work. The `OnDemand_` tests
fail without their hardware settings and aren't part of the suite's result.

## New Sider images (T098 to T101)

Checked 2026-12-09 in a Debug build.

| Check | Result |
|---|---|
| `DefaultImage_MatchesTheInstalledDrive`: a 20 MB and a 10 MB image built from the SiderWare disks equal `default.raw` and `default-10mb.raw` byte for byte, in about a second | pass |
| `default.raw` equals the owner's `SiderDesk.sider`, which the installer made in Casso with the default partitions | pass |
| Clipboard, command dispatcher and picker unit tests | pass |

Not checked: the Custom flow in a window (the keys typed and the switch
back from Maximum speed), and a drive 2 install by the real installer,
whose boot area may differ from what Default writes.

## The link checks on Casso's emulated card

The checks run on MAME's Sider, repeated on Casso's, in
`CassoLinkSiderTests` (in `CassoLinkBlockEmulatorTests.cpp`), 2026-12-09.

| Check | Test | Result |
|---|---|---|
| The whole drive is listed after the slot's ProDOS drives, with its size | `TheWholeDrive_IsListedAfterTheSlotsDrives_WithItsSize` | pass |
| Blocks read, read with verify, and written change only those bytes | the block cases | pass |
| A blank drive's whole drive has no blocks, and no ProDOS drive is listed | `ABlankDrive_HasNoBlocks` | pass |
| The Sider report finds the known ROM, every partition and every alternate track, and the drive is the same afterward | `TheReport_ReadsTheCardAndEveryPartition` | pass |
| Files put through the session on volume 3 and `/HARD2` are on the drive, and `CATALOG` lists volume 3's after DOS boots from it | `FilesPutThroughTheSession_AreOnTheMachinesDrive` | pass |
| A whole-drive pull equals the drive (878 s of emulated time), and a push of a changed drive equals it | `OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession` | pass |
| Volume 1 pulled equals that partition's bytes, and a pushed variant drive boots to the main menu | `OnDemand_APartitionIsPulled_AndAPushedDriveBoots` | pass |

A blank drive's slot 7 boot ends in a BRK. After the //e's BRK handler, the
motherboard ROM is switched in at `$C100` to `$CFFF`, so the link program,
started from there, didn't find a card in any slot. The block module now
switches the slots' firmware in (`$C006`) before it lists the drives. A ][,
][ plus, and //c ignore the write.
