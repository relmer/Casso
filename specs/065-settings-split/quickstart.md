# Quickstart: Checking the Settings Split

A developer build stores its data in `CassoData\` at the repo root. Run `scripts/FetchRoms.ps1` first in a new worktree.

## Build and unit tests

```powershell
scripts/Build.ps1 -Configuration Debug -Platform x64
```

```powershell
scripts/RunTests.ps1 -Filter UserConfigStore
```

Run it once for each of these filters: `GlobalUserPrefs`, `UserConfigStore`, `SettingsSheetSize`, `SettingsWindowSetup`, `MachineConfigApply`, `SettingsApply`, `ChromeCommandRouting`, `ChromeStatusBar`, `AcceleratorTable`.

Expected: every suite passes.

## On screen

Launch the Debug build with `CASSO_PROFILE_DIR` set to a scratch folder.

### 1. The two windows (User Stories 1 and 2)

1. Machine > Configuration... opens Machine configuration. Its tabs match [contracts/ui-contract.md](contracts/ui-contract.md) for an Apple //e and for an Apple //c.
2. Ctrl+Shift+, and the status bar button each open it.
3. Ctrl+, opens Settings with General, Theme, and Screenshots.
4. Neither tab strip scrolls at 100%, 150%, and 200% display scale.
5. Change a card. The OK button and the notice change in Machine configuration. Settings never shows either.
6. Pick another machine. The title, tabs, and OK button follow spec 062's quickstart.

### 2. OK and Cancel with both open (User Story 3)

For each row, open both windows, make the edits, and click the buttons in the order given. Then close Casso, start it again, and compare.

| Machine configuration edit | Settings edit | Buttons | Saved after restart |
|---|---|---|---|
| CRT brightness | Theme | OK in Settings, then Cancel in Machine configuration | Theme only |
| CRT brightness | Theme | Cancel in Settings, then OK in Machine configuration | Brightness only |
| Print quality | Screenshot folder | OK in Settings, then close Casso | Folder only |
| Card in a slot | Screenshot folder | OK in Machine configuration, then Cancel in Settings | Card only |
| Text color | General: automatic state | Cancel in both | Automatic state only, because it is saved at once |

Also:

1. With a CRT edit pending, move the main window and change the volume. Close Casso without OK. The CRT edit is not saved.
2. With both open, apply a theme that has different CRT defaults. The CRT effects tab changes for values not overridden, and an overridden value stays.
3. Switch machines with OK in Machine configuration while Settings has a staged theme. Settings stays open, and its Theme preview draws the new machine.

### 3. Links (User Story 4)

1. Machine > Controller settings... with the window closed, and again with it open on another tab.
2. CRT settings from the monitor color picker, both ways.
3. Plug in a controller and accept the new profile prompt.
4. Cause a port conflict between a serial connector and a listening port, and read the message.
5. Hover the write-protect mark on a drive.

### 4. Position, size, and preview

1. Open one window, then the other. Both title bars are visible.
2. Resize each, close, and reopen. Each opens at the size of its content, with no page scrolled on a monitor tall enough for it.
3. Put Settings over the emulator's picture, then drag a CRT slider in Machine configuration. The picture is visible through the reveal, and Settings returns when the drag ends.

### 5. Keyboard

Tab through every page of both windows, forward and back. Every control is reached, and the order matches the build this branch started from. Reach the status bar button from the keyboard and press it.
