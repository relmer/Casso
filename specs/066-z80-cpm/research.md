# Research: Z80 and CP/M

The hardware facts and where each came from are in [spec.md](spec.md), under Sources and Unknowns. This file has the design decisions.

## R1. Z80 accuracy

- **Decision**: Every documented and undocumented instruction, every flag bit including bits 3 and 5, the WZ register and Q latch that those bits depend on, and exact T-states for each instruction. Memory and port accesses happen in the real order within an instruction, but each instruction is one step.
- **Rationale**: CP/M programs don't use undocumented behavior on purpose, but the published test sets check all of it, and passing them whole is a stronger result than passing a filtered part. Neither card's software can observe timing inside an instruction, because the 6502 does all timed I/O.
- **Alternatives considered**: Documented instructions only, which makes every test set need a skip list. Stepping one T-state at a time, which costs speed and code for behavior nothing here observes.

## R2. Per-instruction vectors

- **Decision**: The SingleStepTests Z80 set (`github.com/SingleStepTests/z80`, MIT license, checked 2026-12-28). `GenerateHarteTests.py`, `ReduceHarteVectors.py`, and `EmbedHarteVectors.py` gain a `z80` CPU. A reduced set per opcode is committed under `UnitTest/HarteVectors/z80/`, and `RunHarteTests.ps1 -Cpu z80` runs the full set.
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

- **Decision**: ZEXDOC and ZEXALL run as scenario tests on the bare Z80 with a stub for BDOS calls 2 and 9. They need the owner's decision first. The usual downloads are `zexdoc.com` and `zexall.com`, and the security rules forbid fetching `.com` files. They are Z80 programs that Windows can't run, so an exception like the one for `FetchRoms.ps1` is reasonable. They are GPL, so they would be fetched for a run and never committed.
- **Rationale**: The exercisers run long instruction sequences and compare a CRC, which catches errors in how instructions interact. The per-instruction vectors don't cover that.
- **Alternatives considered**: Building them from source, which needs a Z80 assembler Casso doesn't have. Leaving them out, which is the result if the owner declines the download.
- **Run time**: The full exercisers execute several billion instructions. The scenario test runs in Release, one test method per exerciser group, so that no single test is near the 15-minute limit.

## R6. T-state rate

- **Decision**: An integer count of T-states per machine cycle on each card. The SoftCard's is 2. The Z-RAM Ultra 3's is 2 until a source has the real rate.
- **Rationale**: In the SoftCard manual the clock has two rising edges in each Apple cycle, and its 2.041 MHz is twice the Apple's 1.0205 MHz. An integer ratio with a remainder doesn't need floating point and never drifts.

## R7. Control page on a //c

- **Decision**: Find how `MemoryBus` dispatches a write to $C100-$CFFF on a //c, and add the Z-RAM Ultra's `Z80Card` so that it receives writes to its page while the firmware ROM serves the reads. This is the first task of the Z-RAM Ultra story.
- **Rationale**: On a //e, `CxxxRomRouter` is the device for $C100-$CFFF and has a `Write`. The //c's arrangement wasn't read for this plan.

## R8. Auxiliary banks

- **Decision**: The bank set is in `Apple2eMmu`, which has the auxiliary buffer and rebinds the page table. How an unpopulated bank is mapped depends on whether `MemoryBus` accepts a null page that sends the access to the device list. That is checked in the first task of the memory story.
- **Rationale**: Every auxiliary mapping (RAMRD, RAMWRT, ALTZP, 80STORE, and the language card's auxiliary side) is made there, so one bank pointer covers all of them.
- **Alternatives considered**: A separate device that copies 64 KB on each bank change, which is slow and makes the video's bank 0 rule hard.

## R9. Z-RAM Ultra control page from the GAL files

- **Decision**: Read the JEDEC fuse maps for the Z-RAM Ultra 2's GALs from the Apple II Documentation Project and write out their equations. If an equation decodes a $Cn page, use it for model 3. The Ultra 2 has no Z80, so the files may not have it.
- **Rationale**: The fuse maps are the board's logic, which makes them a primary source. They aren't another emulator's code.

## R10. Debugger

- **Decision**: No Z80 debugger views. A step executes one Z80 instruction through `StepOne`. The 6502 views read the 6502, which is stopped. The execution trace has 6502 instructions only.
- **Rationale**: The debugger's current work is on the `Debugger` branch, which this branch doesn't merge. `IZ80DebugInfo` is the seam for a later spec.

## R11. Clean room

No other emulator's source was opened. The CP/AM and CP/M loaders were disassembled from the stock disks with cc65's `da65`. They are the software the cards run, and reading them is the same as reading a ROM listing.
