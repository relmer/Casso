# Validation: Sider hard drive

## SC-005: whole-drive pull time

Measured 2026-12-06 by `CassoLinkSiderTests::OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession`
in `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`. The drive is
`ScenarioTests/Fixtures/Sider/default.raw`, a freshly installed 20 MB drive
(39,168 blocks), on Casso's emulated Sider card in an enhanced //e. The link
is a Super Serial Card in slot 2 at 115,200 baud. Time is the emulated CPU's
cycles divided by its clock.

| Measure                     | Result          | SC-005 target |
|-----------------------------|-----------------|---------------|
| Pull of the whole drive     | 1,630 s (27 min) | under 15 min |
| Image equals the drive      | yes             | yes           |

SC-005's time is **not met**. The byte-identical part is met. The pull takes
about 42 ms of emulated time a block, close to the line's rate for 512 bytes
uncompressed, so runs of identical bytes on the blank parts of the drive
don't shorten the pull.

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