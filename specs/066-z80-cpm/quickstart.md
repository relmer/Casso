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
scripts\RunTests.ps1 -Build -Filter ZRamUltra
```

Result: control passes in both directions, the address table matches [contracts/hardware.md](contracts/hardware.md), a reset during Z80 execution returns to the 6502, and the manual's bank-finding routine reports the banks for each size.

## CP/M boots and exercisers

```powershell
scripts\RunTests.ps1 -Build -Scenario -Filter CpmBoot
scripts\RunTests.ps1 -Build -Scenario -Configuration Release -Filter Z80Exerciser
```

Result: the CP/M 2.23 disk boots to `A>` on a //e and a ][+ with a SoftCard, and the CP/AM 5.1 disk on a //c with a Z-RAM Ultra 3. Every exerciser group reports OK. The exerciser test fails, and doesn't pass, when its programs can't be fetched.

## By hand

Get the owner's go-ahead before opening a window. In Settings, add the SoftCard on the Slots tab of a //e, restart, and boot the stock CP/M 2.23 disk. At `A>`, type `DIR`, then `MBASIC`. On a //c, pick Z-RAM Ultra 3 on the Machine tab and boot the stock CP/AM 5.1 disk. Tab through both settings pages with each model selected.

## No regression

```powershell
scripts\RunJob.ps1 unit
scripts\RunJob.ps1 scenario
```

Result: the same results as master for every test that existed before.
