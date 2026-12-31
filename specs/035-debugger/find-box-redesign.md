# Find box redesign (declined)

**Status**: declined by the owner, 2026-11-30, after a review against the code
at `cf90fd570`. Nothing here is scheduled.

## What was proposed

The debugger's find widget (`FindWidgetSet` in
`CassoEmuCore/Ui/Debugger/Panes/FindWidgets.*`) was to move into Dxui as three
pieces:

1. a `DxuiTextInput` accessory area for controls drawn inside the field, with
   a tab stop that applies only while the field has the focus;
2. a `DxuiFindBox` control that calls an `IDxuiFindTarget`, with the options,
   history and keys as its members;
3. a checked state for buttons, in place of `DxuiButton::SetEmphasis`.

`FindWidgetSet` was to be reduced to the debugger's part: which pane has which box,
placing a box over its pane, floating windows, saving, and key precedence.

## What the review found

- **Scope.** Every pane whose `IDebuggerPane::GetFindView` returns a target is
  searchable: the console, the source documents, the code and disassembly
  views, the memory windows and the list panes. The proposal assumed the
  console and the source documents only.
- **The accessory area mostly exists.** `DxuiTextInput::SetRightInsetPx` stops
  the text, caret and selection short of the toggles, which `FindWidgetSet`
  lays inside the field and hit-tests ahead of it.
- **A new tab rule adds nothing.** The option buttons are tab stops after the
  field while the widget is open, and the widget is hidden while it is closed.
  A focus-dependent tab stop, such as the one 048 plans, changes nothing here.
- **The toggles already draw as checked.** The find buttons use
  `DxuiButton::Variant::Toolbar`, where emphasis draws the pressed fill. The
  dialog default-button outline applies to the other variants only. The one
  gap was the accessible role, fixed by `DxuiButton::SetIsToggle`.
- **No second consumer.** `PreviewFindBar` in the explorer is a pair of toolbar
  boxes, Search and Go to, that search bytes or Apple text with or without the
  high bit. The disk inspector's `FindBar` builds a `DiskSearchQuery` with a
  kind drop-down and Whole disk and Any bit offset checkboxes, and lists its
  hits in a results tab. Neither uses `IDxuiFindTarget` or the case, word and
  regex options.

## If it comes up again

The overlap among the three find UIs is the field, the "3 of 16" count,
previous, next and close, and Enter, Shift+Enter and Escape. A shared Dxui
piece would have those, with the host supplying its options row and its search
callback, and no `IDxuiFindTarget` built in. Build it when one of the three is
reworked, not before.
