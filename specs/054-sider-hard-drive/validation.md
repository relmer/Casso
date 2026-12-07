# Validation: Sider hard drive

## SC-005: whole-drive pull time

Measured 2026-12-06 by `CassoLinkSiderTests::OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession`
in `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`. The drive is
`ScenarioTests/Fixtures/Sider/default.raw`, a freshly installed 20 MB drive
(39,168 blocks), on Casso's emulated Sider card in an enhanced //e. The link
is a Super Serial Card in slot 2 at 115,200 baud. Time is the emulated CPU's
cycles divided by its clock.

| Measure                     | Result           | SC-005 target |
|-----------------------------|------------------|---------------|
| Pull of the whole drive     | 819 s (13.6 min) | under 15 min  |
| Image equals the drive      | yes              | yes           |

SC-005 is **met**. Remeasured 2026-12-07 after the block module's changes:
21,342 cycles a block, about 20.9 ms of emulated time, read over ten
requests of 32 blocks from block 1000 on the same rig, including each
request's round trip. Across the drive's 39,168 blocks that is 819 s. In
the whole-drive scenario test the image equals the drive and the pushed
image is written.

The first measurement, 1,630 s (27 min), was about 40,000 cycles a block,
and in a profile of the Apple's instructions the time was the processor's,
not the line's:

| Where                                   | Cycles a block, before | After  |
|-----------------------------------------|------------------------|--------|
| The Sider ROM's command block call      | 9,571                  | 9,571  |
| Copy from the run buffer                | 8,216                  | 0      |
| Scans for runs (two on a serial link)   | 11,234                 | 5,617  |
| Zero page saved and restored            | 5,770                  | 1,751  |
| Progress drawn on the Apple             | about 2,000            | about 250 |

A block of the blank space goes on the line as a Block runs packet of
about 20 bytes, so the line's time is small beside the ROM's call.

The push direction has no compression: a Write blocks request takes each
block as Block data, 512 bytes, with an Acknowledge for each.
