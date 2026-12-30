# Research: Z80 and CP/M

The hardware facts and where each came from are in [spec.md](spec.md), under Sources and Unknowns. This file has the design decisions.

## R1. Z80 accuracy

- **Decision**: Every documented and undocumented instruction, every flag bit including bits 3 and 5, the WZ register and Q latch that those bits depend on, and exact T-states for each instruction. Memory and port accesses happen in the real order within an instruction, but each instruction is one step.
- **Rationale**: CP/M programs don't use undocumented behavior on purpose, but the published test sets check all of it, and passing them whole is a stronger result than passing a filtered part. Neither card's software can observe timing inside an instruction, because the 6502 does all timed I/O.
- **Alternatives considered**: Documented instructions only, which makes every test set need a skip list. Stepping one T-state at a time, which costs speed and code for behavior nothing here observes.

## R2. Per-instruction vectors

- **Decision**: The SingleStepTests Z80 set (`github.com/SingleStepTests/z80`, MIT license, checked 2026-12-28). `scripts/GenerateZ80Vectors.py` writes the vectors of every opcode to one packed file. A reduced file with 10 vectors per opcode is committed as `UnitTest/HarteVectors/z80/z80.bin` and embedded in the test DLL, and `RunHarteTests.ps1 -Cpu z80` runs the full set. The 6502 scripts write one file per opcode byte, which has no equivalent for a prefixed opcode.
- **Rationale**: The 6502 cores are tested the same way, from the same project, and the runner and scripts exist. Each vector has the registers, the memory, and the port values before and after one instruction, and the T-states.
- **Alternatives considered**: Vectors written for Casso alone, which would have the author's misreadings of the manual in both the code and the test.

## R3. Decoding

- **Decision**: Decode by the opcode's bit fields, with the published x/y/z/p/q scheme, in one function per prefix group.
- **Rationale**: The Z80's opcodes are regular. Field decoding is a few hundred lines per group, where one handler per opcode is over a thousand entries across the groups. The 6502's microcode table doesn't fit an instruction set with prefixes and register fields.
- **Alternatives considered**: Extending the 6502 `Microcode` table, and a generated table of handlers.

## R4. The second CPU in the step loop

- **Decision**: `MachineHost::StepOne` calls `IsActive` on an optional `ICoprocessor`. When that returns true, it steps the coprocessor and uses the machine cycles it returns. `EmuCpu` and `Cpu6502` are not changed.
- **Rationale**: `StepOne` is the one place where an instruction's cycles are passed to `AddCycles` and the device ticks. Every caller (the CPU thread's slice loop, `RunCycles`, the debugger's single step, the boot check) goes through it. `EmuCpu` asserts that its CPU is a 6502 and has 6502 accessors throughout, so swapping its strategy would break the debugger and the trace.
- **Alternatives considered**: Swapping `EmuCpu`'s `ICpu` on each switch. A separate loop for the Z80, which every caller would need to call.

## R5. Exercisers

- **Decision**: ZEXDOC and ZEXALL run as scenario tests on the bare Z80 with a stub for BDOS calls 2 and 9. The usual downloads are `zexdoc.com` and `zexall.com`. The owner allowed the download on 2026-12-28: a CP/M `.com` file isn't executable on 64-bit Windows, so the rule against fetching executables isn't a concern. They are GPL, so they are fetched for a run and never committed.
- **Rationale**: The exercisers run long instruction sequences and compare a CRC, which catches errors in how instructions interact. The per-instruction vectors don't cover that.
- **Alternatives considered**: Building them from source, which needs a Z80 assembler Casso doesn't have. Leaving them out, which loses the check on how instructions interact.
- **Run time**: The full exercisers execute several billion instructions. The scenario test runs in Release with one test method per exerciser. Each of the exerciser's 67 groups runs on a Z80 and memory for that group alone, on several threads.
- **Download**: `scripts/RunZ80Exercisers.ps1` downloads the programs, checks their SHA-256, runs the tests, and deletes the programs. In a scenario run without the script the tests log that they didn't run, because the repo's rules allow GPL programs only for a run on demand.

## R6. T-state rate

- **Decision**: Both boards run 2 T-states in each Apple cycle, 2.041 MHz. When an instruction has an odd number of T-states, the one left over counts toward the next instruction on a SoftCard and is dropped on a Z-RAM. The Z-RAM's timing was measured on the owner's Z-RAM II (T060 and T065, below).
- **Rationale**: In the SoftCard manual the clock has two rising edges in each Apple cycle, and its 2.041 MHz is twice the Apple's 1.0205 MHz. An integer ratio with a remainder doesn't need floating point and never drifts.
- **AE's "4 MHz"**: Applied Engineering's brochure for the Z-80c, its Z80-only board for the //c, has "Fast clock: 4MHZ (Z-80B)". The Z-RAM brochures have only "high speed Z-80". On the Z-RAM II an instruction takes from 2 to 2.33 T-states in each cycle, so it's at most 17% faster than a SoftCard.

## R7. Control page on a //c

- **Decision**: Find how `MemoryBus` dispatches a write to $C100-$CFFF on a //c, and add the Z-RAM Ultra's `Z80Card` so that it receives writes to its page while the firmware ROM serves the reads. This is the first task of the Z-RAM Ultra story.
- **Rationale**: On a //e, `CxxxRomRouter` is the device for $C100-$CFFF and has a `Write`. The //c's arrangement wasn't read for this plan.
- **Result (2026-12-28)**: A //c has the same `CxxxRomRouter` with `SetNoExternalSlots`. Most of its ROM pages are read through the page table, and every write goes to `CxxxRomRouter::Write`. A device registered with `SetSlotIoDevice` would also receive the reads and would depend on INTCXROM, neither of which is right for a board that watches the CPU's address lines. The router gets a write watcher: a write to the watched page goes to the board as well, and the firmware reads don't change.

## R8. Auxiliary banks

- **Decision**: The bank set is in `Apple2eMmu`, which has the auxiliary buffer and rebinds the page table. How an unpopulated bank is mapped depends on whether `MemoryBus` accepts a null page that sends the access to the device list. That is checked in the first task of the memory story.
- **Rationale**: Every auxiliary mapping (RAMRD, RAMWRT, ALTZP, 80STORE, and the language card's auxiliary side) is made there, so one bank pointer covers all of them.
- **Alternatives considered**: A separate device that copies 64 KB on each bank change, which is slow and makes the video's bank 0 rule hard.
- **Result (2026-12-28)**: `MemoryBus` accepts a null page and sends the access to the device list, but main RAM is a device there, so with a null page an unpopulated bank would read and write main RAM. `Apple2eMmu` maps such a bank to a page of $FF for reads and to a page that nothing reads for writes. What a real board returns there isn't in the manuals. The manuals' bank-finding program lists the right banks for each board and size, and CP/AM's `MEGDRIVE` finds 564 KB with a 512 KB board.
- **Bank register**: `ZRam` watches $C073 as the memory bus's I/O observer, which only the //c Plus accelerator used before, and the //c Plus doesn't have the board. The paddle timers start on the same write.

## R9. Z-RAM Ultra control page from the GAL files

- **Decision**: Read the JEDEC fuse maps for the Z-RAM Ultra 2's GALs from the Apple II Documentation Project and write out their equations. If an equation decodes a $Cn page, use it for model 3. The Ultra 2 has no Z80, so the files may not have it.
- **Rationale**: The fuse maps are the board's logic, which makes them a primary source. They aren't another emulator's code.
- **Result (2026-12-28)**: The files don't settle it. The two fuse maps, a GAL16V8 and a GAL20V8, were decoded to equations. One makes the DRAM timing and write signals, and the other selects a DRAM row from a latched bank number. Neither has the address lines that a $Cn page decode needs. Both boards use slot 7's page, $C700, until the owner's Z-RAM II is measured.

## R10. Debugger

- **Decision**: A step executes one Z80 instruction through `StepOne`. The debugger's Z80 views are User Story 8, and `IZ80DebugInfo` is the interface they start from. Until then the 6502 views read the 6502, which is stopped, and the trace has 6502 instructions only.
- **What moving to `Debugger` needed** (read at `origin/Debugger` `4c869e49e`, moved onto `a63cc17d2`):
  - Its CPU steps are in `MachineRunner`: `StepOne`, `StepOneInstrumented`, `StepOneControlled`, `StepOneWithHook`, `StepOneAsked`, and `StepOneMoved`. Each needs the coprocessor branch from this branch's `MachineHost::StepOne`. `FinishStep` takes the cycles from `cpu.GetLastInstructionCycles()`, which is the 6502's last instruction and not the Z80's.
  - Its breakpoint hook compares the 6502's PC before each step. While the Z80 runs, that PC doesn't change, so a breakpoint there would stop the machine at every step. The hook must be skipped while the Z80 runs.
  - Its saved machine state comes from `IMachineState` on each device. The Z80, `SoftCard`, `ZRam` with its banks, and `Oki6242` need `SaveState` and `LoadState`.
  - Its history recorder and replayer run once per step, and need the Z80's registers.
  - `Debugger/Events/MachineEventFeed`, `IoEventLog`, and `HistoryTimeline` are where the switch events, the log, and the processor band go (FR-044). A CP/M boot to `A>` has 72 Z80 turns with a SoftCard and 92 with a Z-RAM II, and the Z80 runs for 0.14 of 4.7 seconds and 0.34 of 6.5, so a band needs a minimum width for a turn.
  - `MemoryBus` is mostly rewritten there. `ReadDevice` and the coprocessor's bus cycles need to be added to it again.
  - `ThumbnailRecord::kVersion` is 3 here. If `Debugger` raised its value too, raise it once more at the merge.
  - A saved state has a hash of the installed ROMs, so the printer card's firmware is installed as a ROM although reads go to the card.
  - `Oki6242::PowerCycle` reads the time only when HOLD or REST was set, because a power cycle is journaled before it runs. If a program sets the clock under HOLD or REST and the machine is then power cycled, a replay over that moment can use the wrong clock reading once.
  - `BootCheck::Run` calls `ClaimDiskOwnership` and `ReleaseDiskOwnership` around its threads. Here that code is in `RunOn`.

## R11. Clean room

No other emulator's source was opened. The CP/AM and CP/M loaders were disassembled from the stock disks with cc65's `da65`. They are the software the cards run, and reading them is the same as reading a ROM listing.

## R12. Clock

- **Decision**: `Oki6242` has the chip's registers from OKI's MSM6242B data sheet and the board's three-write rule from the Z-RAM Ultra manual. `ZRam` reads the //c's device for bits 4 to 7 of $C060-$C06F through `MemoryBus::ReadDevice`, so the buttons, the paddle timers, and the mouse bits are the //c's.
- **Time**: The time is the PC's plus an offset. A program that sets the clock changes the offset, which lasts until Casso closes. While the HOLD bit is set the registers don't change, and the clock is at the PC's time again when the bit is cleared, so a program stopped in the debugger with HOLD set doesn't lose time. The STOP and REST bits stop the clock as on the chip: it continues from the time it was stopped at.
- **From the data sheet**: The 24-hour bit changes only while REST is set. The PM bit reads 0 in 24-hour mode. A bit that a register doesn't have reads 0. Power-off clears HOLD and REST. The 30-second adjust bit sets the seconds to 0, adds a minute from 30 seconds up, and reads 0.
- **Not emulated**: The interrupt and the standard pulse output. The interrupt flag and the BUSY bit read 0, so the manual's `HOLD_CLOCK` routine never retries.
- **Not known**: The mode a new board is in. The clock starts in 24-hour mode. Applied Engineering's clock driver hasn't been run on it, and a disk with the driver hasn't been looked for. The clock is tested with the manual's routine only.

## R13. Premium SoftCard IIe

Added to the scope on 2026-12-30, at the owner's request. The card goes in the auxiliary slot and has a Z80B, 64 KB, and the 80-column circuits. CP/M 2.25 and 2.26 are the versions for it, and no other card runs them ([MG's Apple II site](http://apple2.guidero.us/doku.php/mg_notes/cpm/cpm_combos)).

**From the manual** (Microsoft's technical manual for the card, scanned in [this thread](https://www.applefritter.com/comment/94160), chapters 4 and 6 and appendix D):

- The 64 KB is the //e's auxiliary memory, with the usual switches, and DOS and ProDOS programs use the card as an extended 80-column card. A jumper selects double hi-res.
- The Z80 can't access the Apple's memory or I/O. It fills a command block at Z80 `$0045` to `$004B`, and a 6502 program does the disk, screen, keyboard, and slot I/O.
- Both processors run at the same time. The 6502 halts the Z80 while it does a command, and starts it again.
- The Z80B has a clock that isn't locked to the Apple's, and is three times as fast as the first SoftCard's Z80, so about 6 MHz.
- There are no interrupts in either direction.

**From the code on the owner's WordStar and FORTRAN-80 disks**, whose system tracks are the same:

- **`$C07E` is the control register.** The 6502 stores 0, 1, 4, 5, and `$41`. Bit 6 runs the Z80. Bit 2 inverts address bit 15 for the 6502, so that it can access Z80 `$C000` to `$FFFF` at auxiliary `$4000` to `$7FFF`. With bit 2 clear, auxiliary and Z80 addresses are the same.
- **The Z80 signals the 6502 with its I register.** It loads `$80` or `$FF` into I and then 0. The Z80 has I on address lines 8 to 15 during each memory refresh, so the card can detect it with no I/O instruction.
- **While the Z80 runs, a read of auxiliary memory returns I.** The 6502 reads auxiliary `$2000` in a loop: bit 7 is a request, and any of bits 3 to 5 means `$FF`, a character for the screen.
- **The Z80 stops at a request.** Its next instructions read the results of the command, so the card has to stop it until the 6502 stores `$41` again.
- **In CP/M mode the 80-column screen has separate memory.** The 6502 writes characters to auxiliary `$0400` while the Z80 runs, and CP/M's programs use Z80 `$0400`.

**Inferred, with nothing to confirm it yet:**

- While bit 0 is 0 the Z80 is in reset. The code stores 4 and then 0 before the first `$41`, and the Z80 then starts at address 0. The display memory is separate from the Z80's `$0400`-`$07FF` whatever the register has.
- The register is 0 at power-on. The effect of Control-Reset on it is not known. According to the manual, random characters appear on the 80-column screen after Control-Reset.
- The clock is 6 MHz with no wait states.

## Results

- **Baseline (T001, 2026-12-28)**: Every test in `UnitTest` and `MachineTests` passed in Debug before the first Z80 code.
- **Vectors (T016, 2026-12-28)**: The full set, 1,000 vectors for each opcode of every prefix group, passed in Debug, with every register, WZ, Q, memory, port values, and T-states compared.
- **Exercisers (T019, 2026-12-28)**: Every group of ZEXDOC and ZEXALL reported OK in Release, in about 18 seconds each.
- **Mutation check (T017, 2026-12-28)**: Each of these made its tests fail: an `Add` that returns a constant, no bus-cycle update while the Z80 runs, a SoftCard on the bus ahead of the //e's slot router, no Z80 reset on a soft reset, and no T-state remainder.
- **CP/M on a SoftCard (T028, 2026-12-28)**: The stock CP/M 2.23 disk boots to `A>` and lists its directory on a //e in 80 columns and on a ][+ in 40.
- **6502 speed (T003, 2026-12-28)**: A //e with no Z80 card takes 10.777 ms of host time per million cycles, and 10.760 ms with the coprocessor check compiled out, a difference of 0.15%. Each is the best of five Release runs, alternating the two builds, and each run is the best of ten timings of 50 million cycles on one core.
- **CP/AM on a Z-RAM (T035, 2026-12-28)**: The stock CP/AM 5.1 disk boots to `A>` in 80 columns and lists its directory on a //c with a Z-RAM Ultra 3 and with a Z-RAM II. With an Ultra 2 the loader prints `NO A.E. Z-80 PLUS CARD FOUND`.
- **Measuring disk on the emulated //c (T059, 2026-12-28)**: `Apple2/Demos/zram-test.dsk` prints page $C7, that a read doesn't start the Z80, and counts of 07DF, 07E0, and 07BC for its three loops, each within 0.2% of 512 frames of 34,060 T-states divided by the loop's T-states. The real board's numbers are T060.
- **The owner's Z-RAM II in a //c (T060, 2026-12-29)**: The disk printed page $C7, `A READ STARTS IT: NO`, and counts of 07E7, 08A8, and 0900. At 2 T-states in each cycle the counts would be 07DF, 07E0, and 07BC, so the Z80 is faster than the SoftCard's, by a different amount for each instruction.
  - In Apple cycles, NOP (4 T-states) takes 2, LD A,(HL) (7) takes 3, and ADD HL,HL (11) takes 5. DJNZ (13) takes 6, from the difference between the loops.
  - Two rules matched those three counts exactly: half the T-states rounded down, and 7 T-states in 3 cycles rounded up. The second disk was written to choose between them.
  - The board's manual has a wire from the board to pin 2 of the //c's TMG chip. In *Understanding the Apple IIe* the same chip on a //e has 14M on pin 1, 7M on pin 2, the color reference on pin 3, and RAS on pin 19. Published //c connector tables have the color reference on TMG pin 3 and RAS on pin 19, so the //c's pin 2 is almost certainly 7M. How the board makes the Z80's clock from it isn't known.
- **The Z-RAM Ultra 3's rate (searched 2026-12-29)**: No source found has it. The brochures, the v1.1 manual, and a 1986 ad have "high speed Z-80" and "Z-80B" and no number.
  - The ad has "no jumper wires, no clips", and the manual's installation uses only the CPU and MMU sockets. So the Ultra 3 isn't clocked from the TMG chip as the Z-RAM II is, and the Z-RAM II's rate may not be its rate.
  - Photos of the board's front have no visible oscillator for the Z80. A small crystal and trimmer are beside the OKI clock chip, and the Ultra 2, which has no Z80, has the same two parts.
  - Michael Guidero's notes on Apple II CP/M hardware (apple2.guidero.us) have most cards that share the Apple's bus at 2 MHz, with exceptions that aren't identified as the Ultra 3.
  - The same notes have the Ultra 3's Z80 in "slot 4" and the first Z-RAM's in "slot 5", with no entry for the Z-RAM II. If slot 4 is right, the Ultra 3's control page is $C4, where Casso has $C7. It is one source with no measurement given.
- **Second measuring disk (T065, 2026-12-29)**: `Apple2/Demos/zram-timing.dsk` times 32 instructions and short sequences. On the owner's Z-RAM II every one takes half its T-states in Apple cycles, rounded down for each instruction, and the printed sum matches the counts.
  - The 7-in-3 rule was wrong for LD HL,(nn) (16 T-states, 8 cycles), LD BC,(nn) (20, 10), INC (IY+d) (23, 11), and LDI (16, 8).
  - A wait for each memory access is also excluded. LD A,(HL) and INC DE both take 3 cycles, and only one of them accesses data. LD A,(nn) takes 6 cycles in memory and in the I/O page.
  - LDIR of 64 bytes takes 653 cycles, so a repeated pass (21 T-states) takes 10.
  - Instructions of 5, 9, 14, and 18 T-states weren't timed. They follow the same rule in Casso.
  - With this rule, on the emulated //c, the first disk prints the real board's counts exactly. Every count from the second disk is within 1 of the real board's, and 24 of the 33 are the same.
  - The Ultra 3 hasn't been measured. It has the same constants.
- **CP/M programs (T036 to T038, 2026-12-28)**: `PIP` copies a file to a blank disk in B: with every byte the same, on a //e with a SoftCard and on a //c with a Z-RAM Ultra 3. MBASIC runs `PRINT 2+2` and a stored program. `PIP LST:=` prints a text file on both, with every character the same.
- **Printer card (T040, 2026-12-28)**: CP/M 2.23 printed nothing to the parallel card in slot 1 until the card had two things that Apple's card has. CP/M's boot code identifies a parallel card by $48 at $Cn05 and $Cn07. Its printer driver waits while bit 7 of $CnC1 is set, and on Casso that address read $FF. Both come from the code on the stock disk.
- **Clock (T047 to T050, 2026-12-28)**: The manual's `HOLD_CLOCK` and `READ_TIME` routines return the test's seconds and minutes on a //c with an Ultra 2 and with an Ultra 3. Each of these made its tests fail: a clock on every model, no //c bits in the read, a read that doesn't restart the write count, no PM bit, a weekday that doesn't advance, a power cycle that doesn't clear HOLD, a PM bit stored in 24-hour mode, and hour registers encoded again on every write to control F.
- **Boot check (T052, 2026-12-29)**: CP/M 2.23 and CP/AM 5.1 both boot on an enhanced //e with a SoftCard, and CP/AM 5.1 also boots on a //c with a Z-RAM II. On the owner's disks, a DOS-order CP/M disk, CP/AM 4.08, and CP/AM 5.1 boot. The WordStar and FORTRAN disks have CP/M 2.25 for the Premium SoftCard IIe, and the rest have no system.
- **CP/M programs from the owner's disks (T039, 2026-12-29)**: Each ran from drive 2 on a //e with a SoftCard and CP/M 2.23 in drive 1, in a test with no window and with the disks copied to memory.
  - Turbo Pascal 3.01A compiled a program to memory and to a `.COM` file, and both printed the correct sum and square root.
  - WordStar wrote a document, saved it, and exited, and `TYPE` listed the document. The letters' case was wrong, because this copy of WordStar is set for a ][+ keyboard with the shift-key wire. It reads the wire at $C063.
  - WordStar from the MailMerge disk started, and FORTRAN-80 printed its prompt.
  - On a //c with a Z-RAM Ultra 3 and CP/AM 5.1 in drive 1, WordStar also wrote, saved, and listed a document. Its start screen has "VIDEOTERM with Shift Mod".
  - dBASE II wasn't run, because no disk has it.
- **Boots of every CP/M disk captured so far (2026-12-29)**: Each distinct image was booted on a //e, an enhanced //e, and a ][+ with a SoftCard, and on a //c with a Z-RAM II.
  - Every CP/AM 5.1 disk boots to `A>` on both //e models and on the //c. On the ][+ it stops before the prompt. Whether it does on a real ][+ is not known.
  - Every CP/AM 4.0B disk boots to `A>` on all four.
  - CP/M 2.23 boots to `A>` on the three SoftCard machines and not on the //c.
  - The WordStar and FORTRAN-80 system disks are for the Premium SoftCard IIe and boot on none of the four.
  - MailMerge, SpellStar, Turbo Pascal, and Turbo Toolbox are data disks, with no system.
- **Compilers on the Z-RAM II (2026-12-29)**: With CP/AM 5.1 in drive 1, Turbo Pascal 3.01A compiled and ran `LISTER.PAS` from its disk. FORTRAN-80 compiled `PI.FOR`, LINK-80 linked it, and the program printed pi correctly to 10 decimal places.
- **CP/M 2.23 clears an 80-column screen when a program exits (2026-12-29)**: On a //e, its console code calls the 80-column firmware at $C800 as CP/M restarts, and the firmware clears the screen. On a ][+ in 40 columns the screen is not cleared.
- **Shift key at $C063**: On a real Apple with the shift-key wire the input is 1 with the key up and 0 with it down (Sather, *Understanding the Apple II*, chapter 7). Casso's //e returns 1 with the key down. That is separate from this spec.
- **6502 speed again (T054, 2026-12-29)**: A //e with no Z80 card takes 10.94 ms of host time per million cycles, and 10.99 ms in a build with the changes to `MachineHost::StepOne` and `MemoryBus::ReadByte` taken out. Each is the best of 20 Release runs on one core, alternating the builds, on a machine that was busy with other work. Before `MemoryBus::DispatchRead` was inlined into `ReadByte`, the same measurement was 11.19 ms, 1.8% slower, because the //e at its BASIC prompt reads the keyboard through that path.
- **Final runs (T057, 2026-12-29)**: The unit and machine suites passed, with and without AddressSanitizer, and so did the scenario suite and the full Harte vector sets for the 6502 and the 65C02. The Dormann runs are in the unit suite. `CheckStyle.ps1 -Mode Tree` passed. Each of these made its tests fail: a prompt check that is always false, a not-tested result from a Z-80 machine that ends the run, no second run after a loader's message, no Z-RAM on the //c's machine, a different text for the Premium SoftCard IIe, and two Z80 instructions for each step.
