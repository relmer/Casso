# Choosing a Dxui control

Every pane, dialog and page is built from the controls in `Dxui/Widgets`. Pick
the control by what the user does with it. The mouse, keyboard, focus, scrolling
and tips are the control's work, not the pane's. If a control lacks something a pane
needs, add it to the control. Don't draw it or handle its input in the pane.

## Rows that expand

| Content | Control |
|---|---|
| Rows and columns, nothing expands | `DxuiListView` |
| One level of groups, with columns | `DxuiListView` with groups: `SetGroups` |
| Several levels, with columns | `DxuiListView` with tree rows: `Cell::treeDepth` and `Cell::twisty` |
| Several levels, no columns | `DxuiTreeView` |

A grouped list and a tree row aren't the same choice. Use a group when the
parent is only a heading. Use a tree row when the parent has values in the
columns, such as an array with a type and a length, or when it is sorted
among rows that don't expand.

**Never type a triangle into a row's text as its expander.** It is too small to
see, and neither a press nor the arrow keys work on it.

### What `DxuiListView` handles

| Feature | Set by | The list handles |
|---|---|---|
| Group heading | `SetGroups` | Its chevron, Left and Right, up and down through headings, the count of rows it covers, and whether it was open when the groups are set again (matched by `Group::key`, or the label) |
| Check box on a heading | `Group::check`, `SetOnGroupCheckToggled` | The press and Space |
| Tip on a heading | `Group::tip` | Opening it |
| Tree row | `Cell::treeDepth`, `Cell::twisty`, `SetOnTreeToggled` | The indent, the chevron's press, Right to open or go to the first child, Left to close or go to the parent |
| Check box in a cell | `Cell::check`, `SetOnCheckToggled` | The press, and Space on the column |
| Sorting | `SetSortIndicator`, `SetOnSortColumn` | The header's press and mark |
| Selecting several rows | `SetMultiSelect` | Shift, Ctrl and Ctrl+A |
| Find | `IDxuiFindTarget` | The matches, outside closed groups |

The callbacks report a change that the pane makes to its data, after which the
pane sets the rows again. A pane has no code for the chevron or for Left and
Right.

## Text and numbers

| Use | Control |
|---|---|
| A caption or a line of text | `DxuiLabel` |
| Text the user can select and copy | `DxuiSelectableText` |
| Many lines, fixed width or not, with selection and Find | `DxuiTextView` |
| Bytes with their addresses and characters | `DxuiHexView` |
| One line the user types | `DxuiTextInput` |
| An IPv4 address | `DxuiIpv4Input` |
| A search field | `DxuiSearchBox` |
| A table the user edits in place | `DxuiEditableGrid`, a `DxuiListView` with editable cells |

## Choices and commands

| Use | Control |
|---|---|
| A command | `DxuiButton`; `DxuiIconButton` for a glyph alone |
| On or off, applied with the dialog's OK | `DxuiCheckbox` |
| On or off, applied at once | `DxuiToggle` |
| One of a few, all visible | `DxuiRadio`, or `DxuiSegmentedControl` for a view switch |
| One of many | `DxuiComboBox` |
| A value in a range | `DxuiSlider` |
| A window's commands | `DxuiMenuBar` and `DxuiToolbar` |
| Commands for what is under the pointer | `DxuiContextMenu` |

## Layout and status

| Use | Control |
|---|---|
| Panes the user docks, floats and hides | `DxuiDockSite` |
| Two parts with a movable divider | `DxuiSplitter` |
| Pages behind tabs | `DxuiTabStrip` |
| Controls that may not fit | `DxuiScrollPanel` |
| Rows of controls the user reorders | `DxuiReorderStack` |
| A rule between sections | `DxuiDivider` |
| A notice that doesn't block | `DxuiInfoBar` |
| An explanation next to a control | `DxuiInfoTip` |
| Progress | `DxuiProgressBar` |
| A window's bottom strip | `DxuiStatusBar` |
| Direct3D content | `DxuiCustomVisual` |

Every control that takes input is in the tab order. See "Keyboard Access" in
`.github/copilot-instructions.md`.
