# Quickstart: Verify the Ports Tab

## Setup

1. Run `scripts/FetchRoms.ps1` once in this worktree.
2. Build with `scripts/Build.ps1` (Debug, x64).
3. Run the touched test classes with `scripts/RunTests.ps1`.
4. Get the owner's approval before opening a Casso window. Set `CASSO_PROFILE_DIR` to a scratch folder, and answer No to saving state.

## Scenarios

| # | Machine | Steps | Result |
|---|---|---|---|
| 1 | new //c | Open Settings | Ports tab; no Serial ports tab; no Disk port tab; Port 1 is ImageWriter II; Port 2 is set to "None" |
| 2 | //c | Set Port 2 to TCP connection, listening on 7000, OK, reopen | Port 2 has those settings; no restart |
| 3 | //c | Set both ports to ImageWriter II, OK; print from BASIC with `PR#1`, then `PR#2` | Both lines are on the same page in the print preview |
| 4 | //c | Set Port 2 to each device in turn, OK, reopen each time | The device and its options are the ones chosen |
| 5 | //c Plus | Add a UniDisk 3.5, an Apple 3.5 Drive, and two 5.25-inch drives | The row lists them in chain order; the internal drive isn't listed |
| 6 | //e with a Super Serial Card | Choose ImageWriter II in communications mode | Mode changes to printer mode with no message box |
| 7 | same | Choose a COM port | The earlier mode is restored |
| 8 | same | Choose ImageWriter II, then change the mode | The attachment changes to "None", with a note |
| 9 | //e | Put a parallel card in a slot | Attached is ImageWriter II and can be set to Nothing |
| 10 | //e with cards in slots 1 and 2 | Edit the card in slot 2 | Slot 1's switches and attachment don't change |
| 11 | any with a printer | Activate each Printing tab line by mouse and by keyboard | The connector's row opens, selected and focused |
| 12 | any | Make changes, then Cancel and reopen | Every connector has its earlier device |
| 13 | //c | Pick the //e on the Machine tab, then OK (switch machine), and reopen Settings | The Slots tab replaces the Ports tab; the Printing lines follow |

## Keyboard walk

With no mouse, press Tab through every control in each of these, forward and back:

- Ports tab on the //c and the //c Plus: each row, with each device chosen, and an empty and a full drive chain
- Slots tab: a Super Serial Card with each attachment, and the parallel card
- Printing tab: no printer, one connector, and two connectors
