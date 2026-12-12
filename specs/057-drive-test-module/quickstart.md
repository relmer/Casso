# Quickstart: validating the drive test

## Automated

```powershell
scripts/Build.ps1
scripts/RunTests.ps1 -Filter "DriveTest"
scripts/RunTests.ps1 -Scenario -Filter "DriveTest"
```

The unit tests decode results bytes for each test, and cover the catalog, the
speed math, and the quarter-track findings. The scenario tests run
`DriveTest.s` in the emulator over the serial link against the WOZ images in
`UnitTest/Fixtures/CassoLink/DriveTest/`:

| Image | Result |
|---|---|
| A track of 52,243 bits | Speed reads 293.0 ± 0.5 RPM |
| A track of 51,024 bits | Speed reads 300.0 ± 0.5 RPM |
| Faults on chosen tracks and sectors | Format and verify reports each one, with its kind, and no others (SC-005) |
| Data on whole tracks only | The scan's strongest positions are the whole tracks |
| Data on track + 0.25 | That track is flagged as off-center |
| Drop the link during a verify | Results arrive after reconnect and match an uninterrupted run |

## By hand, in the emulator

1. Start Casso with a //c and connect Casso Explorer over the serial link.
2. Select the Apple in the CassoLink folder, then Drive test.
3. Run each test on drive 1 with a scratch WOZ. Tab through every control.

## On real hardware

On the owner's //c, run the speed test, format and verify a scratch disk, and
scan a commercial disk. Compare the speed with an Applesauce reading if one is
available (SC-001).
