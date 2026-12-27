# Research: Machine History in the Emulator

**Feature**: [spec.md](spec.md) | **Plan**: [plan.md](plan.md)

Every entry was checked against the code on `045-emulator-history` at `476d7707e` (035 at `29a8bce48`), and against `origin/041-disk-integrity` at `986aea9b6`.

## R-001: What history costs on ordinary software at 1x

**Status**: measured 2026-10-25 (FR-030, SC-001a).

**Method**: `ScenarioTests/HistoryCostTests.cpp`. Two //e Enhanced machines boot the DOS 3.3 master the same way and run the same program, one with history on at the defaults and one with it off, in alternating ten-second rounds, six rounds each, after a ten-second warm-up. The difference in host time per emulated second is the cost; divided by a second, it is a share of one core at 1x. Release x64, run with `start /wait /b /high /affinity 10`, so the packing work on the thread pool runs on the same core and is counted. Across three runs the costs differ by a few hundredths of a percent.

| Workload | History off | History on | Cost at 1x |
|---|---|---|---|
| DOS 3.3 prompt waiting for a key | 0.85% of a core (117x real time) | 0.89% (112x) | 0.03% to 0.05% |
| Applesoft lo-res game loop (a ball and a keyboard poll) | 0.71% (141x) | 0.75% (133x) | 0.04% |
| Applesoft hi-res plotting | 0.66% (151x) | 0.71% (141x) | 0.05% |
| Applesoft loop running `VERIFY HELLO` (the disk turns on every pass) | 1.43% (70x) | 1.61% (62x) | 0.18% to 0.19% |

035's test (`UnitTest/EmuTests/ReverseReplayTests.cpp`, `RecordingCostIsLogged`, the reverse rig's guest loop with a disk mounted), five pinned runs on this build: 70.9x real time with history off, 67.6x with it on, 4.9% slower.

**Update 2026-11-05** (T078, first pass), after merging 035 at `60c29b3f4`, three pinned Release runs: the DOS prompt 0.044% to 0.049% of a core at 1x (111x to 112x real time without history), the lo-res loop 0.034% to 0.041% (134x), hi-res plotting 0.044% to 0.049% (138x to 145x), and the `VERIFY HELLO` loop 0.004% to 0.018% (63x to 65x). The cost of history is at or below the 2026-10-25 figures; the `VERIFY` loop's fell from 0.18% to under 0.02%. Speed without history is 4% to 9% lower than on 2026-10-25. That slowdown is outside history's cost, and its cause is not yet found. T078 measures again on the final build.

**Decision**: SC-001a is met by a wide margin: the whole cost of history on these workloads is under 0.2% of one core at 1x, against a ceiling of 1%.

**The 035 figures are out of date.** R-040's 46.6x was measured on 2026-10-03 with the per-frame checkpoint ring, which "As built 2026-10-03: snapshots only" removed the same day. With keyframes alone the rate is 67.6x.

**Rationale**: the per-instruction hook is one compare of the cycle count against the next due cycle (`HistoryRecorder`), and a keyframe every ten frames costs about 350 us of checksum, XOR and packing, most of it on the thread pool.

**Alternatives considered**: a 1x run of the application, comparing the process's CPU time with history on and off. Rejected: at 1x the CPU thread sleeps between frames, so a cheaper path only sleeps longer, and the rendering and audio threads add noise larger than the difference (`reference-measure-per-instruction-perf`). The comparison also requires changing the user preferences file between runs, which other instances on this machine read.

## R-002: History grows fast while a disk turns

**Status**: measured 2026-10-25; cause found and fixed 2026-10-26 (T003, T004).

During the `VERIFY` loop, history grew by 36.6 MB in 60 emulated seconds, about 600 KB per emulated second: at the 64 MB default, under two minutes of history. The other workloads grew by 0.6 MB to 1.5 MB in the same time. 035 measured 24 KB to 70 KB per second on its write and hi-res workloads (R-040, "Measured 2026-10-03" and "Measured again 2026-10-13"), so a turning disk costs about ten times the busiest of those.

**Why it matters now**: under FR-008b, recording continues at Maximum speed. The owner's reasoning, that a long run at Maximum is most often a small loop that adds little history, is right per emulated second, and so is the cost of a disk load: a boot or a game load run at Maximum takes the same emulated seconds as at 1x and adds the same history. At 600 KB per emulated second, a long load can push out older history quickly.

**Likely cause, to confirm**: each keyframe packs to about 100 KB, the size of a whole snapshot, so either the group restarts on every keyframe or the differences are large. `KeyframeStore` starts a new group when a snapshot's size differs from its group's whole snapshot; a Disk II or nibble engine state whose serialized size depends on the motor or the read position would cause it.

**Cause**: the Disk II address-mark watcher (`Disk2AddressMarkWatcher`, section `D2AM` in the Disk II's `DSK2`) saved only the nibbles of each data field read or written so far, so its saved size followed the head's progress through a field, from 82 to 421 bytes. A keyframe whose size differs from its group's whole snapshot starts a new group, so while a disk turned, 101 of 121 keyframes in 20 emulated seconds were whole snapshots of about 118 KB each.

**Fix**: section version 4 saves each field's whole buffer, the nibbles so far then zeros, so the size is constant; versions 3 and older load as before the change. In the same 20 seconds, 121 keyframes are taken, 1 of them whole, in 657 KB. Over 60 seconds, history grows by 1.1 MB to 1.3 MB during the `VERIFY` loop, against 36.6 MB before: about 20 KB per emulated second. `SavedState_isOneSizeWhateverTheFieldsProgress` covers it, and fails without the fix (88 bytes saved idle against 282 with fields in progress).

**Decision**: the fix is a 035 device's state, so it is a candidate for 035 too; it is in 045 now, since history depends on it.

## R-003: Where history lives

**Decision**: a new shell component, `ShellHistory` (`CassoEmuCore/Shell/Components/ShellHistory.h/.cpp`), constructed by `EmulatorShell` beside the other components. These `ShellDebugger` members move into it: `ReverseHost` and the history settings, `DivergenceGate`, `HeldInputWatch` and the input deferred behind live, `DeferredHistoryEdits`, the replay caption, the seek state (`m_seekCyclePosted` and the rest), `ReplayControl`, and the history renderer and thumbnails. The functions that work on them move out of `ShellDebuggerReverse.cpp` with them. `ShellDebugger` is given a `ShellHistory &`. The heat map, call stack and event log replays, the debugger window and session, and reverse continue's stop test remain in `ShellDebugger`.

**Rationale**: FR-001 and FR-027. The members work with the debugger window closed already (recording runs whenever the setting is on), but the emulator window can access them only through the debugger, and the settings are in the debugger's options. A component is the shell's existing unit for this (`ShellDisks`, `ShellTapeDeck`, `ShellInput`), and the move is mechanical: `ShellDebuggerReverse.cpp` is a separate file of these functions today.

**Alternatives considered**: history stays in `ShellDebugger`, with accessors for the emulator window. Rejected: the rewind bar, the key and the settings would depend on the debugger object, which the spec moves history away from, and every new history function would go into a class documented as the debugger.

## R-004: Branches in the keyframe store

**Decision**: `KeyframeStore` becomes a tree of segments over one arena. Its index-based interface presents the active path as one sequence, so `ReverseController`, `Replayer` and the step, seek and reverse-continue code work on the active path with no branch logic.

- **Segment**: a run of keyframes and the journal records between them, with its parent segment and the fork position where it begins. The root segment begins where history begins. The active path is the chain of segments from the root to the active leaf.
- **Index**: index *i* of the store is the *i*th keyframe along the active path. `GetCount`, `GetInfo`, `Restore`, `TryFindAtOrBefore`, `TryFindByPosition` and `CopyPacked` resolve through the chain.
- **Positions**: a branch's positions continue from its fork position, so two branches number the positions after a fork alike. A position is unique within a path, which is all the controller requires; a pair of segment and position is unique in the tree.
- **A fork at position P**: the segment containing P is split at P. The keyframes and journal records after P go to a new child segment, the branch left behind, and the active leaf becomes a second, empty child, which recording fills. Nothing is copied: entries move between segments, and the arena bytes stay at their offsets.
- **Groups across a fork**: a difference keyframe after P is stored against a whole snapshot at or before P, which both children share. A whole snapshot is dropped only when no segment has a difference against it.
- **The arena**: allocated once, as today, but managed as a list of free extents (ordered by offset, first fit, adjacent extents merged) in place of a head and a tail. Dropping a branch's keyframes frees extents anywhere in the arena, which the ring discipline cannot reuse until its head passes them. The free list is reserved with the table, so steady recording allocates nothing.
- **Eviction (FR-016, FR-017)**: when room is short, the oldest group of the oldest branch left behind is dropped first, branch by branch, oldest first; a segment with no keyframes left is removed with its mark. With more than 8 branches left behind, the oldest is dropped whole. The active path's oldest group is dropped, as today, only when no branch is left.
- **The live end of every branch is a keyframe**: when the machine moves from live into history, the controller captures a keyframe at the live end. A switch loads it, so SC-004's exact state takes no replay, and the flyout draws the branch's last frame from it.

**Rationale**: the controller is position arithmetic over one linear sequence, tested against determinism (`ReverseReplayTests`, `ReverseHostTests` and their neighbors). Presenting the active path as that sequence confines branches to the store and the journal, and every existing test remains meaningful.

**Alternatives considered**:

- **Copy the branch left behind out of the arena** at a fork, into a heap copy or a second store, and copy it back at a switch. Rejected: either the memory exceeds the budget by the size of the branches (the arena is allocated at the full budget), or the arena shrinks and grows around copies; and a switch copies up to the whole budget.
- **One store per branch.** Rejected for the same budget reason, and because each store's newest-group invariant and work buffers multiply by the branch count.
- **Branch-tagged entries in the existing ring.** Rejected: the ring cannot reuse the space of a branch dropped from its middle, so the eviction order FR-016 requires would free nothing.

## R-005: The input journal across branches

**Decision**: `InputJournal` contains the records of the active path, with the absolute indices it has today. At a fork, the records after the fork's journal cursor move into the branch left behind, in place of `Truncate`, which drops them. At a switch, the records after the common ancestor's cursor move out to their segment, and the target branch's records move in. Keyframes store journal indices, and both branches number their records from the cursor at the fork, so every index is valid along its path.

**Rationale**: records are small (a few scalars, and a payload string set only for a mount), and a frame adds a few, so moving them at a fork or a switch costs microseconds; the replayer and every listener read the journal by index, as today.

**Alternatives considered**: per-segment journals read through the chain, as the store is. Rejected: the replayer walks records by index on every instruction boundary, and a chain lookup there costs per instruction.

## R-006: What forks history, and what replays

**Decision**:

- **Run in the past replays**, in both windows, as 035's "Running forward from history" defines: `ReverseController::ReplayHere` with the debug hook attached, sound muted, and the disk files untouched. At the live end the machine is live.
- **A change behind live forks, silently.** Every path that cuts history today forks instead: `ReverseHost::Diverge` becomes `Fork`, and `ReverseController::OnMachineChanged` splits the segment at the position (R-004) where it now calls `DropAfterPosition`. The triggers are the ones 035 prompts for today, less those that replace the machine: a command the input journal takes (a disk mounted, ejected or write-protected, a reset, a power cycle, a paste), the answer to a changed disk file (`IDM_DISK_RESOLVE_CHANGE`, which forks at the position on screen, as an eject does), a debugger restart, a state file loaded without history, and a debugger edit. A machine switch or a configuration change (`IDM_FILE_OPEN`) does not fork: the outgoing machine's history is saved at the position on screen (R-010), so that case is removed from `DivergenceGate::IsStateChangingCommand`.
- **Input the guest reads forks at the read.** `DivergenceGate` defers a key, a paste, the game port and the mouse behind live until the replayed guest reads a deferred line (`HeldInputWatch`). Where it prompts today (`StopForHeldInputRead`, `OnConfirmInputDiverge`), it forks there instead, and the deferred input goes in live. The question text (`DivergenceGate::kpszQuestion`) and the prompts (`AskToDiverge`, `OnConfirmDiverge`) are removed.

**Rationale**: the owner's decisions of 2026-10-26. The deferred-input mechanism finds the exact read a key would change, so the fork point is the first instruction the change affects.

## R-007: Recording at Maximum speed

**Decision**: recording continues at every speed (FR-008b). `ReverseHost::OnFrame` and `ShellHistory::RecordFrame` take no speed, so nothing pauses recording at Maximum. The controller has no pause either: 035 removed it, so the one gap left is where a branch is trimmed (R-010). `SpeedChooser` stays: `CpuManager` and its callers read it beyond history.

**Cost**: at Maximum, history grows per emulated second as at 1x; 035's test runs 4.9% slower with history on than off (R-001). R-002 is the case to watch.

## R-008: The rewind key and drawing backward

**Decision**:

- **F2** is routed in `ShellKeyRouting` to a new owner, `ShellKeyOwner::Rewind`, so the guest never receives it, and its character is swallowed. A press starts rewinding and its release stops it; a repeat while the key is down is ignored. `EmulatorShell::OnKeyUp` intercepts the F2 release, which today goes to the guest unconditionally. While a modal dialog is open, the window receives no keys, so F2 does nothing then (spec edge case).
- **Each frame while F2 is down**, the CPU thread runs `ReverseController::StepBackCycles (kFrameCycles)`, which loads the keyframe at or before the target and replays at most one keyframe interval, then renders and presents the frame. At the oldest point the machine pauses there.
- **Cost per frame**: a stretch is 10 frames (170,300 cycles); at the measured 62x to 141x real time, replaying it takes about 1.2 ms to 2.7 ms, under a 16.7 ms frame. A task measures it on R-001's workloads against SC-002. If a workload misses, the fallback is to replay a stretch once and save its frames (10 framebuffers, about 8.6 MB) for the frames that follow, as Mesen 2 does.
- **Measured** (2026-10-27, Release, `RewindCostTests`: a //e from the DOS 3.3 master, 30 seconds of history, then 300 frames stepped back): the Applesoft lo-res game loop averaged 0.99 ms a frame, its first step 1.33 ms and its worst 2.71 ms; the VERIFY loop averaged 1.70 ms, first 2.50 ms, worst 4.46 ms. No frame came near 16.7 ms, so the fallback was not built.
- **Pacing**: frames are paced at the video rate whatever the speed (`CpuManager::SetPaceForced`), so a rewind at Maximum speed runs at 60 frames a second too.
- **Sound**: a replay mutes the sinks already (`MachineHost::SetOutputMuted`), as FR-006 requires.

**Rationale**: `StepBackCycles` and the per-frame replay exist and are tested; drawing backward is a frame-paced loop around them.

**Alternatives considered**: Backspace, the usual emulator key. Rejected: Apple II software reads it as the left arrow (spec clarification, 2026-10-25).

## R-009: The rewind bar, the marks and the fork flyout

**Decision**:

- **One control.** `DxuiImageStrip` is the strip of both bars (FR-028). The debugger timeline is a toolbar with a dock, as today. The emulator window gains an overlay: a `DxuiToolbar` with one strip entry, drawn over the bottom of the viewport, so the picture is not resized.
- **Opening**: the overlay opens when the pointer enters the bottom 8 DIPs of the viewport, scaled for the monitor's DPI, and closes when the pointer moves off it. While the pointer is captured (paddle mode), the overlay does not open. The overlay takes the clicks over it, so the guest mouse never receives one.
- **Marks.** `IDxuiImageStripSource` gains `GetMarks`, a list of marks with an offset in cells, a kind, a count and a tip; `DxuiImageStrip` paints them and hit-tests them. The kinds: gap, reset, power cycle, disk mount, eject or swap, write-protect change, loaded state, and fork. The source builds them from the journal records on the active path (`InputKind::Reset`, `PowerCycle`, `DiskMount`, `DiskEject`, `DriveWriteProtect`, `ImageWriteProtect`), from `KeyframeInfo::hasGapBefore`, from a new `InputKind::StateLoad`, and from the fork positions of the segment tree on the active path.
- **The fork flyout**: resting the pointer on a fork mark opens a popup from the strip's popup host, with one row per branch: the picture at its live end, how long it ran past the fork, and when the user left it. The active branch's row is first and the others follow, the most recently left first. Resting on a row draws that picture beside the flyout, above the bar. A click posts the switch to the CPU thread.
- **Two sources.** Each strip has a separate `HistoryThumbnails` over the same store, because a source lays out its cells for one strip's size; each draws only while its strip is visible, as today. Each has a separate `ScratchMachineRenderer`, since a renderer draws for one worker thread at a time.
- **After a switch**, the store notifies its listeners that the path changed after the fork position (a new `KeyframeDrop::PathChanged`), and `HistoryThumbnails` drops its pictures from there (`ForgetPictures`).

**Rationale**: FR-003, FR-004, FR-010 to FR-015 and FR-028, on the control the debugger uses today, which supplies thumbnails, previews, scrubbing and the playhead.

## R-010: Saved history

**Decision**:

- **Where**: `MachineStateFile` version 4 adds an optional history section after the payload. Every save writes it while history is on: the automatic state at exit and at a machine switch, and File > Save state (FR-022, FR-025). It is not packed with the payload's MSZIP, because the keyframes are packed already.
- **Its layout**: a size and hash for the section, then the machine state format fingerprint, the keyframe settings, the segment tree with its fork positions and the times the user left each branch, every keyframe's `KeyframeInfo`, the arena's used extents end to end, the journal records of each segment, the media table, and the machine's position when it was saved. [contracts/saved-history-format.md](contracts/saved-history-format.md) has the byte layout.
- **Discarding (FR-024)**: a section whose size or hash fails, whose fingerprint differs from the running build's, or that does not parse is ignored; the machine state loads and history starts fresh, with no message. The fingerprint is a checksum over the section tags and versions a `MachineHost::SaveState` of the running machine writes, so a build whose state format differs is caught without reading a keyframe.
- **Media**: keyframes refer to disks by media id. The section lists, for each id a keyframe refers to, the image path, format and identity (`ImageIdentity`), and the image as in the newest keyframe that refers to it. Loading recreates those disks as retained media with the saved ids, and the id counter starts past them, so no packed keyframe is rewritten.
- **Disks that no longer match** (spec edge case): a disk whose file identity differs at launch is mounted from its file, and the history before the launch is marked with a gap at the launch's keyframe. The stretch before the gap can be viewed and replayed; a change made there is ignored with a notice, so no fork can write a disk version from before the file changed outside Casso.
- **The Uthernet II fence**: 035 drops history and turns recording off while the Uthernet II has a socket or connection open (`ShellDebugger::FenceHistoryForNetwork`, `1fb25e6fd`), since a replay cannot reopen host connections. 045 moves the fence into `ShellHistory` as built: it displays no confirmation and does not change the setting, and the next save writes the history in memory then, which is none while the card is in use. **Update 2026-11-05**: 035 replaced the fence with journaled network input (`b6b752a29`, `902efdc3f`, `afe79e0c8`, `34b586396`, `7dbdb79e0`), and the merge of 035 into 045 removed `ShellHistory::FenceForNetwork`. History stays on while the card is in use; the host connections are brought back in step in `ReverseController::OnMachineChanged`, before the journal's later entries move into the branch.
- **Exit behind live (FR-020)**: the machine seeks to the live end of the active branch, the disks are written there, the state is saved there with the history and the position on screen, and the next launch seeks back to that position, paused.
- **Speed**: SC-007 allows 1 s for loading a full history. A load reads the file, checks the hash, lays the extents into the arena and unpacks the newest whole snapshot, and nothing else. A task measures load and save at the 64 MB default.

**Alternatives considered**: a separate history file beside the automatic state. Rejected after the owner's 2026-10-25 answer: saves include history, File > Save state included, and one format serves both.
**As built (Phase 6)**:

- The active path is the first segment and the branches follow. The media table lists each bay's medium id, since the payload has the disks' bytes; at a load each bay's medium is given its saved id (`DiskImage::SetImageId`), and the id counter moves past it.
- Until Phase 7, no history is saved while the disk store retains a disk that left a bay, since the store has no public function to recreate one with a given id. No disk-mismatch gap arises while the payload has the disks' bytes; T066 moves to Phase 7 with 041's store.
- History saved with another keyframe interval is discarded as a bad section.
- At exit, `EmulatorShell::OnCpuThreadStop` builds the section before recording stops. Behind live the machine goes to the live end first, so the stop writes the live end's disks.
- A state with no history is marked with an `InputKind::StateLoad` entry and a boundary keyframe. The loaded state's history cycles count from the power-on before its save, and a count below the newest keyframe's would clear history, so they are raised to those before the load.
- Timing, Release, `SavedHistoryScenarioTests` on a //e drawing random hi-res lines: 6440 s of recording, 38,654 keyframes in 60.4 MB, a 69.7 MB file; save 76 ms, load 57 ms. SC-007 allows 1 s for the load. **Update 2026-12-23**: the scenario test fills 16 MB of history with synthetic keyframes after a real //e boot, loads it, and scales the load time to the default budget in proportion to the keyframes' bytes. It asserts SC-007's one second for the scaled time in Debug and Release. Scaling multiplies the fixed part of a load as well, so the result is an overestimate. Measured in Debug: load 48 ms, scaled 186 ms.

**Hard disk writes in saved history, measured 2026-12-26** (Release, `SavedHistoryScenarioTests::AHardDisksHistoryIsMeasured`: a //e with an Apple SCSI Card and a 32 MB hard disk full of data that doesn't compress, at the default 64 MB budget). The load time is for the whole state:

| Session | State without history | State with history | Save | Load |
|---|---|---|---|---|
| 2 MB of writes | 35.8 MB | 40.3 MB | 63 ms | 75 ms |
| Writes past the budget | 67.5 MB | 168 MB | 765 ms | 262 ms |
| Writes past the budget, then another disk inserted | 33.7 MB | 168 MB | 697 ms | 138 ms |

SC-007 allows one second for a load, so nothing changes. The budget limits the write log to 64 MB. A block that was written is in the file again in the log's base, and a disk that left the drive is there as a packed image, and the budget counts neither. If the file size becomes a problem, the write log is the part to pack.

**Update 2026-12-23: a hard disk or 3.5-inch disk file that another program changed.** This is a third place where 045 departs from 035's code. A resume with a changed file displays a prompt with two choices, and 035 starts history again after either one (`EmulatorShell::DispatchCpuCommand`). On 045 loaded history and new history go on after either choice:

- **The path alone doesn't identify a disk.** A hard disk's keyframe has its write log's version, which is unique in the process, and a 3.5-inch drive's has its disk's number. Those are different for the state's disk and the changed file, though both have one path.
- **The answer is not journaled**, as a replay ignores the journal's disk changes. The change is in the boundary keyframe taken after the answer and before the next instruction. A replay loads each boundary keyframe at its position. History is dropped from its oldest end, or cut from a point to the newest, so the keyframes on both sides of a change don't remain without the one at the change.
- **Go on with the state's disk**: the disk is saved to a new file, so its path changes. A keyframe has the path the disk was attached with, in the drive's state and in the machine's cards, so the keyframes from before the save match a replay after it. The cards of a machine with the stock hard disk have that path too, in place of `stock`, and don't have the 3.5-inch disks' paths, which are in the drives' state. The machine's settings get the new file, in place of the file the disk was on, so the next start has the user's disk with or without the saved state.
- **Use the changed file**: the state's disk goes into the drive's retained disks, and a seek to before the answer puts it back. It is never written over the changed file. If the machine goes on from before the answer, that disk stays in memory or is saved to a new file, and the user is notified.
- **Saving history to a state file**: history is saved after either answer. The section has, since version 4, each disk's earlier paths, and each retained hard disk and 3.5-inch disk with its image and write log ([saved-history-format.md](contracts/saved-history-format.md#hard-disks-and-35-inch-drives)). The same fields are enough for a disk swapped from the menu, an ejected 3.5-inch disk and a written 3.5-inch disk, so history with those is saved too. It isn't saved with a 5.25-inch disk that left its bay (T063), or with a retained image that can't be read or is larger than 512 MB.
- **Kinds of input**: `kLastInputKind` was `NetworkCall`, and 035 added five kinds after it, so a saved history with a clock read, a tape level, a hard disk change, or a 3.5-inch insert or eject didn't load. It is the last kind again.
- **A file changed between a swap and the next insert**: the retained disk got the identity of the changed file when the disk inserted from that file left the drive, and would then be written over it. An insert now clears the identity of a retained disk whose file isn't as the disk left it.

## R-011: The disk rule and 041

**Update (2026-12-26)**: 041's disk store is on `Debugger`, merged into 045 at `50180fbd8`. That store never writes older contents over a newer file when the machine goes on from the past: the file has its later contents, and the older disk is in memory or in a new file. FR-018 requires the opposite at a fork. A branch switch does what FR-018 requires: with one disk in both branches, the switch writes the disk of the branch switched to over the file, and the other branch's version is then only in history. The owner chose separate files on 2026-12-26 (below).

**Update (2026-12-27)**: a hard disk or 3.5-inch disk that is older than its file after a fork or a switch is in memory until the guest writes to it. `ImageChangeMonitor` then saves it to a new file within a second (a 3.5-inch disk once its motor stops), as `DiskFlusher` does for a 5.25-inch disk. After a failed save, the next attempt is after the guest's next write. A switch that puts a 5.25-inch drive on another file closes the infobar about its last disk, and a new file is reported with the timed notice that a hard disk has.

**Measured in the app (2026-12-26)**, Debug build, a copy of the DOS 3.3 System Master in drive 1. `SAVE T1`, back 30 seconds, `SAVE T2`: T2 went to a new file, and the first file had T1. A switch to the first branch left the new file's path in the drive, so `SAVE T3` there was written over the new file, and T2 was in no file. A switch to a branch from before all the saves, and an exit, wrote that branch's disk over the new file, and T3 was in no file. T2 and T3 were then only in history.

**Decision (owner, 2026-12-26)**: each branch has a separate file. The live-end keyframe of a branch has the path of the file in each drive (`KeyframeInfo::diskFiles`, saved in `SavedHistory` version 7). At a switch, once the live end is loaded and before the machine is live, each disk is compared with the file at its branch's path. A match puts the disk on that file. Anything else is the case that `LeaveNewerFile` already handles at a fork: the disk is in memory, and its next save goes to a new file. A disk that is in memory since a fork is saved to its new file when the user goes back in history or switches, so the branch has a path to go back to. This replaces `BranchDiskVersion` and the checksum comparison below: no image is packed for a branch, because each branch's last version is in its live-end keyframe and in its file.

**Measured in the app with separate files (2026-12-26)**, the same build type, disk and drive. `SAVE T1`, back, `SAVE T2`: the first file had T1 and a new file had T2. A switch to the first branch wrote neither file, and `SAVE T3` there went to the first file. A switch back put the second file in the drive, and `CATALOG` listed T2 without T1 or T3. An exit while rewound wrote no file. After a relaunch, after a switch from the saved history and `SAVE T4`, the first file had T1, T3 and T4. A replay across `SAVE T4` to live wrote no file. The walk also turned up a black screen at a launch into a rewound machine, which is fixed (`ShellHistory::StartFromSaved` draws the picture), and an infobar about the new file that is not removed when a switch puts the other file in the drive.

**Decision**: the disk rule (FR-018 to FR-021) is built last, after 041-disk-integrity is on master and master is merged into 045 (owner decision, 2026-10-26). Until then no 045 task edits `DiskImageStore.h/.cpp`, `MountedImageState`, `CommitPlan` or `Disk2Controller`.

**What 041 changes underneath** (`origin/041-disk-integrity` at `986aea9b6`):

- `FlushEntry` is split into conflict, report and commit steps (`22c5921e8`). Phase 4 routes every commit through `DurableCommit` (T059) and classifies save failures by moment, adding `FlushMoment::Background` for the flushes nobody asked for (T063). The branch writes go through that commit.
- The store and its drives have one owning thread, the CPU thread (`1fb27f396`), which is where history runs, so the branch writes run without marshaling.
- FR-017, "a reset writes only through the store": today the Disk II controller writes its dirty disks itself on a reset, outside `SetFlushHold` (`ReverseController.h`'s comment), so a reset replayed behind live writes the files. FR-019 depends on 041's fix.

**What 045 adds on top**:

- **Branch disk versions**: when a branch is left behind, its segment lists each disk that left a bay after the fork on that branch, with its image as it left, packed with `SnapshotCompressor` and counted against the history budget; the disks in bays at its live end are in its live-end keyframe.
- **A switch or a fork** compares, for every disk touched after the fork on either path, the old and new active versions by checksum, and writes each that differs through the store's commit (FR-018, FR-021, SC-005). A disk the guest never wrote is not written.
- **Forced writes behind live** that do not fork (a machine switch, exit) write the live end's version (FR-020, SC-006): the machine seeks to the live end first, as R-010 does at exit.
- **Retained media** are pruned by the set of media ids any segment's keyframes refer to, in place of `PruneRetainedMedia (oldestPosition)`, since a disk ejected on a branch left behind must stay retained while that branch exists.

**Rationale**: the rule touches the flush, commit and retention paths 041 is restructuring. Building on 041's store avoids writing the rule twice and spares 041's merge any 045 conflicts.

## R-012: Settings

**Decision**: the history settings (on or off, budget, keyframe interval) move from `DebuggerSettings` to a `HistorySettings` member of `GlobalUserPrefs` (`CassoEmuCore/Config/HistorySettings.h`), under the JSON keys they have today, `reverseRecording`, `reverseBudgetMb` and `reverseIntervalFrames`: several builds share one preferences file, and with new keys a build that reads the old ones would go on recording after another turned history off. The debugger's `HistoryOptionsPage` is the History page of the Settings sheet as well (FR-008), so both edit the same settings through one page. **2026-10-27, the owner:** the keyframe interval is not a setting. It is fixed at 10 video frames, and `reverseIntervalFrames` is no longer read or written.

**Turning history off (FR-026)**: either page first displays a confirmation dialog whose text specifies that all of the machine's history, in memory and saved, will be deleted. On confirmation, recording stops, the store is cleared, and the next save writes no history section. After a cancel, the setting is on.

## R-013: The replay indicator

**Decision**: a chrome overlay, drawn over the top of the viewport below `ShellChrome::ComputeTopOverlayEdgePx`, with the text "Replaying" and the host's time of the position, in the format of the timeline's labels (`DebuggerStatusText::FormatWallClock`), its opacity pulsing on the chrome's animation tick. It is drawn while the machine is behind live and running, and removed when the machine is live, paused or forked. A capture paint hides it with the other application overlays (`SetStandInOverlaysHidden`). The caption's replay note remains.

## R-014: Menus and keys in the emulator window

**Decision** (approved with the plan, 2026-10-26): a History menu in the emulator window's main menu, with Rewind (F2, while it is down), Step back (Ctrl+F11, beside the window's Step on F11), Go live (Ctrl+F2), and History on (a check item, with FR-026's confirmation when cleared). The key strings come from the command table, as for the menu's other items (`EmulatorCommands.cpp`).

**Why Ctrl**: a modifier's press goes to the guest while the machine is live, before the command moves it into history. Alt is Open Apple and the //e's Shift is a readable line (`InputLine::Shift`), but Apple II software cannot read the Control key alone, so Ctrl+F11 and Ctrl+F2 change nothing in the guest. The debugger's keys (Alt+F11 and the Ctrl+R chords) are not changed, since the debugger window sends no keys to the guest.
