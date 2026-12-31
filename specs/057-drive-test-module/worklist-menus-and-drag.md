# Worklist: Dxui context menus and tree drag

Branch `057-drive-test-module`, in the worktree
`C:\Users\relmer\source\repos\relmer\Casso-worktrees\ce-teaching-cards-ad65dc`.
Read `.github/copilot-instructions.md` and `CLAUDE.md` first.

## Goal

1. A Dxui client supplies a menu's rows and its click handlers. Dxui does the
   rest: right-click, the Menu key, Shift+F10, placement, animation, submenus,
   and closing.
2. Dragging a drive in the Drive test window's tree looks like a drag from
   start to finish, and the move is animated.

## Rules for this work

- **Never change the owner's run data.** It is in
  `CassoData\Diagnostics` in this worktree: `Catalog.json` and the
  `.cassodiag` files under `Runs\d2` and `Runs\d3`. The same reports must
  appear in the UI afterward.
  - Hash every file in that folder before any UI test and again afterward.
    The app can rewrite `Catalog.json` when the owner uses it, so compare the
    run files strictly and look at any catalog difference.
  - Test Delete and drag only in a copy of the app started with
    `CASSO_PROFILE_DIR` set to a throwaway folder that has a copy of the data.
    Confirm the copy uses that folder before clicking anything.
  - Unit tests use an in-memory store.
- Don't commit or push until the owner has seen the result. The tree has a lot
  of other uncommitted 057 work. Don't revert or reformat it. Leave `probe.dsk`
  alone.
- Close only the app copies you started, by PID, with `CloseMainWindow`.
- A test copy connects to the owner's real //c on COM3. Don't start a drive
  test, and don't choose Disconnect or Remove connection.
- Launch test copies with `--title` set to the exact session title.
- Build with `scripts/Build.ps1 -Configuration Release`. Run tests with
  `scripts/RunTests.ps1 -Configuration Release -Filter ...`.
- Never move the owner's mouse or send keys without his go-ahead for that
  run. Real input moves the pointer he is using. Batch the real-input checks
  into one run he agrees to, and use unit tests and captures otherwise.

## Part A: menus

### A1. Review the menu timer change already in the tree (uncommitted)

A menu opens hidden and is shown by ticks. Each window had to supply those
ticks, and a window that didn't had an invisible menu. The change:

- `DxuiPopupHost::ShowParams::onTick` runs on a 16 ms timer of the popup's
  window while the popup is open. `DxuiPopupMenu::AcquirePopup` sets it for the
  root menu, which ticks its submenus.
- The menu ticking code is removed from `DxuiWindow`, `DxuiMouseRouter`,
  `DxuiMenuBar`, `DxuiToolbar`, `CassoExplorerWindow`, `ExplorerToolbars`,
  `ShellRenderer`, `EmulatorWindow`, `DiskInspectorWindow`,
  `BlockInspectorWindow`, and the inspector menu and toolbar components.
- New test: `HostedMenu_ClosesItsSubmenuOnThePopupsTicks`.

Status: 2,349 related unit tests pass. Checked with real input: the explorer's
View drop-down, its connection menu, and the drive's "Move to..." submenu.

To do:
- [x] Review the diff. Fixed: the timer runs a copy of the tick callback, since
      the callback can close the popup, and a second right-click at the same
      point opens the menu again.
- [ ] Check with real input: emulator menu bar, toolbar drop-downs, and drive
      right-click menu; Disk Inspector and block view menu bars and context
      menus; a menu in a dialog; the explorer's View > Show submenu.

### A2. Put context menus in Dxui

Today Dxui opens a menu by itself only for scrollbars and text boxes. Every
other menu is hand-written by its window, with different results:

| Place | Right-click opens on | Menu key and Shift+F10 |
|---|---|---|
| Drive test tree | release | custom code, at the selected label |
| Explorer file list | release | custom code, at a fixed corner of the list |
| Explorer tree | press | none found |
| Hex view, text view | press | none found |
| Emulator window | not checked | Shift+F10 acts as F10 |

`DxuiMouseRouter::Dispatch` already handles scrollbar menus for every control
through `IDxuiControl::ShowScrollbarMenu`. Follow that pattern.

- [x] Add one virtual to `IDxuiControl` that returns the menu rows for a
      request. The request has the point and whether it came from the
      keyboard. The control returns the rows and, for the keyboard, an anchor
      rectangle. No rows means no menu.
- [x] Right-click: the router finds the control, selects the row under the
      pointer, and opens the menu on release, as Windows does. Right-clicking
      another item while a menu is open opens that item's menu
      (`RepostPressBelow` in `DxuiPopupHost.cpp`).
- [x] Keyboard: `DxuiWindow` handles the Menu key and Shift+F10 for the focused
      control. Plain F10 goes to the menu bar.
- [x] Focus: the explorer (`GetFocusPane`) and the Drive test window (`Zone`)
      track focus themselves. Give `DxuiWindow` one overridable "control with
      the keyboard" query, or move them to Dxui focus. Prefer the query here.
- [x] `DxuiTreeView` and `DxuiListView`: implement it once. The client sets a
      function that returns rows for a node or row. The keyboard menu opens at
      the bottom of the selected row's label, scrolled into view.
- [x] Move `DxuiTextInput`, `DxuiTextView`, and `DxuiHexView` to it.
- [x] Unit tests for both routes: right-click on release, Menu key, Shift+F10,
      plain F10, no rows, and a disabled control.

### A3. Remove the hand-written versions

One window at a time, with a build and a real-input check after each.

- [x] Drive test tree: delete `ShowMenuAtKeyboard`, the Menu key test in
      `HandleKey`, and the right-button block in
      `DriveTestTreeEditor::HandleMouse`. Its comment that a menu opened on the
      press is closed by the release is wrong; the explorer tree opens on the
      press and works.
- [x] Explorer list and tree: the tree opens on release, the Menu key and
      Shift+F10 open both menus under the selected name, and both views
      have `GetKeyboardMenuPoint`. Not checked with real input yet.
- [x] Explorer tabs, address bar, toolbars, and preview panes. The tab strip,
      address bar, preview message, picture, and disk screen open their menus
      on release. The Menu key and Shift+F10 open them too, with the archive's
      and VAR file's lists under the selected name. The Back and Forward
      buttons' history lists open on release too. The hex and text previews
      have the menus of `DxuiTextView` and `DxuiHexView`. Not checked with real
      input yet.
- [x] Full Send dialog, Disk Inspector, and block view. Not checked with real
      input yet.
- [x] Emulator window drives and toolbar. The emulator routes keys separately,
      and keys meant for the Apple must go to it: the Menu key goes to the
      Apple, and F10 and Shift+F10 focus the menu bar. The Menu key and
      Shift+F10 open a drive's menu when Tab has focused the drive. The toolbar
      has no context menu. Not checked with real input yet.

Custom actions that aren't menus stay as they are, such as tilting the platter
with the right button.

### A4. Confirm Delete on a run

Not confirmed yet. No run has been deleted in any test so far.

- [ ] In the throwaway profile: right-click a run, choose Delete, choose
      Cancel. Nothing changes.
- [ ] Again, and confirm. That run is gone from the tree and its file is gone
      from the throwaway folder. The others remain.
- [ ] Repeat with the Delete key and with Shift+F10.
- [ ] Hash the owner's folder again. Every run file matches.

## Part B: dragging a drive

### What happens today

`DriveTestTreeEditor::HandleDragMouse` does the drag.

- Nothing follows the pointer, and the dragged row looks like any selected row.
- A drop row is highlighted only over a computer's row or "Not attached".
  Over the drives and runs listed under that computer there is no highlight,
  and a drop there does nothing.
- The only other sign is the no-drop cursor.
- On the drop the tree is rebuilt at once by `ReplaceRoots`, so the drive jumps.
- `HandleDragMouse` ignores the event sent when the window loses the mouse, so
  a drag may stay active after that. Check this.

### B1. Build tree drag into `DxuiTreeView`

- [x] The client supplies: can this node be dragged, can it be dropped on that
      node, and what to do on the drop. The tree does the rest: drag distance,
      mouse capture, highlight, cursor, Escape, and loss of the mouse.
- [x] A picture of the row, icon and label, follows the pointer. It is
      slightly transparent and drawn above everything in the window.
- [x] The original row and its runs are dimmed during the drag.
- [x] The target is highlighted strongly enough to see beside the selected row,
      in every theme.
- [x] Near the top or bottom edge, a tree with a scrollbar scrolls.

### B2. Animate the result

- [x] Drop: the picture moves to the drive's new row, and the other rows slide
      to their new places. The drive's runs move with it. Match rows by node id
      before and after the rebuild.
- [x] Escape, or a drop on nothing: the picture slides back.
- [x] Use the tab strip's timing, 160 ms (`DxuiTabStrip::s_kSlideMs`). Its
      slide code in `DxuiTabSlides` is tied to tabs, so share only what fits.
- [x] "Move to..." uses the same row animation.
- [x] With Windows animations off, there are no slides. The picture, the
      dimming, and the highlight remain.
- [x] Dxui supplies the animation ticks. A window adds no timer for this.

### B3. Use it in the Drive test window

- [x] Replace the drag code in `DriveTestTreeEditor`.
- [x] Approved by the owner, 2026-12-16: a drop on any drive or run under a
      computer counts as a drop on that computer, and the computer's row is
      highlighted.
- [x] Built-in drives can't be dragged.
- [x] Unit tests for the drag states, the drop rules, the row slides with an
      injected clock, and animations off.
- [ ] Real-input check in the throwaway profile, with screenshots taken
      mid-drag, mid-slide, and after: a valid drop, a drop on nothing, Escape,
      and "Move to...".

The explorer's tree uses Windows drag and drop for files. Leave it alone.

## Order

A1, A4, then A2 and A3, then B1 to B3.

- Opus: A1, A2, B1, B2.
- Sonnet: A3, A4, B3, once the Dxui part is reviewed.
