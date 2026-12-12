# Drive test fixtures

Five WOZ version 2 images of a formatted DOS 3.3 disk, 35 tracks each. Two
differ in the bits on every track, and so in the time of a revolution when an
emulated drive reads them at 4 cycles a bit. One has three faults. Two have
the tracks of `dos33-51024.woz` at other positions, for the quarter-track scan.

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

The two scan images have the bits of `dos33-51024.woz` on every track and
differ from it in the TMAP. Each of the quarter-track positions 0 to 159 has
a record or `$FF` for none:

| File | TMAP |
|---|---|
| `dos33-wholetracks.woz` | Track N is at position 4N and no other position has a record. Positions 1 to 3 after each track, and 140 to 159, are empty, so a drive reads noise there as it does on a real disk with nothing written. |
| `dos33-offcenter.woz` | The same, except track 17 is at position 69 (+0.25) and position 68, its whole-track position, is empty. |

A scan of `dos33-wholetracks.woz` has data at positions 0, 4, 8, and so on,
and no findings. A scan of `dos33-offcenter.woz` has data at 69 in place of 68
and the finding for track 17 with an offset of +1.

RPM is `60000 * 1020.484 / cycles`, with 1,020.484 the Apple's cycles a
millisecond (`TrackMeasures::kCyclesPerMs`).

## Regenerating

The images come from `BlankDiskBuilder` (a blank DOS 3.3 disk) and
`TrackLayoutWriter::BuildWoz`. The fault image loads the 51,024-bit image,
locates each field with `LatchFramer` and `FieldLocator`, and flips the bits
above. A scan image loads the 51,024-bit image, clears its quarter-track map,
and sets one position for each track. Run the on-demand scenario test, with
`CASSO_FIXTURE_OUT` set to this folder:

```powershell
$env:CASSO_FIXTURE_OUT = (Resolve-Path UnitTest\Fixtures\CassoLink\DriveTest).Path
vstest.console.exe x64\Debug\ScenarioTests.dll /TestCaseFilter:FullyQualifiedName~OnDemand_WriteTheDriveTestFixtures
```

`CassoLinkDriveTestFixtureTests` in `ScenarioTests` also checks that the files
here load with those track lengths, that the clean images and the two scan
images have no faults and the fault image has exactly the three above, that
each scan image has the TMAP in the table above and the clean image's bits, and
that each file is byte for byte what the generator builds. A change to the
builders fails that test until the files are regenerated.

The images contain no Apple software. Unit tests build their input in memory;
only scenario tests read these files.
