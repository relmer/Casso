---
description: "Task list for 040-disk-inspector, first release"
---

# Tasks: Disk Inspector (first release)

**Input**: Design documents from `specs/040-disk-inspector/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/, quickstart.md

**Tests**: Required. The constitution (Principle II) requires unit tests for all
production code, and every new test is shown to fail first (revert the fix or
stub the implementation, read the assertion message, restore, stamp the file).
Test images are made up; nothing reads a real file in `UnitTest`.

**Organization**: Build order follows plan.md. The first release reaches
master in two merges (owner decision, 2026-10-08): **Merge 1** (Phases 1 to 4)
is the shared sector writer, the GH #170 fix; **Merge 2** (Phases 5 to 17) is
the rest of User Stories 1 to 10. User Stories 11 to 16 (later release) are
not in this file. Story priorities give build order only; no story ships
without the others in its merge.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies on incomplete tasks)
- **[Story]**: Which user story the task belongs to (US1 to US10)
- Paths are from the repository root. New `.h`/`.cpp` pairs are added to their
  project's `.vcxproj` and `.vcxproj.filters` in the same task.
- `CEC/` abbreviates `CassoEmuCore/`; `DD/` abbreviates `CassoEmuCore/Devices/Disk/`;
  `A2C/` abbreviates `CassoEmuCore/Machines/Apple2/Common/`; `UI/` abbreviates
  `CassoEmuCore/Ui/DiskInspector/`; `UT/` abbreviates `UnitTest/EmuTests/`.

---

## Phase 1: Setup (Merge 1)

- [X] T001 Merge `origin/master` (with the woz-info-fields merge `d78d2941a`) into `040-disk-inspector` with `--no-ff`
- [X] T002 Build x64 Debug and run the full unit suite to record the post-merge baseline (counts and any pre-existing failures) in this file's Notes section
- [X] T003 Confirm none of the "built once" parts is on master yet (`git grep` for `DiskMarkPattern`, `DiskFieldFormat`, `DurableCommit`, `OnLatchLoad`, `DriveStatusPublisher` on `origin/master`) and record the result in Notes
- [X] T004 [P] Add a `Devices\Disk\Inspector` filter to `CassoEmuCore/CassoEmuCore.vcxproj.filters` and an `EmuTests\Inspector` filter to `UnitTest/UnitTest.vcxproj.filters`

---

## Phase 2: Foundational (Merge 1): field formats, framing and stored maps

**Purpose**: What both the shared sector writer and the analyzer stand on.

### Tests

- [X] T005 [P] Write `UnitTest/Devices/DiskMarkPatternTests.cpp`: parse `D5 AA 96`, `D5 AA ??`, two-nibble marks, rejection of bad text (error format per coding standards), match and no-match over nibble spans
- [X] T006 [P] Write `UnitTest/Devices/DiskFieldFormatTests.cpp`: 4-and-4 round trip; 6-and-2 encode/decode of every byte value with checksum; 5-and-3 encode/decode against at least three vectors worked by hand from Beneath Apple DOS's description (recorded in the test file's comments, not computed by Casso's encoder); body lengths 342 and 410; checksum of all-zero and all-$FF sectors
- [X] T007 [P] Create `UT/InspectorTestImages.h` / `.cpp`: builders for made-up bit tracks (16-sector, 13-sector, mixed, given volume, given sync widths, extra zero cells after given nibbles, field spanning the index, planted anomalies) and flux tracks from cell lists with per-stretch cell times, reusing `WozLoader::BuildSyntheticV21` for WOZ output
- [X] T008 [P] Write `UT/LatchFramerTests.cpp`: framing from the index after one turn, loop wrap, sync widths 9 and 10, extra-zero counts, noise kind (three zero cells in a nibble), random-bit regions at the drive's limit, NIB FF runs as sync; SC-002: for every test track, framed nibbles equal the nibbles `Disk2NibbleEngine` latches on its second turn outside random-bit regions and the nibbles before the next sync run
- [X] T009 [P] Write `UT/FieldLocatorTests.cpp`: 16-sector and 13-sector address and data fields located with cells and passing order; data search window of 48 nibbles (just inside, just outside); search ends at the next address prologue; an address field with a failed checksum still pairs; repeated sector numbers kept in passing order
- [X] T010 [P] Extend `UT/WozLoaderTests.cpp`: a save keeps the stored TMAP for every quarter track whose record exists (standard layout N-0.25/N/N+0.25, layout with N+0.5 to a neighbor, Casso's layout), keeps a bit record that FLUX overrides with its TMAP entry, and keeps the bytes of records no map refers to

### Implementation

- [X] T011 [P] Create `CassoCore/DiskFieldKind.h` (`Sixteen`, `Thirteen`) and `CassoCore/DiskMarkPattern.h` / `.cpp` (up to three nibbles, each a value or any; `TryParse`, `Matches`, `ToText`), pure, to 035 T713's design
- [X] T012 Create `DD/DiskFieldFormat.h` / `.cpp`: standard prologues and epilogues as `DiskMarkPattern`s, 4-and-4 encode/decode, 6-and-2 and 5-and-3 translate tables and their inverses, encode and decode of 256 bytes with checksum (decode keeps going past a bad checksum and reports it), body lengths `kBody62 = 342` and `kBody53 = 410` (depends on T011)
- [X] T013 Create `DD/Inspector/TrackCopy.h` (slot, kind, bits and bit count or flux bytes, `guestWriteCount`; immutable, shared through `shared_ptr<const>`) and `DD/Inspector/DiskCopy.h` (`mediaId`, format, quarter-track map, copies per record, image details pointer, write-protect causes)
- [X] T014 Create `DD/Inspector/LatchFramer.h` / `.cpp`: frames cells into `Nibble`s (value, startCell, widthCells, extraZeroCells) per research R3; flux decoded to cells with `Disk2NibbleEngine`'s unit constants and `FluxBitView`'s rule, keeping per-cell recorded times (an interval read as n cells gives each cell interval/n); random-bit regions from the engine's MC3470 window constant (shared, not copied); NIB and NB2 FF runs as sync
- [X] T015 Create `DD/Inspector/FieldLocator.h` / `.cpp`: finds address and data fields for 16- and 13-sector formats with `DiskFieldFormat`, pairs them (FR-013; `kDataSearchWindowNibbles = 48`), records each field's start and end cell, marks found, stored and computed checksums, and decodes data bodies (depends on T012, T014)
- [X] T016 Add `WozFileLayout` to `A2C/WozMetadata.h` (stored `tmap[160]`, `flux[160]`, `hasFluxMap`, `records` with v2 and v1 fields, `isReferenced`, `sourceMap[160]`) and fill it in `WozLoader::Load` in `A2C/WozLoader.cpp`; copy it wherever `WozMetadata` is copied, including `DD/DiskImageStore.cpp` near `:1501`
- [X] T017 Change `WozLoader::Serialize` in `A2C/WozLoader.cpp` to write TMAP from the stored map for every quarter track whose record still exists, keep a bit record FLUX overrides, and keep unreferenced records' bytes (contracts/woz-image-details.md, Saving) (depends on T016)

**Checkpoint**: T005 to T010 pass; the full suite is still green.

---

## Phase 3: User Story 9, part 1 - Shared sector writer (Merge 1, GH #170)

**Goal**: Every direct sector write changes only the data fields it writes, finds tracks through the map, keeps flux timing, and saves durably (FR-110 to FR-116).

**Independent Test**: SC-017 through the `disk` command on DSK, DO, PO, NIB, NB2 and WOZ (bit, flux, standard layout, N+0.5 layout, Casso's layout, volume 130, records out of track order).

### Tests

- [X] T018 [P] [US9] Write `UT/DurableCommitTests.cpp` over `UT/FakeDiskFileIo.h` extended with per-step fault injection: Replace and CreateNew each succeed; a failure at each step (write temporary, copy metadata, flush, replace or rename) leaves the target byte-for-byte as it was and removes the temporary
- [X] T019 [P] [US9] Write `ScenarioTests/DurableCommitFileTests.cpp`: real-file `FlushToStorage`, `CopyFileMetadata` and `RenameWithoutReplacing` in a scratch folder of their own, cleaned up before any assert (owner decision relayed by 041)
- [X] T020 [P] [US9] Write `UT/SectorFieldWriterTests.cpp`: bit track (cells outside the body and checksum unchanged, each nibble's extra zero cells kept, bit count unchanged), field spanning the index, two sectors numbered $5 (only the selected place changes), flux track (each new cell takes the old cell's recorded time, turn time unchanged, transitions outside the field unchanged), quarter track in TMAP and FLUX (only the flux record changes), checksum Recompute vs KeepStored, 13-sector write decodes by the hand-worked vectors, nibble-count mismatch changes nothing, all-or-nothing over several writes, a record read by several quarter tracks changed once
- [X] T021 [P] [US9] Write `UT/TrackWritabilityTests.cpp` cases (extend the existing file if present): standard layout, N+0.5 to a neighbor and Casso's layout accepted; a quarter track mapped to a record of its own fails with that quarter track and record in the message; unformatted and nothing-recorded tracks fail (FR-115); keep `TrackWritability_HalfTrackData_RefusesTheWholeImage` passing
- [X] T022 [P] [US9] Extend `UT/DiskWritePathTests.cpp` and `UT/CrossFormatWriteTests.cpp` for SC-017: `sectorwrite`, `blockwrite`, `put`, `delete`, `boot` on each format; volume 130 kept in every address field; changed tracks keep length, sync runs and sector places; record 14 with track 13 written and read back by `sectorread`; a track with a bad checksum fails `put` with the track and reason; the file byte-for-byte unchanged on every failure; update any existing assertion of volume 254 or 50,624 bits after a write
- [X] T023 [P] [US9] Extend `UT/DiskCommandRunnerTests.cpp`: assembler `--disk` output through `Cli/ImageArtifactSink.cpp` keeps a WOZ's volume and lengths; error text for FR-114 and FR-115 in the standard format

### Implementation

- [X] T024 [US9] One self-contained commit for 041 to cherry-pick: `DD/DurableCommit.h` / `.cpp` to 041's settled signature (`Commit (IDiskFileIo &, targetPath, bytes, invocationTag, CommitMode, progress)`, `CommitMode { Replace, CreateNew }`), `IDiskFileIo` gains `FlushToStorage`, `CopyFileMetadata`, `RenameWithoutReplacing` in `DD/IDiskFileIo.h`, `CEC/Seams/Win32DiskFileIo.h` / `.cpp` and `UT/FakeDiskFileIo.h`, project entries, T018 and T019; send the pushed SHA to the 041 session. **Blocked until 041 sends the settled signature**
- [X] T025 [US9] Add `DiskImage::ResolveWholeTrack (int track)` in `DD/DiskImage.h` / `.cpp` and route every slot-N-as-track-N use through it: `NibblizationLayer::GetTrackBits`, `DecodeTracks`, `RenibblizeTracks`, `WriteFluxTrackSectors` in `A2C/NibblizationLayer.cpp`
- [X] T026 [US9] Add a per-slot `isChangedByWriter` flag to `DD/DiskImage.h` / `.cpp`, set by the writer and cleared by a save, never set by guest writes
- [X] T027 [US9] Create `DD/SectorWrite.h` (API type: slot, fieldStartCell or -1, sectorNumber, fieldKind, bytes[256], table, checksumMode, policy) and `DD/SectorFieldWriter.h` / `.cpp` per contracts/sector-writer.md: locate fields with `FieldLocator`, encode with `DiskFieldFormat`, write bit tracks nibble by nibble in place keeping extra zero cells, write flux fields by recorded cell times (FR-111, FR-113), all or nothing, `SectorWriteError` with quarter track, record and reason (depends on T012, T015, T025, T026)
- [X] T028 [US9] Rewrite `TrackWritability::Evaluate` in `A2C/TrackWritability.cpp` to FR-114 and FR-115 (Strict policy), with messages in the standard error format; leave the editor exemption to the `Editor` policy in `SectorFieldWriter`
- [X] T029 [US9] Change `VolumeImage::SaveBitStream` in `A2C/VolumeImage.cpp` to decode the prior state, diff by sector, and hand each changed sector to `SectorFieldWriter` with `Strict` instead of calling `RenibblizeTracks`; remove `WriteFluxTrackSectors`' blank-track fallback and nominal-cell timing in `A2C/NibblizationLayer.cpp`, leaving `NibblizeWithMap` for formatting only (depends on T027, T028)
- [X] T030 [US9] Write NIB and NB2 records whose only change is the writer's by copying the changed nibbles into the stored track bytes in place in `A2C/NibbleImageCodec.cpp` `Serialize` (R17) (depends on T026)
- [X] T031 [US9] Move `DiskImageSession::CommitImage` in `DD/DiskImageSession.cpp` onto `DurableCommit` (Replace) (depends on T024)
- [X] T032 [US9] Run the scenario suite (`scripts/RunTests.ps1 -Build -Scenario`) and fix every failure; DOS 3.3 and ProDOS must read images the `disk` command wrote

**Checkpoint**: SC-017 passes in full; the scenario suite is green.

---

## Phase 4: Merge 1 gate

- [X] T033 Merge `origin/master` again; `git add -A`; `scripts/CheckStyle.ps1 -Mode Tree`
- [X] T034 Full unit suite Debug and Release x64; ARM64 Debug and Release builds; `scripts/Build.ps1 -Target Rebuild -RunCodeAnalysis`; scenario suite
- [X] T035 Draft the CHANGELOG `[Unreleased]` entry (GH #170: `disk` command writes keep each track's volume, sync and length, accept standard WOZ layouts and find tracks through the map; sector writes on flux tracks keep the recorded timing) and send the text to the owner before pushing
- [X] T036 (merged as 7e6addc6e from 040-merge1, which cherry-picked the GH #170 commits onto master so the unfinished inspector stayed off it) Merge `040-disk-inspector` to master with `--no-ff` (`merge(disk): ...` subject), push, watch CI to completion, close GH #170, message the 035 session (T713 files on master) and the 041 session (DurableCommit SHA)

---

## Phase 5: Foundational (Merge 2): loader, analyzer core, window skeleton

**Purpose**: Everything every view needs. Blocks Phases 6 to 17.

### Tests

- [X] T037 [P] Write `UT/WozImageDetailsTests.cpp`: `ReadInfo` reads every INFO field for v1, v2, v3 with `has...` flags; `Describe` and `WozCompatibility::ReadRequirements` agree with it; the FR-053 split table in contracts/woz-image-details.md row by row (all-zero record writable; count with zero start or block count damaged; start block 1 or 2 damaged; bit count past blocks damaged; map entry 160-254 damaged per quarter track; 255 unmapped); every FR-051 problem detected once, with "damaged" only where FR-048 allows; SC-010: each damaged-track case from spec 038 loads with its damaged quarter tracks and reasons
- [X] T038 [P] Write `UT/TrackAnalyzerTests.cpp`: classification order of FR-016 (nothing, damaged, 16, 13, 13 and 16, unformatted over 50%, nonstandard); FR-015 detections each once; measurements of FR-017; physical track of a record from the middle of its quarter tracks (N.5 accepts N or N+1); sectors not checked when checks are off (FR-020)
- [X] T039 [P] Write `UT/DiskAnalyzerTests.cpp`: summary of FR-018 (each record once, format chip rule, hidden zero chips); quarter-track findings of FR-048 including all exempt layouts; SC-013 (DSK, NIB, WOZ standard layout, Casso's WOZ, N+0.5 WOZ of one disk: no findings); SC-001 over every made-up anomaly image; SC-003 timing in Release
- [X] T040 [P] Write `UT/DecodeSettingsTests.cpp`: custom marks with `??` per track range, "Match standard marks too" on and off, checks off, `IsStandard`, reset

### Implementation

- [X] T041 Add `WozInfo` to `A2C/WozMetadata.h` and `static void WozLoader::ReadInfo (const std::vector<Byte> &, WozInfo &)` in `A2C/WozLoader.h` / `.cpp`; make `kInfoOffsetDiskSides = 37` public and remove the file-static `kInfoDiskSidesOff`; `WozLoader::Description` has a `WozInfo` filled by `ReadInfo`; `WozCompatibility::ReadRequirements` reads through `ReadInfo` with its signature unchanged; update `UT/WozBitTimingTests.cpp` asserts to `desc.info.bitTiming`
- [X] T042 Complete `WozFileLayout` in `A2C/WozMetadata.h` / `A2C/WozLoader.cpp` with chunks (ID, offset, size), META entries in file order, CRC stored/computed/match, and `ImageFileProblem` list (FR-051)
- [X] T043 Split zero-length records in `WozLoader::ParseV2Track` and `ParseV2FluxTrack` (`A2C/WozLoader.cpp`) per R9; add `DamageReason::RecordLocationMissing`, `RecordInHeader`, `MapEntryOutOfRange`, extend `CountExceedsBlocks` to bit records, and add a per-quarter-track `DamagedQuarterTrack` list in `DD/DiskImage.h` / `.cpp` merged into `GetDamagedQuarterTracks`
- [X] T044 Create `DD/Inspector/DecodeSettings.h` / `.cpp` (list of `DecodeRange` with marks, `matchStandardToo`, checks; later-release slot left empty; `IsStandard`, `MakeStandard`)
- [X] T045 Create `DD/Inspector/ITrackFormatDecoder.h` and the 16- and 13-sector decoders over `FieldLocator`, honoring `DecodeSettings` (R30)
- [X] T046 Create `DD/Inspector/TrackAnalysis.h` (Nibble, Field, Sector, TrackMeasurements, TrackClass per data-model.md) and `DD/Inspector/TrackAnalyzer.h` / `.cpp`: nibble kinds, pairing, sector states, DOS 3.3 logical sector and ProDOS block for 16-sector tracks, editability with reason (FR-096), classification, measurements, per-track findings (depends on T014, T015, T044, T045)
- [X] T047 Create `DD/Inspector/Finding.h` and `DD/Inspector/FindingFormatter.h` / `.cpp` (neutral wording per FR-048; text reviewed against the spec's quoted examples)
- [X] T048 Create `DD/Inspector/ImageDetails.h` / `.cpp` from `WozInfo`, `WozFileLayout`, file attributes and sector order (depends on T041, T042)
- [X] T049 Create `DD/Inspector/DiskAnalyzer.h` / `.cpp`: quarter-track entries, records shared by quarter tracks, cross-track findings (FR-048 quarter-track rule, volume differences, 13-sector fields beside 16-sector, track length on WOZ bit and flux only), `DiskSummary` (FR-018), `headLimit` from `Disk2Controller::kMaxQuarterTrack` (depends on T046 to T048)
- [X] T050 Create `CEC/Ui/DiskInspector/AnalysisScheduler.h` / `.cpp` on `CEC/Shell/BackgroundWorkQueue.h`: per-record newest-wins work items with `mediaId` and write count, stale results dropped, "Analyzing" state (FR-021, R18)
- [X] T051 Spike the Dxui custom drawing hook: `Dxui/Widgets/DxuiCustomVisual.h` / `.cpp` rendering D3D11 content into its rectangle within the window's frame; then `UI/PlatterRenderer.h` / `.cpp` and `UI/PlatterShader.hlsl` (polar mapping, kind texture with wrapped rows, priority-reduced mip levels, palette constant buffer); measure SC-004 at fit and 600× and record the result in research.md R19; fall back to CPU quads per R19 if SC-004 fails with the shader or the hook changes the frame timing or device state of any other Dxui window
- [X] T052 [P] Create `UI/DiskInspectorPalette.h` / `.cpp` (fallback colors for dark and light surfaces, symbol table per FR-079 from `UnicodeSymbols.h`) and add `DiskInspectorColors` to `Dxui/Theme/DxuiTheme.h` with zero meaning fallback; set values in the three factories in `CEC/Ui/Chrome/CassoTheme.h`
- [X] T053 [P] Write `UT/DiskInspectorPaletteTests.cpp`: in each Casso theme, text at 4.5:1 or better against its background; every pair of Structure kind colors and every pair of map role colors at ΔE2000 10 or more; good and bad states distinct in grayscale
- [X] T054 Create `UI/IDiskInspectorHost.h` (disk source, requests, preferences, theme, machine state; `NullDiskInspectorHost`) and `UI/DiskInspectorWindow.h` / `.cpp` (`DxuiWindow`, 980×660 opening size, 640×460 minimum, both DPI-scaled, two columns with a splitter, toolbar, disk tabs, track tabs, square platter; `CreateParams::paceFrames` once 033 is on master)
- [X] T055 Create `UI/InspectorViewModel.h` / `.cpp`: selection (quarter track, sector, nibble range), first sector in passing order on a track change (FR-039), nearest sector after re-analysis (FR-038), state that lasts only while the window shows the same disk
- [X] T055a Create `DD/Inspector/InspectorFormat.h` / `.cpp` (FR-006: decimal tracks, blocks, volumes, counts, cell positions, times and angles in degrees clockwise from the index; hex sector numbers, byte and nibble values and offsets with `$` except in hex dumps, the Nibbles grid, sector buttons, strip labels and byte sequences; gaps in nibbles) with tests in `UT/InspectorFormatTests.cpp`; every view and the Go to parser use it
- [X] T056 Wire a minimal Casso open path: `CEC/Shell/EmulatorShellInspector.cpp` creates the window like `OpenDisk2DebugDialog` (`CEC/Shell/EmulatorShellDebug.cpp:510-583`) and shows a `DiskCopy` taken on the emulation thread at open through `CEC/Shell/InspectorRequestQueue.h` / `.cpp`, built here with its copy requests (`CopyDisk`, `CopyTracks`, `Export`) per contracts/emulation-thread.md; apply, undo and redo requests come in US9

**Checkpoint**: T037 to T040 and T053 pass; the window opens in Casso on drive 1's disk, showing an empty layout.

---

## Phase 6: User Story 1 - See how a disk is recorded (P1)

**Goal**: Platter, chips, strip, sector row, Sector data and Nibbles tabs for every format, 13- and 16-sector.

**Independent Test**: User Story 1's acceptance scenarios on made-up DSK, NIB, 13-sector WOZ, mixed and flux images.

- [X] T057 [P] [US1] Write `UT/PlatterGeometryTests.cpp`: ring per quarter track with track 0 at the rim, angle clockwise from the index, hit test returns quarter track and the sector whose field is under the point (not the first with that number), grooves at whole tracks
- [X] T058 [P] [US1] Write `UT/InspectorViewModelTests.cpp` for US1: chips text and hiding rules; sector row states, symbols and tooltips ("Sector $5, 6th past the index"); Sector data header fields; empty, damaged and no-data-field texts as FR-040 quotes them
- [X] T059 [US1] Create `UI/PlatterGeometry.h` / `.cpp` (pure: ring radii, angle mapping, hit testing, zoom and pan transforms)
- [X] T060 [US1] (nibble values and cell ticks on the zoomed platter per FR-026 still to do) Create `UI/PlatterView.h` / `.cpp`: Structure mode via `PlatterRenderer`, index mark, hub, grooves, hover and selected ring outlines, pending pattern, beyond-reach dimming and limit line, damaged hatch (FR-022, FR-023, FR-028)
- [X] T060a [US1] Platter tooltips per FR-027: track, kind, sector, the ring's sectors good out of found, flux cell time and deviation ("4.10µs cells (+4.8%)"); once nibble values show, the nibble value, offset and "cell N of M"; "Nothing recorded" with the random-bits note; none during a drag; text from a core formatter tested in `UT/InspectorViewModelTests.cpp`
- [X] T061 [US1] Create the toolbar chips with file name ellipsis and full-name tooltip in `UI/DiskInspectorWindow.cpp` (FR-018 display rules)
- [X] T062 [US1] Create `UI/TrackHeaderView.h` / `.cpp` (FR-032 lines) and `UI/TrackStripView.h` / `.cpp` with `UI/StripGeometry.h` / `.cpp`: unrolled track, kind colors, sector labels, selected sector outline in two parts across the index, write seam mark (FR-033, FR-036)
- [X] T063 [US1] Create `UI/SectorRowView.h` / `.cpp` (FR-039)
- [X] T064 [US1] Create `UI/SectorByteView.h` / `.cpp` (read-only in this phase): 16×16 hex and text columns as separate tab stops, zero and high-bit colors, bad data marked (FR-040, R20)
- [X] T065 [US1] Create `UI/NibblesTab.h` / `.cpp`: rows in steps of 8 sized to the pane, kind colors, sync widths, extra-zero counts, invalid nibbles and random-bit regions, tooltips, scroll-to-a-third on selection (FR-041)
- [X] T066 [US1] Notes in the track header and Image tab for sector images ("built from sector data") and NIB/NB2 ("no timing bits") (FR-003)

---

## Phase 7: User Story 2 - Find what is unusual or damaged (P1)

**Goal**: Findings, Tracks and Fields tabs, nibble timing details, decode settings.

**Independent Test**: Made-up image with one of each planted anomaly; Findings, Tracks and Fields against the planted list.

- [X] T067 (table rows, filters, counts and the decode settings form are tested; selecting a row is window code) [P] [US2] Extend `UT/InspectorViewModelTests.cpp`: Findings ordering, sorting, filtering and category counts (FR-049); selecting a finding selects its track, sector and field; Tracks rows (FR-047) including shared records and the synchronized-flag note; decode-settings chip and reset
- [X] T068 [US2] Create `UI/FindingsTab.h` / `.cpp` (FR-048, FR-049)
- [X] T069 [US2] Create `UI/TracksTab.h` / `.cpp` (FR-047 columns without the Casso-only marks)
- [X] T070 [US2] Create `UI/FieldsTab.h` / `.cpp` (FR-042, "Address field, checksum failed" wording per FR-023)
- [X] T071 [US2] Create `UI/DecodeSettingsDialog.h` / `.cpp`: marks with `??`, checks, track range, "Match standard marks too", "Reset to standard"; a change re-analyzes every track it covers; settings chip (FR-019, FR-020)
- [X] T071a (the switch is saved with the window's preferences in T101) [US2] "Alignment" overlay marking each track's sector 0 address field and longest sync run on the platter, with the overlay switch saved in preferences (FR-031)
- [X] T072 [US2] Show "not checked" sectors with their own color and symbol in the sector row, header, Fields tab and strip labels (FR-020)

---

## Phase 8: User Story 3 - Read flux timing (P2)

**Goal**: Timing mode on the platter and strip, Flux timing tab.

**Independent Test**: Made-up flux track mixing 3.7 µs and 4.1 µs cells.

- [X] T073 [P] [US3] Write `UT/FluxTimingTests.cpp`: per-cell deviation against 3.91 µs (about -5% and +5% for 3.7 and 4.1 µs), histogram peaks at written intervals, selection histogram covers only the sector, pairs within one cell marked, bit-track note
- [X] T074 [US3] Add Timing mode to `UI/PlatterView.cpp` and `UI/PlatterShader.hlsl` (deviation texture, range ±1% to ±25%, default ±5%, dimmed bit and sector-image tracks) and the legend for both modes (FR-024, FR-030)
- [X] T075 [US3] Add the timing line and per-cell timing to `UI/TrackStripView.cpp` (FR-033, FR-035)
- [X] T076 [US3] Create `UI/FluxTimingTab.h` / `.cpp`: interval plot at recorded time with 1, 2 and 3 cell lines, index and sector marks, linked zoom and pan, histogram with "Whole track" and "Selection" (FR-044 to FR-046)

---

## Phase 9: User Story 4 - Zoom, navigate, search and copy (P2)

**Goal**: Zoom and pan, keyboard, Go to, Find, selection, Copy, Export.

**Independent Test**: Keyboard-only walk; zoom, search and copy on a made-up image.

- [X] T077 [P] [US4] Extend `UT/PlatterGeometryTests.cpp` and create `UT/StripGeometryTests.cpp`: zoom about the pointer to 600×, recenter at fit, pan clamped to the disk, drag threshold as click; strip zoom to about 20 cells, fraction of the turn kept across tracks (FR-025, FR-034, FR-038)
- [X] T078 [P] [US4] Write `UT/InspectorSearchTests.cpp`: nibble patterns with `?` and `+`, "Any bit offset" finds unaligned matches, sector-data hex and text search with offsets, "No matches", Go to each target kind in its displayed base (FR-055, FR-056)
- [X] T079 [P] [US4] Write `UT/TrackExportTests.cpp`: sectors in physical, DOS 3.3 and ProDOS order with the bad and missing list; nibbles one byte each from the index; one-record WOZ 2.1 reopens with cell times equal to the original; image unchanged (FR-058, US4 scenario 10)
- [X] T080 [US4] Add zoom, pan, level-of-detail labels (nibble values, cell ticks) and keyboard to `UI/PlatterView.cpp` and `UI/TrackStripView.cpp` (FR-025, FR-026, FR-029, FR-034, FR-035, FR-037)
- [X] T081 [US4] Create `DD/Inspector/InspectorSearch.h` / `.cpp` and `UI/FindPanel.h` / `.cpp` (Ctrl+F, F3, Shift+F3) and `UI/GoToDialog.h` / `.cpp` (Ctrl+G). The CP/M sector target of FR-055 comes with the CP/M map in T109
- [X] T082 [US4] Add range selection and the length readout (nibbles, cells, µs) across strip, Nibbles and Sector data (FR-043)
- [X] T083 [US4] Add Copy formats of contracts/inspector-window.md, Clipboard, and "Copy sector" (FR-057) through a core clipboard text formatter in `DD/Inspector/InspectorClipboard.h` / `.cpp` with tests in `UT/InspectorClipboardTests.cpp`
- [X] T084 [US4] Create `DD/Inspector/TrackExport.h` / `.cpp` and the Export dialog in `UI/ExportDialog.h` / `.cpp` with default file names from contracts/inspector-window.md; write through `DurableCommit` (CreateNew; Replace after confirmation)
- [X] T085 [US4] Tooltips on every button, visible focus, hints text exactly as FR-007 and FR-034 quote (FR-059)

---

## Phase 10: User Story 5 - Check the image file itself (P2)

**Goal**: Image tab.

**Independent Test**: Made-up WOZ 1, WOZ 2, WOZ 2.1, bad checksum, damaged records, 3.5" disk type, DSK.

- [X] T086 [P] [US5] Extend `UT/WozImageDetailsTests.cpp` for the Image tab model: every row FR-050 lists per version, unreferenced records listed, 3.5" note on every other view (FR-054), unopenable file reason
- [X] T087 [US5] Create `UI/ImageTab.h` / `.cpp` (FR-050, FR-051, FR-054)

---

## Phase 11: User Story 6 - Watch the drive work in Casso (P3)

**Goal**: Live drive state, head marker, Follow head, refresh after writes, marks.

**Independent Test**: Boot DOS 3.3 with the inspector on drive 1, save a file from BASIC.

- [X] T088 [P] [US6] Write `UnitTest/Devices/Disk2WriteHookTests.cpp`: `OnLatchLoad` per FR-161's rule (motor running including spindown; not with the motor stopped; not for the //c IWM mode-register load); a dropped write sets WriteBlocked and counts nothing; counts per record; visit counts per quarter track; insert and reload reset; a save does not; state restore resets too once 035's machine state is on master (until then, no state restore exists to test)
- [X] T089 [P] [US6] Write `UT/InspectorHostTests.cpp`: published record per drive matches the engine after a frame; requests handled on the emulation thread between passes; `mediaId` mismatch gives `DiskChanged`; one track analysis per written track and no whole-disk analysis (SC-006); hidden window does no work and catches up on show (FR-070). Covered in `UT/InspectorStatusPublisherTests.cpp`, `UT/InspectorRequestQueueTests.cpp` and `UT/AnalysisSchedulerTests.cpp`
- [X] T090 [P] [US6] Write `UT/FollowHeadTests.cpp`: 0.3 s settle, hand selection turns it off, "Go to head" selects once
- [X] T091 [US6] Add `Disk2Controller::OnLatchLoad` (private) in `A2C/Disk2Controller.h` / `.cpp`, per-record `guestWriteCount` in `DD/DiskImage.h` / `.cpp`, per-drive visit counts, and make `Disk2NibbleEngine::GetAngle` public in `A2C/Disk2NibbleEngine.h`
- [X] T092 [US6] Create `CEC/Shell/InspectorStatusPublisher.h` / `.cpp`: per-drive `DriveHeadState` (data-model.md section 5) built on the emulation thread at the end of `RunCpuThreadFrame` and swapped as `shared_ptr<const>` under a leaf mutex; never changed after publishing
- [X] T093 [US6] Extend `CEC/Shell/InspectorRequestQueue.cpp` (built in T056) with `CopyAsInserted`, per-record write counts on copies, and re-copy of written tracks for re-analysis; copies share track buffers
- [X] T094 [US6] Add "As inserted" copies per bay in `DD/DiskImageStore.cpp` at mount and reload, and at state restore once 035's machine state is on master, shared until the guest first writes a record (R13)
- [X] T095 [US6] Add menu items "Inspect disk 1..." and "Inspect disk 2..." after salvage in `CEC/Ui/Chrome/EmulatorCommands.cpp` with ids in `Casso/resource.h`, routing in `CEC/Shell/WindowCommandManager.cpp`, enable rules in `CEC/Shell/Window/EmulatorWindow.cpp`, and right-click rows in `CEC/Shell/EmulatorShellStorage.cpp` `ShowStorageContextMenu` (FR-060)
- [X] T096 [US6] Complete `CEC/Shell/EmulatorShellInspector.cpp`: at most one window, drive selector ("Slot 6 drives only" tooltip on a slot 5 machine), no-disk, not-attached and no-controller states, re-attach after a machine change, stays open across reset and pause (FR-061, FR-070). The "Slot 6 drives only" tooltip is checked by code only: posted mouse input does not open tooltips
- [X] T097 [US6] Turning platter, head marker states (idle, reading, writing, write blocked), zoomed platter stays still with the marker moving, strip head position with fading trail and drive state (FR-064, FR-066)
- [X] T098 [US6] Follow head and "Go to head" in `UI/InspectorViewModel.cpp` and the toolbar (FR-067)
- [X] T099 [US6] Re-analysis of written tracks within 500 ms (twice a second during continuous bit writes), written and read marks with visit counts in the Tracks tab, "Reads" overlay, Find results marked out of date, write-protect state and causes in the toolbar (FR-047, FR-056, FR-065, FR-068, FR-069)
- [X] T100 [US6] Image tab changed-value marks, records added since load, "Checked when the file was read", save note (FR-071)
- [X] T101 [US6] Casso preferences: `diskInspector` block in `CEC/Config/GlobalUserPrefs.h` / `.cpp` (placement, mode, tabs, timing range, overlays, "Show deleted files", Follow head, last drive, open at exit) saved through `SaveGlobalPrefsDeferred`; reopen at launch on the last drive (FR-080)
- [X] T102 [US6] Measure SC-005 (five alternating pinned runs at Maximum speed; five 60 s runs at normal speed) and record results in Notes. Measured 2026-10-26 on RELMER-DESKTOP, pinned to one core of the cache CCD: the drive state published each frame while the window is open costs 0.78 us against 149 us to emulate a frame at Maximum speed, 0.53% (`InspectorPerformanceTests`). Accepted 2026-10-30 in place of the whole-program A/B runs and the 60 s audio and dropped-frame runs

---

## Phase 12: User Story 8 - See which file owns each sector (P4)

**Goal**: File map tab for DOS 3.3, ProDOS (subdirectories after the rebase), Apple Pascal and CP/M.

**Independent Test**: SC-014 and SC-015 images.

- [X] T103 [P] [US8] Create made-up volume builders in `UT/FileMapTestImages.h` / `.cpp`: DOS 3.3 (three T/S lists, sparse text file, empty entry, deleted file), ProDOS (tree file with a hole, forked file, deleted file; subdirectories added in Phase 16), Apple Pascal in DO and PO order (varied last-block counts, a gap, `.BAD`), CP/M in DO and PO order (two extents, sparse, deleted, user 5, user 31 system entry), and each damaged case of SC-015
- [X] T104 [P] [US8] Write `UT/FileMapTests.cpp`: SC-014 roles, owners and file order with holes; no findings on standard disks of each system; ProDOS, DOS 3.3 and all-zero disks never mapped as Pascal or CP/M; SC-015 each problem once with place and reason, files before the damage still listed, map within 100 ms; volume-found tests of FR-084 and FR-085; not-mapped reasons of FR-094
- [X] T105 [US8] Create `DD/Inspector/FileMap/SectorSource.h` / `.cpp` and `DD/Inspector/FileMap/FileMap.h` (roles, results, owners, files, `MappedFile` per data-model.md)
- [X] T106 [P] [US8] Create `DD/Inspector/FileMap/Dos33MapReader.h` / `.cpp` (catalog chain, T/S lists, deleted entries, VTOC bitmap checks, bounded walks)
- [X] T107 [P] [US8] Create `DD/Inspector/FileMap/ProDosMapReader.h` / `.cpp` (volume directory, seedling, sapling, tree, extended key blocks for forks, deleted entries, bitmap checks, and subdirectories at any depth, which needed no stub)
- [X] T108 [P] [US8] Create `DD/Inspector/FileMap/PascalMapReader.h` / `.cpp` (header test of FR-085, runs of blocks, `.BAD` files, entry order and range findings)
- [X] T109 [P] [US8] Create `DD/Inspector/FileMap/CpmMapReader.h` / `.cpp` (directory test of FR-085, skew 3n mod 16, allocation blocks, extents, user 31 system entry, deleted entries)
- [X] T110 [US8] Add file-system findings (FR-093) and CP/M sector and allocation block to sectors (FR-040) in `DD/Inspector/DiskAnalyzer.cpp`; rebuild the map after each re-analysis without decoding again (FR-083)
- [X] T111 [US8] Create `UI/FileMapTab.h` / `.cpp`: grid per system, file list with sorting and "Files touching bad sectors", "Show deleted files", Previous and Next sector in file, "Copy map", volume choice when two are found, tooltips (FR-086 to FR-095)
- [X] T112 [US8] "Files" overlay on the platter and strip, Sector data header role and owner ("HELLO, data sector 3 of 5"), Go to a file, owners in Find results (FR-090, FR-091, FR-095)

---

## Phase 13: User Story 9, part 2 - Edit a sector (P5)

**Goal**: The editor on Merge 1's writer, in Casso.

**Independent Test**: SC-016 through the editor, SC-018 to SC-020.

- [X] T113 [P] [US9] Write `UT/EditControllerTests.cpp`: overwrite-only typing in hex and text (high bit kept), paste stops at $FF and reports the overflow, per-sector "Recompute the checksum" with the header's predicted result (US9 scenario 3), Ctrl+Z and Ctrl+Y on pending edits only, Discard and Discard sector, editability reasons (FR-096 to FR-098)
- [X] T114 [P] [US9] Extend `UT/InspectorHostTests.cpp`: apply at a safe point only; machine paused from the change until saved or rolled back; post-apply verification failure restores; save failure restores and keeps edits pending ("Not applied: the file could not be saved"); preserved-copy save; undo and redo restore records exactly; unavailable after a guest write with the reason; guest write during a wait ends it and marks edits out of date; pending edits follow fields after a guest write, undo, redo and reload, and after a state restore once 035's machine state is on master (FR-099 to FR-109, SC-019, SC-020). Extended 2026-10-30 in `InspectorRequestQueueTests.cpp` and `EditControllerTests.cpp`; this found and fixed a machine run until the safe point left running when its apply's wait ended. A direct `SectorFieldWriter` test of a failed verification was added 2026-11-02. A state restore keeps the file name and changes the media id, so the inspector handles it as a reload, which the reload tests cover; the call from 035's restore is T194
- [X] T115 [P] [US9] Write `ScenarioTests/GuestVisibleInspectorEditTests.cpp`: SC-018's four cases (guest reads an edited text file; reads in a loop during "Pause and apply" see all old or all new bytes; writes in a loop end an apply wait; a test-written 5-and-3 read routine reads an edited 13-sector sector). The 5-and-3 case needs no external disk, so it is in `UT/FiveAndThreeGuestReadTests.cpp`
- [X] T116 [US9] Create `UI/EditController.h` / `.cpp` (`PendingEdit`, `EditSet`, `AppliedEdit` per data-model.md section 4) and make `UI/SectorByteView.cpp` editable with change marks by color and symbol; mark sectors with pending edits in the sector row, Tracks tab and File map grid (FR-097)
- [X] T117 [US9] Implement `Apply`, `Undo`, `Redo` and `CancelApply` in `CEC/Shell/InspectorRequestQueue.cpp` per contracts/emulation-thread.md, Safe point (R14): writer with `Editor` policy, re-analysis check, save through the store with `DurableCommit`, rollback, `isChangedByWriter` for the NIB rule, no change to `guestWriteCount` (FR-109)
- [X] T118 [US9] Apply confirmation listing sectors, quarter tracks reading each record, file, TMAP-and-FLUX note, WOZ 1 to WOZ 2 note, NIB rebuild note, DOS-may-have-the-sector note before the first apply; "Waiting for the drive to stop", "Pause and apply", "Cancel", "Run to a safe point and apply" (FR-100, FR-103, FR-104)
- [X] T119 [US9] Write-protect causes beside "Apply"; "Save edited copy..." through `DurableCommit` (CreateNew; Replace after confirmation), Save dialog excludes the disk's file and mounted files, damaged-image notes (FR-101, FR-102)
- [X] T120 [US9] Out-of-date edits, discard list after re-analysis, confirmations on drive switch, close, quit, machine change, decode settings change and eject (FR-108, Edge Cases). The machine change confirmation reads the target machine's merged config through `AssetBootstrap::HasSlot6Drives` on the UI thread; no shipped machine lacks slot 6's drives, so it was not exercised on screen
- [X] T121 [US9] Tracks tab mark for records an applied edit changed, taken from the applied-edit history, not from the writer flag a save clears (FR-109)

---

## Phase 14: User Story 10 - Compare two disks (P6)

**Goal**: Comparison in Casso.

**Independent Test**: SC-021 pairs and SC-022.

- [X] T122 [P] [US10] Create made-up pairs in `UT/ComparisonTestImages.h` / `.cpp` for every SC-021 case
- [X] T123 [P] [US10] Write `UT/DiskComparisonTests.cpp`: each planted verdict and difference once and nothing else; "Standard layout" and "Nothing recorded" not counted; tracks not compared never counted as matching; options change only the Differences tab and file comparison; timing under 1 s and 5 s in Release
- [X] T124 [US10] Create `DD/Inspector/DiskComparer.h` / `.cpp`: alignment by first shared address field or voted 8-nibble rotation, bounded Myers diff (64), flux timing within ±1%, verdicts of FR-118, sector pairing and volume differences (FR-120), file comparison by path in catalog order (R27)
- [X] T125 [US10] Comparison sources in Casso (`ComparisonSource`: image file, drive now, as inserted, its file, other drive) through the request queue; B's own decode settings; "Swap A and B", "Stop comparing" (FR-117)
- [X] T126 [US10] Comparison bar, Differences tab, result chip, Tracks "Comparison" column, "Differences" overlay, B's strip linked below A's, B's bytes in Sector data, differing nibbles marked, Previous and Next difference, Copy (FR-121)
- [X] T127 [US10] Re-comparison of changed records only, ends on eject, file deleted note, "Use B's bytes" as a pending edit (FR-122, FR-123)
- [X] T128 [US10] Add SC-022 to `ScenarioTests/GuestVisibleInspectorEditTests.cpp`: after a guest SAVE, disk now vs as inserted differs only on written tracks and the new file is only in A

---

## Phase 15: Take in 033

- [X] T129 Bring 033's code into `040-disk-inspector`: the 033 session merged 040 into `033-casso-explorer` and ran the full gate (ab9a299f7), and 040 fast-forwarded to that merge on 2026-11-09. This replaces the rebase onto `origin/033-casso-explorer`

---

## Phase 16: User Story 7 - Inspect a disk image from Casso Explorer (P7), with Explorer parts of US8 to US10

**Goal**: Explorer preview, windows, edits, comparisons; ProDOS subdirectories and forks in them.

**Independent Test**: User Story 7's scenarios; Explorer parts of SC-007, SC-009, SC-017, SC-019, SC-020.

- [X] T130 [P] [US7] Write `UnitTest/CassoExplorer/InspectorWindowSetTests.cpp`: one window per image, second "Inspect disk image" brings it to the front, several selected open several, "Compare disk images" with exactly two and A as the right-clicked image, windows close with Explorer and do not reopen; an Explorer window shows none of the Casso-only elements FR-001 lists (drive selector, Follow head, Go to head, turning disk, head marker and strip head state, drive write-protect causes, no-disk states, written and read marks, "Reads" overlay, out-of-date Find marks, Image tab changed-value marks and save note, safe-point wait, drive comparison sources). Done 2026-11-09 except "Compare disk images", done with T139 the same day: the set's tests drive it through a fake window, and the drive selector and walkthrough tests cover the parts FR-001 reserves for Casso
- [X] T131 [P] [US7] Write `UnitTest/CassoExplorer/DiskThumbnailTests.cpp`: catalog shown at once, placeholder then platter and chips, stale selections dropped, 3.5" note, error-only on failure, other formats get nothing (FR-072, SC-009 timing in Release). Done 2026-11-09: the tests drive `DiskThumbnailWorker`: rings and chips for an image, no thumbnail for one that does not open, the note for a 3.5" WOZ, only the newest selection's thumbnail taken, and SC-009's 300 ms in Release. "Inspect" on other formats is in the window set's tests. The catalog at once and "Analyzing" until the thumbnail arrives were checked on screen
- [X] T132 [US7] Create `CEC/CassoExplorer/InspectorWindowSet.h` / `.cpp` beside `CassoExplorerShell::m_window`, with file watching through the folder watcher, re-analysis on change keeping the selected track, and the "no longer there" note (FR-073 to FR-075). Done 2026-11-09: `ExplorerInspectorHost` reads the file as drive 0 of a host with no drives, with one media id for every read, so the selected track stays selected after a change. Each window's folder is watched through `IImageWatcher`, a changed file is read again 250 ms after its last change, and a file that is gone gets a note. A thread timer drives the frames. Checked on screen: a file overwritten in place was read again on track 22, and for a file moved away and back, the note appeared and then cleared
- [X] T133 [US7] Add `Verb`s "Inspect disk image" and "Compare disk images" in `CEC/CassoExplorer/CassoExplorerActions.cpp` `GetListVerbs` (single image, two images, list background inside an image) and `ShowTreeContextMenu` in `CEC/CassoExplorer/CassoExplorerWindow.cpp`; command bar unchanged (FR-073, FR-076). "Inspect disk image" done 2026-11-09 on an image's row, several selected images, the list's background inside an image and the tree's image row; "Compare disk images" done with T139 the same day, on exactly two selected images
- [X] T134 [US7] Create `CEC/CassoExplorer/DiskThumbnail.h` / `.cpp` above the existing preview in `CassoExplorerWindow::FillPreview`, on a shared newest-wins preview queue (R24); clicking opens the inspector. Done 2026-11-09: `PreviewDiskThumbnail` draws the inspector's `PlatterView` at 180 DIP with no selected ring, and the chips under it, from `DiskThumbnailWorker`, which builds them on a worker thread and posts `AppMessage::ExplorerThumbnail`. Checked on screen: mist.dsk and the damaged NIB, whose bad chips are red, and a click on the platter opened the inspector. The inspector's `SearchQuery` became `DiskSearchQuery`, since Casso Explorer has a class of that name
- [X] T135 [US7] Explorer theme colors: `DiskInspectorColors` in `Dxui/Theme/DxuiLightTheme.cpp` and `DxuiDarkTheme.cpp`; extend `UT/DiskInspectorPaletteTests.cpp` to both; live theme switch redraws every view (FR-077, FR-078). Done 2026-11-09: `DxuiLightTheme` and `DxuiDarkTheme` set the inspector colors, both are in the palette tests, and an open inspector is redrawn at once after a choice in Explorer's theme menu. The set has a copy of the theme, since an inspector outlasts the Explorer window it was opened from
- [X] T136 [US7] Explorer preferences block in `CEC/CassoExplorer/Model/CassoExplorerPrefs.h` / `.cpp` (FR-080). Done 2026-11-09: the block's JSON is `DiskInspectorPrefs::ToJson` and `FromJson`, shared by both hosts. Explorer's copy is written without Follow head, the last drive and whether the window was open
- [X] T137 [US9] Add `DiskOperations::ApplySectorEdits` ending in `CommitEdit` in `CEC/CassoExplorer/Model/DiskOperations.h` / `.cpp`; Explorer apply, undo and redo with the stale-file check, `ReloadInPlace` intent, reply shown when not a reload, edited tracks only re-analyzed, Explorer write-protect causes (FR-102, FR-105 to FR-107); tests in `UnitTest/CassoExplorer/` Done in `ExplorerInspectorHost::SaveDrive`, which commits through `DiskImageSession::CommitImage` rather than `DiskOperations::CommitEdit`: `CommitEdit` renders sectors back into the container, which rebuilds the edited tracks, and FR-105 forbids that. The commit checks and messages are the same ones `CommitEdit` uses.
- [X] T138 [US9] Confirm 033's `RunMkdir`, `RunRmdir` and `CommitEdit` writes go through the shared writer and pass SC-017's checks; add those cases to `UT/DiskWritePathTests.cpp` (the cases are in `UnitTest/EmuTests/SectorWriteThroughVolumeTests.cpp`)
- [X] T139 [US10] Explorer comparison sources ("As first opened"), "Compare disk images" switching an existing window after FR-108's confirmation (FR-117). Done 2026-11-09: the sources are "This image" and "As first opened", and A is the focused image
- [X] T140 [US8] ProDOS subdirectories at any depth and forks inside them in `DD/Inspector/FileMap/ProDosMapReader.cpp`, using 033's subdirectory constants; extend `UT/FileMapTestImages.cpp` and `UT/FileMapTests.cpp` (two levels deep, US8 scenario 3); file comparison paths through subdirectories (FR-087, FR-120). Done 2026-11-09: the reader already followed subdirectories at any depth and their forks; the test image gained SUBFORK, both forks two directories down, and a comparison test pairs a file in a subdirectory by its full path
- [X] T141 [US7] Add SC-020's Explorer-to-Casso scenario to `ScenarioTests/GuestVisibleInspectorEditTests.cpp` (with and without unsaved guest writes)

---

## Phase 17: Polish and Merge 2 gate

- [X] T142 Keyboard walk through every command and view (SC-011), scripted where the view models allow, in `UT/InspectorKeyboardWalkTests.cpp`. Walked on screen 2026-10-26 by posted keys, since no unit test creates a real window. The walk found that Tab did nothing: Dxui moves focus on Tab only in dialog mode, and the inspector is not a dialog. The inspector now walks its controls with Tab, gives the focused control Enter, Space and arrows first, and returns the keys to the views on Escape, F6 or a click. Tab reached the drive tabs, mode tabs, Follow head, every toolbar button, the track tabs, Edit sector, Copy sector, the overlay checks, Legend and the strip buttons, each with a focus ring; Enter on Legend opened it; Right on the track tabs switched tabs. F6 reaches the views. Shift+Tab cannot be posted and is checked in code only
- [X] T143 On-screen checks in every theme of each host with captures (Casso: four themes; Explorer: Light and Dark), grayscale capture for good and bad states (SC-008); launch per the workspace rules (minimized, `--title`, portrait monitor). Casso host done 2026-10-26: every tab, Timing mode and a damaged NIB in Skeuomorphic, RetroTerminal and DarkModern, and a grayscale capture in which good and bad sectors differ by their check and cross; this found and fixed Legend covering Reads in Timing mode. Phosphor done 2026-11-09 with the same views: it had no inspector colors and now has them, and its wider face wrapped the Files tab's step label and checkboxes, which are now sized to their text. Explorer host done 2026-11-09 in Light and Dark: every view of the damaged NIB, the flux WOZ's Flux view and Timing mode, a theme change redrawing an open inspector, and a grayscale capture in which good and bad sectors differ by their check and cross
- [X] T144 SC-004 scripted zoom and pan measurement; SC-003, SC-015 and SC-021 timings in Release `PerformanceTests`; record in Notes. Measured 2026-10-26 on RELMER-DESKTOP in Release (`InspectorPerformanceTests`, `DiskAnalyzerTests`, `PlatterRendererTests`): 140 KB DSK analysis 22.6 ms; 160 flux quarter track WOZ analysis 132 ms; damaged volume maps 0.07 ms at most; comparison 0.8 ms for two 140 KB disks and 12.3 ms for two flux WOZ images; platter GPU time median 0.020 ms over 240 frames. SC-004: painting the platter overlays and the strip over a zoom from fit to 640x and back and a pan, through the mock painter, takes a median of 0.06 ms and at most 0.45 ms a frame
- [X] T145 SC-007: open, use and close the inspector over every test image in both hosts without applying; every file byte-for-byte unchanged and no disk marked changed; SC-010 damaged cases shown as damaged in both hosts Casso host done 2026-10-26: 12 images (the tree's 9, the two stock disks, a flux WOZ) unchanged after open, use, close and a clean exit. Explorer host done 2026-11-09: 14 images (eight demo disks, four fixtures, the flux WOZ and the damaged NIB) each opened, a ring and two views clicked, and closed with Explorer; every file had the same hash, size and write time afterward, and no other file appeared. The damaged NIB's bad sectors and chips were drawn as bad
- [X] T146 *Bandits* locally (SC-012); real demo disks in `Apple2/Demos/` show no unexpected findings; tune R4 thresholds if needed and record in research.md. Demo disks checked 2026-10-26, thresholds unchanged (research.md R4). *Bandits* checked 2026-10-26 (kept in the scratchpad): 34 tracks with data, 19 flux; zoomed in, its flux tracks show fast and slow bands once Timing mode averages each cell over 32 cells. Before that change, each cell had its own interval and the bands were lost in transition jitter
- [X] T147 `scripts/CheckStyle.ps1 -Mode Tree`, full suite Debug and Release, ARM64 builds, code analysis, scenario suite (quickstart section 7). All passed again 2026-10-26 after the tilted view, T096, T120 and the timing tests (Debug 7001, Release 7000, scenarios 55, ARM64 Release, analysis clean). All passed 2026-11-09 with master `9408a3074` merged in (Debug 8909, Release 8909, scenarios 123, ARM64 Debug and Release, analysis clean)
- [ ] T148 CHANGELOG and README text to the owner after the owner has tested and approved; then merge to master with `--no-ff` once 033 is on master, watch CI to completion

---

## Dependencies & Execution Order

- **Phase 1 → Phase 2 → Phase 3 → Phase 4 (Merge 1)**. T024 is blocked on 041's settled `DurableCommit` signature; T025 to T030 can proceed before it, and T031 follows it.
- **Phase 5** depends on Phase 2 (framer, locator, field formats) and blocks Phases 6 to 17. It can start before Merge 1 lands.
- **Phases 6 to 10** (US1 to US5) depend on Phase 5; US2 to US5 build on US1's views.
- **Phase 11** (US6) depends on Phases 6 to 10's views.
- **Phase 12** (US8) depends on the analyzer (Phase 5) and the views.
- **Phase 13** (US9 editing) depends on Merge 1's writer, Phase 11 (requests, safe points) and Phase 12 (owner display).
- **Phase 14** (US10) depends on Phases 11 and 12.
- **Phase 15** waits for 033's master merge; **Phase 16** depends on it and on Phases 6 to 14.
- **Phase 17** depends on everything.

## Parallel Opportunities

- Phase 2 tests T005 to T010 are independent files; T011, T013, T016 can be written in parallel.
- Phase 3 tests T018 to T023 are independent; T025, T026 and T028 touch different files.
- Phase 5 tests T037 to T040 and T053 in parallel; T052 beside T041 to T049.
- Phase 12 walkers T106 to T109 in parallel once T105 is done.

## Parallel Example: Phase 12 (US8)

```text
Task: "Create Dos33MapReader in DD/Inspector/FileMap/Dos33MapReader.h / .cpp"
Task: "Create ProDosMapReader in DD/Inspector/FileMap/ProDosMapReader.h / .cpp"
Task: "Create PascalMapReader in DD/Inspector/FileMap/PascalMapReader.h / .cpp"
Task: "Create CpmMapReader in DD/Inspector/FileMap/CpmMapReader.h / .cpp"
```

## Implementation Strategy

No MVP. The first release ships whole, in two merges by owner decision:

1. **Merge 1** (Phases 1 to 4): the shared sector writer and what it needs, the
   GH #170 fix. Gates: full suite, code analysis, scenario suite, tree style,
   CHANGELOG text approved by the owner.
2. **Merge 2** (Phases 5 to 17): User Stories 1 to 10 in Casso, then in
   Explorer after the rebase onto 033. Merges only after 033 is on master.

Commit after each phase (constitution, Commit Discipline), with
`type(scope): description` subjects, and GH #170 referenced for Merge 1.

## Notes

- Built-once parts (field formats and matcher, write hook, `DurableCommit`,
  drive record fields, loader split): check master before building each.
- Every label or message the spec does not quote goes to the owner before it
  ships.
- Baseline and measurement results are recorded below as they are taken.
- T002 (2026-10-08): after merging master `d78d2941a`, Release x64 ran 6,514 tests, all passing.
- T003 (2026-10-08): none of `DiskMarkPattern`, `DiskFieldFormat`, `DurableCommit`, `OnLatchLoad` or `DriveStatusPublisher` is on `origin/master`.
- T004: the projects keep no `.vcxproj.filters` files, so there was nothing to add.
- T013: `TrackCopy` is built; `DiskCopy` moves to T056, where the window first needs it.
- T021: the FR-114/FR-115 rules are covered by `SectorWriteThroughVolumeTests` (refusal with the quarter track and record), `ContainerIntegrityTests` (an unformatted bit-stream container takes no write) and `CrossFormatWriteTests`.
- T024 and T031 wait for 041's settled `DurableCommit` signature (041 session, 2026-10-08).
- 5-and-3 layout facts come from Apple's May 1978 13-sector read/write routines (Computer History Museum release) and Beneath Apple DOS; no code was copied.

## Phase 18: Convergence

- [X] T149 [US17] Lay out the window per FR-007: the platter fills the height of its column with its zoom controls, overlays and hint over it; the track column has the track header, the sector row and one tab strip with the track tabs then the disk tabs; the strip with its controls and hint runs the full width along the bottom; verify the platter covers at least a quarter of the window at the opening size in `CEC/Ui/DiskInspector/DiskInspectorWindow.cpp` per FR-007, SC-030 (missing)
- [X] T150 [US17] Replace the always-on legend with a "Legend" button that opens it in a popup on hover, and keeps it open on a click until the next click outside it, adding the Sector data byte colors ($00, and $80 or more as Apple II text) in `CEC/Ui/DiskInspector/PlatterLegendView.cpp` and `DiskInspectorWindow.cpp` per FR-030 (missing)
- [X] T151 [US17] List every kind of cell under the pointer in the platter, strip and Nibbles tooltips, each with its swatch, the kind filling most of the spot first; extend `Dxui/Widgets/DxuiTooltip` from one swatch to one per line per FR-148, US17/AC3 (partial)
- [X] T152 [US17] Add texture to the platter in its own colors: dark seams between rings, cell grain at every zoom, a deep rim and a lit hub, in `CEC/Ui/DiskInspector/PlatterRenderer.cpp` and `platter.ps.hlsl` per FR-149 (missing)
- [X] T153 [US6] With T097, draw the head marker semi-transparent with a bullseye exactly over the head's quarter track and angle, and pass hovering, clicking and dragging through it to the platter; add a test that a press over the marker selects the cell under the bullseye in `CEC/Ui/DiskInspector/PlatterView.cpp` per FR-064, SC-032, US17/AC4 (missing)
- [X] T154 [US3] Draw the strip's timing line as a waveform over the colored bands in Timing mode, the area below it shaded, in `CEC/Ui/DiskInspector/TrackStripView.cpp` per FR-033 (partial)
- [X] T155 [US1] Draw the Sector data bytes and the Nibbles tab on a near-black panel, each view in a tint of its own, in `SectorByteView.cpp` and `NibblesTab.cpp` per FR-150 (missing)
- [X] T156 [US17] Add the first-run walkthrough over the window, a step per area (platter and colors, toolbar, track header and sector row, tabs, strip) then basic disk facts, with Back, Next and Close, and a "?" button in a circle that reopens it, in a new `CEC/Ui/DiskInspector/InspectorWalkthrough.h/.cpp` per FR-153, US17/AC1, SC-033 (missing)
- [X] T157 [US17] Add the tilted perspective view: right-drag or the tilt handle tilts and turns the platter up to 60 degrees, double-clicking the handle or "Top down" returns it flat; project the shader's lookup, hit tests, overlays, selected ring, alignment marks and nibble values; drop nibble values where rings are too thin; zoom toward the point under the pointer; add tests at 0, 30 and 60 degrees that tooltips and clicks address the projected cell, in `PlatterView.cpp`, `PlatterGeometry.cpp`, `PlatterRenderer.cpp` and `platter.ps.hlsl` per FR-151, SC-031, US17/AC5 (missing)
- [X] T158 [US6] In Casso, draw the head in the tilted view at the near edge as a translucent head carriage on its rail with the bullseye on the disk and a soft shadow, the pointer passing through it, in `PlatterView.cpp` per FR-152 (missing)
- [X] T159 [US6] With T101, save the tilt and whether the walkthrough has been seen with the window's state in `CEC/Config/GlobalUserPrefs.h/.cpp` and Explorer's preferences per FR-080 (missing).
- [X] T160 [US17] With T101, save the window's zoom and restore it when the window opens in `CEC/Ui/DiskInspector/DiskInspectorWindow.cpp` per FR-154, FR-080 (missing)
- [X] T161 [US17] Once 033 reaches master, put the status band on 033's `DxuiStatusBar`: the hint in a stretch field and `DxuiZoomControl` over a fixed field of `DxuiZoomControl::kWidthDip` at its right, in `CEC/Ui/DiskInspector/DiskInspectorWindow.cpp` per FR-154 (missing)

## Phase 19: Convergence

- [X] T162 [US3] Add to the Flux timing tab's note for a .dsk, .do or .po the file's format and that Casso builds its tracks from the sector data, so they have no timing or copy protection, and for a .nib or .nb2 that a nibble image has no timing between bits, in `FluxTimingTab::FormatNoTiming` in `CEC/Ui/DiskInspector/FluxTimingTab.cpp`, with tests, per FR-003 (partial)
- [X] T163 [US4] Test the find hit tooltip lines of the sector buttons (with the count), Sector data's hit bytes and the file map's hit cells in `UnitTest/EmuTests/`, per FR-056, Constitution II (partial)
- [X] T164 [US4] Test the window's find flow: a search selects the first hit, Enter and F3 step, the Find results tab is present only with hits, and a new disk clears the hits, per FR-056, Constitution II (partial)
- [X] T165 [US4] Rebuild the find marks when tracks are analyzed or the file map arrives after a search, while hits exist, in `CEC/Ui/DiskInspector/DiskInspectorWindow.cpp`, per FR-056 (partial)

## Phase 20: Convergence

- [X] T166 Add `Components/IInspectorComponent.h` (Create, Layout, Update, Paint, OnMouse, OnKey, GetTip, Tick, GetPrefs and ApplyPrefs), `IInspectorComponentHost.h` (popups, owner HWND, relayout, status note, confirmation) and `InspectorSession.h/.cpp` with the analysis, view model and context, scheduler, drive, comparison session, find session and edits; move those members out of `DiskInspectorWindow` and have the window call a list of components in a fixed order, in `CEC/Ui/DiskInspector/` per FR-162, plan: Window components (missing)
- [X] T167 Move the host requests and replies, written-track refresh, head state and Follow head into `Components/HostLink.h/.cpp`, with tests through a fake host, per FR-162 (missing)
- [X] T168 Move the commands into `Components/InspectorMenus.h/.cpp` and add the menu bar under the title bar with FR-158's menus, shortcuts, disabled items and the toolbar icons beside their items; set the title to "Disk inspector - " with the lock while write-protected and the file name, per FR-158, FR-007, FR-058, FR-059, FR-001 (missing)
- [X] T169 Move the toolbar into `Components/InspectorToolbar.h/.cpp` as one row: the drive selector as a `DxuiSegmentedControl` (Ctrl+1, Ctrl+2, "Slot 6 drives only" tooltip), the mode selector, the timing range in Timing mode, and Follow head (a lit toggle), Go to and Find as icon buttons with tooltips; drop the Go to head, Compare with, Export and Decode settings buttons, per FR-007, FR-023, FR-061, FR-067 (contradicts)
- [X] T170 Move the status band into `Components/StatusBand.h/.cpp` with the summary chips at its left end, the hint, the "?" button and the window zoom, per FR-154, FR-007 (partial)
- [X] T171 Move the platter's controls into `Components/PlatterCorners.h/.cpp` as floating translucent groups: Legend at the top left; the tilt button at the top right with flat and tilted icons, a click switching flat and the last tilt (30 degrees until set), its slider opening on hover or focus, and FR-151's tooltip; the overlay chips Files, Reads, Writes, Track alignment and Differences at the bottom left; the zoom group (−, readout, +) at the bottom right; Tab order and hidden with no disk; remove the tilt handle, "Top down" and the row under the platter, per FR-163, FR-151, FR-031, FR-025, FR-030 (contradicts)
- [X] T172 Move the track column into `Components/TrackColumn.h/.cpp` with the view selector as a left-justified `DxuiSegmentedControl` in FR-160's order: Issues only while the disk has issues and then first, Flux only for a disk with flux tracks, Differences while comparing and Find results while there are hits, Sectors selected for a new disk; make the sector buttons narrow enough for 16 on one row with each state's symbol, per FR-160, FR-048, FR-046, FR-039 (contradicts)
- [X] T173 Move each tab class into `Views/` as the view FR-160 lists under its new name (Issues, Files, Sectors, Tracks, Image, Flux, Differences, Find results); put "Copy sector" as an icon at the end of the Sectors header's first line with "Edit sector" in the Edit menu only (F2); move FR-003's timing notes to the Image view for a disk with no flux tracks, per FR-007, FR-057, FR-003, FR-048 (partial)
- [X] T174 Merge Fields into Nibbles in `Views/NibblesView`: sections per address field, data field, sync run and other stretch; field headers with the state symbol, kind, sector and FR-042's facts, the rest in the tooltip; sync runs folded to one line; open and closed per kind, a header click selecting its sector, Copy of a header; remove the Fields table, per FR-041, FR-042, FR-057 (contradicts)
- [X] T175 Move the comparison bar, side B and differences into `Components/ComparisonPart.h/.cpp`, per FR-162 (missing)
- [X] T176 Move the find bar, results and marks into `Components/FindPart.h/.cpp`, per FR-162 (missing)
- [X] T177 Move the edit bar, apply, undo, redo and save copy into `Components/EditingPart.h/.cpp`, per FR-162 (missing)
- [X] T178 Move the strip's controls into `Components/StripControls.h/.cpp`; add the strip label ("Track 17.25 · one turn from the index") and label each stretch wide enough for text with its kind, sector and size at every zoom in `TrackStripView.cpp`, per FR-033, FR-035 (partial)
- [X] T179 Split `PlatterView.cpp` under about 2,000 lines: its pure geometry and mark placement into core classes beside `PlatterGeometry`, its overlays into a painter class, with tests, per FR-162, SC-036 (missing)
- [X] T180 Update the walkthrough's steps for the menu bar, toolbar, corner controls and views, and add Help > "Walkthrough", in `InspectorWalkthrough.cpp`, per FR-153 (partial)
- [X] T181 Add a rule to `scripts/CheckStyle.ps1` that fails a `.cpp` over about 2,000 lines, with a list of approved exceptions, per plan: Window components, SC-036 (missing)
- [X] T182 In Casso, record for each quarter track where the guest read a data field through the latch, from its prologue through its epilogue, and where it wrote, as cell positions, reset when FR-068 resets its counts, and publish them to the inspector, in `Disk2Controller`, `Disk2AddressMarkWatcher` and `InspectorStatusPublisher`, per FR-161, FR-068 (partial)
- [X] T183 Map the recorded reads and writes to sectors, falling back to the quarter track, and draw "Reads" and "Writes" per sector arc with counts in tooltips, "Read N times" and "Written N times" on the sector buttons and the Sectors header, and the counts in the Tracks view, per FR-161, FR-031, FR-047 (partial)
- [X] T184 Add tests hosting each new component with a fake `IInspectorComponentHost`: toolbar choices, corner groups, view selector presence and order, menu items enabled and disabled, per Constitution II, FR-158, FR-160, FR-163 (missing)
- [X] T185 Add tests of FR-161's mapping, and a scenario test that CATALOG, RUN and SAVE on a DOS 3.3 disk mark exactly the sectors a trace of DOS's reads and writes covers, per FR-161, SC-035 (missing)
- [X] T186 Check on screen at the opening size and maximized on a 1600×1067 DIP work area that the toolbar, the view selector and 16 sector buttons each take one row, nothing is clipped, and all 16 rows of a sector's bytes are visible; walk every command by keyboard through the menus and the corner groups, per SC-034, SC-030, SC-011, FR-059 (missing)

## Phase 21: Strip brackets, history and access heat maps

- [X] T187 Bracket each sector in the strip's label row with its state's symbol and "Sector $N", label stretches "Address" and "Data", label the strip "Track 17.25", and select Sectors whenever the window first shows a disk without saving the selected view, in `TrackStripView.cpp`, `StripControls.cpp` and `DiskInspectorWindow.cpp`, per FR-033, FR-035, FR-080, FR-160
- [X] T188 Select a sector and fly the platter to it on a click on its bracket, and fly to a range dragged out on the strip, in `TrackStripView.cpp`, per FR-165
- [X] T189 Add `SelectionHistory` with tests, Back and Forward in the Go menu with Alt+Left and Alt+Right, and the mouse's back and forward buttons through `WM_XBUTTONUP` in Dxui, per FR-164
- [X] T190 Record scans of address fields in `DiskAccessLog`, add the "Scans" overlay, "Scanned N times" on the sector buttons and the Sectors header, and shade "Reads", "Writes" and "Scans" by count on a log scale, with tests, per FR-031, FR-161
- [X] T191 Draw the head marker in the disk's plane through the projection's map at the head, as a translucent tapered capsule with a clear window and a translucent ring and crosshair, running off the view; add `IDxuiPainter::FillTaperedCapsuleOnPlane`; remove the platter zoom group's readout, per FR-064, FR-152, FR-025
- [X] T192 Start the drive's counts and access marks over on every bay change, so a reload into the same image object resets them, with a test, per FR-068, FR-161
- [X] T193 Add `BayChange::Restored` and `DiskImageStore::NoteStateRestored`: a new media id, the counts started over through the bay change, no door, sound or insert event, and the same bytes as inserted, so the inspector handles a restore as a reload and "As inserted" is the disk as first inserted, with a test, per FR-069, FR-117, T094
- [X] T194 Moved to 035 on 2026-11-09, because 040 merges into master first: when 035 merges master, add a call to `DiskImageStore::NoteStateRestored` for each mounted bay after `MachineHost::LoadState` and after a history rewind restores a state, with a test, per FR-069, T114. 040's part is done: `NoteStateRestored` is in `DD/DiskImageStore.cpp` and is tested in `UnitTest/EmuTests/SharedImageTests.cpp`
- [X] T195 Turn the platter a half turn over `InspectorViewModel::kTiltTurnMs` when it tilts or lies flat at fit, so the head sweeps to the near edge or back with the drive turning or idle, with a test, per FR-152
- [X] T196 Draw the overlay chips as separate outlined toggle pills with a check mark while on; round the Legend, minus and plus buttons' hover; size the legend popup to its entries and retitle it "Platter structure"; draw the tilt slider while the cursor is within a margin of it; soften the heat maps; shorten the segmented controls to 26 DIP; add each sector's read, write and scan counts to the platter's tooltip, per FR-030, FR-031, FR-151, FR-161, FR-163
- [X] T197 In "Go to", add a line under the entry with the range of the kind chosen, open on the kind last used and save it, select a file found by its path in the Files view, and fix the kind's radio button losing its selection, per FR-055
- [X] T198 Elide table cells that do not fit, paths from the front, with the full text in a tooltip; label "Copy sector"; hide the track's class pill when it is the disk's format; zoom the File map grid with the plain wheel; space the window zoom slider's ticks every 50%, per FR-032, FR-071, FR-154, FR-157
- [X] T199 Reword the inspector's tooltips; enter a sector, nibble offset or cell beside a Track field in "Go to"; draw a sector tooltip's checksum error line in the failed sector's color through `DxuiTooltip::SetLineColors`, with tests, per FR-039, FR-055, FR-089
- [X] T200 Add `ZoomStops` with tests, and step the strip, the platter and the File map grid through zoom stops at each level of new detail, the last stop the most each zooms, per FR-025, FR-034, FR-157
- [X] T201 Draw each cell's 1 or 0 past its tick on the platter and each bit's 1 or 0 under its bar in the File map grid once a digit fits, per FR-026, FR-157
- [X] T202 In the File map grid, pan down and up with Ctrl and the wheel and across with the wheel turned sideways, and zoom a stop in with a double-click and out with Shift and a double-click, per FR-157
- [X] T203 Show what is selected in the status band, ahead of the chips that would crowd it, with tests, per FR-154
- [X] T204 Return the window to its default size on the monitor it is on, at that monitor's DPI, in `DxuiHwndSource::RestoreInitialPlacement`, per FR-007
- [X] T205 Shade every visible part of an arc across the index in `PlatterOverlays::GetVisibleParts`, so the access overlays dim the whole view, per FR-031
- [X] T206 Coast the platter to a stop when the motor stops, in `InspectorViewModel::StepCoast`, with a test, per FR-064
- [X] T207 Hyphenate the sector-format chips and classes, as "16-sector", per FR-018
- [X] T208 Put the head at 6 o'clock flat and tilted, and drop the half turn on a tilt, per FR-064, FR-152
- [X] T209 Enlarge the window for a new zoom once a drag of the zoom slider ends, so the slider stays under the pointer, per FR-154
- [X] T210 Write a minidump to `%LOCALAPPDATA%\Casso\CrashDumps` on any unhandled exception in `GuiMain.cpp`, for debugging a crash reported while zooming
- [X] T211 Put the head at 6 o'clock at fit before the drive turns and through the coast, in `InspectorViewModel::StepCoast` and `FollowDrive`, with tests, per FR-064
- [X] T212 Limit the window zoom to 80-125%, and return it to 100% on "Default size", per FR-007, FR-154
- [X] T213 Inset the tilt slider's ends so the puck stays inside the tilt group at the margin of the tilt button, in `PlatterCorners::Place`, per FR-151
- [X] T214 Narrow the platter column before a sector's bytes shrink, so their font follows the zoom, in `DiskInspectorWindow::LayoutContent`, per FR-154
- [X] T215 Draw the platter's overlay toggles as check boxes with labels and no pill, in `OverlayChip`, per FR-031
- [X] T216 Zoom the window with the wheel over the zoom control, per FR-154
- [X] T217 Draw every nibble's value at the strip's hex zoom stop, per FR-025
- [X] T218 Keep the window's size and position through a zoom, and return to 100% on a double-click of the percentage, per FR-154
- [X] T219 Claim Alt released alone in `DiskInspectorWindow::OnKeyUp`, so the window stays out of the system's menu mode and gets wheel input, per FR-158
- [X] T220 Center a zoomed-in platter on the selection when the tilt changes, in `InspectorViewModel::SetTilt`, per FR-151
- [X] T221 Measure the platter's lines and levels on the screen and draw the lines by coverage, to remove the moire at a tilt, in `platter.ps.hlsl`, per FR-151
- [X] T222 Show a sector-data byte selection on the platter and the strip, in `InspectorViewModel::GetSelectionTurn`
- [X] T223 End a right drag on the platter on the button's release, in `DiskInspectorWindow::OnRButtonUp`, per FR-151
- [X] T224 Center the selection only when a tilt ends, per FR-151
- [X] T225 Stop the zoom where a trial layout leaves a sector's bytes less than their full size, in `DiskInspectorWindow::FitsZoom`, per FR-154
- [X] T226 Dim rings that repeat a neighboring ring's recording, per FR-023
- [X] T227 Return the File map grid to fit on a double-click, per FR-157
- [X] T228 Turn the platter with the pointer on either side of its center in a right drag, per FR-151
- [X] T229 Draw a tooltip with swatches line by line without wrapping, and size it with the host DPI, per FR-148
- [X] T230 Add Fast or Slow to the timing line of a tooltip, per FR-148
- [X] T231 Treat a whole track as the center of its recording, and average the rings under each pixel of the platter, per FR-023
- [X] T232 Select nibbles with a drag on the Flux plot, and pan with Shift and a drag, per FR-045
- [X] T233 Select the field under a double-click on the track strip, per FR-033
- [X] T234 Show a message when the window size limits the zoom, per FR-154
- [X] T235 Compute every nibble of a selected byte for 6-and-2 and 5-and-3, and mark them on the platter and strip, per FR-043
- [X] T714 Make a right drag follow the pointer on every side through `PlatterGeometry::GetDragStep`
- [X] T715 Widen the zoom range to 50% through 200% in `DxuiZoomControl`
- [X] T716 Reserve a band under the disk for the overlay and zoom groups
- [X] T717 Replace the head arm with a short carriage in `PlatterView::PaintHead`
- [X] T718 Draw each recording at full strength on its center ring with a falloff toward the half tracks in `platter.ps.hlsl`
- [X] T719 Center Files and heat map shading on recordings through `PlatterOverlays::ShadeTrackField`
- [X] T720 Add late and early labels, a selection box and a nearest-line cursor to `FluxView`
- [X] T721 Show RPM first in `InspectorText::FormatMeasureLine`
- [X] T722 Fix the head marker at 6 o'clock and limit a right drag to tilt
- [X] T723 Replace the head carriage with a rectangular head block
- [X] T724 End each recording's field a third of a track from its center
- [X] T725 Hide the Files chip on a disk without a file map
- [X] T726 Thin the Reads bands for visited rings without sectors and lessen the overlay dim
- [X] T727 Draw nibble values on a patch over the timing line in `TrackStripView`
- [X] T728 Draw cell rules in `FluxView` and track the nearest transition across lines
- [X] T729 Step `DxuiZoomControl` by 10%
- [X] T730 Project the head block through the disk's perspective and add an Index label
- [X] T731 Add the head's colors to the legend
- [X] T732 Count nibbles taken from the latch per quarter track for Reads, the Tracks table and tooltips
- [X] T733 Show file role and alignment in the platter tip regardless of overlays
- [X] T734 Group and collapse the Image tab through `InspectorTableView::SetGrouped`, and select tracks from TMAP and record rows
- [X] T735 Center Flux dots in their cells, raise the rule threshold and grow dots with zoom
- [X] T736 Tighten the Files tab layout on a disk with no volume
- [X] T737 Place a flux track's platter cells by time through `PlatterCells::MapToTime`
- [X] T738 Draw random bits over any nibble on the platter, matching the strip and tooltip
- [X] T739 Add the head arm and move the Index label inside the rim
- [X] T740 Order platter tips with access counts last, as Read: N nibbles
- [X] T741 Rank Other below other kinds in the platter's coarse levels
- [X] T742 Remove the platter grooves and widen the ring filter
- [X] T743 Draw the head as one tapered outline through the projection
- [X] T744 Place the Index label off the disk with a connecting line
- [X] T745 Scale whole-ring heat by count on a log scale
- [X] T746 Draw chevrons on grouped list headings
- [X] T747 Patch strip percentages and fix the Flux cell rules at the view's edge


## Phase 22: File-system verdict and repair (Story 18)

Goal: a verdict for each DOS 3.3, ProDOS and Apple Pascal volume, the checks
for it, and Repair, which writes a repaired copy of the volume's
bookkeeping beside the image (FR-166 to FR-178, SC-045). Owner decision of
2026-11-14: the inspector ships with repair. Full Send uses the verdict (033,
FR-290, T743 to T746 there).

Independent test: planted damage on made-up images, each repaired copy
compared byte for byte with the image before the damage.

- [X] T748 [US18] Test images with planted bookkeeping damage, made in code: a DOS 3.3 disk with a bitmap that disagrees both ways, a catalog that loops, a zeroed VTOC header, a next-track hint off the disk, a file whose catalog count differs, a cross-link and a chain off the disk; a ProDOS disk with a bitmap and a file count that disagree; an Apple Pascal disk with a file count that disagrees; and an image of each before the damage, in `UnitTest/Inspector/RepairFixtures.h/.cpp` Done 2026-11-14: `RepairFixtures` makes each damaged image and the image before it, and `DiskRepairTests` covers them.
- [X] T749 [US18] The verdict (FR-166): `FileSystemVerdict` (OK, Suspect, Bad, None) in the disk analysis from the file-system findings, each finding marked as damage or a note; drawn with the File map and in the summary, and returned by `CassoCli disk test` Done 2026-11-14: `FileSystemVerdict` is in each `FileMap` and in `DiskAnalysis`, and `Finding::weight` marks each finding as damage, worth a look, or a note. The verdict is beside the File map, in a chip after the format in the status band, and in a line `disk test` adds.
- [X] T750 [US18] DOS 3.3 VTOC header checks (FR-167): bytes a sector, pairs a list, the next-track hint, the release and volume numbers and the bytes after each bitmap word Done 2026-11-14: `Dos33MapReader::CheckHeader`. A VTOC with a sector size other than 256 bytes is read when it has 35 tracks of 16 sectors.
- [X] T751 [US18] Catalog entry checks (FR-168): filenames with mixed high bits, types DOS 3.3 doesn't have and counts larger than the disk, and the non-standard catalog when at least two entries and over 15% fail Done 2026-11-14: `Dos33MapReader::CheckEntries`. The files of a non-standard catalog aren't added to the map.
- [X] T752 [US18] Sector counts with one either way, zero not compared and modulo 256 over 255 sectors (FR-169); a BASIC or binary file's stored length and a list's file-relative sector number as notes (FR-170); a file of one repeated byte and an almost blank image as damage Done 2026-11-14: `Dos33MapReader::CheckCount` and `CheckLength`, and `FileMapWriter::CheckRepeatedBytes` and `CheckAlmostBlank`. An image is almost blank when 95% of its sectors and 90% of its files' sectors are one repeated byte. A file chain that stops at a bad or missing sector is Suspect rather than Bad, so a copy-protected disk isn't Bad.
- [X] T753 [US18] `DiskRepair` in `CassoEmuCore/Devices/Disk/Inspector/Repair/`: from a disk analysis, the list of changes to make and whether the volume can be repaired, with the reason when it can't (FR-171, FR-176); pure, with no I/O Done 2026-11-14: `DiskRepair::Plan`. Repair is offered only for a Bad or Suspect verdict, and not for a copy-protected disk (`FileSystemCheck::IsCopyProtected`).
- [X] T754 [US18] DOS 3.3 repairs: the catalog relinked from sector $F down (FR-173), the VTOC header set to DOS's values and the next-track hint to track 17 moving up (FR-174), the catalog counts (FR-175), then the bitmap from the files, with "Don't free sectors that no file uses" (FR-172) Done 2026-11-14: a VTOC whose header isn't DOS's is read through DOS's header when track 17 has at least four sectors linked in INIT's order and track 0 sector 0 starts with $01 (`Dos33MapReader::IsHeaderLost`).
- [X] T755 [US18] ProDOS repairs: the volume bitmap from the directory tree and each directory's file count; Apple Pascal: the directory's file count (FR-172, FR-175) Done 2026-11-14: `ProDosMapReader::CheckFileCount` reports a directory whose file count differs as damage. A file's blocks-used count that differs is damage too, and is repaired (FR-175).
- [X] T756 [US18] The copy (FR-171): " (repaired)" before the extension and a number when that name exists, in the image's format through `VolumeImage::Save`; the image isn't written Done 2026-11-14: `RepairCopy`. A copy path that exists isn't replaced.
- [X] T757 [US18] Repair in the inspector window: a command beside the verdict, a confirmation with a line for each change and "Don't free sectors that no file uses", and the copy selected in Casso Explorer once written (FR-177); window-part tests at 100% and 150% Done 2026-11-14: "Repair..." beside the verdict opens `RepairDialog`, whose plan is made from the file as saved. Casso Explorer selects the copy through `ICassoExplorerHost::SelectInFolder`, and the Disk menu has Repair disk image. Not checked on screen: another session's Casso Explorer was running, and a second Casso Explorer forwards its launch to the running one.
- [X] T758 [US18] `CassoCli disk repair <image> [<copy>] [--no-free-unowned] [--list]` with its help page and option rows (FR-178) Done 2026-11-14: `DiskRepairCommand`. `disk test` adds a line with the verdict and its finding, and exits with 1 for Bad.
- [X] T760 [US18] The verdict in Casso Explorer's preview pane (FR-179): a warning banner for Bad with the first finding of damage and Repair disk image, a line for Suspect, nothing more for OK; window-part tests at 100% and 150% Done 2026-11-14: `ThumbnailVerdict` above the thumbnail, with Repair disk image in the banner when the image can be repaired. Not checked on screen, for the reason in T757.
- [X] T759 [US18] Scenario test (SC-045): every planted kind repaired to the image before the damage, and 30 disks from the test collection, standard and copy-protected, with no protected disk Bad and no undamaged standard disk other than OK Done 2026-11-14: `FileSystemVerdictTests` in the scenario suite, over 31 disks from the test disk folder, the Casso Disks folder in Documents, the stock disks and the repo's disks. The run found KERMIT.INIT, a ProDOS file with an end of file of 0, reported as one repeated byte, and the check now reads a ProDOS or Pascal file only to its end of file.
- [X] T761 [US18] CP/M checks: a missing extent, a last record with no block and a file block in the directory as damage, and blocks past the record count as a note. Done 2026-11-14: `CpmMapReader::CheckEntries`.
- [X] T762 [US18] Reword the file-system findings in plain speech, with "Expected X, but found Y" only for a value that differs from a known one, and make a file chain that stops at a bad or missing sector damage. Done 2026-11-14: `FileMapWriter::DescribeChain` formats where a broken chain stops.
- [X] T763 [US18] The checks of FR-180: a file using a volume's bookkeeping; the VTOC or a catalog sector marked free on DOS 3.3; directory and parent pointers, an end of file past a seedling or sapling, bitmap bits past the end and invalid file names on ProDOS; the last block's byte count and invalid file names on Apple Pascal. Repair sets the pointers, the past-the-end bits and the VTOC and catalog bits (FR-172, FR-175). Done 2026-11-14: run over 62 local disks, none of which has a new finding.
- [X] T764 [US18] Repair changes chosen one by one (FR-177): each change with a key and the findings it sets right; a plan made from the chosen changes only; the confirmation with a check box per change and the reason while the checked changes can't be made Done 2026-11-15: In `DiskRepair::PlanChosen`, each change that isn't chosen is skipped and the volume is planned again, until every change left is chosen. `RepairDialog::Run` is shared by the inspector and Casso Explorer. The "Keep sectors not in any file marked as used" check box is replaced by the check box of the change that frees them.
- [X] T765 [US18] Repair on the Issues tab (FR-181): a Repair button on each finding a change sets right and Repair disk image above the list; the Files tab's Repair button removed Done 2026-11-15: `IssuesView` draws the buttons in an untitled column at the end of each row. Checked by window-part tests; not on screen, because posted clicks don't open an inspector from Casso Explorer.
- [X] T766 [US18] The File map verdict and the status band's file-system chip open the verdict's finding on the Issues tab (FR-181) Done 2026-11-15: `IInspectorComponentHost::ShowFinding`. A filtered-out category is turned back on.
- [X] T767 [US18] After Repair writes, an inspector window opened from Casso Explorer has the copy open with the same selection (FR-177) Done 2026-11-15: `ExplorerInspectorHost::Retarget` reads the copy with the window's media id.
- [X] T768 [US18] The preview's verdict as an infobar (FR-179): `DxuiInfoBanner` gains an Error severity, an action width, and actions under the text in a narrow pane Done 2026-11-15: checked on screen at three window widths.
- [X] T769 [US18] The preview's thumbnail and catalog scroll as one (FR-179) Done 2026-11-15: the thumbnail is in a `DxuiScrollPanel` with its scrollbar hidden, and `ExplorerPreviewManager::HandleWheel` scrolls it away before the catalog. Checked on screen with posted wheel notches.
- [X] T770 [US18] One scrollbar for the preview's thumbnail and catalog (FR-179) Done 2026-11-15: `ThumbnailScrollbar` runs down the pane's right edge from the thumbnail's top, and `DxuiListView` and `DxuiTextView` can hide their vertical bars while it scrolls them. Checked on screen.
- [X] T771 [US18] Suspect as an info infobar with "Possible inconsistencies found." and Inspect disk image, without Repair in the preview; the confirmation for a Suspect volume has a caution that its findings can be normal (FR-177, FR-179) Done 2026-11-15: checked on screen.
- [X] T772 [US18] The Suspect verdict worded as possible inconsistencies on the File map tab and in `CassoCli disk test` and `disk repair`, and as "Inconsistencies" on the status band's chip Done 2026-11-15: `FileSystemCheck::FormatVerdict`; the chip's shorter word is in `InspectorText::BuildChips`.
- [X] T773 [US18] The preview's File system detail of an image that doesn't mount has the file system the analysis found, as "DOS 3.3, damaged" for a disk whose VTOC header is lost Done 2026-11-15: `ExplorerPreviewManager::FillText` takes it from `PreviewDiskThumbnail::GetFileSystemText`. Checked on screen.
- [X] T774 [US18] Severity for each finding, an icon column first in the Issues tab, the finding's text wrapped, the columns in order of importance, and the Repair button last (FR-182) Done 2026-11-15: `FindingFormatter::GetSeverity`; `DxuiSeverityBadge` draws the icons, and `DxuiInfoBanner` uses it for its error badge. `DxuiListView::GetCellTextRectPx` accounts for wrapped rows.
- [X] T775 [US18] The count of findings on the Issues tab's label in the most severe one's color, and a new disk with findings opening on the Issues tab (FR-182) Done 2026-11-15: `DxuiSegmentedControl::SetBadge`; `TrackColumn` sets it and switches to Issues once the analysis finds any, unless a tab is chosen first.
- [X] T776 [US18] A selection made from an error finding outlined on the platter in marching red and white dashes (FR-182) Done 2026-11-15: `InspectorViewContext::IsErrorSelected`.
- [X] T777 [US18] The status band's linked chip lit on hover with the link cursor, the File map verdict red for Bad and underlined on hover, and both tooltips at the pointer Done 2026-11-15: `DxuiButton::SetLinkColor` and `SetUnderlineOnHover`.
- [X] T778 [US18] The confirmation's rows as the problem and the repair under it, the new intro, and a dialog after the copy is written that lists the fixes and opens the copy on OK (FR-182) Done 2026-11-15: `RepairChange::problem` is the finding's text when one finding is set right, and a summary for several.
- [X] T779 [US18] The preview: a ring around the platter on hover and Inspect disk image under it, the infobar's action under its text, the thumbnail laid out no narrower than the pane's least width and clipped, and the pane's scrollbar taking the pointer from the window's resize edge (FR-179) Done 2026-11-15: `DxuiInfoBanner::SetActionsBelow`, and `ThumbnailScrollbar::IsOverScrollbar`. Checked on screen; the inspector's parts are checked by tests.
- [X] T780 [US18] The preview without repair: Inspect... at the platter area's bottom right in place of the link, and "Inspect for more details." in the infobar in place of its button (FR-183) Done 2026-11-15: the thumbnail worker no longer plans a repair for each image. Checked on screen.
- [X] T781 [US18] One Repair disk image... button in the accent under the Issues list, the row buttons removed, and severity icons centered in their rows (FR-183) Done 2026-11-15: the reason replaces the button for a damaged volume that can't be repaired.
- [X] T782 [US18] An error's icon and the Issues count in the bad sector color, and the linked chip tinted with its color on hover (FR-183) Done 2026-11-15: `DxuiSeverityBadge` and `DxuiSegmentedControl::SetBadge` take an error color.
- [X] T783 [US18] Smooth animation in an inspector opened from Casso Explorer, and slower marching dashes Done 2026-11-15: the 16 ms frame timer fired every second 15.6 ms clock tick, about 32 frames a second; the clock runs at 1 ms while the timer runs.
- [X] T784 [US18] A file name with a space in quotes in the Repair dialogs, and the report after a repair with check marks and only OK (FR-183) Done 2026-11-15: `RepairDialog::FormatName`.
- [X] T785 [US18] The report after a repair titled Repair complete, as wide as its widest line up to 560 DIP, with a fix's wrapped lines after its check mark, and links with the hand cursor and no underline (FR-183) Done 2026-11-15: `RepairReportDialog` fits its width on each layout, since the window's frame isn't applied yet when `OnDialogShowing` runs. Checked on screen.
- [X] T786 [US18] The error icon's exclamation and the Issues count in one ink, black or white, whichever contrasts more with the red (FR-183) Done 2026-11-15: white on the dark theme's #FF7070 was 2.7 to 1, under WCAG's 4.5 to 1 for text; black is 7.8 to 1, and white on the light theme's #C02020 is 6.1 to 1. `DxuiColor::GetContrastingInk`. Checked on screen.
- [X] T787 [US18] No error selection after a repaired copy opens in the image's place Done 2026-11-15: `HostLink::StartDisk` clears it with the analysis.
- [X] T788 [US18] The severity icon centered in its column, the inspector's list columns resizable with the resize cursor over a header's divider, and Casso Explorer's right edge resizable beside the preview pane's bar Done 2026-11-15: `InspectorTableView` passes `GetCursorForPoint` to its list. The outer half of a straight resize band resizes over a scrollbar at the window's edge.
- [X] T789 [US18] Casso Explorer's panes stop short of the right edge's resize band, so the whole band resizes beside the preview pane's scrollbar Done 2026-11-15: `DxuiHwndSource::GetResizeBorderPx`. The last pixel of an edge resizes at 125%.
- [X] T790 [US18] The arrow cursor over the preview pane's scrollbar beside a disk image's thumbnail, not the catalog's I-beam Done 2026-11-15: `ExplorerPreviewManager::GetCursorForPoint` checks the pane's bar before the views drawn under it.
- [X] T791 [US18] A maximized window's caption on the screen, not partly above it Done 2026-11-15: `DxuiHwndSource::HandleNcCalcSize` insets the top by the frame Windows insets the sides by.
- [X] T792 [US18] One set of caption buttons on a window drawn over Mica, restored and maximized Done 2026-11-15: such a window is created without `WS_SYSMENU`, so Windows doesn't draw buttons under the see-through caption. It's created with the style and its menu is taken before the style is dropped, since `GetSystemMenu` returns null for a window created without it. `DxuiHwndSource` opens that menu for Alt+Space and a right-click on the caption.
- [X] T793 [US18] The preview's catalog in place while the next damaged image is read, not moved down when its infobar arrives Done 2026-11-15: `PreviewDiskThumbnail` reserves the last image's infobar space, empty, until the next image's read finishes.

---

## Phase 23: RW18 decoder (Story 15)

- [X] T794 [US15] `Rw18Format`: the marks, the page of each sector part, and the decode of a data field's nibbles into three pages with the checksum (FR-142) Done 2026-12-21.
- [X] T795 [US15] `Rw18TrackDecoder` after the standard decoder, and RW18 fields in `TrackAnalyzer`: `TrackClass::Rw18`, sectors counted apart, edits blocked (FR-141, FR-144) Done 2026-12-21.
- [X] T796 [US15] RW18 findings: a failed checksum with its pages, nibbles outside the table with the bytes they affect, missing and repeated sectors, and an ID nibble that differs from the disk's (FR-144) Done 2026-12-21.
- [X] T797 [US15] The disk summary, `CassoCli disk inspect`, the chips, the Tracks table, the sector header and the Sectors view's three pages for RW18 (FR-018, FR-143) Done 2026-12-21.
- [X] T798 [US15] "Decode RW18 tracks" in Decode settings (FR-141) Done 2026-12-21.
- [X] T799 [US15] Unit tests with a test-only encoder written from the format's description: every byte value, each planted fault found once, rotated starts and other sync lengths (SC-028) Done 2026-12-21.
- [X] T800 [US15] Scenario test over local copies of both sides of *Prince of Persia* (SC-028) Done 2026-12-21: `Rw18RealDiskTests` reads them from `CASSO_RW18_DISKS` or the References folder under Downloads and fails when they are absent.
