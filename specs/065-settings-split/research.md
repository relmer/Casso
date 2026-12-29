# Research: Split Settings into Machine Configuration and Settings

All findings are from `065-settings-split` at the commit it branched from on `047-serial-connectivity`. No build or run was done for this research.

## R1. How today's window is built

`SettingsSheet` (a `DxuiPropertySheet`) creates every page in `OnBuildPages` and wires them in `OpenModeless`. `ShellSettings` has one `std::unique_ptr<SettingsSheet>`, opens it modeless, and destroys it from the message loop after it closes. `SettingsApplyController` runs OK and Cancel for every page.

Callers of `ShellSettings::GetSheet`:

| Caller | Use |
|---|---|
| `EmulatorWindow` message loop | Dialog keys for the sheet, and no main-window accelerators while the sheet is active |
| `ShellRenderer` | A present on every UI frame while the sheet is open, for CRT previews |
| `EmulatorUpdaterHost` | Refresh the General page after an update check |
| `EmulatorShellInputHost` | Start a new controller profile on the Controllers page |

## R2. One class or two

**Decision**: Two sheet classes. `MachineConfigSheet` is factored out of `SettingsSheet` with the machine pages, the stages, the CRT compositor reveal, the drive audition, the tab sparkle, the Controllers overlays, and the serial firmware prompts. `SettingsSheet` is left with General, Theme, and Screenshots, the theme preview scene, and a compositor used only to draw that scene.

**Rationale**: Nearly all of `SettingsSheet` is about the machine pages. A single class with a mode would have every member of both windows and a test on the mode in most methods.

**Alternatives considered**:

- One class with a page-set argument. Rejected for the reason above.
- A shared base class between the two. Rejected: the common part is the window's `CreateParams`, the saved size, and the compose hook setup, which fit in a static helper (`SettingsWindowSetup`).

## R3. One apply controller or two

**Decision**: Factor the machine parts out of `SettingsApplyController` into `MachineConfigApplyController`: the stages, the CRT and printing baselines, the Controllers commit, the monitor type preview, the machine switch, and the `GetOkLabel`, `GetPendingNotice`, and title functions. `SettingsApplyController` is left with the staged theme, "Apply now", the Theme page's three check boxes, and the Screenshots edits.

**Rationale**: FR-016 and FR-017 are then true by construction. `SettingsApplyController` has no reference to the stages, the apply adapter, or `DoMachineSelect`.

**Order while one sheet has both**: OK runs the Settings commit first, so the theme is applied before a machine switch resizes and repaints the chrome. Cancel runs the machine cancel first, because undoing "Apply now" fills the CRT sliders again from the preferences.

**Failed saves**: `MachineConfigApplyController` posts no switch and no power cycle after a failed save. The machine is rebuilt from its saved settings, so it would come up without the edits. `SettingsApplyController` saves once more after the theme and check box calls, since those report no failure. While one sheet has both controllers, a failed save with edits in both posts the notification twice; after Phase 4 each window posts one.

## R4. Edits that reach the shared preferences before OK

These controls write to the one `GlobalUserPrefs` object as the user edits:

| Edit | Window after the split | Undone by Cancel today |
|---|---|---|
| `GlobalUserPrefs::crtOverrides` (CRT effects sliders) | Machine configuration | Yes |
| The printing fields (`printOutputDpi` through `printerAudioPan`) | Machine configuration | Yes |
| `colorMonitorTextMode`, `colorMonitorTextCustomArgb` (CRT effects) | Machine configuration | No |
| `screenshotFolder` and the other Screenshots fields | Settings | No |

Every save of the preferences writes the whole object. `ShellSettings::SaveGlobalPrefs` and `UserConfigStore::SaveAll` are called from all over the shell: window moves, volume changes, disk mounts, the General page, and others. Any of them saves the edits above while a window has them pending. This happens today with one window, and the split adds the other window's OK to the list.

`SettingsApplyController::CommitControllerSettings` already works around it for one case: it saves a copy of the preferences with the CRT and printing baselines put back.

**Decision**: Put the workaround in `UserConfigStore`, for every save.

- `GlobalUserPrefs` gets `CopyMachineConfigEditsFrom (const GlobalUserPrefs &)` and `CopySettingsEditsFrom (const GlobalUserPrefs &)`. Each copies the fields its window edits before OK, in the manner of the existing `CopyUpdateFieldsFrom`.
- `UserConfigStore` gets `SetUnsavedEdits (PrefsWindow, const GlobalUserPrefs & baseline)` and `ClearUnsavedEdits (PrefsWindow)`. `GetPrefsToWrite` (the former `RemoveTemporaryPrefs`) copies each registered window's fields from its baseline into the object it returns. `SaveAll` and the machine saves (`SaveDelta` and the others, through `SaveWithGlobalPrefs`) all write that object, so no save writes the edits.
- A window registers its baseline when it opens. OK clears the registration and then saves. Cancel copies the baseline back into the live preferences with the same `Copy...EditsFrom` function and clears the registration.

**Rationale**: One list of fields per window serves the save and the Cancel, so they cannot disagree. The baseline is stored by value inside the store under its existing lock, because `SaveAll` is also called from the CPU thread during a machine switch. The store is already tested with a fake file system.

**Alternatives considered**:

- Substitute baselines at each save call. Rejected: there are dozens of call sites, and a new one would bring the bug back.
- Have the pages edit a staged copy, and have the renderer read CRT values from it during a preview. Rejected as a much larger change to the CRT path for the same result.

**Consequence**: Cancel now undoes the text color and Screenshots edits, and OK saves them at once. Both are required by FR-013 and FR-014.

## R5. Settings that are saved at once

These are saved the moment the user changes them, and Cancel does not undo them:

- General: the update check, the two download offers, and automatic machine state.
- Theme: scene anti-aliasing.

**Decision**: Leave them as they are (FR-003). They are not pending edits, so FR-013 and FR-014 do not apply to them. The spec's Assumptions section now lists them.

## R6. The theme reaches both windows

`SettingsApplyController` calls a hook after "Apply now", after OK with a staged theme, and after a Cancel that restores the theme. Today the hook calls `SetTheme` on the sheet and `SettingsDisplayCrtBridge::AdoptThemeDefaults`.

**Decision**: The theme manager's change listener in `EmulatorShell::SubscribeAndActivateTheme` calls `ShellSettings::OnThemeChanged`, which calls `SetTheme` on each open sheet and `MachineConfigSheet::AdoptThemeDefaults` (FR-019). The listener runs for every change of the active theme, so a change from outside either window, such as the status bar's theme picker, goes through the same function. Before the split an open sheet was not updated for one. `SettingsApplyController`'s hook is removed, because the listener runs for each of its three calls.

`AdoptThemeDefaults` replaces only values the user has not overridden, which is what FR-019 requires. The CRT baseline registered in R4 is not affected, because a theme's defaults are not stored in `crtOverrides`.

## R7. The Theme preview and the machine

`ThemePage` draws the running machine's drives through sources that read `EmulatorShell` on every frame, so it follows a machine switch without new code. One source, `SetHasDiskSource`, reads the staged `SettingsPanelState`, which is now in the other window.

**Decision**: That source reads the running machine's configuration from `EmulatorShell`. A pick or a pending card change in Machine configuration then has no effect on the preview until OK (FR-020 and the "Theme preview and a pending drive change" edge case).

`SettingsMachineCatalog::Bind` takes both `HardwarePage` and `ThemePage`. `PopulateThemeList` is factored out into `SettingsThemeCatalog` for the Settings window.

## R8. The CRT reveal with Settings in the way

The reveal is a transparent region in the composited sheet. Windows shows whatever window is next below. `RaiseOwnerBehindSheet` puts the emulator window directly below the sheet, but both sheets are owned by the emulator window, and an owned window is always above its owner. If Settings is below Machine configuration and over the emulator's picture, the reveal shows Settings.

**Decision**: While a CRT preview is active and the Settings window's rectangle intersects the emulator's picture, cloak the Settings window with `DwmSetWindowAttribute (DWMWA_CLOAK)`, and uncloak it when the preview ends or Machine configuration closes. The test "does Settings intersect the picture" is a static function on rectangles. The picture's full rectangle is used, not its overlap with Machine configuration, so Settings is also hidden when Machine configuration is off to the side. The cloak call is behind `IWindowCloak`, so a test can fake it.

**Alternatives considered**:

- `ShowWindow (SW_HIDE)`. Rejected: it changes activation and the taskbar.
- Leave Settings visible and document it. Rejected by FR-021.

**Result (2026-12-28)**: The cloak works on a composited Dxui window. In a running Casso, `DWMWA_CLOAKED` is 1 during a brightness drag and 0 within 50 ms of its end, with Machine configuration over the picture and off to the side. The fallback was not built. The walk also found that `D3DRenderer` cached the picture's rectangle in its off-screen texture when the 3D monitor is on, so the see-through area was in the wrong place. That bug is also on master.

**Risk before the check**: Cloaking a composited (per-pixel alpha) Dxui window has not been tried in this tree. The first implementation task for this part is a check in a running Casso. The fallback is moving the Settings window off the reveal rectangle for the length of the preview.

## R9. Window size and position

`GlobalUserPrefs::settingsWidthDip` and `settingsHeightDip` are the one saved size. `SettingsSheetSize` reads and writes them.

**Decision**: Add `machineConfigWidthDip` and `machineConfigHeightDip`. The existing pair stays with Settings, which matches the "saved window size from before the split" edge case. `SettingsSheetSize` takes a `PrefsWindow` argument.

Both sheets open with `DxuiWindowPlacement::CenteredOnOwner`, which would put the second exactly over the first. **Decision**: `SettingsWindowSetup::GetOffsetOrigin` (a static function on rectangles) returns the other sheet's origin moved down and right by the caption height, clamped to the monitor's work area. Where the clamp makes an offset less than the caption height, the window goes up or left by the caption height. Each sheet calls `SettingsWindowSetup::PlaceBeside` with the other sheet's window after its last fit to content and before it is shown.

Design sizes: Machine configuration stays 780 by 880 DIP. Settings stays 780 DIP wide, and its height comes from its content as today.

**Found in the walk**: A saved size smaller than the content is stored but not used at the next open. Since `def3ff994` the window opens at its content's size within the work area, so that a page scrolls only when the monitor is too small. The split did not change this. The owner chose to keep it (2026-12-28), and FR-007 was corrected to match.

**Also found**: Casso crashed when it closed with either window open, because `ShellSettings` destroyed the windows after the chrome, and they use its theme. `ShellSettings::DestroyWindows` now runs before the chrome is destroyed.

## R10. Tab strips fit (FR-005)

Each window has about half of today's tabs or fewer, and the titles are the same, so each strip is much narrower than today's at every scale. This is confirmed on screen at 100%, 150%, and 200% in the quickstart, not by calculation.

## R11. Commands, menu, shortcut, status bar

- **Command id**: `IDM_MACHINE_CONFIGURATION`. Ids collide between branches when each takes the next number, so the value is chosen by scanning `resource.h` and the `.rc` on `origin/master` and every open feature branch and taking a number above the highest in a block of this feature's, not a gap.
- **Menu**: a row in `s_kMenuEntries` in `EmulatorCommands.cpp`, on the Machine menu above "Controller settings...", with the text in [contracts/ui-contract.md](contracts/ui-contract.md) and "Ctrl+Shift+," as the shortcut text.
- **Shortcut**: `VK_OEM_COMMA, IDM_MACHINE_CONFIGURATION, VIRTKEY, CONTROL, SHIFT` in `Casso/Casso.rc`. `AcceleratorTableTests` reads the `.rc`, so a missing or duplicate row fails there.
- **Routing**: `WindowCommandManager` routes it to `ShellSettings::OpenMachineConfig`. `IDM_VIEW_CONTROLLER_SETTINGS` and `IDM_VIEW_CRT_SETTINGS` go to the same function with a tab.
- **Status bar**: the status bar is a `DxuiToolbar` built from `s_kStatusRows`. A `Kind::Command` row with a glyph and `iconOnly` goes after the `kIdMachine` drop-down. A toolbar command has a tooltip and is a keyboard stop already.

## R12. Callers that need the right window

| Caller (R1) | After the split |
|---|---|
| Message loop: dialog keys | Each open sheet's key router is tried |
| Message loop: no accelerators | True while either sheet is the active window |
| `ShellRenderer` forced present | While Machine configuration is open. Settings needs it only for a theme applied with "Apply now", which already repaints |
| `EmulatorUpdaterHost` | Settings |
| `EmulatorShellInputHost` | `OpenMachineConfig (MachineConfigTab::Controllers)`, then the new profile |
| `ShellSettings::RefreshDownloadOffers` | Settings |

## R13. Text that refers to a moved setting (FR-012)

Found by search for "Settings" in user-visible strings and current documents:

- `W5100SocketBridge.cpp`: two messages that direct the user to Settings for the Network and Serial card tabs.
- `DriveWidgetState.h`: the write-protect tooltip, "Settings > Disk". No tab has that option. It is on the Storage menu.
- `README.md` and `docs/Serial.md`: references to Settings for cards, ports, drives, CRT effects, controllers, and printing.
- Comments beside moved code are corrected.

Each replacement is in [contracts/ui-contract.md](contracts/ui-contract.md). Released `CHANGELOG.md` entries are left as written.

## R14. A machine switch from outside the window

`SettingsSheet::SyncRunningMachine` follows a switch made while the sheet is open, such as from the status bar. It moves to `MachineConfigSheet` with the stages. Settings needs nothing: its pages have no per-machine state (R7).

## R15. Tests

Unit tests use fakes and do no file I/O. Existing suites that change: `SettingsSheetSizeTests`, `ChromeCommandRoutingTests`, `ChromeStatusBarTests`, `AcceleratorTableTests`, and `SettingsPanelStateTests`, which has the tests of the OK label, notice, and title text. New suites are listed in [plan.md](plan.md). The sheets themselves are checked on screen with the quickstart, including a Tab walk of every page in both windows.
