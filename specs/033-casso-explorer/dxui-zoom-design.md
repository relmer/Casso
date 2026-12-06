# Zoom and DPI in Dxui

Status: steps 1 to 4 built and merged to master on 2026-11-29 (merge
`1496fe778`). Step 5 is deferred to GitHub issue #109, which extends it: DPI
stays entirely inside Dxui, and no caller passes a DPI in or gets one out.

## Problem

Casso zooms parts of its UI by laying out their controls at a DPI that isn't
the window's: the window's DPI times a zoom, rounded. Dxui has only the real
DPI. On every resize, `DxuiPanel::Layout` lays out each child again with the
panel's scaler (`DxuiPanel.cpp`, the pass after `Arrange`), so the zoomed
controls drop to the window's DPI, and Casso then lays them out at its made-up
DPI again. A frame drawn between the two has them at the wrong size. On the
drive bar this is the flashing seen while resizing: in the trace, the panel
laid out the Disk II widget at 120 DPI and the drive bar at 144 DPI,
alternately, for the whole drag.

A stopgap is in the working tree: `IDxuiControl::IsLaidOutByOwner`, which the
panel pass skips, overridden by `DriveWidget` and `TapeDeckWidget`. It hides
the conflict instead of removing it, and this design removes it.

A second, milder pattern is everywhere: pages pass the DPI to each child
directly (`m_label.SetDpi (dpi)`), alongside `Layout`, which receives a scaler
too. The DPI is right, but a control gets its DPI two ways, and a child
without a `SetDpi` call stays at the old DPI.

## Rule

DPI is handled entirely inside Dxui. Code outside Dxui never builds a
`DxuiDpiScaler`, never computes a DPI, and never calls a control's `SetDpi`.
It sets a zoom where one applies, and Dxui combines it with the real DPI.

## Design

### Zoom on the scaler

`DxuiDpiScaler` takes a zoom factor beside the DPI:

- `SetZoom (float)` and `GetZoom()`. The default is 1.
- `GetDpi()` returns the real DPI times the zoom, and `ToPx` and `ToPxf`
  scale by it, so every control already written against the scaler zooms
  with no change.
- `GetMonitorDpi()` returns the real DPI, for what must not zoom: window
  frames, the caption, the hit slop for resize edges.
- `Zoomed (float)` returns a copy with the zoom multiplied, so zooms nest.

### Zoom on a panel

`DxuiPanel::SetZoom (float)` sets the zoom for the panel's contents. In
`DxuiPanel::Layout`, the panel builds `scaler.Zoomed (m_zoom)` once and passes
it to `Arrange` and to every child's `Layout`. A panel inside a zoomed panel
multiplies again. Changing the zoom marks the panel dirty, so the next layout
pass applies it.

### Layout is the only way in

A control gets its DPI only from the scaler passed to `Layout`, and stores it
there. `SetDpi` is removed from the Dxui widgets.

A control that contains child controls and paints them itself (a page with
labels, a dialog body with buttons) calls each child's `Layout` from its
`Layout`, with the scaler it received. That call passes the DPI down, in place
of the `SetDpi` calls.

A control whose size is measured before its first layout, for its parent, is
given the scaler in that measuring call. `GetPreferredHeightPx (scaler)` on
`DxuiInfoBanner` and the caption already works this way.

### Positions from outside

Code that places a zoomed control directly, as the drive bar places each
Disk II widget in its slot, works in the zoomed panel's pixels and passes a
rectangle, not a scaler. Where a control's `Layout` takes only an anchor and
computes the control's size (`DriveWidget`, `TapeDeckWidget`), that contract
stays, and the scaler comes from the panel pass. Measuring a widget then uses
the panel's scaler instead of a new one.

## Sites to convert

Made-up DPIs, each becoming a zoomed panel:

| Site | Zoom |
|---|---|
| `ShellChromeDriveBar.cpp`, `LayoutDriveBar` and `PlaceDriveBarWidgets` | The drive bar's base scale times its Ctrl+wheel zoom. The fan control, the Disk II widgets, the docked recorder and the zoom readout move into one panel. The scratch measuring widgets added on 2026-11-29 are removed. |
| `ShellTapeDeck.cpp`, the recorder's anchor DPI | Joins the drive bar's panel when docked. Undocked, no zoom. |
| `ShellChrome.cpp`, `LayoutDriveWidgetsInCommandBar` | The desk scene's scale. The 2D drive band and the fullscreen strip's widgets go in a panel zoomed by `m_chromeSceneScale`. |
| `DiskInspectorWindow.cpp`, `DiskInspectorWindowZoom.cpp` | The inspector's zoom, on the panel that contains its views. |
| `BlockInspectorWindow.cpp` | The block inspector's zoom, the same way. |
| `ThemePage.cpp`, the preview's effective DPI | The preview's scale, on the preview's panel. |
| `PrinterPaperView.cpp` | Checked during the work: if its DPI is the paper's resolution and not a zoom of the window, it stays, since it doesn't size controls. |

Direct `SetDpi` calls, each removed in favor of the parent calling the
child's `Layout`:

- The Settings pages (`ControllersPage`, `DiskPage`, `DiskPortPage`,
  `GeneralPage`, `HardwarePage`, `NetworkPage`, `PrintingPage`,
  `ScreenshotsPage`, `SerialCardPage`, `ThemePage`) and their overlays
  (`ColorPickerOverlay`, `ProfileDialogOverlay`).
- The dialogs (`SalvageDialogContent`, `UpdateDialogContent`,
  `CassoExplorerOptionsDialog`, `CassoExplorerLinkDialog`, `GoToDialog`).
- The disk inspector's parts (`BlockInspectorPanel`, the tooltip and zoom note
  in `DiskInspectorWindow`).
- The notices in `ShellChrome`.
- Controls that copy the scaler into a member (`m_scaler.SetDpi
  (scaler.GetDpi())` in `CassoExplorerWindow`, `DialogBodyContent`,
  `FloatingGroup`, `OverlayChip`, `TiltButton`, the controller readout views,
  `JoyportSwitchView`, `PaddleBarView`, `SscSwitchesView`) store the scaler
  passed to `Layout` whole, zoom included, instead of copying its DPI.

The window-level scalers that read the monitor's DPI (`EmulatorWindow`,
`SettingsSheet`, `ShellWindow`, `ShellUpdater`, `BlockInspectorWindow::GetDpi`)
move into the Dxui host, which tracks `WM_DPICHANGED` already. Each window
reads its scaler from the host.

## Order

1. Add the zoom to `DxuiDpiScaler` and `DxuiPanel`, with unit tests: a nested
   zoom multiplies, a zoom change dirties the panel, and children of a zoomed
   panel receive the zoomed scaler from the layout pass.
2. Convert the drive bar and the desk scene's scale, the two sites seen
   flashing. Remove `IsLaidOutByOwner`.
3. Convert the disk inspector, the block inspector and the theme preview.
4. Remove `SetDpi` from the Dxui widgets and fix each caller the compiler
   reports, by calling the child's `Layout` from its parent's `Layout`.
5. Move the window-level scalers into the host. Deferred to #109, with the
   rest of the work it lists: the scaler's public surface becomes `ToPx`, `ToPxf` and
   `Zoomed`, only Dxui creates scalers, and the Dxui helpers and Casso layout
   code that take a raw DPI take a scaler instead.

Steps 1 and 2 also brought the auto-hide strip into the drive widgets' panel
(its zoom is the drive bar's saved zoom, set with Ctrl+wheel). The strip is
placed during a resize as well as each frame, and it stays up while the
window's frame is dragged.

Each step builds and passes the unit tests by itself, and each is checked on
screen by resizing the window and moving it between monitors of different
scales.

## Risks

- A child whose DPI came only from `SetDpi`, and whose parent never calls its
  `Layout`, would draw at 96 DPI after step 4. The compiler reports every
  `SetDpi` caller, and each one is checked for a matching `Layout` call before
  it is removed.
- Rounding: today's made-up DPIs are rounded to an integer. With the zoom in
  the scaler, `ToPx` rounds once, at the end, so a zoomed control can come out
  a pixel different from today. That's a correction, but tests that compare
  pixels may require new reference images.
- Hit testing: zoomed controls receive mouse points in window pixels, and
  their rectangles are in window pixels already, because the zoom changes
  sizes and not the coordinate space. Nothing changes there.
