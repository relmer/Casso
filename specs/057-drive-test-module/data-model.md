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
  mismatch, 5 neighbor damage, 6 no data field, `$FF` not yet tested. A second array of 35 by 16 bytes counts the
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

## Redesign of 2026-12-13

The quarter-track scan data above is superseded. Test ids 4 to 7 are added to
the results header: 4 disk check, 5 stepper test, 6 alignment, 7 sector scan.

### Apple side

- **Disk check data**: a flags byte (bit 0 write-protected), then 35 pairs of
  counts: address fields with the 16-sector prologue and with the 13-sector
  prologue. The sectors of tracks 0, 1, 2, 3, and 17 are sent and not stored.
- **Format and verify data**: as above, with a second result array for the
  half of the run after the midpoint format, and a phase byte: 0 writing, 1
  reading, 2 neighbor reread.
- **Stepper data**: for the whole-track stage, 35 entries of 3 reads; for the
  quarter-step stage, 140 entries of 6 reads (3 offsets, 2 directions). A read
  is 2 bytes: good address fields, and the position byte most of them had.
  Then the 2 reads of track 0.
- **Alignment data**: 8 tracks by 5 offsets by 2 directions, each with good
  address fields by track number (lower, this, higher) and the strength
  counts.
- **Sector scan data**: a row of 32 bytes for each of the 35 tracks: 16
  result bytes, then the retries of each of the 16 sectors. The results are
  in the contract's sector scan section.

### PC side

- **Computer**: id, label, model, last connection, last seen.
- **Drive**: id, label, kind (Disk ][, Apple 5.25 Drive, //c built-in, 3.5-inch
  kinds), built in or not, computer id and `DrivePosition` or not attached.
  `verified` is computed from its runs (R19).
- **DrivePosition**: built in, external, or slot and drive number, with the
  controller.
- **TestDisk**: id (16 bytes), the label on that side, reference flag, side (A or B), the
  ID of the entry for the other side, whether it was chosen by name, and written
  IDs. Each entry is one side of a disk. A disk chosen by name has an ID made at that
  time. Written IDs are other IDs that were on the disk when the user chose this
  entry for one of its runs, and a lookup by any of them returns this entry. A
  catalog with no sides loads with every entry as side A.
- **DiagnosticRun**: id, kind (one test or the suite), date and time, computer
  id, drive id, disk id, status, and the results of each test in it. Replaces
  `DiagnosticReport` as the saved form; the file extension is `.cassodiag`.
- **DiskCheckResult**: write-protected, has data, format, volume name,
  blocked and which disk.
- **StepResult** and **StepFinding**: position, the reads, and missed step,
  short or long step, backlash, or track 0 fault.
- **AlignmentResult**: the reads of each test track and three findings with a
  level of green, yellow, or red; the centering estimate in quarter steps.
- **FailureDiagnosis**: bad spot with its tracks and sectors, the drive,
  off-center disk, or undetermined.
- **RecoveredSector**: track, sector, class (good, recovered, reconstructed,
  unreadable), and 256 bytes. Until a scan ends, a sector can also be not read,
  or read once, with no second read to match it yet. A saved scan has the
  Apple's sector scan data, then a class byte for each of the 560 sectors.

### Storage

`<profile>/Diagnostics/Catalog.json` has the computers, drives, and disks.
`<profile>/Diagnostics/Runs/<drive id>/<date>-<run id>.cassodiag` has one run.
Moving a run moves its file.
