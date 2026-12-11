---

description: "Task list for the Getting started with CassoLink wizard"
---

# Tasks: Getting started with CassoLink

**Input**: Design documents from `specs/055-cassolink-wizard/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md,
contracts/dxui-wizard.md, quickstart.md

**Tests**: Required by the constitution (Testing Discipline). Every new
class gets unit tests in `UnitTest`, with mocks only and no file I/O.

**Conventions**: Follow `.github/copilot-instructions.md` (EHM, declarations
at the top, blank-line counts, column alignment, banners). Add every new
`.cpp` and `.h` to its `.vcxproj` and `.vcxproj.filters`. Run
`Check-Prose.ps1` on every new comment and UI string.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies)
- **[Story]**: Which user story this task belongs to (US1 to US5)

---

## Phase 1: Setup

- [x] T001 Merge `053-help-pages` and master into `055-cassolink-wizard` (merge `6c1a8453e`)
- [x] T002 Capture the baseline: launch Debug Casso and Casso Explorer on the portrait monitor at 125% and 150%, capture every tab of Casso's Settings, Casso Explorer's Options, and a WOZ image's Properties with PrintWindow, and record each page's Tab order, into `%TEMP%\055-baseline\` (quickstart.md section 1)

---

## Phase 2: Foundational: the property sheet split (FR-029, FR-030)

**Purpose**: Move the page hosting into `DxuiPagedWindow`. One commit, no wizard code.

- [x] T003 Create `Dxui/Window/DxuiPagedWindow.h/.cpp` and move into it, from `Dxui/Window/DxuiPropertySheet.h/.cpp`, the members research.md R1 lists (pages, page area and scrolling, sizing to the largest page, the button row helper, Tab between a page and the buttons), with the virtuals `GetChromeSizePx`, `OnActivePageChanged`, and `OnPageRegistered` per contracts/dxui-wizard.md
- [x] T004 Derive `DxuiPropertySheet` from `DxuiPagedWindow` in `Dxui/Window/DxuiPropertySheet.h/.cpp`, keeping the tab strip, page presence, tab measuring, Ctrl+Tab, OK/Cancel/Apply, dirty tracking, the commit hooks, and `ComputeMaxClientSizePx` with its current parameters
- [x] T005 Build Debug and Release x64; run `DxuiPropertySheetTests`, `DxuiPropertyPageTests`, `DxuiButtonRowTests`, and the Options, Settings, and WOZ Properties tests without editing them
- [x] T006 Repeat T002's captures and Tab walks after the split and compare with the baseline; fix any difference before committing
- [x] T007 Commit the split alone: `refactor(dxui): Factor the page hosting out of the property sheet`

---

## Phase 3: Foundational: the Dxui wizard and progress bar (FR-031, FR-032, FR-028)

- [x] T008 [P] Add `Dxui/Widgets/DxuiProgressBar.h/.cpp` per contracts/dxui-wizard.md (Idle, Indeterminate, Running, Done, Failed)
- [x] T009 [P] Add `UnitTest/Dxui/DxuiProgressBarTests.cpp`: clamping, each state's paint calls through a fake painter, no input or focus
- [x] T010 Add `Dxui/Window/DxuiWizardPage.h/.cpp` per contracts/dxui-wizard.md (Next enabling, step, `OnEnter`, `OnNext`, `OnBack`, `GetNextPage`, `kFinishPage`)
- [x] T011 Add `Dxui/Window/DxuiWizard.h/.cpp`: the step list column (`kStepListWidthDip`, current step bold with an accent bar, earlier steps normal, later steps dimmed), Back, Next or Finish, Cancel hidden on the last page, the history stack, `SetSteps`, `OnFinish`, `OnCancel`, `GetChromeSizePx`, focus to Next after a page change
- [x] T012 Add `UnitTest/Dxui/DxuiWizardTests.cpp`: Next follows `GetNextPage` and order; Back returns along the history; `OnNext` false stays; Next disabled follows the page; last page reads Finish and hides Cancel; Back disabled on the first page; the step list relabels; layout puts the page area right of the step list and the buttons along the bottom
- [x] T013 Commit: `feat(dxui): Add a wizard window and a progress bar`

---

## Phase 4: Foundational: the wizard's rules (FR-007 to FR-015, FR-033)

- [x] T014 [P] Add `CassoEmuCore/CassoExplorer/Model/LinkWizardChecklist.h/.cpp` per data-model.md, with `ToJson`, `FromJson`, defaults, and slot and model validation
- [x] T015 [P] Add `CassoEmuCore/CassoExplorer/Model/LinkWizardRoutes.h/.cpp` per data-model.md: `ApplyModel`, `GetPageSequence`, `IsLocked`, `IsHidden`, `GetMedium`, `GetRoutes`, `GetMissing`, `GetDiskSize`, `GetDiskKind`, `GetSteps`, `MakeSettings`, `MakeAdtProSettings`, `MakeBootstrapChoices` (research.md R10)
- [x] T016 Add `linkWizard` to `CassoEmuCore/CassoExplorer/Model/CassoExplorerPrefs.h/.cpp` (JSON key `"linkWizard"`, written when it differs from the default)
- [x] T017 [P] Add `UnitTest/CassoExplorer/LinkWizardChecklistTests.cpp`: JSON round trip, a bad slot and an unknown model read as defaults, the prefs round trip
- [x] T018 [P] Add `UnitTest/CassoExplorer/LinkWizardRoutesTests.cpp`: every route rule in order (SC-003), no route requires an unchecked item (SC-004), every route requires a connection, what is missing for an Uthernet II alone and for disks the model doesn't read, the page sequence per route, sizes (800K for a //c Plus with only 3.5" disks, 140K for an Apple ///, 800K floppy emulator on a IIgs), built-in hardware locked per model, the settings and bootstrap choices for each row of R10
- [x] T019 Commit: `feat(explorer): Add the CassoLink wizard's checklist and routes`

---

## Phase 5: Foundational: CassoLink plumbing (research.md R6 to R9)

- [x] T020 Add the wizard link to `CassoEmuCore/CassoExplorer/Model/CassoLinkConnections.h/.cpp`: `SetWizardLink (const CassoLinkSettings *)`, started like any link, not saved in prefs, not listed in the CassoLink tree
- [x] T021 Add `ICassoLinkFolder::GetPinnedName` (default empty) in `CassoEmuCore/CassoLink/CassoLinkHost.h`, and `CassoEmuCore/CassoLink/CassoLinkOfferFolder.h/.cpp`, a decorator that lists an offered in-memory image first and reads it from memory
- [x] T022 In `CassoEmuCore/CassoLink/Host/CassoLinkAdtProServer.cpp`, list the pinned name first ahead of the sorted names in `ServeDirectory`, and report each block `ServeGet` sends through a new `ICassoLinkSessionSink::OnAdtProSend (fileName, blocksSent, totalBlocks)` in `CassoEmuCore/CassoLink/Session/CassoLinkSessionTypes.h`; give every existing sink an empty override
- [x] T023 Add `OfferDisk (name, fileName, bytes)`, `WithdrawDisk (name)`, and `GetOfferProgress (name)` to `CassoLinkConnections`
- [x] T024 Factor `CassoLinkManager::StartBootstrap (name, const LinkBootstrapChoices &, completion)` out of `BootstrapConnection` in `CassoEmuCore/CassoExplorer/Window/Managers/CassoLinkManager.cpp`, cassette audio included; `BootstrapConnection` calls it
- [x] T025 Make the CassoLink disk write reachable without its dialogs in `CassoEmuCore/CassoExplorer/Window/Managers/CassoLinkDriveManager.cpp` (kind, drive, user's disk passed in), with an option that keeps the job window closed
- [x] T026 Add a find-or-add of a connection by `CassoLinkSettings::name` for Finish, beside `EditConnection` in `CassoLinkManager.cpp`
- [x] T027 [P] Tests in `UnitTest/CassoLink/CassoLinkHostTests.cpp`: the pinned name lists first on the first directory page; a Get of the offered image reports progress to the last block; the user's folder gets no write
- [x] T028 [P] Tests in `UnitTest/CassoExplorer/CassoLinkConnectionsTests.cpp`: the wizard link starts and isn't in prefs; clearing it stops it; find-or-add reuses a saved connection with the same name
- [x] T029 Commit: `feat(link): Add a wizard connection and an ADTPro disk offer`

---

## Phase 6: User Story 1: connect for the first time over a cable (P1)

**Goal**: The one-time setup route from Get started to a saved connection.

**Independent test**: quickstart.md section 3.

- [x] T029a [US1] Add `CassoEmuCore/CassoExplorer/ILinkWizardHost.h` per research.md R12, the wizard's only calls into CassoLink
- [x] T030 [US1] Add `CassoEmuCore/CassoExplorer/CassoLinkWizard.h/.cpp`: `CassoLinkWizard : DxuiWizard`, modeless, centered on Casso Explorer, a fixed design size, the Options dialog's frame and theme (FR-026); the wizard state in data-model.md; a tick that polls the link state and the job and offer progress through `ILinkWizardHost` (R9); the page order from `GetPageSequence`
- [x] T031 [US1] Add `CassoEmuCore/CassoExplorer/Window/Managers/CassoLinkWizardManager.h/.cpp`, which implements `ILinkWizardHost` over the managers: one wizard per process, a second open brings it forward (FR-003), the checklist saved on close (FR-011), the wizard link cleared on Cancel (FR-024)
- [x] T032 [P] [US1] Intro page in `CassoEmuCore/CassoExplorer/CassoLinkWizardPages.h/.cpp` (FR-005)
- [x] T033 [US1] Checklist page: the model list, connections, disks and tools, locks and hides per `LinkWizardRoutes` (FR-007 to FR-010); Super Serial Card, Uthernet II, and Uthernet slots
- [x] T034 [US1] Connection page (FR-033): only the medium's fields, from `CassoExplorerLinkChoices`, with the PC's COM ports and audio devices; for a Wi-Fi modem, the PC's addresses and port 6400 to dial, a port 2 line on a //c or //c Plus, then the modem's speed (a separate field, 9600 by default); for a Super Serial Card, the jumper line
- [x] T035 [US1] Route page: the chosen route in a sentence, its steps, relabels the step list (FR-013, FR-027)
- [x] T036 [US1] Setup page: `LinkBootstrapSteps` for the checklist's port and slot, commands in `CassoLinkCommandBox`, for a Wi-Fi modem IN#, 14B, terminal mode, the dial, and Ctrl+A Q, at 9600 only, Send through `StartBootstrap`, status line with `DxuiProgressBar`, an error when the COM port is in use (FR-018, FR-028)
- [x] T037 [US1] Write page: the Apple's drives, Write through the factored write, progress, Try again for an empty drive (FR-019)
- [x] T038 [US1] Boot page: steps to boot the CassoLink disk, waits for the Apple, what to check and Try again after the timeout (FR-020, FR-023)
- [x] T039 [US1] Last page: saves or reuses the connection, lists the Apple's drives, Take the CassoLink tour, Finish (FR-021, FR-022)
- [x] T040 [US1] Replace the empty state's text with FR-001's and add Get started in `CassoEmuCore/CassoExplorer/Window/Panes/CassoLinkEmptyState.h/.cpp`
- [x] T041 [US1] Add "Get started with CassoLink..." ahead of "Add a CassoLink connection..." in `CassoLinkManager::AddConnectionRows` (FR-002)
- [x] T042 [US1] Tests for the wizard's page flow with a fake `ILinkWizardHost`: setup route order, Next disabled until the link is up, Cancel adds no connection (SC-005), in `UnitTest/CassoExplorer/CassoLinkWizardTests.cpp`
- [x] T043 [US1] Launch Debug Casso Explorer and an emulated //e with a Super Serial Card on the portrait monitor and run quickstart.md section 3; capture each page and time the run (SC-001). Open: Casso reaches an emulated Apple as a running Casso, not over a COM port, and the wizard skips a running Casso, so this needs a real Apple or a virtual COM port pair. Every page was captured by posted input on 2026-12-08. Run end to end on the owner's real //c (port 1) on 2026-12-10 and 2026-12-11: the one-time setup, the Write page, and the last page with both drives listed
- [x] T044 [US1] Commit: `feat(explorer): Add the Getting started with CassoLink wizard`

---

## Phase 7: User Story 2: floppy emulator, storage card, or disk writer (P2)

- [x] T045 [US2] Save page in `CassoLinkWizardPages.cpp`: Save As through the file dialog seam, `SaveLinkDiskImage` or `SaveLinkSosDisk` at `GetDiskSize`, then the steps for the device or the disk writer (FR-015, FR-016)
- [x] T046 [US2] Apple ///: the SOS disk item on the checklist and its path, required by every route
- [x] T047 [US2] Tests: the save route's page order and size in `CassoLinkWizardTests.cpp`
- [x] T048 [US2] Commit: `feat(explorer): Save the CassoLink disk for a floppy emulator`

---

## Phase 8: User Story 3: use an ADTPro disk (P2)

- [x] T048a [US3] Confirm from ADTPro's source that its Uthernet II client uses UDP and that a Udp connection serves it; if not, the ADTPro route over an Uthernet II is listed as missing instead, and research.md R7 and `LinkWizardRoutes` are updated
- [x] T049 [US3] ADTPro page: the steps in ADTPro, `OfferDisk` on the wizard link (an ADTPro server on Ethernet, `AdtProUdp`, for Ethernet, switched to Uthernet for an Uthernet II before the boot page), the bar from `GetOfferProgress`, Next on the last block, `WithdrawDisk` on leaving, an error when the COM port is in use (FR-017)
- [x] T050 [US3] Tests: ADTPro route order and the Ethernet switch in `CassoLinkWizardTests.cpp`
- [x] T090 [US3] ADTPro server on Ethernet: `LinkTransport::AdtProUdp`, a UDP listener on port 6502 behind the listen gate, numbered reply datagrams, the dialog's Ethernet line, and tests from a capture of ADTPro 2.1.0's Ethernet client
- [x] T091 [US3] Apple //c port 1: the one-time setup listed ahead of ADTPro and chosen by default, a note on the route page, a DSR hint on the ADTPro page, and scenario tests with port 1's DSR not ready (research R14)
- [ ] T051 [US3] Run ADTPro's client in an emulated Apple on a serial connection and receive the offered disk; capture the page. Open for the same reason as T043. On the owner's //c, ADTPro sends nothing on port 1 because DSR reads not ready; the page shows a hint pointing to the one-time setup (kpszDsrHint). An emulated run still needs a virtual COM port pair
- [x] T052 [US3] Commit: `feat(explorer): Offer the CassoLink disk to ADTPro`

---

## Phase 9: User Story 4: choose a different route (P3)

- [x] T053 [US4] Radio list on the route page: lists every allowed route, switches the steps and step labels; Back from a failed route returns with the checklist as left (FR-013, FR-006)
- [x] T054 [US4] Tests in `CassoLinkWizardTests.cpp`
- [x] T055 [US4] Commit: `feat(explorer): Choose another way to get CassoLink`

---

## Phase 10: User Story 5: find out what is missing (P3)

- [x] T056 [US5] Missing page state on the route page: the `GetMissing` list, a link to the CassoLink help, Next disabled (FR-014)
- [x] T057 [US5] Tests in `CassoLinkWizardTests.cpp`
- [x] T058 [US5] Commit: `feat(explorer): List what is missing for CassoLink`

---

## Phase 11: Polish

- [x] T059 [P] Update the CassoLink walkthrough steps in `CassoEmuCore/CassoExplorer/Model/ExplorerWalkthroughTopics.cpp` and the CassoLink help in `ExplorerHelpTopics.cpp` to mention Get started
- [ ] T060 [P] CHANGELOG entry, terse and categorized
- [x] T061 Run `scripts/CheckStyle.ps1 -Mode Tree`, the analysis build, and the full unit tests
- [X] T062 Send the owner every page's text and captures for approval (FR-025). Approved 2026-12-09; the floppy emulator and storage card strings added that day are reviewed in the hands-on test.
- [x] T063 Update tasks.md checkboxes and commit

---

## Dependencies

- Phase 2 before Phase 3 (the wizard derives from `DxuiPagedWindow`).
- Phases 3, 4, and 5 are independent of one another after Phase 2.
- Phase 6 requires Phases 3 to 5. Phases 7 to 10 require Phase 6 and are
  independent of one another except that they edit `CassoLinkWizardPages.cpp`,
  so they run one at a time.
- Phase 11 last.

## Parallel examples

- Phase 3: T008 and T009 beside T010 to T012.
- Phase 4: T014, T015, T017, and T018 (T017 and T018 after their classes).
- Phase 5: T027 and T028 after T020 to T023.

## Implementation strategy

Phases 1 to 6 deliver User Story 1, the setup route, which every other route
shortens. Then User Stories 2 and 3, then 4 and 5. Commit at least once per
phase.

## Changes from the owner's testing (2026-12-10 to 2026-12-11)

- [x] T064 Save the connection when the last page opens, connect it, and open it in a new tab
- [x] T065 Hide Back on the last page, and list every drive as it arrives
- [x] T066 Keep the wizard's session open when its connection is saved, and word the status line for unrecognized bytes by the clients the connection serves
- [x] T067 Add the apple-to-PC picture and the pulsing Get started button to the CassoLink empty state; draw the apple's leaf more upright
- [x] T068 Match the row spacing in Options > General, Options > Copy protection, and the wizard's checklist page
- [x] T069 Say "click" for wizard buttons, and reword the last page
- [x] T070 Remove 230,400 baud from the speed list; IIgs support at 230,400 is GitHub issue #201
- [x] T071 Raise the CassoLink program version to 126 after merging master
