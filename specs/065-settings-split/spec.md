# Feature Specification: Split Settings into Machine Configuration and Settings

**Feature Branch**: `065-settings-split`

**Created**: 2026-12-27

**Status**: Draft

**Input**: User description: "Split the Settings property sheet into two dialogs, Machine configuration (Machine, Slots or Ports, Storage, CRT effects, Controllers, Printing) and Settings (General, Theme, Screenshots, and later Keyboard), per GitHub issue #149. Base branch is 047-serial-connectivity."

## Overview

The Settings window has more tabs than fit across it, so the tab strip scrolls. The tabs are also of two kinds: some set up the machine being emulated, and others are preferences for Casso itself.

This feature splits the window in two along that line:

| Machine configuration | Settings |
|---|---|
| Machine | General |
| Slots, on a machine with slots | Theme |
| Ports, on a machine with built-in ports | Screenshots |
| Storage | Keyboard (added by spec 066) |
| CRT effects | |
| Controllers | |
| Printing | |

Slots and Ports don't depend on each other. The ][ and //e models have only Slots, the //c models have only Ports, and an Apple /// has both.

The controls on each tab do not move between tabs. This feature covers which window each tab is in, and makes OK and Cancel in one window apply only to that window's edits.

## Terms

- **Machine configuration**: the new window for the machine tabs.
- **Settings**: the existing window, with only the Casso tabs left in it.
- **Running machine** and **picked machine**: as in spec 062. The picked machine is the one selected on the Machine tab, and the machine tabs show its settings.
- **Pending edit**: a change made in a window that OK would save and Cancel would discard.
- **Preview**: a pending edit that takes effect on the running emulator before OK, such as a CRT effect or a theme applied with "Apply now".

## Clarifications

### Session 2026-12-27

- Q: Issue #149 put CRT effects and Controllers in Settings. Which window are they in? → A: Machine configuration. This replaces the decision in #149.
- Q: Can Machine configuration and Settings be open at the same time? → A: Yes. OK and Cancel in one window affect only that window's edits.
- Q: What is the Machine menu command called? → A: "Configuration...". The window's title begins "Machine configuration".
- Q: Is the CRT effects tab renamed? → A: No. It stays "CRT effects".
- Q: Does the toolbar get a button for Machine configuration? → A: No. An icon-only button goes in the status bar, next to the machine menu there.
- Q: Does Machine configuration have a default shortcut? → A: Yes, Ctrl+Shift+comma.
- Q: Which branch is this built on? → A: `047-serial-connectivity`, which includes `Debugger`, the Ports tab (spec 060), and machine tabs that follow the picked machine (spec 062).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Set up the machine in its own window (Priority: P1)

A user wants to put a different card in slot 4. They open Machine configuration from the Machine menu or from the button beside the machine menu in the status bar. Every tab in it is about the emulated machine, and all of the tabs are visible at once. They change the card, click OK, and the machine power cycles with the new card.

**Why this priority**: This is the reason for the feature. The window has to exist before anything else here matters.

**Independent Test**: Open Machine configuration on each machine, check its tabs against the table above, change one setting on each tab, click OK, and confirm that each change is saved and applied the way it is in today's Settings window.

**Acceptance Scenarios**:

1. **Given** a machine with slots and no built-in ports is running, **When** the user opens Machine configuration, **Then** its tabs are Machine, Slots, Storage, CRT effects, Controllers, and Printing.
2. **Given** a //c is running, **When** the user opens Machine configuration, **Then** it has a Ports tab in place of the Slots tab.
3. **Given** a card change on the Slots tab, **When** the user looks at the bottom of the window, **Then** the OK button reads "OK (power cycle)" and the pending notice appears, as in today's Settings window.
4. **Given** another machine is picked on the Machine tab, **When** the user looks at the window, **Then** its title has the picked machine and "pending switch", and its tabs show that machine's settings.
5. **Given** edits to two machines, with the second one picked, **When** the user clicks OK and confirms, **Then** both machines' edits are saved and Casso switches to the second.
6. **Given** a CRT effect was changed and the picture updated, **When** the user clicks Cancel, **Then** the picture returns to what it was when the window opened.
7. **Given** the status bar, **When** the user clicks the button next to its machine menu, **Then** Machine configuration opens.
8. **Given** an Apple /// is running, **When** the user opens Machine configuration, **Then** its tabs are Machine, Slots, Ports, Storage, CRT effects, Controllers, and Printing. This can be checked on screen once `050-Apple-III` is combined with this feature.

---

### User Story 2 - Change how Casso behaves in Settings (Priority: P1)

A user opens Settings with Ctrl+comma, as they do today. The window now has only the tabs about Casso. They pick a theme, click "Apply now" to try it, and click OK to keep it. Nothing in this window can power cycle or switch the machine.

**Why this priority**: The two windows ship together. Without this story, the machine tabs would be in both places or the Casso tabs in neither.

**Independent Test**: Open Settings, check its tabs, change one setting on each tab, and confirm OK saves them, Cancel discards them, and the machine is never reset.

**Acceptance Scenarios**:

1. **Given** any machine is running, **When** the user opens Settings, **Then** its tabs are General, Theme, and Screenshots.
2. **Given** the user applied a theme with "Apply now", **When** they click Cancel, **Then** the theme from when the window opened returns.
3. **Given** any edits in Settings, **When** the user looks at the OK button, **Then** it reads "OK".

---

### User Story 3 - Have both windows open (Priority: P1)

A user has Machine configuration open with a half-finished slot change. They open Settings to change the theme and click OK there. The theme is saved, and the slot change is pending in Machine configuration. They then click Cancel in Machine configuration. The slot change is discarded, and the new theme stays.

**Why this priority**: The two windows share saved settings and a running emulator. If one window's OK or Cancel affects the other's edits, users lose work or save things they didn't mean to.

**Independent Test**: Open both windows, make edits in each, and try all four combinations of OK and Cancel in both orders. After each, compare the saved settings and the running emulator with the edits that were accepted.

**Acceptance Scenarios**:

1. **Given** pending edits in both windows, **When** the user clicks OK in one, **Then** only that window's edits are saved, and the other window stays open with its edits pending.
2. **Given** pending edits in both windows, **When** the user clicks Cancel in one, **Then** only that window's edits are discarded.
3. **Given** a CRT effect or a printing setting is a pending edit in Machine configuration, **When** the user clicks OK in Settings and Casso is closed without OK in Machine configuration, **Then** the CRT or printing change is not saved.
4. **Given** Settings is open with pending edits, **When** the user switches machines with OK in Machine configuration, **Then** Settings stays open with its edits pending.
5. **Given** both windows are open, **When** the user applies a theme that has different CRT defaults, **Then** the CRT effects tab shows the new defaults for the settings the user hasn't changed.
6. **Given** a window is already open, **When** the user opens it again, **Then** the open window comes to the front, with its edits and its current tab as they were.

---

### User Story 4 - Get to the right window from every link (Priority: P2)

A user picks Controller settings... from the Machine menu, and Machine configuration opens on the Controllers tab. Another user picks CRT settings from the monitor color picker, and Machine configuration opens on the CRT effects tab. A message about a port conflict directs the user to Machine configuration, not Settings.

**Why this priority**: The windows work without it, but a link or message that leads to the wrong window makes a setting look as though it was removed.

**Independent Test**: Use every command and prompt that opens a particular tab, with the window closed and with it open, and read every message that directs users to a setting.

**Acceptance Scenarios**:

1. **Given** neither window is open, **When** the user picks Controller settings..., **Then** Machine configuration opens on the Controllers tab.
2. **Given** Machine configuration is open on another tab, **When** the user picks CRT settings from the monitor color picker, **Then** it comes to the front on the CRT effects tab.
3. **Given** the prompt to create a profile for a new controller, **When** the user accepts, **Then** Machine configuration opens on the Controllers tab with the new profile started.
4. **Given** any message, tooltip, or document that directs the user to a moved setting, **When** the user reads it, **Then** it refers to Machine configuration and to the tab's current title.

---

### Edge Cases

- **Both windows open over the emulator.** The second window to open must not land exactly on top of the first.
- **CRT preview with Settings in the way.** While a CRT slider is dragged, Machine configuration fades so the picture is visible through it. If Settings is between the two, the picture must be visible, not the Settings window.
- **Same setting reachable another way.** The View menu and status bar can change settings that a window also shows. Those changes have the same effect on the window as on today's Settings window.
- **Theme preview and a pending drive change.** The Theme tab's preview draws the drives of the running machine. A disk controller that is only pending in Machine configuration does not change it until OK.
- **Machine switched from the status bar while Machine configuration is open.** The result is the same as with today's Settings window open.
- **Casso closes with one or both windows open.** Pending edits are discarded, as they are today.
- **A saved window size from before the split.** It is not used. Each window opens at the size of its content, within the monitor's work area.

## Requirements *(mandatory)*

### Functional Requirements

**The two windows**

- **FR-001**: Casso MUST have a Machine configuration window with these tabs in this order: Machine, Slots, Ports, Storage, CRT effects, Controllers, Printing. Slots MUST be present only on a machine with slots, and Ports only on a machine with built-in ports. A machine with both MUST have both tabs.
- **FR-002**: The Settings window MUST have these tabs in this order: General, Theme, Screenshots. Spec 066 adds Keyboard.
- **FR-003**: Each control MUST be on the same tab it is on today, with the same label, effect, and saved value.
- **FR-004**: Every requirement of spec 062 MUST apply to Machine configuration: its machine tabs follow the picked machine, each edited machine has separate pending edits, and tabs that depend on the machine appear and disappear with the pick. The Controllers tab stays with the running machine.
- **FR-005**: At its default size and at 100% to 200% display scale, neither window's tab strip may scroll.
- **FR-006**: The emulator MUST run and be usable while either window is open, and both windows MUST be able to be open at the same time.
- **FR-007**: Each window MUST open at the size of its content, so that a page scrolls only when the monitor is too small for it. The user can resize a window while it is open, and the size applies until it closes. When one opens while the other is open, it MUST be offset so both title bars are visible.

- **FR-023**: Machine configuration's title MUST include the picked machine and whether it is running: "Machine configuration for Apple //c (running)" or "Machine configuration for Apple //e Enhanced (pending switch)". The other window's title MUST be "Settings".

**Opening them**

- **FR-008**: The Machine menu MUST have a "Configuration..." command that opens Machine configuration. Its default shortcut MUST be Ctrl+Shift+comma, shown in the menu row.
- **FR-024**: The status bar MUST have an icon-only button next to its machine menu that opens Machine configuration. The button MUST have a tooltip and MUST be usable from the keyboard.
- **FR-009**: Settings MUST open from its existing View menu command, the toolbar's gear button, and Ctrl+comma.
- **FR-010**: Opening a window that is already open MUST bring it to the front and MUST NOT reload it or change its tab, unless the command is for a particular tab.
- **FR-011**: Controller settings..., the CRT settings command, and the new controller profile prompt MUST open Machine configuration on the matching tab, whether it was open or not.
- **FR-012**: Every message, tooltip, and document that directs a user to a moved setting MUST refer to Machine configuration and to the tab's current title. The drive write-protect tooltip refers to a "Disk" tab, but write protection is set on the Storage menu, so the tooltip MUST refer to that menu.

**OK and Cancel**

- **FR-013**: OK in a window MUST save that window's pending edits and MUST NOT save any pending edit from the other window. This includes edits that take effect before OK: CRT effects, printing settings, and controller settings.
- **FR-014**: Cancel in a window MUST discard that window's pending edits, undo that window's previews, and MUST NOT change anything the other window saved or has pending.
- **FR-015**: OK in Machine configuration MUST save the edits to every machine edited in it before a machine switch or power cycle starts.
- **FR-016**: The "OK (power cycle)" and "OK (switch machine)" labels, the pending notice, and their confirmations MUST appear only in Machine configuration.
- **FR-017**: Nothing in Settings may reset, power cycle, or switch the machine.
- **FR-018**: A failed save in either window MUST be reported with the existing "Settings not saved" notification.

**Effects between the windows**

- **FR-019**: When the theme changes, by "Apply now", OK, or Cancel in Settings, an open CRT effects tab MUST show the new theme's defaults for every value the user has not changed. The user's changed values MUST NOT be replaced.
- **FR-020**: When Machine configuration switches machines, an open Settings window MUST stay open with its pending edits, and the Theme preview MUST show the new machine. Picking a machine without clicking OK MUST NOT change the Theme preview.
- **FR-021**: The CRT preview MUST reveal the emulator's picture even when the Settings window overlaps it.

**Keyboard access**

- **FR-022**: Every control in both windows MUST be reachable and usable from the keyboard, with the tab order each tab has today.

### Key Entities

- **Machine edits**: the pending changes in Machine configuration. Some are saved with each machine (cards, ports, drives, speed, and monitor type). Others are saved once for every machine: CRT effects per monitor and color mode, controller profiles and calibration per controller, and print quality and printer sound.
- **Casso edits**: the pending changes in Settings, all saved once for every machine.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: On every machine, all of the tabs in both windows are visible without scrolling the tab strip at the default window size.
- **SC-002**: Every setting in today's Settings window is in exactly one of the two windows.
- **SC-003**: For every combination of OK and Cancel with both windows open, the saved settings contain exactly the edits from the windows closed with OK.
- **SC-004**: No action in Settings resets or switches the machine.
- **SC-005**: Every command that opens a particular tab opens the correct window on that tab.
- **SC-006**: No message or current document in Casso directs a user to Settings for a moved setting.

## Assumptions

- The owner approved the new text in contracts/ui-contract.md on 2026-12-27.
- Settings with one value for every machine are stored where they are today, including the ones on the Machine configuration tabs. Per-machine printing settings wait until a second machine family has a printer, which is the plan in issue #149.
- Settings that are saved the moment they are changed today stay that way: the General tab's check boxes and the Theme tab's anti-aliasing. They are not pending edits, and Cancel does not undo them.
- Two edits that Cancel does not undo today become pending edits: the text color on the CRT effects tab and everything on the Screenshots tab.
- Released changelog entries that refer to Settings are left as written.

## Dependencies

- **Built on `047-serial-connectivity`.** This feature merges after 047, which merges after `Debugger`.
- **Specs 060 and 062** are part of 047. This feature moves the Ports tab and the picked machine's behavior to Machine configuration without changing either, apart from the window title in 062's FR-028.
- **`050-Apple-III`** has edits to the same Settings code as 047, so those two conflict with or without this feature. When 050 is combined with this feature, the Apple ///'s settings go in Machine configuration. Its connectors go on the same Ports tab the //c uses, and 050 changes that page's rows.
- **Spec 066** adds the Keyboard tab to Settings and is built on this feature.
- **[relmer/Casso#149](https://github.com/relmer/Casso/issues/149)** tracks this feature.
