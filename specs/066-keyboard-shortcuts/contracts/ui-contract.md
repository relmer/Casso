# UI Contract: Keyboard Page

New and changed user-facing text and behavior. The owner approved the text here on 2026-12-28, except the Apple /// layout row, which is awaiting approval until phase 7 adds it to the page.

## Where it is

- Settings gains a fourth tab, `Keyboard`, after Screenshots.
- F1 and Help > Keyboard map open Settings on this tab with the machine keys in view. The menu row's text stays `&Keyboard map`.
- The Keyboard map dialog is removed.

## Layout, top to bottom

### Shortcuts

| Control | Text | Notes |
|---|---|---|
| Heading | `Shortcuts` | |
| Search box | Placeholder: `Search by command or name` | Filters the list as the user types. A command matches when the typed text is anywhere in its text or its command name, with upper and lower case the same. `reset` and `MACHINE.` both find `machine.reset` |
| Shortcut search field | Placeholder: `Press a shortcut to find it` | At the right of the search box. It reads the next keys pressed, and the list has only the command with that shortcut. When the focus moves out of the field, the list has every command again, with the found one selected |
| List | Columns `Command`, `Name`, and `Shortcut` | A group for each menu, with the menu's commands indented under its title in menu order. Commands on no menu are under `Other`. A click on a title's chevron, a double-click on the title, or the Left and Right arrow keys collapse and expand the group. While a title is selected, no command is. A search opens every group until it ends |
| Changed mark | A dot before the command's text. Tooltip: `Changed from the default` | |
| Under the list | `Shortcuts for <command>:` | For the selected command |
| Each shortcut | Its keys, and a `Remove` button | Left to right, on more than one line when they need it. `None` for a command with no shortcut |
| Capture field | Placeholder: `Press the new shortcut` | Label: `Add:` |
| Button | `Reset this command` | Disabled when the command has its defaults |
| Button | `Reset all shortcuts` | Disabled when nothing is changed |

The Command column has the text of the menu table, so a row whose menu text changes with its state has one fixed text here. Menu rows built while Casso runs are not listed. The Name column has the command name, such as `machine.reset`, which is also the name in `UserPrefs.json`. A command with no shortcut has a blank in the Shortcut column. A command with several shows them separated by commas.

Paste is not in the list. Ctrl+V is the same in every Windows program, so it can't be changed or given to another command.

### Messages

Shown in an infobar under the capture field. `<keys>`, `<command>`, and `<other>` are filled in.

| Case | Text | Buttons |
|---|---|---|
| Another command has the keys | `<keys> is the shortcut for <other>.` | `Move to <command>`, `Cancel` |
| The machine would get the keys | `The emulated machine will no longer receive <keys>.` | `Assign anyway`, `Cancel` |
| The key is a joystick button | `<keys> is also joystick button <n>. In joystick mode the shortcut runs and the button does not.` | `Assign anyway`, `Cancel` |
| The keys include an Apple key | `<keys> includes Alt, which is also an Apple key. The emulated machine will see the Apple key go down too.` | `Assign anyway`, `Cancel` |
| Both a warning and another command | The warning's text, then `It is also the shortcut for <other>.` | `Move to <command>`, `Cancel` |
| A typing key | `<keys> is a key the emulated machine uses for typing. Add Ctrl or Alt.` | None |
| Reserved | `<keys> is reserved by Windows or by the menus.` | None |
| Reset would take keys back | `Resetting <command> takes <keys> back from <other>.` | `Reset`, `Cancel` |
| Search by shortcut, no match | `No command has <keys>.` | None |

### Machine keys

| Control | Text | Notes |
|---|---|---|
| Heading | `Keys for the <machine>` | The running machine's display text |
| Layout (Apple /// only) | `Apple keys:` with two choices, `Same as Apple II` and `Apple /// positions` | Neither is selected when the two keys below match neither |
| Open Apple | `Open Apple:` and a drop-down | `Left Alt`, `Right Alt`, `Menu`, and where available `Left Windows` and `Right Windows` |
| Closed Apple | `Closed Apple:` and a drop-down | The same list. Choosing the other one's key swaps them |
| Joystick button 0 | `Joystick button 0:` and a capture field | One key |
| Joystick button 1 | `Joystick button 1:` and a capture field | One key |
| Fixed keys | A list with columns `PC key` and `Apple key` | The rows of the Keyboard map dialog that can't be changed, listed below |
| Button | `Reset machine keys` | Disabled when they are the defaults |

- A machine with no Apple keys has no Apple key rows. A machine with no game port has no joystick rows.
- The fixed rows: `Backspace` with `Left arrow, the Apple's backspace`; `Arrow keys` with `Joystick, in joystick mode`; and the two Apple keys chosen, such as `Left Alt / Right Alt`, with `Buttons 0 and 1, in joystick mode`. The reset keys are in the shortcut list, so they are not repeated here.
- The bar shown in joystick mode has the chosen keys: `Using the arrow keys as a joystick. <key 0> and <key 1> are the buttons.`
- The Apple key drop-downs set the keys for the running machine's family: the Apple II line, or the Apple ///.

Messages for machine keys, in an infobar under the Reset machine keys button:

| Case | Text |
|---|---|
| Right Alt on a layout with AltGr | `On this keyboard layout, Right Alt is AltGr and also types characters.` |
| A joystick button key that can't be used | `Use one key that is not Ctrl, Alt, Shift, an arrow, Tab, Enter, Esc, F10, Menu, or a Windows key.` |
| A joystick button key that is a shortcut | `<key> is also the shortcut for <command>. In joystick mode the shortcut runs and the button does not.` |

## OK and Cancel

- Every change on the page is pending until OK. OK applies the shortcuts and machine keys at once, with no restart.
- Cancel discards them.
- The two reset buttons change the pending values only.

## Menus and tooltips

- Reset, the Reset key, and Reboot also work with Alt held while an Alt key is an Apple key. The list and the menus show each of their shortcuts once.
- A menu row shows its command's first shortcut, in the characters of the current Windows keyboard layout.
- A toolbar or status bar tooltip that includes a shortcut shows the one in effect, and no parentheses when the command has no shortcut.

## Keyboard

- Tab goes to the search box, the shortcut search field, the list, each Remove button, the capture field, the reset buttons, the infobar's buttons when shown, and every machine key control, in that order.
- In the list, the arrow keys move the selection, and typing moves to a command by its first letters. On a menu's title, Left collapses the group and Right expands it.
- Tab, Shift+Tab, Enter, and Esc are never read as a shortcut. Tab and Shift+Tab leave a capture field, and Enter and Esc are OK and Cancel, as on every page.
- Delete on a shortcut's Remove button removes that shortcut.
- A message with buttons gets the focus, on its first button. Esc is then Cancel for the message, and the window stays open.
