# Research: Keyboard Page

All findings are from `065-settings-split` at `f764e8dc4`, and from `origin/050-Apple-III` where noted. No build or run was done for this research.

## R1. Where shortcuts are today

| Part | Where | Notes |
|---|---|---|
| The keys | `IDR_ACCELERATOR` in `Casso/Casso.rc` | Loaded once by `ShellWindow` with `LoadAccelerators` |
| Matching | `ShellWindow::TranslateAcceleratorMessage`, called from the message loop in `EmulatorWindow.cpp` | Skipped while the Settings sheet, the state dialog, the Disk Inspector, a drive picker, or the debugger has the key |
| The text in menus | The `accelerator` string of each row in `s_kMenuEntries` in `EmulatorCommands.cpp`, copied to `DxuiCommand::accelerator` | Typed by hand, separate from the `.rc` table |
| Paste | `EmulatorShell::HandleHostMetaShortcut`: Ctrl+V | Not in the table. It also discards the Ctrl+V character so the machine does not get it |
| Menu letters and F10 | `HandleHostMetaShortcut` | Fixed, and out of scope |
| Tests | `UnitTest/EmuTests/AcceleratorTableTests.cpp` | Reads `Casso.rc` from disk |

The two lists are typed separately, and they disagree. The menu shows Ctrl+Shift+C for Copy text and Ctrl+Shift+1, 2, and 3 for the Eject commands, and the `.rc` table has no row for any of them. The commands themselves are routed in `WindowCommandManager`. Zoom in has three rows in the table and one text in the menu. `IDM_DEBUG_RESTART` has an empty text.

## R2. One table of defaults, in code

**Decision**: A table of default shortcuts in `CassoEmuCore` replaces the `ACCELERATORS` block in `Casso.rc`. Each row is a `DxuiKeyChord`: a key, its modifiers, and a command id. The table gains rows for Copy text and Eject drive 1, 2, and 3 (FR-009) and for Paste. It loses the Ctrl+Alt+F12 row for Reset, which R18 replaces.

`ShellWindow` builds its accelerator table from the shortcuts in effect with `CreateAcceleratorTable`, and builds it again after OK on the Keyboard page. Matching stays with `TranslateAccelerator`.

**Rationale**: `TranslateAccelerator` already handles Alt combinations, key repeat, and the modifiers exactly as today, so no shortcut changes behavior from the move. A table in code can be read by the page, the menus, and the tests. The tests no longer read a file, which the constitution requires anyway.

**Alternatives considered**:

- Match with `DxuiKeyMap::TryTranslate` in the message loop. Rejected: it would reimplement what `TranslateAccelerator` does for system keys, for no gain.
- Keep the `.rc` table for the defaults and build a second table for changes. Rejected: two sources again.

**Confirmed by reading (2026-12-28)**: `IDR_ACCELERATOR` has no row for Ctrl+Shift+C or for Ctrl+Shift+1, 2, and 3, and no other code runs a main window command from a key with Ctrl and Shift. The menus show those shortcuts and nothing runs them.

## R3. Paste joins the table

Ctrl+V is handled in `HandleHostMetaShortcut`, after the check for which part of the window has the key. An accelerator is matched before that check.

**Decision**: Paste gets a default row (Ctrl+V) and is removed from `HandleHostMetaShortcut`. A key matched by `TranslateAccelerator` produces no character message, so the discard of the Ctrl+V character is no longer needed.

**Risk**: If a text field in the main window's toolbar or status bar has the keyboard, Ctrl+V has to paste into that field, not into the machine. The first task for this part is to list the main window's text fields.

**Result (2026-12-28)**: `CassoEmuCore/Ui/Chrome` and `CassoEmuCore/Shell` have no `DxuiTextInput`, `DxuiSearchBox`, `DxuiToolbarEditBox`, or editable combo box, so Ctrl+V needs no exception.

**Owner decision (2026-12-28)**: The standard clipboard keys can't be changed. Paste's row in the table is fixed: the page doesn't list it, a saved override for it is ignored, and Ctrl+V is reserved. Ctrl+C is not a shortcut, because the machine uses it to stop a program, so copying the screen's text is Ctrl+Shift+C and can be changed.

## R4. A stable key for each command

Command ids are numbers in `resource.h`. They have collided between branches before and been renumbered, so a saved shortcut can't refer to one.

**Decision**: Each command that can have a shortcut gets a command name, such as `machine.reset` or `storage.insert1`, in the same table as its defaults. Saved shortcuts use it, the page lists it, and the search matches it (FR-003). A unit test checks that every row of `s_kMenuEntries` that is not a separator has a key, and that no key is used twice.

## R5. The shortcut model

**Decision**: `ShortcutSet` in `CassoEmuCore/Shell/Input`: for each command, the list of its shortcuts.

- `MakeDefaults ()` from the table.
- `ApplyOverrides (overrides)`: for each command in the overrides, replace its list. Then remove each of those shortcuts from any command that has it only by default. This is the rule for a later Casso whose new default matches a user's shortcut: the user's command has the keys, and the new command has no shortcut.
- `GetOverrides ()`: the commands whose lists differ from the defaults, each with its whole list. An empty list is a removed shortcut. Nothing else is saved (FR-007).
- `Assign`, `Remove`, `ResetCommand`, `ResetAll`, `FindCommand (stroke)`, `IsChanged (command)`.
- After any of these, the same keys are on at most one command: `Assign` takes them from the other command, and `GetResetConflicts` returns the conflicts so the page can ask the user before `ResetCommand` (FR-012, SC-004).

**Rationale**: Every rule in User Stories 1 through 3 is then a function of plain values with a unit test.

## R6. What can be assigned

**Decision**: `ShortcutRules::Classify (stroke, appleKeys)` returns one of:

| Result | Keys | Requirement |
|---|---|---|
| Allowed | A function key, Pause, Insert, and the like, with or without modifiers | FR-014 |
| Warning: the machine's key | Ctrl or Alt with a key the Apple keyboard has | FR-013 |
| Warning: an Apple key | Alt with any key while an Alt key is an Apple key | Edge case "A shortcut and an Apple key" |
| Rejected: a typing key | A letter, digit, punctuation, Space, Enter, Tab, Esc, Backspace, or an arrow, with Shift or with no modifier | FR-014 |
| Rejected: reserved | Alt+F4, Alt+Tab, Alt+Shift+Tab, Alt+Esc, Alt+Space, Ctrl+Esc, Ctrl+Shift+Esc, Ctrl+Alt+Del, Ctrl+Tab, Ctrl+Shift+Tab, F10, Shift+F10, Caps Lock, Num Lock, Alt with the underlined letter of a menu (F, E, M, S, V, D, and H), and anything with a Windows key | FR-015 |
| Warning: a joystick button | A key that is joystick button 0 or 1 | Edge case "Joystick mode" |
| Not a shortcut | Ctrl, Alt, Shift, or a Windows key alone | |

Whether the Apple keyboard has a key comes from `AppleKeyMapping` and the character keys.

## R7. Text for a shortcut

`DxuiKeyMap::GetKeyName` has fixed English text for each key and is private. The spec's edge case requires the characters printed on the current Windows layout's keys.

**Decision**: `ShortcutText` in `CassoEmuCore/Shell/Input`.

- `Format (stroke, keyNameFn)` for menus and the page. The shell passes a function that uses `MapVirtualKeyW (MAPVK_VK_TO_CHAR)` for character keys and fixed text for the rest. Tests pass a fake.
- `ToSaved (stroke)` and `TryParseSaved (text, stroke)` for `UserPrefs.json`: fixed tokens that do not depend on the layout, such as `Ctrl+Alt+F12` and `Ctrl+OemComma`. An entry that can't be parsed is ignored (edge case).

Each menu row shows its command's first shortcut, as Zoom in does today. The page shows all of them.

## R8. Menu rows and tooltips

**Decision**: The `accelerator` strings are removed from `s_kMenuEntries`. `EmulatorCommands` sets each `DxuiCommand::accelerator` from the shortcuts in effect at startup and after OK on the page. Menus and toolbar tooltips read the command, so they follow (FR-008).

Other text with a key in it:

- `Machine configuration (Ctrl+Shift+,)`, the status bar tooltip from spec 065, is built from the command's shortcut.
- `KeyboardMapText` is removed with the dialog (R13).
- `EmulatorCommands::EmitParityMarkdown` writes the default shortcut from the table.
- `Power-cycle the <machine> (Ctrl+click)` is a mouse action and stays.

A search of `CassoEmuCore` for shortcuts in UI text, without the debugger, the Disk Inspector, and Casso Explorer, found only these (2026-12-28).

## R9. Saved data

`GlobalUserPrefs` gains two objects in `UserPrefs.json`:

```json
"shortcuts": { "machine.reset": ["Ctrl+F12"], "view.zoomIn": [] },
"machineKeys": {
    "appleII": { "open": "LeftAlt", "closed": "RightAlt" },
    "apple3":  { "open": "LeftAlt", "closed": "RightAlt" },
    "joystickButtons": ["X", "Z"]
}
```

`shortcuts` has only the commands that differ from the defaults. `machineKeys` is written only when it differs from the defaults. A command key that no longer exists is ignored.

Both are written only at OK, from staged copies in the page's state. They are not in spec 065's list of fields edited before OK.

## R10. Reading a new shortcut on the page

`DxuiKeyRouter::ProcessDialogMessage` takes Tab, Enter, and Esc for the sheet before a control gets them. The main window's accelerators are already skipped while the Settings sheet is active.

**Decision**: `ShortcutCaptureField`, a control in `CassoEmuCore/Ui/Settings`. While it has the keyboard, it shows the keys of each key-down it receives and reports them to the page. It never receives Tab, Enter, or Esc, which the sheet takes: Tab leaves the field, and Enter and Esc are OK and Cancel (FR-027). Those keys alone are rejected by R6 anyway. Nothing it receives reaches the main window, so no command runs and the machine gets nothing (FR-016).

**To confirm in the tree**: that a control in a property sheet page receives key-downs with Ctrl and Alt, including the system-key messages for Alt combinations, and Ctrl+Tab. If the sheet uses Ctrl+Tab to change tabs, Ctrl+Tab is added to the reserved keys in R6.

**Result (2026-12-28)**: Ctrl+Tab and Ctrl+Shift+Tab change the sheet's tab before a control gets them, so they are in R6. Tab, Enter, and Esc go to the focused control first, and to the sheet when the control returns false. The capture field returns false for them alone, and reads Enter with Ctrl or Alt, since Alt+Enter is the default for Full screen. The other keys, with any modifiers, go to the focused control first.

## R11. Machine keys today

| Key | Where it is read | Value today |
|---|---|---|
| Open Apple, Closed Apple | `ShellInput::ApplyAppleModifierKeys`, the fire key read in `ShellInput.cpp`, and `EmulatorShell::RequestReset` | `VK_LMENU`, `VK_RMENU`, written in each place |
| Joystick buttons | `s_kJoystickButton0Vk` and `s_kJoystickButton1Vk` in `EmulatorShellInternal.h` | X and Z |
| Fixed keys | `KeyboardMapText::BuildBody` | Backspace, F12, Ctrl+F12, the arrows in joystick mode |

**Decision**: `MachineKeys` in `CassoEmuCore/Shell/Input`: the choices in effect, and `IsOpenAppleDown (keyStateFn)`, `IsClosedAppleDown (keyStateFn)`, `GetJoystickButtonVk (button)`, and `IsAppleKeyVk (vk)`. The three places above call it. A unit test of each of the three with a fake key state covers FR-022.

A joystick button can be any single key that is not a modifier, an arrow, Tab, Enter, Esc, Menu, or a Windows key. It is read with the capture field in a mode that takes one key with no modifiers. When the key is also a shortcut, the page warns that the shortcut runs in place of the button.

## R12. Windows keys and the Menu key

On this branch nothing can take a Windows key before Windows does. `origin/050-Apple-III` has `Apple3KeyFilter` and `Win32Apple3KeyHook`: a low-level keyboard hook on a separate thread that passes the left Windows key to the window when the user turned that on, and only while Casso is in front. Its saved flag is `GlobalUserPrefs::apple3KeysAtLeft`.

**Decision**:

- The choice type has all five keys from FR-019. `MachineKeys::IsChoiceAvailable` returns false for the two Windows keys until the hook is in the tree, and the lists on the page have only the available keys.
- Left Alt, Right Alt, and Menu are built on this branch. The Menu key's context menu message is discarded in the main window while Menu is an Apple key. This needed no code: the main window handles the Menu key's key-down and key-up, and Windows sends a context menu message only for a key-up that is not handled.
- User Story 5, the Windows keys, and the move of `apple3KeysAtLeft` (FR-021, FR-023, FR-026's saved choice) are a last phase done on the branch where this feature and 050 are combined. There, `Apple3KeyFilter` takes the set of keys in use as Apple keys from `MachineKeys`, in place of its one flag.

**Rationale**: Building a second hook here would be a copy of 050's code that the merge would then have to remove.

The spec's Dependencies section already has this split.

## R13. Removing the Keyboard map dialog

`WindowCommandManager::OnHelpCommand` builds the dialog from `KeyboardMapText::BuildBody` for `IDM_HELP_KEYMAP`.

**Decision**: `IDM_HELP_KEYMAP` calls `ShellSettings::OpenSettings (SettingsTab::KeyboardMachineKeys)`, which selects the Keyboard tab and scrolls the machine keys into view (FR-025). `KeyboardMapText` and its tests are removed. Its rule that a key the machine doesn't have is never listed moves to `MachineKeyRows::Build (machine)`, which returns the rows the page shows, with the tests moved to it (FR-017, SC-005).

`SettingsTab` is `None`, `Keyboard`, `KeyboardMachineKeys`. With `None` an open window's tab is not changed, as with `MachineConfigTab` in spec 065.

## R14. The page

`KeyboardPage` and `KeyboardPageState` in `CassoEmuCore/Ui/Settings`, after Screenshots in `SettingsSheet`. The state has the staged `ShortcutSet` and `MachineKeys`, the filter, and the selection, and is tested without a window. The layout is in [contracts/ui-contract.md](contracts/ui-contract.md).

- The command list is a `DxuiListView` with a collapsible group for each menu and a row for each command, built from `EmulatorCommands::GetMenuEntries` and the commands that are on no menu.
- The filter is a `DxuiSearchBox`. Its text is matched as a substring of each command's label and command name, without case, in `KeyboardPageState`, so the match has a unit test. A `ShortcutCaptureField` beside it reads a shortcut and lists the command that has it (FR-003).
- Conflicts and warnings are shown in an infobar on the page with its buttons, not in a message box.
- The page is taller than the window, so it is in a `DxuiScrollPanel`, as other long pages are.

`SettingsApplyController` commits the staged shortcuts and machine keys at OK: it writes the two objects to the preferences, has `ShellWindow` rebuild the accelerator table, has `EmulatorCommands` set the commands' text, and has `ShellInput` take the new machine keys. Cancel discards the staged copies.

## R15. The machine keys follow the running machine

The page shows the running machine's keys (FR-017). `SettingsSheet` already gets a call after a machine switch (spec 065, for the Theme preview). The same call has the page rebuild its machine key rows. Staged choices for the other machine family stay, because the state has both.

## R16. Right Alt and AltGr

On a layout with AltGr, Windows reports Right Alt as Ctrl and Alt together, and it produces characters.

**Decision**: `IKeyboardLayoutInfo::HasAltGr ()`, implemented by checking whether any key of the current layout produces a character with Ctrl and Alt. The page shows a warning when Right Alt is chosen for an Apple key and it returns true. Tests fake it.

The same report made a typed character run a shortcut: AltGr+P, the apostrophe on the Slovak layout, arrived as Ctrl+Alt+P and turned the machine's power off and on. **Decision**: `ShortcutRules::IsAltGrTyping` returns true for a key pressed with Ctrl and Right Alt that has a character only with AltGr (`IKeyboardLayoutInfo::HasAltGrCharacter`), and `ShellWindow` doesn't match that key with a shortcut.

## R17. Tests

- New: `ShortcutTableTests`, `ShortcutSetTests`, `ShortcutRulesTests`, `ShortcutTextTests`, `MachineKeysTests`, `MachineKeyRowsTests`, `ShortcutCaptureFieldTests`, `KeyboardPageStateTests`, `KeyboardPageTests` (the controls built for a machine and their focus order, as the other pages' test classes have), and tests of the two preference objects in the `GlobalUserPrefs` tests.
- Changed: `AcceleratorTableTests` reads the table in code. `ChromeCommandRoutingTests` covers `IDM_HELP_KEYMAP`. The menu tests cover the text of a changed shortcut.
- Removed with the dialog: `KeyboardMapTextTests`, after its cases move to `MachineKeyRowsTests`.
- On screen: the quickstart, including the whole page from the keyboard.

## R18. Resets with an Apple key held

`TranslateAccelerator` matches the modifiers exactly. Alt is the Apple key, so Open Apple with Ctrl+F12 arrives as Ctrl+Alt+F12. Today's table has a second row for Reset, Ctrl+Alt+F12, for that reason, and `EmulatorShell::RequestReset` then reads which Apple keys are down. A user who moved Reset to other keys would lose the reset with an Apple key held, and the list would show Reset with two shortcuts where the user sees one.

**Decision**: The defaults have one stroke for Reset, Ctrl+F12. When `ShellWindow` builds the accelerator table, and an Alt key is an Apple key for the running machine, each stroke of Reset, the Reset key, and Reboot that has no Alt gets a second row with Alt added. The row is left out when another command has those keys. The table is built again when the machine keys change or the machine is switched. The page and the menus never list the added rows (FR-028).

**Rationale**: The reset with an Apple key held then follows the user's keys and the user's Apple keys. With Menu as the only Apple key in use, no row is added, because Menu is not a modifier and the plain stroke already matches.

**Consequence**: The Reset key (F12) also works with an Alt key held, which it does not today. `RequestReset` already handles the Apple keys for it.

## R19. On-screen checks (2026-12-28)

Quickstart sections 1 through 4 and 6 were done in the Debug build with posted keys, on an Apple //e, an Apple //e Enhanced, an Apple //c, an Apple ][ plus, and an Apple ][.

- SC-001: one change of a shortcut, from opening Settings to OK with the keyboard, took 7.5 seconds by script. The goal is under 30.
- Three defects were found and fixed: the heading had the previous machine's text after a machine switch; a reset button was drawn with a focus border after it was disabled; and Shift+Tab from the command list had one stop more than Tab, on the list's header.
- Not checked on screen, because they need real key presses or the clipboard: a reset with an Apple key down, a joystick button in a game, Copy text, and Paste. Unit tests check the first two at the points where the keys are read.
- Section 7 was done from the layouts' tables instead of with a second layout installed. Shortcuts are matched by virtual key code, not by scan code, so a shortcut with a letter or a digit is on the key with that character on each of the layouts that come with Windows. Some layouts have no key for `OemPlus` (Bulgarian, Latvian, Slovak, Spanish Variation, Swiss French, Swiss German, and Turkish Q) or for `OemMinus` (French Legacy, Central Atlas Tamazight, and Wolof), so Zoom in and Zoom out need the number pad there, or a new shortcut. The menu text is set again when the Windows layout changes.
