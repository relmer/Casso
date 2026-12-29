# Feature Specification: Keyboard Page

**Feature Branch**: `065-settings-split`

**Created**: 2026-12-27

**Status**: Draft

**Input**: User description: "Add a keyboard shortcut customization page to Settings. This would let the user define their own keys for common keyboard shortcuts, like reset, reboot, etc. All the menu commands. They should also be able to reset that back to defaults. There may be a difference in keystrokes that are supported, or defaults that are available, for certain machines, like the Apple III's positioning of the open and closed apple keys. That might need one default that is the same as Apple II (left/right Alt), and a different default that's where those keys will be positioned on an Apple III (LWin, L Alt)."

## Overview

Casso's shortcuts are fixed. This feature adds a Keyboard tab to the Settings window with two parts:

- **Shortcuts**: every menu command and its shortcut keys, the same on every machine. The user can change, remove, add, and reset them.
- **Machine keys**: the PC keys used as the running machine's Apple keys and joystick buttons, and a list of the keys that are fixed, such as Backspace for the left arrow.

The tab replaces the Keyboard map dialog. It also replaces the check box that spec 050 added to that dialog for the Apple ///'s Apple keys.

## Terms

- **Shortcut**: a key, with or without Ctrl, Alt, and Shift, that runs a Casso command.
- **Machine key**: a PC key used as a key or button on the emulated machine.
- **Default**: the shortcut or machine key Casso ships with.
- **Apple key layout**: a pair of defaults for Open Apple and Closed Apple. The Apple /// has two to choose from.

## Clarifications

### Session 2026-12-27

- Q: Does the page replace spec 050's check box in the Keyboard map dialog? → A: Yes.
- Q: Does it replace the Keyboard map dialog? → A: Yes.
- Q: Are the machine keys on the Keyboard tab in Settings or in Machine configuration? → A: On the Keyboard tab in Settings, with the shortcuts.
- Q: Which windows' commands does the tab cover? → A: The main emulator window only. The debugger, Disk Inspector, and Casso Explorer are out of scope.
- Q: Are the Apple keys picked from a fixed list or can any key be assigned? → A: A fixed list: Left Alt, Right Alt, Left Windows, Right Windows, and Menu.
- Q: Does this feature make the menu shortcuts that have no handler work (Copy text, Eject drive 1 to 3)? → A: Yes, after confirming in a running Casso that they don't work today.
- Q: Can the joystick direction keys be changed? → A: No. Directions stay on the arrow keys, and only the two buttons can be changed.
- Q: Can a command be found by its command name, such as `machine.reset`? → A: Yes. The search matches any part of the name or the text, with upper and lower case the same, as in Visual Studio.
- Q: Which branch is this built on? → A: `047-serial-connectivity`, on the same branch as spec 065.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Change a command's shortcut (Priority: P1)

A user keeps pressing Ctrl+F12 by accident. They open Settings, go to the Keyboard tab, and select Reset in the list of commands. They press the new keys, see them appear beside the command, and click OK. The new keys reset the machine, the old ones don't, and the Machine menu shows the new keys.

**Why this priority**: This is the feature. Everything else supports it.

**Independent Test**: Change the shortcut of one command from each menu, click OK, and check that the new keys work, the old ones don't, and the menu, tooltips, and page all show the new keys. Restart Casso and check again.

**Acceptance Scenarios**:

1. **Given** the Keyboard tab, **When** the user looks at the list, **Then** it contains every command in Casso's menus, grouped by menu, including those with no shortcut.
2. **Given** a command is selected, **When** the user presses Ctrl+Alt+Z to assign it, **Then** the page shows "Ctrl+Alt+Z" for the command and nothing runs.
3. **Given** a changed shortcut, **When** the user clicks OK, **Then** the new keys work right away, and every menu row and tooltip for the command shows them.
4. **Given** a changed shortcut, **When** the user clicks Cancel, **Then** the old keys work and the change is discarded.
5. **Given** a command with a shortcut, **When** the user removes the shortcut and clicks OK, **Then** those keys go to the emulated machine, and the menu row is blank where the shortcut was.
6. **Given** a command with two shortcuts, such as Zoom in, **When** the user removes one, **Then** the other one works.

---

### User Story 2 - Go back to the defaults (Priority: P1)

A user has changed several shortcuts and wants one of them back. They select the command and reset it. Later they reset everything with one button.

**Why this priority**: The user asked for it, and it makes experimenting safe.

**Independent Test**: Change several shortcuts, reset one, and check that only that one changed. Then reset all and compare the list with a new installation.

**Acceptance Scenarios**:

1. **Given** a changed shortcut, **When** the user looks at the list, **Then** the command is marked as changed.
2. **Given** several changed shortcuts, **When** the user resets one command, **Then** only that command returns to its default.
3. **Given** several changed shortcuts, **When** the user resets all of them and clicks OK, **Then** every shortcut is the default.
4. **Given** the user reset all shortcuts, **When** they click Cancel, **Then** their changed shortcuts are in effect.
5. **Given** a default that the user has given to another command, **When** they reset the first command, **Then** the page reports the conflict the same way it does for a typed shortcut.

---

### User Story 3 - Find out about a conflict before it causes trouble (Priority: P1)

A user presses Ctrl+Alt+P for Pause. The page reports that Power cycle already uses those keys and offers to move them. Another user presses Ctrl+C. The page warns that the emulated machine will no longer receive Ctrl+C, which BASIC programs need, and lets the user go ahead or pick something else.

**Why this priority**: Without it, a user can lose a command, or a key their software needs, without knowing why.

**Independent Test**: Try to assign a shortcut from each group in FR-012 to FR-015 and check that the page allows, warns about, or rejects it as specified.

**Acceptance Scenarios**:

1. **Given** keys that another command uses, **When** the user presses them, **Then** the page shows which command uses them, and the user chooses whether to move them.
2. **Given** the user moves the keys, **When** they look at the other command, **Then** those keys are gone from it, and its other shortcuts remain.
3. **Given** keys the emulated machine can receive, such as Ctrl+C, **When** the user presses them, **Then** the page warns that the machine will no longer receive them and allows it.
4. **Given** a plain letter, digit, or punctuation key, **When** the user presses it, **Then** the key is not assigned, and the page shows the reason.
5. **Given** keys that Windows or the menus need, such as Alt+F4 or F10, **When** the user presses them, **Then** the keys are not assigned, and the page shows the reason.

---

### User Story 4 - See and change the machine's keys (Priority: P2)

A user running an Apple //e presses F1 to find the Open Apple key. Settings opens on the Keyboard tab at the machine keys. It shows Left Alt for Open Apple and Right Alt for Closed Apple. Their keyboard has no right Alt, so they pick another key for Closed Apple.

**Why this priority**: It replaces the Keyboard map dialog, so the information in that dialog must be here before the dialog is removed.

**Independent Test**: On each machine, press F1 and compare the machine keys with the list in the Keyboard map dialog. Change each one that can be changed and check it in the emulated machine.

**Acceptance Scenarios**:

1. **Given** any machine, **When** the user presses F1 or picks Help > Keyboard map, **Then** Settings opens on the Keyboard tab with the machine keys in view.
2. **Given** an Apple //e is running, **When** the user looks at the machine keys, **Then** they include Open Apple, Closed Apple, and the joystick buttons, which can be changed, and the fixed keys, which can't.
3. **Given** an Apple ][+ is running, **When** the user looks at the machine keys, **Then** there are no Apple keys.
4. **Given** the user picks a different key for Closed Apple and clicks OK, **When** they hold that key and press Ctrl+F12, **Then** the machine performs Closed Apple-Control-Reset.
5. **Given** the user picks the key that Open Apple already uses for Closed Apple, **When** they look at the page, **Then** the two keys have been swapped.

---

### User Story 5 - Put the Apple ///'s Apple keys where they were (Priority: P2)

An Apple /// has both Apple keys at the left of the space bar. A user running one picks the "Apple /// positions" layout, and Left Windows becomes Open Apple and Left Alt becomes Closed Apple. Someone who also uses an Apple //e and wants the same keys on both leaves the "Same as Apple II" layout selected.

**Why this priority**: It replaces a check box that exists only on the `050-Apple-III` branch, so it matters when that branch and this feature are combined.

**Independent Test**: On an Apple ///, pick each layout and check both Apple keys in the emulated machine. Then switch to an Apple //e and check that its Apple keys are the ones chosen for it.

**Acceptance Scenarios**:

1. **Given** an Apple /// that has never been changed, **When** the user looks at its Apple keys, **Then** they are Left Alt and Right Alt, the same as on an Apple //e.
2. **Given** an Apple ///, **When** the user picks the Apple /// positions, **Then** Open Apple is Left Windows and Closed Apple is Left Alt.
3. **Given** Left Windows is Open Apple and Casso is in front, **When** the user presses Left Windows, **Then** the machine receives Open Apple and the Start menu does not open.
4. **Given** either layout was picked on the Apple ///, **When** the user switches to an Apple //e, **Then** the //e's Apple keys are the ones chosen for the Apple II line.
5. **Given** the check box from spec 050 was on, **When** the user first runs a Casso with this page, **Then** the Apple /// positions are selected.

---

### Edge Cases

- **A shortcut for a command the machine can't use.** Insert drive 3 has a shortcut on a machine with two drives. The shortcut stays assigned to it and does nothing, as today.
- **A shortcut and an Apple key.** Alt is an Apple key, so Alt with a letter is also Open Apple with that letter. The page warns, as for Ctrl+C.
- **A shortcut that uses the reset key.** The machine's Reset key, F12, is in the list as a command even though it is on no menu.
- **A changed shortcut for the Keyboard map command.** F1 can be reassigned. Help > Keyboard map opens the page either way.
- **Pressing keys while the page is waiting for a shortcut.** No command runs, and Tab, Enter, and Esc work the way they do on any page, so the keyboard alone can leave the field.
- **Saved shortcuts that can't be read, or for a command that no longer exists.** Each unreadable entry is ignored, and the default is used for that command. The rest are used.
- **A later Casso has a new default that conflicts with the user's shortcut.** The user's shortcut is used, and the new command has no shortcut until the user assigns one.
- **A different Windows keyboard layout.** Shortcuts are shown by the characters printed on the current layout's keys.
- **Right Alt on layouts with AltGr.** Right Alt produces characters there. The page warns when it is picked for an Apple key on such a layout. Windows reports AltGr as Ctrl and Alt together, and a character typed with AltGr doesn't run a shortcut.
- **Joystick mode.** Shortcuts take priority over the joystick keys, as today. The page warns when a joystick button's key is also a shortcut, whichever of the two the user is setting.
- **A joystick button on an Apple key.** Menu and the Windows keys can't be joystick buttons, because they can be Apple keys.
- **The page is open and the machine is switched.** The machine keys change to the new machine's.

## Requirements *(mandatory)*

### Functional Requirements

**The list of shortcuts**

- **FR-001**: Settings MUST have a Keyboard tab that lists every command in Casso's menus except Paste, grouped by menu in menu order, with its shortcuts or a blank. The user MUST be able to collapse each menu's group.
- **FR-002**: The list MUST also include the shortcut commands that are on no menu, such as the Reset key.
- **FR-003**: The user MUST be able to find a command by typing part of its text or of its command name, or by pressing a shortcut. Each command has a command name, such as `machine.reset`, shown in the list. The typed text matches anywhere in the text or the name, and upper and lower case are the same, as in Visual Studio's keyboard options.
- **FR-004**: A command MAY have more than one shortcut. The user MUST be able to add and remove each one.
- **FR-005**: Shortcuts MUST be the same on every machine.
- **FR-029**: Paste MUST always be Ctrl+V, as in other Windows programs. It is not in the list, and Ctrl+V MUST be rejected for any other command.
- **FR-006**: Changes MUST take effect on OK, without a restart, and Cancel MUST discard them.
- **FR-007**: Changed shortcuts MUST be saved and used the next time Casso starts. Only the differences from the defaults are saved, so when a later Casso has a different default for a command the user never changed, the new default is used.
- **FR-008**: Every menu row, tooltip, and message that shows a shortcut MUST show the one in effect.
- **FR-009**: Every default shortcut shown in a menu MUST work. Copy text (Ctrl+Shift+C) and Eject drive 1, 2, and 3 (Ctrl+Shift+1, 2, and 3) are shown today, but no code was found that runs them.

**Defaults**

- **FR-010**: The list MUST mark each command whose shortcuts differ from the defaults.
- **FR-011**: The user MUST be able to reset one command, and to reset all shortcuts at once. Both are pending until OK.

**What can be assigned**

- **FR-012**: Keys used by another command MUST be reported with that command's text. The user chooses whether to move them, and the same keys MUST NOT run two commands.
- **FR-013**: Keys that the emulated machine would otherwise receive, meaning Ctrl or Alt with a key it has, MUST be allowed after a warning.
- **FR-014**: Letters, digits, punctuation, Space, Enter, Tab, Esc, Backspace, and the arrow keys MUST be rejected without Ctrl or Alt, with the reason. Function keys, Pause, and similar keys that the machine doesn't have are allowed alone.
- **FR-015**: Keys that Windows or the menus reserve MUST be rejected with the reason: Alt+F4, Alt+Tab, Alt+Esc, Alt+Space, Ctrl+Esc, Ctrl+Alt+Del, F10, and anything with the Windows key.
- **FR-016**: While the page is waiting for a shortcut, the keys pressed MUST NOT run a command or be sent to the emulated machine.

**Machine keys**

- **FR-017**: The tab MUST show the running machine's keys: every key in today's Keyboard map dialog for that machine, and only keys that the machine has.
- **FR-018**: The user MUST be able to choose the PC keys for Open Apple, Closed Apple, and joystick buttons 0 and 1. The other keys MUST be shown as fixed.
- **FR-019**: Open Apple and Closed Apple MUST each be chosen from a list: Left Alt, Right Alt, Left Windows, Right Windows, and Menu. Picking a key the other one uses MUST swap them.
- **FR-020**: Apple key choices MUST be saved separately for the Apple II line and the Apple ///. The joystick buttons are the same for every machine.
- **FR-021**: On the Apple ///, the tab MUST offer two Apple key layouts: "Same as Apple II" (Left Alt and Right Alt), which is the default, and "Apple /// positions" (Left Windows and Left Alt).
- **FR-022**: The chosen Apple keys MUST be used everywhere the Apple keys matter: typing, the joystick buttons they share on the Apple II line, and the resets with an Apple key held.
- **FR-028**: While an Alt key is an Apple key, the shortcuts for Reset, the Reset key, and Reboot MUST also work with Alt held, so a reset with an Apple key held works whatever keys the user chose. The list shows each of those shortcuts once, without the Alt form. The Alt form is not added when another command has those keys.
- **FR-023**: While a Windows key is an Apple key and Casso is in front, pressing it MUST NOT open the Start menu. When another program is in front, it MUST work normally.
- **FR-024**: The user MUST be able to reset the machine keys to their defaults, separately from the shortcuts.

**Replacing the Keyboard map dialog**

- **FR-025**: F1 and Help > Keyboard map MUST open Settings on the Keyboard tab with the machine keys in view.
- **FR-026**: The Keyboard map dialog and spec 050's check box MUST be removed. A saved choice from that check box MUST become the matching Apple key layout.

**Keyboard access**

- **FR-027**: Everything on the tab MUST be possible from the keyboard alone, including assigning a shortcut and leaving the field that reads it.

### Key Entities

- **Command**: something a menu or shortcut runs. It has text, a command name, a menu, default shortcuts, and the shortcuts in effect.
- **Shortcut**: one key with any of Ctrl, Alt, and Shift. It runs at most one command.
- **Machine key choice**: the PC key for an Apple key or joystick button. Apple keys have a choice for the Apple II line and one for the Apple ///.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A user can change a command's shortcut in under 30 seconds from opening Settings.
- **SC-002**: Every command in Casso's menus except Paste can be given a shortcut, and every shortcut shown in a menu works.
- **SC-003**: After any set of changes, resetting everything restores the shortcuts and machine keys of a new installation.
- **SC-004**: No set of changes made on the page can assign the same keys to two commands.
- **SC-005**: Every key listed in the Keyboard map dialog for a machine is on the page for that machine.
- **SC-006**: On the Apple ///, either Apple key layout can be chosen in one step.
- **SC-007**: Every task on the page can be done without a mouse.

## Assumptions

- The debugger window's shortcuts are out of scope. It has three sets to choose from, and they apply only in that window. The same is true of the Disk Inspector and Casso Explorer.
- Shortcuts are single key combinations. Two-step shortcuts, such as Ctrl+R then F11, are out of scope.
- Exporting, importing, and sharing sets of shortcuts are out of scope.
- The menus' underlined letters (Alt+M for Machine) can't be changed.
- The joystick arrow keys are fixed. Only the two buttons can be changed.
- Menu rows that are built while Casso runs, such as each player's controller list on the Machine menu, can't have a shortcut and are not in the list.
- A menu row whose text changes with its state, such as "Hide monitor frame", is in the list with the text of the menu table.
- The owner approved the text on the page on 2026-12-28. The two Apple /// layout labels are awaiting approval until phase 7 adds them.

## Dependencies

- **Spec 065** splits the Settings window and is built first, on the same branch.
- **Spec 050 is on `050-Apple-III`, not on `047-serial-connectivity`.** The Apple ///, its check box, and the code that reads the Windows key are all there. On a branch without it, User Story 5 can't be built, and the Windows keys can't be offered in FR-019. That part is done when the two are combined.
- Spec 050's check box text no longer needs the owner's approval, because FR-026 removes the check box.
