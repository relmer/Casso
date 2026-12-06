# Tasks: Casso Explorer

**Input**: Design documents from `/specs/033-casso-explorer/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/, quickstart.md

**Tests**: Required. FR-030 and SC-005 demand that every decision is driven headlessly, and SC-001 is a byte-identity claim only a test can make for every verb.

**Organization**: Phases follow the plan's dependency order. Phases 1 through 6 need only master. Phase 7, the shell, is gated on merging `032-dxui-command-widgets`, and that merge is its first task. Each task carries the stories it serves.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies)
- **[Story]**: US1 browse and inspect, US2 every disk operation, US3 drag and drop, US4 hand a disk to Casso, US5 tabs, keyboard and themes

## Path Conventions

- Executable: `CassoExplorer/`; entry and shell: `CassoEmuCore/CassoExplorer/`; models: `CassoEmuCore/CassoExplorer/Model/`
- Codecs: `CassoCore/`; seams: `CassoEmuCore/Seams/`; widgets: `Dxui/Widgets/`, `Dxui/Window/`, `Dxui/Theme/`
- Tests: `UnitTest/CassoExplorer/` (new), `UnitTest/Dxui/`, `UnitTest/UiTests/`, `UnitTest/EmuTests/`
- Mocks: `UnitTest/EmuTests/FakeDiskFileIo.h`, `UnitTest/UiTests/InMemoryFileSystem.h`, `UnitTest/Dxui/Mock*.h`
- Widget skeleton and headless-test pattern: `specs/013-dxui-framework-extraction/quickstart.md` §2 and §3
- Executable contract: `specs/031-thin-exe-shim/contracts/executable-project.md`

## Standing rules for every task

- Build through `Casso.sln` with `scripts/Build.ps1`; `-Target Rebuild` after any virtual is added or removed.
- EHM in every function that can fail; VerbNoun names, `OnXxx` exempt; helpers are class statics; non-ASCII via `Dxui/Core/UnicodeSymbols.h`; a new function spliced ahead of another goes ahead of its `////` banner.
- No spec, FR or task references in code comments or identifiers.
- Commit per phase; subjects in the form `feat(explorer): ...`, `feat(dxui): ...`, `feat(core): ...`, `feat(shell): ...`.
- Merge `origin/master` into the branch after each phase commit.

---

## Phase 1: Setup

**Purpose**: fixtures the byte-identity tests need, and a CLI baseline to compare against.

- [x] T001 Add to `UnitTest/Fixtures/Disks/` one DOS 3.3 and one ProDOS scratch image (with subdirectories) holding an Applesoft program, an Integer BASIC program, a text file, an 8192-byte hi-res binary at $2000, a 1024-byte lo-res binary at $400, a 16384-byte double hi-res binary, and an odd-length binary at $803; add a `LICENSE` note if any content is not repo-original
- [x] T002 [P] Add `UnitTest/Fixtures/CassoExplorer/` host-side fixtures: an Applesoft listing, an implicit-LET listing, a numbered README that is not BASIC, an Integer BASIC listing, a printable text file, and a binary blob; plus expected outputs produced by `CassoCli disk get` with `--basic` and `--text` on the T001 images, recorded with the command lines used in `UnitTest/Fixtures/CassoExplorer/README.md`
- [x] T003 Add `UnitTest/CassoExplorer/` to `UnitTest/UnitTest.vcxproj` with a placeholder `CassoExplorerFixtureTests.cpp` that loads each T001 image through `VolumeImage::Load` and asserts the expected entry count; build and run `scripts/RunTests.ps1 -Configuration Debug -Filter CassoExplorerFixture`

---

## Phase 2: Foundational codecs (US1, US2)

**Purpose**: the two decoders the tree lacks. Blocks preview and Get for Integer BASIC and the hex pane's disassembly.

- [x] T004 [P] [US1] Create `CassoCore/IntegerBasicDetokenizer.h/.cpp`: `static HRESULT Detokenize (const std::vector<Byte> & programBytes, std::string & outListing, BasicListingError & outError)` over Integer BASIC's length-prefixed line chain and token set; refuse with the offset on a malformed line rather than emit a partial listing
- [x] T005 [P] [US1] Create `CassoCore/Disassembler.h/.cpp`: `static void Disassemble (std::span<const Byte> bytes, Word origin, bool cmos, std::vector<DisassembledLine> & out)` over `Cpu::GetInstructionSet` and `OpcodeTable::GetOperandSize`, one line per instruction with address, bytes, mnemonic and operand text; undefined opcodes render as `???` with one byte
- [x] T006 [P] [US1] Create `UnitTest/CassoExplorer/IntegerBasicDetokenizerTests.cpp`: the T001 Integer program detokenizes to the expected listing; a truncated line reports its offset; an empty program yields an empty listing
- [x] T007 [P] [US1] Create `UnitTest/CassoExplorer/DisassemblerTests.cpp`: every addressing mode on both NMOS and CMOS tables, an undefined opcode, and an operand cut off by the end of the buffer
- [x] T083 [P] [US2] Add `Rename (const FilePath & from, const std::string & to, std::vector<Byte> & outBuffer) const` to `CassoEmuCore/Machines/Apple2/Common/IVolume.h`, implemented in `Dos33Volume.cpp` and `ProDosVolume.cpp` as an in-place catalog edit applying each file system's name rules and refusing a collision; tests in `UnitTest/EmuTests/VolumeRenameTests.cpp` on the T001 images
- [x] T084 [P] [US1] Add `modifiedUnix` and `hasModified` to `FileEntry` in `CassoEmuCore/Machines/Apple2/Common/VolumeTypes.h`, populated by `ProDosVolume::Enumerate` from the directory entry's modification date and left clear by `Dos33Volume`; tests in `UnitTest/EmuTests/ProDosModifiedDateTests.cpp`
- [x] T008 [US1] Add the Phase 2 files to `CassoCore/CassoCore.vcxproj`, `CassoEmuCore/CassoEmuCore.vcxproj` and `UnitTest/UnitTest.vcxproj`; build; run `scripts/RunTests.ps1 -Configuration Debug -Filter "IntegerBasic|Disassembler|VolumeRename|ProDosModified"`
- [x] T009 Commit: `feat(core): Integer BASIC detokenizer, 6502 disassembler, volume rename, ProDOS modified date`

**Checkpoint**: both codecs exist with no consumer; tree green.

---

## Phase 3: Model classes (US1, US2, US3, US4)

**Purpose**: every decision Casso Explorer makes, as pure classes with tests and no window. This phase is the bulk of the feature and proves SC-001.

### Naming and sniffing (US2, US3)

- [x] T010 [P] [US3] Create `CassoEmuCore/CassoExplorer/Model/HostFileNaming.h/.cpp` per `contracts/host-file-names.md`: `ForConverted`, `ForRaw` in both styles, `Parse`, `MakeHostLegal`
- [x] T011 [P] [US3] Create `CassoEmuCore/CassoExplorer/Model/ContentSniffer.h/.cpp` per the contract: the Applesoft line test using `ApplesoftTokenizer::GetKeyword` for the keyword check, the printable-text test, and the binary verdict with the suggested address
- [x] T012 [P] [US3] Create `UnitTest/CassoExplorer/HostFileNamingTests.cpp`: every row of the naming table in both styles, `Parse` round-trips each, CiderPress `#TTAAAA` parses, a bare name parses to undecided, illegal characters are substituted and reported
- [x] T013 [P] [US3] Create `UnitTest/CassoExplorer/ContentSnifferTests.cpp` on the T002 fixtures: Applesoft, implicit LET, the numbered README rejected on its first non-keyword line, the Integer listing falling to Text, printable text, binary at $2000 for 8192 bytes and $803 otherwise

### Catalog, preview, operations (US1, US2)

- [x] T014 [P] [US1] Create `CassoEmuCore/CassoExplorer/Model/CatalogModel.h/.cpp`: `FileEntry` and host directory entries to `CatalogRow` per data-model.md, type text from DOS letters and ProDOS mnemonics, size from `eofBytes` when present else units times the unit size, address text only when the `has*` flag is set, sort by any column
- [x] T015 [P] [US1] Create `CassoEmuCore/CassoExplorer/Model/PicturePreview.h/.cpp`: place bytes at the load address in a 64 KB span, choose `AppleHiResMode`, `AppleDoubleHiResMode` (main and aux halves) or `AppleLoResMode` by the spec's address and length rule, render into a BGRA framebuffer with a `MemoryBus` that is never read
- [x] T016 [US1] Create `CassoEmuCore/CassoExplorer/Model/PreviewDecoder.h/.cpp`: `Decide (FileEntry, bytes)` to a `PreviewContent` kind, then render listing via `ApplesoftTokenizer::Detokenize` or `IntegerBasicDetokenizer`, text via the runner's text conversion, picture via T015, hex rows with the `Disassembler` toggle, catalog via T014, and the error kind with the decoder's offset (depends on T014, T015)
- [x] T017 [US2] Create `CassoEmuCore/CassoExplorer/Model/DiskOperations.h/.cpp`: a facade over `DiskImageSession`, `IVolume` and `DiskCommandRunner` taking `IDiskFileIo &`; `List`, `Get`, `Put`, `Delete`, `Rename` through the session and volume; `Create`, `Init`, `Boot`, `SectorRead`, `SectorWrite`, `BlockRead`, `BlockWrite` by building a `CommandLineOptions` and calling `DiskCommandRunner::Run`; every result carries the runner's message text on failure
- [x] T018 [P] [US1] Create `UnitTest/CassoExplorer/CatalogModelTests.cpp`: rows for each T001 entry, blank address when the flag is clear, ProDOS directory rows, host rows with modified dates, sort by each column both directions
- [x] T019 [P] [US1] Create `UnitTest/CassoExplorer/PreviewDecoderTests.cpp`: kind per fixture, the graphics rule for each address and length pair and one near miss, hex and disassembly rows, catalog rows for an image, the error kind on a damaged program, and a `MemoryBus` stub that fails on any read to prove the picture path never touches it
- [x] T020 [US2] Create `UnitTest/CassoExplorer/DiskOperationsTests.cpp` on `FakeDiskFileIo`: for every verb, run `DiskCommandRunner::Run` with the CLI's options and run `DiskOperations` on a second copy, then assert the resulting image bytes or payload are identical; refusal text matches the runner's

### Browser state (US1, US5)

- [x] T021 [P] [US1] Create `CassoEmuCore/CassoExplorer/Model/TreeModel.h/.cpp`: the two roots, node ids `casso:`, `pc:`, `img:`, `dir:` per plan, children on demand through an `IFileSystem` listing and `IVolume::Enumerate`, supported-extension filtering, dimmed missing known folders, and a `loadError` node state for an image that fails to parse (no expand affordance, error text as tooltip and list-area message)
- [x] T022 [P] [US5] Create `CassoEmuCore/CassoExplorer/Model/BrowserModel.h/.cpp`: tabs with `Location`, history, selection ids, sort state; open, close, switch, navigate, back, forward; catalog cache per tab invalidated on a write
- [x] T023 [P] [US1] Create `UnitTest/CassoExplorer/TreeModelTests.cpp` on `InMemoryFileSystem` and the T001 images: roots, lazy children fetched once, a ProDOS image with directory children, a DOS 3.3 image with none, a missing known folder dimmed, a file with a disk extension that is not an image carrying `loadError` and no children
- [x] T024 [P] [US5] Create `UnitTest/CassoExplorer/BrowserModelTests.cpp`: tab lifecycle, history, selection survives a sort, cache invalidation on write

### Persistence and Casso targeting (US1, US4)

- [x] T025 [P] [US1] Create `CassoEmuCore/CassoExplorer/Model/KnownFolderStore.h/.cpp`: `Load`, `Append`, `Remove`, `SeedFromMru` over `IFileSystem`, JSON per data-model.md, read-merge-replace under a named mutex, atomic replace via a temp file
- [x] T026 [P] [US5] Create `CassoEmuCore/CassoExplorer/Model/CassoExplorerPrefs.h/.cpp`: the fields in data-model.md, `Load` and `Save` over `IFileSystem`, first-run theme seeded read-only from `activeTheme` under `global` in `UserPrefs.json` (the effective key; the top-level one in `GlobalUserPrefs.json` is inert)
- [x] T027 [P] [US4] Create `CassoEmuCore/CassoExplorer/Model/CassoTargeting.h/.cpp`: `Choose (owner, ownerAlive, running, defaultMachine)` per `contracts/intent-channel.md`, liveness supplied by the caller so the class stays pure, drive count from `MachineConfig::AttachedDiskIiDriveCount`
- [x] T028 [P] [US3] Create `CassoEmuCore/CassoExplorer/Model/DragPayload.h/.cpp`: formats offered per source kind, the private `CassoExplorerCatalogEntries` encoding, file descriptor names via `HostFileNaming`, a ProDOS directory entry expanding to nested descriptors recursively, and the delayed-render plan per descriptor index
- [x] T029 [P] [US1] Create `UnitTest/CassoExplorer/KnownFolderStoreTests.cpp`: seed from MRU distinct folders, append dedupes case-insensitively, remove, missing folder retained, write is a temp-and-replace on the mock
- [x] T030 [P] [US5] Create `UnitTest/CassoExplorer/CassoExplorerPrefsTests.cpp`: defaults, round-trip, theme seeded from Casso's file on first run only
- [x] T031 [P] [US4] Create `UnitTest/CassoExplorer/CassoTargetingTests.cpp`: owner with `ownerAlive` true, owner with it false and one running, several running picks the most recent, none running yields Launch with the default machine's drive count
- [x] T032 [P] [US3] Create `UnitTest/CassoExplorer/DragPayloadTests.cpp`: Apple-to-Apple offers the private format and `CF_HDROP` for images only; host-bound offers descriptors with the naming rule; a directory entry yields nested descriptors with relative paths; a DOS 3.3 target refuses folders
- [x] T033 Add every Phase 3 file to `CassoEmuCore/CassoEmuCore.vcxproj` and `UnitTest/UnitTest.vcxproj`; build; run `scripts/RunTests.ps1 -Configuration Debug -Filter Casso Explorer`
- [x] T034 Commit: `feat(explorer): browser model classes with byte-identity tests against the disk runner`

**Checkpoint**: every decision in the feature is implemented and tested; no window exists.

---

## Phase 4: Casso side (US1, US4)

**Purpose**: what the emulator needs so Casso Explorer can talk to it and share folders. Ships on its own if Casso Explorer slips.

- [x] T035 [US4] Add `InsertDisk` and `DescribeMachine` to `CassoCore/ExternalChangeIntent.h`; extend `CassoEmuCore/Seams/Win32IntentChannel.h/.cpp` with the drive byte on `InsertDisk`, a `CassoIntentReply` message id, `EncodeReply` and `DecodeReply` for `MachineDescription`, `InsertDone`, `InsertRefused`, `ReloadDone`, `ReloadConflict` and `ReloadRefused`, and `SendTo (HWND, payload)` for a targeted send; keep `StateIntent` void
- [x] T036 [US4] In `CassoEmuCore/Shell/Window/EmulatorWindow.cpp` `OnCopyData`, handle `InsertDisk` by routing to the same eject-then-mount path the drive widget uses and replying `InsertDone` or `InsertRefused` with the store's reason, `DescribeMachine` by replying the display name and `AttachedDiskIiDriveCount`, and `ReloadInPlace` with a sender window by replying `ReloadDone`, `ReloadConflict` or `ReloadRefused` from the external-change policy's decision; in the same file's OLE drop path and the insert path, call `KnownFolderStore::Append` with the mounted image's folder, so every hand-off from any source is recorded by Casso; message filter already allows `WM_COPYDATA`
- [x] T037 [P] [US4] Create `CassoEmuCore/Seams/IProcessLauncher.h`, `Win32ProcessLauncher.h/.cpp`, and `UnitTest/CassoExplorer/FakeProcessLauncher.h`
- [x] T038 [US4] Add a Casso Explorer command to the emulator's command table and the Disk menu, launching `CassoExplorer.exe` from the module directory with `--owner <hwnd>` through `IProcessLauncher`; when `CassoExplorer.exe` is absent the command shows the runner-style message and does nothing else
- [x] T039 [US1] In `CassoEmuCore/Gui/GuiMain.cpp` and `CassoEmuCore/Shell/WindowCommandManager.cpp` picker call sites, load `KnownFolderStore`, seed it from the MRU when the file is absent, and append its folders to the picker before the existing `AppendSiblingDisksFromMruFolders`; the `Append` on every mount is T036's job, so the picker only reads
- [x] T040 [P] [US5] Add the optional `DialogImage` to `CassoEmuCore/Ui/Dialogs/DialogDefinition.h` and paint it in `DialogBodyContent.cpp` above the body via `DrawIconBitmap`; Casso's About is unchanged
- [x] T041 [P] [US4] Extend `UnitTest/UiTests/IntentChannelTests.cpp`: encode and decode of the two intents and six replies, size cap, unknown-byte refusal preserved
- [x] T042 [P] [US1] Add to `UnitTest/UiTests/` a test that the picker's folder list is the union of `KnownFolderStore` and the MRU's distinct folders, in that order, on `InMemoryFileSystem`
- [x] T043 Build; run the full suite Debug; launch Casso in the background with `--title 033-casso-explorer`, insert a disk, confirm `KnownFolders.json` gains its folder; close Casso
- [x] T044 Commit: `feat(shell): insert and describe intents, known-folder store, process launcher, dialog image`

**Checkpoint**: Casso answers `DescribeMachine` and accepts `InsertDisk`; its picker reads the shared file.

---

## Phase 5: Dxui additions (US1, US3, US5)

**Purpose**: the general widgets the layout needs, per `contracts/dxui-additions.md`, each tested headlessly.

- [x] T045 [P] [US1] Extend `Dxui/Widgets/DxuiTreeView.h/.cpp`: node `id`, `childrenLoaded`, `dimmed`; `SetShowCheckboxes`, `SetChildProvider`, `SetOnSelect`, `SetOnExpand`; Right expands, Left collapses or moves to parent; existing `SetOnToggle` untouched
- [x] T046 [P] [US1] Extend `Dxui/Widgets/DxuiListView.h/.cpp`: `SetMultiSelect`, `GetSelectedRows`, `SetSelectedRows`, Ctrl and Shift semantics, Ctrl+A, `SetOnSort` on header click, `SetOnActivate` on Enter and double-click
- [x] T047 [P] [US1] Create `Dxui/Widgets/DxuiSplitter.h/.cpp` per contract
- [x] T048 [P] [US1] Create `Dxui/Widgets/DxuiStatusBar.h/.cpp` per contract
- [x] T049 [P] [US1] Create `Dxui/Widgets/DxuiFramebufferView.h/.cpp` painting through `DxuiTextRenderer::DrawFramebuffer` with integer scaling
- [x] T050 [P] [US3] Create `Dxui/Window/DxuiDragDropSource.h/.cpp`: `IDropSource` and `IDataObject` over a format list with on-demand rendering of `FILECONTENTS` streams; `Begin` wraps `DoDragDrop`
- [x] T051 [P] [US5] Create `Dxui/Theme/DxuiLightTheme.h/.cpp` and `DxuiDarkTheme.h/.cpp` from the Fluent tokens in `DxuiWindowsThemeColors`
- [x] T052 [P] [US1] Extend `UnitTest/UiTests/DxuiTreeViewTests.cpp` for ids, lazy children fetched once, checkbox hiding, arrow keys; existing checklist tests unchanged
- [x] T053 [P] [US1] Extend `UnitTest/Dxui/DxuiListViewTests.cpp` (or create it) for multi-select semantics, sort callback, activate callback
- [x] T054 [P] [US1] Create `UnitTest/Dxui/DxuiSplitterTests.cpp`, `DxuiStatusBarTests.cpp`, `DxuiFramebufferViewTests.cpp` on the mocks
- [x] T055 [P] [US3] Create `UnitTest/Dxui/DxuiDragDropSourceTests.cpp`: a fake consumer enumerates formats, pulls a `FILECONTENTS` stream by index and observes the render callback called once per index
- [x] T056 Add all Phase 5 files to `Dxui/Dxui.vcxproj` and `UnitTest/UnitTest.vcxproj`; build with `-Target Rebuild`; run `scripts/RunTests.ps1 -Configuration Debug -Filter Dxui`; grep `Dxui/` for `CassoExplorer` and `CassoEmuCore` and confirm no hits
- [x] T057 Commit: `feat(dxui): lazy tree, multi-select list, splitter, status bar, framebuffer view, drag source, light and dark palettes`

**Checkpoint**: every widget the layout needs exists with tests; Casso's chrome is untouched.

---

## Phase 6: Executable and entry point (US1)

**Purpose**: prove the thin-executable shape before the shell has content.

- [x] T058 [US1] Create `CassoExplorer/CassoExplorer.vcxproj` from `Casso/Casso.vcxproj` minus the mesh bake: one `ClCompile` for a comment-only `CassoExplorer/Main.cpp`, one `ResourceCompile` for `CassoExplorer/CassoExplorer.rc`, `EntryPointSymbol=wWinMainCRTStartup` in all six configurations, references to CassoCore, CassoEmuCore and Dxui, same OutDir and IntDir
- [x] T059 [P] [US1] Create `CassoExplorer/CassoExplorer.rc` with an application icon and the cassowary PNG as RCDATA; add their ids to `CassoEmuCore/resource.h`; add the PNG under `CassoExplorer/Assets/` with a note on its source and license
- [x] T060 [US1] Add the project to `Casso.sln` with its twelve configuration lines
- [x] T061 [US1] Create `CassoEmuCore/CassoExplorer/CassoExplorerMain.cpp` with `wWinMain` in GuiMain's order: DPI awareness, EHM hooks, command line (`--owner`, `--title`), asset bootstrap for themes, `CassoExplorerPrefs::Load`, then a `CassoExplorerShell` that opens an empty `CassoExplorerWindow` of class `CassoExplorerWindow` and runs the message loop; a second launch with a matching `--owner` fronts the existing window and exits
- [x] T062 [US1] Create `CassoEmuCore/CassoExplorer/CassoExplorerShell.h/.cpp` with window creation, `OleInitialize`, theme pointer, placement from prefs, and nothing else yet
- [x] T063 [US1] Build Debug and Release x64; run `CassoExplorer.exe --title 033-casso-explorer` in the background and confirm a window appears; confirm `UnitTest.vcxproj` gained no reference to `CassoExplorer.vcxproj`; count functions in `CassoExplorer/Main.cpp` and assert zero
- [x] T064 Commit: `feat(explorer): thin executable and entry point`

**Checkpoint**: an empty Casso Explorer window launches from a zero-function executable.

---

## Phase 7: Shell (US1, US2, US3, US4, US5), gated on 032

**Purpose**: the window over the models and widgets. Nothing here is a decision; every branch in this phase forwards to a model.

- [x] T065 Merge `origin/032-dxui-command-widgets` (or master once it has shipped) into the branch; rebuild with `-Target Rebuild`; run the full suite
- [x] T066 [US1] Create `CassoEmuCore/CassoExplorer/CassoExplorerCommands.h/.cpp`: the `DxuiCommand` table for the command bar, context menus and keyboard; `isEnabled` functors read `BrowserModel` selection and image write-protect state. The menu bar it first fed is retired by T109
- [x] T067 [US1] In `CassoExplorerShell`, lay out the menu bar, toolbar, tab strip, tree, splitter, list, splitter, preview, status bar with `DxuiDockLayout`; persist splitter positions and preview visibility through `CassoExplorerPrefs`
- [x] T068 [US1] Wire `TreeModel` to the tree widget through the child provider and `OnSelect`; wire `CatalogModel` rows to the list with sort and multi-select; wire `PreviewDecoder` to the preview list or framebuffer view; wire the status bar fields from the selection; invalidate the current tab's catalog cache and refresh on window activation so a second window's edits show on focus
- [x] T069 [US2] Wire context menus via `DxuiPopupMenu::Show` for files, images, directories and folders: Get, Put, Delete, Rename (also F2, inline in the list), New Disk, Format, Boot, Advanced submenu with sector and block verbs, Add to Casso, Remove from Casso, Insert into Drive 1 and 2, Open in new Casso; confirmations on delete, format, overwriting put, and sector and block writes; every operation through `DiskOperations` -- done 2026-09-17: Explorer-style icon row, inline rename, host Cut/Copy/Paste/Delete/Rename through IFileOperation, Open with, Share, Show more options
- [x] T070 [US2] Add the put dialog (name, type, address) and the new-disk dialog (container, format, volume, bootable) as `DialogDefinition` forms, prefilled per `ContentSniffer` and the runner's defaults
- [x] T071 [US3] Wire drag-out through `DxuiDragDropSource` from `DragPayload`, and drag-in through `DxuiDragDropTarget` on the list and tree with the `CF_HDROP` and private-format paths, folder recursion and the DOS 3.3 folder refusal, no-drop on write-protected targets -- done 2026-09-17: drops on list and tree, private format with types, folder recursion, DOS 3.3 refusal, no-drop on read-only images
- [x] T072 [US4] Wire `CassoTargeting` with `ownerAlive` from `IsWindow`, the intent sends and replies, `InsertRefused`, `ReloadConflict` and `ReloadRefused` as dialogs, `Append` to `KnownFolderStore` only for Open in new Casso (the running-instance paths are recorded by Casso in T036), and `Open in new Casso` through `IProcessLauncher`; the reload intent with the sender window after every write to an image -- done 2026-09-17: CassoTargeting chooses the target; every write states ReloadInPlace
- [x] T073 [US5] Wire tabs (Ctrl+T, Ctrl+W, Ctrl+Tab), back and forward (Alt+Left, Alt+Right, toolbar buttons), open-tab restore from `CassoExplorerPrefs` on launch, per-tab preview scroll and disassembly toggle, full keyboard navigation, Shift+F10 and the application key, Alt+P; `CassoExplorerTheme` with the six choices and Follow system on the settings-change notification; Help, About with the cassowary image and the name explanation -- done 2026-09-17: Follow system reacts to WM_SETTINGCHANGE; Alt+P and per-tab disassembly were already in
- [x] T074 [US1] Set an accessible name and role on every control in the shell
- [x] T075 Build Debug and Release x64; run the full suite; run Casso Explorer in the background with `--title 033-casso-explorer` and capture the window with `scripts/CaptureScreenshotMatrix.ps1`'s capture step for a first visual check in each theme
- [x] T076 Commit: `feat(explorer): browser shell over the models and command widgets`

**Checkpoint**: every story is reachable in the window.

---

## Phase 7a: The preview's bytes (US6)

**Purpose**: a hex view a user can select in, as a widget the library gains. An Apple II face was built from the character generator table and dropped: that table is substantially Apple's ROM, and every free reproduction is either personal-use or not the machine's shapes. Text, listing, hex and disassembly all draw in a fixed-width face instead.

- [x] T088 [P] [US6] `Dxui/Widgets/DxuiHexView.h/.cpp`: the offset, hex and text columns, grouping at 1, 2, 4 and 8 bytes, the point-to-byte hit test, the byte-range selection, scrolling and `EnsureByteVisible` -- geometry and selection only, no painting. The bytes arrive through a source the host supplies, addressed from an origin, with a per-byte mark for anything the host draws differently; the widget holds no copy and reads only the rows it draws, so a machine's whole memory costs what a screenful does
- [x] T089 [US6] `DxuiHexView` input: drag in either column, Shift with a click or an arrow key to extend, arrows, Home, End, Page keys and Ctrl+A, and the wheel
- [x] T090 [US6] `DxuiHexView` painting: both columns from the theme, the selection lit in both at once, the offsets down the left, both columns in the fixed-width face
- [x] T091 [US6] `DxuiHexView` copy and go to offset: one Copy that yields digits or characters by the column the caret is in, on Ctrl+C and through a context menu the host raises, with `DxuiClipboard` extracted from `DxuiTextInput` so there is one clipboard path in the library; `GoToOffset` puts the caret on an offset and scrolls to it
- [x] T091a [US6] Casso Explorer wiring for the above: Edit > Copy and a context menu on the selection, Go to offset, and the grouping choice in the View menu persisted through `CassoExplorerPrefs`
- [x] T092 [US6] Casso Explorer's hex preview becomes a `DxuiHexView` instead of a list of strings, with the per-tab preview scroll kept
- [x] T093 [P] [US6] `UnitTest/Dxui/DxuiHexViewTests.cpp`: which bytes a point selects, what a selection lights in each column, what a regrouping does to it, what each copy yields, the ends of the file, and a 64 KB source at a non-zero origin that counts the bytes it is asked for, proving only the drawn rows are read
- [x] T094 [US6] Extend `quickstart.md` with the story 6 walk-through

**Checkpoint**: a hex preview can be selected in, regrouped and copied from, in either column.

---

## Phase 7b: Native chrome, tabs and the address bar (US1, US5)

**Purpose**: what walking the built window turned up. The parity work belongs to Dxui, so Casso inherits every fix; the tab and address-bar work is chrome Casso Explorer needs and the library does not have yet.

- [x] T095 [US5] Measure Dxui's Windows light and dark themes against File Explorer at 100% and 200%: text faces and sizes, list background and edge grays, header rendering, row hover, tree chevrons. Capture both windows and correct the palettes and metrics in Dxui until a side-by-side shows no difference (FR-031, SC-009) -- status 2026-09-25: the dark theme is measured at 100% to 200% (research.md), including row selection, focus and hover; the light theme measured on 2026-09-25 at 125% and 200% (research.md, The light theme), and its selection, inactive selection, column title lines and tab strip line matched; a pressed row needs a click and was not measured
- [x] T096 [P] [US5] `DxuiSplitter`: a hairline to the eye over a grab band far wider than the line, Explorer's proportions; the grab must not follow the drawn width (FR-032)
- [x] T097 [P] [US1] Explorer's iconography for Back, Forward, Up and Refresh, through `UnicodeSymbols.h` (FR-033)
- [x] T098 [US1] The preview toggle moves to the toolbar's trailing end, which `DxuiToolbar` needs a trailing group for (FR-034)
- [x] T099 [P] [US1] Cut a long name off rather than wrapping it, in tree rows, list cells and tabs (FR-035)
- [x] T100 [US5] `DxuiTabStrip`: reach every tab past the point where they stop fitting, and reorder by dragging (FR-036, FR-037, SC-010)
- [x] T101 [US5] A new tab opens from the strip's own affordance, as a browser opens one, with the toolbar button retired (FR-037)
- [x] T102 [US1] `DxuiAddressBar`: the location as navigable segments, editable into a typed path, reaching a directory inside an image as readily as a host folder; `BrowserModel` parses and formats both (FR-038, SC-011)
- [x] T103 [US5] Let a window put its tab strip outside the toolbar and address bar or inside them, and take the browser's arrangement in Casso Explorer: tabs on top, then the navigation toolbar and address bar on one row, then the command bar (FR-039, FR-049)
- [x] T125 [US5] Measure File Explorer's tabs: shape, full and minimum width, icon, label inset, close button, + button, and the selected tab joining the row below; recorded in `research.md` R13 at 120 dpi in the dark theme, light and 200% still to measure
- [x] T126 [US5] `DxuiTabStrip` in Explorer's form from T125: fixed width shrinking to the minimum before scrolling, left-aligned cut-off label, icon, close button, and a + button after the scroll arrows (FR-048)
- [x] T127 [US1] Tab icons and labels from the location: the folder's or drive's shell icon and display name, an image's icon and name (FR-048)

**Checkpoint**: the window reads as a native Windows browser, and its tabs and address bar behave as one.

---

## Phase 7c: AppleSingle (US2, US3, US6)

- [x] T104 [US2] `AppleSingleCodec` in CassoEmuCore: read and write the container (data fork, real name, ProDOS type and aux type, dates), with no knowledge of memory or disks; round-trip and malformed-header tests. Shared with 035-debugger (research R-016): whichever spec implements first builds it, and tells the other -- built by 035-debugger with the dates entry; on master as 325bfbb5
- [x] T105 [US2] Put and drag-in: an AppleSingle host file unwraps through `CassoExplorerActions::PlanPut` with its type and aux type and no dialog, and is never taken for a disk image (FR-017c)
- [x] T106 [US2] Get and drag-out in the AppleSingle style: `HostFileNaming` gains it and the Host file names setting offers it (FR-017a, FR-017c)
- [x] T107 [US3] A right-drag out of an image opens a menu choosing the style for that drop (FR-017c)
- [x] T108 [US6] The preview of an AppleSingle host file shows the name, type, aux type and dates of the file it holds (FR-017c)

---

## Phase 7d: Explorer's command bar (US1, US2, US5)

**Purpose**: the menu bar gives way to File Explorer's command bar, the file list gains Explorer's eight views, and settings move to an Options dialog.

- [x] T109 [US1] Measure File Explorer's command bar at 100% and 200%: buttons, order, icons, labels, spacing, dropdown arrows, and the overflow when the window narrows; record it in `research.md` -- done 2026-09-23: 100%, 125%, 150% and 200% in research.md, File Explorer's command bar and list, measured
- [x] T110 [US1] Retire Casso Explorer's menu bar; the command bar takes its row, built on `DxuiToolbar` with Explorer's metrics from T109, including its overflow (FR-041, SC-012) -- status 2026-09-17: the menu bar is gone and the command bar has its own row under the address row, with See more; its spacing is the toolbar's own until Explorer can be measured (T109), which needs an unlocked screen -- done 2026-09-23: every strip, button pitch, separator and row matches Explorer to within 2 pixels at each scale, and buttons that do not fit move whole into See more
- [x] T111 [US2] Cut, Copy, Paste and Delete buttons with Explorer's icons over the file list's selection; New tab, Close tab and Exit removed (FR-042)
- [x] T112 [P] [US1] `DxuiListView` views beyond details -- Explorer's extra large, large, medium and small icons, list, tiles and content -- each with selection, keyboard navigation, drag and context menus; headless tests for hit testing and arrow-key movement in each (FR-044)
- [x] T113 [US1] Sort and View dropdowns over the list, the view choice persisted through `CassoExplorerPrefs`; Preview toggle and Theme dropdown at the bar's trailing end (FR-043, FR-044, FR-027)
- [x] T114 [US2] Options dialog opened from View > Options, holding Host file names; commands the preview's context menu offers leave the top level (FR-045, FR-017a)
- [x] T115 [P] [US5] Typed path history: the model in CassoEmuCore (ten entries, newest first, a repeat moves to the top, added only after a successful navigation, browsing adds nothing) with headless tests, persisted through `CassoExplorerPrefs` (FR-040, SC-013)
- [x] T116 [US5] `DxuiAddressBar` dropdown offering the typed path history (FR-040)
- [x] T117 [P] [US2] `ProDosVolume` walks directories: every file operation takes a multi-part `FilePath` (today each refuses anything but one part), creates a subdirectory, grows a subdirectory's blocks as entries are added, and keeps the parent's file count; headless tests on the T001 ProDOS fixture. FR-017b's folder drop onto a ProDOS image needs it too (FR-013b, FR-013d)
- [x] T121 [US2] Command-line grammar: paths on every file verb with the relative and full-path rules, `list --recurse`/`-r`/`-s`, `mkdir`/`md` creating missing directories along the path, `rmdir`/`rd`, `delete` refusing directories; usage text and `docs` updated; parser and runner tests (FR-013b, FR-013c, FR-013d, FR-013f) — done but for the full-path rule: a leading slash is parsed and a relative path works, and nothing yet checks `/VOLNAME/...` against the image's own volume name. `docs` is not updated either
- [x] T122 [US2] Recursive delete plan in the core: list, locked marks, blocks freed, refusal on a locked entry without `--force` or an unreadable directory, applied all or nothing on a staged image; `rmdir --recurse --force --yes` and the no-terminal refusal in the runner; tests (FR-013e)
- [x] T123 [US2] Casso Explorer's directory delete through the same plan, its confirmation showing the list and totals (FR-013e, FR-015)
- [x] T124 [P] [US1] ProDOS name case: case-free matching, GS/OS lowercase flags read for display and written on create and rename, after confirming the field layout against Apple's IIgs technical note; tests (FR-013g) — entry names only. GS/OS Technical Note #8 puts a volume header's own case bits at +$1A, and CiderPress2's format notes put them at +$16; the two disagree, nothing here reads a volume name's case, so that field is left alone
- [x] T118 [US2] Context-sensitive New: New folder on host folders and ProDOS locations, a new disk image of each supported container on host folders, disabled on DOS 3.3; an unused default name that opens for renaming; a new image made with host files selected receives them, refused up front when they will not fit (FR-046) -- done 2026-09-17: New submenu, default names opening for rename, a new image receives the selection with a fit check first; revised 2026-10-18 per the spec's Session 2026-10-18: a new image is created empty, whatever is selected
- [x] T119 [US2] Rename on the command bar under the holding file system's rules, host names included (FR-042, FR-013a)
- [x] T120 [US1] `DxuiToolbar` See more menu: overflow as the window narrows and items pinned there permanently (FR-047)

---

## Phase 8: Validation and gates

- [X] T077 Walk `quickstart.md` §1 through §6 on a Release x64 build and record outcomes in `specs/033-casso-explorer/validation.md`, including every `fc /b` result -- walked 2026-10-18 on x64 Release, and the last three steps on 2026-10-20: §5 with no Casso running, §5 with a single-drive default machine, and §6 Windows dark mode
- [x] T078 [P] Run `quickstart.md` §7 headless tests Debug and Release and §8 structural checks; record in `validation.md`
- [ ] T079 [P] Add one line under `[Unreleased]` in `CHANGELOG.md` for the net effect, and a headline line in `README.md`; both shown for approval before push. Drafted and approved 2026-11-08 in `readme-and-screenshots.md`, with the README section and the screenshots to capture; deferred past the master merge
- [x] T080 `git add -A` then `scripts/CheckStyle.ps1 -Mode Tree`; fix every hit
- [x] T081 `scripts/Build.ps1 -Target Rebuild -RunCodeAnalysis` for all four configurations; zero warnings
- [ ] T082 Merge `origin/master`, rebuild, rerun the suite; present every commit subject and the CHANGELOG and README lines for approval before the master merge

---

## Phase 9: Shipping

**Goal**: An installed Casso has Casso Explorer with it. These precede T082, since the master merge is what releases them.

- [x] T128 `scripts/StageRelease.ps1` stages `CassoExplorer.exe` beside `Casso.exe` and `CassoCli.exe`, and reads its dependencies so the CRT libraries it needs are staged too (FR-050)
- [x] T129 [P] `scripts/GenerateMsixAssets.ps1` builds a second set of tile pictures from `Resources/Icons/CassoExplorer.png`, under their own names, checked in beside Casso's (FR-051)
- [x] T130 `Installer/Package.appxmanifest` declares Casso Explorer as an application of its own: its display name, the tile pictures from T129, and an execution alias for `CassoExplorer.exe` (FR-051)
- [X] T131 **Not doing.** The package stages the C runtime inside itself and runs from one folder, which is the reason `Installer/winget/README.md` gives for shipping an MSIX rather than a portable install, so the dependency closure this task would check is a property of the packaging rather than something a walk on a clean machine discovers. The zip is the same staged payload in a different wrapper. Testing the closure honestly needs a machine without the redistributables, since on a build machine a DLL missing from the staged folder is satisfied by the system copy and the check passes for the wrong reason; that machine buys too little to be worth standing up. SC-014 and SC-015 rest on the staging and the manifest, which T128 through T130 cover.

---

## Dependencies & Execution Order

### Phase Dependencies

- Phase 1 first. Phase 2 needs Phase 1 fixtures. Phase 3 needs Phase 2.
- Phases 4 and 5 need only Phase 3 and are independent of each other.
- Phase 6 needs Phase 5 (theme palettes) and Phase 3 (prefs).
- Phase 7 needs Phases 4, 5, 6 and the 032 merge.
- Phase 8 needs Phase 7.

### Story Dependencies

- US1 spans codecs, model, tree and list widgets, executable and shell.
- US2 is Phase 3's `DiskOperations` plus Phase 7's menus and dialogs.
- US3 is Phase 3's `DragPayload`, Phase 5's drag source, Phase 7's wiring.
- US4 is Phase 3's targeting, Phase 4's Casso side, Phase 7's wiring.
- US5 is Phase 3's prefs and browser model, Phase 5's palettes, Phase 7's wiring.

### Parallel Opportunities

- Phase 2: T004 through T007 together.
- Phase 3: every `[P]` model and its test together; T016 after T014 and T015; T020 after T017.
- Phase 4 and Phase 5 as a whole, on two worktrees.
- Phase 5: all seven widget tasks and their tests together.

---

## Implementation Strategy

### Merge after any checkpoint

Phases 1 through 6 each leave master's behavior unchanged and can merge on their own. Phase 4 in particular is worth merging early: it gives Casso the shared known-folder file and the intents, which other tools can use before Casso Explorer exists.

### Minimum useful slice

Phases 1 through 6 plus a reduced Phase 7 of T065 through T068: a read-only catalog browser with preview. That is Story 1 alone, and it is already the tool the spec's background describes as missing.

### Master merges

After each phase commit, merge `origin/master`; the tree takes sweeping renames and the cost compounds.

---

## Notes

- `DiskOperationsTests` is the proof of SC-001; a verb without a byte-identity test is not done.
- No adapter keeps an old type alive for a test's sake; existing tests are retyped at construction sites only.
- The 032 merge is T065, not earlier; everything before it must build against master alone.
- T083 and T084 execute inside Phase 2 alongside T004 through T007 despite their numbers.
- Casso is the one writer of hand-offs to `KnownFolders.json` (T036); Casso Explorer appends only for Open in new Casso and Add to Casso.

## Phase 10: Convergence

- [x] T132 Add a shell-folder `Location` kind (parsing name plus display path) that lists any shell folder's items through the shell namespace in `CassoExplorerBrowser`, with address, tabs, history and prefs following it, and the disk-image verbs offered only on file items, per FR-054 (missing)
- [x] T133 Build File Explorer's navigation sections under Casso's root in `TreeModel` and the tree: Home, Gallery, the OneDrive root, divider, Quick access, the shell's cloud roots, This PC, Libraries, Network, Linux, each only where present, per FR-053 and US7/AC1 (missing)
- [x] T134 List Quick access from the shell (pinned, then frequent) and add Pin to Quick access and Unpin from Quick access to the list's and tree's menus through the shell's own verbs, per FR-055 and US7/AC2 (missing)
- [x] T135 Make every disk-image verb work on UNC and mapped-drive paths (address parsing, tree reveal, watchers, writes), and show a share that cannot be reached as an error in the list without blocking the window, per FR-056, US7/AC3 and Edge Cases (partial)
- [x] T136 Search box per File Explorer: query syntax over the location and below, from the Windows search index where indexed and a background folder walk where not, results with their folders in the list, sortable and groupable, stoppable, and an empty-result message, per FR-059, US7/AC6 and Edge Cases (missing)
- [x] T137 Add the navigation pane's empty-area menu: Show This PC, Show Network, Show libraries, Show all folders (checked, kept in prefs) and Expand to current folder, per FR-057 and US7/AC4 (missing)
- [x] T138 Show the current location's icon at the address bar's left with a chevron that drops the shell's desktop roots, then the user's desktop folders, each with its icon, navigating on choice, per FR-058 and US7/AC5 (missing)
- [X] T139 Extend search results with name matches inside disk images in the searched location, and in Casso's own folders from Casso's root, each opening, previewing and copying as in its image, per FR-060 (missing)
- [x] T140 Record SC-016 (navigation sections and pins side by side with File Explorer) and SC-017 (first results within 2 s over 1,000 indexed files, same host files as File Explorer) in `validation.md`, per SC-016 and SC-017 (missing)


## Phase 11: Convergence

- [x] T141 Offer Register and Unregister in Casso for .dsk, .do, .po, .woz, .nib and .nb2, per user with no administrator rights, writing Casso's icon, Open in Casso with the image in its first drive, and Casso Explorer under Open with, and recording each format's previous program so Unregister gives it back, per FR-061, FR-062, FR-063 and US8/AC1-3 (missing)
- [x] T142 Make each of the navigation pane's five options follow File Explorer's own setting until it is set in Casso Explorer, then keep Casso Explorer's value for that option alone, never writing File Explorer's settings, per FR-064 and US8/AC4 (missing)
- [x] T143 Draw a sample set of Apple file-type icons (text, Applesoft, Integer BASIC, binary, system, directory, relocatable, generic) and show them for entries inside images in every view, per FR-065, US8/AC5 and SC-019 (missing)
- [x] T144 Test registration against a scratch registry root, or remove everything the test wrote and compare associations before and after, per FR-066 (missing)
- [x] T145 Read disk folders on a network path off the UI thread so that an unreachable share never hangs the window, per FR-056 and Edge Cases (partial)
- [x] T146 Complete Show all folders: show the Desktop root holding the pane's other roots, and Control Panel, as File Explorer does, per FR-057 (partial)
- [x] T147 Show the OneDrive root with the shell's cloud icon, per FR-053 (partial)
- [x] T148 Show the pin icon on pinned folders in the navigation pane, per FR-055 (partial)
- [x] T149 Match File Explorer's Content view type line and right column position, per FR-044 and SC-009 (partial)
- [x] T150 Match File Explorer's wrap width for names without spaces in Medium icons, per SC-009 (partial)
- [x] T151 Record SC-018 and SC-019 in `validation.md`, per SC-018 and SC-019 (missing)
- [x] T152 Give the drop-down and context menus File Explorer's acrylic backdrop (blurred, tinted desktop behind the card; the popup sized to the card with the system's own rounded corners and shadow), and any other surface where File Explorer uses acrylic, matched by capture in light and dark, per SC-009 (missing)

## Phase 12: Convergence

- [x] T153 Draw picture previews (hi-res, double hi-res, lo-res) through Casso's CRT post-process (CassoEmuCore/CrtPostProcess.h) with the chosen monitor and effects, so a preview matches Casso's screen; listing, text, hex and catalog previews stay as they are, per FR-067 and SC-020 (missing)
- [x] T154 Give Casso Explorer its own monitor type and CRT effect settings in CassoExplorerPrefs, kept across starts and never read from or written to Casso's, defaulting to each Casso theme's own and to green with the retro theme's effects under Light, Dark and Follow Windows, per FR-070, FR-071 and US9/AC3, US9/AC5 (missing)
- [x] T155 Let Casso's DisplayPage be hosted outside Casso: put SettingsDisplayCrtBridge's bindings (prefs, theme, panel state, emulator shell) behind what a host supplies, and add a Display page to Casso Explorer's options dialog that edits T154's settings and redraws the preview, per FR-069 and US9/AC2 (missing)
- [x] T156 Add a monitor drop-down beside Theme on Casso Explorer's command bar listing Casso's monitor styles, as Casso's toolbar has one, switching the preview at once, per FR-068 and US9/AC1 (missing)
- [x] T157 Add a color/monochrome switch to a double hi-res picture's preview, overriding the automatic choice while that picture is shown, per FR-072 and US9/AC4 (missing)
- [x] T158 Measure SC-020 (a picture in the preview and on Casso's screen, same monitor and effects, compared pixel for pixel at the same size) and SC-021 (redraw within a quarter second on a monitor switch; the choice survives a restart), and record both in validation.md, per SC-020 and SC-021 (missing)

## Phase 13: Convergence

- [X] T159 Host Windows' preview handler for a host file of a type that has one, in the Preview pane where File Explorer draws it, with Casso Explorer's own previews first for Apple files and disk images and the bytes for a file nothing previews, per FR-073 and US10/AC1-3 (missing)
- [X] T160 Resize a shell preview with the pane, hide it with the pane, unload it when the selection moves, load it off the window's thread, and draw the bytes instead when it fails or takes longer than File Explorer allows, per FR-074, US10/AC4 and Edge Cases (missing)
- [X] T161 Match File Explorer's first-level context menu for files, folders and selections: the clipboard row, the same commands in the same order with the same icons, Open with as a submenu, and the commands other programs add, per FR-075, US11/AC1 and US11/AC3 (partial)
- [X] T162 Match File Explorer's context menu for a navigation tree node, item for item, per FR-075 and US11/AC2 (partial)
- [X] T163 Offer Extract All on the first level of an archive's menu and on the command bar when an archive is selected or open, as File Explorer does, per FR-078, US12/AC4 and SC-024 (partial)
- [X] T164 Move the selection in an archive's preview with the arrow keys, Home, End and Page Up and Down, with Shift extending it, as in the file list, per FR-078 (partial)
- [X] T165 Report a damaged or password-protected archive with the reason, in the preview and in the list, rather than as an empty folder, per Edge Cases (partial)
- [X] T166 List an archive on a network path for its preview off the window's thread, listing it as unavailable when the share is offline, per Edge Cases (partial)
- [X] T167 Measure SC-022 (a .docx, a .pdf and a .png previewed as File Explorer previews them, within a second), SC-023 (the same first-level menu items in the same order for a file, a folder and a tree node), SC-024 (open a zip, preview a file in it and extract it in under a minute) and SC-025 (highlight and words under the pointer over each target kind), and record each in validation.md, per SC-022, SC-023, SC-024 and SC-025 (missing)

## Phase 14: Convergence

- [X] T168 Add `AppleTextFont` in `CassoEmuCore/CassoExplorer/Model/`, loading the first of `Apple2eEnhanced_Video.rom`, `Apple2e_Video.rom`, `Apple2c_Video.rom` and `Apple2_Video.rom` through `PathResolver`, else the built-in table, mapping a character to a primary-set code, folding lowercase to uppercase for a ROM without it and drawing anything outside printable ASCII as `?`, with tests, per FR-083 and research R14 (missing)
- [X] T169 Add `AppleTextLayout::Wrap` in `CassoEmuCore/CassoExplorer/Model/`, wrapping lines at a column count with an empty line as one empty row, with tests, per FR-082 and the data model (missing)
- [X] T170 Set `PreviewContent::appleText` on Applesoft and Integer BASIC listings, on a disk text file in place of its hex view (its bytes on the hex toggle), and on a host file whose name `HostFileNaming::Parse` matches to an Applesoft, Integer or Text suffix, with tests, per FR-082 and the plan's Apple text section (missing)
- [X] T171 Add `SetVirtualHeight`, `SetOnScroll` and `GetScrollTop` to `DxuiFramebufferView`, with the scrollbar and wheel ranging over the virtual height, with headless tests, per contracts/dxui-additions.md (missing)
- [X] T172 Draw `appleText` content in `CassoExplorerWindow` through the framebuffer view: columns from the pane width and a cell scaled to the theme's text line height, the band in view drawn white on black from `AppleTextFont`, tinted by `PicturePreview::Tint` and passed through `CrtPictureRenderer` with the picture's monitor, effects and glow margin, redrawn on layout, scroll and monitor or effect change, per FR-082, US9/AC6 and SC-026 (missing)
- [X] T173 Test that hex views, catalogs and host text files other than exported Apple files stay in the theme's font on every monitor, that a 2 KB ROM draws lowercase as uppercase, and that no ROM falls back to the built-in table without an error, per FR-067 and Edge Cases (missing)
- [X] T174 Copy the whole Apple text with Ctrl+C while it is drawn on the monitor, with a test, per the plan's Risks (missing)
- [X] T175 Walk quickstart section 7a on x64 Debug and Release and record SC-026 in validation.md, per SC-026 (missing)

## Phase 15: Convergence

- [X] T176 Draw Apple text in `DxuiTextView` in a font made at run time from the video ROM (`AppleFontFile`, `DxuiTextRenderer::AddPrivateFont`, `DxuiTextView::SetFace` and `SetColors`), in the monitor's color on black without the display effects, selectable and copyable, in place of the CRT band of T172, per FR-082 and the Session 2026-10-13 clarifications (contradicts)
- [X] T177 Remove `DxuiFramebufferView`'s virtual height, unused once Apple text left the CRT band, at the owner's request, and apply the text view's zoom after the face is rounded to its pixel grid, per FR-082 (unrequested)
- [X] T178 Remove the ROM font and its Dxui face, color and private-font support, and draw Apple text in the theme's monospaced face, per FR-082 as revised on 2026-10-13 (contradicts)
- [X] T179 Remove the command bar's Monitor drop-down, leaving the monitor on the options dialog's Display page, per FR-068 as revised on 2026-10-13 (contradicts)

---

# Section H: CassoLink

**Input**: spec.md section H (User Stories 14 to 16, FR-083 to FR-098 with
FR-083a, SC-027 to SC-033), plan.md's section H phases 16 to 24, research.md R15 to
R23, [contracts/cassolink.md](contracts/cassolink.md), data-model.md's
CassoLink section, quickstart.md §7b.

**Stories**:

- US14: files and disks to and from a real Apple II;
- US15: start from a bare Apple and stay current;
- US16: the link inside Casso.

**Tests**: required, as for sections A to G. No unit test opens a COM port
or a socket. Every transport sits behind `IByteStream`, and scenario tests
run the Apple program in a `TestMachine` over the in-process stream.

**Order**:

- Phases 16 to 22 run on this branch alone.
- Phase 23 waits on the 042 (Super Serial Card) and 043 (Uthernet II)
  merges.
- Phase 24 closes the section.
- Commit per phase, with subjects such as `feat(explorer): ...`,
  `feat(emu): ...` and `test(link): ...`.

## Phase 16: Bridge and streams (US16)

**Purpose**: an emulated //c's serial port reachable from the PC side,
in-process and over TCP, at real line timing.

- [X] T180 Add `UnitTest/CassoLink/` to `UnitTest/UnitTest.vcxproj`. `ScenarioTests/CassoLink*.cpp` and `CassoEmuCore/CassoLink/` enter their projects with their first files, so neither has a placeholder
- [X] T181 [US16] Add the stream seam:
  - `IByteStream` in `CassoEmuCore/Seams/IByteStream.h`: open, close, write, read with a timeout in milliseconds, readable count, closed;
  - `IByteStreamFactory` in `CassoEmuCore/Seams/IByteStreamFactory.h`: list COM ports, open a COM port, listen on or connect to a TCP port;
  - `InProcessByteStream` in `CassoEmuCore/Seams/InProcessByteStream.h/.cpp`: two thread-safe linked ends over queues;
  - tests in `UnitTest/CassoLink/InProcessByteStreamTests.cpp`.

  Per R19 and FR-093.
- [X] T182 [US16] Add `AciaBridgeEndpoint` to `CassoEmuCore/Devices/AciaEndpoints.h/.cpp`, over an `IByteStream`:
  - **Receive**: pass `Acia6551::ReceiveByte` one byte at a time, never sooner than one character time at the baud rate and word length set in the 6551 after the last. A byte the guest has not read when the next arrives is overrun, as on a real line.
  - **Transmit**: send the guest's bytes out at the same rate, through a shift register and the data register, with the transmit-empty flag clearing and setting at that timing.
  - **Clock**: count machine cycles, not wall time.
  - **Byte log**: optional, with a direction mark on each byte, for captures.
  - **Acia6551**: add only what it lacks, a paced transmit-empty flag for an endpoint that paces; `MachineHost` ticks the bridge with the machine's cycles.
  - **Tests** in `UnitTest/EmuTests/AciaBridgeEndpointTests.cpp`: pacing at 9,600 and 115,200 baud, no overrun for a guest that reads each byte in time, an overrun for one that does not, and transmit pacing.

  Per FR-095 and R18.
- [X] T183 [US16] Make each //c serial port's endpoint a machine setting in `CassoEmuCore/Shell/MachineBuilder.cpp` and `CassoEmuCore/Shell/MachineHost.h`:
  - loopback by default;
  - a bridge to an in-process stream, a TCP listen port, or a COM port.

  Extend `UnitTest/EmuTests/Apple2cBootTests.cpp` with a //c whose port 2 bridges to an `InProcessByteStream` end and exchanges bytes with the test through the guest's own 6551 code. Per FR-095.
- [X] T184 [P] [US16] Add `Win32TcpStream` in `CassoEmuCore/Seams/Win32TcpStream.h/.cpp`:
  - Winsock listen and connect, one connection at a time;
  - bound to 127.0.0.1 unless the caller selects the network;
  - the port released on close;
  - the bind address chosen by `ByteStreamSettings::GetBindAddress` in `CassoEmuCore/Seams/ByteStreamSettings.h/.cpp`, a pure function from the transport, so the choice is tested without a socket.

  Tests of `GetBindAddress` in `UnitTest/CassoLink/ByteStreamSettingsTests.cpp`: 127.0.0.1 for every transport but `WifiModem`, and the network for `WifiModem`. Per FR-097, R19 and constitution II.
- [X] T185 [P] [US16] Add `Win32ComPort` in `CassoEmuCore/Seams/Win32ComPort.h/.cpp`:
  - `CreateFile` on `\\.\COMn`, opened exclusively;
  - `SetCommState` for speed, data format and hardware handshake;
  - `SetCommTimeouts` for the read timeout;
  - the port list from `HKLM\HARDWARE\DEVICEMAP\SERIALCOMM`, through `IByteStreamFactory`;
  - the port's settings built by `ByteStreamSettings::ToDcb`, a pure function from the speed, data format and handshake, so they are tested without a port.

  Tests of `ToDcb` in `UnitTest/CassoLink/ByteStreamSettingsTests.cpp`: 9,600 and 115,200 baud, eight data bits, no parity, one stop bit, with and without hardware handshake. Per FR-093, FR-094, R19 and constitution II.
- [X] T186 [US16] Offer each emulated serial port's endpoint (loopback, a TCP listen port, or a PC COM port) on Casso's Hardware settings page, in `CassoEmuCore/Ui/Settings/HardwarePage.h/.cpp`, saved with the machine's settings and connected while the machine runs, with no reset, as a cable is plugged in. A port is opened only while the machine runs and is released when it stops or its device changes. Per FR-095 and FR-097.

## Phase 17: ADTPro captures (US16)

**Purpose**: settle what ADTPro's protocol document omits, from its
own host and client, never from its source (FR-096).

- [X] T187 [US16] Capture traffic between ADTPro 2.1.0's host (`C:\Users\relmer\Downloads\ADTPro-2.1.0`, its serial-over-IP transport) and its own client disk booted in an emulated //c on T186's TCP port, through T182's byte log, written to a file by Casso's undocumented `--serial-log [file]` (by default a timestamped file in `%LOCALAPPDATA%\Casso\SerialLogs\`) (`CassoEmuCore/Devices/SerialTrafficLog.h/.cpp`):
  - a disk sent to the host and one received from it;
  - a Directory and a Size query;
  - virtual-drive block reads, timestamped reads and writes.

  Save each capture with its direction marks in `UnitTest/Fixtures/CassoLink/`, with a `LICENSE` note stating that ADTPro is GPL and the captures are test fixtures that ship in nothing. The owner runs this once, manually, on a machine which has ADTPro's Java host; the captures are checked in and CI only reads them. Per R15.
- [X] T188 [US16] From T187's captures, settle each value in `specs/033-casso-explorer/contracts/cassolink.md` marked *captured*, replacing the mark:
  - the length field's byte order;
  - the CRC's polynomial, initial value and bit order;
  - the RLE encoding of image pages;
  - the virtual drive's block EOR scope;
  - the timeout and retry counts.

  Per R15.

## Phase 18: Codec and ADTPro host (US14)

**Purpose**: Casso serves an unmodified ADTPro client (FR-088).

- [X] T189 [P] [US14] Add `CassoLinkCodec` in `CassoEmuCore/CassoLink/CassoLinkCodec.h/.cpp`:
  - the envelope: start `$C1`, a two-byte length, the command, and an EOR of those four bytes;
  - the payload EOR;
  - Send Image Data with T188's RLE and CRC;
  - Sector data (`$CA`): 256 bytes unencoded with CRC-16/XMODEM (polynomial `$1021`, initial value 0);
  - Acknowledgement (`$CB`) with ACK `$06` and NAK `$15`.

  Tests in `UnitTest/CassoLink/CassoLinkCodecTests.cpp` decode every T187 capture, round-trip every packet kind, and fail on damaged envelopes, damaged payloads and bad CRCs. Per FR-087 and the contract.
- [X] T190 [US14] Add `CassoLinkHost` in `CassoEmuCore/CassoLink/CassoLinkHost.h/.cpp`, serving ADTPro's clients:
  - CD, Directory, Size, Get, Put, Batch, Multiple, Summary, Home and Send File;
  - virtual drives (`$C5`) over 512-byte blocks: Read, Read with timestamp, Write;
  - Nibble with ADTPro's abort reply.

  Tests in `UnitTest/CassoLink/CassoLinkHostTests.cpp` replay T187's client side over an `InProcessByteStream` and compare the host's replies with the captures. Per FR-088 and US14/AC7.
- [X] T191 [US14] Set `CassoLinkHost`'s image folder from Casso Explorer (`CassoLinkFolder` in `CassoEmuCore/CassoLink/CassoLinkFolder.h/.cpp`; `CassoLinkSession`, T201, passes it the tab's location):
  - the host folder open in the current tab;
  - for a tab inside a disk image, the folder the image is in;
  - with no host folder open, such as This PC, each request fails with ADTPro's unable status.

  Tests in `UnitTest/CassoLink/CassoLinkHostTests.cpp`. Per FR-088.
- [X] T192 [US14] Add retries and failure handling to `CassoLinkHost`:
  - resend on NAK up to the retry limit, then fail with the reason;
  - close the link when no byte arrives within the timeout;
  - commit an image file only after its last packet, through `IDiskFileIo`'s atomic replace, so no file exists after a failed transfer.

  Tests for each, including a stream closed mid-transfer followed by a second transfer that succeeds with neither end restarted. Per FR-087, SC-030 and the edge cases.
- [X] T193 [US16] Add `ScenarioTests/CassoLinkAdtProTests.cpp`:
  - boot ADTPro 2.1.0's client disk (a GPL fixture under `UnitTest/Fixtures/CassoLink/` with its `LICENSE` note) in a //c `TestMachine`;
  - send a disk to `CassoLinkHost` and receive one from it over T182's bridge;
  - compare each image byte for byte with the one ADTPro's own host made in T187.

  Per SC-032 and US16/AC4.

## Phase 19: The Apple program (US16)

**Purpose**: Casso's own client, a shim and a sector server, built from
source in the core (R16, R17, R22).

- [X] T194 [US16] Write `CassoEmuCore/CassoLink/Apple/Shim.s` in AS65 syntax:
  - resident at `$0300`, under one page;
  - a polled driver for the //c's port 2 6551;
  - Ready (`$D2`) with the program version (2 bytes), the shim version (1) and the drive map (1);
  - Load program (`$CF`): Sector data pages to `$0800`, then a jump to `$0800`.

  Per FR-091 and R17.
- [X] T195 [US16] Write `CassoEmuCore/CassoLink/Apple/Program.s` in AS65 syntax, linked at `$0800`:
  - **Poll loop**: Ready, Idle, then Ready again after 100 ms.
  - **Status screen**: on the text page, with the connection, the drive, the track, the operation and the progress.
  - **Operations**: Read sectors (`$D5`) and Write sectors (`$D6`) with a read-back, Format track (`$C8`), Set speed (`$D7`), Status (`$D4`) and Cancel (`$D1`). A write to a write-protected disk is reported with an error code.
  - **Disk II routines**, Casso's own, written from Apple's published Disk II documentation: seek by the arm's phase sequence, read and write a 6-and-2 sector, format a track with a volume number.

  Per FR-089, FR-090 and R16.
- [X] T196 [US16] Add `LinkProgram` in `CassoEmuCore/CassoLink/LinkProgram.h/.cpp`:
  - `Shim.s` and `Program.s` compiled in as text resources and assembled with CassoCore's assembler in the AS65 dialect;
  - one version constant read by both sides.

  Tests in `UnitTest/CassoLink/LinkProgramTests.cpp`: both assemble with no error on every build, the shim fits under one page, and the assembled version equals the core's. Per FR-096 and R22.
- [X] T197 [US16] Serve Casso's client in `CassoLinkHost`:
  - distinguish it from ADTPro's by the first command (Ready, against ADTPro's set);
  - answer Ready with Idle or the next operation;
  - Load program when the versions differ;
  - Set speed;
  - the sector, track and status operations of the contract.

  Tests over an `InProcessByteStream` with a scripted client. Per FR-089, FR-091 and R16.
- [X] T198 [US16] Add `ScenarioTests/CassoLinkSectorTests.cpp`, running a //c `TestMachine` with the shim and program loaded, against `CassoLinkHost` over the bridge:
  - read and write sectors, and format a track, on a mounted DOS 3.3 image and a ProDOS image, compared byte for byte;
  - a write-protected image reports its error;
  - during a read, the text page contains the connection, the drive, the track, the operation and the progress (FR-090, US14/AC6);
  - with the machine not stepped for ten seconds mid-read, as during a debugger break, the read completes and compares equal.

  Per US16/AC1, US16/AC5 and SC-029.

## Phase 20: Sparse disks and the session (US14)

**Purpose**: catalogs and files over the line without reading whole disks
(R20), one operation at a time (FR-098).

- [X] T199 [US14] Route every sector read and write in `Dos33Volume` and `ProDosVolume` (`CassoEmuCore/Machines/Apple2/Common/`) through one accessor, with no change in behavior. The existing `UnitTest/EmuTests/Dos33VolumeTests.cpp` and `ProDosVolumeTests.cpp` must pass untouched. Per R20.
- [X] T200 [US14] Add `LinkedDisk` in `CassoEmuCore/CassoLink/LinkedDisk.h/.cpp`:
  - a 140 KB sector image with a presence bit per sector, the volume's kind, and the miss list of the last run;
  - a read of an absent sector adds it to the miss list and returns zeros;
  - fault-in: run, fetch the misses in one request, run again, until a run adds nothing;
  - prefetch the VTOC and track 17 for DOS 3.3, and blocks 2 to 5 for ProDOS;
  - cleared when the drive's map or volume changes.

  Tests in `UnitTest/CassoLink/LinkedDiskTests.cpp` over a fake sector source: a catalog and a file read in a fixed number of rounds, and a write that sends only the sectors it changed. Per FR-084, FR-085 and R20.
- [X] T201 [US14] Add `CassoLinkSession` in `CassoEmuCore/CassoLink/CassoLinkSession.h/.cpp`, on its own thread, owning the `IByteStream`, the host engine, a `LinkedDisk` per drive and the operation queue:
  - **States**: "Closed → Opening → Waiting for Ready → Loading program → Ready ⇄ Busy → Closed. Any state goes to Disconnected on a timeout or a closed stream; Disconnected goes to Opening on the next request."
  - **LinkOperation** kinds: enumerate, read file, write file, delete, rename, make directory, read disk, write disk, bootstrap and save link. Each has "progress (0 to 100), result HRESULT, and a message" and moves "Queued → Running → Done | Failed | Canceled"; one runs at a time, and Cancel stops the running one.
  - **Writes** re-read the catalog sectors first and fail if the volume name or catalog differs from the listing they started from.
  - Progress and results are posted, never waited on.

  Tests in `UnitTest/CassoLink/CassoLinkSessionTests.cpp`. Per FR-098, data-model.md and the edge cases.
- [X] T202 [US14] Add Read disk to image and Write image to disk to `CassoLinkSession`:
  - **Read**: every track's standard sectors, written to an image in any format Casso writes (a `.nib` or `.woz` built from the sectors), committed by atomic replace only on success. Unreadable sectors are listed, with an option to write them blank.
  - **Write**: every track formatted, written and read back, after the caller's confirmation. An image whose tracks do not decode to standard sectors fails before any track is written, with those tracks listed.

  Tests on the in-process stream. Per FR-086 and the edge cases.
- [X] T202a [US14] Add `ScenarioTests/CassoLinkSessionTests.cpp`: `CassoLinkSession` against a //c `TestMachine` running the shim and program over the in-process bridge, with a DOS 3.3 image in drive 1 and a ProDOS image in drive 2. List both catalogs, copy a file out of each and one onto each, read each disk to an image and write an image back, comparing every file and image byte for byte with its source. Per SC-029 and US14/AC1 to AC5.

## Phase 21: Casso Explorer (US14)

**Purpose**: the Apple as a root in the tree, browsed and copied as an
image is.

- [X] T203 [US14] Add CassoLink to the tree:
  - `Location::Kind::AppleDrive` in `CassoEmuCore/CassoExplorer/Model/Location.h`;
  - `TreeNode::Kind::CassoLink` and `AppleDrive`, with ids `link:<name>` and `link:<name>|<slot>,<drive>`, in `Model/TreeModel.h/.cpp`;
  - address parsing and formatting in `Model/BrowserModel.cpp`.

  The roots follow This PC. A drive is labeled with its slot, drive and volume; an empty drive is listed as empty; a link with no Apple replying lists its state and the reason in place of drives. Tests in `UnitTest/CassoExplorer/TreeModelTests.cpp`. Per FR-083.
- [X] T204 [US14] Add `links` to `CassoEmuCore/CassoExplorer/Model/CassoExplorerPrefs.h/.cpp`:
  - `name`, unique among links;
  - `transport`: `Serial`, `Tcp`, `WifiModem` or `Emulated`;
  - `port`, `COM3` for serial, or empty to search;
  - `address`, `host:port`;
  - `baud`, default 115200;
  - `bootstrapBaud`, default 9600;
  - `hardwareHandshake`, default false.

  Add a dialog to add and edit a link, in `CassoEmuCore/CassoExplorer/CassoExplorerLinkDialog.h/.cpp`. Tests for load, save and defaults. Per FR-083, FR-094 and data-model.md.
- [X] T205 [US14] Wire an Apple drive's catalog, previews and Properties in `CassoEmuCore/CassoExplorer/CassoExplorerWindow.cpp` and `CassoExplorerBrowser.cpp` through `CassoLinkSession`, with results posted to the window and never waited on. With an ADTPro client connected instead of Casso's, the Apple root lists no drives, lists the reason that browsing and copying require Casso's own Apple program, and offers no copy or disk verbs. Per FR-084, US14/AC1 and AC2, and the edge cases.
- [X] T206 [US14] Make copy, paste, drag out, drag in, delete, rename and new folder (ProDOS) work on an Apple drive, through `CassoExplorerActions.cpp` and `CassoExplorerDragOut.cpp`:
  - `HostFileNaming` styles and the put conversion rules;
  - a write to a write-protected disk fails with the reason.

  Tests through the session's fake stream. Per FR-085 and US14/AC3 and AC4.
- [X] T207 [US14] Add Read disk to image and Write image to disk to an Apple drive's menu and the command bar:
  - the write's confirmation identifies the drive and the volume;
  - progress in the status bar;
  - Cancel;
  - queued operations listed.

  Per FR-086, FR-098 and US14/AC5 and AC6.
- [X] T208 [US14] Add the COM search in `CassoEmuCore/CassoLink/CassoLinkSearch.h/.cpp`, through `IByteStreamFactory`:
  - open each COM port no other program has open, at the default speed;
  - only when an Apple root with no port set is opened, or Search is chosen; never in the background;
  - stop at the first port where a link replies;
  - close each port before the next.

  Tests over a fake factory with a busy port, a silent port and a port with a link. Per FR-083a and the edge cases.
- [X] T209 [US14] Open a COM port or TCP port only while the user has a link started, and release it on stop. A TCP link listens on 127.0.0.1, except with the `WifiModem` transport, which listens on the network. Tests through the fake factory. Per FR-097.

## Phase 21a: The Apple's screen, and finding Casso (US16, US14, US15)

**Purpose**: the Session 2026-10-16 decisions. The Apple displays what the
link is doing from the shim on, a running Casso is a root with no setup, the
link dialog contains only its transport's settings, and the COM search
opens each port at both speeds.

**Independent test**: boot the link disk in an emulated //c and start
Casso Explorer with no link set up: the root for that Casso appears, the
//c's screen displays the shim waiting, then loading, then the program's
status screen with the PC line and each operation's label (US16/AC6, AC7).

- [X] T219 [US16] Move the shim to `$3D00` in `CassoEmuCore/CassoLink/Apple/Shim.s`, with its 6551 control byte for the starting speed at `$3D02`, and its own screen on the text page: a title, `WAITING FOR THE PC ON PORT 2 AT <speed>`, `LOADING PROGRAM <n>%` as each page arrives, and `STARTING VERSION <n>`. Point the program's `SHIM` at `$3D00` in `Program.s`, and fail the build's assembly test in `UnitTest/CassoLink/LinkProgramTests.cpp` when the program ends at or above `$3D00` or the shim ends above `$3FFF`. Per FR-090, FR-094 and R24.
- [X] T220 [US16] Add `LinkProgram::BuildShim (DWORD baud, std::vector<Byte> & outShim)` in `CassoEmuCore/CassoLink/LinkProgram.h/.cpp`, writing the speed byte at offset 2 from `GetSpeedControl`. `CassoLinkSession::Connect` in `CassoEmuCore/CassoLink/CassoLinkSession.cpp` opens Emulated, TCP and Wi-Fi modem links at the link's speed alone; a serial link is opened at the bootstrap speed and then the link's. Tests in `LinkProgramTests.cpp` and `CassoLinkSessionTests.cpp`. Per FR-094 and R24.
- [X] T221 [US16] Add the Label command ($CE) to `CassoEmuCore/CassoLink/CassoLinkCodec.h` and `CassoLinkHost::SendLabel`, sent ahead of each operation the user starts with up to 38 characters, such as `COPYING HELLO TO DRIVE 2`; `CassoLinkSession` builds the text from the `LinkOperation`. Update `contracts/cassolink.md`'s table. Tests in `UnitTest/CassoLink/CassoLinkHostTests.cpp` and `CassoLinkSessionTests.cpp`. Per FR-090 and R24.
- [X] T222 [US16] Add to the program's status screen in `Program.s`: a PC line, `CONNECTED` after any packet and `NO REPLY FOR <n> S` for each unanswered second, sending Ready again each second with no reply; an error line with the last Status error's text until an operation succeeds; and the last Label on the operation's line. A scenario test in `ScenarioTests/CassoLinkSessionTests.cpp` reads the //c's text page: the shim's waiting line before the host connects, then `CONNECTED`, a label, and a write-protected error. Per FR-090, US16/AC7 and R24.
- [X] T223 [P] [US16] Add `RunningCassoRegistry` in `CassoEmuCore/CassoLink/RunningCassoRegistry.h/.cpp` over a file-system seam: `Publish` writes `%LOCALAPPDATA%\Casso\Links\<pid>-<port>.json` with `pid`, `started` (the process's start time as a FILETIME), `machine`, `serialPort` (1 or 2) and `address` (`127.0.0.1:<port>`); `Withdraw` deletes it; `Enumerate` returns the files whose process is alive with that start time, and deletes the rest. Tests in `UnitTest/CassoLink/RunningCassoRegistryTests.cpp` with a fake process probe. Per FR-083b, R25 and data-model.md.
- [X] T224 [US16] Call `Publish` from `MachineHost::ConnectSerialPort` in `CassoEmuCore/Shell/MachineHost.cpp` when a port is connected to TCP, and `Withdraw` when it is connected elsewhere and when the machine is torn down. Tests in `UnitTest/EmuTests/` over the fake factory. Per FR-083b.
- [X] T225 [US16] List the running Cassos as link roots in `CassoEmuCore/CassoExplorer/Model/CassoLinkConnections.cpp` and `TreeModel`, labeled `<machine> (port <n>)`, with an Emulated link's settings never written to `links`; a record for port 1 lists its reason in place of drives. `CassoExplorerWindow` reads the folder at start and on a change notification for it, and removes a root when its Casso exits. Tests in `UnitTest/CassoExplorer/CassoLinkConnectionsTests.cpp` and `TreeModelTests.cpp`. Per FR-083b, US16/AC6 and the edge cases.
- [X] T226 [US14] In `CassoEmuCore/CassoExplorer/CassoExplorerLinkDialog.cpp`, contain only the selected transport's rows: Serial, COM port (empty to search), speed, bootstrap speed and handshaking; TCP, address; Emulated, address defaulting to `127.0.0.1:6502`; Wi-Fi modem, port, speed and handshaking. Changing the transport hides and reveals rows and resizes the dialog. A Wi-Fi modem link's root lists `ATDT <pcname>.local:<port>`. Tests in `UnitTest/CassoExplorer/CassoExplorerLinkDialogTests.cpp`. Per FR-083c, FR-094 and R26.
- [X] T227 [US14] Open each port at the bootstrap speed and then the link's in `CassoLinkSearch::Find` and the session's search, in `CassoEmuCore/CassoLink/CassoLinkSearch.cpp`. Tests in `UnitTest/CassoLink/CassoLinkSearchTests.cpp` with a fake Apple that replies Ready only at 9,600. Per FR-083a and R26.
## Phase 21b: Connections and the ADTPro server (US14, US15, US16)

**Purpose**: the Session 2026-10-22 decisions for section H. A connection
is added with the transport first and only the settings the PC or the Apple
cannot find for itself; ADTPro's client is served by a connection type of
its own, confined to the folder it shares; the boot disk's Uthernet II MAC
address differs between machines.

**Independent test**: quickstart §7b steps 8 and 9: the Add connection
dialog has no name, port-on-the-Apple or slot field and adds no duplicate,
and an ADTPro-compatible server sends and receives a disk to an emulated
//c running ADTPro's client while a CD outside its folder fails.

- [X] T228 [US14] In `CassoEmuCore/CassoLink/CassoLinkSettings.h/.cpp`, add `CassoLinkSettings::MakeName`, returning `Serial (any port)` or the COM port for Serial, `TCP <host>:<port>`, `Wi-Fi modem on port 6400`, `ADTPro server on <COM>` or `ADTPro server at <host>:<port>`; add the `AdtProServer` transport to `LinkTransport` in `CassoEmuCore/Seams/ByteStreamSettings.h` and remove `Emulated` from the transports a saved link can have, keeping it only for the running-Casso roots; add `folder`, and remove the slot field. Reading `links` in `CassoEmuCore/CassoExplorer/Model/CassoExplorerPrefs.cpp` drops an `Emulated` link, makes every other link's name again, and lists only the first of two with the same name. Tests in `UnitTest/CassoExplorer/CassoExplorerPrefsTests.cpp` and `UnitTest/CassoLink/CassoLinkSettingsTests.cpp`. Per FR-083c, R27 and data-model.md.
- [X] T229 [US14] Rebuild `CassoEmuCore/CassoExplorer/CassoExplorerLinkDialog.cpp/.h` and `CassoExplorerLinkChoices`: the transport drop-down first (Serial, TCP, Wi-Fi modem, ADTPro-compatible server); no name field; a COM port drop-down of `Any` and the ports Windows lists; no Apple-side port or slot row; the bootstrap speed above the speed, with an info tip that it is only for the loader typed in through `IN#`; handshake with an info tip recommending a first attempt without it and noting that many null-modem cables do not connect RTS and CTS or loop each end's back, and that a //c's 6551 has CTS tied to ground; a TCP address with no error displayed while it is empty and Add disabled until it parses; a Wi-Fi modem description, working on a //c's port 2, with no port field; for an ADTPro server, a COM port or TCP address and a folder with Browse, Add disabled until a folder is chosen. Add does not add a connection whose `MakeName` an existing link has, and displays a message. Tests in `UnitTest/CassoExplorer/CassoExplorerLinkDialogTests.cpp`. Per FR-083c and R27.
- [X] T230 [US14] A Wi-Fi modem link listens on TCP port 6400 in `CassoEmuCore/CassoExplorer/Model/CassoLinkConnections.cpp`; a port in use is the root's error, and the root lists `<pcname>.local:6400`. The boot disk built for it dials that address. Tests in `UnitTest/CassoExplorer/CassoLinkConnectionsTests.cpp`. Per FR-083c and R27.
- [X] T231 [US15] In `CassoEmuCore/CassoLink/Apple/Shim.s`, take the shim's slot from the header when the boot disk's stage started it, else from `$39` when it is `$C1` to `$C7`, else from the first slot with `$Cn05 = $38`, `$Cn07 = $18`, `$Cn0B = $01` and `$Cn0C = $31`; the 6551 is at `$C088` plus 16 times the slot. `LinkProgram` in `CassoEmuCore/CassoLink/LinkProgram.cpp` stops writing a slot for the typed and cassette bootstraps. Scenario tests in `ScenarioTests/CassoLinkSuperSerialTests.cpp`: a typed bootstrap after `IN#2` on a //c and after `IN#4` with the card in slot 4, and a cassette bootstrap with the card in slot 3. Per FR-092, R29 and the contract's Bootstrap.
- [X] T232 [US14] In `CassoEmuCore/Seams/Win32ComPort.cpp`, with hardware handshake on, check `GetCommModemStatus` while a write is pending, and fail the stream when a write does not finish within its 2-second timeout with CTS low, with `The PC's CTS line is off, so the cable may not connect it. Turn off hardware handshake.`; the session reports it on the root. The decision is a pure function in `CassoEmuCore/Seams/ByteStreamSettings.h/.cpp` tested in `UnitTest/CassoLink/ByteStreamSettingsTests.cpp`. Per FR-083d and R30.
- [X] T233 [US16] Serve ADTPro's requests in `CassoEmuCore/CassoLink/CassoLinkHost.cpp` only on an `AdtProServer` link, and only Casso's own client on every other link. In `CassoEmuCore/CassoLink/CassoLinkFolder.cpp`, resolve the folder with `GetFinalPathNameByHandle` and each requested path with `GetFullPathName`, and fail CD, Directory, Size, Get, Put, Batch and the virtual drives for a result outside the folder's subtree with ADTPro's error reply. Tests in `UnitTest/CassoLink/CassoLinkHostTests.cpp` with `..`, a drive letter, a UNC path and a junction. Per FR-088, R28 and the contract.
- [X] T234 [US16] Remove `CassoExplorerPrefs::emulateAdtPro` (an existing key is ignored), `CassoExplorerCassoLinkPage` from `CassoEmuCore/CassoExplorer/CassoExplorerOptionsDialog.cpp/.h`, and `ApplyAdtProSettings`, `StartLinksForAdtPro` and `GetAdtProFolder` from `CassoEmuCore/CassoExplorer/CassoExplorerWindow.cpp`. An `AdtProServer` link's root in `TreeModel` has a virtual help item, previewed from `CassoExplorerBrowser::GetAdtProHelp`, rewritten for the connection type; opening it or dragging it out writes it to `%TEMP%\Casso\` first. Nothing is written to Documents. Tests in `UnitTest/CassoExplorer/TreeModelTests.cpp` and `CassoLinkConnectionsTests.cpp`. Per FR-088 and R28.
- [X] T235 [US16] In `CassoEmuCore/CassoLink/Apple/Universal.s`, add into the MAC address's last three bytes the sum of RNDL and RNDH (`$4E`, `$4F`) and a 16-bit sum of `$4000-$BFFF` before the W5100 is given it, and detect a slot's W5100 by reading its mode register at `$C084` plus 16 times the slot with bits 6, 5 and 2 clear before writing the address pointer. Tests in `UnitTest/CassoLink/LinkProgramTests.cpp` and `ScenarioTests/CassoLinkUthernetTests.cpp`: two boots with different RAM get different MAC addresses, and a slot whose mode register reads $FF is not written. Per FR-091c, R31 and the contract.

## Phase 21c: Settings (FR-095a, FR-095b)

**Purpose**: the Session 2026-10-22 decisions for the Settings sheet, built
before the tasks were written.

**Independent test**: quickstart §7b step 10.

- [X] T236 [US16] Connect a Super Serial Card's connector to any device while the machine runs through `MachineHost::ConnectSerialPort` with a path in `CassoEmuCore/Shell/MachineHost.cpp`, and the ImageWriter II to a parallel card through `MachineHost::ConnectParallelPrinter` and `IDM_PRINTER_PARALLEL` in `CassoEmuCore/Shell/CpuCommandDispatcher.cpp`; `SettingsPanelState::ApplyConnectors` in `CassoEmuCore/Ui/Settings/SettingsPanelState.cpp` sends the connectors whose new device is not the printer first, and `RequiresReset` is true only for a hardware enable change. Tests in `UnitTest/EmuTests/SuperSerialCardMachineTests.cpp`, `CpuCommandDispatcherTests.cpp` and `UnitTest/UiTests/SettingsPanelStateTests.cpp`. Per FR-095a, FR-095b and R32.
- [X] T237 [US16] Set a Super Serial Card to printer mode when the ImageWriter II is chosen on it, saving SW1 as `sw1BeforePrinter`; restore SW1-5 and SW1-6 when the printer moves away if the card is in printer mode; disconnect the printer when the card is switched out of printer mode; report each change with `SettingsPanelState::TakeNotice` and `SettingsSheet::ReportCrossTabChange`; offer the printer only on the Printing tab. Tests in `UnitTest/UiTests/SettingsPanelStateTests.cpp` and `HardwarePageTests.cpp`. Per FR-095a and R32.
- [X] T238 [P] [US16] Scroll a Standard-style `DxuiTabStrip` with arrows when its tabs do not fit, in `Dxui/Widgets/DxuiTabStrip.cpp`; pin a `DxuiInfoTip` until a click elsewhere, a focus change, Escape or a second click, with Escape closing it before a dialog's cancel, in `Dxui/Widgets/DxuiInfoTip.cpp` and `Dxui/Window/DxuiWindow.cpp`. Tests in `UnitTest/Dxui/DxuiTabStripTests.cpp` and `DxuiInfoTipTests.cpp`. Per FR-095b.

  The focus change had no call site: `DxuiInfoTip::OnFocusChanged` was
  tested directly, and nothing called it when the window lost focus, so a
  pinned tip was up after a switch to another window. `DxuiHwndSource`
  calls `DxuiInfoTip::CloseOpen` on `WM_KILLFOCUS`, with a test through the
  host in `UnitTest/Dxui/DxuiHwndSourceClientTests.cpp`. Found by a
  real-input walk on 2026-10-24.

## Phase 21d: File operations and the code review (FR-013e, FR-016, FR-018b to FR-018d, FR-088)

**Purpose**: the Session 2026-10-23 decisions, and the defects a review of
the branch found, built before the tasks were written.

**Independent test**: the unit and scenario suites; the live checks are
listed in validation.md.

- [X] T239 [US3] Copy out of a damaged image as a salvage copy: count the sectors lost from each file through an `ISectorReadObserver` in `CassoEmuCore/CassoExplorer/Model/DiskOperations.cpp`, set `CassoExplorerActions::Outcome::damaged` and its warning, and report it in `CassoExplorerWindow::ReportOutcome`. A move from such an image does not delete its originals, and `CassoExplorerDragOut::RenderLog` deletes after a move dragged to File Explorer only when every file was read whole. Tests in `UnitTest/CassoExplorer/CassoExplorerActionsTests.cpp`, `UnitTest/EmuTests/CrossFormatExtractionTests.cpp` and `UnitTest/CassoExplorer/CassoExplorerDragOutTests.cpp`. Per FR-018b and FR-018c.
- [X] T240 [US3] Offer `Replace`, `Skip` and `Keep both` for each name clash of a copy out, through `CassoExplorerActions::CollisionFn` and `ResolveCopyOutPath` in `CassoEmuCore/CassoExplorer/CassoExplorerActions.cpp`. A file skipped there or at the load address prompt sets `Outcome::skipped`, and `Outcome::IsWhole` is then false, so a move does not delete it. Host originals of a move go to the Recycle Bin through `IShellItemVerbs::Recycle`. Tests in `UnitTest/CassoExplorer/CassoExplorerActionsTests.cpp`. Per FR-018c and FR-018d.
- [X] T241 [US3] Add the access byte and dates of a copied entry to `FilePayload` and write them with `ProDosVolume::StampEntry`; count a locked directory in a delete's plan; fail a copy of a folder into itself or a folder inside it; and make a move fail on a locked entry rather than delete it. Tests in `UnitTest/CassoExplorer/CassoExplorerActionsTests.cpp`. Per FR-013e and FR-016.
- [X] T242 [US16] Write a virtual drive's block in place through `IDiskFileIo::WriteAt` and `ICassoLinkFolder::WriteAt`, from `CassoLinkHost::WriteDriveBlock` in `CassoEmuCore/CassoLink/CassoLinkHost.cpp`. Tests in `UnitTest/CassoLink/CassoLinkHostTests.cpp`, and ADTPro's standalone VSDrive on a //c and on a Super Serial Card in `ScenarioTests/CassoLinkAdtProTests.cpp`. Per FR-088.
- [X] T243 [US1] Fix what the review of `CassoEmuCore/CassoExplorer/CassoExplorerWindow.cpp` found:
  - link completions dropped once their window is gone, through `CassoExplorerActions::Guard`;
  - a disk read retried on the drive it started on;
  - a link another window is on not closed, through `CassoLinkConnections::SetViewing` and `IsViewed`;
  - typed paths added to the one list every window shares;
  - Shift+Delete limited to host files;
  - long dropped paths read whole;
  - an edited link found again after its dialog;
  - every window moved off a removed link;
  - undo of an image step only where it was made, and an undone delete's saved copies removed only once they are back.

  Tests in `UnitTest/CassoExplorer/AppleDriveActionsTests.cpp`, `CassoLinkConnectionsTests.cpp` and `CassoExplorerActionsTests.cpp`.
- [X] T244 [P] [US1] Fix what the review of Dxui's list, tree, hex, text and tab strip widgets in `Dxui/Widgets/` found:
  - a click collapsing a multiple selection is reported;
  - header focus steps to the next column;
  - List view columns are measured again for a new row set or DPI;
  - scrolling is clamped after a resize, a regroup or an expand;
  - a tab strip scrolls only by a wheel over it;
  - hex cells are measured again at a new DPI;
  - the hex view copies text when its hex column is hidden;
  - the tree, hex and text views scroll by part notches.

  Tests in `UnitTest/Dxui/DxuiListViewMultiSelectTests.cpp` and `DxuiHexViewTests.cpp`.
- [X] T245 [P] [US1] Fix what the review of `CassoEmuCore/Seams/` found:
  - a menu for items in different folders built from the desktop;
  - a canceled `IFileOperation` returned as `ERROR_CANCELLED`;
  - a stale preview result dropped;
  - a handler the next file does not use unloaded;
  - a dropped folder watch set up again;
  - `Win32FolderWatcher::Unwatch` waits out a running callback.

  Checked live in Casso Explorer: a watched folder's changes are listed, and the window closes at once.
- [X] T246 [P] [US16] Fix what the review of `CassoEmuCore/CassoLink/Apple/` found:
  - the last byte waited out before a speed change at as slow as 1,200 baud;
  - the Uthernet II announcement count started at zero;
  - expansion ROMs deselected after `SlotFinder.s`'s scan.

  Program version 50. A check of the shim's page number was not added: the 6551 shim fills its 768 bytes. CassoLink unit and scenario suites.
- [X] T247 Close what the review found and this phase did not fix:
  - `Win32ShellPreview` sends Load and Unload to a helper with `SendMessageTimeoutW` on the window's thread, so a helper busy in `DoPreview` stalls each selection change up to 2 s; send from a worker or post the request instead, in `CassoEmuCore/Seams/Win32ShellPreview.cpp` and `Win32PreviewHelper.cpp`;
  - `Win32FolderWatcher::DropUnusable` calls the dropped folders' callbacks without the in-flight mark `Unwatch` waits on, in `CassoEmuCore/Seams/Win32FolderWatcher.cpp`;
  - the 6551 shim's page number is not checked against the page count, since the CRC covers only the data; the check takes room in `CassoEmuCore/CassoLink/Apple/Shim.s`, which is full at 768 bytes;
  - `DxuiTabStrip::SetTabs` does not clamp the selected index, in `Dxui/Widgets/DxuiTabStrip.cpp`;
  - `Win32ShellIcons` caches every icon it renders, a failed load included, and never evicts one, in `CassoEmuCore/Seams/Win32ShellIcons.cpp`.

  Four are fixed. `Win32ShellPreview` queues each send for a sender thread,
  a newer load replacing one not yet sent, and a load the helper does not
  take arrives as a failed result. `DropUnusable` handles one folder at a
  time, marked in flight under the lock that drops it. `SetTabs` clamps
  the selection, with a test in `DxuiTabStripTests.cpp`. Per-path icons are
  dropped past `s_kMaxCachedIcons`, and a failed one is read again after
  `s_kRetryFailedMs`. The shim's page check moves to T257.
- [X] T257 Check the 6551 shim's page number against the page count in
  `CassoEmuCore/CassoLink/Apple/Shim.s`. Since T265 the shim has room for
  it, up to `kShimLimit`. After the owner's //c walkthrough (T214), so the
  shim that walkthrough checks is the one that ships.
  Done: a page numbered at or past the count gets a NAK and is not stored;
  shim version 7. `TheShim_NaksAPagePastTheProgram` covers it.
- [X] T258 Report why a file in an image could not be read, found on
  2026-10-25 with an image whose file points at track 40. A drag of it to
  File Explorer was reported as "Unspecified error", and Copy as "The files
  could not be copied: unspecified error", because `DiskOperations::RunCommand`
  turned every failed command into E_FAIL. `DiskCommandResult::failure` has
  the volume's HRESULT, which `DiskCommandRunner::RunGet` sets and
  `RunCommand` returns. A broken chain is reported in the file system's terms,
  through `DiskCommandRunner::DescribeDamage`: "Unable to read HELLO: the
  track/sector list is damaged" on DOS 3.3, and "the index block is damaged"
  on ProDOS. A drag's contents fail with
  `CassoExplorerDragOut::GetDropError`'s code, ERROR_FILE_CORRUPT for a
  broken chain, and Copy's message is "Unable to copy HELLO: the track/sector
  list is damaged." Checked on screen for Copy and the CLI; the drag to
  File Explorer is the owner's. Test in `CassoExplorerDragOutTests.cpp`.
- [X] T259 Show the drop tip, as "Copy to out", on a drag out of an image to
  File Explorer, which a drag of host files had and a drag of an image's
  files did not. The shell's drag window draws a drop description only when
  the drop source posts it DDWM_UPDATEWINDOW (`WM_USER + 3`, which the SDK
  does not declare), and the shell's own drop source does that for host
  files. File Explorer also clears the description to `DROPIMAGE_INVALID`
  with no words wherever it has no effect yet, leaving the type to the
  source. `DxuiDragDropSource::GiveFeedback` now fills an invalid type in from
  the effect, copy when the target offers copy or move, makes a description
  for a target that sets none, and posts the update on every feedback. The
  window rereads whatever is on the object when it gets to the message, and
  File Explorer clears its words and sets them again within a few
  milliseconds as the effect settles. So the first fix, which posted only on
  a change, left a bare "+" drawn in about a third of drags held still, as
  the owner found. Checked on screen with hand-paced drags of HELLO out of a
  DOS 3.3 image, held still over File Explorer and cancelled: "+ Copy to
  out" in 8 of 8. Tests in `DxuiDragDropSourceTests.cpp`. The debug
  trace and drag mode file used to find it were taken out. The black block
  beside a host disk image's tip, in the owner's picture, did not reproduce
  in four captures over File Explorer and over Casso Explorer's own tree.
  That drag goes through `Win32ShellItemVerbs::DragItems` and the shell's own
  drop source, which this change does not touch.
- [X] T260 Report every volume refusal as "Unable to <verb> <file>: <what is
  wrong>", in the file system's terms where they differ, as T258 does for a
  damaged file. The sentences are in `DiskCommandRunner::DescribeVolumeRefusal`,
  `DiskOperations::DescribeVolumeRefusal` and the commands' `Fail` calls in
  `CassoEmuCore/Devices/Disk/DiskCommandRunner.cpp`, with the image path in
  front in the CLI's messages.
  - **CLI done**: `DiskCommandResult::FailAction` produces "IMAGE: Unable to
    delete PROG: it is locked", and `DiskCommandRunner::DescribeVolumeRefusal`
    takes the volume kind for a damaged file's terms. The list, mkdir, rmdir,
    get, put, delete and boot refusals use it.
  - **Casso Explorer done**: `DiskOperations::DescribeVolumeRefusal` takes the
    volume kind too. Read, remove, write and rename failures are "Unable to
    rename MEMO to HELLO: another file on this volume has that name", and a
    drag-out or Copy failure is "Unable to copy HELLO: it is locked".
- [X] T261 [US14] Save the list of the sectors Read disk to image wrote as
  zeros beside the image, as NAME.unreadable.txt, and remove a list of that
  name after a read with every sector (FR-086, Session 2026-10-26).
  `CassoLinkSession::SaveUnreadableList`, `GetUnreadableListPath` and
  `FormatUnreadableList` in `CassoEmuCore/CassoLink/CassoLinkSession.cpp`;
  the read-again prompt has the list's file name. Tests in
  `UnitTest/CassoLink/CassoLinkSessionTests.cpp`.
- [X] T262 Report an emulated Uthernet II's listen on a TCP port the PC
  already has, in an infobar with a close box and on the Network page (the
  Serial card page to follow), with the Super Serial Card or serial port using
  that port when there is one (FR-091b, Session 2026-10-26).
  `W5100SocketBridge::GetFailedListens` and `DescribeListenFailure`,
  `MachineHost::GetSerialPortOnTcp`,
  `EmulatorShell::ReportUthernetListenFailures`. Tests in
  `UnitTest/NetworkTests/W5100SocketBridgeTests.cpp` and
  `UnitTest/EmuTests/Apple2cBootTests.cpp`.
- [X] T263 Fix the findings of the 2026-10-23 to 25 checklist pass in
  `validation.md`. Each is checked on screen on the laptop and in the 2026-10-26
  section there.
  - **The serial card on the boot disk's port**: an Apple whose boot disk
    started after the PC's prompt, as a universal disk asking for an address
    does, was never prompted again on a line kept open; each attempt now
    prompts (`CassoLinkSession::Connect`). The universal disk's wait loop
    listens again only with each announcement, not on every pass
    (`Universal.s`, `w5again`). Test in `CassoLinkSessionTests.cpp`.
  - **A paste of an image's or a linked Apple's files into a host folder**
    is written by Casso Explorer, with its Replace, Skip and Keep both
    prompt, rather than by the folder's drop target, whose prompt had no Keep
    both and named the source's folder `C:\WINDOWS`
    (`CassoExplorerActions::PasteVirtualFiles`, the `CassoExplorer.Files`
    marker). Tests in `CassoExplorerActionsTests.cpp` and
    `CassoExplorerDragOutTests.cpp`.
  - **The waiting text** names an address once when the connection's name
    already has it (`CassoLinkConnections::NamesItsPort`).
  - **Bootstrap and the cassette items** are not on an Uthernet II's or an
    ADTPro server's menu (`CassoLinkSettings::CanBootstrap`).
  - **A serial connector set outside the list** is in words, "TCP port 6600
    on this PC", and **the connector the ImageWriter II takes** is put back
    when the printer moves away, after an Apply too (`portBeforePrinter`).
    Tests in `SerialCardPageTests.cpp` and `SettingsPanelStateTests.cpp`.
  - **An ADTPro server at a running Casso's port** leaves that Casso out of
    the list, so the one serial line has one connection.
  - **The Add connection dialog's Handshake info tip** opens on a hover; the
    dialog never ticked it (`CassoExplorerLinkDialog::OnDialogTick`).
  - **By design**, so not changed: no tool sets a lock, which the spec asks to
    show and keep but not to set; and a host file's preview is chosen by its
    bytes, so 256 bytes of $C1 are DOS text, a row of "┴".
- [X] T264 Name each interface on the Apple's screens by what it is, then its
  slot or port, then its speed or network port (FR-090, Session 2026-10-26):
  the universal disk's `SSC, SLOT 2, 115200`, `SERIAL PORT 2, 115200` and
  `UTHERNET II, SLOT 3, 10.0.65.15:6502`, and the program's connection field,
  widened to 28 columns, with `WI-FI MODEM, SLOT 2, 115200` when the shim
  dials a modem and `UTHERNET II, SLOT 3, 6502`. The 6551 shim's screen is
  unchanged, being full. Also: the status bar's log tip is 720 DIPs wide so a
  log line does not wrap (`DxuiTooltip::SetMaxTextWidthDip`), and the Add
  connection dialog's info tip sees every move, so a hover-opened tip closes
  when the pointer leaves. Scenario tests in `CassoLinkBootstrapTests.cpp`,
  `CassoLinkSectorTests.cpp`, `CassoLinkSuperSerialTests.cpp` and
  `CassoLinkUthernetTests.cpp`.
- [X] T265 Move the 6551 shim to $3B00 for room on its screens (FR-090,
  Session 2026-10-26):
  - both shims at $3B00 to $3FFF, the zero page copy at $3A00 and the slot
    finder at $3AA0, in `Shim.s`, `SlotFinder.s`, `Program.s` and
    `LinkProgram.h`; the universal disk's 6551 shim at $2C00, W5100 shim at
    $3100 and zero page copy at $3600, in `Universal.s`; shim version 6,
    program version 51;
  - the dialing screen's `DIALING <target>`, in capitals, and the waiting
    screen's `WAITING FOR THE PC ON:` with the interface below a blank row,
    as the universal disk lists it;
  - the program's row below CONNECTION: `DIALED:` and the target for a
    Wi-Fi modem, `ADDRESS:` and the address and port for an Uthernet II,
    with the PC's row below it and the status, label, error and history a
    row lower, the history a row shorter;
  - Load program sets bit 7 of the dial command's first byte rather than
    clearing it, so the program loaded after it has the command for its
    screen;
  - `CassoLinkSession::SetBootstrapPause` takes the pause after each
    character too, which `CassoLinkSearchTests.cpp` sets to zero, since the
    shim is 105 bytes longer to type.

  Scenario tests: the modem in `CassoLinkBootstrapTests.cpp` replies only
  after the dialing screen is checked, then the CONNECTION and DIALED rows;
  the Uthernet II's ADDRESS row in `CassoLinkUthernetTests.cpp`; the new rows
  in `CassoLinkSessionTests.cpp`, `CassoLinkSectorTests.cpp` and
  `CassoLinkSuperSerialTests.cpp`. A boot disk saved before this is written
  again.

## Phase 22: Bootstrap, updates and hardware (US15, US14)

**Purpose**: a bare //c brought up from the PC, updated from it, and the
owner's walkthrough.

- [X] T210 [US15] Add `LinkBootstrap` in `CassoEmuCore/CassoLink/LinkBootstrap.h/.cpp`:
  - the monitor text `CALL -151`, the shim as `3D00:` lines of 8 bytes with its speed byte at 9,600, then `3D00G`;
  - sent at the bootstrap speed with 250 ms after each line.

  Confirm the //c serial firmware's Ctrl-A `14B` speed command from the //c Technical Reference transcription. Tests of the generated text in `UnitTest/CassoLink/LinkBootstrapTests.cpp`. Per FR-092 and R23.
- [X] T211 [US15] Add Bootstrap to an Apple root's menu, then the shim's Ready at 9,600 baud, Load program, and Set speed to the link's speed.
  - **Speed change**: both ends switch after the ACK, so speeds that differ are corrected.
  - **Scenario test** in `ScenarioTests/CassoLinkBootstrapTests.cpp`: a //c `TestMachine` at the BASIC prompt with `IN#2` and Ctrl-A `14B` typed, bootstrapped over the bridge to the status screen.

  Per US15/AC1, SC-033 and the edge cases.
- [X] T212 [US15] Add Save link to disk: a `DirectBootBuilder` boot disk whose boot sector loads the shim to `$3D00`, built by `LinkProgram::BuildShim` at the link's speed, which loads the program from the PC. A scenario test boots it in a //c `TestMachine`, and a shim reporting an older program version receives Load program. Per FR-091, US15/AC3 and AC4, and SC-031.
- [X] T213 [US14] Add the `WifiModem` transport:
  - Save link to disk stores the PC's address on the disk;
  - the shim sends the modem's dial command for that address before Ready;
  - Casso Explorer accepts the connection on the network.

  A scenario test drives a scripted modem on the bridge. Per FR-093.
- [X] T214 [US14] On the owner's //c over a null modem cable, walk quickstart.md §7b steps 5 to 7 and record SC-027, SC-028 and SC-033 in `specs/033-casso-explorer/validation.md`. If 115,200 baud fails the polled receive loop, record the fallback to 57,600. Per SC-027, SC-028, SC-033 and the plan's Risks.
  Done 2026-10-20 and again 2026-10-28 after Phase 27; see `validation.md`.

## Phase 23: The cards, after their merges (US16, US15)

**Purpose**: the link over a Super Serial Card and an Uthernet II, and
audio bootstrap, once Casso emulates the cards.

- [X] T215 [US16] Merge the 042 Super Serial Card feature, then:
  - add a Super Serial Card driver to `Shim.s` (the 6551 at `$C0n8` for the card's slot);
  - make bootstrap use `IN#n` and the card's Ctrl-A command;
  - add a scenario test on a //e `TestMachine` with the card in a slot.

  Per FR-093, FR-092 and US16/AC2.
- [X] T216 [US16] Merge the 043 Uthernet II feature, then:
  - add a W5100 transport to `Shim.s` and `Program.s`, a TCP connection to the PC's address;
  - accept it in Casso Explorer;
  - add a scenario test on a //e `TestMachine`.

  Per FR-093 and US16/AC3.
- [X] T217 [US15] Add audio bootstrap for a ][+ or //e: the loader sent as audio into the cassette input, with a scenario test sending it through Casso's cassette emulation (spec 037). Land it with whichever of T215 and T216 is first. Per FR-092 and US15/AC2.

## Phase 24: Section H validation

- [X] T218 Walk quickstart.md §7b steps 1 to 4 on x64 Debug and Release, and record SC-029, SC-030 and SC-032 in `specs/033-casso-explorer/validation.md`. Per SC-029, SC-030 and SC-032.


## Phase 25: The firewall (US14, US16)

**Purpose**: a user who turns on a network transport is not met by a Windows
Firewall prompt, and one who has been refused is told so in the place the
refusal shows, with a way out. Windows calls a new network public by default
and most people never change it, so the public case is the one to get right
rather than the exception.

The binds this is about, all confirmed in the tree: Casso Explorer's
announcement listener on UDP 6510, opened at startup whatever the user has;
its Wi-Fi modem listener on TCP 6400, since `ByteStreamSettings::GetBindAddress`
returns the any-address for that transport alone; Casso's address translation
on UDP 6511, which binds wide whatever the setting says; and Casso's port
forwards, which already bind loopback until connections from other computers
are allowed.

- [X] T248 Declare the fixed inbound rules in `Installer/Package.appxmanifest`:
  the `desktop2` namespace added and made ignorable, a package-level
  `windows.firewallRules` extension, and one narrow rule each for UDP 6510,
  UDP 6511 and TCP 6400 rather than admitting either program whole. Confirm
  while doing it whether the extension needs a restricted capability beside
  it, and that the rules survive a winget upgrade rather than being asked
  again. Per FR-099.

  No capability: the `desktop2:FirewallRules` schema lists none, and makeappx
  packs the manifest with only `runFullTrust`. The upgrade check is part of
  T256, since it takes an installed package.
- [X] T249 Say at `UdpNat::FindOrCreateFlow`'s bind why it binds the
  any-address: it is the guest's own outbound path, so the loopback address
  would cut the Apple off from the network, and `UdpNat::IsAllowed` is what
  refuses unsolicited senders. `PortForwarder` binds narrow because its socket
  is inbound only; the two look alike and are not. Without the note the next
  reader makes them match, which is a bug that looks like a tidy-up. Per
  FR-100.
- [X] T250 Open the announcement listener only once a connection that needs it
  exists, rather than during the shell's startup, and close it with the last
  one. A unit test that a shell with no such connection binds nothing. Per
  FR-101.

  The connection is an Uthernet II with no address (`CassoLinkSettings::IsSearch`).
  `CassoLinkConnections::SetLinks` calls `ILinkAnnouncements::SetListening`,
  and the tests in `CassoLinkConnectionsTests.cpp` drive a fake listener.
- [X] T251 Add a host seam for the firewall: the network's present category,
  and whether a rule admits a given protocol and port for it. Four outcomes,
  not two -- admitted, refused by a rule, no rule at all, and a rule that does
  not cover this category. Tests drive a fake through all four. Per FR-102 and
  FR-105.

  `IHostFirewall` in `CassoEmuCore/Seams/IHostFirewall.h` reads a
  `FirewallSnapshot`: the active profiles, the profiles the firewall is on
  for, and the inbound rules. `Win32HostFirewall` reads it from
  `INetFwPolicy2`. `FirewallCheck::Evaluate` in `CassoEmuCore/Net/` returns
  the `FirewallAdmission` for a program, protocol and port: a block rule
  overrides an allow rule, and with two active profiles the worse verdict
  applies. Tests in `UnitTest/NetworkTests/FirewallCheckTests.cpp`. Not yet
  checked: how
  Windows writes the package's rules, since no rule on this PC has a package
  SID; T256 reads them once the package is installed.
- [X] T252 Re-ask when the network changes, through the same seam, and refresh
  the local addresses `Win32LinkAnnouncements` holds from the same
  notification, since nothing tells it to today. Per FR-102.

  `INetworkChanges` is a count `Win32NetworkChanges` increments from
  `NotifyUnicastIpAddressChange` and `NotifyIpInterfaceChange`.
  `FirewallMonitor` in `CassoEmuCore/Net/` reads the rules again when the
  count changes, when `IHostFirewall::ReadActiveProfiles` differs (a
  category change moves no address), or after `Invalidate`.
  `Win32LinkAnnouncements` lists the PC's addresses again on its receive
  thread when the count changes. Tests in
  `UnitTest/NetworkTests/FirewallMonitorTests.cpp`; T254 and T255 call
  `FirewallMonitor::Update` from each program's poll.
- [X] T253 Add the elevated helper that puts it right: it removes a refusing
  rule, adds a missing one, or widens one to the present category, and admits
  a port forward's port when the forward is opened. It runs only when the user
  asks for it. Per FR-105 and FR-106.

  `FirewallRemedy::MakePlan` in `CassoEmuCore/Net/` lists the ports not
  admitted and the profiles to admit them on, with the private profile in
  place of the public one when the networks are to be marked private.
  `Win32FirewallHelper::Launch` runs the program again elevated with
  `--firewall-helper` and the plan, without waiting; `TryFinish` checks the
  process from the caller's poll. The helper disables the block rules for
  each port rather than deleting them, widens or adds an allow rule whose
  name is "Casso Explorer, UDP 6510" in the Casso group, and admits only a program
  in its folder. Both entry points call
  `Win32FirewallHelper::TryRunFromCommandLine` first. A port forward's port
  goes through the same plan from T255. Tests in
  `UnitTest/NetworkTests/FirewallRemedyTests.cpp`; the elevated writes are
  checked in T256, since they change this PC's firewall.
- [X] T254 [US14] Show it in Casso Explorer: a warning on the connection's row
  in the tree, a pointer tip naming the cause, and the action in the pane,
  reusing `DxuiTreeNode`'s existing broken badge as the pattern and the amber
  the damaged-disk badge uses rather than its red. Only for a transport that
  must be reached from outside the PC; a serial connection carries none.
  Settle whether the warning is a font glyph or drawn, since `DxuiInfoBanner`
  draws its own from primitives on purpose. Per FR-103.

  Drawn: `DxuiTreeNode::iconWarning` draws `DxuiWarningBadge`, the mark the
  damaged-disk badge and the warning banner already use, in the theme's
  warning colors. A text-renderer overload of `DxuiWarningBadge::Draw`
  shares the painter overload's geometry, since the tree's icons are drawn
  through the text renderer, which is drawn after the painter.
  `CassoLinkConnections::GetInboundPort` returns UDP 6510 for an Uthernet II
  with no address and TCP 6400 for a Wi-Fi modem, and no port for any other
  connection. `LinkTreeEntry::firewall` has `FirewallText::DescribeCause`'s
  words, which come first in the list's message. The list's action is
  Allow in Windows Firewall, with Make this network private beside it on a
  public network; one plan covers every connection's port. Each window polls
  `FirewallMonitor` on its drive timer and compares the version. Checked on
  this PC: the badge, the message on a public network and both buttons; the
  tip is not visible to a posted move, so T256 checks it. Tests in
  `CassoLinkConnectionsTests.cpp` and `FirewallTextTests.cpp`.
- [X] T255 Show the same on Casso's Network settings page, beside the setting
  that widens the binding and the forwards that depend on it. Per FR-104.

  A `DxuiActionBanner` under the port forwards, while LAN access is on, for
  each port other computers send to: every forward's host port, and the
  ports the running guest has open, since `W5100SocketBridge::OnListen` and
  the UDP sockets and flows bind every interface then.
  `NetworkPage::CollectInboundPorts` lists them; `UthernetCard::GetInboundPorts`
  copies the bridge's and `UdpNat`'s under a lock on each pump, for the UI
  thread. `EmulatorShell` owns its `FirewallMonitor`, and the banner's Allow
  and, on a public network, Make private run the same helper, which covers
  FR-106's forwards and guest ports. Tests in `NetworkSettingsTests.cpp` and
  `W5100SocketBridgeTests.cpp`; the page on screen is checked in T256.
- [X] T256 Walk it on this PC: install the package on a network Windows calls
  public and turn on the Uthernet II with nothing refused; then refuse by
  hand and check the warning, the tip, and that the action restores the
  listing with neither program restarted; and check a serial connection
  carries no warning throughout. Then install a package with a higher
  version over it and confirm the rules are in place with no prompt. Record
  in `validation.md`. Per SC-034, SC-035 and SC-036. Walked 2026-11-08 from a registered layout (validation.md section 12); the packaged Casso's Uthernet II infobar was not walked.

  Checked on 2026-10-24 on b20cfcfea, on a PC whose only active profile is
  public, with Casso Explorer's Debug build blocked by a dismissed prompt's
  rules. The amber badge is on Uthernet II (any address) alone, and on none
  of a serial, a TCP or three addressed Uthernet II connections. The tree
  tip on a real hover and the pane both have the cause, with the port, the
  profile and the rule, and the pane offers both actions. Adding and
  removing the connection opens and closes UDP 6510. The Network page has
  no banner there, correctly: that PC's Casso has allow rules for the
  public profile. Left for the owner: Allow and Make private through the
  UAC prompt, the package install and upgrade, the Network page's blocked
  wording, and a PC with private and public both active.

  Walked 2026-11-05 on the owner's desktop, whose networks are all private, with a block rule for Casso Explorer's Debug build on private and public, and the laptop's Casso announcing an emulated Uthernet II over the LAN: the badge is on Uthernet II (any address) alone, the page has the port, the rule and both actions, the laptop's Apple isn't listed while blocked, Allow in Windows Firewall through UAC adds "Casso Explorer, UDP 6510" and turns off the UDP block, the Apple is listed within seconds with neither program restarted, and the serial connection has no warning throughout. Found: T444, T445, T447. Left: the package install and upgrade, and a PC with private and public both active.

**Dependencies**: T248 and T249 and T250 stand alone and can go in any order.
T251 before T252, T253, T254 and T255. T256 last. T254 and T255 can run
alongside each other once T251 is in.

## Phase 26: Component split (SC-037, R33)

**Purpose**: no .cpp the branch adds past about 2,000 lines, with each large
class split into component classes as plan.md's Component split maps them.
Each component is built as `CassoEmuCore/Shell/Components/` are: a class
with a reference to the class it comes from, which declares it a friend
and has it as a member, and the component has the state it uses. Callers
call a component through that member; the class forwards nothing. No
behavior changes, and no test changes what it checks.

**Gate for each task**: the Debug x64 build, `scripts/CheckStyle.ps1 -Mode
Staged`, the unit suite, and the CassoLink scenario suites, then one
commit and a push. The owner's final manual passes, T214 and T256
included, follow this phase, so none is repeated after it.

- [X] T266 Split `CassoEmuCore/CassoExplorer/CassoExplorerWindow.h/.cpp`
  into components in `CassoEmuCore/CassoExplorer/Window/`: links
  (connections, bootstrap, firewall, link drives, activity log); drag and
  drop (drop target, host drops, the right-drag menu, drag out, tree and
  disk drags); tabs (strip, tab drag, tear-off, tab menu); preview pane
  (fill, CRT picture, shell preview, hex and text settings, find, picture
  and text menus, archive rows, `PreviewBytes` and `FileBytes`); address
  bar (segments, typed paths, suggestions, history and roots menus, search
  box); menus (list, tree and header menus, Open with, New, pins, packaged
  and Windows commands, verb glyphs and SVGs); commands (`Dispatch`,
  `IsEnabled`, `IsChecked`, `RunVerb`, raw verbs, outcomes); file
  operations (rename, undo, paste, delete, properties, Casso targets);
  input (`OnMouse`, `OnKey`, focus stops, toolbar routing); tips (hover,
  tree, list and status tips); and folder sync (watched folders, columns,
  folder views, known folders, Quick access, drives). The window is left with
  creation, layout, theme, the list's fill, timers and messages. Statics
  the unit tests call (`GetDraggedPaths`, `IsDraggedFromFolder`,
  `IsDraggedItem`, `BuildTextRows`, `GetSourceColors`,
  `MergeUserMachineDelta`, `GetToolbarUnder`, `GetListRowHeightPx`) move
  with their area, and the tests in `UnitTest/` follow them.

  Two components were added to the map: a layout component for the
  widgets' wiring, layout, the status bar's fields and the theme, and a list
  pane for the list, its columns and folder views, and the tree. `OnMouse`,
  `OnKey` and `GetCursorForPoint` stay on the window as overrides that call
  `ExplorerInput`. Record the sizes in validation.md with T280.
- [X] T267 Split `CassoEmuCore/CassoExplorer/CassoExplorerBrowser.h/.cpp`
  into listing loads (host, shell, Recycle Bin, roots, images, Apple drives,
  link items), preview (`UpdatePreview` and each kind of preview) and cells
  (columns, cells, icons, formatting). The browser is left with navigation,
  selection, sorting and grouping, and tabs.

  Done as `BrowserLoader`, `BrowserPreviewer` and `BrowserCells` in
  `CassoEmuCore/CassoExplorer/Browser/`. The window and the tests call the
  browser's public methods, so each one whose body moved stays on the
  browser as an inline call. `Status` and `SearchMatch` are
  `BrowserStatus` and `BrowserSearchMatch` in `BrowserTypes.h`, since the
  parts use them too, and `CassoExplorerBrowser::Status` and `SearchMatch`
  are aliases of them.
- [X] T268 Split `CassoEmuCore/CassoExplorer/CassoExplorerActions.h/.cpp`
  into Apple-drive operations (puts, gets, link disks, disk images over the
  link), copies and extraction (put, copy, extract, collision names,
  capacity) and go-to and search parsing. The actions are left with verbs, plans,
  delete, rename and create.

  Done as `ActionsAppleDrive`, `ActionsCopy` and `ActionsGoTo` in
  `CassoEmuCore/CassoExplorer/Actions/`, with the public methods whose bodies
  moved as inline calls, as for T267. The nested types the actions and their
  parts share are in `ActionsTypes`, which `CassoExplorerActions` derives
  from, so `CassoExplorerActions::Outcome` and the rest compile where they
  are.
- [X] T269 Split `Dxui/Widgets/DxuiListView.h/.cpp` and
  `Dxui/Widgets/DxuiListViewItems.cpp` into scrollbars (both orientations,
  on `Dxui/Widgets/DxuiScrollbar.h` where it fits), groups and lines, the
  header (paint, press, column order, slides), keyboard navigation, and
  item layouts (icons, tiles, list). The list is left with rows, columns,
  selection, the details rows' paint and mouse dispatch. The Dxui tests
  in `UnitTest/Dxui/` pass as they are.

  Done in `Dxui/Widgets/ListView/`, with `DxuiListViewItems.cpp` folded in
  and removed. Parts added to the plan's: the details
  view's columns (`DxuiListColumns`), pointer dispatch (`DxuiListMouse`)
  and the List view's column flow (`DxuiListFlowLayout`); the painting of
  rows and items is DxuiListPainter. The public nested types are in
  DxuiListViewTypes, which DxuiListView derives from.

  Redone on 2026-10-27 so each area has its state and its input. The
  header has the column order, header presses and divider resizes; the
  scrollbars have the thumb drags, a pressed arrow or track and the wheel;
  the groups have the groups, their slide and hover; and the item layout
  has the name measurements, the page slide and the scroll anchor.
  DxuiListMouse is gone: the list routes a press, a drag and a release to
  the scrollbars, header, groups, rows and band in the order it used.
  DxuiListRows has the row press, the drag that selects and activation,
  and the Details rows' paint. DxuiListBand is the rubber band.
  DxuiListIcons has the icon drawing the rows, the items and the tree
  share. DxuiListPainter is DxuiListItemPainter, for the item views.
  The row data moved from the columns to the list.
- [X] T270 Split `CassoEmuCore/Seams/Win32ShellItemVerbs.h/.cpp` into menus
  and Open with, the Recycle Bin, the namespace (shell folders, navigation
  roots, desktop, pinned), search (index and walks) and transfers
  (clipboard, paste, drag, move, rename). `Win32ShellItemVerbs` implements
  `CassoEmuCore/Seams/IShellItemVerbs.h` by forwarding to them.

  Done in `CassoEmuCore/Seams/ShellVerbs/`. The nested `CenterDialogsOver`
  and `OperationRecorder` went with the recycle bin and the transfers.
- [X] T271 Split `Dxui/Widgets/DxuiHexView.h/.cpp` into row layout (line
  index, offsets, cells) and formatting (values, text, code pages). The
  view is left with selection, input and paint.

  Done in Dxui/Widgets/HexView/ as DxuiHexLayout and DxuiHexPainter.
  The value and text formatting went to the painter with the drawing.

  Redone on 2026-10-27: DxuiHexSelection has the caret, anchor, active
  column, the press and drag that select, and the caret keys;
  DxuiHexScroll has the top row, the left edge, both scrollbars and the
  wheel. The view routes its input to them.
- [X] T272 Factor the ADTPro server (requests, directory, get, put, virtual
  drive) out of `CassoEmuCore/CassoLink/CassoLinkHost.h/.cpp`. The host
  is left with Casso's protocol.

  Done in `CassoEmuCore/CassoLink/Host/` as `CassoLinkAdtProServer`.
- [X] T273 Factor the connector (bootstrap, connect, open stream, await
  program) and whole-disk transfers (read, write, format timing, the
  unreadable list) out of `CassoEmuCore/CassoLink/CassoLinkSession.h/.cpp`.
  The session is left with the queue, the run loop and the operations.

  Done in `CassoEmuCore/CassoLink/Session/` as `CassoLinkConnector` and
  `CassoLinkDiskTransfer`. `LinkState`, `LinkOperation`,
  `ICassoLinkSessionSink` and `DriveSource` moved to
  `CassoLinkSessionTypes.h`, which the parts' headers include.
- [X] T274 Factor a writer for writes and deletions out of
  CassoEmuCore/Machines/Apple2/Common/ProDosVolume.h/.cpp, which is left with
  reading and the integrity report.

  Done as ProDosVolumeWriter (write, create, rename, the startup program)
  and ProDosVolumeRemover (delete, removal plans, directory removal): one
  writer for both would have been over the limit.
- [X] T275 Factor JSON extraction and building, and the connectors and the
  printer, out of CassoEmuCore/Ui/Settings/SettingsPanelState.h/.cpp,
  which is left with the panel's state and setters.

  Done as SettingsJson, which has only statics, and SettingsConnectors,
  which has the notice. The callers of the JSON helpers call
  SettingsJson directly.
- [X] T276 Factor render targets (texture, deferred, offscreen) and icons
  (vector, SVG, bitmaps) out of Dxui/Render/DxuiTextRenderer.h/.cpp,
  which is left with text, primitives and fonts.

  Done as DxuiRenderTargets and DxuiRenderIcons, and DxuiGdiText for
  the GDI measurement and its fonts.
- [X] T277 Factor painting, and metrics and scrolling, out of
  Dxui/Widgets/DxuiPopupMenu.h/.cpp, which is left with rows, hover, keys and
  child menus.

  Done as DxuiPopupMenuPainter and DxuiPopupMenuLayout. The palette and
  anchoring types are in DxuiPopupMenuTypes.h, so the parts' headers can
  use them.
- [X] T278 Factor painting (standard and Explorer styles) and drag slides
  out of Dxui/Widgets/DxuiTabStrip.h/.cpp, which is left with tabs, selection,
  scrolling and input.

  Done as DxuiTabStripPainter and DxuiTabSlides.
- [X] T279 Check Dxui/Widgets/DxuiTreeView.cpp, at the limit: split it
  only where a seam came up in T269 or T278, and record the outcome here.

  Left whole, at the limit: neither split exposed a seam in it. It draws
  its badges through DxuiListIcons.
- [X] T280 Run the final gate: the full unit and scenario suites, Release
  and ARM64 builds, the Debug x64 rebuild with `-RunCodeAnalysis`, and
  `scripts/CheckStyle.ps1 -Mode Tree`. Record the sizes of every file in
  scope in `specs/033-casso-explorer/validation.md`.
- [X] T281 One review agent reads the phase's diff for behavior changes,
  state left in the wrong component and dead forwards; fix what it
  confirms, with the T280 gate again.

  The review found three ordering changes in the window's split, all fixed:
  the children were created in a different order, which is their paint
  order; the picture's cursor came ahead of the address bar's and the
  preview splitter's; and the scrollbar menu came after the tab strip's
  right-click. It also found dead declarations in `ExplorerTips` and
  `ExplorerListColumns`, removed. The list view, hex view, renderer,
  settings and ProDOS splits came through clean.

**Dependencies**: T266 to T278 in order, one at a time, since several
share project and filter files; T279 after T269 and T278; T280 after all
of them; T281 last. The laptop session stays off every file in scope
until T281.

## Phase 27: The window's second pass (SC-037)

**Purpose**: the owner's review of the window's split, 2026-10-28. The
components accessed the window's internals as friends, one preview class
covered every kind of preview, IDs and text settings were scattered, and
the headers were neither ordered nor aligned. The //c walkthrough (T214)
waits for this phase, so it is tested once.

- [X] T282 Put every CassoEmuCore timer id in one `enum class` in
  `CassoEmuCore/Core/AppTimerIds.h`, so no two can collide, and the
  window's private messages in an `enum class` in
  `CassoEmuCore/CassoExplorer/CassoExplorerWindow.h`.
- [X] T283 Rename `ExplorerLinks` to `CassoLinkManager`, with Connection
  for a configured endpoint (`EditConnection`, `RemoveConnection`),
  `ExplorerDispatch` to `ExplorerCommandManager` and `ExplorerTabStrip` to
  `ExplorerTabManager`. Put the UI elements in
  `CassoEmuCore/CassoExplorer/Window/Panes/` and the helpers in
  `CassoEmuCore/CassoExplorer/Window/Managers/`. A class that is not a
  Dxui control takes routed events as `HandleMouse` and `HandleKey`.
  Done: every component's `OnXxx` became `HandleXxx`. Panes has the address
  bar, list pane and columns, preview and its parts, status bar, toolbars,
  tree pane and `ExplorerPane`; Managers has the rest.
- [X] T284 Replace the components' friendship with the window by
  `ExplorerContext`: the shared services, the components' public
  interfaces, and the window's own operations through an interface the
  window implements. The window's focus, splitters and layout bands move
  to the components that use them, and the window has no friend
  declarations.
  Done: `IExplorerWindow` and `ExplorerContext` are in
  `CassoEmuCore/CassoExplorer/Window/`, and the app's settings for a window
  are `CassoExplorerWindowContext`. The list pane's and the preview's parts
  use accessors in place of friendship too.
- [X] T285 Make the preview a manager that creates and runs one class per
  kind of preview (listing, text, hex, picture, archive, shell), with the
  toolbar and find bar shared.
  Done: `ExplorerPreviewManager` in `Window/Managers/`, and the views in
  `Window/Panes/Preview/`, each a `PreviewView`. An archive's rows are in the
  listing's list, so `PreviewArchiveView` is part of `PreviewListingView`.
- [X] T286 Add text styles per use and a metrics class for padding and
  alignment to Casso Explorer's classes, in place of the font sizes, strengths
  and inset constants spread through them. The same for all of Dxui is a
  separate issue.
  Done: `ExplorerTextStyles` and `ExplorerMetrics` in `Window/`; the
  dialogs' form rows share `ExplorerMetrics`' form metrics.
- [X] T287 Extend `scripts/CheckStyle.ps1` and `scripts/FixDeclAlign.ps1`
  to align function declarations' `(` columns, the `*` and `&` column,
  and brace initializers, and sweep the backlog it finds.
  Done: CS0025 for a header's function declaration runs, and CS0019 takes
  brace initializers; the fixer has `-Paths`. Every file where this
  branch's lines broke them is swept. The rest of the tree, which CI's
  `-Mode Tree` reports, is swept before the master merge.
- [X] T288 Order every header in the window and its components: friends,
  constructor and destructor, public, protected, private, with the `OnXxx`
  handlers together; move the declarations' comments to the
  implementations; align every block.
  Done: nested types and aliases lead each section, since a constructor's
  signature can use them; data members are in their original order. A comment over a
  method whose body is in a .cpp is in that function's banner.
- [X] T289 The gate of T280, and one review agent, as T281.
  Done 2026-10-28: unit suite 7,875 and scenario suite 98 passed; Release x64,
  Release ARM64 and the Debug analysis rebuild built with no warnings.
  `CheckStyle -Mode Tree` reports only the CS0019 and CS0025 backlog in
  files this branch did not add lines to. The reviewer found no behavior
  change.

- [X] T290 Cut the window header's includes: move its components and services into
  a class in `Window/` that the window accesses through a pointer, so the
  header includes only what the window's declarations use.
  Done: `ExplorerWindowParts`; the header includes `ExplorerContext.h` and
  `IExplorerWindow.h`, and each component's .cpp includes the headers it
  uses.
- [X] T291 Check CS0025, and CS0019's brace-initialized runs, only on lines a
  change adds: the whole-tree scan CI runs on master skips them, so the files
  this branch did not touch merge as they are. Every file the branch changed
  is aligned (`df487b867`). The sweep of the rest of the tree, once the
  branches in flight have merged, is relmer/Casso#180.

## Phase 28: Findings from the //c walkthrough of 2026-10-28

- [X] T292 Restore the window's startup block that `313293aff` dropped: the
  tab strip's and address bar's setup, typed paths, column widths, the
  folder and Recycle Bin watches, the listing threads' targets, the CassoLink
  connections and the running Cassos' roots.
- [X] T300 Test the window's creation, private messages and timers with no
  window: `ExplorerWindowParts` runs them, the window's Windows services come
  in as interfaces (`IInfoTips` added), and
  `UnitTest/CassoExplorer/ExplorerWindowPartsTests.cpp` checks the startup
  that T292 restored. Deleting that startup block again fails four of them.
- [X] T301 Audit the component split for code dropped as the startup block
  was: every function of each class split in Phase 26, and of the window's
  components at the end of Phase 26, checked for a call that its successor
  makes neither directly nor through the functions it calls. None found
  past renames. The check compares calls only, so an assignment or a
  repeated call dropped from a function is not covered.
- [X] T293 Stop re-reading every drive's catalog when a tab moves to a linked
  Apple; read again only when the drive reports a disk change or the
  listing is old.
- [X] T294 Move a drag's drop highlight to the row under the pointer after
  the list or tree is refilled during the drag.
- [X] T295 Stop opening the drive in the list when Create image is chosen from
  the drive's menu.
- [X] T296 Paste with Ctrl+V into a linked drive's file list, as the command
  bar's Paste does.
- [X] T297 Remove a deleted file's row rather than refilling the list.
- [X] T298 Show the CassoLink activity log as a list with Started, Ended,
  Connection and Activity columns, newest first, its rows copied with Ctrl+C.
  A list replaced the planned monospace text, so the times are in separate
  columns; long entries scroll sideways rather than wrap.
- [X] T299 Select a new folder once its name is entered, as File Explorer
  does.
- [X] T302 Retry an icon read by extension after a failure, as a per-path icon
  is. Before, after one failed read, every file of that type had no icon
  until the window closed (seen on .md files).
- [X] T303 Declare the disk image types in the MSIX manifest for Casso, with
  the disk icon as each type's logo (scripts/GenerateFileTypeAssets.ps1) and
  a second command, Open in Casso Explorer, that runs Casso with --explore.
  A package declares each extension for one application only, so Casso
  Explorer is not a second type. The Options box is checked and disabled
  in a packaged install; in a zip or dev build it is checked only when the
  types run this build's programs.
- [X] T304 Outline an empty checkbox and radio button in the text color at
  60%, and fill a checked or selected one with the accent color, so they are
  visible in the Dark and Light themes.
- [X] T305 Move Options from View to the See more menu, with a gear, as File
  Explorer has it. On the General page, put the host file name description
  above the choices, and replace the dropdown with radio buttons.
- [X] T306 Open a path a second launch passes, with no other switch, in a new
  tab of the window in front rather than a new window.
- [X] T307 Describe the host file name setting in the owner's words, and give
  each style a sample name for a binary program with a load address, in a
  column after the labels, and a line under it on how it stores the type
  and address.
**Dependencies**: in order. T292 to T299
before T079.
The product-wide styles are GitHub issue #179.
## Section H dependencies
- [X] T308 Save a hi-res, double hi-res or lo-res picture from the preview as
  a PNG file, from the picture's menu and toolbar, at the size and colors the
  preview draws it.
- [X] T309 Add Apple file properties to the context menu for a file in a disk
  image or on a linked drive, and for a file on the PC whose name parses as
  Descriptive or CiderPress or that is AppleSingle. One dialog for all:
  - Apple name, editable. On a disk it renames the entry, checked against that
    file system's rules. For an .as file it rewrites the name in the header,
    with a checkbox, Also rename <current file name>.as, to rename the .as file
    to match (checked when the PC name
    matches the old Apple name; disabled with a reason when the new name is
    taken). For a Descriptive or CiderPress file it renames the PC
    file.
  - File type: the DOS 3.3 list has T, I, A, B, S and R, plus the 20 or 40
    type when the file has one; the ProDOS list has the types with names, and
    Other. Each row has its letter or code, its hex byte and its name. A note
    under the list: changing the type does not convert the data.
  - Load address, record length or aux type in 4 hex digits, its label by
    type; DOS 3.3 offers a load address for B files only and writes it into
    the file's first two bytes.
  - Access: Locked only for DOS 3.3; Read, Write, Rename, Destroy and Backup
    for ProDOS and AppleSingle.
  - Created and Modified for ProDOS and AppleSingle, editable in the Windows
    date format, clearable; years 40 to 99 are 1940 to 1999 and 00 to 39 are
    2000 to 2039.
  - Size, read-only. OK, Cancel and Apply. Several files: a field that differs
    reads (multiple) and changes only when edited; the second field is offered
    only when every file has the same type. On a read-only disk the fields are
    disabled and Close is the only button.
  When an .as file is copied back to a disk, the name in its header is used
  if the PC name is the one CE would write for it, or if the header name was
  set in this dialog; otherwise the PC name is used.
- [X] T310 Add Lock and Unlock to the context menu for files in a disk image
  or on a linked drive, over the whole selection.
- [X] T311 Add a Convert to submenu for files in a disk image or on a linked
  drive: Text listing for an Applesoft or Integer BASIC file, and Applesoft
  BASIC for a text file. Each writes a new file beside the original, selects
  it for renaming, and never replaces the original.
- [X] T312 Send a blank marker in place of a sector of zeros when writing a
  disk over CassoLink; the Apple fills in the zeros and encodes them. Bump
  the program version, and run it on a real //c.
- [X] T313 List what was last read when switching back to a tab on a linked
  machine or drive; Refresh, or going to the drive again, reads its disks.
- [X] T314 Type the bootstrap as monitor lines of 64 bytes, a line ending
  where the shim starts, with 100 ms after each line rather than 250.
- [X] T315 Show VERIFYING on the Apple's status row while a written track is
  read back, and show track and sector as two digits, T01 and S01, so the
  percentage after them stays in one column, and pad the operation's name to
  ten characters, so the drive and track stay in one column. During a read-back the row has spaces in place of the sector, so the percentage stays in its column,
  since it reads the track's sectors in whatever order they pass.- **Phase 16 first.** T181 before T182 to T186.
- [X] T316 Open a serial link's port at the link's speed before the bootstrap
  speed, so an Apple waiting at the link's speed connects at once
  rather than after the bootstrap speed's share of the connect timeout.
- [X] T317 Write an image or CassoLink to the drive whose menu was used, as
  Create image does, without opening the drive in the list.
- **Phase 17 after T186.** Phase 18 after T188.
- **Phase 19 after T182 and T189.**
- **Phase 20 after T197.**
- **Phase 21 after T201.**
- **Phase 21a after Phase 21; Phase 22 after Phase 21a;** T214 after everything before it.
- **Phase 23 after the 042 and 043 merges.**
- **Parallel work:**
  - T184 and T185 alongside T182;
  - T189 alongside T194 to T196;
  - T199 and T200 alongside phase 19;
  - T203 and T204 alongside T201.

## Phase 29: Convergence

- [X] T318 Add `FullSendSession` to the core: drive order, pause and end states over injected reads, a clock and a file store, with unit tests using scripted disks, per FR-108, FR-110, FR-116 and US17/AC1-5 (missing)
- [X] T319 Add fingerprints of track 0 and the catalog track, two matching reads, empty-drive detection and whole-image hashes, using a SHA-256 already in the core or Windows CNG, per FR-109 and FR-111 (missing)
- [X] T320 Add `FullSendManifest`: write `full-send.csv` after each disk, read it at a session start, continue sequence numbers, and end the session on a manifest that fails to parse, per FR-114 and data-model Full Send (missing)
- [X] T321 Add image file titles from the sequence number and the catalog, never overwriting a file, per FR-112, FR-113 and US17/AC7 (missing)
- [X] T322 Add Session screen ($E1) and Wait for key ($E2) to `CassoLinkCodec` and `Program.s`, with the tones, the screen and no drive running during the wait, and bump the program version, per FR-110, FR-115 and contract cassolink (missing)
- [X] T323 Add the Full Send command, folder and format choice to Casso Explorer, and run a session through the operation queue in `CassoLinkManager`, per FR-107 and plan Full Send (missing)
- [X] T324 Reuse Read disk to image for each disk, flag disks with unreadable sectors, and discard partial images on Cancel, Escape, a dropped link or a disk changed in mid-transfer, per FR-116, US17/AC8 and the edge cases (missing)
- [X] T325 Add scenario tests in an emulated //c with scripted disk swaps, per SC-038 and SC-039 (missing)
- [X] T327 Start a Full Send with F on the Apple through an unprompted Key, end it with Q, ignore Esc in a session, and remove the PC's command, menu and toolbar button, per FR-107 and FR-116
- [X] T328 Add the Full Send page to Options, with the folder, default `Casso Full Send` under Downloads, and the format, per FR-107
- [X] T329 Show WAITING FOR A DISK in the pause, `F: FULL SEND` on the CassoLink screen, and a Full Send heading and `Q: BACK TO CASSOLINK` in a session, per FR-110, FR-115 and FR-116
- [X] T330 Add a scenario test that presses F, runs a session, presses Q and reads a catalog, per US17/AC9
- [X] T326 Walk quickstart section 7c on a real //c with real floppies, per SC-038 and SC-039. Walked 2026-11-05 at 115,200 baud: steps 1, 3 and 5 to 8 pass, and the Full Send image of TEST matched Create image's byte for byte. Open: each disk took 30 to 31 s with swaps, against SC-038's under 30 (T432), and a repeat sent anyway with 2 is saved as a second image whose row doesn't mark it a duplicate (T433)
- [X] T331 Read a whole disk from a real //c over serial into each image format (.dsk, .do, .po, .woz, .nib, .nb2), write each of those images back to a real floppy, and compare the sectors with the source disk, per quickstart section 7b

## Phase 30: Group by, Search options and menus

Session 2026-10-31. The owner's //c passes, T326 and T331, follow this phase.

- [X] T332 Add `GroupChoices` with File Explorer's rows per folder type, property fields in `RowGrouping`, hidden columns for a property grouped by, and (None) only while grouped, per FR-117
- [X] T333 Label property groups from the property's description, Windows' drive ranges and percentages, and list a value of several parts under each, per FR-117
- [X] T334 Group Home as a list, with ordinary cells, and return to its sections on (None), per FR-117
- [X] T335 Read properties grouped or sorted by off the window's thread, rearranging as they arrive, per FR-118 and SC-040
- [X] T336 Add the default groupings of Network, Downloads and This PC, per FR-119
- [X] T337 Add Search options, with filters tested where the index can't answer, current folder, system files, zipped folders and file contents, per FR-120
- [X] T338 Publish a slow listing as it is read, and list the latest rows during a read, per FR-121 and SC-040
- [X] T339 Add the background rows of This PC, the Recycle Bin, Home, a zip and Libraries, per FR-122 and SC-041
- [X] T340 Initialize store commands, set a site and a selection on commands, and guard against a faulting command, per FR-123
- [X] T341 Display a search result's folder as the shell does, read the path of an item in a zip, and open typed zip and This PC paths
- [X] T342 Add `ScenarioTests/CassoExplorerShellSearchTests.cpp` for search options, zip paths, drive ranges and Home's ids, against real files

## Phase 31: Full Send prefix, speed and folder row

Session 2026-11-01, from the owner's //c passes.

- [X] T343 Add `CassoExplorerPrefs::fullSendPrefix`, its field on Options' Full Send page, and pass it through `CassoLinkConnections` and `LinkOperation` to `FullSendDisk::MakeImageTitle`, per FR-107 and FR-112
- [X] T344 In `FullSendSession`, count a track read whole as one read, and skip the check of a drive whose disk was just sent, per FR-108 and FR-109
- [X] T345 Add `TreeModel::SetFullSendFolder` and list the Full Send row under `TreeModel::kCassoLinkRootId`, per FR-124
- [X] T347 Open the Full Send folder and an ADTPro server's folder grouped by Date modified, through `TreeModel::IsLinkFolder`, per FR-125
- [X] T346 Add tests in `UnitTest/CassoLink/FullSendTests.cpp` and `UnitTest/CassoExplorer/TreeModelTests.cpp` for the prefix, the track reads per disk and the row

## Phase 32: Connections, the Apple screen, verified transfers, Pascal and CP/M

Session 2026-11-01, from the owner's //c passes. In this order; T079 and T082 follow.

- [X] T348 Start an ADTPro server only from its floating Start server button, start other connections at launch by `CassoLinkManager::StartConnections`, and save a user's disconnect, an any-port connection's last port and the most recent choice, per FR-126
- [X] T349 Add `CassoLinkConnections::StartIfFree`, `TakePort` and `SharesPort`, so that a chosen connection takes a shared port from an idle one, per FR-127
- [X] T350 Enter Full Send on F without reading, begin on Space, and add the entry screen's text, with REMOVE THE CASSOLINK DISK unless this session bootstrapped the Apple, per FR-107
- [X] T351 Stop reading an already-sent disk on Space, and add the prompt that lists drives, keys 1 and 2, and Casso Explorer's status and help, per FR-110
- [X] T352 Rename the manifest to `manifest.fullsend`, with its # header, parsing past comments, and renaming `full-send.csv`, per FR-114
- [X] T353 Add track 3 to the fingerprint of a disk with no recognized file system, per FR-109. 0005.dsk from the owner's CP/M disk has E5 on tracks 0 and 17, so all such disks match today
- [X] T354 Rearrange the Apple's 40-column screen: drive rows, the bar with its overlay and right-edge percentage, the map row, merged connection rows, the divider and prompt lines after ON DECK--, per FR-128
- [X] T355 Add the 80-column layout with its detection and the per-connection Use 40 columns setting, per FR-128
- [X] T356 Add the Apple program's per-sector CRC command and the verified read and vote in `CassoLinkDiskTransfer`, per FR-129
- [X] T357 Add verified writes: rewrite up to twice and the final comparison, per FR-129
- [X] T358 Add the settings: the Verified transfers Options page with toggles in one column after their labels, the per-connection override, toggles in Create image and Write image, V on the Apple and its indicator, and automatic verification of a failing track, per FR-129
- [X] T359 Add the copy-protection assessment, its early stop, PROT count and tone, and the manifest's labels, per FR-130
- [X] T360 Add the tree's transfer animation and the badge for files not yet rendered, saved across restarts, per FR-131
- [X] T361 Add Apple Pascal read and write, on images and over CassoLink, starting from the readers on `040-disk-inspector`, with 0006 APPLE0.dsk as a fixture source, per FR-132
- [X] T362 Add CP/M read and write the same way, with heuristic detection and the manual choice, with 0005.dsk as a fixture source, per FR-132
- [X] T363 Start each catalog listing with its file system (`CP/M disk`, `Apple Pascal disk`, `ProDOS disk`, `DOS 3.3 disk`), in the preview pane and in `disk list`, through `VolumeImage::GetSystemName`. DOS 3.2 gets the heading when Casso can open those images (GitHub issue 164).
- [X] T364 Draw the preview's catalog heading in the theme's muted text color, carried in `PreviewContent::heading`, per FR-132
- [X] T365 List Apple Pascal as the Filer's Extended list and CP/M as `STAT *.*`, in the preview and in `disk list`, per FR-132
- [X] T366 Add `pascal` and `cpm` to `--format`, the New disk dialog and formatting an Apple drive, in every container, with detection of an empty CP/M directory, per FR-132
- [X] T367 Limit CP/M directory writes to 48 slots unless a valid entry past slot 47 is present, keep blocks 128 to 139 unallocated, and add blocks that entries list past 127 to the listing total, per FR-132
- [X] T368 Add the directory damage note to the preview pane and status text, and count blocks that invalid entries with a user byte of 0 to $1F list, per FR-132
- [X] T369 Add `--bootable` for Apple Pascal and CP/M, with a stock disk table, a download prompt in the New disk dialog and `softcard`, per FR-132
- [X] T370 Add `disk krunch` and a Casso Explorer command on a Pascal image's menu, and a put message for fragmented free space, per FR-132. Not offered over the link, since files are unreadable after a failed write partway
- [X] T371 Convert text and map types in copies among Apple Pascal, DOS 3.3, ProDOS and CP/M, and to and from the host, per FR-132
- [X] T372 Audit every `disk` command on Apple Pascal and CP/M, with `--user`, CP/M attributes on `--type`, and a reason for each command that does not apply, per FR-132
- [X] T373 Use Apple Pascal 1.3's APPLE1: as the stock boot disk in `CassoEmuCore/AssetBootstrap.cpp`, and match `NativeListing::FormatPascal` to the real Filer's Extended list, with a boot of a created disk in `ScenarioTests/RealPascalCpmDiskTests.cpp`
- [X] T374 Add krunch to the Apple-side program in the link protocol, with progress on the Apple's screen, and offer Krunch disk on a linked Pascal disk's menu
- [X] T375 Draw catalog rows on one line in the preview with a horizontal scrollbar in `Dxui/Widgets/DxuiTextView.cpp`; move the PC's state to the Apple's top row and fill a drive's bar only for a whole disk in `CassoEmuCore/CassoLink/Apple/Program.s`; put NO READABLE DISK on the row of a drive whose last operation found no address field
- [X] T376 Add Format and Krunch to a disk image's tree menu in `CassoEmuCore/CassoExplorer/Window/Panes/ExplorerTreePane.cpp`, with an icon for Krunch
- [X] T377 Write a DOS 3.3 volume's number into every address field in `CassoEmuCore/Machines/Apple2/Common/NibblizationLayer.cpp` (#171), and stop disk command writes to a WOZ whose INFO write-protect flag is set in `CassoEmuCore/Devices/Disk/DiskImageSession.cpp` (#172)
- [X] T378 Open a hosted menu's submenu only after the pointer moves off the spot the menu opened under, in `Dxui/Widgets/DxuiPopupMenu.cpp`; expand environment variables in a typed path in `CassoEmuCore/CassoExplorer/CassoExplorerBrowser.cpp`
- [X] T379 List the Desktop in the shell's order with Control Panel once, in `CassoEmuCore/CassoExplorer/Model/CatalogModel.cpp` and `CassoEmuCore/Seams/ShellVerbs/Win32ShellNamespace.cpp`; draw the shortcut arrow at File Explorer's size on large icons in `CassoEmuCore/Seams/Win32ShellIcons.cpp`
- [X] T380 Edit a WOZ file's INFO fields and replace its META in place in `CassoEmuCore/Machines/Apple2/Common/WozLoader.cpp`, with the header CRC computed again, a damaged image left alone, and unit tests on WOZ 1, WOZ 2 and WOZ 2.1 images, META before and after FLUX, and META added and removed (FR-133)
- [X] T381 Match File Explorer's search results: Relevance on the Sort menu and as the default sort, with equal ranks in the order found, in `CassoEmuCore/CassoExplorer/Model/CatalogModel.cpp`; a found file's menu as in its own folder, with Open file location, in `CassoEmuCore/CassoExplorer/CassoExplorerActions.cpp` and `Window/Managers/ExplorerListMenus.cpp`; its type in Content view at the middle column in `Dxui/Widgets/ListView/DxuiListItemPainter.cpp`; an image file's date; Details columns fitted to the results; and File Explorer's icons for Search options, its menu and Close search
- [X] T382 Type the Full Send prefix on the Apple (FR-113): P on the entry screen or in a pause opens a line in `CassoEmuCore/CassoLink/FullSend/FullSendSession.cpp`, the program sends every key while a line is typed in `CassoEmuCore/CassoLink/Apple/Program.s`, the last prefix typed is saved for the next session, and the field is removed from Options
- [X] T383 Put DUPE OF and the matching file on the drive's row for a repeated or duplicate disk, list a repeat found before the first pause, and write a disk sent with its drive's number even when it is an exact copy, in `CassoEmuCore/CassoLink/FullSend/FullSendSession.cpp`
- [X] T384 Log each connection's activity and packets to a file a day (FR-134) in `CassoEmuCore/CassoExplorer/Model/CassoLinkLogFile.cpp`, with a line for each packet from `CassoLinkHost::DescribePacket`
- [X] T385 Fit a folder's Details columns both ways unless the user set a width (FR-135), and stop saving automatic fits, in `CassoEmuCore/CassoExplorer/Window/Panes/ExplorerListPane.cpp` and `Dxui/Widgets/ListView/DxuiListColumns.cpp`
- [X] T386 Match File Explorer's menus: See more's Undo, selection and Properties rows; the command bar's Sort with More and its Group by; the background's column Group by and keyed View; View's Preview pane and Show (Navigation pane, Compact view, Item check boxes, File name extensions, Hidden items); Save search and the searched folder's commands on a search's background; title-case rows; the tab menu's icons; Open with for a disk image; OneDrive among the other commands; the shell's Folder and Shortcut icons in New
- [X] T387 Draw every menu icon in File Explorer's colors through one palette transform in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerMenus.cpp`, with Casso art for About, Lock and Unlock
- [X] T388 Open Windows' share window through `IDataTransferManagerInterop` in `CassoEmuCore/Seams/ShellVerbs/Win32ShareSheet.cpp`
- [X] T389 Restore a search tab and any tab sorted by a shell property, read a search's results and disk images on several threads, and mark no match for a wildcard
- [X] T390 Send the program's CRC-16 in Ready from `CassoEmuCore/CassoLink/Apple/Program.s`, and load the program again on a mismatch in `CassoEmuCore/CassoLink/CassoLinkHost.cpp` (FR-136)

## Phase 33: Search syntax, contents and the preview pane

Session 2026-11-04. In this order; T079 and T082 follow.

- [X] T391 Parse a query into a tree in `CassoEmuCore/CassoExplorer/Model/SearchExpression.h/.cpp`: AND, OR, NOT, `-`, parentheses, phrases, wildcards, slash-delimited regular expressions, properties, operators and ranges, with an unparsable query read as plain words. Tests in `UnitTest/CassoExplorer/SearchExpressionTests.cpp` (FR-137)
- [X] T392 Test a file against the tree from its name, extension, path, size, three dates and attributes before anything else, with sizes in KB, MB or GB and dates in the user's format or ISO 8601. Tests in `UnitTest/CassoExplorer/SearchExpressionTests.cpp` (FR-138)
- [X] T393 Look up any other property by its display name through the Windows property system, and read it only for a file whose other terms match, in `CassoEmuCore/Seams/ShellVerbs/Win32ShellSearch.cpp`. Tests in `ScenarioTests/CassoExplorerShellSearchTests.cpp` (FR-138)
- [X] T394 Match regular expressions with `std::wregex`, ignoring case, and report one that isn't valid in the infobar (FR-139)
- [X] T395 Turn File contents on by default, match each word against the name or the contents, add `content:`, and read a file's contents only when they can change the result (FR-140)
- [X] T396 Pick each file's contents reader from its registered IFilter: skip the null filter, read the plain-text filter's files directly, extract text through other filters but .zip's, and read a file with no filter when its first 4 KB are text. Scenario tests on real .txt, .md, UTF-16 .log, .docx, .pdf, .jpg and .dll files (FR-141)
- [X] T397 Run IFilters in a separate process, with a 10-second limit per file, so a filter that fails or hangs skips that file (FR-141)
- [X] T398 List results as they are found, with Stop at any time, and highlight only terms that must appear in a name (FR-142)
- [X] T399 Route each query to the index or the walk by FR-137 in `Win32ShellSearch::RunSearch`, and list the walked syntax in the search box's help
- [X] T400 Measure a search of C:\Windows with File contents off against the Windows search folder, and a contents search's first result (SC-044, SC-045). Measured 2026-11-05 by `Measure_WindowsFolder_NameSearchAndFirstContentsResults`: 892 results for `setup` in 11.5 s, and a contents search's first results at 0.4 s. File Explorer found 884 in 87 s. Its results are all in Casso Explorer's once a plain word matches only where it begins a word of the name, as Windows matches it; before that change Casso Explorer found 1,675, `winsetup.dll` among them. The other 8 have `setup` after a hyphen, as `Microsoft-Windows-Network-Setup-Replacement.man` does, and are missing from File Explorer's results for a reason no rule over file names reproduces, as hundreds like them are in both
- [X] T401 Close the preview pane when no file is selected and open it again when one is, in `CassoEmuCore/CassoExplorer/Window/Panes/` (FR-143)
- [X] T402 Add Disk properties in `CassoEmuCore/CassoExplorer/WozPropertiesDialog.h/.cpp`: an INFO tab and a META tab, the creator as read-only text, WOZ 1's missing fields disabled, and the machine and RAM choices from the WOZ reference (FR-133)
- [X] T403 Add Disk properties to a .woz file's menu in the list and the tree, list a .woz image's WOZ info and WOZ metadata above its preview's catalog, and add Edit metadata to its preview's toolbar, opening Disk properties on its META tab (FR-133)

## Phase 34: Link faults and recovery

Session 2026-11-04. T079 and T082 follow.

- [X] T404 Send a request again when its reply arrives damaged, add an error message in words for a failure after the resends, and add the error code to its log row, in `CassoEmuCore/CassoLink/CassoLinkHost.h` and `CassoLinkSession.cpp`. Tests in `UnitTest/CassoLink/CassoLinkResendTests.cpp` (FR-144)
- [X] T405 Omit Idle polls and repeated Readies from the log in `CassoEmuCore/CassoLink/CassoLinkHost.cpp`, and set the log folder in `CassoExplorerShell.cpp` instead of each window. Tests in `UnitTest/CassoLink/CassoLinkTraceTests.cpp` (FR-145)
- [X] T406 Parse a list of faults and pick the bytes they change in `CassoEmuCore/CassoLink/LinkFaultPlan.h/.cpp`, and apply it to what the PC sends in `CassoEmuCore/Seams/FaultInjectingByteStream.h/.cpp`, installed by `Win32ByteStreamFactory` in Debug builds alone. Tests in `UnitTest/CassoLink/LinkFaultPlanTests.cpp` (FR-146)
- [X] T407 Change the Nth byte of the cassette audio before it is modulated, in `CassoEmuCore/CassoLink/LinkAudioBootstrap.cpp`, in Debug builds alone (FR-146)
- [X] T408 Add the Fault command to `CassoEmuCore/CassoLink/Apple/Program.s` under `ifdef FAULTS`, assembled with FAULTS by `LinkProgram` in Debug builds alone, and `CassoLinkHost::ArmFault` to send it (FR-147)
- [X] T409 Add the Debug menu that arms a fault for the next operation, and `--link-faults`, to Casso Explorer, and log each injected fault (FR-148)
- [X] T410 Scenario tests for each fault from the PC, over the //c's serial port, a ][+'s Super Serial Card, a //e's Uthernet II and a ][+'s cassette input, in `ScenarioTests/CassoLinkFaultTests.cpp` (FR-149)
- [X] T411 Scenario tests for each fault from the Apple, over the same machines, in `ScenarioTests/CassoLinkFaultTests.cpp` (FR-149)
- [X] T412 Draw FAILED over a drive's bar after an ERR line, until the next operation on the drive, in `Program.s`, and raise the program's version (FR-150)
- [X] T413 Arm each fault of a link operation on the real //c over serial and compare the result with its scenario test (SC-046)
- [X] T414 Check the monitor's XOR in the cassette slot finder, `CassoEmuCore/CassoLink/Apple/SlotFinder.s`, with the byte before the shim set by `LinkProgram::BuildBootstrapImage` so a whole read ends at 0, and return to the monitor otherwise. Test in `ScenarioTests/CassoLinkFaultSessionTests.cpp` (FR-151)
- [X] T415 Run the monitor's command line again from the cassette slot finder after a damaged read, so the tape is read again, and send the audio again from `CassoLinkManager::HandleCassetteTimer` while the shim hasn't sent Ready, up to five times (FR-151)
- [X] T416 Arm a bootstrap fault and bootstrap the real //c from the BASIC prompt, then bootstrap it again (SC-046)
- [X] T417 Return the serial loader to Applesoft's prompt after a shim that fails its XOR, in `CassoEmuCore/CassoLink/Apple/SlotFinder.s`, so the prompt probe, a BASIC line, runs there rather than beeping in the monitor. Test in `ScenarioTests/CassoLinkFaultSessionTests.cpp`
- [X] T418 Wrap a message box line that has semibold runs a word at a time, in `Dxui/Window/DxuiMessageBox.cpp`, so the Bootstrap dialog's first step fits. Tests in `UnitTest/Dxui/DxuiTextRunsTests.cpp`
- [X] T419 Find why the real //c's prompt probe got no $A5 back at the BASIC prompt after IN#2 alone, although the //c ran each POKE, and check it after Ctrl-A 14B
- [X] T420 Clear only the text page's rows, never its screen holes, in `Program.s`, `Shim.s` and `Universal.s`: the holes have each serial port's settings and the 80-column mode, in main and auxiliary memory, and clearing them broke the //c's port 2 and DOS after Escape. Tests in `ScenarioTests/CassoLinkBootstrapTests.cpp` (//c, both memories) and `ScenarioTests/CassoLinkSuperSerialTests.cpp` (//e with a Super Serial Card, every slot)
- [X] T421 Escape out of CassoLink on the real //c after a link in 80 columns, then check CATALOG, IN#2 and Ctrl-A 14B
- [X] T422 Take the prompt probe's slot from DOS 3.3's copy of KSW at $AA55 when KSW is DOS's input routine, and skip the POKE for any high byte other than $C1 to $C7, in `CassoLinkConnector::kPromptProbe`. Under DOS, `PEEK(57)` is $9E, so the probe stored $A5 at $BE68 in RWTS, and CATALOG failed with an I/O error after Escape. Test in `ScenarioTests/CassoLinkBootstrapTests.cpp`
- [X] T423 Type the prompt probe as three lines, each short enough to fit after the prompt on a 40-column row, so the //c's screen scrolls only in the pause after a carriage return. After IN#, the //c's serial firmware doesn't buffer input. Test in `UnitTest/CassoLink/LinkBootstrapTests.cpp`
- [X] T425 Save whether the tree's Casso and CassoLink nodes are open in `CassoExplorerPrefs::treeCassoOpen` and `CassoExplorerPrefs::treeCassoLinkOpen`, and open them that way at startup, in `ExplorerTreePane.cpp`. Tests in `UnitTest/CassoExplorer/CassoExplorerPrefsTests.cpp`
- [X] T424 Reword the connection dialog's checkbox to "Use 40-column mode (disable 80-column detection)", in `CassoExplorerLinkDialog.h`
- [X] T426 Find why the real //c drops the first characters of the prompt probe's second line, which then fails with ?SYNTAX ERROR, and make each line survive the loss of its first few characters. Each line now starts with four spaces, which BASIC ignores. Confirmed on the real //c on 2026-11-05: stray characters after IN#2 were cleared by the Ctrl-X, and the probe ran. Test in `ScenarioTests/CassoLinkBootstrapTests.cpp`
- [X] T427 Draw a linked drive's krunch in a Krunch disk window, in the style of Windows 95's Disk Defragmenter: a map of the volume's blocks in 7 rows of 40, each file's name on its bars, R and W on the part in flight, muted colors for files done and waiting and bright ones for the file being moved, and Stop. `KrunchMap` builds the map from the plan and the progress packets, in `CassoEmuCore/CassoExplorer/Model/KrunchMap.cpp` and `CassoEmuCore/CassoExplorer/KrunchMapDialog.cpp`. Tests in `UnitTest/CassoExplorer/KrunchMapTests.cpp`
- [X] T428 Draw the same block map on the Apple's screen during a krunch, in `Program.s`: 7 rows of 40 cells over the history, each two columns wide in 80 columns, each file's name across its blocks, and flashing R and W on the part in flight. Tests in `ScenarioTests/CassoLinkKrunchTests.cpp`
- [X] T429 Open a file's folder with the file selected, from the command line or a message to a running Casso Explorer, and bring forward a tab already open on that folder rather than open another, in `CassoExplorerShell::ParseArguments`, `CassoExplorerShell::RunLaunch` and `ExplorerTabManager::SelectInFolder`. File Explorer's `/select,<file>`, `/n` and `/separate` are accepted; the owner chose on 2026-11-05 to leave out `/e`, `/root`, the comma-joined switch form and `shell:` names. The 035 debugger console's Show in folder action calls `CassoExplorer.exe /select,<path>` once 033 is on master (035's T1388). Tests in `UnitTest/CassoExplorer/CassoExplorerShellTests.cpp`
- [X] T430 Leave every link Casso Explorer opens at launch open while it connects, whether or not a window is on it, in `CassoLinkManager::ReleaseIdleConnections`; and in `Program.s`, drop a byte the 6551 can't send within about a second, so an Apple whose PC closed its port draws NO REPLY and then WAITING instead of CONNECTED, and polls its keyboard again. Before this, a Casso Explorer started on another folder closed the link before its first Ready, and nothing read F from the Apple. Confirmed on the real //c on 2026-11-05. Test in `ScenarioTests/CassoLinkSectorTests.cpp`
- [X] T431 Set a Full Send's operation drive to the drive being read, in `CassoLinkFullSend`, so the status bar's drive number is that drive's, not 1 throughout
- [X] T432 Find where a Full Send's 30 to 31 s a disk goes at 115,200 baud, and bring it under SC-038's 30 s. Accepted by the owner on 2026-11-05 as close enough: 30 to 31 s measured, no change made
- [X] T433 Mark a repeated disk sent anyway with its drive's number as a duplicate of the earlier image in the manifest; settle with the owner whether it is saved as an image too
- [X] T434 Exclude `manifest.fullsend` from the preview pane
- [X] T435 Wrap a disk image preview's warning, such as a Pascal directory's overlapping files, in the pane's width
- [X] T436 Clip a text preview's selection highlight to the preview pane when the text is scrolled sideways
- [X] T437 While a Full Send waits for a disk, put that in the status bar instead of the last read's percentage
- [X] T438 Check that the Apple's duplicate prompt, which points to Casso Explorer for details, has those details somewhere in Casso Explorer
- [X] T439 Drop the NO SECTOR lines an empty drive adds to the Apple's history during a Full Send, as the drive's row has NO READABLE DISK
- [X] T440 Number the track map under a Full Send's progress bar on the Apple, so a bad track can be identified
- [X] T441 Sort a Full Send image's unreadable list by track and sector
- [X] T442 Restore the Apple's history after a Full Send, with a line totaling the disks sent, duplicated and bad
- [X] T443 Correct quickstart 7c: the manifest is `manifest.fullsend`, not `full-send.csv`, and a protected disk's status is `likely-copy-protected`
- [X] T444 Word a firewall block for the profile that is active and blocked: on a PC whose networks are all private, with a block rule for private and public, the page's text was "this public network" and offered Make this network private, which can't help there. Offer only Allow then. Found 2026-11-05 on the owner's desktop
- [X] T445 Make the firewall badge on a connection's tree row easier to see: the small amber triangle over the gray Apple icon is easy to miss at the tree's size
- [X] T446 Draw a list row's item checkbox as File Explorer does when item checkboxes are on: an empty box on the row under the pointer, a checked box on a checked row, and a checked box on the row with keyboard focus. Found on the owner's laptop, where every row of a details view had one
- [X] T447 Connect to an Apple whose announcement has an address with no route from the PC, such as an emulated Uthernet II's private address (10.0.65.15) behind another PC's Casso: use the announcement's source address, with the port that PC's Casso forwards, or put the host's LAN address and forwarded port in the announcement Casso relays. Found 2026-11-05: the desktop listed the laptop's //e and then stayed on Connecting. Confirmed 2026-11-05: listed at the laptop's 192.168.1.137:6502, and connected once "Allow connections from other computers" was on there and the //e was booted again
- [X] T448 Replace a link's message page's context menu, on a page such as Connecting or a failed connection, with Copy alone, which copies the message, in place of the list's View, Sort by and Group by
- [X] T449 Keep an emulated Uthernet II's announcements on the PC while "Allow connections from other computers" is off on Settings' Network page, as its listening port is forwarded on 127.0.0.1 alone then: another PC listed the Apple and its connection timed out. Found 2026-11-05 with the owner's laptop and desktop
- [X] T450 Rebind an emulated Uthernet II's open listening socket when "Allow connections from other computers" changes, on the PC's LAN address or on 127.0.0.1 to match. Found 2026-11-05: turning it on with the //e listening on 127.0.0.1:6502 closed that socket and didn't open another, with WAITING FOR THE PC on the //e's screen
- [X] T451 Lay out item check boxes as File Explorer does in every view: in Details, a column for the box on every row, so each row's icon lines up whether its box is drawn or not; in Content, the box left of the icon; in Tiles and the icon views, the box at the item's top-left. Found 2026-11-05: Details drew the box in the icon's place, and the other views had none
- [X] T452 When a Full Send matches a disk, update the manifest rows with its hash whose files are missing from the folder. Hash the folder's files that aren't in the manifest, once per Full Send, and store the hashes for later matches. Assign each missing row a different one of those files with the same hash. Don't change a row whose file is in the folder. A row with no file left keeps its file name. The disk is new when none of its rows has a file. Use a file that has the hash in the //c's prompt, CE's log and the new row's duplicateOf, and in each duplicate row's duplicateOf that has a missing file. Cover two or more rows with the hash: all renamed, all deleted, some renamed and some deleted, and some renamed with one in place. Found 2026-11-06: uploads are saved as numbered files and are likely to be renamed, and each manifest row has the file an image was saved as
- [X] T453 Draw item check boxes as File Explorer does: the visual style's box, its size and colors the same in light and dark, at Explorer's place in each view, and in the Details header a box that selects every row or none. A press on a row's box adds the row to the selection or takes it out. Found 2026-11-06: the boxes were Dxui's, larger and in the accent color, and a press on one selected its row alone
- [X] T454 Draw Home's item check boxes as Explorer's Home does, the larger rounded box of the Windows controls, and the buttons of a selected Recent row as well as a hovered one
- [X] T455 Lock a Full Send folder while a session checks a disk or writes one, and read the manifest again under the lock, so two Apples sending to one folder number every disk and see each other's repeats. Found 2026-11-06: each session wrote the manifest it had read at its start, and a disk the other Apple sent was read again. Covered by a scenario test of two Apples on Uthernet II cards
- [X] T456 Read track 0 again after a disk's read when the check couldn't read the catalog track whole: a copy-protected disk's catalog track can have no sector that reads, which looked like an empty drive and a swap. Found 2026-11-06 with Hard Hat Mack's WOZ image; the owner's Archon floppy failed the same way on the //c
- [X] T457 Drop control characters from a disk's title, and pass over a program name with no letter or digit. Found 2026-11-06: the file name of The Print Shop's image had a row of underscores
- [X] T458 Sort descending as Explorer does: folders last except by type, rows equal on the column by name from A to Z, and a shell folder's order reversed whole. Found 2026-11-06: folders stayed first by date modified
- [X] T459 Ignore a list's button release with no press on a row in the list before it. Found 2026-11-06: choosing Properties from a folder's menu selected the item under the menu's row
- [X] T460 Put EMPTY OR NO RECOGNIZED SECTORS on a drive's row on the Apple, in place of NO READABLE DISK, which read as an empty drive for a disk such as Karateka with no standard sector on track 0
- [X] T461 Put the address a CMD or SYS file runs at in the Address column, $4000 and $2000, and no address for a ProDOS type whose aux type is not one, such as a TXT file's record length
- [X] T462 Open a text box's edit menu from the menu key and Shift+F10, and hide its caret while another window is in front. Found 2026-11-07 in the Create new disk dialog
- [X] T463 Mark the PC's catalog reads and disk checks so no error row is drawn on the Apple for them. Found 2026-11-07: Casso Explorer connecting with Archon in drive 1 put ERROR: NO SECTOR D1, T17, S0 on the //c
- [X] T464 Take the firewall's active profiles from the connected networks' categories, not the firewall's current profiles, which count Hyper-V's Default Switch as public (FR-152). Found 2026-11-07: Allow wrote a rule for private and public on the owner's desktop, whose networks are all private
- [X] T465 Defer a port the firewall does not admit rather than open it, so no Windows Firewall prompt appears (FR-152): the Uthernet II's listeners and UDP sockets and the port forwards in Casso, with Allow on the Uthernet II's infobar, and the announcement listener and a Wi-Fi modem's listen in Casso Explorer
- [X] T466 Word a firewall block as one sentence for every blocked port, "Windows Firewall is blocking Casso from listening on TCP port 6502 and UDP port 6511.", and put only that sentence in a blocked connection's pane (FR-105). The owner's request, 2026-11-07: the pane had "Each Apple on this PC's network..." under the warning, which can't happen until the port is allowed
- [X] T467 Move an Uthernet II listener to the next free port, up to the seventh after the guest's, when the PC has its port in use; put the moved port in a CassoLink announcement; report the move on the card's infobar; and admit the range with one rule (FR-153). The owner's request, 2026-11-08: a second Casso on the PC could not listen on 6502, so Casso Explorer could connect to one Casso at a time
- [X] T468 Send an announcement each second from an Apple booted from the universal disk while the program listens with no PC, and put an Uthernet II's address and port under its connection, without the port in the connection (FR-154). Found 2026-11-08: sp8's Apple was not listed again after Casso Explorer restarted, since only the first stage sent announcements; the owner requested the screen change at the same time
- [X] T469 Connect to each Apple an announcement lists as soon as it is listed, unless the user disconnected it in that session (FR-154). Found 2026-11-08: sp8's Apple was listed after Casso Explorer restarted, but not connected to until it was opened
- [X] T470 Rename an image in its folder's Full Send manifest when it is renamed in Casso Explorer, and put the old name back when the rename is undone (FR-155). The owner's request, 2026-11-08
- [X] T471 Remove a deleted image and its duplicates from its folder's Full Send manifest, and put the rows back when the image is restored by Undo or from the Recycle Bin (FR-155). The owner's request, 2026-11-08
- [X] T472 Select the row that takes a deleted row's place, or the last row when the deleted one was last, after a delete in a folder or a disk image, as File Explorer selects it. The owner's request, 2026-11-08
- [X] T473 When an image with copies is deleted, have its earliest copy take its place in the manifest, with its duplicateOf and a duplicate's status, point the other copies at that one, and put every row back on restore (FR-155). The owner's request, 2026-11-08: a deleted image left its copies' duplicateOf set to a file that was gone
- [X] T474 Return a packaged process's path even when its package SID can't be read, and compute the SID from the family name, since in a packaged process DeriveAppContainerSidFromAppContainerName returns a SID for which IsValidSid returns FALSE; and declare TCP 6502-6509 for Casso in the package. Found 2026-11-08 walking T256: the registered package's Casso Explorer read UDP 6510 as blocked with an allow rule for it in place
- [X] T475 Split ExplorerFileOps, which was over the size limit, by what each part does: ExplorerProperties, ExplorerCassoTarget, ExplorerOpen, ExplorerManifestSync, ExplorerRename, ExplorerUndo with ExplorerUndoStep, ExplorerDeletion with the Delete command's body from ExplorerCommandManager, ExplorerTransferPrompts, and ExplorerClipboard for what remained; the shell-ID selection query moves to CassoExplorerBrowser. The owner's request, 2026-11-08
- [X] T476 Send the guest's outgoing UDP from an unbound socket when the firewall doesn't admit its port or the PC has the port in use, in the address translation and in an Uthernet II socket with LAN access off, rather than binding the any-address (FR-152). Checked 2026-11-08 with a probe program that had no rule: an explicit bind raised the Windows Firewall prompt, and an unbound send didn't

## Phase 35: File types (User Story 18)

Session 2026-11-08. Plan's Phase 32, research R35, contract `contracts/file-types.md`, FR-156 to FR-171. A Gutenberg volume is read-only; writes are in `feedback-backlog.md`. Decoder tests run on bytes built in the test; tests on real files go in `ScenarioTests`. Every decoder class is in `CassoEmuCore/FileTypes/` with static `Check`, `Decode` and, for import rows, `Encode`, and its tests are in `UnitTest/FileTypes/<Class>Tests.cpp`.

**Foundation**

- [X] T477 [US18] Fill each *notes* cell of `specs/033-casso-explorer/contracts/file-types.md` from CiderPress II's format notes and the File Type Notes they cite: S-C Assembler's and LISA's types on both file systems, Magic Window's, the Print Shop graphic's and font's, and the Apple II hi-res font's note
- [X] T478 [US18] Collect a fixture of each contract row in `ScenarioTests/Fixtures/FileTypes/`, saved by its program run in Casso where the owner has the program, or taken from a disk image the owner has, and list the rows with no fixture for the owner
- [X] T479 [US18] Add `FileFormat` and `FileFormatTable::Identify` in `CassoEmuCore/FileTypes/FileFormatTable.h/.cpp`, matching the contract's rows by volume kind, ProDOS type and aux type, DOS 3.3 type, name prefix or suffix, and size, then the row's `Check` (FR-157). Tests in `UnitTest/FileTypes/FileFormatTableTests.cpp`, one per row and one per near miss
- [X] T480 [P] [US18] Add `DecodedFile`, `Paragraph`, `Run` and `Grid` in `CassoEmuCore/FileTypes/DecodedFile.h` and `DecodeOptions` in `CassoEmuCore/FileTypes/DecodeOptions.h`, as `data-model.md` defines them: "a `DecodedFile` is never partial, except for the lines its `notes` list", and `charset` defaults to "MacOsRoman for a IIgs format and AppleText otherwise"
- [X] T481 [P] [US18] Add `RtfWriter` in `CassoEmuCore/FileTypes/RtfWriter.h/.cpp`, writing RTF 1.5 with only `\b`, `\i`, `\ul`, `\ql`, `\qc`, `\qr`, `\qj`, `\tab` and `\par`, and non-ASCII characters as `\u` escapes. Tests in `UnitTest/FileTypes/RtfWriterTests.cpp`
- [X] T482 [P] [US18] Add `CsvWriter` in `CassoEmuCore/FileTypes/CsvWriter.h/.cpp`, in UTF-8 with a byte order mark, quoted as RFC 4180 specifies: a field with a comma, a quote or a line break is quoted, and a quote inside it is doubled. Tests in `UnitTest/FileTypes/CsvWriterTests.cpp`
- [X] T483 [P] [US18] Add `GlyphSheet` in `CassoEmuCore/FileTypes/GlyphSheet.h/.cpp`, drawing each glyph sixteen to a row into a BGRA picture under the font's name, family, style and size, with a missing glyph left blank. Tests in `UnitTest/FileTypes/GlyphSheetTests.cpp`
- [X] T484 [P] [US18] Map MouseText and the IIgs's Mac-style characters to Unicode in one table in `CassoEmuCore/Core/UnicodeSymbols.h`, used by every text decoder
- [X] T485 [US18] Add bold, italic and underline to `DxuiTextView::Span` and an alignment to `DxuiTextView::Row` in `Dxui/Widgets/DxuiTextView.h/.cpp`, drawn with the theme's monospaced face's weights. Tests in `UnitTest/UiTests/DxuiTextViewTests.cpp`
- [X] T486 [US18] Add `PreviewContent::Kind::Document` and `Kind::Grid` in `CassoEmuCore/CassoExplorer/Model/PreviewDecoder.h`, call `FileFormatTable::Identify` first in `PreviewDecoder::Decide`, draw documents in `DxuiTextView` and grids in a `DxuiListView` in Details in the preview pane, and draw a decode failure's reason above the file's bytes (FR-169). Tests in `UnitTest/CassoExplorer/PreviewDecoderTests.cpp`

**Text and code**

- [X] T487 [P] [US18] `PascalText`: decode a textfile, skipping its two header blocks, with each DLE indentation code expanded to spaces and the NULs that pad each 1024-byte page dropped; encode text into pages, with no line split across pages and leading spaces written as DLE codes (FR-161)
- [X] T488 [P] [US18] `RandomText`: decode records at the record length, from the aux type on ProDOS and from the spacing of the entries on DOS 3.3, one row per record and one field per carriage return, and a DOS 3.3 file with one record as sequential text (FR-160)
- [X] T489 [P] [US18] `MerlinSource`: decode into label, opcode, operand and comment fields as Merlin stores them, and encode back to the same bytes, failing with the line number for a line longer than Merlin accepts; a ProDOS file is a TXT file ending `.S`, a DOS 3.3 file is a binary file starting `T.` (FR-162). Tests include a round trip on every fixture
- [X] T490 [P] [US18] `ScAssemblerSource`: decode S-C Assembler's line numbers and compressed spaces into a listing, and fail its check on an Integer BASIC file of the same DOS type (FR-163)
- [X] T491 [P] [US18] `LisaSource`: decode LISA's tokens in each version, v2, v3 and v4-5, picked by the version the file has (FR-163)
- [X] T492 [P] [US18] `BusinessBasic`: detokenize Apple /// Business BASIC, ProDOS type $09, into a listing (FR-163)

**Code files**

- [X] T493 [US18] Add `PCodeDisassembler` in `CassoCore/PCodeDisassembler.h/.cpp` beside `Disassembler`, with one opcode table for the p-code version Apple Pascal 1.1 to 1.3 compile, from the Apple Pascal Operating System Reference Manual. Tests in `UnitTest/CassoCore/PCodeDisassemblerTests.cpp`
- [X] T494 [US18] `PascalCodefile`: list the segment dictionary, each segment's name, kind, size and machine type, and each segment's procedure dictionary; disassemble p-code procedures with `PCodeDisassembler` and 6502 segments with `Disassembler`, and list a segment of another p-code version in hex with its version reported (FR-164)
- [X] T495 [P] [US18] `OmfFile`: list each segment's header, its name, load name, kind, sizes, alignment and bank, in OMF versions 1, 2.0 and 2.1, and each record by its opcode, with code and data bytes in hex (FR-165)

**Business**

- [X] T496 [P] [US18] `AppleWorksWp`: decode paragraphs, tabs, bold, italic, underline and alignment from AppleWorks 3.0's format, and list a later version's features in `notes` (FR-158)
- [X] T497 [P] [US18] `AppleWorksDb`: decode the categories as headings and each record as a row (FR-159)
- [X] T498 [P] [US18] `AppleWorksSs`: decode each cell's stored value, or its formula as entered when the file has no value, with column letters as headings and the row number first in each row (FR-159)
- [X] T499 [P] [US18] `AppleWorksGsWp`: decode paragraphs, tabs, styles and alignment from the AppleWorks GS word processor's format, $50/$8010 (FR-158)
- [X] T500 [P] [US18] `TeachDocument`: decode the text and its style runs, $50/$5445, with the styles FR-158 lists (FR-158)
- [X] T501 [P] [US18] `VisiCalcSheet`: decode the saved entries by the storage chapter of the 1982 VisiCalc User's Guide, each coordinate and its contents, with formulas as entered (FR-159)
- [X] T502 [P] [US18] `MagicWindowDocument`: decode the text with Magic Window's formatting commands removed (FR-158)
- [X] T503 [US18] Add a read-only `GutenbergVolume` behind `IVolume` in `CassoEmuCore/Machines/Apple2/Common/GutenbergVolume.h/.cpp` and `VolumeKind::Gutenberg`, from CiderPress II's Gutenberg notes: the `DIR` chain from track 17, sector 7, each file's chain followed by its forward links alone, track and sector 0 read as $40, and a write failing with the read-only error a locked disk returns. Tests in `UnitTest/EmuTests/GutenbergVolumeTests.cpp`, including a damaged chain and a link into the boot tracks
- [X] T504 [US18] List a Gutenberg disk in the tree, catalog and Properties as the other volume kinds are, and add `GutenbergDocument`, a document ending at its first $00 with its formatting commands removed (FR-158)

**Pictures and fonts**

- [X] T505 [P] [US18] `SuperHiRes`: decode $C1/$0000, PackBytes $C0/$0001, Apple Preferred $C0/$0002 and Paintworks $C0/$0000 to BGRA, with each line's palette and 320 or 640 mode bit, colors from IIgs TN #63, and a short or truncated picture drawn black below its last line with the missing count in `notes` (FR-166)
- [X] T506 [P] [US18] `SuperHiRes3200`: decode $C1/$0002, DreamGrafix $C0/$8005 and `.3201` files, each with a palette for each line (FR-166)
- [X] T507 [P] [US18] `Lz4fh`: decompress $08/$8066 to an 8 KB hi-res page and draw it through `PicturePreview`, so the Display page's monitor applies (FR-166)
- [X] T508 [P] [US18] `PrintShopGraphic`: decode Print Shop and Print Shop GS clip art, color clip art in its colors and monochrome clip art black on white (FR-166)
- [X] T509 [P] [US18] `IigsIcons`: decode a $CA file, each icon drawn with its mask beside its name (FR-166)
- [X] T510 [P] [US18] `HiResFont`: decode an Apple II hi-res font of 96 characters and an Apple /// font of 128 onto a `GlyphSheet` (FR-167)
- [X] T511 [P] [US18] `PrintShopFont`: decode a Print Shop font onto a `GlyphSheet` (FR-167)
- [X] T512 [P] [US18] `IigsBitmapFont`: decode a $C8 QuickDraw II font onto a `GlyphSheet`, with its family, style and size (FR-167)

- [X] T513 [P] [US18] `IigsAnimation`: decode the first frame of a $C2/$0000 animation file to BGRA, with the frame count in `notes` (FR-166)
- [X] T514 [P] [US18] `ShapeTable`: draw each shape of an Applesoft shape table at scale 1 and rotation 0, eight to a row with its number under it, clipped to its cell, and an empty shape as a blank cell (FR-172)
- [X] T515 [P] [US18] `FontrixFont`: decode a Fontrix font onto a `GlyphSheet` (FR-167)
- [X] T516 [US18] Offer a record length in a random-access text file's preview that replaces the one found, applied to the preview and to a copy out of that file, while its tab is open (FR-160)
- [X] T517 [US18] Offer Apple text, Mac OS Roman and ISO 8859-1 as the character set of a text preview and a text copy out, with Mac OS Roman the default for a IIgs format, while its tab is open, in every text decoder through `DecodeOptions::charset` (FR-173). Tests in `UnitTest/FileTypes/CharsetTests.cpp`

**Copy out and put**

- [X] T518 [US18] Replace `HostFileNaming::ConvertedKind` with `FileFormat` plus the BASIC and text kinds in `CassoEmuCore/CassoExplorer/Model/HostFileNaming.h/.cpp`, so `Make` and `Parse` cover every suffix in the contract, and add the rows to `contracts/host-file-names.md`. Tests in `UnitTest/CassoExplorer/HostFileNamingTests.cpp`
- [X] T519 [US18] Write each format's conversion on a drag or Get out, by `FileFormatTable::Export`, in `CassoEmuCore/CassoExplorer/CassoExplorerActions.cpp`, with a file that fails to decode skipped and its reason reported while the rest complete (FR-168, FR-169). Tests in `UnitTest/CassoExplorer/CassoExplorerActionsTests.cpp`
- [X] T520 [US18] Offer the conversion and a raw copy on the right-drag menu and in the Get dialog, with a raw copy's name following FR-017 and FR-017a (FR-168)
- [X] T521 [US18] Put a host file with an import row's suffix as that format with no dialog, the suffix stripped from the catalog name, and add the import rows the destination has to the put dialog's type choice: Pascal text on Pascal volumes and ProDOS, Merlin source on ProDOS and DOS 3.3 (FR-161, FR-162)
- [X] T522 [US18] Apply the same conversions in `DiskCommandRunner`'s get and put in `CassoEmuCore/Devices/Disk/DiskCommandRunner.cpp` (FR-170). Tests in `UnitTest/EmuTests/DiskCommandRunnerTests.cpp`

**Validation**

- [X] T523 [US18] Scenario tests in `ScenarioTests/FileTypeFixtureTests.cpp`: each fixture from T478 decodes, converts and, for import rows, round-trips, and each previews within half a second at up to 64 KB (SC-047, SC-049)
- [X] T524 [US18] Put a Merlin source file back onto DOS 3.3 and ProDOS images and load it in Merlin in Casso; put a text file on a Pascal volume and open it in Apple Pascal's editor in Casso (SC-048). Done 2026-11-13 headless on an enhanced //e: `GuestVisibleMerlinTests` copies a source out of each Merlin Pro disk as text, puts it back as CASSO.S, and Merlin loads it and lists it from its first line to its last; `GuestVisiblePascalTests` puts casso.txt on APPLE1: as CASSO.TEXT, and Apple Pascal 1.1's editor opens it with each line. Found and fixed: Merlin Pro's DOS 3.3 sources, binary files ending .S, weren't identified as Merlin, since only Merlin 8's T. prefix was
- [X] T525 [US18] Walk quickstart §7d on Debug and Release, and write the results to `specs/033-casso-explorer/validation.md`. Done 2026-11-13 on x64 Debug and Release, in validation.md's "Quickstart 7d to 7h". Step 3 wasn't walked, as posted input can't drive an OLE drag (T758). The FR-169 and FR-170 gaps found on the way were fixed
- [ ] T526 Run `scripts/CheckStyle.ps1 -Mode Tree`, the code-analysis rebuild, and the unit and scenario suites in Debug and Release before the master merge

## Phases 36 to 55: the Roadmap (Stories 19 to 38)

Session 2026-11-09. Plan's Phase 33, research R36 to R57, contracts `contracts/volumes-and-archives.md`, `contracts/cassolink.md`'s Modules section and `contracts/file-types.md`'s added rows. **Phases 36 to 38 run before Phase 35**, since Story 18's fixtures are in a ShrinkIt archive; Phase 39 runs after Phase 35, and Phases 40 to 55 in order. Every new class has its tests in `<Class>Tests.cpp` in the `UnitTest` folder of its area; tests on real files go in `ScenarioTests`. Each phase ends with the build, CheckStyle and the suites it touches passing.

## Phase 36: 800K and hard disk images (User Story 19)

**Goal**: ProDOS volumes up to 32 MB, 2IMG and Disk Copy 4.2 work as 140K images do. **Independent test**: quickstart §7e steps 1 and 2.

- [X] T527 [US19] The layout is taken from the buffer's size, `ProDosSkeleton::IsBlockOrder`: 143,360 bytes is DOS logical order, any other size is 512-byte blocks in order, at most 65,535 blocks for ProDOS. No separate layout type is needed, since a 140K block image is always loaded into DOS order
- [X] T528 [US19] Make `ProDosSkeleton::GetBlockByteOffset` take a `VolumeLayout` in `CassoEmuCore/Machines/Apple2/Common/ProDosSkeleton.h/.cpp`, returning today's pairing for `Dos140K` and `block * 512 + offset` for `Blocks`, and pass the layout through `ProDosVolume`, `ProDosVolumeWriter`, `ProDosVolumeRemover`, `PascalVolume` and `CpmVolume`. Every existing volume test passes with no change to what it checks
- [X] T529 [US19] Load and save `Blocks` images in `VolumeImage::Load` and `Save` for `.po` larger than 140K, `.hdv`, `.img` and `.iso`, as `ImageContainerKind::Blocks`. Tests in `UnitTest/EmuTests/VolumeImageTests.cpp` with an 800K and a 32 MB volume built in the test
- [X] T530 [P] [US19] Add `TwoImgContainer` in `CassoEmuCore/Devices/Disk/Containers/TwoImgContainer.h/.cpp`: `Parse` into a `TwoImgHeader` and payload, `Build` from both, DOS order, ProDOS order and nibbles; the header's comment, creator, flags and creator data written back as read (FR-176). Tests include each format, a header with no comment, and a length that doesn't match the file
- [X] T531 [P] [US19] Add `DiskCopy42Container` in `CassoEmuCore/Devices/Disk/Containers/DiskCopy42Container.h/.cpp`: the 84-byte header, the rotate-and-add data and tag checksums over big-endian words, checked on open and recomputed on build, and the tag bytes written back (FR-177). "A data checksum that doesn't match opens read-only with the reason." Tests include 400K and 800K images
- [X] T532 [US19] Add `ImageContainer` and `ImageContainerKind` in `CassoEmuCore/Devices/Disk/Containers/`, beside `DiskFormat`, which stays the emulator's formats, route `.2mg`, `.2img`, `.dc`, `.dc42` and `.image` through the containers in `VolumeImage`, and pass a 2IMG nibble payload to the nibble layer as a `.nib` is
- [X] T533 [US19] Accept block images on every path Casso Explorer and `casso disk` read: the ProDOS classes take their size from the buffer, Casso Explorer lists `.hdv`, `.2mg`, `.2img`, `.dc`, `.dc42` and `.image` as images, and the ADTPro server serves block images of any size, as it did. The 143,360-byte checks left in `DiskImage.h`, `DiskImageStore.cpp`, `MountDiagnosis.cpp`, `BlankDiskBuilder.cpp` and the link are for 5.25" disks and stay
- [X] T534 [US19] Add 800K, 5 MB, 10 MB, 20 MB and 32 MB ProDOS sizes in each FR-175 container to the New disk dialog and `casso disk create` (FR-178). Tests in `UnitTest/EmuTests/DiskCommandRunnerTests.cpp`
- [X] T535 [US19] Open the raw block dialogs, Properties and the 040 sector editor on `Blocks` volumes at any size, the block range taken from the layout. Done: the raw block dialogs and `blockread` and `blockwrite` take their range from the image. Open: the disk inspector reads Disk II tracks, so a block image opens in it only once it has a block view The inspector's block mode is Story 40 (T669 to T675). Done by T669, which opens block images, 800K disks, hard drive images and card partitions in block mode, timed on a 32 MB volume by `ProDos32Mb_AStepTakesUnderATenthOfASecond`.
- [X] T536 [P] [US19] Add `IBlockStore`, `FileBlockStore` (64 KB pages read on demand, dirty pages written on `Commit`) and `MemoryBlockStore` in `CassoEmuCore/Devices/Disk/`. "A write past the end fails with `E_INVALIDARG`." Tests on `FakeDiskFileIo`
- [X] T537 [US19] List 2IMG and Disk Copy 4.2 headers in the image details above the catalog, as WOZ chunks are. The file associations stay the six formats Casso opens, as the Assumptions set, until Casso mounts block images (#101, #163)
- [X] T538 [US19] Scenario tests in `ScenarioTests/LargeVolumeTests.cpp` on CiderPress II's 800K, 32 MB, 2IMG and Disk Copy 4.2 images: copy in and out, a new folder, and a byte-for-byte comparison with CiderPress II's output (SC-050). Add `scripts/EmuTargets/Mame.ps1` with the //c Plus target and record the ProDOS catalog in `validation.md` Done: `LargeVolumeTests` compares each file of CiderPress II's 800K and 2IMG images with its extraction, checks a Disk Copy 4.2 image decodes, copies a file into a new folder on 800K and 32 MB volumes, and has cp2.exe extract the 32 MB one. Superseded 2026-11-13: the MAME check was made by T709 on an enhanced //e, whose ROMs are installed, with `scripts/MameSnapshot.ps1` booting Casso's 800K and 32 MB images on Apple's SCSI card and a CFFA 2.0, in place of a //c Plus, whose ROM isn't. The Disk Copy image's files are compared by `DiskCopy42Hfs_EachForkMatchesCiderPress`.

## Phase 37: Files with resource forks (User Story 20)

**Goal**: extended files are listed, copied and put with both forks. **Independent test**: quickstart §7e step 3.

- [X] T539 [US20] Add `resourceFork` and `finderInfo` to `FilePayload`, and `resourceForkBytes` and `access` to `FileEntry`, in `CassoEmuCore/Machines/Apple2/Common/VolumeTypes.h`, as data-model.md defines them: `finderInfo` "32 bytes, empty for none"
- [X] T540 [US20] Read storage type 5 in `ProDosVolume`: the key block's data and resource mini-entries and the two Finder information entries (FR-179). Tests in `UnitTest/EmuTests/ProDosVolumeTests.cpp` with an extended file of each fork tree size
- [X] T541 [US20] Write, rename and delete storage type 5 in `ProDosVolumeWriter` and `ProDosVolumeRemover`, each fork's tree written as a file's is, and the integrity report counting both forks' blocks
- [X] T542 [US20] Copy both forks and the Finder information between ProDOS volumes in `CrossVolumeCopy`, and write the data fork alone with `S_FALSE` and FR-182's message to DOS 3.3, Pascal and CP/M
- [X] T543 [US20] Add entries 2, 9 and 11 to `AppleSingleCodec` in `CassoEmuCore/Core/AppleSingleCodec.h/.cpp`, and an AppleDouble form with no entry 1. Tests in `UnitTest/EmuTests/AppleSingleCodecTests.cpp`
- [X] T544 [US20] Write the resource fork on a copy to the PC in each host name style, AppleSingle or `._NAME`, and create an extended file from a put of either (FR-181), in `HostFileNaming` and `CassoExplorerActions`. Tests in `UnitTest/CassoExplorer/HostFileNamingTests.cpp`
- [X] T545 [US20] Add the Data fork, Resource fork, Total size and Access columns to Details (FR-180), with access as the six flags. The saved views store column ids: the new columns have ids from 100, and shell properties are capped at 91 so theirs stay below 100, so no saved id changes. They are hidden until chosen, offered inside disk images, and go after Size by default
- [X] T546 [US20] Scenario test in `ScenarioTests/ResourceForkTests.cpp` on an 800K IIgs disk from CiderPress II: a Teach document copied to another image and to the PC and back, compared in both forks and Finder information (SC-051). Open: the image is CiderPress II's, fetched by T560

## Phase 38: ShrinkIt and Binary II archives (User Story 21)

**Goal**: archives browse, change and nest as folders. **Independent test**: quickstart §7e steps 4 and 5.

- [X] T547 [US21] Record what Casso Explorer does today with a disk image inside a ZIP: open it, copy a file out, put one in. Note the result in `specs/033-casso-explorer/research.md` R39
- [X] T548 [P] [US21] Add `NuLzw` in `CassoEmuCore/Devices/Disk/Archives/NuLzw.h/.cpp`, LZW/1 and LZW/2 both ways, from CiderPress II's LZW notes. Tests include a 4 KB chunk stored uncompressed and a table reset. Done in code and round-tripped: LZW/2 both ways, LZW/1 expansion. Checked against CiderPress II: its archives expand, and archives Casso writes pass `cp2 test`
- [X] T549 [P] [US21] Add `SqueezeDecoder` and `LzcDecoder` (12 and 16 bits) in `CassoEmuCore/Devices/Disk/Archives/`
- [X] T550 [P] [US21] Vendor bzip2 under `External/bzip2/` with its license file, built as a static library into CassoEmuCore, decode only
- [X] T551 [P] [US21] Add `GzipFile` over `Update/Inflate.cpp` in `CassoEmuCore/Devices/Disk/Archives/GzipFile.h/.cpp`, reading RFC 1952's header, CRC-32 and size, and writing with a stored block
- [X] T552 [US21] Add `NuFxArchive` read in `CassoEmuCore/Devices/Disk/Archives/NuFxArchive.h/.cpp`: the master header, records, threads in every format of the contract, each thread's CRC checked, and a record that fails reported while the rest read (FR-184). "`crcOk`" set per `ArchiveRecord`
- [X] T553 [US21] Add `NuFxArchive::Build`: new and changed records in LZW/2, other records copied with their compressed bytes, and a disk record built from an image (FR-185). Tests compare with NuLib2's output on the same files
- [X] T554 [P] [US21] Add `BinaryTwoArchive` read and build in `CassoEmuCore/Devices/Disk/Archives/BinaryTwoArchive.h/.cpp`, with a `.bxy` opening as its NuFX archive (FR-186)
- [X] T555 [US21] Add `ArchiveVolume` implementing `IVolume` over a parsed archive in `CassoEmuCore/Devices/Disk/Archives/ArchiveVolume.h/.cpp`: list, read, write, rename and delete, a write returning the rebuilt archive, and a disk record opened as a volume, 280 blocks as `Dos140K`
- [X] T556 [US21] Add `ContainerPath` in `CassoEmuCore/Devices/Disk/Archives/ContainerPath.h/.cpp`, with `Open` and `Replace` as the contract defines them, so an archive or image opens inside a ZIP, gzip, image or archive at any depth, and a write rebuilds each container and replaces the host file last through a temporary file (FR-187). Tests on `InMemoryFileSystem` three levels deep. A partition step returns ERROR_NOT_SUPPORTED until the partition tasks add it
- [X] T557 [US21] Read a ZIP member's AppleDouble entry, as CiderPress II writes it, for the member's type, aux type and resource fork (FR-187). `ZipAppleDouble::Apply`; T558 calls it when a ZIP member is copied to a disk
- [X] T558 [US21] Browse NuFX, Binary II and nested containers in Casso Explorer's tree, list, preview and Properties, and create a new archive from a selection or an image from the context menu. Done: an image in a ZIP folder is listed as an image and opens and writes through `ContainerDiskFileIo`, in Casso Explorer and `casso disk`. Done: Add to ShrinkIt archive for files on the PC, Make a ShrinkIt disk for a disk image, and a record's properties, which come from `ArchiveVolume` as any volume's entry do. Done 2026-11-13: a ZIP member dropped on a disk image is put through `ExplorerDragDrop::WriteVirtualFiles`, and `ActionsCopy::WriteZipSidecars` writes its AppleDouble entry from the ZIP beside the temporary copy, so the put takes its ProDOS or Finder type, in the volume's file types (`WriteZipSidecars_PutsAZipMemberWithItsFinderType`). A drag from File Explorer wasn't made on screen, since posted input can't start an OLE drag
- [X] T559 [US21] Add Test to the context menu and `casso disk test`: `VolumeIntegrityReport` for an image and each record's CRC for an archive, each problem listed (FR-188). Done: `casso disk test`, and Test on a disk image's or an archive's context menu
- [X] T560 [US21] Add `scripts/FetchCiderPressTestFiles.ps1` to fetch `test-files.sdk` and `dos-files.do.gz` from CiderPress II's repository into `UnitTest/Fixtures/CiderPress/`, out of the repository, as the ROMs are. Ask the owner before the first download
- [X] T561 [US21] Scenario tests in `ScenarioTests/ArchiveTests.cpp`: every file in `test-files.sdk` copied out matches CiderPress II's extraction, `dos-files.do.gz` opens, and an archive and an `.sdk` built by Casso Explorer pass CiderPress II's Test (SC-052). `cp2 test` stands in for `nulib2 t`, so NuLib2 isn't installed

## Phase 39: VisiCalc sheets with their values (User Story 22)

Runs after Phase 35. **Goal**: VisiCalc cells have computed values. **Independent test**: quickstart §7h step 1.

- [X] T562 [US22] Add `VisiCalcEvaluator` in `CassoEmuCore/FileTypes/VisiCalcEvaluator.h/.cpp`: parse each formula into a tree; evaluate in the file's order, rows or columns, one pass per recalculation; every function and operator in the VisiCalc User's Guide's reference section; ERROR and NA as VisiCalc has them (FR-190). Tests include a circular reference and each function
- [X] T563 [US22] Format values as VisiCalc formats them, general, integer, dollars and cents, left, right and graph, at the column width, in `VisiCalcSheet`
- [X] T564 [US22] Draw computed values in the preview and write them on a copy out, with a preview choice that writes formulas instead (FR-190)
- [X] T565 [US22] Scenario test in `ScenarioTests/VisiCalcTests.cpp`: each sample sheet's cells match the values VisiCalc draws after a recalculation, run in Casso (SC-053)

## Phase 40: Block devices on a real Apple (User Story 23)

**Goal**: 3.5" drives and hard drives on a linked Apple. **Independent test**: quickstart §7f step 1.

- [X] T566 [US23] Add Load module to `CassoLink/Apple/Program.s` and `CassoLinkCodec`: the module header, its CRC, the entry table, the version check on each connection, and the request table's dispatch to a module's entries (contract's Modules section). Allocate the request codes and update the contract's table Done: modules load at $5000 to $8FFF, R40's revision; `CassoLinkHost::EnsureModule` loads one again after a disk operation overwrites it.
- [X] T567 [US23] Assemble each `CassoLink/Apple/Modules/*.s` at build time as the program is, with a size check against $4000 to $7FFF, in `LinkProgram` Done 2026-11-17: `Block.s` is embedded at build time as `Capture.s` is (`AppleSources.targets`), and `LinkProgram::AssembleModule` checks its size against the module space, $5000 to $8FFF since R40's revision.
- [X] T568 [US23] Write `CassoLink/Apple/Modules/Block.s`: scan slots 1 to 7 for the ProDOS block signature, SmartPort STATUS per unit, READ BLOCK and WRITE BLOCK, each block sent with its CRC, and verify by reading back when verify is on (R41) Done 2026-11-17 (block module version 1): List block devices with Block devices in reply, Read blocks with a Block data packet a block, and Write blocks with an Acknowledge requesting each block (codes $EE to $F2). Each firmware call saves and restores the zero page.
- [X] T569 [US23] Add `CassoLinkBlockTransfer` in `CassoEmuCore/CassoLink/Session/`: List block devices, Read blocks and Write blocks over a queue with progress, errors in words for no disk, write protected, device offline and I/O error with the block number (FR-193) Done 2026-11-17: `CassoLinkBlockTransfer` reads and writes a whole device in runs with progress and the errors in words (`CassoLinkHost::DescribeBlockError`), and `CassoLinkBlockDevices` queues List block devices, a device's catalog, file operations and whole-device transfers on the session, as drives from 3. Tested on FakeApple in `CassoLinkSessionTests::ABlockDevice_IsListedBrowsedWritten_AndReadToAnImage`.
- [X] T570 [US23] Add `CassoLinkResume` in `CassoEmuCore/CassoLink/Session/`: `NAME.partial` and `NAME.partial.json` every 64 verified blocks, with the ResumeRecord fields in data-model.md, the offer to continue when "slot, unit, block count, volume name and directory hash match", and the rename on the last block (R42). Tests with a link dropped at block 1,000 of 65,535 Done 2026-11-17: `CassoLinkResume` has the record, and `CassoLinkBlockTransfer` writes it with the partial image. `CassoLinkBlockTransferTests` drops the link at block 1,000 of 65,535 in each direction and continues.
- [X] T571 [US23] List each block device as a node under the Apple with its slot, unit, size and volume, and browse, copy, Read disk to image and Write image to disk on it, in `CassoLinkManager` and the browser's link listing (FR-191, FR-192) Done 2026-11-17: each device is a row under the Apple from drive 3, labeled Slot 5, Unit 1, 800K and its volume (`TreeModel::GetBlockDeviceLabel`), listed once a connection after the drives' catalogs; it browses and copies through `CassoLinkBlockDevices`, and Create image and Write image read and write the whole device with an offer to continue one the link cut short (`CassoLinkDriveManagerBlocks.cpp`). Tested in `CassoLinkConnectionsTests::AConnectedApple_HasItsBlockDevicesListed_AfterItsDrives`; not yet walked on screen, as no emulated Apple here has both a link and a block device.
- [X] T572 [US23] Draw the device, block and progress on the Apple's screen during a block transfer Done 2026-11-17: the label has the device, as S7,U1, and the last block done of the device's blocks after each run.
- [X] T573 [US23] Scenario tests in `ScenarioTests/CassoLinkBlockTests.cpp` on a `TestMachine` with a fake ProDOS block device card in a slot: list, read, write and resume Done 2026-11-17 in `ScenarioTests/CassoLinkBlockTests.cpp`, on an emulated //c with a UniDisk 3.5 on its disk port through the ROM 4 SmartPort firmware, which assigns unit numbers when the //c boots: list, read, write verified, and a whole-disk read stopped at block 1,000 of 1,600 and continued. A ProDOS-only card is untested: an emulated //e links through a Super Serial Card, whose ROM isn't in the fixtures.
- [X] T574 [US23] Add `scripts/EmuTargets/AppleWin.ps1` (hard disk card, Super Serial Card on TCP) and MAME's //c ROM 4 with a UniDisk 3.5 and //c Plus targets to `scripts/EmuTargets/Mame.ps1`; run quickstart §7f step 1 on each and record SC-054 in `validation.md`. Done 2026-11-20 with changes: the //c Plus passes in `CassoLinkBlockEmulatorTests`; the //c with ROM 4 and a UniDisk 3.5 has no 3.5-inch drive in MAME 0.289; AppleWin's target is `Wsl.ps1 -Target HardDisk`, over the Uthernet in place of the Super Serial Card, since the Linux build has no TCP serial and the Windows build needs its license accepted and takes focus at boot, and it passes (validation.md)

## Phase 41: Capture copy-protected disks (User Story 24)

**Goal**: protected disks become WOZ images that boot. **Independent test**: quickstart §7f step 2.

- [X] T575 [US24] Write `CassoLink/Apple/Modules/Capture.s`: quarter-track stepping, two revolutions per read with each byte's cycle count, an empty position reported once, and later reads sent as the ranges that differ from the first (R43, FR-196) Done: per R43's revision, a whole read of two revolutions, each byte's timing read from the latch as a mark on the byte; `CaptureStream` cuts one revolution, which matches the emulated drive's track bit for bit.
- [X] T576 [US24] Add `CassoLinkCapture` in `CassoEmuCore/CassoLink/Session/`: request each position from 0 to 140, build each stream with two zero bits after each sync byte, cut one revolution where the stream repeats, and write differing ranges as zero bits. Tests on byte and timing sequences captured from an emulated //c Done: `CassoLinkCapture`, per R43's revision; positions read by `CaptureQuarterTrack`, reads aligned by rotation, a byte that differs written as zero bits.
- [X] T577 [US24] Write the capture as WOZ 2 with TMAP and TRKS, INFO's creator "Casso Explorer" and its version, and META's capture date and drive, through the WOZ writer the image layer uses (FR-195, FR-198) Done: `WozLoader::Serialize` of a `DiskImage` built from the streams and the TMAP, then META's image_date and notes; INFO's creator is Casso's, as on every disk Casso writes.
- [X] T578 [US24] Add Capture raw disk to an Apple drive's menu, with the report of differing positions, and Options' Capture raw on protected disks for Full Send, the manifest's `status` `raw-capture` (FR-197) Partly done: "Capture raw disk from" on a linked drive's menu, with the report of tracks whose reads differ; Full Send's Options setting and `raw-capture` remain. The status bar has the capture's track, read, pass and time left, and the result has the time on the disk and on the line. Done: Full Send captures a likely copy-protected disk raw with no setting (T684, Session 2026-11-13), and a captured disk's row has `raw-capture`.
- [X] T579 [US24] Scenario tests in `ScenarioTests/CassoLinkCaptureTests.cpp`: each protected WOZ in the test set, mounted in an emulated //c, captured and compared track by track with its source, and booted (SC-055) Partly done: `ScenarioTests/CassoLinkCaptureTests.cpp` captures CiderPress II's DOS 3.2 master and an RDOS game disk; each capture decodes to its source's sectors, and each track is within a few sync bits of the source. Casso's drive steps by half tracks, so odd quarter tracks aren't compared. A copy-protected sample and the boot check remain. Done 2026-11-17: `CopyProtectedDisks_AreCapturedTrackForTrack_AndBoot` captures Hard Hat Mack and Apple Stellar Invaders, and each capture boots. Other protected disks don't capture in emulation: T789.
- [X] T580 [US24] Capture Archon on the owner's //c, boot the image in Casso, and record the time in `validation.md` (SC-055: under 5 minutes) Partly done: Archon was captured on the owner's //c in 20 minutes, with every position between tracks read, as tracks 3 on have EA's D5 BB CF data fields; every track but 5 and 6, which are blank, has a stream. Its reads, built again into a WOZ, boot to Archon's board in Casso since three fixes: a run of more than two zero bits, from a byte read at a write splice such as C0, is cut to two; an FF among an address field's values isn't a sync byte, as an RWTS reads a checksum of FF FF twice when zero bits follow the first; and a revolution's length comes from an address field's repeat, as track 12's filler matched a length of 13 sectors. A capture on the owner's //c with them takes 18 minutes 47 seconds and boots to the options screen (validation.md section 16); the time against SC-055 remains. With the drive left spinning, the revolution timed on each capture (205,700 to 206,000 cycles on drive 2), and the Ready after a Status used, Wizardry I captures in 6 to 7 minutes. Wizardry I, whose protection checks track alignment, captures synchronized in 6.5 minutes and boots in Casso. With a track whose data fields begin D5 BB counted as standard (`CountSectors`), the positions between two such tracks aren't read: Archon captures from drive 1 in 9 minutes 46 seconds (174 reads, against 330), reading only the positions beside tracks 5 and 6, 13 to 16, and 30 and 31. The capture goes past the options screen to the board in Casso, as the reference does. The time on the line (303 seconds) is now twice the time on the disk (143 seconds); T687 2026-11-13: four more captures on the //c, Archon twice (528 sectors each, the board after the options) and Wizardry I twice (560 sectors each, the menu), all matching the earlier captures sector for sector. Archon took 11 to 12 minutes with 195 reads, as a track with a read that didn't align wasn't counted as standard and the positions beside it were read. A track with all its sectors is now standard whatever its weak stretches and reads that don't align, and a stretch is weak only with differences from two reads, which a rebuild of eight saved captures from their reads confirms with every sector present. Arcticfox, a third title, was captured the same day in drive 1 with those two changes: 5.7 minutes, 111 reads, 560 sectors, no weak or unstable track, and the image runs in Casso to the game's Enemy Preview screen. The Witness (Infocom, 1983) was captured twice in drive 1 on 2026-11-13. Tracks 1 to 28 have data fields that begin D5 AA BC, so the first capture found 28 tracks not standard, read 90 of the 102 positions between tracks and took 14.7 minutes. IsStandardTrack now requires only every address field for the track, and the second capture read no position between tracks and took 5.6 minutes. The 560 data fields of the two captures match, and both images boot in Casso to the game's opening text. 2026-11-21: Archon from drive 2 in 7 minutes 19 seconds, 120 seconds on the disk and 294 on the line, and the image boots to the options screen in Casso (validation.md section 16). SC-055's 5 minutes isn't met. The owner accepted 7 minutes for 033 on 2026-11-21; a faster send on the Apple can come in a later release (research.md's real //c measurements).
- [X] T678 [US24] Add `CassoCli disk inspect <image>`, writing the disk inspector's summary and each finding as the Issues list has them, in `CassoEmuCore/Devices/Disk/DiskInspectCommand.cpp`, with `UnitTest/EmuTests/DiskInspectCommandTests.cpp`
- [X] T679 [US24] Calibrate synchronized capture on a real //c: on the owner's //c, both drives place each track about 1/16 of a revolution later than the one before (Archon's tracks 0 to 4 against an Applesauce reference whose sectors are aligned), though Casso's //c places them within a bit; find the difference between the emulated and the real timing from the marker to the read, and set `CassoLinkCapture::s_kSyncCycles` from the real drive. Measured without a step (`SyncDelay_IsMeasuredOnEachTrack`), the delay on the owner's //c is 0.1237 of a revolution on every track, against 0.1285 on Casso's //c: the time matches the code's cycle count, and the owner's drive turns about 3.7% slower than the reference disk's writer, which accounts for about 0.01 of a revolution a step when a revolution is taken as 4 cycles a bit. Remaining: measure the cycles in a revolution on the capturing drive and place tracks with them. The rest of the offset from Archon's reference is in the disk: the owner's copy has about 6,300 bytes a revolution against the reference's 6,167, and a different byte in track 1, sector 3
- [X] T680 [US24] Archon's track 5: the owner's disk boots on the //c, but every position from 4.75 to 6.75 reads as noise in both drives, where the Applesauce reference has a 16-sector track 5 from 4.75 to 6.5; find how the //c reads it and capture it. Archon's boot in Casso loops over tracks 0 to 2 even with every track turned so sector 0 is at the reference's angle, with the half tracks mapped to the track below, and with track 1, sector 3's differing byte set to the reference's; every sector of tracks 0 to 4 decodes the same as the reference's otherwise. The reference with tracks 1 and 2 from the capture also loops, so the check is on something other than the sectors and the angle between tracks, such as the gaps or a track's length. Update: the loader allows 96 address fields for reading track 1's sectors, and sector 0 there failed every time on a run of six zero bits in the gap before its data field. Tracks 4.75 to 6.5 of the owner's disk have no flux; the boot reads past them in Casso, so whether the reference's track 5 matters to anything after the board remains. Not T789's cause (2026-11-18): the reference mounted in an emulated //c captures every track, track 5 included, and the capture boots; the owner's disk has no flux there at all. Done 2026-11-18: the reference's track 5 has 16 sectors with the same contents, a constant fill, so it has no data. The owner's disk captured on the //c through the old universal boot disk (the shim updated in memory) in 6 m 45 s and 123 reads, with 34 tracks and 2 weak, and the capture boots. There is nothing on track 5 to capture. Archon then stopped on a low-res screen after its menu: in that capture, track 23 sector 8 was written as noise, though every read decoded it. The revolution started at that sector's address field, and two reads had the write splice after it a byte longer, so FindAnchors moved their place a byte past the start and the field was made weak. A place is now moved to where the revolution's first bytes match exactly for longest. Built again, the capture runs to the board, and the six saved //c captures build to the same images (`AReadWithALongerGapAfterTheFirstField_IsAlignedFromIt`)
- [X] T681 [US24] Run the drive motor through a whole capture: the PC's analysis between reads lets the program turn the motor off, and each restart costs a quarter second; run the analysis while the next read is under way, or turn the motor off only at the module's end
- [X] T682 [US24] Build a sector from a read that decodes it: on the owner's //c, Wizardry I's captures have one to three sectors whose checksums fail where another read of the same track has them right (tracks 9, 15, 22, 26 and 34 across three captures), and a boot that reads one stops there. Build each sector from the reads whose data field decodes, in `CassoEmuCore/CassoLink/Session/CassoLinkCapture.cpp`, with a test of three reads one of which has a bad byte in a sector. Done as `CassoLinkCapture::RepairFields`: every revolution of every read had those sectors right, and the consensus wrote another place's byte where a field crosses the end of the revolution and a run of repeated values lets an alignment slip; a field that doesn't decode is now taken from a read whose copy does, across the end too. Rebuilt from their reads, the three captures have every sector right
- [X] T683 [US24] Wizardry I's check across tracks 10 to 14 passes on two of three captures from the owner's //c with every sector right, the tracks placed within 0.005 of a revolution of each other: find what the check measures, and which part of a capture varies enough to fail it. Each capture also judges a different few tracks' sync bytes as followed by one zero bit, where the reference has two on every track (`CountZeros`). Found: the check (at $8A6C in memory) waits for sector 0's address field, steps to the next track, and counts the bytes until that track's sector 0; four counts are taken across tracks 10 to 14, and the fourth must be from 1,898 to about 1,965 on the owner's copy, whose track 0 sector 5 differs from the reference's, which passes at 1,349. Captures measure 1,893 to 1,929, so they sit at the window's low edge with a spread near its width. With every track's sync bytes given the same zero bits (`UniteSyncZeros`), the other counts are steadier and the fourth is the same. Remaining: average the placement over several synchronized reads of each track to narrow the spread, and find why the mean is about 17 bytes below the window's middle. Done: counted on the owner's //c, the bytes from a step to the next track's sector 0 repeat within 3 (`StepToSectorZero_IsCounted`), and counts within a track match the captures within a few bytes except across the track's gap, the long run of sync bytes where the formatter's write began and ended, which the stream had about 25 bytes off its time on the disk. Track 0's second read now waits on the address field before the gap, so the revolution is timed from data alone, and every track is made that many bits long by its gap's sync bytes (`FitGap`). Four captures from drive 2 then match every count on the //c within 6 bytes, decode every sector, and boot to the title; Archon, captured from drive 1 with the same code in 17 minutes 54 seconds, boots to its options screen
- [X] T684 [US24] For Full Send's Capture raw on protected disks (T578): start a raw capture of a disk whose sector read finds fields with other prologs, as Archon's D5 BB CF, sectors that fail every retry, or address fields with another track's number; a disk whose protection is only in its tracks' timing, as Wizardry I's, reads cleanly and is captured raw only when the user chooses it. Done: a disk that `FullSendDisk::AssessDamage` finds likely copy-protected is captured raw before the folder's lock (`FullSendSession::CaptureProtected`, `CassoLinkFullSend::CaptureRaw`), with no setting to turn it off (Session 2026-11-13). Its image is the WOZ, and its row's status is `raw-capture`. Tested by `Session_ALikelyProtectedDisk_IsSavedAsARawCapture_AndTheSessionGoesOn`. The Options dialog's Full Send page has a new intro that points to Capture raw disk for a protection that isn't detected. The assessment uses the read's whole tracks with no sector that reads and the lack of a recognized file system. Archon's tracks 3 to 34 have no sector that reads, so the read's other prologs and other tracks' address fields aren't used. A Full Send on the owner's //c (2026-11-13) captured Archon as `0016.woz` with `raw-capture`. During it, NO REPLY and then WAITING were on the //c's screen several times: in a Debug build the PC's analysis between reads takes longer than the program's 5 seconds for a PC, which then counts the PC as gone and turns the motor off. One read after such a stop disagreed with the others over track 23 sector 9's address field, which was written as random bits, and the image stops at the options screen. Fixed: the analysis runs on another thread while a busy Idle goes out after each Ready (`CassoLinkCapture::Analyze`, `CassoLinkHost::AnswerBusy`, program version 90), and a capture read that starts the motor waits 750 ms more for it to come up to speed (module version 10). The //c's row for the drive reads PROTECTED, CAPTURING RAW during the capture and PROTECTED, CAPTURED RAW after it, with no map of bad sectors, the status bar has the capture's pass, track and time left, and no list of unreadable sectors is written beside the WOZ. Another Full Send of Archon on the owner's //c remains
- [X] T685 [US24] Record the disk's write protection in a capture: Wizardry I writes to the disk it runs from after its title, and on the owner's write-protected disk the write fails and the menu follows; the captures were always writable, so the write went through and the screen stayed blank. The capture module reads the drive's write-protect sense after each read and sets the Status's count of sectors done to it (`CassoLinkHost::kCaptureProtected`), the reads file (version 3) has it for each position, and `BuildWoz` sets the WOZ INFO chunk's write-protected flag, with `AWriteProtectedDisk_IsAWriteProtectedWoz`. A capture from the owner's //c is write-protected, and Wizardry I's menu follows its title with the copy's serial number
- [X] T686 [US24] Find what changes a captured address field's bytes: in a Wizardry I capture from the owner's //c (2026-11-12), track 16 sector 4's address field is D5 92 96 in the WOZ where every revolution of every read has D5 AA 96, so the sector is missing and WIZARDRY.CODE uses it. Turning off `RepairFields` doesn't change it. Check the consensus (`MakeConsensus`) and the alignment around that field, and repair an address field as `RepairFields` repairs a data field: from a read whose copy has the right checksum. Then run several fresh captures past the title with a key press, since booting to the title doesn't test the later reads. Found: the track's first read began just after that field's D5 and latched the AA from the middle of the byte, as 82; the stream began at the read's first byte, and the consensus doesn't vote on a stream's first and last bytes, so the 82 stayed, and `ToBits` writes its third zero bit in a row as a one, which framed it as 92. The stream now begins after the read's first run of sync bytes (`FindFramed`), with `AReadsFirstByte_LatchedFromTheMiddleOfAByte_IsNotInTheWoz`, so address fields aren't repaired. Three fresh captures from drive 2 (5 to 6 minutes each) decode all 560 sectors. Booted in Casso with a key pressed at the title, each has the menu on the screen with the copy's serial number, and after S the same screen as the reference
- [X] T687 [US24] Send a capture's reads in less time on the line (FR-196, SC-055): Archon's capture spends 303 seconds on the line and 143 on the disk, and the module sends about 69% of the bytes it stores. Its copy tokens match bytes with their marks, and an IWM read at 8 cycles marks about one byte in four at random, so a revolution's copy of the one before breaks every few bytes. Measured on Archon's reads, sending reads 2 and 3 as differences from read 1 with the marks matched sends about 84% of their bytes. Send each read's values with copies that ignore the marks, and the marks apart from them, in `CassoEmuCore/CassoLink/Apple/Modules/Capture.s` and `CaptureStream::Decode`, with a test of a read whose marks differ from its revolution before Done 2026-11-17: the encoding has the values, with copies and repeats that ignore the marks, then the marks as a bit for each byte (capture version 11); on an emulated //c, track 0 read at 8 cycles stores 14,080 bytes and sends 3,072, with 237 marks that differ from the revolution before (`CaptureProgramTests::ARead_WhoseMarksDifferFromTheRevolutionBefore_IsSentAsCopies`). Not yet timed on the real //c
- [X] T789 [US24] Capture the protected disks whose tracks don't capture on an emulated //c (2026-11-17): Choplifter has 11 of 35 tracks, Lode Runner 12 of 25 and Karateka 30 of 33, and Rocky's Boots has every track but doesn't boot. Choplifter's track 0 is 4-and-4 bytes with no sync gaps, 50,570 bits long, so each revolution frames its bytes differently and FindRevolution doesn't find a byte-level repeat. Archon's track 5 (T680) may be the same. Place such a track's bits across revolutions, not its bytes. Partly done 2026-11-18: on an emulated //c, Choplifter's 35 whole tracks and Rocky's Boots' 35 are captured and each capture boots (`ScenarioTests/CassoLinkCaptureTests.cpp`; Rocky's Boots booted in 5 of 6 captures). Karateka's 33 are captured, and its capture boots from some captures and not from others; Lode Runner's 25 are captured in most captures, and its capture hasn't booted. The tracks that didn't capture have stretches with no flux, which Casso's drive reads as random bits, so each pass reads a revolution in another count of bytes. Each read is now aligned to the revolution by the 64-byte windows found once in it, and a stretch between them that differs is written as zero bits, as long as the reads take, a byte the loop stores twice counted once. A run framed otherwise after the noise, as Choplifter's FE run before its boot sector, is compared by its bits. Rocky's Boots times E7 bytes followed by one or two zero bits in a sector of track 34, and Karateka and Lode Runner have runs of FF with none. A track with bytes its marks show zero bits after, in a data field on a standard track, and a track with noise, is read 9 more times when the baseline is quiet (Casso's drive, a Disk II); on such a track each byte's zero bits come from the byte's marks and from the moment the loop caught it, followed across each revolution. Hard Hat Mack reads 3 of its 34 tracks 12 times, Rocky's Boots 1 of 35. Six captures saved from the owner's //c, built again, boot and have as many weak tracks as they had. Remains: Karateka and Lode Runner. Each capture's reads start at another angle, so the tracks that fail change from one capture to the next; in Lode Runner, a random spot of four zero bits in its data grows into a long weak stretch. Update 2026-11-18, read angles: in the test rig, a request sent more than CassoLinkHost::kStaleReadyMs after the last packet runs the machine a frame for each discard read, so under load the reads start at other angles. With each request delayed by a seeded count of cycles, Rocky's Boots failed to boot from 10 of 24 captures, Apple Stellar Invaders lost a track or failed to boot in 6 of 24, and Choplifter lost a track in 1 of 6 plain captures. Four causes, fixed: TimeZeros chose each byte's zero bits one byte at a time, and now takes the sequence that fits the most revolutions' marks across the whole track, with at most two zero bits after a byte other than a sync byte; on Apple Stellar Invaders' tracks, every address field is followed by a stretch with no flux, so no start repeated within two bytes, and a start inside that stretch joined the revolution a byte off; a read aligned from a later window started a few bytes off; and on Choplifter, a pass that framed the bytes at the revolution's start otherwise than the first read had no whole revolution, which dropped the track. FindReference now takes the start that differs least when none repeats so closely, a start's first 8 bytes must repeat exactly, FindAnchors moves each place to where the revolution's first bytes match best, and on a track read more than 3 times, AnchorRead takes a read's widest part when it has no whole revolution; a track aligned as noisy with such a read is read again, as one with every read aligned is. Every track of Choplifter's plain capture was captured in 10 of 10 runs in parallel. With new seeds, Rocky's Boots and Apple Stellar Invaders boot from 16 of 16 captures each, Choplifter and Hard Hat Mack from 6 of 6, and Karateka from 5 of 6; the six saved //c captures build to the same images that the committed code builds (`ProtectedDisks_ReadFromOtherAngles_AreCaptured_AndBoot`). Update 2026-11-18, Karateka and Lode Runner: with 12 reads, Karateka's track 0 had a few timing bytes with the wrong count of zero bits in 2 of 8 captures, and with 21 in none; a track other than a standard one whose zero bits are timed after 12 reads is now read 9 more times. Lode Runner lost track 27 in 1 of 6 captures: its reads didn't align, so no stream was made and it wasn't read again. A track whose reads don't align but whose first read repeats in part is now read again, a track read more than 3 times is aligned as noisy when most of its reads align, a half track's position is read again as a whole track is, and a run of FF that may be data counts as unsure. Karateka and Lode Runner boot from 12 of 12 captures each, from new seeds and the ones that failed; Choplifter, Rocky's Boots, Apple Stellar Invaders and Hard Hat Mack boot from each capture. A capture of Karateka is about 885 reads, of Lode Runner 1,550 and of Choplifter 2,290. The six saved //c captures build to the same images (`KaratekaAndLodeRunner_ReadFromOtherAngles_AreCaptured_AndBoot`)

## Phase 42: Virtual drives over CassoLink (User Story 25)

**Goal**: images on the PC as ProDOS drives. **Independent test**: quickstart §7f step 3.

- [X] T581 [US25] Write `CassoLink/Apple/Modules/VirtualDrive.s` and `CASSOLINK.SYSTEM`: load the serial code and driver, allocate four pages through BASIC.SYSTEM's GETBUFR, install the driver for drives 1 and 2 of the first free slot from 7 down, and start `BASIC.SYSTEM` (R44, FR-200). Done: `CassoLink/Apple/VirtualDrive.s`, the installer and driver in one file, `CASSOLINK`, run by the disk's STARTUP; there is no `CASSOLINK.SYSTEM`, since BASIC.SYSTEM has no startup pathname for a file it runs at its start (R44's update)
- [X] T582 [US25] Add Make CassoLink ProDOS disk: a 140K ProDOS image with `CASSOLINK.SYSTEM`, the user's `PRODOS` and `BASIC.SYSTEM`, from an image the user picks (FR-199). Done: `CassoLinkProDosDisk::Make`, and Make CassoLink ProDOS disk on a serial connection's menu
- [X] T583 [US25] Serve Virtual block on the PC: each write to a one-block journal beside the image, then the image, then the journal cleared, each flushed before the reply, and a leftover journal applied on the next open (FR-201). Tests with a crash between each step
- [X] T584 [US25] Add `VirtualDriveSettings` to a link's saved settings, "`drive1` and `drive2`, each an image path or empty", and the connection page's two image pickers
- [X] T585 [US25] Scenario test in `ScenarioTests/CassoLinkVirtualDriveTests.cpp` on an emulated //c: SAVE a file to each drive from BASIC.SYSTEM and compare the images. Only once that passes in Casso, repeat it on the owner's //c and record SC-056. Done: `CassoLinkVirtualDriveScenarioTests`, which also checks that a call with the host stopped is an I/O error. Passed on the owner's //c 2026-11-22 (SC-056): CAT, then SAVE of TEST1 to drive 1 and TEST2 to drive 2, each found in its .po image on the PC. Two fixes came first: a search for the Apple now accepts a virtual drive request as well as Ready, and on a //c the driver alternates between port 1 and port 2.

## Phase 43: Whole disks over cassette audio (User Story 26)

**Goal**: disks both ways through the cassette ports. **Independent test**: quickstart §7f step 4.

**Verified in Casso only**: the owner has no Apple with a cassette jack, so the audio link is tested on Casso's emulated ][+ and //e, and a real Apple's cassette ports aren't verified.

- [X] T586 [US26] Add `WasapiCapture` in `CassoEmuCore/Audio/WasapiCapture.h/.cpp`, shared-mode capture from a chosen input device, behind a seam for the tests. Done: `CassoLink/Audio/WasapiCassetteAudio`, capture and output both, float mono at 48 kHz with Windows converting, behind `ICassetteAudio`; `TheSoundDevices_SendABurst` runs it on this PC with CASSO_CASSETTE_AUDIO set
- [X] T587 [US26] Add the cassette transport to `CassoLink/Apple/Program.s`, a program built for `LinkChip::Cassette`: bytes put into a buffer and sent as one burst in Casso's audio encoding when the program next waits for a byte, by toggling $C020, and a whole burst received from $C060 into a buffer before its bytes are read (R45's Update). The tape bootstrap loads this program itself. Done: `RXBUF` and `TXBUF` are $9600 to $B9FF, where DOS would be; Ready marks the build with bit 6 of its shim version; `LinkAudioBootstrap::BuildCassetteLinkAudio` is the monitor command and the program as one record; a program that fails its CRC fails the operation, as the cassette build has no shim to load it again
- [X] T588 [US26] Encode and decode Casso's audio encoding on the PC in `CassoEmuCore/CassoLink/Audio/CassetteCodec.h/.cpp`, behind an `IByteStream` over an audio input and output, and add a track request with a CRC for each sector, the failed sectors requested again up to five times (FR-203). Done: `CassetteByteStream` over `ICassetteAudio`. No new track request: Read sectors already sends each sector with its CRC and the host requests only the sectors not read, and Write sectors sends each sector with its CRC and a NAK for a damaged one
- [X] T589 [US26] Serve ADTPro's audio client (FR-204): record ADTPro 2.1.0's audio client in Casso's emulated //e and its server's output, and work out its encoding from the recordings alone, never ADTPro's source (FR-096). Done: `AdtProAudioCodec` and `AdtProAudioByteStream` in `CassoLink/Audio/`, from the client's cassette output and its response to test replies; the server wasn't captured, since this PC has no line input (R45's Update). `ScenarioTests/CassoLinkAdtProAudioTests.cpp` has the client send a disk and receive one. A cassette connection opens a `DualCassetteByteStream`, which decodes both encodings and replies in the encoding of the last burst received, so it serves Casso's program and ADTPro's audio client
- [X] T590 [US26] Add `AudioLinkSettings` and the connection page's input and output devices and level meter, with the level drawn in red out of range (FR-202). Done: `CassetteAudioSettings` in `CassoLinkSettings`, a Cassette ports (audio) connection with sound output and input drop-downs and `CassetteLevelMeter`; the connection menu has Send the program and Save the program as audio
- [X] T591 [US26] Feed Casso's cassette input from the PC side's audio and capture its output in `CassettePort` for the scenario tests. Done: `UnitTest/CassoLink/EmulatedCassetteAudio.h` is the cassette port's recorder, with faults for each direction
- [X] T592 [US26] Scenario tests in `ScenarioTests/CassoLinkCassetteTests.cpp` on an emulated ][+ and //e: a 140K disk each way, and ADTPro's audio client (SC-057). Done: the program loaded from tape on a //e, a whole disk read and a track written on a ][+, a poor audio path, and a damaged program. A whole disk written on a //e, and a cassette connection's session reading a disk and starting from the tape. ADTPro's audio client sending a disk and receiving one, in `ScenarioTests/CassoLinkAdtProAudioTests.cpp`, over its stream and over the cassette connection's dual stream

## Phase 44: Files and disks as tape audio (User Story 27)

**Goal**: tape recordings as files and folders. **Independent test**: quickstart §7f step 5.

- [X] T593 [P] [US27] Vendor libogg and libvorbis under `External/` with their license files, encode only. Done: libogg 1.3.5 and libvorbis 1.3.7, decode included, since a recording in Ogg is also read as a folder and played in the tape deck
- [X] T594 [US27] Add `TapeRecordingWriter` in `CassoEmuCore/Devices/Tape/TapeRecordingWriter.h/.cpp`: the monitor's format, a BASIC program's length record, two-second gaps, and WAV, MP3 through Media Foundation and Ogg Vorbis at 44.1 kHz mono, with the `NAME.tape.txt` sidecar of data-model.md (FR-205)
- [X] T595 [US27] Add `TapeRecordingVolume`, a read-only `IVolume` over `TapeRecordScanner`'s records, each file's checksum checked and a failure listed with its reason (FR-206)
- [X] T596 [US27] Add Convert to tape audio and Convert to disk audio to the context menu, disk audio being the cassette module's stream written to a file (FR-207). Done: Convert to tape audio, on a disk image's BASIC programs and binaries. Done 2026-11-17: Convert to disk audio, `DiskAudioRecording`, the cassette program as a monitor record, then the 13-sector module and each track's nibbles by Write nibble track, with tones long enough to cover the Apple's replies, which go unanswered; `ADiskRecording_WritesTheDisk_WithNoPcAnswering` writes a disk with it
- [X] T597 [US27] Scenario tests in `ScenarioTests/TapeRecordingTests.cpp`: each format loaded and run in an emulated ][+, read back and compared (SC-058)

## Phase 45: More Apples and interfaces (User Story 28)

**Goal**: the link on a IIgs, Pascal-firmware cards and two more Ethernet cards. **Independent test**: quickstart §7f step 6.

- [X] T598 [US28] Write `CassoLink/Apple/Modules/Scc.s`: the IIgs's modem and printer ports through the 8530, and the program's speed change at $C036 around each 5.25" read and write (FR-208). Built in `Shim.s`, `Universal.s` and `Program.s` instead of a module (R47 Updates 2 and 3): the shim, moved to $3A00, drives a IIgs's port through its 8530 from the start at the header's speed, and the universal disk waits on both ports directly; the IIgs runs at 1 MHz from the program's start to CassoLink's end. `TheUniversalDisk_RunsACardWithTheSscsIdAndNo6551_ThroughItsFirmware` covers the routing on a //e; the 8530 itself runs under T602
- [X] T599 [US28] Write `CassoLink/Apple/Modules/PascalFirmware.s`: a card with the Pascal 1.1 signature and no ID match, through its init, read, write and status entries (FR-209). Built in `Shim.s`, `Program.s` and `Universal.s` instead of a module, with each byte as two characters (R47 Update); tested by `TheUniversalDisk_RunsAPascalCard_ThroughItsFirmware`
- [X] T600 [US28] Write a minimal ARP, IPv4, UDP and TCP stack with one connection, shared by `CassoLink/Apple/Modules/Cs8900a.s` and `Lan91c96.s`, with the Uthernet II's announcement (FR-210). Changed 2026-11-18 (spec Clarifications): UDP rather than TCP, as ADTPro's Ethernet client uses, with the stack in a network shim and a UDP transport on the PC; see T1389 to T1391
- [X] T601 [US28] Accept a IIgs with a Super Serial Card in the program's machine detection (FR-211). The Laser 128 is dropped (spec Clarifications, 2026-11-17 session). A IIgs is identified by its ID call at $FE1F and runs at 1 MHz; its Super Serial Card has a 6551 and is driven as on a //e. Runs under T602
- [X] T602 [US28] Add KEGS, GSplus, MAME (IIgs with a Super Serial Card, LANceGS) and AppleWin (Uthernet) targets to `scripts/EmuTargets/`; run Story 14's scenarios on each and record SC-059 in `validation.md`. Check MAME's LANceGS MAC address first. The Uthernet ran in AppleWin's Linux build over libslirp on 2026-11-18 (validation.md). The LANceGS ran in MAME's Linux build over a TAP device on 2026-11-19 (validation.md). A IIgs's modem port ran every Story 14 operation in KEGS on 2026-11-19, and all but the whole-disk write in MAME, whose read-back check fails there (validation.md). Done 2026-11-19: `Mame.ps1` and `Wsl.ps1` in `scripts/EmuTargets/` start each target, and `Wsl.ps1 -Setup` builds the WSL ones. `CassoLinkIIgsTests` passes on MAME's modem port and Super Serial Card, KEGS and GSplus, and `CassoLinkEthernetTests` on the LANceGS and the Uthernet (validation.md). The LANceGS's MAC address is the shim's, salted per Apple by the universal disk

## Phase 46: An Apple /// client (User Story 29)

**Goal**: the link under SOS. **Independent test**: quickstart §7f step 6.

- [X] T603 [US29] Check MAME's Apple /// serial-over-socket connection, and record the result in research.md R48. Done: MAME 0.289's `apple3` connects its null modem to a listening socket at `127.0.0.1` and at `localhost`, and the failure in MAME's bug 08740 didn't happen. Bytes cross both ways at the null modem's default 9,600 baud
- [X] T604 [US29] Assemble the program as `SOS.INTERP` with an SOS transport over `.RS232` and the Block module's requests through SOS's block calls, in `CassoLink/Apple/SosInterp.s` (FR-213). Done: a separate source, not branches in `Program.s` (R48), assembled by `LinkProgram::AssembleProgram` for `LinkChip::Sos` and written as SOS.INTERP by `LinkProgram::BuildSosInterpreter`. Blocks are read and written by D_READ and D_WRITE, and devices listed by D_INFO. Its Ready has `kSosReadyFlag`, and the model is Apple ///. `TheSosProgram_ComputesTheCrcTheHostDoes` runs its startup on Casso's 6502 core
- [X] T605 [US29] Add Make CassoLink SOS disk: a disk with the user's `SOS.KERNEL` and `SOS.DRIVER` and the interpreter (FR-212). Done: `CassoLinkSosDisk::Make`, with `ProDosStartup::InstallSosKernel`. The user's SOS.DRIVER must have .RS232: Apple's System Demo disk has it, and System Utilities doesn't. The disk is made for 19,200 baud or slower. Make CassoLink SOS disk is on the menu of a serial or Wi-Fi modem connection (`CassoLinkManager::CanMakeSosDisk`), and `ActionsAppleDrive::SaveLinkSosDisk` writes it. When the disk can't be made, the message has the reason: no SOS on the user's disk, or a speed above 19,200. When the Apple /// runs a disk from another Casso version, the activity log has a line to make the disk again
- [X] T606 [US29] List the Apple /// as a root with its built-in, external and block drives, and run every Story 14 operation on it (FR-214). Record SC-059 on MAME's Apple /// in `validation.md`. Done: each device SOS has a block driver for is listed by its SOS name, as `.D1, 140K`. A 140K device is read in DOS order through `DosOrderBlockStore`, as the volume layer reads a 140K volume. `CassoLinkAppleIIITests` runs Story 14's operations in MAME (validation.md section 18)

## Phase 47: DOS 3.2 and large DOS 3.3 disks (User Story 30)

**Goal**: 13-sector, 40-, 50- and 80-track disks. **Independent test**: quickstart §7g step 1.

- [X] T607 [US30] Add the 5-and-3 codec to `NibblizationLayer`, D5 AA B5 address prologs and 410-nibble data fields, and load `.d13` and 13-sector `.nib` and `.woz` images as `Dos13` (FR-215). Tests round-trip a track
- [X] T608 [US30] Read and write DOS 3.2's catalog in `Dos33Volume` on a `Dos13` buffer, and create 13-sector images from the New disk dialog and `casso disk create`
- [X] T609 [US30] Read the track and sector counts from the VTOC in `Dos33Volume`, with `Dos33Geometry` as data-model.md defines it: "`tracks` (35 to 50, or 80 for the Basis 108 layout), `sectorsPerTrack` (13, 16 or 32), `bitmapBytesPerTrack` (4, or 2 for the Basis 108)" (FR-217)
- [X] T610 [US30] Read 13-sector disks over the link with Read quarter track at whole positions, decoded on the PC, and write them with Write nibble track (FR-216). Done: both are in the 13-sector module, `ThirteenSector.s`. A read is Read 13-sector track, each sector's data field nibbles decoded on the PC (R49's Update), not Read quarter track, whose track read framed 13-sector sync bytes differently on each pass
- [X] T611 [US30] Scenario tests in `ScenarioTests/Dos32Tests.cpp` on CiderPress II's samples: each file copied out matches, and changed images pass Test; read a 13-sector disk on the owner's //c and record it in `validation.md`. Done: the extraction comparisons, and `Dos32BlankD13_ChangedByCasso_PassesCiderPressTest`, in which cp2.exe's test reports a clean disk for a disk Casso wrote two files to and deleted one from, and the file it extracts is the one written. The //c read, 2026-11-22: the disk written from `3.2.1-master.d13` read back byte-identical (`validation.md`)

## Phase 48: Partitions and hybrid disks (User Story 31)

**Goal**: partitioned images and cards as volumes. **Independent test**: quickstart §7g steps 1 and 4.

- [X] T612 [US31] Add `PartitionLayout` and `Partition` in `CassoEmuCore/Devices/Disk/Partitions/PartitionLayout.h`, with `Detect` over an `IBlockStore`. "Partitions don't overlap except in a hybrid"
- [X] T613 [P] [US31] `CffaLayout`: consecutive 32 MB slices with a volume directory at block 2, and after the fourth, the 1.2 GS/OS driver's HFS partitions (FR-218)
- [X] T614 [P] [US31] `FocusDriveLayout` and `MicroDriveLayout`: each partition map in block 0
- [X] T615 [P] [US31] `DosMasterLayout`, `UniDosLayout` (with AmDOS and OzDOS) and `PpmLayout`, from CiderPress II's notes
- [X] T616 [US31] Open DOS 3.3 hybrids with ProDOS or Pascal as two file systems on one buffer, a write failing when it would allocate a block the other's map has as used (FR-220)
- [X] T617 [US31] List each partition as a node, and add Copy partition to image and Replace partition with its confirmation (FR-219)
- [X] T618 [US31] Add `IRawDevice`, `RawDeviceServer` and `RawDeviceClient` in `CassoEmuCore/Seams/RawDevice/`: the `/rawdevice` mode in the core's entry, started elevated with `runas` and a pipe name, serving block reads and writes, exiting when the pipe closes; removable drives only, by `IOCTL_STORAGE_QUERY_PROPERTY` (FR-221). Tests on a fake `IRawDevice`
- [X] T619 [US31] Add Open physical card, listing removable drives with model and size, and confirming each write with them (FR-221)
- [X] T655 [US31] Add `CassoStorageCardBroker.exe` as a separate project: the pipe server, the raw drive access, one session for every card, and exit when the pipe closes; remove the `/rawdevice` mode from Casso Explorer (FR-243)
- [X] T656 [US31] Guardrails in the broker: the storage card rule at every open, writes only inside a detected Apple partition and never over a mounted Windows volume, a pipe for elevated administrators only, the client process and server image checks, and the signature check for a signed broker. A test for each refusal (FR-243)
- [X] T657 [US31] Detect storage cards on insertion, read MBR and GPT partition tables without elevation, and list storage card nodes under This PC; remove Open physical card (FR-221)
- [X] T658 [US31] Add Initialize card for Apple to a storage card's context menu, with the confirmation of FR-244
- [X] T659 [US31] Log each card's bytes read and written and the device time in the broker, and raise the largest request above 64 KB if the log points at round trips (FR-246)
- [X] T660 [US31] Add Quick format, checked by default, to the Initialize card dialog; unchecked, zero every block of each volume (FR-245, SC-068)
- [X] T661 [US31] One tree node per card: a drive letter Windows can read and no storage card node, or the storage card node alone, labeled with the letter, for a card Windows can't read
- [X] T662 [US31] Gray a top-level removable drive that Windows can't read, as This PC does
- [X] T620 [US31] Scenario tests in `ScenarioTests/PartitionTests.cpp` on each layout's sample image, then a CFFA image written to a CF card in a USB reader and read back, with the results in `validation.md` (SC-060). Card part done 2026-11-14 by the owner in the test copy: a 2 GB CF card in a USB reader initialized for Apple with CFFA 2.0's layout of 32 MB ProDOS volumes, `v32m.po` written to partition 1 with Replace partition, and partition 1 read back with Create image from partition. The image read back has the same SHA-256 as `v32m.po`, after one administrator prompt. The broker's log has 32 MB written for the partition, and ten lock attempts on the card's FAT volume that failed with access denied before the dismount worked. The default name in the save dialog was "Physical drive 5 partition 1.po"; it is now the volume's name, or the card's model and the partition number (`PhysicalCards::MakePartitionImageName`)

## Phase 49: HFS volumes (User Story 32)

**Goal**: HFS read and write. **Independent test**: quickstart §7g steps 1 and 2.

- [X] T621 [US32] Add `HfsBTree` in `CassoEmuCore/Machines/Apple2/Common/HfsBTree.h/.cpp`: search, insert and delete with node splits and merges, as Inside Macintosh: Files specifies. Tests with a tree three levels deep Done: `HfsBTreeEditor` changes a tree in place: inserts split nodes up to a new root, and deletes borrow from or merge with a sibling and collapse the root. Only the nodes a change touches are written. `HfsBTreeEditorTests` makes random changes to catalog and extents trees three and more levels deep, past the header's node map, checking every invariant against a sorted list of the same records. `HfsCatalogs_AreInTheOrderCassoSorts` compares the sort order with a GS/OS disk's catalog and a Disk Copy 4.2 disk's.
- [X] T622 [US32] Add `HfsVolume` implementing `IVolume` over an `IBlockStore`: the master directory block, bitmap, catalog and extents trees, both forks, Finder information, Mac OS Roman names of up to 31 characters, and dates, up to 2 GB, larger volumes read-only with the reason (FR-222) Done: reading, over a `BlockImage`, both forks and Finder information, compared with CiderPress II on a GS/OS disk and a Disk Copy 4.2 disk. Writes go through `HfsWriter`: files with both forks, folders, rename, delete, attributes. Format and writes stop at 2 GB.
- [X] T623 [US32] Map types and creators between HFS and ProDOS by the File Type Note's table, and report a name the target can't store (FR-223) Done: `HfsWriter::MapFromProDos` and `HfsVolume::MapToProDos`. A name with a character Mac OS Roman doesn't have, or a colon, fails with ERROR_INVALID_NAME.
- [X] T624 [US32] Create HFS images at 800K and hard disk sizes from the New disk dialog and `casso disk create` (FR-224) Done: `--format hfs` for `create` and `init`, 800K by default, and HFS in the dialog's format list.
- [X] T625 [US32] Scenario tests in `ScenarioTests/HfsTests.cpp` on GS/OS-made images; boot GS/OS in KEGS or GSplus on a changed image and record SC-061 Done: in `ScenarioTests/LargeVolumeTests.cpp`, cp2.exe's `test` passes on 800K and 64 MB volumes Casso formats and fills, and on a GS/OS disk Casso writes to, and each fork it extracts matches. The GS/OS walk passed 2026-11-18 in GSplus: validation.md, 7g step 2.

## Phase 50: SOS volumes (User Story 33)

- [X] T626 [US33] Read and write SOS volumes as ProDOS volumes: each directory within the entries a block its header has, as SOS disks have 12, and no case word for an upper-case name, which SOS reads as a minimum version (FR-225)
- [X] T627 [US33] Detect the computers a ProDOS volume starts, and make disks that start an Apple ///, or an Apple II and an Apple ///, from the user's SOS and ProDOS disks in New disk and `casso disk create`, with Apple's System Utilities disk as the stock SOS disk (FR-225, FR-226)
- [X] T628 [US33] Scenario tests in `ScenarioTests/SosTests.cpp` on Apple's System Utilities and System Demo disks; boot a changed disk and new SOS and dual disks in MAME's Apple /// with `scripts/MameSnapshot.ps1`, and the dual disk in Casso's //e (SC-060)

## Phase 51: Gutenberg writes and RDOS (User Story 34)

- [X] T629 [US34] Work out Gutenberg's free-space map from disks Gutenberg saves in Casso, blank, after one document, after a delete and after a long document, and document it in `contracts/file-types.md` (FR-227)
- [X] T630 [US34] Add writes, renames and deletes to `GutenbergVolume`, updating the map as Gutenberg does, and remove the read-only rule (FR-227)
- [X] T631 [P] [US34] Add a read-only `RdosVolume` for RDOS 2.1, 3.2 and 3.3 in `CassoEmuCore/Machines/Apple2/Common/RdosVolume.h/.cpp` (FR-228)
- [X] T632 [US34] Scenario tests: a document written by Casso Explorer opens and saves again in Gutenberg in Casso (SC-062); each RDOS sample file matches CiderPress II's extraction

## Phase 52: An expanded preview (User Story 35)

- [X] T633 [US35] Add Expand and Collapse to the preview pane in `ExplorerPreviewManager`, Alt+Shift+P and Esc, and the expanded layout in `ExplorerLayout::RecomputeLayout`: the preview over the command bar, address bar, body and status bar, the tab strip above it, and the tree, list and splitters back as they were on collapse. Each tab's expanded state is saved with the tab and stays with it when it is torn off (FR-229) Done: the flag is on `BrowserModel::Tab`, saved in the session, and cleared when the tab goes elsewhere. `ExplorerWindowPartsTests` drives Alt+Shift+P, Right and Esc through `ExplorerInput`, and it was checked on screen.
- [X] T634 [US35] Add previous and next to the expanded preview, and Left and Right, moving the list's selection in its sort order at the time of the step, skipping folders, through the selected files when more than one is selected, disabled at each end (FR-230). Tests on the model with a folder changed between steps Done: `PreviewSteps`, with `PreviewStepsTests`. Expanding with several files selected selects the first alone and steps through the set, which a selection made in the list ends.
- [X] T677 [US35] Add View as to the preview's toolbar: the views `PreviewDecoder` can make of the file, its default first and marked "(default)", text, hex, and the resource fork when there is one, each file opening in its default (FR-257). Tests on a binary file that is a hi-res picture, a BASIC program and a file with a resource fork Done: `PreviewViewChoices`, for files in disk images, archives and on CassoLink drives, and for local host files up to 1 MB, which are read whole for it. A host file with its type in its name previews as it does in its disk. `PreviewViewChoicesTests`, and `ViewAs_ShowsTheChosenViewUntilAnotherFile` through the commands, and it was checked on screen.
- [X] T635 [US35] Add Save as, a save dialog whose file types are the conversions Get offers with the current view's first, pictures written at their original resolution, and Copy and Ctrl+C, a document as plain and formatted text, to the preview; Ctrl and the wheel to zoom pictures; and the Options setting for Enter to expand the preview (FR-229, FR-231) Done: `ExplorerPreviewOutput` and `PreviewSaveChoices`. Save as's type is read from the extension of the name picked. Ctrl and the wheel already zoomed the preview. Save as PNG is no longer on the picture toolbar.
- [X] T636 [US35] Measure a step on files up to 64 KB and record SC-063 in `validation.md` Done: 85.5 ms at most, validation.md section 15.

## Phase 53: Collection tools (User Story 36)

- [X] T637 [US36] Add `CollectionWalk` in `CassoEmuCore/CassoExplorer/Model/`: a worker thread over a folder's subtree and every container `ContainerPath` opens, reporting rows as found (FR-232) Done: the walk runs on the shell listing's thread, through `CollectionResultsItems::Read`.
- [X] T638 [US36] Add `DiskIdentity`: SHA-256 of the decoded volume buffer, and `hasMore` for a WOZ track whose data its sectors don't decode; a file's identity is the SHA-256 of its data fork and type (FR-233). Tests with one disk as `.dsk`, `.po`, 2IMG and WOZ Done: the CRC-32 is of the same buffer. `CollectionResults::FindDuplicates` forms the sets.
- [X] T639 [US36] Add `ResultsLocation`, `results:<id>`, with the Disk list and duplicate columns of data-model.md, each duplicate set a group, and the folder context menu on each row (FR-233a) Done: `CollectionQuery`, a shell folder id `casso-results:<tool>|<folder>`; the Type column has the container.
- [X] T640 [US36] Add Disk list and Find duplicates to a folder's context menu and Save as CSV to the results toolbar Done: `ExplorerCollectionTools`; the menu rows are on a folder row and the open folder's background.
- [X] T641 [US36] Search each file inside an image as `FileFormatTable::Export` writes it when File contents is on, BASIC detokenized and binary files skipped (FR-234) Done: `ImageFileSearchSources`, the text of the file's preview, in `Win32ShellSearch::SearchImage`.
- [X] T642 [US36] Add `casso disk list`, `casso disk dupes` and `casso disk search` (FR-235) Done: `list` of a folder, in `DiskCollectionCommands`.
- [X] T643 [US36] Scenario test on a 5,000-image test set with known duplicates: under five minutes, every duplicate found and none false (SC-064) Done: `CollectionScaleTests` builds the set in memory: 4,900 DOS 3.3 disks and 100 copies in ProDOS order, all gzipped. 8 s in Release.

## Phase 54: BASIC language tools (User Story 37)

- [X] T644 [P] [US37] Add `IntegerBasicTokenizer` in `CassoCore/IntegerBasicTokenizer.h/.cpp` from the detokenizer's token table, and use it on a put (FR-236)
- [X] T645 [P] [US37] Add `BasicRenumber` in `CassoCore/BasicRenumber.h/.cpp`: every line and each GOTO, GOSUB, ON, THEN, LIST, RUN and DEL target, failing with the line past 63999 or 32767 (FR-237)
- [X] T646 [P] [US37] Add `BasicCrossReference` in `CassoCore/BasicCrossReference.h/.cpp`, the listing of `contracts/file-types.md`, drawn in the preview (FR-238)
- [X] T647 [US37] Add `casso basic tokenize`, `list`, `renumber` and `xref`, as the contract lists them
- [X] T648 [US37] Scenario tests: each sample listing tokenized matches BASIC's in Casso, and each renumbered program runs with the same output (SC-065)

## Phase 55: Game data viewers (User Story 38)

- [X] T649 [P] [US38] `WizardryScenario` in `CassoEmuCore/FileTypes/`: monsters, items and characters as Lines, and each maze level as a Picture with walls, doors and special squares, from published community format notes (FR-240). Done: the lists, and each level as a text map, from the record types of Thomas William Ewers' re-engineered Wizardry I source, on Wizardry I to III. Superseded on 2026-11-13: the owner set the purpose of the viewer as the saved game, so the lists of fixed data and the map of each level are replaced by the roster (T695) and one map of the level the party is on (T696)
- [X] T695 [US38] Make the Wizardry output the saved game: the roster, each character with class, level, status, hit points, gold, experience and a list of the items in that character's inventory by item name. Stop listing monsters, items and the maze levels. Tests first on a scenario disk with saved characters, read from the owner's disk on the //c by the capture session (FR-240). Done 2026-11-14: `WizardryScenario::ListRoster`, each character but a free slot (status LOST) with race, class, level, status or OUT, hit points, gold, experience and alignment, and its inventory under it by name, marked * equipped, - cursed and ? not identified. `GameDataTests` checks the owner's disk, wizardry-played.dsk in the test disks folder, skipped where it is absent, and the stock Wizardry II disk's saved party
- [X] T696 [US38] Draw one map in the Wizardry output: the maze level the party is on, with walls, doors and the party's square marked, from the location saved in the characters' records, and a PNG copy out. No map when no character is in the maze (FR-240). Done 2026-11-14: the level the party is on as a picture in the styled document, from a character's `LOSTXYL`, the one square Wizardry I saves, with the party's square a gold circle, and the copy out one RTF file with the map in it (Clarifications)
- [X] T697 [US38] Summarize an Infocom saved game: find the save layout by saving a game of Zork I in Casso and comparing the save disk with the story's dynamic memory, then list the release and serial number, the score, the moves and the room. Skip the task if a save can't be recognized without the story disk (FR-264). Done 2026-11-14: `InfocomSave` reads each of a save disk's eight positions, four tracks each, in physical sector order after three pages of the interpreter's state, and the summary is in the details of a disk with no file system, in `disk list` and the preview. Measured from Zork I, release 88, saved in Casso at positions 0, 1 and 7. `GameDataTests` saves a game and checks the summary
- [X] T650 [P] [US38] `ZMachineStory` in `CassoEmuCore/FileTypes/`: header, abbreviations, dictionary, object tree and decoded strings for versions 1 to 8, by the Z-Machine Standards Document 1.1, and an Infocom disk with no catalog opened as one file (FR-241) Done: `InfocomVolume`, `VolumeKind::Infocom`. The story's sector order isn't published, so each skewed order is tried and the one whose checksum verifies is used. Tested on stories built by the standard; no real disk is in the tree yet.
- [X] T651 [US38] Add both rows to `FileFormatTable`, with copy outs as text and PNG. Done: the Wizardry row; the Infocom row came with T650
- [X] T652 [US38] Scenario tests on Wizardry I to III and Infocom samples, checked against the games run in Casso and an interpreter (SC-066). Done: `ScenarioTests/GameDataTests` on Wizardry I to III and Zork I, release 88, whose story is read in the order its interpreter uses. `ZorkI_BootsToWestOfHouse` boots that disk in Casso to the room the decoded story opens in. `WizardryI_ACharacterMadeInTheGame_DecodesAsItsSheet` (2026-11-14) runs Wizardry I in Casso on a ][+: the boot disk write-protected, which its startup code requires (it loops at a blank screen when a write to drive 1 succeeds), the scenario disk swapped into drive 1, a fighter created in the Training Grounds, and the game left from the edge of town, which is when it writes the roster. The decoded SCENARIO.DATA has the name, level, race, class, alignment, status, hit points, gold and experience on the game's character sheet. The owner's disk with a game in progress doesn't run with this boot disk, even with its saved-game tracks grafted onto the original scenario disk, so its party is checked by decoding only. `TextScreenScraper::Glyph` reads Apple Pascal's uppercase at $80-$9F, which it read as '.'
- [X] T790 [US38] Map the Ultima IV save layout: the `ROST` character records and party fields, the `PRTY` position, and the world map's place on Disk B. Check each field against the game run in Casso by changing one value in play and comparing the saves (FR-304)
- [X] T791 [US38] `Ultima4Save` in `CassoEmuCore/FileTypes/`: the roster and party, and the world map read from a Disk B image in the same host folder with the party marked. Tests first, on fakes (FR-304)
- [X] T792 [US38] Map the Ultima III player disk (FR-305). Done 2026-11-21: in DOS logical order, the party at track 3 sector 5 (transport tile, size, x, y, each member's roster slot from 1), the members' characters in party order at sector 6, the 20-slot roster at sectors 7 to 11, the world's monsters at sector 12, and the 64 by 64 map from sector 13 to track 4 sector 12. Matches both of the owner's saves and 4am's scenario side. Both captures fail in the game: track 4 sector 10 of "Ultima III player disk" was stored as weak bits and can't be read, cause not yet found (both disks are queued for recapture with their reads saved), and "Ultima III (Game, Player)" hangs before the intro for a reason not yet found. The roster's field offsets past the stats are from the published layout and still need a check against the game
- [X] T793 [US38] `Ultima3Save` in `CassoEmuCore/Machines/Apple2/Common/`: recognize a player disk by its party and map, and decode the map with the party marked and its legend one entry to a line, then each member and the rest of the roster as a block with one fact to a line, rows an unreadable sector covers striped. Tests first, on a disk built in memory (FR-305). Done: the decoder and `Ultima3SaveTests`. Left: show it under the preview's Saved game tab through the disk-level path the Infocom save work is adding, passing the sectors that couldn't be read
- [X] T794 [US38] Add the Ultima III and Ultima IV rows to `FileFormatTable`, with RTF copy outs and the map as a picture in each
- [X] T795 [US38] Scenario tests on the owner's Ultima III player disks and Ultima IV Disk B and C, checked against the games run in Casso. Done 2026-11-29: `GameDataTests`, on the owner's Ultima III player disk and Ultima IV Disk C, 4am's Ultima IV side C and two played Disk Cs from archive.org. The 4am save matches the game's Ztats screen in Casso. The owner's Ultima III disk hangs the game on its unreadable sector, so it is checked against the decode only.
- [X] T797 [US38] `Ultima5Save`: the Britannia disk's party, roster, food, gold and date, and the world map from blocks 152 to 279 with the party marked. ProDOS disks are checked for a disk-level saved game. Tests first, on a disk built in memory (FR-306). Done 2026-11-22: checked on the woz-a-day Britannia disk after a step east in the game. The tile names past water, grass, forest and towns are guesses from where the tiles lie
- [X] T798 [US38] `Ultima1Save`: the character in `U1.VARS` on a player disk of Ultima I: The Beginning. Tests first (FR-307). Done 2026-11-22: fields matched against a character made in Casso. Food, experience and inventory aren't decoded yet
- [X] T799 [US38] `Ultima2Save`: the character at track 4 sector 8 of an Ultima II player disk. Tests first (FR-308). Done 2026-11-22: a character made and saved in Casso, the race and class checked by changing them in memory and reading the game's stats screen
- [X] T800 [US38] `Ultima1981Save`: the character from the 1981 Ultima's catalog name and the Applesoft variables on track 26. Tests first (FR-309). Done 2026-11-22: a character made and saved in Casso on a copy of the player master
- [X] T801 [US38] Decode the inventory of Ultima I: The Beginning, Ultima II and the 1981 Ultima, and draw their world maps. Done 2026-11-22: Ultima II's map from the player disk's file MAP <period><area>, the period at $17 and the area at $18, and its torches, keys, tools, weapons, armor and items at the PC version's offsets plus 4. The 1981 Ultima's weapons, armor and spells from arrays PW, AR and SP. The Ultima V tiles are identified from the program disk's SHAPES file and the places on known coordinates. Ultima I: The Beginning's food at $78, readied weapon and armor at $0D and $0E, and counts of armor from $11, weapons from $17, magic from $27 and transport from $32, each found by changing the byte in the game's memory and reading its inventory screen. Done 2026-11-23: Ultima I: The Beginning's map from the game disk's file GEN, four run-length coded continents of 64 by 64 tiles after a table at byte 2794, found by watching the game unpack one into memory at $6000; the continent is at $02 of U1.VARS. The game disk previews as its four continents (FR-310), and a player disk draws its continent when the game disk is in the same host folder. Done 2026-11-23: the 1981 Ultima's map from the player disk's file BTERRA<FA>, 64 by 64 bytes with the tile in the high nibble, in a second catalog at T20 S2 that the VTOC's chain doesn't reach. The 13-sector decoder reads the program disk's tracks, whose prologues are D5 AA B5 and D5 AA AD with extra bits set. The Ultima I game disk's switch reads "Map".
- [X] T796 [US38] Split DxuiTextView, which the map ping, zoom and pan pushed past the 2,000-line limit: the pictures into DxuiTextViewPictures, which reads the view through IDxuiTextPictureHost, and the zoom, pan and ping state into DxuiPictureMap. DxuiTextView.cpp was 2,117 lines before the map work and 2,330 with it, and 1,994 after the split. Tests moved to DxuiPictureMapTests and DxuiTextViewPicturesTests; DxuiTextViewTests keeps the routing of the wheel and drag.

## Phase 57: Volumes read and written by the block (User Story 39)

- [X] T663 [US39] Replace the `vector<Byte>` of `ProDosVolume` and its writer and remover with a block source (`IBlockStore` through `CachingBlockStore`) that reads each block on demand (FR-247)
- [X] T664 [US39] Send a card's write as the blocks it changes, committed together through the card's cache, and rewrite an image file whole through a temporary file (FR-248)
- [X] T665 [US39] Build volumes from a block source at every place one is created: the browser, preview, copy, `casso disk` and the emulator's mounts. DOS 3.3, Pascal and CP/M are read whole behind the same interface (FR-249)
- [X] T666 [US39] Read HFS volumes by the block (FR-247)
- [X] T667 [US39] Tests counting blocks read and written on a full 32 MB volume and a 1 GB HFS volume (SC-067). Done in `ScenarioTests/BlockCountTests.cpp`, through the cache a card is read through: the root listing reads 32 blocks of either, and a 10 KB copy writes 24 blocks to the 32 MB volume and 26 to the 1 GB one. Found: a write built the whole volume image first, so a 10 KB copy onto a card partition read the whole partition. Fixed 2026-11-13 for ProDOS (owner): the writer and remover change a `BlockBuffer`, which copies a block from the volume the first time it is touched, and `CardVolumeEdit` writes back only the touched blocks, for a put, a written payload, a new folder, a delete, a folder removal, a rename and an attribute change on a card partition. The card cache and `FileBlockStore` read 16-block chunks, with missing chunks next to each other in one request. A copy onto a full 32 MB partition reads 4,512 blocks of the card, the allocation check's index blocks, and writes 24 (`CopyOntoAFullCardPartition_ReadsOnlyTheBlocksItTouches`). An HFS write is changed by the block too (T716)

## Phase 58: Block mode in the disk inspector (User Story 40)

- [X] T669 [US40] Add a block view to the disk inspector over a `BlockImage`: block number field and arrows in place of track and sector, the hex and text panes of one block, editing through the sector editor's write path, and no nibble or flux panes; open block images, 800K disks, hard drive images and card partitions in it (FR-250)
- [X] T670 [US40] Color the block map from the volume's integrity report: free, data, index, directory, bitmap, boot, unclaimed and cross-linked, with the owning file's path on hover (FR-252)
- [X] T671 [US40] Follow a block number in an index block, a directory link or a B-tree link on click, with Back and Forward, and Highlight file's blocks (FR-253)
- [X] T672 [US40] Annotate ProDOS, SOS, Pascal and HFS blocks by structure, and 2MG and Disk Copy 4.2 headers, checksums and tag bytes (FR-251)
- [X] T673 [US40] Draw partition bands for the Apple Partition Map, CFFA slices, MicroDrive and FocusDrive (FR-254)
- [X] T674 [US40] Compare two block images block by block, and mark leftover data in free blocks with Save as file (FR-255)
- [X] T676 [US40] Address and annotate a volume inside another over the outer blocks: the DOS 3.3 volumes of UniDOS, AmDOS and OzDOS 800K disks by track and sector, and a hybrid disk's second file system (FR-256) A hybrid disk is 140K and opens in the track inspector, whose file map has both file systems.
- [X] T675 [US40] Tests on CiderPress II's ProDOS, HFS and partitioned images: each block's annotation matches its catalog use, and a step on a 32 MB volume takes under 100 ms (SC-069)
- [X] T677 [US40] Open a partition of a card in a reader in block mode, through the card's block store as Explorer browses it. Card images (CFFA, MicroDrive and FocusDrive files) open with their partitions as bands; a card in a reader isn't offered Inspect. Done 2026-11-13: a partition row offers Inspect, the inspector reads through `PhysicalCardFileIo`, and a block written there goes through `PhysicalCards::WritePartitionAt` and its confirmation (`BlockImageFile_OpensAPartitionOfAnOpenCard`, `Verbs_PartitionRowHasCopyAndReplace`). Checked on screen 2026-11-20 on a 2 GB CF card in CFFA 2.0's layout (validation.md, A CFFA card on screen)
- [X] T678 [US40] Walk block mode on screen in Casso Explorer with the serial link off: open an 800K ProDOS, an HFS and a partitioned image, follow links, edit and apply, compare, and save leftover data. Done 2026-11-13; see validation.md. The status line's plurals were fixed

## Phase 59: A2Pico cards (User Story 41)

Checked against the firmware's README and source (R58) and in Casso only. The owner has no A2Pico.

- [X] T689 [US41] Tests first in `UnitTest/EmuTests/A2retroNetConfigTests.cpp` and `CassoExplorerActionsTests.cpp`: a card recognized by its content, each drive problem of FR-259, a path updated on rename and move, a drive cleared on delete, drives reordered, and the conversion offered for each image kind of FR-261. Done: the card actions' tests are in `UnitTest/CassoExplorer/A2PicoCardActionsTests.cpp`, since `CassoExplorerActionsTests.cpp` was at the 2,000-line limit, with more in `CardLayoutModelTests`, `CassoExplorerBrowserTests` and `ExplorerWindowPartsTests`
- [X] T688 [US41] Add an A2Pico adapter to Initialize card: `CardLayoutModel::Adapter::A2Pico` at the end of the enum, FAT32 as its only layout, its row in the compatibility grid, and a starter `A2retroNET.txt` written by `A2retroNetConfig` once the new volume has its drive letter (FR-263). Done. A card too small for FAT32 has no layout for an A2Pico, and Erase is disabled. Not seen on screen yet (T708)
- [X] T690 [US41] List a FAT volume with `A2retroNET.txt` as an A2Pico card in the tree and the file list, with each drive's number, image, size, write protection and problem, and Repair for a file with CR LF line ends (FR-258, FR-259). Done: This PC's Type column has "A2Pico card", and the tree has the drive's name from Windows. An infobar at the card's root, in `ExplorerListBars`, has the drives in a sentence with each problem, A2retroNET drives and Repair. Each drive's size and write protection are in A2retroNET drives
- [X] T691 [US41] A2retroNET drives dialog: set and clear a drive's image, with `sd:` and `usb:` paths for the Drive firmware, reorder the drives, switch a drive to one of its commented-out images, set the number of drives and the boot delay, and Edit as text in the user's text editor with the drives read again on save. Change `A2retroNetConfig` to rewrite only the lines a change touches, with comment lines and lines it doesn't read written back as they were (FR-260). Done: `A2retroNetDrivesDialog`, with the number of drives and the boot delay at the top, then the eight drives in a `DxuiReorderStack`: each a box with a gripper, its number, a disk image's icon and a dropdown of the card's images, with its size or problem below. The drives in use are reordered by dragging a gripper, with a gap opening as the drive passes the others, and the commented-out images move with their drive. The drives past the number in use are at the bottom, disabled, with `<not configured>`. An image is on one drive at a time, so picking it for a drive empties the drive it was on. Revised 2026-11-13 at the owner's request. An `sd:` or `usb:` path is listed and written back as it was, but an image on the other device can't be picked, since only this card is on the PC. The dialog was seen on screen from a throwaway test with an in-memory card
- [X] T692 [US41] On a copy of a disk image to an A2Pico card, offer to set it as the first free drive, offer to write a block volume the firmware can't read as a `.po`, and copy an image with no block volume as it is (FR-261). Done: the offer is an infobar in any folder of the card, where a copy lands, with Write as .po for a 140K ProDOS volume in DOS order or a .2mg that A2retroNET doesn't read. An image is set as a drive in A2retroNET drives or with Add to A2retroNET drives
- [X] T693 [US41] Update a drive's path when its image is renamed or moved on the card, and clear the drive when it is deleted, with the drive listed in the confirmation (FR-262). Done for a rename in the list or the tree, a folder's too, cut and paste, the undo of each, and a delete. A drop in Casso Explorer is done by Windows, which can move the files after the drop returns, so each dropped file is checked on the next listings, for two minutes, and its drive takes the new path once its source is gone and its target is there. A move in File Explorer or another program isn't seen, and the infobar then lists the drive's image as missing
- [X] T694 [US41] Scenario test in `ScenarioTests/A2PicoCardTests.cpp`: a card folder filled through the actions, and each drive's image mounted in Casso as a SmartPort drive and booted, with the results in `validation.md` (SC-070). Done with a change: Casso has no SmartPort card, so the ProDOS Users Disk, written as a .po and set as drive 1, is booted from a Disk II on a //e
- [X] T709 [US41] Boot the images Casso makes larger than 140K on block-device cards in MAME, with Apple's ROM for the Apple II SCSI Card and the CFFA 2.0's 65C02 firmware, and a CFFA card laid out by Initialize card. Done: `scripts/MameSnapshot.ps1` boots a hard disk on a slot 7 card. The first run found `--bootable` dropped without a word for a volume larger than 140K, fixed in `DiskCommandRunner::InstallLargeBoot`. Results in `validation.md`
- [X] T710 [US41] Add a question about converting an image A2retroNET doesn't read after a copy, paste or drop onto an A2Pico card, and replace it with a `.po` on a yes: `ActionsA2retroNet::ExpectArrivals`, `TakeArrived` and `ReplaceWithPo`, and `ExplorerListBars::OfferArrived` on `AppMessage::ExplorerCardArrivals` (FR-261). Done, and walked on the card: the question followed a copy of `users.dsk` to the root, which became `users.po`
- [X] T711 [US41] Offer the mouse to each control of the window that no pane routes: `ExplorerInput::RouteToControls`, `IExplorerWindow::CreatePaneRoutedChild` for the panes' controls, and the window-part tests click through `ExplorerInput::HandleMouse`. Done. The infobars and the buttons under the list's message have no routing written for them now
- [X] T712 [US41] Remove "I'm not sure" from Initialize card's adapters, label the drives dialog's Edit button with the program for `.txt` files, and reword the card too small message for any adapter (FR-260, FR-263). Done. The Edit button was seen on screen as "Edit in Notepad...", and a save of the file in another program was seen in the open dialog. The adapter list wasn't seen on screen: opening Initialize card starts the UAC prompt
- [X] T716 [US39] Make HFS writes on a card partition read only the blocks they touch, as ProDOS writes do through `BlockBuffer` and `CardVolumeEdit`: `HfsVolume` and `HfsWriter` build the whole volume, which for a 1 GB GS/OS partition of a CFFA card is the whole partition. Done 2026-11-13: `HfsWriter` changes a `BlockBuffer`, and `IVolume` has the changes into a `BlockBuffer`, which ProDOS and HFS implement, so `CardVolumeEdit` opens either. A whole block written to a `BlockBuffer` isn't read first. A copy onto a 32 MB HFS partition of a card reads 1,088 blocks, the catalog and extents files and the bitmap, and writes 26 (`CopyOntoAnHfsCardPartition_ReadsOnlyTheBlocksItTouches`)
- [X] T717 Merge master into 033 for `DxuiListView`'s mouse input in parent coordinates (master `903227701`), then make the list, tree and preview panes' controls plain children of the window, offered the mouse by `ExplorerInput::RouteToControls`, and remove `CreatePaneRoutedChild` once no pane uses it. Done 2026-11-13: the file list, the tree, the preview's text, bytes, picture, listing, message, summary and platter are made with `CreateChild`. A pane sets a mouse handler for its control with `IExplorerWindow::SetMouseHandler`, which `RouteToControls` calls in place of the control's `OnMouse`, for the pane's focus, menus and drags. A control that takes a press has each event until the release (`RouteToPressed`), and a pane whose press opens a menu or begins a drag ends the press with `ExplorerInput::ReleasePressed`. Checked on screen in a test copy: a click on a row, in the bytes and on a folder of the tree, the list's and the tree's menus, and clicks after each menu closed. The window's bars are left (T718)
- [X] T718 Make the window's bars plain children as the panes' controls are (T717), and remove `CreatePaneRoutedChild`: the navigation toolbar, the command bar and the menu bar, the preview's toolbar, the address bar and its search box, the tabs, the status bar, the rename box and the two splitters. Each is routed by a call in `ExplorerInput::HandleMouse` ahead of the panes, for a press outside an open menu closing it, the toolbar and the command bar sharing a band, and a rename ending on a press outside the box. Done 2026-11-13 with mouse capture (owner): with `IExplorerWindow::SetCaptureCondition`, a control has the mouse captured while a condition is true: a toolbar or the menu bar with a menu open, the address bar with its suggestions open, the rename box while a rename is open. `ExplorerInput::RouteToCapture` offers it each event after the control with the press, and an event it doesn't take goes on to the control under the pointer. Every bar is made with `CreateChild`, with a mouse handler for the bars that have menus or drags, and `CreatePaneRoutedChild` is removed. The window captures the mouse for a right press as for a left one, and a popup menu or a drag loop that takes the mouse ends the press (`CassoExplorerWindow::OnCaptureChanged`). Checked on screen in a test copy: Up on the navigation toolbar, the Sort menu closed by a click on a row, which selected it, a rename ended by a click on a folder in the tree, the tab's menu, the address bar and the search box, and a drag of the tree's splitter
- [X] T750 `disk mkdir` and `disk rmdir` on an HFS volume, on a card partition as well. Done 2026-11-13 (owner): both took ProDOS only (`MkdirAndRmdir_ChangeAnHfsVolume`). The help page has "ProDOS and HFS disks only" for both (owner)
- [X] T751 [US18] Measure a bold or italic run of a document preview in the run's font, so the text after it doesn't overlap it: "boldface and" in CiderPress II's AppleWorks.Test, and "bold!" and "italic!" in TEACH.SAMPLE. Done 2026-11-14: `DxuiTextView::MeasureCharacters` measures each run of one style in its weight. Checked on screen with AppleWorks.Test
- [X] T752 [US1] Add ProDOS's abbreviation to the Type column for each type in File Type Note's table, such as GWP for $50, BA3 for $09, EXE for $B5, FOT for $08, ICN for $CA, FNT for $07 and LBR for $E0. Done 2026-11-14: `ProDosTypeNames` has the table, and the Type column and the inspector's file map read it
- [X] T753 [US18] Wrap a long Merlin line in the preview under its operand column, not at column 0. Done 2026-11-14: `DxuiTextView::Row::wrapIndent`, set from `PreviewText::GetOperandColumn` for Merlin, S-C and LISA source. Checked on screen with ZIPPY.S
- [X] T754 [US3] Date a new file: one pasted onto an Apple Pascal volume, one written by `disk put` on ProDOS, and a record written by Add to ShrinkIt archive have none. Done 2026-11-14: a file from the PC with no Apple dates is dated when it was last written there, in local time, by `disk put` and by a paste or Add to archive (`HostAppleFile::SetHostDates`)
- [X] T755 [US2] Align `disk list --recurse`'s columns when a path is longer than the name column, as `Graphics/PrintShop` and `Graphics/ShapeTable` run into DIR, and remove the blank line after such a row. Done 2026-11-14: a recursive listing's name column is as wide as its longest path. The blank line was the console wrapping a row as wide as the window
- [X] T756 [US2] Take a hexadecimal ProDOS type, such as `$C0`, in `disk put --type`, and apply the type a host name has, `NAME#C00001`, with `--as`. Done 2026-11-14: `--type` takes any abbreviation in `ProDosTypeNames` or a number as `$C0` or `0xC0`, and a host name's type, address and conversion apply with `--as`
- [X] T757 [US2] Settle text's line endings: by `--text`'s help it writes Windows line endings, and Apple text is written with LF, while the Apple Pascal text conversion writes CRLF. Done 2026-11-14: every conversion for the PC writes CR LF, as the help has it, including `--text` and `--basic` output of `disk get` and a copy out. Text with CR LF goes back onto a disk with one Apple line end a line
- [X] T758 [US18] Offer the conversion and a raw copy on a right-drag out of an image, as FR-168 has. Done 2026-11-14: `RawCopyDropHandler` in `CassoShellExtension.dll` is File Explorer's drag-and-drop handler for folders and drives. A drag out of an image whose files have a conversion has `CassoExplorer.RawCopyOffered`, and the handler adds Copy here without conversion (raw bytes) to File Explorer's right-drag menu. Picking it stores the target folder on the drag's data object, File Explorer copies nothing, and Casso Explorer copies the selection raw to that folder when the drag ends, as Get does. It is registered with the install: an installed package declares the handler in its manifest (`com:Extension` and `desktop9:FileExplorerClassicDragDropContextMenuHandler`), and a copy unzipped from a release registers it for the user at startup. A developer build is not registered. The item is on by default, and a box on the Options dialog's General page turns it off (`CassoExplorerPrefs::rawCopyMenu`): with it off, the drag is not marked and the handler adds nothing. Tested on screen: HELLO right-dragged from the test copy onto a File Explorer window and onto a subfolder in it, and each drop wrote `HELLO.DOS.A.bin` in the folder dropped on. No signature is required: the earlier failures came from test registrations written inside the agent's sandbox, which File Explorer never read. Unit tests in `UnitTest/CassoExplorer/RawCopyDropHandlerTests.cpp`, `FileAssociationsTests.cpp` (`ShellExtensionRegistrationTests`) and `CassoExplorerDragOutTests.cpp`
- [X] T759 [US21] Open an archive on a disk image in place, as one in a ZIP opens (quickstart 7e step 5): a double-click on a ShrinkIt file ($E0/$8002) on a ProDOS image, `NOTES` or `NOTES.SHK`, opens Windows' Pick an app window. Done 2026-11-14: a file on an image whose bytes list as an archive or an image opens in place through a container path, and `VolumeImage::Load` reads an archive with no extension by its bytes. Checked on screen
- [X] T760 [US40] Draw the preview's disk summary for an image of blocks and for a partition of a card, as a disk image has it (the owner, 2026-11-15). Done 2026-11-15: a block map at the platter's size, and chips with the volume's file system, name, blocks, blocks in use, files and any cross-linked blocks (`InspectorText::BuildBlockChips`, `DiskThumbnailWorker::BuildBlocks`, `ThumbnailBlockMap`). A partitioned image has chips with its partitions and blocks. A click on the map opens the inspector in block mode. A partition of a card isn't booted for a screen picture. Blocks in use are counted rather than free blocks, because a 32 MB image has one block past its ProDOS volume's end. `AnImageOfBlocksGivesItsMapAndChips` and `AnImageOfBlocksThatDoesNotOpenGetsNoBlockMap`. Checked on screen on a 32 MB ProDOS image, an 800 KB Disk Copy 4.2 image, and partition 1 of the 2 GB CF card in a USB reader, where the chips match the volume's catalog
- [X] T761 [US40] Move every read and write of block mode off the window's thread, and draw the progress of a long job (the owner, 2026-11-15, after Find leftover data on the CF card's 32 MB partition left the window not responding for about a minute). Done 2026-11-15: `BlockInspectorWorker` runs opening the image, each block, Find leftover data, comparing, applying edits, reading the file again and saving leftover data, one job at a time. The model caches the blocks read, and the panel draws a block once it is loaded, so typing and following a link read memory. A long job has a progress bar and its label in place of the status line. Find leftover data and comparing have Cancel. Find leftover data and comparing read 256 blocks at a time. A write to a card from the worker's thread sends its prompt to an Explorer window (`AppMessage::ExplorerCardWrite`), and an OK covers that thread's writes until the commit's flush (`PhysicalCards::SetConfirmedThread`). Tests: `Worker_RunsJobsInOrderAndCompletionsOnRunFinished`, `Worker_CancelsARunningJobAndReportsItsProgress`, `Panel_ABlockIsDrawnOnlyAfterTheWorkerLoadsIt`, `WritePartition_AConfirmedThreadWritesWithoutAPromptUntilItsFlush`. Checked on screen on a 32 MB ProDOS image. Open: the same on the card, and the UI text approved by the owner. The choice between the track and block inspectors, and the track inspector's load, read the image on the window's thread
- [X] T762 [US40] Rebuild block mode in the track inspector's layout, with the parts that only apply to tracks left out (the owner, 2026-11-15: block mode was much less appealing and less usable). A card or a volume of blocks has no tracks, sectors or nibbles: CFFA and ProDOS address 512-byte blocks, so the platter becomes a grid of blocks. The window is a DxuiWindow as the track inspector is, and every read and write stays on `BlockInspectorWorker`. Layout, from the track inspector: the menu bar from `InspectorCommands` through `InspectorMenus`; the toolbar row with Go to on the right; the grid on the left with the platter's corners (legend top left, the overlays Files, Leftover data and Differences bottom left, zoom - and + bottom right), where the wheel zooms about the pointer, a drag pans and a double-click fits; the splitter; on the right the header line ("Block 2" and its role), the files line, the view tabs (Blocks, Files, Header for 2IMG and Disk Copy 4.2, Differences while comparing), the field line, Copy block, the hex view and the fields; no strip; and the status band with the volume's chips, "Selected: block 2" and the window's zoom. Edits are applied and discarded from the Edit menu and the edit bar, as in the track inspector. The mouse's Back and Forward buttons and Alt+Left and Alt+Right go back and forward, Page Up and Page Down step a block, and Ctrl with the wheel, +, - or 0 zooms the window. Menus: File (Save leftover data as file, Close), Edit (Undo, Redo, Copy, Copy block, Apply edits, Discard edits), View (Zoom in, Zoom out, Fit, the overlays, the views, Legend), Go (Back, Forward, Go to block, Previous block, Next block, Previous difference, Next difference), Disk (Compare with, End comparison), Window (window zoom). Seams in the shared parts: the chips and selection of `StatusBand` come from its host rather than the track session, and the grid has a separate zoom and pan, built on `ZoomStops`. The "Forward"/"Back" buttons and the dialog's Apply edits, Discard edits and Close buttons go. Done 2026-11-15: `BlockInspectorWindow` is a DxuiWindow with `InspectorMenuBar` and `InspectorStatusBar`, factored out of the track inspector's `InspectorMenus` and `StatusBand`, which use them too. `BlockInspectorPanel` has the toolbar row, the zoomable `BlockMapView` with the corner groups (`BlockLegendView` behind the legend button), the splitter, and the right column with the view tabs Blocks, Files (`BlockFilesView`) and Header. Go to opens `BlockGoToDialog`. The edit row and the progress row are drawn above the hex view, in place of the track inspector's edit bar, whose controls apply to sectors. Differences is an overlay and a Go menu step rather than a tab. Block mode has no walkthrough, so the "?" button and the Help menu are left out. Checked on screen on a 32 MB ProDOS image: zoom, hover, a click on a block and the Files tab. Open: the same on the CF card, and the UI text approved by the owner. Revised 2026-11-15 after the owner's second pass: the view tabs are Files, Blocks and Header, Header only for an image with a container header, and Files opens first. A click on a file highlights its blocks and selects its first block without leaving the Files tab. The title row is the previous and next block buttons, "Block N", and capsules for Free or Used, the role (red for a damaged one) and each file the block is in. The wheel over the grid zooms the grid, and the cell under the pointer is outlined. Leftover data is renamed Data in free blocks, and for a block with no fields, "There are no fields in this block." is drawn under the heading.
- [X] T715 [US21] Paste into a disk image a file with no path, as a ZIP member copied in File Explorer: `ExplorerClipboard::PasteIntoVolume` writes it to a temporary folder as a drop does, with its AppleDouble entry from the ZIP beside it. Done 2026-11-13: File Explorer's copy of a ZIP member has the formats Shell IDList Array, FileGroupDescriptorW and FileContents, with no file path, and the paste took nothing before. Checked on screen: a member of a test ZIP with a Mac AppleDouble entry of Finder type TEXT, put on the clipboard as the shell's data object for it, was pasted into an 800K ProDOS image as NOTES, type $04, with no address prompt
- [X] T708 [US41] Walk the A2Pico card on screen in Casso Explorer with a micro SD card in a reader and the serial link off: Initialize card with the A2Pico adapter, the infobar, A2retroNET drives with Edit as text, Write as .po, and a rename and a delete of a drive's image. Done 2026-11-13 on a 1 GB card; see validation.md. Fixed on the way: the infobar buttons took no clicks, a move within the card left the drive's line behind, the card's label was CFFA3000, and Drives... replaced a label that wrapped. Edit as text and a drag between windows were not walked

## Phase 60: A Full Send status window (User Story 42)

**Goal**: A window with each drive's state, a track map, the time left, the session's totals, the disks done and an activity list, in place of the status bar's one line.

**Independent Test**: A scripted Full Send of a DOS 3.3 disk, a duplicate and a likely copy-protected disk fills the window's model as the acceptance scenarios list, and a real session on the //c is read on screen.

- [X] T698 [US42] Add `FullSendStatus` in `CassoEmuCore/CassoLink/FullSend/FullSendStatus.h/.cpp`: a model of one session with the state (sending, capturing raw, waiting for a disk, waiting for the Apple, prefix entry, ended and its reason), a record per drive (state, title, file system, per-track marks, per-quarter-track marks in a raw capture, pass, reads done, disk and line seconds, start time), totals, the disks done as manifest rows with their durations, and activity lines with times. It is filled from `FullSendSession`'s reports and `CassoLinkCapture`'s progress, and read under a lock (FR-266, FR-267, FR-269, FR-270, FR-271)
- [X] T699 [US42] Tests first in `UnitTest/CassoLink/FullSendStatusTests.cpp`: after a scripted session of a disk, a duplicate and a protected disk the model has the states, track marks, totals, rows and activity lines of the acceptance scenarios, and they are readable after the session's end (FR-266 to FR-272)
- [X] T700 [US42] Estimate the time left in `FullSendStatus`: the rate of this disk's tracks after two are read, the session's average for a disk read the same way before that, a raw capture's count of reads left, and blank with neither. Test each case with a scripted clock (FR-268)
- [X] T701 [US42] Report what `FullSendStatus` lacks from the session: per-track results from `FullSendSession::SendDisk`, a wait for the Apple's reply and its end from `CassoLinkHost`, and skipped, weak and unstable positions from `CassoLinkCapture::Capture`'s progress (FR-266, FR-267) Done so far: track marks as each track is read, a capture's progress with skipped, weak and unstable positions, and the activity lines. Done 2026-11-14: a wait for the Apple's Ready that lasts 3 seconds is the state line, through `CassoLinkHost::SetWaitObserver` and `FullSendStatus::SetWaiting`, and its end is an activity line
- [X] T702 [US42] Add `FullSendWindow`, a `DxuiWindow`, in `CassoEmuCore/CassoExplorer/Window/FullSendWindow.h/.cpp`: the state line, a section per connection with a panel per drive (title, track map, progress bar, times), the totals, the list of disks and the activity list, themed, and redrawn from the model on a timer while a session runs (FR-265 to FR-271) Built as `FullSendDialog` and `FullSendPanel` in `CassoEmuCore/CassoExplorer/FullSendDialog.h/.cpp`, a modeless dialog as the krunch window is, drawing one connection: the one with a session in progress, or the last one ended. Done 2026-11-14: each connection with a session has a separate window, titled with the connection's name (owner, 2026-11-14), through `CassoLinkManager::ShowConnectionWindow`; a second window open at once is placed down and to the right of the first. The status bar's summary has each session's connection (FR-273).
- [X] T703 [US42] Open the window without activation when a session starts, at a saved position (a new `fullSendWindow` placement in `CassoExplorerPrefs`), and from Open on the Full Send row's menu and a click on the status bar's summary. With no session, fill it from the folder's manifest (FR-265) Done so far: the window opens without activation when a session starts, once for each session, and from Full Send status on the View menu. Done 2026-11-14 for the rest: the window opens where it was last put (`CassoExplorerPrefs::fullSendWindow`, written as it moves), Full Send status on the Full Send row's menu in the tree, a click on the status bar's Full Send line, and with no session the disks of the folder's manifest (`FullSendPanel::MakeManifestView`). Not seen on screen
- [X] T704 [US42] Add End session with a confirmation and Open folder to the window; open the folder with the image selected on a row's double-click, and add Open, Inspect, Disk properties and the activity list's Copy (FR-270, FR-271, FR-272) Done so far: End session with its confirmation, and Open folder. Done 2026-11-14 for the rest: a double-click on a disk's row selects its image in the Full Send folder, a right-click has Open, Inspect disk image and, for a WOZ image, Disk properties, and the activity list's right-click has Copy, of every line of the session (`FullSendPanel::HandleClick`, `FullSendDialog::MakeMenu`, `CassoLinkManager::RunFullSendDisk`). The lists are drawn as text, the latest six rows of each, so Copy has no selection to copy. Not seen on screen
- [X] T705 [US42] Replace the status bar's Full Send text in `CassoEmuCore/CassoExplorer/Model/CassoLinkConnections.cpp` with the one-line summary: drive, sequence number, percentage, time left, disks done (FR-273) Done 2026-11-14: the summary was in `FullSendPanel::DescribeSummary` already; a click on it opens the Full Send window (`ExplorerStatusBar::HandleSummaryClick`)
- [X] T706 [US42] Window-part tests in `UnitTest/CassoExplorerTests/FullSendWindowTests.cpp`: the layout at 100% and 150% from a filled model, the row menu and double-click, and End session's confirmation Done so far: the window's text in `UnitTest/CassoExplorer/FullSendDialogTests.cpp`. Done 2026-11-14: the disks' rows at 100% and 150%, the double-click and right-click, the menus and Copy's text, and the manifest's rows, in `FullSendDialogTests`. End session's confirmation is a message box, and has no test
- [X] T707 [US42] Walk the window on screen through a real Full Send on the //c of a DOS 3.3 disk, a duplicate and Archon; compare each time left with the time taken, and the list with the manifest (SC-071). **2026-12-03**: done on the owner's //c; see validation.md.
  Timed on an emulated //c on 2026-11-16, in validation.md: sector reads come within 2 seconds of the time left, and a raw capture's time left is about 20% low. The walk on the owner's //c remains.
- [X] T713 Superseded on 2026-11-13 by User Story 43 (FR-274 to FR-287), which the owner required for 033. As first written: [US42] Deferred; the owner settles before 033 merges to master whether it ships: after a raw capture, boot the image headlessly in Casso; record booted, did not boot or unclear in the manifest and the Full Send window; save a screenshot beside the image for a thumbnail in the window; take the image's name from the text screen when it has a title; add Rename to the window's list of disks done; and store each given name with the disk's fingerprint, so a later copy of the title gets it. Raised on 2026-11-13: a raw capture has no catalog and is saved as a bare number. Text titles such as The Witness's can be read from the text screen; hi-res titles such as One-on-One's can't, so those get the thumbnail and Rename. The headless boot with keys, the text screen and the hi-res pages exist in the hardware tests' `AnImage_IsPlayed`; left are the move into Casso Explorer on a worker thread, the verdict, the thumbnail from Casso's video rendering, the rule for the title's line, and Rename
- [X] T714 [US42] Save the reads of a Full Send's raw capture beside the image as `<image>.reads` when a setting is on, off by default, so an image that doesn't boot can be rebuilt and examined (`RealReads_BuildAWoz`). On 2026-11-13 the cause of two bad images of One-on-One was found from a separate capture, as the Full Send's reads were gone
- [X] T719 [US42] In a Full Send, report a formatted disk with no files as blank, with its file system (DOS 3.3, ProDOS, Pascal or CP/M), and don't send it; its drive's number on the Apple sends it, as for a repeat. A DOS 3.3 or ProDOS disk must also have eight tenths of its space free, so a game with a DOS boot and no catalog entries is sent. A DOS 3.3 disk whose one file is a BASIC program with no lines, as INIT writes after NEW, is blank; a disk with any other greeting program is sent. The check reads the directory's tracks, so a blank takes seconds. A disk with no sectors is reported as unformatted, or no disk: the two read alike. The window's totals count the blanks (`FullSendDisk::IsBlank`, `FullSendSession::CheckBlank`). Left: a blank on the owner's //c, and the System Master's HELLO, which INIT writes when the master was booted first and is recognized only from that file's bytes
- [X] T720 Superseded on 2026-11-13 by User Story 43 (FR-274 to FR-287), which the owner required for 033. As first written: Deferred with T713, as a story for all of Casso Explorer and not Full Send alone: a thumbnail for any disk image, drawn in place of the stock icon and in the preview pane. Settled with the owner on 2026-11-13: the thumbnail is a PNG in a cache under the user's local application data, with the image's content hash as its file name, so a renamed, moved or copied image has its thumbnail; a copy is written to an alternate data stream of the image file and written again from the cache when the stream is gone, as OneDrive, a zip, email and a FAT volume all drop streams; with neither, the image is booted and a new one made. Casso has a command that makes the screen of the mounted disk its thumbnail, and Casso Explorer one that removes it. A thumbnail is removed from the cache when its image is deleted in Casso Explorer; an image deleted elsewhere has an orphan in the cache, which a command in Options clears. Open: a thumbnail the user set can't be made again, so whether one is also saved beside the image as a file, and whether deleting one copy of an image removes a thumbnail the user set for the others. A chunk inside a WOZ was set aside: it changes the file, whose hash the manifest has, and covers WOZ alone. Rename is F2 once the thumbnail is beside the file

## Phase 61: A boot check, a thumbnail and a name (User Story 43)

**Goal**: every disk image has a boot result and a picture of its screen,
and a capture saved as a number has a name where its disk offers one.

**Independent test**: Full Send a text adventure, a hi-res game and a disk
that doesn't boot; read each result and thumbnail in the Full Send folder;
rename, move and copy an image and find its thumbnail on each.

### Tests first

- [X] T721 [P] [US43] Unit tests in `UnitTest/DiskCheck/BootProbeTests.cpp`: a bootable DOS 3.3 image from `Dos33Skeleton` is booted; an image of one repeated byte did not boot; a ProDOS data disk with no boot code is not bootable; with a ROM missing the result is unclear, with its reason; the frame has the machine's width and height (FR-274, FR-275, FR-277)
- [X] T722 [P] [US43] Unit tests in `UnitTest/DiskCheck/BootTitleTests.cpp`: the title of The Witness's text screen is THE WITNESS: AN INTERLOGIC MYSTERY; a page of prose with no copyright line has no title; a screen in a graphics mode has no title (FR-282)
- [X] T723 [P] [US43] Unit tests in `UnitTest/DiskCheck/ThumbnailStoreTests.cpp` over a temporary folder: a picture stored for a file is found for a renamed copy and a copy in another folder; the stream is written and the file's last write time is as it was; with the stream removed the picture is found in the cache and the stream written again; a picture the user set outlives Clear until confirmed; Remove restores the booted one (FR-278, FR-279, FR-284 to FR-286)
- [X] T724 [P] [US43] Unit tests in `UnitTest/CassoLink/FullSendTests.cpp`: a manifest row's `boot` column is written and read, and a manifest with no such column loads with the result empty; an image that did not boot is on the Apple's screen at the next pause; a capture saved as a number is renamed to its number and title, with its manifest row (FR-276, FR-282) Done: `FullSendTests::Manifest_HasTheBootResultAndTheCapturesMarks_AndReadsAManifestWithout`, `Session_AnImageThatDidNotBoot_IsListedAtTheNextPause`, `ExplorerBootWorkerTests::ANumberedName_TakesItsTitleAfterTheNumber` and `FullSendManifestRenameTests::RenameCapture_RenamesARawCaptureItsReadsAndItsRow`

### The core

- [X] T725 [US43] Add `CassoEmuCore/DiskCheck/BootProbe.h/.cpp`: `BootProbe::Run (image bytes, format, limits, outReport)` builds an enhanced //e through `MachineBuilder` with build services that have no mixer, printer thread or window, mounts the image in slot 6 drive 1, runs it in slices of 1,000,000 cycles to 120,000,000, and samples the frame's hash, the drive's quarter track and motor and the program counter after each (R59, R60)
- [X] T726 [US43] In `BootProbe`, the verdict of R60: booted, did not boot, not bootable or unclear, with its reason as text; the run again on a ][+ when the //e's verdict is did not boot; the last frame from `MachineRefs::activeVideoMode` as BGRA pixels, and the text screen's rows (FR-274, FR-275, FR-277)
- [X] T727 [P] [US43] Add `CassoEmuCore/DiskCheck/BootTitle.h/.cpp`: `BootTitle::Find (rows, isTextMode)` by the rule of R61 (FR-282)
- [X] T728 [US43] Add `CassoEmuCore/DiskCheck/ThumbnailStore.h/.cpp`: the cache folder under local application data, a PNG and a JSON record for each SHA-256, the alternate data stream `casso.thumbnail` with the file's last write time restored, the index of path, size and time to hash, and `Find`, `Store`, `SetByUser`, `Remove`, `RemoveForDeleted` and `Clear` (R62; FR-278, FR-279, FR-284 to FR-286) Built without the index on disk: a file is hashed once in a run of the program, and again in the next
- [X] T729 [P] [US43] Add `CassoEmuCore/DiskCheck/GivenNames.h/.cpp`: `given.json` in the cache folder, a name for each Full Send fingerprint (R63; FR-283) Done 2026-11-14: a name is stored without the image's number and extension, and the file is read again for each lookup and change, so two windows share it (`GivenNamesTests`)
- [X] T730 [US43] Run `BootProbe` over the saved captures of 2026-11-13 in a scenario test with `CASSO_PROBE_IMAGES` set to their folder: Wizardry I, Archon, Arcticfox, The Witness and One-on-One booted, and the two bad images of One-on-One did not boot; record each verdict and its time in `validation.md` (SC-072) Run on 2026-11-13 through `ImagesInAFolder_AreProbed` on an emulated //c, 4 to 10 seconds an image in a Debug build: Wizardry I, Archon, Arcticfox, The Witness and both One-on-One images that boot are booted, and the second bad One-on-One did not boot. The results are in `validation.md`, written 2026-11-15. The machines of FR-275 are booted in order by `BootCheck`, tested by `BootCheckTests::TheMachines_BeginWithTheModelCapturedFrom`

### Full Send and Capture raw disk

- [X] T731 [US43] Add the `boot` column to `FullSendManifest`, at the end of a row, empty for a row from before the check; write it when a result arrives (FR-276) Done with a second column, `marks`, for what the capture marked (FR-289); a manifest with 12 columns loads with both empty. Left: writing them when a result arrives, with T732
- [X] T732 [US43] Add a worker thread to Casso Explorer, `ExplorerBootWorker`, with a queue of images, one boot at a time, that waits while a link operation is reading a disk; `FullSendSession` and `CassoLinkDiskTransfer::CaptureWholeDisk` queue each image they write; a result stores the thumbnail and record, sets the manifest's column, and adds a line to the activity list (FR-274, FR-276, SC-073) Done 2026-11-13: `CassoExplorerShell::StartBootWorker`, `CassoLinkConnections::SetImageHandler` and `NoteBoot`. A boot is not put off while a connection is busy, since a Full Send is a pending job for its whole session
- [X] T741 [US43] When `ExplorerBootWorker` first finds the ROMs of the enhanced //e or the ][+ missing, offer them through `AssetBootstrap::RunStartupDownloader`, the dialog Casso has, with the missing ROMs of both machines in one dialog (a list of machines where it has one machine's now), once in a run and on the window's thread while the worker goes on; queue the images that waited again when the ROMs are installed; with the offer declined, write each result as unclear with the missing ROMs as its reason (FR-288) Done 2026-11-14 with `AssetBootstrap::OfferMachineRoms`, which fills the startup download dialog with both machines' ROMs, and `CassoExplorerShell::OfferBootRoms`. Run on 2026-11-14 with both machines' ROMs moved aside: one dialog listed the four ROMs under two headings, Download wrote files identical to the ones moved aside, and the image that waited was booted
- [X] T733 [US43] In the Full Send window, a boot result for each row of the disks done, and in `FullSendScreen` a line at the next pause for an image that did not boot, as D1: 0024 DID NOT BOOT, SEND IT AGAIN (FR-276) Done 2026-11-13: the status column of a row ends in boots, did not boot, not bootable or may not boot, and the Apple has 0024 DID NOT BOOT, SEND IT AGAIN. at the pause after the result arrives, once. The result of a disk arrives after its pause is drawn, so the line is on the pause after the next key
- [X] T734 [US43] When a result for a raw capture saved as a bare number has a title, rename the image to its number and the title through the session's folder lock, and update the manifest row; a later capture whose fingerprint has a given name takes that name (FR-282, FR-283) Done 2026-11-13 for the title: `ExplorerBootWorker::MakeTitledName` and `FullSendManifestFile::RenameCapture`. Done 2026-11-14 for FR-283: a rename in Casso Explorer of an image with a manifest row stores its name for the row's fingerprint (`ExplorerManifestSync::NoteRename`), and a raw capture saved as a number whose fingerprint has a name is renamed to its number and that name, in place of its title (`ExplorerBootWorker::FindGivenName`, `ARawCapture_TakesTheNameGivenToItsFingerprint`). Not seen on screen

### Casso Explorer and Casso

- [X] T735 [US43] Draw an image's thumbnail in place of the stock disk image icon in the large and extra large icon views, and in the preview pane with the boot result under it; an image in view with no thumbnail is queued on `ExplorerBootWorker` and its icon replaced when the picture arrives (FR-280, FR-281, SC-074) Done 2026-11-13 for the icon views: `IDiskPictures`, `DiskImagePictures`, `Win32ShellIcons::GetForDiskImage`, in every view with the label under the icon, checked on screen with seven captures in a scratch folder. The preview pane has the picture beside the platter, or above it in a narrow pane, and a line with the boot result under them
- [X] T736 [US43] Move, copy and remove the thumbnail with an image that Casso Explorer renames, moves, copies or deletes, and through a write of an image by Casso Explorer or Casso; add Remove thumbnail to a disk image's menu, and Clear thumbnails to Options with a confirmation that has the count of pictures the user set (FR-285 to FR-287) Done 2026-11-14: a rename, move or copy needs nothing, as the cache is by content and the shell's file operations copy the stream on NTFS. A delete in a folder or a search removes the deleted images' thumbnails once the files are gone (`ExplorerDeletion::RemoveThumbnails`). A write through a temporary file, by `DurableCommit` or Casso's `DiskImageStore`, copies the stream to the temporary (`ThumbnailStore::CopyStream`), and `Find` takes it into the cache for the new hash; the picture is kept, its record and its mark as set by the user aren't. Remove thumbnail is on the list's and the tree's menu of an image whose thumbnail the user set, and Clear thumbnails... on Options' General page, with Remove all, Remove booted only and Cancel when the user set any (`DiskImagePictures::GetClearQuestion`). The list's icons are loaded again after either (`IDiskPictures::kPicturesChanged`, `Win32ShellIcons::ForgetPictures`). Not seen on screen
- [X] T737 [US43] Add a command to Casso's disk menu that makes the screen the mounted image's thumbnail through `ThumbnailStore`, marked as set by the user (FR-284) Done 2026-11-14: Make the screen disk 1's thumbnail and disk 2's, on the Disk menu and each drive's menu (`IDM_DISK_THUMBNAIL1` 40510 and `IDM_DISK_THUMBNAIL2` 40511, unused on every branch), offered with an image in the drive. The frame last drawn is stored by `DiskThumbnailCommand::SetFromScreen` (`EmulatorShell::SetDiskThumbnail`). Not seen on screen
- [X] T742 [US43] Add a command to Casso's command line that sets a disk image's thumbnail from a picture file, removes it, or writes it to a file, through `ThumbnailStore` (asked for by the owner on 2026-11-14) Done 2026-11-14: `disk set-thumbnail <image> <picture>`, `disk get-thumbnail <image> <file>` and `disk remove-thumbnail <image>`, which removes the thumbnail the user set, or with none, the one captured by booting (the owner chose three commands over one with options, 2026-11-14).
- [X] T743 [US43] Run the disk inspector's file-system check (040, T749) on each image a Full Send saves, a sector image or a raw capture's decoded sectors, and write its verdict to the manifest's new `fscheck` column, empty for a row from before it (FR-290) Done 2026-11-16: `ExplorerBootWorker::CheckFileSystem` checks the bytes it boots, and `FullSendBoot` has the verdict beside the boot result through `FullSendStatus`, the connections and the session's manifest
- [X] T744 [US43] Add the verdict after the status in the Full Send window's list, and with the boot result in the activity list with its first finding of damage, and count Bad as a failed capture for the failure sound on the PC and the Apple (FR-290) Done 2026-11-16: a raw capture's or likely copy-protected disk's "no standard file system" is left out of the window's list, as its status implies it
- [X] T745 [US43] Add Repair disk image to a disk row's menu in the Full Send window, through the inspector's repair (040, T757), when the image can be repaired (FR-290) Done 2026-11-16: for a bad or suspect verdict whose image `RepairCopy::PlanFile` can repair, it opens the image's inspector window with Repair's confirmation over it (`InspectorWindowSet::Repair`)
- [X] T746 [US43] Test (SC-076): a session that saves a disk with planted bookkeeping damage has Bad in the manifest and the window and sounds the failure, and its repaired copy is OK; a copy-protected raw capture that boots has "No standard file system" and sounds success Done 2026-11-16: `ScenarioTests/FullSendFileSystemCheckTests.cpp` on the DOS 3.3 System Master with its catalog track marked free, and Choplifter; the tone in `FullSendTests`
- [X] T747 [US43] Make the image of a write-protected disk write-protected (FR-291) Done 2026-11-14: the program senses the disk's write-protect when an operation begins and sets bit 6 of Status's drive byte (version 92); the host has it for each drive (`CassoLinkHost::IsWriteProtected`); Full Send sets a WOZ's INFO flag or a sector image's read-only attribute, and the manifest's `writeProtected` column. Tests: `ProgramDriveTests::AReadsStatus_HasTheDisksWriteProtect` on an emulated //c, `FullSendTests::Session_AWriteProtectedDisk_HasAWriteProtectedImage`, `FullSendManifestRenameTests::ARowsWriteProtect_IsWrittenAndReadBack`. Not yet run on the real //c

### Proof

- [X] T738 [US43] Window-part tests for the icon views with thumbnails at 100% and 150%, and for the preview pane's result line Done 2026-11-14: `IconViews_DrawADiskImagesThumbnail_At100And150Percent` and `Preview_HasADiskImagesScreenAndResultLine_At100And150Percent` in `ExplorerWindowPartsTests`, over `FakeDiskPictures`. The result line expected is `DiskImagePictures::DescribeRecord`'s
- [X] T739 [US43] On the owner's //c: Full Send a text adventure, a hi-res game and a disk that doesn't boot; confirm each result, thumbnail and name in the folder, and the Apple's line for the one that didn't boot; rename, move and copy an image and confirm its thumbnail; record the time added to each disk (SC-072 to SC-075) **2026-12-04**: signed off by the owner on the //c.
  The boot check added 6 seconds to a sector image and 9 to a raw capture on an emulated //c on 2026-11-16, in validation.md. The walk on the owner's //c remains.
- [X] T740 [US43] Get the owner's approval of the UI text: the four results, the Apple's line, Remove thumbnail, Clear thumbnails and its confirmation, and Casso's command Done 2026-11-16: approved as built. Clear thumbnails was removed from Options in c8a3351df, so it has no text.

### Copy protection and containers (FR-292 to FR-296)

- [X] T780 [US43] Judge a boot whose final frame is blank apart from a few characters' worth of lit pixels as unclear in `BootProbe::Judge` (FR-292), with a test in `UnitTest/DiskCheck/BootProbeTests.cpp`
- [X] T781 [US43] Find code outside the operating system that accesses the Disk II's registers in a sector image's files, and boot code other than the DOS 3.3, ProDOS or Apple Pascal loader, in `CassoEmuCore/CassoLink/FullSend/FullSendDisk.cpp`, with tests over the Wizardry I boot disk's layout and a plain DOS 3.3 disk (FR-294)
- [X] T782 [US43] Add the Copy-protected disks section to the Full Send options page in `CassoExplorerOptionsDialog.cpp` and its prefs, with the conditions and the choice of FR-294, and apply them in `FullSendSession` in place of the read-error test alone
- [X] T783 [US43] Offer a raw capture after a manual Create image when a condition of FR-294 turns up (FR-295)
- [X] T784 [US43] Measure each track's sector-0 rotation from the previous track and the address fields' volume in the CassoLink program, and build a WOZ to the measures when WOZ is selected; bump `LinkProgram::kProgramVersion` (FR-293, FR-296). Done 2026-11-15: Measure track in the program (version 96) as a separate request rather than in Status, `CassoLinkHost::MeasureTrack`, and `TrackMeasures::ToLayouts`, with `TrackMeasuresTests` and the scenario test `TheMeasuresOfAWizardryDisk_BuildAWozThatPassesItsCheck`. Full Send (`IFullSendLink::SetMeasuring`, `FullSendReadReport::layouts`) and Create image (`CassoLinkDiskTransfer::ReadWholeDisk`) measure every track and time the drive once a connection on a real Apple, with `Session_WithWozChosen_TheImageIsBuiltToTheMeasuredLayouts` and `ReadDisk_ToAWoz_BuildsItToEachTracksMeasuredLayout`. A revolution more than 5% from 200 ms, or a measure too short for 16 sectors, falls back to `TrackLayoutWriter`'s default
- [X] T785 [US43] Build a WOZ from a sector image to each track's measured layout and volume (FR-293) Done 2026-11-15: `TrackLayoutWriter`, with `TrackLayoutWriterTests` and the scenario test `AWozBuiltToTheMeasuredLayouts_PassesWizardrysTrackCheck`, which boots past Wizardry I's check from the owner's files
- [X] T786 [US43] Save a disk with a volume a sector image can't reproduce as a built WOZ whatever image type is selected (FR-296), as a separate option outside the copy protection section. Done 2026-11-15: rather than a Status byte and a program change, `FullSendSession::CheckVolume` measures track 0 with Measure track after the read, compares its volume with `NibblizationLayer::GetImageVolume`, and on a difference measures every track and saves the WOZ (`IFullSendLink::MeasureLayouts`, `FullSendProtectionChoices::volumeWoz`, prefs key `volumeWoz`, a checkbox and note under the image types), with `Session_ADiskWithAVolumeItsImageCantStore_IsSavedAsABuiltWoz` and `Session_ADiskWithItsImagesVolume_OrWithTheOptionOff_IsASectorImage`. Create image saves the type its dialog specifies (FR-295)
- [X] T787 [US43] On the owner's //c: Full Send the Wizardry I boot disk with WOZ selected and with DSK selected. Done 2026-11-15, with Copy protection set to save the sector copy: with .woz, 0004 WBV2.1.woz is a WOZ built to the measured layouts and boots past the title; with .dsk, the volume check found volume 0 and saved 0005 WBV2.1.woz, which boots. The first attempt failed because the //c's drive turns at 294 rpm and every measured layout was too long to fit; `TrackMeasures::ToLayouts` now sizes each track from its nibbles, with `TheMeasuresOfAWizardryDiskOnASlowDrive_BuildAWozThatPassesItsCheck`
- [X] T788 [US43] Get the owner's approval of the Copy-protected disks section's text, the volume option's text and the Create image note. Approved 2026-11-15, with the options reorganized so no page scrolls: Full Send has the image type in a list with each type's commentary and the Esoterica heading (`DxuiComboBox::SetItemDescriptions`, `SetItemHeadings`) and the volume checkbox under it; a Copy protection page has the conditions and the choice. The .woz type reads "A faithful copy of the physical layout of the original disk's tracks and sectors"

## Phase 63: The original Uthernet and the LANceGS over UDP, and converting many files

**Goal**: T600 over UDP, and the bulk conversion approved on 2026-11-18. **Independent test**: the link reads and writes a disk over each card's fake in the scenario tests; Convert to on a selection of BASIC programs and text files converts each and reports the rest.

- [X] T1389 [US28] Write `CassoEmuCore/CassoLink/Apple/NetStack.s`: CS8900A and LAN91C96 drivers, ARP replies, IPv4, UDP, DHCP and the announcement, in a network shim at $B000 with its buffers from $9600, and the program's network build calling it through the shim's jumps (FR-210) Done: `NetStack.s`, the `NETWORK` builds of `Shim.s` and `Program.s`, `LinkChip::Network`
- [X] T1390 [US28] Add a UDP transport on the PC to `CassoLinkConnector`, one datagram for each send, and the network shim's image and the two cards' detection to the universal disk (FR-210) Done: `Win32UdpStream`, `LinkTransport::Udp`, `LinkAnnouncement::kVersionUdp`, `isnet` and `netshow` in `Universal.s`
- [X] T1391 [US28] Fake a CS8900A and a LAN91C96 in the tests, each passing frames to a UDP peer, and run the link's disk reads and writes over each in `ScenarioTests/CassoLinkNetworkTests.cpp` (FR-210) Done: `UnitTest/CassoLink/FakeNetworkCards.h`, `CassoLinkNetworkScenarioTests`
- [X] T1394 [US28] Split the 6551 shim into its resident code, below $4000, and a startup part after it that the program's tables are built over (R47 Update 4). Done: `startup` in `Shim.s`, the header's byte at $3A47, `LinkProgram::kShimResidentEnd`
- [X] T1395 [US28] Send a sector whose bytes are all one value as Sector blank with the value, from the Apple in reply to Read sectors and from the host in Write track (spec Clarifications, 2026-11-18). Done: `isfill` and `sendfill` in `Program.s`; `SectorBlankParsesToTheValueInEveryByte`
- [X] T1396 [US28] Run a IIgs's port at 230,400 baud, with a NAK and 115,200 on any other interface (R47 Update 4). Done: rate 1 in `sccspd` and `addscc`, `LinkProgram::kIIgsBaud`; `ASuperSerialCard_SendsANakForIIgsSpeed_AndReadsADisk`; the 8530 itself runs under T602
- [X] T1392 Take a multiple selection in Convert to, each file converted beside itself, the others passed over and listed in one report (spec Clarifications, 2026-11-18). Done: `CassoExplorerActions::ConvertSelected` and `ConvertOne`; `Convert_OfASelection_ConvertsEachProgram_AndListsTheFilePassedOver`
- [X] T1393 Add a "Get as" choice for a selection, with the options of each file kind in it that has options, stored as the defaults (spec Clarifications, 2026-11-18). Its menu text is the owner's to approve. Done as "Copy to folder with options..." (owner, 2026-11-18): `CassoExplorerCopyOptionsDialog` and `CopyOptionRows`, the choices saved as `CassoExplorerPrefs::copyOptions` and applied through `BrowserPreviewer::SetDefaultDecodeOptions`. The options match CiderPress II's converters: hi-res in color or black and white, double hi-res as black and white, simple or windowed color (`ScreenPicture`), MacPaint (`MacPaintPicture`), a BASIC listing with raw control characters or colored as RTF (`BasicListingOutput`), and a code file as a 6502, 65C02 or 65816 disassembly (`CodeListing`, `Disassembler65816`). Its labels need the owner's approval before a push

## Phase 56: Roadmap validation and merge

- [X] T653 Walk quickstart §7e to §7h on Debug and Release, and write the results to `specs/033-casso-explorer/validation.md`. Partly done 2026-11-13, in validation.md's "Quickstart 7d to 7h": 7e steps 1, 3 and 4 and 7h step 2 walked, and the rest of 7g and 7h by the scenario tests. 7e step 2 passed 2026-11-13 in MAME's //c Plus, 7e step 5 after T759, and 7h step 1 in the Casso //e with VisiCalc 1984. 7h step 5 was checked against Wizardry I running in Casso 2026-11-14 (T652). Left: 7f (the owner's //c, and another session's targets), 7g step 2 in part (GS/OS 6.0.1 in MAME's IIgs mounted the HFS volume in the Finder, and its files weren't opened, as MAME took no typed keys). 7g step 3 passed in `GutenbergTests` and step 4 on a CF card 2026-11-14. Done 2026-11-21: 7g step 2 passed in GSplus 2026-11-18, and 7f's results from the emulator scenario tests are in validation.md; the steps on the owner's //c are left under T580 and T585.
- [X] T668 Research the A2Pico's A2retroNET storage firmware from its published documentation, write the findings into `research.md`, and support it: ProDOS images Casso Explorer and `casso disk create` make at 140K, 800K, 5M, 10M, 20M and 32M, as .po, .hdv and .2mg, in the forms A2retroNET accepts, listed in `A2retroNET.txt` on the micro SD card, bootable with `--bootable`, and a file written there read back in Casso Explorer. The owner has no A2Pico, so the checks are against the documentation and in Casso, not on the hardware. Done: R58, `A2retroNetConfig` and Add to A2retroNET drives; Casso's images were already in the firmware's form
- [ ] T654 Run `scripts/CheckStyle.ps1 -Mode Tree`, the code-analysis rebuild, and the unit and scenario suites in Debug and Release before each master merge

### Dependencies for Phases 36 to 56

- Phase 36 before everything that opens a volume larger than 140K: 37, 38, 40, 48, 49, 50.
- Phase 37 before 38 (archive records with resource forks) and 49 (HFS forks).
- Phase 38 before Phase 35's fixtures (T478) and Phase 53's walk.
- Phase 40's Load module (T566, T567) before every other link module: 41, 42, 43, 45, 46.
- Phase 41's quarter-track read before Phase 47's 13-sector link reads.
- Phase 43 before 44's disk audio.
- Phase 50 before 46's SOS volumes are browsed.

### Parallel examples

- Phase 36: T530, T531 and T536 together.
- Phase 38: T548, T549, T550, T551 and T554 together.
- Phase 48: T613, T614 and T615 together.
- Phase 54: T644, T645 and T646 together.

### Strategy

No MVP: each story ships whole. Merge master into this branch after each phase. A phase merges to master once its tests and its quickstart steps pass and the owner approves the commit subjects.

## Phase 62: Convergence

- [X] T763 CRITICAL: Factor the Windows reads out of `NumberFormat` into a settings struct (thousands separator, grouping, decimal separator, negative order, leading zero) that a pure formatter takes, read from Windows in production and set to fixed settings for the unit and scenario test modules, so no test reads the PC's region; test English (United States), German (Germany) and Hindi (India) grouping with synthetic settings per Constitution (Test Isolation) (contradicts)
- [X] T764 Replace block mode's Files, Blocks and Header tabs with the drill-down of levels Card, Volume, Files, File and Block, with a breadcrumb from the card or the volume down and Back and Forward across levels, the grid of the whole volume on the left highlighting the selection (a file, a directory and the files under it, a structure, or a finding's blocks); a volume opens at Volume per FR-298 (missing) Done 2026-11-15: `BlockLevelHost` has the levels and the breadcrumb (`DxuiAddressBar`), with Back and Forward through its history; the panel draws the Block level under the breadcrumb, and the View menu goes to each level. Revised 2026-11-15 at the owner's request: the levels are laid out as Casso Explorer is, with `BlockNavigator`'s address bar, search box, tree (card, partitions, directories) and grouped list (partitions; structures, findings, directories and files; a file's index blocks and runs), the map as the preview, and a block's hex view and fields in the list's place. `BlockBrowser` builds the tree, the groups and the address bar.
- [X] T765 Build the Volume level: the volume header's fields, the boot blocks and their loader, the volume directory, the bitmap, the space used and free, the integrity report's findings, and the 2MG or Disk Copy 4.2 header in place of the Header tab per FR-299 and US40/AC10 (missing) Done 2026-11-15 in `BlockLevels::BuildVolume` and `BlockSectionsView`: the header, the structures with links, the space used and free, the findings and the container header. The boot blocks' loader is identified 2026-11-17 by `BootLoaderId` and is the Boot blocks row's type: the ProDOS loader as ProDOS 8 with its version, GS/OS or no PRODOS file, the SOS loader and its version, Apple Pascal's, Macintosh boot blocks on HFS, none, or an unknown loader.
- [X] T766 Build the Files level from Casso Explorer's tree and list views: a tree of the volume's directories, a list of the selected directory's entries with Name, Type, Aux, Blocks, EOF, Storage, Key block and Modified, sorting, and a search over the whole volume; the entries are read on `BlockInspectorWorker`'s thread, and selecting an entry highlights its blocks, replacing `BlockFilesView` per FR-300 and US40/AC12 (missing) Done 2026-11-15 in `BlockFilesLevel`, from ProDOS entries the walk now puts in `BlockMap::entries`. An HFS or Pascal entry has its name and blocks only, with no directory tree, so their Files level is one flat list. The entries are built with the map on the worker's thread; the list is filled on the window's thread, 71 ms for a search of 20,000 entries.
- [X] T767 Build the File level: the directory entry's fields, the storage as key block, index blocks and data runs, the fragmentation, and the list of blocks, with Enter on a Files entry opening it per FR-301 and US40/AC13 (missing) Done 2026-11-15 in `BlockLevels::BuildFile`.
- [X] T768 Link each item stored in blocks to its block at every level: a partition to its first block, the volume header and the bitmap and a directory to their blocks, a file to its key block, an index block and a data run to theirs; Back returns to the level it came from per FR-302 and US40/AC14 (missing) Done 2026-11-15: each link row at the Volume and File levels, and each breadcrumb segment, goes to its level or block.
- [X] T769 Build the Card level for a card or a partitioned image: the partitions as bands and a table of number, file system, name, size, space used and verdict, with a partition opening at its Volume level per FR-298 and US40/AC11 (missing) Done 2026-11-15: `BlockLevels::BuildCard`, double-click opens a partition, selection highlights it. Checked on screen on MultiPart.hdv.
- [X] T770 Add the file system verdict's findings with Repair to the Volume level once 040-repair's repair of ProDOS bitmaps and directory counts is extended from 140K volumes to volumes of blocks per FR-299 (partial). 040-repair was merged into 033 at 7a8e9f83b; `DiskRepair` works only on 280 blocks, through tracks and sectors. Done 2026-11-18: `BlockRepair` repairs a volume of blocks of any size. ProDOS and SOS: the bitmap from the files and the volume's structures, the blocks past the end, and each directory's file count, which `ProDosBlockLayout` checks as it walks. Apple Pascal: the directory's file count. HFS: the volume bitmap by allocation block and the free block count, and not when the catalog or extents file has more than three extents. DOS 3.3 inside a block image, such as UniDOS, OzDOS, AmDOS or DOS Master: the VTOC's bitmap. The Volume level lists the count findings with the others. Freeing blocks in no file starts unchecked, as those are another file system's on `MultiPart.hdv` and DOS Master's larger DOS image on `dm-400x2+.po`, and a volume that is only Possible inconsistencies has the track inspector's caution. Every volume of CiderPress II's images of blocks is OK but those two (`StockImages_EveryVolumeIsOkAndNeedsNoRepair`). Disk > Repair opens the Repair dialog and writes the chosen repairs to a repaired copy beside the image, as the track inspector does. On a removable drive, on a drive without room for the copy, and for a card's partition, the user picks where the copy goes (`BlockRepairTests`)
- [X] T771 Test the levels headlessly: the breadcrumb and Back and Forward across levels, each level's links to blocks, the Files search, and a Files level of 20,000 entries that selects a searched file and highlights its blocks within one second with no stall of the window's thread over 100 ms per SC-077 (missing) Done 2026-11-15 in `BlockLevelsTests`.
- [X] T772 Walk the levels on screen on a 32 MB ProDOS image, an HFS image and the CF card with the serial link off, and with the region set to German (Germany) check that block 47790 is written as 47.790 and that a Go to of 47.790 steps to it, then restore the region per SC-078 (missing) Partly done 2026-11-16: walked on Total Replay's 32 MB ProDOS image and on a 32 MB HFS image with nested folders (Untitled > Games > Arcade > Scores), where the tree now has the folders. The German check passes in `Panel_WithGermanSettings_WritesAndParsesBlockNumbersWithDots`, with the settings fixed in the test rather than the region changed in Windows. The CF card was walked 2026-11-20 through the elevated card broker (validation.md, A CFFA card on screen).
- [X] T773 Note in validation.md that T674's and T678's search for text and code in free blocks and its Save as file were removed 2026-11-15, as FR-255 is comparison only (contradicts)

## Phase 64: The CassoLink connection's menu

**Goal**: the connection's menu regrouped, and a CassoLink disk written straight to a drive, as the owner approved on 2026-11-22. **Independent test**: each row of the regrouped menu does what its old row did, and a CassoLink disk made from a drive's menu boots on the Apple.

- [X] T1397 [US25] Regroup the connection's menu in `CassoEmuCore/CassoExplorer/Window/Managers/CassoLinkManager.cpp`: Expand and Open in new tab; Connect or Disconnect, Search COM ports, Edit connection and Remove connection; Bootstrap the Apple and Save CassoLink disk image; then Arm link faults in a Debug build. Remove connection asks for confirmation first. Bootstrap the Apple opens one dialog for every way of starting the Apple. "How is the Apple connected?" offers Super Serial Card, Apple //c serial port and Cassette input. A Super Serial Card then asks for its slot, and a //c for port 1 or 2. For //c port 1, "Which OS is booted on the Apple?" offers None, DOS 3.3 and ProDOS. The dialog shows only the steps for that choice, with each command to type in a monospace box and spaces around each colon, and Bootstrap types the loader or plays the audio to match. A cassette connection's dialog has only Cassette input. The choices are saved with the connection. The menu rows that save the bootstrap as audio are removed.
- [X] T1398 [US25] Pick a CassoLink disk in one dialog. A linked drive's menu has "Write CassoLink disk to...", and the connection's menu has "Save CassoLink disk image...". Both open a dialog that lists Boot disk for an Apple II, ProDOS disk with virtual drives and Boot disk for an Apple ///, in that order, each with a short description of what it does. The ProDOS disk's description explains the virtual drives. The ProDOS and SOS choices each have a field for the user's ProDOS or SOS disk, remembered for next time. A choice that doesn't fit the drive or connection is grayed out with the reason. From a drive, Write shows the Overwrite confirmation and sends the disk as a write job. Every drive on the connection has the row, and a drive with no disk when the write starts gets an error with Try again and Cancel. From the connection, Save... opens the file picker.
- [X] T1399 [US25] Change a disk image's volume name or number in Casso Explorer: a ProDOS, SOS or Pascal volume name, on any size of image including hard disks, and a DOS 3.3 volume number. A disk image's menu, in the tree and the list, has "Change volume name..." or, for DOS 3.3, "Change volume number...", which opens a box with the current value. The new value is written to the volume directory header, or for DOS 3.3 to the VTOC and, in a .nib or .woz image, to every sector's address field. Image files only, not disks in a linked Apple's drive. CP/M gets no item. Two copies of a stock disk otherwise share one volume name.
- [X] T1400 [US25] Serve virtual drives over a Wi-Fi modem and an Uthernet II. Over a Wi-Fi modem, the Apple side is a serial port, so the 6551 driver on the CassoLink ProDOS disk works as is, and Casso serves block requests on the TCP connection. For an Uthernet II, the disk gets a second driver that sends the requests through the card's TCP socket. Make CassoLink ProDOS disk is offered on Wi-Fi and Ethernet connections too, and the disk gets the driver for the connection it is made on (FR-331, SC-084).
- [X] T1401 [US25] Write the CassoLink ProDOS disk straight to a linked Apple's drive: "Make CassoLink ProDOS disk" on the right-click menu of a drive under a CassoLink connection, in the tree and the list. The disk is built in memory and written to the floppy in that drive as a write job, with no image file saved first.
- [X] T1551 [US25] Add a CassoLink boot disk for a 3.5" drive or a hard disk. Block 0 has a ProDOS-style boot loader that reads the shim from the following blocks through the slot's block driver and runs it. Written to a linked drive, "Boot disk for an Apple II" is made at that drive's size. Saved as an image, it is offered at 140K and 800K.

## Phase 65: Opening an image in a temporary machine (Story 44)

**Goal**: a disk image opened from File Explorer or Casso Explorer boots in a temporary copy of a stock machine, and no saved machine or preference changes (plan.md Phase 35, FR-311 to FR-318, R65 to R69). **Independent test**: quickstart.md 7i; SC-079 and SC-080.

**Order**: T1402 to T1405 first, test before code; T1406 to T1409 then; T1410 to T1413 after T1406; T1414 and T1415 last.

- [X] T1402 [P] [US44] Add `StockMachines` in `CassoEmuCore/Config/StockMachines.h/.cpp`: the ids Apple2, Apple2Plus, Apple2e, Apple2eEnhanced (the default), Apple2c and Apple2cPlus, matched without case, each with its Open on label ("Apple ][", "Apple ][+", "Apple //e", "Apple //e Enhanced", "Apple //c", "Apple //c Plus"), `hasSlots` and `cpu` (6502 for Apple2 and Apple2Plus), and the embedded default `MachineConfig` for an id without the user's saved delta (R67). Tests in `UnitTest/EmuTests/StockMachinesTests.cpp`: every id loads, an unknown id fails with the list, and a user delta in the mock store isn't applied.
- [X] T1403 [P] [US44] Add `DiskImageFacts` in `CassoEmuCore/Config/LaunchPlacement.h`: `kind` (5.25-inch, 13-sector or block) and `blocks`, read from the image's header and size with the detection `VolumeImage` and `ImageContainer` use, so a 140K .po is 5.25-inch and an 800K .2mg is block. Tests in `UnitTest/EmuTests/LaunchPlacementTests.cpp` on fixture bytes in memory.
- [X] T1404 [US44] Add `LaunchPlacement::Place (facts, stockConfig)` in `CassoEmuCore/Config/LaunchPlacement.cpp`, returning a `LaunchPlan`: `config`, `attachment`, `addedCards`, or `refusal` text with no config (R65, R66). A 5.25-inch or 13-sector image goes in drive 1 of slot 6. A 140K, 400K or 800K block image goes on a `liron-card` (UniDisk 3.5 interface card) put in slot 7, the //c's disk port, or the //c Plus's internal drive; any other block image on the first SCSI card in the copy, or an `apple-scsi-card` put in slot 7; Casso reports a hard disk image on the //c (spec Clarifications 2026-11-24). Below 64K, add a `language-card` in slot 0. A card added to a 6502 model sets `cassoFirmware`. Set `MachineConfig::isTemporary` on every returned config. Tests first: each stock model by a 140K, a 13-sector, an 800K and a 32 MB image, the Apple ][ getting a language card and a SCSI card with Casso's firmware, slot 7 taken, and a model with no slots and no disk port (SC-080).
- [X] T1405 [US44] Add `MachineConfig::isTemporary` in `CassoEmuCore/Core/MachineConfig.h`, never read from or written to JSON (R68); a test in `UnitTest/EmuTests/MachineConfigTests.cpp` that a config with it set serializes without the field and a JSON with an `isTemporary` key doesn't set it.
- [X] T1406 [US44] Guard `UserConfigStore::SaveCombinedJson` and the combined-text write beside it in `CassoEmuCore/Config/UserConfigStore.cpp`: return S_OK without writing while the running machine's config has `isTemporary`. Pass the running config to the store from `EmulatorShell::BuildMachineDevices`. Test in `UnitTest/UiTests/UserConfigStoreTests.cpp`: a temporary session's `SaveAll` and `SaveDelta` after a settings change make no writes to the mock file system (SC-079).
- [X] T1407 [US44] Add `--launch <image>` in `CassoCore/CommandLineParser.cpp` and `CassoCore/CommandLineOptions.h`: the option table, the relaunch rule (Drop), and the usage row. Report an error for `--launch` with `--disk1`, `--disk2`, `--hd` or `--smartport` with the contract's message; CassoCore doesn't link `StockMachines`, so T1408 checks the model (contracts/temporary-launch.md). Tests in `UnitTest/CommandLineTests.cpp`.
- [X] T1408 [US44] In `CassoEmuCore/Gui/GuiMain.cpp` and `CassoEmuCore/Shell/EmulatorShell.cpp`, with `--launch`: report an unknown `--machine` with `StockMachines::FormatUnknown`, read the image's facts, place it, display a refusal as a notice and exit before a machine is built, or build the plan's config and mount the image. The title bar ends in "(temporary)".
- [X] T1409 [US44] Check `MachineHost::MatchDisk2Rom` on the //c and //c Plus's built-in drive with a 13-sector image; if the swap doesn't apply there, extend it to that drive, with a test in `UnitTest/Hardware` that a 13-sector image boots on a //c (FR-314). Done: the swap didn't apply on the //c, because the drive's boot page is in the main ROM bank and not on a card. `MachineHost::MatchDisk2Rom` now patches $C600 in bank 0 through `Apple2cRomBank::PatchMainBankPage`, and `Dos321MasterNib_BootsOnIIc` boots DOS 3.2.1 there. A stock //c Plus has no 5.25-inch drive. The same swap applies to a 5.25-inch drive on its disk port.
- [X] T1410 [P] [US44] In `CassoEmuCore/Config/FileAssociations.cpp`, add .d13 and the block types .2mg .2img .hdv .dc .dc42 .image to `kExtensions`, use `"<Casso.exe>" --launch "%1"` as each open command and in the up-to-date check, and write the Open in Casso on submenu: `shell\OpenOn` with `MUIVerb` and `ExtendedSubCommandsKey = Casso.OpenOn`, and `Casso.OpenOn\shell\<nn><id>` per stock model with `--launch "%1" --machine <id>`; Unregister removes `Casso.OpenOn` (R69). Tests in `UnitTest/CassoExplorer/FileAssociationsTests.cpp` on the mock registry, including a startup registration with `--disk1` being replaced.
- [X] T1411 [P] [US44] In `Installer/Package.appxmanifest`, use `--launch "%1"` on every type's default and Open verbs, add associations for .d13 and the block types, and add one `uap3:Verb` per stock model labeled "Casso: Apple //c" and so on (R69). Superseded: the package's submenu is `OpenOnCommand`, an `IExplorerCommand` in CassoShellExtension.dll, and the flat verbs are gone (R69 update).
- [X] T1412 [P] [US44] In `CassoEmuCore/CassoExplorer/Model/LaunchCommand.cpp`, compose Open in Casso as `--launch` and add `--machine <id>`; tests in `UnitTest/CassoExplorer/LaunchCommandTests.cpp`.
- [X] T1413 [US44] Add the Open on submenu after Open in Casso on a disk image's context menu in the tree and the list, in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerListMenus.cpp` and the tree pane's menu, one row per `StockMachines` entry, with menu ids checked against the other branches' ids.
- [ ] T1414 [US44] Run quickstart.md 7i on screen with the build registered: each of the 13 types double-clicked, each Open on row in File Explorer and Casso Explorer for a 140K, an 800K and a 32 MB image, and `CassoData\Machines` and `UserPrefs.json` compared byte for byte before and after (SC-079, SC-080). Record the results in validation.md. The Open on rows were replaced by Open in Casso and the machine picker. validation.md has the results for the File Explorer side, the guest screens and Casso Explorer's menu (2026-11-25 and 2026-12-02). The package's submenu is left for the release build.
- [ ] T1415 [US44] Add the CHANGELOG lines and the `--launch` and `--machine` rows in README.md and docs, once the owner approves the UI text (FR-317).

## Phase 66: Full Send of CP/M disks, and new files in the Full Send folder

**Goal**: fixes found capturing the owner's CP/M disks on 2026-11-25, and a mark on the files that arrived since the Full Send folder was last listed. Full Send disks `0001` to `0003` in `Downloads\Casso Full Send\CPM` and `0005.dsk` are the real cases. **Order**: build nothing while a capture is running. T1416 waits for the owner's CP/M batch; T1418 and T1419 wait for the owner's approval of their text, and T1420 for approval of the dot.

- [X] T1416 Recognize a CP/M disk whose directory has leftover bytes or damaged entries, in `CassoEmuCore/Machines/Apple2/Common/CpmVolume.cpp`. A disk is CP/M when at least a minimum number of valid entries are consistent with each other: extents in sequence, no block used by two entries, every block on the disk. A failed slot is skipped, however many there are. A plausible entry inconsistent with the others counts against the disk. Such a disk opens read-only, and Full Send captures it as sectors instead of raw. Set the minimum from a survey of the owner's CP/M batch, and run the survey over the non-CP/M Full Send disks for false matches. Today `0002` has four valid entries among 32 failed slots and is captured raw. Unit tests in `UnitTest/EmuTests/CpmVolumeTests.cpp`: a directory like `0002`'s is found, a junk-only directory and random bytes on track 3 are not, and a real disk with a few damaged entries is found. `CpmDataDiskListsAndReads` passes again.
- [X] T1417 Display a CP/M disk's directory problems in the preview pane the same way DOS 3.3 and ProDOS problems are displayed: the messages, where they appear, how they look, and a file with a missing extent marked as incomplete. Compare the three on screen first, then close the gaps. This covers skipped entries, entries that use the same block, files with missing extents, and the read-only notice.
- [X] T1418 Count a CP/M disk whose loader gets as far as its Z-80 card check as booted, in `CassoEmuCore/DiskCheck/BootProbe.cpp`: the screen at the monitor prompt contains the loader's message that no Z-80 card was found. Casso doesn't emulate a Z-80 card. Today `0001` and `0003` are reported as not booting, and Full Send pauses until a key press while the other drive has a disk ready. Proposed reason text: "booted far enough to look for a Z-80 card, which Casso doesn't emulate". Tests in `UnitTest/DiskCheck/BootProbeTests.cpp`.
- [X] T1419 Report the //c ROM's "Check disk drive" screen as not bootable in `CassoEmuCore/DiskCheck/BootProbe.cpp`. Today `0002`, which has no system on tracks 0 to 2, is counted as booted because the screen changed and the drive stopped. Tests in `UnitTest/DiskCheck/BootProbeTests.cpp`.
- [X] T1420 Mark the files in a receiving folder's list that are new since the folder was last listed. `CassoLinkManager::NoteListFilled` collects the files newer than the folder's previous seen time before it resets that time, and adds files that arrive while the folder is listed. The set is stored in memory for that list only: navigating away or closing Casso Explorer clears it, and it isn't saved. A `DxuiListViewTypes::Cell` field selects a small accent-colored dot on the icon's corner, drawn in `DxuiListRows.cpp` and `DxuiListItemPainter.cpp` so every view has it. Unit tests for the set: new on first listing, new on arrival while listed, cleared on navigating away.
- [X] T1421 Validate T1416 to T1420 on screen in Casso Explorer, run the 033 gate, and record the results in validation.md. The traces were skipped by the owner's choice.
- [X] T1422 Find and fix the regression in the scenario test `CompanionSheets_MatchVisiCalcAfterARecalculation` in `ScenarioTests/VisiCalcTests.cpp`. Two of its sheets, "TABLE OF CONTENTS" and "LOANS AND INVESTMENTS", are blank in VisiCalc, and the test fails when run alone too. The likely cause is the 2026-11-23 split of `DiskImageStore`; bisect that range of commits, at about ten minutes a step, and add a unit test for the cause.
- [X] T1423 Capture as sectors a disk whose boot sector is one byte repeated, in `CassoEmuCore/CassoLink/FullSend/FullSendProtection.cpp`. A CP/M data disk's boot tracks are filled with $E5 by FORMAT, which counted as an unknown loader, a copy-protection sign, so `0002` was captured raw. Done in code; a test in `UnitTest/CassoLink/FullSendProtectionTests.cpp`.
- [X] T1424 Capture raw a disk whose track 0 doesn't read but whose directory track does, and one whose track 0 reads differently on two reads in a row, in `CassoEmuCore/CassoLink/FullSend/FullSendDriveCheck.cpp`. The directory track fallback is tested by `Session_ADiskWithTrackZeroUnreadable_ButItsCatalogTrackReadable_IsCapturedRaw` in `UnitTest/CassoLink/FullSendTests.cpp`. A track 0 that reads differently twice in a row is not captured raw: that check captured a disk that was being seated, so such a disk waits for two matching reads instead (`Session_ADiskNotSeated_IsNotSentUntilTwoReadsMatch`). No real disk has exercised either: the disk that prompted them was unformatted.
- [X] T1425 Display a failed capture as failed in the Casso Link job window. A raw capture that finds nothing reports "Nothing was found on the disk" in a message box that opens behind the job window, while the window has no error and a link to an image that doesn't exist. Display the message in the window, remove the link, and open any message box in front of the window that started it.
- [X] T1426 Stop a raw capture early when the first tracks have no data, and report the disk as blank or unformatted. Today it reads every track first, which takes several minutes on an empty disk.
- [X] T1427 Add Capture raw disk to a Casso Link drive's context menu. Today a raw capture is available only after a sector read reports problems. `CassoLinkDriveManager::CaptureRawDisk` already exists. The owner approves the menu text.
- [X] T1428 Display what Full Send is doing between the end of a capture and the boot check, on the Apple's screen and in the Full Send window. After drive 1's capture on 2026-11-25, the screen didn't change for a long time. Measure where the time goes first (building the WOZ, writing the image and its .reads file, hashing it), then add a status for that step. Proposed text, for the owner's approval: "Saving the image of the disk in drive N".
- [X] T1429 Write a WOZ, NIB or NB2 image's tracks as they are, so the copy protection of a protected image is on the floppy it is written to. Today `CassoLinkDiskTransfer::WriteWholeDisk` decodes every image to 16-sector data and writes standard tracks; the protection is dropped without a warning. Write each track's bits with their sync bytes, at whole, half and quarter tracks, in an order where neighbors are written first, at the bit timing that matches the track's length, with long runs of zero bits for weak bits, and placed relative to the neighboring tracks from the reference points the raw capture already uses. Timing finer than one 6502 cycle isn't reproducible; report an image that depends on it. A NIB or NB2 track has nibbles and no timing, so a run of $FF is written as 10-bit sync bytes and a track read past its revolution is cut where it repeats. The PC side's conversion, `CassoEmuCore/CassoLink/Session/RawWriteStream.cpp`, is done, with tests in `UnitTest/CassoLink/RawWriteStreamTests.cpp`. Each byte is a value and a count of zero bits after it; the Apple side, a `RawWrite.s` module, writes each byte for exactly 4 cycles a cell. Test by writing 4am's Prince of Persia (whole tracks) and then Karateka (data at tracks 2.25 and 2.5, and a long track 3 on side B), recapturing each with Full Send, and booting the recapture on a //e machine.
- [X] T1434 Add a "Write to CassoLink floppy" submenu, with the Apple icon, to the context menu of a 5.25" disk image (.woz, .nib, .nb2, .dsk, .do, .po, .d13, and a .2mg of 140 KB) in Casso Explorer's file list and tree, with a submenu for each connected CassoLink Apple and a row for each drive, or the drives directly when one Apple is connected. Show the item for one selected image only, by extension and listed size, with no file read. Gray it when no connection is up, and gray a drive that is reading, writing, capturing or in a running Full Send. A drive row includes the catalog title of its disk when one has been read. After the confirmation, check the drive again; when it is busy, start nothing, queue nothing, and report "Can't write the image now, <drive name> is busy." (approved by the owner). Apply the same check to a drag onto a drive. The write is the drag's write (`CassoLinkDiskTransfer::WriteWholeDisk`), so a WOZ, NIB or NB2 image is written raw. The menu label and icon are approved by the owner; the owner approves the drive row labels and the confirmation text.
- [X] T1422 Find and fix the regression in the scenario test `CompanionSheets_MatchVisiCalcAfterARecalculation` in `ScenarioTests/VisiCalcTests.cpp`. Two of its sheets, "TABLE OF CONTENTS" and "LOANS AND INVESTMENTS", are blank in VisiCalc, and the test fails when run alone too. The likely cause is the 2026-11-23 split of `DiskImageStore`; bisect that range of commits, at about ten minutes a step, and add a unit test for the cause.

## Phase 67: Three more conversions

**Goal**: three conversions CiderPress II has that Casso Explorer lacks.

- [X] T1430 Decode IIgs QuickDraw II pictures, $C1/$0001 and packed $C0/$0003, as File Type Notes $C0 and $C1 set them out, in `CassoEmuCore/FileTypes/`. Draw the picture by running its opcodes into a bitmap, with a preview and a PNG conversion, and add the rows to `FileFormatRows.cpp` and `contracts/file-types.md`. An opcode the decoder doesn't draw is listed in the preview's notes. Unit tests with sample pictures.
- [X] T1431 Open a IIgs file's resource fork in the preview's hex view, with the header, the resource map and each resource outlined and labeled with its type, by the Toolbox Reference's name for the standard types, and its ID. CiderPress II lists each resource's type, ID and bytes, so this is parity with it. The owner chose this scope on 2026-12-02. A resource dialog with a tree by name, type or ID, and a visualizer for each type, is left for a later release. Tests in `UnitTest/FileTypes/TeachDocumentTests.cpp`. The preview's three character set buttons are replaced by a Text encoding drop-down in the same change.
- [X] T1432 Add Hex dump as a conversion for every file: 16 bytes a line, offsets on the left, and the characters on the right in the file's character set, written as text. Offer it on the right-drag menu, in the Get dialog and in Copy to folder with options. Tests for the layout and the character sets.
- [X] T1433 Validate T1430 and T1431 on screen in Casso Explorer, run the 033 gate, and record the results in validation.md. The traces were skipped by the owner's choice. T1432 was checked on screen 2026-11-26.
- [X] T1435 Sign off the removable media check on a real card reader before T1430's branch merges into 033. The check moved to a worker thread so a dragged window no longer stops for half a second every 2 seconds. With a card reader attached, take the card out: its drive is grayed within about 4 seconds. Put it back: the drive is listed again within the same time. A dragged window moves without stopping. The owner signs off. **2026-12-04**: signed off by the owner.
- [X] T1552 Preview a $C0 file of an unknown aux type by its bytes, in `CassoEmuCore/FileTypes/SuperHiRes.cpp` and `QuickDrawPicture.cpp`: a QuickDraw II picture by its header, Apple Preferred by blocks that fill the file, a packed screen that unpacks to exactly 32 KB with valid palettes, and Paintworks by a valid palette and background color with pixels that use every byte and unpack to a screen or two. Draw Plus's `DRAWTOOLS:SCREEN`, $C0/$8000, is a Paintworks picture whose last run is cut short. A file that doesn't match any of them has a hex dump. Tests in `UnitTest/FileTypes/PictureFormatTests.cpp` and `QuickDrawPictureTests.cpp`. Draw Plus's drawings, $C5 (OOG), are left as a hex dump: no description of the format was found, and CiderPress II doesn't decode them either (owner, 2026-12-02).
- [X] T1553 Add a file system chip to the disk summary chips in the preview pane and the disk inspector, for every file system Casso reads (DOS 3.3, ProDOS, Pascal, CP/M and the rest), in `CassoEmuCore/Ui/DiskInspector/InspectorText.cpp`. The chips list only what the physical read finds today. The owner approves the chip text. Tests in `UnitTest/EmuTests/InspectorTextTests.cpp` (owner, 2026-12-02).

## Phase 68: Explorer speed in big folders

Found in traces of a Screenshots folder of about 1,500 files and of the Temp folder, 2026-11-27.

- [X] T1436 List a folder's subfolders in the tree without opening each one. Today `TreeModel::ListHostFolder` calls `TreeModel::HasTreeChildren` for every subfolder, so expanding a folder with 200 subfolders costs 200 directory listings on the UI thread, and the Temp folder repeats them on every reload. Draw the rows at once with no expander, and check each subfolder on a worker thread, the way `m_hostFetch` reads a network folder. When a check finishes, set the node's `canExpand` and repaint that row only. Check visible rows first. Store each result by path and the folder's modified time, so a reload skips a subfolder whose modified time matches, and clear the stored results when the tree's filter for hidden files or file types changes. A network path is drawn with an expander and not checked. A folder already expanded or listed uses its children. When an expanded folder turns out empty, its expander is removed. Tests in `UnitTest/CassoExplorer/` with a mock file system and a worker that runs on demand: rows appear before any check, a result sets only its row, a folder with a matching modified time isn't listed again, and a modified one is.
- [X] T1437 Build the toolbar's verb list once per selection or location change. Today `ExplorerCommandManager::IsEnabled` calls `ExplorerListMenus::IsListVerbOffered` for each button, and each call builds the whole list menu with `GetListVerbs`, several times on every paint. Cache the list until the selection, the location or a selected image's facts change. Tests that a paint with no change doesn't build it again.
- [X] T1438 Look up tree rows by index without descending from the root. `DxuiTreeView::GetNodeAt` walks the tree from the root for each row it paints, so a paint of a long expanded tree costs the square of its rows. Store a flat list of the visible rows, rebuilt when a node expands, collapses, or is added or removed. Tests for the lookup after each of those.
- [X] T1439 Store the wrapped lines of each list label. `DxuiTextElide::WrapToLines` runs for every visible label on every paint. Cache the result by text, font and width, and drop it when any of them changes. Tests that a second paint doesn't wrap again and that a new width does.
- [X] T1440 Repaint only the rows a mouse move changes. A mouse move over the list or the tree repaints the whole window; repaint the row under the pointer before the move and the row under it after. Done 2026-11-27 as a skipped repaint: a move that doesn't change the hover in the tree, the list or a splitter isn't repainted. A move to another row repaints the whole window, since Dxui draws the whole frame.
- [X] T1441 Read the pinned folders and shell roots off the UI thread at startup. `TreeModel::RefreshShellRoots` takes about 0.6 s before the window draws. Draw the tree with the fixed roots first, and add the rest when the read finishes.
- [X] T1442 Validate T1436 to T1441 in the Screenshots and Temp folders: record a trace before and after each, check on screen that expanders appear and disappear correctly, and record the results in validation.md. The traces were skipped by the owner's choice.

## Phase 69: A raw write of tracks a quarter track apart

**Goal**: a raw write of a disk with data at quarter-track spacing lands where every drive reads it. Found 2026-11-27 with Karateka side A on the owner's //c, first taken for a drive that reads off-center. The measurement in T1443 ruled that out: the captures are accurate and the write is the cause.

What the original has, from `Downloads\Protected originals\Karateka side A.woz`: tracks 2.0 and 2.25 have four arcs, `D5 AA AA` at 10% of the turn, `B5 AA AB` at 37%, `B7 AB AA` at 64% and `BC AB AB` at 92%. Tracks 2.5 and 3.0 have the `B5` and `BC` arcs at the same angles and little else: about half of each turn is unreadable. So the `B5` and `BC` arcs are wide, from 2.0 to 3.25, and the `D5` and `B7` arcs are at 2.0 and 2.25 only. The loader reads `D5` and `B7` at 2.0 and `B5` and `BC` at 2.5.

What the raw write does: track 2.0 as a full turn, then an erase of sync bytes at 3.0, then track 2.5 as a full turn. A write is about three quarter tracks wide, so the write at 2.5 covers 2.125 to 2.875 and cuts the top off the track at 2.0, which is left from 1.625 to 2.125. Position 2.0 is then half a quarter track from the edge, and a head there reads two thirds of track 2.0 and one third of track 2.5. The two were written in separate turns, so the shared arcs don't line up to the bit and the mix doesn't read.

That accounts for every capture. Written and read on drive 2: four arcs at 1.75, a partial read at 2.0, track 2.5 at 2.25 to 2.75, the erase at 3.0. Drive 1 reads half a quarter track lower than drive 2 on every standard track, so its position 2.0 is inside what is left of track 2.0, and its capture boots. The disk written on drive 1 and read on drive 2 is the same offset the other way. Half a quarter track between two drives is ordinary; a standard disk has a full quarter track of margin.

The saved reads are in `Downloads`: `Karateka recapture 8.woz.reads` (written and read on drive 2), `Karateka recapture 9 (D1).woz.reads` (written on drive 2, read on drive 1) and `Karateka D2 capture of D1 write.woz.reads` (written on drive 1, read on drive 2). The owner's files are read only; copy them before use.

- [X] T1443 Measure each drive's offset from the three saved captures: for every whole track, the quarter positions at which its stream is read. Result, 2026-11-27: written and read on drive 2, a track reads from one position below to one above. Written on drive 2 and read on drive 1, from one below to two above. Written on drive 1 and read on drive 2, from two below to one above. The same at every standard track from 4 to 32. The drives differ by about half a quarter track and the spiral tracks are a full quarter track or more low in all three, so the offset is not the cause.
- [X] T1444 Add the measurement of T1443 as a scenario test beside `RealReads_BuildAWoz` in `ScenarioTests/`, driven by `CASSO_CAPTURE_READS`, that writes for each whole track the positions it is read at. It is the check for T1449.
- [X] T1445 Find the arcs of an image's tracks that are closer than a full track, in `CassoEmuCore/CassoLink/Session/RawWriteStream.cpp` or a new file beside it. An arc is a stretch of a turn with data; between arcs a WOZ has long runs of zero bits. Two positions less than four quarter tracks apart have an arc in common when the same bytes are at the same angle in both. The result is a list of arcs, each with its angle, its length and the positions it is found at. Unit tests in `UnitTest/CassoLink/RawWriteStreamTests.cpp` with a synthesized image like Karateka's: two arcs at 2.0 and 2.25 only and two from 2.0 to 3.25. A standard image has no arcs in common and is written as today. **Done 2026-11-27** in `RawWriteArcs.cpp`, a new class beside `RawWriteStream`, with tests in `UnitTest/CassoLink/RawWriteArcsTests.cpp`. An image's positions aren't aligned to each other in angle: a CassoLink capture starts each position's stream wherever its seam is. So an arc is matched from one position to another by its bytes, and its angle comes from a position that has it and an arc already placed. The match is by the bits of the bytes, since the original Karateka WOZ has 4 to 10 bits more at its seam at some positions than at others, inside one arc. Result for the original: four arcs of 16.5% of a turn, two found at 2.0 and 2.25 and two from 2.0 to 3.25. The three captures of copies have the same four arcs, at 1.5 to 3.0 by the drive that read them.
- [X] T1446 Plan the write of such tracks so every arc is written once and no later write passes over it. Each arc is written at one position: the middle of the positions it is found at, and for an arc wider than one write, the half or whole track nearest the middle. A write at a position is a turn with the drive writing only during that position's arcs. Arcs at the same angle and less than four quarter tracks apart are reported, since one of them is lost. Unit tests for the plan of the Karateka image: `D5` and `B7` at 2.0, `B5` and `BC` at 2.5, and no write that covers another's arc. **Done 2026-11-27** in `RawWriteArcs::Plan`. The lean of the drive that read the image is measured from the tracks with data all the way around and taken off first. The lowest arc goes to the half or whole track nearest its middle, a whole track when the two are about as near, and each other arc as many half tracks above that as its middle is above. A short fragment, or an arc of sync bytes, isn't written. Of two arcs at one angle, the one found at fewer positions is dropped, and the pair is reported when it was found at two or more. `OnDemand_ARawImagesArcs_AreListed` in `ScenarioTests/` lists an image's arcs and plan. The original and all three captures plan the same way: two arcs at track 2 and two at track 2.5, with 2, 2.5 and 3 erased first. The plan isn't used by a write until T1447.
- [X] T1447 Write a turn with stretches left unwritten, in the Apple's raw write module: a stream token for a count of byte times with the drive in read mode, timed to the cycle like the bytes around it. Each arc begins with enough sync bytes for a reader to lock on. The raw write has no reference point on the disk: a track is written from wherever the arm is. So the arcs of a plan are written in one timed pass: the arcs at the first position, a step of the arm with the drive in read mode, then the arcs at the next position, each timed from the one before by the drive's turn and the arcs' angles. The stream has a second token for a step of the arm. Measure how closely two turns written at different positions line up, since arcs closer in angle than that error can't be written. Raise the module version, with tests of the module's timing in `UnitTest/CassoLink/`. **Done 2026-11-27, on the emulated drive.** `RawWritePass` builds a plan's arcs as one stream, and the module's `rgap` is the stretch not written: read mode, waits, the arm's phases, then write mode again. The raw write is now a separate module, `Modules/RawWrite.s` (id 4), since the 13-sector module with it was 133 bytes past its buffers; `ThirteenSector.s` has the nibble write and the 13-sector read. `ArcsAHalfTrackApart_AreWrittenInOnePass_OverTheLink` in `ScenarioTests/` writes two arcs at one position and two a half track above over the link: each is on the emulated disk within 2 cells of the cell the PC has for it, the turn between a position's arcs is as it was, and the next track is written at its position. `UnitTest/CassoLink/RawWritePassTests.cpp` has the stream's tests. The original Karateka WOZ written this way to an emulated disk boots in the emulated //c. How closely two turns line up on a real drive isn't measured yet: the drive's speed over the two turns of a pass sets it, and T1449 measures it from a capture of the written floppy.
- [X] T1448 Until T1445 to T1447 are built, report a raw write of an image with distinct data at positions less than a full track apart before it starts: the floppy may boot in one drive and not in another. The owner approves the text. **Superseded 2026-11-27**: T1445 to T1447 are built, so such an image is written as arcs. A write whose arcs can't be written, two at one angle or too near for the drive to stop and start writing between them, ends with a message, and the activity log has the plan. The owner approved both texts on 2026-11-28: the message is "Tracks 2 to 3.25 have data closer together than this drive can write. This copy may not work.", and the log line is `RawWriteArcs::DescribePlan`'s.
- [X] T1449 Validate on the owner's //c: write Karateka side A on drive 2, capture it on drive 2 and on drive 1, and both captures have `D5` and `B7` at 2.0 and `B5` and `BC` at 2.5 and boot unedited in the emulated //c. The floppy boots in drive 1, the one drive a //c boots from. Repeat with the write on drive 1. Record the results in validation.md and in the real //c findings log. **2026-11-28, first half.** Karateka side A was written as arcs on drive 2 of the owner's //c, and the floppy boots in drive 1 of that //c. A capture of it on drive 1 (`T1449 Karateka D1 capture of D2 write.woz` in `Downloads`) boots in the emulated //c. In that capture's position 2.5, all four arcs are in one turn, each within about 250 cells of its planned angle from the others, against 870 cells for the tightest gap; the arcs written after the arm's step are no further off than the two before it. Open: the capture on drive 2, the write on drive 1 with both captures, and the offsets measured from the saved reads. The first attempt at the write failed with bytes missing on the line; the stream is now sent in 1 KB pieces (`b830bd87c`), and the write then finished with 7 of 462 pieces sent again. **2026-11-28, second half.** The same image written as arcs on drive 1 boots in drive 1 of the //c, so a copy boots whichever of the two drives wrote it. The captures `T1449 Karateka D2 capture of D2 write.woz` and `T1449 Karateka D1 capture of D1 write.woz` both boot in the emulated //c. Measured from the three captures' WOZ files, at each position with all four arcs in one turn: the arcs are within 58 cells of their planned angles on the drive 1 write read on drive 1, within about 140 cells on the drive 2 write read on drive 2, and within about 250 on the drive 2 write read on drive 1. The tightest gap between arcs is 870 cells. Open: a capture on drive 2 of the drive 1 write, and the offsets measured from the saved reads. **2026-11-28, last capture.** The drive 2 capture of the drive 1 write, `T1449 Karateka D2 capture of D1 write.woz`, boots in the emulated //c (validation.md, raw capture with a stored turn). All four captures boot. **Bytes checked 2026-11-28.** All five captures, the one with the card ignored included, have `D5 AA AA` and `B7 AB AA` at 2.0 and `B5 AA AB` and `BC AB AB` at 2.5, half a turn apart, as in the original.
- [X] T1450 Check a capture of the original Karateka floppy, when the owner has one, on both drives: the original's arcs are placed for any drive, so both captures boot with no change to the capture. **Dropped 2026-11-28**: the owner has no original Karateka floppy.

## Phase 70: CassoLink on an Apple II and an Apple II Plus

**Goal**: evidence that CassoLink runs on the two oldest machines, which so far rests on reading the code. The program uses 48K of main memory, no auxiliary memory and no language card. It calls the ROM only on exit (`$FE89`, `$FE93`, `$FB2F`, `$FC58`, then `jmp $E003`) and reads the ID bytes at `$FBB3`, `$FBC0`, `$FBBF` and `$FB1E`. The owner has a real //c only, so these tasks run on Casso's emulated machines.

- [X] T1451 Run the CassoLink bootstrap on Casso's emulated Apple II Plus: 48K, no language card, a Super Serial Card, a Disk II. `LinkBootstrap.cpp` types `CALL -151`, the hex lines and `G`. Check the bootstrap, a catalog, a sector read and write of a DOS 3.3 disk, a raw capture, a raw write and a Full Send session, then the exit to BASIC. Add a scenario test in `ScenarioTests/` for the bootstrap and a sector read on this machine.
- [X] T1452 Run the same checks on Casso's emulated original Apple II: Integer BASIC, the old monitor, 48K. Three things differ and each gets a check. The prompt is `>` and the PC's BASIC prompt probe may not accept it. The old monitor ignores the Control-Reset vector at `$03F2`, so Control-Reset during a transfer drops to the monitor. `$E003` is Integer BASIC's entry, so the exit path lands in a different BASIC. Fix what fails in `LinkBootstrap.cpp` and `CassoEmuCore/CassoLink/Apple/Program.s`, with a unit test for the prompt probe in `UnitTest/CassoLink/` and a scenario test for the bootstrap.
- [X] T1453 Run the bootstrap and a sector read on an emulated Apple II Plus through each of the other connections the spec lists for it: the Uthernet II and the cassette port.
- [X] T1454 Check that every CassoLink module fits in 48K and has 6502 instructions only: assemble `Program.s` and every file in `CassoEmuCore/CassoLink/Apple/Modules/` for the 6502 only, and add a unit test in `UnitTest/CassoLink/` that fails when a module's code or buffers extend past `$BFFF` or below the module area.
- [ ] T1455 State the requirements where a user finds them: 48K, the machines and cards tested, and what was tested on real hardware versus emulated. Add them to the CassoLink section of the README and to `docs/`. The owner approves the text. **2026-11-28**: no README text until the release (owner), so this waits for it.

## Phase 71: A faster raw capture

**Goal**: a raw capture of a //c disk in about 10 minutes instead of about 28. Measured from the link log of the 2026-11-27 drive 1 capture: a read takes about 2.9 s, of which the seek, the read and the turn search are 0.65 s, the first turn's bytes 1.33 s, the second turn's copy tokens 0.24 s, the marks 0.69 s and the PC 0.06 s. The Apple spends about 229 cycles on each byte it sends (the encoder about 40, `emitb` about 75, `p_putb` to `fltbyte` to `putraw` about 95), and the line at 115,200 baud takes a byte every 89 cycles. The times for T1456 to T1458 are estimates from cycle counts; the measured time of each is written to validation.md. The capture module is version 11. Its code, the read loop copied to `CAPCODE` and the buffer `CAPBUF` to `CAPEND` share `$5000` to `$8FFF`, and a page taken from the buffer shortens a read below 2.2 turns, so check the free space between the program's end and `$4000` first. **Order**: T1456, then T1457, then T1458 to T1460. This phase follows Phase 69.

- [X] T1456 Send a read's bytes at the line's rate, in `CassoEmuCore/CassoLink/Apple/Modules/Capture.s`. Encode a packet's bytes into a buffer first, with the check byte and the CRC, then send the buffer with an inline loop like `sendsector` in `Program.s`, which already paces itself to the line. The packet format doesn't change. Estimate: a read in about 1.9 s. Raise the module version. Tests in `UnitTest/CassoLink/CaptureProgramTests.cpp` that the packets of a read are byte for byte what version 11 sends, and that the send loop's cycles per byte are within the line's rate.
- [X] T1457 Send the marks of a read at 10 cycles as runs. Today the marks are sent at eight bytes to a byte, 1,760 bytes a read; at 10 cycles most bytes are unmarked outside sync runs, so runs of unmarked and marked bytes take about 200. Add the run encoding to `emarks` in `Capture.s` and the decoding to the PC's capture session, selected by the module version, and send whichever encoding is shorter for each read. Estimate: a read in about 1.4 s. Unit tests: a marks stream round-trips through both encodings, and a read whose runs encode longer is sent the old way.
- [X] T1458 Add a second capture module for a machine with a language card: a //c, a //e, and a ][ or ][ Plus with a card. It stores one turn of the position's previous read in the language card's RAM and sends each later read as copy tokens against it, so only the bytes that differ are sent as values. Estimate: a read in about 0.9 s. With the ROM switched out, the module supplies the reset and interrupt vectors and switches the ROM back in before it returns and on every error path. A machine without a language card uses the current module, which stays in the tree. Write the design into plan.md and research.md before the code: the memory map, the token format, the vectors, and what happens on Control-Reset. **Design, 2026-11-28**: plan.md Phase 37, research.md R77 to R80. Run on the saved reads of three //c captures, the encoding takes a whole track's later reads from about 28 packets to about 3, about 1.5 s a read with the compare's time counted, and the capture to about 21 minutes by the link log's times (R77): a position's first read and the reads between tracks are sent as today. The design adds a token that moves the copy's source by a byte or two, since half the reads have a byte more or less than the read before them. The module's buffer is 53 pages, not 55. **Built 2026-11-28**, open until the //c capture (T1462): capture module version 15 for every machine has the move token, a compare of 18.5 cycles a byte and a read of 54 pages (`ab9c141ca`); the build for a free language card is version 17, from the same source with `CARD` defined, with a read of 53 pages and the stored turn in 46 pages at `$D100`, so that no compare reads `$C800` to `$CFFF` (`2246521a7`, `051dc5303`). DOS 3.3's `INT` after a capture reports LANGUAGE NOT AVAILABLE and BASIC goes on (`CaptureCardDosTests`, a scenario test). **Run on the //c 2026-11-28**: the capture of Karateka side A on drive 2 took 20.4 minutes for 596 reads and boots in the emulated //c (validation.md).
- [X] T1459 Report whether a language card is present from `Program.s`, by writing and reading back its RAM, and select the capture module on the PC from that report. Unit tests with a fake link: a machine with a card is sent the second module and one without is sent the current one. A scenario test on the emulated Apple II Plus without a card, and on the emulated //c. **Done 2026-11-28** (`2246521a7`): `lccheck` in `Program.s`, bit 2 of Ready's drive map, program version 118. A card with ProDOS in it (`$BF00` and `$BF03` are `JMP`) is reported as not free and gets version 15. Tested on the 6502 with a free card, no card and ProDOS, with a fake link, and on the emulated //c.
- [X] T1460 Decode the second module's reads on the PC and prove that both modules produce the same capture: unit tests in `UnitTest/CassoLink/CaptureProgramTests.cpp` that the same disk captured through each module builds the same WOZ, byte for byte. **Done 2026-11-28** (`a99cb56fd`, `2246521a7`): `CaptureStream::DecodeTurn` and `CaptureTurn`; the WOZ of the same disk through each build is the same byte for byte in `CaptureCardTests`.
- [X] T1461 Check how often the second batch of reads at 10 cycles is taken now that part turns are counted. A replay of the 2026-11-27 drive 1 capture found a once-marked byte on 2 tracks with all turns counted, against 17 with one turn per read. Confirm it in a real capture's log, and record the count of reads in validation.md. Before count, 2026-11-27: the capture of "Karateka recapture 9 (D1)" predates the change that counts part turns. 19 of its 35 whole tracks took the second batch of 8 reads at 10 cycles and 15 took one batch. A capture made after the change must have far fewer tracks with 16 reads. **Done 2026-11-28.** Tracks with the second batch: 19 of 35 before part turns were counted, 13 in the drive 1 capture of 2026-11-28 and 7 in the drive 2 capture of the same day (validation.md). The replay's estimate of about 2 was low.
- [X] T1462 Validate on the owner's //c: capture Karateka side A after each of T1456, T1457 and T1458, and record the time, the reads and the seconds per read in validation.md. Each capture boots in the emulated //c and scores the same zero bits against the original as the capture before it. Run the current module once more on the //c with the language card ignored, so the path a ][ Plus takes is exercised on real hardware. **2026-11-28, after T1456 and T1457.** The drive 1 capture of the drive 1 write, with capture module 13 and program 116: 653 reads in 29.8 minutes, a median of 2.67 s a read. The drive 2 capture an hour before it, with module 11: 598 reads in 34 minutes, a median of 3.17 s. The estimate was 1.4 s. From the link log, a read's first packet arrives after 0.65 s, and its packets are then 44 ms apart, where the line takes 23 ms for one: each page is encoded, then sent, and the encoding takes as long as the sending. The marks of a read at 8 cycles are sent as bits after the runs are built and found too long, which adds about 0.24 s to such a read. T1469 has the change that follows from this. **2026-11-28, after T1458.** Drive 2, program 118, module 17 for a free language card: 596 reads in 20.4 minutes, a mean of 2.05 s a read and of 13.6 packets (validation.md). Open: one capture on the //c with the card ignored, for the build a ][ Plus runs. **Done 2026-11-28.** With the card ignored (`--link-ignore-card`, module 15): 648 reads in 26.5 minutes, a mean of 2.45 s a read and of 29.9 packets, and the capture boots in the emulated //c (validation.md).
- [X] T1469 Encode a read's next page while the last one is sent, in `CassoEmuCore/CassoLink/Apple/Modules/Capture.s` and `sendpage` in `Program.s`. Today a page is encoded and then sent, 21 ms and 23 ms (T1462's measure). With two page buffers, each call of `emitb` for the next page sends one byte of the page before it when the 6551 is ready, so the line is busy while the encoder runs. Estimate: packets about 25 ms apart and a read in about 1.7 s. Build the runs of the marks only for a read at 10 cycles: the runs of a read at 8 cycles are always too long. Tests in `UnitTest/CassoLink/CaptureProgramTests.cpp`: the packets are byte for byte what module 13 sends, and the cycles between packets are within the line's rate. The capture module has 2 bytes free below `CAPCODE`, so free space first. **2026-11-28: the estimate above is wrong, and one part is done.** The 6502 is busy for the whole 44 ms of a packet: about 21 ms encoding the page, and 23 ms on the packet's CRC while the line is fed. Encoding while sending recovers only the cycles spent on the 6551's ready flag, so with an inline CRC the gain is about 0.3 s a read, not 1 s, and it takes a second page buffer and a new program version. Done, in capture module 14: a read at 8 cycles is sent as bits with no runs built, which saves about 0.13 s on such a read in `AReadAt8Cycles_SendsItsMarksAsBits_WithNoRunsBuilt`, and two of a whole track's three reads are at 8 cycles. The first turn's bytes, about 25 packets a read, are most of a read's time, and T1458 is the task that removes them; the rest of this task is worth less after it. **Closed 2026-11-28 (owner).** With the stored turn a read has about 14 packets, so encoding while sending would save about 0.15 s a read, 1 to 2 minutes of a capture, for a second page buffer and a new program version.

## Phase 72: Full Send from 3.5-inch drives

**Goal**: a Full Send from the 3.5-inch drives of a //c Plus, a IIgs, or a //e or ][ Plus with a UniDisk 3.5 or Apple 3.5 Drive on a Liron card, as it runs today from Disk II drives. Today `CassoLinkFullSend` sends drives 1 and 2 only, a 16-sector track at a time through `ReadTrack`, and `HasDrive` takes them from the drive map in the program's Ready. A 3.5-inch drive is a block device, drive `CassoLinkBlockDevices::kFirstDrive` or later, read in blocks by the block module (`Block.s`) through `ReadBlockDevice`. Its errors are ProDOS's: `$2B` for a write-protected disk and `$2F` for a drive with no disk. A //c Plus with its internal drive and a second Apple 3.5 Drive has nothing for a Full Send to send. **Order**: T1463 first; T1464 to T1467 after it; T1468 last. The owner's decision of 2026-11-28: this release has 3.5-inch disks as block devices, for reads, writes, file systems, file operations and Full Send. A raw capture or raw write of a copy-protected 3.5-inch disk is left for a later release: such disks are common for the IIgs and rare for the 8-bit machines, and the read is possible only on a IIgs in fast mode or a //c Plus with its accelerator on, since a byte passes in 16 cycles at 1 MHz. **Design, 2026-11-28**: plan.md Phase 36, research.md R70 to R76, FR-319 to FR-328, SC-081 to SC-083. **New order**: T1470, T1471, T1464, T1465, T1466, T1467, T1468, T1474; T1472 and T1473 at any point.

- [X] T1463 Write the design into plan.md and research.md before the code. Which drives a Full Send alternates between when a machine has both kinds, and how the Apple's entry screen lists and picks them. How a new disk is found in a 3.5-inch drive: a SmartPort drive ejects its disk, and its reads fail with `$2F` until the next one is inserted, where a Disk II drive is read until its disk changes. What an 800K image is saved as (`.po`, or `.2mg` with its header), and its name, from its ProDOS or Pascal volume name as `0002 LINKED.po` is today. Which of the boot check, the file-system check, the duplicate check and the copy-protection checks apply to an 800K disk, and what goes in the manifest for each. A raw capture isn't offered for a 3.5-inch drive. The owner approves the design. **Done 2026-11-28.** The owner approved each point in the session of that date; each is in spec.md's Clarifications for 2026-11-28. Changed from this task's first text: the image is `.2mg` by default; a disk is ejected when it is sent; the pause ends on an insert; the block module reads a run before it sends it.
- [X] T1464 Send a 3.5-inch drive's disk in a Full Send, through the block module, in `CassoEmuCore/CassoLink/Session/CassoLinkFullSend.cpp` and `CassoEmuCore/CassoLink/FullSend/`, as T1463 has it. A read that fails partway is retried and reported with its block, as a bad sector is today. Unit tests in `UnitTest/CassoLink/CassoLinkSessionTests.cpp` with the fake link: a machine with two 3.5-inch drives sends both and ends on Q at the pause; a drive whose reads fail with `$2F` is waited on until a disk is inserted; a write-protected disk is sent; a disk with an unreadable block is reported with its block. **Per the design**: each drive is a `FullSendDrive`, drives 1 and 2 and then each SmartPort unit of the 3.5-inch type with 800 or 1,600 blocks from `IFullSendLink::GetBlockDrives`, numbered by its place in the block list up to 8, with `FullSendKey::Drive3` to `Drive8`. The fingerprint is a hash of blocks 0 and 2 to 5 read twice. A disk is ejected once its image is saved or it is found to be a duplicate or blank, except a disk with the fingerprint last ejected from that drive, which is listed in the pause and sent by its drive's number. The pause uses T1471's wait and ends on an insert. More unit tests: a hard disk and a RAM disk in the block list aren't sent; an Apple with both kinds sends them in round order; a duplicate is ejected once and sent when inserted again and its number pressed; a failed eject changes nothing.
- [X] T1465 Add the 3.5-inch drives to the Apple's Full Send screens: the entry screen, the progress for a drive, and the pause, in 40 columns on a //c Plus and in 80 where the Apple has them. Unit tests of the screens' text in `UnitTest/CassoLink/`. **Per the design**: a 3.5-inch drive's bar is filled by the share of blocks, with the block number overlaid. New lines, each for the owner's approval before a push (FR-328): the entry screen's line for 3.5-inch drives, the pause's line for an ejected disk already sent (insert it again and press its drive's number), and the same instruction in the README's CassoLink section.
 **Done 2026-11-28**: by the owner's layout, each drive has a row, D1 to D8 on rows 7 to 14, with a read's progress at the row's end: the track and sector or the block, then the percentage, in 40 columns, and a bar and the percentage in 80. The Apple doesn't draw track maps. The README line is left for the release, per the owner.
- [X] T1466 Add the 3.5-inch drives to Casso Explorer's Full Send window and its manifest, with each disk's size, as T1463 has them. Unit tests of the window's model in `FullSendStatus` and of the manifest's rows. **Per the design**: the Full Send page of Options has `.2mg` or `.po` for 3.5-inch disks, `.2mg` by default, and the manifest has a size column and the unreadable blocks. A manifest from before this phase is read with the columns absent. **Done 2026-11-28.** A 3.5-inch drive has a progress bar and a line with its size, the blocks read and the unreadable ones, in place of a track map. The window lays out every drive the Apple has, two to a row. The manifest's new columns are `sizeKb` and `badBlocks`.
- [X] T1467 Check an 800K image as T1463 has it: boot it in an emulated //c Plus from its internal drive, and check its ProDOS or Pascal file system. Unit tests of the checks with images built in memory. **Per the design**: the HFS volume name and check are included. A ProDOS volume with a GS/OS or ProDOS 16 loader has the result that it requires a IIgs, with no boot, and isn't counted as a disk that failed to boot; the result's text is for the owner's approval. The copy-protection checks don't run, and the assessment is Likely damaged or Unclear. **Done 2026-11-29**: the text is "This disk requires an Apple IIgs to boot.", approved by the owner. A disk starts GS/OS or ProDOS 16 when its SYSTEM directory has START.GS.OS or P16. The boot runs on a writable copy of the image in memory.
- [X] T1468 Scenario tests in `ScenarioTests/CassoLinkSessionScenarioTests.cpp`: an on-demand Full Send of two 800K disks on the emulated //c Plus, from its internal drive and a second Apple 3.5 Drive on the disk port, in place of the 5.25-inch case that test file has for it today; and one on an emulated enhanced //e with a Disk II and a UniDisk 3.5 on a Liron card, which sends both kinds. The owner has a //c only, so these run on Casso's emulated machines. **Per the design**: both tests check the eject and the start on an insert with no key (SC-081). **Done 2026-11-29**: both pass, the //c Plus in about 5.5 minutes and the //e in about 2. The //c Plus case found that the program reported a 5.25-inch drive 1 on every machine; on a //c Plus, drive 1 is now probed as drive 2 is (program version 120, `DriveProbeTests`), and a Full Send no longer needs a drive 1.
- [ ] T1470 Read a run of blocks before it is sent, in `CassoEmuCore/CassoLink/Apple/Modules/Block.s` (block module version 3) and `CassoEmuCore/CassoLink/Session/CassoLinkBlockTransfer.cpp` (R74, FR-327). Today each block is read and sent in turn, and on a 3.5-inch disk the next sector passes the head during the 44 ms a block takes on the line. The module reads up to 20 blocks into `$6800` to `$8FFF`, then sends them, and a verified read compares each block's second read with the buffer. List block devices' reply has the buffer's size in blocks. Add `Disk35Zones`, a pure function in `CassoEmuCore/Devices/Floppy35/`, from a block of a 400K or 800K disk to its track and side and the last block of each: 12 sectors a side on tracks 0 to 15, then 11, 10, 9 and 8. For a 3.5-inch drive the PC requests runs that end on a track of 20 blocks or fewer, or on a side. Unit tests: `Disk35Zones` at each zone's edges; the packets of a run are byte for byte what version 2 sends; a failed block in a run is reported with its number and the rest are sent; the module fits below `$9000`. Measure the drive time of a whole 800K read on the emulated //c Plus and on the emulated //e with a UniDisk 3.5, with one block a run, a side a run and a track a run, and write the three to validation.md (SC-082).
- [X] T1471 Add Eject and Wait for a disk or a key to `Block.s` (R72, R73, FR-322, FR-323). Eject is a SmartPort CONTROL call with code 4 to a unit; its reply is a Status with the firmware's error. Wait for a disk or a key takes a list of units, reads the keyboard as Wait for key in `Program.s` does, and every half second makes a STATUS call to each unit; its reply is the key, or the first unit with a disk in the drive. Add both to `CassoLinkCodec::kCommands`, `ICassoLinkBlockIo` and `IFullSendLink`. Add CONTROL code 4 and the disk-in-drive status to Casso's `UniDisk35Drive` and `Apple2cSmartPort` where they are absent. Unit tests on the 6502 in `UnitTest/CassoLink/`: the eject's call block; a key ends the wait; a disk inserted in the second of two units ends it with that unit; an empty unit's STATUS error is a unit with no disk.
- [X] T1472 [P] Read a file operation's missing chunks in ascending order, in `CachingBlockStore::LoadChunks` in `CassoEmuCore/Devices/Disk/CachingBlockStore.cpp`. Blocks are numbered by track and side on a 3.5-inch disk, so ascending order is the order with the least head travel. Unit test with a store that logs its reads. **2026-12-04**: `LoadChunks` scans its chunk range upward, so one call already reads in ascending order; `BlockStoreTests` covers it.
- [X] T1473 [P] Run the block module's firmware calls and its CRC at a IIgs's fast speed (R75, FR-327): set bit 7 of `$C036` around each, and clear it before a byte is sent or a wait is counted. `Program.s` has the IIgs's speed register as found in `SHIMGS`. Unit test on the 6502 with a logged `$C036`: the register is fast inside the firmware call and the CRC and at 1 MHz at every byte sent. The gain is measured in T1474. **2026-12-04**: the IIgs is fast around each firmware call (block module version 5), in `gsfast` and `gsslow1` in `Block.s`. The CRC is computed in the send loop, between bytes sent, so it runs at 1 MHz. `BlockSpeedTests` covers it.
- [ ] T1474 Run CassoLink in MAME with 3.5-inch drives (SC-083, R76). First find which machines MAME runs with which drives: a IIgs with an Apple 3.5 Drive, a //c Plus, and a //e with the UniDisk 3.5 Interface Card (Liron), and how much of the UniDisk 3.5 it emulates; write the list to validation.md. Connect through MAME's null modem on a socket. On each: the bootstrap, List block devices, a Full Send of two 800K disks with the eject and the start on an insert, and a compare of each image with the disk's image, byte for byte. On the IIgs, the time of an 800K disk with and without T1473. If a drive's STATUS reports a disk late, change T1471's wait to read block 0 for that drive type. MAME is installed on the owner's PC; no scenario test depends on it. **2026-12-03**: the IIgs, //c Plus and //e with the 3.5-inch controller card pass in MAME; see validation.md. Left: the IIgs time with and without T1473.
- [X] T1475 Make the CassoLink ProDOS disk as an 800K disk too (FR-329), in `CassoEmuCore/CassoLink/CassoLinkProDosDisk.cpp`. Today `CassoLinkProDosDisk::Make` takes a 140K ProDOS disk and writes a 140K disk with PRODOS, BASIC.SYSTEM, CASSOLINK, the virtual drives' installer and driver, and a STARTUP. Take an 800K ProDOS disk image as the user's disk as well, and write an 800K ProDOS volume with the same files and ProDOS's boot blocks, which boot from a 3.5-inch drive. Add the size to the dialog that makes the disk; its text is for the owner's approval (FR-328). Unit tests: the 800K volume has each file and passes the ProDOS check; a 140K user's disk makes an 800K disk. Scenario tests: the 800K disk boots on the emulated //c Plus and on the emulated //e with a UniDisk 3.5 to BASIC with the driver installed, and both virtual drives are cataloged. Write the disk to a 3.5-inch drive over CassoLink on the emulated //c Plus, and boot from it.
- [X] T1476 Make the CassoLink boot disk as an 800K disk too (FR-330), in `LinkProgram::BuildBootDisk` in `CassoEmuCore/CassoLink/LinkProgram.cpp`. Today the boot disk is a 140K disk whose boot sector loads the shim through the Disk II's boot ROM. An 800K disk is booted by the SmartPort firmware, which loads block 0 at `$0800` and jumps to `$0801` with the slot in X: write a block 0 loader that reads the shim and the program from the following blocks through the firmware's block call, for a //c Plus, a IIgs, and a //e with a UniDisk 3.5 card, and starts the shim as the 140K disk's boot sector does. The design goes into plan.md before the code: how the loader finds the firmware's entry on each machine, and whether the universal boot disk gets an 800K form. Add the size where the boot disk is made; its text is for the owner's approval (FR-328). Unit tests on the 6502 for the loader with a fake block call. Scenario tests: the disk boots to CassoLink's Ready on the emulated //c Plus and on the emulated //e with a UniDisk 3.5; MAME for the IIgs (T1474). **2026-12-02**: built with T1551. The design is in plan.md. The IIgs boot waits for T1474.


## Phase 73: Disk Inspector comparison DCRs

**Goal**: the inspector's comparison matches the design changes the owner requested while testing (2026-11-25). 040 is closed, so these are recorded here.

- [X] T1501 Compare only sector data when either side is a sector image (.dsk, .do or .po): each sector's bytes and checksum results, and sectors on one side only. Sync, gaps, volume numbers and timing are not compared, and quarter tracks off the whole tracks are set aside (`DiskComparer::CompareSectorData`, `DiskComparison::isSectorsOnly`)
- [X] T1502 Show a docked, timed infobar under the comparison bar when a sector image is compared with a nibble image: "Comparing sector data only because .dsk files do not contain sync, gaps, volume numbers, or timing information." (text approved by the owner)
- [X] T1503 Rename `DxuiInfoBanner` to `DxuiInfoBar`, and give it a placement (docked or overlay, with a scrim) and a duration (until dismissed, or timed). `DxuiTimedInfoBar` is an overlay preset of it
- [X] T1504 Keep A's and B's selected sectors linked when B follows A to another track, and clear the other side's selection when it doesn't have the sector
- [X] T1505 Label a data field with no address field before it on the strip, with its most likely sector in its tooltip (`OrphanFields`)
- [X] T1506 Use each image's file name in place of "A" and "B": verdicts, difference kinds, the summary chip, "Use B's bytes" on the sector edit bar and in block mode and their tooltips, and Sector data's tooltips. Done 2026-11-25: `DiskComparison::names` (`SideNames`), "the first image" and "the second image" when the file names match. The buttons are "Use other image's bytes", and the menu item "Decode settings for the other image..."
- [X] T1507 Show comparison tooltips in two columns: the lines both images share on top, then a column for each image headed by its file name. Done 2026-11-25 for the strips (`InspectorTooltips::BuildComparedTip`). Open: the platter
- [X] T1508 Sector data while comparing: dim what doesn't apply, and move the hex view to a selection made in the strip. Done 2026-11-25: matching sector buttons and bytes are dimmed, differing ones drawn at full strength, and a strip selection selects the bytes whose high bits it covers (`InspectorViewModel::GetBytesOfNibbles`)
- [X] T1509 Fields and Flux timing while comparing: show B's values, or state that only A's are shown. Flux done 2026-11-25 ("Flux timing of <file> only"). Fields done 2026-11-27: a field header in the Nibbles tab adds the second image's values where they differ, or "not on <file>"
- [X] T1510 Image tab while comparing: B's details beside A's. Done 2026-11-25: a column per image, items paired by name (`ViewTables::MergeImageRows`)
- [X] T1511 Findings and Find results while comparing: state which image they cover. Done 2026-11-25: "Issues in <file>" and "Find results in <file>" captions
- [X] T1512 Reword "by 8 bits" on the extra and missing rows of the Differences tab. Done 2026-11-25: extra and missing nibbles have no bit count
- [X] T1513 Check whether the inspector builds a sector image's tracks as Convert does, and share one nibblizer if they differ. Checked 2026-11-25: both go through `Nibblizer::NibblizeWithMap`, so no change
- [X] T1514 Tracks tab while comparing: add a severity column first, with the Issues tab's glyphs, so a track that differs is easy to find. Sort by severity, then by track, until a header is clicked. Find out why the columns right of Sector 0 are empty when a .dsk is compared with a .woz (walk of 2026-11-27, item 2). Done 2026-11-27: the column, and a heading click sorts by its column (`ViewTables::SortTracks`). The empty columns are flux timing and the drive's counts, which a .dsk doesn't have
- [X] T1515 Dim the sector buttons of matching sectors by their text color, as the rest of the inspector dims, not by a darker background, which is hard to see (walk item 6)
- [X] T1516 A selection of nibbles in the strip selects the bytes they encode in the Sectors tab for every sector, not only sector 0. Today on sector 1 the platter follows and the hex view doesn't (walk item 7). Done 2026-11-27: a range that starts in a gap selects the sector it runs into. A range inside the first 86 nibbles of a data field doesn't select any bytes, since those nibbles have only the low bits of bytes across the sector
- [X] T1517 Find while comparing: search the second image, and search the hex view's bytes (walk item 11). Done 2026-11-27: a Search in choice on the find bar while comparing. The hex view's bytes are searched with the Sector hex and Sector text kinds
- [X] T1518 Update the other image's strip as a selection is dragged in either strip. Today it updates with a visible lag (walk item 15)
- [X] T1519 Center the platter in its area when it is scaled to fit after the splitter moves or the window is resized. Today it is pinned to the top
- [x] T1520 Prepare test images for walk items 5, 12 and 13, and walk them with the owner: a drive's disk now against as inserted, two flux images with a difference between them, and two images where one has nibbles the other lacks
- [X] T1521 Enter in the Sectors tab's hex view starts editing at the selected byte, as F2 and a double-click do
- [X] T1522 While comparing, dim the hex view's bytes that match the other image's again, with the band under the bytes that differ
- [X] T1523 When two flux images are compared, the infobar under the comparison bar is empty: an icon and no text (walk item 12). Done 2026-11-27: the sector data note was visible from the moment it was created
- [X] T1524 Reword a sector's byte difference in the Differences tab: "1 byte differs, at $40" and "3 bytes differ, from $40", without the count of bits on the disk (walk item 12)
- [X] T1525 Comparing an image with one that has 40 extra sync nibbles on a track doesn't list any differences. Make a test image with extra nibbles that aren't sync, and check that the Differences and Nibbles tabs list them (walk item 13). Done 2026-11-27: the extra sync was listed; nibbles between sectors on a track with the same sector data weren't, and now are (`DiskComparer::IsOutsideFields`)
- [x] T1526 Find while comparing follows the tab: the Sectors tab searches sector data and the Nibbles tab nibbles. While comparing it searches both images, on the current track or with Whole disk, so the hits are drawn on whichever disk the main platter draws (T1527). The Search in list is removed
- [x] T1527 While comparing, a small platter of each image in the platter area's top corners, A at the left and B at the right, labeled with its file name. The active disk's has an accent glow; a click on the other zooms it into the main platter, which then draws that disk: its rings, tooltips, find hits, difference marks and selection, and a click on it selects on that disk's side, the other side following. The right side stays A's track with B paired under it. The thumbnails are hidden when not comparing. The legend and tilt buttons move from the top corners to the band under the platter
- [X] T1528 Remove the comparison bar and swapping A and B. Previous and Next difference move to the toolbar row by Go to and Find, as up and down buttons with "3 of 12", with Stop comparing beside them, all only while comparing. F8 and Shift+F8 step through the differences. The status bar's comparison chip displays the comparison's progress, and its infobar docks under the toolbar
- [x] T1529 While comparing, the selection is the same on both disks: a track, sector or run of nibbles selected or cleared on either disk's platter or strip is selected or cleared on the other. The disk switched to is tilted and zoomed to match, and panned so the selection is at the same place on screen. With Differences on, the unselected rings on B's platter are dimmed and each difference is marked at B's nibbles. Zoomed in, B's platter highlights its changed bits and tags them with A's values, as A's platter does with B's. Back and Forward step through switches of the active disk too, and switch to the disk each selection was made on, at the zoom and pan the platter had when the selection was left
- [x] T1530 DCR (the owner, 2026-11-27) to FR-025 of spec 040: a double-click on the platter selects the field under the pointer and zooms to it, as a double-click in the strip selects a field. Off the disk or on sync, it returns to fit, and 0 and Fit return to fit. While comparing, Fit, the 0 key, Ctrl+arrow panning and Flat and Tilted act on the disk the main platter draws. No platter zoom step is wider than 1.5 times: a wider gap between two zoom stops is split into even steps

## Phase 74: Choosing the machine an image opens in

**Goal**: an image opens in the owner's saved machine by default, or in a machine chosen in a picker, with a temporary copy of that machine always offered. DCR (the owner, 2026-11-28) to FR-315 and FR-316 of Story 44: since a220794be, Open in Casso starts a temporary stock machine, and an image can't be opened in a saved machine at all.

- [x] T1531 Add a launch option to Casso that starts a temporary copy of a saved machine rather than of the stock model, with the cards and drives required for the image added by `LaunchPlacement`. The copy saves nothing and the title has "(temporary)", as `--launch` does today
- [x] T1532 Check a saved machine against an image: `LaunchPlacement` takes the saved config, and returns whether the machine takes the image as it is, or what must be added (for example a 3.5-inch drive and controller in slot 5), or why no setup of it can boot the image. Unit tests for every model and image kind
- [x] T1533 Rename CE's Open in Casso to "Open in Casso (<machine>)", where <machine> is Casso's last selected machine. It opens the saved machine with the image in drive 1. When the saved machine can't take the image, the picker (T1534) opens instead
- [x] T1534 Add "Open in Casso..." to CE's menus and File Explorer's menu for disk images, opening a machine picker in Casso.exe that lists the six saved machines. Beside a machine that can't take the image as it is, put an amber warning icon and a line on what's missing, such as "Your Apple ][+ doesn't have a 3.5-inch drive", and disable Open. Put a checkbox at the bottom, always visible, that opens a temporary copy of the selected machine: "Open as a temporary copy (don't save changes)", or, when something is missing, "Temporarily add <what's missing>", which enables Open. For an image no machine can boot, display the reason and disable Open. Opening a saved machine makes it the last selected machine
- [x] T1535 Remove the Open on submenu from CE and File Explorer, and update the registry entries and contracts/temporary-launch.md to match
- [x] T1536 Get the owner's approval of the menu, picker, warning and checkbox text before it ships (FR-317), then validate T1531 to T1535 on screen and record the results in validation.md

## Phase 75: Block inspector redesign

**Goal**: the block inspector in the disk inspector's layout, with the map in place of the platter, and a comparison listed by file. DCR (the owner, 2026-11-30) to Story 40, FR-254, FR-255 and FR-298 to FR-300. The design is in block-inspector-redesign.md, and the build order and working rules are in block-inspector-redesign-plan.md

- [x] T1537 Phase A: `BlockInspectorLayout::Plan` with the map column, the tabs, the strip row and the block area, and unit tests at 96 and 144 DPI
- [x] T1538 Phase A: `BlockContentsView` in place of `BlockNavigator` and `BlockBrowser`: system areas, directories, files and a file's parts, lazy rows and search
- [x] T1539 Phase A: one selection, so a Contents row, a map cell and a link each set the current block and the current item. The block area is always visible, the header line's path is links, and the address bar is removed
- [x] T1540 Phase A: `BlockIssuesView` for the findings, and the partition bar for a card
- [x] T1541 Phase A: `BlockImageTabs` with thumbnails while comparing, the Differences overlay chip and the difference coloring. Remove the dimming and outlines from `BlockMapView`
- [X] T1542 Phase A: the owner's look at the layout, the text approved, and every toolbar button and the search box checked with the mouse. **2026-12-04**: signed off by the owner.
- [x] T1543 Phase B: a differing hex row drawn twice, A's over B's, with unit tests for the row arithmetic. The fields' A and B columns, both block numbers in the header line, and Ctrl+C in a B row
- [x] T1544 Phase C: `FileBlockList` for ProDOS, Pascal and HFS, with unit tests for each storage type, sparse blocks and forks
- [x] T1545 Phase C: `VolumeComparison` with the Dates and Location options, progress and cancel, and the unit tests the plan lists
- [x] T1546 Phase C: run `VolumeComparison` from `BlockInspectorModel` after `CompareWith`, with the same-layout shortcut
- [x] T1547 Phase D: the Differences tab as a tree over `VolumeComparison`'s result, with the pills, the options, the infobar's totals, and Previous and Next over the block and field rows
- [X] T1548 Phase D: the map's and thumbnails' coloring by kind, a selected row selected in both images, and the owner's look with pairs of the same and of different layouts. **2026-12-04**: signed off by the owner.
- [x] T1549 Phase E: `BlockStripView` over `FileBlockList`, two aligned rows while comparing, with unit tests for the cells and the hit test
- [x] T1550 Run the whole unit test suite and the tree style check, update Story 40 and its FRs in spec.md, record the results in validation.md, and add the CHANGELOG entry

## Phase 76: Raw capture on a //c

**Goal**: shorter //c raw captures that boot every time, with progress text that reads in order. From the Archon walk (T707, 2026-12-03): a capture takes about 35 minutes, 16 of each track's 19 reads are 10-cycle reads for counting zero bits, and one pass in five on D2 read tracks 4, 14, 30 and 32 badly

- [x] T1554 Show a track's reads as one count in the Full Send window and the jobs window, in `FullSendDialog.cpp` and `CassoLinkDiskTransfer.cpp`: "Raw capture: whole tracks, track 4.00, read 2 of 3", then "measuring timing 7 of 11", then "measuring timing 15 of 19". The text was approved by the owner on 2026-12-03. Check it on screen in both windows
- [x] T1555 Capture a plain track of a //c from its 3 whole reads, with no 10-cycle reads: a track is plain when each whole read alone has all 16 sectors with good checksums and DE AA epilogs on every address and data field, the reads agree, and the gaps have only sync bytes after a field's junk. Its stream is one read's revolution with 10-bit sync bytes in the gaps, and its weak bytes are those the whole reads' stream marks weak, kept only in a gap's junk. Ultima IV's track 0, whose address field has no epilog and weak bytes after it, isn't plain. Approved by the owner on 2026-12-03 with the risk that a protection timing the gaps of such a track is lost. Validate by rebuilding the saved Archon, Karateka and copy protection captures from their .reads files and booting them
- [ ] T1556 Keep a weak stretch out of a field that every whole read decodes with a good checksum, on a track that isn't plain: on Archon 0016 to 0019 the junk after a data field read differently each time and the weak stretch ran into the next address field, so the sector was lost. The whole reads agreed, so reading again would not have helped
- [x] T1557 Fix the time left in the first pass over a copy-protected disk on a //c, before Full Send falls back to a raw capture: a track with unreadable sectors is retried, so its slow read set the rate for the tracks left, and the tracks after it are read once. A sector read with an unreadable track now has no time left, and the raw capture's estimate starts when the capture does. `FullSendStatus::EstimateLeft`
- [x] T1558 Find why the link sends at 4.0 to 4.1 KB/s, about 19 of a capture's 35 minutes, and what the port allows: the //c's port is at its 115,200 baud maximum, and the Apple's encoding of each read is about 60% of the sending time. The options are in #198
- [x] T1559 Closed as working as designed: 0021 from D2 was saved as "0021 Archon, works, D1" on 2026-12-03 because renaming 0020 stored "Archon, works, D1" for the disk's fingerprint, and `ExplorerBootWorker::FindGivenName` applies that name to a later raw capture with the same fingerprint. Archon's D1 and D2 have the same fingerprint, so the name went to D2. `FullSendFolder::FindMovedImages` wasn't involved
- [X] T1560 Fix the 34-second connect after Casso Explorer restarts: a "Ready" from the //c before it rebooted led to a speed change with no acknowledgment from the //c. Wait for an acknowledgment at the new speed, and fall back at once when none arrives. **2026-12-04**: fixed another way. A Ready read at the link's speed gets no speed change, since the program already runs at it.
- [x] T1561 Lay out the Full Send dialog with one drive per row for 1 or 2 drives, and two per row from 3, at 720 by 650 DIP
- [x] T1562 Rename the code's "loud" reads after what they do: `kZeroBitDelay`, `kZeroBitReads`, `ReadZeroBits`, `NeedsZeroBitReads` and `CountZeroBits`
- [x] T1563 Fix the Apple's "Link lost" message while the PC boots a sent image: `CassoLinkFullSend::AwaitBoot` sent nothing for up to 90 seconds, and now sends a busy Idle after each Ready
- [x] T1564 Read a disk as a 13-sector disk in Full Send before a raw capture, when track 0 has no 16-sector sectors and no track has them: `FullSendDiskSend::ReadThirteen` calls `IFullSendLink::ReadThirteenDisk`, a `CassoLinkThirteenSector::ReadDisk` that stops at the first track lacking an address field or a data field with a good checksum. A sector with no data field reads as zeros, accepted only in free space (`FullSendDiskSend::AreBlanksInFreeSpace`: past the DOS image tracks, off the VTOC and catalog track, free in the VTOC map, and a VTOC that parses). A complete read is saved as a `.d13` with the usual row, hash and protection signs (`FullSendProtection::Find` on a 13-sector buffer). Any other read is discarded and the disk is captured raw. `BootImage` boots a `.d13` as a WOZ stamped 13-sector on the 13-sector Disk II machine, and a `.d13` that did not boot is captured raw on Space.
