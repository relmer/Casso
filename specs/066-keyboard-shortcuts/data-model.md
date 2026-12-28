# Data Model: Keyboard Page

## ShortcutCommand

A row of the defaults table, one for each command that can have a shortcut.

| Field | Type | Meaning |
|---|---|---|
| `commandId` | `WORD` | The `IDM_` id. Not saved |
| `name` | text | The command name, such as `machine.reset`: lower-case menu, a period, and the command in camel case. Shown on the page, matched by the search, and saved. Never changed once released |
| `menu` | `MainMenuId` or none | The menu the command is on. None for the Reset key |
| `label` | text | The menu row's text without `&` and `...`, or fixed text for a command on no menu |
| `defaults` | list of `DxuiKeyStroke` | Zero or more |
| `isFixed` | yes or no | Whether the shortcuts can't be changed. Only Paste's can't. The page doesn't list a fixed command, and its strokes are reserved |

Rules:

- Every row of `s_kMenuEntries` that is not a separator has a `ShortcutCommand`.
- No `name` is used twice. No default stroke is on two commands.

## ShortcutSet

For each command, the list of its strokes, in the order they were added.

| Operation | Result |
|---|---|
| `MakeDefaults ()` | Every command has its defaults |
| `ApplyOverrides (overrides)` | Each command in `overrides` has that list, except a fixed command and a fixed command's strokes, which are ignored. A stroke in an override is removed from every command that is not in `overrides` |
| `GetOverrides ()` | Each command whose list differs from its defaults, with its whole list |
| `FindCommand (stroke)` | The command that has the stroke, or none |
| `Assign (command, stroke)` | The stroke is added to `command` and removed from the command that had it |
| `Remove (command, stroke)` | The stroke is removed |
| `GetResetConflicts (command)` | The defaults of `command` that another command has now |
| `ResetCommand (command)` | `command` has its defaults. Each of those strokes is removed from the command that had it |
| `ResetAll ()` | The same as `MakeDefaults ()` |
| `IsChanged (command)` | Whether the list differs from the defaults |

Invariant: a stroke is on at most one command (SC-004).

## Saved shortcuts

`GlobalUserPrefs::shortcuts`: a map from `ShortcutCommand::name` to a list of saved stroke text. It is the result of `GetOverrides ()`.

| Case on load | Result |
|---|---|
| A name with no command | Ignored |
| Stroke text that can't be parsed | That stroke is ignored. The command's other strokes are used |
| Every stroke of a command can't be parsed | The command has its defaults |
| The same stroke on two commands | The first in table order has it |

Saved stroke text: modifiers in the order Ctrl, Alt, Shift, then a fixed token for the key, joined with `+`. Examples: `Ctrl+F12`, `Ctrl+Alt+P`, `Ctrl+Shift+OemComma`, `Pause`.

## ShortcutVerdict

The result of `ShortcutRules::Classify`: `Allowed`, `WarnMachineKey`, `WarnAppleKey`, `WarnJoystickButton`, `RejectTypingKey`, `RejectReserved`, `NotAShortcut`. `Classify` takes the stroke and a `ShortcutContext`: whether an Alt key is an Apple key, and the two joystick button keys. The table of keys for each is in research R6.

## Added Alt rows

Rows of the accelerator table that are in no `ShortcutSet` (research R18). `ShellWindow`'s conversion adds, for each stroke of Reset, the Reset key, and Reboot that has no Alt, the same stroke with Alt, when both are true:

- an Alt key is an Apple key for the running machine;
- no command in the set has the stroke with Alt.

## AppleKeyChoice

`LeftAlt`, `RightAlt`, `LeftWindows`, `RightWindows`, `Menu`. Saved as that text.

## MachineKeys

| Field | Type | Default |
|---|---|---|
| `appleII.open`, `appleII.closed` | `AppleKeyChoice` | `LeftAlt`, `RightAlt` |
| `apple3.open`, `apple3.closed` | `AppleKeyChoice` | `LeftAlt`, `RightAlt` |
| `joystickButtons[2]` | virtual key | X, Z |

Rules:

- In a pair, `open` and `closed` differ. Choosing the other one's key swaps them (FR-019).
- A choice that `IsChoiceAvailable` returns false for is not offered. A saved choice that is not available is read as the default.
- A joystick button is one key with no modifiers, and not a modifier, an arrow, Tab, Enter, Esc, F10, Menu, or a Windows key. The two buttons differ. Choosing the other one's key swaps them.
- A joystick button key that is also a shortcut is allowed, with a warning on the page.
- The pair in effect is `apple3` on an Apple /// and `appleII` on every other machine with Apple keys (FR-020).

## Apple key layouts (Apple /// only)

| Layout | `apple3.open` | `apple3.closed` |
|---|---|---|
| Same as Apple II | `LeftAlt` | `RightAlt` |
| Apple /// positions | `LeftWindows` | `LeftAlt` |

The selected layout is derived: whichever row matches the pair, or neither when the user chose keys one at a time. A saved `apple3KeysAtLeft` of true from spec 050 is read as the second row when `machineKeys.apple3` is not saved, and is not written again (FR-026).

## MachineKeyRow

A row of the fixed keys list on the page. The keys that can be changed have controls instead.

| Field | Meaning |
|---|---|
| `pcKey` | Text of the PC key |
| `appleKey` | Text of the machine's key or action |

`MachineKeyRows::Build (machine, machineKeys)` returns the rows for a machine. One with no game port has no joystick rows (FR-017). The reset keys have no row, since they are commands in the shortcut list.

## KeyboardPageState

| Field | Meaning |
|---|---|
| `shortcuts` | The staged `ShortcutSet` |
| `machineKeys` | The staged `MachineKeys` |
| `filterText`, `filterStroke` | The filter in effect: text, a stroke, or neither. Text matches a command when it is a substring of the label or of `name`, compared without case. A menu's group is listed when one of its commands is |
| `selectedCommand` | The command whose shortcuts are shown below the list |
| `pendingAssign` | A stroke waiting for the user's answer to a conflict or warning, with its verdict and the command that has it |

State changes for a stroke read by the capture field with a command selected:

| Verdict and conflict | Result |
|---|---|
| Rejected or not a shortcut | Nothing is staged. The reason is shown |
| Allowed, no other command has it | Assigned |
| Allowed, another command has it | `pendingAssign` is set. Move assigns it. Cancel clears it |
| A warning, no other command has it | `pendingAssign` is set. Assign anyway assigns it. Cancel clears it |
| A warning, and another command has it | One question with both facts. Move assigns it |

## SettingsTab

`None`, `Keyboard`, `KeyboardMachineKeys`. An argument of `ShellSettings::SelectSettingsTab`, which `SettingsWindowOpener` calls for `IDM_HELP_KEYMAP`.
