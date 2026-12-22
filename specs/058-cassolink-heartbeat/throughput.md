# CassoLink Throughput

The figures for SC-003, measured by `scripts/LinkThroughput.ps1` with the
scenarios of `ScenarioTests/CassoLinkThroughputTests.cpp`. The "before" column
is from the code ahead of any change to the protocol or the Apple program.

Each cell has KB/s to the Apple, KB/s from the Apple, the line's busy share,
and the operation's time. At Maximum speed, it also has the machine's speed as
a multiple of 1 MHz. The bytes counted are those on the line, both the data
and the protocol's bytes.

<!-- throughput:begin -->
| Machine | Transport | Speed | Operation | Before | After |
|---|---|---|---|---|---|
| Casso //e | Serial, 115,200 baud | Normal | Write 5.25 disk | 2.32 to, 0.11 from, 22% busy, 63 s |  |
| Casso //e | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.03 to, 5.22 from, 47% busy, 28.2 s |  |
| Casso //e | Serial, 115,200 baud | Normal | Write 800K blocks | 2.91 to, 0.07 from, 26% busy, 282.1 s |  |
| Casso //e | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.59 from, 32% busy, 222.2 s |  |
| Casso //e | Serial, 115,200 baud | Maximum | Write 5.25 disk | 116.74 to, 5.56 from, 1087% busy, 1.2 s, x51 |  |
| Casso //e | Serial, 115,200 baud | Maximum | Read 5.25 disk | 0.36 to, 56.51 from, 506% busy, 2.6 s, x11 |  |
| Casso //e | Serial, 115,200 baud | Maximum | Write 800K blocks | 46.27 to, 1.07 from, 421% busy, 17.7 s, x16 |  |
| Casso //e | Serial, 115,200 baud | Maximum | Read 800K blocks | 0.19 to, 23.75 from, 213% busy, 33.6 s, x7 |  |
| Casso //e | Uthernet II | Normal | Write 5.25 disk | 2.07 to, 0.10 from, 70.6 s |  |
| Casso //e | Uthernet II | Normal | Read 5.25 disk | 0.02 to, 3.69 from, 40 s |  |
| Casso //e | Uthernet II | Normal | Write 800K blocks | 2.28 to, 0.05 from, 359.2 s |  |
| Casso //e | Uthernet II | Normal | Read 800K blocks | 0.04 to, 5.21 from, 153.4 s |  |
| Casso //e | Uthernet II | Maximum | Write 5.25 disk | 103.78 to, 4.92 from, 1.4 s, x50 |  |
| Casso //e | Uthernet II | Maximum | Read 5.25 disk | 1.29 to, 200.91 from, 0.7 s, x56 |  |
| Casso //e | Uthernet II | Maximum | Write 800K blocks | 46.72 to, 1.09 from, 17.5 s, x20 |  |
| Casso //e | Uthernet II | Maximum | Read 800K blocks | 0.78 to, 94.83 from, 8.4 s, x18 |  |
| Casso //c | Serial, 115,200 baud | Normal | Write 5.25 disk | 2.33 to, 0.11 from, 22% busy, 62.6 s |  |
| Casso //c | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.03 to, 5.25 from, 47% busy, 28.1 s |  |
| Casso //c | Serial, 115,200 baud | Normal | Write 800K blocks | 2.88 to, 0.07 from, 26% busy, 284.5 s |  |
| Casso //c | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.58 from, 32% busy, 222.8 s |  |
| Casso //c | Serial, 115,200 baud | Maximum | Write 5.25 disk | 92.48 to, 4.40 from, 861% busy, 1.6 s, x39 |  |
| Casso //c | Serial, 115,200 baud | Maximum | Read 5.25 disk | 0.28 to, 44.49 from, 398% busy, 3.3 s, x19 |  |
| Casso //c | Serial, 115,200 baud | Maximum | Write 800K blocks | 54.20 to, 1.26 from, 493% busy, 15.1 s, x19 |  |
| Casso //c | Serial, 115,200 baud | Maximum | Read 800K blocks | 0.30 to, 32.88 from, 295% busy, 13.3 s, x25; failed (800704D5) |  |
| Casso //c Plus | Serial, 115,200 baud | Normal | Write 5.25 disk | 2.35 to, 0.11 from, 22% busy, 62 s |  |
| Casso //c Plus | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.03 to, 5.24 from, 47% busy, 28.1 s |  |
| Casso //c Plus | Serial, 115,200 baud | Normal | Write 800K blocks | 2.77 to, 0.06 from, 25% busy, 295.9 s |  |
| Casso //c Plus | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.49 from, 31% busy, 228.6 s |  |
| MAME IIgs | Serial, 115,200 baud | Normal | Write 5.25 disk | not measured: MAME fails the read-back check |  |
| MAME IIgs | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.02 to, 3.31 from, 30% busy, 44.5 s |  |
| MAME IIgs | Serial, 115,200 baud | Normal | Write 800K blocks | 3.28 to, 0.08 from, 30% busy, 249.7 s |  |
| MAME IIgs | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.76 from, 34% busy, 212.4 s |  |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Write 5.25 disk | not measured: MAME fails the read-back check |  |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Read 5.25 disk | 0.10 to, 15.00 from, 134% busy, 9.8 s |  |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Write 800K blocks | 16.53 to, 0.38 from, 150% busy, 49.6 s |  |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Read 800K blocks | 0.10 to, 12.35 from, 111% busy, 64.7 s |  |
| Real //c | Serial, 115,200 baud | Normal | All | not yet measured |  |
<!-- throughput:end -->

- The disks' bytes are pseudo-random, so neither the protocol's runs nor blank
  sectors shorten a transfer. An 800K transfer is through a UniDisk 3.5 on the
  //e and the //c, the internal drive on the //c Plus, and a 3.5-inch drive on
  the IIgs.
- Casso's machines run on a separate thread over loopback TCP. At Normal
  speed they run a frame at a time at 60 frames a second, as Casso does. The
  program is loaded at Normal speed in each run.
- Line busy is the time the line needs for the bytes at 115,200 baud over the
  elapsed time. It is over 100% where an emulated Apple runs faster than real
  time. An Uthernet II has no baud rate, so it has no line-busy share.
- The figures for Maximum speed and for the unthrottled MAME depend on the PC's
  other work: the machine's speed varied from 7 to 56 times 1 MHz between
  operations, with other builds and tests running on the PC. Compare them by the
  time and the multiple together. Casso's machines ran at 1.0 times real time
  for the Normal figures. MAME's speed isn't measured.
- MAME's IIgs runs with `scripts/EmuTargets/IIgsModem115200.lua`, which works
  around a defect in MAME 0.289's serial port at 115,200 baud.
- An Uthernet II in a IIgs, and MAME's //e, //c, and //c Plus, aren't measured.
- The real //c is measured with the owner at the machine.

## Fast-guest matrix before the change

`CassoLinkFastGuestTests` on the code of the "before" column, three runs of each
cell on a Casso //e and on a Casso //c at Maximum speed: a catalog, a file read,
a file written, read back, and deleted, and a whole disk read. "Reply" is the
PC's pause before each write that follows a read, "split" the pause between the
halves of each write, and "gap" the pause between operations, all in
milliseconds.

| Reply | Split | Gap | //e | //c |
|---|---|---|---|---|
| 0 | 0 | 150 | passes | passes |
| 0 | 0 | 1000 | passes | passes |
| 0 | 20 | 150 | fails 3 of 3 | fails 3 of 3 |
| 0 | 20 | 1000 | fails 3 of 3 | fails 3 of 3 |
| 100 | 0 | 150 | fails 3 of 3 | fails 2 of 3 |
| 100 | 0 | 1000 | fails 3 of 3 | fails 3 of 3 |
| 100 | 20 | 150 | fails 3 of 3 | fails 3 of 3 |
| 100 | 20 | 1000 | fails 3 of 3 | fails 3 of 3 |
| 200 | 0 | 150 | fails 3 of 3 | fails 3 of 3 |
| 200 | 0 | 1000 | fails 3 of 3 | fails 3 of 3 |
| 200 | 20 | 150 | fails 3 of 3 | fails 3 of 3 |
| 200 | 20 | 1000 | fails 3 of 3 | fails 3 of 3 |
| 1000 | 0 | 150 | fails 3 of 3 | fails 3 of 3 |
| 1000 | 0 | 1000 | fails 3 of 3 | fails 3 of 3 |
| 1000 | 20 | 150 | fails 3 of 3 | fails 3 of 3 |
| 1000 | 20 | 1000 | fails 3 of 3 | fails 3 of 3 |

The failures:

- **Split writes**: with a 20 ms split, every operation fails with 800704D5,
  "the Apple did not take the request", after the PC's resends.
- **Late replies**: with a reply 100 ms late or more and no split, the file
  write fails in most runs, with 800704D5 or with 8007000D for a damaged reply.
  The read back and the delete then fail with 80070002, as the file isn't there.
  Some catalogs and whole-disk reads fail with 800704D5.
- **Unreadable sectors**: some whole-disk reads end with 80070017 and list from
  2 to 226 good sectors as unreadable, most often with a reply 1,000 ms late.

With no reply or split pause, both machines pass every run. In the throughput table, the 800K read on a //c at Maximum speed failed with
800704D5 in its one run, with no pause added.

## Fast-guest matrix after the change

The same runs with stream rules 129. No operation fails, and no whole-disk read
lists a sector as unreadable.

| Reply | Split | Gap | //e | //c |
|---|---|---|---|---|
| 0 | 0 | 150 | passes 3 of 3 | passes 3 of 3 |
| 0 | 0 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 0 | 20 | 150 | passes 3 of 3 | passes 3 of 3 |
| 0 | 20 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 100 | 0 | 150 | passes 3 of 3 | passes 3 of 3 |
| 100 | 0 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 100 | 20 | 150 | passes 3 of 3 | passes 3 of 3 |
| 100 | 20 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 200 | 0 | 150 | passes 3 of 3 | passes 3 of 3 |
| 200 | 0 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 200 | 20 | 150 | passes 3 of 3 | passes 3 of 3 |
| 200 | 20 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 1000 | 0 | 150 | passes 3 of 3 | passes 3 of 3 |
| 1000 | 0 | 1000 | passes 3 of 3 | passes 3 of 3 |
| 1000 | 20 | 150 | passes 3 of 3 | passes 3 of 3 |
| 1000 | 20 | 1000 | passes 3 of 3 | passes 3 of 3 |

- With a reply 1,000 ms late, a run takes about 145 s on average. Nearly all of
  it is the pauses the test adds.
- The first runs found one failure, a file write on both machines with a reply
  100 ms late: the drive's motor was off when the write began. The table is from
  the code with the fix, and every cell was run again.
- After the table, two more changes were made: the PC uses a reply that stops
  partway and then finishes, and the program reads a byte that arrives while it
  counts the PC's silence. Each cell was then run once more, and passed on both
  machines.
