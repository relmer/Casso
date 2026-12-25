# Contract: The Timeline Strip, Marks and Fork Flyout

**Requirements**: FR-003 to FR-005, FR-010 to FR-015, FR-028 | **Research**: R-009

The rewind bar and the debugger timeline are both a `DxuiImageStrip` over a `HistoryThumbnails` source. This contract lists what the strip and its source gain.

## `IDxuiImageStripSource` additions

```cpp
//  What a mark's badge draws: its glyph, or a branch DxuiBranchArt draws,
//  since the glyph font has no horizontal branch.
enum class DxuiStripMarkArt
{
    Glyph,
    Branch,
};

//  A mark along the strip. The source picks the art and glyph, since Dxui
//  has no reference to history's kinds; hasRows marks a fork, whose flyout
//  replaces the tip.
struct DxuiStripMark
{
    float             offset  = 0.0f;     // in cells from the leading edge
    DxuiStripMarkArt  art     = DxuiStripMarkArt::Glyph;
    wchar_t           glyph   = 0;        // drawn at the offset for Glyph art
    int               count   = 1;        // drawn beside the art when above 1
    std::wstring      tip;
    uint64_t          id      = 0;        // the source's key for it
    bool              hasRows = false;    // a fork: resting on it opens the flyout
};

//  One row of a fork mark's flyout.
struct DxuiStripForkRow
{
    uint64_t           id      = 0;       // the branch, as the source keys it
    Image              picture;           // its last frame; null until drawn
    std::wstring       ranFor;            // how long it ran past the fork
    std::wstring       leftAt;            // when the user left it
};

virtual void  GetMarks         (std::vector<DxuiStripMark> & outMarks)                              { outMarks.clear(); }
virtual void  GetForkRows      (uint64_t markId, std::vector<DxuiStripForkRow> & outRows)           { (void) markId; outRows.clear(); }
virtual void  OnForkRowHovered (uint64_t rowId)                                                    { (void) rowId; }
virtual void  OnForkRowClicked (uint64_t rowId)                                                    { (void) rowId; }
```

All on the UI thread, as the existing members are. A source with no marks uses the defaults.

## `DxuiImageStrip` behavior

| Event | Result |
|---|---|
| Paint | Each mark's glyph is drawn at its offset across the pictures (`HistoryThumbnails` sets the glyphs from `CassoEmuCore/Core/UnicodeSymbols.h`); a fork mark is a horizontal branch drawn by `DxuiBranchArt`, and with a count above 1 has the count beside it |
| Pointer over a mark | The mark's tip; a fork mark opens the flyout instead, after the tooltip delay |
| Pointer over a flyout row | `OnForkRowHovered`; the host draws that picture beside the flyout, above the bar (`BranchPreview::FitBeside`) |
| Click on a flyout row | `OnForkRowClicked`; the flyout closes |
| Pointer moves off the flyout and the mark | The flyout closes; `OnForkRowHovered (0)` |
| Marks closer than their glyph width | Drawn as one, its tip listing each |

The flyout is a popup from the strip's popup host, as the preview is, and takes neither focus nor the pointer's capture.

### Keyboard

The strip is a toolbar entry with keyboard stops of its parts (`IDxuiToolbarCustomEntry::OnFocusEntered`, `OnFocusKey`, `OnFocusLeft` and `TryGetFocusRect`). The toolbar draws a frame around the focused part.

| Key | Result |
|---|---|
| Tab, Shift+Tab | The next or previous stop: the leading label, the pictures, each mark with rows, and the trailing label while it is a button; past either end, the next control |
| Left, Right, on the pictures | The point moves a cell, with its labels and preview (Up and Down too on a strip standing up) |
| Home, End, on the pictures | The point moves to the oldest point or the live end |
| Enter or Space | A click on the focused label, or on the pictures at the point; on a mark, its rows open with the first highlighted |
| Down, on a mark | Its rows open |
| Left, Right, on a label or a mark | The previous or next stop |
| Up, Down, Home, End, with rows open | The highlight moves, through `OnForkRowHovered`; Up and Down wrap |
| Enter or Space, with rows open | `OnForkRowClicked` for the highlighted row; the flyout closes |
| Escape, with rows open | The flyout closes, with the focus on the mark |
| Tab, with rows open | The flyout closes, and the focus moves to the next stop |

A flyout opened from the keyboard doesn't close when the pointer moves. It closes when the focus moves off the strip or its window is no longer active.

## `HistoryThumbnails` as the source

| Member | Behavior |
|---|---|
| `GetMarks` | Built on the machine thread by `HistoryMarks` (`ShellHistory::PublishMarks`) from the journal records, keyframe gaps and segment tree on the active path, published with `SetMarks` under the lock, and placed at their cycles' offsets along the cells |
| `GetForkRows` | The branches that begin at the mark's fork position; each row's picture is the branch's live-end keyframe, drawn by the worker as a preview is |
| `OnForkRowClicked` | Calls the switch function the host set, with the branch's leaf segment |
| `KeyframeDrop::PathChanged` | `ForgetPictures` from the fork position, and the marks rebuilt |

## The emulator window's rewind bar

| Event | Result |
|---|---|
| Pointer enters the bottom 8 DIPs of the emulated screen, scaled for the monitor's DPI (on the desk scene, of the glass under the pointer, found by the scene's hit test) | The bar opens over the bottom of the screen within 150 ms (SC-008) |
| Pointer moves off the bar | The bar closes, unless the keyboard focus is on it |
| The focus ring (F10, then Tab) moves onto the bar, after the notices and before the drives | The bar opens, with the strip's keys |
| Escape, or Tab past either end of the bar | The bar closes, unless the pointer is over it |
| Pointer captured (paddle mode), or history off | The bar does not open |
| Click or drag on the bar | The strip's, never the guest mouse's |
| Drag along the strip | A silent seek to the point under the pointer, as the debugger timeline's scrub does (`HistoryTimelineScrub`) |

## Tests

- `DxuiImageStrip`: marks at offsets paint and hit-test; a fork mark with a count; merged marks; the flyout opens, routes a hover and a click, and closes.
- `HistoryThumbnails`: marks from a synthetic journal and segment tree; fork rows for a fork position; pictures dropped after `PathChanged`.
- The strip from the keyboard: every stop in both directions, the point on the pictures, and the rows of a mark; the emulator window's focus ring opens and closes the bar.
- The rewind bar's opening rule as a pure function of the pointer, the viewport, the DPI and the capture state.
