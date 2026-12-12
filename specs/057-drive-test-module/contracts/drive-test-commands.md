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
2 bad address checksum, 3 bad data checksum or no data field, 4 data that
differs from the pattern, 5 neighbor damage.

Bit 6 of the pattern byte is read only: the module doesn't check write
protection, write, or compare the data with the pattern. Each sector is
classified as it is on the disk: pass, no address field, bad address
checksum, or bad data checksum. It reads a disk's faults without
formatting over them, as the scenario tests do with the fault fixture.

The raw track capture uses `CMDCAPTURE` from the capture module, with no
change.
