# UI Contract: Settings Follow the Picked Machine

New and changed user-facing text and behavior. The owner approves the text before it is pushed.

## Machine dropdown (Machine tab)

| Item state | Text |
|---|---|
| Not running, no unsaved edits | `Apple //e` |
| Unsaved edits | `Apple //e (unsaved)` |
| The running machine | `Apple //e (running)` |
| The running machine, with unsaved edits | `Apple //e (running, unsaved)` |

- The mark is a space and the text in parentheses after the display name.
- The confirmation, the pending notice, and every other place the machine's name appears use the unmarked name.
- Picking an item, by mouse or by the arrow keys with the dropdown open or closed, is a pick. Focus stays on the dropdown.

## Window title

| Picked machine | Title |
|---|---|
| The running machine | `Settings for Apple //c (running)` |
| Another machine | `Settings for Apple //e Enhanced (pending switch)` |

- The title changes on a pick.

## Tabs after a pick

| Picked machine | Slots | Ports | Storage |
|---|---|---|---|
| Has slots, no built-in serial ports (][, ][+, //e) | Present | Absent | Present while a drive controller is on |
| Built-in serial ports (//c, //c Plus) | Absent | Present | Present |

- General, Machine, Theme, CRT effects, Printing, Screenshots, and Controllers are always present.
- No tab sparkles because of a pick.
- No download prompt appears because of a pick.

## A machine that can't be loaded

- Message box, parented to the Settings window, topmost in the app, with a warning icon and an OK button.
- Title: `Settings`
- Text: `The <machine>'s settings could not be read.` where `<machine>` is the display name.
- After OK, the dropdown again shows the machine that was picked ahead of the failed pick, and focus is on the dropdown.

## OK button and pending notice

Today's text, by the picked machine:

| Picked machine | Edits | OK button | Notice |
|---|---|---|---|
| Not the running machine | Any | `OK (switch machine)` | `Pending. Press OK to switch to the <machine>.` |
| The running machine | One needs a power cycle | `OK (power cycle)` | `Pending. Press OK to power cycle the machine.` |
| The running machine | None needs a power cycle | `OK` | None |

Edits to other visited machines don't change the OK button or the notice.

## OK

1. Not the running machine picked: the existing switch confirmation. No: the window stays open and nothing is saved.
2. The running machine picked and a power cycle needed: the existing power cycle confirmation.
3. Every visited machine with unsaved edits is saved.
4. The window closes, and the switch or the power cycle starts.

A failed save posts the existing `Settings not saved` notification once.

## Previews

| Action | Emulator picture | Drive sounds |
|---|---|---|
| Pick a machine | Changes to the picked machine's staged monitor type | The running machine's levels until a play button is clicked |
| Change the monitor type | Changes to match | |
| Click a Storage tab play button | | Plays with the picked machine's staged mechanism, levels, and pan |
| Pick the running machine again | The running machine's staged monitor type | The running machine's staged levels |
| Cancel | As when the window opened | As when the window opened |
| OK with a switch | The new machine's saved monitor type | The new machine's saved levels |
| OK with a switch the user abandons at a download | The running machine's saved monitor type | The running machine's saved levels |

## Keyboard

- Tab and Shift+Tab move through every visible, enabled control of the selected tab in reading order after any pick.
- The tab strip's arrow keys move only among the tabs present for the picked machine.
