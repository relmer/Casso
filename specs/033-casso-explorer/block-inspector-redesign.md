# Block inspector redesign

DCR (the owner, 2026-11-30) to Story 40 and FR-298 to FR-300 and FR-255 of
spec 033. The owner approved items 1 to 7 below, with HFS included in the
comparison by file. The build order and the working rules are in
`block-inspector-redesign-plan.md`.

## Why

The disk inspector has one object, the platter, and one selection that runs
from track to sector to bytes. Every tab is another view of that selection,
and a comparison adds the second disk in parallel.

The block inspector was built on Casso Explorer's layout, and the owner found
that it doesn't work, above all while comparing:

- A place and a block are selected separately, and the middle column changes
  meaning between them.
- The bytes and fields are under the list, in about a quarter of the window.
- The map is a third column, not the anchor that the platter is.
- Differences are listed by block number. A block number means nothing to a
  user; "SAVE.GAME changed" does.
- The two images' bytes are never side by side.

## What a user does here

1. Read a block: what it contains and what it means.
2. Find where a file is stored and follow its structure: entry, key block,
   index blocks, data.
3. Find and repair damage.
4. Patch bytes.
5. Find what changed between two images, in files and structures first,
   then in bytes.

## Layout

The disk inspector's layout, with the map in place of the platter.

```
+--------------------------------------------------------------------------+
| Back  Forward  Go to  Edit  Save  Compare with...                        |
| while comparing: Previous  Next  "2 of 5 differences"  Stop comparing    |
+--------------------------+-----------------------------------------------+
| [A before.po][B after.po]| [Contents] [Issues] [Differences]     Search  |
| (only while comparing)   |  tree with columns                            |
|                          |                                               |
| partition bar (a card)   +-----------------------------------------------+
|                          | file strip (A over B while comparing)         |
| MAP of one volume        +-----------------------------------------------+
|                          | Block 313   SAVES / SAVE.GAME   block 3 of 24 |
|                          | hex                      | fields             |
| legend  overlays   zoom  |                          |                    |
+--------------------------+-----------------------------------------------+
| status band                                                              |
+--------------------------------------------------------------------------+
```

- The map is the left column, with its legend, overlay chips and zoom where
  they are now.
- The right column has the tabs on top, then the file strip, then the
  current block: its header line, the hex view and the fields.
- Splitters divide the columns, the tabs from the block area, and the hex
  view from the fields. Their positions are saved as they are now.
- The address bar, `BlockNavigator`'s tree and `BlockBrowser`'s place list are
  removed. Back and Forward stay and step through the selection's history.
- The search box is in the tab row and filters the Contents tree.
- The block's header line has the block number, the previous and next block
  buttons, the capsules, and the path of what the block is part of. Each part
  of the path is a link that selects that row in Contents.

### One selection

There is a current block and a current item, the Contents row that the block
is part of. Changing either changes the other:

- Selecting a Contents row highlights its blocks on the map, fills the strip
  with them, and makes its first block the current block.
- A click on a map cell or a strip cell makes that block current and selects
  the Contents row it is part of.
- A click on a block number in the fields or the hex view does the same
  (FR-253).

## Item 1: the map column

The map draws one volume at a time. For a card, a partition bar across the
top of the column has a segment for each partition, sized by its blocks and
labeled with its name and file system. A click on a segment changes the map
to that volume and selects it in Contents. This replaces the bands of FR-254.

## Item 2: the Contents tab

One tree with columns, in place of the tree and the list:

- A card, then its partitions. An image of one volume starts at the volume.
- Under a volume, its system areas first: the container's header (2MG or
  Disk Copy 4.2), boot blocks, the volume directory or master directory
  block, the bitmap, and for HFS the catalog and extents B-trees.
- Then its directories and files, with the columns of FR-300: Name, Type,
  Aux, Blocks, EOF, Storage, Key block and Modified.
- A file expands to its parts: the catalog entry, its key and index blocks,
  and its data runs. A file with two forks has each fork as a part.
- A volume inside another (FR-256) is a row under the block range it is in.

Rows are built when they are first drawn, so the tree stays responsive on a
volume of about 2.1 million blocks or of tens of thousands of files (FR-300).
Search filters the tree to the rows with a matching name anywhere on the volume,
with their parents.

## The Issues tab

The file system verdict's findings, as rows, with Repair where Repair is
available. Selecting a finding highlights its blocks on the map and fills the
strip with them. The infobar with the verdict stays over the tabs.

## Item 3: the file strip

The counterpart of the disk inspector's track strip. A file's blocks are
scattered on the map; the strip has them in file order, one cell each.

- For a file: the key and index blocks first, then the data blocks in file
  order. A sparse block is drawn hollow. A second fork follows after a gap.
- For a directory or a system area: its blocks in order.
- For a block that no item covers: the run of free or unowned blocks it is in.
- A cell has its block's map color. The current block's cell is outlined.
- A click on a cell makes that block current.
- When there are more blocks than cells fit, a cell covers several blocks and
  the strip zooms and pans as the track strip does.

## Item 4: comparison by file

A comparison is listed in the volume's terms. Files are matched by path and
compared through each file's block list, so two volumes with different
layouts compare correctly.

### What is compared

- **Volumes** are paired by their position on the card.
- **Files and directories** are matched by path, with the file system's rule
  for case.
- **A file's contents** are compared fork by fork, byte by byte to each EOF.
  A sparse block is zeros. When one file is longer, the rest of it differs.
- **A file's entry** is compared field by field: type, aux type, access,
  EOF, storage type, dates, and for HFS the Finder information.
- **Location fields** are skipped unless the Location option is on: the key
  block, the header pointer, and HFS extents. A file moved to other blocks
  with the same contents isn't a difference.
- **Dates** are skipped while the Dates option is off, as in the disk
  inspector.
- **Volume structures**: the header's or master directory block's fields,
  the boot blocks' bytes, and the bitmap, as the blocks used in one image and
  free in the other.
- **Free space**: when the two volumes have the same size, the blocks that
  are free in both and differ in bytes.
- Directory blocks and B-tree nodes aren't listed. Their entries are listed
  as the files they are for.
- When a volume's file system isn't recognized in either image, its blocks
  are compared by position and listed by block, as they are now.

### The Differences tab

A tree with columns, with pills over it as the disk inspector's Differences
tab has. Each pill is a kind with its count, and a click turns the
kind off or on. Dates and Location are options at the right.

| Kind | Row | Expands to |
|---|---|---|
| Changed | The file's path; "contents" or "entry" | Blocks that differ, by the block's number in the file; fields that differ |
| Only in A, Only in B | The file's or directory's path | A directory's files |
| Volume | Header, Boot blocks, Bitmap | Fields or blocks that differ |
| Free space | One row | Runs of blocks that differ |

- A field row has the field's label, A's value and B's value.
- A block row has how many bytes differ and the offset of the first, from
  `BlockComparison::FormatDetails`.
- Selecting a row selects it in both images: the map, the strip and the
  block area change to it.
- Opening a comparison selects the Differences tab and its first row.
- Previous and Next on the toolbar, and Alt+P and Alt+N, step through the
  rows that are blocks or fields, in list order, skipping hidden kinds. The
  toolbar's count is the position among them.
- An infobar over the tabs has the totals, or "The images are identical".

## Item 5: the block area while comparing

- The header line has both block numbers when they differ: "Block 313 in A,
  407 in B".
- **Hex**: a row whose bytes match is drawn once. A row that differs is drawn
  twice, A's over B's, each labeled, with the differing bytes marked. The
  matching bytes are in the dim ink they have now.
- **Fields**: the columns are Field, A and B. A field that differs is marked.
- Edits go to A's block. B is read-only. Use B's block (the model's
  `UseOtherBlock`) stays.
- Ctrl+C with the selection in a B row copies B's bytes.

## Item 6: the image tabs

While comparing, two tabs over the map: "A" and "B", each with its image's
file name and a thumbnail of its map in the difference coloring. The selected
tab is the active image. The map and the Contents tab are the active image's.
The strip, the hex view and the fields always have both. Selecting a row that
is only in B makes B active.

## Item 7: the map while comparing

A Differences overlay chip, on when a comparison starts. While it is on, a
block is colored only when it is part of a difference, by the kind's color;
every other block that is in use is gray and a free block is the background.
Turning the chip off returns the use colors. On a map where a cell covers
several blocks, a cell is colored when any of its blocks is, and a colored
cell is never drawn smaller than the smallest size that can be seen and
clicked.

The dimming and the outlines that `BlockMapView::PaintDiffOutlines` draws are
removed.

## Floppy and hard drive

| | 800K disk | Hard drive |
|---|---|---|
| Map | A labeled cell for each block | A cell covers many blocks; zoom for single blocks |
| Map column's default width | Wide | Narrow |
| Main navigation | The map and Contents | Contents and search; the strip for single blocks |
| Card | | The partition bar |

The default width is chosen by the volume's block count when no saved
splitter position exists.

## Starting classes

A starting point, to be checked against the code before building. No class
goes past the size limit of the plan; a class that would is split by responsibility
first.

| Class | Project | Role |
|---|---|---|
| `FileBlockList` | CassoEmuCore, Devices | A file's blocks in file order, by fork, with sparse blocks, for ProDOS, Pascal and HFS |
| `VolumeComparison` | CassoEmuCore, Devices | Pure: two volumes' maps and block readers in, the difference tree out |
| `BlockInspectorLayout` | CassoEmuCore, Ui | Pure `Plan`, as `InspectorWindowLayout` is |
| `BlockContentsView` | CassoEmuCore, Ui | The Contents tree; replaces `BlockNavigator` and `BlockBrowser` |
| `BlockIssuesView` | CassoEmuCore, Ui | The findings |
| `BlockDifferencesView` | CassoEmuCore, Ui | Exists; a tree over `VolumeComparison`'s result |
| `BlockStripView` | CassoEmuCore, Ui | The file strip, one or two rows |
| `BlockImageTabs` | CassoEmuCore, Ui | The A and B tabs and the partition bar |

`BlockHexPane`, `BlockFieldsView`, `BlockHeaderView` and `BlockMapView` are
changed in place.

## Item 8: the layout, revised

The owner's review, 2026-11-30: the tabs move over the map, and the block
area takes the whole right side. It works as the disk inspector's sector
area does, with fields added.

```
+--------------------------------------------------------------------------+
| <- ->  [Block: 2748 or $ABC]  Compare with...  |  < 2 of 5 > End compare |
+-----------------------------+--------------------------------------------+
| [ALPHA.po] [BRAVO.po]       | BRAVO > SAVES > GAME.DAT     Export Import |
| [Contents][Issues][Differ.] | file strip                                 |
|  tree with columns   Search +---------------------+----------------------+
|                             | ALPHA.po            | BRAVO.po             |
+-----------------------------+ +- Block 313 -----+ | +- Block 313 -----+  |
| partition bar (a card)      | | 000 hex  ascii  | | | 000 hex  ascii  |  |
|                             | | ...             | | | ...             |  |
| MAP of one volume           | +-----------------+ | +-----------------+  |
|                             | +- Block 314 -----+ | +- Block 314 -----+  |
| legend  overlays   zoom     | | ...             | | | ...             |  |
|                             +---------------------+----------------------+
|                             | fields: Field | ALPHA.po | BRAVO.po        |
+-----------------------------+--------------------------------------------+
| status band                                                              |
+--------------------------------------------------------------------------+
```

- **Left column:** the image tabs, then the tab row with Contents, Issues,
  Differences and Search, then the map. A splitter divides the tabs from
  the map.
- **Block area:** the whole right side. The path line and the file strip
  are on top, the hex below them, and the fields beside or under the hex. Splitters
  divide them, and the fields pane collapses.
- **Hex:** the disk inspector's hex view. It is one continuous stream of
  blocks. Each block is in a labeled, rounded box ("Block 313"), as each
  sector is in the disk inspector. Scrolling moves through the blocks. The
  block at the cursor, or else the topmost block in view, is current, and
  the map, the strip, Contents and the fields follow it.
- **The stream's order** is the volume's block order, as in the disk
  inspector. Selecting a file or a system area highlights its blocks and
  scrolls to the first one. A stream in file order can come later.
- **While comparing:** two hex views, one per image, each headed with its
  file name. They are side by side when the area is wide enough for two
  full rows, and one over the other when it isn't, by the disk
  inspector's rule. They scroll together by block number. Differing bytes are
  marked in both. The A over B rows and their "A020" and "B020" labels are
  removed.
- **Fields:** the current block's fields, with Field, then each image's
  file name, as columns while comparing.
- **Shared code:** this area is built on the disk inspector's hex view and
  its boxed sector rows, factored into Dxui or a shared inspector component,
  not copied.
- **Where the fields go:** in a column beside the hex when the area is
  wide enough for it, and under the hex when it isn't.

## Text to approve

Every string a user reads is approved by the owner before it ships: the tab
labels, the pill labels, the kinds' row text, the infobar's totals, the header
line while comparing, and the tooltips.

## Not in this change

- Field decoding in the disk inspector's Sectors tab for a 5.25-inch ProDOS
  disk. Open question: whether it has the block inspector's fields today.
- Copying a file or a block from one image to the other, past Use B's block.
- A search of free blocks for deleted files (removed 2026-11-15).
