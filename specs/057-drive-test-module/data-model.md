# Data model: CassoLink drive test

## Apple side: the results area

In the module area after the code. Every diagnostics module uses this header.

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | Test id: 1 speed, 2 format and verify, 3 quarter-track scan |
| 1 | 1 | Status: 0 running, 1 complete, 2 canceled, 3 write-protected, 4 no disk, 5 no drive |
| 2 | 1 | Slot |
| 3 | 1 | Drive, 1 or 2 |
| 4 | 1 | Pass, from 1 |
| 5 | 1 | Pattern: 0 track identity, 1 dense, 2 sparse, 3 random; bit 7 set when the neighbor-track check is on |
| 6 | 2 | Units done: tracks or positions |
| 8 | n | The test's data |

- **Format and verify data**: 35 tracks of 16 bytes, one a sector, in
  physical sector order. Each byte is the result of the latest pass: 0
  pass, 1 missing sector, 2 bad address checksum, 3 bad data checksum, 4 data
  mismatch, 5 neighbor damage, `$FF` not yet tested. A second array of 35 by 16 bytes counts the
  failures across passes, capped at 255.
- **Quarter-track scan data**: 140 positions of 4 bytes: valid nibbles in a
  revolution divided by 32, prologues found, good address fields, and a
  flags byte (bit 0: no sync found; other bits must be 0). A position whose
  4 bytes are all 0 was not scanned. A 141st entry, position 140, is the final
  read of track 0, sent as a CMDDTSCANR for position 140 alone. An area without
  it is valid and has no track 0 finding.
- **Speed**: not stored (R5).

## PC side

- **DriveUnderTest**: slot (1 to 7), drive (1 or 2), the kind of controller,
  Disk II or IWM, from Ready's drive map, and the drive type, 5.25-inch in
  this spec. Saved in every report.
- **SpeedReading**: time since the run started, cycles a revolution, and the
  RPM computed from them. `DriveSpeedRun` stores the last 60 seconds.
- **VerifySector**: track, sector, the latest result, and the failure count.
- **QuarterTrackSample**: position (0 to 139), the four counts, and a
  strength from 0 to 1 computed from them.
- **QuarterTrackFinding**: a whole track whose strongest position is a
  neighboring quarter track, or a mismatch between the first and last reading
  of track 0.
- **TrackCapture**: position, the decoded bytes, and the revolution length.
  Saved as a WOZ file, version 2.
- **DiagnosticReport**: test id, date and time, `DriveUnderTest`, status, and
  the test's results. Saved as JSON with `.cassodiag` as the extension.

## State of a run (PC)

`Idle` → `Loading module` → `Running` → `Complete`, `Canceled`, or
`Failed`. A dropped link moves `Running` to `Waiting for Apple`. On
reconnect, Send results moves it to `Complete` with the stored results, or
back to `Running` if the Apple has not finished.
