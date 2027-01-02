# Validation: Apple /// frames against MAME

Run on 2026-12-26 with `scripts\CompareMameFrame.ps1`, 256K: the disks
`-MakeDisks` makes at 90 emulated seconds from power-on, the Confidence Test at
60, and the System Demo at the seconds listed. MAME runs its `apple3` machine
with the same ROM.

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
| hires280-2 | 280 by 192 black and white, page 2 | 14474 | 0 |
| color280-2 | 280 by 192, 16 colors, page 2 | 14754 | 0 |
| hires560-2 | 560 by 192 black and white, page 2 | 10967 | 0 |
| color140-2 | 140 by 192, 16 colors, page 2 | 18796 | 0 |
| apple3-system-demo (WOZ) | the pie chart at 45 s | 5838 | 0 |
| apple3-system-demo (WOZ) | the bar chart at 60 s | 107520 | 0 |
| apple3-system-demo (WOZ) | 91 s | 69864 | 0 |
| apple3-confidence-test | the disk's first screen | 4092 | 0 (1) |

The System Demo's bar chart found a bug: page 2 of the 280 by 192 color mode was
read from page 1's two buffers, swapped, and is at `$6000` and `$8000`. The redraw
check also missed page 2 of the 280 by 192 black and white mode, at `$4000`.

At 30 seconds the demo differs in the dots of the version number, which Casso
has drawn and MAME hasn't yet. The two run the demo within a second of each
other.

`MameSnapshot.ps1` could take its picture 40 seconds late: Lua freed the frame
callback, and MAME saved a picture on exit. Earlier runs compared pictures that
don't move, so their results stand.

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
3. The System Demo's DSK file doesn't start. SOS stops with
   `SYSTEM FAILURE = $06` in Casso with 128K and 256K and in MAME. The disk is
   copy protected: [an analysis of the image](https://robjapple.blogspot.com/2019/)
   found that SOS checks the disk's volume numbers and track alignment, which a
   DSK file doesn't have. The WOZ of the same disk starts in both.

## Not compared

- Smooth scroll, a downloaded character set, flashing text, and page 2. Unit
  tests in `Apple3VideoTests` and `Apple3GraphicsModeTests` check them.
- The Apple II emulation modes, which Casso draws with the ][ plus's code.
- Interlaced text. MAME has no Apple /// Plus.
