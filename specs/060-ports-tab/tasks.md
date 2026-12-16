# Tasks: Ports Tab and Printer Attachment on Its Connector

**Input**: Design documents from `specs/060-ports-tab/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/ui-contract.md, quickstart.md

**Tests**: Included. The constitution requires a unit test for each component.

**Format**: `[ID] [P?] [Story?] Description`. `[P]` marks tasks in different files with no dependency on an unfinished task. Every phase ends in a commit that builds and passes its touched tests. Paths are relative to `CassoEmuCore/Ui/Settings/` unless they start with another folder.

## Phase 1: Setup

- [ ] T001 Run `scripts/FetchRoms.ps1`, build Debug x64 with `scripts/Build.ps1`, and run the baseline classes with `scripts/RunTests.ps1`: `SlotCardsTests`, `HardwarePageTests`, `DiskPortPageTests`, `SerialCardPageTests`, `SettingsPanelStateTests`, `SuperSerialCardMachineTests`, `CpuCommandDispatcherTests`, `Apple2cBootTests`, `MachineConfigTests`

## Phase 2: Foundational - shared row panel

**Purpose**: One implementation of the row list for both tabs (FR-019). No behavior change.

- [ ] T002 Create `SettingsRowPanel.{h,cpp}` from `SlotsPage`: row labels and value controls, `GetRowRect`, `GetRowLabelRect`, selection with a callback, column measurement, the joined outline, the press that selects and focuses a row, and the Tab group (`SlotsTabGroup`). Add both files to `CassoEmuCore/CassoEmuCore.vcxproj`
- [ ] T003 Change `SlotsPage.{h,cpp}` to use `SettingsRowPanel`, and delete the moved code with no forwarders
- [ ] T004 Add `UnitTest/UiTests/SettingsRowPanelTests.cpp` with stub row controls: selection by press and by focus, row and label rectangles, the Tab group's place after the selected row, and a detail change on selection. Add it to `UnitTest/UnitTest.vcxproj`
- [ ] T005 Build, run T004's class and the Slots tests from T001, and commit `refactor(settings): Factor the row list out of the Slots tab`

**Checkpoint**: The Slots tab works the same way on the shared component.

## Phase 3: Foundational - the running machine

**Purpose**: Any number of connectors can have the printer, and a Super Serial Card is addressed by slot (FR-013, FR-022).

- [ ] T006 [P] Add tests to `UnitTest/EmuTests/SuperSerialCardMachineTests.cpp`: the printer on a parallel card and a Super Serial Card together, with bytes from both in the ring in order; with one disconnected, the other is attached; `refs.printerRing` is cleared with the last one; switches set on the card in slot 2 don't change the card in slot 1
- [ ] T007 [P] Add a test to `UnitTest/EmuTests/Apple2cBootTests.cpp`: the printer on both //c ports, with bytes from both in the ring, and both ports' ready lines dropping when the ring is nearly full
- [ ] T008 Change `CassoEmuCore/Shell/MachineHost.{h,cpp}`: a printer endpoint for each port and an attached flag for each parallel card in place of `m_printerPort`, `m_printerEndpoint`, and `m_printerSlot`; remove both `ERROR_BUSY` checks; tick each busy endpoint; set or clear `refs.printerRing` in one function
- [ ] T009 Change `CassoEmuCore/Shell/MachineBuilder.cpp`: `WireParallelPrinter` attaches the printer whether or not another connector has it, and `WireSuperSerialCard` registers each card with the host by slot
- [ ] T010 Add the slot to the switch command: `CassoEmuCore/Shell/CpuCommandDispatcher.cpp`, `CpuCommandTargets.h`, `EmulatorShell.h`, `EmulatorShellCpuThread.cpp` (switches and the attachment problem, both by slot), `SerialCardNotice.{h,cpp}` (report the first enabled card that has a problem), `SettingsApplyAdapter.{h,cpp}`, and the sink interface. Update `UnitTest/EmuTests/CpuCommandDispatcherTests.cpp` and `UnitTest/UiTests/SettingsRecordingSink.h`
- [ ] T011 Build, run the touched classes, and commit `feat(printer): Allow the printer on several connectors`

**Checkpoint**: The machine accepts several printers. Settings offers one until Phase 5.

## Phase 4: User Story 1 - Serial ports on the Ports tab (P1)

**Goal**: A Ports tab with the two serial ports, and no serial rows on the Machine tab.

**Independent Test**: Quickstart scenarios 1, 2, and 4, with Port 1 set to ImageWriter II first.

- [ ] T012 [P] [US1] Add `UnitTest/UiTests/SerialAttachmentViewTests.cpp`: the //c list and the card list in order; identical lists for Port 1 and Port 2; a missing COM port listed last; the TCP number's default by connector; an invalid number not reported to the callback; the conflict note
- [ ] T013 [P] [US1] Add `UnitTest/UiTests/PortsPageTests.cpp`: the row labels and summaries; a device picked for Port 2 changes only Port 2; the TCP number is staged; a rebuild follows a new staged machine
- [ ] T014 [US1] Create `SerialAttachmentView.{h,cpp}` with the methods listed in research.md R7: the device list in one function, the note, the TCP port number, and the conflict note. Move `BuildSerialChoices` and `DescribeSerialDevice` out of `HardwarePage` into it
- [ ] T015 [P] [US1] Create `SettingsTextRow.{h,cpp}`: a focusable row that draws elided text, selects its row on focus, and reports Up and Down
- [ ] T016 [US1] Add to `SettingsConnectors.{h,cpp}` a function that lists the other connectors with the same TCP port number (FR-023)
- [ ] T017 [US1] Create `PortsPage.{h,cpp}` from `SettingsRowPanel` with the Port 1 and Port 2 rows and one `SerialAttachmentView` for the selected port
- [ ] T018 [US1] Change `SettingsSheet.{h,cpp}`: create the Ports page, make it visible only on the //c models, set its popup host, text renderer, and COM ports, and include it in each place that rebuilds pages. The Disk port tab stays until Phase 8
- [ ] T019 [US1] Remove the serial port rows from `HardwarePage.{h,cpp}`, move the COM port list to `SettingsSheet`, and move the `BuildSerialChoices` tests from `HardwarePageTests.cpp` to T012's class
- [ ] T020 [US1] Build, run the touched classes, and commit `feat(settings): Add the Ports tab for the //c serial ports`

## Phase 5: User Story 2 - Printer attached at its connector (P1)

**Goal**: Each connector offers the ImageWriter II and is independent of the others.

**Independent Test**: Quickstart scenarios 3 and 6 to 10.

- [ ] T021 [P] [US2] Rewrite the printer tests in `UnitTest/UiTests/SettingsPanelStateTests.cpp` for data-model.md rules 1 to 7. Replace the tests for the one-printer rule, the restored device, and the disconnect when a card is turned off. Add: the printer on two connectors survives Apply and reload; a file with `beforePrinter` loads; Cancel restores every connector
- [ ] T022 [P] [US2] Change `FindPrinterConnection` to `GetPrinterConnections` in `CassoEmuCore/Core/MachineConfig.{h,cpp}` and its test in `UnitTest/EmuTests/MachineConfigTests.cpp`
- [ ] T023 [US2] Change `SettingsConnectors.{h,cpp}`: remove `SetPrinterConnection`, `GetPrinterChoices`, and the restore of the displaced device; add `GetPrinterConnections`; set the attachment and the switches by slot; implement the mode rules; apply each changed connector once
- [ ] T024 [US2] Remove `portBeforePrinter` and `portPathBeforePrinter` from `SettingsPanelState.{h,cpp}` and `SettingsJson.cpp`, and the printer handling from `SetHardwareEnabled`. Push each enabled card's changed switches by slot in `Apply`. Remove `TakeNotice` and the notice callbacks in `HardwarePage` and `SettingsSheet` if nothing else uses them
- [ ] T025 [US2] Change `SerialCardPage.{h,cpp}` to use `SerialAttachmentView` with ImageWriter II in the list, edit the card in its slot, rebuild the mode and switches after a device change, and display the printer mode note, the disconnect note, and the TCP conflict note. Remove its message box callback. Update `UnitTest/UiTests/SerialCardPageTests.cpp`
- [ ] T026 [P] [US2] Create `ParallelCardPane.{h,cpp}` with the "Attached" dropdown and `UnitTest/UiTests/ParallelCardPaneTests.cpp`
- [ ] T027 [US2] Use `ParallelCardPane` in `SlotsPage.{h,cpp}` in place of the "has no options" text, include it in the panel's minimum width, and add tests to `UnitTest/UiTests/SlotCardsTests.cpp`: a new parallel card has the printer when another connector has it too, the second of two Super Serial Cards is the one edited, and replacing or removing a card that has the printer removes its connection from `GetPrinterConnections`
- [ ] T028 [US2] Remove the connector dropdown and its message box callback from `PrintingPage.{h,cpp}` and `SettingsSheet.cpp`. The banner lists the connectors as text until Phase 7
- [ ] T029 [US2] Set `serial1` to `imagewriter` in `Resources/Machines/Apple2c/Apple2c.json` and `Resources/Machines/Apple2cPlus/Apple2cPlus.json`. Add both old files' hashes to `s_kPriorDefaultHashes` in `CassoEmuCore/AssetBootstrap.cpp`
- [ ] T030 [US2] Update the tests that need a loopback on a stock //c's port 1, starting with `Apple2cBootTests::SerialPortsLoopBackViaBuiltInAcia`, and check `ScenarioTests` for //c tests that use port 1. Add tests that a stock //c and //c Plus have the printer on port 1, and, in `UnitTest/EmuTests/UserConfigStoreTests.cpp`, that a saved `ports` array overrides the new default
- [ ] T031 [US2] Build, run the touched classes and every class that builds a //c, and commit `feat(settings): Attach the printer at its connector`

**Checkpoint**: All P1 behavior except the keyboard walk is in place.

## Phase 6: User Story 5 - Keyboard (P1)

**Goal**: Every control is reachable and operable with the keyboard.

**Independent Test**: The keyboard walk in quickstart.md.

- [ ] T032 [US5] Add tests to `PortsPageTests.cpp` and `SettingsRowPanelTests.cpp`: the Tab order for each row and each device, forward and back; Up and Down between rows; the focus stays on the row's control after a rebuild
- [ ] T033 [US5] Fix what T032 finds in `PortsPage.cpp`, `SettingsRowPanel.cpp`, and `SettingsTextRow.cpp`, and refresh the focus order when a detail control appears or disappears
- [ ] T034 [US5] Build, run the touched classes, and commit `feat(settings): Make the Ports tab work from the keyboard`

## Phase 7: User Story 3 - Printing tab lines (P2)

**Goal**: A line for each connector that has the printer, which opens that connector's row.

**Independent Test**: Quickstart scenarios 11 and 13.

- [ ] T035 [P] [US3] Add `UnitTest/UiTests/PrintingPageTests.cpp`: the text for each kind of connector, for none on a //c and on a machine with slots, and for two connectors; a click and Enter each call the callback with the line's connector; the page controls are enabled with no printer attached
- [ ] T036 [US3] Replace the banner in `PrintingPage.{h,cpp}` with one `DxuiButton` link for each connector, rebuilt when the staged connectors change
- [ ] T037 [US3] Add the function to `SettingsSheet.{h,cpp}` that opens the Ports or Slots tab, selects the connector's row, and focuses it. With no printer, it selects the row ui-contract.md specifies. Put the choice of tab and row in a function a unit test can call
- [ ] T038 [US3] Build, run the touched classes, and commit `feat(settings): Link the Printing tab to the printer's port`

## Phase 8: User Story 4 - Disk port row (P2)

**Goal**: The chain editor is the Disk port row's detail pane, and the Disk port tab is gone.

**Independent Test**: Quickstart scenario 5.

- [ ] T039 [P] [US4] Add tests: the summary for an empty chain, one drive, and a full chain in `PortsPageTests.cpp`; the editor in a pane with no heading, and the limits for each model, in `DiskPortPageTests.cpp`; the Tab order through each drive's dropdown and Remove button
- [ ] T040 [US4] Change `DiskPortPage.{h,cpp}` to lay out in the detail panel with no heading, and report a chain change through a callback
- [ ] T041 [US4] Add the Disk port row to `PortsPage.{h,cpp}`, with the summary from `DiskPortPage::GetDriveLabel`, and include the editor in the panel's size
- [ ] T042 [US4] Remove the Disk port tab from `SettingsSheet.{h,cpp}`
- [ ] T043 [US4] Build, run the touched classes, and commit `feat(settings): Move the disk port to the Ports tab`

## Phase 9: Documentation and verification

- [ ] T044 [P] Update `README.md` where it mentions the Disk port tab and the printer's setting, and add the `CHANGELOG.md` entries
- [ ] T045 Search the tree for text that refers to the Printing tab as the place to connect the printer, or to the Disk port tab, and correct it, including `docs/`
- [ ] T046 With the owner's approval to open Casso, walk quickstart.md: every scenario, and the keyboard walk on every page and option combination, at the owner's display scale. Capture each tab for the owner's review of the wording
- [ ] T047 Run the full unit tests with `scripts/RunTests.ps1` and `scripts/CheckStyle.ps1 -Mode Tree`, and fix what they find
- [ ] T048 Commit the documentation and fixes, push `060-ports-tab`, and report the branch, what was verified, and what is left. Do not merge to master

## Dependencies

```text
Phase 1 -> Phase 2 -> Phase 4 (US1) -> Phase 5 (US2) -> Phase 6 (US5) -> Phase 9
           Phase 3 ---------------------^              -> Phase 7 (US3) -^
                      Phase 4 (US1) --------------------> Phase 8 (US4) -^
```

- Phases 2 and 3 do not depend on each other.
- US2 depends on US1 for `SerialAttachmentView` and the Ports tab.
- US3 depends on US1 and US2. US4 depends on US1.
- T039's Tab order test completes US5's second scenario.

## Parallel Work

T006 with T007; T012 with T013 and T015; T021 with T022 and T026. One session does the work, so these only indicate freedom in the order.

## Implementation Strategy

Phases 1 to 6 are the P1 stories. Phase 5 is a good place to stop for review, since the printer works from every connector there. Phases 7 and 8 complete the Printing tab lines and remove the Disk port tab.
