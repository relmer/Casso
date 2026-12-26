# Plan: IIgs parts on a hidden //e

**Branch**: `058-cassolink-heartbeat` | **Written**: 2026-12-26 | **For**: an
Opus agent at high effort, working in this worktree

## Goal

Casso has no IIgs, so 230,400 baud and the IIgs's speed rules can't be tested
together. Add the IIgs parts that CassoLink depends on to a hidden machine
built on the enhanced //e:

- the 8530 serial chip, complete enough for a later IIgs;
- the IIgs's CPU clock: 2.8 MHz, 1 MHz for each access to the slow side, and
  the speed register at `$C036` including the Disk II motor detectors.

Each part is written as it would be for a real IIgs and placed where a later
IIgs machine class can use it without change. Only the machine that combines
them is a substitute. The last phase uses the machine to turn on 230,400 baud in
CassoLink.

Faster Ethernet receive is separate work and isn't in this plan.

## Rules for the agent

- Read `.github/copilot-instructions.md` and `CLAUDE.md` first. Follow the
  prose rules in `~/.claude/CLAUDE.md` for every comment, test title, commit
  message, and document, and run `Check-Prose.ps1` on each before committing.
- Clean room: write from Zilog's and Apple's documents. Don't copy or adapt code
  from MAME or GSSquared. Their behavior may be observed by running them.
- Sources: `C:\Users\relmer\Downloads\AppleIIgsHardwareReferenceManual.pdf`
  (speed register and synchronization, chapter 3; serial ports, chapter 7) and
  Zilog's SCC user manual (UM0109) for the 8530's registers. Ask the owner for
  the Zilog manual if it isn't on the PC; don't download executables.
- Build with `scripts/Build.ps1` (Debug). Run only the test classes a phase
  touches, through `scripts\RunTests.ps1`. No full suite, no scenario tests,
  no Release or analysis builds: the owner runs those at the merge gate.
- Every new test is a unit test on virtual time with fakes. No file I/O, no
  sockets, no real time. Don't add tests to `scripts/SlowUnitTests.txt`.
- No visible Casso window. Don't launch the app.
- Commit once per phase, with `git commit -F`, no attribution trailer, and push
  the branch. Never touch master.
- One wait per message when waiting on a build or a test run, limited to 4
  minutes.
- Stop and report at the end of each phase marked **Stop**. Stop at once if a
  phase's design proves wrong; report what was found instead of working around
  it.

## Decisions already made

| Decision | Choice |
|---|---|
| Machine id | `Apple2eGs`. Display text `Apple //e with IIgs parts`, not approved by the owner yet |
| CPU | 65C02. No 65C816, Mega II memory, ADB, or IIgs ROM |
| How the machine is hidden | `MachineDefinition::isExperimental`. Lists omit an experimental machine unless `GlobalUserPrefs::showExperimentalMachines` is true. The preference has no control in Settings |
| Explicit use | `--machine Apple2eGs`, the headless factory, and `TestMachine ("Apple2eGs")` work without the preference |
| Serial chip | `Scc8530`, both channels, in `CassoEmuCore/Devices` |
| CPU clock | `FpiClock` in `CassoEmuCore/Machines/Apple2/Apple2gs`, behind an interface shared with `Apple2cPlusAccelerator` |
| Changelog and README | No entry: the machine is hidden. Phase 6 adds the entry for 230,400 baud |

## What exists today

- `UnitTest/CassoLink/SccLinkRig.h`: an enhanced //e with the ROM's ID call at
  `$FE1F` patched to clear carry, port firmware stubs in slots 1 and 2, and
  `FakeScc8530` at `$C036` to `$C03B` routed through `IigsIoPage`. The fake has
  no byte timing, no overrun, and its speed register does nothing.
- `Apple2cPlusAccelerator`: an `IIoAccessObserver` whose `Scale` converts an
  instruction's CPU cycles into machine cycles. `MachineRunner::FinishStep`
  calls it. `MachineParts::accelerator`, `MachineHost::SetAccelerator`, and
  `EmulatorShellCpuThread.cpp` use the concrete class.
- `Acia6551`: the model for a serial chip in this tree. It has byte timing in
  fixed point, a receive queue filled from any thread, the input journal and
  `HostInputGate` for reverse execution, `ICommEventSink`, `IMachineState`, and
  `IDiagnosticsProvider`.
- `IAciaEndpoint`, `AciaEndpoints.h`, and `MachineConnectors` attach a loopback
  plug, a TCP or COM stream, or the printer to an `Acia6551 *`.
  `MachineRefs::serialChips` is a list of `Acia6551 *`.
- `MemoryBus::AddDevice` sorts by start address and the lowest start is dispatched. The
  //e's `Apple2eKeyboard` has `$C000` to `$C063` and `AppleSpeaker` has `$C030`
  to `$C03F`, so both overlap `$C036` to `$C03B`.
- A machine is registered in: `MachineDefinitions.cpp`, `StockMachineList.h`,
  `EmbeddedMachineConfigs.h`, `AssetBootstrap.cpp`, `Casso/Casso.rc`,
  `CassoExplorer/CassoExplorer.rc`, `Resources/AssetCatalog.json`,
  `Resources/Machines/<id>/<id>.json`, `CassoEmuCore.vcxproj`,
  `MachineScanner.cpp`, and `UnitTest/EmuTests/Machines`. Search for
  `Apple2cPlus` to find them all.
- `Program.s`: `gsinit` and `slow`/`fast` write `$C036` bit 7; `dospeed`
  sends a NAK for rate 1 (230,400) on every build. Research R3 and R13 and
  requirement FR-021 in `spec.md` forbid changing `$C036` bits 0 to 3.

## Phase 0: Record the decisions

1. In `spec.md`, replace FR-021 and the text near line 117: CassoLink clears
   the slot 6 motor detector (bit 2 of `$C036`) while it runs and restores the
   register at exit. Its `slow` and `fast` routines set 1 MHz around each timed
   disk loop, so the detector isn't needed. The manual's note about firmware
   calls concerns later Apple products.
2. In `research.md`, revise R3 and R13 to match, and add R15 for this plan's
   decisions and deviations (see "Deviations to record").
3. Add tasks to `tasks.md` after the last task, one per numbered step of the
   phases below, in the file's task format.
4. Commit: `docs(link): Plan IIgs parts on a hidden machine`.

## Phase 1: A receiver interface for serial chips

Purpose: endpoints and connectors work with any serial chip.

1. Add `Devices/ISerialChannel.h`: the calls an attachment and the runner make
   on one serial channel. Take them from `Acia6551`'s public interface:
   `SetEndpoint`, `SetOutputMuted`, `EnqueueReceivedBytes`, `SetModemInputs`,
   `GetQueuedReceiveCount`, `EnqueueLoopedBackByte`, `RequeueReceivedBytes`,
   `SetInputJournal`, `SetHostInputGate`, `ApplyInput`, `SetCommEventSink`,
   `SetCommPort`, `GetCommPort`, `GetTransmitCharacterCycles`, `Tick`,
   `IsDtrOn`, `IsRtsOn`, and `IsCtsTrue`. Leave out anything specific to the
   6551's registers.
2. `Acia6551` implements `ISerialChannel`.
3. Change `AciaLoopbackEndpoint`, `AciaPrinterEndpoint`, `AciaBridgeEndpoint`,
   `AciaByteSourceEndpoint`, `MachineConnectors`, and
   `MachineRefs::serialChips` to use `ISerialChannel *`. Check each file that
   includes `Acia6551.h` (search `Acia6551` under `CassoEmuCore`) and convert
   the ones that need only the interface. Leave the concrete type in a user that reads 6551 registers.
4. Don't rename `IAciaEndpoint` or the endpoint classes in this phase.
5. Build, then run `Acia6551Tests`, `AciaBridgeEndpointTests`,
   `SuperSerialCardTests`, `SuperSerialCardMachineTests`,
   `ReverseSerialTests`, `Apple2cPrinterPortTests`, `SerialPrinterStateTests`,
   and `IoEventLogTests`.
6. Commit: `refactor(serial): Factor out a serial channel interface`.

## Phase 2: Scc8530

Files: `CassoEmuCore/Devices/Scc8530.h/.cpp`, `Scc8530Channel.h/.cpp`,
`UnitTest/EmuTests/Scc8530Tests.cpp`.

1. `Scc8530` is a `MemoryDevice` over four addresses given at construction
   (IIgs: `$C038` B command, `$C039` A command, `$C03A` B data, `$C03B` A
   data). It contains two `Scc8530Channel` objects, each an `ISerialChannel`.
2. Register access: a command write selects a register through WR0's pointer
   bits and the point high command; the next access reads or writes it and the
   pointer returns to 0. A data address accesses the receive and transmit
   registers directly.
3. Write registers: WR0 commands (reset external/status interrupts, enable
   interrupt on next receive, reset transmit interrupt pending, error reset,
   reset highest IUS), WR1 interrupt enables, WR2 vector, WR3 receiver, WR4
   parity, stop bits, and clock mode, WR5 transmitter, DTR, RTS, and break, WR9
   master interrupt control and the channel and hardware resets, WR10, WR11
   clock sources, WR12 and WR13 time constant, WR14 baud rate generator, WR15
   external/status enables. Synchronous modes (WR6, WR7, SDLC) store their
   values and do nothing else; record that in the header.
4. Read registers: RR0, RR1 (all sent, parity, overrun, framing), RR2 (vector,
   modified on channel B), RR3 (interrupt pending, channel A only), RR8, RR10,
   RR12, RR13, RR15.
5. Clocks: RTxC is a 3.6864 MHz crystal and PCLK is given at construction. The
   rate comes from WR11's source, WR14's generator enable and source, the time
   constant, and WR4's clock mode, by the Zilog formula. A channel with no
   valid clock has no rate and doesn't move bytes.
6. Timing, in fixed-point CPU cycles as `Acia6551` does it: a transmitted byte
   is passed to the endpoint one character time after it enters the shift register,
   with the transmit buffer in front of it. Received bytes arrive one character
   time apart at the channel's receive rate, whatever the program reads.
7. Receive FIFO: three bytes deep with each byte's error bits. A byte that
   arrives with the FIFO full replaces the last entry and sets overrun there,
   as in the Zilog manual. This is the behavior the 230,400 work needs,
   so test it byte by byte.
8. Interrupts through `IInterruptController`: receive (first character, all
   characters, special condition), transmit buffer empty, and external/status
   changes (DCD, CTS, break, zero count off), with WR9's master enable.
9. The Casso plumbing `Acia6551` has: the receive inbox filled from any thread,
   the input journal and `HostInputGate`, `ICommEventSink` events, output mute,
   `IMachineState` (new tag, version 1), and `IDiagnosticsProvider` rows for
   every register of both channels.
10. `Scc8530Tests`: register selection, each clock source and mode against its
    expected rate (include 115,200 as RTxC divided by 32 and 230,400 as RTxC
    divided by 16), transmit timing, receive pacing, FIFO depth, overrun on the
    fourth unread byte, error reset, each interrupt source, channel reset,
    hardware reset, state save and load mid-byte, and journal replay.
11. Build, run `Scc8530Tests` and the phase 1 classes.
12. Commit: `feat(serial): Add the 8530 serial chip`.

**Stop** and report.

## Phase 3: The IIgs CPU clock

Files: `Core/ICpuClockScaler.h`,
`CassoEmuCore/Machines/Apple2/Apple2gs/FpiClock.h/.cpp`,
`UnitTest/EmuTests/FpiClockTests.cpp`.

1. Add `ICpuClockScaler`: `Scale`, `Reset`, `TakeSpeedSample`,
   `GetSlowdownReason`, `IsFast`, plus `IIoAccessObserver` and `IMachineState`.
   `Apple2cPlusAccelerator` implements it. Change `MachineParts::accelerator`,
   `MachineHost`, `MachineRunner`, and `EmulatorShellCpuThread.cpp` to the
   interface. Leave the concrete class in a user of the //c Plus's registers.
2. `FpiClock` implements it:
   - Speed register at `$C036`: bit 7 selects 2.8 MHz; bits 0 to 3 enable the
     motor detectors for slots 4 to 7; bits 4 to 6 are stored and read back.
     Power-on value `$80` with the detector bits from the manual; check
     the manual and record the value used.
   - Fast: an instruction's cycles are scaled by the machine's clock over
     2.8 MHz, with the remainder saved between instructions as
     `Apple2cPlusAccelerator::Scale` does.
   - RAM refresh: per the manual, a refresh stretch occurs about every 3.5
     microseconds, an 8% loss for code in RAM, and none for code in ROM. Apply
     it by the address the instruction was fetched from.
   - Slow-side access: each access to `$C000` to `$CFFF` in an instruction
     costs one whole machine cycle instead of a scaled one. Count them through
     `OnIoAccess`. `MemoryBus` reports only page `$C0` to the observer today;
     extend the report to `$C100` to `$CFFF` behind a flag the observer sets,
     so the //c Plus's cost doesn't change.
   - Motor detectors: with a slot's bit set, an access to that slot's motor-on
     address `$C0n9` sets 1 MHz until an access to its motor-off address
     `$C0n8`. In the manual's extracted text the off address ends in B,
     which is a scanning error. With the bit clear, neither access changes the
     speed. Clearing a bit while its detector has the machine slowed returns
     the machine to fast; confirm this against the manual and record it.
   - Slow (bit 7 clear, or a detector active): cycles pass through unscaled.
   - `GetSlowdownReason` returns `Disk` for a detector and `Off` for bit 7
     clear.
3. `FpiClockTests`: the scaled cost of a run of instructions in RAM and in
   ROM, the cost of an instruction with one and with two I/O accesses, each
   detector on and off, a detector with its bit clear, bit 7, reset, and state
   save and load.
4. Build, run `FpiClockTests`, `Apple2cPlusDeviceTests`,
   `Apple2cPlusMachineTests`, and `CassoLinkAcceleratorTests`.
5. Commit: `feat(machine): Add the IIgs CPU clock`.

## Phase 4: The hidden machine

1. `Machines/Apple2/Apple2eGs/Apple2eGs.h`: a class derived from
   `Apple2eEnhanced`. Its internal devices add `scc8530` and `fpi-clock`. Its
   header states that it is a test machine, lists what is a real IIgs part and
   what isn't, and points to research R15.
2. Add `IMachine::IsExperimental` (false in `Apple2`, true here) and
   `MachineDefinition::isExperimental`.
3. `Resources/Machines/Apple2eGs/Apple2eGs.json`: the enhanced //e's file with
   `"cpuClockSpeed": 2800000`, no card in slots 1 and 2, and ports `serial1`
   (channel A, the printer port) and `serial2` (channel B, the modem port).
   Register it in each place listed under "What exists today".
4. Builder:
   - Create `Scc8530` at `$C038` to `$C03B` and register its channels as serial
     ports 1 and 2 with `MachineConnectors::SetSerialPort`, in `serialChips`,
     and with the journal, the gate, the comm event sink, and the diagnostics
     list, as the //c's ports are.
   - Create `FpiClock` and install it with `MachineHost::SetAccelerator`.
   - `$C036` to `$C03B` overlap the keyboard's and the speaker's ranges, and
     the lowest start is dispatched. Solve it in the builder with one small device for
     the machine's I/O page that sends those addresses to the clock and the
     8530 and the rest to the keyboard, as `IigsIoPage` does in the test rig.
     On this machine the speaker is at `$C030` only, not `$C031` to `$C03F`,
     as on a IIgs.
   - ROM: after the enhanced //e's ROM loads, patch `$FE1F` to `CLC`, `RTS`, as
     `SccLinkRig::PatchIdCall` does. Slots 1 and 2 get the port firmware stub
     from `SccLinkRig::MakePortFirmware`. Move both into
     `Machines/Apple2/Apple2eGs` so the builder and the rig use one copy.
5. Hiding:
   - Add `GlobalUserPrefs::showExperimentalMachines`, false by default, read
     from and written to `UserPrefs.json`, with no control in Settings.
   - `MachineScanner`'s list, `kStockMachines` and the Open on menus,
     `StockMachines::FormatUnknown`, the settings machine picker, and CassoCli's
     usage text omit an experimental machine unless the preference is true.
   - `AssetBootstrap` writes the machine's JSON only when the preference is
     true or the machine is requested by id.
   - `MachineDefinitions::Find`, `--machine Apple2eGs`, and the headless
     factory always find it. Check `HeadlessMachineFactory.cpp`'s loop over
     `GetKnownIds`, and any test that runs every known machine, such as
     `MachineStateGoldenTests`: add the machine's golden values there.
6. Tests in `UnitTest/EmuTests/Apple2eGsMachineTests.cpp`: the machine builds
   and boots to the BASIC prompt; `SEC`, `JSR $FE1F` returns carry clear; a guest
   loop runs 2.8 times as many instructions per frame as on the enhanced //e,
   less the refresh loss; the same loop with a Disk II motor on runs at 1 MHz
   with the detector set and fast with it clear; a byte written to channel B
   arrives at a fake endpoint after one character time; the machine is absent from
   each list with the preference false and present with it true; state save and
   load.
7. Build, run the new class, `MachineStateGoldenTests`, and the settings and
   scanner test classes that list machines.
8. Commit: `feat(machine): Add a hidden //e with IIgs parts`.

**Stop** and report, with the unapproved display text called out.

## Phase 5: Move the CassoLink IIgs tests to the machine

1. `SccLinkRig` builds `TestMachine ("Apple2eGs")` and attaches the PC's end
   to channel B through `MachineConnectors::AttachSerialStream`. Remove
   `IigsIoPage`, the rig's patches, and `FakeScc8530.h` once nothing includes
   it. `ShimSccTests`, `UniversalSccTests`, and `CassoLinkSccTests` must pass
   with the real chip; where a test asserted on the fake's counters, assert on
   the chip's registers or on overrun instead.
2. The bridge sends bytes at the line's rate, so the PC's side is timed too.
   Confirm `AciaBridgeEndpoint` takes its rate from the channel.
3. Add the machine to `CassoLinkFastGuestMatrixTests` at 115,200 baud: block
   read and write, 5.25 read and write. Record guest times.
4. Build, run the three SCC classes and the matrix rows for this machine.
5. Commit: `test(link): Run the IIgs link tests on the hidden machine`.

## Phase 6: 230,400 baud on the 8530

1. `Program.s`, serial 8530 build only:
   - `gsinit` saves `$C036` and clears bit 2 (slot 6's detector) for the whole
     session. `exitlink` restores the saved value. A Disk II in slot 4, 5, or 7
     is out of scope; record it.
   - `dospeed` accepts rate 1: WR4 clock mode divide by 16, WR11 clocks from
     RTxC, generator off. Every other build sends a NAK.
   - Check each cycle-counted disk loop is inside a `slow`/`fast` pair, since
     the detector no longer protects it. A 5.25 read and a 5.25 write on the
     machine with the detector clear prove it.
2. Host: `CassoLinkConnector.cpp` requests 230,400 on a IIgs
   (`LinkProgram::kIIgsBaud`), and falls back to 115,200 after a NAK or after
   the first operation at the new rate fails. Add the fallback after failure if
   it isn't there, with a unit test through a fake stream.
3. Raise the program version and the stream-rules version together, update the
   hashes in `LinkProgramTests.cpp` and `CaptureCardTests.cpp`, the every-card
   checksums in `MachineStateGoldenTests.cpp`, and the version in
   `contracts/protocol.md`, `plan.md`, and `tasks.md`. Confirm the program ends
   below `$3800` on every build.
4. Tests on the machine in guest time, in `CassoLinkSccTests`: at 230,400, 40
   blocks written and read with no overrun; a 5.25 track read and written with
   the motor on; the same with heartbeats and a resync in the stream; a NAK
   from the chip's build causes a fallback to 115,200. If any test has overruns at
   2.8 MHz, stop and report the cycle count per byte in the receive loop. Don't
   widen a timeout or add a retry to hide it.
5. Measure with `scripts/LinkThroughput.ps1` in guest time: 800K block read and
   write and 5.25 read and write, at 115,200 and at 230,400, on this machine.
   Add the rows to `throughput.md` labeled as Casso's hidden machine, and
   revise R13's decision.
6. Add to the changelog draft under Unreleased, without committing
   `CHANGELOG.md`: `Use 230,400 baud for CassoLink on a IIgs.` Mark it
   unapproved in the report.
7. Build, run `CassoLinkSccTests`, `ShimSccTests`, `UniversalSccTests`,
   `LinkProgramTests`, `CaptureCardTests`, `MachineStateGoldenTests`, and the
   connector's test class.
8. Commit: `feat(link): Use 230,400 baud on a IIgs`.

**Stop** and report: what passed, the measured times, each deviation written to R15,
and what a real IIgs would have to confirm.

## Deviations to record in research R15

- The machine has a 65C02 and the //e's memory, video, keyboard, and ROM. Only
  the 8530 and the CPU clock are IIgs parts.
- Slow-side cycles cover `$C000` to `$CFFF`. Writes to shadowed video memory
  and accesses to banks `$E0` and `$E1` aren't modeled, because the machine has
  no shadow register or bank memory.
- A slow-side access costs one machine cycle. The real wait for the Mega II's
  clock varies by part of a cycle.
- The ID call and the port firmware in slots 1 and 2 are substitutes written for
  this machine.
- A real 8530 hasn't confirmed the 230,400 setup. MAME and GSSquared can't run
  the rate.

## Not in this plan

- A IIgs machine: the 65C816, Mega II and FPI memory, ADB, the IWM in the IIgs
  arrangement, video, sound, and the ROM.
- Faster Ethernet receive in CassoLink.
- Any control in Settings for experimental machines.
