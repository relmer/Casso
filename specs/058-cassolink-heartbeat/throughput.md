# CassoLink Throughput

The figures for SC-003, written by `scripts/LinkThroughput.ps1`. The "before"
column is from the code ahead of any change to the protocol or the Apple program.

- **Computed in guest time**: the rows with the speed "Guest time", by the unit
  tests of `UnitTest/CassoLink/CassoLinkGuestThroughputTests.cpp`. The bytes on
  the line are divided by the Apple's seconds at 1 MHz, or at the fast speed of a
  //c Plus or the IIgs parts where the program turns it on. They are the same on every run. The
  script sets `CASSO_LINK_THROUGHPUT_FULL`, which has each test move several
  tracks or runs of blocks. Without it, as in the unit suite, a test moves a
  short sample whose rate isn't for this table.
- **Measured in real time**: every other row. The Casso ones are from scenarios
  since removed. The MAME ones are measured again with `-Mame`, and the real //c
  with the owner at the machine.

Each cell has KB/s to the Apple, KB/s from the Apple, the line's busy share,
and for a row in real time, the operation's time. At Maximum speed, it also has
the machine's speed as a multiple of 1 MHz. The bytes counted are those on the
line, both the data and the protocol's bytes.

<!-- throughput:begin -->
| Machine | Transport | Speed | Operation | Before | After |
|---|---|---|---|---|---|
| Casso //e | Serial, 115,200 baud | Guest time | Write 5.25 disk | not measured | 2.60 to, 0.12 from, 24% busy |
| Casso //e | Serial, 115,200 baud | Guest time | Read 5.25 disk | not measured | 0.03 to, 5.56 from, 50% busy |
| Casso //e | Serial, 115,200 baud | Guest time | Write 800K blocks | not measured | 4.08 to, 0.11 from, 37% busy |
| Casso //e | Serial, 115,200 baud | Guest time | Read 800K blocks | not measured | 0.02 to, 4.04 from, 36% busy |
| Casso //c | Serial, 115,200 baud | Guest time | Write 5.25 disk | not measured | 2.60 to, 0.12 from, 24% busy |
| Casso //c | Serial, 115,200 baud | Guest time | Read 5.25 disk | not measured | 0.03 to, 5.55 from, 50% busy |
| Casso //c | Serial, 115,200 baud | Guest time | Write 800K blocks | not measured | 4.08 to, 0.11 from, 37% busy |
| Casso //c | Serial, 115,200 baud | Guest time | Read 800K blocks | not measured | 0.02 to, 4.04 from, 36% busy |
| Casso //c Plus | Serial, 115,200 baud | Guest time | Write 5.25 disk | not measured | 3.72 to, 0.17 from, 35% busy |
| Casso //c Plus | Serial, 115,200 baud | Guest time | Read 5.25 disk | not measured | 0.04 to, 6.18 from, 55% busy |
| Casso //c Plus | Serial, 115,200 baud | Guest time | Write 800K blocks | not measured | 3.61 to, 0.10 from, 33% busy |
| Casso //c Plus | Serial, 115,200 baud | Guest time | Read 800K blocks | not measured | 0.02 to, 4.48 from, 40% busy |
| Casso // Franken-GS | Serial, 115,200 baud | Guest time | Write 5.25 disk | not measured | 3.66 to, 0.17 from, 34% busy |
| Casso // Franken-GS | Serial, 115,200 baud | Guest time | Read 5.25 disk | not measured | 0.04 to, 6.16 from, 55% busy |
| Casso // Franken-GS | Serial, 115,200 baud | Guest time | Write 800K blocks | not measured | 4.15 to, 0.11 from, 38% busy |
| Casso // Franken-GS | Serial, 115,200 baud | Guest time | Read 800K blocks | not measured | 0.02 to, 4.48 from, 40% busy |
| Casso // Franken-GS | Serial, 230,400 baud | Guest time | Write 5.25 disk | not measured | 4.40 to, 0.20 from, 20% busy |
| Casso // Franken-GS | Serial, 230,400 baud | Guest time | Read 5.25 disk | not measured | 0.05 to, 8.47 from, 38% busy |
| Casso // Franken-GS | Serial, 230,400 baud | Guest time | Write 800K blocks | not measured | 5.09 to, 0.13 from, 23% busy |
| Casso // Franken-GS | Serial, 230,400 baud | Guest time | Read 800K blocks | not measured | 0.03 to, 5.75 from, 26% busy |
| Casso //e | Uthernet II | Guest time | Write 5.25 disk | not measured | 3.04 to, 0.14 from |
| Casso //e | Uthernet II | Guest time | Read 5.25 disk | not measured | 0.03 to, 5.48 from |
| Casso //e | Uthernet II | Guest time | Write 800K blocks | not measured | 5.09 to, 0.13 from |
| Casso //e | Uthernet II | Guest time | Read 800K blocks | not measured | 0.03 to, 6.53 from |
| Casso // Franken-GS | Uthernet II | Guest time | Write 5.25 disk | not measured | 5.01 to, 0.23 from |
| Casso // Franken-GS | Uthernet II | Guest time | Read 5.25 disk | not measured | 0.06 to, 8.95 from |
| Casso // Franken-GS | Uthernet II | Guest time | Write 800K blocks | not measured | 6.11 to, 0.16 from |
| Casso // Franken-GS | Uthernet II | Guest time | Read 800K blocks | not measured | 0.04 to, 8.03 from |
| Casso //e | Serial, 115,200 baud | Normal | Write 5.25 disk | 2.32 to, 0.11 from, 22% busy, 63 s | 2.11 to, 0.21 from, 21% busy, 71.2 s |
| Casso //e | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.03 to, 5.22 from, 47% busy, 28.2 s | 0.03 to, 5.21 from, 47% busy, 28.3 s |
| Casso //e | Serial, 115,200 baud | Normal | Write 800K blocks | 2.91 to, 0.07 from, 26% busy, 282.1 s | 2.94 to, 0.07 from, 27% busy, 283.1 s |
| Casso //e | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.59 from, 32% busy, 222.2 s | 0.03 to, 3.59 from, 32% busy, 222.4 s |
| Casso //e | Serial, 115,200 baud | Maximum | Write 5.25 disk | 116.74 to, 5.56 from, 1087% busy, 1.2 s, x51 | 95.04 to, 9.46 from, 929% busy, 1.6 s, x46 |
| Casso //e | Serial, 115,200 baud | Maximum | Read 5.25 disk | 0.36 to, 56.51 from, 506% busy, 2.6 s, x11 | 0.29 to, 44.50 from, 398% busy, 3.3 s, x11 |
| Casso //e | Serial, 115,200 baud | Maximum | Write 800K blocks | 46.27 to, 1.07 from, 421% busy, 17.7 s, x16 | 58.32 to, 1.33 from, 530% busy, 14.3 s, x20 |
| Casso //e | Serial, 115,200 baud | Maximum | Read 800K blocks | 0.19 to, 23.75 from, 213% busy, 33.6 s, x7 | 0.28 to, 33.29 from, 298% busy, 24 s, x10 |
| Casso //e | Uthernet II | Normal | Write 5.25 disk | 2.07 to, 0.10 from, 70.6 s | not remeasured |
| Casso //e | Uthernet II | Normal | Read 5.25 disk | 0.02 to, 3.69 from, 40 s | not remeasured |
| Casso //e | Uthernet II | Normal | Write 800K blocks | 2.28 to, 0.05 from, 359.2 s | not remeasured |
| Casso //e | Uthernet II | Normal | Read 800K blocks | 0.04 to, 5.21 from, 153.4 s | not remeasured |
| Casso //e | Uthernet II | Maximum | Write 5.25 disk | 103.78 to, 4.92 from, 1.4 s, x50 | 121.52 to, 5.68 from, 1.2 s, x59 |
| Casso //e | Uthernet II | Maximum | Read 5.25 disk | 1.29 to, 200.91 from, 0.7 s, x56 | 1.03 to, 159.90 from, 0.9 s, x48 |
| Casso //e | Uthernet II | Maximum | Write 800K blocks | 46.72 to, 1.09 from, 17.5 s, x20 | 41.15 to, 0.94 from, 20.2 s, x20 |
| Casso //e | Uthernet II | Maximum | Read 800K blocks | 0.78 to, 94.83 from, 8.4 s, x18 | 0.78 to, 93.10 from, 8.6 s, x18 |
| Casso //c | Serial, 115,200 baud | Normal | Write 5.25 disk | 2.33 to, 0.11 from, 22% busy, 62.6 s | not remeasured |
| Casso //c | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.03 to, 5.25 from, 47% busy, 28.1 s | not remeasured |
| Casso //c | Serial, 115,200 baud | Normal | Write 800K blocks | 2.88 to, 0.07 from, 26% busy, 284.5 s | not remeasured |
| Casso //c | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.58 from, 32% busy, 222.8 s | not remeasured |
| Casso //c | Serial, 115,200 baud | Maximum | Write 5.25 disk | 92.48 to, 4.40 from, 861% busy, 1.6 s, x39 | 69.53 to, 7.16 from, 682% busy, 2.2 s, x32 |
| Casso //c | Serial, 115,200 baud | Maximum | Read 5.25 disk | 0.28 to, 44.49 from, 398% busy, 3.3 s, x19 | 0.28 to, 43.67 from, 391% busy, 3.4 s, x9 |
| Casso //c | Serial, 115,200 baud | Maximum | Write 800K blocks | 54.20 to, 1.26 from, 493% busy, 15.1 s, x19 | 62.94 to, 1.44 from, 572% busy, 13.2 s, x22 |
| Casso //c | Serial, 115,200 baud | Maximum | Read 800K blocks | 0.30 to, 32.88 from, 295% busy, 13.3 s, x25; failed (800704D5) | 0.29 to, 34.34 from, 308% busy, 23.2 s, x10 |
| Casso //c Plus | Serial, 115,200 baud | Normal | Write 5.25 disk | 2.35 to, 0.11 from, 22% busy, 62 s | 3.21 to, 0.33 from, 32% busy, 46.7 s |
| Casso //c Plus | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.03 to, 5.24 from, 47% busy, 28.1 s | 0.04 to, 5.96 from, 53% busy, 24.7 s |
| Casso //c Plus | Serial, 115,200 baud | Normal | Write 800K blocks | 2.77 to, 0.06 from, 25% busy, 295.9 s | 3.14 to, 0.07 from, 28% busy, 265.1 s |
| Casso //c Plus | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.49 from, 31% busy, 228.6 s | 0.03 to, 4.02 from, 36% busy, 198.4 s |
| MAME IIgs | Serial, 115,200 baud | Normal | Write 5.25 disk | not measured: MAME fails the read-back check | not remeasured |
| MAME IIgs | Serial, 115,200 baud | Normal | Read 5.25 disk | 0.02 to, 3.31 from, 30% busy, 44.5 s | 0.02 to, 3.31 from, 30% busy, 44.6 s |
| MAME IIgs | Serial, 115,200 baud | Normal | Write 800K blocks | 3.28 to, 0.08 from, 30% busy, 249.7 s | 3.35 to, 0.08 from, 30% busy, 248.1 s |
| MAME IIgs | Serial, 115,200 baud | Normal | Read 800K blocks | 0.03 to, 3.76 from, 34% busy, 212.4 s | 0.04 to, 5.08 from, 46% busy, 157.2 s |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Write 5.25 disk | not measured: MAME fails the read-back check | not remeasured |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Read 5.25 disk | 0.10 to, 15.00 from, 134% busy, 9.8 s | 0.08 to, 11.96 from, 107% busy, 12.3 s |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Write 800K blocks | 16.53 to, 0.38 from, 150% busy, 49.6 s | 16.32 to, 0.37 from, 148% busy, 51 s |
| MAME IIgs | Serial, 115,200 baud | Unthrottled | Read 800K blocks | 0.10 to, 12.35 from, 111% busy, 64.7 s | 0.14 to, 16.22 from, 145% busy, 49.2 s |
| Real //c | Serial, 115,200 baud | Normal | Write 5.25 disk | not measured | 1.74 to, 0.17 from, 17% busy, 86.3 s |
| Real //c | Serial, 115,200 baud | Normal | Read 5.25 disk | not measured | 0.03 to, 5.21 from, 47% busy, 28.3 s |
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
  other work: the machine's speed varied from 7 to 59 times 1 MHz between
  operations, with other builds and tests running on the PC. Compare them by the
  time and the multiple together. Casso's machines ran at 1.0 times real time
  for the Normal figures. MAME's speed isn't measured.
- MAME's IIgs runs with `scripts/EmuTargets/IIgsModem115200.lua`, which works
  around a defect in MAME 0.289's serial port at 115,200 baud.
- "Casso // Franken-GS" is the hidden machine `Apple2eGs` (research R15), a
  2.8 MHz //e with a IIgs's serial chip. Its 800K drive is a UniDisk 3.5 card,
  which runs at 1 MHz, so its block figures aren't a IIgs's with a 3.5 drive on
  its disk port. A real IIgs isn't measured.
- An Uthernet II in a real IIgs, and MAME's //e, //c, and //c Plus, aren't
  measured.
- The real //c's figures are from one run on 2026-12-27, on its external drive,
  with `OnDemand_RealApple_Throughput_525`. The disk read back matched the one
  written. The read takes the same time as Casso's. The write takes about 15 s
  longer than Casso's //e, with the same bytes on the line, so no packet was sent
  again. The extra time is at the drive, about two turns a track, and its cause
  isn't known.
- The 5.25 writes at Normal speed over the serial port include about 12 s in the
  "after" column that aren't the transfer. The PC formats track 0 and times the
  drive with the capture module before the first track. That came from master
  between the two columns. On the //e, the tracks alone took 59 s of the 72 s.

## Guest time and real time

The guest-time figures beside the "after" column's real ones at Normal speed, in
KB/s in the direction of the data. The //c wasn't measured again after the
change, so its real figures are from the "before" column. All of these are from
program version 132, ahead of the order made for each track.

| Operation | //e guest | //e real | //c guest | //c real | //c Plus guest | //c Plus real |
|---|---|---|---|---|---|---|
| Write 5.25 disk | 2.60 | 2.11 | 2.60 | 2.33 | 3.75 | 3.21 |
| Read 5.25 disk | 5.56 | 5.21 | 5.55 | 5.25 | 6.16 | 5.96 |
| Write 800K blocks | 3.16 | 2.94 | 3.15 | 2.88 | 3.06 | 3.14 |
| Read 800K blocks | 3.44 | 3.59 | 3.44 | 3.58 | 3.79 | 4.02 |

- A guest-time figure is the rate of tracks or runs of blocks in a row. A real
  one is for a whole operation, so it includes the drive's start, the first
  seek, and the notes and labels at each end. The 5.25 write also has about 12 s
  of a format and a drive timing in the "after" column. Without them, the //e's
  tracks took 59 s, which is about 2.5 KB/s.
- A block read's guest-time figure starts after the trials of each order, and
  is from one zone of the disk. A real one has each zone, with its trials.
- The guest-time figures are from tests that share a machine, and move other
  tracks and blocks than the first ones did. The first figures were 2.92 KB/s to
  the //e and the //c and 2.81 to the //c Plus for a block write, from blocks in
  another zone of the disk. The other figures changed by 1% or less.

## Where the time goes on the IIgs parts

Milliseconds in each part of a transfer at 230,400 baud, from a profile of the
Apple's program on `Apple2eGs`, version 132. A disk part is the drive's motion,
the disk's turn, or the drive card's ROM. The 800K blocks take less time since;
see "The order of an 800K disk's blocks".

| Operation | Total | Disk | Line, with decoding, encoding, and CRC | Other |
|---|---|---|---|---|
| Read a 5.25 track | 497 | 265 | 207 | 25 |
| Write a 5.25 track | 961 | 466 | 327 | 168 |
| Read an 800K block | 113 | 83 | 29 | 1 |
| Write an 800K block | 163 | 130 | 33 | 0 |

- The program reads or writes the disk and uses the line in turn, not at the
  same time, as both are timed by the CPU.
- A 5.25 write has two turns of the disk, one to write and one to read back. Its
  other time includes 106 ms to build the track's bytes.
- Blocks are written one at a time in order. The next block has passed the head
  by the time it arrives, so each block takes about a turn of the disk, at
  either baud rate.
- Sent one to a request in passes of every fifth block, blocks take 141 ms each
  at 230,400 baud, and 165 ms in order. At 115,200 baud no order is faster than
  165 ms.

## An 800K block in the UniDisk card's ROM

The card's ROM run alone on the Franken-GS, with no line in between, for blocks
512 to 541 in passes of every stride'th block. Milliseconds a block:

| Operation | In order | Best stride | Least for a block | Data under the head | Data between the drive and the Apple |
|---|---|---|---|---|---|
| Read | 176 | 75, stride 2 | 51 | 13 | 25 |
| Write | 175 | 84, stride 3 | 64 | 13 | 30 |

- The //e's figures are within 6 ms of these, as the ROM runs at 1 MHz on both.
- At 230,400 baud a read's block takes 83 ms in the ROM and a write's 130 ms, so
  a better order can save up to about 32 ms of a read and 66 ms of a write. The
  least for a block is about 4 to 5 times the time its data is under the head.
- The best stride takes longer than the least for a block because of the misses
  between passes and at each new track. An order made for each track has fewer.

## The order of an 800K disk's blocks

The PC sends the order of a run's blocks with the request, made from the places
of the track's sectors (research R16). A write's run is collected in memory
first. A step is the least number of sectors from one block in the order to the
next. Milliseconds a block in the drive, for each step's first run:

| Step | //e read | //e write | //c Plus read | //c Plus write |
|---|---|---|---|---|
| 2 | 188 | 164 | 186 | 161 |
| 3 | 168 | 175 | 167 | 184 |
| 4 | 73 | 185 | 70 | 195 |
| 5 | 80 | 81 | 78 | 78 |
| 6 | 90 | 92 | 88 | 89 |
| 7 | 99 | 103 | 97 | 100 |
| 8 | 115 | 114 | 117 | 110 |

- A read uses step 4 on these machines, and a //e's write step 5. A //c Plus's
  write at step 5 is ready for the next sector only just in time: its later runs
  took 79 to 155 ms a block, so the average of its times passes step 6's and the
  PC changes to that.

KB/s in guest time, in the direction of the data. The figures ahead of the change
are for requests of 32 blocks from any block. Those after it are for requests
that end on a side or a track, as a whole disk's do.

| Machine | Transport | Write before | Write after | Read before | Read after |
|---|---|---|---|---|---|
| //e | Serial, 115,200 baud | 3.16 | 4.08 | 3.44 | 4.04 |
| //c | Serial, 115,200 baud | 3.15 | 4.08 | 3.44 | 4.04 |
| //c Plus | Serial, 115,200 baud | 3.06 | 3.61 | 3.79 | 4.48 |
| Franken-GS | Serial, 115,200 baud | 3.17 | 4.15 | 3.75 | 4.48 |
| Franken-GS | Serial, 230,400 baud | 3.17 | 5.09 | 4.53 | 5.75 |
| //e | Uthernet II | 1.74 | 5.09 | 5.05 | 6.53 |
| Franken-GS | Uthernet II | 3.17 | 6.11 | 5.75 | 8.03 |

The Uthernet II's figures include the change in the next section.

## Ethernet

Milliseconds in the parts of a 5.25 track or an 800K block through an Uthernet
II, from the same profile, ahead of program version 133.

| Machine | Operation | Total | Bytes to or from the card | Total on the fastest serial line |
|---|---|---|---|---|
| //e | Write a 5.25 track | 1952 | 627 | 1628 |
| //e | Read a 5.25 track | 1094 | 406 | 757 |
| //e | Write an 800K block | 298 | 76 | 164 |
| //e | Read an 800K block | 101 | 13 | 149 |
| Franken-GS | Write a 5.25 track | 1075 | 271 | 961 |
| Franken-GS | Read a 5.25 track | 609 | 174 | 497 |
| Franken-GS | Write an 800K block | 163 | 32 | 163 |
| Franken-GS | Read an 800K block | 89 | 6 | 113 |

- The network has almost no part in these times. That program set the card's
  address and counted for each byte, about 145 cycles to receive one. A 6551's
  byte takes 88 cycles at 115,200 baud.
- Only its block read sent data in one pass, with the card's address set once.
  It was the one transfer that was faster than on the serial line.

Version 133 sets the address once for each run of bytes, to send or to receive.
KB/s for a 5.25 disk in guest time, in the direction of the data:

| Machine | Write before | Write after | Read before | Read after |
|---|---|---|---|---|
| //e | 2.17 | 3.04 | 3.85 | 5.48 |
| Franken-GS | 3.94 | 5.01 | 6.92 | 8.95 |

- Bytes received take about 21 cycles each in the loop. The program looks at each
  one for an escape, so it can't be shorter.

## The first targets of SC-004

The first draft of SC-004 had 50% targets. The owner restated it on 2026-12-22 as
no machine slower, and a //c Plus and a IIgs faster. The table has the results
against the first targets.

| Target | Result |
|---|---|
| //c Plus: whole-disk reads at least 50% faster | Missed. The 5.25 read is 14% faster (28.1 s to 24.7 s) and the 800K read 15% faster (228.6 s to 198.4 s) |
| Casso at Maximum: whole-disk reads at least 50% faster | Missed for the 5.25 read, which is slower on the serial port (2.6 s to 3.3 s on the //e, and 3.3 s to 3.4 s on the //c) and over the Uthernet II (0.7 s to 0.9 s). The 800K read is 40% faster on the //e. On the //c the earlier read failed, so there is no figure to compare |
| IIgs: block transfers at least 50% faster | Missed at Normal speed. The read is 35% faster (212.4 s to 157.2 s), and the write takes the same time. These are MAME's figures |
| IIgs: 5.25 reads no slower | Met (44.5 s and 44.6 s) |
| 1 MHz Apple: reads at least as fast | Met on the //e (28.2 s and 28.3 s, and 222.2 s and 222.4 s). The real //c's read takes 28.3 s, and it has no earlier figure |

The Maximum figures have too much variation to measure a 50% change: the same
build's 5.25 read on the //e took 3.9 s with other work on the PC and 3.3 s
without it.

A //c Plus can't meet the target for a 5.25 disk at 115,200 baud. The program
reads a track and then sends it, so each track takes a turn of the disk, 0.2 s,
and 0.37 s on the line. That is 20 s for 35 tracks, and the target is 18.7 s.

## Fast-guest matrix before the change

These two tables are from the matrix over loopback TCP in real time. The matrix
is now the unit tests of `UnitTest/CassoLink/CassoLinkFastGuestMatrixTests.cpp`,
on one virtual clock, with speeds of 1x, 50x, 100x, and 100x only while the
drive is in use. A cell there reads and writes sectors. The file operations and
whole tracks have separate tests. Every cell passes. Two cells over TCP are in
`ScenarioTests/CassoLinkFastGuestTests.cpp`, and run on demand.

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
