# Contract: message text that needs the owner's approval

No row marked "awaiting approval" merges to master. The code has the text in the "Now" column until its row is approved.

A change made in the past forks history on this branch, and the later history is in a branch that the user can switch to. The "Now" texts were written for a build that discards the later history.

| # | Where | Now | Proposed | Status |
|---|-------|-----|----------|--------|
| 1 | Debugger console or client, an edit when the fork fails (`DebugSession`) | This change discards the history after this point. Answer the question in the Casso window to make the change. | The command didn't run, because the Wayback Machine couldn't start a new branch of history. Try it again. | approved 2026-12-26 |
| 2 | Notice, a change when the fork fails (`DivergenceGate::FormatNotCut`) | The Wayback Machine couldn't discard its history, so the disk wasn't inserted. Choose Debug > Go live, then try again. | The Wayback Machine couldn't start a new branch of history, so the disk wasn't inserted. Try again. | approved 2026-12-26 |
| 3 | A state load when live can't be replayed (`s_kpszLiveNotReached`) | ... The state wasn't loaded. In the debugger, choose Debug > Go live, then load the state again. | The state wasn't loaded, because part of the Wayback Machine's history can't be replayed. Choose History > Go live to drop that part, then load the state again. | approved 2026-12-26 |
| 4 | Notice, unsaved disk changes at a fork (`RestoredImageFile::LeftInBranch`) | "Disk.dsk" doesn't have the disk's latest changes. They were only in the Wayback Machine, and it could not save them before its history was discarded, so they're lost. | The latest changes to "Disk.dsk" couldn't be saved to a file. They're only in the branch of history you left. Then, in a second paragraph: Error: 0x80070070 There is not enough space on the disk. | approved 2026-12-26 |
| 5 | Reply to a debugger client's reset, insert or eject in the past (`MachineHandlers::kpszHistoryForked`) | The Wayback Machine discarded its history after this point. | The machine was rewound, so this started a new branch of history. | approved 2026-12-26 |
| 6 | JSON field of the reply in row 5 | `historyDiscarded` | `historyForked` | approved 2026-12-26 |
| 7 | Infobar with "Save as...", disk changes that are in no file (`DiskStoreMessages::FormatLaterChangesInMemory`) | "Disk.dsk" doesn't have the disk's latest changes, and they couldn't be saved to a new file in its folder. Save them to another file to keep them. | "Disk.dsk" doesn't have the disk's latest changes, and they couldn't be saved to a new file. Error: 0x80070070 There is not enough space on the disk. Save them to another file to keep them. | approved 2026-12-26 |

In row 2 the middle of the sentence depends on the change: the reset wasn't made, the disk wasn't inserted, the disk wasn't ejected, the input was ignored, or the change wasn't made.

A state load that can't start a branch has the row 2 text, ending in "so the state wasn't loaded. Try again."

The error in rows 4 and 7 is the one from the last save that failed. For a disk with no contents to save, it's the error from reading the contents. The "Now" text of row 4 is for a disk in no branch, `RestoredImageFile::LostUnsaved`.
