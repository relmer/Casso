# Contract: drive test module commands

Commands are added to `CassoLinkCodec::kCommands`, which assigns their
values ahead of the module's source. Every request goes to the module after
`CMDMODULE` loads `DriveTest.s` (id 6). Every run ends with a Status packet,
as every link operation does.

| Command | Request | Replies |
|---|---|---|
| `CMDDTSPEED` | drive | `CMDDTSPEEDR` about once a second: revolutions timed (byte), total cycles (3 bytes, low first). Runs until Cancel, or until 2 seconds with no byte from the PC. |
| `CMDDTVERIFY` | drive, first track, last track, pass, pattern (0 track identity, 1 dense, 2 sparse, 3 random; bit 7 set for the neighbor-track check) | After each track, `CMDDTTRACK`: track, then its 16 result bytes. Then Status. |
| `CMDDTSCAN` | drive, first position, last position | After each group of 4 positions, `CMDDTSCANR`: first position, then 4 bytes for each position. Then Status. |
| `CMDDTRESULTS` | none | The results area as page packets (`CMDDTPAGE`, sequence number, 256 bytes, CRC-16), then Status. |

Cancel is taken between tracks or positions.

`CMDDTVERIFY` checks write protection first and ends with Status error
`ERRPROT` without writing. The PC sends it only after the user confirms.

The raw track capture uses `CMDCAPTURE` from the capture module, with no
change.
