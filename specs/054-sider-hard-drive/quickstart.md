# Quickstart: validating the Sider work

Prerequisites: `scripts/FetchRoms.ps1` run in this worktree (it fetches the
Sider ROM once this work adds it), a Debug build through `scripts/Build.ps1`,
and MAME 0.289 for the interchange checks. A developer build stores its data
in `CassoData\` at the repo root.

Reference images (not committed): the default and variant drives from
`docs/file-formats/sider-layout.md`, "How this was found". The scenario
tests find them under the test fixtures folder and fail without them.

## 0. Sider report (story 7)

1. Start `scripts/EmuTargets/Mame.ps1 -Target IIeSider -HardImage <default image>`
   and link Casso Explorer to its socket.
2. Run "Sider report".
3. `SiderReport.txt` lists slot 7's card, the ROM's checksum, 612 cylinders
   and 4 heads, and every partition as found.
4. Stop MAME with `-ExtractHard` and compare the extracted image with the
   default image: identical.
5. Follow `docs/sider-hardware-test.md` from its first step, as the tester
   would.

Automated: `SiderReportTests`, and with `CASSO_SIDER_EMULATOR=mame`, the
report cases in `CassoLinkMameSiderTests`.

## 1. Casso Explorer on an image (stories 1 and 6)

1. Open the default reference image in Casso Explorer.
2. The tree has the drive with 17 small and 6 large DOS 3.3 volumes, CP/M A to
   D, `/HARD1` and `/HARD2` at 4,880 blocks, and four Pascal units.
3. Open DOS 3.3 volume 1: the Sider menu and utilities are listed.
4. Copy a file to a large DOS volume, a CP/M volume, `/HARD1` and a Pascal
   unit. Boot the image in MAME (`-sl7 sider1 -hard <chd>`) and list each
   from the Apple side.
5. Extract a small DOS volume to a `.dsk` and open it. Write a 140K DOS 3.3
   floppy image to a small volume and catalog it.
6. Open the variant image: no large volumes, CP/M D with 4K blocks,
   96-block ProDOS volumes.

Automated: `SiderLayoutTests`, `CpmGeometryTests`, and the Sider cases in
`PartitionTests`.

## 2. Install and run in Casso (story 2)

1. On the Machine tab of an enhanced //e, add the Sider card to slot 7 with
   a 20 MB drive and create a blank image.
2. Put the unmodified SiderWare installation disk in drive 1 and boot it
   from slot 6 (`C600G` from the monitor, since slot 7 boots first).
3. Accept the default partitions and install. Swap in the DOS 3.3 support
   disk at the prompt. "TESTING ROM", "TESTING HOST ADAPTER" and
   "TESTING CONTROLLER" finish with no error, and the install completes.
4. Restart with no floppy: the Sider menu appears.
5. Start DOS 3.3 and run `CATALOG,S7,D1,V3`. Boot ProDOS and check `/HARD1`
   and `/HARD2` are online. Put the Apple Pascal 1.3 boot disk in drive 1,
   choose Pascal on the Sider menu, boot unit 4, and check that the Filer's
   volume list has `HARD1:` to `HARD4:` as units 9 to 12. Casso has no Z80
   card, so CP/M can't be started; check the CP/M volumes in Casso Explorer
   instead.
6. Close Casso. Convert the image to a CHD with `chdman createhd -i` at
   612, 4, 32 and 256, and boot it in MAME. Boot the MAME reference image
   in Casso.
7. Repeat steps 1 to 4 with the 10 MB drive.

Automated: `SiderInstallTests` (time-limited), `XebecS1410Tests`,
`SiderCardTests`.

## 3. Desk (story 3)

1. With the Sider attached, open the desk view. Compare the model with the
   reference photographs listed by the model task.
2. Run a `CATALOG` and watch the light and listen for seeks.
3. Right-click the drive on the desk and on the drive bar and check each
   menu entry.

Automated: `DeskModelAssetTests`, `DeskDrivePlanTests`.

## 4. Link (stories 4 and 5)

No real Sider is available, so the targets are Casso's emulated drive and
MAME's. The steps below use Casso's. For MAME's, start
`scripts/EmuTargets/Mame.ps1 -Target IIeSider -HardImage <image>` and link
to its socket; steps 2 to 6 are the same, with `-ExtractHard` for the
comparisons.

1. Run the installed machine from step 2 with the link program.
2. Link Casso Explorer to it. The tree has the two floppy drives and one
   Sider entry with every partition, and no separate slot 7 drives.
3. Copy a file to a DOS 3.3 volume and to `/HARD2`; read files from a CP/M
   volume and a Pascal unit. Check each from the Apple side after leaving
   the link program.
4. Pull the whole drive. Compare the file with the machine's image:
   identical. Interrupt a pull and resume it.
5. Pull DOS volume 2 as a `.dsk`; push a different 140K image to it after
   the confirmation; catalog it on the Apple.
6. Push a whole-drive image: read the confirmation text, confirm, then pull
   and compare.
7. Link to a machine with an HD20SC in slot 7 instead: its ProDOS volume is
   listed as today.

Automated: the Sider cases in `CassoLinkBlockEmulatorTests`, the
`FakeApple` unit tests, and with `CASSO_SIDER_EMULATOR=mame`,
`CassoLinkMameSiderTests` and `SiderMameTests`.

## Checks before merge

`scripts/CheckStyle.ps1 -Mode Tree`, the full unit tests, the scenario
tests with a time limit, and Check-Prose on the changelog and README
entries.
