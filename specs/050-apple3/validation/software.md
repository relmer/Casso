# Validation: Apple /// software

Run on 2026-12-31 with no window, from copies of the disk images in memory, on
the Apple /// and Apple /// Plus with 128K or 256K. A script typed the keys,
changed the disks, and compared the screens. The images are not in the
repository.

| Disk | What was run | Result |
|---|---|---|
| Apple /// Dealer Diagnostics (077-0013-A) | VIDEO, SOUND, RAM 5V, RAM 12V, ROM, KEYBOARD, MAKE TEST DISKS, DISK | All pass |
| Apple /// Plus Diagnostics | RAM, ROM, SOUND, VIDEO, KEYBOARD, MAKE TEST DISKS, DISK | All pass (1) |
| Apple /// Plus Diagnostics | CALENDAR/CLOCK | Every part passes but the comparator interrupt (2) |
| Confidence Program 1.1 | Disk Switch Detection Test on `.D1` and `.D2` | Pass |
| Atomic Defense | Title and a game | Runs |
| Sandman | Title and a game | Runs |
| /// E-Z Pieces | A new word processor file, with typing | Runs |
| Apple Writer /// | Typing, a save to `.D2`, New, and a load of the saved file | Runs |
| Apple /// Pascal 1.1 | A program typed in the editor, saved, compiled, and executed | Runs |
| Draw On /// | The program disk, its menu, and its color table | Runs |
| Advanced VisiCalc /// | Startup | The image is damaged (3) |

1. The KEYBOARD test calls a routine that only the RAM, ROM, SOUND, and VIDEO
   tests set up, so one of those has to run first. This is a fault on the disk.
2. The program sets the comparator interrupt up twice and counts the clock
   chip's interrupts. It needs eight, and there are nine when both comparator
   interrupts occur. Its screen has "CLOCK CHIP TEST (REV-W CHIPS)". A chip
   passes only when it misses one of the two. That is not in the MM58167 data
   sheet, so the emulation has both.
3. The SOS boot loader stops with I/O ERROR. Nearly every track has a sector
   with extra bits in the middle of its data. A separate decoder, written for
   this check, finds the same bad sectors.

## Faults found and fixed

- The MM58167's counters followed the host's clock and not the machine's, and
  its interrupts occurred only after an access.
- The keyboard's repeat delay, the latch for the Apple 2 key, a capital letter
  typed with Alpha Lock on, and the Apple /// Plus's Delete key.
- A `.dsk` file in ProDOS order was read in DOS order.
- The E VIA's blanking input, its timer 2 counting blanking pulses, and
  display changes during a frame. Atomic Defense and the messages SOS displays
  over a program use them.
- The disk switch in each drive, and the write protect sensor that a disk going
  in or out covers.
- Tracks made from a sector image were 1.1 percent shorter than one turn of the
  disk, so the dealer diagnostics measured a motor that was too fast.
