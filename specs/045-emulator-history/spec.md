# Feature Specification: Machine History in the Emulator

**Feature Branch**: `045-emulator-history`. Its parent is `Debugger`, which has the work of 035-debugger and 041-disk-integrity.

**Created**: 2026-10-25

**Status**: Draft

**Input**: Owner decisions of 2026-10-24 and 2026-10-25: make machine history (the captured keyframes, the timeline and rewinding) a feature of the emulator itself, not only of the debugger; fork history instead of discarding it; persist it across launches.

## Context

Spec 035 built reverse execution for the debugger. History is captured whenever the setting is on, which it is by default, whether or not the debugger window is open. But the timeline and the commands are only in the debugger window, and the settings are debugger settings. A user who never opens the debugger has history that is never used.

This feature adds history to the emulator window, makes it non-destructive (a change made in the past forks history rather than discarding the future), defines what a disk image file contains when history has several versions of a disk, and saves history across launches.

## Clarifications

### Session 2026-10-25

- Q: Is history on by default? -> A: Yes; it already is, and stays so.
- Q: What happens to the future when the user resumes in the past? -> A: Resuming is silent, with no prompt, and forks history: the future left behind becomes a branch the user can return to. Refined on 2026-10-26: Run replays, and the first change forks.
- Q: How are branches drawn? -> A: One unified, collapsed timeline: the path from the oldest point to the live end of the active branch, every other branch collapsed to a fork mark where it split. A flyout on a mark lists its branches; a click switches. No lanes.
- Q: Where does switching to a branch land? -> A: At that branch's live end, paused, as a seek does.
- Q: Do branches get names? -> A: No. Fork marks and branch rows are labeled by time only.
- Q: Audio while scrubbing or rewinding? -> A: Silent.
- Q: Does history persist across launches? -> A: Yes, branches and all.
- Q: What does a disk image file contain when branches have different versions of a disk? -> A: The active branch's version. When the active branch changes, the new branch's version of each disk is written to its image file. (Replaced 2026-12-26: each branch has a separate file.)
- Q: Which key rewinds in the emulator window? -> A: F2, while it is down. It is unused in the emulator window and in the debugger, and the guest never receives a function key.
- Q: How tall is the band that opens the rewind bar? -> A: 8 DIPs at the bottom of the emulated screen, scaled with the monitor's DPI.
- Q: What is the cap on branches left behind? -> A: 8. Past that, the oldest is dropped whole.
- Q: Do saves include history? -> A: Yes, whenever history is on, with no option. This applies to the automatic save at exit and at a machine switch, and to File > Save state. With history off, a save contains no history.
- Q: What happens when the user turns history off? -> A: A confirmation dialog appears first. Its text specifies that all of the machine's history, in memory and saved, will be deleted. On confirmation the history is discarded, and the next save contains none.
- Q: Are the performance and timing targets accepted? -> A: Yes, except that rewinding draws every frame, not at least 20 per second.

### Session 2026-10-26

- Q: What does Run do when the machine is in the past? -> A: It replays the recorded future, inputs included, in the emulator window and the debugger alike, so the user can watch up to the point where they want to change something. History forks at the first change: a key or other input the guest reads, a disk change, a reset or power cycle, or a debugger edit. This refines the 2026-10-25 answer on resuming. While the machine replays, the emulator window displays a prominent, pulsing "Replaying" indicator with the time of the position.
- Q: Does recording pause while the user has chosen Maximum speed? -> A: No. Recording continues at every speed, which reverses 035's pause at Maximum speed. A long run at Maximum speed is most often a small loop, which adds little history, and the user can raise the budget.
- Q: What does an eject behind live write? -> A: The eject is a change, so it forks history at the frame on screen, and the disk is written as it is there, the new active branch's version. The live-end rule covers the forced writes that do not fork: a machine switch and exit.
- Q: How is the disk rule coordinated with 041-disk-integrity? -> A: 041 merges to master before 045. 045 builds its other stories first, merges master in before the disk rule, and builds the rule on 041's disk store.
- Q: Which marks does the debugger timeline add to the rewind bar's? -> A: None. Both bars draw the same marks: gaps, resets, power cycles, disk mounts, ejects and swaps, write-protect changes, loaded saved states, and forks. Breakpoint stops are not marked, since a debugging session would fill the strip with them.
- Q: Which keys do step back and go live use in the emulator window? -> A: Ctrl+F11 and Ctrl+F2, approved with the plan. Apple II software cannot read the Control key alone, so pressing them changes nothing in the guest.
- Q: What does loading a state file do to the current history? -> A: A file saved with history replaces the current history with the file's history, and the current history is discarded. A file without history is a change: the load becomes a marked point in the current history, forking it when the machine is behind live, so the user can rewind to before the load.

### Session 2026-10-27

- Q: Does the user need to set the keyframe interval? -> A: No. It trades seek speed against memory, which the program can choose, and a change could not apply to history already recorded. The interval is fixed at 10 video frames; the general preferences have only on or off and the memory budget.
- Q: How far does a click of History > Rewind move? -> A: Ten seconds, as a video player's skip does, and a History > Forward command moves ten seconds toward the live end. Each stops at the oldest point or the live end. Holding F2 keeps the smooth rewind, and Step back stays one instruction.
- Q: How is a fork mark drawn? -> A: As a horizontal branch: a line, and a second line that curves up from it and runs on beside it, drawn by the program since the glyph font has none. No points are marked on the lines, since a fork has nothing like a commit.
- Q: When a disk image file changes outside Casso while the machine is behind live, when does the "Disk modified outside Casso" prompt appear? -> A: Once the machine is live: at the live end, or after a change behind live forks and makes that point live. Behind live, the emulated past is drawn with each disk as it was then, so news about the files now is deferred. The deferred reports are displayed first, then each question in turn; a later prompt for the same drive replaces an earlier one.
- Q: Where is a branch's preview drawn, and in what order are a fork mark's rows? -> A: As a git branch list orders them: the active branch's row first (its picture is where history ends, and a click on it doesn't switch), then the other branches, the most recently left first. A row's preview is placed on the side of the rewind bar's flyout with more room, above the bar, so neither covers it; with too little room beside the flyout, it fills the screen above the bar. A row of the debugger timeline's flyout is previewed over the whole screen.

### Session 2026-11-05

- Q: Is history on while the Uthernet II has a socket or a connection open? -> A: Yes, as in 035, which replaced its network fence with journaled network input. What the network sends the card is stored in history and replayed; a replay sends nothing to the network. A change behind live forks there, and the host connections are brought back in step: each one that matches a socket open at that point stays open, and what the host sent after the point goes to the guest again.

### Session 2026-12-22

- Q: Which of 035's warnings that history is discarded appear in 045? -> A: Before a machine switch, the warning appears only when the automatic state isn't saved, since a switch otherwise saves history with it. The rule is the same for a switch from Settings and from the status bar. Picking the running machine in the status bar does nothing. Before a state file loads, the warning always appears when there is history, as in 035: most state files have history, which replaces the current history.

### Session 2026-12-23

- Q: After "Keep your current version" for a hard disk, 3.5-inch disk or 5.25-inch disk, which file does the machine have at its next start without the saved state? -> A: "Save the new file for keep your current version." The machine's settings get the new file the disk was saved to, in place of the changed one. A disk that isn't in the settings, such as a 3.5-inch disk inserted from the menu, doesn't change them.

### Session 2026-12-26

- Q: What does 045 merge after? -> A: "045 will definitely ship after debugger, so no concerns on ordering." 045 takes the `Debugger` branch's commits by merge, and merges to master after it. This replaces the order of 041 and 035 in the earlier sessions.
- Q: When you switch branches, should each branch have its own disk file, or should one shared file match the active branch? -> A: Separate files. A switch puts the branch's file back in the drive, and no branch's save is written over another's. This replaces the first session's answer, that the active branch's version of each disk is written to its image file. The cost is more files.

## User Scenarios & Testing *(mandatory)*

All stories ship together in one merge. Priorities order the work; they do not mark a releasable subset.

### User Story 1 - Rewind in the emulator window (Priority: P1)

A player makes a mistake in a game, holds the rewind key, watches the game run backward on screen, lets go a few seconds earlier and plays on. No debugger is involved.

**Why this priority**: This is the feature most users would use, and the reason for bringing history out of the debugger.

**Independent Test**: With the debugger never opened, run a program, hold the rewind key for a few seconds, release, then press a key; the machine runs backward with frames on screen, pauses on release, and continues from there.

**Acceptance Scenarios**:

1. **Given** a running machine with history captured and the debugger closed, **When** the user holds the rewind key, **Then** the machine runs backward with each frame drawn on screen and no sound, and stops at the oldest point in history if the key is down that long.
2. **Given** the user is rewinding, **When** the key is released, **Then** the machine pauses at the frame on screen.
3. **Given** the machine is paused in the past, **When** the user presses Run, **Then** the machine replays the recorded future from that frame, inputs included; **When** the user presses a key the guest reads, during the replay or while paused, **Then** history forks where the guest reads it and the machine runs live from there, with no prompt.
4. **Given** a running machine, **When** the user moves the pointer into the band at the bottom edge of the screen, **Then** the rewind bar appears: a strip of thumbnails covering the history, with the current position marked; **When** the user moves the pointer off the bar, **Then** the bar hides.
5. **Given** the rewind bar is open, **When** the user drags along it, **Then** the frame under the pointer is drawn on the main screen, silently; **When** the user lets go and presses Run, **Then** the machine replays from that frame.
6. **Given** the history includes a gap, a reset, a power cycle, a disk mount, eject or swap, a write-protect change or a loaded saved state, **When** the rewind bar is open, **Then** each appears as a mark at its moment.
7. **Given** the emulator window, **When** the user opens its menus, **Then** the history commands are there (rewind and forward ten seconds, step back, go live, turn history on or off) with their keys.
8. **Given** the machine is replaying history, **When** the emulator window is drawn, **Then** a pulsing "Replaying" indicator with the time of the position is drawn over the screen, until the machine is at the live end, forks or pauses.

---

### User Story 2 - Fork history instead of discarding it (Priority: P1)

A player rewinds two minutes, replays to just before the mistake, takes a different route, and later wants the first attempt back. Nothing was lost: the first attempt is a branch, opened from a mark on the timeline.

**Why this priority**: A silent fork that discarded the future would make rewinding destructive; keeping the future as a branch makes it safe to experiment.

**Independent Test**: Play to a point, rewind, press a key and play on; a fork mark appears where the timeline split; open it and switch to the first branch; the machine is exactly where that branch ended.

**Acceptance Scenarios**:

1. **Given** the machine is in the past, paused or replaying, **When** the user makes a change (a key or other input the guest reads, a disk change, a reset or power cycle, a debugger edit), **Then** history forks at that point with no prompt: the new timeline becomes the active branch, and the future left behind becomes a branch drawn as a fork mark at the fork point.
2. **Given** several branches fork at one point, **When** the timeline is drawn, **Then** one mark is drawn there with a count of its branches.
3. **Given** a fork mark, **When** the pointer rests on it, **Then** a flyout lists the active branch first and then one row per branch, the most recently left first, each with the branch's last frame, how long it ran past the fork, and when the user left it; **When** the pointer rests on a row, **Then** that branch's last frame is previewed beside the flyout, above the rewind bar.
4. **Given** the flyout is open, **When** the user clicks a row, **Then** that branch becomes active, the machine is paused at its live end in the exact state it had there, the timeline redraws as that branch's path, and the branch left becomes a mark at the same fork point.
5. **Given** the active branch, **When** the user rewinds or scrubs, **Then** movement stays on the active branch's path and never crosses into another branch.
6. **Given** a branch with forks in it, **When** it is not active, **Then** its forks are not drawn; **When** the user switches to it, **Then** its forks appear on its path.

---

### User Story 3 - Each branch has a disk file (Priority: P1)

A player whose game saves to disk forks and switches branches. Each branch's saves go to that branch's file, and the drive has the file of the branch being played, so no save is lost to another branch.

**Why this priority**: A disk image file is the user's real data and exists once, while history has many versions; without a rule, forking could silently overwrite a save, or the file could end up matching neither branch.

**Independent Test**: Save a file in the guest, go back to before the save, and save another. The second save is in a new image file. Switch to the first branch, and the first image file is in the drive. Save there, and the second branch's file is not written.

**Acceptance Scenarios**:

1. **Given** branches whose versions of a disk differ, **When** the active branch changes by a switch, **Then** the drive has the image file that the branch was left with, and no image file is written with an older version.
2. **Given** a disk that is older than its image file after a fork or a switch, **When** it is next saved, **Then** it goes to a new file beside the first one, the drive has the new file, and an infobar reports it.
3. **Given** the user is behind live without forking (rewinding, scrubbing or replaying), **When** the guest's drive stops, the machine resets or the machine is power cycled in replay, **Then** nothing is written to any image file.
4. **Given** the user is behind live without forking, **When** a write is forced by a machine switch or exit, **Then** the image file gets the version at the live end of the active branch, never the version of the moment on screen.
5. **Given** the user is behind live, **When** the user ejects a disk, **Then** history forks at the frame on screen, and a disk that differs from its image file goes to a new file.
4. **Given** branches with different disks in a drive, **When** the user switches branch, **Then** the drive contains the newly active branch's disk, and the rule above applies to each disk's file separately.

---

### User Story 4 - History persists across launches (Priority: P2)

A user closes Casso and opens it the next day; the timeline goes back into yesterday's session, with its branches.

**Why this priority**: History that disappears at exit cannot help with a mistake noticed after a restart.

**Independent Test**: Record history with a fork, exit, relaunch; the timeline spans the same history with the same fork marks, and switching branches works as it did before the exit.

**Acceptance Scenarios**:

1. **Given** captured history, **When** Casso exits or switches machines, **Then** the history, every branch and the disks in it are saved with the machine's automatic state.
2. **Given** saved history for a machine, **When** Casso launches into that machine, **Then** the timeline spans the saved history, branches included.
3. **Given** saved history from a build whose machine state format differs, or saved history that does not read, **When** Casso launches, **Then** the saved history is discarded and history starts fresh at the launch, with no error message.
4. **Given** history is on, **When** the user saves a machine state file with File > Save state, **Then** the file contains the history too, and loading it replaces the current history with the file's; a state file saved with history off contains no history, and loading it adds a marked point to the current history, forking it when the machine is behind live.
5. **Given** history is on, **When** the user turns it off, **Then** a confirmation dialog appears, and its text specifies that all of the machine's history, in memory and saved, will be deleted; **When** the user confirms, **Then** the history is discarded and the next save contains none; **When** the user cancels, **Then** recording continues.

---

### User Story 5 - One history for the emulator and the debugger (Priority: P2)

A developer rewinds in the emulator window, opens the debugger and finds the same timeline, same position and same branches, with the debugger's marks added.

**Why this priority**: Two histories would disagree; the debugger's reverse features depend on the same recording.

**Independent Test**: Fork history in the emulator window, open the debugger; its timeline has the same path and the same marks, and a branch switch in either window appears in both.

**Acceptance Scenarios**:

1. **Given** history captured with the debugger closed, **When** the debugger opens, **Then** its timeline has the same history, position and branches as the emulator window.
2. **Given** the debugger timeline, **When** it is drawn, **Then** it is the rewind bar's strip with the same marks, fork marks included, and no mark for a breakpoint stop.
3. **Given** the debugger's stops and reverse continue, **When** used on the active branch, **Then** they work as 035 defines them.
4. **Given** the history settings, **When** the user looks for them, **Then** they are in the general preferences (on or off, memory budget), not only in the debugger's options.

---

### Edge Cases

- The rewind key down at the oldest point in history: the machine stays paused there.
- History full while the user plays: the oldest keyframes of branches the user has left are dropped first, then the oldest of the active branch's path; a branch with no keyframes left disappears with its mark.
- More branches left behind than the cap: the oldest left branch is dropped whole.
- Forking at a point that is already a fork mark: the new timeline joins that mark's branches.
- A replay that arrives at the live end of the active branch: the machine is live there and runs on, and the replay indicator goes away.
- The user chooses Maximum speed: recording continues, and history grows by what the machine changes per emulated second, as at any speed.
- A branch switch while the debugger is stopped at a breakpoint: the switch is a seek; the debugger displays the new position as it does after any seek.
- The pointer near the bottom edge while the guest uses the mouse (an Apple mouse card): the rewind bar opens only while the host pointer is over the bottom band, and the guest never receives a click on the bar.
- The rewind key pressed while a modal dialog is open: ignored, as other emulator keys are.
- A disk image file changed outside Casso while history has versions of it: the existing "Disk modified outside Casso" prompt runs at once while the machine is live, and is deferred until the machine is live while it is behind live (FR-021a), so inserting the changed disk always happens live and forks nothing.
- History saved in an earlier session whose disks no longer match the files at launch: the stretch captured with other disks is drawn past a gap mark and can be viewed and replayed. A change made in that stretch is ignored with a notice instead of forking, so no fork can write a disk version from before the file changed outside Casso.
- A resume when another program changed the file of a hard disk or 3.5-inch disk in the state: the prompt has two choices, to go on with the state's disk or to use the changed file, and history goes on after either one. From before the choice, history has the state's disk. **Update 2026-12-23**: 035 starts history again after either one (R-010). A state saved after the choice has the history from before it too, with the disk that is no longer in the drive. After "Keep your current version", the machine's settings have the disk's new file, and a saved history loads into a machine started with it.
- Exit while behind live: the disks are written at the live end of the active branch, and the next launch returns to the position on screen, paused.
- The Uthernet II in use (a socket or connection open): history is on. What the network sends the card is stored in history and replayed, and a replay sends nothing to the network. A change behind live forks there, and the host connections are brought back in step: each one that matches a socket open at that point stays open, and what the host sent after the point goes to the guest again.
- A machine switch: the outgoing machine's history is saved with its automatic state; the incoming machine's saved history is loaded. When the automatic state isn't saved because its setting is off or because of `--saved-state`, history is lost, and the switch machine warning appears first.
- History turned off: after the confirmation, recording stops, the rewind bar and key are disabled, the machine's history is discarded, and the next save contains none.
- History turned off while state files saved earlier with File > Save state contain history: those files are not altered; loading one while history is off restores the machine without its history.

## Requirements *(mandatory)*

### Functional Requirements

**History in the emulator window**

- **FR-001**: History MUST record and replay with the debugger window closed, using the same recording the debugger uses, and MUST be on by default.
- **FR-002**: The emulator window MUST offer a rewind key: while it is down the machine runs backward with each frame drawn, and on release it pauses at the frame on screen. The key MUST be F2, which the guest never receives.
- **FR-003**: The emulator window MUST open a rewind bar along the bottom of the screen when the pointer enters a band 8 DIPs tall at the bottom edge of the emulated screen, scaled with the monitor's DPI, and close it when the pointer moves off the bar; the bar MUST NOT cover the screen otherwise.
- **FR-004**: The rewind bar MUST display thumbnails across the active path, the current position, and marks for gaps, resets, power cycles, disk mounts, ejects and swaps, write-protect changes and loaded saved states.
- **FR-005**: Dragging along the rewind bar MUST preview the frame under the pointer on the main screen; after the release, pressing Run MUST replay from that frame, and a key the guest reads MUST fork there (FR-009).
- **FR-006**: Audio MUST be silent while rewinding and while scrubbing.
- **FR-007**: The emulator window MUST offer the history commands in its menus with their keys: rewind ten seconds, forward ten seconds, step back (Ctrl+F11), go live (Ctrl+F2), and history on or off. Holding F2 rewinds as FR-002 describes.
- **FR-007a**: Rewind ten seconds and forward ten seconds MUST pause the machine and move ten seconds back, or toward the live end, along the active path, stopping at the oldest point or the live end.
- **FR-008**: The history settings (on or off, memory budget) MUST be in the general preferences. The keyframe interval MUST NOT be a setting; it is 10 video frames.
- **FR-008a**: While the machine replays history, the emulator window MUST display a prominent, pulsing "Replaying" indicator with the time of the position, over the screen, until the machine is at the live end, forks or pauses.
- **FR-008b**: Recording MUST continue at every speed, Maximum included.

**Forking**

- **FR-009**: Run from a point in the past MUST replay the recorded future, inputs included, in the emulator window and the debugger alike. The first change made behind live (a key or other input the guest reads, a disk change, a reset or power cycle, a debugger edit) MUST NOT prompt and MUST NOT discard history: it forks history at that point, makes the new timeline the active branch, and makes the future left behind a branch. The one exception is a change made before a gap where saved history's disks no longer match their files, which is ignored with a notice (see Edge Cases).
- **FR-010**: The timeline MUST display one path, from the oldest point in history to the live end of the active branch. Every other branch MUST appear only as a fork mark at the point where it split from that path, with a count when several branches split there. A fork mark MUST be drawn as a horizontal branch: a line, and a second line that curves up from it and runs on beside it, with no points marked on either.
- **FR-011**: Resting the pointer on a fork mark MUST open a flyout with the active branch's row first, then one row per branch, the most recently left first: the branch's last frame, how long it ran past the fork, and when the user left it. A click on the active branch's row MUST NOT switch. Resting on a row MUST preview that last frame on the main screen: beside the rewind bar's flyout and above the bar, on the side with more room, or above the bar across the screen when neither side has room; for the debugger timeline's flyout, over the whole screen.
- **FR-012**: Clicking a branch row MUST make that branch active and pause the machine at its live end, in the exact machine state it had there. The timeline MUST then display that branch's path, and the branch left MUST appear as a fork mark at the same point.
- **FR-013**: Rewinding and scrubbing MUST move along the active branch's path only.
- **FR-014**: The forks within a branch MUST appear only while that branch is active.
- **FR-015**: Branches MUST NOT have names; fork marks and branch rows MUST be labeled by time only.
- **FR-016**: All branches MUST share the history budget. When it is full, the oldest keyframes of branches the user has left MUST be dropped before any of the active branch's path; a branch with no keyframes left MUST disappear with its mark.
- **FR-017**: The number of branches left behind MUST be capped at 8; past the cap, the oldest left branch MUST be dropped whole.

**Disk images**

- **FR-018**: Each branch MUST have an image file for its version of each disk, and a branch's version MUST NOT be written over an image file that has another version. When the active branch changes by a switch, each drive MUST go back to the image file that the branch was left with. After a fork or a switch, a disk that differs from its image file MUST be saved to a new file beside it. Two branches MAY have one file until one of them writes to the disk. (Changed 2026-12-26.)
- **FR-019**: While the user is behind live without forking, the writes that the drive motor stopping, a reset and a power cycle would make MUST stay deferred, as today, and nothing MUST be written during a replay.
- **FR-020**: A forced write while behind live that does not fork (a machine switch or exit) MUST write the version at the live end of the active branch, never the version of the moment on screen. An eject behind live is a change: it forks history (FR-009), and FR-018 applies to the disk as it is at the fork.
- **FR-021**: Switching to a branch that had a different disk in a drive MUST put that branch's disk in the drive; FR-018 MUST apply to each disk separately.
- **FR-021a**: A report or a question about a disk image file changed outside Casso that arrives while the machine is behind live MUST be deferred until the machine is live, then displayed: the reports first, then each question in turn. A later prompt of the same kind for the same drive MUST replace an earlier one.

**Persistence**

- **FR-022**: At exit and at a machine switch, history MUST be saved with the machine's automatic state, with every branch and the disks in it.
- **FR-023**: At launch into a machine, its saved history MUST be loaded, and the timeline MUST span it, branches included.
- **FR-024**: Saved history from a build whose machine state format differs, or saved history that does not read, MUST be discarded silently, and history MUST start fresh.
- **FR-025**: While history is on, File > Save state MUST include the history too, with no option, as the automatic save does (FR-022). Loading a state file with history MUST replace the current history with the file's. Loading a state file without history MUST be a change in the current history: a marked point, forking it when the machine is behind live. While history is off, a save MUST contain no history.
- **FR-026**: Turning history off MUST first display a confirmation dialog whose text specifies that all of the machine's history, in memory and saved, will be deleted. On confirmation, recording MUST stop, the rewind bar and key MUST be disabled, the history in memory MUST be discarded, and the next save MUST contain no history. A cancel MUST NOT turn history off.

**One history**

- **FR-027**: The emulator window and the debugger MUST use one history: the same recording, position and branches.
- **FR-028**: The debugger timeline MUST be the same control as the rewind bar, with the same marks; breakpoint stops MUST NOT be marked.
- **FR-029**: The debugger's stops and reverse continue MUST work on the active branch as 035 defines them.
- **FR-030**: The cost of capturing history MUST be measured on ordinary software (games and applications at 1x, not stress workloads), and the result written in the plan's research.

### Key Entities

- **History**: everything captured for one machine: keyframes, the inputs between them, the disks in them, and the branches; bounded by a memory budget.
- **Branch**: one line through history from a fork point (or the oldest point) to its live end; exactly one branch is active at a time.
- **Fork point**: a moment where two or more branches split; drawn as a fork mark on the path through it.
- **Active branch**: the branch the machine is on; its path is the one displayed, and the drives have its image files.
- **Live end**: the newest moment of a branch.
- **Saved history**: history written with a machine's automatic state, or in a machine state file saved with File > Save state, while history is on.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001a**: With history on, emulating ordinary software at 1x uses no more than 1% of one core beyond what it uses with history off, on the measured workloads. This is the whole cost of history, most of which recording under 035 already spends: 035 measured the //e at 70.5 times real time without history and 46.6 times while recording (R-040, 2026-10-03), about 1.4% and 2.1% of one core at 1x.
- **SC-001b**: The work in this feature adds no measurable cost per emulated frame beyond 035's recording, within run-to-run noise on the same workloads; branches, rewind bar thumbnails and saved history cost memory or run at exit and at quiet moments, not per frame.
- **SC-002**: Rewinding starts within 100 ms of pressing the rewind key and draws every frame going backward at normal speed on a //e, 60 frames per second.
- **SC-003**: Releasing the rewind key pauses the machine within one frame; a fork happens with no confirmation.
- **SC-004**: After a fork, switching back to the branch left behind restores the machine state at that branch's live end exactly (the same state checksum as when the user left it).
- **SC-005**: After any sequence of forks, switches, and saves, each save that the guest made is in an image file, and each drive's image file has the active branch's version of its disk once the disk is saved.
- **SC-006**: Exiting while behind live never writes a past moment's disk contents: each image file matches the active branch's live end.
- **SC-007**: History saved at exit is back at the next launch with the same span and fork marks; loading a full history at the default budget adds no more than one second to the launch.
- **SC-008**: The rewind bar appears within 150 ms of the pointer entering the bottom band and hides when the pointer moves off it.

## Assumptions

- Rewinding runs backward at normal speed by default.
- The bottom band that opens the rewind bar works in windowed and full screen modes.
- Saved history uses the history's existing compressed form, so it adds at most about the memory budget (64 MB by default) to a save.
- The disk rule writes only disks whose versions differ between the old and new active branch; a disk the guest never wrote is not rewritten.
- The debugger's history UI and commands, stops, reverse continue, and heat map and call stack replays work as 035 defines them, on the active branch.
- The branch is cut from `035-debugger`, since this feature builds on 035's history code, and work may start before 035 merges to master. It takes 035's later commits by merge only, and merges to master after 035 does, in one merge that ships the feature whole.
- The disk image rule (FR-018 to FR-021) touches the disk code that 041-disk-integrity is restructuring (also cut from `035-debugger`). 041 merges to master first, and 045 merges master in before it builds the disk rule.
- The order of work is build order only: the ownership move and settings, then the shared timeline control and the emulator window's rewind bar and keys, then forking and the branch marks, then persistence, then the disk rule once 041 is on master.

## Out of Scope

- Bookmarks with labels, and branch labels other than times.
- An expanded, multi-lane view of branches (the debugger may add one later).
- Changes to how the debugger's stops and reverse continue work.
