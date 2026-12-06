# Research: Walkthroughs

## R-001: What moves into Dxui

**Decision**: `DxuiWalkthrough` combines `InspectorWalkthrough`'s step state,
painting, hit testing and `PlaceCard` with `WalkthroughPart`'s three
`DxuiButton`s, input routing and keys. The step list becomes data the host
passes to `Open`. The area becomes an `int` the host defines, and a host
function returns its rectangle in pixels.

**Rationale**: Both classes use only `IDxuiTextRenderer`, `IDxuiTheme`,
`DxuiDpiScaler`, `DxuiButton` and `IDxuiPainter`. The include of
`DiskInspectorPalette.h` in `InspectorWalkthrough.cpp` is unused. The only
inspector-specific parts are the step table, the `WalkthroughArea` enum and
`WalkthroughPart::GetWalkthroughArea`.

**Alternatives considered**: An `IDxuiControl` in the window's panel tree.
Rejected: the inspector draws the dimming with the text renderer's
`FillRect` so it covers the views' text, and flushes the layer before the
buttons. An overlay painted by the host after its panel draws in that order
exactly, which SC-001 requires.

## R-002: The inspector's image-file text

**Decision**: The inspector builds its step list when it opens the
walkthrough, choosing `fileBody` over `body` when the window has no drives.
`DxuiWalkthrough` has no notion of drives.

**Rationale**: A window's drive count does not change while it is open, so
choosing at `Open` produces the same text as choosing at each paint.

## R-003: Pixel identity for the inspector

**Decision**: Keep every constant (`kCardWidthDip`, padding, gap, title and
body sizes, button size, outline width, dim color), the paint order, the
`"{} of {}"` count and the button labels as they are. Verify with captures of
each step before and after, in the Dark theme at 100% and 150%, on a drive
and on an image file.

**Alternatives considered**: Theme-driven dim color. Deferred: it would
change the inspector's pixels, and the spec does not call for it.

## R-004: Where Casso Explorer's walkthrough is drawn and gets input

**Decision**: `CassoExplorerWindow::Paint` calls the walkthrough's paint after
`DxuiWindow::Paint`. `CassoExplorerWindow::OnMouse` and `OnKey` offer the
event to the walkthrough first, after the updater's offer. While a
walkthrough is open, the hover tooltip is hidden.

**Rationale**: The same position the inspector uses. The updater's input
offer already sets the precedent for an overlay that takes input first.

## R-005: Seen state

**Decision**: `CassoExplorerPrefs` adds `std::set<std::string>
walkthroughsSeen` (topic ids, JSON array `walkthroughsSeen`) and `bool
autoWalkthroughs = true`. A topic id is a stable string, such as `general` or
`cassolink`, never an index. The reset command clears every id except
`general`.

**Rationale**: Strings let a later release add topics without migrating
anything (FR-022), and unknown ids from a newer build are written back on
save.
Casso Explorer runs as one process with several windows, so one prefs object
covers all windows.

**Consequence**: A profile from an earlier release has no `general` id, so
someone who updates sees the general walkthrough once. That matches FR-012's
"in a profile": they have not seen it.

## R-006: Trigger sites

**Decision**: Each site calls `ExplorerWalkthroughs::NoteReached (topic)`;
the manager opens it now, queues it, or ignores it, by the rules in R-007.

| Topic | Site |
|---|---|
| Inside a disk image | `BrowserNavigator::NavigateToLocation`, when the new location's kind is `DiskImage`, `DiskDirectory` or an archive |
| The preview pane | `ExplorerPreviewManager::FillPreview`, when the preview is a decoded Apple II file or a disk image |
| Search | `ExplorerAddressBar::RunSearchWith` |
| CassoLink | `NavigateToLocation` into the CassoLink root, or `CassoLinkManager` when a connection's state becomes connected |
| Full Send | `FullSendWindowManager::ShowFullSendWindow` |
| Storage cards | `NavigateToLocation`, when the location is a CFFA or A2Pico card (`Partition` kind on a card) |

The exact predicates for "decoded Apple II file" and "a card" are pinned
down in the tasks against the code at that time.

## R-007: When a topic cannot open yet

**Decision**: The manager has a FIFO queue of topic ids. A topic is queued
when a walkthrough is open, the window is disabled (a modal dialog's owner
is disabled by `DxuiDialogRunner`), the window is minimized or inactive, or
the general walkthrough has not opened. The queue is drained when the
walkthrough closes, the window is enabled or activated, and after the
general walkthrough. A queued id that became seen in the meantime is
dropped.

**Rationale**: Each condition is already observable on the window, so no
dialog code changes.

## R-008: Help > Walkthroughs

**Decision**: A `kWalkthroughs` row in the Help menu becomes a submenu
(`DxuiPopupMenuItem::ForSubmenu`), filled from the topic table, the general
walkthrough first and a separator after it. `CassoExplorerCommands::
BuildMenuItems` gains submenu support for that row. F1 stays on About.

**Alternatives considered**: A dialog listing topics with descriptions.
Rejected in the spec's assumptions.

## R-009: Areas in Casso Explorer

**Decision**: Topic steps use an `ExplorerArea` enum; the manager maps each
to a rectangle from `ExplorerLayout`'s bands and the panes' bounds: tabs
(tab band), address bar, search box, the Casso node's and the CassoLink
node's rows in the navigation pane (`TreeModel::kCassoRootId` and the
CassoLink root), the whole navigation pane, preview pane, status bar
(status band), and None. A node scrolled out of view returns an empty
rectangle. A hidden pane returns an empty rectangle (spec edge case).

## R-010: Picker windows

**Decision**: `ExplorerWalkthroughs` does nothing automatic when
`ExplorerContext::IsPicker()` is true. Help > Walkthroughs is absent there
(the picker's command gate already limits the Help menu).
