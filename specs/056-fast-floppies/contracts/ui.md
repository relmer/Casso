# UI Contract: Fast Floppies

## Settings, Disk page

- Toggle: "Fast floppy loading", directly above or below "Fast tape loading".
  On by default.

## Drive context menu

- Checkable item: "Load at real speed". Checked when the inserted disk is in
  `ui.realSpeedDisks`. Disabled when the drive is empty.

## Status bar speed field

| State | Text | Icon |
| --- | --- | --- |
| No override | user's speed | none |
| Fast floppy load | Max | floppy |
| Fast tape load | Max | cassette |

## Toolbar and Machine menu

- The speed drop-down and the Machine > Speed checkmarks reflect the user's
  chosen speed at all times.
