# Quickstart: Z80 and CP/M

Run each command from the repo root. A fresh worktree needs `scripts\FetchRoms.ps1` first.

## Z80 alone

```powershell
scripts\RunTests.ps1 -Build -Filter Z80
```

Result: the Z80 unit tests pass, including the reduced per-instruction vectors for every opcode.

```powershell
scripts\RunHarteTests.ps1 -Cpu z80
```

Result: the full vector set passes. Run it after any change to the Z80.

## Cards on an emulated Apple

```powershell
scripts\RunTests.ps1 -Build -Filter Z80Card
scripts\RunTests.ps1 -Build -Filter ZRam
```

Result: control passes in both directions, the address table matches [contracts/hardware.md](contracts/hardware.md), a reset during Z80 execution returns to the 6502, and the manual's bank-finding routine reports the banks for each size.

## CP/M boots and exercisers

```powershell
scripts\RunTests.ps1 -Build -Scenario -Filter CpmBoot
scripts\RunZ80Exercisers.ps1
```

Result: the CP/M 2.23 disk boots to `A>` on a //e and a ][+ with a SoftCard, and the CP/AM 5.1 disk on a //c with a Z-RAM Ultra 3 or a Z-RAM II. The measuring disk prints the emulated board's page and counts. Every exerciser group reports OK. `RunZ80Exercisers.ps1` fails when the programs can't be fetched.

## By hand

Get the owner's go-ahead before opening a window. In Settings, add the SoftCard on the Slots tab of a //e, restart, and boot the stock CP/M 2.23 disk. At `A>`, type `DIR`, then `MBASIC`. On a //c, pick Z-RAM Ultra 3 on the Machine tab and boot the stock CP/AM 5.1 disk. Tab through both settings pages with each model selected.

## On the real //c

`Apple2/Demos/zram-test.dsk` measures the two things about a Z-RAM's Z80 that no source has: the page that starts it, and its rate. `Apple2/Demos/ZRam/Build.ps1` builds the disk from `zram-test.a65`.

1. Write the image to a 5.25-inch disk, or put it on a drive emulator.
2. Boot it on the //c that has the Z-RAM. The program takes about 30 seconds and doesn't write to the disk.
3. Copy the screen, or photograph it. A finished run has these lines, with the board's numbers:

```text
Z-RAM Z80 TEST
TRYING PAGE $C7
Z80 STARTS ON PAGE $C7
A READ STARTS IT: NO
LOOP A: 07E7
LOOP B: 08A8
LOOP C: 0900
DONE
```

The numbers above are from a Z-RAM II in a real //c, and the emulated board prints the same ones. Each count is how many times the Z80 ran a loop of about 8,700 T-states in 512 video frames. Loop A is NOPs, loop B is `ADD HL,HL`, which has more T-states with no memory access, and loop C is `LD A,(HL)`, which has two memory accesses. `Apple2/Demos/zram-timing.dsk` times 32 more instructions and short sequences, and the real counts are in the scenario test `TimingDisk_MatchesARealBoard`.

A run that stops is also a result. A last line of `TRYING PAGE $Cn` means the write to that page stopped the 6502 and it never ran again. A last line of `LOOP A:` means the Z80 ran but couldn't read the video-blank flag at its address E019H. `NO Z80 FOUND` means that the Z80 didn't start on any page from $C7 to $C1.

## No regression

```powershell
scripts\RunJob.ps1 unit
scripts\RunJob.ps1 scenario
```

Result: the same results as master for every test that existed before.
