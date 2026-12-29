# Validation: performance

Run on 2026-12-28 on an AMD Ryzen 9 9950X3D, in Release.

## Apple II machines (SC-011)

`PerformanceTests.EachMachineThroughput_CostIsLogged` logs how many millions
of cycles a second each machine emulates at unlimited speed, the best of five
runs. It has three measurements:

- **ROM**: the ROM after a cold boot with no disk in the drive.
- **Guest loop**: a loop of indirect, absolute, and indexed instructions.
- **With history**: the same loop with history recording, which is on by
  default in Casso.

"Before" is commit `c83ec18c2`, the last `Debugger` commit merged into this
branch, with the same test added. The two builds ran in turn, at high priority
on one CPU core, and each figure is the best of the rounds.

### The first run missed the target

The Apple II machines were slower than before by up to 24%. There were three
causes, all in code that runs after every instruction:

- The CPU's step had the tests for extended addressing on every machine. It is
  now compiled twice, and an Apple II's step has one test.
- `MachineRunner::FinishStep` had the Apple ///'s clock and device tests in
  it. They are now in `MachineRunner::FinishApple3Step`.
- The larger `Via6522` made each Mockingboard timer tick a function call. The
  timer steps are inline again.

`Acia6551::Tick` was also slow before this feature: an idle serial chip set up
a stack frame after every instruction for work it seldom does. That work is now
in separate functions.

### Results

Machine code runs at different speeds depending on where the linker places it.
Adding an unrelated test to the build moved single figures by up to 8%, so the
measurement was made with two layouts of the same code.

Layout 1, the default link, best of five rounds:

| Machine | Measurement | Before (MHz) | After (MHz) | Change |
|---|---|---:|---:|---:|
| ][ | ROM | 100.1 | 95.5 | -4.6% |
| ][ | Guest loop | 153.9 | 156.4 | +1.6% |
| ][ | With history | 147.3 | 148.5 | +0.8% |
| ][+ | ROM | 46.5 | 47.2 | +1.6% |
| ][+ | Guest loop | 156.3 | 158.8 | +1.6% |
| ][+ | With history | 148.6 | 150.6 | +1.4% |
| //e | ROM | 36.2 | 36.0 | -0.4% |
| //e | Guest loop | 157.6 | 159.2 | +1.0% |
| //e | With history | 147.9 | 149.5 | +1.1% |
| Enhanced //e | ROM | 36.2 | 36.0 | -0.7% |
| Enhanced //e | Guest loop | 157.2 | 159.0 | +1.2% |
| Enhanced //e | With history | 148.2 | 140.1 | -5.5% |
| //c | ROM | 124.8 | 134.1 | +7.5% |
| //c | Guest loop | 149.5 | 158.8 | +6.3% |
| //c | With history | 141.7 | 151.5 | +6.9% |
| //c Plus | ROM | 22.2 | 23.1 | +3.9% |
| //c Plus | Guest loop | 40.6 | 43.7 | +7.7% |
| //c Plus | With history | 39.3 | 42.3 | +7.8% |

Layout 2, with `/FUNCTIONPADMIN:24` on both builds, best of three rounds:

| Machine | Measurement | Before (MHz) | After (MHz) | Change |
|---|---|---:|---:|---:|
| ][ | ROM | 99.2 | 100.2 | +1.0% |
| ][ | Guest loop | 152.8 | 158.4 | +3.7% |
| ][ | With history | 147.0 | 150.7 | +2.5% |
| ][+ | ROM | 46.4 | 47.7 | +2.8% |
| ][+ | Guest loop | 155.1 | 161.5 | +4.1% |
| ][+ | With history | 148.8 | 152.4 | +2.5% |
| //e | ROM | 36.2 | 35.9 | -0.9% |
| //e | Guest loop | 156.7 | 161.6 | +3.2% |
| //e | With history | 148.6 | 152.1 | +2.3% |
| Enhanced //e | ROM | 36.4 | 36.1 | -1.0% |
| Enhanced //e | Guest loop | 156.3 | 161.1 | +3.1% |
| Enhanced //e | With history | 148.3 | 151.5 | +2.2% |
| //c | ROM | 123.9 | 135.5 | +9.4% |
| //c | Guest loop | 148.5 | 160.3 | +7.9% |
| //c | With history | 141.4 | 153.2 | +8.3% |
| //c Plus | ROM | 21.9 | 23.0 | +4.8% |
| //c Plus | Guest loop | 40.3 | 43.9 | +8.9% |
| //c Plus | With history | 39.2 | 42.9 | +9.4% |

In layout 1 two figures are more than 1% slower: the ][ in ROM, and the
Enhanced //e with history. Both are faster than before in layout 2, so the
difference is the layout and not the work per instruction. Every other figure
is faster or at most 1.0% slower. The largest gains are on the //c and
//c Plus.

**Result**: met, apart from the variation between layouts. The measurements
are of the test build. The layout of `Casso.exe` was not measured.

## The Apple ///

`PerformanceTests.Apple3Throughput_KeepsUpWithTheRealMachine` logs the speed
as a multiple of the real machine's. "Before" is commit `91aba502c`. The work
that follows each instruction was then reduced in two steps:

- The cost of a run of cycles comes from a table, and a device's input lines are
  driven only when they change.
- The devices are no longer synced after every instruction. A sync runs when a
  timer interrupt, vertical blank, or a stop of the floppy motor is due, when
  a key or a serial byte arrives, and before each access to a device.

The figures are the best of three rounds in layout 1 and two in layout 2,
pinned as above:

| Measurement | Before | Layout 1 | Change | Layout 2 | Change |
|---|---:|---:|---:|---:|---:|
| ROM after a power-on, no disk | 40x | 63x | +57% | 64x | +58% |
| Guest loop, screen on | 54x | 128x | +137% | 129x | +138% |
| Guest loop, screen on, with history | 50x | 118x | +135% | 118x | +135% |
| Guest loop, screen off | 44x | 105x | +138% | 105x | +140% |

The guest loop is the one in the Apple II table, where a //e now runs at about
177 times its real speed. A real /// averages 1.4 MHz with the screen on and
1.8 MHz with it off, so the figures are about 180 and 190 million CPU cycles a
second, against about 181 million on a //e. An emulated /// instruction now
takes about as long as a //e's.

`Apple3DeferredSyncTests` and `Apple3SosTests.DeferredSyncs_BootThroughTheSameStates`
run a machine both ways, with syncs only when due and with one after each
instruction, and compare the CPU, the RAM, and every device. With the debugger
attached, the devices are synced after each instruction.

The first step made the ][, ][+, and //e 12 to 13% faster in the guest loop in
both layouts, because the check for a device on a serial connector ran after
every instruction with nothing connected. The //c and //c Plus were within 1.5%
of before in ROM and the guest loop. With history they were 9% slower in layout 1
and within 0.3% in layout 2, so that difference is the layout. The second step
changed the guest loop of the Apple IIs by less than 1% in both layouts.

The ROM figures aren't comparable between machines, because each ROM runs
different code when there is no disk.

## Device panels (SC-008)

`Apple3PanelTests.EachPanel_HasTheDevicesNewStateInTheNextBuild` changes the
state of each Apple /// device and checks that the next build of the panels
has it. The debugger builds its panels every 16 ms
(`DebuggerViewState::kBuildIntervalMs`), and a frame is 16.7 ms.

`Apple3PanelTests.BuildingEveryPanel_CostIsLogged` builds every panel at once:
0.71 ms on average and 0.98 ms at worst in Debug, about 4% of a frame.

**Result**: met. The time to draw the panels on the screen was not measured.
