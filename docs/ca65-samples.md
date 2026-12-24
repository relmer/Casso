# Sample disks from ca65 projects

`scripts/BuildCa65Samples.ps1` builds programs from five public ca65 projects
with `CassoCli ca65` and `CassoCli ld65`, and puts each one on a disk image that
starts it.

```powershell
scripts\BuildCa65Samples.ps1 -Clone
```

The disks go to `Disks\ca65 samples` in Casso's data folder, which is `CassoData`
in the repo root for a build from this tree. The script adds that folder to the
ones in the disk picker and Casso Explorer.

## Before you run it

- Build Casso with `scripts\Build.ps1`.
- Install Git, for `-Clone`.
- Have a DOS 3.3 and a ProDOS disk for the script to copy the system from. Pick
  each one in Casso's disk picker to download it, or run
  `scripts\FetchStockDisks.ps1`.

## Options

| Option | Effect |
|---|---|
| `-List` | List the programs. |
| `-Sample Plasma, DeskTop` | Build only these. Wildcards work. |
| `-Clone` | Clone the projects that are missing from the source folder. |
| `-SourceRoot C:\repos` | Use the clones in this folder, each in `<owner>\<repository>`. The script only reads them. |
| `-DataFolder $env:LOCALAPPDATA\Casso` | Put the disks in an installed Casso's data folder. |
| `-DiskFolder D:\disks` | Put the disks in this folder. |
| `-Cc65Root C:\cc65` | Build each program with cc65's tools too, and compare the two. |

## The programs

Run them on an Apple //e Enhanced unless the table lists another machine.

| Name | Disk | What it is |
|---|---|---|
| `Mode7` | `MODE7_DEMO.dsk` | A lo-res demo: a bouncing ball, a flight over an island, and a starfield |
| `TomBombem` | `TB_6502.dsk` | A lo-res shooter. Space starts and fires, J and K steer, H is help |
| `StillAlive` | `STILL_ALIVE.dsk` | The song from Portal, in 80 columns with speaker music |
| `RasterBars` | `RASTER.dsk` | Raster bars and scrolling text from KansasFest 2018. Restart it if the picture or sound is garbled |
| `Flying` | `TFV_FLYING.dsk` | The flying part of a role-playing game. Z speeds up, X slows down, A and D turn, W and S climb and dive, H is help |
| `FlyingDouble` | `DLOWRES_MODE7.dsk` | The same flight in double lo-res |
| `LoveDuck` | `LOVE_DUCK.dsk` | A 488-byte intro with a spinning logo |
| `Plasma` | `PLASMA.dsk` | Color-cycling D'ni numbers from Riven |
| `AnotherMist` | `ANOTHERMIST.dsk` | An ending scene. The screen is blank for 30 seconds while it loads |
| `Fire` | `FIRE.dsk` | Lo-res flames |
| `Tree` | `TREE.dsk` | A spinning Christmas tree |
| `DoubleModes` | `DOUBLE.dsk` | A test that goes through eight video modes, three lines each, down the screen |
| `Portal` | `DONT2.dsk` | One hi-res picture, with no motion |
| `ADT` | `ADT.dsk` | Apple Disk Transfer 2.41. A transfer needs a computer on the serial port |
| `FlightSim` | `Flight Simulator II.po` | A hard disk image, so start it with `Casso.exe --launch`. Press A or B for the display, then A for the demo or B to fly |
| `DeskTop` | `Apple II DeskTop 800K.2mg` | Apple II DeskTop with all of its accessories, for an Apple //c Plus |
| | `Apple II DeskTop 140K.po` | DeskTop alone, for an Apple //c |
| `ApplesoftI` | `Applesoft I.dsk` | Microsoft's 1977 BASIC for the Apple II, for an Apple ][+. Press Return at `MEMORY SIZE?` |

## What the script changes

- **DOS 3.3 programs** start from a `HELLO` program that the script writes, not
  the project's.
- **DeskTop** has some 65816 code for the Apple IIGS, which `CassoCli ca65` does
  not assemble. The script writes those instructions as `.byte` data in a copy of
  the source. With `-Cc65Root`, it compares the result with the original source
  built by cc65.
- **DeskTop** includes `apple2.inc` and `opcodes.inc` from cc65. `-Clone` gets
  cc65's source for them unless `CC65_HOME` or `-Cc65Root` is set.
- **Flight Simulator II** uses the scenery, the ProDOS files, and the packed
  program on the project's disk image. The script replaces the packed bytes
  with the ones Casso built, so it does not need the project's packer.
- **Applesoft I** starts from a small loader that the script writes.

## Licenses

Don't share the disks or add them to the repository.

| Project | License |
|---|---|
| [deater/dos33fsprogs](https://github.com/deater/dos33fsprogs) | GPL 2.0. Some programs use music, lyrics, or pictures from commercial games |
| [ADTPro/adtpro](https://github.com/ADTPro/adtpro) | GPL 2.0 |
| [mist64/msbasic](https://github.com/mist64/msbasic) | BSD 2-clause for the project's work. The BASIC is Microsoft's |
| [a2stuff/a2d](https://github.com/a2stuff/a2d) | None |
| [a2stuff/fs2](https://github.com/a2stuff/fs2) | None. The game is subLOGIC's |

The disks also contain Apple's DOS 3.3 or ProDOS.
