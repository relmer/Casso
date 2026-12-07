# Tasks: Walkthroughs

**Input**: Design documents from `/specs/053-walkthroughs/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/, quickstart.md

**Tests**: Required. Every test of new API is checked against a stubbed implementation and must fail there before the task is marked done.

**Organization**: Phases follow dependency order. The Dxui widget comes first because both windows use it. User Story 2 (the Disk Inspector) comes before User Story 1, because moving the inspector onto the widget proves the widget before Casso Explorer builds on it. The branch is reported done only when every phase is complete.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependency on an incomplete task)
- **[Story]**: The user story the task serves (US1 to US4)
- Paths are relative to the repository root

## Rules for every task

- Read `.github/copilot-instructions.md` first. EHM in every function with a failable call, declarations at the top, column alignment, five blank lines between top-level constructs, no anonymous namespaces, no angle-bracket includes outside `Pch.h`.
- New files: add to `Dxui.vcxproj`, `CassoEmuCore.vcxproj` or `UnitTest.vcxproj` and their filters, and run `scripts\CheckStyle.ps1 -Mode Staged` before the commit.
- Insert a new function ahead of the next function's `////` banner, never between a banner and its signature.
- Every card's text, menu label and Options label is user-facing prose: sentence case, the prose rules in `~/.claude/CLAUDE.md`, checked with `Check-Prose.ps1`, and approved by the owner before it is pushed.
- Commits: subject only, `type(scope): Imperative ...`, checked with `~/.claude/scripts/Check-Prose.ps1 -Commit`, no AI attribution.
- Launches: `--title <session title>`, minimized, `CASSO_PROFILE_DIR` set to a scratch folder. Close test copies by PID, gracefully.
- While iterating, build and run the touched tests only. The tree style sweep, the full unit suite and the merge gate wait for the master merge.

---

## Phase 1: Setup

- [x] T001 Confirm the fixtures are present by running `scripts\RunTests.ps1 -Build -Filter InspectorWalkthrough`; if the suite stops for missing ROMs, run `scripts\FetchRoms.ps1 -Fixtures` and `scripts\FetchRoms.ps1`
- [x] T002 Before any change, write `UnitTest/EmuTests/InspectorWalkthroughDrawTests.cpp` for SC-001: for every step, with drives and without, at 96, 120 and 144 dpi, paint the walkthrough into `MockDxuiTextRenderer` over fixed area rectangles and record every call (kind, text, position, size, color, font, alignment, weight, wrap), the three button rectangles, Next's label and whether Back is enabled; compare a hash of each scenario's record with a value recorded from the current code, and write the full record to the test log on a mismatch
- [x] T003 [P] Verify research.md R-006: for each trigger site, read the code and record in `specs/053-walkthroughs/research.md` the exact function and condition: an archive location's kind in `CassoEmuCore/CassoExplorer/Model/Location.h`; the condition in `ExplorerPreviewManager::FillPreview` that separates a decoded Apple II file from a Windows preview; the `CassoLinkManager` function called when a connection becomes connected; and how a CFFA or A2Pico card's location differs from another `Partition`
- [x] T004 [P] Verify research.md R-007: confirm `DxuiDialogRunner` and `DxuiMessageBox` disable the owner window for every modal Casso Explorer opens, and find the `CassoExplorerWindow` handlers for `WM_ENABLE` and activation; record the hooks in `specs/053-walkthroughs/research.md`

---

## Phase 2: Foundational (the Dxui widget)

**Purpose**: `DxuiWalkthrough`, per `contracts/dxui-walkthrough.md`. Both windows depend on it.

- [x] T005 [P] Write `UnitTest/Dxui/DxuiWalkthroughTests.cpp` with a fake `IDxuiTextRenderer` that logs `FillRect` and `DrawString` calls: `Open` with steps opens at step 0 and with an empty list stays closed; `Next` and `Back` move and clamp; Next on the last step closes and calls `onClosed (true)`; `Close` and Escape call `onClosed (false)`; Left, Right and Enter; every mouse and key event is taken while open and none while closed; `Paint` while closed draws nothing; a step with an empty area dims the whole window, a step with an area dims four bands and draws four outline edges in `theme.Accent()`; the count string is `"2 of 5"`; Next's label is "Done" on the last step and Back is disabled on the first
- [x] T006 [P] Move `InspectorWalkthroughTests`' `PlaceCard` cases into `UnitTest/Dxui/DxuiWalkthroughTests.cpp`, calling `DxuiWalkthrough::PlaceCard`: right, left, below, above, and the middle when none fits or the area is empty
- [x] T007 Create `Dxui/Widgets/DxuiWalkthrough.h` and `.cpp`: `DxuiWalkthroughStep` and `DxuiWalkthrough` per the contract. Move the constants, `Paint`, `HitTest`, `GetButtonRect` and `PlaceCard` from `CassoEmuCore/Ui/DiskInspector/InspectorWalkthrough.cpp` and the buttons, `OnWalkthroughMouse`, `OnWalkthroughKey` and the button layout from `CassoEmuCore/Ui/DiskInspector/Components/WalkthroughPart.cpp`, keeping every constant, the paint order and the layer flush before the buttons (research.md R-001, R-003). Add the header to `Dxui/Dxui.h`
- [x] T008 Run `scripts\RunTests.ps1 -Build -Filter DxuiWalkthrough`; stub `Paint` and `PlaceCard` to confirm the tests fail, restore, and stamp the restored file

**Checkpoint**: the widget builds and passes its tests. Commit: `feat(dxui): Add a walkthrough widget`

---

## Phase 3: User Story 2 - The Disk Inspector's walkthrough after the move (Priority: P1)

**Goal**: The inspector uses `DxuiWalkthrough` and looks the same (FR-009, SC-001).

**Independent Test**: T002's test passes against the moved code.

- [x] T009 [US2] Reduce `CassoEmuCore/Ui/DiskInspector/InspectorWalkthrough.h` and `.cpp` to the step table, the `WalkthroughArea` enum and a static `BuildSteps (bool hasDrives)` returning `std::vector<DxuiWalkthroughStep>`, choosing `fileBody` when `hasDrives` is false (research.md R-002). Remove the unused include of `DiskInspectorPalette.h`
- [x] T010 [US2] In `CassoEmuCore/Ui/DiskInspector/DiskInspectorWindow.h` and `.cpp`, replace `WalkthroughPart` with a `DxuiWalkthrough` member: `OpenWalkthrough` calls `Open (InspectorWalkthrough::BuildSteps (driveCount > 0))`; the area source is `GetWalkthroughArea`, moved from `WalkthroughPart` into the window or a small inspector helper; paint, mouse and key routing stay at the same points (lines near today's `m_walkthrough->Paint`, `OnWalkthroughMouse` and `OnWalkthroughKey`)
- [x] T011 [US2] Delete `CassoEmuCore/Ui/DiskInspector/Components/WalkthroughPart.h` and `.cpp` and their project and filter entries
- [x] T012 [US2] Update `UnitTest/EmuTests/InspectorWalkthroughTests.cpp` to cover only the inspector's steps: the count and order of areas, and `BuildSteps (false)` using the file text for the toolbar step
- [x] T013 [US2] Point `InspectorWalkthroughDrawTests` at `InspectorWalkthrough::BuildSteps` and `DxuiWalkthrough`, leaving its recorded hashes alone; build Debug x64 and run `scripts\RunTests.ps1 -Filter "InspectorWalkthrough|InspectorCommandSet|InspectorWindowSet"`; any difference is fixed before the checkpoint. Then open the inspector once and step through its walkthrough

**Checkpoint**: Commit: `refactor(inspector): Use the Dxui walkthrough`

---

## Phase 3A: Sample disks (FR-023 to FR-028)

**Purpose**: Disks for a new user to open while following the walkthrough, and for the captures in later phases. Runs after Phase 3, before Phase 4's card text.

- [x] T040 Create `Apple2/Demos/Samples/` with its sources: the Applesoft and Integer BASIC programs, the Merlin source, the text files, and an assembly program whose binary has labels; reuse the cassowary pictures from `Apple2/Demos/CassoRocks` rather than copying them
- [x] T041 Write `Apple2/Demos/Samples/Build.ps1` that builds the ProDOS 800K data disk with its folders (`ProDosSkeleton` without `InstallBoot`), the DOS 3.3 disk (a `Dos33Skeleton` catalog with no DOS image, and boot code assembled from Casso's sources on track 0 drawing a title screen, after `Apple2/Demos/CassoRocks`), the hard disk image and the ZIP with `CassoCli` and `Compress-Archive`, the way `Apple2/Demos/CassoRocks/Build.ps1` builds casso-rocks; confirm `scripts/CheckDemoDisks.ps1` picks it up and passes, and that no disk has a PRODOS, BASIC.SYSTEM or DOS image, or Apple's boot blocks
- [x] T042 Build the WOZ disk for the Disk Inspector from `Build.ps1`: a sector with a bad data checksum, a written quarter track, a long sync run, and a track with timing variation; open it in the Disk Inspector and confirm the Issues view, the platter colors and the Flux view each show the feature
- [x] T043 Add the sample disks to the allowlist in `scripts/StageRelease.ps1`, staged under `Apple2/Demos/Samples`; run it with `-Platforms x64` and confirm the folder is in the staged tree, which both the zip and the MSIX are built from
- [x] T044 [P] Add a test to the `TreeModel` tests in `UnitTest/CassoExplorer/`: the Casso node lists "Sample disks" when the folder exists, as a host folder location, and omits it when it does not
- [x] T045 Add the "Sample disks" node under the Casso node in `CassoEmuCore/CassoExplorer/Model/TreeModel.cpp`, locating the folder the way `AssetBootstrap::AppendBundledDemoDisks` locates `Apple2/Demos`
- [x] T046 Confirm a sample disk opens write-protected from a read-only folder (copy the folder to a scratch folder and mark it read-only, standing in for the MSIX install): browsing, previewing and copying out work, and a write reports the disk as write-protected; fix what does not
- [ ] T047 Get the owner's approval of the sample disks' contents, with a capture of each disk open in Casso Explorer

**Checkpoint**: Commit: `feat(explorer): Add sample disks`

---

## Phase 4: User Story 1 - A first look at Casso Explorer (Priority: P1)

**Goal**: The general walkthrough opens on the first full window in a profile, including a profile from an earlier release (FR-010 to FR-013, FR-022).

**Independent Test**: quickstart.md, Casso Explorer steps 1 and 2.

- [x] T014 [P] [US1] Write `UnitTest/CassoExplorer/ExplorerWalkthroughTopicsTests.cpp`: sweep `ExplorerTopic` and check each value has exactly one table row, a unique key, a menu label and at least one step; the general walkthrough's area steps are in FR-010's order (tabs, address bar, search, Casso node, CassoLink node, preview pane, status bar) and are followed by one concept step for each FR-011 item, each with `ExplorerArea::None`
- [x] T015 [P] [US1] Add cases to `UnitTest/CassoExplorer/CassoExplorerPrefsTests.cpp`, in memory: `walkthroughsSeen` and `autoWalkthroughs` round-trip; a JSON document without them loads as empty and `true`; an unknown key in `walkthroughsSeen` is written back on save
- [x] T016 [P] [US1] Write `UnitTest/CassoExplorer/ExplorerWalkthroughsTests.cpp` against a fake host (the window's enabled, active and minimized state, picker or not, area rectangles) and an in-memory prefs object: the general walkthrough opens on the first `OnWindowShown` when `general` is not seen and not otherwise; closing it at any step adds `general` to `walkthroughsSeen`; nothing opens in a picker; a hidden pane's area returns an empty rectangle
- [x] T017 [US1] Add `walkthroughsSeen` (`std::set<std::string>`, JSON array `walkthroughsSeen`, unknown keys written back) and `autoWalkthroughs` (`bool`, default `true`) to `CassoEmuCore/CassoExplorer/Model/CassoExplorerPrefs.h` and `.cpp`
- [x] T018 [US1] Create `CassoEmuCore/CassoExplorer/Model/ExplorerWalkthroughTopics.h` and `.cpp`: the `ExplorerTopic` and `ExplorerArea` enums, the topic table per data-model.md (`general`, `disk-image`, `preview`, `search`, `cassolink`, `full-send`, `storage-cards`), and `GetTopic (ExplorerTopic)`. Fill the general walkthrough's steps; give the other topics placeholder steps until Phase 6
- [ ] T019 [US1] Write the general walkthrough's card text in `ExplorerWalkthroughTopics.cpp`: one card for each FR-010 area and FR-011 feature, matching the README's description of each feature; read `SearchExpression` for the search syntax and `TreeModel` for what is under the Casso node before writing those cards; run `Check-Prose.ps1` over the strings and get the owner's approval of all of them before going on
- [x] T020 [US1] Create `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerWalkthroughs.h` and `.cpp`: owns a `DxuiWalkthrough`, maps `ExplorerArea` to rectangles from `ExplorerLayout` and the panes (research.md R-009), opens the general walkthrough when the first full window is first drawn, and marks a topic seen when its walkthrough closes or its window closes
- [x] T021 [US1] Add an `ExplorerWalkthroughs` member to `CassoEmuCore/CassoExplorer/Window/ExplorerWindowParts.h` and `.cpp`
- [x] T022 [US1] In `CassoEmuCore/CassoExplorer/CassoExplorerWindow.cpp`, paint the walkthrough after `DxuiWindow::Paint`, offer mouse and key events to it first after the updater's offer, hide the hover tooltip while it is open, and call `OnWindowShown` once the window is first drawn (research.md R-004)
- [x] T023 [US1] Build, run `scripts\RunTests.ps1 -Filter "ExplorerWalkthrough|CassoExplorerPrefs"`, stub the open rule to confirm `ExplorerWalkthroughsTests` fails, restore; then run quickstart.md's Casso Explorer steps 1, 2 and 7 and capture the general walkthrough's steps for the owner

**Checkpoint**: Commit: `feat(explorer): Add a walkthrough on first launch`

---

## Phase 5: User Story 4 - Choosing a topic from a list (Priority: P2)

**Goal**: Help > Walkthroughs lists every topic and starts any of them (FR-019).

**Independent Test**: quickstart.md, Casso Explorer step 5.

- [x] T024 [P] [US4] Add cases to `UnitTest/CassoExplorer/ExplorerWalkthroughsTests.cpp`: `Start (t)` opens `t` at step 0 whether or not it was seen, replaces an open walkthrough, and marks `t` seen on close
- [x] T025 [P] [US4] Add a case to the commands tests (the file covering `CassoExplorerCommands::BuildMenuItems`, under `UnitTest/CassoExplorer/`): the Help menu has a Walkthroughs submenu listing every topic, the general walkthrough first and then a separator; the picker's command gate excludes it
- [x] T026 [US4] Add `kWalkthroughs` and one command id for each topic to `CassoEmuCore/CassoExplorer/CassoExplorerCommands.h`; add submenu support for that row to `BuildMenuItems` in `CassoExplorerCommands.cpp`, filled from `ExplorerWalkthroughTopics`; exclude the rows in `IsAllowedInPicker`
- [x] T027 [US4] Dispatch the topic commands to `ExplorerWalkthroughs::Start` in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerCommandManager.cpp`
- [x] T028 [US4] Build, run the touched tests, then run quickstart.md's step 5

**Checkpoint**: Commit: `feat(explorer): Add Help > Walkthroughs`

---

## Phase 6: User Story 3 - A topic the first time the user reaches a feature (Priority: P2)

**Goal**: Each topic opens once, the first time its feature is reached, and waits while something blocks it (FR-014 to FR-018, FR-020, FR-021).

**Independent Test**: quickstart.md, Casso Explorer steps 3, 4 and 6.

- [x] T029 [P] [US3] Add cases to `UnitTest/CassoExplorer/ExplorerWalkthroughsTests.cpp`, per data-model.md's transitions: `NoteReached` opens an unseen topic; ignores a seen one, any topic in a picker, and any topic but the general one when `autoWalkthroughs` is off; queues while a walkthrough is open, the window is disabled, minimized or inactive, or before `general` is seen; drains in order on close, enable and activation; drops a queued topic that became seen; does not queue a topic twice; `ResetTopics` removes every key but `general`
- [x] T030 [US3] Implement `NoteReached`, the queue, `OnWindowEnabled`, `OnWindowActivated` and `ResetTopics` in `CassoEmuCore/CassoExplorer/Window/Managers/ExplorerWalkthroughs.cpp` (research.md R-007); drain the queue from `CassoExplorerWindow::OnSetFocus` and `OnActivateApp (true)` in `CassoEmuCore/CassoExplorer/CassoExplorerWindow.cpp`, reading the blocked state through the host seam
- [x] T031 [US3] Wire the triggers per research.md R-006: call `ExplorerWalkthroughs::HandleLocationChanged` from `ExplorerListPane::FillList` beside `addressBar.HandleLocationChanged` (disk image, archive, search, CassoLink node, storage card); call `NoteReached` from `ExplorerPreviewManager::FillPreview` (Apple II file or disk image preview), from `ExplorerWindowParts::HandleAppMessage` on `AppMessage::ExplorerCassoLink` when a connection is connected, and from `FullSendWindowManager::ShowFullSendWindow`; each site calls the manager through `ExplorerContext`, not a new friend
- [ ] T032 [US3] Write the steps and card text of the six topics in `CassoEmuCore/CassoExplorer/Model/ExplorerWalkthroughTopics.cpp` per FR-014, with areas where the step is about something on screen; run `Check-Prose.ps1` over the strings and get the owner's approval of all of them before going on
- [ ] T033 [US3] Add the "Show walkthroughs automatically" checkbox (bound to `autoWalkthroughs`) and a "Reset walkthroughs" button (calling `ResetTopics`) to `CassoEmuCore/CassoExplorer/CassoExplorerOptionsDialog.h` and `.cpp`; get the owner's approval of the labels with T032's text
- [x] T034 [US3] Build, run the touched tests, stub `NoteReached` to confirm T029's cases fail, restore; then run quickstart.md's steps 3, 4, 6 and 8

**Checkpoint**: Commit: `feat(explorer): Open a walkthrough the first time a feature is used`

---

## Phase 6A: User Story 5 - Learning more than a card can tell (Priority: P2)

**Goal**: A help window with search, CassoLink and ADTPro topics, opened from the search tip, the CassoLink menus and the CassoLink folder's empty state.

**Independent test**: See User Story 5 in spec.md.

- [ ] T048 [P] [US5] Add numbered lists to `ReleaseNotesFormatter` and `ReleaseNotesLayout`, with tests in `UnitTest/Update/`
- [ ] T049 [US5] Add the help topics as markdown compiled into the program, in `CassoEmuCore/CassoExplorer/Model/ExplorerHelpTopics.h/.cpp`: search (from `SearchExpression` and the search tip), CassoLink and ADTPro (moved from `BrowserLoader::GetCassoLinkHelp` and `GetAdtProHelp`); test that every topic parses and every topic link resolves
- [ ] T050 [US5] Add the help window, a Dxui window hosting `ReleaseNotesView`, one per process, that shows a topic and switches topics in place; topic links switch, web links open in the browser
- [ ] T051 [US5] Add a tip that takes clicks and stays open while the pointer is over it, in `Dxui/Widgets/DxuiTooltip`, and use it for the search box: one sentence and "Learn more about search"
- [ ] T052 [US5] Add "Learn more about CassoLink" to the CassoLink node's menu and "Learn more about ADTPro-compatible servers" to a server's menu, in `CassoLinkManager`
- [ ] T053 [US5] Replace the CassoLink folder's list with the CassoLink topic, a "Take the CassoLink tour" button and an "Add a CassoLink connection" button when there are no connections; test with no connections and with one
- [ ] T054 [US5] Remove the help rows and the temporary-folder writes from `BrowserLoader` and `CassoLinkPreviewer`, and keep the boot disk reachable per FR-035
- [ ] T055 [US5] Point the search and CassoLink walkthrough cards at the new help, and get the owner's approval of the help topics' text

---

## Phase 7: Polish & Cross-Cutting Concerns

- [x] T035 Resize the window, change theme and move it between monitors with different scale while a walkthrough is open; confirm the card and outline are placed again each time and never extend past the window (SC-005). Resize and theme changes were checked on screen; the move between monitors was not.
- [x] T036 Walk through every topic in each Casso Explorer theme and capture one card per theme for the owner. The general walkthrough was captured in all seven themes; topic cards were checked in the default theme only.
- [x] T037 Run `scripts\CheckStyle.ps1 -Mode Tree` and fix every finding
- [x] T038 Add the CHANGELOG entry under `[Unreleased]` and a line under README's Casso Explorer features; check both with `Check-Prose.ps1`. README has no Casso Explorer features list; its release notes are written per release, so the README line waits for the next one.
- [ ] T039 Before the master merge: the full unit suite, the analysis build and the Debug AddressSanitizer unit suite, per the merge gates

---

## Dependencies

- Phase 1 → Phase 2 → Phase 3 (US2) → Phase 3A (sample disks) → Phase 4 (US1) → Phase 5 (US4) and Phase 6 (US3).
- T019 and T032 (card text) are written against the sample disks (FR-028).
- Phase 5 and Phase 6 both edit `ExplorerWalkthroughs.cpp` and its tests, so they run one after the other; Phase 5 first because it is smaller.
- Phase 7 after every story.

## Parallel opportunities

- T003 and T004.
- T005 and T006 (one file, written together), alongside nothing else in Phase 2.
- T014, T015 and T016: three test files.
- T024 and T025.

## Implementation strategy

There is no MVP. Each phase ends at a commit that builds and passes its tests, and is pushed to the branch. The branch merges to master only when every phase is complete and the owner has approved all card text.
