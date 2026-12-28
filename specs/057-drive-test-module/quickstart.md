# Quickstart: validating the drive test

## Automated

```powershell
scripts/Build.ps1
scripts/RunTests.ps1 -Filter "FullyQualifiedName~DriveTest|FullyQualifiedName~ReadTest|FullyQualifiedName~DiskTree|FullyQualifiedName~DiskCatalog|FullyQualifiedName~SurfaceTest|FullyQualifiedName~RecoveryScan"
scripts/RunTests.ps1 -Filter "FullyQualifiedName~MachineTests&FullyQualifiedName~Diagnostics"
scripts/RunTests.ps1 -Scenario -Filter "FullyQualifiedName~DriveSuite"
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
2. Right-click CassoLink in the folder tree, then choose Drive test.
3. Run each test on drive 2 with a scratch image. Tab through every control.
4. Run a read test on a disk that is nearly full, and choose a new name for the
   disk on the results page. The disk is in the tree under Disks.
5. Run the read test on it again. The page suggests that disk. Accept it, and
   the disk has both runs.
6. Select the disk, choose the other drive on its page, and run a read test. The
   page has both pictures and one verdict.
7. Run a recovery scan on an image with a damaged track. The results list the
   sectors recovered and the ones that weren't, and save an image.
8. Run a surface test on a scratch image. On a drive that isn't verified, the
   setup page has a warning. The result is one verdict, and the run is in the
   tree under the drive.
9. Run the quick suite on the same image. It takes about 4 minutes.
10. Adjust a drive's speed. The bits on a WOZ track set the emulated drive's
    speed, so make copies of `dos33-51024.woz` with sync bytes added to or
    removed from the gaps, a whole number of 10-bit sync bytes at a time.
    51,894 bits is 295 RPM. Start the speed test on the slowest one, then
    write each of the others over the mounted file and choose Insert the
    modified disk. The reading follows each change, about 0.7 RPM low. A
    change during a reading makes that one reading wrong (SC-002).

## On real hardware

On the owner's //c:

1. Run the speed test. Compare it with an Applesauce reading if one is
   available (SC-001).
2. Format and verify a scratch disk.
3. Run the alignment test on a commercial disk that isn't copy-protected. It
   never writes.
4. Run a read test on a disk with data in both drives. No write occurs, and both
   runs are under one disk.
5. Run a read test on a copy-protected disk. The result is that it may be
   copy-protected, with no Recover sectors or Format and verify button. The
   tracks with standard data have no errors.
