# Quickstart: Checking CassoLink Timing

1. Run `scripts/FetchRoms.ps1` in the worktree.
2. Build with `scripts/Build.ps1`.
3. Baseline, before any change to the protocol or the program: run
   `scripts/LinkThroughput.ps1` on the current code for each machine and
   transport, and check that the "before" column of
   `specs/058-cassolink-heartbeat/throughput.md` is filled in. These numbers
   can't be measured later without going back to the old code.
4. Fast-guest matrix: run
   `scripts/RunTests.ps1 -Configuration Release -Filter CassoLinkFastGuestMatrixTests`.
   It has each reply delay of 0, 100, 200, and 1,000 ms, split of 0 and 20 ms,
   gap of 150 and 1,000 ms, and Apple speed, on one virtual clock, in under a
   minute. To check the model against a real line, run
   `scripts/RunTests.ps1 -Scenario -Configuration Release -Filter OnDemand_FastGuest`,
   which has two of the cells over loopback TCP in real time.
5. Throughput after the change: run `scripts/LinkThroughput.ps1`, which computes
   the Casso rows of `throughput.md` in guest time in seconds. Add `-Mame` to
   measure the MAME rows, in real time, with the PC otherwise idle. On a IIgs,
   compare block transfers with no 5.25 motor on separately from 5.25 disk
   reads, which run at 1 MHz.
6. PC gone: start a whole-disk read from Casso Explorer, close Explorer, and
   confirm that the status row reads "CassoLink: No reply" and that Escape
   ends the wait on the Apple. Repeat during a Full Send, and confirm after
   about five seconds that the motor is off and the screen reads
   "Send ended incomplete".
7. Resync: drop a byte in a request, and in a sector sent for a write. Confirm
   one Ready, then one resend, and that the motor, label, and history do not
   change. Delay a reply past the PC's timeout and confirm that it is used and
   the request is not resent.
8. Keys: press F on the standard screen, then V and Q during a Full Send, while
   the PC is idle. Confirm that each one acts at once.
9. Idle: run an operation and confirm that the label clears when it ends and
   the motor stops about two seconds later.
10. Speed: on a IIgs and a //c Plus, confirm the fast speed after the program
    starts, and the original speed settings after Escape.
11. //c Plus accelerator: before the program changes, run
    `CassoLinkAcceleratorTests` on Casso's //c Plus and on MAME's, and confirm
    that the serial port's bit, cleared through `$C7C7`, stops the slowdown on
    port access (research R9).
12. Old disk: boot a CassoLink disk saved before this branch and connect. Repeat
    with an older program already running, and with the typed and audio
    bootstraps.
13. Idle link: connect, do nothing for a minute at the standard screen, and confirm
    that the PC stays connected. Turn the Apple off, and confirm that the PC
    disconnects.
14. Cassette link: read a track over the cassette ports.
15. ProDOS virtual drives: read and write a block through the CassoLink ProDOS
    disk's driver.

## Results

2026-12-29, after `Debugger` was merged into this branch:

- Steps 1, 2, and 4 to 15 pass in emulation. Step 3's baseline is in
  `throughput.md`. The MAME parts of steps 5 and 11 were not run again.
- Two faults were found and fixed. A connection took three seconds longer when
  the PC's first packet came while the Apple drew its start screen, and a Cancel
  sent directly after a heartbeat could be missed.
- The owner skipped the steps on the real //c, as emulation has the same Apple
  program and the PC's code. Captures, raw writes, and transfer speeds were
  tested on it earlier.
