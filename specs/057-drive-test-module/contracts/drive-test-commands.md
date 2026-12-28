# Contract: drive test module commands

Commands are added to `CassoLinkCodec::kCommands`, which assigns their
values ahead of the module's source. Every request goes to the module after
`CMDMODULE` loads `DriveTest.s` (id 6). Every run ends with a Status packet,
as every link operation does.

| Command | Request | Replies |
|---|---|---|
| `CMDDTSPEED` | drive | `CMDDTSPEEDR` about once a second: revolutions timed (byte), total cycles (3 bytes, low first). Runs until Cancel, or until 2 readings pass with no keepalive from the PC. |
| `CMDDTVERIFY` | drive, first track, last track, pass, pattern (0 track identity, 1 dense, 2 sparse, 3 random; bit 7 set for the neighbor-track check, bit 6 for read only) | After each track, `CMDDTTRACK`: track, then its 16 result bytes. Then Status. |
| `CMDDTSCAN` | drive, first position, last position | After each group of 4 positions, `CMDDTSCANR`: first position, then 4 bytes for each position. Then Status. |
| `CMDDTRESULTS` | none | The results area as page packets (`CMDDTPAGE`, sequence number, 256 bytes, CRC-16), then Status. |

Cancel is taken between tracks or positions.

## Speed test keepalive

The PC sends `CMDDTACK` after each `CMDDTSPEEDR` ($88), one raw byte
outside any packet, since the 6551 has room for one byte only. Any other
byte from the PC is Cancel. The Apple checks for a byte after each reading.
When 2 readings pass with no keepalive, as when the PC is gone, the test
stops with Status `DTCANCELED`. The host's Cancel gate is unaffected: the
keepalive goes out with `Send`, not `SendPacket`, and none goes out once
Cancel is requested. A Cancel that arrives while the keepalive is in
the 6551 can be overrun; the test then stops within about 2
seconds, because no more keepalives come.

A run with no reading ends with Status: index 0 when no nibble came from the
drive (no disk), index 1 when nibbles came but sector 0's address field
never passed (unformatted). Status maps to the program's errors as follows:
the test's statuses 0, 1, and 2 to `ERRNONE`, 3 to `ERRPROTECT`, 4 to
`ERRNOTFND`, and 5 to `ERRDRIVE`.

`CMDDTVERIFY` checks write protection first and ends with Status error
`ERRPROT` without writing. The PC sends it only after the user confirms.

A track's result bytes are, by physical sector: 0 pass, 1 no address field,
2 bad address checksum, 3 bad data checksum, 4 data that differs from the
pattern, 5 neighbor damage, 6 no data field after the address field.

Bit 6 of the pattern byte is read only: the module doesn't check write
protection, write, or compare the data with the pattern. Each sector is
classified as it is on the disk: pass, no address field, bad address
checksum, bad data checksum, or no data field. It reads a disk's faults without
formatting over them, as the scenario tests do with the fault fixture.

The raw track capture uses `CMDCAPTURE` from the capture module, with no
change.

## Redesign of 2026-12-13

`CMDDTSCAN` and `CMDDTSCANR` are retired from the page; their position read
moves to `StepTest.s`. New commands:

| Module | Command | Request | Replies |
|---|---|---|---|
| `DriveTest.s` (6) | `CMDDTCHECK` | drive | `CMDDTCHECKR`: flags, then 35 pairs of counts. Then tracks 0, 1, 2, 3, and 17 as page packets, one a sector that reads. Then the module waits, motor on, up to 60 seconds for `CMDDTGO` or Cancel. |
| `DriveTest.s` (6) | `CMDDTGO` | none | Sent after `CMDDTCHECK` when the user confirms. The next writing command must follow within 2 seconds, or the motor turns off and the check is void. |
| `DriveTest.s` (6) | `CMDDTVERIFY` | the request above, plus a flags byte: bit 0 rewrite data fields in place, bit 1 format half a sector after the old sector 0, bit 2 the data comes from the PC | `CMDDTPHASE` (track, phase) when a track's write, read, and neighbor reread start; `CMDDTTRACK` after each track. With bit 2, the PC sends each track's 16 sectors before the track is written. |
| `StepTest.s` (7) | `CMDSTSTEP` | drive, stage (0 whole tracks, 1 quarter steps), first position, last position | `CMDSTSTEPR` after each position: position, then its reads. Then Status. |
| `StepTest.s` (7) | `CMDSTALIGN` | drive | `CMDSTALIGNR` after each track: track, then its reads. Then Status. |
| `DiskScan.s` (8) | `CMDDSREAD` | drive, first track, last track, retries | After each read of a track, each sector that read for the first time as a page packet, then `CMDDSTRACK`: track, 16 result bytes, retry (0 for the first pass). Then Status. |

A writing command is accepted in two cases: after `CMDDTCHECK` and `CMDDTGO` in
the same motor-on session, or with a disk ID in the request that matches the
ID sector on the disk. The suite uses the second case after its first format,
since `StepTest.s` loads between tests. Any other writing command ends with
Status `ERRPROTECT` and writes nothing. Each module enforces this, with the
check's code shared as an include, so a PC fault can't skip the check.

`CMDDTRESULTS` is the same for all three modules.

### Sector scan (`CMDDSREAD`)

- The first pass reads every track of the range once. The second pass reads
  each track with a failed sector again, up to `retries` times, and stops at
  the first read after which every sector of the track has read.
- A page's sequence number is the track's low four bits times 16, plus the
  sector number from the address field. A track's pages come before its
  `CMDDSTRACK`, since a sector's result isn't known until it is decoded.
- A result byte is 0 for a sector that read, 1 for no address field, 2 for
  only address fields with a bad checksum, 3 for a data field that doesn't
  decode, and 4 for an address field with no data field after it. In the results
  area, `$FF` is a sector not read yet.
- Cancel is taken after each read of a track. The scan ends with test status 4
  and `ERRNOTFND` when the drive doesn't return a nibble at the first track, or
  when the first pass doesn't find an address field on any track of the range.
  An empty drive can return noise, which looks like an unformatted disk.
- The module has no command that writes, so the scan runs without a disk check.
