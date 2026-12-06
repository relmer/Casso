# Block inspector redesign: execution plan

The design is in `block-inspector-redesign.md`. Read it first, then
`.github/copilot-instructions.md` and `CLAUDE.md`. The tasks are Phase 75 of
`tasks.md`; check each off as it is done.

The owner's goal for this build is the lowest token spend that gets the
design built correctly. The rules below exist for that.

## Setup

1. The worktree is based on master. The base work and these documents are on
   `origin/claude/spec-033-casso-explorer-f67de6`. Merge it first:
   `git merge origin/claude/spec-033-casso-explorer-f67de6`.
2. Run `scripts/FetchRoms.ps1`. Some unit tests read ROMs from
   `UnitTest/Fixtures`; when they are missing, copy them from the primary
   checkout.
3. Build with `scripts\Build.ps1 -Configuration Debug -Platform x64`. Never
   call MSBuild directly.
4. Run the block tests to confirm the base:
   `vstest.console.exe x64\Debug\UnitTest.dll /TestCaseFilter:"FullyQualifiedName~Block|FullyQualifiedName~Differences"`.
   Find `vstest.console.exe` with `vswhere -latest -prerelease -find **\vstest.console.exe`.

## What the base has

Commit `61371b351` on the branch above:

- `BlockComparison` and `BlockDifference`: one block compared byte by byte,
  with the date-only flag, and the text of a difference.
- `BlockInspectorModel`: `CompareWith`, `GetDifferences`, `IsDifferent`,
  `FindDifference`, `SetIgnoringDates`, `CountDifferentOfEach`,
  `ReadOtherBlock`, `UseOtherBlock`. The comparison methods are in
  `BlockInspectorModelCompare.cpp`.
- `BlockDifferencesView` and `BlockDifferenceText`: a flat list of differing
  blocks, with kind pills and the Dates option.
- `InspectorPillRows`: the pill rows, shared with the disk inspector's
  `DifferencesView`.
- `BlockHexPane`: matching bytes in dim ink while comparing.
- `BlockCommandSet`: Alt+N and Alt+P, and the toolbar's difference count.
- `BlockMapView`: matching blocks dimmed and differing blocks outlined. Item 7
  replaces both.

**Known defect in the base, not to be fixed:** clicks on the block inspector's
toolbar (previous and next difference, the count, Go to) and typing in its
search box do nothing, while Alt+N and Alt+P work. Phase A removes that
toolbar row and `BlockNavigator`, so the cause was never found. After phase
A, check that every toolbar button and the search box work with the mouse.
A likely cause, if it comes back: `DxuiPanel::OnMouse` passes every event to
each child from last to first with no bounds test, so a child that doesn't
test its bounds takes events meant for another.

## Working rules

- **Who builds.** An Opus agent at low effort builds each phase, through the
  Agent tool, from a brief that points at the design's section and the files.
  The session designs, writes the briefs and reviews each diff. One agent at a
  time: the phases change the same files.
- **Briefs are short.** Point at the document section and the file paths.
  Don't retell the design. State what done is and which tests to add.
- **Review the diff, not the files.** Read `git diff` for the phase. Don't
  read whole files again.
- **One build per batch.** Collect every fix, then build and launch once.
- **Tests.** Unit tests use fakes and in-memory images only, with no file
  I/O. `ProDosSkeleton` builds a ProDOS volume in memory; find the equivalent
  for Pascal and HFS in the existing tests (`PascalVolumeTests`,
  `HfsVolumeTests`, `HfsWriter`) before writing a new one.
- **Per phase, run:** the build, the tests the phase touches, and
  `scripts\CheckStyle.ps1 -Mode Staged` with the new files staged. Run the
  whole unit test suite only once, after phase E. Don't run `RunMergeGate`,
  the serial tests, the CassoLink tests or the Harte tests.
- **The owner's look.** After a phase that changes what is on screen, launch
  the Debug build of Casso Explorer for the owner with
  `--title "<this session's exact title>"` with a list of steps for the owner.
  The owner lists everything; fix the list in one pass with one build.
  Posted clicks and computer use aren't a check of the work, and the owner's
  screen isn't to be taken over.
- **Closing Casso Explorer before a build.** Only the copy this session
  launched, found by its exe path. Check its window titles for the unsaved
  dot first, then post `WM_CLOSE` to each of its top-level windows.
  `CloseMainWindow` alone doesn't close it. Never kill a process.
- **Commits.** One commit per phase, after the owner has seen the phase.
  Subject only, in the form `type(scope): Imperative ...`, 60 characters or
  less after the prefix, with no attribution trailer. Run
  `Check-Prose.ps1 -Commit` on the message first. Push the branch freely.
  Merge to master only at the owner's request.
- **Prose.** The rules in the owner's `CLAUDE.md` apply to every comment,
  string, test name and document line. Run `Check-Prose.ps1` on new comments.
- **Text.** Every string a user reads is listed for the owner's approval
  during the phase's look, before the phase is committed.
- **Size.** No `.cpp` file or class goes past the 2,000-line limit.
  `BlockInspectorPanel.cpp`, `BlockBrowser.cpp`, `BlockMapView.cpp` and
  `BlockInspectorModel.cpp` are each near that now. Split a class by
  responsibility before it grows past; never move one piece out only to fit.
- **Don't delete library code** that other code or tests use. `BlockNavigator`
  and `BlockBrowser` are removed only once nothing calls them.

## Phases

Build in this order. The layout is first so the design is in front of the owner in a
real window before the costly comparison work starts.

### Phase A: layout (items 1, 2, 6 and 7)

Rearranges views that exist.

- `BlockInspectorLayout::Plan`, pure, with tests at 96 and 144 DPI and for a
  narrow window.
- `BlockContentsView` in place of `BlockNavigator` and `BlockBrowser`: the
  tree with columns, system areas first, a file's parts, lazy rows, search.
- The single selection of the design: a row, a map cell and a link each set
  the current block and the current item.
- The block area in the right column, always visible. The path in the header
  line as links. The address bar removed.
- `BlockIssuesView` for the findings.
- The partition bar for a card.
- `BlockImageTabs` while comparing, with thumbnails.
- The Differences overlay chip and the difference coloring. Remove the
  dimming and outlines from `BlockMapView`.
- The map column's default width by block count.
- The Differences tab has the base's flat list in this phase.

Done when: a ProDOS 800K image, a hard drive image, an HFS image and a card
open and navigate by the map, by Contents and by search; every toolbar button
works with the mouse; `BlockNavigator` and `BlockBrowser` are gone or have no
callers.

Owner's look: open `blocks A.po` and a hard drive image; compare
`blocks A.po` with `blocks B.po`, both in
`Downloads\Casso\claude-walk-images`.

### Phase B: A over B (item 5)

- `BlockHexPane` and its hex source: a differing row drawn twice, labeled.
  The row arithmetic is pure and has tests: rows for a block with no
  differences, with one differing row, and with every row differing.
- `BlockFieldsView`: the Field, A and B columns.
- The header line with both block numbers.
- Ctrl+C in a B row.
- Editing in A's rows works as it does outside a comparison.

### Phase C: the comparison by file, model only (item 4)

The largest phase. It has no UI, and unit tests alone verify it.

- `FileBlockList`: a file's blocks in file order, by fork, with sparse
  blocks. ProDOS seedling, sapling, tree and extended files; Pascal's one
  run; HFS through the catalog record's extents and the extents B-tree.
  First check what order `BlockMap::GetBlocksOf` returns and what
  `ProDosBlockLayout`, `PascalBlockLayout` and `HfsBlockLayout` already walk,
  and reuse it.
- `VolumeComparison`, pure: the difference tree of the design's "What is
  compared", with progress and cancel through `BlockJobProgress`.
- The shortcut for two volumes with the same layout: a file whose block
  lists are equal and whose blocks all match by position is equal without
  being read again.
- `BlockInspectorModel` runs it after `CompareWith`, on the worker's thread.
- Tests, each for ProDOS, Pascal and HFS where the case exists: equal
  volumes; a changed byte in a file; a file only in one image; a longer
  file; an entry-only change; a date-only change with Dates off and on; the
  same files at other blocks with Location off and on; a sparse file against
  a file of zeros; a resource fork change; a bitmap change; free space; an
  unrecognized volume; a card with partitions; a canceled comparison.

### Phase D: the Differences tab (item 4)

- `BlockDifferencesView` and `BlockDifferenceText` as a tree over
  `VolumeComparison`'s result: the kinds, the pills, Dates and Location, the
  field and block rows.
- Selecting a row selects in both images.
- Previous, Next, Alt+P, Alt+N and the count over the rows that are blocks or
  fields.
- The infobar's totals.
- The map's and the thumbnails' coloring by kind, from the result.
- Opening a comparison selects the tab and its first row.

Owner's look: the pair from phase A, and a pair with different layouts. Make
that pair in a folder of this session's under `Downloads\Casso`: copy the
same files to a new volume in another order. Add an HFS pair. Don't change
the owner's files in Downloads.

### Phase E: the file strip (item 3)

- `BlockStripView` over `FileBlockList`, one row, then two while comparing,
  aligned by the block's number in the file.
- The cell arithmetic and the hit test are pure and have tests.

### After phase E

- Run the whole unit test suite, without the serial, CassoLink and Harte
  tests, and `scripts\CheckStyle.ps1 -Mode Tree`.
- Update Story 40's acceptance scenarios and FR-254, FR-255 and FR-298 to
  FR-300 in `spec.md` to the design, and add the validation results to
  `validation.md`.
- Add the CHANGELOG entry last, terse, for the net effect.
- Report that the branch is ready. The merge is the owner's call.

### After spec 033 ships

- Let `DxuiListView` contain child rows directly: expand and collapse,
  keyboard movement and the chevron hit test inside the control. The
  Contents tab draws a tree today from `Cell::treeDepth` and
  `Cell::twisty`, and `BlockContentsView` manages the expanded rows.
  Not before 033 ships.
