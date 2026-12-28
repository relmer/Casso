# Data Model: Split Settings into Machine Configuration and Settings

## PrefsWindow

An enum with one value for each window: `MachineConfig` and `Settings`. It selects a saved size and a list of fields that are edited before OK.

## Fields edited before OK

Each window edits some `GlobalUserPrefs` fields directly while it is open. A field is in exactly one list.

| Window | Fields | Function that copies them |
|---|---|---|
| Machine configuration | `crtOverrides`, `colorMonitorTextMode`, `colorMonitorTextCustomArgb`, `printOutputDpi`, `printDotStyle`, `printerAudioEnabled`, `printerAudioVolume`, `printerAudioPanOverride`, `printerAudioPan` | `GlobalUserPrefs::CopyMachineConfigEditsFrom` |
| Settings | `screenshotFolder` and the other fields the Screenshots page writes | `GlobalUserPrefs::CopySettingsEditsFrom` |

Rules:

- A field a window writes only at OK is not in a list: the staged theme, the Theme page's check boxes, the controller profiles, and each machine's settings.
- A setting that is saved at once is not in a list: the General page's check boxes and scene anti-aliasing.
- A page that starts writing a new field before OK adds it to its window's function. `GlobalUserPrefsTests` checks each function against the list above.

## Baselines in UserConfigStore

| Member | Type | Meaning |
|---|---|---|
| `m_unsavedBaselines` | `std::array<std::optional<GlobalUserPrefs>, 2>`, indexed by `PrefsWindow` | For an open window, the preferences as they were when it opened or last saved |

State changes, all under the store's existing lock:

| Event | Change |
|---|---|
| A window opens | `SetUnsavedEdits (window, prefs)` stores a copy |
| Any save of the global preferences, `SaveAll` or a machine save | For each stored baseline, that window's fields in the written object come from the baseline. The caller's object is not changed |
| OK in a window | `ClearUnsavedEdits (window)`, then the save. After a successful save with the window open afterward, the window registers again |
| OK, and the save fails | The window registers its old baseline again, so Cancel has values to restore |
| Cancel in a window | The window's fields are copied from the baseline into the live preferences, then `ClearUnsavedEdits (window)` |
| The window is destroyed any other way | `ClearUnsavedEdits (window)` after the same copy as Cancel |

## Saved sizes

A size the user changed is saved for each window. Each window is then fitted to its content as it opens, so the saved size has no visible effect (research R9).

| Window | Fields | Status |
|---|---|---|
| Settings | `settingsWidthDip`, `settingsHeightDip` | Existing |
| Machine configuration | `machineConfigWidthDip`, `machineConfigHeightDip` | New. Zero indicates that no size is saved. Written to `UserPrefs.json` only when both are above zero, as the existing pair is |

## Machine configuration edits

No change to what is stored or where:

| Edit | Saved | Pending until OK through |
|---|---|---|
| Cards, ports, drives, speed, monitor type | With each machine, by `UserConfigStore::SaveDelta` | `SettingsMachineStages` (spec 062) |
| CRT effects, text color, printing | Once, in `GlobalUserPrefs` | The baseline above |
| Controller profiles and calibration | Once, in `GlobalUserPrefs::controllers` | `ControllersPageState` |

## Settings edits

| Edit | Saved | Pending until OK through |
|---|---|---|
| Theme, CRT monitor frame, auto-hide drives, switch bar | Once, in `GlobalUserPrefs` | Staged values in `SettingsApplyController` |
| Screenshots | Once, in `GlobalUserPrefs` | The baseline above |
| General check boxes, scene anti-aliasing | Once, in `GlobalUserPrefs` | Not pending. Saved at once |

## MachineConfigTab

An enum for commands that open a particular tab: `None`, `CrtEffects`, `Controllers`. With `None`, an open window's tab is not changed (FR-010).
