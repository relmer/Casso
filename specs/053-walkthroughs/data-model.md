# Data Model: Walkthroughs

## DxuiWalkthroughStep (Dxui)

| Field | Type | Notes |
|---|---|---|
| area | `int` | Host-defined; the host's area function returns its rectangle. An empty rectangle is a step with no area. |
| title | `std::wstring` | Sentence case. |
| body | `std::wstring` | Wrapped to the card's width; `\n\n` separates paragraphs. |

## ExplorerWalkthroughTopic (Casso Explorer)

| Field | Type | Notes |
|---|---|---|
| id | `ExplorerTopic` enum | `General`, `DiskImage`, `Preview`, `Search`, `CassoLink`, `FullSend`, `StorageCards`. |
| key | `const char *` | Stable id in prefs: `general`, `disk-image`, `preview`, `search`, `cassolink`, `full-send`, `storage-cards`. |
| menuLabel | `LPCWSTR` | Help > Walkthroughs item, with its accelerator `&`. |
| steps | span of `{ ExplorerArea, title, body }` | |

The table is total over `ExplorerTopic`; a test sweeps the enum and checks
each value has one row, a unique key and at least one step.

## ExplorerArea (Casso Explorer)

`Tabs`, `AddressBar`, `Search`, `CassoNode`, `CassoLinkNode`, `NavigationPane`,
`PreviewPane`, `StatusBar`, `None`. `CassoNode` and `CassoLinkNode` are the
rows of those nodes in the navigation pane, with their expanded children
when visible.

## CassoExplorerPrefs additions

| Field | JSON | Default | Notes |
|---|---|---|---|
| walkthroughsSeen | `walkthroughsSeen`: array of strings | empty | Unknown keys are written back. |
| autoWalkthroughs | `autoWalkthroughs`: bool | `true` | FR-020. |

## ExplorerWalkthroughs state

| State | Meaning |
|---|---|
| Idle | No walkthrough open, queue empty. |
| Open (topic) | A walkthrough is on screen. Closing marks the topic seen and drains the queue. |
| Pending (queue) | Topics noted while one of R-007's conditions was true. |

Transitions:

- `NoteReached (t)`: ignored if `t` is seen, if the window is a picker, or (for
  topics other than General) if `autoWalkthroughs` is off. Otherwise opens
  now when nothing in R-007 blocks it, else appends to the queue if absent.
- `Start (t)` from the menu: closes any open walkthrough and opens `t` at its
  first step, regardless of seen state. Marks `t` seen when it closes.
- Walkthrough closed, window enabled, window activated: drain the queue head
  first, skipping ids that are seen.
- `ResetTopics`: removes every key but `general` from `walkthroughsSeen`.
