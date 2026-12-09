# Handoff: one shared asset catalog with verified backup sources, and fallback downloads

> **Delete this file before merging this branch to master.** It is a session
> handoff, not documentation. Remove it in the last commit on the branch.

Casso downloads ROMs and stock disks from public archives (mainly mirrors.apple2.org.za, plus AppleWin's GitHub folder, asimov and GitHub). Most files have exactly one source, so if one host fails, that asset fails. A previous session found and verified a backup source for nearly every asset. Your job is to put those backups into the code so the downloader falls back to them.

Read `.github/copilot-instructions.md` and `CLAUDE.md` first. Work on this branch (`asset-backup-sources`); merge `origin/master` into it first, since it was cut on 2026-12-08. Decide whether this is big enough for a speckit spec (`/speckit-specify`); if you write one, set `$env:SPECIFY_FEATURE_DIRECTORY` first (see CLAUDE.md).

## Where the source data lives today (on master)
- `CassoEmuCore/AssetBootstrap.cpp`:
  - `s_kRomCatalog` (`RomSpec` rows). Most ROMs come from AppleWin's GitHub `resource/` folder. Rows with `altHost` and `altUrlPath` come from mirrors.apple2.org.za.
  - Separate `BootDiskSpec` constants: DOS 3.3, ProDOS Users Disk, ProDOS 2.4.3, Pascal, CP/AM, SoftCard CP/M, Apple III System Utilities.
  - `s_kIIgsFontDisks` and `s_kIIgsRom`.
- `scripts/FetchRoms.ps1` has its own URL list.
- `scripts/FetchStockDisks.ps1` is out of scope. Leave it alone.
- Branch `origin/claude/epic-galileo-nn7ry7` has `scripts/TestRemoteAssets.ps1`, a hand-copied third URL list that tests downloads. It doesn't parse as committed: it puts a space before `(` on .NET method calls, which PowerShell rejects. It has two more defects: no commit scope, and a Co-Authored-By trailer. Use it as a reference, or rework it into a test that reads the new table.
- Pinned hashes are uneven. Some rows check SHA-256, some only size. `specs/048-smartport-drives/research.md` records some pins.

## Goal
1. **One table.** Each row is an asset: name, kind (ROM or disk), local path, size, description, pinned SHA-256, and an ordered list of sources. The first source is the primary; the rest are backups. A source may need a transform: extract a zip entry, or decode a WOZ to a sector image.
2. **Fallback.** The downloader tries sources in order and keeps a file only if its hash matches.
3. **One list.** The scripts read the same table instead of keeping their own copies. One way is a JSON resource that both the C++ and the scripts load.
4. **A test that checks every source of every row,** so a dead source gets noticed. Network tests may need to be opt-in. Check how the suite handles network access.
5. **Download dialog wording.** It hard-codes labels such as "Asimov archive" and "apple2.org.za". Labels should follow whichever source actually served the file.

## Verified backups
All are byte-identical to the current source unless noted. Hashes are of the file Casso stores.

**ROMs from mirrors.apple2.org.za** (current path is in each `RomSpec`). The Downloads base below is `https://downloads.reactivemicro.com/Apple%20II%20Items/ROM_and_JEDEC/`.
- **SSC (341-0065-A):** `https://www.apple.asimov.net/emulators/rom_images/Apple%20II%20Super%20Serial%20Card%20ROM%20-%20341-0065-A.bin`
- **Liron:** `https://www.apple.asimov.net/emulators/rom_images/Apple%203.5%20Floppy%20Disk%20Drive%20Interface%20Card%20ROM.bin`
- **UniDisk35:** `https://www.apple.asimov.net/emulators/rom_images/UniDisk%203.5%20ROM%20A2M2053-V1.0.bin`
- **341-0299-B (ProFile 10MB):** `https://www.apple.asimov.net/emulators/rom_images/Apple%20II%20Interface%20341-0299-B%20ROM%202716.bin`
- **341-0271-A (ProFile 5MB), SHA-256 6cfb995f…97ae3:** `https://raw.githubusercontent.com/ivanizag/izapple2/master/resources/Apple%20II%20Interface%20341-0271-A%20ROM%202716%20for%205MB%20Profile.bin`
- **Apple2e_Video (342-0133-A):** Downloads base + `IIe/Video%20ROM/Apple%20IIe%20Video%20-%20Unenhanced%20-%20342-0133-A%20-%202732.bin`
- **Apple2c (ROM 4):** Downloads base + `IIc/Apple%20IIc%20MON%20$04%20-%20341-0445-B%20-%2027256.bin`
- **Apple2cPlus (ROM 05):** Downloads base + `IIc+/Apple%20IIc+%20MON%20$05%20-%20341-0625-A%20-%2027256.bin`
- **341-0437-A (SCSI):** Downloads base + `Apple_II_SCSI_Card/Apple%20II%20SCSI%20Card%20-%20341-0437-A%20-%20Rev.%20C%20ROM%20-%2027128%20ROM.bin`
- **341-0438-A (3.5 controller):** Downloads base + `Apple_3.5_Floppy_Controller/Apple%203.5%20Floppy%20Controller%20-%20341-0438-A%20-%2027C256.bin`
- **Apple2cPlus_Video:** `https://raw.githubusercontent.com/AppleWin/AppleWin/master/resource/Apple2e_Enhanced_Video.rom`
- **IIgs ROM 01 (`xgs.rom`, SHA-1 e4fc7560b69d062cb2da5b1ffbe11cd1ca03cc37):** `https://www.apple.asimov.net/emulators/rom_images/xgs.rom` and `https://raw.githubusercontent.com/Abdess/retrobios/main/bios/Apple/Apple%20IIGS/ROM`

**ROMs from AppleWin's `resource/` folder.** The backup for all eight is linapple, at `https://raw.githubusercontent.com/linappleii/linapple/master/res/roms/<same name>`. A second backup is in izapple2 `resources/`:
- **Apple2.rom:** linapple only.
- **Apple2_Video.rom:** izapple2 `Apple2rev7CharGen.rom`.
- **Apple2_Plus.rom, Apple2e.rom, Apple2e_Enhanced.rom:** izapple2, same names.
- **Apple2e_Enhanced_Video.rom:** izapple2 `Apple IIe Video Enhanced.bin`.
- **DISK2.rom:** izapple2 `Apple Disk II 16 Sector Interface Card ROM P5 - 341-0027.bin`.
- **DISK2-13sector.rom:** izapple2 `Apple Disk II 13 Sector Interface Card ROM P5 - 341-0009.bin`.

The `Abdess/retrobios` repo also holds most of them.

**Disks**
- **DOS 3.3 and ProDOS Users Disk:** The primary is asimov. The backup is the mirror at the same path under `https://mirrors.apple2.org.za/ftp.apple.asimov.net`. SHA-1 matches.
- **ProDOS 2.4.3, SHA-256 398D333C…F0FA:** The backup is `https://www.callapple.org/wp-content/uploads/2023/12/ProDOS_2_4_3.po_.zip`. Zip entry `ProDOS_2_4_3.po`; skip the `__MACOSX` entry. `releases.prodos8.com` fails with a TLS certificate name mismatch, so don't use it.
- **CP/AM 5.1 and CP/M 2.23:** Asimov, at the mirror's path minus the `/ftp.apple.asimov.net` prefix. These were only checked by size, so pin a SHA-256 when you add them.
- **Apple III System Utilities:** `https://www.apple.asimov.net/images/apple3/system/Apple3SystemUtils.dsk`, hash matches.
- **Apple Pascal 1.3 APPLE1:** No byte-identical backup exists. The backup is `https://archive.org/download/wozaday_Apple_Pascal_v13/Apple%20Pascal%20v1.3%20(woz-a-day%20collection).zip`, entry `Apple Pascal v1.3 - APPLE1 (boot).woz`.
  - **Decoding:** Decode the WOZ to a 143,360-byte DOS-order image, the same as `CassoCli disk sectorread <woz> --logical --track 0 --sector 0 --count 560`. The result has SHA-1 CCDAA45154A02B7D9C9797014370A8917EFAF286.
  - **Difference from the mirror's copy:** Only 2 bytes differ, at T0 S11 offsets 20–21. Those bytes are the disk date: 7-Nov-84 in the backup, 10-Apr-90 in the mirror's copy.
  - **Boot test:** Both boot to Pascal 1.3 in Casso.
  - **Hash pinning:** This fallback needs its own pinned hash, or a pin rule that accepts either image.
  - **Mislabeled item:** The archive.org item "212 Apple II Pascal 1.3 Apple 1" is actually APPLE0. Don't use it.

## Decided: no backup
- **IIgs System 6.0.3 SystemTools1 and Fonts:** These come only from asimov, and that is accepted. The 55 font files are byte-identical in the 6.0.2 disk set, which is on asimov, callapple and archive.org. The user chose to stay on 6.0.3 with a single source, so don't switch or add 6.0.2.
- **Shipping fonts or ROMs in the repo:** Don't. The repository redistributes nothing it doesn't own (see CLAUDE.md on the character ROM).

## Constraints
- Use PowerShell for every terminal command, never Bash.
- **Commits:**
  - Imperative subject with a mandatory scope, such as `feat(assets): …`.
  - No Claude co-author trailer.
  - Push after commits on a feature branch.
- Run `scripts/CheckStyle.ps1 -Mode Tree` before any merge.
- **Code:**
  - `E_INVALIDARG` is for coding errors only.
  - No standard-library `<>` includes in `.cpp` files.
  - Helpers are class statics.
  - No spec or task references in comments.
  - Use American spelling.
- **Testing:**
  - Build through `Casso.sln` with `scripts/Build.ps1`.
  - Run the full suite with `scripts/RunTests.ps1`.
  - Check the binary's timestamp before trusting a test run.
  - Launch Casso at the end, and kill only the PID you started. The user runs other Casso instances.
- **Before merging to master:** delete this file (`docs/asset-backups-handoff.md`).
