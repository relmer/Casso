# Contract: message text that needs the owner's approval

No row marked "awaiting approval" merges to master. The code has the text in the "Now" column until its row is approved.

A change made in the past forks history on this branch, and the later history is in a branch that the user can switch to. The "Now" texts were written for a build that discards the later history.

| # | Where | Now | Proposed | Status |
|---|-------|-----|----------|--------|
| 1 | Debugger console or client, an edit when the fork fails (`DebugSession`) | This change discards the history after this point. Answer the question in the Casso window to make the change. | The Wayback Machine couldn't start a new branch of history, so the change wasn't made. Go live, then try again. | awaiting approval |
| 2 | Notice, a change when the fork fails (`DivergenceGate::FormatNotCut`) | The Wayback Machine couldn't discard its history, so the disk wasn't inserted. Choose Debug > Go live, then try again. | The Wayback Machine couldn't start a new branch of history, so the disk wasn't inserted. Choose History > Go live, then try again. | awaiting approval |
| 3 | A state load when live can't be replayed (`s_kpszLiveNotReached`) | ... The state wasn't loaded. In the debugger, choose Debug > Go live, then load the state again. | ... The state wasn't loaded. Choose History > Go live, then load the state again. | awaiting approval |
| 4 | Notice, unsaved disk changes at a fork (`RestoredImageFile::DiscardedWithHistory`) | "Disk.dsk" doesn't have the disk's latest changes. They were only in the Wayback Machine, and it could not save them before its history was discarded, so they're lost. | "Disk.dsk" doesn't have the disk's latest changes, because the Wayback Machine couldn't save them. They're only in the branch of history that you went back from. | awaiting approval |
| 5 | Reply to a debugger client's reset, insert or eject in the past (`MachineHandlers::kpszHistoryDiscarded`) | The Wayback Machine discarded its history after this point. | The Wayback Machine started a new branch of history at this point. | awaiting approval |
| 6 | JSON field of the reply in row 5 | `historyDiscarded` | `historyForked` | awaiting approval |

In row 2 the middle of the sentence depends on the change: the reset wasn't made, the disk wasn't inserted, the disk wasn't ejected, or the change wasn't made.

Row 4 also appears for a disk in no branch, when the disk store drops it with its changes unsaved. That case needs the "Now" text, so it gets a separate `RestoredImageFile` value when the row is approved.
