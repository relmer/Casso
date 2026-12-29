# UI Contract: Split Settings into Machine Configuration and Settings

New and changed user-facing text and behavior. The owner approved all of the text here on 2026-12-27. The status bar icon is chosen during implementation and shown to the owner.

## Windows and tabs

| Window | Tabs, in order |
|---|---|
| Machine configuration | Machine, Slots, Ports, Storage, CRT effects, Controllers, Printing |
| Settings | General, Theme, Screenshots |

- Slots, Ports, and Storage come and go with the picked machine, as in spec 062.
- Slots is present on a machine with slots, and Ports on a machine with built-in ports. An Apple /// has both.
- Tab titles are today's titles.

## Window titles

| Window | Title | Status |
|---|---|---|
| Machine configuration, the running machine picked | `Machine configuration for Apple //c (running)` | **approved** |
| Machine configuration, another machine picked | `Machine configuration for Apple //e Enhanced (pending switch)` | **approved** |
| Settings | `Settings` | **approved** |

## Commands

| Command | Where | Text | Shortcut | Status |
|---|---|---|---|---|
| Open Machine configuration | Machine menu, above "Controller settings..." | `Co&nfiguration...` | Ctrl+Shift+, | **approved** |
| Open Machine configuration | Status bar, after the machine drop-down | Icon only. Tooltip: `Machine configuration (Ctrl+Shift+,)` | | Tooltip **approved**. Icon to be shown to the owner |
| Open Settings | View menu, toolbar gear, Ctrl+, | Today's text | Ctrl+, | No change |
| Controller settings... | Machine menu | Today's text | | Opens Machine configuration on Controllers |
| CRT settings | Monitor color picker | Today's text | | Opens Machine configuration on CRT effects |

- A command for a window that is open brings it to the front. Its tab changes only for the two commands that are for a tab.
- The status bar icon is a Segoe MDL2 glyph chosen during implementation and shown to the owner.

## OK, Cancel, and the pending notice

| Window | OK button | Notice |
|---|---|---|
| Machine configuration | "OK", "OK (power cycle)", or "OK (switch machine)", by today's rules | Today's text |
| Settings | "OK" | Never shown |

- OK and Cancel in a window act on that window's edits only.
- The confirmation ahead of a power cycle or switch is parented to Machine configuration.
- The message for a machine that can't be loaded (spec 062) has the title `Machine configuration` in place of `Settings`. **Approved.**

## Settings that are saved at once

The General page's check boxes and the Theme page's anti-aliasing setting take effect and are saved when changed, as today. Cancel does not undo them.

## Both windows open

- The second window to open is placed down and to the right of the first by the height of a caption, inside the monitor's work area.
- While a CRT effect is previewed and Settings is over the emulator's picture, Settings is not drawn. It is drawn again when the preview ends.

## Text that refers to a moved setting

| Where | Today | Proposed |
|---|---|---|
| Port conflict message, Super Serial Card | "...Change the card's serial connector on the Serial card tab in Settings." | "...Change the card's serial connector on the Slots tab in Machine configuration." |
| Port conflict message, built-in port | "...Change that port's connector in Settings." | "...Change that port's connector on the Ports tab in Machine configuration." |
| Drive write-protect tooltip | "...write-protected in Settings > Disk." | "...write-protected in the Storage menu." |
| `README.md`, `docs/Serial.md` | "Settings" for cards, ports, drives, CRT effects, controllers, and printing | "Machine configuration", with the tab's current title |

All four are **approved**. The first row's tab is to be confirmed against the Slots page during implementation: the serial card's page is inside the Slots tab on this branch.

## Keyboard

- Every control on every tab of both windows is a Tab stop in the order it has today.
- The status bar button is reachable the way the other status bar cells are.
- Ctrl+Shift+, does nothing while either window is the active window, as with every main-window shortcut.
