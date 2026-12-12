# Drive test fixtures

Three WOZ version 2 images of a formatted DOS 3.3 disk, 35 tracks each. Two
differ in the bits on every track, and so in the time of a revolution when an
emulated drive reads them at 4 cycles a bit. The third has three faults.

| File | Bits a track | Nibbles a track | Cycles a revolution | RPM |
|---|---|---|---|---|
| `dos33-52243.woz` | 52,243 | 6,404 | 208,972 | 293.02 |
| `dos33-51024.woz` | 51,024 | 6,300 | 204,096 | 300.00 |

`dos33-faults.woz` is `dos33-51024.woz` with these faults, one of each kind
the verify test reports:

| Track | Sector | Fault | How it is made |
|---|---|---|---|
| 5 | 3 | Missing sector | The address prologue's last bit is flipped, so `D5` reads as `D4` and the address field is never found. Its data field remains. |
| 12 | 7 | Bad address checksum | The last bit of the address checksum's second nibble is flipped. |
| 20 | 11 | Bad data checksum | The data field's checksum nibble is another nibble of the 6-and-2 table. |

Sectors are physical sector numbers. Every other sector on every track is
whole.

RPM is `60000 * 1020.484 / cycles`, with 1,020.484 the Apple's cycles a
millisecond (`TrackMeasures::kCyclesPerMs`).

## Regenerating

The images come from `BlankDiskBuilder` (a blank DOS 3.3 disk) and
`TrackLayoutWriter::BuildWoz`. The fault image loads the 51,024-bit image,
locates each field with `LatchFramer` and `FieldLocator`, and flips the bits
above. Run the on-demand scenario test, with
`CASSO_FIXTURE_OUT` set to this folder:

```powershell
$env:CASSO_FIXTURE_OUT = (Resolve-Path UnitTest\Fixtures\CassoLink\DriveTest).Path
vstest.console.exe x64\Debug\ScenarioTests.dll /TestCaseFilter:FullyQualifiedName~OnDemand_WriteTheDriveTestFixtures
```

`CassoLinkDriveTestFixtureTests` in `ScenarioTests` also checks that the files
here load with those track lengths, that the clean images have no faults and
the fault image has exactly the three above, and that each file is byte for
byte what the generator builds. A change to the builders fails that test until
the files are regenerated.

The images contain no Apple software. Unit tests build their input in memory;
only scenario tests read these files.
