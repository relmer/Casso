# Drive test fixtures

Two WOZ version 2 images of a formatted DOS 3.3 disk, 35 tracks each. They
differ in the bits on every track, and so in the time of a revolution when an
emulated drive reads them at 4 cycles a bit.

| File | Bits a track | Nibbles a track | Cycles a revolution | RPM |
|---|---|---|---|---|
| `dos33-52243.woz` | 52,243 | 6,404 | 208,972 | 293.02 |
| `dos33-51024.woz` | 51,024 | 6,300 | 204,096 | 300.00 |

RPM is `60000 * 1020.484 / cycles`, with 1,020.484 the Apple's cycles a
millisecond (`TrackMeasures::kCyclesPerMs`).

## Regenerating

The images come from `BlankDiskBuilder` (a blank DOS 3.3 disk) and
`TrackLayoutWriter::BuildWoz`. Run the on-demand scenario test, with
`CASSO_FIXTURE_OUT` set to this folder:

```powershell
$env:CASSO_FIXTURE_OUT = (Resolve-Path UnitTest\Fixtures\CassoLink\DriveTest).Path
vstest.console.exe x64\Debug\ScenarioTests.dll /TestCaseFilter:FullyQualifiedName~OnDemand_WriteTheDriveTestFixtures
```

`CassoLinkDriveTestFixtureTests` in `ScenarioTests` also checks that the files
here load with those track lengths and are byte for byte what the generator
builds, so a change to the builders fails that test until the files are
regenerated.

The images contain no Apple software. Unit tests build their input in memory;
only scenario tests read these files.
