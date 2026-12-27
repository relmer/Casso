# Validation: Apple /// frames against MAME

Run on 2026-12-26 with `scripts\CompareMameFrame.ps1 -MakeDisks` and the SOS
demo and Confidence Test disks, 60 emulated seconds from power-on, 256K. MAME
runs its `apple3` machine with the same ROM.

The script boots each disk headless in both emulators and compares the two
560 by 192 frames dot by dot by color number. `-MakeDisks` makes a Business
BASIC disk for each mode. Its startup program draws in the mode through the
console or graphics driver and then loops, so the picture doesn't move.

| Disk | Mode | Dots drawn | Dots that differ |
|---|---|---|---|
| text40 | 40-column text, normal and inverse | 10640 | 0 |
| text40color | 40-column color text, all 16 colors | 22416 | 0 |
| text80 | 80-column text, normal and inverse | 5320 | 0 (1) |
| hires280 | 280 by 192 black and white | 14474 | 0 |
| color280 | 280 by 192, 16 colors | 14754 | 0 |
| hires560 | 560 by 192 black and white | 10967 | 0 |
| color140 | 140 by 192, 16 colors | 18796 | 0 |
| sos-demo | `SYSTEM FAILURE = $06` (3) | 1848 | 0 |
| apple3-confidence-test | the disk's first screen | 4092 | 0 (1) |

No code changed as a result.

## Differences that aren't in the dots

1. MAME draws 80-column text in green. *Standard Device Drivers* lists the mode
   as 80 by 24 black-and-white, so Casso's white is right, and the script
   compares the green as white. The green of an Apple Monitor /// is a setting
   of the monitor in Casso.
2. MAME has one palette for the 280 by 192 color mode and another for color
   text and the 140 by 192 mode, and the two grays are the other way around in
   the second. In Casso, gray 1 (color 5) is the darker in every mode. The
   manuals list the grays by number only. The monochrome output's
   resistors make 5 darker than 10. The script accepts either palette for a
   whole frame. The second palette was read from the color text disk, whose
   program sets each line's colors by number.
3. The System Demo image doesn't start. SOS stops with `SYSTEM FAILURE = $06`
   in Casso with 128K and 256K and in MAME. The likely cause is copy
   protection: [an analysis of this image](https://robjapple.blogspot.com/2019/)
   found that SOS checks the disk's volume numbers and track alignment, which a
   DSK file doesn't have. A WOZ or flux image has them. An
   earlier version of this table called the picture the disk's first screen.

## Not compared

- Smooth scroll, a downloaded character set, flashing text, and page 2. Unit
  tests in `Apple3VideoTests` and `Apple3GraphicsModeTests` check them.
- The Apple II emulation modes, which Casso draws with the ][ plus's code.
- Interlaced text. MAME has no Apple /// Plus.
