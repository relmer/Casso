# Quickstart: Validating Settings Follow the Picked Machine

## Prerequisites

- A build of this branch: `scripts\Build.ps1`
- ROMs in this worktree: `scripts\FetchRoms.ps1`
- A profile folder for the walk, so no other copy's settings are touched: set `CASSO_PROFILE_DIR` to an empty folder

## Unit tests

```powershell
scripts\RunTests.ps1 -Build -Filter SettingsMachineStages
```

```powershell
scripts\RunTests.ps1 -Filter SettingsPanelState
```

```powershell
scripts\RunTests.ps1 -Filter HardwarePage
```

Expected: every test passes. A filtered pass is not a suite pass; run the full suite ahead of a merge.

## Walk in the app

Launch the Debug build with `--title` set to the session title, start the Apple //e, and open Settings.

1. **Pick (Story 1)**: on the Machine tab, pick the Apple //c. The Ports tab appears and the Slots tab goes away. The title is "Settings for Apple //c (pending power cycle)", or "(running)" for the running machine. The device list, Storage, and Printing show the //c. Pick each other machine in turn and compare with its tabs when it is the running machine (SC-001). General, Theme, Screenshots, Controllers, and the print quality settings are the same after every pick.
2. **Stages (Story 2)**: pick the //e, change a card on Slots. Pick the //c, change Port 2's device. Pick the //e: the card change is there and `Apple //e (unsaved)` is in the dropdown. Pick the //c: the port change is there and `Apple //c (unsaved)` is in the dropdown. Change the port back: the mark on the //c goes away.
3. **Cancel (Story 3)**: with both edits staged, click Cancel. Open Settings again: neither edit is there. The machine's files under the profile folder are byte-for-byte what they were (SC-003).
4. **OK without a switch**: stage an edit on the //c, pick the //e, click OK. No confirmation appears for the //c's edit. Open Settings, pick the //c: the edit is saved.
5. **OK with a switch**: stage an edit on the //e and one on the //c and, with the //c picked, click OK. The switch confirmation appears, with the Wayback Machine text when the //e has history. Answer No: the window is open with both edits staged. Click OK and answer Yes: Casso switches to the //c with its edit, and the //e's edit is saved.
6. **Previews (Story 4)**: with the //e running in color, pick the //c and set its monitor type to green. The picture turns green. Pick the //e: the picture is color again. Pick the //c: green. Click Cancel: color.
7. **Abandoned switch**: remove a machine's ROM from the walk's profile, pick that machine, set a different monitor type, click OK, and decline the download. The running machine's picture is its saved monitor type.
8. **Keyboard**: repeat step 1 with the arrow keys in the dropdown. After each pick, Tab through every tab and confirm every control takes focus in reading order (SC-007).
9. **Load failure**: covered by `SettingsMachineStagesTests`; there is no way to break an embedded config from the app.
