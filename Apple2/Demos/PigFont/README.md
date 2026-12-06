# Using Pigfont.rom in Casso

Pigfont.rom is a replacement Apple II character generator (2 KB). Casso
accepts 2 KB and 4 KB character ROMs, and `--videorom` runs any machine with
one in place of the ROM its configuration specifies. No files are replaced.

## Steps

1. Get the ROM. It is not included here. The ReactiveMicro ROM archive has
   it as `Apple II+ - Pig Font Character Generator - 2716.bin`, under
   Apple II Items > ROM_and_JEDEC > II_&_II+. Any 2 KB copy works. Put it
   somewhere permanent, for example `C:\Roms\Pigfont.rom`.
2. Start Casso from a terminal:

       Casso.exe --videorom C:\Roms\Pigfont.rom

   A shortcut works too: add the same text after the path in its Target box.
   `--machine` picks the machine, such as `--machine Apple2e`, and `--disk1`
   picks the disk for drive 1.
3. To see every character, put one of the test disks in drive 1:

       Casso.exe --videorom C:\Roms\Pigfont.rom --disk1 CharSetAsm.dsk

   Both disks draw all 256 screen codes, with pictures at 251 through 255.

## The test disks

| Disk | Program | Notes |
|---|---|---|
| `CharSetAsm.dsk` | `CharSetAsm.a65` | 6502 assembly. Boots directly with no DOS, and the screen appears right away. |
| `CharSet.dsk` | `CharSet.bas` | Applesoft BASIC on a DOS 3.3 disk. Press any key to exit the program. Not included, because it contains Apple's DOS 3.3. Build it with the script. |

`BuildPigFontDemo.ps1` rebuilds them with `CassoCli`. It finds `CassoCli.exe`
in the repository's `x64\Release` or `x64\Debug` folder, or takes
`-CassoCli <path>`. It builds `CharSet.dsk` only when a DOS 3.3 master image is
available, from `-DosMaster <image>` or `Disks\Apple\dos33-master.dsk`.

The script runs these commands, from this folder:

    CassoCli as65 CharSetAsm.a65 -oCharSetAsm.bin
    CassoCli disk create CharSetAsm.dsk --boot CharSetAsm.bin --load $0900 --exec $0900

    CassoCli disk create CharSet.dsk --bootable <DOS 3.3 master image>
    CassoCli disk put CharSet.dsk CharSet.bas --as HELLO --basic

## Notes

- Quote a path that contains spaces: `--videorom "C:\My Roms\Pigfont.rom"`.
- A file that is missing or is not 2 KB or 4 KB stops the launch with a
  message.
- The ROM applies to every machine chosen during that run. Start Casso
  without `--videorom` to use the normal fonts.
- A 2 KB ROM replaces the whole character generator. There is no MouseText
  and no alternate character set.
- The ROM is the Pig Font character generator, a replacement 2716 EPROM for
  the Apple ][+. `AppleWin-Pig.Bat` runs it in AppleWin with that emulator's
  `-videorom` switch.
