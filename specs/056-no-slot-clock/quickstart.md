# Quickstart: No-Slot Clock

## Unit tests

```powershell
pwsh -File scripts/RunTests.ps1 -Build -Filter NoSlotClock
pwsh -File scripts/RunTests.ps1 -Filter CassoNscInstaller
pwsh -File scripts/RunTests.ps1 -Filter SettingsPanelState
```

Result: all pass, and each fails when its subject is stubbed.

## Scenario tests

```powershell
pwsh -File scripts/RunTests.ps1 -Build -Scenario -Filter NoSlotClockBoot
```

Result, for the //e, enhanced //e, //c, and //c Plus: the stock ProDOS 2.4.3 disk with `CASSONSC.SYSTEM` boots to BASIC, and `CATALOG` displays a date from the injected time. For the II+: BASIC starts and the catalog has blank dates.

## By hand

1. Delete `CassoData\Disks\ProDOS 2.4.3.po` in the worktree and launch a Debug build so the disk downloads again.
2. Boot it on a //e. Run `CATALOG`: the header line contains today's date.
3. Clear "No-slot clock" on the Hardware page, restart the machine, and boot again: the catalog dates are blank.
