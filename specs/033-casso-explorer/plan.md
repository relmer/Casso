# Implementation Plan: Casso Explorer

**Branch**: `033-casso-explorer` | **Date**: 2026-09-10 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/033-casso-explorer/spec.md`

## Summary

A second GUI executable, `CassoExplorer.exe`, holding no code, whose entry point
and shell live in `CassoEmuCore/CassoExplorer/`. It browses host folders and
Apple II disk images in an Explorer layout, previews files, performs every
verb the command-line disk tool offers through the same core classes,
drags files in and out with conversion only when crossing into the host,
and hands disks to a running or newly launched Casso over the existing
intent channel. It shares Casso's known folders through a new small file
and keeps its own preferences in another. Every decision is a pure model
class under test; the window is thin. Research and corrections to the
spec's assumptions are in [research.md](research.md).

Section H adds CassoLink: a protocol engine that serves ADTPro's
clients and Casso's own polling client (R15, R16), a 6502 shim and program
assembled from source in the core (R17, R22), a paced bridge from an
emulated 6551 to the PC (R18), COM and TCP streams behind one seam (R19),
sparse sector images the volume classes fault in over the line (R20), and
an Apple root in Casso Explorer's tree (R21). The wire contract is
[contracts/cassolink.md](contracts/cassolink.md).

## Technical Context

**Language/Version**: C++ under stdcpplatest, MSVC v145+

**Primary Dependencies**: Dxui plus the 032 command widgets; CassoEmuCore
disk classes (`DiskImageSession`, `IVolume`, `DiskCommandRunner`,
`VolumeImage`); CassoCore `ApplesoftTokenizer` and the 6502 tables; the
Apple II video modes; OLE drag and drop; WIC via `PngCodec`

**Storage**: `KnownFolders.json` and `CassoExplorerPrefs.json` beside
`UserPrefs.json`, atomic replace, read on demand

**Testing**: CppUnitTestFramework; `FakeDiskFileIo`, `InMemoryFileSystem`,
the Dxui paint mocks, a new `FakeProcessLauncher`

**Target Platform**: Windows 10/11, x64 and ARM64 (ARM64 build-only)

**Project Type**: desktop app, second executable over the shared core

**Performance Goals**: a folder of 200 images lists in under one second; a
catalog appears within 200 ms of selection (SC-003); tree children are
loaded lazily on first expand; catalogs are cached per tab until a write

**Constraints**: `CassoExplorer.exe` holds zero functions; `Dxui/` includes
nothing from CassoEmuCore; every CLI verb is byte identical through
Casso Explorer; no change to `GlobalUserPrefs` semantics; Casso's own picker
keeps offering everything it offered before

**Scale/Scope**: one new executable project, one new core folder with
about ten model classes and a shell, two new CassoCore codecs, six Dxui
additions, two intent-channel intents plus a reply, one process seam, two
prefs files, and their tests

**Section H additions**: Winsock and the Win32 COM-port API (Windows SDK,
no new dependency); CassoCore's assembler at run time; `Acia6551`,
`IVolume`, `NibblizationLayer`, `DirectBootBuilder`; ADTPro 2.1.0's own
host and client as a captured reference, never its source. Throughput:
115,200 baud is about 11.5 KB/s, so a 140 KB disk in under 30 s (SC-027)
allows about half the time for framing and retries.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Status | Notes |
|---|---|---|
| I. Code Quality | PASS | New code; EHM, VerbNoun, class-static helpers, `UnicodeSymbols.h` for glyphs. |
| II. Testing Discipline | PASS | Every decision in a model class on mocks; no test touches a real file, window or process. OLE calls sit behind `DxuiDragDropSource` and are exercised through a fake consumer. |
| III. UX Consistency | PASS | CLI behavior unchanged; Casso Explorer's menus follow Casso's conventions via the 032 widgets. |
| IV. Performance | PASS | Lazy tree, virtual list, cached catalogs and framebuffers. |
| V. Simplicity | PASS | No plugin layer; two JSON files instead of a locking scheme; the preview reuses the list view instead of a new text control. |
| VI. Thin Executable | PASS | `CassoExplorer.vcxproj` is a linker target per the 031 contract; the entry point is in core. |

Post-design re-check: unchanged. No Complexity Tracking entries.

Section H re-check: II, every transport sits behind `IByteStream` and the
COM-port list behind the same seam, so no unit test opens a port or a
socket; scenario tests run the Apple program in a `TestMachine` against
the in-process stream. V, the Apple side stays a shim and a sector server,
and file systems stay in `IVolume` (R16, R20). VI, the link lives in
`CassoEmuCore/CassoLink/`; no executable changes. PASS.

Component split re-check (SC-037): I and V, each component is smaller than
the class it is split from and has the state it uses; II, no test changes what it
checks, and statics tests call move with their area; VI, every component
stays in the core libraries. PASS.

## Project Structure

### Documentation (this feature)

```text
specs/033-casso-explorer/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   ├── intent-channel.md
│   ├── host-file-names.md
│   ├── dxui-additions.md
│   ├── cassolink.md        # section H wire contract and session interface
│   ├── file-types.md
│   └── volumes-and-archives.md   # Stories 19 to 21 and 30 to 34
├── tasks.md              # /speckit-tasks output
└── validation.md         # quickstart outcomes, written during the last phase
```

### Source Code (repository root)

```text
CassoExplorer/
├── CassoExplorer.vcxproj                    # NEW: comment-only Main.cpp, Casso Explorer.rc, wWinMainCRTStartup
├── Main.cpp                           # NEW: comment naming CassoEmuCore
└── Casso Explorer.rc                         # NEW: icon, cassowary PNG as RCDATA
Casso.sln                              # one project block, twelve configuration lines

CassoCore/
├── IntegerBasicDetokenizer.h/.cpp     # NEW
└── Disassembler.h/.cpp                # NEW, over Cpu tables and OpcodeTable::GetOperandSize

Dxui/
├── Widgets/
│   ├── DxuiTreeView.h/.cpp            # ids, lazy children, checkbox toggle, arrow keys
│   ├── DxuiListView.h/.cpp            # multi-select, sort and activate callbacks
│   ├── DxuiSplitter.h/.cpp            # NEW
│   ├── DxuiStatusBar.h/.cpp           # NEW
│   ├── DxuiFramebufferView.h/.cpp     # NEW
│   ├── DxuiHexView.h/.cpp             # NEW: offset, hex and text columns over one byte selection,
│   │                                  #      bytes from a host source at a host origin (debugger too)
│   ├── DxuiAddressBar.h/.cpp          # NEW: segments, typed path, host folders and image directories
│   └── DxuiTabStrip.h/.cpp            # overflow, drag to reorder, new-tab affordance
├── Window/
│   └── DxuiDragDropSource.h/.cpp      # NEW: IDropSource + IDataObject with delayed rendering
└── Theme/
    ├── DxuiLightTheme.h/.cpp          # NEW
    └── DxuiDarkTheme.h/.cpp           # NEW

scripts/
└── GenApple2Font.py                   # NEW: CharacterRom.h's glyphs to Resources/Fonts/CassoApple2.ttf

CassoEmuCore/
├── CassoExplorer/
│   ├── CassoExplorerMain.cpp                # NEW: wWinMain, modeled on Gui/GuiMain.cpp
│   ├── CassoExplorerShell.h/.cpp            # NEW: window, layout, routing; thin
│   ├── CassoExplorerCommands.h/.cpp         # NEW: DxuiCommand table, menu and toolbar placement
│   ├── CassoExplorerTheme.h/.cpp            # NEW: the six choices, follow-system switching
│   └── Model/
│       ├── BrowserModel.h/.cpp        # tabs, locations, history, selection, sort
│       ├── TreeModel.h/.cpp           # roots, lazy children, known-folder rows
│       ├── CatalogModel.h/.cpp        # FileEntry and host entries to CatalogRow
│       ├── PreviewDecoder.h/.cpp      # kind selection and rendering to PreviewContent
│       ├── PicturePreview.h/.cpp      # video-mode render into a framebuffer
│       ├── HostFileNaming.h/.cpp
│       ├── ContentSniffer.h/.cpp
│       ├── DiskOperations.h/.cpp      # IVolume + DiskImageSession + DiskCommandRunner facade
│       ├── DragPayload.h/.cpp
│       ├── KnownFolderStore.h/.cpp    # shared with Casso's picker
│       ├── CassoExplorerPrefs.h/.cpp
│       └── CassoTargeting.h/.cpp
├── Seams/
│   ├── IProcessLauncher.h             # NEW
│   ├── Win32ProcessLauncher.h/.cpp    # NEW
│   └── Win32IntentChannel.h/.cpp      # InsertDisk, DescribeMachine, reply path
├── Machines/Apple2/Common/
│   ├── IVolume.h                      # Rename added
│   ├── Dos33Volume.h/.cpp             # Rename
│   ├── ProDosVolume.h/.cpp            # Rename; modified date surfaced on FileEntry
│   └── VolumeTypes.h                  # FileEntry gains modifiedUnix and hasModified
├── Shell/
│   ├── Window/EmulatorWindow.cpp      # OnCopyData: insert, describe, reload replies; drop path appends known folder
│   ├── EmulatorShell.cpp              # Casso Explorer menu launch
│   └── WindowCommandManager.cpp       # picker reads KnownFolderStore
├── Ui/Dialogs/
│   ├── DialogDefinition.h             # optional image
│   └── DialogBodyContent.cpp          # paints it
└── resource.h                         # Casso Explorer icon and PNG ids
CassoCore/ExternalChangeIntent.h       # two intents

CassoEmuCore/CassoLink/                # section H
├── CassoLinkCodec.h/.cpp              # framing, EOR, CRC, RLE (ADTPro's, R15)
├── CassoLinkHost.h/.cpp               # serves ADTPro's clients and Casso's (R16)
├── CassoLinkSession.h/.cpp            # thread, queue, LinkedDisks, states
├── LinkedDisk.h/.cpp                  # sparse sector image, fault-in (R20)
├── LinkProgram.h/.cpp                 # assembles the shim and program (R22)
├── LinkBootstrap.h/.cpp               # monitor lines for IN#2 (R23)
├── CassoLinkSearch.h/.cpp             # the COM search (FR-083a)
└── Apple/                             # AS65 source, compiled in as text
    ├── Shim.s
    └── Program.s
CassoEmuCore/Devices/AciaEndpoints.h/.cpp   # AciaBridgeEndpoint, paced (R18)
CassoEmuCore/Seams/
├── IByteStream.h                      # NEW
├── IByteStreamFactory.h               # NEW: lists COM ports, opens each kind of stream
├── ByteStreamSettings.h/.cpp          # NEW: COM settings and TCP bind address, pure
├── InProcessByteStream.h/.cpp         # NEW
├── Win32ComPort.h/.cpp                 # NEW
└── Win32TcpStream.h/.cpp              # NEW
CassoEmuCore/Machines/Apple2/Common/   # Dos33Volume, ProDosVolume read sectors through one accessor
CassoEmuCore/CassoExplorer/CassoExplorerLinkDialog.h/.cpp   # add and edit a link
CassoEmuCore/Ui/Settings/HardwarePage.h/.cpp   # each serial port's endpoint

UnitTest/
├── CassoExplorer/                           # NEW folder, one test file per model class
├── Dxui/                              # extended and new widget tests
├── UiTests/IntentChannelTests.cpp     # extended
└── UnitTest.vcxproj
```

**Structure Decision**: Casso Explorer's code sits under `CassoEmuCore/CassoExplorer/`,
a sibling of `Gui/` and `Cli/`, per the 031 machine-layout contract's
placement rule (code that assumes no machine lives outside `Machines/`).
Model classes are the unit of testing; the shell is the only file that
knows about HWNDs.

## Design

### Phases, in dependency order

Each phase leaves the tree building and every existing test green.
tasks.md prepends a fixtures phase, so its numbering runs one ahead of
this list; phases here through the executable need nothing from 032.

1. **Codecs**: `IntegerBasicDetokenizer`, `Disassembler`, plus
   `IVolume::Rename` on both file systems and the ProDOS modified date
   on `FileEntry`, with tests.
2. **Model**: `HostFileNaming`, `ContentSniffer`, `PreviewDecoder`,
   `PicturePreview`, `CatalogModel`, `DiskOperations`, `BrowserModel`,
   `TreeModel`, `DragPayload`, `KnownFolderStore`, `CassoExplorerPrefs`,
   `CassoTargeting`, all pure, all with tests. Byte-identity tests
   against `DiskCommandRunner` on `FakeDiskFileIo` for every verb.
3. **Casso side**: `KnownFolderStore` read in Casso's two picker call
   sites and seeded from the MRU; the two intents and the reply in
   `Win32IntentChannel` and `OnCopyData` in `EmulatorWindow.cpp`, which
   also appends every mount's folder to the known-folder store; `IProcessLauncher`
   and the Casso Explorer menu item; `DialogDefinition` image. Casso ships this
   even if Casso Explorer slips.
4. **Dxui additions**: tree extensions, list extensions, splitter, status
   bar, framebuffer view, drag source, light and dark palettes, each with
   headless tests. The capability checklist's tree tests must pass
   unchanged.
5. **Executable and entry point**: `CassoExplorer.vcxproj`, `Main.cpp`,
   `CassoExplorer.rc`, solution entries, `CassoExplorerMain.cpp` opening an empty
   `CassoExplorerShell` window. Proves the thin-exe shape early.
6. **Shell, gated on 032 merged**: `CassoExplorerCommands` over `DxuiCommand`,
   menu bar, toolbar, context menus via `DxuiPopupMenu`; layout of tree,
   list, preview, tabs, status bar with splitters; routing to the models;
   drag and drop wiring; theme switching; About with the picture.
7. **The preview's bytes**: `DxuiHexView` replaces the hex dump's list of
   strings with a byte-range selection drawn in both the hex and the text
   column, grouping at 1, 2, 4 and 8 bytes, copy either way, and go to
   offset. Text, listing, hex and disassembly previews all draw in a
   fixed-width face; an Apple II face was built from the character
   generator table and dropped, because that table is substantially
   Apple's ROM and every free reproduction is either personal-use or not
   the machine's shapes. The hex view reads its bytes through a host-supplied
   source at a host-supplied origin and holds no copy, because the
   debugger's caller is live machine memory addressed from $0000, not a
   file the widget could own.
8. **Native chrome, tabs and the address bar**: the parity pass over
   Dxui's Windows themes and metrics against File Explorer, a splitter
   whose grab is wider than its line, Explorer's navigation icons, a
   toolbar with a trailing group, names cut off rather than wrapped,
   a tab strip that survives more tabs than fit and reorders by drag,
   `DxuiAddressBar`, and a chrome arrangement that lets the tab strip sit
   outside the toolbars. Every piece lands in Dxui, so Casso inherits it.
9. **Validation and gates**: quickstart §1 through §9, `validation.md`,
   CHANGELOG, README headline, style sweep, four-configuration analysis
   rebuild, master merge.

### Byte identity

`DiskOperations` builds a `CommandLineOptions` for create, init, boot and
the sector and block verbs exactly as `CommandLineParser` would, and calls
`DiskCommandRunner::Run` on the real `Win32DiskFileIo`. For list, get, put
and delete it uses `DiskImageSession` and `IVolume` directly, which is the
same code the runner calls. The tests in phase 2 run both paths on the
same fake image and compare buffers.

### The tree

`TreeModel` supplies nodes with ids of the form `casso:<path>`,
`pc:<path>`, `img:<path>`, `dir:<path>|<inner>`. Children are produced on
first expand: drives from the host, folders and images from a directory
listing filtered by the supported-extension set, directories from
`IVolume::Enumerate`. A known folder that is missing is a dimmed node
with children disabled.

### Preview

`PreviewDecoder::Decide (FileEntry, bytes)` returns the kind by the spec's
rule, then renders: listing through the detokenizers, text through the
existing text conversion, picture through `PicturePreview`, hex through
`Disassembler` when toggled, catalog through `CatalogModel`. The shell
shows listing, text, hex and catalog in a virtual `DxuiListView` and
pictures in `DxuiFramebufferView`.

### Known folders, both sides

`KnownFolderStore` is the one reader and writer. Casso's picker at
`GuiMain.cpp` and `WindowCommandManager.cpp` calls `Load`, appends its
folders to the picker as `AppendSiblingDisksFromMruFolders` does today,
and still appends the MRU's own folders so the picker never loses a
folder it used to show. Casso records a hand-off from the intent channel
by calling `Append`; Casso Explorer calls it on Insert, Open in new Casso and a
drag onto Casso, and on Add to Casso.

### Theme

`CassoExplorerTheme` owns six `IDxuiTheme` instances and a current pointer. The
window's `SetTheme` is called with the pointer and invalidated. Follow
system reads `DxuiWindowsThemeColors` on the settings-change notification
`DxuiHwndSource` already raises and swaps between Light and Dark.

### Apple text previews

FR-082, research R14. A disk text file whose bytes are text becomes
`PreviewContent::Kind::Text` lines through `PreviewDecoder::SplitAppleText`
instead of the hex view. A host file whose name `HostFileNaming::Parse`
matches to an Applesoft, Integer or Text suffix is read as text even in
plain ASCII, which otherwise opens in the hex view. Both go to
`DxuiTextView` in the theme's monospaced face, as other text is.

Two richer looks were built and dropped at the owner's request: the text
drawn through the CRT pass a band at a time, and a TrueType font made at
run time from the video ROM. Neither's code remains.

The monitor for pictures is chosen on the options dialog's Display page;
the command bar's Monitor drop-down was removed (FR-068).

### CassoLink

Section H, research R15 to R23, contract
[contracts/cassolink.md](contracts/cassolink.md). Phases, numbered as in
tasks.md, whose phases 10 to 15 are gap-fixing passes over sections A to G:

16. **Bridge and streams**: `IByteStream` with the in-process pair,
    `AciaBridgeEndpoint` with cycle-counted pacing, the TCP stream, and the
    endpoint as a machine setting. An emulated //c's port is reachable over
    TCP.
17. **Recordings**: ADTPro 2.1.0's host joined to its own client in an
    emulated //c over the TCP bridge; disk send, receive and a virtual
    drive captured as fixtures; the contract's *captured* values filled in.
18. **Codec and ADTPro host**: `CassoLinkCodec` and `CassoLinkHost`
    serving ADTPro's clients, tested against the recordings, then against
    ADTPro's client in an emulated //c (SC-032).
19. **Apple program**: the shim and program in AS65, `LinkProgram`, and a
    scenario test reading and writing sectors on an emulated //c.
20. **Sparse disks**: the volume classes' sector accessor, `LinkedDisk`'s
    fault-in, and the session's operations, all on the in-process stream.
21. **Casso Explorer**: the link roots, settings, the COM search,
    copy in and out, Read disk to image and Write image to disk.
21a. **The Apple's screen, and finding Casso** (R24 to R26, Session
     2026-10-16): the shim at $3D00 with its screen and its speed byte; the
     program's PC, error and label lines and the Label command; the
     running-Casso files and their roots; the dialog's rows by transport;
     the search at both speeds; the Wi-Fi modem's dial address.
21b. **Connections and the ADTPro server** (R27 to R31, Session
     2026-10-22): the Add connection dialog with the transport first, a name
     made from the settings, no duplicate added, a COM drop-down and no
     Apple-side port or slot; the Emulated transport removed and its saved
     links dropped; the Wi-Fi modem on fixed port 6400; the shim taking its
     slot from the input hook or a card scan; the CTS check; the
     ADTPro-compatible server type with its shared folder, its requests
     confined to that folder, and its help as a virtual item; the Options
     dialog's CassoLink page and `emulateAdtPro` removed; the boot disk's MAC
     salt and the W5100 read-first detection.
21c. **Settings** (R32, Session 2026-10-22), built: live serial connectors
     and the ImageWriter II's connector, the Super Serial Card's printer mode
     saved and restored, the cross-tab notices, the Settings tab strip's
     scrolling and the pinned info tips.
22. **Hardware**: `Win32ComPort`, bootstrap over `IN#2`, and the owner's
    //c walkthrough (SC-027, SC-028, SC-033).
23. **Cards, after their merges**: the Super Serial Card driver in the shim
    with the 042 merge, Uthernet II with the 043 merge, and audio bootstrap
    for a ][+ or //e with whichever lands first.
24. **Validation**: quickstart §7b's emulated steps on Debug and Release,
    with SC-029, SC-030 and SC-032 written to validation.md.
25. **Component split** (Session 2026-10-26, SC-037): every .cpp the
    branch added past about 2,000 lines, and the grown files with a logical
    seam, split into component classes as below, before the owner's final
    manual passes and the master merge. No behavior changes.

### Full Send

Story 17 and R34. F on the Apple sends an unprompted Key, and the session's idle loop queues the Full Send with the folder and format from the Full Send page in Options. `FullSendSession` is a pure class in the core: a state machine over injected drive reads, a clock and a file store, so every path runs in the unit tests with scripted disks. `CassoLinkManager` runs one session per Apple, through the queue FR-098 defines, and each whole-disk read reuses Read disk to image's path, its unreadable list included. The Apple-side program adds Session screen, Wait for key and Key (contract), and bumps its version so a running shim loads the new program. Files are written to a temporary name and renamed when complete, so FR-087's rule for a partial image applies. `FullSendManifest` is a separate pure class for parsing and writing the manifest. `FullSendSession` has the begin, round and pause loop. A drive's check and each drive's repeat and blank state are in `FullSendDriveCheck`. Reading, capturing, writing and booting one disk is in `FullSendDiskSend`. The manifest, the images and the search for renamed images are in `FullSendFolder`, and the Apple's screen is `FullSendScreen`.

### File types

Story 18, FR-156 to FR-171, research R35, contract
[contracts/file-types.md](contracts/file-types.md). The decoders live in
`CassoEmuCore/FileTypes/`, outside `CassoExplorer/`, because the
command-line tool's get and put apply the same conversions (FR-170).
Each format is one class with static `Check`, `Decode` and, for the import
rows, `Encode`, over bytes, with no I/O. `FileFormatTable` matches a file
to a format and calls it. A decoder produces a `DecodedFile` of one of four
kinds: lines, a styled document, a grid, or a picture. `RtfWriter`,
`CsvWriter` and `PngCodec` write the three converted forms, and lines are
written as UTF-8 text.

- **Preview**: `PreviewDecoder::Decide` calls `FileFormatTable::Identify`
  first. `PreviewContent` gains `Kind::Document` with paragraphs of styled
  runs, and `Kind::Grid` with columns and rows. `DxuiTextView`'s span gains
  bold, italic and underline, and its row gains an alignment, for
  documents. Grids are drawn in a `DxuiListView` in Details, as an archive's
  rows are.
- **Copy out**: `HostFileNaming::ConvertedKind` is replaced by `FileFormat`
  plus the existing BASIC and text kinds, so `Make` and `Parse` cover every
  suffix in the contract. The drag-out and Get paths in
  `CassoExplorerActions` and `DiskCommandRunner`'s get call
  `FileFormatTable::Export`. The right-drag menu and the Get dialog add the
  raw choice (FR-168).
- **Put**: a suffix from an import row selects `Encode`; the put dialog's
  type choice lists the import rows the destination supports.
- **Pictures**: super hi-res is decoded to BGRA in the core with each
  line's palette, and never passes through the CRT pass. LZ4FH is
  decompressed to an 8 KB hi-res page and drawn by `PicturePreview`, so the
  Display page's monitor applies. Fonts and icons are drawn onto a sheet by
  `GlyphSheet`, in the core.
- **Gutenberg**: `GutenbergVolume`, read-only, behind `IVolume` beside the
  other volume classes; `VolumeKind` gains `Gutenberg`. Writes fail with the
  read-only error the other volume classes return for a locked disk.
- **P-code**: `PCodeDisassembler` in CassoCore beside `Disassembler`, over
  one opcode table for the p-code version Apple Pascal 1.1 to 1.3 compile.

### Component split

Each component is built as Shell/Components are: a class with a
reference to the class it comes from, which declares it a friend and has
it as a member. A component has the state it uses, and inside the class a
caller calls a component's method through the owner's member, as
`m_links.EditLink (name)`. A public method that other classes call stays
declared on the owner as an inline call to the component its body moved
to, so its callers do not change. A function a component shares with another
stays where most of its callers are. Statics that tests call move with
their area, and the tests follow them.

| Class | Components | Left in the class |
|---|---|---|
| `CassoExplorerWindow` | links (connections, bootstrap, firewall, link drives, activity log); drag and drop (drop target, host drops, right-drag menu, drag out, tree and disk drags); tabs (strip, tab drag, tear-off, tab menu); preview pane (fill, CRT picture, shell preview, hex and text settings, find, picture and text menus, archive rows, `PreviewBytes`, `FileBytes`); address bar (segments, typed paths, suggestions, history and roots menus, search box); menus (list, tree and header menus, Open with, New, pins, packaged and Windows commands, verb glyphs and SVGs); commands (`Dispatch`, `IsEnabled`, `IsChecked`, `RunVerb`, raw verbs, outcomes); file operations (rename, undo, paste, delete, properties, Casso targets); input (`OnMouse`, `OnKey`, focus stops, toolbar routing); tips (hover, tree, list and status tips); folder sync (watched folders, columns, folder views, known folders, Quick access, drives) | creation, layout, theme, the list's fill, timers and messages |
| `CassoExplorerBrowser` | listing loads (host, shell, Recycle Bin, roots, images, Apple drives, link items); preview (`UpdatePreview` and each kind of preview); cells (columns, cells, icons, formatting) | navigation, selection, sorting and grouping, tabs |
| `CassoExplorerActions` | Apple-drive operations (puts, gets, link disks, disk images over the link); copies and extraction (put, copy, extract, collision names, capacity); go-to and search parsing | verbs, plans, delete, rename, create |
| `DxuiListView` with `DxuiListViewItems.cpp` | scrollbars (both orientations, on `DxuiScrollbar` where it fits); groups and lines; header (paint, press, column order, slides); keyboard navigation; item layouts (icons, tiles, list) | rows, columns, selection, the details rows' paint, mouse dispatch |
| `Win32ShellItemVerbs` | menus and Open with; Recycle Bin; namespace (shell folders, navigation roots, desktop, pinned); search (index and walks); transfers (clipboard, paste, drag, move, rename) | `IShellItemVerbs`, implemented by forwarding |
| `DxuiHexView` | row layout (line index, offsets, cells); formatting (values, text, code pages) | selection, input, paint |
| `CassoLinkHost` | the ADTPro server (requests, directory, get, put, virtual drive) | Casso's protocol |
| `CassoLinkSession` | the connector (bootstrap, connect, open stream, await program); whole-disk transfers (read, write, format timing, unreadable list) | the queue, the run loop, operations |
| `ProDosVolume` | a writer for writes and deletions | reading and the integrity report |
| `SettingsPanelState` | JSON extraction and building; connectors and the printer | the panel's state and setters |
| `DxuiTextRenderer` | render targets (texture, deferred, offscreen); icons (vector, SVG, bitmaps) | text, shapes, fonts |
| `DxuiPopupMenu` | painting; metrics and scrolling | rows, hover, keys, child menus |
| `DxuiTabStrip` | painting (standard and Explorer styles); drag slides | tabs, selection, scrolling, input |

`DxuiTreeView` is at the limit and keeps its shape unless a seam appears
while the others are split.

Order: the window first, then the browser, actions, list view, shell verbs,
hex view, link host, link session, then the grown files. Each class is one
commit, with the build, CheckStyle, the unit suite and the CassoLink
scenario suites passing. At the end: the full unit and scenario suites,
Release, ARM64 and the code analysis rebuild, then one review agent reads
the result. The laptop session stays off these files until the phase ends.

## Risks

- **032 timing**: phase 6 is the only gate; everything before it merges
  on its own if 032 runs long.
- **OLE drag on the UI thread**: `DoDragDrop` blocks; the preview timer
  and tooltip must tolerate a paused loop, as the caption-drag stopgap
  already does.
- **Prefs races**: avoided by the two-file design; the residual race is
  two Casso Explorer windows appending known folders at once, closed by
  read-merge-replace under a named mutex in `KnownFolderStore`.
- **Video modes' `MemoryBus` constructor argument**: a default-constructed
  bus is never read when `videoRam` is non-null; a test asserts that with
  a bus that fails on read.
- **Master renames mid-branch**: merge master after each phase.
- **Polled serial at 115,200 baud on a //c**: about 89 cycles per byte. The
  receive loop is cycle-counted in the emulator before it runs on the
  owner's //c; 57,600 baud is the fallback, and SC-027 is met at it with a
  smaller margin.
- **ADTPro's undocumented details**: the CRC, RLE and timeouts come from
  recordings (R15). A recording that does not settle one blocks phase 18,
  not the link: Casso's own client uses neither ADTPro's RLE nor its CRC.
- **The shim's new address**: $3B00, as of 2026-10-26, is in hi-res page 1.
  The program draws only text, and a program that grows past $39FF fails
  the build's size check rather than overwriting the shim's copy of the
  zero page.
- **Card features slipping**: phase 23 waits on 042 and 043; everything
  before it runs on the //c.
- **Saved links from older builds**: an `Emulated` link is dropped on load,
  and any other link's name is made again from its settings; of two saved
  links with the same name, only the first is listed. The old
  `Documents\ADTPro` folder and its help file are left where they are,
  since the folder can contain the user's own disks.
- **A path that escapes the shared folder**: `..`, a drive letter, a UNC
  path or a junction. Every ADTPro path is resolved to its full form and
  compared with the folder's, after the folder's own junctions are
  resolved, and anything outside fails with ADTPro's error reply.

## Phase 2 Preview

`/speckit-tasks` generates tasks.md following the seven phases, one
commit per phase, with the 032 merge as the first task of phase 6.

## Phase 30: Group by, Search options and menus (Session 2026-10-31)

`GroupChoices` has File Explorer's Group by rows per folder type. `RowGrouping` adds fixed fields for Folder, Original Location, Date Deleted and Relevance, and a range of fields for property columns. `Win32PropertyColumns` reads each value's group label on its thread, and `ExplorerListPane` rearranges rows as values arrive.

`SearchQuery::Options` follows the query in a search's id, so a search with other options is another location. Filter words go to the index as typed, and `SearchQuery::MatchesFilters` tests them again on each result. `Win32ShellSearch` walks for zips and file contents.

`CassoExplorerListings` has the latest items per key. A slow read publishes progress through `IShellItemVerbs::s_listingProgress`, and an arrival is acted on only while a read is finished or under way, because a progress message that outlives its read would start another.

`ExplorerListMenus::AddBackgroundRows` has the rows particular to a folder. `Win32PackagedCommands` initializes store commands from their registry key, hosts commands with `CommandSite`, and invokes them under a structured exception guard.

MAC Address has no canonical name. `Win32PropertyColumns::GetKey` takes the key's text, `{656A3BB3-ECC0-43FD-8477-4AE0404A96CD} 12294`.

## Phase 31: Full Send prefix, speed and folder row (Session 2026-11-01)

`FullSendDriveCheck::ReadStableTrack` stops at the first whole read, and `RunRound` passes over the drive just sent unless its disk changed during the read. That is 36 track reads per DOS 3.3 disk on one drive, down from 42. The arm's moves between tracks 0 and 17 stay, as the fingerprint needs both before the read and the catalog track again after it.

The prefix follows the folder and extension from `CassoExplorerPrefs` to `LinkOperation::imagePrefix`. The Full Send row is an `adtpro:<path>` node under CassoLink's root, so it has the same path tip as an ADTPro server's folder.

## Order of the remaining work

The spec's Roadmap sets the order. Stories 19 to 21, large images, resource forks and archives, come before Phase 32, after the 040-disk-inspector merge. Phase 33 plans them with Stories 22 to 38.

## Phase 32: File types (Session 2026-11-08, tasks.md Phase 35)

Story 18, as in Design's File types. Order, each step with its tests:

1. The contract's *notes* cells filled from CiderPress II's notes and the File Type Notes they cite; `FileFormatTable` with `Identify` and every row's match, and the fixtures: a file of each format saved by its program run in Casso, or taken from a disk image the owner has.
2. `DecodedFile`, `RtfWriter`, `CsvWriter`, `GlyphSheet`; `PreviewContent`'s document and grid kinds; `DxuiTextView`'s styled spans and row alignment.
3. Text and code: Pascal textfile both ways, random-access text, Merlin both ways, S-C Assembler, LISA in each version, Business BASIC.
4. Code files: `PCodeDisassembler` and Pascal codefiles; OMF.
5. Business: AppleWorks WP, DB and SS, AppleWorks GS WP, Teach, VisiCalc, Magic Window; `GutenbergVolume` and Gutenberg documents.
6. Pictures and fonts: super hi-res plain, packed, Apple Preferred and Paintworks; 3200-color plain, DreamGrafix and `.3201`; IIgs animation first frames; LZ4FH; Print Shop and Print Shop GS clip art; Applesoft shape tables; IIgs icons; Apple II, Apple /// and Fontrix fonts; Print Shop fonts; IIgs bitmap fonts. Then the record length and character set choices in the preview (FR-160, FR-173).
7. Copy out and put: `HostFileNaming`'s suffixes, the drag, Get and right-drag paths, the put dialog's type choice, `DiskCommandRunner`'s get and put.
8. Validation: quickstart §7d, SC-047 to SC-049 in validation.md.

Constitution re-check: I, EHM and class-static helpers in every decoder; II, every decoder is a pure function tested on fixture bytes, and no test opens a host file; V, a table of formats and no plugin layer (R35); VI, nothing is added to an executable. PASS.

## Phase 33: Stories 19 to 38 (Session 2026-11-09, tasks.md Phases 36 on)

Stories 19 to 38, FR-175 to FR-242, research R36 to R57, contracts
[volumes-and-archives.md](contracts/volumes-and-archives.md),
[cassolink.md](contracts/cassolink.md)'s Modules section and
[file-types.md](contracts/file-types.md)'s added rows. The order is the
Roadmap's. Each step is one or more commits, each with its tests, and each
step ends with the unit suite, the scenario suites it touches and CheckStyle
passing.

### Technical context added

**Dependencies**: bzip2 (BSD-style), libvorbis and libogg (BSD), vendored
under `External/` with their license files, and Windows' Media Foundation MP3
encoder. No GPL code. CiderPress II's notes (Apache 2.0), Apple's File Type
Notes, Inside Macintosh: Files, the Z-Machine Standards Document and the
programs' manuals are the format sources (FR-171).

**Test targets outside Casso**: AppleWin, MAME, KEGS and GSplus, launched by
scripts in `scripts/EmuTargets/`, each with its serial port or network card
on TCP. Each is run manually for the stories that list it, and the results go in
`validation.md`; the unit and scenario suites never start them.

**Performance**: SC-054's 32 MB volume at 115,200 baud is about 47 minutes a
direction, so resuming (R42) is part of the design rather than a refinement.
SC-055's capture time is met by sending repeated reads only where they differ
(R43). SC-064's walk of 5,000 images runs on a worker thread and lists rows as
they are found.

### Source layout added

```text
CassoEmuCore/
├── Devices/Disk/
│   ├── VolumeLayout.h                 # NEW: Dos140K, Dos13, Blocks (R36)
│   ├── IBlockStore.h, FileBlockStore.h/.cpp, MemoryBlockStore.h/.cpp
│   ├── Containers/                    # NEW: TwoImgContainer, DiskCopy42Container (R37)
│   ├── Archives/                      # NEW: NuFxArchive, NuLzw, SqueezeDecoder, LzcDecoder,
│   │                                  #      BinaryTwoArchive, GzipFile, ArchiveVolume, ContainerPath (R39)
│   └── Partitions/                    # NEW: PartitionLayout and one class per layout (R50)
├── Machines/Apple2/Common/
│   ├── HfsVolume.h/.cpp, HfsBTree.h/.cpp        # NEW (R51)
│   ├── SosVolume.h/.cpp, RdosVolume.h/.cpp      # NEW (R52)
│   └── NibblizationLayer.cpp                    # 5-and-3 codec (R49)
├── CassoLink/Apple/Modules/           # NEW: Block.s, Capture.s, Cassette.s, Scc.s,
│                                      #      PascalFirmware.s, Cs8900a.s, Lan91c96.s,
│                                      #      VirtualDrive.s, SosInterp.s (R40 to R48)
├── CassoLink/Session/                 # CassoLinkBlockTransfer, CassoLinkCapture, CassoLinkResume
├── Devices/Tape/TapeRecordingWriter.h/.cpp, TapeRecordingVolume.h/.cpp   # NEW (R46)
├── Audio/WasapiCapture.h/.cpp         # NEW (R45)
├── FileTypes/VisiCalcEvaluator, WizardryScenario, ZMachineStory          # NEW (R56, R57)
├── CassoExplorer/Window/Managers/ExplorerPreviewManager.h/.cpp            # Expand, previous and next, View as (R53)
├── CassoExplorer/Model/CollectionWalk, DiskIdentity, ResultsLocation     # NEW (R54)
└── Seams/RawDevice/                   # NEW: RawDeviceServer (elevated), RawDeviceClient, IRawDevice (R50)
CassoCore/
├── IntegerBasicTokenizer.h/.cpp, BasicRenumber.h/.cpp, BasicCrossReference.h/.cpp   # NEW (R55)
External/
├── bzip2/, libogg/, libvorbis/        # NEW
scripts/EmuTargets/                    # NEW: AppleWin, MAME, KEGS, GSplus launchers
```

### Order

1. **Large volumes (Story 19)**: `VolumeLayout` threaded through
   the volume classes and `GetBlockByteOffset`, so that today's volume tests
   run as they are; `Blocks` loads and saves; `TwoImgContainer`,
   `DiskCopy42Container`; the size checks; New disk's and `casso disk
   create`'s sizes; the raw block dialogs at any size; `IBlockStore` and its
   two implementations.
2. **Resource forks (Story 20)**: storage type 5 in the reader and
   writer; `FilePayload`'s forks; AppleSingle and AppleDouble with resource
   forks; the Details columns; the copy rules of FR-182.
3. **Archives (Story 21)**: `NuLzw`, `SqueezeDecoder`,
   `LzcDecoder`, bzip2 and gzip; `NuFxArchive` and `BinaryTwoArchive`, read
   then build; `ArchiveVolume`; `ContainerPath` and nested opening; Test
   (FR-188). Before it, check what Casso Explorer does today with an image inside a
   ZIP, as the Roadmap sets.
4. **File types (Story 18)**: as Phase 32 plans it, then
   `VisiCalcEvaluator` (Story 22).
5. **Link modules and block devices (Story 23)**: Load module
   and the module header; the block module; `CassoLinkBlockTransfer`;
   `CassoLinkResume`; the device nodes. Tested in Casso once it has #101's
   card, and in AppleWin and MAME by script until then (FR-194).
6. **raw capture (Story 24)**: the capture module; the stream
   builder and WOZ 2 writer with TMAP; Full Send's option; Archon on the
   owner's //c.
7. **virtual drives (Story 25)**: `CASSOLINK.SYSTEM`, the driver,
   GETBUFR, the journal.
8. **cassette disks (Story 26)**: `WasapiCapture`; the cassette
   module; ADTPro's audio client served; `CassettePort` capture in the
   scenario tests.
9. **tape recordings (Story 27)**: `TapeRecordingWriter` for WAV,
   MP3 and Ogg; `TapeRecordingVolume`; disk audio.
10. **more interfaces (Story 28)**: the SCC module and IIgs
    speed; the Pascal firmware module; the CS8900A and LAN91C96 modules with
    their IP stack; the tests by script.
11. **the Apple /// client (Story 29)**: `SOS.INTERP`; Make
    CassoLink SOS disk; MAME's Apple /// socket bug checked first.
12. **DOS 3.2 and large DOS 3.3 (Story 30)**: the 5-and-3 codec;
    `.d13`; the VTOC's counts and the Basis 108 bitmap; 13-sector disks over
    the link.
13. **partitions (Story 31)**: `PartitionLayout` and each layout;
    hybrids; copy and replace; `RawDeviceServer` and the elevated process.
14. **HFS (Story 32)**, **SOS (Story 33)**, **Gutenberg writes and RDOS (Story 34)**.
15. **the expanded preview (Story 35)**, **collection tools (Story
    36)**, **BASIC tools and game data (Stories 37 and 38)**.

### Constitution check for Phase 33

| Principle | Status | Notes |
|---|---|---|
| I. Code Quality | PASS | EHM, VerbNoun, class-static helpers in every new class; the vendored libraries are compiled as they ship, outside CheckStyle, as `External/` is today. |
| II. Testing Discipline | PASS | Containers, archives, codecs, volumes, layouts and decoders are pure classes tested on fixture bytes and `MemoryBlockStore`. Link modules run in `TestMachine` scenario tests on Casso's //c, Super Serial Card and Uthernet II, and cassette through `CassettePort`. `IRawDevice` is a seam, so no test opens a drive. The emulator targets are validation, not tests. |
| III. UX Consistency | PASS | Archives, partitions, recordings and results are folders with the list, preview and context menu every folder has. |
| IV. Performance | PASS | Paged stores above 32 MB; resume for long transfers; the collection walk on a worker thread. |
| V. Simplicity | PASS with one entry | Link modules add a load step and an entry table. The alternative is a program that doesn't fit in memory (R40). |
| VI. Thin Executable | PASS | The elevated `/rawdevice` mode is an entry in the core, selected by the command line. |

Complexity Tracking: link modules, as V notes, for the reason in R40.

Post-design re-check: PASS.

## Phase 34: A boot check, a thumbnail and a name (Session 2026-11-13, tasks.md Phase 61)

User Story 43, FR-274 to FR-287, SC-072 to SC-075, R59 to R63.

**What exists.** `MachineHost` and `MachineBuilder` in `CassoEmuCore/Shell`
build every shipped machine with no window; the unit tests' `TestMachine`
is a thin wrapper over them, and the hardware test `AnImage_IsRunWithKeys`
boots a WOZ on one and writes its text screen and hi-res pages. A machine's
`MachineRefs::activeVideoMode` draws its screen into a pixel buffer, and
`PicturePreview::EncodePng` makes a PNG of one. A Full Send's manifest has
each image's content hash.

**What is added, in the core, so the unit tests cover it.**

- `CassoEmuCore/DiskCheck/BootProbe`: a machine with no window, a disk
  image mounted in slot 6, run in slices to a limit. It samples the screen,
  the drive's head and motor and the program counter, and returns a
  verdict, the last frame as pixels and the text screen's rows (R59, R60).
- `CassoEmuCore/DiskCheck/BootTitle`: the line of a text screen that reads
  as a title, or none (R61).
- `CassoEmuCore/DiskCheck/ThumbnailStore`: the cache folder, the alternate
  data stream, and the record beside each picture: the verdict, whether the
  user set it, and the image's size and time for finding its hash without
  reading the file again (R62).
- `CassoEmuCore/DiskCheck/GivenNames`: a name for each fingerprint, in the
  cache folder (R63).

**What is added in Casso Explorer.**

- A worker thread with a queue of images to boot, one at a time, behind a
  Full Send's reads. Full Send and Capture raw disk queue each image they
  write; the list queues each image in view that has no thumbnail.
- The boot result in the manifest (a column added at the end, read as
  unknown from an older manifest), the Full Send window's list and
  activity, and the Apple's screen at the next pause.
- The thumbnail in the icon views and the preview pane; Remove thumbnail on
  a disk image's menu; removal on delete; Clear thumbnails in Options.

**What is added in Casso.** A command on the disk's menu that makes the
screen the mounted image's thumbnail, through `ThumbnailStore`.

**Order.** `BootProbe` and its verdict first, against the saved captures
of 2026-11-13, as SC-072 is the outcome the owner required. Then the store,
the Full Send hook and the window; then the list's thumbnails; then the
name; then the commands.

**Risks.** A machine's ROMs are the user's files: with none installed there
is no boot, and the result is unclear with that reason. A boot costs
seconds of one core, so a folder of hundreds is minutes of background work;
the queue takes the images in view first. An alternate data stream changes
a file's last write time unless it is restored, and the manifest's hash is
of the unnamed stream alone, so the stream doesn't change it.

## Phase 35: Opening an image in a temporary machine (Session 2026-11-24)

User Story 44, FR-311 to FR-318, SC-079 and SC-080, R65 to R69.

**What exists.** `CommandLineParser` takes `--machine`, `--disk1`, `--hd`
and `--smartport`. `EmulatorShell::BuildMachineDevices` applies `--hd` and
`--smartport` through `BlockDeviceAttachments::Apply` to a copy of the
config that is never saved, but `Apply` fails when the slot has no card.
The embedded stock configs are what `UserConfigStore::SaveDelta` diffs a
saved machine against. A hard disk card runs `CassoBlockFirmware` when its
ROM is missing or the slot sets `cassoFirmware`, and `CassoBlock.s` uses
6502 instructions only. `FileAssociations` registers six floppy types with
`--disk1`, and `Package.appxmanifest` registers the same six with an Open
verb and an Open in Casso Explorer verb. `LaunchCommand` composes Casso
Explorer's Open in Casso as `--disk1`.

**What is added, in the core, so the unit tests cover it.**

- `CassoEmuCore/Config/LaunchPlacement`: a pure function from the image's
  facts (`DiskImageFacts`: 5.25-inch or block, size in blocks) and a stock
  `MachineConfig` to a `LaunchPlan`: the changed copy and the attachment, or
  a reason the model can't take the image (R65, R66).
- `CassoEmuCore/Config/StockMachines`: the stock model ids accepted with
  `--launch`, and the embedded config for each, without the user's delta
  (R67).
- `--launch <image>` in `CommandLineParser` and its usage row; `--machine`
  with `--launch` resolves through `StockMachines` only.
- `MachineConfig::isTemporary`, set on the copy `LaunchPlacement`
  returns. `UserConfigStore`'s writes of `UserPrefs.json` return S_OK
  without writing while the running machine's config has it (R68).
- `FileAssociations`: the block types, the `--launch` command, and an Open
  on submenu under each type's ProgID (R69). `RegisterForInstall` already
  replaces a registration whose command differs.

**What is added in Casso.** The title bar suffix for a temporary machine,
and the notice that reports why a model can't take an image, displayed before
any machine is built.

**What is added in Casso Explorer.** An Open on submenu on a disk image's
context menu, and `LaunchCommand` composing `--launch` and `--machine`.

**What is added in the package.** `Package.appxmanifest`: the block types,
`--launch` on every Open verb, and one verb per stock model (R69).

**Order.** `LaunchPlacement` and its tests first, since SC-080 checks
every model against three image sizes. Then `StockMachines`, `--launch`
and the save guard, which SC-079 checks. Then the associations, the
package and the two menus.

**Risks.** The guard covers the store's writes of `UserPrefs.json`; a save
written around the store would escape it, so a unit test runs a temporary
session through a settings change and asserts the mock file system has no
writes. A user who changed a stock machine's ROM files on disk gets those
files, since ROMs aren't part of the config.

### Constitution check for Phase 35

| Principle | Status | Notes |
|---|---|---|
| I. Code Quality | PASS | EHM, VerbNoun; `LaunchPlacement` and `StockMachines` are class-static. |
| II. Testing Discipline | PASS | Placement is pure and tested per model and image size; the save guard is tested on a mock file system; associations on the mock registry. |
| III. UX Consistency | PASS | The Open on submenu matches File Explorer's other submenus; a refusal is a notice, as `--hd` refusals are. |
| IV. Performance | PASS | Placement reads the image's header only. |
| V. Simplicity | PASS | One config flag, checked at the one write; the placement adds a card through the existing config, not a new device path. |
| VI. Thin Executable | PASS | `--launch` is parsed in `CassoCore` and acted on in `CassoEmuCore`. |

Post-design re-check: PASS.

## Phase 36: Full Send from 3.5-inch drives (Session 2026-11-28, tasks.md Phase 72)

FR-319 to FR-328, SC-081 to SC-083, R70 to R76. The owner approved the
design on 2026-11-28.

**What exists.** `CassoLinkFullSend` sends drives 1 and 2, a 16-sector
track at a time through `IFullSendLink::ReadTrack`. `FullSendDriveCheck`
has a record for each of two drives, and `FullSendKey` has `Drive1` and
`Drive2`. A 3.5-inch drive is a block device, drive
`CassoLinkBlockDevices::kFirstDrive` or later, listed by the block module
(`Block.s`) with its slot, unit, blocks and SmartPort type.
`CassoLinkBlockTransfer` reads a whole device in ascending runs, and
`Block.s` reads each block of a run through the firmware and sends it
before it reads the next. `CachingBlockStore` reads a file operation's
blocks in chunks of 16 in the order of the requests. `Block.s` has READ, WRITE and
STATUS calls and no CONTROL call. `Program.s` runs a IIgs at 1 MHz from
its start to its end.

**What is added on the Apple, in `Block.s`** (block module version 3).

- A read of a run fills a buffer with the run's blocks, then sends them
  (R74). The buffer is `$6800` to `$8FFF`, 20 blocks, on every Apple. List
  block devices' reply has the buffer's size in blocks, so the PC is the
  one place where a run's length is chosen.
- Eject: a SmartPort CONTROL call with code 4 to a unit (R72).
- Wait for a disk or a key: the keyboard is read as Wait for key reads it,
  and every half second each unit in the request gets a STATUS call. The
  reply is the key, or the first unit with a disk (R73).
- On a IIgs, the speed register is set to fast around a firmware call and
  the CRC of a block, and to 1 MHz again before a byte is sent or a wait
  is counted (R75).

**What is added in the core.**

- `FullSendDrive`, a record for a drive of the round: its number, slot,
  unit, blocks and label. Drives 1 and 2 are the Disk II drives. A
  3.5-inch drive has its number in the block list, from
  `CassoLinkBlockDevices::kFirstDrive` to 8, which is also its number in
  Casso Explorer; a hard disk in the list is a number with no drive in
  the round. `IFullSendLink::GetBlockDrives` returns the 3.5-inch drives,
  `FullSendDriveCheck` and `FullSendStatus` have a record for each of the
  8 numbers, and `FullSendKey` has `Drive3` to `Drive8` (R70).
- `IFullSendLink` gains `ReadBlocks` for a 3.5-inch drive's fingerprint
  and disk, `Eject`, and a `WaitForKey` that also takes the drives to
  poll. `CassoLinkFullSend` implements them through `CassoLinkBlockDevices`
  and `CassoLinkBlockTransfer`.
- `FullSendDriveCheck` for a 3.5-inch drive: blocks 0 and 2 to 5 read
  twice, their hash looked up in the manifest; `$2F` is no disk (R71). The
  record has the fingerprint last ejected from the drive, and a disk with
  that fingerprint is listed in the pause and not ejected (R72).
- `Disk35Zones`, a pure function from a block of an 800K or 400K disk to
  its track and side and the last block of that side and track (R74).
  `CassoLinkBlockTransfer` requests runs that end there when the device is
  a 3.5-inch drive. `CachingBlockStore::LoadChunks` reads its missing
  chunks in ascending order.
- The image: `.2mg` by default through the existing 2MG writer, with the
  write-protect flag from the unit's STATUS (R76). The name is the volume name
  through `BlockVolumeOpener`.
- `FullSendManifest`: a size column and the unreadable blocks. A manifest
  written before this phase is read with the columns absent.
- The boot check (Story 43) boots an 800K image on the stock //c Plus. A
  ProDOS volume whose startup file is a GS/OS or ProDOS 16 system file is
  given the result that it requires a IIgs, before any boot (R76).

**What is added in Casso Explorer.** The Full Send window's rows for a
3.5-inch drive, with the disk's size, and `.2mg` or `.po` for 3.5-inch
disks on the Full Send page of Options.

**Order.** The buffered run and `Disk35Zones` first (T1470), since they
change the block module's version and every later task reads through
them. Then eject and the wait (T1471), the drives and the session
(T1464), the Apple's screens (T1465), the window and manifest (T1466), the
checks (T1467), the scenario tests (T1468) and MAME (T1474). The chunk
order (T1472) and the IIgs speed (T1473) are independent of the rest.

**Risks.** The owner has a //c with no 3.5-inch drive, so eject, `$2F` and
the STATUS poll are checked in Casso's emulation and in MAME only; every
failure of a firmware call is treated as a drive with no disk, and a
failed eject is ignored. A UniDisk 3.5 has a processor that does the
reading, and its time for a run may differ from an Apple 3.5 Drive's; both
are measured (SC-082). If MAME finds a drive whose STATUS reports a disk
late, the wait reads block 0 in its place. The estimates in R74 are from
the disk's geometry and are replaced by measured times in validation.md.

### The 800K boot disk's block 0 loader (T1476, built as T1551)

A 3.5-inch drive's firmware loads block 0 at `$0800` and jumps to `$0801`
with the slot times 16 in X. This is the ProDOS boot protocol, and the
//c Plus's ROM 05, a IIgs's slot 5 SmartPort, and the UniDisk 3.5 card on a
//e all follow it.

The loader, in `BlockBootBuilder`, takes `$Cn` from X and reads the
firmware's ProDOS block driver entry from `$CnFF`; the entry is `$Cn00`
plus that byte, as on every ProDOS block device. The loader calls the
driver with ProDOS's parameters: `$42` the command, 1 to read, `$43` the
unit, `$44`-`$45` the buffer, and `$46`-`$47` the block. It reads blocks 1
onward a page pair at a time to the payload's load page, then jumps to the
payload's entry. A failed read jumps to the monitor at `$FF69`. Through the
ProDOS entry, the same loader works with each firmware, with no SmartPort
call or unit number.

The universal disk has an 800K form: `LinkProgram::BuildUniversalBlockBootDisk`
puts the universal payload, the same one the 140K disk boots, at
`kUniversalAddress` from block 1. Its tests run the loader on the 65C02
against a fake driver, and boot the disk on the emulated //c Plus and on
the emulated //e with a UniDisk 3.5. The IIgs boot is tested in MAME
(T1474).

### The overlay: the Full Send screen code out of the resident program

**Status: deferred until a change no longer fits.** The drive rows, eject
and the wait for a disk took the program past `PAGEBUF` at `$3800` in its
fault-injection build. Most of the overflow was padding: `msfind` and the
player each began a page. They now begin a page only when their timed
loops would cross one, ahead of every fault hook, which left the shipped
6551 build at `$3683` and its fault build at `$37AD`. The overlay is the next
step after that. The module area, `$5000` to `$8FFF`, is
the disk buffers, and the block module is loaded there while a 3.5-inch
Full Send draws its screen, so neither the screen code nor Krunch, whose
reads and writes use the disk buffers, can be a module.

**Memory.** `CassoEmuCore/CassoLink/Apple/MemoryMap.md` is the map. Outside a
krunch, `$4400` to `$46FF` is unused in every build; Krunch's file tables are
at `$4400` to `$45FF` during a krunch. The scenario rig fills the area with a
pattern once the link is ready, and the file operations, a disk's read and
write and a Full Send check it at their end, on every machine.

**The overlay** (`Modules/FullSendScreen.s`) is a module's file in format:
the magic, an id apart from the modules', a version, `PROGVER`, its length, its CRC and its
requests, assembled at `OVLBASE`, `$4400`, and ending below `OVLLIMIT`,
`$4700`.

- Its requests are Session screen (`CMDSCREEN`) and Wait for key
  (`CMDWAITKEY`). `doscreen`, `dowaitkey`, `fschrome`, `fsprog` and
  `bartext` move into it.
- `fsmode`, `fsclear` and `fsleave` stay in the program, since `cancel` and
  a quit call them with or without the overlay.
- `showprog` draws a read's progress at a drive's row through
  `fsprogv`, a `JMP` the overlay's check points at `fsprog` and that is an
  `RTS` with no overlay.
- The program dispatches a command it lacks to the overlay's table first,
  then to the module's.

**Load module.** An offset with bit 15 set is into the overlay, from
`OVLBASE`, and is checked against `OVLLIMIT`. `$FFFE` alone checks the
overlay, as `$FFFF` checks the module, and the reply is the overlay's id and
version. `modcheck` takes the area's base, so both checks share it. A store
into the overlay clears `ovlok`, and `dokrunch` clears it along with
`modok`.

**On the PC.** `CassoLinkHost::EnsureOverlay` loads and checks the overlay
as `EnsureModule` loads a module. `CassoLinkFullSend` calls it before the
session's first screen and after a krunch. The program's version and the
overlay's are raised together.

**Tests.** A unit test assembles the overlay and checks that it ends below
`OVLLIMIT`, and that the program in every build ends below `PAGEBUF`. The
link program's hash test takes the new version. The Full Send scenarios run
on every machine, the //c Plus's 3.5-inch drives with the block module
loaded among them.

### Constitution check for Phase 36

| Principle | Status | Notes |
|---|---|---|
| I. Code Quality | PASS | EHM, VerbNoun; `Disk35Zones` is pure. |
| II. Testing Discipline | PASS | The session runs on the fake link with scripted 3.5-inch drives; the block module's run, eject and wait run on the 6502 in the unit tests; MAME is outside the unit tests and its results go to validation.md. |
| III. UX Consistency | PASS | A 3.5-inch drive has the row, bar and tones a Disk II has; the new text waits on the owner (FR-328). |
| IV. Performance | PASS | A run is read before it is sent, and SC-082 has the measure. |
| V. Simplicity | PASS | One numbering of drives for both kinds; one buffer size for every Apple. |
| VI. Thin Executable | PASS | All of it is in `CassoEmuCore`. |

Post-design re-check: PASS.

## Phase 37: A capture module for a machine with a language card (Session 2026-11-28, tasks.md Phase 71)

T1458 to T1460, R77 to R80. This is the design T1458 calls for before its
code.

**What exists.** The capture module (`Capture.s`, version 14) reads 55
pages, about 2.2 turns, into `CAPBUF` and sends them encoded: the first
turn's values, then the second turn as copies of the first, then the marks.
On the owner's //c a read has a median of 2.67 s, and the first turn's
values are about 25 of its packets at 44 ms each.

**Measured before the design.** The encoding below was run on the saved
reads of three captures of Karateka side A from the //c (R77). A later read
of a whole track falls from about 28 packets to about 3. A position's first
read, a read with no revolution and most reads of a quarter track are sent
as they are today. The mean over a capture falls from 33.8 packets a read
to about 14.5. The link log of the 2026-11-28 capture has where a read's
time goes (R77), and by it the estimate for a capture is about 21 minutes,
against the 30 measured and the 10 of this phase's goal: the compare of a
read with its predecessor takes time with no packet sent, and the stored
turn doubles the bytes compared.

**The second module** (`CaptureCard.s`, module id `CM`, kind 2).

- Memory. The module's code is `$5000` to `$5AFF`, the read loop's copies
  included, and `CAPBUF` is `$5B00` to `$8FFF`: 53 pages, 2.1 turns of a
  6,468-byte track. The stored turn is the language card's `$D000` to
  `$FEFF` in bank 2: the first 47 pages of a read, 1.86 turns, each byte
  with its top bit set. `$FFFA` to `$FFFF` of the card's RAM are the three
  vectors.
- Request. The delay byte has two more bits: `$40` to compare the read
  with the stored turn, and `$20` to store this read once it is sent. A
  read with no revolution is not stored.
- The stored turn's place (R78). With `$40`, the module searches the stored
  turn for the read's 32 bytes at 256 and its 32 at 1,280, and the reply
  has the place of the read's first byte in the stored turn after the
  revolution's length, `$FFFF` when the search fails.
- Tokens (R79). A value and the two tokens of version 14, and one more:

      0 0 d    the predecessor moves by d bytes, signed, from here

  A byte's predecessor is the stored turn's byte for a page before the one
  copies from this read start at, when all 256 of the page's predecessors
  are in the stored turn, and the byte a revolution earlier after that.
  After a copy ends, at each of the next 32 values, the predecessor moved
  by 1, -1, 2 and -2 is compared, and the token is sent for the first
  with 12 matching values. The move is cleared where the predecessor changes from the
  stored turn to this read.
- The card's switches (R80). The store writes the card with the ROM read
  (`$C081` twice), so no vector is read during it. The search and the
  encoding read the card (`$C080`). `emitb` switches the ROM in (`$C082`)
  before the program's `sendpage` and the card in after it, and the ROM is
  in when the request ends. Every path out of the module's code is one of
  those two.
- Vectors. The store writes the card's `$FFFA` to `$FFFF` with the
  addresses of three stubs in the module, each `BIT $C082` and a `JMP`
  through the ROM's vector. Control-Reset on a ][ Plus with a card in the
  search or the encoding goes through the stub to the ROM's reset and from
  there to the program's `exitlink`, as today. A //e and a //c switch the
  ROM in on a reset themselves. The program runs with interrupts off, so
  the IRQ stub is for a `BRK` alone.

**On the PC.** `CassoLinkCapture` has the stored turn it last requested:
the first 47 pages of that read when its reply had a revolution. It sets
`$20` on a position's first read and on the read after one whose reply had
no place, and `$40` when it has a stored turn. A capture reply that fails
clears it, since the Apple may or may not have stored the read. The
decoder takes the stored turn and applies the same rule for a byte's
predecessor (T1460). The second module's reads are 53 pages, so the page
count comes from the module in use.

**Which machines** (T1459). The program reports a language card that is
present and free. The card's RAM is written and read back, with the byte
put back. A card with ProDOS in it (`$BF00` and `$BF03` are `JMP`) is not
free: the stored turn would be written over ProDOS's code, and the program's
exit returns to BASIC under it. Such a machine uses version 14. On a ][
with Integer BASIC or Applesoft loaded into the card by DOS 3.3, the
stored turn replaces it; its byte at `$E000` has its top bit set, so DOS's
`INT` or `FP` reports LANGUAGE NOT AVAILABLE.

**Tests.** In `UnitTest/CassoLink/CaptureProgramTests.cpp`, on the 6502:
a second read of a track is sent in the packets the PC's encoder predicts;
a track read with a byte more in a gap is followed through the move token;
the same disk through each module builds the same WOZ; the ROM is in after
a request, after Escape during a packet, and after a reset in the encoding
on a ][ Plus with a card; a read with `$40` and no stored turn's place is
decoded. The //c's time goes to validation.md (T1462).

**Risks.** 53 pages are 632 bytes more than two turns of Karateka's
tracks, where 55 are 1,144; a track longer than 6,784 bytes has less than
two turns in a read. The gain depends on how alike two reads of a track
are, which the saved reads have for one disk and one drive; the first
capture on the //c is compared with the estimate before T1458 is closed.

### Constitution check for Phase 37

| Principle | Status | Notes |
|---|---|---|
| I. Code Quality | PASS | The decoder's predecessor rule is one pure function that the encoder in the tests shares. |
| II. Testing Discipline | PASS | Both modules run on the 6502 in the unit tests against the same scripted disk. |
| III. UX Consistency | PASS | No new text. |
| IV. Performance | PASS | The estimate is from real reads (R77), and T1462 has the measure. |
| V. Simplicity | PASS | Version 14 is not changed; a turn is stored when the PC's request has the bit, and the card's bytes are the Apple's whole state. |
| VI. Thin Executable | PASS | All of it is in `CassoEmuCore`. |

Post-design re-check: PASS.
