# Quickstart: Checking the Keyboard Page

A developer build stores its data in `CassoData\` at the repo root. Run `scripts/FetchRoms.ps1` first in a new worktree.

## Build and unit tests

```powershell
scripts/Build.ps1 -Configuration Debug -Platform x64
```

```powershell
scripts/RunTests.ps1 -Filter ShortcutSet
```

Run it once for each of these filters: `ShortcutSet`, `ShortcutRules`, `ShortcutText`, `MachineKeys`, `MachineKeyRows`, `KeyboardPageState`, `AcceleratorTable`, `GlobalUserPrefs`, `ChromeCommandRouting`.

Expected: every suite passes.

## On screen

Launch the Debug build with `CASSO_PROFILE_DIR` set to a scratch folder.

### 0. Before any change (once, at the start of the work)

On the build this branch started from, press Ctrl+Shift+C with text on the Apple's screen, and Ctrl+Shift+1 with a disk in drive 1. Write in research R2 whether each did anything.

### 1. Change a shortcut (User Story 1)

1. Ctrl+, then the Keyboard tab. The list has every command of every menu, under its menu, and the Reset key under Other.
2. Select Reset, press Ctrl+Alt+Z in the capture field. The row shows it and the machine is not reset.
3. OK. Ctrl+Alt+Z resets. The Machine menu shows the first shortcut for Reset.
4. Remove Ctrl+F12 from Reset, OK. Ctrl+F12 no longer resets, with or without an Alt key held, and the menu row shows Ctrl+Alt+Z.
5. Give Reset the shortcut Ctrl+F9, OK. On an Apple //e, hold Left Alt and press Ctrl+F9: the machine reboots, as Open Apple-Control-Reset does. The list shows Ctrl+F9 once.
6. Change a shortcut, Cancel, and check that the old keys work.
7. Remove one of Zoom in's shortcuts. The others work.
8. Close Casso and start it. The changes are in effect.
9. Ctrl+Shift+C copies the screen's text. Ctrl+Shift+1 ejects drive 1. Ctrl+V pastes.
10. Collapse a menu's group with the mouse, and with Left on its title. Type `RESET` in the search box: every group is open. Clear it: the group is collapsed again.
11. Press a shortcut in the shortcut search field. The list has its command. Press Tab: the list has every command, with that one selected.

### 2. Defaults (User Story 2)

1. Change three commands. Each has the changed mark.
2. Reset one. Only that one changes.
3. Reset all, then Cancel. The three changes are in effect.
4. Reset all, then OK. Compare the list with a new profile folder.
5. Give Reset's default to another command, then reset Reset. The page asks before taking the keys back.

### 3. Conflicts and warnings (User Story 3)

| Press | Expected |
|---|---|
| Ctrl+Alt+P for Pause | The message for Power cycle. Move takes it from Power cycle |
| Ctrl+C | The warning for a machine key. Assign anyway assigns it |
| Alt+Z | The warning for an Apple key |
| Z, Shift+Z, 5, Space, Left arrow | Rejected as a typing key |
| Alt+F4, F10, Ctrl+V, a Windows key with a letter | Rejected as reserved |
| F9, Pause, Ctrl+F9 | Assigned with no message |
| The key that is joystick button 0, after section 4 step 5 | The warning for a joystick button |

### 4. Machine keys (User Story 4)

1. F1 on an Apple //e. Settings opens on Keyboard with the machine keys in view. Compare the rows with the Keyboard map dialog of the starting build.
2. F1 on an Apple ][+. There are no Apple key rows.
3. Set Closed Apple to Menu, OK. Hold Menu and press Ctrl+F12: the machine runs its self test. No context menu opens.
4. Set Closed Apple to Left Alt. Open Apple becomes the key Closed Apple had.
5. Set joystick button 0 to a function key, OK, and check the button in a game in joystick mode. Try Menu for it: the page shows the reason it can't be used. Try a key that is a shortcut: the page warns.
6. With the page open, switch to another machine from the status bar. The machine key rows change.
7. Reset machine keys. The shortcuts are not changed.

### 5. Apple /// (User Story 5, on the branch combined with `050-Apple-III`)

1. A new profile on an Apple ///: Left Alt and Right Alt, and `Same as Apple II` selected.
2. Pick `Apple /// positions`, OK. Left Windows is Open Apple and the Start menu does not open while Casso is in front. With another program in front, the Windows key works.
3. Switch to an Apple //e. Its Apple keys are the Apple II line's.
4. A profile saved with spec 050's check box on: `Apple /// positions` is selected.

### 6. Keyboard only

Do sections 1 through 4 without the mouse. Tab forward and back through the whole page. Leave each capture field with Tab and with Shift+Tab. Enter and Esc act as OK and Cancel there, as on every page.

### 7. Layout

Switch Windows to a layout with different punctuation, such as German. The menu and the page show the characters on that layout's keys, and each shortcut works when the keys shown for it are pressed. A character typed with AltGr, such as the one on AltGr+P with the Slovak layout, doesn't run a shortcut.
