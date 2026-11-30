# Find box redesign (proposal)

**Status**: proposal for review. Nothing here is approved or scheduled.
**Written**: 2026-11-30, from the 048-smartport-drives session, after a read of
`FindWidgets.h` and a skim of `FindWidgets.cpp` at `cf90fd570`. Verify every
statement below against the code before acting on it.

## Why

The searching half of find is in Dxui: `IDxuiFindTarget`, `DxuiTextFind` and
`DxuiTextViewFind`. The box half is in the debugger:

- `FindWidget` is a struct of loose control pointers: a plate, a
  `DxuiTextInput`, and a `DxuiButton` for each option and action.
- `FindWidgetSet` creates the controls, lays the option buttons over the text
  input, routes the keys, steps the history, moves a widget into a floating
  window, and saves the options and history.
- The option buttons are out of the tab order only because the whole widget is
  hidden while find is closed. There is no rule for "a tab stop inside a field".
- The on state of the case, word and regex buttons is drawn with
  `DxuiButton::SetEmphasis`, which is the dialog default-button emphasis.

A second consumer (the explorer preview's hex search, `PreviewFindBar`) cannot
reuse any of it.

## Proposed design

### 1. A field with embedded controls (Dxui)

`DxuiTextInput` gets a trailing accessory area.

- Child controls are drawn inside the field's frame, at its right end.
- The text, caret and selection are clipped short of the accessory area.
- A click on an accessory goes to the accessory, not to the text.
- Each accessory is a tab stop only while the field or an accessory in it has
  the focus. Tab from the text goes to the first accessory. Shift+Tab into the
  field from outside lands on the text.

### 2. `DxuiFindBox` (Dxui)

A control built on that field.

- **Contents**: the field with the case, whole-word and regex toggles embedded;
  previous and next; find in selection; close; the status line.
- **Target**: `SetTarget (IDxuiFindTarget *)`. The box calls the target
  directly. The comment on `IDxuiFindTarget` is written for that use.
- **State**: the three options, find in selection, and the history are members
  of the box, with getters and setters for a host that saves them.
- **Keys**: Enter and Shift+Enter find forward and back. Up and Down step the
  history. Esc closes. The editing chords go to the text.
- **Callbacks**: closed; options changed; history changed.

### 3. A toggle state for buttons (Dxui)

A checked state on `DxuiButton` or `DxuiIconButton`, drawn as a toggle, with the
toggle accessible role. The find options use it in place of `SetEmphasis`.

### 4. What stays in the debugger

`FindWidgetSet` is reduced to the debugger's part:

- which pane has which box, and which one is active;
- where a box sits over its pane's text;
- moving a box into and out of a floating window;
- saving the options and histories with the debug project;
- `DebuggerKeySchemes` decisions about which keys a box takes ahead of the
  window's commands.

## Dependencies

### On 048-smartport-drives

One piece, not yet built and not yet on master:

- **A focus-dependent tab stop.** An option on `IDxuiControl`, applied by
  `DxuiFocusManager` when it collects the tab order: the control is reachable
  by Tab only while a given control, or the control itself, has the focus. 048
  uses it for the note icon inside each slot row's dropdown on the settings
  sheet's Slots page. The accessory rule in part 1 is the same rule.

If this redesign starts before 048 is merged to master, either wait for that
option or have it merged to master ahead of the rest of 048. Building a second
copy on 035 means reconciling the two at merge.

### Not shared with 048

- 048 adds a frameless mode to `DxuiComboBox` and a reserved gap after the
  dropdown's text. Neither applies to `DxuiTextInput`; the accessory area in
  part 1 is separate work.
- 048 adds a one-tab-stop group with arrow-key navigation. The find box has no
  use for it, since Up and Down step the history.

### Inside 035

- Parts 2 and 4 depend on parts 1 and 3.
- The window's tests that go through `FindWidgetSet::GetBox`, `GetWordButton`
  and `GetActiveControls` change with part 4.

## Open questions

- Whether the plate (`FindWidgetPlate`) becomes the box's background or stays a
  debugger control.
- Whether `PreviewFindBar` moves to `DxuiFindBox` in the same change. Its
  search is over bytes, so an `IDxuiFindTarget` for the hex view has to exist first.
- Whether the toggle state is added to `DxuiButton`, to `DxuiIconButton`, or to
  both.
